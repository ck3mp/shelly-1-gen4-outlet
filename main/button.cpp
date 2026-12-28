//
// Copyright 2026 AUTOMATOUS.IO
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

// button.cpp

#include "button.h"
#include "board.h"
#include "outlet.h"

#include <button_gpio.h>
#include <esp_log.h>
#include <esp_matter.h>
#include <iot_button.h>
#include <platform/PlatformManager.h>

static const char *TAG = "button";

// Set here and not with CONFIG_BUTTON_LONG_PRESS_TIME_MS, which only accepts up
// to 5000: anything higher is silently replaced by the 1500 default.
#define FACTORY_RESET_HOLD_MS 10000

// Set once the button has been held long enough. The reset waits for the
// release, because the device restarts and the button must be up by then.
static bool reset_on_release = false;

// The callbacks run on the esp_timer task, so they must not block.
static void button_down_cb(void *arg, void *data)
{
    ESP_LOGI(TAG, "Button pressed");
    outlet_toggle();
}

static void button_held_cb(void *arg, void *data)
{
    if (!reset_on_release) {
        ESP_LOGW(TAG, "Release the button for a factory reset");
        reset_on_release = true;
        // The start of this press toggled the relay, which was not the point.
        outlet_turn_off();
    }
}

// Runs on the Matter task, so that all of it happens or none of it. If Matter
// hangs, the device restarts within a minute and the reset can be tried again.
static void factory_reset_work(intptr_t arg)
{
    ESP_LOGW(TAG, "Factory reset");
    esp_matter::factory_reset();
}

static void button_up_cb(void *arg, void *data)
{
    if (reset_on_release) {
        reset_on_release = false;
        if (!esp_matter::is_started() ||
            chip::DeviceLayer::PlatformMgr().ScheduleWork(factory_reset_work) != CHIP_NO_ERROR) {
            ESP_LOGE(TAG, "No factory reset, Matter is not ready for it");
        }
    }
}

esp_err_t button_init(void)
{
    const button_config_t btn_cfg = {
        .long_press_time = FACTORY_RESET_HOLD_MS,
    };
    const button_gpio_config_t btn_gpio_cfg = {
        .gpio_num = BUTTON_GPIO,
        .active_level = BUTTON_ACTIVE_LEVEL,
    };

    button_handle_t button = NULL;
    esp_err_t err = iot_button_new_gpio_device(&btn_cfg, &btn_gpio_cfg, &button);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create button device: %s", esp_err_to_name(err));
        return err;
    }

    // Register all of them even if one fails, so that as much as possible works.
    esp_err_t down = iot_button_register_cb(button, BUTTON_PRESS_DOWN, NULL, button_down_cb, NULL);
    esp_err_t held = iot_button_register_cb(button, BUTTON_LONG_PRESS_HOLD, NULL, button_held_cb, NULL);
    esp_err_t up = iot_button_register_cb(button, BUTTON_PRESS_UP, NULL, button_up_cb, NULL);
    if (down != ESP_OK || held != ESP_OK || up != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register a button callback");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Button initialized on GPIO%d", BUTTON_GPIO);
    return ESP_OK;
}
