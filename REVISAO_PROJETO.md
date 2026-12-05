# Revisão do Projeto: ESP32-S3 Multi-Boot Cyber-Deck

> **Desatualizado (revisão de 2026-12-03).** O estado atual (joystick, mapa offline, mapa ao vivo, Wi-Fi, medições e pendências) está no `CLAUDE.md` e em `docs/arquitetura-geomap-ruview.md`. Este arquivo fica como registro histórico.

> Documento de revisão gerado a partir da leitura da documentação, do `platformio.ini`, do `README.md`, da estrutura de arquivos e dos módulos de `include/`. O `src/main.cpp` (1011 linhas) não foi revisado linha a linha nesta passada; os pontos sobre ele devem ser confirmados.

---

## 1. Resumo

Dispositivo portátil baseado em **ESP32-S3 N16R8** (16MB Flash, 8MB PSRAM OPI) com tela TFT 2.8" ILI9341 e touch capacitivo FT6336. Um launcher próprio (estilo Matrix, liga direto no menu, sem senha) escolhe entre firmwares da comunidade gravados em partições OTA diferentes:

| Partição | Conteúdo | Situação |
|---|---|---|
| `ota_0` (app0) | Launcher Matrix + Geo Exploit / RuView | Desenvolvido (código próprio) |
| `ota_1` (app1) | Bruce | Binário em `firmwares/bin/bruce-cyberdeck.bin` |
| `ota_2` (app2) | Ghost ESP | **Sem binário nem pasta no projeto** |
| `ota_3` (app3) | ESP32 Marauder | Binário em `firmwares/bin/marauder-cyberdeck.bin` |
| `ota_4` (app4) | Livre | — |

**Uso pretendido:** ferramenta de auditoria de RF, redes e hardware, para uso em equipamentos e redes próprios ou com autorização formal.

---

## 2. Hardware

- **MCU:** ESP32-S3 N16R8.
- **Tela:** TFT 2.8" SPI 320x240, ILI9341.
- **Touch:** FT6336 (I2C `0x38`). SDA GPIO 8, SCL GPIO 18, RST GPIO 2, INT GPIO 17 (reservado; leitura por polling).
- **Sub-GHz:** CC1101 (433MHz).
- **2.4GHz:** NRF24L01+PA+LNA com antena externa.
- **NFC/RFID:** PN532 via I2C (`0x24`), dividindo o barramento com o touch.
- **GPS:** u-blox NEO-M8N (UART1).
- **IR:** emissor (LED de alta potência + transistor) e receptor de 38kHz.
- **Armazenamento:** microSD 64GB FAT32 em SPI.
- **Energia:** power bank USB com chave no cabo (sem gerenciamento de bateria LiPo).

**Barramentos compartilhados:**
- SPI: TFT, microSD, CC1101 e NRF24, com CS dedicado e pull-ups de 10kΩ nos CS.
- I2C: PN532 e FT6336.

---

## 3. Software: Pontos Fortes

- **Organização:** lógica separada em headers (`include/`) testáveis, com testes nativos em `test/` (`pio test -e native`).
- **Pinagem centralizada** em `include/pinout_config.h`.
- **Diagnóstico de boot (POST)** que lê registradores reais do CC1101 (VERSION) e do NRF24 (SETUP_AW), em vez de só checar presença.
- **Ferramentas de build e flash** (`tools/flash_firmwares.py`) com testes próprios (`tools/test_flash_firmwares.py`).
- **Simulador** de tela em `simulator/index.html` para testar sem o aparelho.
- **Documentação de bancada** (`docs/hardware/ligacoes.html`) com ordem de montagem.

---

## 4. Pontos de Atenção (Revisão)

### Alta prioridade

1. **Ghost ESP sem binário e sem pasta.** O README e o roadmap (Fase 2) tratam o Ghost ESP como partição `app2`, mas não há `firmwares/ghost/` nem `ghost-cyberdeck.bin`. Ou o item está incompleto, ou a partição fica vazia no flash.
2. **Pasta `assets/icons/` ausente.** O README manda colocar 4 imagens lá antes de rodar `convert_icons.py`, mas a pasta não existe no projeto. O `include/icons_placeholder.h` indica que o header `custom_icons.h` ainda não foi gerado.
3. **PIN `1337` (removido em 2026-12-02).** A senha e a tela de bloqueio foram retiradas por decisão do usuário: o aparelho liga direto no launcher. Antes servia como bloqueio de tela, não como segurança. Como o código está em repositório e o PIN está na documentação, qualquer pessoa com o aparelho e o código tem acesso. Vale deixar isso explícito ou mover o PIN para a NVS.

### Média prioridade

4. **Documento mestre duplicado e divergente.** Existe uma cópia em `Downloads\documenta_o_master_esp32_s3_multi_boot_cyber_deck.md` (5981 bytes) e outra dentro do projeto (7017 bytes). Mantenha só uma e aponte para ela.
5. **Arquivo residual `platformio.ini.bak`.** Remova se não for mais necessário.
6. **Binários dentro do código-fonte.** `firmwares/bin/*.bin` estão no mesmo diretório do projeto. Se o projeto for versionado, isso infla o repositório. Considere guardá-los em release ou em `.gitignore`, e registrar a versão e a origem de cada um.
7. **Partição `ota_4` e SPIFFS.** O README diz que `app4` está livre e também menciona SPIFFS. Confirme no `partitions.csv` se há espaço reservado para o SPIFFS e se a descrição bate com o arquivo.
8. **Roadmap com itens marcados como feitos sem validação.** O item de touch e GPS aparece como `[x]` mas com a nota "falta validar no aparelho". Separe "implementado" de "validado em hardware".
9. **Compartilhamento do I2C.** PN532 e FT6336 dividem o barramento. Não há pull-ups ou taxa de clock documentadas para o caso de ambos ativos ao mesmo tempo. Confirme no `ligacoes.html`.

### Baixa prioridade

10. **Interrupção do touch não usada.** `CTP_INT` está reservado, mas a leitura é por polling. Ok para o estágio atual, mas registre a decisão.
11. **Sem `ghost` ou `bruce` na tabela de testes.** Os testes nativos cobrem touch, GPS, geo log, histórico, RF, exit e smoke, mas nada cobre `flash_firmwares.py` contra partições reais além do teste unitário.

---

## 5. Roadmap: Situação

**Fase 1: Consolidação**
- [ ] Gerar `custom_icons.h` com `convert_icons.py` (bloqueado: falta `assets/icons/`).
- [ ] Trocar textos do grid 2x2 por `tft.pushImage(...)`.
- [ ] Compilar e gravar o launcher em `ota_0`.
- [x] Touch FT6336, botão "sair" e GPS básico (falta validar no aparelho).

**Fase 2: Binários multi-boot**
- [ ] Obter ou compilar Bruce, Marauder e Ghost ESP com a pinagem unificada (Ghost pendente).
- [ ] Gravar cada firmware na partição certa com `flash_firmwares.py`.
- [ ] Validar `esp_ota_set_boot_partition()` e o retorno ao launcher.
- [ ] Embutir `launcher_exit.h` em cada firmware.

**Fase 3: Geo Exploit / RuView**
- [ ] Renderizador de mapas offline (tiles no microSD).
- [x] Gravação de trajeto e histórico com desenho dos pontos.
- [ ] Plotagem de wardriving (WiGLE) sobre o mapa.
- [x] RuView (botão RADAR): 8 redes mais fortes do fim de um arquivo WiGLE, com RSSI, distância estimada e barra. Falta testar no aparelho.

**Fase 4: Hardware final**
- [ ] Validação completa em protoboard/perfboard.
- [ ] Modelagem 3D do case com aberturas para SMA, microSD, IR e USB-C.

---

## 6. Observação sobre Uso

O projeto inclui recursos de RF e redes como captura e replay Sub-GHz, sniffing e injeção 2.4GHz, clonagem de tags NFC e deauth Wi-Fi (via Marauder). Esses recursos são legítimos para auditoria própria, mas usá-los contra redes, dispositivos ou pessoas sem autorização é crime no Brasil (Lei 12.737/2012 e regras da Anatel sobre interferência em radiofrequência). Mantenha a documentação e o uso dentro de um escopo de teste autorizado.

---

## 7. Próximos Passos Sugeridos

1. Resolver os itens de alta prioridade (Ghost ESP, `assets/icons/`, PIN).
2. Unificar o documento mestre em um único arquivo.
3. Revisar `src/main.cpp` em uma passada dedicada, com foco em estados do launcher, troca de partição e tratamento de erro no POST.
4. Validar no aparelho os itens marcados como feitos.
