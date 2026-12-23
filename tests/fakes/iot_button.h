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

#pragma once

#include <esp_err.h>

typedef struct FakeButton *button_handle_t;
typedef enum { BUTTON_PRESS_DOWN, BUTTON_PRESS_UP, BUTTON_LONG_PRESS_HOLD } button_event_t;
typedef struct {
    uint16_t long_press_time;
} button_config_t;

esp_err_t iot_button_register_cb(button_handle_t button, button_event_t event, void *args,
                                 void (*callback)(void *button, void *data), void *data);
