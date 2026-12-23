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
// The Matter plug this device shows up as, and its link to the relay. The
// OnOff attribute of the plug and the relay always change together: every
// request to switch goes through the attribute, and the attribute only changes
// if relay_set() accepts it.

#pragma once

#include <esp_err.h>
#include <esp_matter.h>

// Create the plug (On/Off Plug-in Unit) with the switch type setting on it.
// Call before Matter starts.
//
// Returns ESP_OK on success, error code on failure.
esp_err_t outlet_create(esp_matter::node_t *node);

// Set the relay to the state Matter restored for power-on. If the relay
// refuses to turn on, the OnOff attribute is set to off to match. Call once
// Matter has started.
//
// Returns ESP_OK on success, error code on failure.
esp_err_t outlet_restore(void);

// An attribute is about to change. On an error it keeps its old value. Called
// on the Matter task for every attribute of the device.
esp_err_t outlet_attribute_update(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id,
                                  const esp_matter_attr_val_t *val);

// Toggle the plug. Used by the wall switch and the button. Queues the toggle on
// the Matter task and returns without waiting for it, so it is safe to call
// from any task, including the esp_timer task. Ignored until Matter has started.
//
// Returns ESP_OK if the toggle was queued. The thermal lockout can still
// refuse it.
esp_err_t outlet_toggle(void);

// Tell controllers that the relay has been turned off by a fault. Safe to call
// from any task. Does not wait for Matter.
//
// Returns ESP_OK if the report was queued, error code if it could not be,
// which includes the time before Matter has started. Try again later then.
esp_err_t outlet_report_off(void);
