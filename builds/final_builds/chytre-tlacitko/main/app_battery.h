// Mereni napeti baterie (GPIO0 / ADC1_CH0)
#pragma once

#include "esp_err.h"

esp_err_t app_battery_init(void);
esp_err_t app_battery_measure_now(void);
