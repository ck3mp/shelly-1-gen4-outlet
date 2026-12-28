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
#include <freertos/FreeRTOS.h>
#include <limits>
#include <string>
#include <type_traits>

// --- Matter SDK ---

class CHIP_ERROR {
public:
    explicit CHIP_ERROR(int value) : value(value) {}
    bool operator!=(const CHIP_ERROR &other) const { return value != other.value; }
    const char *Format() const { return "error"; }

private:
    int value;
};
#define CHIP_NO_ERROR     CHIP_ERROR(0)
#define CHIP_ERROR_FORMAT "s"

namespace chip {

using EndpointId = uint16_t;
using CharSpan = std::string;

inline CharSpan operator""_span(const char *text, size_t length)
{
    return CharSpan(text, length);
}

template <class T> constexpr auto to_underlying(T value)
{
    return static_cast<std::underlying_type_t<T>>(value);
}

namespace TLV {
struct TLVReader {};
} // namespace TLV

namespace Protocols::InteractionModel {
enum class Status { Success, InvalidCommand };
} // namespace Protocols::InteractionModel

namespace app {

struct ConcreteCommandPath {
    uint32_t mCommandId;
};

namespace Clusters {

namespace Identify {
enum class EffectIdentifierEnum : uint8_t { kBlink = 0x00, kFinishEffect = 0xFE, kStopEffect = 0xFF };
} // namespace Identify

namespace OnOff {
constexpr uint32_t Id = 0x0006;
enum class StartUpOnOffEnum : uint8_t { kOff = 0, kOn = 1, kToggle = 2 };
namespace Attributes::OnOff {
constexpr uint32_t Id = 0x0000;
} // namespace Attributes::OnOff
namespace Commands {
namespace Off {
constexpr uint32_t Id = 0x00;
} // namespace Off
namespace OffWithEffect {
constexpr uint32_t Id = 0x40;
} // namespace OffWithEffect
} // namespace Commands
} // namespace OnOff

namespace ModeSelect {
constexpr uint32_t Id = 0x0050;
namespace Attributes::CurrentMode {
constexpr uint32_t Id = 0x0003;
} // namespace Attributes::CurrentMode
namespace Structs::ModeOptionStruct {
struct Type {
    CharSpan label;
    uint8_t mode;
};
} // namespace Structs::ModeOptionStruct

class SupportedModesManager {
public:
    using ModeOption = Structs::ModeOptionStruct::Type;

    class ModeOptionsProvider {
    public:
        ModeOptionsProvider(const ModeOption *begin, const ModeOption *end) : first(begin), last(end) {}
        const ModeOption *begin() const { return first; }
        const ModeOption *end() const { return last; }

    private:
        const ModeOption *first;
        const ModeOption *last;
    };

    virtual ~SupportedModesManager() = default;
    virtual ModeOptionsProvider getModeOptionsProvider(EndpointId endpoint_id) const = 0;
    virtual Protocols::InteractionModel::Status getModeOptionByMode(EndpointId endpoint_id, uint8_t mode,
                                                                    const ModeOption **option) const = 0;
};
} // namespace ModeSelect

namespace TemperatureMeasurement {
constexpr uint32_t Id = 0x0402;
namespace Attributes::MeasuredValue {
constexpr uint32_t Id = 0x0000;
} // namespace Attributes::MeasuredValue
} // namespace TemperatureMeasurement

} // namespace Clusters
} // namespace app

namespace DeviceLayer {
class PlatformManager {
public:
    CHIP_ERROR ScheduleWork(void (*work)(intptr_t), intptr_t arg = 0);
};
PlatformManager &PlatformMgr();

class ConnectivityManager {
public:
    bool IsThreadAttached() const;
};
ConnectivityManager &ConnectivityMgr();

namespace DeviceEventType {
enum { kThreadStateChange, kCommissioningWindowOpened, kCommissioningWindowClosed, kFabricRemoved };
} // namespace DeviceEventType
struct ChipDeviceEvent {
    int Type;
};
} // namespace DeviceLayer

} // namespace chip

using chip::DeviceLayer::ChipDeviceEvent;

// --- ESP-Matter ---

typedef enum {
    ESP_MATTER_VAL_TYPE_INVALID,
    ESP_MATTER_VAL_TYPE_BOOLEAN,
    ESP_MATTER_VAL_TYPE_UINT8,
    ESP_MATTER_VAL_TYPE_NULLABLE_INT16,
} esp_matter_val_type_t;

typedef struct {
    esp_matter_val_type_t type;
    union {
        bool b;
        uint8_t u8;
        int16_t i16;
    } val;
} esp_matter_attr_val_t;

esp_matter_attr_val_t esp_matter_invalid(void *val);

// As in Matter, one value of the type stands for null.
template <class T> class nullable {
public:
    nullable() = default;
    nullable(T value) : stored(value) {}
    bool is_null() const { return stored == null_value; }
    T value() const { return stored; }

private:
    static constexpr T null_value =
        std::is_signed<T>::value ? std::numeric_limits<T>::min() : std::numeric_limits<T>::max();
    T stored = null_value;
};

esp_matter_attr_val_t esp_matter_nullable_int16(nullable<int16_t> val);

struct FakeNode;
struct FakeEndpoint;
struct FakeCluster;
struct FakeAttribute;
struct FakeCommand;

namespace esp_matter {

typedef struct FakeNode node_t;
typedef struct FakeEndpoint endpoint_t;
typedef struct FakeCluster cluster_t;
typedef struct FakeAttribute attribute_t;
typedef struct FakeCommand command_t;

bool is_started();
esp_err_t factory_reset();
esp_err_t start(void (*callback)(const ChipDeviceEvent *event, intptr_t arg), intptr_t arg = 0);

namespace identification {
enum callback_type_t { START, STOP, EFFECT };
typedef esp_err_t (*callback_t)(callback_type_t type, uint16_t endpoint_id, uint8_t effect_id, uint8_t effect_variant,
                                void *priv_data);
} // namespace identification

namespace lock {
class ScopedChipStackLock {
public:
    explicit ScopedChipStackLock(uint32_t ticks_to_wait);
    ~ScopedChipStackLock();
};
} // namespace lock

namespace attribute {
enum callback_type_t { PRE_UPDATE, POST_UPDATE, READ, WRITE };
typedef esp_err_t (*callback_t)(callback_type_t type, uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id,
                                esp_matter_attr_val_t *val, void *priv_data);
attribute_t *get(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id);
attribute_t *get(cluster_t *cluster, uint32_t attribute_id);
esp_err_t get_val(attribute_t *attribute, esp_matter_attr_val_t *val);
esp_err_t report(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id, esp_matter_attr_val_t *val);
} // namespace attribute

namespace node {
typedef struct config {
} config_t;
node_t *create(config_t *config, attribute::callback_t attribute_callback,
               identification::callback_t identification_callback);
} // namespace node

namespace command {
typedef esp_err_t (*callback_t)(const chip::app::ConcreteCommandPath &path, chip::TLV::TLVReader &data, void *arg);
command_t *get_first(cluster_t *cluster);
command_t *get_next(command_t *command);
void set_user_callback(command_t *command, callback_t callback);
} // namespace command

enum { CLUSTER_FLAG_SERVER = 1 };
enum { ENDPOINT_FLAG_NONE = 0 };

namespace cluster {
cluster_t *get(endpoint_t *endpoint, uint32_t cluster_id);

namespace mode_select {
typedef struct config {
    char description[65] = {};
    const nullable<uint16_t> standard_namespace;
    uint8_t current_mode = 0;
    void *delegate = nullptr;
} config_t;
cluster_t *create(endpoint_t *endpoint, config_t *config, uint8_t flags);
} // namespace mode_select

namespace temperature_measurement {
typedef struct config {
    nullable<int16_t> measured_value;
    nullable<int16_t> min_measured_value;
    nullable<int16_t> max_measured_value;
} config_t;
cluster_t *create(endpoint_t *endpoint, config_t *config, uint8_t flags);
} // namespace temperature_measurement
} // namespace cluster

namespace endpoint {
uint16_t get_id(endpoint_t *endpoint);

namespace on_off_plug_in_unit {
typedef struct config {
    struct {
        bool on_off = false;
    } on_off;
    struct {
        nullable<uint8_t> start_up_on_off;
    } on_off_lighting;
} config_t;
endpoint_t *create(node_t *node, config_t *config, uint8_t flags, void *priv_data);
} // namespace on_off_plug_in_unit
} // namespace endpoint

} // namespace esp_matter
