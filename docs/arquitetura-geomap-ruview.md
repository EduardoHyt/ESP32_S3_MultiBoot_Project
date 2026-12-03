# Arquitetura: GeoMap e RuView

**Data:** 2026-12-02 · **Branch:** `feature/geomap-ruview`
Complementa `docs/superpowers/specs/2026-12-02-geomap-ruview-design.md` (intenção) e o plano de mesmo nome. Este documento descreve **o que o código faz hoje** e o que ainda é só plano.

## 1. Visão geral

O launcher (`ota_0`) tem um módulo único, **Geo Exploit / RuView**, com duas telas: a tela **Geo** (GPS ao vivo, gravação do trajeto) e o **Histórico** (lista e desenho das varreduras gravadas no SD). O **GeoMap** é o desenho de pontos sobre uma caixa lat/lon; o **RuView** é o radar de redes com distância estimada pelo RSSI.

```
        Marauder / Bruce (firmwares em app3 / app1)
        gravam WiGLE CSV  ──────────────►  /geo/*.csv  (microSD, FAT32)
                                                 ▲
        Launcher: botao REC grava trajeto ───────┘   (utc,lat,lon,alt_m,sats,hdop)

   GPS NEO-M8N ──UART1──► gpsPoll() ──► TinyGPSPlus ──► gpsCurrentState()
                                                          │
   ┌──────────────── tela Geo (STATE_GEO_RUVIEW) ◄────────┤
   │   [REC/PARAR]  [HIST]  [sair]                        │
   │        │           │                                 │
   │   geoRecTick()     └──► STATE_HISTORY                │
   │   1 ponto/s c/ fix       scanHistory() ► lista (histList, ate 64)
   │                          showHistoryDetail() ► resumo + desenho
   └──────────────────────────────────────────────────────┘
```

## 2. Estado de cada parte

| Parte | Estado | Onde |
|---|---|---|
| GPS ao vivo na tela Geo | Feito | `drawGpsInfo`, `gps_logic.h` |
| Gravar trajeto do GPS (REC) | Feito | `geoRecTick`, `geo_log.h` |
| Histórico: lista e detalhe de trajetos e WiGLE | Feito | `scanHistory`, `showHistoryDetail`, `history_logic.h` |
| Pontos WiGLE coloridos por RSSI | Feito, **só no detalhe do histórico** | `rssi_color`, `wigle_rssi` |
| Estimativa de distância por RSSI | Função pronta e testada, **sem uso na tela** | `estimate_distance_m` (`rssi_logic.h`) |
| Marauder e Bruce gravando em `/geo` | **Pendente** (exige alterar e recompilar os firmwares) | spec, seção 9 |
| Radar RuView (lista de redes próximas com distância) | **Pendente** | plano do GeoMap + RuView |
| Mapa de fundo (tiles) | Fora desta versão (Fase 3) | — |

Ou seja: hoje a tela Geo mostra uma grade decorativa ("RUVIEW RADAR") e o GPS; **as redes aparecem apenas ao abrir um arquivo no histórico**. O RuView ainda não existe como tela.

## 3. Camadas e arquivos

Regra do projeto: lógica pura em `include/*.h` (sem Arduino, testada no PC com `pio test -e native`); `src/main.cpp` só desenha e lê periféricos.

| Header | Responsabilidade |
|---|---|
| `gps_logic.h` | Estado do GPS (`NoData`/`Searching`/`Fix`) e texto da linha de status |
| `geo_log.h` | Pasta `/geo`, cabeçalho do trajeto, nome do arquivo, linha CSV, distância por haversine |
| `geo_source.h` | Filtro de arquivos: aceita `.csv`, ignora prefixo `ghost` |
| `history_logic.h` | Classifica o arquivo (`GeoTrack`/`Wigle`), campos CSV, colunas lat/lon/RSSI pelo cabeçalho, caixa lat/lon (`GeoBox`) e projeção para a tela |
| `rssi_logic.h` | `wigle_rssi` (valida -127..0 dBm), `estimate_distance_m`, `rssi_color` |
| `touch_logic.h` | Latch de toque (`TapLatch`) para não perder toques durante esperas |

## 4. Formatos de dados

- **Trajeto do launcher:** `utc,lat,lon,alt_m,sats,hdop`, um ponto por segundo com fix, arquivo `/geo/AAAAMMDD_HHMMSS.csv` (ou numerado, sem hora válida).
- **WiGLE CSV (Marauder/Bruce):** cabeçalho `WigleWifi...` e linha `MAC,SSID,AuthMode,FirstSeen,Channel,RSSI,CurrentLatitude,CurrentLongitude,...`. As colunas de lat/lon/RSSI são lidas **pelo nome no cabeçalho** (versões 1.4 e 1.6 mudam a posição); sem cabeçalho, vale o padrão 1.4 (lat 6, lon 7, RSSI 5, 11 colunas).
- **Linhas rejeitadas:** número de campos diferente do esperado, lat/lon inválidos ou `(0,0)`. RSSI vazio, não numérico ou fora de -127..0 dBm cai na cor padrão (ciano).
- **Cores por RSSI:** ≥ -60 verde, -61..-75 amarelo, ≤ -76 vermelho (faixas são decisão de projeto, ajustáveis).
- **Distância:** `d = 10^((-59 - RSSI) / 20)` m (1 m a -59 dBm, expoente 2,0). É uma estimativa grosseira; paredes e antena mudam muito o resultado.

## 5. Fluxos

**Gravar (REC):** botão REC → `geoRecStart` → a cada volta de `runGeoRuViewApp`, `geoRecTick` grava 1 ponto/s se houver fix; `flush` a cada 5 s porque a chave pode cortar a energia. Parar ou sair fecha o arquivo. Se o arquivo do mesmo segundo já existe, usa nome numerado (sem cabeçalho duplicado).

**Histórico:** `scanHistory` percorre a raiz do SD e as subpastas de 1º nível (por isso acha `/geo`), classifica cada `.csv`/`.log` pela 1ª linha e guarda até 64 entradas (`HistEntry`, caminhos de até 71 caracteres; maiores são ignorados). `showHistoryDetail` faz duas passadas por linha, sem carregar o arquivo inteiro: (1) resumo e caixa lat/lon, (2) desenho. Limite de 40.000 linhas por passada (mostra "(PARCIAL)"), e o "sair" cancela.

**Entrada de toque:** `idle(ms)` lê GPS e touch e guarda o toque no latch; `takeTap` entrega primeiro o toque guardado. Esperas que descartam toque (`idle(ms, false)`) são só para transições de tela.

## 6. Memória e desempenho (medições)

Build do launcher (`esp32-s3-devkitc-1`, 2026-12-02): **RAM 31.184 B de 327.680 B (9,5%)**; **flash 440.693 B de 1.572.864 B (28%)**. É medição estática: não inclui pilha nem heap em uso.

- Nenhum arquivo inteiro vai para a RAM: `LineReader` lê em blocos de 512 B e as linhas ficam em buffers de 256 B na pilha.
- `histList` ocupa ~5 KB estáticos (64 × ~80 B). **A PSRAM não é usada** (o spec supunha que sim).
- Sem alocação dinâmica nos laços de leitura e de desenho.
- **Ainda não medido:** pilha máxima do detalhe do histórico, tempo de leitura de um WiGLE grande e quantos pontos cabem de forma útil na tela de 304×168 px. Medir no aparelho antes de aumentar `HIST_MAX` ou o limite de linhas.

## 7. Limitações conhecidas

- O SD é compartilhado por SPI com tela e rádios: não há gravação simultânea entre o launcher e os firmwares (cada um roda sozinho, em partição própria).
- O desenho usa a caixa lat/lon do arquivo inteiro; sem mapa de fundo, só se vê a forma relativa dos pontos.
- Ghost ESP fica fora do GeoMap por decisão do projeto (arquivos `ghost*.csv` são ignorados).
- A estimativa de distância depende do RSSI gravado pelo firmware; sem a coluna RSSI não há cor nem distância.

## 8. Próximos passos (para fechar o RuView)

1. Confirmar no SD, após uma coleta real, a pasta e as colunas que Marauder e Bruce gravam; ajustar os firmwares para gravar em `/geo`.
2. Criar a tela RuView: lê os arquivos de `/geo` linha a linha, mantém só as N redes mais recentes ou fortes (lista de tamanho fixo, sem alocação dinâmica) e mostra SSID/MAC, RSSI e `estimate_distance_m`.
3. Decidir se as redes entram também na tela Geo ao vivo (hoje só no histórico).
4. Medir RAM, pilha e tempo no aparelho e registrar aqui.
