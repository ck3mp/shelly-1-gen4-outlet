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
#include "thermal.h"

#include <atomic>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>
#include <stdlib.h>
#include <platform/PlatformManager.h>

using namespace chip::app::Clusters;
using namespace esp_matter;
using namespace esp_matter::endpoint;

static const char *TAG = "outlet";

// Presses this soon after boot do not count. The SW input may still be
// settling, and a switch or button that is held at power-on is not a press.
constexpr int64_t k_ignore_presses_us = 2000000;

// How long Matter can take to do the work it is given. Far longer than
// anything it does normally, such as pairing or writing an update.
constexpr uint32_t k_matter_timeout_ms = 60000;

// Matter gets work every 2 seconds, so without a problem it is never this late.
constexpr uint32_t k_matter_late_ms = 10000;

// Smaller changes of the temperature are not reported. The sensor measures in
// steps of 1°C and keeps moving between two of them, and each report is traffic
// on the Thread network. In 0.01°C, the unit of the attribute.
constexpr int k_temperature_step = 200;

static uint16_t outlet_endpoint_id = 0;

// Set by outlet_restore(). Until then the attribute does not switch the relay
// or follow it. Written with the Matter stack lock held.
static std::atomic<bool> restored{false};

// The work that keeps the attribute up to date also shows that Matter is alive.
static std::atomic<bool> report_queued{false};
static std::atomic<TickType_t> last_report{0};

// Make the OnOff attribute follow the relay. Call with the Matter stack lock
// held.
static void report_state(void)
{
    attribute_t *attribute = attribute::get(outlet_endpoint_id, OnOff::Id, OnOff::Attributes::OnOff::Id);
    esp_matter_attr_val_t val = esp_matter_invalid(NULL);
    bool on = relay_is_on();
    if (attribute::get_val(attribute, &val) == ESP_OK && val.val.b != on) {
        val.val.b = on;
        // Unlike update(), this does not call outlet_attribute_update().
        attribute::report(outlet_endpoint_id, OnOff::Id, OnOff::Attributes::OnOff::Id, &val);
    }
}

// Make the temperature attribute follow the readings. Call with the Matter
// stack lock held.
static void report_temperature(void)
{
    using namespace TemperatureMeasurement::Attributes;

    attribute_t *attribute = attribute::get(outlet_endpoint_id, TemperatureMeasurement::Id, MeasuredValue::Id);
    esp_matter_attr_val_t val = esp_matter_invalid(NULL);
    if (attribute::get_val(attribute, &val) != ESP_OK) {
        return;
    }

    // Null means that the temperature is not known.
    nullable<int16_t> shown(val.val.i16);
    nullable<int16_t> measured;
    float celsius = thermal_get_celsius();
    if (!isnan(celsius)) {
        measured = nullable<int16_t>((int16_t)lroundf(celsius * 100));
    }

    bool changed = shown.is_null() != measured.is_null();
    if (!shown.is_null() && !measured.is_null()) {
        changed = abs(measured.value() - shown.value()) >= k_temperature_step;
    }
    if (changed) {
        val = esp_matter_nullable_int16(measured);
        attribute::report(outlet_endpoint_id, TemperatureMeasurement::Id, MeasuredValue::Id, &val);
    }
}

// Runs on the Matter task, which holds the stack lock.
static void report_work(intptr_t arg)
{
    // Before reading the state, so that a change after that queues new work.
    report_queued = false;
    last_report = xTaskGetTickCount();
    if (restored) {
        report_state();
        report_temperature();
    }
}

static void queue_report(void)
{
    // Work can only be queued once Matter has started. One at a time is
    // enough, and does not fill up the queue if Matter hangs. If it is full,
    // outlet_poll() tries again.
    if (!esp_matter::is_started() || report_queued.exchange(true)) {
        return;
    }
    if (chip::DeviceLayer::PlatformMgr().ScheduleWork(report_work) != CHIP_NO_ERROR) {
        report_queued = false;
    }
}

// Runs before Matter handles an OnOff command. Matter ignores a command to
// switch to the state the attribute already has, so that has to be right even
// if a press switched the relay just now.
static esp_err_t before_command(const chip::app::ConcreteCommandPath &path, chip::TLV::TLVReader &data, void *arg)
{
    if (restored) {
        report_state();
    }
    // SAFETY: Off always works, also if there was no memory to read or change
    // the attribute. After report_state(), so that Matter still sees a change.
    if (path.mCommandId == OnOff::Commands::Off::Id || path.mCommandId == OnOff::Commands::OffWithEffect::Id) {
        relay_set(false);
    }
    return ESP_OK;
}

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

    command_t *command = command::get_first(cluster::get(endpoint, OnOff::Id));
    for (; command != nullptr; command = command::get_next(command)) {
        command::set_user_callback(command, before_command);
    }

    // Not fatal: the plug works without these two.
    if (switch_type_create(endpoint) != ESP_OK) {
        ESP_LOGE(TAG, "No switch type setting, the wall switch counts as momentary");
    }
    // On the plug and not on an endpoint of its own, which Apple Home would
    // show as a second accessory. The value is unknown until the first report.
    cluster::temperature_measurement::config_t temperature_config;
    if (cluster::temperature_measurement::create(endpoint, &temperature_config, CLUSTER_FLAG_SERVER) == nullptr) {
        ESP_LOGE(TAG, "Controllers cannot see the temperature");
    }
    return ESP_OK;
}

bool outlet_started_normally(void)
{
    esp_reset_reason_t reason = esp_reset_reason();
    return reason == ESP_RST_POWERON || reason == ESP_RST_SW;
}

void outlet_restore(void)
{
    lock::ScopedChipStackLock lock(portMAX_DELAY);

    attribute_t *attribute = attribute::get(outlet_endpoint_id, OnOff::Id, OnOff::Attributes::OnOff::Id);
    esp_matter_attr_val_t val = esp_matter_invalid(NULL);
    esp_err_t err = attribute::get_val(attribute, &val);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No power-on state, the relay stays off: %s", esp_err_to_name(err));
    }

    // After a crash or a problem with the power it stays off, because the relay
    // may have had a part in that.
    bool normal = outlet_started_normally();
    if (!normal) {
        ESP_LOGW(TAG, "Restarted unexpectedly (reset reason %d), the relay stays off", esp_reset_reason());
    }

    relay_set_initial(err == ESP_OK && val.val.b && normal);
    restored = true;
    report_state();
}

esp_err_t outlet_attribute_update(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id,
                                  const esp_matter_attr_val_t *val)
{
    if (endpoint_id != outlet_endpoint_id) {
        return ESP_OK;
    }
    if (cluster_id == OnOff::Id && attribute_id == OnOff::Attributes::OnOff::Id) {
        // While it starts, Matter sets the attribute to the power-on state.
        // Acting on that is up to outlet_restore().
        return restored ? relay_set(val->val.b) : ESP_OK;
    }
    if (cluster_id == ModeSelect::Id && attribute_id == ModeSelect::Attributes::CurrentMode::Id) {
        return switch_type_set(val->val.u8);
    }
    return ESP_OK;
}

void outlet_toggle(void)
{
    if (esp_timer_get_time() < k_ignore_presses_us) {
        ESP_LOGW(TAG, "Press ignored, the device has only just started");
        return;
    }
    relay_toggle();
    queue_report();
}

void outlet_turn_off(void)
{
    relay_set(false);
    queue_report();
}

// How long ago Matter did the work it was given. Counts from boot until Matter
// has started. Read in this order: a report in between must not make the
// difference negative, which would look like a very long time.
static TickType_t since_last_report(void)
{
    TickType_t since = last_report;
    TickType_t now = xTaskGetTickCount();
    return now - since;
}

bool outlet_matter_works(void)
{
    return restored && since_last_report() < pdMS_TO_TICKS(k_matter_late_ms);
}

void outlet_poll(void)
{
    queue_report();

    // This also covers a start that never finishes.
    if (since_last_report() > pdMS_TO_TICKS(k_matter_timeout_ms)) {
        ESP_LOGE(TAG, "Matter does not respond, restarting");
        abort();
    }
}
