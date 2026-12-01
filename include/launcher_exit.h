// Botao "sair" reutilizavel: pode ser copiado para dentro dos firmwares
// (Bruce, Marauder, Ghost) junto com exit_logic.h. Nao depende de TFT_eSPI:
// quem desenha e o callback do firmware.
#pragma once
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#include "exit_logic.h"

typedef void (*ExitDrawFn)(int16_t x, int16_t y, int16_t w, int16_t h, const char* label);

inline void launcher_exit_draw(ExitDrawFn fn) {
    if (fn) fn(EXIT_BTN_X, EXIT_BTN_Y, EXIT_BTN_W, EXIT_BTN_H, "sair");
}

// Aponta o boot para o launcher (ota_0) e reinicia. So retorna se ota_0 nao existir.
inline void launcher_exit_reboot() {
    const esp_partition_t* p = esp_partition_find_first(
        ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
    if (!p) {
        Serial.println("[exit] ota_0 nao encontrada");
        return;
    }
    esp_ota_set_boot_partition(p);
    esp_restart();
}

inline bool launcher_exit_check(uint16_t x, uint16_t y) {
    if (!exit_hit(x, y)) return false;
    launcher_exit_reboot();
    return false;
}
