#pragma once

#define WIFI_SSID "YOUR_WIFI_NAME"
#define WIFI_PASSWORD "YOUR_WIFI_PASSWORD"

// MQTT e opcional na arquitetura principal do TDE.
// Deixe vazio se nao houver broker externo.
#define MQTT_HOST ""

#define ECOSENSE_AP_PASSWORD "ecosense123"

// Senha administrativa: protege OTA (Web e ArduinoOTA/espota),
// reinicio, limpeza de logs e reset de fabrica. Usuario: admin.
// TROQUE antes da apresentacao.
#define ECOSENSE_ADMIN_PASSWORD "ecosense-admin"
