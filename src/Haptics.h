#pragma once

#include <array>
#include <cstdint>

namespace gpxinput {

// 四个电机的输出字节值（0..255），顺序与 XInput/WGI 一致。
struct MotorOutput {
    uint8_t bodyLeft     = 0;
    uint8_t bodyRight    = 0;
    uint8_t triggerLeft  = 0;
    uint8_t triggerRight = 0;
};

inline bool operator==(MotorOutput const& lhs, MotorOutput const& rhs) {
    return lhs.bodyLeft == rhs.bodyLeft && lhs.bodyRight == rhs.bodyRight &&
           lhs.triggerLeft == rhs.triggerLeft && lhs.triggerRight == rhs.triggerRight;
}

inline bool operator!=(MotorOutput const& lhs, MotorOutput const& rhs) {
    return !(lhs == rhs);
}

inline bool isZero(MotorOutput const& output) {
    return output.bodyLeft == 0 && output.bodyRight == 0 &&
           output.triggerLeft == 0 && output.triggerRight == 0;
}

// 单次效果参数（已经过 API 边界校验/夹紧）。
struct EffectParams {
    uint32_t channels    = 0;    // 0x0F 位掩码：1=左体感 2=右体感 4=左扳机 8=右扳机
    float    strength    = 0.0f; // 0..1
    int32_t  durationMs  = 0;    // 毫秒
    int32_t  attackMs    = 0;    // 毫秒
    float    decayPower  = 1.5f; // 包络 (1-x)^decayPower
};

// 心跳式震动合成器：持续输出 + 多个叠加的一次性包络效果。
// 纯逻辑、无锁、不分配内存；由调用方负责加锁与提供单调毫秒时钟。
class Haptics {
public:
    static constexpr uint32_t kMaxControllers  = 4;
    static constexpr uint32_t kMaxEffects      = 8;
    static constexpr float    kDefaultDecayPower = 1.5f;

    static constexpr uint32_t kChannelBodyLeft     = 1u << 0;
    static constexpr uint32_t kChannelBodyRight    = 1u << 1;
    static constexpr uint32_t kChannelTriggerLeft  = 1u << 2;
    static constexpr uint32_t kChannelTriggerRight = 1u << 3;

    void setBase(uint32_t controller, float bodyLeft, float bodyRight, float triggerLeft, float triggerRight);

    // 提交一次效果；槽位满时替换最早的那条。参数非法返回 false。
    bool fireEffect(uint32_t controller, EffectParams const& params, uint64_t nowMs);

    void stop(uint32_t controller);
    void stopAll();

    // 计算 nowMs 时刻各控制器的输出（0..255）。
    void tick(uint64_t nowMs, std::array<MotorOutput, kMaxControllers>& output);

private:
    struct Effect {
        bool     active     = false;
        uint32_t channels   = 0;
        float    strength   = 0.0f;
        uint64_t startMs    = 0;
        int32_t  durationMs = 0;
        int32_t  attackMs   = 0;
        float    decayPower = kDefaultDecayPower;
    };

    struct ControllerState {
        std::array<float, 4>           base{};
        std::array<Effect, kMaxEffects> effects{};
    };

    static bool applyEffect(Effect& effect, uint64_t nowMs, std::array<float, 4>& sum);

    std::array<ControllerState, kMaxControllers> controllers_{};
};

// 没有四电机通道时，把扳机内容按比例折算进同侧体感，并清零扳机通道。
void foldTriggersToBody(MotorOutput& output, float factor);

uint8_t clampByte(float value);
float   clamp01(float value);

} // namespace gpxinput
