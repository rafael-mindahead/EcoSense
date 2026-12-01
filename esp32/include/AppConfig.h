#pragma once

#include <Arduino.h>

namespace EcoSenseConfig {

constexpr uint8_t DEVICE_ID = 1;

constexpr uint16_t HTTP_PORT = 80;
constexpr uint16_t MQTT_PORT = 1883;

constexpr uint8_t DHT_PIN = 4;
constexpr uint8_t DHT_TYPE = 22;
constexpr uint8_t LDR_PIN = 22;
constexpr uint8_t ENS160_SDA_PIN = 32;
constexpr uint8_t ENS160_SCL_PIN = 33;

constexpr uint8_t FAN_DRIVER_PIN = 19;
constexpr uint8_t EXHAUST_DRIVER_PIN = 21;
constexpr bool ACTUATOR_DRIVER_ACTIVE_HIGH = true;

constexpr uint8_t INTERRUPT_PIN = 0;

#ifdef ECOSENSE_SIMULATION
// Simulacao (Wokwi): leituras mais frequentes para ver o grafico encher.
constexpr uint32_t DEFAULT_SENSOR_INTERVAL_MS = 5000;
#else
constexpr uint32_t DEFAULT_SENSOR_INTERVAL_MS = 30000;
#endif
constexpr uint32_t MIN_SENSOR_INTERVAL_MS = 5000;
constexpr uint32_t MAX_SENSOR_INTERVAL_MS = 3600000;

constexpr uint32_t MQTT_RECONNECT_INTERVAL_MS = 5000;
constexpr uint32_t WIFI_RECONNECT_INTERVAL_MS = 10000;
constexpr uint32_t WIFI_AP_FALLBACK_MS = 15000;

// Logs persistentes em LittleFS com rotacao por tamanho:
// arquivo atual + 1 arquivo rotacionado (~2 x 48 KB, aprox. 1000+ linhas).
constexpr size_t MAX_LOG_FILE_BYTES = 48 * 1024;
// A poda copia 3/4 do historico antes de apagar o original, entao a
// particao (896 KB) precisa comportar 1,75x este valor + ~96 KB de logs.
constexpr size_t MAX_HISTORY_FILE_BYTES = 400000;

// Rede / OTA
constexpr char MDNS_HOSTNAME[] = "ecosense";
constexpr uint16_t ARDUINO_OTA_PORT = 3232;
constexpr uint32_t OTA_IDLE_TIMEOUT_MS = 120000;
constexpr char ADMIN_USERNAME[] = "admin";

// Controle automatico dos atuadores (valores padrao, sobrescritos via NVS)
#ifdef ECOSENSE_SIMULATION
constexpr bool DEFAULT_ACTUATOR_AUTO_MODE = true;
#else
constexpr bool DEFAULT_ACTUATOR_AUTO_MODE = false;
#endif
constexpr float DEFAULT_FAN_TEMP_ON_C = 28.0f;
constexpr float DEFAULT_FAN_TEMP_OFF_C = 26.0f;
constexpr float DEFAULT_EXHAUST_HUMIDITY_ON = 75.0f;
constexpr float DEFAULT_EXHAUST_HUMIDITY_OFF = 65.0f;
constexpr int DEFAULT_EXHAUST_AQI_ON = 4;
constexpr int DEFAULT_EXHAUST_AQI_OFF = 2;

constexpr char TELEMETRY_TOPIC[] =
    "ecosense/device/1/telemetry";

constexpr char COMMAND_FAN_TOPIC[] =
    "ecosense/device/1/commands/fan";

constexpr char COMMAND_EXHAUST_TOPIC[] =
    "ecosense/device/1/commands/exhaust";

constexpr char COMMAND_ACK_TOPIC[] =
    "ecosense/device/1/commands/ack";

constexpr char SETUP_AP_SSID[] =
    "EcoSense-Setup";

constexpr char PROJECT_VERSION[] =
    "2.1.0-esp-server";

}
