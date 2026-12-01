# EcoSense ESP32 Server

O ESP32 opera como **servidor autônomo do EcoSense** e serve diretamente a interface oficial localizada em `web/`.

O núcleo do projeto funciona mesmo sem PHP, PostgreSQL ou dashboard externo:

```text
Sensores
   ↓
ESP32 + FreeRTOS
   ├── Web Server / REST API
   ├── Performance
   ├── Logs em LittleFS
   ├── Histórico local de 24h
   ├── Configuração Wi-Fi
   ├── OTA
   ├── Light Sleep
   ├── Atuadores DC via drivers MOSFET
   └── MQTT opcional para integração externa
```

## Hardware preparado

Entradas:

- DHT22 em GPIO 4 — temperatura e umidade;
- LDR (saída digital DO) em GPIO 22 — luminosidade;
- ENS160 (módulo ENS160 + AHT21) via I2C, SDA em GPIO 32 e SCL em GPIO 33 — qualidade do ar (AQI). O AHT21 não é lido.

Saídas:

- driver MOSFET D4184 do ventilador em GPIO 19;
- driver MOSFET D4184 do exaustor em GPIO 21;
- dois coolers de 12 V alimentados por fonte externa 12 V / 2 A.

Os 12 V dos atuadores não passam pelos GPIOs do ESP32. Os GPIOs 19 e 21 fornecem apenas o sinal lógico de controle aos D4184.

Interrupção:

- GPIO 0 (botão BOOT) é utilizado como interrupção de hardware durante a validação acadêmica.

> Os pinos podem ser alterados em `include/AppConfig.h` conforme a montagem física final.

## Configuração local

Copie:

```bash
cp include/secrets.example.h include/secrets.h
```

Preencha:

```cpp
#define WIFI_SSID "SUA_REDE"
#define WIFI_PASSWORD "SUA_SENHA"
#define MQTT_HOST "IP_DO_BROKER"
#define ECOSENSE_AP_PASSWORD "SENHA_DO_AP"
#define ECOSENSE_ADMIN_PASSWORD "SENHA_ADMIN"
```

`ECOSENSE_ADMIN_PASSWORD` (usuário `admin`) protege OTA, reinício, limpeza de logs e reset de fábrica. Se não for alterada, o firmware registra um WARNING a cada boot.

`secrets.h` não deve ser versionado.

Se `ECOSENSE_AP_PASSWORD` não estiver definido em um arquivo local antigo, o firmware utiliza um valor de desenvolvimento como fallback. Troque-o antes da entrega.

## Compilar e gravar

O build incorpora automaticamente os arquivos de `../web/` ao firmware. A tabela `partitions_ota.csv` reserva duas partições de aplicação para preservar OTA e uma partição LittleFS de 896 KB para histórico/logs e uma partição `coredump` de 64 KB (diagnóstico de travamentos gravado na flash).

```bash
pio run -d esp32
pio run -d esp32 -e esp32dev --target upload
pio device monitor
```

## Simulação no Wokwi (sem o ESP físico)

Arquivos: `wokwi.toml`, `diagram.json` e `wokwi/scenarios/auto_mode.yaml`. Circuito simulado:

| Peça | Ligação | Papel |
| --- | --- | --- |
| DHT22 (`dht1`) | GPIO 4 | temperatura/umidade (ajustáveis com o mouse durante a simulação) |
| Módulo LDR (`ldr1`) | DO → GPIO 22 | luminosidade 0 ou 1 (lux ajustável) |
| LED azul | GPIO 19 | representa a entrada do D4184 do ventilador |
| LED laranja | GPIO 21 | representa a entrada do D4184 do exaustor |
| Botão verde | GPIO 0 | interrupção de hardware |

O ENS160 não existe no Wokwi; a qualidade do ar aparece como "sem leitura" e o exaustor é decidido só pela umidade.

A variante `wokwi` do firmware difere apenas em: Wi-Fi `Wokwi-GUEST`, leitura a cada 5 s e atuadores em modo **automático** por padrão (troque para manual na página Controle).

**No VS Code** (extensões PlatformIO + Wokwi Simulator; licença gratuita do Wokwi):

```bash
pio run -d esp32 -e wokwi
```

1. Abra a pasta `esp32/` no VS Code e rode `Wokwi: Start Simulator` (F1).
2. A interface Web fica em http://localhost:8180 (encaminhamento definido em `wokwi.toml`).
3. Mude a temperatura do DHT22 para 32 °C clicando nele: em até 5 s o LED azul acende e o log mostra `Atuador fan -> ON (origem: auto: temp 32.0 C)`.
4. OTA: em Configurações, envie `esp32/.pio/build/wokwi/firmware.bin` (o `firmware.bin`, **não** o `merged.bin`). Após o reinício, a partição muda de `app0` para `app1`.
5. Persistência: use Configurações → Reiniciar e confira `Boot #2` com os logs anteriores preservados.

Cada nova simulação começa com a flash vazia; a persistência é comprovada entre reinícios dentro da mesma simulação. A prova de queda de energia (tirar da tomada) só é possível no hardware.

**Teste automatizado (wokwi-cli):**

```bash
export WOKWI_CLI_TOKEN=...   # gerado em wokwi.com/dashboard/ci
wokwi-cli esp32 --scenario wokwi/scenarios/auto_mode.yaml --timeout 120000
```

O cenário verifica boot, montagem do LittleFS, log `Boot #1` e o acionamento automático real dos GPIOs 19/21 (liga, liga exaustor e desliga por histerese).

## Acesso Web

Com o ESP conectado ao Wi-Fi, abra no navegador o IP exibido no monitor serial.

Se ele não conseguir conectar à rede configurada, após alguns segundos ele disponibiliza um ponto de acesso:

```text
EcoSense-Setup
```

A interface da pasta `web/`, incorporada ao firmware, inclui:

- Dashboard;
- Performance;
- Histórico de 24h;
- Configuração;
- Logs;
- Sobre;
- Changelog;
- Controle (modo manual/automático e limites);
- OTA e sistema (em Configurações).

## Performance

A página Performance apresenta:

- estimativa de uso de CPU pelas tasks EcoSense;
- frequência da CPU;
- heap total, livre e mínimo;
- flash;
- PSRAM quando disponível;
- número de tasks;
- stack high-water mark das tasks criadas pelo EcoSense;
- RSSI e estado da conexão Wi-Fi/AP;
- tempo de execução de pelo menos cinco operações:
  - leitura de sensores;
  - persistência de histórico;
  - loop MQTT;
  - publicação MQTT;
  - execução de atuador;
  - atendimento Web.

## FreeRTOS

O firmware cria tasks separadas para:

- `SensorTask`;
- `NetworkTask`;
- `WebTask`;
- `MaintenanceTask`.

O código da aplicação não utiliza `delay()`; as tasks cedem CPU com `vTaskDelay()`.

## Logs persistentes (LittleFS)

- O LittleFS é montado uma única vez no boot (`StorageService`) na partição `spiffs` de 896 KB (`partitions_ota.csv`). No primeiro boot após gravar via USB a partição está vazia: o firmware avisa no serial, formata e registra um INFO `LittleFS formatado neste boot`. Se havia dados ilegíveis, registra um ERROR informando a perda.
- Cada linha (`timestamp|NIVEL|mensagem`) é gravada com abrir → anexar → fechar; quando `write()` retorna, o registro já está na flash e sobrevive a reset, queda de energia e OTA (OTA grava apenas na partição de aplicação).
- Rotação por tamanho: `/logs/ecosense.log` (atual) e `/logs/ecosense.1.log` (anterior), 48 KB cada. Ao encher, o atual vira `.1` e o `.1` antigo é descartado — custo constante por escrita, sem reescrever o arquivo.
- Todo boot registra `Boot #N`, versão, build, partição em execução e motivo do reset, permitindo comprovar a persistência após desligar da tomada.
- Os logs também são espelhados no monitor serial com prefixo `[LOG]`.

Endpoints: `GET /api/logs` (últimos 100), `GET /api/logs/export` (arquivo completo), `GET /api/logs/stats`, `POST /api/logs/clear` (admin).

## Histórico

As amostras são gravadas em `/history.csv` no LittleFS, incluindo o estado dos atuadores (`fan_on`, `exhaust_on`). O endpoint `/api/sensors/history` devolve as últimas 24 h com downsampling (até 288 pontos, sempre incluindo a leitura mais recente). O arquivo é podado ao atingir 400 KB; com leitura a cada 30 s, 24 h ocupam cerca de 120 KB. Com leitura a cada 5 s, a retenção fica abaixo de 24 h. Leituras inválidas são enviadas como `null` (não aparecem como zero no gráfico).

Sem internet (modo AP), o ESP não tem NTP; a interface envia o horário do navegador (`POST /api/time`) para que logs e histórico tenham data/hora reais.

## Configurações do sistema (NVS)

Ficam na NVS (`Preferences`, namespace `ecosense`) e sobrevivem a reinício, queda de energia e OTA:

| Chave | Conteúdo |
| --- | --- |
| `wifi_ssid` / `wifi_pass` | rede Wi-Fi |
| `mqtt_host` | broker MQTT |
| `sensor_ms` | intervalo de leitura |
| `act_auto` | modo dos atuadores (manual/automático) |
| `fan_t_on` / `fan_t_off` | limites do ventilador (°C) |
| `exh_h_on` / `exh_h_off` | limites de umidade do exaustor (%) |
| `exh_aq_on` / `exh_aq_off` | limites de AQI do exaustor (1–5) |
| `fan_state` / `exh_state` | último estado manual (restaurado no boot) |
| `boot_count` | contador de boots |

`GET /api/config` mostra os valores atuais (sem senhas). `POST /api/config/reset` (admin) apaga tudo e reinicia com os padrões de `AppConfig.h`/`secrets.h`.

## Wi-Fi sem regravação

SSID e senha podem ser alterados pela página Configuração. Os dados ficam em NVS/Preferences e o ESP tenta conectar à nova rede sem recompilar o firmware.

## Atuadores

- Ventilador e exaustor via drivers MOSFET D4184 (pinos em `AppConfig.h`: `FAN_DRIVER_PIN`, `EXHAUST_DRIVER_PIN`).
- **Manual:** `POST /api/actuator` (`actuator=fan|exhaust`, `command=ON|OFF`) ou MQTT. Em modo automático o comando manual é recusado com HTTP 409.
- **Automático:** a cada leitura, a `SensorTask` chama `evaluateAutomatic()`:
  - ventilador liga com temperatura ≥ `fan_temp_on` e desliga com ≤ `fan_temp_off`;
  - exaustor liga com umidade ≥ `exhaust_humidity_on` **ou** AQI ≥ `exhaust_aqi_on`, e desliga quando ambos voltam abaixo dos limites de desligar.
  - A diferença entre os limites de ligar e desligar (histerese) evita liga/desliga repetido; o firmware rejeita limites sem histerese.
  - Sensor sem leitura válida não altera o estado do atuador.
- Cada mudança de estado gera log com a origem (`web`, `mqtt`, `auto: temp 28.4 C`, `restore`).
- `GET /api/actuators` mostra modo, estado, nível real do GPIO (`digitalRead`), número de acionamentos e tempo ligado.

Rotas: `GET /api/actuators`, `POST /api/actuators/mode` (`mode=auto|manual`), `POST /api/config/actuators`.

## OTA

Dois caminhos, ambos gravando na partição OTA inativa (`app0`/`app1`):

1. **Pela interface Web** (Configurações → Atualização OTA, ou Performance → OTA): selecione `esp32/.pio/build/esp32dev/firmware.bin` e informe a senha admin. A barra mostra o progresso; ao final o ESP valida a imagem, troca a partição de boot e reinicia. A página exibe versão, build e partição em execução — o valor muda após o OTA.
2. **Pela IDE/PlatformIO (ArduinoOTA/espota)**, sem cabo USB:

```bash
export ECOSENSE_OTA_PASSWORD="mesma senha de ECOSENSE_ADMIN_PASSWORD"
pio run -d esp32 -e esp32dev_ota -t upload
```

Se `ecosense.local` não resolver na rede, adicione `--upload-port <IP do ESP>`.

Se a imagem estiver incompleta ou corrompida, `Update.end()` falha, o erro é gravado no log e o ESP continua no firmware atual. `GET /api/ota/status` mostra estado, bytes recebidos, erro e partições.

Via linha de comando:

```bash
curl -u admin:SENHA -F "firmware=@esp32/.pio/build/esp32dev/firmware.bin" "http://IP_DO_ESP/api/ota?size=$(stat -c%s esp32/.pio/build/esp32dev/firmware.bin)"
```

## Energia

A página Configuração permite solicitar Light Sleep por um intervalo configurável.

## MQTT

MQTT deixa de ser dependência obrigatória do núcleo local. Quando disponível, replica telemetria e recebe comandos externos para fan/exhaust, respondendo com ACK.

## Pendências físicas

O código está preparado para DHT22, LDR, drivers D4184, interrupção e servidor embarcado. A conformidade final do TDE ainda depende da montagem real:

- conectar e validar os sensores reais;
- validar o ENS160 na montagem real (`/api/debug/i2c`);
- conectar dois coolers 12 V aos drivers D4184;
- validar a fonte externa de 12 V e a montagem elétrica;
- acondicionar o sistema em caixa apropriada;
- preencher nomes e e-mails da equipe na página Sobre;
- coletar evidências de testes, performance e consumo de energia.
