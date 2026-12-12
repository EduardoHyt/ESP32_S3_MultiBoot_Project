# Spec E: gravação e testes - Plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** gravador com modo manual e cópias, testes automáticos no GitHub e documentos em dia.

**Architecture:** tudo fica em `tools/flash_firmwares.py`, com as cópias em funções puras testáveis. O workflow só chama os comandos que já existem.

**Tech Stack:** Python (só biblioteca padrão), esptool, GitHub Actions.

**Spec:** `docs/superpowers/specs/2026-12-10-spec-e-gravacao-e-testes-design.md`

## Global Constraints

- Só biblioteca padrão no gravador. Mensagens em português simples.
- Opções do esptool com `_` (`write_flash`, `no_reset`), aceitas pelas versões 4 e 5.
- Sem commit e sem push. Não apagar as cópias manuais.
- Começar depois do Spec D.

## Review Focus

1. Gravação falha: nada é copiado. (Tarefa 1)
2. Sem terminal: não fica parado esperando Enter. (Tarefa 1)
3. `--voltar` junto com um arquivo do mesmo firmware: recusa. (Tarefa 1)
4. Limpeza das cópias nunca apaga outro firmware nem arquivo com outro nome. (Tarefa 1)
5. Imagem guardada que não cabe mais na partição: recusada como as outras. (Tarefa 1)

---

### Task 1: Gravador

**Files:** Modify: `tools/flash_firmwares.py`, `tools/test_flash_firmwares.py`, `.gitignore`

**Interfaces:** Produces:

```python
SLOTS = [("launcher", "app0"), ("bruce", "app1"), ("ghost", "app2"), ("marauder", "app3")]
def copias(pasta, nome): ...            # caminhos <nome>-AAAAMMDD-HHMMSS.bin, do mais antigo ao mais novo
def guardar(pasta, nome, dados, quando): ...  # quando: datetime; True se copiou; mantém 3
def anterior(pasta, nome): ...          # penúltima cópia ou None
def gravar(cmd, manual, perguntar, rodar=subprocess.call): ...  # perguntar: callable ou None (sem terminal)
```

- [ ] **Step 1: Testes** em `test_flash_firmwares.py` (pasta temporária; `D(n)` = `datetime(2026, 12, 10, 12, 0, n)`):

```python
def test_guarda_tres_e_so_do_firmware(self):
    ff.guardar(self.p, "ghost", b"g", D(0))
    for n in range(1, 6):
        ff.guardar(self.p, "bruce", bytes([n]), D(n))
    self.assertEqual(len(ff.copias(self.p, "bruce")), 3)
    self.assertEqual(len(ff.copias(self.p, "ghost")), 1)

def test_nao_guarda_repetido(self):
    self.assertTrue(ff.guardar(self.p, "bruce", b"a", D(1)))
    self.assertFalse(ff.guardar(self.p, "bruce", b"a", D(2)))

def test_anterior(self):
    ff.guardar(self.p, "bruce", b"a", D(1))
    self.assertIsNone(ff.anterior(self.p, "bruce"))
    ff.guardar(self.p, "bruce", b"b", D(2))
    with open(ff.anterior(self.p, "bruce"), "rb") as f:
        self.assertEqual(f.read(), b"a")

def test_falha_tenta_uma_vez_em_modo_manual(self):
    vistos = []
    def rodar(cmd):
        vistos.append(cmd)
        return 2 if len(vistos) == 1 else 0
    cmd = ["esptool", "--chip", "esp32s3", "write_flash", "0x0", "x"]
    self.assertEqual(ff.gravar(cmd, False, lambda: None, rodar), 0)
    i = vistos[1].index("--before")
    self.assertEqual(vistos[1][i + 1], "no_reset")
    self.assertLess(i, vistos[1].index("write_flash"))

def test_sem_terminal_nao_espera(self):
    vistos = []
    self.assertEqual(ff.gravar(["esptool", "write_flash"], False, None,
                               lambda c: vistos.append(c) or 2), 2)
    self.assertEqual(len(vistos), 1)
```

  E, chamando `main` com `gravar` trocado por `unittest.mock.patch`: falha não copia; `--dry-run` não copia; `--voltar bruce --bruce x.bin` sai com erro; `--voltar bruce` sem penúltima sai com erro.
- [ ] **Step 2:** ver falhar; implementar; ver passar: `cd tools && python -m unittest test_flash_firmwares`.
- [ ] **Step 3:** `.gitignore` com as três pastas. Conferir: `git check-ignore -v firmwares/bin/x .superpowers/x`.

### Task 2: Testes no GitHub

**Files:** Create: `.github/workflows/testes.yml`

- [ ] **Step 1:** `on: [push, pull_request]`, `permissions: contents: read`, `ubuntu-latest`, Python 3.12, cache de `~/.platformio`. Passos:
  - `pip install platformio -r tools/mapa/requirements.txt`
  - `pio test -e native`
  - `python -m unittest discover -p "test_*.py"` em `tools/`
  - `pio run -e esp32-s3-devkitc-1`
- [ ] **Step 2:** rodar os mesmos comandos nesta máquina (o teste do mapa pelo `.venv` dele). Esperado: tudo passa.

### Task 3: Documentos

- [ ] **Step 1:** aplicar a lista "Documentos" do spec.
- [ ] **Step 2:** `--dry-run` com os quatro arquivos. Esperado: endereços 0x10000, 0x190000, 0x5D0000 e 0x9D0000.
