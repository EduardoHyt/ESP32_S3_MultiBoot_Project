# Rodada 2: gravação do GPS, histórico, POST real de RF e acabamento — Design (curto)

Data: 2026-11-30 · Aprovado pelo usuário ("sim, inclui tudo e pode começar").

## Intenção
Enquanto o hardware não é montado, deixar o launcher mais completo e o primeiro teste
mais informativo: o GPS passa a **salvar varreduras no SD**, existe uma tela de
**histórico** para ver varreduras antigas (inclusive as do Marauder/Bruce), o POST passa
a **testar CC1101 e NRF24 de verdade**, e os pontos pequenos da revisão anterior são fechados.

## Objetivos
1. **Acabamento (minors da rodada 1):**
   - Falha de I2C no touch não conta como "dedo solto" (não gera dígito duplo).
   - Toques rápidos durante esperas não se perdem (um toque fica guardado).
   - Leitura do FT6336 em uma transação I2C só (0x02..0x06).
   - Tela Geo: hora/satélites mostram `--` quando o GPS está em SEM DADOS; a faixa do GPS
     não apaga a grade.
   - Esperas (`delay`) continuam lendo o GPS (buffer de 1 KB não estoura).
   - Remover `TOUCH_I2C_ADDR` e `SPI_TOUCH_FREQUENCY` sem uso.
2. **POST real de RF:** CC1101 lê o registrador VERSION (0x31); NRF24 lê SETUP_AW (0x03).
   `[OK]` se o valor é o esperado, `[FAIL]` se 0x00/0xFF (nada respondendo),
   `[WARN]` se respondeu algo inesperado.
3. **Gravação do GPS (tela Geo):** botão **REC** (canto inferior esquerdo) liga/desliga.
   O arquivo só é criado no primeiro ponto com fix: `/geo/AAAAMMDD_HHMMSS.csv` (hora UTC
   do GPS). Um ponto por segundo com fix: `utc,lat,lon,alt_m,sats,hdop`. `flush` a cada
   5 s (a chave pode cortar a energia a qualquer momento). Sair da tela Geo para a gravação.
4. **Histórico:** botão **HIST** na tela Geo. Lista os `.csv`/`.log` da raiz do SD e das
   subpastas de 1º nível, reconhecendo trajetos do launcher (cabeçalho `utc,lat,lon`) e
   wardriving no formato WiGLE (Marauder/Bruce: primeira linha `WigleWifi` ou nome
   `wardrive_*`). Mais novos primeiro, rolagem por setas. Tocar num item abre o detalhe:
   nº de pontos/redes, início/fim, distância (trajeto), e o desenho dos pontos na tela.
5. **Script de gravação:** `tools/flash_firmwares.py` grava os `.bin` de Bruce/Ghost/Marauder
   nos endereços lidos do `partitions.csv`. Confere chip ESP32-S3, tamanho e aceita
   imagem "merged" (extrai o app de 0x10000).

## Fora de escopo
Botão "sair" dentro dos firmwares; mapa offline; escaneamento Wi-Fi pelo launcher.

## Abordagens
- Histórico por **convenção de pasta única** (exigir que tudo grave em `/geo`) — descartado:
  não controlamos onde Marauder/Bruce gravam (não confirmado na documentação).
- **Varredura por conteúdo** (raiz + 1 nível, reconhecer pela 1ª linha/nome) — escolhido
  (minha decisão): funciona sem saber a pasta exata dos firmwares.

## Decisões minhas (Claude)
- Gravação só na tela Geo e só com fix; sem fix nada é gravado (evita arquivos vazios).
- Sem hora válida no GPS ainda: nome `/geo/semhora_NNNN.csv`.
- Lista limitada a 64 arquivos; detalhe lê o arquivo em duas passadas (limites, depois desenho).

## Riscos
- Nomes reais dos arquivos do Marauder/Bruce não confirmados — o reconhecimento por conteúdo cobre.
- Tudo de hardware (SD, SPI do RF, touch) só é verificável no aparelho; a lógica pura tem testes.
