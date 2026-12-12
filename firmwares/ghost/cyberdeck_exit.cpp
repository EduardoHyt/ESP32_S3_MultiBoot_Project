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
#include "joystick_logic.h"
#include "launcher_exit.h"

static volatile bool s_exit_requested = false;
static volatile bool s_back_requested = false;

static uint32_t cyberdeck_now_ms() {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

extern "C" void cyberdeck_exit_touch(bool down, uint16_t x, uint16_t y) {
    static ExitHold h;
    if (exit_hold_update(h, down, x, y, cyberdeck_now_ms())) s_exit_requested = true;
}

extern "C" bool cyberdeck_back_take(void) {
    if (!s_back_requested) return false;
    s_back_requested = false;
    return true;
}

static void cyberdeck_exit_button_task(void*) {
    static ExitHold h;
    static RstTap tap;
    for (;;) {
        bool pressed = gpio_get_level((gpio_num_t)EXIT_BUTTON_PIN) == 0;
        // toque rapido = voltar, decidido ao soltar (nenhum toque se perde entre as
        // leituras); segurou ~1 s = launcher
        if (rst_tap_update(tap, pressed, cyberdeck_now_ms())) s_back_requested = true;
        if (exit_button_update(h, pressed, cyberdeck_now_ms()) || s_exit_requested) {
            launcher_exit_reboot();   // so retorna se falhar
            s_exit_requested = false;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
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
