# ESP32-S3 Multi-Boot Cyber-Deck // Documento de Arquitetura e Evolução

## 1. Visão Geral da Ideia
Desenvolvimento de um dispositivo portátil multifuncional (*cyber-deck* / ferramenta de auditoria de RF, redes e hardware) de nível profissional baseado no microcontrolador **ESP32-S3 (16MB Flash / 8MB PSRAM)**. 

O grande diferencial do projeto é a **arquitetura Multi-Boot isolada via tabela de partições OTA (`partitions.csv`)**, permitindo alternar nativamente — sem perda de recursos ou conflitos de memória — entre múltiplos firmwares consagrados da comunidade e um módulo proprietário customizado, tudo gerenciado por um **Bootloader/Launcher estilo Matrix** com identidade visual própria.

---

## 2. Especificação Completa de Hardware

### Núcleo & Interface
* **Microcontrolador:** ESP32-S3 N16R8 (Dual-Core 240MHz, 16MB Flash QIO, 8MB PSRAM OPI).
* **Display & Entrada:** Tela TFT 2.8" SPI (320x240, driver ILI9341) com painel Touchscreen resistivo/capacitivo integrado.
* **Armazenamento:** Módulo leitor de cartão MicroSD (64GB formatado em FAT32) para logs PCAP, arquivos de Wardriving (`.csv`), bancos de sinais IR/Sub-GHz e mapas offline.

### Módulos de Rádio, Sensores & Periféricos
* **Sub-GHz RF:** Transceptor **CC1101** (433MHz / 315MHz / 868MHz / 915MHz) para captura, análise e replay de sinais de rádio.
* **2.4GHz Transceiver:** Módulo **NRF24L01+PA+LNA** com antena externa para análise de espectro, sniffing e injeção de pacotes 2.4GHz.
* **NFC / RFID:** Leitor e gravador **PN532** operando via barramento I2C (13.56MHz) para leitura, emulação e clonagem de tags/cartões.
* **Geolocalização:** Módulo GPS **u-blox NEO-M8N** (UART1) de alta precisão para carimbo de coordenadas em tempo real.
* **Infravermelho (IR):** Kit transmissor (LED IR de alta potência com transistor) e receptor demodulador (38kHz) para controle universal e captura de protocolos IR.

### Engenharia de Barramento e Estabilidade
* **SPI Unificado:** Compartilhamento inteligente do barramento SPI entre Display TFT, Touch, MicroSD, CC1101 e NRF24L01, com pinos Chip Select (CS) dedicados e **resistores de pull-up de $10\text{k}\Omega$** para evitar contenção de linha durante o boot.

---

## 3. O Que o Sistema Já Faz (Estado Atual)

### A. Arquitetura de Memória (`partitions.csv` - 16MB Flash)
O mapa de memória já está estruturado para suportar até 4 sistemas independentes coexistindo na Flash:
1. **`factory` (`app0`):** Launcher / Bootloader Matrix + Módulo Geo Exploit / RuView.
2. **`ota_0` (`app1`):** **Bruce Firmware** (Sub-GHz, NFC, IR, BadUSB).
3. **`ota_1` (`app2`):** **ESP32 Marauder** (Auditoria Wi-Fi/BLE, captura PCAP, Deauth, Wardriving).
4. **`ota_2` (`app3`):** **Ghost ESP** (Scanner rápido Wi-Fi/BLE e análise de canais).

### B. Interface Gráfica (UI/UX) & Segurança
* **Tela de Bloqueio Matrix:** Chuva de caracteres estilo Matrix rodando continuamente, com teclado numérico sem bordas e autenticação por PIN mestre (`1337`).
* **Diagnóstico de Hardware em Tempo Real (POST):** Rotina `POST_DIAGNOSTIC.SH` executada logo após o desbloqueio, testando linha a linha (com efeito máquina de escrever) a comunicação real com o MicroSD, PN532 (I2C), CC1101 (SPI), NRF24L01 e GPS NEO-M8N.
* **Seletor Multi-Boot Customizado:** Grid 2x2 flutuante sobre o fundo Matrix com as identidades visuais personalizadas (**Bruce**, **Ghost ESP**, **Marauder** e **Hacker Map / Geo Exploit**) e botões `(i)` individuais que abrem um modal com as especificações e partição de cada firmware.
* **Navegação Unificada:** Botão virtual discreto (`< MENU`) posicionado no canto inferior esquerdo dentro dos aplicativos para retorno rápido ao Launcher.
* **Pipeline de Conversão de Assets:** Script Python (`convert_icons.py`) pronto para converter os ícones originais em arrays `RGB565` com transparência (Chroma Key) para renderização nativa na biblioteca `TFT_eSPI`.

---

## 4. Próximas Evoluções (Roadmap)

### Fase 1: Consolidação dos Ícones e Compilação Base
- [ ] Executar o script `convert_icons.py` no ambiente VS Code (com Python + Pillow configurados) para gerar o header `custom_icons.h` com as 4 artes oficiais.
- [ ] Substituir os textos temporários do grid 2x2 pelas chamadas `tft.pushImage(...)` com os bitmaps convertidos.
- [ ] Compilar e gravar o Launcher na partição `factory` do ESP32-S3.

### Fase 2: Integração dos Binários Multi-Boot
- [ ] Compilar ou obter os binários (`.bin`) do **Bruce**, **Marauder** e **Ghost ESP** ajustados para a pinagem unificada (`pinout_config.h`).
- [ ] Realizar o flash de cada firmware em seu respectivo endereço de partição (`app1`, `app2`, `app3`) utilizando o `esptool.py`.
- [ ] Validar a troca de partição via `esp_ota_set_boot_partition()` e o retorno ao Launcher principal.

### Fase 3: Expansão do Módulo Customizado (Geo Exploit & RuView)
- [ ] **Renderizador de Mapas Offline:** Implementar leitura de tiles de mapa (formato `.bmp` ou binário indexado) salvos no cartão MicroSD, cruzando com as coordenadas NMEA do GPS **NEO-M8N**.
- [ ] **Plotagem de Wardriving:** Ler os arquivos `.csv` gerados pelo Marauder na pasta `/wardriving` do SD e plotar os pontos de acesso Wi-Fi/BLE diretamente sobre o mapa na tela TFT, coloridos por nível de segurança (Open, WEP, WPA2/WPA3).
- [ ] **Radar RuView:** Aprimorar o scanner passivo BLE/Wi-Fi com estimativa de distância por RSSI e alerta sonoro/visual de proximidade.

### Fase 4: Acabamento de Hardware (PCB & Case)
- [ ] Validação completa em protoboard/perfboard com todos os módulos conectados simultaneamente.
- [ ] Gerenciamento de bateria LiPo (circuito de carga TP4056 / BMS e leitura de tensão via divisor resistivo no pino ADC `GPIO 1` para exibir porcentagem real na barra superior).
- [ ] Modelagem 3D do case portátil (estilo cyber-deck ergonômico) com aberturas para antenas SMA (CC1101, NRF24, GPS), slot MicroSD, emissor IR e porta USB-C.
```