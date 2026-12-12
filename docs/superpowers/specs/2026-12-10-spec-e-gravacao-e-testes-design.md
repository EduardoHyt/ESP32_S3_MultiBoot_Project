# Spec E: gravação, cópias, testes automáticos e documentos

**Data:** 2026-12-10 · **Situação:** abordagens aprovadas pelo usuário (A nas cópias, X nos testes).

## Objetivo

Gravar sem susto quando a placa não responde, voltar a uma versão anterior com um comando e descobrir erros logo após enviar o código.

**Fora do escopo:** tabela de partições (continua pelo PlatformIO), cópia da memória da placa, compilação dos três firmwares no GitHub.

## Abordagens

- **Cópias:** **A) guardar cada arquivo gravado com sucesso (escolhida).** B) copiar a memória da placa antes de gravar (demorado).
- **Testes no GitHub:** **X) testes e build do launcher (escolhida).** Y) também os firmwares (mais de 30 min, frágil).

## Gravador (`tools/flash_firmwares.py`)

- `--launcher` grava o launcher no `app0`, com as mesmas conferências dos outros. Só o app: se a tabela mudar, continua sendo `pio run -t upload`.
- Se a gravação falhar, mostra o passo a passo em português: segurar BOOT, apertar e soltar RST, soltar BOOT. Num terminal, espera Enter e tenta mais uma vez com `--before no_reset`. Fora de um terminal, mostra o passo a passo e termina com erro, sem esperar.
- `--manual` já começa assim.

## Cópias

- Depois de gravar com sucesso, cada arquivo vai para `firmwares/bin/gravados/<firmware>-AAAAMMDD-HHMMSS.bin`. Ficam as 3 últimas de cada firmware. Igual à última: não copia.
- `--voltar bruce` (ou `ghost`, `marauder`, `launcher`) grava a penúltima cópia. Sem penúltima, avisa e não grava.
- Com `--dry-run` nada é copiado.
- Problema ao copiar vira aviso: a gravação já deu certo.
- As cópias manuais de hoje ficam onde estão; apagar só com o OK do usuário.

## Testes no GitHub

`.github/workflows/testes.yml`, em todo push e PR: testes nativos, testes Python (inclusive o do mapa) e build do launcher. Sem segredos e com permissão só de leitura. Começa a rodar quando o usuário pedir o push.

## Documentos

- `.gitignore`: `firmwares/bin/`, `.superpowers/` e `tools/mapa/.venv/` (hoje o bloqueio dos dois primeiros só existe nesta máquina).
- `README.md`: gravação com `--launcher`, `--voltar` e `--manual`; comandos com o Python do PlatformIO; tirar "Extraia o ZIP".
- `docs/checklist-primeira-ligacao.md`: base, número de testes e item 25 (o toque do Marauder já usa a tela em pé).
- `docs/arquitetura-geomap-ruview.md`: aviso no topo de que as medições são históricas e a versão atual está no `CLAUDE.md`.
- `CLAUDE.md`: comandos novos. A anotação "privado" está certa de novo: o repositório estava público e foi fechado em 2026-12-10, a pedido do usuário.

## Conferência

- **PC:** testes do gravador com gravação simulada; todos os comandos do workflow rodando nesta máquina.
- **Com a placa:** a próxima gravação normal serve de teste; modo manual numa vez em que a placa não responder.
