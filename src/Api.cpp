#include "GpxInput/Api.h"

#include "Engine.h"
#include "Haptics.h"
#include "Registry.h"

#include <cmath>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace gpxinput::api {

std::mutex              g_engineMutex;
std::shared_ptr<Engine> g_engine;
thread_local std::string t_lastError;

constexpr int32_t kMinEffectDurationMs = 1;
constexpr int32_t kMaxEffectDurationMs = 5000;
constexpr float   kMinDecayPower       = 0.1f;
constexpr float   kMaxDecayPower       = 8.0f;

int32_t clampInt(int32_t value, int32_t low, int32_t high) {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

float clampFloat(float value, float low, float high) {
    if (std::isnan(value)) {
        return low;
    }
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

void setEngine(std::shared_ptr<Engine> engine) {
    std::lock_guard lock(g_engineMutex);
    g_engine = std::move(engine);
}

void clearEngine() {
    std::lock_guard lock(g_engineMutex);
    g_engine.reset();
}

std::shared_ptr<Engine> currentEngine() {
    std::lock_guard lock(g_engineMutex);
    return g_engine;
}

void setError(std::string message) {
    t_lastError = std::move(message);
}

void clearError() {
    t_lastError.clear();
}

bool requireController(uint32_t controller) {
    if (controller < GPXINPUT_MAX_CONTROLLERS) {
        return true;
    }
    setError("controller 越界：应为 0..3");
    return false;
}

} // namespace gpxinput::api

using namespace gpxinput;

extern "C" GPXINPUT_API uint32_t GPXINPUT_CALL GpxInput_GetApiVersion(void) {
    return GPXINPUT_API_VERSION;
}

extern "C" GPXINPUT_API int GPXINPUT_CALL GpxInput_GetState(uint32_t controller, GpxInputState* outState) {
    if (outState == nullptr) {
        api::setError("outState 不能为空");
        return 0;
    }
    std::memset(outState, 0, sizeof(*outState));
    if (!api::requireController(controller)) {
        return 0;
    }
    auto engine = api::currentEngine();
    if (!engine) {
        api::setError("GpxInput 未启用");
        return 0;
    }
    if (!engine->getState(controller, outState)) {
        api::setError("控制器 " + std::to_string(controller) + " 未连接");
        return 0;
    }
    api::clearError();
    return 1;
}

extern "C" GPXINPUT_API int GPXINPUT_CALL GpxInput_GetControllerCount(void) {
    auto engine = api::currentEngine();
    if (!engine) {
        api::setError("GpxInput 未启用");
        return 0;
    }
    api::clearError();
    return engine->controllerCount();
}

extern "C" GPXINPUT_API int GPXINPUT_CALL GpxInput_SetVibration(
    uint32_t controller,
    float    bodyLeft,
    float    bodyRight,
    float    triggerLeft,
    float    triggerRight
) {
    if (!api::requireController(controller)) {
        return 0;
    }
    auto engine = api::currentEngine();
    if (!engine) {
        api::setError("GpxInput 未启用");
        return 0;
    }
    if (!engine->setVibration(controller, clamp01(bodyLeft), clamp01(bodyRight), clamp01(triggerLeft), clamp01(triggerRight))) {
        api::setError("持续震动设置失败");
        return 0;
    }
    api::clearError();
    return 1;
}

extern "C" GPXINPUT_API int GPXINPUT_CALL GpxInput_PlayEffect(uint32_t controller, GpxInputEffect const* effect) {
    if (!api::requireController(controller)) {
        return 0;
    }
    if (effect == nullptr) {
        api::setError("effect 不能为空");
        return 0;
    }
    if (effect->structSize < sizeof(GpxInputEffect)) {
        api::setError("effect->structSize 小于头文件结构体大小");
        return 0;
    }
    if (effect->flags != 0) {
        api::setError("effect->flags 为保留字段，必须为 0");
        return 0;
    }
    if (effect->channels == 0 || (effect->channels & ~static_cast<uint32_t>(GPXINPUT_CH_ALL)) != 0) {
        api::setError("effect->channels 非法：应为 GPXINPUT_CH_* 的非零组合");
        return 0;
    }
    float const strength = clamp01(effect->strength);
    if (!(strength > 0.0f)) {
        api::setError("effect->strength 必须大于 0");
        return 0;
    }
    auto engine = api::currentEngine();
    if (!engine) {
        api::setError("GpxInput 未启用");
        return 0;
    }

    EffectParams params{};
    params.channels   = effect->channels;
    params.strength   = strength;
    params.durationMs = api::clampInt(effect->durationMs, api::kMinEffectDurationMs, api::kMaxEffectDurationMs);
    params.attackMs   = api::clampInt(effect->attackMs, 0, params.durationMs);
    params.decayPower = effect->decayPower > 0.0f ? effect->decayPower : Haptics::kDefaultDecayPower;
    params.decayPower = api::clampFloat(params.decayPower, api::kMinDecayPower, api::kMaxDecayPower);

    if (!engine->playEffect(controller, params)) {
        api::setError("效果提交失败");
        return 0;
    }
    api::clearError();
    return 1;
}

extern "C" GPXINPUT_API int GPXINPUT_CALL GpxInput_Pulse(
    uint32_t controller,
    uint32_t channels,
    float    strength,
    int32_t  durationMs
) {
    if (!api::requireController(controller)) {
        return 0;
    }
    GpxInputEffect effect{};
    effect.structSize = sizeof(GpxInputEffect);
    effect.channels   = channels;
    effect.strength   = strength;
    effect.durationMs = durationMs;
    effect.attackMs   = 0;
    effect.decayPower = Haptics::kDefaultDecayPower;
    effect.flags      = 0;
    return GpxInput_PlayEffect(controller, &effect);
}

extern "C" GPXINPUT_API int GPXINPUT_CALL GpxInput_StopVibration(uint32_t controller) {
    if (!api::requireController(controller)) {
        return 0;
    }
    auto engine = api::currentEngine();
    if (!engine) {
        api::setError("GpxInput 未启用");
        return 0;
    }
    if (!engine->stopVibration(controller)) {
        api::setError("停止震动失败");
        return 0;
    }
    api::clearError();
    return 1;
}

extern "C" GPXINPUT_API int GPXINPUT_CALL GpxInput_GetCapabilities(GpxInputCapabilities* outCapabilities) {
    if (outCapabilities == nullptr) {
        api::setError("outCapabilities 不能为空");
        return 0;
    }
    auto engine = api::currentEngine();
    if (!engine) {
        api::setError("GpxInput 未启用");
        return 0;
    }
    *outCapabilities = engine->capabilities();
    api::clearError();
    return 1;
}

extern "C" GPXINPUT_API char const* GPXINPUT_CALL GpxInput_GetLastError(void) {
    return api::t_lastError.c_str();
}

extern "C" GPXINPUT_API GpxInputApiV1 const* GPXINPUT_CALL GpxInput_GetApi(void) {
    static GpxInputApiV1 const kApi{
        static_cast<uint32_t>(sizeof(GpxInputApiV1)),
        GPXINPUT_API_VERSION,
        &GpxInput_GetState,
        &GpxInput_GetControllerCount,
        &GpxInput_SetVibration,
        &GpxInput_PlayEffect,
        &GpxInput_Pulse,
        &GpxInput_StopVibration,
        &GpxInput_GetCapabilities,
        &GpxInput_GetLastError,
    };
    return &kApi;
}
