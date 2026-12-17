# Spec G: pendências da análise de 2026-12-17

**Data:** 2026-12-17 · **Situação:** proposta, aguardando aprovação do usuário. Nenhum item foi implementado.

## Objetivo

Fechar o que a análise de 2026-12-17 achou e que ainda não foi corrigido, numa ordem que respeite o estado do aparelho: o leitor de microSD ainda vai ser soldado e os módulos estão sendo instalados e testados um por um.

**Já feito** (branch `claude/correcoes-prioritarias`): conversor de ícones, conferência da tabela de partições no gravador, `tools/conferir_patches.sh` no CI, as 12 telas obrigatórias no `patch_ghost.py` e o `checkout -f` no `build_bruce.sh`.

**Fora do escopo:** LED RGB, Cloud Store do Ghost, cache de quadrados do mapa, caixa 3D e qualquer funcionalidade nova. A atualização própria dos firmwares continua desligada de propósito (um firmware gravaria por cima do outro).

**Seria uma falha:** memória a mais sem medição, mudar pinos ou a tabela de partições, alterar os firmwares para gravar em outra pasta do SD, ou mexer no `src/main.cpp` antes de validar no aparelho o que ele já faz.

## Ordem

| Etapa | Precisa do aparelho? | Depende de |
|---|---|---|
| G1 Decisões e limpeza | Não | - |
| G2 Ferramentas e scripts | Não | - |
| G3 MicroSD instalado | Sim | leitor soldado |
| G4 Launcher: robustez | Sim, para medir | G3 |
| G5 Documentação | Não | G3 e G4 (para descrever o estado real) |
| G6 Dividir o `main.cpp` | Sim, para conferir | G4 |

G1 e G2 podem ser feitas agora, em paralelo com a montagem.

## G1. Decisões e limpeza

- **G1.1 Repositório público ou privado.** O `CLAUDE.md` diz "privado desde 2026-12-10", mas o repositório está público e o arquivo traz um e-mail pessoal. Decidir: tornar privado no GitHub, ou tirar o e-mail e corrigir a frase.
- **G1.2 Bibliotecas sem uso.** `Adafruit PN532`, `SmartRC-CC1101-Driver-Lib` e `RF24` estão no `lib_deps` do `platformio.ini` e nenhum arquivo as inclui (o POST fala com os chips direto). Remover as três, compilar (`pio run -e esp32-s3-devkitc-1`) e registrar RAM e flash em "Medições registradas".
- **G1.3 Ícone de bateria.** O menu desenha uma bateria sempre cheia (`renderMenuChrome`) e o `PIN_BAT_ADC` (GPIO 1) nunca é lido. Escolher: tirar o ícone, ou ler o ADC. O plano do LED RGB quer o GPIO 1 para o MID do joystick: as duas coisas não cabem no mesmo pino.
- **G1.4 Versão da DevKit.** Conferir o que está impresso na placa. Na DevKitC-1 v1.1 o LED RGB fica no GPIO 38 (hoje `PIN_IR_TX`), não no 48. Se for v1.1: corrigir o comentário do `pinout_config.h` e rever o plano do LED RGB (o MID no 48 fica livre e o conflito passa a ser com o IR).

**Pronto quando:** as quatro decisões estão anotadas no `CLAUDE.md` e o launcher compila sem as três bibliotecas.

## G2. Ferramentas e scripts

- **G2.1 `patch_marauder.py`.** Usar o esquema do `patch_ghost.py`: calcular tudo em memória, exigir que cada âncora apareça exatamente uma vez, tratar "texto novo já presente" como aplicado e gravar só no fim. Hoje o "já aplicado" é uma marca por arquivo (um arquivo com patch antigo nunca é atualizado) e uma âncora faltando no 5º arquivo deixa 4 já alterados. Testes em `tools/test_patch_marauder.py`.
- **G2.2 `firmwares/marauder/cyberdeck_exit.h`.** Trocar o estado `static` (`cd_joy`, `cd_joy_back`, marca de início) por variáveis `inline`: hoje cada um dos três arquivos que incluem o header tem a própria cópia.
- **G2.3 `build_marauder.sh`.** `find ... -print0 | while read -d ''` no lugar de `for f in $(find ...)` (quebra com espaço no nome do usuário do Windows); versão fixa do arduino-cli; `lib()` conferindo a versão mesmo quando a pasta já existe.
- **G2.4 Binário no lugar certo.** `build_bruce.sh` e `build_marauder.sh` passam a copiar o `.bin` para `firmwares/bin/`, como o do Ghost já faz.
- **G2.5 `flash_firmwares.py`.** Tentar de novo em modo manual só quando a falha foi de conexão (hoje tenta depois de qualquer erro, inclusive de verificação). Avisar quando o nome do projeto dentro da imagem não combina com a partição (ex.: `--bruce marauder.bin`).
- **G2.6 Mapa.** `render.py`: não preencher os buracos dos polígonos (ilhas das represas saem como água). `requirements.txt`: `Pillow>=10.1`. `tiles.py`: apagar `*.565.tmp` que sobraram de uma execução interrompida.
- **G2.7 CI.** Versão fixa do PlatformIO e `shellcheck tools/*.sh`.

**Pronto quando:** `python -m unittest discover` e `bash tools/conferir_patches.sh` passam, e os três `build_*.sh` deixam o binário em `firmwares/bin/`.

## G3. MicroSD instalado

O cartão já está em FAT32. Ligação: CS no GPIO 5, MOSI 11, MISO 13, CLK 12, 3V3, resistor de 10 kΩ do CS para o 3V3. Não é preciso código novo para salvar: launcher, Marauder e Ghost já usam esses pinos.

- **G3.1 Launcher.** Tocar no título do menu: a linha do microSD mostra `[OK]` com tamanho e espaço livre. Depois REC, HIST, mapa e RADAR, pelos itens 17 a 23 e 40–41 do `docs/checklist-primeira-ligacao.md`.
- **G3.2 Bruce.** Conferir no `firmwares/bruce/cyberdeck/cyberdeck.ini` os pinos do SD (não foi conferido na análise) e gravar um arquivo pelo Bruce.
- **G3.3 Marauder.** Fazer um wardrive e anotar pasta, nome e cabeçalho do arquivo.
- **G3.4 Ghost.** Tirar o trecho `SD init skipped` do `patch_ghost.py`, recompilar e conferir que a tela não trava (a suspeita é anterior ao conserto do SPI). Se travar, devolver o trecho e anotar o log.
- **G3.5 Leitor.** Com os arquivos reais dos três, conferir que o HIST e o RADAR os enxergam. Se algum firmware gravar em pasta de 2º nível, o ajuste é no `scanHistory`, não no firmware.
- **G3.6 Medir.** Compilar com `-DMAP_TIMING` e registrar a velocidade do cartão e o tempo do desenho do mapa.

**Pronto quando:** os quatro (launcher e três firmwares) gravam e leem no cartão, e as medições estão no `CLAUDE.md`.

## G4. Launcher: robustez

Cada item entra primeiro como lógica pura em `include/*.h`, com teste, quando houver lógica.

- **G4.1 Lista do Histórico guardada.** O `scanHistory` roda inteiro a cada entrada no HIST, no RADAR e no mapa ao vivo. Guardar a lista e refazer só quando algo mudou: REC parou, log de Wi-Fi fechou, arquivo apagado ou cartão remontado. Só fazer se a medição do G3.6 mostrar espera perceptível.
- **G4.2 `rvNewest`.** Abre todos os arquivos WiGLE sem deixar cancelar. Deixar o "sair" cancelar (`histScanTick`) ou olhar só os N mais novos da lista.
- **G4.3 `ensureSd`.** `sdSlow` nunca volta a `false`: uma falha deixa o cartão a 4 MHz até reiniciar. Ao remontar, tentar 16 MHz de novo.
- **G4.4 `mapLoad`.** Mostrar progresso e aplicar um limite de linhas, como o detalhe antigo faz com `HIST_DETAIL_MAX_LINES`.
- **G4.5 Toque.** Exigir 2 amostras seguidas "apertado" antes de valer o toque e fazer a média de 2 ou 3 leituras da posição. Conferir no aparelho que toques rápidos e leves continuam registrando (item 11 do checklist).
- **G4.6 `csv_field`.** Só tratar aspas quando o campo começa com aspas: o Marauder grava o SSID sem aspas, e um SSID com uma aspa só faz a linha inteira ser descartada. Com teste.
- **G4.7 `SD.begin`.** Passar o número de arquivos abertos explícito (8) e anotar a conta: o mapa ao vivo com REC chega a 4 dos 5 padrão.
- **G4.8 `wigle_auth`.** Completar a tabela com os modos acima de 7 (WPA3-Enterprise, OWE, WAPI).
- **G4.9 Constantes.** Centro de São Paulo, fuso UTC-3 e as cores (`0x07E0`, `0x03E0`, `0x0200`) com nome num só lugar; `LAND_W`/`LAND_H` no lugar de `320`/`240` soltos.

**Pronto quando:** `pio test -e native` passa, o launcher compila, e cada item que muda comportamento foi visto no aparelho. Atualizar "Medições registradas".

## G5. Documentação

- Apagar `REVISAO_PROJETO.md` e `documenta_o_master_esp32_s3_multi_boot_cyber_deck.md` (descrevem ILI9341 e FT6336; o histórico fica no git).
- `simulator/index.html`: atualizar (ainda tem a senha `1337` e o menu deitado) ou apagar.
- `README.md`: passo dos ícones e aviso de uso autorizado (hoje só no `REVISAO_PROJETO.md`).
- `docs/checklist-primeira-ligacao.md`: item 30 (o RADAR abre o arquivo mais recente, não o 1º por nome) e item 17 (a tela mostra a hora de Brasília).
- Comentários antigos em `firmwares/bruce/cyberdeck/cyberdeck.ini`, `firmwares/ghost/sdkconfig.cyberdeck` e `include/exit_logic.h`.
- `CLAUDE.md`: mover "Medições registradas" e o histórico de consertos para `docs/`, deixando nele regras, comandos e armadilhas.

## G6. Dividir o `src/main.cpp`

O arquivo tem 2.428 linhas e cerca de 60 variáveis globais. Dividir por tela, sem mudar comportamento: `ui_menu.cpp`, `geo.cpp`, `historico.cpp`, `mapa.cpp`, `mapa_vivo.cpp`, `ruview.cpp`, com um header de estado comum.

**Pronto quando:** o binário tem o mesmo tamanho (diferença de poucos bytes) e o checklist do launcher passa de novo no aparelho. Fazer por último: é a etapa com mais risco de quebrar algo que já funciona.

## Testes

- PC: `pio test -e native`, `cd tools && python -m unittest discover -p "test_*.py"`, `bash tools/conferir_patches.sh`.
- Aparelho: `docs/checklist-primeira-ligacao.md`, na ordem.
- Cada etapa numa branch própria; commit e push só a pedido do usuário.
