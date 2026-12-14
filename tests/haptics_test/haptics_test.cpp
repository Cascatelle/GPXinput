#include "Haptics.h"

#include <array>
#include <cstdio>

namespace {

using namespace gpxinput;

int g_failures = 0;

void expectTrue(bool condition, char const* what) {
    if (!condition) {
        std::printf("[FAIL] %s\n", what);
        ++g_failures;
    } else {
        std::printf("[ OK ] %s\n", what);
    }
}

void expectByte(uint8_t actual, uint8_t expected, char const* what) {
    if (actual != expected) {
        std::printf("[FAIL] %s：期望 %u，实际 %u\n", what, expected, actual);
        ++g_failures;
    } else {
        std::printf("[ OK ] %s = %u\n", what, actual);
    }
}

std::array<MotorOutput, Haptics::kMaxControllers> tickAt(Haptics& haptics, uint64_t nowMs) {
    std::array<MotorOutput, Haptics::kMaxControllers> output{};
    haptics.tick(nowMs, output);
    return output;
}

} // namespace

int main() {
    {
        Haptics haptics;
        haptics.setBase(0, 0.5f, 0.25f, 1.0f, 0.0f);
        auto output = tickAt(haptics, 1000);
        expectByte(output[0].bodyLeft, 128, "持续输出 bodyLeft");
        expectByte(output[0].bodyRight, 64, "持续输出 bodyRight");
        expectByte(output[0].triggerLeft, 255, "持续输出 triggerLeft");
        expectByte(output[0].triggerRight, 0, "持续输出 triggerRight");
    }
    {
        Haptics haptics;
        EffectParams params{};
        params.channels   = 0x0F;
        params.strength   = 1.0f;
        params.durationMs = 100;
        params.attackMs   = 0;
        params.decayPower = 1.5f;
        expectTrue(haptics.fireEffect(0, params, 1000), "提交全通道脉冲");
        auto start = tickAt(haptics, 1000);
        expectByte(start[0].bodyLeft, 255, "脉冲起点 bodyLeft");
        expectByte(start[0].triggerRight, 255, "脉冲起点 triggerRight");
        auto half = tickAt(haptics, 1050);
        expectByte(half[0].bodyLeft, 90, "脉冲中点 (0.5^1.5)");
        haptics.tick(1100, start);
        expectByte(start[0].bodyLeft, 0, "脉冲结束后归零");
    }
    {
        Haptics haptics;
        EffectParams params{};
        params.channels   = Haptics::kChannelBodyLeft;
        params.strength   = 1.0f;
        params.durationMs = 100;
        params.attackMs   = 20;
        params.decayPower = 1.0f;
        haptics.fireEffect(0, params, 2000);
        auto start = tickAt(haptics, 2000);
        expectByte(start[0].bodyLeft, 0, "起振起点为 0");
        auto attack = tickAt(haptics, 2010);
        expectByte(attack[0].bodyLeft, 115, "起振中点 0.5 * 0.9");
        auto peak = tickAt(haptics, 2020);
        expectByte(peak[0].bodyLeft, 204, "起振结束 0.8 * 255");
        auto decay = tickAt(haptics, 2050);
        expectByte(decay[0].bodyLeft, 128, "衰减中点 0.5 * 255");
    }
    {
        Haptics haptics;
        haptics.setBase(0, 0.5f, 0.0f, 0.0f, 0.0f);
        EffectParams params{};
        params.channels   = Haptics::kChannelBodyLeft;
        params.strength   = 0.5f;
        params.durationMs = 100;
        params.attackMs   = 0;
        params.decayPower = 1.5f;
        haptics.fireEffect(0, params, 3000);
        auto output = tickAt(haptics, 3000);
        expectByte(output[0].bodyLeft, 255, "持续输出 + 脉冲叠加后夹紧");
        haptics.fireEffect(0, params, 3000);
        output = tickAt(haptics, 3000);
        expectByte(output[0].bodyLeft, 255, "多条脉冲叠加后夹紧");
    }
    {
        Haptics haptics;
        EffectParams params{};
        params.channels   = Haptics::kChannelTriggerRight;
        params.strength   = 1.0f;
        params.durationMs = 100;
        params.attackMs   = 0;
        params.decayPower = 0.0f; // <=0 使用默认 1.5
        haptics.fireEffect(0, params, 4000);
        auto output = tickAt(haptics, 4050);
        expectByte(output[0].triggerRight, 90, "decayPower<=0 用默认 1.5");
        expectByte(output[0].bodyLeft, 0, "未选通道保持 0");
        expectByte(output[0].triggerLeft, 0, "未选通道保持 0");
    }
    {
        MotorOutput folded{100, 50, 200, 100};
        foldTriggersToBody(folded, 0.5f);
        expectByte(folded.bodyLeft, 200, "扳机折算 bodyLeft");
        expectByte(folded.bodyRight, 100, "扳机折算 bodyRight");
        expectByte(folded.triggerLeft, 0, "折算后 triggerLeft 清零");
        expectByte(folded.triggerRight, 0, "折算后 triggerRight 清零");

        MotorOutput clamp{250, 0, 100, 0};
        foldTriggersToBody(clamp, 0.5f);
        expectByte(clamp.bodyLeft, 255, "扳机折算后夹紧");
    }
    {
        Haptics haptics;
        haptics.setBase(0, 1.0f, 1.0f, 1.0f, 1.0f);
        EffectParams params{};
        params.channels   = 0x0F;
        params.strength   = 1.0f;
        params.durationMs = 1000;
        haptics.fireEffect(0, params, 5000);
        haptics.stop(0);
        auto output = tickAt(haptics, 5000);
        expectTrue(isZero(output[0]), "stop 清空持续输出与效果");

        for (int i = 0; i < 12; ++i) {
            haptics.fireEffect(0, params, 6000 + static_cast<uint64_t>(i));
        }
        output = tickAt(haptics, 6000);
        expectByte(output[0].bodyLeft, 255, "效果槽位满后仍可提交");
    }
    {
        Haptics haptics;
        EffectParams params{};
        params.channels   = 0;
        params.strength   = 1.0f;
        params.durationMs = 100;
        expectTrue(!haptics.fireEffect(0, params, 7000), "channels=0 被拒绝");
        params.channels = 0x10;
        expectTrue(!haptics.fireEffect(0, params, 7000), "非法通道位被拒绝");
        params.channels = 1;
        params.strength = 0.0f;
        expectTrue(!haptics.fireEffect(0, params, 7000), "strength=0 被拒绝");
    }

    if (g_failures == 0) {
        std::printf("[PASS] GpxInput Haptics tests\n");
        return 0;
    }
    std::printf("[FAIL] %d 项失败\n", g_failures);
    return 1;
}
