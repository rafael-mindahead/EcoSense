#include "HistoryService.h"

#include <LittleFS.h>
#include <ArduinoJson.h>

#include "AppConfig.h"
#include "SensorService.h"

namespace {
constexpr char HISTORY_FILE[] =
    "/history.csv";

constexpr char HISTORY_TEMP_FILE[] =
    "/history.tmp";
}

HistoryService::HistoryService(
    TimeService& time
) :
    time(time)
{
}

bool HistoryService::begin()
{
    mutex =
        xSemaphoreCreateMutex();

    // O LittleFS e montado pelo StorageService antes deste begin().
    return mutex != nullptr;
}

void HistoryService::append(
    const SensorSample& sample,
    bool fanOn,
    bool exhaustOn
)
{
    if (
        mutex == nullptr ||
        xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(1000)
        ) != pdTRUE
    ) {
        return;
    }

    File file =
        LittleFS.open(
            HISTORY_FILE,
            FILE_APPEND
        );

    if (!file) {
        xSemaphoreGive(mutex);
        return;
    }

    file.print(
        static_cast<long>(
            sample.epoch
        )
    );
    file.print(",");

    file.print(
        sample.temperature,
        2
    );
    file.print(",");

    file.print(
        sample.humidity,
        2
    );
    file.print(",");

    file.print(
        sample.luminosity
    );
    file.print(",");

    file.print(
        sample.airQuality
    );
    file.print(",");

    file.print(
        sample.dhtValid
            ? 1
            : 0
    );
    file.print(",");

    // Colunas 7 e 8: estado dos atuadores no momento da amostra.
    file.print(fanOn ? 1 : 0);
    file.print(",");
    file.print(exhaustOn ? 1 : 0);

    file.println();

    file.close();

    trimIfNeededUnlocked();

    xSemaphoreGive(mutex);
}

void HistoryService::
    trimIfNeededUnlocked()
{
    File file =
        LittleFS.open(
            HISTORY_FILE,
            FILE_READ
        );

    if (!file) {
        return;
    }

    const size_t size =
        file.size();

    file.close();

    if (
        size <=
        EcoSenseConfig::
            MAX_HISTORY_FILE_BYTES
    ) {
        return;
    }

    File source =
        LittleFS.open(
            HISTORY_FILE,
            FILE_READ
        );

    File target =
        LittleFS.open(
            HISTORY_TEMP_FILE,
            FILE_WRITE
        );

    if (
        !source ||
        !target
    ) {
        if (source) {
            source.close();
        }

        if (target) {
            target.close();
        }

        return;
    }

    // Descarta o quarto mais antigo.
    source.seek(size / 4);
    source.readStringUntil('\n');

    bool copied = true;
    uint8_t buffer[512];

    while (source.available()) {
        const size_t length =
            source.read(buffer, sizeof(buffer));

        if (
            length == 0 ||
            target.write(buffer, length) != length
        ) {
            copied = false;
            break;
        }
    }

    source.close();
    target.close();

    // So substitui o historico se a copia terminou por inteiro; senao
    // mantem o original e apaga o temporario.
    if (!copied) {
        LittleFS.remove(
            HISTORY_TEMP_FILE
        );

        return;
    }

    // rename do LittleFS substitui o destino de forma atomica.
    LittleFS.rename(
        HISTORY_TEMP_FILE,
        HISTORY_FILE
    );
}

String HistoryService::
    readLast24HoursJson(
        size_t maxPoints
    ) const
{
    if (
        mutex == nullptr ||
        xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(2000)
        ) != pdTRUE
    ) {
        return "[]";
    }

    File file =
        LittleFS.open(
            HISTORY_FILE,
            FILE_READ
        );

    if (!file) {
        xSemaphoreGive(mutex);
        return "[]";
    }

    const time_t now =
        time.epoch();

    const time_t threshold =
        now > 0
            ? now - 86400
            : 0;

    size_t eligible = 0;

    while (file.available()) {
        const String line =
            file.readStringUntil('\n');

        const int comma =
            line.indexOf(',');

        if (comma <= 0) {
            continue;
        }

        const time_t epoch =
            static_cast<time_t>(
                line.substring(
                    0,
                    comma
                ).toInt()
            );

        if (
            threshold == 0 ||
            epoch >= threshold
        ) {
            eligible++;
        }
    }

    file.seek(0);

    // Divisao arredondada para cima: cobre a janela inteira sem estourar
    // maxPoints. O ultimo registro sempre entra (ver o laco abaixo).
    const size_t step =
        maxPoints > 1 && eligible > maxPoints
            ? (eligible + maxPoints - 3) / (maxPoints - 1)
            : 1;

    DynamicJsonDocument document(
        maxPoints * 96 + 1024
    );

    JsonArray array =
        document.to<JsonArray>();

    size_t eligibleIndex = 0;

    while (
        file.available() &&
        array.size() < maxPoints
    ) {
        const String line =
            file.readStringUntil('\n');

        int positions[5];
        int from = 0;
        bool valid = true;

        for (int i = 0; i < 5; i++) {
            positions[i] =
                line.indexOf(
                    ',',
                    from
                );

            if (positions[i] < 0) {
                valid = false;
                break;
            }

            from =
                positions[i] + 1;
        }

        if (!valid) {
            continue;
        }

        const time_t epoch =
            static_cast<time_t>(
                line.substring(
                    0,
                    positions[0]
                ).toInt()
            );

        if (
            threshold != 0 &&
            epoch < threshold
        ) {
            continue;
        }

        const size_t currentIndex =
            eligibleIndex++;

        if (
            currentIndex % step != 0 &&
            currentIndex + 1 != eligible
        ) {
            continue;
        }

        JsonObject item =
            array.add<JsonObject>();

        item["epoch"] =
            static_cast<long>(epoch);

        item["temperature"] =
            line.substring(
                positions[0] + 1,
                positions[1]
            ).toFloat();

        item["humidity"] =
            line.substring(
                positions[1] + 1,
                positions[2]
            ).toFloat();

        item["luminosity"] =
            line.substring(
                positions[2] + 1,
                positions[3]
            ).toInt();

        item["air_quality"] =
            line.substring(
                positions[3] + 1,
                positions[4]
            ).toInt();

        // Linhas antigas (v2.0.0) tem 6 colunas; novas tem 8.
        const int fanComma =
            line.indexOf(',', positions[4] + 1);

        item["dht_valid"] =
            line.substring(
                positions[4] + 1,
                fanComma < 0 ? line.length() : fanComma
            ).toInt() == 1;

        // Leituras invalidas viram null para nao desenhar "0" no grafico.
        if (!item["dht_valid"].as<bool>()) {
            item["temperature"] = nullptr;
            item["humidity"] = nullptr;
        }

        if (item["air_quality"].as<int>() < 0) {
            item["air_quality"] = nullptr;
        }

        if (fanComma > 0) {
            const int exhaustComma =
                line.indexOf(',', fanComma + 1);

            item["fan_on"] =
                line.substring(fanComma + 1, exhaustComma).toInt() == 1;

            if (exhaustComma > 0) {
                item["exhaust_on"] =
                    line.substring(exhaustComma + 1).toInt() == 1;
            }
        }
    }

    file.close();

    String json;

    serializeJson(
        document,
        json
    );

    xSemaphoreGive(mutex);

    return json;
}

const char* HistoryService::filePath() const
{
    return HISTORY_FILE;
}
