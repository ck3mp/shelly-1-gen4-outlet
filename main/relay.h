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

// relay.h

#pragma once

#include <esp_err.h>
#include <stdbool.h>

// Relay control for the mains-switching relay (RELAY_GPIO in board.h).
//
// This module owns the relay GPIO and is the only code that switches the
// relay, whether for Matter, the button, the wall switch or a fault.
//
// SAFETY INVARIANT
// ----------------
// The relay shall de-energize (drive LOW) under all conditions where
// the firmware cannot guarantee the user's intended state:
//
//   1. BOOT: relay_init() drives the GPIO LOW before and after configuring
//      it as an output. Until all of relay_init() has succeeded, turning on
//      is refused. What happens between reset and relay_init() depends on
//      the kind of reset:
//        - Power-on: the GPIO is not driven and the Shelly PCB pulls the
//          MOSFET gate low, so the relay stays de-energized.
//        - esp_restart() (OTA, factory reset): this kind of reset leaves
//          the GPIO as it was, so a shutdown handler drives it LOW first.
//          From then on turning on is refused.
//        - Crash: see 4.
//
//   2. THERMAL FAULT: the thermal monitor (thermal.cpp) calls
//      relay_set(false) when the board exceeds 75°C sustained for 10
//      seconds, or when the temperature can no longer be read. While
//      thermal_is_faulted() returns true, turning on is refused. That
//      includes the time before the first good reading. None of this waits
//      on the Matter stack.
//
//   3. THREAD / NETWORK LOSS: the relay state is INTENTIONALLY held.
//      Loss of Thread connectivity does not change physical state, and
//      the wall switch and the button keep working.
//
//   4. CRASH: a panic, a failed assert, abort() and the watchdogs all end
//      in the ESP-IDF panic handler. This module runs first there and
//      drives the GPIO LOW. After the restart the relay stays off, whatever
//      the power-on behavior says; see outlet_restore().
//      What is left: a reset that skips the panic handler, such as a CPU
//      lockup, can leave an energized relay ON until the bootloader drives
//      the GPIO LOW as its first action, see bootloader_components/relay_off.
//      Updates do not replace the bootloader: on a device whose bootloader
//      is from before 0.2.7 it stays ON until relay_init() runs.
//
// Any change that touches relay control must preserve these
// invariants. In particular:
//   - Every way to turn the relay on goes through switch_to() in relay.cpp,
//     which checks relay_is_locked(). Do not add one that does not.
//   - Do not remove or reorder the safe-low GPIO drive in relay_init().
//   - Turning off is always allowed. Do not make it depend on anything.

// Initialize the relay subsystem. Configures the relay pin as an output,
// drives it LOW, and registers a handler that drives it LOW again on
// esp_restart(). Must be the first thing app_main() does: after some resets
// the relay can still be on until this runs.
//
// Returns ESP_OK on success. On an error, the relay is locked off until the
// next boot.
esp_err_t relay_init(void);

// The functions below are safe to call from any task and do not block.

// Turn the relay on or off. Turning off is always allowed.
//
// Returns ESP_OK on success, ESP_ERR_INVALID_STATE if the relay is locked off,
// or an error code from the GPIO driver.
esp_err_t relay_set(bool power);

// Turn the relay on if it is off, and off if it is on. For presses: turning on
// this way is limited, to 60 times in a row and then once every 30 seconds.
//
// Returns the same as relay_set(), or ESP_ERR_NOT_ALLOWED at that limit.
esp_err_t relay_toggle(void);

// Set the state to start with. Does nothing if the relay has been switched
// since boot, so that a press during start-up is not undone.
//
// Returns the same as relay_set().
esp_err_t relay_set_initial(bool power);

// Whether the relay is on.
bool relay_is_on(void);

// Whether turning on is refused: during a thermal fault, if relay_init() has
// not succeeded, and once the device is restarting.
bool relay_is_locked(void);
