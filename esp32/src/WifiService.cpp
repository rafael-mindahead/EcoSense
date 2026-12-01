#include "WifiService.h"

#include "AppConfig.h"
#include "secrets.h"

#ifndef ECOSENSE_AP_PASSWORD
#define ECOSENSE_AP_PASSWORD "ecosense123"
#endif

WifiService::WifiService(
    ConfigService& config
) :
    config(config)
{
}

void WifiService::begin()
{
    WiFi.mode(WIFI_AP_STA);

    startedAt = millis();
    stationAnnounced = false;

    startStation();
}

void WifiService::startStation()
{
    const String configuredSsid =
        config.wifiSsid();

    if (configuredSsid.isEmpty()) {
        startAccessPoint();
        return;
    }

#ifdef ECOSENSE_SIMULATION
    // No Wokwi, informar o canal 6 acelera a conexao ao Wokwi-GUEST.
    WiFi.begin(
        configuredSsid.c_str(),
        config.wifiPassword().c_str(),
        6
    );
#else
    WiFi.begin(
        configuredSsid.c_str(),
        config.wifiPassword().c_str()
    );
#endif

    lastReconnectAttempt =
        millis();
}

void WifiService::startAccessPoint()
{
    if (accessPointActive) {
        return;
    }

    accessPointActive =
        WiFi.softAP(
            EcoSenseConfig::SETUP_AP_SSID,
            ECOSENSE_AP_PASSWORD
        );

    if (accessPointActive) {
        Serial.print("EcoSense AP ativo em: http://");
        Serial.println(WiFi.softAPIP());
    }
}

void WifiService::tick()
{
    const uint32_t now =
        millis();

    if (
        reconfigurePending &&
        static_cast<int32_t>(
            now - reconfigureAtMs
        ) >= 0
    ) {
        reconfigurePending = false;

        WiFi.disconnect(
            false,
            false
        );

        startedAt = now;

        startStation();

        return;
    }

    if (
        WiFi.status() ==
        WL_CONNECTED
    ) {
        if (!stationAnnounced) {
            stationAnnounced = true;
            Serial.print("EcoSense conectado em: http://");
            Serial.println(WiFi.localIP());
        }

        return;
    }

    stationAnnounced = false;

    if (
        !accessPointActive &&
        now - startedAt >=
            EcoSenseConfig::
                WIFI_AP_FALLBACK_MS
    ) {
        startAccessPoint();
    }

    if (
        now - lastReconnectAttempt <
        EcoSenseConfig::
            WIFI_RECONNECT_INTERVAL_MS
    ) {
        return;
    }

    lastReconnectAttempt = now;

    WiFi.reconnect();
}

bool WifiService::isConnected() const
{
    return
        WiFi.status() ==
        WL_CONNECTED;
}

bool WifiService::isAccessPointActive() const
{
    return accessPointActive;
}

int32_t WifiService::rssi() const
{
    if (!isConnected()) {
        return 0;
    }

    return WiFi.RSSI();
}

String WifiService::stationIp() const
{
    if (!isConnected()) {
        return "";
    }

    return
        WiFi.localIP()
            .toString();
}

String WifiService::accessPointIp() const
{
    if (!accessPointActive) {
        return "";
    }

    return
        WiFi.softAPIP()
            .toString();
}

String WifiService::ssid() const
{
    if (!isConnected()) {
        return
            config.wifiSsid();
    }

    return WiFi.SSID();
}

void WifiService::reconfigure(
    const String& ssid,
    const String& password
)
{
    config.saveWifi(
        ssid,
        password
    );

    reconfigurePending =
        true;

    reconfigureAtMs =
        millis() + 1000;
}
