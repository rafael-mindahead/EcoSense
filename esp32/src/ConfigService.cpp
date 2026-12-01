#include "ConfigService.h"

#include <ArduinoJson.h>

#include "AppConfig.h"
#include "secrets.h"

#ifdef ECOSENSE_SIMULATION
// Rede virtual do simulador Wokwi (sem senha).
#undef WIFI_SSID
#define WIFI_SSID "Wokwi-GUEST"
#undef WIFI_PASSWORD
#define WIFI_PASSWORD ""
#endif

#ifndef ECOSENSE_ADMIN_PASSWORD
#define ECOSENSE_ADMIN_PASSWORD "ecosense-admin"
#endif

namespace {
constexpr char DEFAULT_ADMIN_PASSWORD[] = "ecosense-admin";

// Chaves NVS (max. 15 caracteres cada)
constexpr char KEY_WIFI_SSID[] = "wifi_ssid";
constexpr char KEY_WIFI_PASS[] = "wifi_pass";
constexpr char KEY_MQTT_HOST[] = "mqtt_host";
constexpr char KEY_SENSOR_MS[] = "sensor_ms";
constexpr char KEY_BOOT_COUNT[] = "boot_count";
constexpr char KEY_AUTO_MODE[] = "act_auto";
constexpr char KEY_FAN_T_ON[] = "fan_t_on";
constexpr char KEY_FAN_T_OFF[] = "fan_t_off";
constexpr char KEY_EXH_H_ON[] = "exh_h_on";
constexpr char KEY_EXH_H_OFF[] = "exh_h_off";
constexpr char KEY_EXH_AQ_ON[] = "exh_aq_on";
constexpr char KEY_EXH_AQ_OFF[] = "exh_aq_off";
constexpr char KEY_FAN_STATE[] = "fan_state";
constexpr char KEY_EXH_STATE[] = "exh_state";
}

void ConfigService::begin()
{
    mutex = xSemaphoreCreateMutex();

    preferences.begin(
        "ecosense",
        false
    );
}

bool ConfigService::lock() const
{
    return
        mutex != nullptr &&
        xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(1000)
        ) == pdTRUE;
}

void ConfigService::unlock() const
{
    xSemaphoreGive(mutex);
}

String ConfigService::wifiSsid() const
{
    if (!lock()) {
        return String(WIFI_SSID);
    }

    const String value =
        preferences.isKey(KEY_WIFI_SSID)
            ? preferences.getString(KEY_WIFI_SSID, WIFI_SSID)
            : String(WIFI_SSID);

    unlock();
    return value;
}

String ConfigService::wifiPassword() const
{
    if (!lock()) {
        return String(WIFI_PASSWORD);
    }

    const String value =
        preferences.isKey(KEY_WIFI_PASS)
            ? preferences.getString(KEY_WIFI_PASS, WIFI_PASSWORD)
            : String(WIFI_PASSWORD);

    unlock();
    return value;
}

String ConfigService::mqttHost() const
{
    if (!lock()) {
        return String(MQTT_HOST);
    }

    const String value =
        preferences.isKey(KEY_MQTT_HOST)
            ? preferences.getString(KEY_MQTT_HOST, MQTT_HOST)
            : String(MQTT_HOST);

    unlock();
    return value;
}

uint32_t ConfigService::sensorIntervalMs() const
{
    uint32_t value =
        EcoSenseConfig::DEFAULT_SENSOR_INTERVAL_MS;

    if (lock()) {
        value = preferences.getUInt(
            KEY_SENSOR_MS,
            EcoSenseConfig::DEFAULT_SENSOR_INTERVAL_MS
        );
        unlock();
    }

    return constrain(
        value,
        EcoSenseConfig::MIN_SENSOR_INTERVAL_MS,
        EcoSenseConfig::MAX_SENSOR_INTERVAL_MS
    );
}

String ConfigService::adminPassword() const
{
    return String(ECOSENSE_ADMIN_PASSWORD);
}

bool ConfigService::usingDefaultAdminPassword() const
{
    return adminPassword() == DEFAULT_ADMIN_PASSWORD;
}

uint32_t ConfigService::bootCount() const
{
    uint32_t value = 0;

    if (lock()) {
        value = preferences.getUInt(KEY_BOOT_COUNT, 0);
        unlock();
    }

    return value;
}

uint32_t ConfigService::incrementBootCount()
{
    uint32_t value = 0;

    if (lock()) {
        value =
            preferences.getUInt(KEY_BOOT_COUNT, 0) + 1;
        preferences.putUInt(KEY_BOOT_COUNT, value);
        unlock();
    }

    return value;
}

ActuatorSettings ConfigService::actuatorSettings() const
{
    ActuatorSettings settings;

    settings.fanTempOn =
        EcoSenseConfig::DEFAULT_FAN_TEMP_ON_C;
    settings.fanTempOff =
        EcoSenseConfig::DEFAULT_FAN_TEMP_OFF_C;
    settings.exhaustHumidityOn =
        EcoSenseConfig::DEFAULT_EXHAUST_HUMIDITY_ON;
    settings.exhaustHumidityOff =
        EcoSenseConfig::DEFAULT_EXHAUST_HUMIDITY_OFF;
    settings.exhaustAqiOn =
        EcoSenseConfig::DEFAULT_EXHAUST_AQI_ON;
    settings.exhaustAqiOff =
        EcoSenseConfig::DEFAULT_EXHAUST_AQI_OFF;

    if (!lock()) {
        return settings;
    }

    settings.autoMode =
        preferences.getBool(
            KEY_AUTO_MODE,
            EcoSenseConfig::DEFAULT_ACTUATOR_AUTO_MODE
        );
    settings.fanTempOn =
        preferences.getFloat(KEY_FAN_T_ON, settings.fanTempOn);
    settings.fanTempOff =
        preferences.getFloat(KEY_FAN_T_OFF, settings.fanTempOff);
    settings.exhaustHumidityOn =
        preferences.getFloat(KEY_EXH_H_ON, settings.exhaustHumidityOn);
    settings.exhaustHumidityOff =
        preferences.getFloat(KEY_EXH_H_OFF, settings.exhaustHumidityOff);
    settings.exhaustAqiOn =
        preferences.getInt(KEY_EXH_AQ_ON, settings.exhaustAqiOn);
    settings.exhaustAqiOff =
        preferences.getInt(KEY_EXH_AQ_OFF, settings.exhaustAqiOff);

    unlock();
    return settings;
}

bool ConfigService::saveActuatorSettings(
    const ActuatorSettings& settings,
    String& error
)
{
    // Histerese: o limite de desligar precisa ser menor que o de ligar,
    // senao o atuador ficaria oscilando (liga/desliga) a cada leitura.
    if (
        !(settings.fanTempOff < settings.fanTempOn) ||
        !(settings.fanTempOff >= -10) ||
        !(settings.fanTempOn <= 80)
    ) {
        error = "fan: temp_off deve ser menor que temp_on (faixa -10..80 C)";
        return false;
    }

    if (
        !(settings.exhaustHumidityOff < settings.exhaustHumidityOn) ||
        !(settings.exhaustHumidityOn <= 100) ||
        !(settings.exhaustHumidityOff >= 0)
    ) {
        error = "exhaust: humidity_off deve ser menor que humidity_on (0..100 %)";
        return false;
    }

    if (
        settings.exhaustAqiOff >= settings.exhaustAqiOn ||
        settings.exhaustAqiOn > 5 ||
        settings.exhaustAqiOff < 1
    ) {
        error = "exhaust: aqi_off deve ser menor que aqi_on (AQI 1..5)";
        return false;
    }

    if (!lock()) {
        error = "configuracao ocupada";
        return false;
    }

    preferences.putBool(KEY_AUTO_MODE, settings.autoMode);
    preferences.putFloat(KEY_FAN_T_ON, settings.fanTempOn);
    preferences.putFloat(KEY_FAN_T_OFF, settings.fanTempOff);
    preferences.putFloat(KEY_EXH_H_ON, settings.exhaustHumidityOn);
    preferences.putFloat(KEY_EXH_H_OFF, settings.exhaustHumidityOff);
    preferences.putInt(KEY_EXH_AQ_ON, settings.exhaustAqiOn);
    preferences.putInt(KEY_EXH_AQ_OFF, settings.exhaustAqiOff);

    unlock();
    return true;
}

void ConfigService::saveActuatorStates(
    bool fanOn,
    bool exhaustOn
)
{
    if (!lock()) {
        return;
    }

    // Chamado apenas quando algum estado muda (ver ActuatorHardwareService).
    preferences.putBool(KEY_FAN_STATE, fanOn);
    preferences.putBool(KEY_EXH_STATE, exhaustOn);

    unlock();
}

bool ConfigService::savedFanState() const
{
    bool value = false;

    if (lock()) {
        value = preferences.getBool(KEY_FAN_STATE, false);
        unlock();
    }

    return value;
}

bool ConfigService::savedExhaustState() const
{
    bool value = false;

    if (lock()) {
        value = preferences.getBool(KEY_EXH_STATE, false);
        unlock();
    }

    return value;
}

void ConfigService::saveWifi(
    const String& ssid,
    const String& password
)
{
    if (!lock()) {
        return;
    }

    preferences.putString(KEY_WIFI_SSID, ssid);
    preferences.putString(KEY_WIFI_PASS, password);

    unlock();
}

void ConfigService::saveMqttHost(
    const String& host
)
{
    if (!lock()) {
        return;
    }

    preferences.putString(KEY_MQTT_HOST, host);

    unlock();
}

void ConfigService::saveSensorInterval(
    uint32_t intervalMs
)
{
    intervalMs = constrain(
        intervalMs,
        EcoSenseConfig::MIN_SENSOR_INTERVAL_MS,
        EcoSenseConfig::MAX_SENSOR_INTERVAL_MS
    );

    if (!lock()) {
        return;
    }

    preferences.putUInt(KEY_SENSOR_MS, intervalMs);

    unlock();
}

void ConfigService::factoryReset()
{
    if (!lock()) {
        return;
    }

    const uint32_t boots =
        preferences.getUInt(KEY_BOOT_COUNT, 0);

    preferences.clear();
    preferences.putUInt(KEY_BOOT_COUNT, boots);

    unlock();
}

String ConfigService::toJson() const
{
    const ActuatorSettings actuators =
        actuatorSettings();

    JsonDocument document;

    document["storage"] = "NVS (Preferences)";
    document["wifi_ssid"] = wifiSsid();
    document["mqtt_host"] = mqttHost();
    document["sensor_interval_ms"] = sensorIntervalMs();
    document["min_sensor_interval_ms"] =
        EcoSenseConfig::MIN_SENSOR_INTERVAL_MS;
    document["max_sensor_interval_ms"] =
        EcoSenseConfig::MAX_SENSOR_INTERVAL_MS;
    document["boot_count"] = bootCount();
    document["default_admin_password"] =
        usingDefaultAdminPassword();

    JsonObject act =
        document["actuators"].to<JsonObject>();

    act["auto_mode"] = actuators.autoMode;
    act["fan_temp_on"] = actuators.fanTempOn;
    act["fan_temp_off"] = actuators.fanTempOff;
    act["exhaust_humidity_on"] = actuators.exhaustHumidityOn;
    act["exhaust_humidity_off"] = actuators.exhaustHumidityOff;
    act["exhaust_aqi_on"] = actuators.exhaustAqiOn;
    act["exhaust_aqi_off"] = actuators.exhaustAqiOff;

    String json;
    serializeJson(document, json);
    return json;
}
