//
// Copyright 2026 ck3mp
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

// switch_type.cpp

#include "switch_type.h"
#include "fault_test.h"

#include <app/clusters/mode-select-server/supported-modes-manager.h>
#include <esp_log.h>
#include <iterator>
#include <nvs.h>
#include <string.h>

using namespace chip;
using namespace chip::app::Clusters;
using namespace esp_matter;
using chip::Protocols::InteractionModel::Status;

static const char *TAG = "switch_type";

// ESP-Matter saves the CurrentMode attribute itself, but a factory reset
// erases that along with the pairing. The type of wall switch has nothing to
// do with the pairing, so a copy is kept where a factory reset leaves it alone.
#define NVS_NAMESPACE "outlet"
#define NVS_KEY       "switch_type"

// Read by the switch input task, written by the Matter task.
static volatile switch_type_t current_type = SWITCH_TYPE_MOMENTARY;

using ModeOption = ModeSelect::Structs::ModeOptionStruct::Type;

// The names Home Assistant shows.
static const ModeOption options[] = {
    { .label = "Momentary"_span, .mode = SWITCH_TYPE_MOMENTARY },
    { .label = "Latching"_span, .mode = SWITCH_TYPE_LATCHING },
    { .label = "TEST 1: crash"_span, .mode = FAULT_TEST_CRASH },
    { .label = "TEST 2: temperature check stops"_span, .mode = FAULT_TEST_CHECK_STOPS },
    { .label = "TEST 3: Matter hangs"_span, .mode = FAULT_TEST_MATTER_HANGS },
    { .label = "TEST 4: too hot"_span, .mode = FAULT_TEST_TOO_HOT },
    { .label = "TEST 5: no temperature"_span, .mode = FAULT_TEST_NO_READING },
};

// Gives the Mode Select cluster its options. The plug is the only endpoint
// with that cluster, so the endpoint does not matter.
class SwitchTypeOptions : public ModeSelect::SupportedModesManager {
public:
    ModeOptionsProvider getModeOptionsProvider(EndpointId endpoint_id) const override
    {
        return ModeOptionsProvider(std::begin(options), std::end(options));
    }

    Status getModeOptionByMode(EndpointId endpoint_id, uint8_t mode, const ModeOption **option) const override
    {
        for (const ModeOption &candidate : options) {
            if (candidate.mode == mode) {
                *option = &candidate;
                return Status::Success;
            }
        }
        return Status::InvalidCommand;
    }
};

static SwitchTypeOptions switch_type_options;

static bool is_valid(uint8_t type)
{
    return type == SWITCH_TYPE_MOMENTARY || type == SWITCH_TYPE_LATCHING;
}

static switch_type_t load_copy(void)
{
    uint8_t type = SWITCH_TYPE_MOMENTARY;
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &handle);
    if (err == ESP_OK) {
        err = nvs_get_u8(handle, NVS_KEY, &type);
        nvs_close(handle);
    }
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
        ESP_LOGE(TAG, "Failed to load the switch type: %s", esp_err_to_name(err));
    }
    return is_valid(type) ? (switch_type_t)type : SWITCH_TYPE_MOMENTARY;
}

static void save_copy(switch_type_t type)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_u8(handle, NVS_KEY, type);
        if (err == ESP_OK) {
            err = nvs_commit(handle);
        }
        nvs_close(handle);
    }
    if (err != ESP_OK) {
        // Only costs the setting at the next factory reset. See above.
        ESP_LOGE(TAG, "Failed to save the switch type: %s", esp_err_to_name(err));
    }
}

static const char *name_of(switch_type_t type)
{
    return type == SWITCH_TYPE_LATCHING ? "latching" : "momentary";
}

esp_err_t switch_type_create(endpoint_t *endpoint)
{
    current_type = load_copy();

    cluster::mode_select::config_t config;
    strlcpy(config.description, "Switch type", sizeof(config.description));
    config.current_mode = current_type;
    config.delegate = &switch_type_options;
    cluster_t *cluster = cluster::mode_select::create(endpoint, &config, CLUSTER_FLAG_SERVER);
    if (cluster == nullptr) {
        ESP_LOGE(TAG, "Failed to create the switch type setting");
        return ESP_FAIL;
    }

    // The attribute now has the value ESP-Matter saved, if there is one. That
    // is what controllers show, so it wins if the copy differs.
    esp_matter_attr_val_t val = esp_matter_invalid(NULL);
    attribute_t *attribute = attribute::get(cluster, ModeSelect::Attributes::CurrentMode::Id);
    esp_err_t err = attribute::get_val(attribute, &val);
    if (err == ESP_OK && val.val.u8 != current_type) {
        err = switch_type_set(val.val.u8);
    }

    ESP_LOGI(TAG, "Switch type is %s", name_of(current_type));
    return err;
}

esp_err_t switch_type_set(uint8_t type)
{
    if (fault_test_start(type)) {
        return ESP_ERR_INVALID_STATE; // So that the setting keeps its value
    }
    if (!is_valid(type)) {
        ESP_LOGW(TAG, "Unknown switch type %u", type);
        return ESP_ERR_INVALID_ARG;
    }
    if (type != current_type) {
        current_type = (switch_type_t)type;
        save_copy(current_type);
        ESP_LOGI(TAG, "Switch type changed to %s", name_of(current_type));
    }
    return ESP_OK;
}

switch_type_t switch_type_get(void)
{
    return current_type;
}
