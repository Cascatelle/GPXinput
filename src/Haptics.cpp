#include "Haptics.h"

#include <cmath>

namespace gpxinput {
namespace {

constexpr int32_t kMinEffectDurationMs = 1;
constexpr int32_t kMaxEffectDurationMs = 5000;
constexpr float   kMinDecayPower       = 0.1f;
constexpr float   kMaxDecayPower       = 8.0f;
constexpr uint32_t kAllChannels        = 0x0Fu;

} // namespace

uint8_t clampByte(float value) {
    if (!(value > 0.0f)) {
        return 0;
    }
    if (value >= 255.0f) {
        return 255;
    }
    return static_cast<uint8_t>(value + 0.5f);
}

float clamp01(float value) {
    if (!(value > 0.0f)) {
        return 0.0f;
    }
    if (value > 1.0f) {
        return 1.0f;
    }
    return value;
}

void foldTriggersToBody(MotorOutput& output, float factor) {
    if (!(factor > 0.0f)) {
        return;
    }
    float bodyLeft  = static_cast<float>(output.bodyLeft) + static_cast<float>(output.triggerLeft) * factor;
    float bodyRight = static_cast<float>(output.bodyRight) + static_cast<float>(output.triggerRight) * factor;
    output.bodyLeft     = clampByte(bodyLeft);
    output.bodyRight    = clampByte(bodyRight);
    output.triggerLeft  = 0;
    output.triggerRight = 0;
}

void Haptics::setBase(uint32_t controller, float bodyLeft, float bodyRight, float triggerLeft, float triggerRight) {
    if (controller >= kMaxControllers) {
        return;
    }
    auto& state  = controllers_[controller];
    state.base[0] = clamp01(bodyLeft);
    state.base[1] = clamp01(bodyRight);
    state.base[2] = clamp01(triggerLeft);
    state.base[3] = clamp01(triggerRight);
}

bool Haptics::fireEffect(uint32_t controller, EffectParams const& params, uint64_t nowMs) {
    if (controller >= kMaxControllers) {
        return false;
    }
    if (params.channels == 0 || (params.channels & ~kAllChannels) != 0) {
        return false;
    }
    float const strength = clamp01(params.strength);
    if (!(strength > 0.0f)) {
        return false;
    }

    int32_t duration = params.durationMs < kMinEffectDurationMs ? kMinEffectDurationMs : params.durationMs;
    if (duration > kMaxEffectDurationMs) {
        duration = kMaxEffectDurationMs;
    }
    int32_t attack = params.attackMs < 0 ? 0 : params.attackMs;
    if (attack > duration) {
        attack = duration;
    }
    float decay = params.decayPower > 0.0f ? params.decayPower : kDefaultDecayPower;
    if (decay < kMinDecayPower) {
        decay = kMinDecayPower;
    }
    if (decay > kMaxDecayPower) {
        decay = kMaxDecayPower;
    }

    auto&   state = controllers_[controller];
    Effect* slot  = nullptr;
    for (auto& effect : state.effects) {
        if (!effect.active) {
            slot = &effect;
            break;
        }
    }
    if (slot == nullptr) {
        slot = &state.effects[0];
        for (auto& effect : state.effects) {
            if (effect.startMs < slot->startMs) {
                slot = &effect;
            }
        }
    }

    slot->active     = true;
    slot->channels   = params.channels;
    slot->strength   = strength;
    slot->startMs    = nowMs;
    slot->durationMs = duration;
    slot->attackMs   = attack;
    slot->decayPower = decay;
    return true;
}

void Haptics::stop(uint32_t controller) {
    if (controller >= kMaxControllers) {
        return;
    }
    controllers_[controller] = ControllerState{};
}

void Haptics::stopAll() {
    for (auto& state : controllers_) {
        state = ControllerState{};
    }
}

bool Haptics::applyEffect(Effect& effect, uint64_t nowMs, std::array<float, 4>& sum) {
    uint64_t const elapsed = nowMs >= effect.startMs ? nowMs - effect.startMs : 0;
    if (elapsed >= static_cast<uint64_t>(effect.durationMs)) {
        return false;
    }

    float const t   = static_cast<float>(elapsed);
    float const x   = t / static_cast<float>(effect.durationMs);
    float       attack = 1.0f;
    if (effect.attackMs > 0 && t < static_cast<float>(effect.attackMs)) {
        attack = t / static_cast<float>(effect.attackMs);
    }
    float const envelope = attack * std::pow(1.0f - x, effect.decayPower) * effect.strength * 255.0f;
    for (uint32_t channel = 0; channel < 4; ++channel) {
        if (effect.channels & (1u << channel)) {
            sum[channel] += envelope;
        }
    }
    return true;
}

void Haptics::tick(uint64_t nowMs, std::array<MotorOutput, kMaxControllers>& output) {
    for (uint32_t controller = 0; controller < kMaxControllers; ++controller) {
        auto& state = controllers_[controller];
        std::array<float, 4> sum{
            state.base[0] * 255.0f,
            state.base[1] * 255.0f,
            state.base[2] * 255.0f,
            state.base[3] * 255.0f,
        };
        for (auto& effect : state.effects) {
            if (effect.active && !applyEffect(effect, nowMs, sum)) {
                effect.active = false;
            }
        }
        output[controller].bodyLeft     = clampByte(sum[0]);
        output[controller].bodyRight    = clampByte(sum[1]);
        output[controller].triggerLeft  = clampByte(sum[2]);
        output[controller].triggerRight = clampByte(sum[3]);
    }
}

} // namespace gpxinput
