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

// test_switch.cpp: the wall switch, its type setting, and the button

#include "device.h"

#include <string>

// The input is sampled every 10 ms. Do the same thing at every 0.5 ms of that,
// and check how often it toggles the relay each time.
static void check_toggles(int expected, std::function<void()> action)
{
    for (double offset = 0; offset < 10; offset += 0.5) {
        run_for(offset);
        int before = relay_changes();
        action();
        run_for(500);
        CHECK_EQ(relay_changes() - before, expected);
        CHECK_EQ(shown_on(), relay_on());
        run_for(10 - offset);
    }
}

// Close or open the switch with contacts that bounce for a while.
static void bounce(bool closed, int ms)
{
    for (int i = 0; i < ms; i += 2) {
        set_switch(closed);
        run_for(0.7);
        set_switch(!closed);
        run_for(1.3);
    }
    set_switch(closed);
}

static void boot_latching(bool closed = false)
{
    conditions.saved_switch_type = 1;
    conditions.switch_closed = closed;
    boot();
}

TEST("momentary: a push toggles once, however long it lasts")
{
    boot();
    check_toggles(1, [] { push_switch(100); });
    check_toggles(1, [] { push_switch(5000); });
}

TEST("momentary: quick taps count, noise up to 20 ms does not")
{
    boot();
    check_toggles(1, [] { push_switch(31); });
    check_toggles(0, [] { push_switch(20); });
    check_toggles(0, [] { push_switch(1); });
}

TEST("momentary: two quick pushes toggle twice")
{
    boot();
    check_toggles(2, [] {
        push_switch(80);
        run_for(80);
        push_switch(80);
    });
}

TEST("momentary: bouncing contacts count as one push")
{
    boot();
    for (int ms : { 5, 60, 200 }) {
        check_toggles(1, [=] {
            bounce(true, ms);
            run_for(200);
            bounce(false, ms);
        });
    }
}

TEST("momentary: a bounce just after the release is not a second push")
{
    boot();
    for (double ms : { 12, 21, 40 }) {
        check_toggles(1, [=] {
            push_switch(150);
            run_for(25);
            push_switch(ms);
        });
    }
}

TEST("latching: every flip toggles, both ways")
{
    boot_latching();
    bool closed = false;
    check_toggles(1, [&] { set_switch(closed = !closed); });
}

TEST("latching: starts from the position at power-on")
{
    boot_latching(true);
    CHECK_EQ(relay_changes(), 0);
    set_switch(false);
    run_for(100);
    CHECK_EQ(relay_changes(), 1);
}

TEST("latching: bouncing contacts count as one flip")
{
    boot_latching();
    bool closed = false;
    for (int ms : { 5, 60, 200 }) {
        check_toggles(1, [&] { bounce(closed = !closed, ms); });
    }
}

TEST("short noise pulses that keep coming do not add up to a press")
{
    boot();
    check_toggles(0, [] {
        for (int i = 0; i < 10; i++) {
            push_switch(20);
            run_for(20);
        }
    });
}

TEST("latching: noise up to 40 ms does not count")
{
    boot_latching();
    check_toggles(0, [] { push_switch(40); });
    check_toggles(0, [] { push_switch(1); });
}

TEST("setting: a new device is momentary, and offers both types")
{
    boot();
    CHECK_EQ(shown_switch_type(), 0);
    CHECK_EQ(saved_switch_type(), -1);
    CHECK(std::string(switch_type_options()) == "0=Momentary 1=Latching ");
}

TEST("setting: a change counts at once, is saved, and leaves the relay alone")
{
    boot();
    push_switch(100);
    run_for(100);
    CHECK(select_switch_type(1));
    CHECK_EQ(relay_changes(), 1);
    CHECK_EQ(saved_switch_type(), 1);
    set_switch(true);
    run_for(100);
    set_switch(false);
    run_for(100);
    CHECK_EQ(relay_changes(), 3);
}

TEST("setting: survives a factory reset, which erases what Matter saved")
{
    conditions.saved_switch_type = 1;
    boot();
    CHECK_EQ(shown_switch_type(), 1);
}

TEST("setting: what controllers show wins over the firmware's copy")
{
    conditions.saved_switch_type = 0;
    conditions.saved_mode = 1;
    boot();
    CHECK_EQ(saved_switch_type(), 1);
    set_switch(true);
    run_for(100);
    set_switch(false);
    run_for(100);
    CHECK_EQ(relay_changes(), 2);
}

TEST("setting: unknown and damaged values are not used")
{
    conditions.saved_switch_type = 77;
    boot();
    CHECK_EQ(shown_switch_type(), 0);
    CHECK(!select_switch_type(2));
    CHECK_EQ(shown_switch_type(), 0);
}

TEST("setting: still changes if it cannot be saved")
{
    conditions.storage_fails = true;
    boot();
    CHECK(select_switch_type(1));
    set_switch(true);
    run_for(100);
    set_switch(false);
    run_for(100);
    CHECK_EQ(relay_changes(), 2);
}

TEST("setting: a change in the middle of a push gives one toggle")
{
    boot();
    for (int ms = 0; ms < 100; ms += 3) {
        int before = relay_changes();
        set_switch(true);
        run_for(ms);
        select_switch_type(1);
        run_for(500);
        CHECK_EQ(relay_changes() - before, 1);
        select_switch_type(0);
        set_switch(false);
        run_for(500);
    }
}

TEST("button: toggles when pressed, not when released")
{
    boot();
    press_button();
    CHECK(relay_on());
    release_button();
    CHECK(relay_on());
    press_button();
    CHECK(!relay_on());
}

TEST("button: resets to factory settings on release after 10 seconds")
{
    boot();
    press_button();
    CHECK(relay_on());
    hold_button(9900);
    CHECK(relay_on());
    hold_button(1000);
    CHECK_EQ(factory_resets(), 0);
    run_for(0);
    CHECK(!relay_on() && !shown_on()); // Off again, to show that it has been long enough
    release_button();
    run_for(0);
    CHECK_EQ(factory_resets(), 1);
}

TEST("button: a shorter hold does not reset anything")
{
    boot();
    press_button();
    hold_button(9000);
    release_button();
    run_for(20000);
    press_button();
    release_button();
    run_for(100);
    CHECK_EQ(factory_resets(), 0);
}

TEST("button: a factory reset while Matter hangs is not half done")
{
    boot();
    set_matter_hangs(true);
    press_button();
    hold_button(11000);
    release_button();
    run_for(5000);
    CHECK_EQ(factory_resets(), 0);
    set_matter_hangs(false);
    run_for(100);
    CHECK_EQ(factory_resets(), 1);
}

TEST("button: a factory reset before Matter has started does nothing at all")
{
    conditions.matter_start_ms = 20000;
    power_on();
    run_for(3000);
    press_button();
    hold_button(11000);
    release_button();
    CHECK_EQ(factory_resets(), 0);
    run_for(20000);
    press_button(); // Nor does the next press, once it has
    release_button();
    run_for(100);
    CHECK_EQ(factory_resets(), 0);
}

TEST("60 presses in a row turn it on, then one every 30 seconds")
{
    boot();
    for (int i = 0; i < 60; i++) {
        press_button();
        CHECK(relay_on());
        press_button();
        CHECK(!relay_on());
    }
    press_button();
    CHECK(!relay_on());
    CHECK(send_command(COMMAND_ON)); // Turned on another way, a press still turns it off
    press_button();
    CHECK(!relay_on());
    run_for(30000);
    press_button();
    CHECK(relay_on());
    press_button();
    press_button();
    CHECK(!relay_on());
}

TEST("a fault on the SW wiring cannot switch the relay without end")
{
    conditions.saved_switch_type = 1;
    boot();
    for (int i = 0; i < 6 * 600; i++) { // 10 minutes of 10 Hz
        set_switch(i % 2 == 0);
        run_for(166);
    }
    CHECK(relay_changes() <= 2 * (60 + 20 + 1));
    CHECK(send_command(COMMAND_ON)); // Controllers still can
    CHECK(relay_on());
    CHECK(send_command(COMMAND_OFF));
    set_switch(false);
    run_for(31000);
    int before = relay_changes();
    push_switch(100);
    CHECK_EQ(relay_changes() - before, 1); // And one press counts again
}
