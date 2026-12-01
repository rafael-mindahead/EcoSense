#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

// Parametros do controle automatico dos atuadores.
struct ActuatorSettings
{
    bool autoMode = false;

    float fanTempOn = 0;
    float fanTempOff = 0;

    float exhaustHumidityOn = 0;
    float exhaustHumidityOff = 0;

    int exhaustAqiOn = 0;
    int exhaustAqiOff = 0;
};

// Todas as configuracoes do sistema ficam em NVS (Preferences,
// namespace "ecosense") e sobrevivem a reset, queda de energia e OTA.
// Valores de secrets.h / AppConfig.h sao usados apenas como padrao
// enquanto a chave correspondente nao existir na NVS.
class ConfigService
{
public:
    void begin();

    String wifiSsid() const;
    String wifiPassword() const;
    String mqttHost() const;
    uint32_t sensorIntervalMs() const;
    String adminPassword() const;
    bool usingDefaultAdminPassword() const;

    uint32_t bootCount() const;
    uint32_t incrementBootCount();

    ActuatorSettings actuatorSettings() const;

    bool saveActuatorSettings(
        const ActuatorSettings& settings,
        String& error
    );

    void saveActuatorStates(
        bool fanOn,
        bool exhaustOn
    );

    bool savedFanState() const;
    bool savedExhaustState() const;

    void saveWifi(
        const String& ssid,
        const String& password
    );

    void saveMqttHost(
        const String& host
    );

    void saveSensorInterval(
        uint32_t intervalMs
    );

    // Apaga todas as chaves da NVS do EcoSense (mantem boot_count).
    void factoryReset();

    // Snapshot sem senhas, para exibicao/exportacao.
    String toJson() const;

private:
    mutable Preferences preferences;

    mutable SemaphoreHandle_t mutex =
        nullptr;

    bool lock() const;
    void unlock() const;
};
