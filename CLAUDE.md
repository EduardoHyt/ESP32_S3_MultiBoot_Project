# Regras do projeto ESP32-S3 Multi-Boot Cyber-Deck

## Sistema leve

Não queremos um sistema pesado. Ao propor ou escrever código:

- Prefira soluções simples e diretas. Não adicione camadas, bibliotecas ou dependências sem necessidade clara.
- Não carregue arquivos inteiros do SD na memória. Leia linha por linha (como o `LineReader` já faz).
- Evite alocação dinâmica dentro de loops de desenho e de leitura.
- Antes de adicionar uma funcionalidade nova, confirme que ela cabe na RAM e na PSRAM do aparelho, e registre a medição quando houver.
- Se uma solução ficar mais pesada do que o necessário, proponha a versão mais leve e explique a troca.

## Comandos

O `pio` não está no PATH do Windows: use `~/.platformio/penv/Scripts/pio.exe`.

- Compilar o launcher: `pio run -e esp32-s3-devkitc-1` (grava com `-t upload`; isso grava também a tabela de partições).
- Testes da lógica no PC: `pio test -e native` (um teste: `-f test_native_ruview`). Não rodar testes na env do ESP32.
- Testes do gravador de firmwares: `cd tools && python -m unittest test_flash_firmwares` (patch do Marauder: `test_patch_marauder`) (não use `python -I`: ele bloqueia o import local).
- Gravar Bruce/Ghost/Marauder: `python tools/flash_firmwares.py --port COMx --bruce ... --marauder ... [--dry-run]` (lê os endereços do `partitions.csv`).
- Compilar os firmwares: `tools/build_bruce.sh` e `tools/build_marauder.sh`, no Linux/Kali ou no Windows pelo Git Bash (ex.: `bash tools/build_bruce.sh /c/fw/bruce`). Use pastas curtas (`C:/fw/...`) por causa do limite de caminho do Windows. No Windows o `pio` do Bruce precisa rodar sem `MSYSTEM` (o script já faz `env -u MSYSTEM`); o 1º build do Bruce leva ~25 min. Copie os `.bin` para `firmwares/bin/` (ignorada pelo git).
- Compilar o Ghost: `bash tools/build_ghost.sh /c/fw/ghost` (Ghost v2.2.2, ESP-IDF v6.1). Instalar o ESP-IDF uma vez: `winget install Espressif.EIM-CLI` e `eim install -i v6.1 -t esp32s3 -p C:\esp`. O script chama o `idf.py` pelo PowerShell (o ativador fica em `C:\Espressif\tools\Microsoft.v6.1.PowerShell_profile.ps1`) e já copia o binário para `firmwares/bin/ghost-cyberdeck.bin`. Testes: `cd tools && python -m unittest test_ghost_config test_patch_ghost`.
- Mapa offline (Grande SP, zooms 12–17): `tools/mapa/gerar_mapa.py`. Usa o recorte `C:\mapa\grande_sp.pmtiles` (Protomaps, extraído com o `pmtiles extract` oficial). Instalar uma vez: `python -m venv tools/mapa/.venv` e `tools/mapa/.venv/Scripts/python -m pip install -r tools/mapa/requirements.txt`. Gerar: `tools/mapa/.venv/Scripts/python tools/mapa/gerar_mapa.py --entrada C:/mapa/grande_sp.pmtiles --saida C:/mapa/saida --processos 6`. Se parar, rode de novo: o que já foi gerado é pulado. Conferir: `--vista lon,lat,z,arquivo.png`. Copiar para o SD (FAT32): `robocopy C:\mapa\saida\mapa E:\mapa /E /MT:8`. Testes: `cd tools && python -m unittest test_gerar_mapa`.

## Arquitetura

- Lógica pura (sem Arduino) fica em `include/*.h` e é testada em `test/test_native_*`. `src/main.cpp` só desenha e lê periféricos. Lógica nova entra primeiro no header, com teste.
- Telas do launcher: liga direto no menu, sem senha (o POST roda ao tocar no título do menu) → Geo (GPS, REC, HIST, RADAR) → Histórico / RuView. Detalhes em `docs/arquitetura-geomap-ruview.md`.
- Partições (`partitions.csv`, 16 MB): `app0` launcher 1,5 MB, `app1` Bruce 4,25 MB, `app2` Ghost 4 MB, `app3` Marauder 2,5 MB, `app4` livre 2,75 MB, `spiffs`. Se um firmware crescer, confira a medição antes de mexer na tabela; mudar a tabela exige regravar o launcher e depois os firmwares.
- Os firmwares gravam nas **suas próprias pastas** do SD. O launcher só lê: o `scanHistory` percorre a raiz e as subpastas de 1º nível. Só o trajeto do REC vai para `/geo`. Não altere os firmwares para gravar em outro lugar; ajuste o leitor.
- Ghost ESP fica fora do GeoMap (arquivos `ghost*.csv` são ignorados). Build: `firmwares/ghost/sdkconfig.cyberdeck` (overrides sobre `configs/sdkconfig.crowpanel_advance28` do Ghost) + `patch_ghost.py` ("sair" e `GHOSTESP_OTA_SUPPORTED 0`: o OTA do Ghost gravaria no `app3`/Marauder). Decisões em `docs/superpowers/specs/2026-12-03-ghost-esp-design.md`.
- Joystick 5D no launcher: GPIO 40/41/42/47/48 (cima/baixo/esq/dir/MID, `PIN_JOY_*`), lógica em `joystick_logic.h`. Cada tela publica os alvos que já aceita por toque com `focusSet`; o joystick move o cursor e o MID vira um toque no alvo (via `tapLatch`). LFT sem alvo à esquerda = voltar (toca no alvo `backIdx`); o RST do módulo (GPIO 4) no launcher também é voltar (`JoyEvent::Back`). Na Geo com REC ligado não há voltar pelo joystick (o "sair" pararia a gravação). O menu lembra o item de onde saiu (`focus_enter`). No menu o touch usa os mesmos `MENU_TARGETS` (`focus_hit`, margem `MENU_TOUCH_PAD` = 10 px): toque fora dos nomes não faz nada. Spec: `docs/superpowers/specs/2026-12-04-launcher-opcao-b-design.md`.
- Mapa no Histórico (`runMapView`): tocar num arquivo abre o mapa (quadrados `/mapa/<z>/<x>/<y>.565` do SD, lidos linha a linha direto no `menuFb`) com os pontos por cima; lógica em `map_logic.h` (pixels do zoom 17, recortes, ajuste, ponto tocado, texto do quadro). Os pontos (até `MAP_MAX_POINTS` = 40.000, 16 B cada, com a posição da linha no arquivo) e as posições de tela ficam na PSRAM só enquanto o mapa está aberto; o toque num ponto relê só aquela linha (`seek`). O laço do mapa não usa `idle()` (lê o touch com `ft6336_sample` para o arraste, `drag_update`), mas chama `gpsPoll`/`geoRecTick`. Joystick: setas movem o mapa, MID (ao soltar) mostra a rede sob a mira, MID segurado 600 ms (`joy_hold`) alterna mapa/botões, RST volta. Sem PSRAM: o detalhe antigo (`showHistoryDetail`). Spec: `docs/superpowers/specs/2026-12-04-mapa-offline-design.md`.
- Mapa ao vivo (Geo > `MAPA`, `runLiveMap`): zoom 16 seguindo o GPS (arrastar solta, `CENTRO` volta), seta de rumo acima de 3 km/h, trajeto do REC (últimos 5.000 pontos), redes antigas dos arquivos WiGLE num raio de 3 km (carregadas no 1º fix, recarregadas a 1,5 km do centro da carga; só `gpsPoll` durante a carga, o REC pausa) e redes ao vivo do Wi-Fi do launcher (`WiFi.scanNetworks` assíncrono a cada 5 s, ativo; até 2.000 redes em `wigle_writer.h`/`live_upsert`). Com o REC ligado e fix, cada rede vista vai para `/geo/wifi_AAAAMMDD_HHMMSS.csv` (WiGLE 1.4, flush a cada 5 s). O Wi-Fi só liga nesta tela: toda saída passa por `liveExit()` (`WiFi.mode(WIFI_OFF)`, fecha o log, libera a PSRAM). Desenho e entrada são os mesmos da análise (`mapDrawTiles`, `mapInput`).
- "sair" dos firmwares: toque longo (~1 s) no canto inferior direito, ou botão físico GPIO 4 para GND (`EXIT_BUTTON_PIN` em `exit_logic.h`, `launcher_exit_button_hold` em `launcher_exit.h`). Qualquer firmware novo precisa chamar as duas.
- Cartão microSD: **FAT32**. Cartão de 64 GB (SDXC) vem em exFAT e não é lido; formate com GUIFormat ou `mkfs.vfat -F 32`.

## Armadilhas conhecidas

- O `idle()` também grava o trajeto (`geoRecTick`) quando o REC está ligado: não chame `idle()` no meio de uma leitura linha a linha do SD; nesses laços use só `gpsPoll()`. Tela nova que espera toque deve limpar o latch (`tapLatch = TapLatch();`) depois de desenhar.
- Tela nova precisa chamar `focusSet` depois de desenhar; sem isso o joystick continua com os alvos da tela anterior (e o MID "toca" em lugar errado).
- Esperas de tela: `idle(ms)` guarda o toque no latch; `idle(ms, false)` **descarta** o toque. Em laço que espera um toque (sair, fechar modal) use `idle(ms)`; `false` só para transições de tela.
- Leitura de arquivo do SD em tela: leia por linhas, leia o GPS (`gpsPoll`) a cada poucas dezenas de linhas, deixe o "sair" cancelar e limite as linhas lidas (`HIST_DETAIL_MAX_LINES`).
- O launcher fixa `platform = espressif32@9.0.0`. Sem versão, o PlatformIO usa a `espressif32` que o build do Bruce instala (pioarduino 55.x, core 3.3.9), e o link falha com `multiple definition of 'spi'` (TFT_eSPI x SmartRC-CC1101).
- `build_marauder.sh` altera o `cpp_flags` global do `~/.arduino15` (guarda backup `.orig-cyberdeck`).
- Ghost: o Git Bash repassa `MSYSTEM` ao PowerShell mesmo com `env -u`; o `build_ghost.sh` remove a variável dentro do PowerShell. O CMake do Ghost exige `sdkconfig.defaults` na raiz e altera o Kconfig de Wi-Fi do ESP-IDF instalado (como no CI dele). Na v2.2.2, NFC sem `CONFIG_NFC_CHAMELEON=y` não linka.

## Medições registradas

Launcher, build `esp32-s3-devkitc-1` (2026-12-04, `espressif32@9.0.0`, core 4.0.0, com o joystick 5D e sem os botões "(i)" do menu, após a revisão de 2026-12-04): RAM 31.968 B de 327.680 B (9,8%), flash 454.265 B de 1.572.864 B (28,9%). Antes do joystick (2026-12-03, com o framebuffer do menu): 31.808 B e 453.285 B. Antes (2026-12-02, sem framebuffer): 31.520 B e 445.749 B; sem RuView eram 31.184 B e 440.693 B. Binários (2026-12-03, com o botão de sair): Bruce 4.157.376 B (RAM estática 128.664 B), Marauder 1.753.888 B (variáveis globais 77.424 B; 1.748.224 B em 2026-12-05, sem a atualização pelo SD), Ghost 3.681.808 B em `app2` de 4.194.304 B (folga 512.496 B, 2026-12-04, com o coredump desligado; antes 3.705.632 B; DIRAM estática 273.292 B de 341.760 B, 80%; o Ghost usa a PSRAM para alocação dinâmica). O launcher usa a PSRAM só para o framebuffer do menu (`menuFb`, 320x240x16 bpp = 153.600 B); sem PSRAM ele desenha direto na tela. Com o mapa ao vivo e o Wi-Fi (2026-12-05, `lib_deps` com versões fixas e o conserto da grade da Geo): RAM 56.320 B (17,2%), flash 1.097.844 B de 1.572.864 B (69,8%; o Wi-Fi sozinho somou ~631 KB, acima do ~1 MB estimado no spec; folga de 475 KB no `app0`); com o mapa ao vivo aberto, PSRAM ~1,1 MB (redes antigas 800.000 B, posições de tela 200.000 B, redes ao vivo ~104 KB, trajeto 40.000 B), liberada ao sair. Sem o Wi-Fi (fase 3): RAM 32.448 B, flash 466.333 B. Com o mapa no Histórico (2026-12-05): RAM 32.400 B, flash 462.057 B (29,4%); com o mapa aberto, PSRAM +800 KB (pontos 640.000 B + posições de tela 160.000 B), liberada ao sair. Mapa offline (2026-12-05, Grande SP, zooms 12–17, 6 processos): 176.586 quadrados (z12 156, z13 575, z14 2.160, z15 8.455, z16 33.264, z17 131.976), ~23,1 GB (22 GiB), gerados em 196 s. Atualize esta seção ao adicionar funcionalidade (regra "Sistema leve").

## Pendências (precisam do aparelho)

Roteiro completo, na ordem: `docs/checklist-primeira-ligacao.md`.

- Atualização própria dos firmwares (verificado em 2026-12-05): o Bruce do commit usado não tem atualização própria (o binário não chama `esp_ota_begin`/`Update`; o único `esp_ota` é o do "sair"). O Marauder v1.21.0 tinha a atualização pelo SD (`SDInterface::runUpdate`, menu "Update" e comando `update -s`), que gravaria no `app4`: o `patch_marauder.py` a desliga (aviso na tela, nada é gravado; teste em `tools/test_patch_marauder.py`). O Ghost já tem o OTA desligado. Se atualizar o Bruce para outra versão, conferir de novo. No aparelho: abrir o "Update" do Marauder e ver o aviso.
- SD trocado com o aparelho ligado: conferir que o REC/HIST voltam a ler o cartão novo (`ensureSd` remonta) e o que acontece se o cartão sair no meio do REC.

- Mapa no Histórico, no aparelho: cores dos quadrados (se água/avenidas saírem com cor trocada, `MAP_BYTES_SWAP = true`), tempo de redesenho (meta < 0,5 s; arrastar redesenha a cada 80 ms), arraste com o dedo, toque num ponto (SSID/sinal/MAC), joystick no mapa (setas, MID, MID segurado, RST) e arquivo com mais de 40 mil pontos (título `PARCIAL`).
- Mapa ao vivo no aparelho: Wi-Fi varrendo junto com a tela e o SD no SPI, tempo de redesenho seguindo o GPS, seta e rumo, recarga das redes antigas ao andar 1,5 km, arquivo `/geo/wifi_*.csv` abrindo no Histórico e aceito pelo wigle.net, consumo de bateria com o Wi-Fi.
- Joystick 5D no aparelho: cursor em cada tela, MID abre o item, LFT sai da Geo/Histórico/RuView, segurar baixo repete; conferir se o LED RGB da DevKit no GPIO 48 interfere.
- Testar no hardware: touch, GPS, REC, HIST, RADAR, botão de sair no Bruce e no Marauder, gravação das partições novas.
- Zona de "sair" por toque do Marauder usa coordenadas cruas do painel (em pé): confirmar o canto no aparelho. O botão físico é lido no `loop()` do Marauder (patch em `esp32_marauder.ino`, verificado contra o commit fixado) e na leitura do touch.
- Fazer uma varredura real com Marauder e Bruce e conferir pasta, nome e formato dos arquivos (o RuView e o HIST reconhecem cabeçalho `WigleWifi` ou nome `wardrive*`).
- O RuView abre o 1º arquivo WiGLE da lista (ordem por nome, não por data).
- Ghost ESP no aparelho: orientação e calibração do touch (`LV_FT6X36_SWAPXY`/`INVERT_X` em `sdkconfig.cyberdeck`), SPI compartilhado (tela + SD + CC1101 + NRF24), PN532 no mesmo I2C do touch, botão GPIO 4 e toque longo voltando ao launcher.

## Git

- Repositório: `EduardoHyt/ESP32_S3_MultiBoot_Project` (privado). Autor dos commits: `EduardoHyt <duhayata@gmail.com>` (já configurado neste repo). O `gh` tem duas contas logadas; confira com `gh auth status` qual está ativa antes de criar PR ou fazer push.
- O histórico foi reescrito (autor trocado) em 2026-12-02; a cópia original está em `../ESP32_S3_MultiBoot_Project_backup.git`.
- PRs #1 (`feature/geomap-ruview`) e #2 (`revisao/fix-wigle-colunas`) já foram mesclados na `main`. Crie uma branch nova para cada etapa.
- Commits e push só quando o usuário pedir.
