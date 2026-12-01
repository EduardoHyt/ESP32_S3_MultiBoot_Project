# ESP32-S3 N16R8 Multi-Boot Cyber-Deck Project

Projeto completo para **VS Code + PlatformIO** com launcher estilo Matrix, bloqueio por senha (`1337`), diagnóstico de hardware em tempo real (POST), suporte a múltiplos firmwares via tabela de partições OTA (`partitions.csv`) e módulo integrado **Geo Exploit / RuView**.

## Estrutura da Pasta
- `platformio.ini`: Configuração do ESP32-S3 N16R8 (16MB Flash / 8MB OPI PSRAM) e pinagem `TFT_eSPI`.
- `partitions.csv`: Mapa de memória dos 16MB de Flash: Launcher em `app0` (`ota_0`), Bruce em `app1` (`ota_1`), GhostESP em `app2` (`ota_2`), Marauder em `app3` (`ota_3`), `app4` (`ota_4`) livre e SPIFFS.
- `include/pinout_config.h`: Pinagem unificada do SPI compartilhado (TFT, MicroSD, CC1101, NRF24), I2C (PN532 + touch FT6336), UART (GPS NEO-M8N) e IR.
- `include/ft6336.h` + `include/touch_logic.h`: Driver próprio do touch capacitivo FT6336.
- `include/launcher_exit.h` + `include/exit_logic.h`: Botão "sair" reutilizável (para colar nos firmwares).
- `include/gps_logic.h`: Estado do GPS (`SEM DADOS` / `BUSCANDO SATS` / `FIX OK`).
- `test/`: Testes de lógica que rodam no PC (`pio test -e native`).
- `src/main.cpp`: Código-fonte principal do Bootloader/Launcher Matrix e do módulo Geo Exploit / RuView.
- `tools/convert_icons.py`: Script Python para converter suas imagens originais (`.png`/`.jpg`) nos arrays `RGB565` exatos para a tela TFT.
- `simulator/index.html`: Simulador visual da tela 320x240 para testar direto no VS Code (Live Server) ou navegador.

## Como usar no VS Code
1. Extraia o ZIP e abra a pasta `ESP32_S3_MultiBoot_Project` no **VS Code** (`Arquivo > Abrir Pasta...`).
2. Certifique-se de ter a extensão **PlatformIO IDE** instalada.
3. Coloque suas 4 imagens na pasta `assets/icons/` e rode:
   ```bash
   cd tools
   pip install pillow
   python convert_icons.py ../assets/icons/bruce.png ../assets/icons/ghost.png ../assets/icons/marauder.png ../assets/icons/geomap.png
   ```
4. Compile e faça o upload pelo ícone de seta (`PlatformIO: Upload`) na barra inferior do VS Code.

## Touch capacitivo FT6336
- A tela é ILI9341 2.8" com touch **capacitivo FT6336** no I2C, endereço `0x38`. Ele divide o barramento com o PN532 (`0x24`).
- Ligação: `CTP_SDA` → GPIO 8, `CTP_SCL` → GPIO 18, `CTP_RST` → GPIO 2, `CTP_INT` → GPIO 17 (reservado; a leitura atual é por polling).
- O `TFT_eSPI` cuida só da tela. O aviso de build "TOUCH_CS pin not defined" é esperado.
- Calibração: se o toque sair espelhado ou girado, ajuste `FT6336_SWAP_XY`, `FT6336_INVERT_X` e `FT6336_INVERT_Y` (em `ft6336.h` ou via `build_flags`). Com `-DTOUCH_DEBUG`, o monitor serial mostra `[touch] raw=... -> x,y` a cada toque.

## Botão "sair" e retorno ao launcher
- O launcher fica em `ota_0`. Os firmwares mostram um botão pequeno "sair" no canto inferior direito.
- Ao tocar em "sair", a função `launcher_exit_reboot()` aponta o boot para `ota_0` e reinicia.
- Reinício por software (`ESP_RST_SW`) vai **direto ao menu**, sem senha nem diagnóstico. Ligar pela chave ou um crash passam por senha + POST.
- Para usar num firmware: copie `exit_logic.h` e `launcher_exit.h` e chame `launcher_exit_draw(callbackDeDesenho)` e `launcher_exit_check(x, y)` a cada toque.

## GPS básico (NEO-M8N)
- Fica na UART1 (RX 44, TX 43), a 9600 baud, e é lido continuamente pelo `TinyGPSPlus` em todas as telas.
- No POST aparece `[OK] GPS NMEA` se chegou uma sentença válida em até 1,5 s e `[FAIL] GPS NO DATA` se não chegou (verifique fiação e alimentação). O fix de satélite não é exigido no POST.
- A tela Geo mostra estado, satélites, hora UTC e lat/lon, atualizados a cada ~1 s. Para conseguir fix, teste perto de uma janela ou ao ar livre.

## Testes
```bash
pio test -e native     # lógica de touch, botão sair e GPS (precisa de gcc no PC)
pio run -e esp32-s3-devkitc-1
```
