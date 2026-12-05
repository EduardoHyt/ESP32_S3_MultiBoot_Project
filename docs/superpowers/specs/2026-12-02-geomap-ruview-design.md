# GeoMap + RuView: Design de Integração com Marauder e Bruce

**Data:** 2026-12-02
**Status:** revisado em 2026-12-02: a abordagem A foi trocada pela **B** (decisão do usuário, ver seção 6)
**Projeto:** ESP32-S3 Multi-Boot Cyber-Deck

---

## 1. Intenção e Motivo

Hoje o GeoMap (tela Geo Exploit) mostra o GPS ao vivo e grava trajetos, mas não mostra as redes encontradas pelos firmwares. O objetivo é fazer com que as coletas de Wi-Fi e BLE feitas pelo Marauder e pelo Bruce apareçam no mapa, junto com o trajeto do GPS, para ver onde cada rede foi encontrada durante a saída.

O RuView (radar passivo de BLE/Wi-Fi com estimativa de distância) também deve usar esses mesmos dados como base.

## 2. Objetivos

- ~~Marauder e Bruce gravam as coletas em uma pasta única do SD: `/geo`.~~ **Substituído (opção B, seção 6):** cada firmware grava na própria pasta.
- O GeoMap lê as pastas que o `scanHistory` varre (a raiz e as subpastas de 1º nível) e plota as redes sobre o trajeto do GPS.
- O RuView usa os mesmos arquivos para mostrar redes próximas e a distância estimada.

## 3. Não Objetivos

- **Ghost ESP não entra no GeoMap nesta versão.** Ele continua como partição no launcher (`app2`), mas o GeoMap não lê os dados dele.
- Não há mapa de fundo (tiles) nesta versão. Isso continua na Fase 3 do roadmap.
- Não há gerenciamento de bateria.

## 4. Antimetas

- Não alterar o formato WiGLE que o GeoMap já lê. Se o Marauder ou o Bruce gravarem em outro formato, a mudança deve ser no firmware, não no leitor.
- ~~Não criar uma pasta nova para cada firmware. Uma pasta só (`/geo`).~~ **Substituído (opção B):** cada firmware usa a pasta que já usa. Não alterar os firmwares para mudar de pasta; ajustar o leitor.

## 5. Restrições

- Marauder e Bruce são binários compilados. Mudar a pasta de gravação exigiria alterar o código-fonte de cada um e recompilar; por isso a opção B.
- O SD é compartilhado com SPI (TFT, CC1101 e NRF24). Gravações simultâneas não estão previstas.
- Memória: o GeoMap carrega a lista de arquivos e os pontos na PSRAM. Não há garantia de caber trajetos muito grandes; isso precisa ser medido.

## 6. Abordagens Consideradas

**A. Tudo em `/geo` (escolhida).**
Os firmwares gravam na pasta que o GeoMap já lê. O GeoMap não muda de lógica de leitura.
- Prós: uma única fonte, leitor simples.
- Contras: exige alterar a pasta de gravação no Marauder e no Bruce.

**B. Cada firmware na sua pasta, GeoMap varre tudo.**
Não mexe nos firmwares, mas o GeoMap precisa conhecer cada pasta (`/marauder`, `/bruce`, etc.).
- Prós: não exige recompilar os firmwares.
- Contras: o GeoMap fica acoplado a cada firmware; cada atualização de firmware pode mudar a pasta.

**C. Ponte no ESP32 que copia os arquivos para `/geo`.**
- Contras: duplica dados no SD e adiciona uma etapa que pode falhar. Descartada.

**Escolhida inicialmente: A. Revisão do usuário (2026-12-02): vale a B.** A ideia original do projeto é que Marauder e Bruce gravem **nas suas próprias pastas** e o GeoMap/RuView leiam essas pastas. Motivo: não mexer nem recompilar os firmwares. Como o `scanHistory` já percorre a raiz do SD e as subpastas de 1º nível, nenhuma mudança nos firmwares é necessária. Os trajetos gravados pelo próprio launcher continuam em `/geo`. Efeito: o objetivo 2 da seção 2 ("Marauder e Bruce gravam em `/geo`") deixa de valer.

## 7. Como Deve Funcionar

> Atualizado para a opção B (2026-12-04).

1. Marauder e Bruce gravam os arquivos WiGLE nas próprias pastas, sem alteração. O leitor reconhece pelo cabeçalho `WigleWifi` ou pelo nome `wardrive*`.
2. O `scanHistory` lista os arquivos da raiz e das subpastas de 1º nível. O GeoMap lê lat/lon de cada linha e desenha os pontos sobre o trajeto do GPS. Os trajetos do REC do launcher continuam em `/geo`.
3. O RuView lê as mesmas linhas, calcula a distância estimada pelo RSSI e mostra a lista de redes próximas.
4. Ghost ESP: fora do GeoMap. Arquivos `ghost*.csv` são ignorados em qualquer pasta (`geo_source_accepted`).

## 8. Decisões Tomadas por Mim (para revisão)

- ~~**Pasta única `/geo`:** é a pasta que o GeoMap já usa.~~ Substituída pela opção B (decisão do usuário).
- **Ghost fora do GeoMap:** decisão do usuário nesta conversa.
- **Formato WiGLE como padrão:** é o que o leitor já reconhece.
- **Limite de tamanho de arquivo:** não definido; deve ser medido no aparelho.

## 9. Pendências (precisam de confirmação no aparelho)

1. **Pasta padrão de gravação do Marauder e do Bruce.** Não está no repositório. Confirmar no SD após uma coleta.
2. ~~**Onde trocar a pasta de gravação** no código de cada firmware.~~ Não se aplica com a opção B.
3. **Tamanho máximo de trajeto** que cabe na PSRAM com o GeoMap.
4. **Se o RSSI** vem no formato WiGLE (coluna RSSI). Confirmar nos arquivos reais.

## 10. O Que Fica a Cargo do Construtor

- Estrutura do código do leitor (reuso de `history_logic.h`). Feito: `scanHistory`, `geo_source.h`, `rssi_logic.h`, `ruview_logic.h`.
- Layout da tela do RuView.
- Testes nativos (`pio test -e native`) para o novo leitor.
