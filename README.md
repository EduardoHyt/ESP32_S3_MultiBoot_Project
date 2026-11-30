# ESP32-S3 N16R8 Multi-Boot Cyber-Deck Project

Projeto completo para **VS Code + PlatformIO** com launcher estilo Matrix, bloqueio por senha (`1337`), diagnóstico de hardware em tempo real (POST), suporte a múltiplos firmwares via tabela de partições OTA (`partitions.csv`) e módulo integrado **Geo Exploit / RuView**.

## Estrutura da Pasta
- `platformio.ini`: Configuração do ESP32-S3 N16R8 (16MB Flash / 8MB OPI PSRAM) e pinagem `TFT_eSPI`.
- `partitions.csv`: Mapa de memória dividindo os 16MB de Flash entre Launcher (`app0`), Bruce (`app1`), GhostESP (`app2`), Marauder (`app3`) e partição auxiliar/SPIFFS.
- `include/pinout_config.h`: Pinagem unificada do barramento SPI compartilhado (TFT, Touch, MicroSD, CC1101, NRF24), I2C (PN532), UART (GPS NEO-M8N) e IR.
- `src/main.cpp`: Código-fonte principal do Bootloader/Launcher Matrix e do módulo Geo Exploit / RuView.
- `tools/convert_icons.py`: Script Python para converter suas imagens originais (`.png`/`.jpg`) nos arrays `RGB565` exatos para a tela TFT.
- `simulator/index.html`: Simulador visual da tela 320x240 para testar direto no VS Code (Live Server) ou navegador.

## Como usar no VS Code
1. Extraia o ZIP e abra a pasta `ESP32_S3_MultiBoot_Project` no **VS Code** (`Arquivo > Abrir Pasta...`).
2. Certifique-se de ter a extensão **PlatformIO IDE** instalada.
3. Coloque suas 4 imagens na pasta `assets/icons/` e rode:
   ```bash
   cd tools
   pip install pillow
   python convert_icons.py ../assets/icons/bruce.png ../assets/icons/ghost.png ../assets/icons/marauder.png ../assets/icons/geomap.png
   ```
4. Compile e faça o upload pelo ícone de seta (`PlatformIO: Upload`) na barra inferior do VS Code.
