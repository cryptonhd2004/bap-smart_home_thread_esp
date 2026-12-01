// Mereni baterie pres ADC1 oneshot (prumer 16 vzorku, kalibrace curve fitting)

#include "app_battery.h"
#include "app_config.h"
#include "app_matter.h"

#include <stdlib.h>

#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_timer.h"

#include <app-common/zap-generated/cluster-enums.h>

static const char *TAG = "app_battery";

namespace {

esp_timer_handle_t s_periodic_timer = nullptr;
esp_timer_handle_t s_startup_timer = nullptr;

bool s_has_reported = false;
uint32_t s_last_voltage_mv = 0;
uint8_t s_last_percent_half = 0;
uint8_t s_last_charge_level = 0;
int64_t s_last_report_us = 0;

// Linearni interpolace LiPo krivky, vraci pulprocenta (0..200) pro Matter
uint8_t voltage_to_half_percent(uint32_t voltage_mv)
{
    if (voltage_mv <= APP_BATTERY_LIPO_CURVE[0].voltage_mv) {
        return 0;
    }
    const auto &last = APP_BATTERY_LIPO_CURVE[APP_BATTERY_LIPO_CURVE_LEN - 1];
    if (voltage_mv >= last.voltage_mv) {
        return 200;
    }

    for (size_t i = 0; i + 1 < APP_BATTERY_LIPO_CURVE_LEN; ++i) {
        const auto &p0 = APP_BATTERY_LIPO_CURVE[i];
        const auto &p1 = APP_BATTERY_LIPO_CURVE[i + 1];
        if (voltage_mv >= p0.voltage_mv && voltage_mv <= p1.voltage_mv) {
            const uint32_t dv = p1.voltage_mv - p0.voltage_mv;
            const uint32_t half_p0 = static_cast<uint32_t>(p0.percent) * 2U;
            const uint32_t half_p1 = static_cast<uint32_t>(p1.percent) * 2U;
            const uint32_t num = (voltage_mv - p0.voltage_mv) * (half_p1 - half_p0);
            const uint32_t half_pct = half_p0 + (num + dv / 2U) / dv;
            return static_cast<uint8_t>(half_pct > 200U ? 200U : half_pct);
        }
    }
    return 0;
}

uint8_t voltage_to_charge_level(uint32_t voltage_mv)
{
    using Level = chip::app::Clusters::PowerSource::BatChargeLevelEnum;
    if (voltage_mv > APP_BATTERY_LEVEL_OK_MIN_MV) {
        return static_cast<uint8_t>(Level::kOk);
    }
    if (voltage_mv >= APP_BATTERY_LEVEL_WARNING_MIN_MV) {
        return static_cast<uint8_t>(Level::kWarning);
    }
    return static_cast<uint8_t>(Level::kCritical);
}

// ADC alokujeme jen na mereni a hned uvolnime, at nebrani light sleepu
esp_err_t read_battery_voltage_mv(uint32_t *out_battery_mv)
{
    adc_oneshot_unit_handle_t adc_handle = nullptr;
    adc_oneshot_unit_init_cfg_t unit_cfg = {};
    unit_cfg.unit_id = APP_BATTERY_ADC_UNIT;
    unit_cfg.ulp_mode = ADC_ULP_MODE_DISABLE;

    esp_err_t err = adc_oneshot_new_unit(&unit_cfg, &adc_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Chyba init ADC1: %s", esp_err_to_name(err));
        return err;
    }

    adc_oneshot_chan_cfg_t chan_cfg = {
        .atten = APP_BATTERY_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    err = adc_oneshot_config_channel(adc_handle, APP_BATTERY_ADC_CHANNEL, &chan_cfg);
    if (err != ESP_OK) {
        adc_oneshot_del_unit(adc_handle);
        ESP_LOGE(TAG, "Chyba konfigurace ADC kanalu: %s", esp_err_to_name(err));
        return err;
    }

    adc_cali_handle_t cali_handle = nullptr;
    bool calibrated = false;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id = APP_BATTERY_ADC_UNIT,
        .chan = APP_BATTERY_ADC_CHANNEL,
        .atten = APP_BATTERY_ADC_ATTEN,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    if (adc_cali_create_scheme_curve_fitting(&cali_cfg, &cali_handle) == ESP_OK) {
        calibrated = true;
    } else {
        ESP_LOGW(TAG, "ADC kalibrace nedostupna, pouziji priblizny prepocet");
    }
#endif

    int64_t raw_sum = 0;
    size_t valid_samples = 0;
    for (size_t i = 0; i < APP_BATTERY_ADC_SAMPLES; ++i) {
        int raw = 0;
        if (adc_oneshot_read(adc_handle, APP_BATTERY_ADC_CHANNEL, &raw) == ESP_OK) {
            raw_sum += raw;
            ++valid_samples;
        }
    }

    int pin_mv = 0;
    if (valid_samples > 0) {
        const int raw_avg = static_cast<int>(raw_sum / static_cast<int64_t>(valid_samples));
        if (calibrated) {
            err = adc_cali_raw_to_voltage(cali_handle, raw_avg, &pin_mv);
        } else {
            pin_mv = (raw_avg * 3300) / 4095;
            err = ESP_OK;
        }
    } else {
        err = ESP_FAIL;
    }

#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    if (calibrated && cali_handle) {
        adc_cali_delete_scheme_curve_fitting(cali_handle);
    }
#endif
    adc_oneshot_del_unit(adc_handle);

    if (err != ESP_OK || pin_mv < 0) {
        return (err != ESP_OK) ? err : ESP_FAIL;
    }

    *out_battery_mv = static_cast<uint32_t>(pin_mv) * APP_BATTERY_DIVIDER_RATIO;
    return ESP_OK;
}

void battery_timer_cb(void *arg)
{
    (void)arg;
    app_battery_measure_now();
}

} // namespace

esp_err_t app_battery_measure_now(void)
{
    uint32_t voltage_mv = 0;
    esp_err_t err = read_battery_voltage_mv(&voltage_mv);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Mereni baterie selhalo: %s", esp_err_to_name(err));
        return err;
    }

    // Pod 1 V bereme jako odpojenou baterii
    if (voltage_mv <= APP_BATTERY_ABSENT_MAX_MV) {
        ESP_LOGW(TAG, "Baterie nepripojena (%lu mV), nezapisuji",
                 static_cast<unsigned long>(voltage_mv));
        return ESP_OK;
    }

    const uint8_t percent_half = voltage_to_half_percent(voltage_mv);
    const uint8_t charge_level = voltage_to_charge_level(voltage_mv);
    const int64_t now_us = esp_timer_get_time();

    const bool voltage_changed =
        !s_has_reported ||
        (labs(static_cast<long>(voltage_mv) - static_cast<long>(s_last_voltage_mv)) >=
         static_cast<long>(APP_BATTERY_DELTA_MV));
    const bool percent_changed =
        !s_has_reported ||
        (abs(static_cast<int>(percent_half) - static_cast<int>(s_last_percent_half)) >=
         static_cast<int>(APP_BATTERY_DELTA_HALF_PCT));
    const bool level_changed = !s_has_reported || (charge_level != s_last_charge_level);
    const bool interval_elapsed =
        !s_has_reported ||
        ((now_us - s_last_report_us) >=
         static_cast<int64_t>(APP_BATTERY_MIN_REPORT_INTERVAL_SEC) * 1000000LL);

    if (voltage_changed || percent_changed || level_changed || interval_elapsed) {
        s_has_reported = true;
        s_last_voltage_mv = voltage_mv;
        s_last_percent_half = percent_half;
        s_last_charge_level = charge_level;
        s_last_report_us = now_us;

        ESP_LOGW(TAG, "Baterie: %lu mV, %u.%u %%, level=%u",
                 static_cast<unsigned long>(voltage_mv),
                 static_cast<unsigned>(percent_half / 2U),
                 static_cast<unsigned>((percent_half % 2U) * 5U),
                 static_cast<unsigned>(charge_level));
        app_matter_update_battery(voltage_mv, percent_half, charge_level);
    }

    return ESP_OK;
}

esp_err_t app_battery_init(void)
{
    const esp_timer_create_args_t startup_args = {
        .callback = battery_timer_cb,
        .arg = nullptr,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "bat_startup",
        .skip_unhandled_events = true,
    };
    esp_err_t err = esp_timer_create(&startup_args, &s_startup_timer);
    if (err != ESP_OK) {
        return err;
    }

    const esp_timer_create_args_t periodic_args = {
        .callback = battery_timer_cb,
        .arg = nullptr,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "bat_periodic",
        .skip_unhandled_events = true,
    };
    err = esp_timer_create(&periodic_args, &s_periodic_timer);
    if (err != ESP_OK) {
        return err;
    }

    // Prvni mereni 2 s po startu, pak kazdych 15 minut
    err = esp_timer_start_once(s_startup_timer, 2ULL * 1000000ULL);
    if (err != ESP_OK) {
        return err;
    }

    err = esp_timer_start_periodic(
        s_periodic_timer, static_cast<uint64_t>(APP_BATTERY_MEASURE_PERIOD_SEC) * 1000000ULL);
    return err;
}
