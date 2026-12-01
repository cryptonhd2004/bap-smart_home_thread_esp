// Hlavni soubor firmwaru pro chytre Matter-over-Thread tlacitko (XIAO ESP32-C6)

#include "app_battery.h"
#include "app_buttons.h"
#include "app_config.h"
#include "app_matter.h"
#include "app_reset.h"

#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "nvs_flash.h"
#if CONFIG_PM_ENABLE
#include "esp_pm.h"
#endif

#include <common_macros.h>

static const char *TAG = "app_main";

namespace {

void init_user_led(void)
{
    gpio_config_t led_conf = {};
    led_conf.pin_bit_mask = (1ULL << APP_GPIO_USER_LED);
    led_conf.mode = GPIO_MODE_OUTPUT;
    led_conf.pull_up_en = GPIO_PULLUP_DISABLE;
    led_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    led_conf.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&led_conf);

    // Aktivni LOW, po startu zhasnuta
    gpio_set_level(APP_GPIO_USER_LED, 1);
}

esp_err_t init_nvs(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Mazu NVS (%s)", esp_err_to_name(err));
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    return err;
}

} // namespace

extern "C" void app_main(void)
{
    esp_err_t err = init_nvs();
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "NVS init selhal: %s", esp_err_to_name(err)));

#if CONFIG_PM_ENABLE
    esp_pm_config_t pm_config = {
        .max_freq_mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
        .min_freq_mhz = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
#if CONFIG_FREERTOS_USE_TICKLESS_IDLE
        .light_sleep_enable = true,
#endif
    };
    err = esp_pm_configure(&pm_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "PM config selhal: %s", esp_err_to_name(err));
    }
#endif

    init_user_led();

    app_matter_endpoints_t endpoints = {};
    err = app_matter_init(&endpoints);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Matter init selhal"));

    err = app_matter_start();
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Matter start selhal"));

    err = app_buttons_init(endpoints.switch1_ep_id, endpoints.switch2_ep_id);
    ABORT_APP_ON_FAILURE(err == ESP_OK, ESP_LOGE(TAG, "Buttons init selhal"));

    err = app_reset_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Reset init selhal: %s", esp_err_to_name(err));
    }

    err = app_battery_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Battery init selhal: %s", esp_err_to_name(err));
    }

    ESP_LOGW(TAG, "Spusteno (SW1=ep%u, SW2=ep%u, BAT=ep%u)",
             endpoints.switch1_ep_id, endpoints.switch2_ep_id, endpoints.power_source_ep_id);
}
