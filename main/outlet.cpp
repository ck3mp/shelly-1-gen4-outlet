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

// outlet.cpp

#include "outlet.h"
#include "relay.h"
#include "switch_type.h"

#include <esp_log.h>
#include <platform/PlatformManager.h>

using namespace chip::app::Clusters;
using namespace esp_matter;
using namespace esp_matter::endpoint;

static const char *TAG = "outlet";

static uint16_t outlet_endpoint_id = 0;

esp_err_t outlet_create(node_t *node)
{
    on_off_plug_in_unit::config_t config;
    config.on_off.on_off = false;
    // Off after a power cut, until a controller changes this setting.
    config.on_off_lighting.start_up_on_off = nullable<uint8_t>(chip::to_underlying(OnOff::StartUpOnOffEnum::kOff));

    endpoint_t *endpoint = on_off_plug_in_unit::create(node, &config, ENDPOINT_FLAG_NONE, nullptr);
    if (endpoint == nullptr) {
        ESP_LOGE(TAG, "Failed to create the plug endpoint");
        return ESP_FAIL;
    }
    outlet_endpoint_id = endpoint::get_id(endpoint);
    ESP_LOGI(TAG, "Plug created with endpoint_id %d", outlet_endpoint_id);

    // Not fatal: the plug works without the setting.
    if (switch_type_create(endpoint) != ESP_OK) {
        ESP_LOGE(TAG, "No switch type setting, the wall switch counts as momentary");
    }
    return ESP_OK;
}

static esp_err_t get_on_off(esp_matter_attr_val_t *val)
{
    attribute_t *attribute = attribute::get(outlet_endpoint_id, OnOff::Id, OnOff::Attributes::OnOff::Id);
    return attribute::get_val(attribute, val);
}

// Drives the relay through outlet_attribute_update(). Fails, and leaves the
// attribute as it was, if the relay refuses.
static esp_err_t update_on_off(esp_matter_attr_val_t *val)
{
    return attribute::update(outlet_endpoint_id, OnOff::Id, OnOff::Attributes::OnOff::Id, val);
}

esp_err_t outlet_restore(void)
{
    // Hold the lock throughout, so a toggle or a command cannot land between
    // reading the attribute and setting the relay.
    lock::ScopedChipStackLock lock(portMAX_DELAY);

    esp_matter_attr_val_t val = esp_matter_invalid(NULL);
    esp_err_t err = get_on_off(&val);
    if (err != ESP_OK) {
        return err;
    }

    err = relay_set(val.val.b);
    if (err != ESP_OK) {
        // Refused by the thermal lockout. Report the relay as off, since it is.
        val.val.b = false;
        update_on_off(&val);
    }
    return err;
}

esp_err_t outlet_attribute_update(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id,
                                  const esp_matter_attr_val_t *val)
{
    if (endpoint_id != outlet_endpoint_id) {
        return ESP_OK;
    }
    if (cluster_id == OnOff::Id && attribute_id == OnOff::Attributes::OnOff::Id) {
        return relay_set(val->val.b);
    }
    if (cluster_id == ModeSelect::Id && attribute_id == ModeSelect::Attributes::CurrentMode::Id) {
        return switch_type_set(val->val.u8);
    }
    return ESP_OK;
}

// The two functions below run on the Matter task, which holds the stack lock,
// so no command can change the state between the read and the update.
static void toggle_work(intptr_t arg)
{
    esp_matter_attr_val_t val = esp_matter_invalid(NULL);
    esp_err_t err = get_on_off(&val);
    if (err == ESP_OK) {
        val.val.b = !val.val.b;
        err = update_on_off(&val);
    }

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Toggled %s", val.val.b ? "ON" : "OFF");
    } else {
        ESP_LOGW(TAG, "Not toggled: %s", esp_err_to_name(err));
    }
}

static void report_off_work(intptr_t arg)
{
    esp_matter_attr_val_t val = esp_matter_bool(false);
    update_on_off(&val);
}

static esp_err_t run_on_matter_task(void (*work)(intptr_t))
{
    // Work can only be queued, and attributes updated, once Matter has started.
    if (!esp_matter::is_started()) {
        return ESP_ERR_INVALID_STATE;
    }
    if (chip::DeviceLayer::PlatformMgr().ScheduleWork(work) != CHIP_NO_ERROR) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t outlet_toggle(void)
{
    esp_err_t err = run_on_matter_task(toggle_work);
    if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "Toggle ignored, Matter has not started yet");
    } else if (err != ESP_OK) {
        ESP_LOGE(TAG, "Toggle dropped, Matter event queue is full");
    }
    return err;
}

esp_err_t outlet_report_off(void)
{
    return run_on_matter_task(report_off_work);
}
