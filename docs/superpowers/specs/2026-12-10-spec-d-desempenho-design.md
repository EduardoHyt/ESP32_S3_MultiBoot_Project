# Spec D: desempenho do cartão e do mapa

**Data:** 2026-12-10 · **Situação:** abordagens aprovadas pelo usuário (A nas redes antigas, X no desenho).

## Objetivo

O mapa ao vivo não trava nem pausa o REC ao carregar redes antigas, e o cartão é lido mais rápido.

**Fora do escopo:** firmwares, formato dos arquivos, aparência das telas, análise do Histórico (mesma leitura, só mais rápida).

## Problemas

1. `SD.begin` usa o padrão de 4 MHz. Uma tela do mapa tem 150 KB: pelo menos 0,3 s só de leitura.
2. `liveLoadOld` relê todos os arquivos WiGLE a cada 1,5 km, bloqueando a tela e o REC.
3. `mapDrawTiles` relê os quadrados do cartão a cada desenho.

## Abordagens

- **Redes antigas:** **A) carregar aos poucos (escolhida).** B) limitar as linhas lidas (trava do mesmo jeito e perde redes).
- **Desenho:** **X) medir primeiro (escolhida).** Y) cache de quadrados na PSRAM (cerca de 1,2 MB).

## Cartão

- Montar a 16 MHz; se falhar, a 4 MHz. O barramento é compartilhado, mas cada aparelho usa a sua própria velocidade.
- Se um cartão já montado deixar de responder, remontar a 4 MHz até reiniciar. O CRC da biblioteca já acusa leitura corrompida.

## Redes antigas aos poucos

- A cada volta do laço do mapa ao vivo, ler linhas por até 8 ms, no máximo um arquivo aberto por vez. Com o dedo arrastando, a leitura espera.
- Ao começar uma recarga, tirar da lista as redes fora do quadrado novo. Na leitura, guardar só as que estão no quadrado novo **e fora do anterior**: as outras já estão na lista. Sem lista dupla e sem memória extra.
- Se a carga anterior não terminou inteira (lista cheia, arquivo que não abriu ou leitura cortada), começar do zero.
- Uma recarga nova só começa depois que a atual termina.
- A barra que cobria a tela vira o texto `LENDO k/n` no rodapé. O mapa é redesenhado no máximo uma vez por segundo enquanto lê.
- O "sair" funciona a qualquer momento e fecha o arquivo em `liveExit()`.

## Medição

Com a opção de compilação `MAP_TIMING`, o launcher escreve no log o tempo de cada `mapDrawTiles` e de cada carga de redes. Na versão normal, nada muda. Se o desenho passar de 0,5 s a 16 MHz, voltar ao usuário com a abordagem Y.

## Conferência

- **PC:** testes nativos da regra dos quadrados e o build do launcher.
- **Aparelho (leitor de microSD ligado):** cartão montado a 16 MHz; tempo do desenho; mapa ao vivo arrastando e gravando o REC durante a carga; sair no meio da carga; andar 1,5 km e conferir que não aparecem redes repetidas.
