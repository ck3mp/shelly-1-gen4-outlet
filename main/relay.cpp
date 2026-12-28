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

// relay.cpp

#include "relay.h"
#include "board.h"
#include "thermal.h"

#include <esp_attr.h>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <driver/gpio.h>
#include <freertos/FreeRTOS.h>
#include <sdkconfig.h>
#include <soc/gpio_reg.h>

// SAFETY: This module is the only code that switches the relay. See relay.h
// for the full safety invariant.

static const char *TAG = "relay";

// Makes the lock check and the GPIO write one step. Without it, a turn-on
// that passed the check could still drive the relay HIGH after a thermal
// fault, raised in between, had already driven it LOW.
static portMUX_TYPE relay_lock = portMUX_INITIALIZER_UNLOCKED;

// Written under relay_lock.
static volatile bool ready = false;     // relay_init() succeeded, not restarting
static volatile bool energized = false;
static bool switched = false;           // Since boot

// Limits how often presses can turn the relay on. Nobody presses this often,
// but a fault on the SW wiring can, and would wear out the relay and the flash
// within days. Up to k_turn_ons at once, and then one more every
// k_turn_on_every_us. Under relay_lock.
constexpr int k_turn_ons = 60;
constexpr int64_t k_turn_on_every_us = 30000000;
static int turn_ons_left = k_turn_ons;
static int64_t turn_ons_counted_us = 0;

// Whether a press may turn the relay on now. Call with relay_lock held.
static bool take_turn_on(int64_t now_us)
{
    int64_t earned = (now_us - turn_ons_counted_us) / k_turn_on_every_us;
    if (earned > 0) {
        turn_ons_counted_us += earned * k_turn_on_every_us;
        turn_ons_left = earned < k_turn_ons - turn_ons_left ? turn_ons_left + (int)earned : k_turn_ons;
    }
    if (turn_ons_left == 0) {
        return false;
    }
    turn_ons_left--;
    return true;
}

// The only place that can turn the relay on. Call with relay_lock held.
static esp_err_t switch_to(bool power)
{
    if (power && relay_is_locked()) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = gpio_set_level(RELAY_GPIO, power ? 1 : 0);
    if (err == ESP_OK) {
        energized = power;
        switched = true;
    }
    return err;
}

static esp_err_t log_result(bool power, esp_err_t err)
{
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Relay %s", power ? "ON" : "OFF");
    } else if (err == ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "Relay locked off, turn-on refused");
    } else if (err == ESP_ERR_NOT_ALLOWED) {
        ESP_LOGW(TAG, "Too many presses, turn-on refused. Is the SW wiring OK?");
    } else {
        ESP_LOGE(TAG, "Failed to switch the relay: %s", esp_err_to_name(err));
    }
    return err;
}

// Runs inside esp_restart(). A software reset does not reset the GPIO, so
// without this an energized relay would stay on until relay_init() runs on
// the next boot. Other tasks can still run for a moment after it, so it also
// stops them from turning the relay on again.
static void relay_shutdown(void)
{
    portENTER_CRITICAL(&relay_lock);
    ready = false;
    switch_to(false);
    portEXIT_CRITICAL(&relay_lock);
}

// SAFETY: Runs in every crash, before ESP-IDF prints the details and resets
// the chip. The linker puts it in front of the ESP-IDF panic handler, see
// CMakeLists.txt. Anything can be broken at this point, so it is in RAM and
// only writes one register.
static_assert(RELAY_GPIO < 32, "GPIO_OUT_W1TC_REG only covers GPIO0 to GPIO31");
// The part of ESP-IDF that runs before this has to be in RAM as well.
#ifndef CONFIG_ESP_PANIC_HANDLER_IRAM
#error "CONFIG_ESP_PANIC_HANDLER_IRAM is off. Run `idf.py set-target esp32c6` to apply sdkconfig.defaults"
#endif
extern "C" void __real_esp_panic_handler(void *info);
extern "C" void IRAM_ATTR __wrap_esp_panic_handler(void *info)
{
    REG_WRITE(GPIO_OUT_W1TC_REG, 1UL << RELAY_GPIO);
    __real_esp_panic_handler(info);
}

esp_err_t relay_init(void)
{
    // SAFETY: After some resets the pin can still be an output driven HIGH.
    // Clear the level first so the relay drops now, and so enabling the
    // output below can never pulse it.
    gpio_set_level(RELAY_GPIO, 0);

    gpio_config_t relay_cfg = {
        .pin_bit_mask = (1ULL << RELAY_GPIO),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t err = gpio_config(&relay_cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure relay GPIO: %s", esp_err_to_name(err));
        return err;
    }

    // SAFETY: Drive the relay LOW as the first action after output
    // configuration. This enforces the safe-low boot invariant
    // documented in relay.h.
    err = gpio_set_level(RELAY_GPIO, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to drive relay low: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_register_shutdown_handler(relay_shutdown);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register shutdown handler: %s", esp_err_to_name(err));
        return err;
    }

    ready = true;
    ESP_LOGI(TAG, "Relay initialized on GPIO%d (de-energized)", RELAY_GPIO);
    return ESP_OK;
}

esp_err_t relay_set(bool power)
{
    portENTER_CRITICAL(&relay_lock);
    esp_err_t err = switch_to(power);
    portEXIT_CRITICAL(&relay_lock);

    return log_result(power, err);
}

esp_err_t relay_toggle(void)
{
    int64_t now_us = esp_timer_get_time();

    portENTER_CRITICAL(&relay_lock);
    bool power = !energized;
    esp_err_t err = !power || take_turn_on(now_us) ? switch_to(power) : ESP_ERR_NOT_ALLOWED;
    portEXIT_CRITICAL(&relay_lock);

    return log_result(power, err);
}

esp_err_t relay_set_initial(bool power)
{
    portENTER_CRITICAL(&relay_lock);
    bool skip = switched;
    esp_err_t err = skip ? ESP_OK : switch_to(power);
    portEXIT_CRITICAL(&relay_lock);

    return skip ? ESP_OK : log_result(power, err);
}

bool relay_is_on(void)
{
    return energized;
}

bool relay_is_locked(void)
{
    return !ready || thermal_is_faulted();
}
