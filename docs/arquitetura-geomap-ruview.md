# Arquitetura: GeoMap e RuView

> **Atenção:** documento histórico. As medições e decisões atuais estão no `CLAUDE.md`.

**Data:** 2026-12-02, atualizado em 2026-12-05 (mapa offline, mapa ao vivo e Wi-Fi) · **Branch:** `spec/mapa-offline`
Complementa `docs/superpowers/specs/2026-12-02-geomap-ruview-design.md` (intenção) e o plano de mesmo nome. Este documento descreve **o que o código faz hoje** e o que ainda é só plano.

## 1. Visão geral

O launcher (`ota_0`) tem um módulo único, **Geo Exploit / RuView**, com duas telas: a tela **Geo** (GPS ao vivo, gravação do trajeto) e o **Histórico** (lista e desenho das varreduras gravadas no SD). O **GeoMap** é o desenho de pontos sobre uma caixa lat/lon; o **RuView** é o radar de redes com distância estimada pelo RSSI.

```
        Marauder / Bruce (firmwares em app3 / app1)
        gravam WiGLE nas SUAS pastas  ───►  /<pasta do firmware>/*.csv|.log  (microSD, FAT32)
                                                 │
        Launcher: botao REC grava trajeto ──► /geo/*.csv   (utc,lat,lon,alt_m,sats,hdop)
                                                 │
                     scanHistory() le a raiz e as subpastas de 1o nivel

   GPS NEO-M8L ──UART1──► gpsPoll() ──► TinyGPSPlus ──► gpsCurrentState()
                                                          │
   ┌──────────────── tela Geo (STATE_GEO_RUVIEW) ◄────────┤
   │   [REC/PARAR]  [HIST]  [RADAR]  [MAPA]  [sair]       │
   │        │           │        │                        │
   │   geoRecTick()     │        └──► STATE_RUVIEW        │
   │   1 ponto/s c/ fix │             rvLoad() ► 8 redes mais fortes do
   │                    │             fim do arquivo, com RSSI e distancia
   │                    └──► STATE_HISTORY
   │                          scanHistory() ► lista (histList, ate 64)
   │                          runMapView() ► mapa do SD + pontos (sem PSRAM:
   │                          showHistoryDetail(), o detalhe antigo)
   │   [MAPA] ► runLiveMap(): segue o GPS, trajeto, redes antigas no raio
   │            e Wi-Fi ao vivo (grava /geo/wifi_*.csv com o REC)
   └──────────────────────────────────────────────────────┘
```

## 2. Estado de cada parte

| Parte | Estado | Onde |
|---|---|---|
| GPS ao vivo na tela Geo | Feito | `drawGpsInfo`, `gps_logic.h` |
| Gravar trajeto do GPS (REC) | Feito | `geoRecTick`, `geo_log.h` |
| Histórico: lista e detalhe de trajetos e WiGLE | Feito | `scanHistory`, `showHistoryDetail`, `history_logic.h` |
| Pontos WiGLE coloridos por RSSI | Feito: no mapa do histórico e no mapa ao vivo | `rssi_color`, `wigle_rssi` |
| Tela RuView (botão RADAR): 8 redes mais fortes, RSSI, distância e barra | Feito, **sem teste no aparelho** | `runRuViewApp`, `ruview_logic.h` |
| Marauder e Bruce gravando em pastas próprias | Sem mudança nos firmwares (abordagem B); **falta confirmar no SD quais pastas e formatos eles usam** | spec, seção 9 |
| Mapa de fundo (Grande SP, zooms 12–17, `/mapa` no SD) | Feito, **sem teste no aparelho**; gerado no PC por `tools/mapa/gerar_mapa.py` | `map_logic.h`, `mapDrawTiles` |
| Mapa no Histórico: arrastar, zoom, toque no ponto (SSID/sinal/MAC), joystick | Feito, **sem teste no aparelho** | `runMapView`, `mapInput` |
| Mapa ao vivo (Geo > MAPA): GPS, seta, trajeto, redes antigas em 3 km | Feito, **sem teste no aparelho** | `runLiveMap` |
| Wi-Fi ao vivo e gravação WiGLE com o REC | Feito, **sem teste no aparelho** | `liveWifiTick`, `wigle_writer.h` |

A tela Geo mostra o GPS e uma grade decorativa. As redes aparecem ao abrir um arquivo no **Histórico** (mapa com os pontos coloridos por RSSI), no **MAPA** ao vivo ou no **RuView** (lista das mais fortes). O radar não tem direção: o RSSI dá só a distância estimada, então o RuView lista e usa uma barra de proximidade em vez de posicionar as redes num círculo.

## 3. Camadas e arquivos

Regra do projeto: lógica pura em `include/*.h` (sem Arduino, testada no PC com `pio test -e native`); `src/main.cpp` só desenha e lê periféricos.

| Header | Responsabilidade |
|---|---|
| `gps_logic.h` | Estado do GPS (`NoData`/`Searching`/`Fix`) e texto da linha de status |
| `geo_log.h` | Pasta `/geo`, cabeçalho do trajeto, nome do arquivo, linha CSV, distância por haversine |
| `geo_source.h` | Filtro de arquivos: aceita `.csv`, ignora prefixo `ghost` |
| `history_logic.h` | Classifica o arquivo (`GeoTrack`/`Wigle`), campos CSV, colunas lat/lon/RSSI pelo cabeçalho, caixa lat/lon (`GeoBox`) e projeção para a tela |
| `rssi_logic.h` | `wigle_rssi` (valida -127..0 dBm), `estimate_distance_m`, `rssi_color` |
| `ruview_logic.h` | RuView: `rv_parse` (MAC, SSID, RSSI), tabela fixa das 8 mais fortes (`rv_add`, `rv_sort`), janela no fim do arquivo, texto de distância e barra |
| `touch_logic.h` | Latch de toque (`TapLatch`) para não perder toques durante esperas; arraste do mapa (`drag_update`) |
| `joystick_logic.h` | Joystick 5D: debounce, repetição, foco nos alvos, MID segurado (`joy_hold`), conserto da grade da Geo |
| `line_reader.h` | Leitor de linhas com buffer de 512 B, com a posição de cada linha no arquivo (`lineStart`) |
| `map_logic.h` | Mapa: pixels do zoom 17, recortes dos quadrados, ajuste, ponto tocado, texto do quadro, raio, seta e trajeto |
| `wigle_writer.h` | Linha e cabeçalho WiGLE 1.4 do launcher, nome `/geo/wifi_*.csv` e tabela das redes ao vivo |
| `sd_info.h` | Linha do microSD no POST (tamanho real ou "use FAT32") |

## 4. Formatos de dados

- **Trajeto do launcher:** `utc,lat,lon,alt_m,sats,hdop`, um ponto por segundo com fix, arquivo `/geo/AAAAMMDD_HHMMSS.csv` (ou numerado, sem hora válida).
- **WiGLE CSV (Marauder/Bruce):** cabeçalho `WigleWifi...` e linha `MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,...`. As colunas de lat/lon/RSSI são lidas **pelo nome no cabeçalho** (versões 1.4 e 1.6 mudam a posição); sem cabeçalho, vale o padrão 1.4 (lat 6, lon 7, RSSI 5, 11 colunas).
- **SSID com vírgula sem aspas** (o Marauder não usa aspas): a linha tem campos a mais, e as colunas depois do SSID são deslocadas (`history_extra`/`history_col`, até 3 vírgulas). O RuView junta o SSID de volta. Trajetos do launcher exigem o número exato de campos.
- **Linhas rejeitadas:** campos a menos, a mais por outro motivo (mais de 3 vírgulas no SSID), lat/lon inválidos ou `(0,0)`. RSSI vazio, não numérico ou fora de -127..0 dBm cai na cor padrão (ciano).
- **Cores por RSSI:** ≥ -60 verde, -61..-75 amarelo, ≤ -76 vermelho (faixas são decisão de projeto, ajustáveis).
- **Mapa no SD:** `/mapa/<z>/<x>/<y>.565`, quadrado 256x256 em RGB565 big-endian (131.072 B, sem cabeçalho), zooms 12–17. O sprite de 16 bpp da TFT_eSPI guarda as cores na mesma ordem, então a cópia é direta (`MAP_BYTES_SWAP = false`).
- **Redes do launcher:** `/geo/wifi_AAAAMMDD_HHMMSS.csv`, WiGLE 1.4 (SSID entre aspas quando tem vírgula ou aspas).
- **Distância:** `d = 10^((-59 - RSSI) / 20)` m (1 m a -59 dBm, expoente 2,0). É uma estimativa grosseira; paredes e antena mudam muito o resultado.

## 5. Fluxos

**Gravar (REC):** botão REC → `geoRecStart` → `geoRecTick` é chamado pelo `idle()`, então grava 1 ponto/s com fix em **qualquer tela do módulo** (Geo, HIST, RADAR), não só na Geo; `flush` a cada 5 s porque a chave pode cortar a energia. A tela Geo redesenha o status pela flag `geoRecChanged`; HIST e RADAR mostram um "REC" vermelho no título. O botão PARAR ou o "sair" da tela Geo para o menu fecham o arquivo. Pausa curta: enquanto o detalhe do histórico ou o RuView leem um arquivo do SD, o laço de leitura só lê o GPS (não grava). Se o arquivo do mesmo segundo já existe, usa nome numerado (sem cabeçalho duplicado).

**Histórico:** `scanHistory` percorre a raiz do SD e as subpastas de 1º nível (por isso acha `/geo`), classifica cada `.csv`/`.log` pela 1ª linha e guarda até 64 entradas (`HistEntry`, caminhos de até 71 caracteres; maiores são ignorados). `showHistoryDetail` faz duas passadas por linha, sem carregar o arquivo inteiro: (1) resumo e caixa lat/lon, (2) desenho. Limite de 40.000 linhas por passada (mostra "(PARCIAL)"), e o "sair" cancela.

**RuView:** `runRuViewApp` chama `scanHistory`, pega o primeiro arquivo WiGLE da lista e `rvLoad` lê o cabeçalho (3 primeiras linhas, para achar a coluna do RSSI) e só os **últimos 24 KB** (`RV_TAIL_BYTES`, ~240 linhas), linha a linha. Cada MAC fica com o maior RSSI visto; a tabela guarda as 8 mais fortes. **TROCA** passa para o próximo arquivo WiGLE; "sair" volta à tela Geo. Redes sem posição (sem fix) entram, porque estar perto não exige lat/lon. Arquivos `.log` sem cabeçalho usam as colunas padrão do WiGLE 1.4.

**Entrada de toque:** `idle(ms)` lê GPS e touch e guarda o toque no latch; `takeTap` entrega primeiro o toque guardado. Esperas que descartam toque (`idle(ms, false)`) são só para transições de tela.

## 6. Memória e desempenho (medições)

As medições atuais (com o mapa e o Wi-Fi: RAM 56.320 B, flash 1.097.844 B; PSRAM de até ~1,1 MB com o mapa ao vivo aberto) estão no `CLAUDE.md`, seção "Medições registradas". Histórico, build do launcher (`esp32-s3-devkitc-1`, 2026-12-02), antes e depois do RuView:

| | RAM | Flash |
|---|---|---|
| Sem RuView | 31.184 B (9,5%) | 440.693 B (28,0%) |
| Com RuView | 31.536 B (9,6%) | 446.853 B (28,4%) |
| Sem a senha/tela de bloqueio | 31.520 B (9,6%) | 445.365 B (28,3%) |
| REC em todas as telas do módulo | 31.520 B (9,6%) | 445.749 B (28,3%) |

Totais: 327.680 B de RAM e 1.572.864 B de flash (slot do launcher). É medição estática: não inclui pilha nem heap em uso.

- Nenhum arquivo inteiro vai para a RAM: `LineReader` lê em blocos de 512 B e as linhas ficam em buffers de 256 B na pilha.
- `histList` ocupa ~5 KB estáticos (64 × ~80 B) e a tabela do RuView ~0,5 KB (8 × 44 B). A PSRAM guarda o framebuffer do menu e, só enquanto as telas do mapa estão abertas, os pontos e as redes.
- Sem alocação dinâmica nos laços de leitura e de desenho.
- **Ainda não medido:** pilha máxima do detalhe do histórico, tempo de leitura de um WiGLE grande e quantos pontos cabem de forma útil na tela de 304×168 px. Medir no aparelho antes de aumentar `HIST_MAX` ou o limite de linhas.

## 7. Limitações conhecidas

- **Cartão SD de 64 GB (SDXC):** o launcher usa `SD.begin`, que só lê **FAT32**. Cartões SDXC vêm em **exFAT**, e o Windows não formata 64 GB em FAT32 pelo menu normal: use uma ferramenta como o GUIFormat, ou `mkfs.vfat -F 32` no Linux. O Bruce e o Marauder também esperam FAT32. O tamanho do cartão não afeta a RAM; o que limita é o histórico (64 arquivos) e os 24 KB lidos por arquivo no RuView.
- Com muitos arquivos no cartão, a lista do histórico para em 64 e mostra "(LIMITE)". Apague ou mova varreduras antigas se isso incomodar.
- O SD é compartilhado por SPI com tela e rádios: não há gravação simultânea entre o launcher e os firmwares (cada um roda sozinho, em partição própria).
- Sem o mapa copiado no SD (`/mapa`), o fundo fica preto com a grade e os pontos aparecem do mesmo jeito.
- Ghost ESP fica fora do GeoMap por decisão do projeto (arquivos `ghost*.csv` são ignorados).
- A estimativa de distância depende do RSSI gravado pelo firmware; sem a coluna RSSI não há cor nem distância.

## 8. Próximos passos (para fechar o RuView)

1. Fazer uma varredura real com o Marauder e outra com o Bruce e conferir no SD a **pasta, o nome e o formato** de cada arquivo (cabeçalho WiGLE, coluna RSSI). Se algum não for reconhecido por `history_classify`, ajustar o leitor (não o firmware).
2. Testar o RuView no aparelho: tempo de leitura, rolagem dos toques e se o primeiro arquivo da lista é o que você espera (a ordem é por nome, não por data).
3. Testar o mapa no aparelho: cores, tempo de redesenho, arraste, toque nos pontos, mapa ao vivo e Wi-Fi (lista em `CLAUDE.md`, "Pendências").
4. Medir pilha e tempo no aparelho e registrar aqui.
