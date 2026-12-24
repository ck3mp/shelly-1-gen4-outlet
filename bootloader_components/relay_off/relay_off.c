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

// relay_off.c: runs in the bootloader

#include <soc/gpio_reg.h>
#include <soc/soc.h>

// Must match RELAY_GPIO in main/board.h, which cannot be included here.
#define RELAY_GPIO 5

void bootloader_hooks_include(void) {}

// SAFETY: A few rare kinds of reset, such as a CPU lockup, neither run the
// panic handler nor reset the GPIO, so the relay can still be on. This is the
// first code after the reset that the project controls. After any other reset
// the level is already low, and this changes nothing.
void bootloader_before_init(void)
{
    REG_WRITE(GPIO_OUT_W1TC_REG, 1UL << RELAY_GPIO);
}
