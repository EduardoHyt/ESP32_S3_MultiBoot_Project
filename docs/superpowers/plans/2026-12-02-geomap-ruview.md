# GeoMap + RuView Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Plotar no GeoMap as redes coletadas pelo Marauder e pelo Bruce (cada um na sua própria pasta do SD) e mostrar no RuView a lista de redes próximas com distância estimada.

**Architecture:** Lógica pura (filtro de arquivos, parse de RSSI, estimativa de distância) em headers `include/`, testada no PC com `pio test -e native`. A tela Geo e o RuView em `src/main.cpp` apenas consomem esses headers. Os firmwares não mudam: o `scanHistory` percorre a raiz do SD e as subpastas de 1º nível e acha os arquivos onde cada firmware os grava.

**Tech Stack:** C++17 (Arduino/ESP32-S3), PlatformIO, TFT_eSPI, Unity (testes nativos), SD via `SD`/`SPI`.

**Spec:** `docs/superpowers/specs/2026-12-02-geomap-ruview-design.md`

> **Estado em 2026-12-04:**
> - Tasks 1, 2 e 4 feitas. A Task 3 tem o código feito; as verificações no aparelho (passos 1 e 4) foram para `docs/checklist-primeira-ligacao.md`.
> - A **Task 5 foi substituída**: na revisão do spec em 2026-12-02 (commit `351e742`), a pasta única `/geo` (opção A) deu lugar à opção B.
> - A Task 6 continua pendente: precisa do aparelho e também está no checklist.
>
> Onde este plano ainda fala em "`/geo`", leia "as pastas que o `scanHistory` varre". Só o trajeto do REC do launcher vai para `/geo`.

## Global Constraints

- ~~Pasta única de coleta: `/geo`.~~ **Substituído (opção B):** cada firmware grava na própria pasta. O `scanHistory` lê a raiz e as subpastas de 1º nível. Só o trajeto do REC fica em `/geo` (`GEO_LOG_DIR` em `include/geo_log.h`). Não alterar os firmwares para gravar em outro lugar; ajustar o leitor (regra do `CLAUDE.md`).
- Formato de entrada: WiGLE CSV (já reconhecido por `history_logic.h`).
- Ghost ESP fora do GeoMap: arquivos com prefixo `ghost` são ignorados.
- Sem mapa de fundo nesta versão.
- Testes nativos: `pio test -e native`; não rodar na env `esp32-s3-devkitc-1`.

## Review Focus

- Linha WiGLE com RSSI vazio ou não numérico (ex.: `,,`) → deve ser ignorada, não virar `0` dBm.
- Arquivo de coleta com cabeçalho incompleto ou sem coluna `RSSI` → deve ser pulado sem travar o GeoMap.
- Lat/lon `0,0` (GPS sem fix gravado) → não deve ser plotado.
- Arquivo `/geo` vazio ou inexistente → tela mostra "sem dados", não trava.
- RSSI positivo ou fora de faixa (ex.: `+5`, `-200`) → não deve gerar distância negativa ou infinita.

---

### Task 1: Filtro de arquivos de `/geo`

**Files:**
- Create: `include/geo_source.h`
- Test: `test/test_native_geosource/test_main.cpp`

**Interfaces:**
- Produces: `bool geo_source_accepted(const char* basename)` — aceita `.csv`, rejeita prefixo `ghost` (sem diferenciar maiúsculas) e arquivos sem `.csv`.

- [x] **Step 1: Escrever o teste que falha**

```cpp
#include <unity.h>
#include "geo_source.h"

void test_aceita_wigle_marauder(void) {
    TEST_ASSERT_TRUE(geo_source_accepted("wardrive_20261202_101500.csv"));
}
void test_aceita_trajeto_launcher(void) {
    TEST_ASSERT_TRUE(geo_source_accepted("20261202_101500.csv"));
}
void test_rejeita_ghost(void) {
    TEST_ASSERT_FALSE(geo_source_accepted("ghost_scan_01.csv"));
    TEST_ASSERT_FALSE(geo_source_accepted("GHOST_scan.CSV"));
}
void test_rejeita_nao_csv(void) {
    TEST_ASSERT_FALSE(geo_source_accepted("notas.txt"));
}
```

- [x] **Step 2: Rodar e confirmar falha**

Run: `pio test -e native -f test_native_geosource`
Expected: FAIL (header não existe).

- [x] **Step 3: Implementar `geo_source_accepted` em `include/geo_source.h`**

Header-only, `inline`. Usar a mesma comparação sem diferenciar maiúsculas de `history_logic.h`.

- [x] **Step 4: Rodar e confirmar passagem**

Run: `pio test -e native -f test_native_geosource`
Expected: PASS (4 testes).

- [x] **Step 5: Commit**

```bash
git add include/geo_source.h test/test_native_geosource/test_main.cpp
git commit -m "feat: filter /geo sources, ignore ghost files"
```

---

### Task 2: Leitura de RSSI e estimativa de distância

**Files:**
- Create: `include/rssi_logic.h`
- Test: `test/test_native_rssi/test_main.cpp`

**Interfaces:**
- Produces:
  - `bool wigle_rssi(const char* line, int rssiCol, int* out)` — retorna `false` se o campo estiver vazio, não numérico, ou fora de `-127..0`.
  - `float estimate_distance_m(int rssi)` — `d = 10^((-59 - rssi) / 20.0)` (TX de referência -59 dBm a 1 m, expoente 2.0). Decisão minha: valores padrão de referência, ajustáveis depois.
- Consumes: `csv_field` de `include/history_logic.h`.

- [x] **Step 1: Escrever os testes que falham**

```cpp
#include <unity.h>
#include "rssi_logic.h"

void test_rssi_valido(void) {
    int r = 0;
    TEST_ASSERT_TRUE(wigle_rssi("AA:BB,SSID,WPA2,2026,6,-72", 5, &r));
    TEST_ASSERT_EQUAL_INT(-72, r);
}
void test_rssi_vazio_ignorado(void) {
    int r = 0;
    TEST_ASSERT_FALSE(wigle_rssi("AA:BB,SSID,WPA2,2026,6,", 5, &r));
}
void test_rssi_fora_de_faixa(void) {
    int r = 0;
    TEST_ASSERT_FALSE(wigle_rssi("AA:BB,SSID,WPA2,2026,6,+5", 5, &r));
    TEST_ASSERT_FALSE(wigle_rssi("AA:BB,SSID,WPA2,2026,6,-200", 5, &r));
}
void test_distancia_referencia(void) {
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, estimate_distance_m(-59));
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 10.0f, estimate_distance_m(-79));
}
```

- [x] **Step 2: Rodar e confirmar falha**

Run: `pio test -e native -f test_native_rssi`
Expected: FAIL (header não existe).

- [x] **Step 3: Implementar em `include/rssi_logic.h`**

`wigle_rssi` usa `csv_field`. `estimate_distance_m` usa `powf`. Faixa aceita: `-127..0`.

- [x] **Step 4: Rodar e confirmar passagem**

Run: `pio test -e native -f test_native_rssi`
Expected: PASS (4 testes).

- [x] **Step 5: Commit**

```bash
git add include/rssi_logic.h test/test_native_rssi/test_main.cpp
git commit -m "feat: parse WiGLE RSSI and estimate distance"
```

---

### Task 3: Pontos do GeoMap a partir de `/geo`

**Files:**
- Modify: `src/main.cpp` (tela Geo, função de desenho dos pontos)
- Modify: `include/history_logic.h` (aceitar o filtro de `geo_source.h`)

**Interfaces:**
- Consumes: `geo_source_accepted` (Task 1), `wigle_rssi` (Task 2), `csv_field`/leitura de lat/lon existente em `history_logic.h`.
- Produces: a tela Geo desenha pontos de redes sobre o trajeto, ignorando lat/lon `0,0` e linhas sem RSSI válido.

- [ ] **Step 1: Verificação manual antes de codar**

Copiar um arquivo WiGLE de teste para uma pasta de 1º nível do SD (ex.: `/marauder`) ou para a raiz. Confirmar que a tela Geo lista o arquivo em HIST.
Expected: arquivo aparece; `ghost_*.csv` não aparece após Task 1.

- [x] **Step 2: Integrar o filtro**

Em `history_logic.h`, a checagem de arquivo passa a chamar `geo_source_accepted` antes de aceitar o arquivo.

- [x] **Step 3: Desenhar os pontos**

Para cada linha aceita, converter lat/lon e desenhar um ponto colorido pelo RSSI (cor fixa por faixa, definir na implementação). Pular lat/lon `0,0`.

- [ ] **Step 4: Verificação no aparelho**

Abrir HIST, escolher um arquivo WiGLE, conferir que os pontos aparecem e que nenhum arquivo quebra a tela.
Expected: pontos visíveis; arquivo sem RSSI não derruba a tela.

- [x] **Step 5: Commit**

```bash
git add src/main.cpp include/history_logic.h
git commit -m "feat: plot WiGLE networks on GeoMap"
```

---

### Task 4: Lista de redes próximas no RuView

**Files:**
- Modify: `src/main.cpp` (`runGeoRuViewApp` ou tela RuView dedicada)

**Interfaces:**
- Consumes: `wigle_rssi`, `estimate_distance_m` (Task 2), `geo_source_accepted` (Task 1).
- Produces: lista das N redes mais próximas (menor distância estimada) do arquivo `/geo` mais recente.
- **Como ficou:** tela RuView no botão RADAR (`runRuViewApp`, `ruview_logic.h`), com as 8 redes de RSSI mais forte de uma janela de 24 KB no fim do arquivo. Abre o 1º arquivo WiGLE da lista do `scanHistory`, que está em ordem de nome, não de data. O botão TROCA passa para o próximo arquivo.

- [ ] **Step 1: Verificação manual**

Com um arquivo WiGLE em `/geo`, abrir RuView e confirmar que o sistema lê o arquivo mais recente.
Expected: tela mostra o nome do arquivo usado.

- [x] **Step 2: Implementar a lista**

Ler o arquivo, calcular a distância de cada rede e ordenar. Limitar a N redes (sugestão: 8, para caber na tela 320x240).

- [ ] **Step 3: Verificação no aparelho**

Conferir que a lista está ordenada por distância e que linhas sem RSSI não aparecem.
Expected: lista ordenada; nenhuma distância negativa ou infinita.

- [x] **Step 4: Commit**

```bash
git add src/main.cpp
git commit -m "feat: RuView nearby networks list"
```

---

### Task 5: ~~Ajuste dos firmwares Marauder e Bruce para gravar em `/geo`~~ — SUBSTITUÍDA

> **Não executar.** Na revisão do spec (2026-12-02, commit `351e742`), o usuário escolheu a opção B: Marauder e Bruce gravam nas próprias pastas e o launcher as encontra. Motivo: não mexer nem recompilar os firmwares só para mudar a pasta. O `scanHistory` já varre a raiz e as subpastas de 1º nível. Os passos abaixo ficam só como registro.
>
> O que sobrou desta tarefa é confirmar no aparelho em qual pasta, com que nome e em que formato cada firmware grava (item do `docs/checklist-primeira-ligacao.md`).

**Bloqueio:** o código-fonte original desses firmwares não está neste repositório (só os `.bin` e o `patch_marauder.py`). Esta tarefa só começa quando o código-fonte estiver disponível.

**Files:**
- Modify: código-fonte do Marauder e do Bruce (fora deste repositório, a definir)

- **Step 1: Descobrir a pasta atual**

Fazer uma coleta no aparelho e conferir em qual pasta do SD os arquivos aparecem.
Expected: nome da pasta registrado no documento de design (pendência 1).

- **Step 2: Localizar a constante de pasta no código-fonte**

Expected: arquivo e linha exatos onde a pasta é definida.

- **Step 3: Trocar a pasta para `/geo` e recompilar**

Expected: binário novo gravado na partição correta com `tools/flash_firmwares.py`.

- **Step 4: Verificação no aparelho**

Fazer uma coleta e conferir que o arquivo aparece em `/geo` e é lido pelo GeoMap.
Expected: arquivo em `/geo`; pontos aparecem na tela Geo.

- **Step 5: Commit** (no repositório do firmware)

```bash
git add <arquivo alterado>
git commit -m "feat: save WiGLE logs to /geo"
```

---

### Task 6: Medição de memória com trajeto grande

**Files:**
- Modify: nenhum; apenas medição.

> Pendente, no `docs/checklist-primeira-ligacao.md`. Agora a PSRAM também guarda o framebuffer do menu (153.600 B), então a medição vale mais.

- [ ] **Step 1: Gerar um arquivo WiGLE grande de teste** (ex.: 5000 linhas) numa pasta de 1º nível do SD.

- [ ] **Step 2: Medir PSRAM livre** antes e depois de abrir o GeoMap com esse arquivo, usando `ESP.getFreePsram()` no log serial.
Expected: valores registrados no documento de design (pendência 3). Se o aparelho travar, reduzir o limite de linhas lidas e registrar o valor.

---

## Ordem de execução

Tasks 1 e 2 são independentes e podem rodar em paralelo. Task 3 depende de 1 e 2. Task 4 depende de 2. Task 5 foi substituída (opção B) e não se executa. Task 6 vem depois de 3.
