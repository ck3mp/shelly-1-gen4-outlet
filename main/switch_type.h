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

// switch_type.h
//
// The kind of wall switch on the SW terminal. A setting of each device, shown
// in Home Assistant as "Switch type". Set it there once after pairing; it
// survives power cuts, firmware updates and factory resets.

#pragma once

#include <esp_err.h>
#include <esp_matter.h>
#include <stdint.h>

// The values are stored on the device and are the Matter mode numbers. Never
// change the meaning of one.
typedef enum : uint8_t {
    SWITCH_TYPE_MOMENTARY = 0,  // Push button that springs back: every press toggles
    SWITCH_TYPE_LATCHING = 1,   // Switch that stays put: every flip toggles
} switch_type_t;

// Add the setting to the plug, as a Mode Select cluster, and load its value.
// NVS must be initialized. Call before Matter starts.
//
// Returns ESP_OK on success, error code on failure.
esp_err_t switch_type_create(esp_matter::endpoint_t *endpoint);

// Use this type from now on, and remember it. Does not touch the relay.
//
// Returns ESP_ERR_INVALID_ARG if it is not a switch_type_t, otherwise ESP_OK.
esp_err_t switch_type_set(uint8_t type);

// The type in use. Momentary until switch_type_create() has loaded another.
// Safe to call from any task.
switch_type_t switch_type_get(void);
