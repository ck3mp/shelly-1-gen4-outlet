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

#include <app/server/CommissioningWindowManager.h>

namespace chip {
class FabricTable {
public:
    int FabricCount() const;
};

class Server {
public:
    static Server &GetInstance();
    FabricTable &GetFabricTable() { return fabrics; }
    CommissioningWindowManager &GetCommissioningWindowManager() { return window; }

private:
    FabricTable fabrics;
    CommissioningWindowManager window;
};
} // namespace chip
