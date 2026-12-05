// Ponte C -> C++ do "sair" do Ghost ESP (ver cyberdeck_exit.h).
//
// So a task do botao (pilha na RAM interna) reinicia no launcher. O touch roda na
// task RawInput do Ghost, cuja pilha fica na PSRAM: gravar o otadata dali dispara o
// assert do cache do spi_flash (CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM) e o
// aparelho reinicia de volta no Ghost. Por isso o touch so faz o pedido.
#include "cyberdeck_exit.h"

#include "driver/gpio.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "launcher_exit.h"

// RST do FT6336 (PIN_TOUCH_RST em include/pinout_config.h; conferido por test_patch_ghost)
#define CYBERDECK_TOUCH_RST_PIN 2

static volatile bool s_exit_requested = false;

static uint32_t cyberdeck_now_ms() {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

extern "C" void cyberdeck_exit_touch(bool down, uint16_t x, uint16_t y) {
    static ExitHold h;
    if (exit_hold_update(h, down, x, y, cyberdeck_now_ms())) s_exit_requested = true;
}

static void cyberdeck_exit_button_task(void*) {
    static ExitHold h;
    for (;;) {
        bool pressed = gpio_get_level((gpio_num_t)EXIT_BUTTON_PIN) == 0;
        if (exit_button_update(h, pressed, cyberdeck_now_ms()) || s_exit_requested) {
            launcher_exit_reboot();   // so retorna se falhar
            s_exit_requested = false;
        }
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

extern "C" void cyberdeck_exit_button_task_start(void) {
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = 1ULL << EXIT_BUTTON_PIN;
    cfg.mode = GPIO_MODE_INPUT;
    cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&cfg);
    // 4 KB: esp_ota_set_boot_partition valida a imagem do launcher e o esp_restart
    // roda os handlers de desligamento (Wi-Fi, BT) nesta pilha. Prioridade 5 para
    // nao ficar sem CPU durante os ataques do Ghost.
    xTaskCreate(cyberdeck_exit_button_task, "cd_exit_btn", 4096, nullptr, 5, nullptr);
}

// O Ghost nao aciona o RST do touch; o launcher faz o mesmo pulso no ft6336_begin.
// Sem ele o FT6336 depende do estado em que o firmware anterior deixou o pino.
extern "C" void cyberdeck_touch_reset(void) {
    gpio_config_t cfg = {};
    cfg.pin_bit_mask = 1ULL << CYBERDECK_TOUCH_RST_PIN;
    cfg.mode = GPIO_MODE_OUTPUT;
    cfg.pull_up_en = GPIO_PULLUP_DISABLE;
    cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
    cfg.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&cfg);
    gpio_set_level((gpio_num_t)CYBERDECK_TOUCH_RST_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level((gpio_num_t)CYBERDECK_TOUCH_RST_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(300));   // tempo de partida do FT6336
}
