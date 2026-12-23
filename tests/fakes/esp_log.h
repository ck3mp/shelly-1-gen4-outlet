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

#include <stdio.h>

// Set LOG=1 in the environment to see the firmware's log.
bool fake_log_enabled();

#define FAKE_LOG(level, tag, format, ...)                                  \
    do {                                                                   \
        if (fake_log_enabled()) {                                          \
            printf("       " level " %s: " format "\n", tag, ##__VA_ARGS__); \
        }                                                                  \
    } while (0)

#define ESP_LOGE(tag, format, ...) FAKE_LOG("E", tag, format, ##__VA_ARGS__)
#define ESP_LOGW(tag, format, ...) FAKE_LOG("W", tag, format, ##__VA_ARGS__)
#define ESP_LOGI(tag, format, ...) FAKE_LOG("I", tag, format, ##__VA_ARGS__)
#define ESP_LOGD(tag, format, ...) FAKE_LOG("D", tag, format, ##__VA_ARGS__)
