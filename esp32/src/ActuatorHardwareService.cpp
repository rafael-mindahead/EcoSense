#include "ActuatorHardwareService.h"

#include <ArduinoJson.h>

#include "AppConfig.h"

ActuatorHardwareService::ActuatorHardwareService(
    ConfigService& config,
    LogService& logs
) :
    config(config),
    logs(logs)
{
    fan.name = "fan";
    fan.pin = EcoSenseConfig::FAN_DRIVER_PIN;

    exhaust.name = "exhaust";
    exhaust.pin = EcoSenseConfig::EXHAUST_DRIVER_PIN;
}

void ActuatorHardwareService::begin()
{
    mutex = xSemaphoreCreateMutex();

    // Nivel definido ANTES de pinMode para evitar pulso no boot.
    writeDriver(fan.pin, false);
    writeDriver(exhaust.pin, false);

    pinMode(fan.pin, OUTPUT);
    pinMode(exhaust.pin, OUTPUT);

    settings = config.actuatorSettings();

    if (!settings.autoMode) {
        // Em modo manual, restaura o ultimo estado comandado.
        const bool fanSaved = config.savedFanState();
        const bool exhaustSaved = config.savedExhaustState();

        if (lock()) {
            applyUnlocked(fan, fanSaved, "restore");
            applyUnlocked(exhaust, exhaustSaved, "restore");
            unlock();
        }
    }

    logs.info(
        String("Atuadores iniciados: modo ")
        + (settings.autoMode ? "automatico" : "manual")
        + ", fan=" + (fan.on ? "ON" : "OFF")
        + ", exhaust=" + (exhaust.on ? "ON" : "OFF")
        + " (GPIO " + String(fan.pin)
        + "/" + String(exhaust.pin) + ")"
    );
}

bool ActuatorHardwareService::lock() const
{
    return
        mutex != nullptr &&
        xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(500)
        ) == pdTRUE;
}

void ActuatorHardwareService::unlock() const
{
    xSemaphoreGive(mutex);
}

bool ActuatorHardwareService::execute(
    const String& actuator,
    const String& command,
    const String& source,
    String& error
)
{
    String normalizedCommand = command;
    normalizedCommand.trim();
    normalizedCommand.toUpperCase();

    String normalizedActuator = actuator;
    normalizedActuator.trim();
    normalizedActuator.toLowerCase();

    if (
        normalizedCommand != "ON" &&
        normalizedCommand != "OFF"
    ) {
        error = "command must be ON or OFF";
        return false;
    }

    if (
        normalizedActuator != "fan" &&
        normalizedActuator != "exhaust"
    ) {
        error = "invalid actuator";
        return false;
    }

    if (!lock()) {
        error = "actuator busy";
        return false;
    }

    if (settings.autoMode) {
        unlock();
        error = "modo automatico ativo; mude para manual para comandar";
        return false;
    }

    Channel& channel =
        normalizedActuator == "fan"
            ? fan
            : exhaust;

    const bool changed =
        applyUnlocked(
            channel,
            normalizedCommand == "ON",
            source
        );

    const bool fanState = fan.on;
    const bool exhaustState = exhaust.on;

    unlock();

    if (changed) {
        config.saveActuatorStates(fanState, exhaustState);
    }

    return true;
}

void ActuatorHardwareService::evaluateAutomatic(
    const SensorSample& sample
)
{
    if (!lock()) {
        return;
    }

    if (!settings.autoMode) {
        unlock();
        return;
    }

    bool changed = false;

    // Ventilador: temperatura (DHT22). Sem leitura valida, mantem o
    // estado atual (nao liga/desliga com base em dado invalido).
    if (sample.dhtValid) {
        if (
            !fan.on &&
            sample.temperature >= settings.fanTempOn
        ) {
            changed |= applyUnlocked(
                fan, true,
                "auto: temp " + String(sample.temperature, 1) + " C"
            );
        } else if (
            fan.on &&
            sample.temperature <= settings.fanTempOff
        ) {
            changed |= applyUnlocked(
                fan, false,
                "auto: temp " + String(sample.temperature, 1) + " C"
            );
        }
    }

    // Exaustor: AQI do ENS160 (1..5) e/ou umidade do DHT22.
    // Cada sensor mantem seu proprio pedido, com histerese. Leitura
    // invalida nao altera o pedido daquele sensor.
    if (sample.ens160Valid) {
        if (sample.airQuality >= settings.exhaustAqiOn) {
            exhaustByAqi = true;
        } else if (sample.airQuality <= settings.exhaustAqiOff) {
            exhaustByAqi = false;
        }
    }

    if (sample.dhtValid) {
        if (sample.humidity >= settings.exhaustHumidityOn) {
            exhaustByHumidity = true;
        } else if (sample.humidity <= settings.exhaustHumidityOff) {
            exhaustByHumidity = false;
        }
    }

    const bool exhaustWanted =
        exhaustByAqi || exhaustByHumidity;

    String reason =
        "auto: umid " + String(sample.humidity, 0) + "%"
        + " aqi "
        + (sample.ens160Valid ? String(sample.airQuality) : String("n/d"));

    if (exhaust.on != exhaustWanted) {
        changed |= applyUnlocked(exhaust, exhaustWanted, reason);
    }

    const bool fanState = fan.on;
    const bool exhaustState = exhaust.on;

    unlock();

    if (changed) {
        config.saveActuatorStates(fanState, exhaustState);
    }
}

bool ActuatorHardwareService::setAutoMode(bool enabled)
{
    ActuatorSettings updated =
        config.actuatorSettings();

    updated.autoMode = enabled;

    String error;

    if (!config.saveActuatorSettings(updated, error)) {
        logs.warning("Falha ao salvar modo dos atuadores: " + error);
        return false;
    }

    reloadSettings();

    logs.info(
        String("Modo dos atuadores alterado para ")
        + (enabled ? "automatico" : "manual")
    );

    return true;
}

void ActuatorHardwareService::reloadSettings()
{
    const ActuatorSettings loaded =
        config.actuatorSettings();

    if (lock()) {
        if (loaded.autoMode && !settings.autoMode) {
            // Ao entrar no automatico, parte do estado atual.
            exhaustByAqi = false;
            exhaustByHumidity = exhaust.on;
        }

        settings = loaded;
        unlock();
    }
}

bool ActuatorHardwareService::applyUnlocked(
    Channel& channel,
    bool on,
    const String& source
)
{
    if (channel.on == on && source != "restore") {
        return false;
    }

    const uint32_t now = millis();

    if (channel.on && !on) {
        channel.accumulatedOnMs +=
            now - channel.onSinceMs;
    }

    if (!channel.on && on) {
        channel.onSinceMs = now;
    }

    const bool changed = channel.on != on;

    channel.on = on;
    writeDriver(channel.pin, on);

    if (changed) {
        channel.switchCount++;
        channel.lastChangeEpoch = time(nullptr);
        channel.lastSource = source;

        logs.info(
            String("Atuador ") + channel.name
            + " -> " + (on ? "ON" : "OFF")
            + " (origem: " + source + ")"
        );
    }

    return changed;
}

void ActuatorHardwareService::writeDriver(
    uint8_t pin,
    bool on
)
{
    const uint8_t level =
        (on == EcoSenseConfig::ACTUATOR_DRIVER_ACTIVE_HIGH)
            ? HIGH
            : LOW;

    digitalWrite(pin, level);
}

uint64_t ActuatorHardwareService::onTimeMs(
    const Channel& channel
) const
{
    return
        channel.accumulatedOnMs +
        (channel.on ? millis() - channel.onSinceMs : 0);
}

bool ActuatorHardwareService::autoMode() const
{
    return settings.autoMode;
}

bool ActuatorHardwareService::fanOn() const
{
    return fan.on;
}

bool ActuatorHardwareService::exhaustOn() const
{
    return exhaust.on;
}

String ActuatorHardwareService::statusJson() const
{
    JsonDocument document;

    if (!lock()) {
        return "{\"error\":\"actuator busy\"}";
    }

    document["mode"] =
        settings.autoMode ? "auto" : "manual";

    const Channel* channels[] = { &fan, &exhaust };

    for (const Channel* channel : channels) {
        JsonObject item =
            document[channel->name].to<JsonObject>();

        item["on"] = channel->on;
        item["gpio"] = channel->pin;
        item["gpio_level"] =
            digitalRead(channel->pin) == HIGH ? "HIGH" : "LOW";
        item["switch_count"] = channel->switchCount;
        item["on_time_s"] =
            static_cast<uint32_t>(onTimeMs(*channel) / 1000);
        item["last_change_epoch"] =
            static_cast<long>(channel->lastChangeEpoch);
        item["last_source"] = channel->lastSource;
    }

    JsonObject limits =
        document["limits"].to<JsonObject>();

    limits["fan_temp_on"] = settings.fanTempOn;
    limits["fan_temp_off"] = settings.fanTempOff;
    limits["exhaust_humidity_on"] = settings.exhaustHumidityOn;
    limits["exhaust_humidity_off"] = settings.exhaustHumidityOff;
    limits["exhaust_aqi_on"] = settings.exhaustAqiOn;
    limits["exhaust_aqi_off"] = settings.exhaustAqiOff;

    unlock();

    String json;
    serializeJson(document, json);
    return json;
}
