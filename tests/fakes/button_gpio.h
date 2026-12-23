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

#include <iot_button.h>

typedef struct {
    int gpio_num;
    uint8_t active_level;
} button_gpio_config_t;

esp_err_t iot_button_new_gpio_device(const button_config_t *config, const button_gpio_config_t *gpio_config,
                                     button_handle_t *button);
