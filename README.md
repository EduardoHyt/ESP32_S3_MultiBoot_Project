# ESP32-S3 N16R8 Multi-Boot Cyber-Deck Project

Projeto completo para **VS Code + PlatformIO** com launcher estilo Matrix que liga direto no menu (sem senha), diagnóstico de hardware sob demanda (POST), suporte a múltiplos firmwares via tabela de partições OTA (`partitions.csv`) e módulo integrado **Geo Exploit / RuView**.

## Estrutura da Pasta
- `platformio.ini`: Configuração do ESP32-S3 N16R8 (16MB Flash / 8MB OPI PSRAM) e pinagem `TFT_eSPI`.
- `partitions.csv`: Mapa de memória dos 16MB de Flash: Launcher em `app0` (`ota_0`), Bruce em `app1` (`ota_1`, 4,25 MB), GhostESP em `app2` (`ota_2`, 4 MB), Marauder em `app3` (`ota_3`, 2,5 MB), `app4` (`ota_4`, 2,75 MB) livre e, no fim, `nvs` (configurações), `spiffs` (Bruce) e `marauder` (Marauder). Vindo de uma tabela anterior a 2026-12-10, apague a área final uma vez: `esptool --chip esp32s3 erase-region 0xF10000 0xF0000`. Ao mudar a tabela, regrave o launcher (grava a tabela) e depois os firmwares com `tools/flash_firmwares.py`, pois os endereços dos apps mudam.
- `include/pinout_config.h`: Pinagem unificada do SPI compartilhado (TFT, MicroSD, CC1101, NRF24), I2C (PN532), touch XPT2046 no SPI, UART (GPS NEO-M8L) e IR.
- `include/xpt2046.h` + `include/touch_logic.h`: Driver do touch resistivo XPT2046 (pela TFT_eSPI) e a lógica de calibração.
- `include/launcher_exit.h` + `include/exit_logic.h`: Botão "sair" reutilizável (para colar nos firmwares).
- `include/gps_logic.h`: Estado do GPS (`SEM DADOS` / `BUSCANDO SATS` / `FIX OK`) e linha de status da tela Geo.
- `include/geo_log.h`: Gravação do trajeto (nome do arquivo, formato da linha, distância).
- `include/history_logic.h`: Histórico (reconhece os arquivos, lê lat/lon, desenha na tela).
- `include/rf_check.h`: Interpretação das leituras do CC1101 e do NRF24 no POST.
- `include/joystick_logic.h`: Joystick 5D (debounce, foco nos alvos de cada tela, MID segurado).
- `include/sd_info.h`: Linha do microSD no POST.
- `include/line_reader.h`: Leitura do SD linha a linha, com a posição de cada linha.
- `include/map_logic.h`: Mapa offline (projeção, quadrados, toque num ponto, seta e trajeto ao vivo).
- `include/wigle_writer.h`: Gravação das redes vistas ao vivo no formato WiGLE.
- `tools/mapa/`: Gerador do mapa offline da Grande SP (ver "Mapa offline").
- `firmwares/`: Configuração e patches do Bruce, do Ghost e do Marauder para a placa.
- `tools/flash_firmwares.py`: Grava Bruce/Ghost/Marauder nas partições certas.
- `tools/build_bruce.sh`, `tools/build_marauder.sh`, `tools/build_ghost.sh`: Compilam cada firmware para a placa (o Ghost v2.2.3-pre4 precisa do ESP-IDF v6.1; ver `CLAUDE.md`). Configuração e patch do Ghost em `firmwares/ghost/`.
- `test/`: Testes de lógica que rodam no PC (`pio test -e native`).
- `src/main.cpp`: Código-fonte principal do Bootloader/Launcher Matrix e do módulo Geo Exploit / RuView.
- `include/ruview_logic.h`: Lógica pura do RuView (redes mais fortes, distância, barra).
- `docs/arquitetura-geomap-ruview.md`: Arquitetura do GeoMap e do RuView (o que existe, formatos, memória, pendências).
- `tools/convert_icons.py`: Script Python para converter suas imagens originais (`.png`/`.jpg`) nos arrays `RGB565` exatos para a tela TFT.
- `simulator/index.html`: Simulador visual da tela 320x240 para testar direto no VS Code (Live Server) ou navegador.

## Como usar no VS Code
1. Abra a pasta `ESP32_S3_MultiBoot_Project` no **VS Code** (`Arquivo > Abrir Pasta...`).
2. Certifique-se de ter a extensão **PlatformIO IDE** instalada.
3. Coloque suas 4 imagens na pasta `assets/icons/` e rode:
   ```bash
   cd tools
   pip install pillow
   python convert_icons.py ../assets/icons/bruce.png ../assets/icons/ghost.png ../assets/icons/marauder.png ../assets/icons/geomap.png
   ```
4. Compile e faça o upload pelo ícone de seta (`PlatformIO: Upload`) na barra inferior do VS Code.

## Ligações (montagem)
Guia de bancada com cada fio, a ordem de montagem e o diagnóstico esperado: `docs/hardware/ligacoes.html` (abre no navegador).

## Tela ST7789 e touch resistivo XPT2046
- A tela é o módulo vermelho 2,8" "TPM408-2.8": controlador **ST7789** (`ST7789_DRIVER`, cores BGR, sem inversão) e touch **resistivo XPT2046** no mesmo SPI da tela.
- Ligação do touch: `T_CLK` → GPIO 12, `T_DIN` → GPIO 11, `T_DO` → GPIO 13 (os três junto com a tela), `T_CS` → GPIO 2 (`TOUCH_CS`), `T_IRQ` sem ligação.
- Tela, touch e SD usam um único objeto SPI (`spiBus()`, o da TFT_eSPI). Não use o `SPI` global.
- Calibração (2026-12-09): X 142–3805, Y 206–3781, eixos trocados, sem inversão (`XPT_CAL_*` em `include/xpt2046.h`). Para refazer, grave com `-DTOUCH_DEBUG`: a tela pede um toque em cada canto e mostra os valores novos.

## Botão "sair" e retorno ao launcher
- O launcher fica em `ota_0`. Os firmwares mostram um botão pequeno "sair" no canto inferior direito.
- Ao tocar em "sair", a função `launcher_exit_reboot()` aponta o boot para `ota_0` e reinicia.
- **Botão físico (opcional):** um botão entre o GPIO 4 e o GND; segurar ~1 s faz o mesmo. Independe do touch, então funciona mesmo com a tela travada. Vale no Bruce, no Marauder e no Ghost (`launcher_exit_button_hold()`; no Ghost o botão funciona desde o início do boot).
- Não há senha: ao ligar, ou ao voltar de um firmware pelo "sair", o aparelho entra **direto no menu**. O diagnóstico (POST) não roda sozinho: toque no **título "ESP32-S3 MULTI-BOOT"** (canto superior esquerdo do menu) para executá-lo. Se o touch não responder, o menu mostra um aviso em vermelho.
- Para usar num firmware: copie `exit_logic.h` e `launcher_exit.h` e chame `launcher_exit_draw(callbackDeDesenho)` e `launcher_exit_check(x, y)` a cada toque.

## GPS básico (NEO-M8L-01A-81)
- Só o TX do módulo é ligado, no GPIO 17 (UART1, 9600 baud), e é lido continuamente pelo `TinyGPSPlus` em todas as telas.
- No POST aparece `[OK] GPS NMEA` se chegou uma sentença válida em até 1,5 s e `[FAIL] GPS NO DATA` se não chegou (verifique fiação e alimentação). O fix de satélite não é exigido no POST.
- A tela Geo mostra estado, satélites, hora UTC e lat/lon, atualizados a cada ~1 s. Para conseguir fix, teste perto de uma janela ou ao ar livre.

## Gravação do trajeto (REC) e histórico (HIST)
- Na tela Geo, **REC** (canto inferior esquerdo) liga/desliga a gravação. Só grava com fix: um ponto por segundo em `/geo/AAAAMMDD_HHMMSS.csv` (hora UTC), colunas `utc,lat,lon,alt_m,sats,hdop`. O arquivo é salvo no cartão a cada 5 s, então desligar pela chave perde no máximo os últimos segundos. A gravação **continua no HIST e no RADAR** (um "REC" vermelho aparece no título); só o "sair" da tela Geo para o menu encerra o arquivo. Enquanto o detalhe do histórico lê um arquivo grande, a gravação pausa por alguns segundos.
- **HIST** abre a lista de varreduras do cartão: trajetos do launcher `[GEO]` e wardriving no formato WiGLE `[WIG]` (Marauder/Bruce). Procura `.csv`/`.log` na raiz e nas pastas de 1º nível e reconhece pelo conteúdo, então não importa a pasta onde cada firmware grava.
- Tocar num item mostra pontos/redes, início e fim, distância (trajeto) e o desenho dos pontos. "sair" volta.
- **MAPA** (mapa ao vivo) mostra o mapa da Grande SP seguindo o GPS, com:
  - a seta de rumo;
  - o trajeto do REC;
  - as redes dos arquivos WiGLE num raio de 3 km;
  - as redes que o Wi-Fi do launcher capta agora, com contorno branco.
  - **CENTRO** volta a seguir a posição depois de arrastar o mapa.
  - Com o REC ligado, as redes captadas são gravadas em `/geo/wifi_AAAAMMDD_HHMMSS.csv` (WiGLE 1.4), que abre no HIST e pode ser enviado ao wigle.net.
  - O Wi-Fi só fica ligado nesta tela. A varredura é ativa: o aparelho envia "probe requests".
- **RADAR** (RuView) lista as 8 redes mais fortes vistas no fim de um arquivo WiGLE, com SSID, MAC, RSSI, distância estimada (10^((-59 - RSSI)/20) m, grosseira) e uma barra de proximidade. **TROCA** passa para o próximo arquivo WiGLE. Lê as pastas dos firmwares como o HIST, sem mudar o Marauder nem o Bruce.
- **Cartão microSD:** use **FAT32**. Cartões de 64 GB (SDXC) vêm em exFAT, que o launcher não lê; no Windows use o GUIFormat (o formatador normal não faz FAT32 acima de 32 GB) ou `mkfs.vfat -F 32` no Linux.
- Os arquivos também abrem no PC (Excel) e os de wardriving podem ser enviados ao wigle.net.

## POST dos rádios
- **CC1101:** lê o registrador VERSION. `[OK]` com a versão, `[FAIL] NAO RESPONDE` (0x00/0xFF: fiação, CS ou alimentação) ou `[WARN] RESPOSTA 0x..` (algo respondeu, mas não parece um CC1101).
- **NRF24L01:** lê o registrador SETUP_AW (1..3 = ok), com as mesmas três saídas.

## Gravar os firmwares nas partições
```bash
pio run -e esp32-s3-devkitc-1 -t upload      # launcher (ota_0) + bootloader + tabela
python tools/flash_firmwares.py --port COM5 --bruce bruce.bin --ghost ghost.bin --marauder marauder.bin
python tools/flash_firmwares.py --port COM5 --marauder marauder.bin --dry-run   # só confere
```
No Windows, use o Python do PlatformIO: `PYTHONUTF8=1 ~/.platformio/penv/Scripts/python.exe` no lugar de `python`.

- `--launcher firmware.bin` grava só o launcher, sem a tabela.
- `--voltar bruce` grava a versão anterior (o script guarda as 3 últimas em `firmwares/bin/gravados`).
- `--manual` é para quando a placa não responde: segure BOOT, aperte RST, solte BOOT.

O script lê os endereços do `partitions.csv` (`app1` Bruce, `app2` Ghost, `app3` Marauder), recusa imagem de outro chip ou maior que a partição e aceita imagem "merged" (extrai só o app). Atenção: cada firmware precisa ter sido compilado para ESP32-S3 com a pinagem deste projeto.

## Mapa offline (Grande SP)

O Histórico e o MAPA ao vivo desenham as ruas por baixo dos pontos (spec `docs/superpowers/specs/2026-12-04-mapa-offline-design.md`). O mapa é gerado uma vez no PC e copiado para o SD:

1. **Baixe o recorte da Grande SP**:
   - Baixe o `pmtiles` oficial: https://github.com/protomaps/go-pmtiles/releases.
   - Rode `pmtiles extract https://build.protomaps.com/AAAAMMDD.pmtiles C:\mapa\grande_sp.pmtiles --bbox=-47.21,-24.06,-46.18,-23.18 --maxzoom=15`.
   - São ~133 MB.
2. **Instale as dependências do gerador**, uma vez: `python -m venv tools/mapa/.venv` e `tools/mapa/.venv/Scripts/python -m pip install -r tools/mapa/requirements.txt`.
3. **Gere o mapa**: `tools/mapa/.venv/Scripts/python tools/mapa/gerar_mapa.py --entrada C:/mapa/grande_sp.pmtiles --saida C:/mapa/saida`.
   - O resultado são 176.586 arquivos `.565` (256x256, RGB565), ~23 GB.
   - Se parar no meio, rode de novo: continua de onde estava.
4. **Copie para o SD**: `robocopy C:\mapa\saida\mapa E:\mapa /E /MT:8`, trocando `E:` pela letra do cartão.
   - O cartão precisa estar em **FAT32**: o de 64 GB vem em exFAT e precisa ser formatado com o GUIFormat.

Dados do mapa © OpenStreetMap (licença ODbL), via Protomaps.

## Testes
```bash
pio test -e native     # lógica de touch, sair, GPS, gravação, histórico e rádios (precisa de gcc no PC)
cd tools && python -m unittest discover -p "test_*.py"   # ferramentas (o do mapa precisa do .venv dele)
pio run -e esp32-s3-devkitc-1
```
