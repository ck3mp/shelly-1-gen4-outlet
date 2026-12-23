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

// button.h

#pragma once

#include <esp_err.h>

// Initialize the onboard button (BUTTON_GPIO in board.h).
//
// A press toggles the plug. Holding it for 10 seconds and then releasing it
// also does a factory reset: the device forgets every controller it is paired
// with and restarts, ready to be paired again.
//
// Returns ESP_OK on success, error code on failure.
esp_err_t button_init(void);
