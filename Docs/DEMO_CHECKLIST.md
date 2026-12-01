# Checklist de demonstração — ESP32 Server

## Antes da apresentação

- [ ] atualizar `secrets.h` local;
- [ ] compilar `pio run`;
- [ ] fazer upload no ESP32;
- [ ] confirmar sensores físicos;
- [ ] confirmar dois atuadores físicos;
- [ ] confirmar caixa/montagem;
- [ ] preencher nomes e e-mails na página Sobre;
- [ ] deixar `firmware.bin` disponível para demonstrar OTA;
- [ ] limpar logs antigos se necessário;
- [ ] deixar o dispositivo ligado por tempo suficiente para gerar histórico.

## Roteiro de demonstração

1. Mostrar que o ESP32 inicia sozinho.
2. Abrir a interface pelo IP do próprio ESP32.
3. Mostrar valores atuais dos sensores.
4. Abrir Performance e mostrar:
   - CPU;
   - heap;
   - stack das tasks;
   - flash/PSRAM;
   - quantidade de tasks;
   - tempos de funções;
   - Wi-Fi/RSSI/AP;
   - sensores e gráfico de 24h;
   - OTA.
5. Alterar a frequência de leitura pela interface.
6. Mostrar logs e exportar o arquivo.
7. Acionar fan e exhaust.
8. Pressionar o botão de interrupção e mostrar o evento no log.
9. Demonstrar Light Sleep.
10. Se possível, alterar a rede Wi-Fi pela interface.
11. Desligar PHP/PostgreSQL/MQTT externo e comprovar que o servidor local continua operacional.

## Evidências para o relatório

Capture screenshots/fotos de:

- montagem física;
- dashboard embarcado;
- página Performance;
- gráfico de histórico;
- tasks/stacks;
- logs;
- configuração;
- OTA;
- acionamentos;
- testes automatizados;
- GitHub Actions verde;
- monitor serial;
- consumo de energia antes/depois do Light Sleep.

## Roteiro da recuperação — persistência, OTA e atuadores

Pré-requisitos: ESP32 **ligado na tomada**, fonte 12 V dos coolers ligada, notebook na mesma rede do ESP (ou no AP `EcoSense-Setup`), `ECOSENSE_ADMIN_PASSWORD` definida em `secrets.h`, e um segundo `firmware.bin` compilado com `PROJECT_VERSION` diferente (ex.: `2.1.1`).

1. **Logs persistentes**
   - Abrir *Logs*: mostrar `Boot #N` e a quantidade de registros/KB em LittleFS.
   - Desligar o ESP32 **da tomada**, religar, atualizar a página: aparece `Boot #N+1` e os registros anteriores continuam lá.
   - Clicar em *Exportar logs* e abrir o arquivo.
2. **Configurações em NVS**
   - Em *Controle*, alterar um limite (ex.: ventilador liga em 27 °C) e ativar *Automático*.
   - Reiniciar (Configurações → Reiniciar ESP32) e mostrar que o modo e os limites continuam iguais.
3. **Atuadores reais**
   - Modo *Manual*: ligar/desligar ventilador e exaustor; os coolers giram/param e o card mostra `GPIO xx = HIGH/LOW`.
   - Modo *Automático*: aquecer o DHT22 com a mão (ou baixar o limite abaixo da temperatura ambiente) até o ventilador ligar sozinho; mostrar o log `Atuador fan -> ON (origem: auto: temp ...)`.
   - Em *Histórico*, a coluna *Atuadores* mostra os estados gravados junto com as amostras.
4. **OTA**
   - Em *Configurações*, anotar versão, build e partição em execução (ex.: `app0`).
   - Enviar o `firmware.bin` novo com a senha admin; acompanhar a barra de progresso.
   - Após o reinício, a página mostra a nova versão/build e a outra partição (`app1`); o log registra o OTA e o novo boot.
   - Opcional: `pio run -d esp32 -e esp32dev_ota -t upload` para mostrar OTA pela IDE.
5. **Interromper o ESP corretamente**: o ESP32 é independente do computador. Para parar: botão **EN/RST** (reinicia), desligar da alimentação ou `Light Sleep` pela interface. `Ctrl+C` no monitor serial apenas fecha o monitor do PC.
