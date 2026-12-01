#include "OtaService.h"

#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Update.h>
#include <esp_ota_ops.h>

#include "AppConfig.h"

OtaService::OtaService(
    ConfigService& config,
    WifiService& wifi,
    LogService& logs
) :
    config(config),
    wifi(wifi),
    logs(logs)
{
}

void OtaService::tick()
{
    if (!networkOtaStarted) {
        // So inicia mDNS/ArduinoOTA quando ha alguma interface de rede.
        if (
            wifi.isConnected() ||
            wifi.isAccessPointActive()
        ) {
            startNetworkOta();
        }

        return;
    }

    // Durante o envio pela pagina, nao atende o OTA de rede.
    if (!webActive) {
        ArduinoOTA.handle();
    }
}

void OtaService::startNetworkOta()
{
    networkOtaStarted = true;

    if (MDNS.begin(EcoSenseConfig::MDNS_HOSTNAME)) {
        MDNS.addService("http", "tcp", EcoSenseConfig::HTTP_PORT);
    }

    ArduinoOTA.setHostname(EcoSenseConfig::MDNS_HOSTNAME);
    ArduinoOTA.setPort(EcoSenseConfig::ARDUINO_OTA_PORT);
    ArduinoOTA.setPassword(config.adminPassword().c_str());
    // mDNS ja foi iniciado acima.
    ArduinoOTA.setMdnsEnabled(false);

    ArduinoOTA.onStart([this]() {
        state = State::Receiving;
        source = "arduino_ota";
        receivedBytes = 0;
        expectedBytes = 0;
        startedAtMs = millis();
        lastLoggedPercent = 0;
        errorMessage = "";

        logs.info(
            String("OTA (ArduinoOTA): inicio, tipo=")
            + (ArduinoOTA.getCommand() == U_FLASH ? "firmware" : "filesystem")
        );
    });

    ArduinoOTA.onProgress([this](unsigned int progress, unsigned int total) {
        receivedBytes = progress;
        expectedBytes = total;

        const uint8_t percent =
            total > 0 ? (progress * 100U) / total : 0;

        if (percent >= lastLoggedPercent + 25) {
            lastLoggedPercent = percent - (percent % 25);
            Serial.printf("[OTA] %u%%\n", percent);
        }
    });

    ArduinoOTA.onEnd([this]() {
        state = State::Success;
        durationMs = millis() - startedAtMs;

        logs.info(
            "OTA (ArduinoOTA): concluido, "
            + String(receivedBytes) + " bytes em "
            + String(durationMs) + " ms; reiniciando"
        );
    });

    ArduinoOTA.onError([this](ota_error_t error) {
        const char* reason = "desconhecido";

        switch (error) {
            case OTA_AUTH_ERROR: reason = "autenticacao"; break;
            case OTA_BEGIN_ERROR: reason = "begin"; break;
            case OTA_CONNECT_ERROR: reason = "conexao"; break;
            case OTA_RECEIVE_ERROR: reason = "recepcao"; break;
            case OTA_END_ERROR: reason = "finalizacao"; break;
        }

        fail(String("ArduinoOTA erro: ") + reason);
    });

    ArduinoOTA.begin();

    logs.info(
        String("OTA pronto: Web em /configuracoes e ArduinoOTA em ")
        + EcoSenseConfig::MDNS_HOSTNAME + ".local:"
        + String(EcoSenseConfig::ARDUINO_OTA_PORT)
    );

    if (config.usingDefaultAdminPassword()) {
        logs.warning(
            "Senha administrativa padrao em uso; defina "
            "ECOSENSE_ADMIN_PASSWORD em secrets.h"
        );
    }
}

bool OtaService::beginUpdate(
    size_t expectedSize,
    const String& md5
)
{
    if (state == State::Receiving) {
        // Nao altera o estado: pertence a atualizacao em andamento.
        logs.warning("OTA (Web): recusado, outra atualizacao em andamento");
        return false;
    }

    webActive = true;
    state = State::Receiving;
    source = "web";
    chunkSession = "";
    lastActivityMs = millis();
    errorMessage = "";
    receivedBytes = 0;
    expectedBytes = expectedSize;
    startedAtMs = millis();
    durationMs = 0;
    lastLoggedPercent = 0;

    const size_t size =
        expectedSize > 0
            ? expectedSize
            : UPDATE_SIZE_UNKNOWN;

    if (!Update.begin(size, U_FLASH)) {
        fail(
            String("falha ao iniciar: ")
            + Update.errorString()
        );
        return false;
    }

    if (md5.length() == 32) {
        Update.setMD5(md5.c_str());
    }

    const esp_partition_t* target =
        esp_ota_get_next_update_partition(nullptr);

    logs.info(
        String("OTA (Web): upload iniciado, destino=")
        + (target ? target->label : "?")
        + (expectedSize ? ", tamanho=" + String(expectedSize) : "")
        + (md5.length() == 32 ? ", md5 informado" : "")
    );

    return true;
}

bool OtaService::writeChunk(
    uint8_t* data,
    size_t length
)
{
    if (!webActive || state != State::Receiving) {
        return false;
    }

    // Toda imagem ESP32 comeca com 0xE9. Sem isto, a biblioteca Update
    // informa "Decryption error" para um arquivo qualquer.
    if (receivedBytes == 0 && length > 0 && data[0] != 0xE9) {
        Update.abort();
        fail("o arquivo nao e um firmware ESP32");
        return false;
    }

    lastActivityMs = millis();

    const size_t written =
        Update.write(data, length);

    if (written != length) {
        fail(
            String("falha ao gravar bloco: ")
            + Update.errorString()
        );
        Update.abort();
        return false;
    }

    receivedBytes += written;
    return true;
}

bool OtaService::finishUpdate()
{
    if (!webActive || state != State::Receiving) {
        return false;
    }

    // end(true): aceita o tamanho recebido; valida imagem (e MD5, se
    // informado) e so entao define a nova particao de boot.
    if (!Update.end(true)) {
        fail(
            String("falha ao finalizar: ")
            + Update.errorString()
        );
        return false;
    }

    state = State::Success;
    durationMs = millis() - startedAtMs;

    logs.info(
        "OTA (Web): firmware validado, "
        + String(receivedBytes) + " bytes em "
        + String(durationMs) + " ms; reiniciando"
    );

    return true;
}

bool OtaService::prepareChunk(
    const String& session,
    size_t offset,
    size_t total,
    const String& md5,
    String& error
)
{
    if (session.isEmpty() || total == 0 || offset >= total) {
        error = "parametros de bloco invalidos";
        return false;
    }

    if (state == State::Success) {
        error = "atualizacao ja concluida; reiniciando";
        return false;
    }

    const bool sameSession =
        webActive &&
        state == State::Receiving &&
        chunkSession == session;

    if (sameSession) {
        if (offset != receivedBytes || total != expectedBytes) {
            error = "posicao do bloco diferente da esperada";
            return false;
        }

        lastActivityMs = millis();
        return true;
    }

    if (state == State::Receiving) {
        error = "outra atualizacao em andamento";
        return false;
    }

    if (offset != 0) {
        error = "sessao de envio inexistente; recomece";
        return false;
    }

    if (!beginUpdate(total, md5)) {
        error = errorMessage;
        return false;
    }

    chunkSession = session;
    return true;
}

bool OtaService::allBytesReceived() const
{
    return
        webActive &&
        state == State::Receiving &&
        receivedBytes == expectedBytes;
}

void OtaService::expireIdleSession()
{
    if (
        webActive &&
        state == State::Receiving &&
        !chunkSession.isEmpty() &&
        millis() - lastActivityMs > EcoSenseConfig::OTA_IDLE_TIMEOUT_MS
    ) {
        abortUpdate("envio abandonado (tempo esgotado)");
    }
}

void OtaService::abortUpdate(const String& reason)
{
    if (!webActive) {
        return;
    }

    Update.abort();

    fail(reason);
}

void OtaService::fail(const String& message)
{
    state = State::Error;
    webActive = false;
    errorMessage = message;
    durationMs = millis() - startedAtMs;

    logs.error("OTA: " + message);
}

bool OtaService::hasError() const
{
    return state == State::Error;
}

bool OtaService::isComplete() const
{
    return webActive && state == State::Success;
}

bool OtaService::inProgress() const
{
    return state == State::Receiving;
}

String OtaService::lastError() const
{
    return errorMessage;
}

String OtaService::statusJson() const
{
    JsonDocument document;

    const char* stateName = "idle";

    switch (state) {
        case State::Idle: stateName = "idle"; break;
        case State::Receiving: stateName = "receiving"; break;
        case State::Success: stateName = "success"; break;
        case State::Error: stateName = "error"; break;
    }

    document["state"] = stateName;
    document["source"] = source;
    document["session"] = chunkSession;
    document["received_bytes"] = receivedBytes;
    document["expected_bytes"] = expectedBytes;
    document["duration_ms"] = durationMs;
    document["error"] = errorMessage;

    document["version"] = EcoSenseConfig::PROJECT_VERSION;
    document["build"] = String(__DATE__) + " " + __TIME__;
    document["sketch_size"] = ESP.getSketchSize();
    document["free_sketch_space"] = ESP.getFreeSketchSpace();

    const esp_partition_t* running =
        esp_ota_get_running_partition();
    const esp_partition_t* next =
        esp_ota_get_next_update_partition(nullptr);

    document["running_partition"] =
        running ? running->label : "";
    document["next_partition"] =
        next ? next->label : "";

    document["arduino_ota"] = networkOtaStarted;
    document["hostname"] =
        String(EcoSenseConfig::MDNS_HOSTNAME) + ".local";
    document["arduino_ota_port"] =
        EcoSenseConfig::ARDUINO_OTA_PORT;

    String json;
    serializeJson(document, json);
    return json;
}
