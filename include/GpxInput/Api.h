#pragma once

// GpxInput 客户端模组 C ABI：手柄输入读取 + 四电机震动反馈。
//
// 同进程内的其它客户端模组可以：
//   1) 链接 GpxInput.lib 后直接包含本头文件；
//   2) LoadLibrary("GpxInput.dll") + GetProcAddress("GpxInput_GetApi")；
//   3) 在 manifest.json 的 dependencies 中声明 { "name": "GpxInput" }，由 LL 保证加载顺序。
//
// 线程约定：
//   * 所有 API 可以从任意线程调用；内部加锁，震动由工作线程异步输出。
//   * GetState 返回最近一次轮询快照（默认 125Hz，延迟约 8ms），不会阻塞游戏线程。
//   * 返回 1 表示成功/已受理，0 表示失败；原因见 GpxInput_GetLastError（线程局部）。
//   * 输入与震动均使用 XInput 语义：扳机 0..255，摇杆 -32768..32767。

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GPXINPUT_API_VERSION 1u
#define GPXINPUT_MAX_CONTROLLERS 4u

#if defined(_WIN32)
#    if defined(GPXINPUT_BUILD)
#        define GPXINPUT_API __declspec(dllexport)
#    else
#        define GPXINPUT_API __declspec(dllimport)
#    endif
#    define GPXINPUT_CALL __cdecl
#else
#    define GPXINPUT_API
#    define GPXINPUT_CALL
#endif

// XInput 按钮位掩码，数值与 XINPUT_GAMEPAD_* 一致。
typedef enum GpxInputButton {
    GPXINPUT_BTN_DPAD_UP        = 0x0001,
    GPXINPUT_BTN_DPAD_DOWN      = 0x0002,
    GPXINPUT_BTN_DPAD_LEFT      = 0x0004,
    GPXINPUT_BTN_DPAD_RIGHT     = 0x0008,
    GPXINPUT_BTN_START          = 0x0010,
    GPXINPUT_BTN_BACK           = 0x0020,
    GPXINPUT_BTN_LEFT_THUMB     = 0x0040,
    GPXINPUT_BTN_RIGHT_THUMB    = 0x0080,
    GPXINPUT_BTN_LEFT_SHOULDER  = 0x0100,
    GPXINPUT_BTN_RIGHT_SHOULDER = 0x0200,
    GPXINPUT_BTN_GUIDE          = 0x0400,
    GPXINPUT_BTN_A              = 0x1000,
    GPXINPUT_BTN_B              = 0x2000,
    GPXINPUT_BTN_X              = 0x4000,
    GPXINPUT_BTN_Y              = 0x8000
} GpxInputButton;

// 震动通道位掩码，可组合。
typedef enum GpxInputChannel {
    GPXINPUT_CH_BODY_LEFT     = 1u << 0,
    GPXINPUT_CH_BODY_RIGHT    = 1u << 1,
    GPXINPUT_CH_TRIGGER_LEFT  = 1u << 2,
    GPXINPUT_CH_TRIGGER_RIGHT = 1u << 3,
    GPXINPUT_CH_BODY          = GPXINPUT_CH_BODY_LEFT | GPXINPUT_CH_BODY_RIGHT,
    GPXINPUT_CH_TRIGGERS      = GPXINPUT_CH_TRIGGER_LEFT | GPXINPUT_CH_TRIGGER_RIGHT,
    GPXINPUT_CH_ALL           = 0x0Fu
} GpxInputChannel;

// 当前实际使用的震动输出通道。
typedef enum GpxInputOutputChannel {
    GPXINPUT_OUTPUT_NONE   = 0, // 没有任何输出通道
    GPXINPUT_OUTPUT_XINPUT = 1, // 仅 XInput 体感双电机；扳机按 trigToBody 折算进同侧体感
    GPXINPUT_OUTPUT_WGI    = 2, // Windows.Gaming.Input，四电机（无需管理员权限）
    GPXINPUT_OUTPUT_HID    = 3, // HID 9 字节原始输出报告，四电机
    GPXINPUT_OUTPUT_IOCTL  = 4  // XInput 体感 + 驱动 IOCTL 扳机
} GpxInputOutputChannel;

typedef struct GpxInputState {
    uint32_t connected;    // 1 = 已连接；0 = 未连接（其余字段为 0）
    uint32_t packetNumber; // XInput dwPacketNumber，状态变化时递增
    uint32_t buttons;      // GpxInputButton 位掩码
    uint8_t  leftTrigger;  // 0..255
    uint8_t  rightTrigger; // 0..255
    int16_t  thumbLX;      // -32768..32767
    int16_t  thumbLY;
    int16_t  thumbRX;
    int16_t  thumbRY;
    uint64_t timestampMs; // 本快照的轮询时刻（GetTickCount64，毫秒）
} GpxInputState;

// 单次震动效果，叠加在 SetVibration 的持续输出之上。
// 调用前必须令 structSize = sizeof(GpxInputEffect)。
typedef struct GpxInputEffect {
    uint32_t structSize;
    uint32_t channels;   // GpxInputChannel 位掩码，不能为 0
    float    strength;   // 0..1，必须 > 0（>1 自动夹到 1）
    int32_t  durationMs; // 1..5000，越界自动夹紧
    int32_t  attackMs;   // 0..durationMs；0 = 立即到峰值
    float    decayPower; // 包络 (1-x)^decayPower；<=0 用默认 1.5，夹在 0.1..8
    uint32_t flags;      // 保留，必须为 0
} GpxInputEffect;

// 能力快照。调用前先清零（memset 0），本函数会写入 structSize/apiVersion。
typedef struct GpxInputCapabilities {
    uint32_t structSize;
    uint32_t apiVersion;
    int32_t  controllerCount; // 当前已连接的手柄数
    int32_t  outputChannel;   // GpxInputOutputChannel
    int32_t  triggerChannels; // 1 = 扳机可独立驱动；0 = 扳机折算进体感
    int32_t  xinputAvailable;
    int32_t  wgiAvailable;
    int32_t  hidAvailable;
    int32_t  ioctlAvailable;
} GpxInputCapabilities;

typedef struct GpxInputApiV1 {
    uint32_t structSize; // sizeof(GpxInputApiV1)
    uint32_t apiVersion; // GPXINPUT_API_VERSION

    // 读取控制器最近一次轮询快照；未连接时 state 清零并返回 0。
    int (GPXINPUT_CALL* getState)(uint32_t controller, GpxInputState* outState);

    // 当前已连接的手柄数量（0..4）。
    int (GPXINPUT_CALL* getControllerCount)(void);

    // 设置持续震动（0..1，自动夹紧）；四个值为 0 等价于停止持续输出。
    int (GPXINPUT_CALL* setVibration)(
        uint32_t controller,
        float    bodyLeft,
        float    bodyRight,
        float    triggerLeft,
        float    triggerRight
    );

    // 触发一次带包络的震动效果，叠加在持续输出上。
    int (GPXINPUT_CALL* playEffect)(uint32_t controller, GpxInputEffect const* effect);

    // 快捷脉冲：attackMs=0、decayPower=1.5。
    int (GPXINPUT_CALL* pulse)(uint32_t controller, uint32_t channels, float strength, int32_t durationMs);

    // 清空该控制器的持续输出和所有未结束效果，并在下一拍发送全零。
    int (GPXINPUT_CALL* stopVibration)(uint32_t controller);

    // 读取能力快照；GpxInput 未启用时返回 0。
    int (GPXINPUT_CALL* getCapabilities)(GpxInputCapabilities* outCapabilities);

    // 最近一次失败原因（线程局部；指针在下一次调用前有效）。
    char const* (GPXINPUT_CALL* getLastError)(void);
} GpxInputApiV1;

GPXINPUT_API uint32_t GPXINPUT_CALL GpxInput_GetApiVersion(void);

// 推荐入口：拿到函数表，按 structSize/apiVersion 做兼容判断。
GPXINPUT_API GpxInputApiV1 const* GPXINPUT_CALL GpxInput_GetApi(void);

GPXINPUT_API int GPXINPUT_CALL GpxInput_GetState(uint32_t controller, GpxInputState* outState);

GPXINPUT_API int GPXINPUT_CALL GpxInput_GetControllerCount(void);

GPXINPUT_API int GPXINPUT_CALL GpxInput_SetVibration(
    uint32_t controller,
    float    bodyLeft,
    float    bodyRight,
    float    triggerLeft,
    float    triggerRight
);

GPXINPUT_API int GPXINPUT_CALL GpxInput_PlayEffect(uint32_t controller, GpxInputEffect const* effect);

GPXINPUT_API int GPXINPUT_CALL GpxInput_Pulse(
    uint32_t controller,
    uint32_t channels,
    float    strength,
    int32_t  durationMs
);

GPXINPUT_API int GPXINPUT_CALL GpxInput_StopVibration(uint32_t controller);

GPXINPUT_API int GPXINPUT_CALL GpxInput_GetCapabilities(GpxInputCapabilities* outCapabilities);

GPXINPUT_API char const* GPXINPUT_CALL GpxInput_GetLastError(void);

#ifdef __cplusplus
} // extern "C"
#endif
