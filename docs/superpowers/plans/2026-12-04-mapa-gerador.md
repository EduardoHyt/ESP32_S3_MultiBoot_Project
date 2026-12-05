# Gerador do mapa offline (fase 1): plano de implementação

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Gerar no PC, a partir de `C:\mapa\grande_sp.pmtiles`, os quadrados do mapa da Grande SP (zooms 12 a 17, estilo escuro), no formato que o launcher vai ler do SD.

**Architecture:** Três módulos Python em `tools/mapa/`.
- `mvt.py` e `tiles.py` têm a lógica pura: decodificar o formato vetorial, projeção, RGB565 e gravação segura.
- `render.py` desenha um **metatile**, um bloco de 4x4 quadrados de 1024 px, e o corta em 16 quadrados.
- `gerar_mapa.py` é a linha de comando: percorre a área, pula o que já existe, roda em paralelo e compõe uma vista de conferência a partir dos `.565` gravados.

**Tech Stack:** Python 3 (o do sistema já tem o Pillow 13), `pmtiles` (Python puro, só o `gerar_mapa.py` importa), `unittest`.

**Spec:** `docs/superpowers/specs/2026-12-04-mapa-offline-design.md`, seções 4, 5 e 8 (fase 1).

## Global Constraints

- Saída: `<saida>/mapa/<z>/<x>/<y>.565`, com `x`/`y` no esquema XYZ (origem no canto superior esquerdo, o mesmo do PMTiles). Cada arquivo tem 256x256 pixels em RGB565, **131.072 bytes**, sem cabeçalho.
- Ordem dos bytes: **big-endian (byte alto primeiro)**, a ordem do fio SPI do ILI9341. Ruling do plano: o spec deixa para o builder conferir na fase 2; aqui fica fixado, e a fase 2 confere com o tile de teste.
- Zooms 12 a 17. Área padrão: lon -47,21 a -46,18, lat -24,06 a -23,18. Os zooms 16 e 17 usam os dados do zoom 15 aproximados (o PMTiles vai só até o 15).
- Volume medido para a área padrão: **176.586 quadrados, ~23,1 GB**:

  | Zoom | Quadrados |
  |---|---|
  | 12 | 156 |
  | 13 | 575 |
  | 14 | 2.160 |
  | 15 | 8.455 |
  | 16 | 33.264 |
  | 17 | 131.976 |

- Estilo escuro aprovado (`docs/amostra-mapa.png`) com as melhorias: avenidas mais claras e grossas, nome das avenidas com prioridade, nenhum nome cortado.
- Sistema leve: um processo nunca carrega o `.pmtiles` inteiro (lê por `MmapSource`). Padrão de processos: número de núcleos - 2 (o PC tem 8 GB de RAM com pouca livre).
- Dados © OpenStreetMap (ODbL): o crédito vai no README junto da instrução de cópia. No aparelho, o crédito fica para a fase 2.
- Testes: `cd tools && python -m unittest test_gerar_mapa`. Os testes não podem exigir o `pmtiles` instalado.
- Commits só quando a usuária pedir. Ela autorizou commitar cada tarefa deste plano, como no plano do joystick: confirmar no handoff.

## Review Focus

1. **Quadrado sem dados de origem** (área rural sem nada, ou fora do recorte): o quadrado tem de ser gravado com o fundo, sem quebrar e sem ficar faltando. O launcher trata arquivo ausente como preto, mas um buraco no meio da cidade pareceria erro. Teste: `test_render_sem_dados_da_fundo` (Task 2).
2. **Execução interrompida** (fechar o terminal, o PC desligar): sobra `*.tmp` ou um arquivo com tamanho errado; a próxima execução tem de refazê-lo e não pulá-lo. Testes: `test_feito_so_com_tamanho_certo` e `test_grava_atomico_sem_tmp` (Task 1).
3. **Nomes com acento e cedilha** ("Rua Sílvia", "Jaú", "São Paulo"): devem chegar intactos do MVT até o desenho. Teste: `test_decode_utf8` (Task 1).
4. **Dados do quadrado com e sem gzip:** o Protomaps usa gzip, mas outro recorte pode não usar. Teste: `test_dados_gzip_ou_nao` (Task 1).
5. **Nome perto da borda do metatile:** não pode aparecer cortado. Teste: `test_rotulo_na_borda_descartado` (Task 2).

---

### Task 1: lógica pura (MVT, projeção, RGB565, gravação segura)

**Files:**
- Create: `tools/mapa/__init__.py` (vazio)
- Create: `tools/mapa/mvt.py`
- Create: `tools/mapa/tiles.py`
- Create: `tools/mapa/requirements.txt` (`pmtiles` e `Pillow`, sem versão fixa só no Pillow; `pmtiles==3.*`)
- Test: `tools/test_gerar_mapa.py`

**Interfaces:**
- Produces:
  - `mvt.decode(data: bytes) -> dict[str, tuple[int, list[tuple[int, dict, list[list[tuple[int, int]]]]]]]`: camada → `(extent, [(tipo_geom, props, aneis)])`. Os tipos são 1 ponto, 2 linha e 3 polígono, e o `ClosePath` repete o 1º ponto.
  - `mvt.descomprimir(data: bytes) -> bytes`: faz gunzip se começar com `1f 8b`; senão devolve igual.
  - `tiles.lonlat_para_pixel(lon: float, lat: float, z: int) -> tuple[float, float]`: pixel global, Web Mercator, 256 px por quadrado.
  - `tiles.lonlat_para_tile(lon, lat, z) -> tuple[int, int]`
  - `tiles.tiles_da_area(bbox: tuple[float, float, float, float], z: int) -> tuple[range, range]`: `bbox` = (lon_min, lat_min, lon_max, lat_max); devolve as faixas de x e de y, inclusivas.
  - `tiles.rgb565_be(img: PIL.Image) -> bytes`
  - `tiles.de_rgb565_be(data: bytes, w: int = 256, h: int = 256) -> PIL.Image`
  - `tiles.caminho(saida: str, z: int, x: int, y: int) -> str`
  - `tiles.feito(caminho: str) -> bool`: existe **e** tem exatamente 131.072 bytes.
  - `tiles.gravar_atomico(caminho: str, data: bytes) -> None`: cria as pastas, grava `caminho + ".tmp"` e faz `os.replace`.

- [ ] **Step 1: Write the failing tests** em `tools/test_gerar_mapa.py` (`unittest`; o `sys.path` já é `tools/`, então importe `from mapa import mvt, tiles`).
  - Escreva também, só no teste, um codificador mínimo `_tile(camada, extent, feats)` que monta os bytes protobuf de uma camada: varint, zigzag e comandos `MoveTo`/`LineTo`/`ClosePath`.

```python
def test_decode_linha_com_tags(self):
    data = _tile("roads", 4096, [(2, {"kind": "major_road", "name": "Avenida Paulista"}, [[(0, 0), (100, 50), (200, 50)]])])
    ext, feats = mvt.decode(data)["roads"]
    self.assertEqual(ext, 4096)
    self.assertEqual(feats[0][0], 2)
    self.assertEqual(feats[0][1], {"kind": "major_road", "name": "Avenida Paulista"})
    self.assertEqual(feats[0][2], [[(0, 0), (100, 50), (200, 50)]])
def test_decode_poligono_fecha(self):      # tipo 3 com ClosePath: ultimo ponto == primeiro
def test_decode_utf8(self):                # name "Rua Sílvia - Jaú - São Paulo" volta igual
def test_dados_gzip_ou_nao(self):          # descomprimir(gzip.compress(d)) == d e descomprimir(d) == d
def test_tile_masp(self):
    self.assertEqual(tiles.lonlat_para_tile(-46.6559, -23.5614, 17), (48549, 74366))
    self.assertEqual(tiles.lonlat_para_tile(-46.6559, -23.5614, 12), (1517, 2323))
def test_area_grande_sp_z12(self):
    xs, ys = tiles.tiles_da_area((-47.21, -24.06, -46.18, -23.18), 12)
    self.assertEqual((xs.start, xs.stop - 1, ys.start, ys.stop - 1), (1510, 1522, 2319, 2330))
def test_total_grande_sp(self):            # soma z12..z17 == 176586
def test_rgb565_be(self):                  # pixel (255,0,0)->b"\xf8\x00", (0,255,0)->b"\x07\xe0", (0,0,255)->b"\x00\x1f"; 256x256 -> 131072 bytes
def test_rgb565_ida_e_volta(self):         # de_rgb565_be(rgb565_be(img)) preserva cores ja quantizadas (ex.: (248, 252, 248))
def test_feito_so_com_tamanho_certo(self): # arquivo de 131072 bytes -> True; de 100 bytes -> False; ausente -> False
def test_grava_atomico_sem_tmp(self):      # apos gravar_atomico: arquivo com o conteudo e nenhum ".tmp" na pasta; um ".tmp" antigo nao conta como feito
```

- [ ] **Step 2: Run the tests to verify they fail**
  - Run: `cd tools && python -m unittest test_gerar_mapa -v`
  - Expected: ERROR com `ModuleNotFoundError: No module named 'mapa'`.

- [ ] **Step 3: Implement `mvt.py` and `tiles.py`** com as assinaturas acima.
  - O protótipo aprovado (`amostra.py`, na pasta temporária da sessão) já tem o decodificador e a projeção. Porte essas partes com nomes em português e sem rede.
  - Valores `Value` do MVT: string, float, double, int, uint, sint e bool.

- [ ] **Step 4: Run the tests to verify they pass**
  - Run: `cd tools && python -m unittest test_gerar_mapa -v`
  - Expected: todos OK.

- [ ] **Step 5: Commit**

```bash
git add tools/mapa/__init__.py tools/mapa/mvt.py tools/mapa/tiles.py tools/mapa/requirements.txt tools/test_gerar_mapa.py
git commit -m "feat: logica pura do gerador de mapa (MVT, projecao, RGB565)"
```

---

### Task 2: desenho do metatile (estilo escuro e nomes)

**Files:**
- Create: `tools/mapa/render.py`
- Test: `tools/test_gerar_mapa.py` (acrescentar)

**Interfaces:**
- Consumes: `mvt.decode`, `mvt.descomprimir`, `tiles.lonlat_para_pixel` (Task 1).
- Produces:
  - `render.META = 4` (o metatile tem 4x4 quadrados).
  - `render.ESTILO: dict[str, tuple[int, int, int]]` com estas chaves e valores:

    | Chave | Valor |
    |---|---|
    | `fundo` | (6, 10, 6) |
    | `parque` | (8, 34, 14) |
    | `agua` | (4, 30, 48) |
    | `predio` | (22, 30, 22) |
    | `rua` | (40, 64, 40) |
    | `avenida` | (90, 170, 80) |
    | `rodovia` | (150, 230, 70) |
    | `trilho` | (60, 60, 60) |
    | `nome` | (150, 255, 150) |
    | `nome_avenida` | (210, 255, 160) |

  - `render.fontes_origem(z: int, mx: int, my: int) -> list[tuple[int, int, int]]`: os quadrados `(zs, xs, ys)` do PMTiles que cobrem o metatile `(mx, my)`, com `zs = min(z, 15)`.
    - z ≤ 15: 4x4 quadrados de origem.
    - z = 16: 2x2.
    - z = 17: 1.
  - `render.desenhar_meta(z: int, mx: int, my: int, ler: Callable[[int, int, int], bytes | None], fonte: PIL.ImageFont) -> list[tuple[int, int, PIL.Image]]`: devolve os 16 quadrados `(x, y, img)` de 256x256. `ler(zs, xs, ys)` devolve os bytes crus do PMTiles, ou `None`.
  - `render.escolher_rotulos(cands: list[tuple[int, str, tuple[float, float, float, float]]], largura: int, altura: int) -> list[int]`: `cands` = (prioridade, nome, caixa). Devolve os índices aceitos.
    - Ordem: maior prioridade primeiro.
    - O mesmo nome entra uma vez só.
    - A caixa tem de caber inteira em `0..largura` x `0..altura`.
    - Nenhuma caixa pode sobrepor outra.

- **Regras de desenho** (decisões do plano, dentro do que o spec deixa ao builder):
  - Ordem das camadas: fundo, parques, água, prédios (z ≥ 16), ruas por importância e nomes.
  - Largura das linhas por zoom:

    | Tipo | z12–13 | z14–15 | z16 | z17 |
    |---|---|---|---|---|
    | rodovia | 2 | 3 | 5 | 6 |
    | avenida | 1 | 2 | 4 | 5 |
    | rua | — | 1 | 2 | 3 |
    | caminho (path) | — | — | — | 1 |

  - Nomes:
    - Avenidas e rodovias (prioridade 2) a partir do z14; ruas (prioridade 1) a partir do z16.
    - Fonte de 9 px, com contorno preto de 1 px.
    - Avenidas usam a cor `nome_avenida`.
  - **Ruling sobre a borda:** os nomes são escolhidos no metatile inteiro de 1024x1024. Um nome que cruzaria a borda do metatile é descartado, em vez de ser desenhado nos dois vizinhos.
    - Isso cumpre o objetivo do spec (nenhum nome cortado) de forma determinística, sem depender da ordem dos processos.
    - Custo: alguns nomes somem perto dessas bordas, a cada 4 quadrados.
  - A fonte é `C:/Windows/Fonts/consola.ttf` quando existe; senão, `ImageFont.load_default(9)`.

- [ ] **Step 1: Write the failing tests**

```python
def test_fontes_origem(self):
    self.assertEqual(len(render.fontes_origem(12, 377, 580)), 16)
    self.assertEqual(render.fontes_origem(17, 12137, 18591), [(15, 12137, 18591)])
    self.assertEqual(len(render.fontes_origem(16, 6043, 9276)), 4)
def test_render_sem_dados_da_fundo(self):   # ler sempre None -> 16 imagens 256x256, todas com pixel == ESTILO["fundo"]
def test_render_avenida_cor(self):          # tile sintetico (Task 1, _tile) com linha major_road horizontal no meio
                                            # -> pixel no meio da linha == ESTILO["avenida"]
def test_rotulo_prioridade(self):           # duas caixas sobrepostas: prioridade 2 fica, a 1 sai
def test_rotulo_na_borda_descartado(self):  # caixa (1000, 10, 1040, 20) em 1024x1024 -> nao aceita
def test_rotulo_nome_repetido(self):        # mesmo nome em dois lugares -> so o primeiro
```

- [ ] **Step 2: Run the tests to verify they fail**
  - Run: `cd tools && python -m unittest test_gerar_mapa -v`
  - Expected: ERROR `cannot import name 'render'`.

- [ ] **Step 3: Implement `render.py`**
  - Desenhe numa imagem de 1024x1024. As coordenadas de cada quadrado de origem são escaladas para o metatile.
  - O `buffer` do MVT pode sair fora da imagem; o Pillow corta.
  - Depois, recorte os 16 quadrados.

- [ ] **Step 4: Run the tests to verify they pass**
  - Run: `cd tools && python -m unittest test_gerar_mapa -v`
  - Expected: todos OK.

- [ ] **Step 5: Commit**

```bash
git add tools/mapa/render.py tools/test_gerar_mapa.py
git commit -m "feat: desenho do metatile do mapa no estilo escuro"
```

---

### Task 3: linha de comando, vista de conferência e amostra final

**Files:**
- Create: `tools/mapa/gerar_mapa.py`
- Test: `tools/test_gerar_mapa.py` (acrescentar)
- Modify: `.gitignore` (acrescentar `tools/mapa/.venv/` e `__pycache__/`). O `.gitignore` local está modificado pelo PlatformIO: commite só essas linhas (`git add -p`).

**Interfaces:**
- Consumes: Tasks 1 e 2.
- Produces:
  - `gerar_mapa.metatiles(bbox, z) -> list[tuple[int, int]]`: os metatiles `(mx, my)` que tocam a área, com `mx = x // 4`.
  - `gerar_mapa.gerar(entrada: str, saida: str, zooms: list[int], bbox, processos: int) -> dict`:
    - Devolve `{"gravados": int, "pulados": int, "segundos": float}`.
    - Só grava quadrados dentro da área (um metatile da borda pode passar da área: os quadrados de fora não são gravados).
    - Pula o metatile cujos quadrados dentro da área já estão todos `feito`.
  - `gerar_mapa.compor_vista(saida: str, lon: float, lat: float, z: int, w: int = 320, h: int = 240) -> PIL.Image`: monta a vista a partir dos `.565` gravados; quadrado ausente fica preto.
  - Linha de comando:

    ```
    python tools/mapa/gerar_mapa.py --entrada C:\mapa\grande_sp.pmtiles --saida C:\mapa\saida [--zooms 12-17] [--bbox -47.21,-24.06,-46.18,-23.18] [--processos N] [--vista lon,lat,z,arquivo.png]
    ```

    - `--vista` só compõe a imagem de conferência (ampliada 3x, sem suavizar) a partir do que já foi gerado.
    - O progresso é impresso a cada 50 metatiles: zoom, feitos/total e tempo estimado.

- [ ] **Step 1: Write the failing tests**

```python
def test_metatiles_cobrem_area(self):       # z12 da Grande SP: x 1510..1522 -> mx 377..380; y 2319..2330 -> my 579..582
def test_gerar_pula_feitos(self):           # entrada falsa: ler() sempre None (injete o leitor: gerar aceita ler= para teste);
                                            # 1a chamada grava N, 2a chamada grava 0 e pula N
def test_gerar_so_dentro_da_area(self):     # bbox pequena num z alto: nenhum arquivo fora das faixas de tiles_da_area
def test_compor_vista_le_565(self):         # grava um .565 de cor solida (0,252,0) e compoe a vista no centro dele -> pixel central (0,252,0)
```

  Para testar sem o `pmtiles`, `gerar(..., ler=None)` abre o PMTiles só quando `ler` não for dado. O `import pmtiles` fica dentro dessa função.

- [ ] **Step 2: Run the tests to verify they fail**
  - Run: `cd tools && python -m unittest test_gerar_mapa -v`
  - Expected: ERROR `cannot import name 'gerar_mapa'`.

- [ ] **Step 3: Implement `gerar_mapa.py`**
  - Use `multiprocessing.Pool(processos)` sobre os metatiles.
  - Cada processo abre o seu `Reader(MmapSource(open(entrada, "rb")))` uma vez, no `initializer`.

- [ ] **Step 4: Run the tests to verify they pass**
  - Run: `cd tools && python -m unittest test_gerar_mapa -v`
  - Expected: todos OK.

- [ ] **Step 5: Instale as dependências e gere a amostra** (um bairro, todos os zooms)

```bash
python -m venv tools/mapa/.venv
tools/mapa/.venv/Scripts/python -m pip install -r tools/mapa/requirements.txt
tools/mapa/.venv/Scripts/python tools/mapa/gerar_mapa.py --entrada C:/mapa/grande_sp.pmtiles --saida C:/mapa/amostra --bbox -46.672,-23.578,-46.635,-23.552
tools/mapa/.venv/Scripts/python tools/mapa/gerar_mapa.py --saida C:/mapa/amostra --vista -46.6559,-23.5614,17,docs/amostra-mapa-z17.png
tools/mapa/.venv/Scripts/python tools/mapa/gerar_mapa.py --saida C:/mapa/amostra --vista -46.6559,-23.5614,15,docs/amostra-mapa-z15.png
```

  - Expected: a pasta `C:/mapa/amostra/mapa/12..17` existe, e as duas imagens mostram o mesmo trecho da amostra aprovada.
  - Confira nas imagens:
    - a Av. Paulista com nome no z15;
    - as avenidas mais claras que as ruas;
    - nenhum nome cortado.
  - Abra as imagens para a usuária com `Invoke-Item`; ela não vê imagem lida só pela ferramenta.

- [ ] **Step 6: PARE e peça a aprovação da usuária para a amostra.** A geração completa (Task 4) só começa com o "aprovado" dela. Se ela pedir ajuste de estilo, mude só o `ESTILO` ou as regras de desenho e repita o Step 5.

- [ ] **Step 7: Commit**

```bash
git add tools/mapa/gerar_mapa.py tools/test_gerar_mapa.py docs/amostra-mapa-z17.png docs/amostra-mapa-z15.png
git add -p .gitignore
git commit -m "feat: gerador do mapa (linha de comando, retomada, vista de conferencia)"
```

---

### Task 4: geração completa e instruções de cópia

**Files:**
- Modify: `CLAUDE.md`:
  - seção "Comandos": como gerar e copiar;
  - seção "Medições registradas": tempo, quadrados e GB.
- Modify: `README.md` (seção "Mapa offline": gerar, copiar, crédito "© OpenStreetMap", FAT32)

**Interfaces:**
- Consumes: a linha de comando da Task 3.

- [ ] **Step 1: Rode a geração completa em segundo plano** (pode levar horas; a retomada permite parar)

```bash
tools/mapa/.venv/Scripts/python tools/mapa/gerar_mapa.py --entrada C:/mapa/grande_sp.pmtiles --saida C:/mapa/saida > C:/mapa/geracao.log 2>&1
```

  - Expected:
    - a última linha do log mostra `gravados` + `pulados` = 176.586;
    - `C:/mapa/saida/mapa` ocupa ~23 GB.
  - Se a memória do PC apertar, use `--processos 4`.

- [ ] **Step 2: Confira o resultado**
  - Conte os `.565` por zoom; os números têm de bater com a tabela das Global Constraints.
  - Confira que não ficou nenhum `*.tmp`.
  - Componha duas vistas com `--vista`, uma em Guarulhos e outra no ABC, longe da amostra, e abra-as para a usuária.

- [ ] **Step 3: Documente**
  - O comando de cópia: `robocopy C:\mapa\saida\mapa E:\mapa /E /MT:8`, onde `E:` é a letra do cartão.
  - O cartão precisa estar em FAT32.
  - O crédito do OpenStreetMap.
  - Registre as medições: tempo de geração, número de quadrados e tamanho em GB.

- [ ] **Step 4: Commit**

```bash
git add CLAUDE.md README.md
git commit -m "docs: geracao e copia do mapa offline, com medicoes"
```

- [ ] **Step 5: Avise a usuária** que a cópia para o SD é com ela: a máquina precisa do cartão no leitor. A cópia leva perto de 1 hora com o `robocopy` acima. O mapa só aparece no aparelho depois da fase 2.
