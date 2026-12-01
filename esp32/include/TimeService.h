#pragma once

#include <Arduino.h>

#include "WifiService.h"

class TimeService
{
public:
    explicit TimeService(
        WifiService& wifi
    );

    void tick();

    bool isSynchronized() const;
    String timestamp() const;
    time_t epoch() const;

    // Ajuste manual (ex.: horario enviado pelo navegador quando nao ha
    // NTP). O NTP, se ficar disponivel depois, sobrescreve este valor.
    bool setManualEpoch(time_t epoch);

    const char* source() const;

private:
    WifiService& wifi;
    bool configured = false;
    bool manuallySet = false;
};
