#pragma once

#include <Arduino.h>

// Ponto unico de montagem do LittleFS (particao "spiffs" de 896 KB
// definida em partitions_ota.csv). Logs e historico dependem dele.
class StorageService
{
public:
    bool begin();

    bool isMounted() const;

    // true se a particao foi formatada neste boot.
    bool wasFormatted() const;

    // true se a particao estava vazia (e nao corrompida).
    bool wasFirstUse() const;
    size_t totalBytes() const;
    size_t usedBytes() const;

    String infoJson() const;

private:
    bool mounted = false;
    bool formatted = false;
    bool firstUse = false;
};
