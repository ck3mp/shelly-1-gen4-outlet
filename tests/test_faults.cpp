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

// test_faults.cpp: the faults of the test version, so that what to expect on
// the real device is known

#include "../main/fault_test.h"
#include "device.h"

#include <cstdio>

static double started_ms;

static void boot_and_start(int mode)
{
    conditions.saved_switch_type = 1;
    boot();
    press_button();
    run_for(100);
    CHECK(relay_on());
    started_ms = now_ms();
    select_switch_type(mode);
    CHECK_EQ(shown_switch_type(), 1);
    CHECK_EQ(saved_switch_type(), 1);
}

static void check_goes_off_between(double from_s, double to_s)
{
    while (relay_on() && now_ms() - started_ms < 100000) {
        run_for(10);
    }
    double after_s = (now_ms() - started_ms) / 1000;
    printf("       off after %.1f s\n", after_s);
    CHECK(after_s > from_s && after_s < to_s);
}

static void expect_crash_between(double from_s, double to_s)
{
    expect_crash([=] {
        CHECK(!relay_on());
        double after_s = (now_ms() - started_ms) / 1000;
        printf("       crash after %.1f s\n", after_s);
        CHECK(after_s > from_s && after_s < to_s);
    });
    run_for(100000);
}

TEST("fault test 1: crash")
{
    boot_and_start(FAULT_TEST_CRASH);
    expect_crash_between(2.9, 3.1);
}

TEST("fault test 2: the temperature check stops")
{
    boot_and_start(FAULT_TEST_CHECK_STOPS);
    expect_crash_between(5.9, 8.2);
}

TEST("fault test 3: Matter hangs, and the switch keeps working until the restart")
{
    boot_and_start(FAULT_TEST_MATTER_HANGS);
    run_for(20000);
    set_switch(true);
    run_for(100);
    CHECK(!relay_on());
    set_switch(false);
    run_for(100);
    CHECK(relay_on() && shown_on());
    expect_crash_between(58, 68);
}

TEST("fault test 4: too hot")
{
    boot_and_start(FAULT_TEST_TOO_HOT);
    check_goes_off_between(12, 17);
    press_button();
    CHECK(!relay_on());
    CHECK(!send_command(COMMAND_ON));
    run_for(66000 - (now_ms() - started_ms));
    CHECK(!relay_on() && !shown_on());
    CHECK(send_command(COMMAND_ON));
    CHECK(relay_on());
    run_for(30000);
    CHECK(relay_on());
}

TEST("fault test 5: no temperature reading")
{
    boot_and_start(FAULT_TEST_NO_READING);
    check_goes_off_between(6, 10);
    press_button();
    CHECK(!relay_on());
    run_for(66000 - (now_ms() - started_ms));
    CHECK(!relay_on() && !shown_on());
    press_button();
    CHECK(relay_on());
}

// What a controller may do after fault test 3: deliver a command it could not
// deliver during the hang. The firmware cannot tell it from a new one.
TEST("fault test 3: the relay stays off after the restart, unless a command arrives")
{
    conditions.reset_reason = ESP_RST_PANIC;
    conditions.power_on_state = true;
    boot();
    run_for(120000);
    CHECK_EQ(relay_changes(), 0);
    CHECK(!shown_on());
    CHECK(send_command(COMMAND_ON));
    CHECK(relay_on() && shown_on());
}
