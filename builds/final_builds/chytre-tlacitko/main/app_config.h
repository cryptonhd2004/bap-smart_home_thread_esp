// Konfigurace pinu, prahu a casovych intervalu (Seeed XIAO ESP32-C6)
#pragma once

#include <stddef.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "hal/adc_types.h"

// Piny tlacitek (LP piny kvuli wakeup z light sleepu)
constexpr gpio_num_t APP_GPIO_SW1 = GPIO_NUM_1;
constexpr gpio_num_t APP_GPIO_SW2 = GPIO_NUM_2;

// Mereni baterie na D0 (delic 1M / 1M, ADC1_CH0)
constexpr gpio_num_t APP_GPIO_BATTERY_ADC = GPIO_NUM_0;
constexpr adc_unit_t APP_BATTERY_ADC_UNIT = ADC_UNIT_1;
constexpr adc_channel_t APP_BATTERY_ADC_CHANNEL = ADC_CHANNEL_0;
constexpr adc_atten_t APP_BATTERY_ADC_ATTEN = ADC_ATTEN_DB_12;

// BOOT tlacitko (aktivni LOW) a uzivatelska LED (aktivni LOW)
constexpr gpio_num_t APP_GPIO_BOOT = GPIO_NUM_9;
constexpr gpio_num_t APP_GPIO_USER_LED = GPIO_NUM_15;

// GPIO21 (BSS138) nepouzivame, JP1 je zavreny a delic jede trvale

// Tlacitka spinaji 3V3, na DPS je externi 100k pull-down
constexpr uint8_t APP_BUTTON_ACTIVE_LEVEL = 1;

// BOOT factory reset (5 az 15 s)
constexpr uint32_t APP_RESET_HOLD_MIN_MS = 5000;
constexpr uint32_t APP_RESET_HOLD_MAX_MS = 15000;
constexpr uint32_t APP_RESET_POLL_PERIOD_MS = 100;

// Baterie
constexpr uint32_t APP_BATTERY_DIVIDER_RATIO = 2;
constexpr size_t APP_BATTERY_ADC_SAMPLES = 16;
constexpr uint32_t APP_BATTERY_ABSENT_MAX_MV = 1000; // pod 1 V = bez baterie
constexpr uint32_t APP_BATTERY_MEASURE_PERIOD_SEC = 15 * 60;
constexpr uint32_t APP_BATTERY_MIN_REPORT_INTERVAL_SEC = 15 * 60;
constexpr uint32_t APP_BATTERY_DELTA_MV = 20;
constexpr uint8_t APP_BATTERY_DELTA_HALF_PCT = 2; // 1 % = 2 pulprocenta

// Prahy BatChargeLevel
constexpr uint32_t APP_BATTERY_LEVEL_OK_MIN_MV = 3600;
constexpr uint32_t APP_BATTERY_LEVEL_WARNING_MIN_MV = 3300;

// Klidova krivka 1S LiPo (mV -> %)
struct app_battery_curve_point_t {
    uint16_t voltage_mv;
    uint8_t percent;
};

constexpr app_battery_curve_point_t APP_BATTERY_LIPO_CURVE[] = {
    {3300, 0},
    {3400, 5},
    {3500, 10},
    {3600, 15},
    {3650, 20},
    {3700, 30},
    {3750, 40},
    {3800, 50},
    {3850, 60},
    {3900, 70},
    {3950, 75},
    {4000, 80},
    {4050, 85},
    {4100, 90},
    {4150, 95},
    {4200, 100},
};
constexpr size_t APP_BATTERY_LIPO_CURVE_LEN =
    sizeof(APP_BATTERY_LIPO_CURVE) / sizeof(APP_BATTERY_LIPO_CURVE[0]);

constexpr uint16_t APP_COMMISSIONING_WINDOW_TIMEOUT_SEC = 300;
