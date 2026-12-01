#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_core_dump.h>
#include <esp_system.h>

#include "ActuatorHardwareService.h"
#include "AppConfig.h"
#include "ConfigService.h"
#include "EnergyService.h"
#include "HistoryService.h"
#include "LogService.h"
#include "MqttDeviceService.h"
#include "OtaService.h"
#include "PerformanceService.h"
#include "SensorService.h"
#include "StorageService.h"
#include "SystemInfo.h"
#include "TimeService.h"
#include "WebServerService.h"
#include "WifiService.h"

namespace {

ConfigService configService;
StorageService storageService;
WifiService wifiService(
    configService
);

TimeService timeService(
    wifiService
);

LogService logService(
    timeService
);

HistoryService historyService(
    timeService
);

SensorService sensorService(
    timeService
);

ActuatorHardwareService
    actuatorService(
        configService,
        logService
    );

PerformanceService
    performanceService(
        wifiService
    );

MqttDeviceService mqttService(
    configService,
    wifiService,
    actuatorService,
    logService,
    performanceService
);

EnergyService energyService(
    wifiService,
    logService
);

OtaService otaService(
    configService,
    wifiService,
    logService
);

WebServerService webService(
    configService,
    wifiService,
    timeService,
    sensorService,
    historyService,
    logService,
    performanceService,
    actuatorService,
    mqttService,
    energyService,
    otaService,
    storageService
);

TaskHandle_t sensorTaskHandle =
    nullptr;

TaskHandle_t networkTaskHandle =
    nullptr;

TaskHandle_t webTaskHandle =
    nullptr;

TaskHandle_t maintenanceTaskHandle =
    nullptr;

volatile uint32_t interruptCount =
    0;

portMUX_TYPE interruptMux =
    portMUX_INITIALIZER_UNLOCKED;

// Debounce: contatos mecanicos oscilam por alguns ms ao pressionar,
// gerando varias bordas de descida. Bordas a menos de 200 ms da ultima
// aceita sao ignoradas, para que um clique conte como uma interrupcao.
constexpr uint32_t INTERRUPT_DEBOUNCE_US =
    200000;

volatile uint32_t lastInterruptUs =
    0;

void IRAM_ATTR hardwareInterrupt()
{
    const uint32_t now =
        micros();

    portENTER_CRITICAL_ISR(
        &interruptMux
    );

    if (
        now - lastInterruptUs <
        INTERRUPT_DEBOUNCE_US
    ) {
        portEXIT_CRITICAL_ISR(
            &interruptMux
        );
        return;
    }

    lastInterruptUs = now;
    interruptCount = interruptCount + 1;

    portEXIT_CRITICAL_ISR(
        &interruptMux
    );
}

void sensorTask(void*)
{
    for (;;) {
        const uint32_t sensorStarted =
            micros();

        const SensorSample sample =
            sensorService.read();

        const uint32_t sensorDuration =
            micros() -
            sensorStarted;

        performanceService
            .recordTiming(
                "sensor_read",
                sensorDuration
            );

        performanceService
            .addBusyMicros(
                sensorDuration
            );

        const uint32_t historyStarted =
            micros();

        // Modo automatico: decide os atuadores com base na amostra.
        actuatorService
            .evaluateAutomatic(
                sample
            );

        historyService.append(
            sample,
            actuatorService.fanOn(),
            actuatorService.exhaustOn()
        );

        const uint32_t historyDuration =
            micros() -
            historyStarted;

        performanceService
            .recordTiming(
                "history_write",
                historyDuration
            );

        performanceService
            .addBusyMicros(
                historyDuration
            );

        if (!sample.dhtValid) {
            logService.warning(
                "DHT22 sem leitura valida; verifique o sensor fisico"
            );
        }

        vTaskDelay(
            pdMS_TO_TICKS(
                configService
                    .sensorIntervalMs()
            )
        );
    }
}

void networkTask(void*)
{
    uint32_t lastPublishedSample =
        0;

    for (;;) {
        const uint32_t started =
            micros();

        const uint32_t wifiStarted =
            micros();

        wifiService.tick();

        performanceService
            .recordTiming(
                "wifi_tick",
                micros() -
                    wifiStarted
            );

        const uint32_t timeStarted =
            micros();

        timeService.tick();

        performanceService
            .recordTiming(
                "time_tick",
                micros() -
                    timeStarted
            );

        mqttService.tick();

        const uint32_t otaStarted =
            micros();

        otaService.tick();

        performanceService
            .recordTiming(
                "ota_tick",
                micros() -
                    otaStarted
            );

        const SensorSample sample =
            sensorService.latest();

        if (
            sample.uptimeMs != 0 &&
            sample.uptimeMs !=
                lastPublishedSample &&
            mqttService.isConnected()
        ) {
            if (
                mqttService
                    .publishTelemetry(
                        sample
                    )
            ) {
                lastPublishedSample =
                    sample.uptimeMs;
            }
        }

        performanceService
            .addBusyMicros(
                micros() -
                started
            );

        vTaskDelay(
            pdMS_TO_TICKS(10)
        );
    }
}

void webTask(void*)
{
    for (;;) {
        webService.tick();

        vTaskDelay(
            pdMS_TO_TICKS(5)
        );
    }
}

void maintenanceTask(void*)
{
    uint32_t handledInterrupts =
        0;

    for (;;) {
        energyService.tick();

        uint32_t currentInterrupts;

        portENTER_CRITICAL(
            &interruptMux
        );

        currentInterrupts =
            interruptCount;

        portEXIT_CRITICAL(
            &interruptMux
        );

        if (
            currentInterrupts !=
            handledInterrupts
        ) {
            handledInterrupts =
                currentInterrupts;

            logService.info(
                "Interrupcao de hardware detectada. Total="
                + String(
                    handledInterrupts
                )
            );
        }

        vTaskDelay(
            pdMS_TO_TICKS(50)
        );
    }
}

}

// Registra no log persistente o diagnostico do ultimo travamento, gravado
// pelo ESP-IDF na particao coredump, e o apaga para nao repetir.
void logPreviousPanic()
{
    if (esp_core_dump_image_check() != ESP_OK) {
        return;
    }

    auto* summary = static_cast<esp_core_dump_summary_t*>(
        malloc(sizeof(esp_core_dump_summary_t))
    );

    if (
        summary != nullptr &&
        esp_core_dump_get_summary(summary) == ESP_OK
    ) {
        String trace;

        for (
            uint32_t i = 0;
            i < summary->exc_bt_info.depth && i < 16;
            i++
        ) {
            trace += " 0x" + String(summary->exc_bt_info.bt[i], HEX);
        }

        char reason[160] = "";
        esp_core_dump_get_panic_reason(reason, sizeof(reason));

        logService.error(
            String("Travamento anterior: task=") + summary->exc_task
            + " causa=" + String(summary->ex_info.exc_cause)
            + " pc=0x" + String(summary->exc_pc, HEX)
            + " addr=0x" + String(summary->ex_info.exc_vaddr, HEX)
            + " motivo=" + reason
            + " trace:" + trace
        );
    }

    free(summary);
    esp_core_dump_image_erase();
}

void setup()
{
    Serial.begin(115200);
    vTaskDelay(pdMS_TO_TICKS(200));
    Serial.println("[BOOT] setup iniciado");

    // O relogio sobrevive a reinicios por software, mas o fuso nao: sem
    // isto, os logs do boot sairiam em UTC ate o NTP responder.
    setenv("TZ", "<-03>3", 1);
    tzset();

    // 1) NVS (configuracoes) e 2) LittleFS (logs/historico) primeiro,
    // para que todos os servicos seguintes ja consigam registrar logs.
    Serial.println("[BOOT] configService.begin");
    configService.begin();

    const uint32_t bootCount =
        configService.incrementBootCount();

    Serial.println("[BOOT] storageService.begin");
    storageService.begin();

    Serial.println("[BOOT] logService.begin");
    if (!logService.begin()) {
        Serial.println("[BOOT] ERRO: logs persistentes indisponiveis");
    }

    const esp_partition_t* running =
        esp_ota_get_running_partition();

    logService.info(
        String("Boot #") + String(bootCount)
        + " firmware " + EcoSenseConfig::PROJECT_VERSION
        + " (" + __DATE__ + " " + __TIME__ + ")"
        + ", particao " + (running ? running->label : "?")
        + ", reset_reason=" + resetReasonName(esp_reset_reason())
    );

    if (storageService.wasFormatted()) {
        if (storageService.wasFirstUse()) {
            logService.info(
                "LittleFS formatado neste boot (primeiro uso da particao)"
            );
        } else {
            logService.error(
                "LittleFS ilegivel foi formatado: logs e historico anteriores perdidos"
            );
        }
    }

    logPreviousPanic();

    if (!storageService.isMounted()) {
        logService.error(
            "LittleFS nao montado: logs e historico nao serao persistidos"
        );
    }

    Serial.println("[BOOT] wifiService.begin");
    wifiService.begin();

    Serial.println("[BOOT] historyService.begin");
    historyService.begin();

    Serial.println("[BOOT] sensorService.begin");
    sensorService.begin();

    Serial.println("[BOOT] actuatorService.begin");
    actuatorService.begin();

    Serial.println("[BOOT] performanceService.begin");
    performanceService.begin();

    Serial.println("[BOOT] mqttService.begin");
    mqttService.begin();

    Serial.println("[BOOT] webService.begin");
    webService.begin();

    Serial.println("[BOOT] servicos inicializados");

    pinMode(
        EcoSenseConfig::
            INTERRUPT_PIN,
        INPUT_PULLUP
    );

    attachInterrupt(
        digitalPinToInterrupt(
            EcoSenseConfig::
                INTERRUPT_PIN
        ),
        hardwareInterrupt,
        FALLING
    );

    logService.info(
        "EcoSense ESP32 Server iniciado"
    );

    xTaskCreatePinnedToCore(
        sensorTask,
        "SensorTask",
        8192,
        nullptr,
        1,
        &sensorTaskHandle,
        1
    );

    xTaskCreatePinnedToCore(
        networkTask,
        "NetworkTask",
        // ArduinoOTA.handle() roda nesta task durante o upload via espota.
        8192,
        nullptr,
        2,
        &networkTaskHandle,
        0
    );

    xTaskCreatePinnedToCore(
        webTask,
        "WebTask",
        8192,
        nullptr,
        2,
        &webTaskHandle,
        1
    );

    xTaskCreatePinnedToCore(
        maintenanceTask,
        "MaintenanceTask",
        6144,
        nullptr,
        1,
        &maintenanceTaskHandle,
        0
    );

    performanceService
        .registerTask(
            "SensorTask",
            sensorTaskHandle
        );

    performanceService
        .registerTask(
            "NetworkTask",
            networkTaskHandle
        );

    performanceService
        .registerTask(
            "WebTask",
            webTaskHandle
        );

    performanceService
        .registerTask(
            "MaintenanceTask",
            maintenanceTaskHandle
        );

    Serial.println();
    Serial.println(
        "EcoSense operando como servidor autonomo."
    );

    Serial.println(
        "Acesse o IP exibido pela rede ou o AP EcoSense-Setup."
    );
}

void loop()
{
    vTaskDelay(
        pdMS_TO_TICKS(1000)
    );
}
