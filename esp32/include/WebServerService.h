#pragma once

#include <Arduino.h>
#include <WebServer.h>

#include "ActuatorHardwareService.h"
#include "ConfigService.h"
#include "EnergyService.h"
#include "HistoryService.h"
#include "LogService.h"
#include "MqttDeviceService.h"
#include "OtaService.h"
#include "PerformanceService.h"
#include "SensorService.h"
#include "StorageService.h"
#include "TimeService.h"
#include "WifiService.h"

class WebServerService
{
public:
    WebServerService(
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
    );

    void begin();
    void tick();

private:
    ConfigService& config;
    WifiService& wifi;
    TimeService& time;
    SensorService& sensors;
    HistoryService& history;
    LogService& logs;
    PerformanceService& performance;
    ActuatorHardwareService& actuators;
    MqttDeviceService& mqtt;
    EnergyService& energy;
    OtaService& ota;
    StorageService& storage;

    WebServer server;

    // true quando o upload OTA foi recusado (sem autenticacao).
    bool otaUploadRejected = false;

    // Motivo da recusa de um envio OTA autenticado (vazio = aceito).
    String otaRefusal;

    bool restartRequested = false;
    uint32_t restartAtMs = 0;

    void registerRoutes();
    void registerSystemRoutes();
    void registerActuatorRoutes();
    void registerOtaRoutes();

    // Valida HTTP Basic (admin + ECOSENSE_ADMIN_PASSWORD).
    // Envia 401 e retorna false se invalido.
    bool requireAdmin();

    void scheduleRestart(uint32_t delayMs);
    bool serveEmbeddedAsset(const String& route);

    void sendJson(
        int status,
        const String& json
    );

    void sendError(
        int status,
        const String& message
    );

    String latestSensorJson() const;
    String statusJson() const;
    String i2cScanJson() const;
};
