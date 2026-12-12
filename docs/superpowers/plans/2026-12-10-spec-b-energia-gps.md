# Spec B: energia e pino do GPS - Plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** GPS só pelo GPIO 17 no launcher e nos três firmwares, e guia de ligações correto para a placa real.

**Architecture:** o pino vem de `include/pinout_config.h`; cada firmware o repete na sua configuração ou patch, e um teste em Python confere que são iguais. Nenhuma lógica nova.

**Tech Stack:** PlatformIO (launcher, Bruce), arduino-cli (Marauder), ESP-IDF v6.1 (Ghost), Python `unittest`, HTML.

**Spec:** `docs/superpowers/specs/2026-12-10-spec-b-energia-gps-design.md`

## Global Constraints

- GPS: entrada no GPIO 17; saída `-1` (nenhuma). 9600 baud.
- Sem commit, sem push e sem mexer em `partitions.csv`. Gravar na placa só com o OK do usuário.
- Branch: a atual. O Spec A ainda está sem commit nela; não desfazer nada dele.
- `PY` = `~/.platformio/penv/Scripts/python.exe`. Os binários de `firmwares/bin/` são copiados com o sufixo `.gps44.bin` antes de serem trocados.

## Review Focus

1. Bruce com o pino 44 já salvo em arquivo: usa o 17 assim mesmo. (Tarefa 1)
2. Marauder: o pino de entrada é `GPS_TX`, o TX do módulo; não `GPS_RX`. (Tarefa 1)
3. Ghost: o driver do touch não configura o GPIO 17. (Tarefa 1)
4. Guia: nenhuma linha manda 5 V para CC1101, NRF24, PN532 ou para um pino do ESP32. (Tarefa 2)
5. Partições: nenhum firmware passa do tamanho da sua. (Tarefa 3)

---

### Task 1: GPS no GPIO 17 nos quatro

**Files:**
- Modify: `include/pinout_config.h`, `firmwares/bruce/cyberdeck/interface.cpp`, `firmwares/marauder/patch_marauder.py`, `firmwares/ghost/sdkconfig.cyberdeck`, `tools/test_ghost_config.py`
- Create: `tools/test_gps_pinos.py`

- [ ] **Step 1: Escrever o teste** `tools/test_gps_pinos.py`:

```python
"""Confere que launcher, Bruce, Marauder e Ghost leem o GPS no mesmo pino e nao transmitem."""
import pathlib
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent


def ler(caminho):
    return (ROOT / caminho).read_text(encoding="utf-8")


def numero(padrao, caminho):
    return int(re.search(padrao, ler(caminho), re.M).group(1))


class GpsPinosTest(unittest.TestCase):
    def test_launcher(self):
        self.assertEqual(numero(r"#define PIN_GPS_RX\s+(-?\d+)", "include/pinout_config.h"), 17)
        self.assertEqual(numero(r"#define PIN_GPS_TX\s+(-?\d+)", "include/pinout_config.h"), -1)

    def test_marauder_usa_gps_tx_como_entrada(self):
        # Serial2.begin(baud, modo, GPS_TX, GPS_RX): GPS_TX e o TX do modulo (entrada da placa)
        self.assertEqual(numero(r"#define GPS_TX (-?\d+)", "firmwares/marauder/patch_marauder.py"), 17)
        self.assertEqual(numero(r"#define GPS_RX (-?\d+)", "firmwares/marauder/patch_marauder.py"), -1)

    def test_bruce_aplica_depois_de_ler_o_arquivo(self):
        src = ler("firmwares/bruce/cyberdeck/interface.cpp")
        linha = "bruceConfigPins.gps_bus = {(gpio_num_t)17, GPIO_NUM_NC};"
        antes, depois = src.split("void _post_setup_gpio()")
        self.assertIn(linha, antes)
        self.assertIn(linha, depois)

    def test_ghost(self):
        cfg = "firmwares/ghost/sdkconfig.cyberdeck"
        self.assertEqual(numero(r"^CONFIG_GPS_UART_RX_PIN=(\d+)", cfg), 17)
        self.assertNotEqual(numero(r"^CONFIG_LV_TOUCH_PIN_IRQ=(\d+)", cfg), 17)


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: Ver falhar.** `cd tools && $PY -m unittest test_gps_pinos`. Esperado: 4 falhas.
- [ ] **Step 3: Launcher.** `PIN_GPS_RX 17`, `PIN_GPS_TX (-1)`; o teste aceita o número com ou sem parênteses (ajuste o padrão se precisar). Remover `PIN_TOUCH_IRQ`.
- [ ] **Step 4: Marauder.** No `OVERRIDE`, `GPS_TX 17` e `GPS_RX -1`, com o comentário do que cada nome significa.
- [ ] **Step 5: Bruce.** A linha do teste em `_setup_gpio()` e de novo em `_post_setup_gpio()`, que roda depois de o arquivo de pinos ser lido. `uart_bus` e `badusb_bus` ficam em 44/43.
- [ ] **Step 6: Ghost.** `CONFIG_GPS_UART_RX_PIN=17` e `CONFIG_LV_TOUCH_PIN_IRQ=1`. Antes, confirmar em `lvgl_touch/xpt2046.c` que o pino de IRQ só é usado dentro dos `#if XPT2046_TOUCH_IRQ*`. Em `test_ghost_config.py`, tirar a linha `LV_TOUCH_PIN_IRQ`.
- [ ] **Step 7: Ver passar.** `cd tools && $PY -m unittest test_gps_pinos test_ghost_config test_bruce_config test_patch_marauder test_patch_ghost test_patch_bruce test_flash_firmwares`. Esperado: `OK`.

### Task 2: Guia de ligações e documentos

**Files:**
- Modify: `docs/hardware/ligacoes.html`, `docs/checklist-primeira-ligacao.md`, `README.md`, `CLAUDE.md`

- [ ] **Step 1: `ligacoes.html`.**
  - Seção nova "Energia", com o desenho, os cuidados e a ordem do spec.
  - Tela: ST7789 + XPT2046 (T_CLK 12, T_DIN 11, T_DO 13, T_CS 2, T_IRQ solto); VCC em 5Vin **só depois do jumper e da medição**. Sem CTP_*.
  - GPS: VCC em 5Vin, TX no GPIO 17, RX solto.
  - CC1101, NRF24 e PN532: VCC na saída do regulador de 3,3 V. Tirar a sugestão de ligar o NRF24 direto em 5 V e a de tela sem jumper.
  - Mapa de pinos: GPIO 2 = T_CS, 17 = GPS, 43/44 = livres (USB "COM"). "Se algo der errado": tirar `USE_HSPI_PORT` (contraria o `CLAUDE.md`) e o FT6336. A USB "COM" pode ser usada para alimentar.
- [ ] **Step 2: Checklist e README.** Trocar o GPS 43/44 pelo 17 e retirar as menções ao FT6336.
- [ ] **Step 3: `CLAUDE.md`.** Reescrever a armadilha do GPS 43/44 e registrar o jumper, o regulador e a pendência de conferir no aparelho.
- [ ] **Step 4: Conferir.** Procurar `FT6336|CTP_|ILI9341|HSPI|GPIO 4[34]` em `ligacoes.html`. Esperado: só a menção a 43/44 livres. Abrir a página e olhar.

### Task 3: Compilar

- [ ] **Step 1: Launcher.** `pio test -e native` e `pio run -e esp32-s3-devkitc-1`. Esperado: 182 testes e `SUCCESS`.
- [ ] **Step 2: Guardar os binários atuais** com o sufixo `.gps44.bin`.
- [ ] **Step 3: Marauder, Ghost e Bruce** com `tools/build_*.sh`, em `C:/fw/marauder-build`, `C:/fw/ghost` e `C:/fw/bruce`, e copiar para `firmwares/bin/`. O Bruce por último: ele troca o toolchain do launcher.
- [ ] **Step 4: Conferir tamanhos.** `flash_firmwares.py ... --dry-run` com os três. Esperado: aceitos.
- [ ] **Step 5: Anotar** os tamanhos no `CLAUDE.md`.

### Task 4: Gravar e conferir no aparelho (com o OK do usuário)

- [ ] **Step 1:** gravar o launcher e os três firmwares; cada um abre e volta ao menu.
- [ ] **Step 2 (usuário):** fazer a energia na ordem do guia.
- [ ] **Step 3 (usuário):** ligar o GPS e conferir os dados no launcher, Bruce, Marauder e Ghost; gravar o launcher pela COM3 com o GPS ligado.
