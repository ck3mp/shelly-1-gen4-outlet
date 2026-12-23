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

// fault_test.cpp

#include "fault_test.h"

#include <driver/temperature_sensor.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <platform/PlatformManager.h>

static const char *TAG = "fault_test";

// Lets the answer to the command reach the controller first.
constexpr uint32_t k_start_delay_ms = 3000;

// How long the temperature is wrong. Long enough to try to turn the relay on.
constexpr uint32_t k_wrong_temperature_ms = 60000;

constexpr float k_too_hot_celsius = 60;

static volatile bool check_stops = false;
static volatile bool too_hot = false;
static volatile bool no_reading = false;

// The linker puts this between thermal.cpp and the driver of the temperature
// sensor, see CMakeLists.txt.
extern "C" esp_err_t __real_temperature_sensor_get_celsius(temperature_sensor_handle_t sensor, float *celsius);
extern "C" esp_err_t __wrap_temperature_sensor_get_celsius(temperature_sensor_handle_t sensor, float *celsius)
{
    while (check_stops) {
        vTaskDelay(portMAX_DELAY);
    }
    if (no_reading) {
        return ESP_FAIL;
    }
    esp_err_t err = __real_temperature_sensor_get_celsius(sensor, celsius);
    if (too_hot) {
        *celsius += k_too_hot_celsius;
    }
    return err;
}

// Runs on the Matter task and keeps the stack lock.
static void hang_work(intptr_t arg)
{
    while (true) {
        vTaskDelay(portMAX_DELAY);
    }
}

static void fault_test_task(void *arg)
{
    uint8_t mode = (uint8_t)(uintptr_t)arg;

    vTaskDelay(pdMS_TO_TICKS(k_start_delay_ms));
    ESP_LOGW(TAG, "Test %u starts now", mode);

    switch (mode) {
    case FAULT_TEST_CRASH:
        abort();
        break;

    case FAULT_TEST_CHECK_STOPS:
        check_stops = true;
        break;

    case FAULT_TEST_MATTER_HANGS:
        if (chip::DeviceLayer::PlatformMgr().ScheduleWork(hang_work) != CHIP_NO_ERROR) {
            ESP_LOGE(TAG, "The test could not be started");
        }
        break;

    case FAULT_TEST_TOO_HOT:
        too_hot = true;
        vTaskDelay(pdMS_TO_TICKS(k_wrong_temperature_ms));
        too_hot = false;
        break;

    case FAULT_TEST_NO_READING:
        no_reading = true;
        vTaskDelay(pdMS_TO_TICKS(k_wrong_temperature_ms));
        no_reading = false;
        break;
    }
    vTaskDelete(NULL);
}

bool fault_test_start(uint8_t mode)
{
    if (mode < FAULT_TEST_CRASH || mode > FAULT_TEST_NO_READING) {
        return false;
    }
    if (xTaskCreate(fault_test_task, "fault_test", 4096, (void *)(uintptr_t)mode, 5, NULL) != pdPASS) {
        ESP_LOGE(TAG, "The test could not be started");
    }
    return true;
}
