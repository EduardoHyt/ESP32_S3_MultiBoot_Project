// Cyber-Deck: "sair" por botao fisico (GPIO 4 para GND, segurar ~1 s volta ao launcher) e
// joystick 5D. Copiado para o sketch do Marauder por patch_marauder.py. O botao e lido no
// loop() do Marauder e tambem na leitura do touch, para funcionar mesmo sem touch.
//
// Joystick (pinos iguais ao launcher, include/pinout_config.h): a tela de toque do Marauder
// se divide em 3 faixas (cima / selecionar / baixo); cima, baixo, MID e direita "tocam" na
// faixa certa (joy_touch_zone). Esquerda e o RST rapido voltam ao menu anterior.
#pragma once
#ifdef MARAUDER_CYBERDECK
  #include <Arduino.h>
  #include "joystick_logic.h"
  #include "launcher_exit.h"

  #define CD_JOY_UP 40
  #define CD_JOY_DOWN 41
  #define CD_JOY_LEFT 42
  #define CD_JOY_RIGHT 47
  #define CD_JOY_MID 48

  static JoyState cd_joy;
  static bool cd_joy_back = false;

  static inline void cyberdeck_exit_button() {
    static bool init = false;
    if (!init) {
      pinMode(EXIT_BUTTON_PIN, INPUT_PULLUP);
      for (int p : {CD_JOY_UP, CD_JOY_DOWN, CD_JOY_LEFT, CD_JOY_RIGHT, CD_JOY_MID}) pinMode(p, INPUT_PULLUP);
      init = true;
    }
    bool rst = digitalRead(EXIT_BUTTON_PIN) == LOW;
    launcher_exit_button_hold(rst, millis());
    uint8_t m = 0;
    if (digitalRead(CD_JOY_UP) == LOW) m |= JOY_UP;
    if (digitalRead(CD_JOY_DOWN) == LOW) m |= JOY_DOWN;
    if (digitalRead(CD_JOY_LEFT) == LOW) m |= JOY_LEFT;
    if (digitalRead(CD_JOY_RIGHT) == LOW) m |= JOY_RIGHT;
    if (digitalRead(CD_JOY_MID) == LOW) m |= JOY_MID;
    if (rst) m |= JOY_BACK;
    JoyEvent e = joy_update(cd_joy, m, millis());
    if (e == JoyEvent::Left || e == JoyEvent::Back) cd_joy_back = true;
  }

  // Joystick segurado vira um toque na faixa certa da tela (so quando o dedo nao toca).
  static inline bool cyberdeck_joy_touch(uint16_t* x, uint16_t* y) {
    return joy_touch_zone(cd_joy.stable, TFT_WIDTH, TFT_HEIGHT, x, y);
  }

  // Verdadeiro uma vez por aperto de esquerda/RST (voltar).
  static inline bool cyberdeck_joy_back() {
    bool b = cd_joy_back;
    cd_joy_back = false;
    return b;
  }
  #define CYBERDECK_EXIT_BUTTON() cyberdeck_exit_button()
#else
  #define CYBERDECK_EXIT_BUTTON()
#endif
