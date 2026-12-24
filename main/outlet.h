//
// Copyright 2026 AUTOMATOUS.IO
// Portions derived from Espressif esp-matter examples,
// originally released into the public domain / CC0.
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

// outlet.h
//
// The Matter plug this device shows up as, and its link to the relay.
//
// Controllers switch the relay through the OnOff attribute of the plug, which
// only changes if relay_set() accepts it. The wall switch, the button and the
// thermal monitor switch the relay directly, so that they work whatever Matter
// is doing. The attribute then follows the relay.

#pragma once

#include <esp_err.h>
#include <esp_matter.h>

// Create the plug (On/Off Plug-in Unit) with the switch type setting and the
// temperature of the chip on it.
// Call before Matter starts.
//
// Returns ESP_OK on success, error code on failure.
esp_err_t outlet_create(esp_matter::node_t *node);

// Set the relay to the power-on state that Matter has restored, and let
// controllers switch it from now on. The relay stays off after a crash, and
// stays as it is if a press has switched it already. Call once Matter has
// started completely: before that, the attribute can still have the state from
// before the restart instead of the power-on state.
void outlet_restore(void);

// Whether the last reset was a power-on, or a restart by the firmware itself
// after an update or a factory reset. Everything else is a crash or a problem
// with the power supply.
bool outlet_started_normally(void);

// Whether Matter is up and has responded in the last 10 seconds.
bool outlet_matter_works(void);

// An attribute is about to change. On an error it keeps its old value. Called
// on the Matter task for every attribute of the device.
esp_err_t outlet_attribute_update(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id,
                                  const esp_matter_attr_val_t *val);

// Toggle the relay and tell controllers. Used by the wall switch and the
// button. Safe to call from any task, including the esp_timer task: it does
// not wait for Matter. Ignored in the first 2 seconds after boot.
void outlet_toggle(void);

// Turn the relay off and tell controllers. As safe to call as outlet_toggle().
void outlet_turn_off(void);

// Tell controllers if the relay or the temperature has changed, and restart the
// device if Matter has not responded for a minute. The thermal monitor calls
// this every 2 seconds. Does not wait for Matter.
void outlet_poll(void);
