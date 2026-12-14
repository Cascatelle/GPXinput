#pragma once

#include <array>
#include <cstdint>

namespace gpxinput {

// Windows.Gaming.Input 的 Gamepad::put_Vibration（四电机，系统驱动通道）。
// 所有方法都必须在同一个工作线程调用（WinRT 工厂与 COM 对象都在该线程初始化/释放）。
class WgiOutput {
public:
    static constexpr uint32_t kMaxPads = 4;

    WgiOutput()  = default;
    ~WgiOutput() = default;

    // 惰性初始化 WinRT 工厂，并按频率刷新手柄列表（有手柄 5 秒、无手柄 1 秒）。
    void tick(uint64_t nowMs);

    int  count() const { return padCount_; }
    bool available() const { return statics_ != nullptr; }

    bool set(
        uint32_t controller,
        uint8_t  bodyLeft,
        uint8_t  bodyRight,
        uint8_t  triggerLeft,
        uint8_t  triggerRight
    );

    void shutdown();

private:
    void start();
    void refresh();
    void releasePads();

    void*                        statics_      = nullptr; // IGamepadStatics*
    std::array<void*, kMaxPads>  pads_{};                 // IGamepad*
    int                          padCount_     = 0;
    bool                         started_      = false;
    bool                         initialized_  = false; // RoInitialize 成功过
    uint64_t                     lastRefreshMs_ = 0;
};

} // namespace gpxinput
