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

// device.h
//
// A simulated Shelly 1 Gen4 to test the firmware with. It runs the real files
// from main/, from app_main() on, on a clock that only moves when a test says
// so. Everything around them (ESP-IDF, FreeRTOS, Matter) is a stand-in, so
// these tests say nothing about the real hardware or the real Matter stack.
//
// Each test runs in a process of its own and starts with a new device.

#pragma once

#include <esp_system.h>
#include <functional>

// --- Writing tests ---

#define TEST(name) TEST_AT_LINE(name, __LINE__)
#define TEST_AT_LINE(name, line) TEST_FUNCTION(name, line)
#define TEST_FUNCTION(name, line)                             \
    static void test_##line();                                \
    static const bool added_##line = add_test(name, test_##line); \
    static void test_##line()

#define CHECK(condition) check(condition, #condition, __FILE__, __LINE__)
#define CHECK_EQ(actual, expected) check_equal(actual, expected, #actual, __FILE__, __LINE__)

bool add_test(const char *name, void (*function)());
void check(bool ok, const char *what, const char *file, int line);
void check_equal(int actual, int expected, const char *what, const char *file, int line);

// --- What the device starts with. Change it before power_on() or boot() ---

struct Conditions {
    esp_reset_reason_t reset_reason = ESP_RST_POWERON;
    bool relay_pin_high = false;         // Left on by whatever happened before the reset
    bool power_on_state = false;         // What Power-on behavior comes down to
    bool saved_on_off = false;           // OnOff from before the restart, as ESP-Matter saved it
    bool new_update = false;             // The first start after an update
    bool switch_closed = false;
    int saved_switch_type = -1;          // The firmware's own copy, -1 for none
    int saved_mode = -1;                 // The one ESP-Matter saved, -1 for none
    int matter_start_ms = 1000;
    int restore_delay_ms = 0;            // Between Matter's start and outlet_restore()
    esp_err_t matter_start_error = ESP_OK; // Although Matter runs
    bool matter_server_fails = false;    // Inside Matter, which does not tell
    bool matter_never_starts = false;
    bool storage_fails = false;
    bool relay_pin_fails = false;
    bool shutdown_handler_fails = false;
    bool sensor_missing = false;
    bool sensor_cannot_be_enabled = false;
    bool no_memory_for_monitor = false; // The task that checks the temperature
    bool watchdog_fails = false;
};
extern Conditions conditions;

// --- Running it ---

void power_on();
void run_for(double ms);
void boot(); // Power on and wait until it is up and presses count

// The device restarts itself, as after an update. Runs what esp_restart()
// runs before the reset. The rest of the firmware keeps going.
void begin_restart();

// The test only passes if the firmware crashes, abort() included. `then` runs
// at the moment of the crash, after the panic handler.
void expect_crash(std::function<void()> then);

double now_ms();
bool keeps_update();
bool undoes_update();

// --- What a person does and sees ---

void set_switch(bool closed); // The contact on the SW terminal
void push_switch(double ms);  // Closed for this long, then open
void press_button();
void release_button();
void hold_button(double ms); // After press_button()

bool relay_on(); // The level of the pin
int relay_changes();
bool led_on();

// --- What a controller does and sees ---

enum Command { // The numbers Matter uses
    COMMAND_OFF,
    COMMAND_ON,
    COMMAND_TOGGLE,
    COMMAND_OFF_WITH_EFFECT = 0x40,
};

// Handled at once, before any work the firmware has queued on the Matter task.
bool send_command(Command command);
bool shown_on(); // The OnOff attribute

bool shows_temperature(); // False while it is unknown
int shown_temperature();  // In 0.01 degrees
int temperature_reports();

bool select_switch_type(int mode);
int shown_switch_type();
int saved_switch_type();
const char *switch_type_options();
bool default_power_on_behavior_is_off();
int factory_resets();

// Matter changes another attribute of the plug. True if the firmware allows it.
bool change_other_attribute(uint32_t cluster_id, uint32_t attribute_id, uint8_t value);

void set_thread_attached(bool attached);
void pair();
void remove_from_controller();
bool can_be_paired();

// --- What can go wrong ---

void set_temperature(float celsius);
void set_sensor_fails(bool fails);
void set_sensor_hangs(bool hangs); // Reading it never ends
void set_out_of_memory(bool out); // Attributes cannot be read
void set_matter_hangs(bool hangs);
void set_matter_queue_full(bool full);
int queued_matter_work();
