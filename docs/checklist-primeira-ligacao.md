# Checklist da primeira ligação do Cyber-Deck

**Data:** 2026-12-04 · **Revisado:** 2026-12-10

Este checklist junta tudo o que os planos deixaram para o aparelho:
- touch, Task 6;
- GPS e histórico;
- GeoMap e RuView, Tasks 3 e 6;
- Ghost ESP;
- as pendências do `CLAUDE.md`.

Siga na ordem. Anote o resultado de cada item (OK, falhou e o que apareceu) na coluna da direita ou num comentário no PR. Comandos `pio`: no Windows use `~/.platformio/penv/Scripts/pio.exe`.

## 0. Antes de ligar

- [ ] Cartão microSD em **FAT32**. Um cartão de 64 GB vem em exFAT e não é lido; formate com GUIFormat ou `mkfs.vfat -F 32`.
- [ ] Binários em `firmwares/bin/`: `bruce-cyberdeck.bin`, `ghost-cyberdeck.bin` e `marauder-cyberdeck.bin`. Se faltar algum, rode `tools/build_*.sh`.
- [ ] Testes no PC passando:
  - `pio test -e native`: todos (187 em 2026-12-10);
  - `cd tools && python -m unittest test_flash_firmwares test_ghost_config test_patch_ghost`.
- [ ] Porta serial anotada (`COMx`).

## 1. Gravação das partições

1. [ ] Gravar o launcher, que também grava o bootloader e a tabela de partições: `pio run -e esp32-s3-devkitc-1 -t upload`. Se o aparelho já tinha a tabela antiga (com o `app2` em 0x510000), regrave o launcher primeiro e só depois os firmwares.
2. [ ] **Partição vazia**, antes de gravar os firmwares: toque em BRUCE com o `app1` ainda vazio. **Esperado:** "PARTITION EMPTY!", sem reiniciar.
3. [ ] Conferir os firmwares sem gravar: `python tools/flash_firmwares.py --port COMx --bruce firmwares/bin/bruce-cyberdeck.bin --ghost firmwares/bin/ghost-cyberdeck.bin --marauder firmwares/bin/marauder-cyberdeck.bin --dry-run`. **Esperado:** o Bruce aceito em `app1` 0x190000, o Ghost em `app2` 0x5D0000 e o Marauder em `app3` 0x9D0000, cada um dentro do tamanho da sua partição.
4. [ ] Rodar o mesmo comando sem `--dry-run`.

## 2. Tela e menu

5. [ ] Ao ligar, entra direto no menu com a chuva Matrix, sem senha.
6. [ ] **O menu não pisca.** A chuva anima sem quadro preto entre um quadro e outro, e os rótulos BRUCE, GHOST ESP, MARAUDER e HACKER MAP ficam firmes. O menu é montado num framebuffer de 153.600 B na PSRAM.
7. [x] Reinício em loop no `tft.init()`: corrigido em 2026-12-09 com `-DUSE_FSPI_PORT=1` (não `USE_HSPI_PORT`, que disputaria os pinos com o SD).

## 3. Calibração do touch (launcher)

8. [x] Grave com `-DTOUCH_DEBUG`: a tela de calibração pede um toque em cada cruz e mostra os `XPT_CAL_*` (feito em 2026-12-09; valores em `include/xpt2046.h`).
9. [x] Depois da calibração, o ponto verde segue a caneta.
10. [ ] **Dedo apoiado não repete:** segure a caneta sobre um item do menu. Deve abrir uma vez só.
11. [ ] **Toques rápidos e leves:** todos registram. Se algum se perder, aumente a sensibilidade baixando `XPT_Z_MIN` em `touch_logic.h`.
12. [ ] **Touch ausente:** solte o `T_CS` e ligue o aparelho. **Esperado:** o launcher abre mesmo assim e mostra no rodapé "TOUCH NAO RESPONDE…".

## 4. Diagnóstico (POST)

14. [ ] Toque no título "ESP32-S3 MULTI-BOOT". **Esperado:** aparecem as linhas do microSD, PN532, CC1101, NRF24, GPS e touch.
15. [ ] Com o CC1101 e o NRF24 ligados: `[OK]   CC1101 433MHZ (VER 0x..)` e `[OK]   NRF24L01+PA+LNA 2.4G`.
16. [ ] Tire o CS de um deles. **Esperado:** `[FAIL] ... NAO RESPONDE`. Um valor estranho aparece como `[WARN] ... RESPOSTA 0x..`.

## 5. GPS, REC, HIST e RADAR (launcher)

17. [ ] Tela Geo perto de uma janela: o GPS sai de `BUSCANDO SATS` para `FIX OK`, com satélites, hora UTC e lat/lon.
18. [ ] Desconecte o TX do GPS. **Esperado:** `SEM DADOS` em cerca de 3 s, com `--` nos valores.
19. [ ] Com fix: REC → andar um pouco → PARAR → HIST. **Esperado:** o arquivo `[GEO]` aparece em `/geo/AAAAMMDD_HHMMSS.csv`; ao abrir, mostra pontos, distância e o desenho do trajeto.
20. [ ] **REC continua em outras telas:** com o REC ligado, abra o HIST e o RADAR. O "REC" vermelho fica no título e o arquivo continua crescendo.
21. [ ] **Corte de energia:** desligue pela chave durante o REC e religue. **Esperado:** o arquivo continua legível no HIST, perdendo no máximo cerca de 5 s.
22. [ ] Confira o `.csv` no PC (colunas `utc,lat,lon,alt_m,sats,hdop`).
23. [ ] "Sair" da tela Geo (canto inferior direito) volta ao menu sem reiniciar.

## 6. "Sair" em cada firmware

Em cada um, teste os dois jeitos. **Esperado:** volta ao menu do launcher.
- Toque longo de ~1 s no canto inferior direito.
- Botão do GPIO 4 para o GND por ~1 s.

24. [ ] **Bruce:** toque longo e botão.
25. [ ] **Marauder:** toque longo e botão.
26. [ ] **Ghost:** toque longo e botão. O botão funciona desde o boot, mesmo se a tela travar.

## 7. Varredura real no Marauder e no Bruce

27. [ ] Faça um wardrive no **Marauder** e volte pelo "sair". Anote a **pasta**, o **nome** e o **cabeçalho** do arquivo gravado no SD.
28. [ ] Repita no **Bruce**.
29. [ ] **Esperado:** o HIST mostra os dois como `[WIG]`, porque o leitor reconhece o cabeçalho `WigleWifi` ou o nome `wardrive*`. Ao abrir, os pontos aparecem coloridos pelo RSSI.
30. [ ] RADAR: mostra as 8 redes mais fortes com RSSI, distância estimada e barra. Ele abre o 1º arquivo WiGLE em ordem de **nome**, não de data; com mais de um arquivo, TROCA passa para o próximo.
31. [ ] O Bruce usa a partição `spiffs` e o Marauder, a `marauder`. Depois de usar os dois, confira que um não apagou as configurações do outro. Em cada firmware, aperte o RST da placa: tem que voltar ao launcher.
32. [ ] Se os arquivos estiverem numa pasta de 2º nível (ex.: `/marauder/wardrive/`), o `scanHistory` não os acha, porque só lê a raiz e o 1º nível. Anote: o ajuste é no leitor, não nos firmwares.

## 8. Ghost ESP no aparelho

33. [x] **Orientação do touch:** conferida em 2026-12-10 (XPT2046, em pé).
34. [ ] **Touch depois de ligar a frio:** confira que o touch responde logo ao ligar.
35. [ ] **SPI compartilhado:** tela, SD, CC1101 e NRF24 funcionam no Ghost, um depois do outro, sem a tela corromper.
36. [ ] **PN532 no I2C:** leia uma tag NFC.
37. [ ] **GPS (GPIO 17):** confira se o Ghost recebe dados.
38. [ ] **Configurações dos outros firmwares:** depois de usar o Ghost, volte ao launcher, ao Bruce e ao Marauder e confira que as configurações continuam lá. A NVS é compartilhada: o "Factory Reset" do Ghost a apaga para todos.
39. [ ] Erro de coredump a cada boot no log do Ghost: é esperado por enquanto, porque não existe partição de coredump.

## 9. Memória com arquivo grande (GeoMap, Task 6)

40. [ ] Gere um arquivo WiGLE com ~5000 linhas numa pasta de 1º nível do SD.
41. [ ] Com um log temporário de `ESP.getFreePsram()` (mudança de código, fazer numa branch), meça a PSRAM livre antes e depois de abrir o arquivo no HIST e no RADAR. O framebuffer do menu já ocupa 153.600 B. Registre os valores em "Medições registradas" no `CLAUDE.md`.

## Depois

- Atualize o `CLAUDE.md`, tirando de "Pendências" o que passou e registrando a calibração e as pastas reais.
- Os itens que falharam viram tarefas novas.
