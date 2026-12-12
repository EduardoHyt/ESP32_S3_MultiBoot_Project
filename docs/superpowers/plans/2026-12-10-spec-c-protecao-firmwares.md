# Spec C: proteção entre firmwares - Plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** separar os dados dos firmwares e fazer todo reinício voltar ao launcher.

**Architecture:** a tabela de partições muda só nos 960 KB finais. O retorno usa o rollback do bootloader: Bruce e Marauder deixam de se confirmar, por uma função e por patches.

**Tech Stack:** PlatformIO, arduino-cli, esptool, Python `unittest`.

**Spec:** `docs/superpowers/specs/2026-12-10-spec-c-protecao-firmwares-design.md`

## Global Constraints

- `otadata` e `app0` a `app4` não mudam de endereço nem de tamanho.
- Sem commit e sem push. Gravar ou apagar na placa só com o OK do usuário.
- Começar só depois de terminar a compilação e a gravação do Spec B.
- `PY` = `~/.platformio/penv/Scripts/python.exe`.

## Review Focus

1. "sair" de dentro de um firmware não confirmado: volta ao launcher e fica nele. (Tarefa 4)
2. Bruce reinicia pelo Bluetooth e depois trava: o RST volta ao launcher. (Tarefa 4)
3. Área nova com lixo do LittleFS antigo: apagada na gravação. (Tarefa 4)
4. Rodar os patches duas vezes não duplica nada. (Tarefas 1 e 2)
5. RAM interna do Bruce e do Ghost após a NVS maior: BLE do Bruce ainda liga. (Tarefa 4)

---

### Task 1: Partições e Marauder

**Files:**
- Modify: `partitions.csv`, `firmwares/marauder/patch_marauder.py`, `tools/test_patch_marauder.py`
- Create: `tools/test_particoes.py`

- [ ] **Step 1: Teste da tabela** em `tools/test_particoes.py`, com `flash_firmwares.parse_partitions`:

```python
"""Confere a tabela de particoes: apps no lugar de sempre e dados sem sobreposicao."""
import os
import unittest

import flash_firmwares

with open(os.path.join(flash_firmwares.ROOT, "partitions.csv"), encoding="utf-8") as f:
    P = flash_firmwares.parse_partitions(f.read())


class ParticoesTest(unittest.TestCase):
    def test_apps_nao_mudam(self):
        esperado = {"otadata": (0xE000, 0x2000), "app0": (0x10000, 0x180000),
                    "app1": (0x190000, 0x440000), "app2": (0x5D0000, 0x400000),
                    "app3": (0x9D0000, 0x280000), "app4": (0xC50000, 0x2C0000)}
        for nome, valor in esperado.items():
            self.assertEqual(P[nome], valor, nome)

    def test_dados_separados(self):
        self.assertEqual(P["nvs"], (0xF10000, 0x10000))
        self.assertEqual(P["spiffs"], (0xF20000, 0xB0000))
        self.assertEqual(P["marauder"], (0xFD0000, 0x30000))

    def test_sem_sobreposicao_ate_16mb(self):
        fim = 0x9000
        for inicio, tam in sorted(P.values()):
            self.assertGreaterEqual(inicio, fim)
            fim = inicio + tam
        self.assertEqual(fim, 0x1000000)


if __name__ == "__main__":
    unittest.main()
```

- [ ] **Step 2: Teste do Marauder.** Em `test_patch_marauder.py`, o `settings.cpp` falso ganha a linha original `  if (!SPIFFS.begin(FORMAT_SPIFFS_IF_FAILED)) {`; depois do patch deve conter `SPIFFS.begin(FORMAT_SPIFFS_IF_FAILED, "/spiffs", 10, "marauder")` e, no `#else`, a original.
- [ ] **Step 3: Ver falhar**, mudar `partitions.csv` e o patch (`settings.cpp`, sob `MARAUDER_CYBERDECK`), e **ver passar**: `cd tools && $PY -m unittest test_particoes test_patch_marauder test_flash_firmwares`.

### Task 2: Todo reinício volta ao launcher

**Files:**
- Modify: `firmwares/bruce/cyberdeck/interface.cpp`, `firmwares/bruce/patch_bruce.py`, `firmwares/marauder/patch_marauder.py`, `tools/test_bruce_config.py`, `tools/test_patch_bruce.py`, `tools/test_patch_marauder.py`

- [ ] **Step 1: Testes.** `interface.cpp` e o `.ino` corrigido contêm `extern "C" bool verifyRollbackLater() { return true; }` (no Marauder uma vez só, mesmo com o patch aplicado duas vezes; nunca no `cyberdeck_exit.h`, que entra em vários arquivos). O `radio_mem.h` corrigido contém `esp_ota_set_boot_partition(esp_ota_get_running_partition());` antes do `esp_restart();`, e inclui `<esp_ota_ops.h>`.
- [ ] **Step 2: Ver falhar.**
- [ ] **Step 3: Implementar.** Atualizar também o comentário do `patch_bruce.py` que diz que o `otadata` continua no `app1`: deixa de ser verdade.
- [ ] **Step 4: Ver passar** com todos os testes de `tools/`.

### Task 3: Documentar e compilar

- [ ] **Step 1: `CLAUDE.md`.** Partições novas, regra do reinício, consequências e a medição da NVS; `README.md`: o resumo da tabela e o aviso de apagar 0xF10000; checklist: itens 31, 38 e os testes de reinício.
- [ ] **Step 2: Compilar** Marauder, Bruce e, por último, o launcher. Esperado: sucesso e `--dry-run` aceitando os três. Conferir no binário `partitions.bin` do launcher as três partições novas.

### Task 4: Gravar e conferir (com o OK do usuário)

- [ ] **Step 1:** `esptool erase-region 0xF10000 0xF0000`; gravar o launcher (com a tabela), o Bruce e o Marauder. O Ghost não muda.
- [ ] **Step 2 (usuário):** em cada firmware: abrir, RST da placa, e ver o launcher; abrir, desligar e ligar, e ver o launcher; abrir e "sair", desligar e ligar, e ver o launcher.
- [ ] **Step 3 (usuário):** Bluetooth do Bruce ligando; configurações de Bruce e Marauder mantidas depois de alternar entre os três.
