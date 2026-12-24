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

// device.cpp

#include "device.h"

#include "../main/board.h"
#include "../main/button.h"
#include "../main/outlet.h"
#include "../main/relay.h"
#include "../main/status_led.h"
#include "../main/switch_input.h"
#include "../main/thermal.h"

#include <button_gpio.h>
#include <driver/temperature_sensor.h>
#include <esp_log.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <nvs.h>
#include <soc/gpio_reg.h>

#include <algorithm>
#include <condition_variable>
#include <csignal>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace chip::app::Clusters;

Conditions conditions;

// --- Tests ---

struct Test {
    const char *name;
    void (*function)();
};

static std::vector<Test> &all_tests()
{
    static std::vector<Test> tests;
    return tests;
}

static bool failed = false;
static std::function<void()> on_expected_crash;

bool add_test(const char *name, void (*function)())
{
    all_tests().push_back({ name, function });
    return true;
}

static void fail(const std::string &message)
{
    printf("       %s (at %.0f ms)\n", message.c_str(), now_ms());
    failed = true;
}

void check(bool ok, const char *what, const char *file, int line)
{
    if (!ok) {
        fail(std::string(file) + ":" + std::to_string(line) + ": not true: " + what);
    }
}

void check_equal(int actual, int expected, const char *what, const char *file, int line)
{
    if (actual != expected) {
        fail(std::string(file) + ":" + std::to_string(line) + ": " + what + " is " + std::to_string(actual) +
             ", should be " + std::to_string(expected));
    }
}

// _exit(), because the threads of the simulated tasks are still there.
[[noreturn]] static void end_test()
{
    fflush(stdout);
    _exit(failed ? 1 : 0);
}

// --- Clock and tasks ---

// Each FreeRTOS task is a thread, but only one runs at a time: `running`, or
// the test itself if that is null. A task runs until it waits for something.
// That takes no time on the simulated clock.

constexpr int64_t k_tick_us = portTICK_PERIOD_MS * 1000;
constexpr int64_t k_never = INT64_MAX;

struct Task {
    void (*function)(void *);
    void *arg;
    int64_t wake_us;
    std::function<bool()> ready;
    bool ended;
    std::condition_variable turn;
};

static int64_t now_us = 0;
static std::vector<Task *> tasks;
static Task *running = nullptr;
static thread_local Task *this_task = nullptr;
static std::mutex switch_mutex;
static std::condition_variable test_turn;
static int critical_sections = 0;

// The task watchdog
constexpr int64_t k_watchdog_us = 5000000;
static bool watchdog_used = false;
static int64_t watchdog_reset_us = 0;

static void switch_to(Task *next)
{
    std::unique_lock<std::mutex> guard(switch_mutex);
    running = next;
    (next ? next->turn : test_turn).notify_one();
    if (this_task == nullptr || !this_task->ended) {
        (this_task ? this_task->turn : test_turn).wait(guard, [] { return running == this_task; });
    }
}

// Wait until a time, or until something is ready if that is sooner.
static void wait_until(int64_t wake_us, std::function<bool()> ready = nullptr)
{
    if (this_task == nullptr || critical_sections != 0) {
        fail("The firmware waits where it must not");
        end_test();
    }
    this_task->wake_us = wake_us;
    this_task->ready = ready;
    switch_to(nullptr);
}

static void run_task(Task *task)
{
    this_task = task;
    {
        std::unique_lock<std::mutex> guard(switch_mutex);
        task->turn.wait(guard, [] { return running == this_task; });
    }
    task->function(task->arg);
    task->ended = true;
    switch_to(nullptr);
}

BaseType_t xTaskCreate(void (*function)(void *), const char *name, uint32_t stack, void *arg, int priority, void *handle)
{
    Task *task = new Task{ function, arg, now_us, nullptr, false, {} };
    tasks.push_back(task);
    std::thread(run_task, task).detach();
    return pdPASS;
}

void run_for(double ms)
{
    int64_t end_us = now_us + (int64_t)(ms * 1000);
    while (true) {
        Task *next = nullptr;
        int64_t next_wake_us = k_never;
        for (Task *task : tasks) {
            if (task->ended) {
                continue;
            }
            if (task->wake_us <= now_us || (task->ready && task->ready())) {
                next = task;
                break;
            }
            next_wake_us = std::min(next_wake_us, task->wake_us);
        }
        if (next != nullptr) {
            switch_to(next);
        } else if (next_wake_us <= end_us) {
            now_us = next_wake_us;
        } else {
            break;
        }
        if (watchdog_used && now_us - watchdog_reset_us > k_watchdog_us) {
            fail("The task watchdog ran out");
            end_test();
        }
    }
    now_us = end_us;
}

double now_ms() { return now_us / 1000.0; }

// Like FreeRTOS, wakes on a tick, so the first one can be shorter.
void vTaskDelay(TickType_t ticks) { wait_until((now_us / k_tick_us + ticks) * k_tick_us); }
TickType_t xTaskGetTickCount() { return now_us / k_tick_us; }
int64_t esp_timer_get_time() { return now_us; }

void portENTER_CRITICAL(portMUX_TYPE *lock)
{
    if (lock->held++ != 0) {
        fail("A critical section is entered twice");
    }
    critical_sections++;
}

void portEXIT_CRITICAL(portMUX_TYPE *lock)
{
    lock->held--;
    critical_sections--;
}

esp_err_t esp_task_wdt_add(void *task)
{
    watchdog_used = true;
    watchdog_reset_us = now_us;
    return ESP_OK;
}

esp_err_t esp_task_wdt_reset()
{
    watchdog_reset_us = now_us;
    return ESP_OK;
}

struct FakeQueue {
    size_t length;
    std::deque<uint32_t> items;
};

QueueHandle_t xQueueCreate(int length, int item_size) { return new FakeQueue{ (size_t)length, {} }; }

BaseType_t xQueueSend(QueueHandle_t queue, const void *item, TickType_t wait)
{
    if (queue->items.size() >= queue->length) {
        return 0;
    }
    queue->items.push_back(*static_cast<const uint32_t *>(item));
    return pdTRUE;
}

BaseType_t xQueueSendFromISR(QueueHandle_t queue, const void *item, BaseType_t *woken)
{
    return xQueueSend(queue, item, 0);
}

BaseType_t xQueueReceive(QueueHandle_t queue, void *item, TickType_t wait)
{
    if (queue->items.empty() && wait != 0) {
        wait_until(wait == portMAX_DELAY ? k_never : now_us + wait * k_tick_us, [=] { return !queue->items.empty(); });
    }
    if (queue->items.empty()) {
        return 0;
    }
    *static_cast<uint32_t *>(item) = queue->items.front();
    queue->items.pop_front();
    return pdTRUE;
}

// --- Chip ---

static std::map<int, int> pin_levels;
static int relay_pin_changes = 0;
static void (*switch_interrupt)(void *) = nullptr;
static std::vector<shutdown_handler_t> shutdown_handlers;
static float temperature = 40;
static bool sensor_fails = false;

static void set_pin(int pin, int level)
{
    if (pin == RELAY_GPIO && pin_levels[pin] != level) {
        relay_pin_changes++;
    }
    pin_levels[pin] = level;
}

esp_err_t gpio_config(const gpio_config_t *config)
{
    if (config->pull_up_en != GPIO_PULLUP_DISABLE || config->pull_down_en != GPIO_PULLDOWN_DISABLE) {
        fail("An internal pull is on");
    }
    bool is_relay = config->pin_bit_mask == 1ULL << RELAY_GPIO;
    if (is_relay && pin_levels[RELAY_GPIO] != 0) {
        fail("The relay output is enabled while it is high");
    }
    return is_relay && conditions.relay_pin_fails ? ESP_FAIL : ESP_OK;
}

esp_err_t gpio_set_level(gpio_num_t pin, uint32_t level)
{
    set_pin(pin, level);
    return ESP_OK;
}

int gpio_get_level(gpio_num_t pin) { return pin_levels[pin]; }
esp_err_t gpio_install_isr_service(int flags) { return ESP_ERR_INVALID_STATE; } // Already installed

esp_err_t gpio_isr_handler_add(gpio_num_t pin, void (*handler)(void *), void *arg)
{
    switch_interrupt = handler;
    return ESP_OK;
}

void fake_reg_write(uint32_t address, uint32_t value)
{
    if (address != GPIO_OUT_W1TC_REG) {
        fail("Write to an unknown register");
    }
    for (int pin = 0; pin < 32; pin++) {
        if (value & (1UL << pin)) {
            set_pin(pin, 0);
        }
    }
}

esp_reset_reason_t esp_reset_reason() { return conditions.reset_reason; }

esp_err_t esp_register_shutdown_handler(shutdown_handler_t handler)
{
    if (conditions.shutdown_handler_fails) {
        return ESP_ERR_NO_MEM;
    }
    shutdown_handlers.push_back(handler);
    return ESP_OK;
}

esp_err_t temperature_sensor_install(const temperature_sensor_config_t *config, temperature_sensor_handle_t *sensor)
{
    return conditions.sensor_missing ? ESP_FAIL : ESP_OK;
}

esp_err_t temperature_sensor_enable(temperature_sensor_handle_t sensor) { return ESP_OK; }

esp_err_t temperature_sensor_get_celsius(temperature_sensor_handle_t sensor, float *celsius)
{
    *celsius = temperature;
    return sensor_fails ? ESP_FAIL : ESP_OK;
}

const char *esp_err_to_name(esp_err_t err)
{
    static std::string name;
    name = "error " + std::to_string(err);
    return name.c_str();
}

bool fake_log_enabled()
{
    if (critical_sections != 0) {
        fail("The firmware logs in a critical section");
    }
    static const bool enabled = getenv("LOG") != nullptr;
    return enabled;
}

// --- Storage ---

static std::map<std::string, uint8_t> storage;

esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *handle)
{
    if (conditions.storage_fails) {
        return ESP_FAIL;
    }
    // Opening a namespace that does not exist only works for writing.
    return mode == NVS_READONLY && storage.empty() ? ESP_ERR_NVS_NOT_FOUND : ESP_OK;
}

esp_err_t nvs_get_u8(nvs_handle_t handle, const char *key, uint8_t *value)
{
    if (storage.count(key) == 0) {
        return ESP_ERR_NVS_NOT_FOUND;
    }
    *value = storage[key];
    return ESP_OK;
}

esp_err_t nvs_set_u8(nvs_handle_t handle, const char *key, uint8_t value)
{
    storage[key] = value;
    return ESP_OK;
}

esp_err_t nvs_commit(nvs_handle_t handle) { return ESP_OK; }
void nvs_close(nvs_handle_t handle) {}

#ifndef __APPLE__
size_t fake_strlcpy(char *to, const char *from, size_t size)
{
    snprintf(to, size, "%s", from);
    return strlen(from);
}
#endif

// --- Button ---

struct FakeButton {
    void (*callbacks[3])(void *, void *);
};
static FakeButton the_button;

esp_err_t iot_button_new_gpio_device(const button_config_t *config, const button_gpio_config_t *gpio_config,
                                     button_handle_t *button)
{
    *button = &the_button;
    return ESP_OK;
}

esp_err_t iot_button_register_cb(button_handle_t button, button_event_t event, void *args,
                                 void (*callback)(void *button, void *data), void *data)
{
    button->callbacks[event] = callback;
    return ESP_OK;
}

void press_button() { the_button.callbacks[BUTTON_PRESS_DOWN](nullptr, nullptr); }
void release_button() { the_button.callbacks[BUTTON_PRESS_UP](nullptr, nullptr); }
void hold_button_until_long_press() { the_button.callbacks[BUTTON_LONG_PRESS_HOLD](nullptr, nullptr); }

// --- Matter ---

constexpr uint16_t k_plug_id = 1;
constexpr size_t k_matter_queue_length = 40;

struct FakeNode {};
struct FakeEndpoint {};
struct FakeCluster {
    uint32_t id;
};
struct FakeAttribute {
    uint32_t cluster_id;
    esp_matter_attr_val_t val;
};
struct FakeCommand {
    esp_matter::command::callback_t callback;
};

static FakeNode node;
static FakeEndpoint plug;
static FakeCluster on_off_cluster = { OnOff::Id };
static FakeCluster mode_select_cluster = { ModeSelect::Id };
static FakeCluster temperature_cluster = { TemperatureMeasurement::Id };
static FakeAttribute on_off = { OnOff::Id, {} };
static FakeAttribute current_mode = { ModeSelect::Id, {} };
static FakeAttribute measured_value = { TemperatureMeasurement::Id, {} };
static int temperature_report_count = 0;
static FakeCommand commands[3];
static ModeSelect::SupportedModesManager *modes;
static nullable<uint8_t> start_up_on_off;

static bool matter_started = false;
static bool matter_hangs = false;
static bool matter_queue_full = false;
static std::deque<std::pair<void (*)(intptr_t), intptr_t>> matter_queue;
static bool on_matter_task = false;
static int stack_locks = 0;
static int factory_reset_count = 0;

esp_matter_attr_val_t esp_matter_invalid(void *val) { return {}; }

esp_matter_attr_val_t esp_matter_nullable_int16(nullable<int16_t> val)
{
    esp_matter_attr_val_t result = {};
    result.type = ESP_MATTER_VAL_TYPE_NULLABLE_INT16;
    result.val.i16 = val.value();
    return result;
}

// Run something the way Matter does, with the stack lock held.
template <class F> static auto as_matter(F function)
{
    bool before = on_matter_task;
    on_matter_task = true;
    auto result = function();
    on_matter_task = before;
    return result;
}

static void matter_task(void *arg)
{
    while (true) {
        auto ready = [] { return !matter_hangs && !matter_queue.empty(); };
        if (!ready()) {
            wait_until(k_never, ready);
        }
        auto work = matter_queue.front();
        matter_queue.pop_front();
        as_matter([&] {
            work.first(work.second);
            return true;
        });
    }
}

chip::DeviceLayer::PlatformManager &chip::DeviceLayer::PlatformMgr()
{
    static PlatformManager manager;
    return manager;
}

CHIP_ERROR chip::DeviceLayer::PlatformManager::ScheduleWork(void (*work)(intptr_t), intptr_t arg)
{
    if (!matter_started) {
        fail("Work is queued before Matter has started");
    }
    if (matter_queue_full || matter_queue.size() >= k_matter_queue_length) {
        return CHIP_ERROR(1);
    }
    matter_queue.push_back({ work, arg });
    return CHIP_NO_ERROR;
}

static void check_stack_lock()
{
    if (!on_matter_task && stack_locks == 0) {
        fail("An attribute is used without the Matter stack lock");
    }
}

// Change an attribute the way Matter does: the firmware can refuse.
static esp_err_t update(FakeAttribute &attribute, uint32_t attribute_id, esp_matter_attr_val_t val)
{
    if (val.val.u8 == attribute.val.val.u8) {
        return ESP_OK;
    }
    esp_err_t err = outlet_attribute_update(k_plug_id, attribute.cluster_id, attribute_id, &val);
    if (err == ESP_OK) {
        attribute.val = val;
    }
    return err;
}

static esp_err_t update_on_off(bool on)
{
    esp_matter_attr_val_t val = {};
    val.type = ESP_MATTER_VAL_TYPE_BOOLEAN;
    val.val.b = on;
    return update(on_off, OnOff::Attributes::OnOff::Id, val);
}

namespace esp_matter {

bool is_started() { return matter_started; }

esp_err_t factory_reset()
{
    factory_reset_count++;
    return ESP_OK;
}

lock::ScopedChipStackLock::ScopedChipStackLock(uint32_t ticks_to_wait)
{
    if (!on_matter_task && matter_hangs) {
        wait_until(k_never, [] { return !matter_hangs; });
    }
    stack_locks++;
}

lock::ScopedChipStackLock::~ScopedChipStackLock() { stack_locks--; }

attribute_t *attribute::get(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id)
{
    if (endpoint_id != k_plug_id) {
        return nullptr;
    }
    if (cluster_id == OnOff::Id && attribute_id == OnOff::Attributes::OnOff::Id) {
        return &on_off;
    }
    if (cluster_id == TemperatureMeasurement::Id &&
        attribute_id == TemperatureMeasurement::Attributes::MeasuredValue::Id) {
        return &measured_value;
    }
    return nullptr;
}

attribute_t *attribute::get(cluster_t *cluster, uint32_t attribute_id)
{
    bool found = cluster->id == ModeSelect::Id && attribute_id == ModeSelect::Attributes::CurrentMode::Id;
    return found ? &current_mode : nullptr;
}

esp_err_t attribute::get_val(attribute_t *attribute, esp_matter_attr_val_t *val)
{
    if (attribute == nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    if (matter_started) {
        check_stack_lock();
    }
    *val = attribute->val;
    return ESP_OK;
}

esp_err_t attribute::report(uint16_t endpoint_id, uint32_t cluster_id, uint32_t attribute_id, esp_matter_attr_val_t *val)
{
    check_stack_lock();
    attribute_t *attribute = get(endpoint_id, cluster_id, attribute_id);
    if (attribute == nullptr || val->type != attribute->val.type) {
        return ESP_ERR_INVALID_ARG;
    }
    attribute->val = *val;
    if (attribute == &measured_value) {
        temperature_report_count++;
    }
    return ESP_OK;
}

command_t *command::get_first(cluster_t *cluster) { return cluster == &on_off_cluster ? &commands[0] : nullptr; }
command_t *command::get_next(command_t *command) { return command == &commands[2] ? nullptr : command + 1; }
void command::set_user_callback(command_t *command, callback_t callback) { command->callback = callback; }

cluster_t *cluster::get(endpoint_t *endpoint, uint32_t cluster_id)
{
    return cluster_id == OnOff::Id ? &on_off_cluster : nullptr;
}

cluster_t *cluster::mode_select::create(endpoint_t *endpoint, config_t *config, uint8_t flags)
{
    if (std::string(config->description) != "Switch type") {
        fail("Wrong name for the switch type setting");
    }
    modes = static_cast<ModeSelect::SupportedModesManager *>(config->delegate);
    current_mode.val.type = ESP_MATTER_VAL_TYPE_UINT8;
    current_mode.val.val.u8 = conditions.saved_mode >= 0 ? conditions.saved_mode : config->current_mode;
    return &mode_select_cluster;
}

cluster_t *cluster::temperature_measurement::create(endpoint_t *endpoint, config_t *config, uint8_t flags)
{
    measured_value.val = esp_matter_nullable_int16(config->measured_value);
    return &temperature_cluster;
}

uint16_t endpoint::get_id(endpoint_t *endpoint) { return k_plug_id; }

endpoint_t *endpoint::on_off_plug_in_unit::create(node_t *node, config_t *config, uint8_t flags, void *priv_data)
{
    on_off.val.type = ESP_MATTER_VAL_TYPE_BOOLEAN;
    on_off.val.val.b = config->on_off.on_off;
    start_up_on_off = config->on_off_lighting.start_up_on_off;
    return &plug;
}

} // namespace esp_matter

// What Matter's OnOff server does with a command, after the firmware's own
// callback for it.
bool send_command(Command command)
{
    return as_matter([=] {
        chip::TLV::TLVReader data;
        if (commands[command].callback != nullptr) {
            commands[command].callback({}, data, nullptr);
        }
        bool on = command == COMMAND_TOGGLE ? !on_off.val.val.b : command == COMMAND_ON;
        return update_on_off(on) == ESP_OK;
    });
}

// What Matter's Mode Select server does with a ChangeToMode command.
bool select_switch_type(int mode)
{
    return as_matter([=] {
        const ModeSelect::SupportedModesManager::ModeOption *option;
        if (modes->getModeOptionByMode(k_plug_id, mode, &option) != chip::Protocols::InteractionModel::Status::Success) {
            return false;
        }
        esp_matter_attr_val_t val = {};
        val.type = ESP_MATTER_VAL_TYPE_UINT8;
        val.val.u8 = mode;
        return update(current_mode, ModeSelect::Attributes::CurrentMode::Id, val) == ESP_OK;
    });
}

const char *switch_type_options()
{
    static std::string text;
    text.clear();
    for (const auto &option : modes->getModeOptionsProvider(k_plug_id)) {
        text += std::to_string(option.mode) + "=" + option.label + " ";
    }
    return text.c_str();
}

bool shown_on() { return on_off.val.val.b; }
bool shows_temperature() { return !nullable<int16_t>(measured_value.val.val.i16).is_null(); }
int shown_temperature() { return measured_value.val.val.i16; }
int temperature_reports() { return temperature_report_count; }
int shown_switch_type() { return current_mode.val.val.u8; }
int saved_switch_type() { return storage.count("switch_type") ? storage["switch_type"] : -1; }
bool default_power_on_behavior_is_off() { return !start_up_on_off.is_null() && start_up_on_off.value() == 0; }
int factory_resets() { return factory_reset_count; }
void set_matter_hangs(bool hangs) { matter_hangs = hangs; }
void set_matter_queue_full(bool full) { matter_queue_full = full; }
int queued_matter_work() { return matter_queue.size(); }

// --- The device ---

// The same steps as app_main().
static void firmware(void *arg)
{
    relay_init();
    status_led_init();
    thermal_init();
    switch_input_init();
    button_init();
    outlet_create(&node);

    if (conditions.matter_never_starts) {
        wait_until(k_never);
    }
    vTaskDelay(pdMS_TO_TICKS(conditions.matter_start_ms));
    as_matter([] { return update_on_off(conditions.power_on_state); });
    matter_started = true;
    if (conditions.restore_delay_ms > 0) {
        vTaskDelay(pdMS_TO_TICKS(conditions.restore_delay_ms));
    }
    outlet_restore();
}

void power_on()
{
    pin_levels[RELAY_GPIO] = conditions.relay_pin_high;
    pin_levels[SWITCH_INPUT_GPIO] = conditions.switch_closed;
    if (conditions.saved_switch_type >= 0) {
        storage["switch_type"] = conditions.saved_switch_type;
    }
    xTaskCreate(firmware, "main", 0, nullptr, 1, nullptr);
    xTaskCreate(matter_task, "matter", 0, nullptr, 1, nullptr);
    run_for(0);
}

void boot()
{
    power_on();
    run_for(5000);
}

void begin_restart()
{
    for (shutdown_handler_t handler : shutdown_handlers) {
        handler();
    }
}

void set_switch(bool closed)
{
    int level = closed ? SWITCH_PRESSED_LEVEL : !SWITCH_PRESSED_LEVEL;
    if (pin_levels[SWITCH_INPUT_GPIO] != level) {
        pin_levels[SWITCH_INPUT_GPIO] = level;
        if (switch_interrupt != nullptr) {
            switch_interrupt(nullptr);
        }
    }
}

void push_switch(double ms)
{
    set_switch(true);
    run_for(ms);
    set_switch(false);
}

bool relay_on() { return pin_levels[RELAY_GPIO] != 0; }
int relay_changes() { return relay_pin_changes; }
bool led_on() { return pin_levels[STATUS_LED_GPIO] == LED_ON_LEVEL; }
void set_temperature(float celsius) { temperature = celsius; }
void set_sensor_fails(bool fails) { sensor_fails = fails; }

// --- Crashes ---

extern "C" void __wrap_esp_panic_handler(void *info);
extern "C" void __real_esp_panic_handler(void *info) {}

void expect_crash(std::function<void()> then) { on_expected_crash = then; }

static void on_abort(int signal)
{
    __wrap_esp_panic_handler(nullptr);
    if (on_expected_crash) {
        on_expected_crash();
    } else {
        fail("The firmware crashed");
    }
    end_test();
}

// --- Main ---

static bool passes(const Test &test)
{
    fflush(stdout);
    pid_t child = fork();
    if (child == 0) {
        signal(SIGABRT, on_abort);
        alarm(60);
        test.function();
        if (on_expected_crash) {
            fail("The firmware did not crash, but should have");
        }
        end_test();
    }
    int status = 1;
    waitpid(child, &status, 0);
    return status == 0;
}

// Runs every test, or only those with the given text in their name.
int main(int argc, char **argv)
{
    int run = 0;
    int bad = 0;
    for (const Test &test : all_tests()) {
        if (argc > 1 && std::string(test.name).find(argv[1]) == std::string::npos) {
            continue;
        }
        bool ok = passes(test);
        printf("%-5s %s\n", ok ? "ok" : "FAIL", test.name);
        run++;
        bad += !ok;
    }
    printf("\n%d of %d tests passed\n", run - bad, run);
    return bad == 0 && run > 0 ? 0 : 1;
}
