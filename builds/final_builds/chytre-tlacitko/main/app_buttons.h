// Obsluha tlacitek SW1 (GPIO1) a SW2 (GPIO2)
#pragma once

#include <stdint.h>
#include "esp_err.h"

esp_err_t app_buttons_init(uint16_t switch1_ep_id, uint16_t switch2_ep_id);
