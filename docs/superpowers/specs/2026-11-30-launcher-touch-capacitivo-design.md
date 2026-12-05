# Launcher: touch capacitivo FT6336 + botão "sair" — Design (curto)

Data: 2026-11-30

> **Substituído em 2026-12-02 (commit `d0ebd0e`): a tela de senha.** O launcher não tem mais senha nem tela de bloqueio: liga direto no menu em qualquer reinício, e o diagnóstico (POST) roda ao tocar no título do menu. Onde este documento fala em "senha", "tela de bloqueio" ou "ligar pela chave → senha + diagnóstico", não vale mais. O "sair" também mudou: toque longo (~1 s) no canto inferior direito ou botão físico GPIO 4.

## Intenção
O cyber-deck usa tela ILI9341 2.8" com touch **capacitivo FT6336**, mas o launcher lê touch pelo
TFT_eSPI, que só suporta o resistivo XPT2046. O aparelho só tem chave liga/desliga, então a volta
de qualquer firmware para o menu será por um botão discreto "sair" na tela. Esta rodada entrega
o launcher funcionando com o touch real e o mecanismo de "sair" — os firmwares (Bruce, Marauder,
Ghost) ficam para a rodada seguinte.

## Objetivos
- Launcher (senha, menu, modal (i), módulo Geo) operado pelo FT6336.
- Botão "sair" pequeno no **canto inferior direito** (padrão para todos os apps).
- Volta por reinício de software (`esp_reset_reason() == ESP_RST_SW`) → **direto ao menu**,
  sem senha nem diagnóstico. Ligar pela chave ou crash → senha + diagnóstico normais.
- `include/launcher_exit.h` autocontido, pronto para ser colado nos firmwares depois.
- **GPS básico funcionando (NEO-M8N):** teste real no POST e dados ao vivo na tela do Geo.

## Fora de escopo
- Compilar/portar Bruce, Marauder, Ghost; gravar binários nas partições.
- Fase 3 (mapas, wardriving, radar), bateria, case.
- Corrigir os testes simulados do POST (CC1101/NRF24) — anotado para depois.

## Anti-objetivos
- Um toque contínuo digitando o mesmo dígito várias vezes (touch precisa ser por "toque", não por "dedo apoiado").
- O "sair" disparar sem querer durante uso normal de um firmware.

## Abordagens consideradas
- **A. Driver próprio do FT6336 (~60 linhas, só `Wire`)** — ESCOLHIDA pelo usuário. Sem dependência,
  rotação sob nosso controle, e o mesmo código serve dentro do `launcher_exit.h` nos firmwares.
- B. Biblioteca `bb_captouch` — pronta e com autodetecção (FT6x36/GT911), mas é mais uma dependência
  e não serve para embutir nos firmwares.
- Descartada: Adafruit FT6206 (checagem de chip ID pode recusar o FT6336).

## Decidido com o usuário
- Só chave liga/desliga; nenhum botão físico extra.
- Launcher permanece em `ota_0` (`app0`). "Sair" = `esp_ota_set_boot_partition(ota_0)` + `esp_restart()`.
- "Sair" no canto inferior direito; ao voltar, vai direto ao menu de firmwares.
- Driver próprio (abordagem A).
- Incluir GPS básico nesta rodada (mapa offline/wardriving continuam na Fase 3).

## Design
- **Hardware/pinos (proposta do Claude, confirmar com a fiação):** FT6336 no I2C compartilhado com o
  PN532 — SDA 8 / SCL 18 (FT6336 @0x38, PN532 @0x24); INT 17 (`PIN_TOUCH_IRQ`); RST 2.
  `TOUCH_CS` (GPIO 4) e o `-DTOUCH_CS` do `platformio.ini` são removidos; TFT_eSPI fica só com a tela.
- **`include/ft6336.h`** (header-only): `ft6336_begin()`, `ft6336_read(&x,&y)` (dedo apoiado agora?)
  e `ft6336_tap(&x,&y)` (verdadeiro uma vez por toque, na borda de pressionar). Converte
  coordenadas do painel (240x320 retrato) para a rotação 1 do TFT (320x240 paisagem) via
  constantes `FT6336_SWAP_XY / INVERT_X / INVERT_Y`, ajustáveis no primeiro teste em hardware.
- **`include/launcher_exit.h`** (header-only): desenha o botão "sair" (~44x18 px, canto inferior
  direito) e `launcher_exit_check(x, y)` que, se o toque cair na área, chama
  `esp_ota_set_boot_partition(ota_0)` e `esp_restart()`. Depende só de `ft6336.h` + ESP-IDF;
  o desenho recebe um callback/objeto de tela para não depender de TFT_eSPI nos firmwares LVGL.
- **`src/main.cpp`:** troca todos os `tft.getTouch` por `ft6336_tap`; no `setup()`, se o reset for
  `ESP_RST_SW` vai direto a `STATE_LAUNCHER_MENU`; módulo Geo troca o `< MENU` do canto esquerdo
  por "sair" no canto direito (aqui ele só muda de estado, não reinicia, porque já está no launcher).
- **GPS (NEO-M8N, UART1 RX 44 / TX 43, 9600 baud):**
  - `Serial1.begin` sai do POST e vai para o `setup()`, para o GPS funcionar também quando o boot
    pula o diagnóstico (volta pelo "sair").
  - Leitura contínua alimentando um `TinyGPSPlus` (já está em `lib_deps`, hoje sem uso), chamada
    no `loop()` em todos os estados — sem bloquear a UI.
  - POST: espera até ~1,5 s por uma sentença NMEA válida (TinyGPSPlus com checksum OK).
    `[OK] GPS NMEA` se chegou; `[FAIL] GPS NO DATA` se nada chegou (fiação/alimentação).
    Fix de satélite não é exigido no POST (pode levar minutos a frio).
  - Tela do Geo: substitui o texto fixo "NEO-M8N ACTIVE" por dados ao vivo, atualizados ~1x/s:
    latitude, longitude, satélites, hora UTC e estado (`SEM DADOS` / `BUSCANDO SATS` / `FIX OK`).

## Hardware comprado (confirmado pelo usuário em 2026-11-30)
- Tela TFT 2.8" ILI9341 SPI, touch capacitivo FT6336 (pinos `CTP_SCL`, `CTP_SDA`, `CTP_RST`, `CTP_INT`).
- MicroSD em módulo SPI dedicado + Kingston 64GB FAT32 — atenção a módulos que não liberam MISO.
- CC1101 **só 433MHz**; NRF24L01+PA+LNA; PN532 em modo I2C (DIP); kit IR; GPS NEO-M8N com antena cerâmica.
- 4x 10kΩ pull-up nos CS: TFT, SD, CC1101, NRF24. 2x 100µF 16V: um no NRF24, um no CC1101.
- Alimentação por **power bank USB** com chave no cabo — Fase 4 (LiPo/TP4056/ADC de bateria) sai do roadmap.

## Deixado para o implementador
- Debounce/tempo mínimo entre toques; tamanho exato da área de toque do "sair".
- Calibrar `SWAP/INVERT` na primeira gravação (tela de teste mostrando o ponto tocado).
- Ajustes de README/doc master (ordem das partições, touch capacitivo).

## Riscos conhecidos
- Possível crash do TFT_eSPI 2.5.x no S3 em `tft.init()` (avisos "address zero" no build);
  correção usual `-DUSE_HSPI_PORT=1` se ocorrer.
- Validação real só é possível no hardware (o build confirma apenas compilação).
- GPIO 43 (TX para o GPS) recebe o log da ROM no boot; o NEO-M8N normalmente ignora.
- Fix de GPS em ambiente fechado pode não acontecer — testar perto de janela/ao ar livre.
