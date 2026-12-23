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

// switch_input.h

#pragma once

#include <esp_err.h>

// Initialize the input on the SW terminal (SWITCH_INPUT_GPIO in board.h).
//
// Configures it as an interrupt-driven input. Each edge starts a short
// polling debounce, and the plug is toggled when the debounced level changes
// in the way that counts for the kind of switch; see switch_type.h.
//
// HARDWARE NOTE: The external circuit on the Shelly PCB defines the level
// of this pin. Do not enable the internal pullup or pulldown — internal
// pulls will fight the external circuit and prevent the ISR from firing.
// See switch_input.cpp for details.
//
// Returns ESP_OK on success, error code on failure.
esp_err_t switch_input_init(void);
