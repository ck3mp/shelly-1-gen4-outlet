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

#include <stdint.h>

enum { RADIO_MODE_NATIVE };
enum { HOST_CONNECTION_MODE_NONE };

typedef struct {
    struct {
        int radio_mode;
    } radio_config;
    struct {
        int host_connection_mode;
    } host_config;
    struct {
        const char *storage_partition_name;
        uint8_t netif_queue_size;
        uint8_t task_queue_size;
    } port_config;
} esp_openthread_platform_config_t;
