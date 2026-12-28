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

#include <esp_matter.h>

namespace chip {
namespace System::Clock {
struct Seconds16 {
    constexpr explicit Seconds16(uint16_t value) : value(value) {}
    uint16_t value;
};
} // namespace System::Clock

enum class CommissioningWindowAdvertisement { kAllSupported };

class CommissioningWindowManager {
public:
    bool IsCommissioningWindowOpen() const;
    CHIP_ERROR OpenBasicCommissioningWindow(System::Clock::Seconds16 timeout, CommissioningWindowAdvertisement mode);
};
} // namespace chip
