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

// fault_test.h
//
// ONLY FOR TESTS ON 12 V DC. Causes faults on purpose, to see on a real device
// that the relay goes off. Started with extra entries in the Switch type
// setting. Not in any normal version: this file only exists on the branch
// hardware-tests. The code that is tested, in relay.cpp, thermal.cpp and
// outlet.cpp, is the same as in the normal version.

#pragma once

#include <stdint.h>

// Extra modes of the Switch type setting.
enum : uint8_t {
    FAULT_TEST_CRASH = 101,         // The firmware crashes
    FAULT_TEST_CHECK_STOPS = 102,   // The temperature check stops running
    FAULT_TEST_MATTER_HANGS = 103,  // Matter stops responding
    FAULT_TEST_TOO_HOT = 104,       // The temperature reads 60°C too high for a minute
    FAULT_TEST_NO_READING = 105,    // The temperature cannot be read for a minute
};

// Start the test for this mode, 3 seconds from now. Does not block.
//
// Returns false, and does nothing, if the mode is not a test.
bool fault_test_start(uint8_t mode);
