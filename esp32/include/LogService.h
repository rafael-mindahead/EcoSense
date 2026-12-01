#pragma once

#include <Arduino.h>
#include <functional>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "TimeService.h"

enum class LogLevel
{
    Info,
    Warning,
    Error
};

// Logs persistentes em memoria nao volatil (LittleFS na flash).
//
// Formato de cada linha: "timestamp|NIVEL|mensagem".
// Cada linha e gravada com open/append/close, entao o dado esta na
// flash assim que write() retorna e sobrevive a reset/queda de energia.
//
// Rotacao por tamanho (O(1) por escrita, sem reescrever o arquivo):
//   /logs/ecosense.log    -> arquivo atual
//   /logs/ecosense.1.log  -> arquivo anterior
// Quando o atual passa de MAX_LOG_FILE_BYTES, ele vira o ".1" e o ".1"
// antigo e descartado.
class LogService
{
public:
    explicit LogService(
        TimeService& time
    );

    bool begin();

    void info(const String& message);
    void warning(const String& message);
    void error(const String& message);

    String readTail(
        size_t maxEntries = 100
    ) const;

    // Envia o conteudo completo (antigo + atual) em blocos, segurando o
    // mutex para que nao haja rotacao no meio da exportacao.
    bool streamAll(
        const std::function<void(const uint8_t*, size_t)>& sink
    ) const;

    bool clear();

    size_t totalBytes() const;
    size_t entryCount() const;
    String statsJson() const;

private:
    TimeService& time;

    bool ready = false;
    size_t currentLines = 0;
    size_t rotatedLines = 0;

    mutable SemaphoreHandle_t mutex =
        nullptr;

    void write(
        LogLevel level,
        const String& message
    );

    const char* levelName(
        LogLevel level
    ) const;

    static size_t countLines(const char* path);
    static size_t fileSize(const char* path);

    void rotateUnlocked();
};
