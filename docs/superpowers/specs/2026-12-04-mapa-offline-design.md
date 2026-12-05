# Mapa offline da Grande SP no GeoMap: design

Data: 2026-12-04. Branch: `spec/mapa-offline` (sai da `spec/launcher-opcao-b`, PR #3, porque usa o joystick).

## 1. Intenção

A usuária quer analisar, no próprio aparelho, as coletas de coordenadas feitas pelo Bruce, pelo Marauder e pelo REC do launcher, **com as ruas por baixo dos pontos**. Hoje o Histórico desenha os pontos num quadro preto, sem referência de rua.

Ela também quer uma **navegação ao vivo**: o mapa segue a posição do GPS e mostra dois tipos de rede:
- as redes de coletas antigas ao redor;
- as redes captadas na hora pelo próprio launcher.

As redes captadas ao vivo são salvas no SD.

## 2. Objetivos, não objetivos e antiobjetivos

**Objetivos**
- Mapa da **Grande SP** nos zooms **12 a 17**, gerado uma vez no PC e lido do SD.
- **Estilo escuro**, combinando com o launcher. A usuária aprovou a amostra `docs/amostra-mapa.png`, com estas melhorias:
  - avenidas mais claras e grossas que as ruas;
  - nome das avenidas com prioridade;
  - pontos sempre por cima dos nomes.
- **Análise:** abrir um arquivo do Histórico mostra os pontos sobre o mapa.
  - Tocar num ponto de rede mostra o nome (SSID), o sinal (RSSI) e o MAC.
  - Tocar num ponto de trajeto mostra a hora e a posição.
- **Ao vivo:**
  - O mapa segue o GPS.
  - O trajeto do REC aparece desenhado.
  - Aparecem as redes de coletas antigas ao redor (a).
  - Aparecem as redes captadas agora pelo Wi-Fi do launcher (b).
- As redes captadas ao vivo são **gravadas no SD em formato WiGLE**, só com o REC ligado.

**Não objetivos**
- Rotas, busca de endereço e mapa girando.
- Mapa fora da Grande SP. O gerador aceita outra área por parâmetro, mas a entrega é a Grande SP.
- Varredura de Bluetooth. Dados do Ghost (continua fora do GeoMap, como já decidido).
- O instalador de firmwares pelo SD. Ele é o próximo trabalho, já desenhado na seção 10 do spec `2026-12-04-launcher-opcao-b-design.md`.

**Antiobjetivos** (falha mesmo que funcione)
- Carregar um arquivo inteiro do SD na memória, ou alocar memória dentro do desenho.
- Mapa lento: redesenhar a tela demorar mais de ~0,5 s.
- Wi-Fi ligado fora da tela ao vivo.
- Quebrar as telas atuais. Sem a pasta `/mapa`, ou fora da área do mapa, tudo funciona como hoje, com fundo preto.

## 3. Restrições

- Regra "sistema leve" do `CLAUDE.md`: medir RAM e flash a cada fase e registrar.
- Launcher na partição de 1,5 MB (a tabela nova do spec da opção B mantém esse tamanho). Hoje ocupa 454 KB. Com o Wi-Fi, estimativa de ~1 MB.
- Memória:
  - RAM interna: 320 KB, 10% usados hoje.
  - PSRAM: 8 MB, dos quais 150 KB já vão para o framebuffer do menu.
- SD em FAT32, cartão de 64 GB (~59 GB úteis), compartilhado no SPI com a tela, o CC1101 e o NRF24.
- PC da usuária: 8 GB de RAM (pouca livre), 12 núcleos, 449 GB livres em disco.
- Dados: OpenStreetMap via Protomaps. O recorte já está baixado em `C:\mapa\grande_sp.pmtiles`:
  - 133 MB, vetorial, zoom máximo 15;
  - área: lon -47,21 a -46,18, lat -24,06 a -23,18.
- Licença: os dados são ODbL. O crédito "© OpenStreetMap" tem de aparecer no aparelho, por exemplo no rodapé do mapa ou ao abrir a tela.

## 4. Abordagens consideradas

| Abordagem | Troca | Decisão |
|---|---|---|
| A. Maperitive | Nomes de rua acompanham a curva da rua; carrega a região inteira na memória e pode estourar os 8 GB do PC | Não |
| **B. Gerador próprio em Python a partir do Protomaps** | Pouca memória, roda em paralelo, retoma de onde parou, estilo feito para a tela; nomes retos, sem curva | **Escolhida pela usuária** |
| C. Mapa vetorial desenhado no aparelho | ~200 MB no SD, mas o ESP32 desenharia as ruas a cada movimento: lento e contra a regra de sistema leve | Não |

Também foram decididos com a usuária:
- mapa escuro;
- zoom até 17;
- área da Grande SP;
- ao vivo com (a) e (b);
- salvar as redes ao vivo no SD.

## 5. Gerador de mapa (PC)

`tools/mapa/gerar_mapa.py`. Python, com as bibliotecas `pmtiles` e `Pillow`. A `mapbox-vector-tile` não instala no Windows sem compilador, por isso a decodificação MVT é própria e pequena; o protótipo está em `amostra.py`, na pasta temporária da sessão.

- **Entrada:** o `.pmtiles`, a área e os zooms. Padrão: o arquivo acima e os zooms 12 a 17.
- **Saída:** `<destino>/mapa/<z>/<x>/<y>.565`.
  - Cada arquivo tem 256x256 pixels em RGB565, 131.072 bytes, sem cabeçalho.
  - A ordem dos bytes é a que o `pushImage` do TFT_eSPI espera; o builder confere com uma imagem de teste.
- **Volume:** ~175 mil arquivos, ~22 GB. Cada arquivo ocupa 4 clusters de 32 KB no FAT32. As pastas por `x` têm no máximo ~400 arquivos, então ficam longe do limite do FAT32.
- **Desenho:**
  - Zooms 16 e 17 usam os dados do zoom 15, aproximados (overzoom).
  - As camadas e cores são as da amostra, com as melhorias da seção 2.
  - Os nomes são desenhados retos, sem sobrepor uns aos outros.
  - Um nome que cruza a borda de um quadrado é desenhado nos dois quadrados vizinhos com a mesma posição global, para não sair cortado.
- **Robustez:**
  - Roda em paralelo (núcleos - 1).
  - Pula os arquivos que já existem, para retomar de onde parou.
  - Grava cada arquivo com nome temporário e depois renomeia, para que um corte no meio não deixe um arquivo pela metade.
- **Testes** em `tools/test_gerar_mapa.py`:
  - decodificador MVT, com um tile pequeno fixo;
  - conversão de lon/lat para tile e pixel;
  - empacotamento RGB565;
  - "pula o que já existe".
- **Cópia para o SD:** instrução `robocopy C:\mapa\saida\mapa E:\mapa /E /MT:8` no `CLAUDE.md` e no README. São esperadas cerca de 1 hora de cópia e algumas horas de geração (a medir na 1ª execução).

## 6. Lógica pura no aparelho: `include/map_logic.h`

Testada em `test/test_native_map`.

- **Projeção:**
  - Web Mercator de lon/lat para pixel global no zoom z, e o inverso.
  - Precisão: `double` para os cálculos e `int32` para os pixels.
- **Vista:** centro (pixel global), zoom e tamanho de 320x240.
  - Lista os tiles visíveis (no máximo 3x2) com o retângulo de origem e de destino de cada um.
  - Zoom +1 e -1 mantêm o centro.
  - Arrastar move o centro em pixels.
  - O zoom fica limitado entre 12 e 17.
- **Ajuste inicial na análise:** o maior zoom em que a caixa dos pontos cabe na tela, limitado de 12 a 17.
- **Toque num ponto:** o ponto mais próximo do toque dentro de 10 px; nenhum → -1.
- **Arraste pelo touch:**
  - Função nova em `touch_logic.h`: um toque que se move mais de 6 px vira arraste (devolve o deslocamento); abaixo disso, ao soltar, vale como toque.
  - O `ft6336_read` já entrega a posição enquanto o dedo está apoiado.
- **Linha WiGLE do launcher:** monta a linha no formato WiGLE 1.4 (MAC, SSID com aspas quando tiver vírgula, AuthMode, FirstSeen, canal, RSSI, lat, lon, altitude, precisão, `WIFI`). O cabeçalho é o que o `history_classify` reconhece.

## 7. Aparelho: telas

**Desenho do mapa:**
- O quadro é composto no framebuffer `menuFb` (PSRAM, já existe) e enviado de uma vez, sem piscar.
- Para cada tile visível, o mapa lê do SD só as linhas e colunas necessárias. São no máximo 640 bytes por linha, num buffer fixo.
- Tile ausente: fundo preto com a grade atual.
- Por cima vêm, nesta ordem: trajeto, pontos, seta do GPS, barra superior e botões.
- Sem PSRAM, o mapa desenha direto na tela, como o menu já faz.

**Pontos na memória:**
- Lista fixa na PSRAM, alocada uma vez ao entrar na tela.
- Cada ponto guarda lat, lon, RSSI e a posição da linha no arquivo, em ~16 bytes.
- Limites: 40.000 pontos na análise (~640 KB) e 50.000 ao vivo. Passou do limite: o título mostra "PARCIAL", como hoje no detalhe.
- O nome e o MAC não ficam na memória. Ao tocar num ponto, o launcher volta à linha no arquivo e lê só ela.

**Análise (Histórico):**
- Tocar numa linha do Histórico abre o mapa no lugar do detalhe atual.
- A barra superior traz o nome do arquivo, o número de pontos e o zoom. O resumo atual (pontos, distância, início e fim) vai para o rodapé.
- Botões: `+`, `-`, `sair`.

**Ao vivo (Geo):**
- A tela Geo ganha o botão `MAPA` em x=184, entre o RADAR e o sair.
- A tela abre centrada no GPS, no zoom 16.
- O mapa segue a posição. Arrastar solta o "seguir"; o botão `CENTRO` volta a seguir.
- A seta segue o rumo do GPS acima de ~3 km/h; parado, vira um círculo.
- Sem fix: aviso "SEM FIX" e o mapa fica na última posição conhecida (ou no centro da Grande SP).
- O trajeto do REC fica numa lista fixa na PSRAM com os últimos 5.000 pontos.
- **Redes antigas (a):**
  - Ao abrir a tela, o launcher lê os arquivos WiGLE do SD, com barra de progresso e cancelável pelo "sair".
  - Ficam na memória os pontos num raio de 3 km da posição.
  - Sair desse raio relê os arquivos.
- **Redes ao vivo (b):**
  - `WiFi.scanNetworks` assíncrono a cada ~5 s, em modo estação, sem conectar a nada.
  - O Wi-Fi liga ao entrar e desliga ao sair: `WiFi.mode(WIFI_OFF)`.
  - As redes aparecem na posição atual com um contorno diferente das antigas.
  - Com o REC ligado, cada rede vista vai como linha WiGLE para `/geo/wifi_AAAAMMDD_HHMMSS.csv`. O arquivo é aberto no 1º registro com fix, e o flush acontece a cada 5 s, igual ao REC do trajeto.
- Botões: `+`, `-`, `REC/PARAR`, `CENTRO`, `sair`. O REC é o mesmo da tela Geo.

**Joystick no mapa** (chamada do builder, registrada):
- As setas movem o mapa 1/4 da tela, com repetição em cima/baixo.
- O MID mostra a rede sob a mira (um "+" no centro).
- Segurar o MID ~0,6 s passa o cursor para a barra de botões, onde ele funciona como nas outras telas.
- O RST volta.

## 8. Fases de entrega

Cada fase pode ser usada sozinha e testada antes da seguinte.

1. **Gerador e mapa no SD.**
   - Gerador com testes.
   - Amostra final aprovada pela usuária (o mesmo bairro, com as melhorias).
   - Geração completa e instrução de cópia.
2. **Mapa na análise:** `map_logic.h` com testes, desenho do mapa, pontos, toque e arraste no Histórico.
3. **Ao vivo com redes antigas (a):** botão `MAPA`, seguir o GPS, trajeto e redes antigas no raio.
4. **Wi-Fi ao vivo (b):** varredura, pontos ao vivo e gravação WiGLE com o REC. Medir RAM e flash com o Wi-Fi.

## 9. Riscos e itens a conferir

- **Velocidade do SD no SPI.** Uma tela lê ~150 KB, que deve levar 100 a 150 ms. Medir na fase 2. Se ficar lento, ler em blocos maiores por tile ou subir o clock do SD.
- **Wi-Fi e SPI compartilhado.** Varrer com o SD gravando e a tela desenhando: testar no aparelho.
- **Varredura ativa.** O `scanNetworks` padrão envia "probe request", ou seja, transmite. A varredura passiva só escuta, mas demora mais. Escolha: ativa, como os apps WiGLE. O builder pode trocar para passiva e registrar.
- **Ordem dos bytes RGB565:** conferir na fase 2 com um tile de teste (faixas de cor conhecidas).
- **Tempo de geração e de cópia:** medir na 1ª execução e registrar no `CLAUDE.md`.
- **Bateria:** o Wi-Fi ao vivo consome mais. Ele fica desligado fora da tela.

## 10. O que fica com o builder

Cores exatas, fonte dos nomes, intervalo de varredura (~5 s), raio das redes antigas (3 km), limites de pontos e o desenho exato dos botões. Mudanças nesses itens são registradas no plano.
