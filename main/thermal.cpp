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

// thermal.cpp

#include "thermal.h"
#include "outlet.h"
#include "relay.h"
#include "status_led.h"

#include <esp_log.h>
#include <esp_task_wdt.h>
#include <driver/temperature_sensor.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <math.h>
#include <sdkconfig.h>

static const char *TAG = "thermal";

// SAFETY: The cutoff must work even if the Matter stack has hung. Nothing
// on the path from reading the sensor to relay_set(false) may take the
// Matter stack lock or call attribute::update(), which waits for that lock
// with no timeout. Controllers are told by outlet_poll(), which does not wait,
// after the relay has been dealt with.

// Trip threshold: sustained 75°C for 10 seconds.
// Selected to be well below safe operating limits while providing
// margin for transient peaks during high-load switching.
#define TEMP_TRIP_CELSIUS   75.0f
#define TEMP_SUSTAINED_MS   10000

// After a trip, the lockout holds until the temperature is below this.
// The gap to the trip threshold stops the relay cycling around it.
#define TEMP_CLEAR_CELSIUS  65.0f

// Polling interval for the monitor task. Must stay well under
// CONFIG_ESP_TASK_WDT_TIMEOUT_S, which resets the chip if polling stops.
#define TEMP_POLL_INTERVAL_MS 2000

#ifndef CONFIG_ESP_TASK_WDT_PANIC
#error "CONFIG_ESP_TASK_WDT_PANIC is off. Run `idf.py set-target esp32c6` to apply sdkconfig.defaults"
#endif
static_assert(2 * TEMP_POLL_INTERVAL_MS < CONFIG_ESP_TASK_WDT_TIMEOUT_S * 1000, "The task watchdog is too fast");

// Consecutive failed readings before the sensor counts as lost.
#define TEMP_MAX_READ_FAILURES 3

#define THERMAL_TASK_STACK_SIZE 4096

// Internal state. Written only by thermal_init() before the task starts,
// and by the task after that.
static temperature_sensor_handle_t temp_sensor = NULL;
static uint32_t over_temp_ms = 0;
static int read_failures = 0;

// Any of these blocks the relay from turning on. sensor_fault starts true:
// until a reading succeeds there is no overtemp protection. monitor_fault
// stays until the next boot: the task does not run, or nothing would notice
// if it stopped.
static volatile bool sensor_fault = true;
static volatile bool over_temp_fault = false;
static volatile bool monitor_fault = false;

// Only for showing. Nothing here decides anything with it.
static volatile float last_celsius = NAN;

static void check_temperature(float temp)
{
    read_failures = 0;
    if (sensor_fault) {
        // The first reading since boot, or since the sensor was lost. Whether
        // the relay was locked off for the heat before that is not known, so
        // act as if it was. The flag first, so that the lock has no gap.
        if (temp >= TEMP_CLEAR_CELSIUS) {
            ESP_LOGW(TAG, "Hot at the first reading, relay locked off");
            over_temp_fault = true;
        }
        sensor_fault = false;
        ESP_LOGI(TAG, "Temperature sensor OK, %.1f C", temp);
    }

    if (over_temp_fault) {
        if (temp < TEMP_CLEAR_CELSIUS) {
            ESP_LOGW(TAG, "Thermal fault cleared, temp: %.1f C", temp);
            over_temp_fault = false;
            over_temp_ms = 0;
        }
        return;
    }

    if (temp > TEMP_TRIP_CELSIUS) {
        over_temp_ms += TEMP_POLL_INTERVAL_MS;
        // More than, because the first hot reading only starts the clock.
        if (over_temp_ms > TEMP_SUSTAINED_MS) {
            ESP_LOGE(TAG, "Thermal fault, temp: %.1f C, forcing relay off", temp);
            // The flag first, so that turning on is already refused when
            // the relay goes off.
            over_temp_fault = true;
            relay_set(false);
        }
    } else if (temp < TEMP_CLEAR_CELSIUS) {
        over_temp_ms = 0;
    } else if (over_temp_ms > 0) {
        // Just under the threshold. Count down at half speed, so hovering
        // around 75°C still trips but an isolated peak is forgotten.
        over_temp_ms -= TEMP_POLL_INTERVAL_MS / 2;
    }
}

static void check_read_failure(esp_err_t err)
{
    if (sensor_fault) {
        return;
    }

    read_failures++;
    ESP_LOGW(TAG, "Temperature read failed (%d of %d): %s", read_failures,
             TEMP_MAX_READ_FAILURES, esp_err_to_name(err));
    if (read_failures >= TEMP_MAX_READ_FAILURES) {
        ESP_LOGE(TAG, "Temperature sensor lost, forcing relay off");
        sensor_fault = true;
        relay_set(false);
        last_celsius = NAN;
    }
}

static void thermal_check(void)
{
    float temp = 0;
    esp_err_t err = temperature_sensor_get_celsius(temp_sensor, &temp);
    if (err == ESP_OK) {
        ESP_LOGD(TAG, "Board temp: %.1f C", temp);
        check_temperature(temp);
        last_celsius = temp;
    } else {
        check_read_failure(err);
    }

    status_led_set_fault(relay_is_locked());
}

static void thermal_monitor_task(void *arg)
{
    // Reset the chip if this task ever stops polling, instead of leaving
    // the relay on with no cutoff.
    esp_err_t err = esp_task_wdt_add(NULL);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "No task watchdog, relay locked off: %s", esp_err_to_name(err));
        monitor_fault = true;
        relay_set(false);
    }

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(TEMP_POLL_INTERVAL_MS));
        thermal_check();
        // Relay first. See SAFETY above.
        outlet_poll();
        esp_task_wdt_reset();
    }
}

static esp_err_t start_monitor(void)
{
    // The driver picks the measuring range that fits this best, and moves
    // to another by itself if readings leave it.
    temperature_sensor_config_t temp_cfg = {
        .range_min = 20,
        .range_max = 100,
    };
    esp_err_t err = temperature_sensor_install(&temp_cfg, &temp_sensor);
    if (err != ESP_OK) {
        return err;
    }
    err = temperature_sensor_enable(temp_sensor);
    if (err != ESP_OK) {
        return err;
    }

    // Take the first reading here, so a healthy sensor has already cleared
    // sensor_fault when Matter restores the relay's power-on state.
    thermal_check();
    if (sensor_fault) {
        ESP_LOGW(TAG, "No temperature reading yet, relay locked off until there is one");
    }

    if (xTaskCreate(thermal_monitor_task, "thermal_monitor",
                    THERMAL_TASK_STACK_SIZE, NULL, 5, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t thermal_init(void)
{
    esp_err_t err = start_monitor();
    if (err != ESP_OK) {
        // Nothing is watching the temperature, so keep the relay off.
        monitor_fault = true;
        relay_set(false);
        status_led_set_fault(true);
        ESP_LOGE(TAG, "Thermal monitor failed to start, relay locked off: %s",
                 esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "Thermal monitor initialized (trip: %.1f C sustained %dms, clear: %.1f C)",
             TEMP_TRIP_CELSIUS, TEMP_SUSTAINED_MS, TEMP_CLEAR_CELSIUS);
    return ESP_OK;
}

bool thermal_is_faulted(void)
{
    return sensor_fault || over_temp_fault || monitor_fault;
}

float thermal_get_celsius(void)
{
    return last_celsius;
}
