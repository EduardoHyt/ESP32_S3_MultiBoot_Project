# Ghost ESP no Cyber-Deck: design

**Data:** 2026-12-03 · **Status:** aprovado pelo usuário (2026-12-03) · plano: `docs/superpowers/plans/2026-12-03-ghost-esp.md`
**Projeto:** ESP32-S3 Multi-Boot Cyber-Deck

## 1. Intenção

A ideia do projeto é ter o melhor dos três firmwares (Bruce, Marauder, Ghost ESP) no mesmo aparelho, **cada um na sua partição**, escolhidos no launcher conforme a tarefa (decisão do usuário: "opção 1"). Bruce e Marauder já compilam para a placa. Falta o Ghost ESP, que hoje só tem a partição `app2` reservada e o botão GHOST no menu (que mostra "PARTITION EMPTY!").

Juntar os três num firmware único foi descartado: são bases de código diferentes (Arduino e ESP-IDF) que mudam toda semana.

## 2. Objetivos

- Compilar o Ghost ESP para a placa do Cyber-Deck (ESP32-S3 N16R8, ILI9341 2,8" SPI, touch FT6336 I2C) com a pinagem do projeto (`include/pinout_config.h`).
- Gravar em `app2` (4 MB) com `tools/flash_firmwares.py --ghost`.
- Voltar ao launcher como nos outros: toque longo (~1 s) no canto inferior direito e botão físico no GPIO 4 (`launcher_exit_button_hold`).
- Build reproduzível por script (`tools/build_ghost.sh`), no mesmo padrão de `build_bruce.sh` e `build_marauder.sh`.

## 3. Não objetivos

- Arquivos do Ghost no GeoMap/RuView: continuam ignorados (`ghost*.csv`), por decisão anterior do usuário.
- Firmware único com funções dos três.
- Atualização do Ghost pelo ar (OTA): fica desligada (ver antimetas).
- Rádios que a placa não tem: LoRa, ST25R3916, áudio, bateria (BQ27220/MAX17048), RTC, W5500, câmera.

## 4. Antimetas (falha mesmo que "funcione")

- **O Ghost não pode escrever em outra partição.** O OTA do Ghost grava na "próxima partição OTA", que no nosso layout é o `app3` (Marauder). Qualquer caminho de atualização do Ghost (WebUI, serial, Cloud Store de firmware, GhostLink peer OTA) que use `esp_ota_*` precisa estar desligado ou bloqueado.
- **O Ghost não pode mudar a partição de boot por conta própria**, exceto pelo "sair" (que aponta para `ota_0`).
- **Não alterar a tabela de partições do multi-boot por causa do Ghost**, salvo se o app passar de 4 MB (ver seção 8).

## 5. Restrições

- **Toolchain:** ESP-IDF **v6.1** (a do CI do Ghost: `git clone -b v6.1 esp-idf`). Instalação nativa no Windows (instalador oficial da Espressif / EIM), rodando `idf.py` pelo PowerShell. O Git Bash não serve para o ESP-IDF (mesmo bloqueio "MSys/Mingw is not supported" visto no Bruce).
- **Tamanho:** o app de referência (M5Stack CoreS3-SE, v2.2.2) tem **3.977.968 B**; o `app2` tem 4.194.304 B (folga ~216 KB). Desligar o que a placa não tem deve reduzir o tamanho; medir sempre.
- **Versão fixa:** usar a tag **v2.2.2** (release de 2026-10-15), não o branch `Development-deki`, para o build ser reproduzível.
- **SPI compartilhado:** tela, SD, CC1101 e NRF24 dividem SCK 12 / MISO 13 / MOSI 11. O Ghost precisa usar o mesmo host SPI para todos ou não brigar pelo barramento.
- **I2C compartilhado:** touch FT6336 (0x38) e PN532 (0x24) em SDA 8 / SCL 18.
- **PSRAM octal (N16R8):** `CONFIG_SPIRAM_MODE_OCT`; os pinos 35–37 são da PSRAM e não podem ser usados (o CoreS3-SE usa 35–37 para o SD: não copiar esses pinos).
- **Sistema leve (CLAUDE.md):** nada de mudança no launcher além do que for necessário; registrar tamanho e RAM medidos.

## 6. Abordagens consideradas

- **A. Compilar do código-fonte nesta máquina (escolhida pelo usuário).** ESP-IDF 6.1 no Windows, `sdkconfig.cyberdeck` próprio, script de build e patch do "sair". Prós: tudo local, iteração rápida na pinagem/touch. Contras: mais uma toolchain grande; 1º build demorado.
- **B. Compilar no GitHub Actions do repositório.** Nada instalado localmente, mas cada ajuste vira push + espera + log remoto; lento para a tentativa e erro de pinos e touch.
- Descartadas: binário pronto da release (o genérico S3 não tem a tela, o touch nem os pinos); WSL com Kali (instalar uma distro inteira sem necessidade, o ESP-IDF roda nativo).

## 7. Como deve funcionar

### 7.1 Configuração da placa (`firmwares/ghost/sdkconfig.cyberdeck`)

Base: `configs/sdkconfig.default.esp32s3` do Ghost, com a tela e o touch copiados da família mais próxima:

- **Tela:** do `sdkconfig.CYD2432S028R` (mesma ILI9341 2,8" por SPI via `lvgl_esp32_drivers`): `CONFIG_LV_TFT_DISPLAY_CONTROLLER_ILI9341`, protocolo SPI, `CONFIG_LV_PREDEFINED_PINS_NONE`, 320x240 em paisagem, com os pinos do projeto: MOSI 11, MISO 13, SCK 12, CS 10, DC 9, RST 14, BL 21.
- **Touch:** FT6X06/FT6336 por I2C (SDA 8, SCL 18, RST 2, INT 17, endereço 0x38), com o mesmo mapeamento do launcher (troca X/Y e inverte Y para paisagem). Calibrar no aparelho.
- **Flash e PSRAM:** 16 MB, PSRAM octal, alvo `esp32s3`.
- **SD:** `CONFIG_SD_SPI_CS_PIN=5`, CLK 12, MISO 13, MOSI 11.
- **GPS:** `CONFIG_HAS_GPS=y`, RX 44 (TX do GPS), TX 43, 9600 baud.
- **CC1101 (Sub-GHz):** `SUBGHZ_SPI_*` = 11/13/12, CSN 6, GDO0 16.
- **NRF24:** `HAS_NRF24=y`, `NRF24_SPI_*` = 11/13/12, CSN 7, CE 15.
- **PN532:** `NFC_PN532=y` por I2C (8/18, 0x24); `NFC_ST25R3916` desligado.
- **IR:** `INFRARED_LED_PIN=38`, `INFRARED_RX_PIN=39`.
- **LED RGB:** desligado (GPIO 48 da DevKit pode ser usado depois; fora do escopo).
- **Desligados:** LoRa, áudio, bateria, RTC, W5500, câmera, ST25R3916, display de status I2C, teclado USB host (a placa não tem conector para isso; decisão minha), OTA (seção 7.3).
- **Tabela de partições do build:** só para compilar e medir (o aparelho usa a do multi-boot). O `flash_firmwares.py` grava só o app em `app2`.

### 7.2 "Sair" para o launcher

Mesmo comportamento dos outros firmwares, usando `include/exit_logic.h` e `include/launcher_exit.h` (já usam só ESP-IDF, sem Arduino):

- **Toque longo:** onde o Ghost lê o touch (driver FT6x06 do `lvgl_esp32_drivers` ou o `touch_bar`), chamar `launcher_exit_hold(down, x, y, ms)` com as coordenadas já em paisagem 320x240.
- **Botão GPIO 4:** configurar o pino com pull-up (`gpio_config`) e chamar `launcher_exit_button_hold(gpio_get_level(4) == 0, ms)` numa task leve ou no laço da UI (a cada ~20–50 ms), independente do touch.
- **Botão "sair" fixo (opcional):** como o Ghost usa LVGL, dá para pôr um botão permanente em `lv_layer_top()` que chama `launcher_exit_reboot()`. Entra só se não atrapalhar a barra de status nem os menus do Ghost; o toque longo e o GPIO 4 bastam.
- O patch é aplicado por um script idempotente (`firmwares/ghost/patch_ghost.py`), no mesmo estilo do `patch_marauder.py`, e falha alto se o trecho esperado não existir.

### 7.3 OTA desligado

- Desligar no `sdkconfig` o que o Ghost expõe para OTA e garantir que os comandos de OTA (`cmd_ota`, `self_ota_manager`, `peer_ota_manager`) não gravem em partição nenhuma: pelo Kconfig, se houver opção; senão, pelo patch, fazendo o início do OTA retornar erro com mensagem clara.
- O `p4_slave_ota_manager` só existe em placas P4; confirmar que não entra no build S3.

### 7.4 Build e gravação

- `tools/build_ghost.sh <dir>`: clona `GhostESP-Revival/GhostESP` na tag `v2.2.2` (submódulos), copia `sdkconfig.cyberdeck` e os headers do "sair", aplica o patch e roda `idf.py set-target esp32s3 build`. No Windows, o script prepara a pasta pelo Git Bash e o build roda pelo PowerShell com o ambiente do ESP-IDF (ou o script detecta e chama o PowerShell).
- Saída copiada para `firmwares/bin/ghost-cyberdeck.bin`; `flash_firmwares.py --ghost` grava em `app2` (0x5D0000), conferindo chip, descritor de app e tamanho.

## 8. Decisões tomadas por mim (para revisão)

- **Tag v2.2.2** em vez do branch de desenvolvimento: reproduzível.
- **Base `default.esp32s3` + tela do CYD + touch FT6X06:** o CoreS3-SE usa M5GFX e pinos de PSRAM no SD; o CYD tem a mesma tela pelo driver LVGL genérico.
- **Rádios ligados:** CC1101, NRF24, PN532, IR, GPS, SD (tudo que a placa tem).
- **Se o app passar de 4 MB:** primeiro desligar extras de software (emulador de Game Boy, Lua, Cloud Store, Ghostchi, temas extras); só depois discutir mudar a tabela de partições (o `app4` livre tem 2,75 MB e o Bruce tem ~299 KB de folga).
- **Botão fixo em LVGL:** opcional, decidido no aparelho.

## 9. Fora deste trabalho, mas encontrado

- **Partição de arquivos disputada:** Bruce (LittleFS) e Marauder (SPIFFS) usam a mesma partição `spiffs`; o Marauder formata se não conseguir montar, o que pode apagar os arquivos do Bruce. O Ghost não usa essa partição. Tratar em separado, antes de usar Bruce e Marauder no dia a dia.

## 10. O que fica para o construtor

- Nomes exatos das opções de Kconfig do touch e da orientação no `lvgl_esp32_drivers` do Ghost v2.2.2.
- Onde exatamente ler o touch e onde rodar a verificação do GPIO 4 no código do Ghost.
- Como bloquear o OTA (Kconfig ou patch), com o menor patch possível.
- Instalação do ESP-IDF 6.1 no Windows e integração com o script.
- Medir tamanho do app e RAM livre; registrar no `CLAUDE.md`.

## 11. Pendências que só o aparelho resolve

- Orientação e calibração do touch no Ghost.
- Se o SPI compartilhado funciona com tela + SD + CC1101 + NRF24 no Ghost.
- Se o toque longo e o GPIO 4 voltam ao launcher.
