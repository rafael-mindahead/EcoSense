#pragma once

#include <Arduino.h>

#include "ConfigService.h"
#include "LogService.h"
#include "WifiService.h"

// Atualizacao Over-The-Air por dois caminhos, ambos gravando na
// particao OTA inativa (app0/app1 em partitions_ota.csv):
//
// 1) Web OTA: upload do firmware.bin pela pagina Configuracoes
//    (POST /api/ota, autenticado com HTTP Basic admin/senha).
// 2) ArduinoOTA (espota): `pio run -e esp32dev_ota -t upload`
//    direto da IDE, via rede, com a mesma senha.
//
// Em ambos, Update.end(true) so troca a particao de boot se a imagem
// recebida for completa e valida (cabecalho, tamanho e checksum
// verificados pela biblioteca Update/esp_ota). Caso contrario o ESP
// continua executando o firmware atual.
class OtaService
{
public:
    enum class State
    {
        Idle,
        Receiving,
        Success,
        Error
    };

    OtaService(
        ConfigService& config,
        WifiService& wifi,
        LogService& logs
    );

    // Chamado periodicamente pela NetworkTask.
    void tick();

    // --- Web OTA ---
    bool beginUpdate(
        size_t expectedSize,
        const String& md5
    );

    bool writeChunk(
        uint8_t* data,
        size_t length
    );

    bool finishUpdate();

    // --- Web OTA em blocos (retomavel) ---
    // Aceita um bloco somente se ele continua exatamente de onde a sessao
    // parou. offset 0 inicia a sessao. Queda de conexao nao a encerra.
    bool prepareChunk(
        const String& session,
        size_t offset,
        size_t total,
        const String& md5,
        String& error
    );

    bool allBytesReceived() const;

    // Cancela um envio em blocos abandonado pelo navegador.
    void expireIdleSession();
    void abortUpdate(const String& reason);

    bool hasError() const;
    bool isComplete() const;
    bool inProgress() const;

    String lastError() const;
    String statusJson() const;

private:
    ConfigService& config;
    WifiService& wifi;
    LogService& logs;

    volatile State state = State::Idle;
    String errorMessage;
    String source;

    size_t receivedBytes = 0;
    size_t expectedBytes = 0;
    uint32_t startedAtMs = 0;
    uint32_t durationMs = 0;
    uint8_t lastLoggedPercent = 0;

    bool networkOtaStarted = false;

    // true enquanto o envio pela pagina e o dono da atualizacao. Impede
    // que ele e o ArduinoOTA usem a biblioteca Update ao mesmo tempo.
    volatile bool webActive = false;

    String chunkSession;
    uint32_t lastActivityMs = 0;

    void startNetworkOta();
    void fail(const String& message);
};
