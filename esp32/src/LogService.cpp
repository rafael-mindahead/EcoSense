#include "LogService.h"

#include <ArduinoJson.h>
#include <LittleFS.h>
#include <deque>

#include "AppConfig.h"

namespace {
constexpr char LOG_FILE[] = "/logs/ecosense.log";
constexpr char LOG_ROTATED_FILE[] = "/logs/ecosense.1.log";

// Arquivo da versao 2.0.0 (antes da rotacao); migrado no primeiro boot.
constexpr char LEGACY_LOG_FILE[] = "/ecosense.log";
}

LogService::LogService(
    TimeService& time
) :
    time(time)
{
}

bool LogService::begin()
{
    if (mutex == nullptr) {
        mutex = xSemaphoreCreateMutex();
    }

    // O LittleFS e montado pelo StorageService antes deste begin().
    if (mutex == nullptr) {
        return false;
    }

    if (
        LittleFS.exists(LEGACY_LOG_FILE) &&
        !LittleFS.exists(LOG_ROTATED_FILE)
    ) {
        LittleFS.rename(
            LEGACY_LOG_FILE,
            LOG_ROTATED_FILE
        );
    }

    currentLines = countLines(LOG_FILE);
    rotatedLines = countLines(LOG_ROTATED_FILE);

    ready = true;

    return true;
}

void LogService::info(const String& message)
{
    write(LogLevel::Info, message);
}

void LogService::warning(const String& message)
{
    write(LogLevel::Warning, message);
}

void LogService::error(const String& message)
{
    write(LogLevel::Error, message);
}

void LogService::write(
    LogLevel level,
    const String& message
)
{
    String line =
        time.timestamp();

    line += "|";
    line += levelName(level);
    line += "|";

    // "|" e quebra de linha sao separadores do formato.
    String sanitized = message;
    sanitized.replace("\n", " ");
    sanitized.replace("\r", " ");
    line += sanitized;

    // Espelho no monitor serial (util para depuracao via USB).
    Serial.print("[LOG] ");
    Serial.println(line);

    if (
        !ready ||
        xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(1000)
        ) != pdTRUE
    ) {
        return;
    }

    if (
        fileSize(LOG_FILE) +
            line.length() + 1 >
        EcoSenseConfig::MAX_LOG_FILE_BYTES
    ) {
        rotateUnlocked();
    }

    File file =
        LittleFS.open(
            LOG_FILE,
            FILE_APPEND
        );

    if (file) {
        file.println(line);
        // close() faz o flush do bloco para a flash.
        file.close();
        currentLines++;
    } else {
        Serial.println("[LOG] falha ao abrir arquivo de log");
    }

    xSemaphoreGive(mutex);
}

void LogService::rotateUnlocked()
{
    LittleFS.remove(LOG_ROTATED_FILE);
    LittleFS.rename(LOG_FILE, LOG_ROTATED_FILE);

    rotatedLines = currentLines;
    currentLines = 0;
}

const char* LogService::levelName(
    LogLevel level
) const
{
    switch (level) {
        case LogLevel::Info:
            return "INFO";
        case LogLevel::Warning:
            return "WARNING";
        case LogLevel::Error:
            return "ERROR";
    }

    return "INFO";
}

size_t LogService::countLines(const char* path)
{
    File file = LittleFS.open(path, FILE_READ);

    if (!file) {
        return 0;
    }

    size_t count = 0;
    uint8_t buffer[256];

    while (file.available()) {
        const size_t read =
            file.read(buffer, sizeof(buffer));

        for (size_t i = 0; i < read; i++) {
            if (buffer[i] == '\n') {
                count++;
            }
        }
    }

    file.close();
    return count;
}

size_t LogService::fileSize(const char* path)
{
    File file = LittleFS.open(path, FILE_READ);

    if (!file) {
        return 0;
    }

    const size_t size = file.size();
    file.close();
    return size;
}

String LogService::readTail(
    size_t maxEntries
) const
{
    if (
        !ready ||
        xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(1000)
        ) != pdTRUE
    ) {
        return "";
    }

    std::deque<String> lines;

    // Se o arquivo atual nao tiver linhas suficientes, completa com o
    // final do arquivo rotacionado.
    const char* files[] = {
        LOG_ROTATED_FILE,
        LOG_FILE
    };

    for (const char* path : files) {
        if (
            path == LOG_ROTATED_FILE &&
            currentLines >= maxEntries
        ) {
            continue;
        }

        File file = LittleFS.open(path, FILE_READ);

        if (!file) {
            continue;
        }

        while (file.available()) {
            String line =
                file.readStringUntil('\n');

            line.trim();

            if (line.isEmpty()) {
                continue;
            }

            if (lines.size() >= maxEntries) {
                lines.pop_front();
            }

            lines.push_back(line);
        }

        file.close();
    }

    xSemaphoreGive(mutex);

    String output;

    for (const String& line : lines) {
        output += line;
        output += "\n";
    }

    return output;
}

bool LogService::streamAll(
    const std::function<void(const uint8_t*, size_t)>& sink
) const
{
    if (
        !ready ||
        xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(2000)
        ) != pdTRUE
    ) {
        return false;
    }

    const char* files[] = {
        LOG_ROTATED_FILE,
        LOG_FILE
    };

    uint8_t buffer[512];

    for (const char* path : files) {
        File file = LittleFS.open(path, FILE_READ);

        if (!file) {
            continue;
        }

        while (file.available()) {
            const size_t read =
                file.read(buffer, sizeof(buffer));

            if (read == 0) {
                break;
            }

            sink(buffer, read);
        }

        file.close();
    }

    xSemaphoreGive(mutex);
    return true;
}

bool LogService::clear()
{
    if (
        !ready ||
        xSemaphoreTake(
            mutex,
            pdMS_TO_TICKS(1000)
        ) != pdTRUE
    ) {
        return false;
    }

    LittleFS.remove(LOG_FILE);
    LittleFS.remove(LOG_ROTATED_FILE);

    currentLines = 0;
    rotatedLines = 0;

    xSemaphoreGive(mutex);

    info("Logs limpos via interface Web");

    return true;
}

size_t LogService::totalBytes() const
{
    return
        fileSize(LOG_FILE) +
        fileSize(LOG_ROTATED_FILE);
}

size_t LogService::entryCount() const
{
    return currentLines + rotatedLines;
}

String LogService::statsJson() const
{
    JsonDocument document;

    document["persistent"] = ready;
    document["storage"] = "LittleFS (flash)";
    document["entries"] = entryCount();
    document["bytes"] = totalBytes();
    document["max_bytes"] =
        EcoSenseConfig::MAX_LOG_FILE_BYTES * 2;

    JsonArray files =
        document["files"].to<JsonArray>();
    files.add(LOG_FILE);
    files.add(LOG_ROTATED_FILE);

    String json;
    serializeJson(document, json);
    return json;
}
