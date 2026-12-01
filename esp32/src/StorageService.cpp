#include "StorageService.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <esp_partition.h>

namespace {

// Flash apagada contem apenas 0xFF. O LittleFS guarda o superbloco nos
// dois primeiros blocos de 4 KB.
bool partitionIsBlank()
{
    const esp_partition_t* partition =
        esp_partition_find_first(
            ESP_PARTITION_TYPE_DATA,
            ESP_PARTITION_SUBTYPE_DATA_SPIFFS,
            "spiffs"
        );

    if (partition == nullptr) {
        return false;
    }

    uint8_t buffer[256];

    for (size_t offset = 0; offset < 8192; offset += sizeof(buffer)) {
        if (
            esp_partition_read(
                partition, offset, buffer, sizeof(buffer)
            ) != ESP_OK
        ) {
            return false;
        }

        for (const uint8_t value : buffer) {
            if (value != 0xFF) {
                return false;
            }
        }
    }

    return true;
}

}

bool StorageService::begin()
{
    mounted = LittleFS.begin(false);

    if (!mounted) {
        // Os erros "esp_littlefs ... mount failed" acima vem dessa
        // tentativa. Distingue particao vazia de dados ilegiveis para
        // o log nao chamar uma perda de dados de "primeiro uso".
        firstUse = partitionIsBlank();

        if (!firstUse) {
            mounted = LittleFS.begin(false);
        }
    }

    if (!mounted) {
        Serial.println(
            firstUse
                ? "[FS] particao vazia (primeiro uso); formatando..."
                : "[FS] particao com dados ilegiveis; formatando para recuperar..."
        );

        formatted = LittleFS.format();
        mounted = formatted && LittleFS.begin(false);
    }

    if (mounted) {
        LittleFS.mkdir("/logs");
    }

    Serial.printf(
        "[FS] LittleFS %s (%u/%u bytes)\n",
        mounted ? "montado" : "FALHOU",
        static_cast<unsigned>(usedBytes()),
        static_cast<unsigned>(totalBytes())
    );

    return mounted;
}

bool StorageService::wasFormatted() const
{
    return formatted;
}

bool StorageService::wasFirstUse() const
{
    return firstUse;
}

bool StorageService::isMounted() const
{
    return mounted;
}

size_t StorageService::totalBytes() const
{
    return mounted ? LittleFS.totalBytes() : 0;
}

size_t StorageService::usedBytes() const
{
    return mounted ? LittleFS.usedBytes() : 0;
}

String StorageService::infoJson() const
{
    JsonDocument document;

    document["mounted"] = mounted;
    document["filesystem"] = "LittleFS";
    document["total_bytes"] = totalBytes();
    document["used_bytes"] = usedBytes();

    String json;
    serializeJson(document, json);
    return json;
}
