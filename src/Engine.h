#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "Config.h"
#include "GpxInput/Api.h"
#include "Haptics.h"
#include "Hid.h"
#include "Input.h"
#include "Output.h"
#include "Wgi.h"

namespace gpxinput {

// 前置库引擎：工作线程负责轮询输入、推进震动合成器、刷新通道并写出震动。
// API 可从任意线程调用；输入快照/心跳状态/能力快照各自加锁。
class Engine {
public:
    explicit Engine(Config const& config);
    ~Engine();

    Engine(Engine const&)            = delete;
    Engine& operator=(Engine const&) = delete;

    bool start();
    void stop();

    bool getState(uint32_t controller, GpxInputState* outState) const;
    int  controllerCount() const;

    bool setVibration(
        uint32_t controller,
        float    bodyLeft,
        float    bodyRight,
        float    triggerLeft,
        float    triggerRight
    );
    bool playEffect(uint32_t controller, EffectParams const& params);
    bool stopVibration(uint32_t controller);
    GpxInputCapabilities capabilities() const;

private:
    void workerMain();
    void updateCapabilities();

    Config        config_;
    InputPoller   input_;
    WgiOutput     wgi_;
    HidOutput     hid_;
    OutputManager output_;
    Haptics       haptics_;

    mutable std::mutex             hapticsMutex_;
    mutable std::mutex             capabilitiesMutex_;
    GpxInputCapabilities           capabilities_{};

    std::thread                    worker_;
    std::atomic<bool>              stopRequested_{false};
    std::atomic<bool>              started_{false};
    std::mutex                     sleepMutex_;
    std::condition_variable        sleepCv_;
};

} // namespace gpxinput
