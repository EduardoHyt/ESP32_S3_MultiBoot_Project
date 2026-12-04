# Fase 2: adaptar Bruce, Marauder e Ghost ESP ao Cyber-Deck — pesquisa

Data: 2026-11-30. Feita lendo o código atual de cada projeto (clone `--depth 1` de
`BruceDevices/firmware`, `justcallmekoko/ESP32Marauder` v1.21.0, `GhostESP-Revival/GhostESP`).
Nada foi compilado ainda.

## Conclusão curta
Os três já suportam ESP32-S3 e têm driver para a família do FT6336. Nenhum `.bin` pronto
serve (pinos e touch diferentes), mas cada um tem uma placa parecida para servir de modelo.
O que trava de verdade é a **tabela de partições**: os apps são maiores que os 3,5 MB das
nossas partições e dois deles disputam a mesma área de arquivos.

## Por firmware

| | Bruce | Marauder | Ghost ESP |
|---|---|---|---|
| Como compila | PlatformIO (pioarduino, Arduino 3.3.x) | Arduino IDE / arduino-cli | ESP-IDF 6.1 (`idf.py`) |
| Placa modelo | `boards/ES3C28P` (S3 + ILI9341 2,8" + FT6336G) | `MARAUDER_M5STACK_CORE2_AWS` (320x240 + FT6336U) e CYD | `configs/sdkconfig.m5cores3se` (S3 + ILI9341 + FT6X06) |
| Touch | `TOUCH_CTRL_FT6X36` (SensorLib), pinos I2C/RST/INT em `interface.cpp` | `HAS_CAP_TOUCH` + `ft6336.h`, pinos `CTP_SDA/SCL/RST` | `lvgl_touch/ft6x36.c` via Kconfig |
| Rádios / GPS | `bruceConfigPins.CC1101_bus`, `NRF24_bus`, `PN532_bus`, `gps_bus` em `_setup_gpio()` | GPS por serial, NRF24 em algumas placas, sem CC1101 | GPS e SD por Kconfig |
| Esforço | **baixo**: pasta `boards/cyberdeck` copiada do ES3C28P | **médio**: novo `#define` em `configs.h` (arquivo de 3.500 linhas) + `User_Setup_cyberdeck.h` | **médio/alto**: novo `sdkconfig.cyberdeck`; precisa instalar ESP-IDF 6.1 (no Kali) |
| Tamanho do app (referência) | partição própria de 4,4 MB (`factory 0x470000`) | ~1,5 MB na v1.0 (2024); v1.21 deve ser maior | tabela de 4 MB quase cheia (`0x3E0000`) |

## Problemas encontrados
1. **Apps não cabem em 3,5 MB.** Bruce e Ghost provavelmente passam de 3,5 MB. É preciso
   compilar para saber o tamanho real e então refazer o `partitions.csv` (o launcher usa
   ~440 KB e pode ficar com 1 MB).
2. **Área de arquivos disputada.** Bruce (`LittleFS.begin`) e Marauder (`SPIFFS.begin`,
   formata se falhar) usam a partição de rótulo `spiffs`. Juntos, um formataria a do outro.
   Solução: uma partição por firmware (`bruce_fs`, `marauder_fs`) e um patch de uma linha
   em cada `begin()` com o rótulo. O Ghost não usa partição de arquivos (SD + NVS).
3. **NVS compartilhada.** Os três usam a partição `nvs`; namespaces diferentes, então
   convivem. Risco baixo, anotar.
4. **Botão "sair".** Bruce e Marauder redesenham a tela inteira (TFT_eSPI), então um botão
   fixo desenhado por cima some a cada tela. No Ghost (LVGL) dá para pôr um botão permanente
   na camada de cima (`lv_layer_top`). Alternativa para Bruce/Marauder: segurar o dedo ~1 s no
   canto inferior direito (não dispara sem querer e não depende de desenho).

## Proposta de partições (a confirmar depois de compilar)
| Partição | Conteúdo | Tamanho |
|---|---|---|
| `app0` (ota_0) | Launcher | 1 MB |
| `app1` (ota_1) | Bruce | ~4,5 MB |
| `app2` (ota_2) | Ghost ESP | ~4 MB |
| `app3` (ota_3) | Marauder | ~3 MB |
| `bruce_fs`, `marauder_fs` | arquivos de cada um | o que sobrar (~3 MB) |

## Ordem sugerida
1. Bruce (menor esforço, mesmo PlatformIO que já usamos) → mede o tamanho real.
2. Marauder.
3. Ghost (exige ESP-IDF 6.1).
Depois dos três medidos: tabela de partições definitiva + `flash_firmwares.py` + "sair" em cada um.
