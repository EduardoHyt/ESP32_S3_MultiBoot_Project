// Cyber-Deck: "sair" por botao fisico (GPIO 4 para GND, segurar ~1 s volta ao launcher).
// Copiado para o sketch do Marauder por patch_marauder.py. Chamado no loop() do Marauder e
// tambem na leitura do touch, para funcionar mesmo se o touch estiver parado ou ausente.
#pragma once
#ifdef MARAUDER_CYBERDECK
  #include <Arduino.h>
  #include "launcher_exit.h"
  static inline void cyberdeck_exit_button() {
    static bool init = false;
    if (!init) { pinMode(EXIT_BUTTON_PIN, INPUT_PULLUP); init = true; }
    launcher_exit_button_hold(digitalRead(EXIT_BUTTON_PIN) == LOW, millis());
  }
  #define CYBERDECK_EXIT_BUTTON() cyberdeck_exit_button()
#else
  #define CYBERDECK_EXIT_BUTTON()
#endif
