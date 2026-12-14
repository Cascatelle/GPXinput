#include "Engine.h"

#include "Log.h"

#include <chrono>
#include <exception>

namespace gpxinput {
namespace {

constexpr int kMinPollHz = 30;
constexpr int kMaxPollHz = 250;

int clampPollHz(int hz) {
    if (hz < kMinPollHz) {
        return kMinPollHz;
    }
    if (hz > kMaxPollHz) {
        return kMaxPollHz;
    }
    return hz;
}

} // namespace

Engine::Engine(Config const& config)
    : config_(config),
      output_(config_, input_, wgi_, hid_) {
    capabilities_.structSize = sizeof(GpxInputCapabilities);
    capabilities_.apiVersion = GPXINPUT_API_VERSION;
    hid_.setConfig(config_.hid);
}

Engine::~Engine() {
    stop();
}

bool Engine::start() {
    if (started_.load()) {
        return true;
    }
    stopRequested_.store(false);
    try {
        worker_ = std::thread([this] { workerMain(); });
    } catch (std::exception const& error) {
        GPX_LOG_ERROR("工作线程创建失败：%s", error.what());
        return false;
    }
    started_.store(true);
    return true;
}

void Engine::stop() {
    if (!worker_.joinable()) {
        started_.store(false);
        return;
    }
    stopRequested_.store(true);
    sleepCv_.notify_all();
    worker_.join();
    started_.store(false);
}

void Engine::workerMain() {
    input_.init();
    int const hz = clampPollHz(config_.pollHz);
    auto const period = std::chrono::milliseconds(1000 / hz);
    GPX_LOG_INFO("工作线程启动：轮询 %d Hz，输出偏好 %s", hz, outputPreferenceName(config_.output));

    while (!stopRequested_.load()) {
        uint64_t const now = GetTickCount64();
        input_.poll(now);
        wgi_.tick(now);
        output_.onTick(now);

        std::array<MotorOutput, GPXINPUT_MAX_CONTROLLERS> outputs{};
        {
            std::lock_guard lock(hapticsMutex_);
            haptics_.tick(now, outputs);
        }
        for (uint32_t controller = 0; controller < GPXINPUT_MAX_CONTROLLERS; ++controller) {
            output_.send(controller, outputs[controller]);
        }
        updateCapabilities();

        std::unique_lock lock(sleepMutex_);
        sleepCv_.wait_for(lock, period, [this] { return stopRequested_.load(); });
    }

    output_.panicStop();
    wgi_.shutdown();
    hid_.shutdown();
    input_.shutdown();
    GPX_LOG_INFO("工作线程已停止");
}

void Engine::updateCapabilities() {
    GpxInputCapabilities caps = output_.capabilities();
    std::lock_guard      lock(capabilitiesMutex_);
    capabilities_ = caps;
}

bool Engine::getState(uint32_t controller, GpxInputState* outState) const {
    return input_.getState(controller, outState);
}

int Engine::controllerCount() const {
    return input_.controllerCount();
}

bool Engine::setVibration(
    uint32_t controller,
    float    bodyLeft,
    float    bodyRight,
    float    triggerLeft,
    float    triggerRight
) {
    if (controller >= GPXINPUT_MAX_CONTROLLERS) {
        return false;
    }
    std::lock_guard lock(hapticsMutex_);
    haptics_.setBase(controller, bodyLeft, bodyRight, triggerLeft, triggerRight);
    return true;
}

bool Engine::playEffect(uint32_t controller, EffectParams const& params) {
    if (controller >= GPXINPUT_MAX_CONTROLLERS) {
        return false;
    }
    std::lock_guard lock(hapticsMutex_);
    return haptics_.fireEffect(controller, params, GetTickCount64());
}

bool Engine::stopVibration(uint32_t controller) {
    if (controller >= GPXINPUT_MAX_CONTROLLERS) {
        return false;
    }
    std::lock_guard lock(hapticsMutex_);
    haptics_.stop(controller);
    return true;
}

GpxInputCapabilities Engine::capabilities() const {
    std::lock_guard lock(capabilitiesMutex_);
    return capabilities_;
}

} // namespace gpxinput
