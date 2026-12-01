// Matter datovy model: EP1 a EP2 Generic Switch, EP3 Power Source (Battery)

#include "app_matter.h"
#include "app_config.h"

#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"

#include <esp_matter.h>
#include <esp_matter_ota.h>

#include <app-common/zap-generated/cluster-enums.h>
#include <app/icd/server/ICDNotifier.h>
#include <app/server/CommissioningWindowManager.h>
#include <app/server/Server.h>

#if CHIP_DEVICE_CONFIG_ENABLE_THREAD
#include <esp_openthread_types.h>
#include <platform/ESP32/OpenthreadLauncher.h>
#endif

static const char *TAG = "app_matter";

using namespace esp_matter;
using namespace esp_matter::attribute;
using namespace esp_matter::cluster;
using namespace esp_matter::endpoint;
using namespace chip::app::Clusters;

namespace {

// Common Position Namespace (0x08) pro rozliseni obou tlacitek v HA
constexpr uint8_t kNamespacePosition = 0x08;
constexpr uint8_t kTagPositionLeft = 0x00;
constexpr uint8_t kTagPositionRight = 0x01;

const Descriptor::Structs::SemanticTagStruct::Type kEp1TagList[] = {
    {.namespaceID = kNamespacePosition, .tag = kTagPositionLeft},
};

const Descriptor::Structs::SemanticTagStruct::Type kEp2TagList[] = {
    {.namespaceID = kNamespacePosition, .tag = kTagPositionRight},
};

app_matter_endpoints_t s_endpoints = {0, 0, 0};

#if CHIP_DEVICE_CONFIG_ENABLE_THREAD
esp_openthread_platform_config_t make_openthread_platform_config()
{
    esp_openthread_platform_config_t config = {
        .radio_config = {
            .radio_mode = RADIO_MODE_NATIVE,
        },
        .host_config = {
            .host_connection_mode = HOST_CONNECTION_MODE_NONE,
        },
        .port_config = {
            .storage_partition_name = "nvs",
            .netif_queue_size = 10,
            .task_queue_size = 10,
        },
    };
    return config;
}
#endif

void app_event_cb(const ChipDeviceEvent *event, intptr_t arg)
{
    (void)arg;

    switch (event->Type) {
    case chip::DeviceLayer::DeviceEventType::kCommissioningComplete:
        ESP_LOGW(TAG, "Parovani dokonceno");
        break;

    case chip::DeviceLayer::DeviceEventType::kFailSafeTimerExpired:
        ESP_LOGW(TAG, "Parovani selhalo (fail-safe timeout)");
        break;

    case chip::DeviceLayer::DeviceEventType::kCommissioningWindowOpened:
        ESP_LOGW(TAG, "Parovaci okno otevreno");
        break;

    case chip::DeviceLayer::DeviceEventType::kCommissioningWindowClosed:
        ESP_LOGI(TAG, "Parovaci okno zavreno");
        break;

    case chip::DeviceLayer::DeviceEventType::kFabricRemoved:
        ESP_LOGW(TAG, "Fabric odebran");
        // Po smazani posledniho fabricu znovu otevreme parovani pres BLE
        if (chip::Server::GetInstance().GetFabricTable().FabricCount() == 0) {
            auto &commission_mgr = chip::Server::GetInstance().GetCommissioningWindowManager();
            constexpr auto k_timeout = chip::System::Clock::Seconds16(APP_COMMISSIONING_WINDOW_TIMEOUT_SEC);
            if (!commission_mgr.IsCommissioningWindowOpen()) {
                CHIP_ERROR err = commission_mgr.OpenBasicCommissioningWindow(
                    k_timeout, chip::CommissioningWindowAdvertisement::kAllSupported);
                if (err != CHIP_NO_ERROR) {
                    ESP_LOGE(TAG, "Chyba otevreni parovaciho okna: %" CHIP_ERROR_FORMAT, err.Format());
                }
            }
        }
        break;

    default:
        break;
    }
}

esp_err_t app_identification_cb(identification::callback_type_t type, uint16_t endpoint_id,
                                uint8_t effect_id, uint8_t effect_variant, void *priv_data)
{
    (void)effect_id;
    (void)effect_variant;
    (void)priv_data;

    // LED na XIAO je aktivni LOW
    if (type == identification::START) {
        gpio_set_level(APP_GPIO_USER_LED, 0);
    } else if (type == identification::STOP) {
        gpio_set_level(APP_GPIO_USER_LED, 1);
    }
    ESP_LOGI(TAG, "Identify: ep=%u, type=%u", endpoint_id, static_cast<unsigned>(type));
    return ESP_OK;
}

esp_err_t app_attribute_update_cb(attribute::callback_type_t type, uint16_t endpoint_id,
                                  uint32_t cluster_id, uint32_t attribute_id,
                                  esp_matter_attr_val_t *val, void *priv_data)
{
    (void)type;
    (void)endpoint_id;
    (void)cluster_id;
    (void)attribute_id;
    (void)val;
    (void)priv_data;
    return ESP_OK;
}

esp_err_t create_switch_endpoint(node_t *node, uint16_t *out_ep_id)
{
    generic_switch::config_t switch_config;
    switch_config.switch_cluster.number_of_positions = 2;
    switch_config.switch_cluster.current_position = 0;
    switch_config.switch_cluster.feature_flags = switch_cluster::feature::momentary_switch::get_id();

    endpoint_t *ep = generic_switch::create(node, &switch_config, ENDPOINT_FLAG_NONE, nullptr);
    if (!ep) {
        ESP_LOGE(TAG, "Chyba vytvoreni Generic Switch endpointu");
        return ESP_FAIL;
    }

    cluster_t *sw_cluster = cluster::get(ep, Switch::Id);
    if (!sw_cluster || switch_cluster::feature::momentary_switch_release::add(sw_cluster) != ESP_OK) {
        ESP_LOGE(TAG, "Chyba pridani momentary_switch_release");
        return ESP_FAIL;
    }

    cluster_t *desc_cluster = cluster::get(ep, Descriptor::Id);
    if (!desc_cluster || descriptor::feature::tag_list::add(desc_cluster) != ESP_OK) {
        ESP_LOGE(TAG, "Chyba pridani TagList");
        return ESP_FAIL;
    }

    *out_ep_id = endpoint::get_id(ep);
    ESP_LOGW(TAG, "Generic Switch ep %u vytvoren", *out_ep_id);
    return ESP_OK;
}

esp_err_t create_power_source_endpoint(node_t *node, uint16_t *out_ep_id)
{
    endpoint::power_source::config_t ps_config;
    ps_config.power_source.status = static_cast<uint8_t>(PowerSource::PowerSourceStatusEnum::kActive);
    ps_config.power_source.order = 0;
    snprintf(ps_config.power_source.description, sizeof(ps_config.power_source.description), "Battery");

    // Jen Battery bez Rechargeable (nemame signal nabijeni)
    ps_config.power_source.feature_flags = cluster::power_source::feature::battery::get_id();
    ps_config.power_source.features.battery.bat_charge_level =
        static_cast<uint8_t>(PowerSource::BatChargeLevelEnum::kOk);
    ps_config.power_source.features.battery.bat_replacement_needed = false;
    ps_config.power_source.features.battery.bat_replaceability =
        static_cast<uint8_t>(PowerSource::BatReplaceabilityEnum::kNotReplaceable);

    endpoint_t *ep = endpoint::power_source::create(node, &ps_config, ENDPOINT_FLAG_NONE, nullptr);
    if (!ep) {
        ESP_LOGE(TAG, "Chyba vytvoreni Power Source endpointu");
        return ESP_FAIL;
    }

    cluster_t *ps_cluster = cluster::get(ep, PowerSource::Id);
    if (!ps_cluster) {
        ESP_LOGE(TAG, "Power Source cluster nenalezen");
        return ESP_FAIL;
    }

    // Zacinaji jako null, dokud neprobehne prvni platne mereni (legacy API ma 4 parametry)
    if (!cluster::power_source::attribute::create_bat_voltage(
            ps_cluster, nullable<uint32_t>(), nullable<uint32_t>(0), nullable<uint32_t>(0xFFFF)) ||
        !cluster::power_source::attribute::create_bat_percent_remaining(
            ps_cluster, nullable<uint8_t>(), nullable<uint8_t>(0), nullable<uint8_t>(200))) {
        ESP_LOGE(TAG, "Chyba vytvoreni BatVoltage / BatPercentRemaining");
        return ESP_FAIL;
    }

    *out_ep_id = endpoint::get_id(ep);
    ESP_LOGW(TAG, "Power Source ep %u vytvoren", *out_ep_id);
    return ESP_OK;
}

void set_switch_position_locked(uint16_t endpoint_id, uint8_t position)
{
    esp_matter_attr_val_t val = esp_matter_uint8(position);
    esp_err_t err = attribute::update(endpoint_id, Switch::Id, Switch::Attributes::CurrentPosition::Id, &val);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Chyba zapisu CurrentPosition (ep=%u): %s", endpoint_id, esp_err_to_name(err));
    }
}

} // namespace

esp_err_t app_matter_init(app_matter_endpoints_t *out_endpoints)
{
    if (!out_endpoints) {
        return ESP_ERR_INVALID_ARG;
    }

    node::config_t node_config;
    node_t *node = node::create(&node_config, app_attribute_update_cb, app_identification_cb);
    if (!node) {
        ESP_LOGE(TAG, "Chyba vytvoreni Matter uzlu");
        return ESP_FAIL;
    }

    esp_err_t err = create_switch_endpoint(node, &s_endpoints.switch1_ep_id);
    if (err != ESP_OK) {
        return err;
    }

    err = create_switch_endpoint(node, &s_endpoints.switch2_ep_id);
    if (err != ESP_OK) {
        return err;
    }

    err = create_power_source_endpoint(node, &s_endpoints.power_source_ep_id);
    if (err != ESP_OK) {
        return err;
    }

    *out_endpoints = s_endpoints;
    return ESP_OK;
}

esp_err_t app_matter_start(void)
{
#if CHIP_DEVICE_CONFIG_ENABLE_THREAD
    esp_openthread_platform_config_t ot_config = make_openthread_platform_config();
    set_openthread_platform_config(&ot_config);
#endif

    esp_err_t err = esp_matter::start(app_event_cb);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Start Matter selhal: %s", esp_err_to_name(err));
        return err;
    }

    // Semanticke tagy se nastavuji az po esp_matter::start()
    endpoint_t *ep1 = endpoint::get(s_endpoints.switch1_ep_id);
    endpoint_t *ep2 = endpoint::get(s_endpoints.switch2_ep_id);
    if (ep1) {
        endpoint::set_semantic_tags(ep1, kEp1TagList, sizeof(kEp1TagList) / sizeof(kEp1TagList[0]));
    }
    if (ep2) {
        endpoint::set_semantic_tags(ep2, kEp2TagList, sizeof(kEp2TagList) / sizeof(kEp2TagList[0]));
    }

    return ESP_OK;
}

void app_matter_send_switch_initial_press(uint16_t endpoint_id)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([endpoint_id]() {
        set_switch_position_locked(endpoint_id, 1);
        switch_cluster::event::send_initial_press(endpoint_id, 1);
#if CHIP_CONFIG_ENABLE_ICD_SERVER
        // Prepneme ICD do aktivniho rezimu pro rychle doruceni udalosti
        chip::app::ICDNotifier::GetInstance().NotifyNetworkActivityNotification();
#endif
    });
}

void app_matter_send_switch_short_release(uint16_t endpoint_id)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([endpoint_id]() {
        set_switch_position_locked(endpoint_id, 0);
        switch_cluster::event::send_short_release(endpoint_id, 1);
    });
}

void app_matter_update_battery(uint32_t voltage_mv, uint8_t percent_half, uint8_t charge_level)
{
    const uint16_t ep_id = s_endpoints.power_source_ep_id;
    if (ep_id == 0) {
        return;
    }

    chip::DeviceLayer::SystemLayer().ScheduleLambda([ep_id, voltage_mv, percent_half, charge_level]() {
        esp_matter_attr_val_t val_voltage = esp_matter_nullable_uint32(voltage_mv);
        attribute::update(ep_id, PowerSource::Id, PowerSource::Attributes::BatVoltage::Id, &val_voltage);

        esp_matter_attr_val_t val_percent = esp_matter_nullable_uint8(percent_half);
        attribute::update(ep_id, PowerSource::Id, PowerSource::Attributes::BatPercentRemaining::Id, &val_percent);

        esp_matter_attr_val_t val_level = esp_matter_enum8(charge_level);
        attribute::update(ep_id, PowerSource::Id, PowerSource::Attributes::BatChargeLevel::Id, &val_level);
    });
}

void app_matter_schedule_factory_reset(void)
{
    chip::DeviceLayer::SystemLayer().ScheduleLambda([]() {
        ESP_LOGW(TAG, "Spoustim Matter factory reset");
        esp_matter::factory_reset();
    });
}
