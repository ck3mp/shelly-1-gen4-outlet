//
// Copyright 2026 AUTOMATOUS.IO
// Portions derived from Espressif esp-matter examples,
// originally released into the public domain / CC0.
// Modified 2026 by ck3mp.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//

// app_main.cpp

#include "button.h"
#include "outlet.h"
#include "relay.h"
#include "status_led.h"
#include "switch_input.h"
#include "thermal.h"

#include <app/server/CommissioningWindowManager.h>
#include <app/server/Server.h>
#include <esp_log.h>
#include <esp_matter.h>
#include <esp_openthread_types.h>
#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>
#include <platform/ESP32/OpenthreadLauncher.h>

using namespace esp_matter;
using chip::DeviceLayer::DeviceEventType::kCommissioningWindowClosed;
using chip::DeviceLayer::DeviceEventType::kCommissioningWindowOpened;
using chip::DeviceLayer::DeviceEventType::kFabricRemoved;
using chip::DeviceLayer::DeviceEventType::kThreadStateChange;

static const char *TAG = "app_main";

// How long the device can be paired after the last controller has removed it.
constexpr auto k_pairing_window = chip::System::Clock::Seconds16(300);

// How long to blink for an Identify TriggerEffect command. The longest
// effect Matter defines, Breathe, is 15 one-second cycles.
constexpr uint32_t k_identify_effect_ms = 15000;

// How long a new OTA image has to run before it is kept. Long enough to get
// past joining Thread and the first temperature checks.
constexpr uint32_t k_ota_confirm_delay_ms = 30000;

static bool is_paired()
{
    return chip::Server::GetInstance().GetFabricTable().FabricCount() > 0;
}

static void app_event_cb(const ChipDeviceEvent *event, intptr_t arg)
{
    chip::CommissioningWindowManager &window = chip::Server::GetInstance().GetCommissioningWindowManager();

    switch (event->Type) {
    case kThreadStateChange:
        if (chip::DeviceLayer::ConnectivityMgr().IsThreadAttached()) {
            ESP_LOGI(TAG, "Thread is attached");
            status_led_set_state(LED_STATE_THREAD_CONNECTED);
        } else {
            ESP_LOGI(TAG, "Thread is NOT attached");
            // Leave the pairing pattern alone during the first setup.
            if (is_paired()) {
                status_led_set_state(LED_STATE_THREAD_CONNECTING);
            }
        }
        break;

    case kCommissioningWindowOpened:
        // A paired device also opens one when it is shared with another
        // ecosystem. The LED then keeps showing the Thread connection.
        if (!is_paired()) {
            status_led_set_state(LED_STATE_BLE_ADVERTISING);
        }
        break;

    case kCommissioningWindowClosed:
        // This event also fires when a controller connects to start
        // commissioning. The window still counts as open then, so the LED
        // only goes off once the device can no longer be paired.
        if (!is_paired() && !window.IsCommissioningWindowOpen()) {
            status_led_set_state(LED_STATE_OFF);
        }
        break;

    case kFabricRemoved:
        // Removed from the last controller: allow pairing again. Include BLE,
        // so controllers that are not on the device's old Thread network can
        // find it.
        if (!is_paired() && !window.IsCommissioningWindowOpen()) {
            CHIP_ERROR err = window.OpenBasicCommissioningWindow(
                k_pairing_window, chip::CommissioningWindowAdvertisement::kAllSupported);
            if (err != CHIP_NO_ERROR) {
                ESP_LOGE(TAG, "Failed to open commissioning window, err:%" CHIP_ERROR_FORMAT, err.Format());
            }
        }
        break;

    default:
        break;
    }
}

// A controller asks the device to show which one it is.
static esp_err_t app_identification_cb(identification::callback_type_t type, uint16_t endpoint_id, uint8_t effect_id,
                                       uint8_t effect_variant, void *priv_data)
{
    using chip::app::Clusters::Identify::EffectIdentifierEnum;

    switch (type) {
    case identification::callback_type_t::START:
        status_led_start_identify();
        break;

    case identification::callback_type_t::STOP:
        status_led_stop_identify();
        break;

    case identification::callback_type_t::EFFECT: {
        // Every effect is shown as the identify blink. There is no STOP after
        // an effect, so it is timed here.
        auto effect = static_cast<EffectIdentifierEnum>(effect_id);
        if (effect == EffectIdentifierEnum::kFinishEffect || effect == EffectIdentifierEnum::kStopEffect) {
            status_led_stop_identify();
        } else {
            status_led_start_effect(k_identify_effect_ms);
        }
        break;
    }
    }
    return ESP_OK;
}

static esp_err_t app_attribute_update_cb(attribute::callback_type_t type, uint16_t endpoint_id, uint32_t cluster_id,
                                         uint32_t attribute_id, esp_matter_attr_val_t *val, void *priv_data)
{
    if (type == attribute::PRE_UPDATE) {
        return outlet_attribute_update(endpoint_id, cluster_id, attribute_id, val);
    }
    return ESP_OK;
}

// Initialize the ESP NVS layer. Without it the Matter node cannot be created
// and the device would reboot forever, so storage that cannot be used as it
// is gets erased. That loses the pairing, but the device can be paired again.
static esp_err_t init_nvs()
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGE(TAG, "NVS unusable (%s), erasing it. The device must be paired again", esp_err_to_name(err));
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    return err;
}

static void init_openthread()
{
    esp_openthread_platform_config_t config = {
        .radio_config = { .radio_mode = RADIO_MODE_NATIVE },
        .host_config = { .host_connection_mode = HOST_CONNECTION_MODE_NONE },
        .port_config = { .storage_partition_name = "nvs", .netif_queue_size = 10, .task_queue_size = 10 },
    };
    set_openthread_platform_config(&config);
}

// ONLY FOR TESTS: this version crashes 15 seconds after the first start that
// follows an update, so the bootloader should go back to the previous version.
// At any other start it does nothing, so it cannot keep crashing.
static void crash_if_new()
{
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
        state == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGW(TAG, "This version is broken on purpose and crashes in 15 seconds");
        vTaskDelay(pdMS_TO_TICKS(15000));
        abort();
    }
}

// Keep a newly installed OTA image. Until this runs, any reset makes the
// bootloader go back to the previous image.
static void confirm_ota_image()
{
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK ||
        state != ESP_OTA_IMG_PENDING_VERIFY) {
        return; // Not the first boot after an OTA
    }

    esp_err_t err = esp_ota_mark_app_valid_cancel_rollback();
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "New firmware confirmed");
    } else {
        ESP_LOGE(TAG, "Failed to confirm new firmware: %s", esp_err_to_name(err));
    }
}

// The device stays useful without any one of its subsystems, so a failure is
// reported and boot continues. relay_init() and thermal_init() lock the relay
// off if they fail.
static void log_if_failed(const char *what, esp_err_t err)
{
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "%s failed: %s", what, esp_err_to_name(err));
    }
}

// Without Matter the device is of little use. Restart to try again, after a
// pause that leaves time to read the log. That also turns the relay off, if a
// press has turned it on by then.
static void restart_if_failed(const char *what, bool ok)
{
    if (!ok) {
        ESP_LOGE(TAG, "%s failed, restarting", what);
        vTaskDelay(pdMS_TO_TICKS(5000));
        abort();
    }
}

extern "C" void app_main()
{
    // SAFETY: Before anything else, so that nothing can delay or prevent it.
    // After some resets the relay can still be on until this runs.
    log_if_failed("relay_init", relay_init());

    // The LED first, because thermal_init() can already have a fault to show.
    log_if_failed("status_led_init", status_led_init());
    log_if_failed("thermal_init", thermal_init());

    log_if_failed("init_nvs", init_nvs());
    log_if_failed("switch_input_init", switch_input_init());
    log_if_failed("button_init", button_init());

    node::config_t node_config;
    node_t *node = node::create(&node_config, app_attribute_update_cb, app_identification_cb);
    restart_if_failed("node::create", node != nullptr);
    restart_if_failed("outlet_create", outlet_create(node) == ESP_OK);

    init_openthread();
    restart_if_failed("esp_matter::start", esp_matter::start(app_event_cb) == ESP_OK);
    outlet_restore();
    crash_if_new();

    vTaskDelay(pdMS_TO_TICKS(k_ota_confirm_delay_ms));
    confirm_ota_image();
}
