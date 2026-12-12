// Botao "sair" reutilizavel: pode ser copiado para dentro dos firmwares
// (Bruce, Marauder, Ghost) junto com exit_logic.h. Nao depende de TFT_eSPI:
// quem desenha e o callback do firmware.
#pragma once
#include <stdint.h>
#include <esp_err.h>
#include <esp_log.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#include "exit_logic.h"

typedef void (*ExitDrawFn)(int16_t x, int16_t y, int16_t w, int16_t h, const char* label);

inline void launcher_exit_draw(ExitDrawFn fn) {
    if (fn) fn(EXIT_BTN_X, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, "sair");
}

// Aponta o boot para o launcher (ota_0) e reinicia. So retorna em caso de erro.
inline void launcher_exit_reboot() {
    const esp_partition_t* p = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    if (!p) {
        ESP_LOGE("exit", "ota_0 nao encontrada");
        return;
    }
    esp_err_t err = esp_ota_set_boot_partition(p);
    if (err != ESP_OK) {
        ESP_LOGE("exit", "falha ao apontar boot para ota_0: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGE("exit", "sair: voltando ao launcher");
    esp_restart();
}

// Verdadeiro se o toque caiu no botao (nesse caso so retorna se o reinicio falhou).
inline bool launcher_exit_check(uint16_t x, uint16_t y) {
    if (!exit_hit(x, y)) return false;
    launcher_exit_reboot();
    return true;
}

// Variante por toque longo (Bruce, Marauder): chame a cada leitura do touch, com
// down=false quando nao ha dedo. Segurar EXIT_HOLD_MS na area do "sair" (canto inferior
// direito de uma tela sw x sh) reinicia no launcher.
inline bool launcher_exit_hold_wh(bool down, uint16_t x, uint16_t y, uint32_t nowMs,
                                  int16_t sw, int16_t sh) {
    static ExitHold h;
    if (!exit_hold_update_wh(h, down, x, y, nowMs, sw, sh)) return false;
    launcher_exit_reboot();
    return true;
}

inline bool launcher_exit_hold(bool down, uint16_t x, uint16_t y, uint32_t nowMs) {
    return launcher_exit_hold_wh(down, x, y, nowMs, EXIT_SCREEN_W, EXIT_SCREEN_H);
}

// Variante por botao fisico (EXIT_BUTTON_PIN): chame com pressed = (digitalRead(EXIT_BUTTON_PIN) == LOW)
// a cada volta do laco de entrada. Segurar EXIT_HOLD_MS reinicia no launcher. O header nao
// depende do Arduino: quem chama configura o pino (INPUT_PULLUP) e le o nivel.
inline bool launcher_exit_button_hold(bool pressed, uint32_t nowMs) {
    static ExitHold h;
    if (!exit_button_update(h, pressed, nowMs)) return false;
    launcher_exit_reboot();
    return true;
}
