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

// test_outlet.cpp: the relay, the switch and the button together with Matter

#include "device.h"

#include <cstdlib>

TEST("a command switches the relay")
{
    boot();
    CHECK(send_command(COMMAND_ON));
    CHECK(relay_on() && shown_on());
    CHECK(send_command(COMMAND_TOGGLE));
    CHECK(!relay_on() && !shown_on());
    CHECK(send_command(COMMAND_TOGGLE));
    CHECK(send_command(COMMAND_OFF));
    CHECK(!relay_on() && !shown_on());
}

TEST("controllers see a press at once")
{
    boot();
    press_button();
    run_for(0);
    CHECK(relay_on() && shown_on());
    push_switch(100);
    CHECK(!relay_on() && !shown_on());
}

TEST("a press works while Matter hangs, and shows once it recovers")
{
    boot();
    set_matter_hangs(true);
    push_switch(100);
    CHECK(relay_on() && !shown_on());
    run_for(30000);
    CHECK(relay_on());
    set_matter_hangs(false);
    run_for(0);
    CHECK(relay_on() && shown_on());
    CHECK_EQ(relay_changes(), 1);
}

TEST("a hang does not fill up Matter's queue")
{
    boot();
    set_matter_hangs(true);
    for (int i = 0; i < 100; i++) {
        press_button();
        run_for(500);
    }
    CHECK_EQ(queued_matter_work(), 1);
}

TEST("a press shows later if Matter's queue is full")
{
    boot();
    set_matter_queue_full(true);
    press_button();
    run_for(5000);
    CHECK(relay_on() && !shown_on());
    set_matter_queue_full(false);
    run_for(2000);
    CHECK(relay_on() && shown_on());
}

TEST("a command right after a press is not lost")
{
    boot();
    press_button(); // On, and controllers have not been told yet
    CHECK(send_command(COMMAND_OFF));
    CHECK(!relay_on());

    press_button();
    press_button();
    press_button();
    CHECK(relay_on());
    CHECK(send_command(COMMAND_TOGGLE));
    CHECK(!relay_on());

    run_for(5000);
    CHECK(!relay_on() && !shown_on());
}

TEST("a press right after a command counts")
{
    boot();
    send_command(COMMAND_ON);
    press_button();
    CHECK(!relay_on());
    run_for(0);
    CHECK(!shown_on());
}

TEST("Off works even if there is no memory to look at the attribute")
{
    boot();
    set_out_of_memory(true);
    press_button();
    run_for(100);
    CHECK(relay_on() && !shown_on());
    send_command(COMMAND_OFF);
    CHECK(!relay_on());
    press_button();
    CHECK(relay_on());
    send_command(COMMAND_OFF_WITH_EFFECT);
    CHECK(!relay_on());
}

TEST("only OnOff switches the relay, and only CurrentMode sets the switch type")
{
    boot();
    for (uint32_t id : { 0x4000, 0x4001, 0x4002, 0x4003 }) { // The rest of the OnOff cluster
        CHECK(change_other_attribute(0x0006, id, 1));
    }
    CHECK(change_other_attribute(0x0003, 0x0000, 10)); // IdentifyTime
    CHECK_EQ(relay_changes(), 0);
    CHECK(change_other_attribute(0x0050, 0x0004, 1)); // StartUpMode
    CHECK_EQ(saved_switch_type(), -1);
}

TEST("removed from the last controller: can be paired again")
{
    boot();
    pair();
    pair();
    CHECK(!can_be_paired());
    remove_from_controller();
    CHECK(!can_be_paired());
    remove_from_controller();
    CHECK(can_be_paired());
}

TEST("power-on state: off unless a controller changes it")
{
    boot();
    CHECK(default_power_on_behavior_is_off());
    CHECK_EQ(relay_changes(), 0);
}

TEST("power-on state: used after a power cut")
{
    conditions.power_on_state = true;
    boot();
    CHECK(relay_on() && shown_on());
}

TEST("power-on state: used after an update")
{
    conditions.reset_reason = ESP_RST_SW;
    conditions.power_on_state = true;
    boot();
    CHECK(relay_on() && shown_on());
}

TEST("power-on state: not used before Matter is completely up")
{
    conditions.power_on_state = true;
    conditions.restore_delay_ms = 3000;
    power_on();
    run_for(3900);
    CHECK(!relay_on() && shown_on());
    run_for(200);
    CHECK(relay_on() && shown_on());
}

TEST("presses in the first 2 seconds do nothing")
{
    power_on();
    run_for(500);
    press_button();
    push_switch(1000);
    run_for(5000);
    CHECK_EQ(relay_changes(), 0);
    CHECK(!shown_on());
}

TEST("a switch that is closed at power-on, or closes soon after, does nothing")
{
    conditions.switch_closed = true;
    power_on();
    run_for(300);
    set_switch(false);
    run_for(300);
    set_switch(true);
    run_for(10000);
    CHECK_EQ(relay_changes(), 0);
    set_switch(false);
    run_for(200);
    push_switch(100);
    CHECK_EQ(relay_changes(), 1);
}

TEST("a press before Matter has started works, and the start does not undo it")
{
    conditions.matter_start_ms = 6000;
    power_on();
    run_for(3000);
    push_switch(100);
    CHECK(relay_on());
    run_for(5000);
    CHECK(relay_on() && shown_on());
    CHECK_EQ(relay_changes(), 1);
}

TEST("off by a press before Matter has started also stays")
{
    conditions.matter_start_ms = 6000;
    conditions.power_on_state = true;
    power_on();
    run_for(3000);
    press_button();
    press_button();
    CHECK(!relay_on());
    run_for(5000);
    CHECK(!relay_on() && !shown_on());
}

// --- The temperature ---

TEST("temperature: controllers see it soon after the start, and see it change")
{
    set_temperature(41.26);
    boot();
    CHECK(shows_temperature());
    CHECK_EQ(shown_temperature(), 4126);
    set_temperature(-3.5);
    run_for(2100);
    CHECK_EQ(shown_temperature(), -350);
}

TEST("temperature: changes of less than 2 degrees are not reported")
{
    set_temperature(40);
    boot();
    CHECK_EQ(temperature_reports(), 1);
    for (int i = 0; i < 50; i++) {
        set_temperature(i % 2 ? 41 : 39); // As the sensor does, only more
        run_for(2000);
    }
    CHECK_EQ(temperature_reports(), 1);
    // Slow changes add up, so what is shown is never 2 degrees off.
    for (float celsius = 40; celsius < 50; celsius += 0.25) {
        set_temperature(celsius);
        run_for(2100);
        CHECK(abs(shown_temperature() - (int)(celsius * 100)) < 200);
    }
    CHECK(temperature_reports() >= 5 && temperature_reports() <= 6);
}

TEST("temperature: unknown while the sensor does not work")
{
    boot();
    CHECK(shows_temperature());
    set_sensor_fails(true);
    run_for(3000);
    CHECK(shows_temperature()); // One failed reading is not a fault yet
    run_for(7000);
    CHECK(!shows_temperature());
    set_sensor_fails(false);
    run_for(2100);
    CHECK(shows_temperature());
    CHECK_EQ(shown_temperature(), 4000);
}

TEST("temperature: unknown if there is no sensor")
{
    conditions.sensor_missing = true;
    boot();
    press_button(); // Makes the firmware report, even though the relay is locked
    run_for(10000);
    CHECK(!relay_on() && !shows_temperature());
}

TEST("temperature: still shown while the relay is locked off by it")
{
    boot();
    press_button();
    set_temperature(80);
    run_for(20000);
    CHECK(!relay_on() && !shown_on());
    CHECK_EQ(shown_temperature(), 8000);
}
