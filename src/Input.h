#pragma once

#include <array>
#include <cstdint>
#include <mutex>

#include <windows.h>

#include "GpxInput/Api.h"

namespace gpxinput {

// XInput 动态加载 + 4 个槽位最新快照缓存。
// init/poll/setState 仅由工作线程调用；getState/controllerCount 可被任意线程调用。
class InputPoller {
public:
    InputPoller() = default;
    ~InputPoller();

    void init();
    void shutdown();

    bool inputAvailable() const { return getState_ != nullptr; }
    bool outputAvailable() const { return setState_ != nullptr; }

    void poll(uint64_t nowMs);

    bool getState(uint32_t controller, GpxInputState* out) const;
    int  controllerCount() const;

    bool setState(uint32_t controller, uint8_t leftMotor, uint8_t rightMotor);

private:
    struct XInputGamepad {
        uint16_t buttons;
        uint8_t  leftTrigger;
        uint8_t  rightTrigger;
        int16_t  thumbLX;
        int16_t  thumbLY;
        int16_t  thumbRX;
        int16_t  thumbRY;
    };
    struct XInputState {
        uint32_t      packetNumber;
        XInputGamepad gamepad;
    };
    struct XInputVibration {
        uint16_t leftMotorSpeed;
        uint16_t rightMotorSpeed;
    };
    using GetStateFn = uint32_t(WINAPI*)(uint32_t, XInputState*);
    using SetStateFn = uint32_t(WINAPI*)(uint32_t, XInputVibration*);

    void load();

    mutable std::mutex                                      mutex_;
    std::array<GpxInputState, GPXINPUT_MAX_CONTROLLERS>     states_{};
    int                                                     count_      = 0;
    HMODULE                                                 module_     = nullptr;
    GetStateFn                                              getState_   = nullptr;
    SetStateFn                                              setState_   = nullptr;
    bool                                                    initialized_ = false;
};

} // namespace gpxinput
