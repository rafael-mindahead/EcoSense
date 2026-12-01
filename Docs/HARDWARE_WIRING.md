# Montagem física recomendada — EcoSense

Este guia corresponde aos pinos configurados em `esp32/include/AppConfig.h` e ao hardware escolhido para a montagem física do EcoSense.

## Componentes da montagem

- 1x ESP32 DevKit WROOM-32;
- 1x DHT22 / AM2302;
- 1x módulo LDR com saída analógica;
- 1x sensor de qualidade do ar ENS160 + AHT21 (I2C);
- 2x módulos MOSFET D4184 compatíveis com sinal lógico de 3,3 V;
- 2x coolers/ventoinhas DC de 12 V;
- 1x fonte externa 12 V / 2 A;
- 1x conector P4 fêmea com borne;
- 2x protoboards de 830 pontos;
- jumpers macho-macho e macho-fêmea;
- caixa física ventilada e segura para a entrega final.

## Entradas

### DHT22

| DHT22 | ESP32 |
|---|---|
| VCC | 3V3 |
| DATA | GPIO 4 |
| GND | GND |

Use resistor de pull-up adequado no pino DATA quando o módulo utilizado não possuir um integrado.

### LDR

O módulo LDR deve utilizar a saída digital `DO`, ligada ao GPIO 22 (leitura 0 ou 1).

| LDR | ESP32 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| DO | GPIO 22 |

O módulo escolhido aceita alimentação de 3,3 V a 5 V. Para ligação direta ao ADC do ESP32, a montagem deve operar o módulo em 3,3 V para que a saída analógica permaneça compatível com o microcontrolador.

### Qualidade do ar

O módulo ENS160 + AHT21 usa barramento I2C. O firmware procura o ENS160 nos endereços `0x53` e `0x52` e lê apenas o índice AQI; o AHT21 não é lido.

| ENS160 + AHT21 | ESP32 |
|---|---|
| VIN / VCC | 3V3 |
| GND | GND |
| SDA | GPIO 32 |
| SCL | GPIO 33 |

Confira na placa utilizada qual pino de alimentação aceita 3,3 V. Os sinais SDA e SCL devem operar em 3,3 V. A detecção ocorre somente no boot: conecte o módulo antes de ligar ou reinicie o ESP32 depois.

## Saídas e acionamento

Os relés originalmente previstos foram substituídos por dois drivers MOSFET D4184. O módulo escolhido aceita sinal lógico a partir de 3,3 V, portanto o ESP32 pode comandá-lo diretamente no lado lógico.

| Função | GPIO | Driver | Carga |
|---|---:|---|---|
| Ventilador (fan) | 19 | D4184 #1 | Cooler 12 V #1 |
| Exaustor (exhaust) | 21 | D4184 #2 | Cooler 12 V #2 |

O firmware utiliza os nomes `FAN_DRIVER_PIN` e `EXHAUST_DRIVER_PIN` para refletir o hardware real.

### Alimentação dos atuadores

Os coolers não devem ser alimentados pelo ESP32 nem pela protoboard.

Fluxo de potência:

```text
Fonte 12 V / 2 A
   ├── D4184 #1 ──→ Cooler 12 V #1
   └── D4184 #2 ──→ Cooler 12 V #2
```

Fluxo de controle:

```text
ESP32 GPIO 19 ──→ entrada lógica D4184 #1
ESP32 GPIO 21 ──→ entrada lógica D4184 #2
```

Use GND comum entre o ESP32 e o lado de controle dos módulos D4184 quando exigido pela montagem do módulo. Os 12 V da fonte externa nunca devem ser aplicados a um GPIO do ESP32.

O conector P4 fêmea com borne pode ser usado para transformar o plug da fonte em terminais de alimentação, facilitando a distribuição dos 12 V aos dois drivers.

## Interrupção de hardware

GPIO 0 (botão BOOT) é usado como interrupção de demonstração.

Durante a execução normal, um toque curto no botão deve incrementar o contador de interrupções e gerar uma entrada no log. Não mantenha o botão pressionado durante reset/boot.

## Checklist antes de energizar

- conferir a polaridade da fonte de 12 V;
- confirmar a corrente nominal dos dois coolers e manter a soma com margem abaixo da capacidade da fonte;
- nunca conectar 12 V ou 5 V diretamente aos GPIOs do ESP32;
- conferir GND comum do circuito de controle quando necessário;
- conferir a tensão de alimentação dos sensores;
- confirmar que cada D4184 responde corretamente ao sinal lógico de 3,3 V;
- não conduzir a corrente dos coolers pela protoboard;
- manter cabos de potência separados dos sinais;
- garantir ventilação adequada na caixa;
- não deixar terminais de potência expostos;
- validar um componente por vez antes de integrar o conjunto.

## Validação sugerida

1. ESP32 inicia e serve a página Web.
2. DHT22 apresenta temperatura/umidade válidas.
3. LDR reage ao cobrir/expor à luz.
4. Fan ON/OFF comuta o D4184 #1 e o cooler #1.
5. Exhaust ON/OFF comuta o D4184 #2 e o cooler #2.
6. ENS160 aparece em `/api/debug/i2c` (`0x52` ou `0x53`) e `/api/sensors/latest` informa `ens160_valid: true`.
7. Botão BOOT gera log de interrupção.
8. Desligar backend externo não derruba o servidor local.
