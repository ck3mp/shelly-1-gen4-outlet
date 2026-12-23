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

// The parts of ESP-IDF and ESP-Matter that the firmware uses, just enough to
// test_safety.cpp: everything that has to turn the relay off, or keep it off

#include "device.h"

static void check_locked_off()
{
    CHECK(!relay_on());
    press_button();
    CHECK(!relay_on());
    push_switch(100);
    CHECK(!relay_on());
    CHECK(!send_command(COMMAND_ON));
    CHECK(!relay_on() && !shown_on());
}

static void boot_and_turn_on()
{
    boot();
    press_button();
    run_for(100);
    CHECK(relay_on() && shown_on());
}

// --- Start and restart ---

TEST("start: the relay is off before anything else happens")
{
    conditions.relay_pin_high = true;
    conditions.matter_never_starts = true;
    power_on();
    CHECK(!relay_on());
}

TEST("start: locked off if the relay output cannot be set up")
{
    conditions.relay_pin_fails = true;
    conditions.power_on_state = true;
    boot();
    check_locked_off();
}

TEST("start: locked off if the relay cannot be turned off before a restart")
{
    conditions.shutdown_handler_fails = true;
    conditions.power_on_state = true;
    boot();
    check_locked_off();
}

TEST("restart: the relay goes off first, and nothing turns it on again")
{
    boot_and_turn_on();
    begin_restart();
    CHECK(!relay_on());
    press_button();
    CHECK(!relay_on());
    CHECK(!send_command(COMMAND_ON));
    CHECK(!relay_on());
}

// --- Crashes ---

TEST("crash: the relay goes off at once")
{
    boot_and_turn_on();
    expect_crash([] { CHECK(!relay_on()); });
    abort();
}

static void check_stays_off_after(esp_reset_reason_t reason)
{
    conditions.reset_reason = reason;
    conditions.power_on_state = true;
    boot();
    CHECK_EQ(relay_changes(), 0);
    CHECK(!shown_on());
    press_button(); // It is only off, not locked
    run_for(100);
    CHECK(relay_on() && shown_on());
}

TEST("after a panic the relay stays off") { check_stays_off_after(ESP_RST_PANIC); }
TEST("after a task watchdog reset the relay stays off") { check_stays_off_after(ESP_RST_TASK_WDT); }
TEST("after an interrupt watchdog reset the relay stays off") { check_stays_off_after(ESP_RST_INT_WDT); }
TEST("after another watchdog reset the relay stays off") { check_stays_off_after(ESP_RST_WDT); }
TEST("after a brownout the relay stays off") { check_stays_off_after(ESP_RST_BROWNOUT); }
TEST("after a CPU lockup the relay stays off") { check_stays_off_after(ESP_RST_CPU_LOCKUP); }
TEST("after an unknown reset the relay stays off") { check_stays_off_after(ESP_RST_UNKNOWN); }

// --- Matter hangs ---

TEST("hang: restarts after a minute, with the relay off")
{
    boot_and_turn_on();
    set_matter_hangs(true);
    double start = now_ms();
    expect_crash([=] {
        CHECK(!relay_on());
        CHECK(now_ms() - start > 58000 && now_ms() - start < 64000);
    });
    run_for(70000);
}

TEST("hang: a shorter one does not restart the device")
{
    boot_and_turn_on();
    for (int i = 0; i < 5; i++) {
        set_matter_hangs(true);
        run_for(55000);
        set_matter_hangs(false);
        run_for(5000);
    }
    CHECK(relay_on());
}

TEST("hang: also restarts if Matter never starts")
{
    conditions.matter_never_starts = true;
    power_on();
    run_for(3000);
    press_button();
    CHECK(relay_on());
    expect_crash([] {
        CHECK(!relay_on());
        CHECK(now_ms() > 58000 && now_ms() < 64000);
    });
    run_for(70000);
}

TEST("hang: also restarts if Matter's queue stays full")
{
    boot();
    set_matter_queue_full(true);
    expect_crash([] {});
    run_for(70000);
}

TEST("hang: nothing restarts in 3 hours without one")
{
    boot_and_turn_on();
    run_for(3 * 3600 * 1000.0);
    CHECK(relay_on() && shown_on());
    CHECK_EQ(relay_changes(), 1);
}

// --- Temperature ---

TEST("overheating: off after 10 seconds above 75 degrees, and controllers see it")
{
    boot_and_turn_on();
    set_temperature(76);
    run_for(9900);
    CHECK(relay_on());
    run_for(2200);
    CHECK(!shown_on());
    check_locked_off();
}

TEST("overheating: unlocks below 65 degrees, and then stays off until turned on")
{
    boot_and_turn_on();
    set_temperature(80);
    run_for(15000);
    set_temperature(66);
    run_for(60000);
    check_locked_off();
    set_temperature(64);
    run_for(3000);
    CHECK(!relay_on() && !shown_on());
    CHECK(send_command(COMMAND_ON));
    CHECK(relay_on());
}

TEST("overheating: a short peak does nothing, hovering around 75 degrees does")
{
    boot_and_turn_on();
    set_temperature(85);
    run_for(8000);
    set_temperature(60);
    run_for(20000);
    CHECK(relay_on());
    for (int i = 0; i < 20; i++) {
        set_temperature(i % 2 ? 74 : 76);
        run_for(2000);
    }
    CHECK(!relay_on());
}

TEST("overheating: also turns off while Matter hangs, and shows later")
{
    boot_and_turn_on();
    set_matter_hangs(true);
    set_temperature(80);
    run_for(13000);
    CHECK(!relay_on() && shown_on());
    set_matter_hangs(false);
    run_for(0);
    CHECK(!shown_on());
}

TEST("sensor: locked off after three failed readings, unlocks when it works")
{
    boot_and_turn_on();
    set_sensor_fails(true);
    run_for(3500);
    CHECK(relay_on());
    run_for(3000);
    check_locked_off();
    set_sensor_fails(false);
    run_for(2500);
    CHECK(!relay_on());
    press_button();
    CHECK(relay_on());
}

TEST("sensor: locked off from the start until the first reading")
{
    set_sensor_fails(true);
    conditions.power_on_state = true;
    boot();
    check_locked_off();
    set_sensor_fails(false);
    run_for(2500);
    CHECK(!relay_on());
    press_button();
    CHECK(relay_on());
}

TEST("sensor: locked off for good if there is none")
{
    conditions.sensor_missing = true;
    conditions.power_on_state = true;
    boot();
    check_locked_off();
}

// --- LED ---

// Whether the LED blinks very fast: 0.1 s on, 0.1 s off.
static bool led_shows_fault()
{
    int changes = 0;
    bool last = led_on();
    for (int i = 0; i < 200; i++) {
        run_for(10);
        changes += led_on() != last;
        last = led_on();
    }
    return changes >= 18;
}

TEST("LED: shows that the relay is locked off, and stops when it is not")
{
    boot();
    CHECK(!led_shows_fault());
    set_sensor_fails(true);
    run_for(6500);
    CHECK(led_shows_fault());
    set_sensor_fails(false);
    run_for(2500);
    CHECK(!led_shows_fault());
}

TEST("LED: shows a relay output that could not be set up")
{
    conditions.relay_pin_fails = true;
    boot();
    CHECK(led_shows_fault());
}
