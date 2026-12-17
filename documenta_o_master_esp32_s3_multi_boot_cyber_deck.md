# ESP32-S3 Multi-Boot Cyber-Deck // Documento de Arquitetura e Evolução

## 1. Visão Geral da Ideia
Desenvolvimento de um dispositivo portátil multifuncional (*cyber-deck* / ferramenta de auditoria de RF, redes e hardware) de nível profissional baseado no microcontrolador **ESP32-S3 (16MB Flash / 8MB PSRAM)**. 

O grande diferencial do projeto é a **arquitetura Multi-Boot isolada via tabela de partições OTA (`partitions.csv`)**, permitindo alternar nativamente — sem perda de recursos ou conflitos de memória — entre múltiplos firmwares consagrados da comunidade e um módulo proprietário customizado, tudo gerenciado por um **Bootloader/Launcher estilo Matrix** com identidade visual própria.

---

## 2. Especificação Completa de Hardware

### Núcleo & Interface
* **Microcontrolador:** ESP32-S3 N16R8 (Dual-Core 240MHz, 16MB Flash QIO, 8MB PSRAM OPI).
* **Display & Entrada:** Tela TFT 2.8" SPI (módulo vermelho TPM408-2.8, driver **ST7789**, usada **em pé**: 240x320) com touch **resistivo XPT2046**, no mesmo barramento SPI da tela (`T_CLK` 12, `T_DIN` 11, `T_DO` 13, `T_CS` GPIO 2; `T_IRQ` sem ligação, o toque é lido por pressão). Entrada também pelo **joystick 5D** (GPIO 40/41/42/47/48) e pelo botão de sair (GPIO 4). *Corrigido em 2026-12-13: até então este documento dizia ILI9341 + touch capacitivo FT6336 em I2C, com `CTP_INT` no GPIO 17 — que hoje é a entrada do GPS (`PIN_GPS_RX`).*
* **Alimentação:** Power bank USB com chave liga/desliga no cabo (único botão físico).
* **Armazenamento:** Módulo SPI dedicado de cartão MicroSD (64GB formatado em FAT32) para logs PCAP, arquivos de Wardriving (`.csv`), bancos de sinais IR/Sub-GHz e mapas offline.

### Módulos de Rádio, Sensores & Periféricos
* **Sub-GHz RF:** Transceptor **CC1101 (módulo de 433MHz)** para captura, análise e replay de sinais de rádio.
* **2.4GHz Transceiver:** Módulo **NRF24L01+PA+LNA** com antena externa para análise de espectro, sniffing e injeção de pacotes 2.4GHz.
* **NFC / RFID:** Leitor e gravador **PN532** operando via barramento I2C (13.56MHz, `SDA` GPIO 8 e `SCL` GPIO 18; sozinho no I2C desde que o touch passou a ser o XPT2046 no SPI) para leitura, emulação e clonagem de tags/cartões.
* **Geolocalização:** Módulo GPS **u-blox NEO-M8L-01A-81** (UART1) de alta precisão para carimbo de coordenadas em tempo real.
* **Infravermelho (IR):** Kit transmissor (LED IR de alta potência com transistor) e receptor demodulador (38kHz) para controle universal e captura de protocolos IR.

### Engenharia de Barramento e Estabilidade
* **SPI Unificado:** Compartilhamento do barramento SPI entre Display TFT, MicroSD, CC1101 e NRF24L01, com pinos Chip Select (CS) dedicados e **4 resistores de pull-up de 10kΩ** (CS de TFT, SD, CC1101 e NRF24) para evitar contenção de linha durante o boot.
* **Desacoplamento:** Um capacitor eletrolítico de 100µF/16V junto à alimentação do NRF24L01+PA+LNA e outro junto ao CC1101.

---

## 3. O Que o Sistema Já Faz (Estado Atual)

### A. Arquitetura de Memória (`partitions.csv` - 16MB Flash)
O mapa de memória suporta vários sistemas independentes coexistindo na Flash (ordem real usada pelo `main.cpp`):
1. **`ota_0` (`app0`):** Launcher / Bootloader Matrix + Módulo Geo Exploit / RuView.
2. **`ota_1` (`app1`):** **Bruce Firmware** (Sub-GHz, NFC, IR, BadUSB).
3. **`ota_2` (`app2`):** **Ghost ESP** (Scanner rápido Wi-Fi/BLE e análise de canais).
4. **`ota_3` (`app3`):** **ESP32 Marauder** (Auditoria Wi-Fi/BLE, captura PCAP, Deauth, Wardriving).
5. **`ota_4` (`app4`):** livre.

### B. Interface Gráfica (UI/UX) & Segurança
* **Launcher Matrix sem senha:** Chuva de caracteres estilo Matrix rodando continuamente atrás do menu. Ao ligar, entra direto no launcher (a tela de bloqueio e o PIN foram removidos em 2026-12-02).
* **Diagnóstico de Hardware em Tempo Real (POST):** Rotina `POST_DIAGNOSTIC.SH` executada sob demanda (toque no título do menu), testando linha a linha (com efeito máquina de escrever) o MicroSD, PN532 (I2C), CC1101 (SPI), NRF24L01, GPS NEO-M8L (espera sentença NMEA real) e touch XPT2046. CC1101 (registrador VERSION) e NRF24 (SETUP_AW) são lidos de verdade pelo SPI. O espaço livre do cartão também aparece na linha do MicroSD.
* **Seletor Multi-Boot Customizado:** Grid 2x2 flutuante sobre o fundo Matrix com as identidades visuais personalizadas (**Bruce**, **Ghost ESP**, **Marauder** e **Hacker Map / Geo Exploit**). Tocar em qualquer ponto do quadrante abre o firmware (os botões `(i)` foram removidos em 2026-12-04).
* **Navegação Unificada:** Botão discreto **"sair"** no canto inferior direito. Nos firmwares (`launcher_exit.h`) ele reinicia direto no Launcher (`ota_0`). Reinício por software vai direto ao menu, sem senha nem POST.
* **Geo Exploit / RuView:** GPS NEO-M8L lido ao vivo (estado, satélites, hora UTC, lat/lon). Botão **REC** grava o trajeto em `/geo/*.csv` e **HIST** lista varreduras antigas (trajetos do launcher e wardriving WiGLE do Marauder/Bruce) com resumo e desenho dos pontos.
* **Pipeline de Conversão de Assets:** Script Python (`convert_icons.py`) pronto para converter os ícones originais em arrays `RGB565` com transparência (Chroma Key) para renderização nativa na biblioteca `TFT_eSPI`.

---

## 4. Próximas Evoluções (Roadmap)

### Fase 1: Consolidação dos Ícones e Compilação Base
- [ ] Executar o script `convert_icons.py` no ambiente VS Code (com Python + Pillow configurados) para gerar o header `custom_icons.h` com as 4 artes oficiais.
- [ ] Substituir os textos temporários do grid 2x2 pelas chamadas `tft.pushImage(...)` com os bitmaps convertidos.
- [ ] Compilar e gravar o Launcher na partição `ota_0` (`app0`) do ESP32-S3.
- [x] Touch resistivo XPT2046 com driver próprio (`include/xpt2046.h`), botão "sair" e GPS básico (falta validar no aparelho).

### Fase 2: Integração dos Binários Multi-Boot
- [ ] Compilar ou obter os binários (`.bin`) do **Bruce**, **Marauder** e **Ghost ESP** ajustados para a pinagem unificada (`pinout_config.h`).
- [ ] Realizar o flash de cada firmware em seu respectivo endereço de partição (`app1`, `app2`, `app3`) com `tools/flash_firmwares.py` (confere chip e tamanho).
- [ ] Validar a troca de partição via `esp_ota_set_boot_partition()` e o retorno ao Launcher principal.
- [ ] Embutir `launcher_exit.h` (botão "sair") em cada firmware, usando o driver de touch capacitivo de cada um.

### Fase 3: Expansão do Módulo Customizado (Geo Exploit & RuView)
- [ ] **Renderizador de Mapas Offline:** Implementar leitura de tiles de mapa (formato `.bmp` ou binário indexado) salvos no cartão MicroSD, cruzando com as coordenadas NMEA do GPS **NEO-M8L**.
- [x] Gravação de trajeto e histórico com desenho simples dos pontos (sem mapa de fundo).
- [ ] **Plotagem de Wardriving:** Ler os arquivos de wardriving (WiGLE) gerados pelo Marauder/Bruce no SD e plotar os pontos de acesso Wi-Fi/BLE diretamente sobre o mapa na tela TFT, coloridos por nível de segurança (Open, WEP, WPA2/WPA3).
- [ ] **Radar RuView:** Aprimorar o scanner passivo BLE/Wi-Fi com estimativa de distância por RSSI e alerta sonoro/visual de proximidade.

### Fase 4: Acabamento de Hardware (PCB & Case)
> Alimentação por power bank USB: o gerenciamento de bateria LiPo saiu do roadmap.
- [ ] Validação completa em protoboard/perfboard com todos os módulos conectados simultaneamente.
- [ ] Modelagem 3D do case portátil (estilo cyber-deck ergonômico) com aberturas para antenas SMA (CC1101, NRF24, GPS), slot MicroSD, emissor IR e porta USB-C.
```