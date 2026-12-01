// BOOT tlacitko (GPIO9) pro Matter factory reset
// Reseno mimo iot_button, protoze GPIO9 neni LP pin a polling by brzdil light sleep
// TODO: overit na HW

#include "app_reset.h"
#include "app_config.h"
#include "app_matter.h"

#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/timers.h"

static const char *TAG = "app_reset";

namespace {

TimerHandle_t s_hold_timer = nullptr;
uint32_t s_hold_ms = 0;
bool s_reset_armed = false;
bool s_reset_cancelled = false;

void IRAM_ATTR boot_gpio_isr(void *arg)
{
    (void)arg;
    gpio_intr_disable(APP_GPIO_BOOT);
    BaseType_t higher_prio_woken = pdFALSE;
    if (s_hold_timer) {
        xTimerStartFromISR(s_hold_timer, &higher_prio_woken);
    }
    if (higher_prio_woken == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

void boot_hold_timer_cb(TimerHandle_t timer)
{
    const bool pressed = (gpio_get_level(APP_GPIO_BOOT) == 0);

    if (pressed) {
        s_hold_ms += APP_RESET_POLL_PERIOD_MS;

        if (!s_reset_armed && !s_reset_cancelled && s_hold_ms >= APP_RESET_HOLD_MIN_MS) {
            s_reset_armed = true;
            gpio_set_level(APP_GPIO_USER_LED, 0); // rozsviti LED jako signal pro uvolneni
            ESP_LOGW(TAG, "BOOT >= 5 s: pustenim do 15 s spustis factory reset");
        } else if (s_reset_armed && s_hold_ms > APP_RESET_HOLD_MAX_MS) {
            s_reset_armed = false;
            s_reset_cancelled = true;
            gpio_set_level(APP_GPIO_USER_LED, 1);
            ESP_LOGW(TAG, "BOOT > 15 s: factory reset zrusen");
        }
        return;
    }

    xTimerStop(timer, 0);
    gpio_set_level(APP_GPIO_USER_LED, 1);

    const bool do_reset = s_reset_armed;
    s_hold_ms = 0;
    s_reset_armed = false;
    s_reset_cancelled = false;

    if (do_reset) {
        app_matter_schedule_factory_reset();
    } else {
        gpio_intr_enable(APP_GPIO_BOOT);
    }
}

} // namespace

esp_err_t app_reset_init(void)
{
    gpio_config_t io_conf = {};
    io_conf.pin_bit_mask = (1ULL << APP_GPIO_BOOT);
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE;
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    io_conf.intr_type = GPIO_INTR_LOW_LEVEL;

    esp_err_t err = gpio_config(&io_conf);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Chyba konfigurace GPIO%d: %s",
                 static_cast<int>(APP_GPIO_BOOT), esp_err_to_name(err));
        return err;
    }

    s_hold_timer = xTimerCreate("boot_hold", pdMS_TO_TICKS(APP_RESET_POLL_PERIOD_MS),
                                pdTRUE, nullptr, boot_hold_timer_cb);
    if (!s_hold_timer) {
        return ESP_ERR_NO_MEM;
    }

    err = gpio_install_isr_service(ESP_INTR_FLAG_IRAM);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Chyba init GPIO ISR sluzby: %s", esp_err_to_name(err));
        return err;
    }

    err = gpio_isr_handler_add(APP_GPIO_BOOT, boot_gpio_isr, nullptr);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Chyba registrace ISR pro BOOT: %s", esp_err_to_name(err));
        return err;
    }

    if (gpio_get_level(APP_GPIO_BOOT) == 0) {
        gpio_intr_disable(APP_GPIO_BOOT);
        xTimerStart(s_hold_timer, 0);
    } else {
        gpio_intr_enable(APP_GPIO_BOOT);
    }

    return ESP_OK;
}
