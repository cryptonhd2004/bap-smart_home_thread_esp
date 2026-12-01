// Factory reset podrzenim BOOT (GPIO9) 5 az 15 s
#pragma once

#include "esp_err.h"

esp_err_t app_reset_init(void);
