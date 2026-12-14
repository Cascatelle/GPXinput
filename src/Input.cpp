#include "Input.h"

#include "Log.h"

namespace gpxinput {
namespace {

struct ModuleCandidate {
    wchar_t const* wideName;
    char const*    name;
};

constexpr ModuleCandidate kXInputModules[] = {
    {L"xinput1_4.dll", "xinput1_4.dll"},
    {L"xinput1_3.dll", "xinput1_3.dll"},
    {L"xinput9_1_0.dll", "xinput9_1_0.dll"},
};

constexpr WORD kOrdinalGetStateEx = 100;

} // namespace

InputPoller::~InputPoller() {
    shutdown();
}

void InputPoller::load() {
    if (initialized_) {
        return;
    }
    initialized_ = true;

    for (auto const& candidate : kXInputModules) {
        HMODULE module = LoadLibraryW(candidate.wideName);
        if (module == nullptr) {
            continue;
        }

        auto getState = reinterpret_cast<GetStateFn>(GetProcAddress(module, "XInputGetStateEx"));
        bool extended = getState != nullptr;
        if (getState == nullptr) {
            getState = reinterpret_cast<GetStateFn>(
                GetProcAddress(module, MAKEINTRESOURCEA(kOrdinalGetStateEx))
            );
            extended = getState != nullptr;
        }
        if (getState == nullptr) {
            getState = reinterpret_cast<GetStateFn>(GetProcAddress(module, "XInputGetState"));
        }
        auto setState = reinterpret_cast<SetStateFn>(GetProcAddress(module, "XInputSetState"));
        if (getState == nullptr) {
            FreeLibrary(module);
            continue;
        }

        module_   = module;
        getState_ = getState;
        setState_ = setState;
        GPX_LOG_INFO(
            "输入通道：已加载 %s（GetStateEx=%s，XInputSetState=%s）",
            candidate.name,
            extended ? "是" : "否",
            setState != nullptr ? "可用" : "不可用"
        );
        return;
    }
    GPX_LOG_WARN("输入通道：未找到可用的 XInput DLL，手柄输入不可用");
}

void InputPoller::init() {
    load();
}

void InputPoller::shutdown() {
    if (module_ != nullptr) {
        FreeLibrary(module_);
        module_ = nullptr;
    }
    getState_ = nullptr;
    setState_ = nullptr;
    {
        std::lock_guard lock(mutex_);
        states_ = {};
        count_  = 0;
    }
}

void InputPoller::poll(uint64_t nowMs) {
    std::array<GpxInputState, GPXINPUT_MAX_CONTROLLERS> next{};
    int connected = 0;

    if (getState_ != nullptr) {
        for (uint32_t index = 0; index < GPXINPUT_MAX_CONTROLLERS; ++index) {
            XInputState raw{};
            if (getState_(index, &raw) != ERROR_SUCCESS) {
                continue;
            }
            GpxInputState& state = next[index];
            state.connected     = 1;
            state.packetNumber  = raw.packetNumber;
            state.buttons       = raw.gamepad.buttons;
            state.leftTrigger   = raw.gamepad.leftTrigger;
            state.rightTrigger  = raw.gamepad.rightTrigger;
            state.thumbLX       = raw.gamepad.thumbLX;
            state.thumbLY       = raw.gamepad.thumbLY;
            state.thumbRX       = raw.gamepad.thumbRX;
            state.thumbRY       = raw.gamepad.thumbRY;
            state.timestampMs   = nowMs;
            ++connected;
        }
    }

    std::array<bool, GPXINPUT_MAX_CONTROLLERS> changed{};
    {
        std::lock_guard lock(mutex_);
        for (uint32_t index = 0; index < GPXINPUT_MAX_CONTROLLERS; ++index) {
            changed[index] = (next[index].connected != 0) != (states_[index].connected != 0);
        }
        states_ = next;
        count_  = connected;
    }
    for (uint32_t index = 0; index < GPXINPUT_MAX_CONTROLLERS; ++index) {
        if (changed[index]) {
            GPX_LOG_INFO(
                "手柄 %u 已%s（XInput 槽位）",
                static_cast<unsigned>(index),
                next[index].connected != 0 ? "连接" : "断开"
            );
        }
    }
}

bool InputPoller::getState(uint32_t controller, GpxInputState* out) const {
    if (controller >= GPXINPUT_MAX_CONTROLLERS || out == nullptr) {
        return false;
    }
    std::lock_guard lock(mutex_);
    *out = states_[controller];
    return out->connected != 0;
}

int InputPoller::controllerCount() const {
    std::lock_guard lock(mutex_);
    return count_;
}

bool InputPoller::setState(uint32_t controller, uint8_t leftMotor, uint8_t rightMotor) {
    if (setState_ == nullptr || controller >= GPXINPUT_MAX_CONTROLLERS) {
        return false;
    }
    XInputVibration vibration{
        static_cast<uint16_t>(leftMotor * 257u),
        static_cast<uint16_t>(rightMotor * 257u),
    };
    return setState_(controller, &vibration) == ERROR_SUCCESS;
}

} // namespace gpxinput
