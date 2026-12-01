#include "WebServerService.h"

#include <ArduinoJson.h>
#include <esp_system.h>
#include <sys/time.h>
#include <Wire.h>

#include "AppConfig.h"
#include "GeneratedWebAssets.h"
#include "SystemInfo.h"

WebServerService::WebServerService(
    ConfigService& config,
    WifiService& wifi,
    TimeService& time,
    SensorService& sensors,
    HistoryService& history,
    LogService& logs,
    PerformanceService& performance,
    ActuatorHardwareService& actuators,
    MqttDeviceService& mqtt,
    EnergyService& energy,
    OtaService& ota,
    StorageService& storage
) :
    config(config),
    wifi(wifi),
    time(time),
    sensors(sensors),
    history(history),
    logs(logs),
    performance(performance),
    actuators(actuators),
    mqtt(mqtt),
    energy(energy),
    ota(ota),
    storage(storage),
    server(EcoSenseConfig::HTTP_PORT)
{
}

void WebServerService::begin()
{
    registerRoutes();

    server.begin();

    logs.info(
        "Servidor HTTP embarcado iniciado"
    );
}

void WebServerService::tick()
{
    const uint32_t started =
        micros();

    server.handleClient();

    ota.expireIdleSession();

    const uint32_t duration =
        micros() - started;

    performance.recordTiming(
        "web_handle",
        duration
    );

    performance.addBusyMicros(
        duration
    );

    if (
        restartRequested &&
        static_cast<int32_t>(
            millis() -
            restartAtMs
        ) >= 0
    ) {
        ESP.restart();
    }
}

void WebServerService::registerRoutes()
{
    server.on(
        "/",
        HTTP_GET,
        [this]() {
            if (!serveEmbeddedAsset("/dashboard")) {
                sendError(500, "embedded dashboard not found");
            }
        }
    );

    server.on(
        "/api/status",
        HTTP_GET,
        [this]() {
            sendJson(
                200,
                statusJson()
            );
        }
    );

    server.on(
        "/api/sensors/latest",
        HTTP_GET,
        [this]() {
            sendJson(
                200,
                latestSensorJson()
            );
        }
    );

    server.on(
        "/api/sensors/history",
        HTTP_GET,
        [this]() {
            sendJson(
                200,
                history
                    .readLast24HoursJson()
            );
        }
    );

    server.on(
        "/api/performance",
        HTTP_GET,
        [this]() {
            sendJson(
                200,
                performance
                    .snapshotJson()
            );
        }
    );

    server.on(
        "/api/debug/i2c",
        HTTP_GET,
        [this]() {
            sendJson(
                200,
                i2cScanJson()
            );
        }
    );

    server.on(
        "/api/config",
        HTTP_GET,
        [this]() {
            sendJson(
                200,
                config.toJson()
            );
        }
    );

    server.on(
        "/api/config/sample",
        HTTP_POST,
        [this]() {
            if (
                !server.hasArg(
                    "interval_ms"
                )
            ) {
                sendError(
                    422,
                    "interval_ms is required"
                );
                return;
            }

            const uint32_t interval =
                server.arg(
                    "interval_ms"
                ).toInt();

            if (
                interval <
                    EcoSenseConfig::
                        MIN_SENSOR_INTERVAL_MS ||
                interval >
                    EcoSenseConfig::
                        MAX_SENSOR_INTERVAL_MS
            ) {
                sendError(
                    422,
                    "invalid sensor interval"
                );
                return;
            }

            config.saveSensorInterval(
                interval
            );

            logs.info(
                "Intervalo de sensores alterado para "
                + String(interval)
                + " ms"
            );

            sendJson(
                200,
                "{\"status\":\"saved\"}"
            );
        }
    );

    server.on(
        "/api/config/mqtt",
        HTTP_POST,
        [this]() {
            if (
                !server.hasArg("host") ||
                server.arg("host").isEmpty()
            ) {
                sendError(
                    422,
                    "host is required"
                );
                return;
            }

            config.saveMqttHost(
                server.arg("host")
            );

            mqtt.reloadConfiguration();

            logs.info(
                "Host MQTT atualizado"
            );

            sendJson(
                200,
                "{\"status\":\"saved\"}"
            );
        }
    );

    server.on(
        "/api/config/wifi",
        HTTP_POST,
        [this]() {
            if (
                !server.hasArg("ssid") ||
                server.arg("ssid").isEmpty()
            ) {
                sendError(
                    422,
                    "ssid is required"
                );
                return;
            }

            const String password =
                server.hasArg("password")
                    ? server.arg("password")
                    : "";

            wifi.reconfigure(
                server.arg("ssid"),
                password
            );

            logs.info(
                "Configuracao Wi-Fi atualizada via Web"
            );

            sendJson(
                200,
                "{\"status\":\"reconnecting\"}"
            );
        }
    );

    server.on(
        "/api/actuator",
        HTTP_POST,
        [this]() {
            if (
                !server.hasArg("actuator") ||
                !server.hasArg("command")
            ) {
                sendError(
                    422,
                    "actuator and command are required"
                );
                return;
            }

            const uint32_t started =
                micros();

            String error;

            const bool success =
                actuators.execute(
                    server.arg("actuator"),
                    server.arg("command"),
                    "web",
                    error
                );

            const uint32_t duration =
                micros() - started;

            performance.recordTiming(
                "actuator_execute",
                duration
            );

            performance.addBusyMicros(
                duration
            );

            if (!success) {
                sendError(
                    actuators.autoMode() ? 409 : 422,
                    error
                );
                return;
            }

            // O log da mudanca de estado e gravado pelo proprio
            // ActuatorHardwareService (com a origem "web").
            sendJson(
                200,
                actuators.statusJson()
            );
        }
    );

    server.on(
        "/api/energy/light-sleep",
        HTTP_POST,
        [this]() {
            if (
                !server.hasArg("seconds")
            ) {
                sendError(
                    422,
                    "seconds is required"
                );
                return;
            }

            const uint32_t seconds =
                server.arg("seconds")
                    .toInt();

            if (ota.inProgress()) {
                sendError(
                    409,
                    "OTA em andamento"
                );
                return;
            }

            if (
                !energy.requestLightSleep(
                    seconds
                )
            ) {
                sendError(
                    422,
                    "invalid sleep request"
                );
                return;
            }

            sendJson(
                202,
                "{\"status\":\"light_sleep_scheduled\"}"
            );
        }
    );

    server.on(
        "/api/logs",
        HTTP_GET,
        [this]() {
            server.send(
                200,
                "text/plain; charset=utf-8",
                logs.readTail(100)
            );
        }
    );

    server.on(
        "/api/logs/export",
        HTTP_GET,
        [this]() {
            // Exporta arquivo rotacionado + atual em resposta chunked,
            // sem carregar o log inteiro na RAM.
            server.sendHeader(
                "Content-Disposition",
                "attachment; filename=ecosense.log"
            );

            server.setContentLength(
                CONTENT_LENGTH_UNKNOWN
            );

            server.send(
                200,
                "text/plain; charset=utf-8",
                ""
            );

            logs.streamAll(
                [this](const uint8_t* data, size_t length) {
                    server.sendContent(
                        reinterpret_cast<const char*>(data),
                        length
                    );
                }
            );

            server.sendContent("");
        }
    );

    registerSystemRoutes();
    registerActuatorRoutes();
    registerOtaRoutes();

    server.onNotFound(
        [this]() {
            const String uri =
                server.uri();

            if (
                !uri.startsWith("/api/") &&
                serveEmbeddedAsset(uri)
            ) {
                return;
            }

            sendError(
                404,
                "route not found"
            );
        }
    );
}

bool WebServerService::serveEmbeddedAsset(
    const String& route
)
{
    const EmbeddedWebAsset* asset =
        findEmbeddedWebAsset(route);

    if (asset == nullptr) {
        return false;
    }

    server.send_P(
        200,
        asset->contentType,
        asset->content
    );

    return true;
}

void WebServerService::sendJson(
    int status,
    const String& json
)
{
    server.send(
        status,
        "application/json",
        json
    );
}

void WebServerService::sendError(
    int status,
    const String& message
)
{
    StaticJsonDocument<192> document;

    document["error"] =
        message;

    String json;

    serializeJson(
        document,
        json
    );

    sendJson(
        status,
        json
    );
}

String WebServerService::
    latestSensorJson() const
{
    const SensorSample sample =
        sensors.latest();

    StaticJsonDocument<256> document;

    document["epoch"] =
        static_cast<long>(
            sample.epoch
        );

    document["uptime_ms"] =
        sample.uptimeMs;

    document["dht_valid"] =
        sample.dhtValid;

    if (sample.dhtValid) {
        document["temperature"] =
            sample.temperature;

        document["humidity"] =
            sample.humidity;
    } else {
        document["temperature"] =
            nullptr;

        document["humidity"] =
            nullptr;
    }

    document["luminosity"] =
        sample.luminosity;

    document["air_quality"] =
        sample.airQuality;

    document["ens160_valid"] =
        sample.ens160Valid;

    String json;

    serializeJson(
        document,
        json
    );

    return json;
}

String WebServerService::statusJson() const
{
    JsonDocument document;

    document["version"] =
        EcoSenseConfig::
            PROJECT_VERSION;

    document["device_id"] =
        EcoSenseConfig::
            DEVICE_ID;

    document["uptime_ms"] =
        millis();

    document["wifi_connected"] =
        wifi.isConnected();

    document["wifi_ssid"] =
        wifi.ssid();

    document["rssi_dbm"] =
        wifi.rssi();

    document["station_ip"] =
        wifi.stationIp();

    document["ap_active"] =
        wifi.isAccessPointActive();

    document["ap_ip"] =
        wifi.accessPointIp();

    document["time_synchronized"] =
        time.isSynchronized();

    document["time_source"] =
        time.source();

    document["mqtt_connected"] =
        mqtt.isConnected();

    document["fan_on"] =
        actuators.fanOn();

    document["exhaust_on"] =
        actuators.exhaustOn();

    document["actuator_mode"] =
        actuators.autoMode() ? "auto" : "manual";

    document["boot_count"] =
        config.bootCount();

    document["reset_reason"] =
        resetReasonName(esp_reset_reason());

    document["build"] =
        String(__DATE__) + " " + __TIME__;

    document["hostname"] =
        String(EcoSenseConfig::MDNS_HOSTNAME) + ".local";

    document["free_heap"] =
        ESP.getFreeHeap();

    document["fs_used_bytes"] =
        storage.usedBytes();

    document["fs_total_bytes"] =
        storage.totalBytes();

    String json;

    serializeJson(
        document,
        json
    );

    return json;
}

String WebServerService::i2cScanJson() const
{
    StaticJsonDocument<1024> document;

    document["sda_pin"] =
        EcoSenseConfig::ENS160_SDA_PIN;

    document["scl_pin"] =
        EcoSenseConfig::ENS160_SCL_PIN;

    JsonArray devices =
        document["devices"].to<JsonArray>();

    bool ens160Candidate = false;

    for (
        uint8_t address = 1;
        address < 127;
        address++
    ) {
        Wire.beginTransmission(
            address
        );

        const uint8_t error =
            Wire.endTransmission();

        if (error == 0) {
            char hexAddress[7];

            snprintf(
                hexAddress,
                sizeof(hexAddress),
                "0x%02X",
                address
            );

            devices.add(
                hexAddress
            );

            if (
                address == 0x52 ||
                address == 0x53
            ) {
                ens160Candidate = true;
            }
        }
    }

    document["device_count"] =
        devices.size();

    document["ens160_candidate_found"] =
        ens160Candidate;

    String json;

    serializeJson(
        document,
        json
    );

    return json;
}

bool WebServerService::requireAdmin()
{
    if (
        server.authenticate(
            EcoSenseConfig::ADMIN_USERNAME,
            config.adminPassword().c_str()
        )
    ) {
        return true;
    }

    // Sem cabecalho WWW-Authenticate para o navegador nao abrir o
    // dialogo nativo; a interface envia o Authorization por fetch/XHR.
    sendError(
        401,
        "senha administrativa invalida"
    );

    logs.warning(
        "Acesso administrativo negado em "
        + server.uri()
    );

    return false;
}

void WebServerService::scheduleRestart(
    uint32_t delayMs
)
{
    restartRequested = true;
    restartAtMs = millis() + delayMs;
}

void WebServerService::registerSystemRoutes()
{
    server.on(
        "/api/storage",
        HTTP_GET,
        [this]() {
            sendJson(200, storage.infoJson());
        }
    );

    server.on(
        "/api/logs/stats",
        HTTP_GET,
        [this]() {
            sendJson(200, logs.statsJson());
        }
    );

    server.on(
        "/api/logs/clear",
        HTTP_POST,
        [this]() {
            if (!requireAdmin()) {
                return;
            }

            if (!logs.clear()) {
                sendError(500, "falha ao limpar logs");
                return;
            }

            sendJson(200, "{\"status\":\"cleared\"}");
        }
    );

    // Permite ajustar o relogio a partir do navegador quando nao ha
    // NTP (ex.: ESP em modo AP, sem internet). Ignorado se ja sincronizado.
    server.on(
        "/api/time",
        HTTP_POST,
        [this]() {
            if (!server.hasArg("epoch")) {
                sendError(422, "epoch is required");
                return;
            }

            if (time.isSynchronized()) {
                sendJson(200, "{\"status\":\"already_synchronized\"}");
                return;
            }

            const long epoch =
                server.arg("epoch").toInt();

            if (epoch < 1700000000L) {
                sendError(422, "invalid epoch");
                return;
            }

            if (!time.setManualEpoch(static_cast<time_t>(epoch))) {
                sendError(500, "failed to set clock");
                return;
            }

            logs.info("Relogio ajustado pelo navegador (sem NTP)");

            sendJson(200, "{\"status\":\"time_set\"}");
        }
    );

    server.on(
        "/api/system/restart",
        HTTP_POST,
        [this]() {
            if (!requireAdmin()) {
                return;
            }

            logs.info("Reinicio solicitado via Web");

            sendJson(202, "{\"status\":\"restarting\"}");

            scheduleRestart(1000);
        }
    );

    server.on(
        "/api/config/reset",
        HTTP_POST,
        [this]() {
            if (!requireAdmin()) {
                return;
            }

            config.factoryReset();

            logs.warning(
                "Reset de fabrica: configuracoes NVS apagadas; reiniciando"
            );

            sendJson(202, "{\"status\":\"factory_reset\",\"restart\":true}");

            scheduleRestart(1000);
        }
    );
}

void WebServerService::registerActuatorRoutes()
{
    server.on(
        "/api/actuators",
        HTTP_GET,
        [this]() {
            sendJson(200, actuators.statusJson());
        }
    );

    server.on(
        "/api/actuators/mode",
        HTTP_POST,
        [this]() {
            const String mode =
                server.arg("mode");

            if (mode != "auto" && mode != "manual") {
                sendError(422, "mode must be auto or manual");
                return;
            }

            if (!actuators.setAutoMode(mode == "auto")) {
                sendError(500, "failed to save mode");
                return;
            }

            sendJson(200, actuators.statusJson());
        }
    );

    server.on(
        "/api/config/actuators",
        HTTP_POST,
        [this]() {
            ActuatorSettings settings =
                config.actuatorSettings();

            auto readFloat = [this](const char* name, float& target) {
                if (server.hasArg(name)) {
                    target = server.arg(name).toFloat();
                }
            };

            auto readInt = [this](const char* name, int& target) {
                if (server.hasArg(name)) {
                    target = server.arg(name).toInt();
                }
            };

            readFloat("fan_temp_on", settings.fanTempOn);
            readFloat("fan_temp_off", settings.fanTempOff);
            readFloat("exhaust_humidity_on", settings.exhaustHumidityOn);
            readFloat("exhaust_humidity_off", settings.exhaustHumidityOff);
            readInt("exhaust_aqi_on", settings.exhaustAqiOn);
            readInt("exhaust_aqi_off", settings.exhaustAqiOff);

            if (server.hasArg("auto_mode")) {
                settings.autoMode =
                    server.arg("auto_mode") == "1" ||
                    server.arg("auto_mode") == "true";
            }

            String error;

            if (!config.saveActuatorSettings(settings, error)) {
                sendError(422, error);
                return;
            }

            actuators.reloadSettings();

            logs.info(
                "Limites dos atuadores atualizados: fan "
                + String(settings.fanTempOn, 1) + "/"
                + String(settings.fanTempOff, 1) + " C, exaustor umid "
                + String(settings.exhaustHumidityOn, 0) + "/"
                + String(settings.exhaustHumidityOff, 0) + "%, AQI "
                + String(settings.exhaustAqiOn) + "/"
                + String(settings.exhaustAqiOff)
            );

            sendJson(200, actuators.statusJson());
        }
    );
}

void WebServerService::registerOtaRoutes()
{
    server.on(
        "/api/ota/status",
        HTTP_GET,
        [this]() {
            sendJson(200, ota.statusJson());
        }
    );

    server.on(
        "/api/ota",
        HTTP_POST,
        // Handler final: chamado depois que todo o arquivo foi recebido.
        [this]() {
            if (otaUploadRejected) {
                otaUploadRejected = false;
                requireAdmin();
                return;
            }

            if (!otaRefusal.isEmpty()) {
                sendError(409, otaRefusal);
                otaRefusal = "";
                return;
            }

            if (!ota.isComplete()) {
                sendError(
                    500,
                    "ota failed: " + ota.lastError()
                );
                return;
            }

            sendJson(
                200,
                "{\"status\":\"updated\",\"restart\":true}"
            );

            scheduleRestart(1500);
        },
        // Handler de upload: chamado a cada bloco do multipart.
        [this]() {
            HTTPUpload& upload =
                server.upload();

            switch (upload.status) {
                case UPLOAD_FILE_START: {
                    otaUploadRejected =
                        !server.authenticate(
                            EcoSenseConfig::ADMIN_USERNAME,
                            config.adminPassword().c_str()
                        );

                    if (otaUploadRejected) {
                        return;
                    }

                    // Nao deixa este envio escrever na sessao de outro.
                    otaRefusal =
                        ota.inProgress()
                            ? "outra atualizacao em andamento"
                            : "";

                    if (!otaRefusal.isEmpty()) {
                        return;
                    }

                    const size_t size =
                        server.hasArg("size")
                            ? static_cast<size_t>(server.arg("size").toInt())
                            : 0;

                    ota.beginUpdate(
                        size,
                        server.arg("md5")
                    );
                    break;
                }

                case UPLOAD_FILE_WRITE:
                    if (!otaUploadRejected && otaRefusal.isEmpty()) {
                        ota.writeChunk(
                            upload.buf,
                            upload.currentSize
                        );
                    }
                    break;

                case UPLOAD_FILE_END:
                    if (!otaUploadRejected && otaRefusal.isEmpty()) {
                        ota.finishUpdate();
                    }
                    break;

                case UPLOAD_FILE_ABORTED:
                    if (!otaUploadRejected && otaRefusal.isEmpty()) {
                        ota.abortUpdate("upload abortado pelo cliente");
                    }
                    break;
            }
        }
    );

    // Envio em blocos, usado pela interface: cada bloco e uma requisicao
    // curta. Se a conexao cair, o navegador consulta /api/ota/status e
    // continua a partir de received_bytes.
    server.on(
        "/api/ota/chunk",
        HTTP_POST,
        [this]() {
            if (otaUploadRejected) {
                otaUploadRejected = false;
                requireAdmin();
                return;
            }

            if (!otaRefusal.isEmpty()) {
                sendError(409, otaRefusal);
                otaRefusal = "";
                return;
            }

            if (ota.allBytesReceived()) {
                ota.finishUpdate();
            }

            if (ota.hasError()) {
                sendError(500, "ota failed: " + ota.lastError());
                return;
            }

            const bool complete = ota.isComplete();

            sendJson(200, ota.statusJson());

            if (complete) {
                scheduleRestart(3000);
            }
        },
        [this]() {
            HTTPUpload& upload =
                server.upload();

            if (upload.status == UPLOAD_FILE_START) {
                otaRefusal = "";
                otaUploadRejected =
                    !server.authenticate(
                        EcoSenseConfig::ADMIN_USERNAME,
                        config.adminPassword().c_str()
                    );

                if (!otaUploadRejected) {
                    ota.prepareChunk(
                        server.arg("session"),
                        strtoul(server.arg("offset").c_str(), nullptr, 10),
                        strtoul(server.arg("size").c_str(), nullptr, 10),
                        server.arg("md5"),
                        otaRefusal
                    );
                }
            } else if (
                upload.status == UPLOAD_FILE_WRITE &&
                !otaUploadRejected &&
                otaRefusal.isEmpty()
            ) {
                ota.writeChunk(upload.buf, upload.currentSize);
            } else if (
                upload.status == UPLOAD_FILE_ABORTED &&
                ota.allBytesReceived()
            ) {
                // Ultimo bloco ja gravado por inteiro, mas a conexao caiu
                // antes da resposta: conclui assim mesmo.
                if (ota.finishUpdate()) {
                    scheduleRestart(5000);
                }
            }
        }
    );
}
