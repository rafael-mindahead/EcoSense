#pragma once

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "ConfigService.h"
#include "LogService.h"
#include "SensorService.h"

// Controle dos dois coolers 12 V via drivers MOSFET D4184.
// Os GPIOs entregam apenas o sinal logico (3,3 V) ao modulo D4184.
//
// Modos:
//  - manual: comandos ON/OFF vindos da Web (/api/actuator) ou MQTT;
//  - automatico: a SensorTask chama evaluateAutomatic() a cada leitura
//    e os atuadores seguem os limites (com histerese) salvos em NVS.
//
// Estados e modo sao persistidos em NVS e restaurados no boot.
class ActuatorHardwareService
{
public:
    ActuatorHardwareService(
        ConfigService& config,
        LogService& logs
    );

    void begin();

    // Comando manual. Retorna false com erro se o modo automatico
    // estiver ativo ou se o comando for invalido.
    bool execute(
        const String& actuator,
        const String& command,
        const String& source,
        String& error
    );

    void evaluateAutomatic(
        const SensorSample& sample
    );

    bool setAutoMode(bool enabled);
    void reloadSettings();

    bool autoMode() const;
    bool fanOn() const;
    bool exhaustOn() const;

    String statusJson() const;

private:
    struct Channel
    {
        const char* name;
        uint8_t pin;
        bool on = false;
        uint32_t switchCount = 0;
        uint32_t onSinceMs = 0;
        uint64_t accumulatedOnMs = 0;
        time_t lastChangeEpoch = 0;
        String lastSource = "boot";
    };

    ConfigService& config;
    LogService& logs;

    ActuatorSettings settings;

    Channel fan;
    Channel exhaust;

    bool exhaustByAqi = false;
    bool exhaustByHumidity = false;

    mutable SemaphoreHandle_t mutex =
        nullptr;

    bool lock() const;
    void unlock() const;

    // Deve ser chamado com o mutex adquirido. Retorna true se mudou.
    bool applyUnlocked(
        Channel& channel,
        bool on,
        const String& source
    );

    void writeDriver(
        uint8_t pin,
        bool on
    );

    uint64_t onTimeMs(
        const Channel& channel
    ) const;
};
