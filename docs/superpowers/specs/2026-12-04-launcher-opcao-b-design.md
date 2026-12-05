# Launcher opção B (híbrido) + joystick 5D — design

Data: 2026-12-04. Estado: **rascunho para aprovação**.

## 1. Intenção

O Cyber-Deck tem hoje três slots fixos de firmware (Bruce, Ghost e Marauder) e um slot livre (`app4`). A única forma de trocar um firmware é pelo PC (`flash_firmwares.py`). A ideia é chegar perto do M5Launcher sem perder o que já funciona, e em quatro frentes:

- **Trocar ou atualizar um firmware sem PC:** o launcher grava um `.bin` do cartão SD em qualquer slot, inclusive no `app4`.
- **Voltar ao launcher sempre:** mesmo quando o firmware do slot travar ou não tiver o "sair" (um `.bin` de terceiros no `app4`), segurar o botão GPIO 4 ao ligar abre o launcher.
- **Usar o aparelho sem depender do touch:** um joystick de 5 direções navega no launcher e nos três firmwares.
- **Os firmwares não se apagarem entre si:** hoje o Bruce e o Marauder formatam o `spiffs` um do outro, e o reset de fábrica do Ghost apaga a NVS de todos.

## 2. Objetivos, não objetivos e antiobjetivos

**Objetivos**

- Joystick 5D no launcher, no Bruce, no Marauder e no Ghost. O touch continua funcionando.
- Instalador do SD no launcher, para os slots `app1` a `app4`.
- Volta garantida ao launcher pelo bootloader (GPIO 4 segurado no boot).
- Sistema de arquivos separado para o Bruce e para o Marauder.
- Reset de fábrica do Ghost sem apagar a NVS dos outros firmwares.

**Não objetivos (nesta versão)**

- Tabela de partições dinâmica (slots de tamanho variável, como o M5Launcher). Os slots continuam fixos.
- Baixar firmware pela internet (OTA por Wi-Fi).
- Atualizar o próprio launcher pelo SD.
- Tela de boot com contagem regressiva.

**Antiobjetivos (seria falha mesmo funcionando)**

- O aparelho ficar sem caminho de volta ao launcher (brick por software).
- Gravar no slot errado ou gravar uma imagem que não cabe e só descobrir no boot.
- O launcher carregar o `.bin` inteiro na RAM. A gravação é em blocos, conforme a regra "Sistema leve".
- Exigir solda ou mudança de pinos já usados.

## 3. Restrições

- **Placa:** ESP32-S3 N16R8.
  - Os pinos 26–32 (flash), 33–37 (PSRAM octal) e 19/20 (USB) são intocáveis.
  - Pinos já em uso (`include/pinout_config.h`): 1, 2, 4, 5–18, 21, 38, 39, 43 e 44.
- **Firmwares fixados:** Bruce (`tools/build_bruce.sh`), Marauder (`patch_marauder.py`) e Ghost v2.2.2 (`patch_ghost.py`). As mudanças entram como patch ou configuração de build, nunca como fork.
- **Gravação pelo PC:** o `flash_firmwares.py` lê os endereços do `partitions.csv`. Ele precisa continuar sendo o caminho de gravação pelo PC.
- **Medições:** RAM e flash de cada build registradas no `CLAUDE.md`.

## 4. Abordagens consideradas

| | O que é | Troca |
|---|---|---|
| A. Manter como está | Só o PC grava; o "sair" fica no código de cada firmware | Nada muda. Um `.bin` sem "sair" no `app4` prende o aparelho |
| **B. Híbrido (escolhida)** | Slots fixos + instalador do SD + volta pelo bootloader | Reaproveita tudo; exige uma tabela de partições nova (uma regravação completa, uma única vez) |
| C. Clone do M5Launcher | Partições dinâmicas, launcher gerencia tudo | Reescreve o launcher; perde GeoMap e RuView ou exige portar tudo |

A usuária escolheu a B em 2026-12-04.

## 5. Hardware: joystick 5D

O módulo é o "Joystick de Navegação 5D", com os pinos COM, UP, DWN, LFT, RHT, MID, SET e RST. Ele tem sete chaves passivas que fecham contra o COM; a tensão é de 2–9 V e não tem eletrônica. Ligação:

| Pino do módulo | Liga em | Uso |
|---|---|---|
| COM | GND | comum das chaves |
| UP | GPIO 40 | cima |
| DWN | GPIO 41 | baixo |
| LFT | GPIO 42 | esquerda / voltar |
| RHT | GPIO 47 | direita |
| MID | GPIO 48 | selecionar |
| RST | GPIO 4 | "sair" atual: segurar 1 s volta ao launcher; segurar ao ligar entra no launcher (seção 8) |
| SET | não ligado | reservado (o GPIO 45 fica livre para ele no futuro) |

**Ligação elétrica:**

- Todas as entradas usam o pull-up interno, com nível ativo baixo.
- Não há resistor externo; o COM vai direto ao GND. Por isso o `JOYSTICK_COM_PIN` do Ghost fica em `-1`.
- O botão físico separado no GPIO 4 deixa de ser necessário, porque o RST do módulo faz o mesmo papel.

**Pinos com observação:**

- **GPIO 48:** na DevKitC-1 v1.0, o GPIO 48 também está ligado ao LED RGB (WS2812). Ler a chave não prejudica o LED, mas nenhum firmware pode usar o 48 como saída de LED. O builder confere isso nos três firmwares; o item entra no checklist.
- **Pinos de strapping:** 40, 41, 42 e 47 não são de strapping. O 48 também não é no S3.

## 6. Lógica do joystick (comum)

O header puro novo `include/joystick_logic.h` é testado em `test/test_native_joystick`:

- Ele recebe o nível bruto das cinco direções e o tempo em ms. Devolve eventos: `NONE`, `UP`, `DOWN`, `LEFT`, `RIGHT` e `SELECT`.
- **Debounce:** 30 ms.
- **Repetição:** só em cima e baixo, ao segurar. Primeira repetição em 400 ms, depois a cada 120 ms.
- Duas direções ao mesmo tempo não geram evento.
- O GPIO 4 continua com a lógica própria (`exit_logic.h`) e não passa por este header.

O header não usa Arduino. O launcher o usa direto, e o Ghost e o Marauder podem copiá-lo, como já fazem com o `exit_logic.h`.

## 7. Joystick em cada firmware

| Firmware | Como | Observação |
|---|---|---|
| Launcher | `joystick_logic.h` lido no `idle()`; cursor destacado em cada lista e menu (menu, Geo, HIST, RuView, instalador); MID = tocar no item; LFT = voltar | o touch continua igual; o cursor só aparece depois do 1º uso do joystick |
| Bruce | `firmwares/bruce/cyberdeck/interface.cpp`: `DeviceButtons{L=42, R=47, UP=40, DW=41, SEL=48}`, `BTN_ACT LOW` (mesmo padrão das placas `esp-wroom32-ili9341`) | hoje o `CD_BTN_PIN` é o 0 (BOOT); passa a valer o joystick, e o BOOT fica livre |
| Marauder | `HAS_BUTTONS` + `U_BTN`/`D_BTN`/`L_BTN`/`R_BTN`/`C_BTN` no bloco da placa Cyber-Deck, via `patch_marauder.py` | **risco:** confirmar que o Marauder aceita `HAS_BUTTONS` junto com tela touch cheia; se não aceitar, fica só o touch e o builder registra |
| Ghost | `sdkconfig.cyberdeck`: `CONFIG_USE_JOYSTICK=y`, `U_BTN=40`, `D_BTN=41`, `L_BTN=42`, `R_BTN=47`, `C_BTN=48`, `JOYSTICK_COM_PIN=-1` | conferir se o Ghost aceita joystick e touch juntos (LVGL com dois indevs) |

## 8. Tabela de partições nova

Ela junta três mudanças numa única regravação completa: launcher, bootloader e os três firmwares.

```
# Name,     Type, SubType,  Offset,   Size
nvs,        data, nvs,      0x009000, 0x005000
otadata,    data, ota,      0x00E000, 0x002000
launcher,   app,  factory,  0x010000, 0x180000   # era app0/ota_0
app1,       app,  ota_0,    0x190000, 0x440000   # Bruce
app2,       app,  ota_1,    0x5D0000, 0x400000   # Ghost
app3,       app,  ota_2,    0x9D0000, 0x280000   # Marauder
app4,       app,  ota_3,    0xC50000, 0x2C0000   # livre
spiffs,     data, spiffs,   0xF10000, 0x078000   # Bruce (LittleFS), 480 KB
mrdfs,      data, spiffs,   0xF88000, 0x078000   # Marauder (SPIFFS), 480 KB
```

1. **Launcher como `factory`.**
   - Por que muda: o bootloader do ESP-IDF tem "factory reset por GPIO", que apaga o `otadata` e faz o boot cair no `factory`.
   - Configuração: `CONFIG_BOOTLOADER_FACTORY_RESET=y`, `CONFIG_BOOTLOADER_NUM_PIN_FACTORY_RESET=4`, nível baixo, `CONFIG_BOOTLOADER_HOLD_TIME_GPIO=1` s, e `CONFIG_BOOTLOADER_DATA_FACTORY_RESET` vazio para não apagar nenhuma partição de dados.
   - Resultado: segurar o RST ao ligar sempre abre o launcher, qualquer que seja o firmware do slot.
   - Consequências no código:
     - O `launcher_exit_reboot()` passa a procurar `ESP_PARTITION_SUBTYPE_APP_FACTORY` em vez de `OTA_0`.
     - Os três firmwares precisam ser recompilados com o header novo.
     - O launcher (`src/main.cpp:459`) passa a procurar os slots por **nome** (`app1`…`app4`), e não por subtipo.
2. **`spiffs` dividido em dois.** O Bruce mantém o rótulo `spiffs` com LittleFS. O Marauder passa a montar o `mrdfs`: o `patch_marauder.py` troca `SPIFFS.begin(FORMAT_SPIFFS_IF_FAILED)` por `SPIFFS.begin(true, "/spiffs", 10, "mrdfs")` em `settings.cpp:123`. Cada um formata só o que é seu.
3. **Tamanhos:** iguais aos de hoje. Só muda o rótulo do `app0` e a divisão do `spiffs`. O builder confere se 480 KB bastam para cada um, pelo uso real do Bruce e do Marauder; se não bastarem, registra a medição.

**Bootloader personalizado.**

- Como é feito: um projeto mínimo do ESP-IDF 6.1, em `tools/bootloader/`, gera o `bootloader.bin` com as opções acima. O ESP-IDF 6.1 já está instalado.
- Como é gravado:
  - O `flash_firmwares.py` ganha `--bootloader` (endereço 0x0) e `--partitions`.
  - O `platformio.ini` do launcher passa a usar esse bootloader (`board_build.bootloader` ou equivalente). Sem isso, o upload do launcher grava o bootloader padrão por cima, e a volta pelo GPIO 4 some.
- **Aceite:** depois de `pio run -t upload`, o bootloader na flash continua sendo o personalizado.

**Migração:** é uma regravação completa, uma vez só. O `flash_firmwares.py` ganha um modo `--tudo`: bootloader, partições, launcher e os três firmwares. As NVS de cada firmware se perdem nessa regravação, e isso precisa ser avisado.

## 9. NVS: reset de fábrica do Ghost

O Ghost chama `nvs_flash_erase()`, que apaga a NVS inteira, inclusive as preferências do Bruce e do Marauder, em quatro pontos:

- `options_screen.c:5821`: reset pedido pelo usuário;
- `settings_manager.c:185`: NVS corrompida ou versão nova;
- `wifi_manager.c:2546`: NVS corrompida;
- `ble_manager.c:943`: NVS corrompida.

**Decisão:**

- O `patch_ghost.py` troca a chamada do `options_screen.c` por `cyberdeck_nvs_reset()`, em `cyberdeck_exit.cpp`.
- Essa função apaga só os namespaces que o Ghost abre. A lista sai do fonte da v2.2.2 (`grep nvs_open`); o teste do patch confere que ela bate com o fonte.
- Os três casos de NVS corrompida continuam como estão. Eles só acontecem com a partição já perdida, e os outros firmwares também a recriariam.
- Se um namespace do Ghost for genérico e puder ser usado por outro firmware (por exemplo `"storage"`, em `ap_manager.c:257`), o builder confere no Bruce e no Marauder e registra.

## 10. Instalador do SD

Novo item "Instalar" no menu do launcher.

1. **Lista os arquivos:** mostra os `.bin` da pasta `/firmwares` do SD, com nome e tamanho. A leitura é só do diretório.
2. **Escolhe o slot:** `app1` a `app4`. Cada slot mostra o nome do que está instalado e o tamanho máximo. O `launcher`/`factory` não aparece.
3. **Valida sem gravar.** Lê só o cabeçalho e:
   - confere o byte mágico `0xE9` e o chip ID do ESP32-S3 no cabeçalho estendido;
   - confere que o tamanho cabe no slot;
   - trata o **bin mesclado**: se houver tabela de partições em 0x8000 (mágico `0xAA50`) e imagem de app em 0x10000, grava só a parte a partir de 0x10000.

   Se algo falhar, mostra o motivo e não grava nada.
4. **Confirma:** "Gravar `<arquivo>` em `appN` (apaga `<nome atual>`)?", aceitando MID ou toque.
5. **Grava em blocos de 4 KB** com `esp_ota_begin`, `esp_ota_write` e `esp_ota_end`. Mostra uma barra de progresso. O "sair" cancela antes do `esp_ota_end`; nesse caso o slot fica inválido, e isso aparece na lista.
6. **Registra o nome:** o nome do arquivo instalado vai para a NVS do launcher (namespace `cdlaunch`, chave `slotN`) e aparece no menu de boot.

O menu de boot passa a listar `app4` quando ele tiver imagem válida, com o nome registrado. Um firmware no `app4` sem o "sair" volta ao launcher pelo RST segurado ao ligar (seção 8).

**Lógica pura nova:** `include/install_logic.h`, testada em `test/test_native_install`, cobre:

- a validação do cabeçalho e do chip;
- a detecção de bin mesclado e o deslocamento a gravar;
- o tamanho comparado ao slot;
- o texto da confirmação.

O `main.cpp` só lê o SD, chama o `esp_ota_*` e desenha.

## 11. Fases de entrega

Cada fase pode ser usada sozinha e testada no aparelho antes da seguinte.

1. **Joystick no launcher.** Seções 5 e 6, mais a parte do launcher na seção 7. Não precisa regravar firmwares.
2. **Joystick nos firmwares.** O resto da seção 7: três builds novos, gravados nos slots atuais.
3. **Partições, bootloader e isolamento.** Seções 8 e 9: regravação completa.
4. **Instalador do SD e `app4`.** Seção 10.

As fases 2 e 3 podem ser juntadas para recompilar os firmwares uma vez só. Fica a critério do builder; se juntar, ele registra a decisão.

## 12. Decisões que ficaram com o builder

- Desenho do cursor e da barra de progresso: seguir o estilo atual do menu.
- Mapeamento fino do joystick no Marauder e no Ghost, quando o firmware tiver mais ações que botões (por exemplo, "voltar" no LFT ou num toque longo no MID).
- Nome exato da pasta no SD: `/firmwares`, salvo conflito com algum firmware.

## 13. Riscos e itens do checklist

- O Marauder e o Ghost aceitarem botões e touch ao mesmo tempo (seção 7).
- O GPIO 48 não ser usado como LED em nenhum firmware.
- O upload pelo PlatformIO não sobrescrever o bootloader personalizado.
- **Bootloader do ESP-IDF 6.1 com apps de outros cores.** O launcher usa o core 4.0.0, e o Bruce e o Marauder usam os cores deles. Antes da fase 3, o builder confere se o bootloader dá boot nos quatro binários atuais. Também confere se o modo e o tamanho da flash (16 MB, com PSRAM octal) batem com os do bootloader que o PlatformIO gera hoje.
- 480 KB bastarem para o LittleFS do Bruce e para o SPIFFS do Marauder.
- Medir a RAM e a flash do launcher depois de cada fase. O instalador usa um buffer de 4 KB, sem alocação dentro do laço.
- Novos itens no `docs/checklist-primeira-ligacao.md`:
  - joystick em cada tela;
  - RST segurado ao ligar abre o launcher com cada firmware no slot;
  - instalar um `.bin` no `app4` e dar boot nele.
