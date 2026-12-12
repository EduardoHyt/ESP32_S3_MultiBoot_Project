# Spec C: proteção entre firmwares

**Data:** 2026-12-10 · **Situação:** abordagens aprovadas pelo usuário (B nos arquivos, X no travamento).

## Objetivo

Um firmware não apaga os dados do outro, e um firmware travado nunca prende o aparelho.

**Fora do escopo:** endereços e tamanhos dos apps, cartão SD, criptografia, e o "Factory Reset" do Ghost (continua apagando as configurações de todos).

## Problemas

1. Bruce (LittleFS) e Marauder (SPIFFS) montam a mesma partição `spiffs`; cada um a formata ao não reconhecer o formato do outro.
2. A NVS (20 KB) é comum a todos. Medido na placa em 2026-12-10: 397 de 504 entradas em uso (79%); Ghost 164, driver de Wi-Fi 142. O Ghost apaga a NVS inteira se ela não abrir por falta de página livre.
3. O "sair" precisa que o firmware esteja rodando. Travado no boot, só se volta regravando pelo PC.

## Abordagens

- **Dados:** A) sem mexer na tabela (Marauder em LittleFS; NVS continua quase cheia). **B) redividir só os 960 KB finais (escolhida).**
- **Travamento:** **X) todo reinício volta ao launcher (escolhida).** Y) só se travar nos primeiros 10 s.

## Partições

Só o fim da flash muda; `otadata` e `app0` a `app4` ficam iguais.

| Nome | Uso | Endereço | Tamanho |
|---|---|---|---|
| `nvs` | configurações de todos | 0xF10000 | 0x10000 (64 KB) |
| `spiffs` | arquivos do Bruce (LittleFS) | 0xF20000 | 0xB0000 (704 KB) |
| `marauder` | arquivos do Marauder (SPIFFS) | 0xFD0000 | 0x30000 (192 KB) |

- A NVS fica com 64 KB, e não com os 128 KB citados na conversa: já é mais de 3 vezes a atual e gasta menos RAM interna (a NVS usa cerca de 22 KB de RAM por MB), que é curta no Bruce e no Ghost. A sobra foi para o Bruce.
- A área antiga da NVS (0x9000) fica sem uso.
- O Marauder monta `SPIFFS` na partição `marauder` (patch). Bruce, Ghost e launcher não mudam: acham as partições pelo nome.
- Na gravação, apagar 0xF10000 a 0xFFFFFF. As configurações e os arquivos internos dos três firmwares voltam ao padrão uma vez.

## Firmware travado

O bootloader do launcher tem rollback: um app escolhido pelo launcher que reinicia sem se confirmar perde a vez, e o boot volta ao anterior (launcher).

- **Bruce e Marauder** deixam de se confirmar sozinhos: definem `extern "C" bool verifyRollbackLater()` devolvendo `true`.
- **Ghost** já não se confirma (rollback desligado no build dele): só conferir.
- **Bruce, reinício por falta de memória do Bluetooth:** antes de reiniciar, marca o próprio Bruce como próximo boot (`esp_ota_set_boot_partition` da partição em execução). Assim ele volta ao Bruce, e o reinício seguinte volta ao launcher.
- **Consequência aceita:** qualquer outro reinício dentro de um firmware (menu "Reboot", deep sleep, falha) volta ao launcher.

## Conferência

- **PC:** teste da tabela (apps nos mesmos endereços, sem sobreposição, dentro de 16 MB); testes dos patches; firmwares compilando.
- **Aparelho:** em cada firmware, RST da placa volta ao launcher; desligar e ligar também; "sair" continua funcionando; o reinício do Bluetooth volta ao Bruce; mudar uma configuração no Bruce e uma no Marauder, alternar entre os três e conferir que as duas continuam.
- **Se o RST não voltar ao launcher,** o bootloader da placa não tem o rollback ativo: parar e rever esta parte com o usuário.
