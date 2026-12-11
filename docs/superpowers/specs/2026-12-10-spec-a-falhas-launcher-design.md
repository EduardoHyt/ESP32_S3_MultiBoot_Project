# Spec A: falhas do launcher

**Data:** 2026-12-10 · **Situação:** aprovado pelo usuário em conversa (opção A na 1.1 e na 1.2).

## Objetivo

Corrigir cinco falhas achadas na revisão do repositório, sem mudar a arquitetura: lógica pura em `include/*.h` com teste em `test/test_native_*`; `src/main.cpp` só desenha e lê periféricos.

**Fora do escopo:** velocidade do SD e do mapa (Spec D), firmwares, pinos, energia e tabela de partições.

**Seria uma falha:** mapas em pé (o usuário os quer deitados), memória a mais sem necessidade, ou REC que volta sozinho.

## Abordagens

| Item | Escolhida | Descartada |
|---|---|---|
| 1.1 Mapas | **A:** recriar o framebuffer ao girar a tela; mesma memória | B: dois framebuffers (+150 KB fixos na PSRAM) |
| 1.2 Histórico | **A:** lista de 256 na PSRAM (~20 KB) | B: manter 64 (enche com ~32 passeios) |
| 1.3 a 1.5 | caminho único | - |

## 1.1 Mapas tortos

`menuFb` é criado em 240x320 (`setup()`), mas o mapa desenha em 320x240 e grava os quadrados com passo de 320 pixels. `screenPortrait()` passa a recriar o `menuFb` na medida da orientação nova (240x320 em pé, 320x240 deitado), liberando o anterior antes. `menuFbReady` reflete o resultado: se a alocação falhar, vale o comportamento atual sem framebuffer.

## 1.2 Histórico perde arquivos novos

- `histList` passa a ter até 256 entradas na PSRAM, alocada uma vez e mantida. Sem PSRAM: 64, como hoje. O índice de arquivo do mapa ao vivo (`MapPoint.file`, `uint8_t`) comporta 0..255.
- Lista cheia: sai o mais antigo do tipo (trajeto ou WiGLE) com mais entradas, contando o arquivo novo. Empate: sai do tipo do arquivo novo. Se o mais antigo for o próprio arquivo novo, ele não entra.
- "Mais antigo" segue a ordem por nome do `history_before`.
- `(LIMITE)` continua aparecendo no título quando algo ficou de fora.
- A escolha de quem sai é lógica pura em `history_logic.h`, com teste.

## 1.3 REC para de salvar sem avisar

- Depois de cada `flush` (a cada 5 s), comparar o tamanho do arquivo no cartão com a posição de escrita. Menor = escrita falhou (cartão fora ou cheio).
- Trajeto: parar o REC e mostrar `REC: ERRO DE ESCRITA NO SD`. O REC não volta sozinho.
- Registro de Wi-Fi: fechar o arquivo e mostrar `ERRO WIFI LOG`, como já ocorre nos outros erros.
- A comparação é lógica pura, com teste.

## 1.4 Nome de Wi-Fi malicioso

`wigle_line()` troca os caracteres de controle do SSID (abaixo de 0x20, e 0x7F) por `?`. Os bytes de 0x80 para cima (acentos) ficam como estão. Com teste.

## 1.5 Mapa travado esperando soltar

`mapInputStart()` espera o dedo soltar por no máximo 3 s e então segue. O joystick e o RST continuam funcionando.

## Conferência

- **PC:** `pio test -e native` com os testes novos de 1.2, 1.3 e 1.4; `pio run -e esp32-s3-devkitc-1` compilando; registrar RAM e flash no `CLAUDE.md`.
- **Aparelho:** abrir o mapa do Histórico e o ao vivo e ver a imagem reta, na tela inteira; entrar e sair do menu várias vezes; tirar o cartão durante o REC e ver o aviso em até ~5 s.

## Decisões do executor

Nomes de funções, divisão dos commits (só quando o usuário pedir) e forma dos testes.
