# Spec B: energia e pino do GPS

**Data:** 2026-12-10 · **Situação:** aprovado pelo usuário em conversa (opção B da energia, com o jumper IN-OUT).

## Objetivo

Deixar a energia e o GPS prontos **antes** de ligar os módulos, para evitar brownout e o conflito do GPS com a gravação.

**Fora do escopo:** SD do Ghost, bateria interna, tabela de partições.

## Problemas

1. O TX do GPS no GPIO 44 disputa o pino com o CH343 (USB marcado "COM"): atrapalha a gravação e corta o log.
2. No Marauder o GPS nunca receberia dados: `Serial2.begin(9600, SERIAL_8N1, GPS_TX, GPS_RX)` usa `GPS_TX` como pino de **entrada** (o TX do módulo), e o nosso patch põe ali o 43.
3. O Marauder manda o GPS mudar para 115200 (`$PCAS`); se o módulo obedecer, o launcher (9600) para de receber.
4. `docs/hardware/ligacoes.html` mostra a tela antiga (ILI9341 + FT6336) e manda usar o pino 5V, que nesta placa não recebe a USB com a ilha IN-OUT aberta.
5. Tudo no 3V3 da placa pode passar do limite do regulador quando o NRF24 transmite.

## Abordagens

- **GPS:** só o fio TX do módulo, no GPIO 17 (caminho único). O RX do módulo fica solto, o que também resolve o problema 3.
- **Energia:** A) tudo no 3V3 com capacitores; **B) regulador separado para os módulos (escolhida)**; C) só o jumper, rádios no 3V3 da placa. O usuário escolheu B e vai fazer também o jumper da C.

## Energia

```
USB -> placa (jumper IN-OUT fechado) -> pino 5Vin
        |- tela (J1 aberto = 5 V)
        |- GPS (tem regulador próprio)
        '- regulador 3,3 V (1 A ou mais) -> CC1101, NRF24, PN532
Pino 3V3 da placa -> SD e IR
Todos os GND juntos
```

- 100 µF no NRF24 e no CC1101, junto dos pinos; o capacitor já soldado na placa fica.
- Cuidados: soldar o jumper desligado e sem nada no 5Vin; medir 4,5 a 5,2 V entre 5Vin e GND antes de ligar módulos; nunca outra fonte no 5Vin com a USB ligada; CC1101, NRF24 e PN532 nunca em 5 V; confirmar o J1 da tela aberto antes de passá-la para 5 V.
- Conferir que nenhum sinal de módulo chega ao ESP32 acima de 3,3 V.
- Ordem: jumper, medir, tela, regulador (medir 3,3 V na saída), um módulo por vez, GPS por último.

## GPS

- Launcher, Bruce, Marauder e Ghost leem no GPIO 17; nenhum transmite para o GPS.
- O GPIO 17 era reserva do T_IRQ do touch, que não é ligado. O `CONFIG_LV_TOUCH_PIN_IRQ` do Ghost sai do 17.
- O Bruce guarda os pinos em arquivo; o pino novo é aplicado a cada boot, depois de a configuração ser lida.
- Um teste confere que os quatro usam o mesmo pino.

## Documentos

Refazer em `ligacoes.html` a tela ST7789, o touch XPT2046, a energia e o GPS; atualizar `CLAUDE.md`, `README.md` e o checklist.

## Conferência

- **PC:** testes nativos e das ferramentas passando; launcher e os três firmwares compilando dentro das partições.
- **Aparelho:** regravar os quatro; cada firmware abre; com o GPS ligado, a gravação pela COM3 funciona e launcher, Bruce, Marauder e Ghost recebem dados do GPS.
