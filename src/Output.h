#pragma once

#include <array>
#include <cstdint>

#include "Config.h"
#include "GpxInput/Api.h"
#include "Haptics.h"

namespace gpxinput {

class InputPoller;
class WgiOutput;
class HidOutput;

// 输出通道选择与分发：WGI / HID / IOCTL / XInput（无四电机时按 trigToBody 折算）。
// 所有方法仅由工作线程调用。
class OutputManager {
public:
    OutputManager(Config const& config, InputPoller& input, WgiOutput& wgi, HidOutput& hid);

    void onTick(uint64_t nowMs);
    void send(uint32_t controller, MotorOutput const& output);
    void panicStop();

    int  channel() const { return channel_; }
    bool triggerChannels() const { return triggerChannels_; }
    GpxInputCapabilities capabilities() const;

private:
    static bool channelSupportsTriggers(int channel);
    int  selectChannel() const;
    void dispatch(uint32_t controller, MotorOutput const& output);
    void applyXInput(uint32_t controller, MotorOutput const& output);

    Config const& config_;
    InputPoller&  input_;
    WgiOutput&    wgi_;
    HidOutput&    hid_;

    int  channel_         = GPXINPUT_OUTPUT_NONE;
    bool triggerChannels_ = false;
    std::array<bool, GPXINPUT_MAX_CONTROLLERS> sentZero_{true, true, true, true};
};

} // namespace gpxinput
