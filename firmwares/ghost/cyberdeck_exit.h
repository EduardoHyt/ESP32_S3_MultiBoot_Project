// "Sair" do Ghost ESP para o launcher do Cyber-Deck (API em C).
// O Ghost e escrito em C; a logica do "sair" fica em include/exit_logic.h e
// include/launcher_exit.h (C++), compilados em cyberdeck_exit.cpp.
#ifndef CYBERDECK_EXIT_H
#define CYBERDECK_EXIT_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Toque ja em coordenadas de tela (em pe, 240x320). Segurar ~1 s no canto
// inferior direito reinicia no launcher (ota_0).
void cyberdeck_exit_touch(bool down, uint16_t x, uint16_t y);

// Configura o GPIO 4 com pull-up e cria uma task leve que, com o botao em
// nivel baixo por ~1 s, reinicia no launcher. Chamar uma vez no app_main.
void cyberdeck_exit_button_task_start(void);

// Verdadeiro uma vez por aperto do RST do joystick (GPIO 4): "voltar" no Ghost.
bool cyberdeck_back_take(void);

#ifdef __cplusplus
}
#endif

#endif
