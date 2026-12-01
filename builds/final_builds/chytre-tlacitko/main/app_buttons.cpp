// Tlacitka SW1 a SW2 pres iot_button s probuzenim z light sleepu (EXT1 HIGH)

#include "app_buttons.h"
#include "app_config.h"
#include "app_matter.h"

#include "esp_log.h"
#include "esp_sleep.h"

#include "button_gpio.h"
#include "iot_button.h"

static const char *TAG = "app_buttons";

namespace {

struct switch_button_ctx_t {
    gpio_num_t gpio;
    uint16_t endpoint_id;
    button_handle_t handle;
};

switch_button_ctx_t s_buttons[2] = {
    {APP_GPIO_SW1, 0, nullptr},
    {APP_GPIO_SW2, 0, nullptr},
};

void button_press_down_cb(void *arg, void *usr_data)
{
    (void)arg;
    const auto *ctx = static_cast<const switch_button_ctx_t *>(usr_data);
    if (!ctx) {
        return;
    }
    ESP_LOGW(TAG, "SW GPIO%d stisk -> ep %u", static_cast<int>(ctx->gpio), ctx->endpoint_id);
    app_matter_send_switch_initial_press(ctx->endpoint_id);
}

void button_press_up_cb(void *arg, void *usr_data)
{
    (void)arg;
    const auto *ctx = static_cast<const switch_button_ctx_t *>(usr_data);
    if (!ctx) {
        return;
    }
    ESP_LOGW(TAG, "SW GPIO%d pusteno -> ep %u", static_cast<int>(ctx->gpio), ctx->endpoint_id);
    app_matter_send_switch_short_release(ctx->endpoint_id);
}

// Workaround pro bug v espressif/button 4.2.3: po probuzeni vypne EXT1, ale pri usnuti ho uz nezapne
void buttons_enter_power_save_cb(void *usr_data)
{
    (void)usr_data;
#if CONFIG_PM_POWER_DOWN_PERIPHERAL_IN_LIGHT_SLEEP && SOC_PM_SUPPORT_EXT1_WAKEUP
    const uint64_t mask = (1ULL << APP_GPIO_SW1) | (1ULL << APP_GPIO_SW2);
    esp_err_t err = esp_sleep_enable_ext1_wakeup_io(mask, ESP_EXT1_WAKEUP_ANY_HIGH);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Chyba obnoveni EXT1 wakeup: %s", esp_err_to_name(err));
    }
#endif
}

esp_err_t init_single_button(switch_button_ctx_t *ctx)
{
    const button_config_t btn_cfg = {
        .long_press_time = 0,
        .short_press_time = 0,
    };
    const button_gpio_config_t gpio_cfg = {
        .gpio_num = static_cast<int32_t>(ctx->gpio),
        .active_level = APP_BUTTON_ACTIVE_LEVEL,
        .enable_power_save = true,
        .disable_pull = true, // na DPS je externi 100k pull-down
    };

    esp_err_t err = iot_button_new_gpio_device(&btn_cfg, &gpio_cfg, &ctx->handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Chyba init tlacitka GPIO%d: %s",
                 static_cast<int>(ctx->gpio), esp_err_to_name(err));
        return err;
    }

    err = iot_button_register_cb(ctx->handle, BUTTON_PRESS_DOWN, nullptr, button_press_down_cb, ctx);
    if (err != ESP_OK) {
        return err;
    }

    err = iot_button_register_cb(ctx->handle, BUTTON_PRESS_UP, nullptr, button_press_up_cb, ctx);
    if (err != ESP_OK) {
        return err;
    }

    return ESP_OK;
}

} // namespace

esp_err_t app_buttons_init(uint16_t switch1_ep_id, uint16_t switch2_ep_id)
{
    s_buttons[0].endpoint_id = switch1_ep_id;
    s_buttons[1].endpoint_id = switch2_ep_id;

    for (auto &btn : s_buttons) {
        esp_err_t err = init_single_button(&btn);
        if (err != ESP_OK) {
            return err;
        }
    }

    const button_power_save_config_t ps_cfg = {
        .enter_power_save_cb = buttons_enter_power_save_cb,
        .usr_data = nullptr,
    };
    esp_err_t err = iot_button_register_power_save_cb(&ps_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Chyba registrace power-save callbacku: %s", esp_err_to_name(err));
        return err;
    }

    buttons_enter_power_save_cb(nullptr);

    ESP_LOGW(TAG, "Tlacitka SW1 (GPIO%d->ep%u) a SW2 (GPIO%d->ep%u) OK",
             static_cast<int>(APP_GPIO_SW1), switch1_ep_id,
             static_cast<int>(APP_GPIO_SW2), switch2_ep_id);
    return ESP_OK;
}
