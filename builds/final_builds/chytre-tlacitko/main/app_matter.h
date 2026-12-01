// Matter datovy model a udalosti
#pragma once

#include <stdint.h>
#include "esp_err.h"

struct app_matter_endpoints_t {
    uint16_t switch1_ep_id;
    uint16_t switch2_ep_id;
    uint16_t power_source_ep_id;
};

esp_err_t app_matter_init(app_matter_endpoints_t *out_endpoints);
esp_err_t app_matter_start(void);

void app_matter_send_switch_initial_press(uint16_t endpoint_id);
void app_matter_send_switch_short_release(uint16_t endpoint_id);
void app_matter_update_battery(uint32_t voltage_mv, uint8_t percent_half, uint8_t charge_level);
void app_matter_schedule_factory_reset(void);
