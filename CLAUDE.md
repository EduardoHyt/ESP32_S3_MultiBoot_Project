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
- Testes do gravador de firmwares: `cd tools && python -m unittest test_flash_firmwares` (não use `python -I`: ele bloqueia o import local).
- Gravar Bruce/Ghost/Marauder: `python tools/flash_firmwares.py --port COMx --bruce ... --marauder ... [--dry-run]` (lê os endereços do `partitions.csv`).
- Compilar os firmwares: `tools/build_bruce.sh` e `tools/build_marauder.sh` (Linux/Kali).

## Arquitetura

- Lógica pura (sem Arduino) fica em `include/*.h` e é testada em `test/test_native_*`. `src/main.cpp` só desenha e lê periféricos. Lógica nova entra primeiro no header, com teste.
- Telas do launcher: liga direto no menu, sem senha (o POST roda ao tocar no título do menu) → Geo (GPS, REC, HIST, RADAR) → Histórico / RuView. Detalhes em `docs/arquitetura-geomap-ruview.md`.
- Partições (`partitions.csv`, 16 MB): `app0` launcher 1,5 MB, `app1` Bruce 4,25 MB, `app2` Ghost 4 MB, `app3` Marauder 2,5 MB, `app4` livre 2,75 MB, `spiffs`. Se um firmware crescer, confira a medição antes de mexer na tabela; mudar a tabela exige regravar o launcher e depois os firmwares.
- Os firmwares gravam nas **suas próprias pastas** do SD. O launcher só lê: o `scanHistory` percorre a raiz e as subpastas de 1º nível. Só o trajeto do REC vai para `/geo`. Não altere os firmwares para gravar em outro lugar; ajuste o leitor.
- Ghost ESP fica fora do GeoMap (arquivos `ghost*.csv` são ignorados) e ainda não tem binário no projeto.
- "sair" dos firmwares: toque longo (~1 s) no canto inferior direito, ou botão físico GPIO 4 para GND (`EXIT_BUTTON_PIN` em `exit_logic.h`, `launcher_exit_button_hold` em `launcher_exit.h`). Qualquer firmware novo precisa chamar as duas.
- Cartão microSD: **FAT32**. Cartão de 64 GB (SDXC) vem em exFAT e não é lido; formate com GUIFormat ou `mkfs.vfat -F 32`.

## Armadilhas conhecidas

- O `idle()` também grava o trajeto (`geoRecTick`) quando o REC está ligado: não chame `idle()` no meio de uma leitura linha a linha do SD; nesses laços use só `gpsPoll()`. Tela nova que espera toque deve limpar o latch (`tapLatch = TapLatch();`) depois de desenhar.
- Esperas de tela: `idle(ms)` guarda o toque no latch; `idle(ms, false)` **descarta** o toque. Em laço que espera um toque (sair, fechar modal) use `idle(ms)`; `false` só para transições de tela.
- Leitura de arquivo do SD em tela: leia por linhas, leia o GPS (`gpsPoll`) a cada poucas dezenas de linhas, deixe o "sair" cancelar e limite as linhas lidas (`HIST_DETAIL_MAX_LINES`).
- `build_marauder.sh` altera o `cpp_flags` global do `~/.arduino15` (guarda backup `.orig-cyberdeck`).

## Medições registradas

Launcher, build `esp32-s3-devkitc-1` (2026-12-02): RAM 31.520 B de 327.680 B (9,6%), flash 445.749 B de 1.572.864 B (28,3%), com o REC gravando em todas as telas do módulo Geo. Sem RuView eram 31.184 B e 440.693 B. Binários: Bruce 4.159.136 B, Marauder 1.753.712 B. A PSRAM não é usada. Atualize esta seção ao adicionar funcionalidade (regra "Sistema leve").

## Pendências (precisam do aparelho)

- Testar no hardware: touch, GPS, REC, HIST, RADAR, botão de sair no Bruce e no Marauder, gravação das partições novas.
- Zona de "sair" por toque do Marauder usa coordenadas cruas do painel (em pé): confirmar o canto no aparelho. O botão físico é lido no `loop()` do Marauder (patch em `esp32_marauder.ino`, verificado contra o commit fixado) e na leitura do touch.
- Fazer uma varredura real com Marauder e Bruce e conferir pasta, nome e formato dos arquivos (o RuView e o HIST reconhecem cabeçalho `WigleWifi` ou nome `wardrive*`).
- O RuView abre o 1º arquivo WiGLE da lista (ordem por nome, não por data).
- Ghost ESP: sem binário, sem pasta.

## Git

- Repositório: `EduardoHyt/ESP32_S3_MultiBoot_Project` (privado). Autor dos commits: `EduardoHyt <duhayata@gmail.com>` (já configurado neste repo). O `gh` tem duas contas logadas; confira com `gh auth status` qual está ativa antes de criar PR ou fazer push.
- O histórico foi reescrito (autor trocado) em 2026-12-02; a cópia original está em `../ESP32_S3_MultiBoot_Project_backup.git`.
- Branch de trabalho atual: `feature/geomap-ruview` (PR #1 para `main`).
- Commits e push só quando o usuário pedir.
