# LED RGB da placa nos ataques (2026-12-12)

## Intenção

O usuário quer ver no LED RGB da DevKit (WS2812 no GPIO 48) quando um firmware está fazendo
um ataque, sem olhar a tela. Hoje o GPIO 48 é o MID do joystick: o LED acende branco a cada
MID e não pode ser comandado (saída contra o botão em GND).

## Objetivos

- O MID do joystick sai do GPIO 48 e vai para o **GPIO 1** (livre: era o ADC da bateria, sem uso no código).
- O LED fica no GPIO 48 e cada firmware usa o **seu próprio** recurso de LED:
  - Marauder: `LedInterface` (vermelho no ataque, azul na escuta), ligado no pino 48.
  - Ghost: `rgb_manager` com `CONFIG_LED_DATA_PIN=48` (cores dos ataques do próprio Ghost).
  - Bruce: `HAS_RGB_LED` com `RGB_LED=48`; pisca nos ataques de RF (`blinkLed`).
- O launcher apaga o LED ao ligar (o WS2812 guarda a última cor depois do reinício).

## Não objetivos

- Padrão único de cores nos três firmwares (descartado: patches em muitas funções de ataque).
- Efeitos no launcher (só apagar).

## Anti-objetivos

- LED aceso no menu do launcher depois de sair de um ataque.
- MID do joystick parar de funcionar em qualquer tela.
- Firmware ficar mais pesado do que o recurso de LED que ele já tem.

## Abordagens

1. **Recurso de cada firmware (escolhida pelo usuário):** só configuração e pino; nada nas
   funções de ataque. Leve e fácil de manter ao atualizar os firmwares. O comportamento muda
   de um firmware para outro (o Bruce só pisca no RF).
2. Padrão único (vermelho Wi-Fi, azul BLE, verde RF) com patch em cada ataque: uniforme, mas
   muitos patches e manutenção difícil.

## Decisões

- Pino do MID: GPIO 1 em `pinout_config.h` (`PIN_JOY_MID`), `cyberdeck_exit.h` do Marauder
  (`CD_JOY_MID`), `sdkconfig.cyberdeck` do Ghost (`CONFIG_C_BTN`) e `interface.cpp`/`cyberdeck.ini`
  do Bruce. No Ghost, `CONFIG_LV_TOUCH_PIN_IRQ` sai do 1 (fica sem pino).
- Launcher: no `setup()`, manda "apagado" para o LED no 48 com o `neopixelWrite` do core
  (sem biblioteca nova).
- Bruce: LED começa apagado (sem cor fixa ao ligar), para não ficar aceso no menu.
- Atualizar `tools/test_gps_pinos.py` ou um teste equivalente para conferir o MID no 1 nos
  quatro lugares, e o guia `docs/hardware/ligacoes.html`.

## Fica para quem constrói

- Quais `define` do Marauder ligam o `LedInterface` para a placa (o `HAS_NEOPIXEL_LED` e o `PIN`)
  e se a biblioteca Adafruit_NeoPixel 1.12.0 já baixada pelo `build_marauder.sh` serve.
- Como o Bruce guarda a cor do LED (config no SD/NVS) e como deixá-la apagada por padrão.
- Medir os binários depois (regra "Sistema leve") e registrar no CLAUDE.md.

## No aparelho

Mover o fio do MID do 48 para o 1 **antes** de gravar o launcher novo. Depois: MID em cada
tela e em cada firmware, LED apagado no launcher, LED nos ataques do Marauder e do Ghost e no
RF do Bruce.
