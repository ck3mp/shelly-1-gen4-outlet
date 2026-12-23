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

#include <freertos/FreeRTOS.h>

BaseType_t xTaskCreate(void (*function)(void *), const char *name, uint32_t stack, void *arg, int priority, void *handle);
void vTaskDelay(TickType_t ticks);
void vTaskDelete(void *task);
TickType_t xTaskGetTickCount(void);
