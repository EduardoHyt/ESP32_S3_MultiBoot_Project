# Checklist da primeira ligação do Cyber-Deck

**Data:** 2026-12-04 · **Base:** `main` em `054ae0e`

Este checklist junta tudo o que os planos deixaram para o aparelho:
- touch capacitivo, Task 6;
- GPS e histórico;
- GeoMap e RuView, Tasks 3 e 6;
- Ghost ESP;
- as pendências do `CLAUDE.md`.

Siga na ordem. Anote o resultado de cada item (OK, falhou e o que apareceu) na coluna da direita ou num comentário no PR. Comandos `pio`: no Windows use `~/.platformio/penv/Scripts/pio.exe`.

## 0. Antes de ligar

- [ ] Cartão microSD em **FAT32**. Um cartão de 64 GB vem em exFAT e não é lido; formate com GUIFormat ou `mkfs.vfat -F 32`.
- [ ] Binários em `firmwares/bin/`: `bruce-cyberdeck.bin`, `ghost-cyberdeck.bin` e `marauder-cyberdeck.bin`. Se faltar algum, rode `tools/build_*.sh`.
- [ ] Testes no PC passando:
  - `pio test -e native`: 102/102;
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
7. [ ] Se a tela travar em `tft.init()` (reinício em loop), adicione `-DUSE_HSPI_PORT=1` em `build_flags` e regrave.

## 3. Calibração do touch (launcher)

8. [ ] Grave com `-DTOUCH_DEBUG` em `build_flags` e abra `pio device monitor`. **Esperado no boot:** `[touch] FT6336 ok`.
9. [ ] Toque nos cantos superior esquerdo e inferior direito. **Esperado:** o log `[touch] raw=... -> x,y` mostra cerca de `(0,0)` e `(319,239)`. Se sair espelhado ou girado, ajuste `FT6336_SWAP_XY`, `FT6336_INVERT_X` e `FT6336_INVERT_Y` em `include/ft6336.h` e regrave.
10. [ ] **Dedo apoiado não repete:** segure o dedo sobre um item do menu. Deve abrir uma vez só.
11. [ ] **Toques rápidos e leves:** todos registram. Se algum se perder, a ideia é ler o touch pelo `CTP_INT` (GPIO 17).
12. [ ] **Touch ausente:** desligue o FT6336 e ligue o aparelho. **Esperado:** o launcher abre mesmo assim, mostra no rodapé "TOUCH FT6336 NAO RESPONDE…" e o Serial loga `[touch] FT6336 sem resposta`.
13. [ ] Tire o `-DTOUCH_DEBUG`, grave a calibração final e anote os valores no `README.md`.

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
25. [ ] **Marauder:** toque longo e botão. Atenção: a zona do toque usa as coordenadas cruas do painel (em pé). Confirme qual canto funciona.
26. [ ] **Ghost:** toque longo e botão. O botão funciona desde o boot, mesmo se a tela travar.

## 7. Varredura real no Marauder e no Bruce

27. [ ] Faça um wardrive no **Marauder** e volte pelo "sair". Anote a **pasta**, o **nome** e o **cabeçalho** do arquivo gravado no SD.
28. [ ] Repita no **Bruce**.
29. [ ] **Esperado:** o HIST mostra os dois como `[WIG]`, porque o leitor reconhece o cabeçalho `WigleWifi` ou o nome `wardrive*`. Ao abrir, os pontos aparecem coloridos pelo RSSI.
30. [ ] RADAR: mostra as 8 redes mais fortes com RSSI, distância estimada e barra. Ele abre o 1º arquivo WiGLE em ordem de **nome**, não de data; com mais de um arquivo, TROCA passa para o próximo.
31. [ ] O Bruce e o Marauder dividem a partição `spiffs`. Depois de usar os dois, confira que um não apagou as configurações do outro.
32. [ ] Se os arquivos estiverem numa pasta de 2º nível (ex.: `/marauder/wardrive/`), o `scanHistory` não os acha, porque só lê a raiz e o 1º nível. Anote: o ajuste é no leitor, não nos firmwares.

## 8. Ghost ESP no aparelho

33. [ ] **Orientação do touch:** os toques caem onde o dedo está. Se não, ajuste `CONFIG_LV_FT6X36_SWAPXY`, `INVERT_X` e `INVERT_Y` em `firmwares/ghost/sdkconfig.cyberdeck` e rode `bash tools/build_ghost.sh /c/fw/ghost`.
34. [ ] **Touch depois de ligar a frio:** o Ghost não aciona o RST (GPIO 2) nem o INT (GPIO 17) do touch. Confira que o touch responde logo ao ligar.
35. [ ] **SPI compartilhado:** tela, SD, CC1101 e NRF24 funcionam no Ghost, um depois do outro, sem a tela corromper.
36. [ ] **PN532 no I2C do touch:** leia uma tag NFC e confira que o touch continua respondendo depois.
37. [ ] **GPS:** o Ghost usa os pinos 43/44 do console serial. Confira se o GPS recebe dados; se o console atrapalhar, passe o console para a USB.
38. [ ] **Configurações dos outros firmwares:** depois de usar o Ghost, volte ao launcher, ao Bruce e ao Marauder e confira que as configurações continuam lá. A NVS é compartilhada e o Ghost pode apagá-la.
39. [ ] Erro de coredump a cada boot no log do Ghost: é esperado por enquanto, porque não existe partição de coredump.

## 9. Memória com arquivo grande (GeoMap, Task 6)

40. [ ] Gere um arquivo WiGLE com ~5000 linhas numa pasta de 1º nível do SD.
41. [ ] Com um log temporário de `ESP.getFreePsram()` (mudança de código, fazer numa branch), meça a PSRAM livre antes e depois de abrir o arquivo no HIST e no RADAR. O framebuffer do menu já ocupa 153.600 B. Registre os valores em "Medições registradas" no `CLAUDE.md`.

## Depois

- Atualize o `CLAUDE.md`, tirando de "Pendências" o que passou e registrando a calibração e as pastas reais.
- Os itens que falharam viram tarefas novas.
