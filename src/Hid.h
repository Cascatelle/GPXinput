#pragma once

#include <array>
#include <cstdint>

#include <windows.h>

#include "Config.h"

namespace gpxinput {

// Xbox 手柄 HID 输出报告 / 驱动 IOCTL 通道（从 gpxinput 的 gp_hid 精简移植）。
// 所有方法都必须由同一个工作线程调用。
class HidOutput {
public:
    static constexpr int    kMaxDevices = 16;
    static constexpr size_t kPathChars  = 512;

    void setConfig(HidConfig const& config);
    void init();
    void ensureScanned(uint64_t nowMs);
    void shutdown();

    int  count() const { return count_; }
    int  ioctlCount() const;

    bool sendMapped(
        uint32_t controller,
        uint8_t  bodyLeft,
        uint8_t  bodyRight,
        uint8_t  triggerLeft,
        uint8_t  triggerRight
    );
    bool sendIoctlAll(uint8_t bodyLeft, uint8_t bodyRight, uint8_t triggerLeft, uint8_t triggerRight);

private:
    // Xbox 协议常量（详见 gpxinput 的《驱动层振动控制文档》）。
    static constexpr DWORD   kIoctlSteamSetState     = 0x002AAC08; // Steam 7 字节四电机
    static constexpr DWORD   kIoctlMicrosoftSetState = 0x8000A010; // 微软 4 字节体感
    static constexpr int     kReportBytes            = 9;
    static constexpr uint8_t kMotorMaskAll           = 0x0F;
    static constexpr uint8_t kPulseOnTime            = 128;
    static constexpr uint8_t kPulseOffTime           = 128;
    static constexpr uint8_t kContinuousOnTime       = 255;
    static constexpr uint8_t kContinuousOffTime      = 0;
    static constexpr uint8_t kRepeatForever          = 255;

    struct Device {
        HANDLE  handle                 = INVALID_HANDLE_VALUE;
        HANDLE  writeEvent             = nullptr;
        wchar_t path[kPathChars]       = {};
        wchar_t instanceId[kPathChars] = {};
        uint16_t vid                   = 0;
        uint16_t pid                   = 0;
        uint8_t  reportId              = 0;
        bool     bluetooth             = false;
        int      outputReportBytes     = 0;
        bool     usable                = false;
        bool     gamepadUsage          = false;
        bool     trustedFormat         = false;
        int      ioctlKind             = 0; // 0=不可用 1=Steam 7 字节四电机 2=微软 4 字节体感
    };

    void closeAll();
    void closeDevice(Device& device);
    void enumerate();
    bool openOne(wchar_t const* path, wchar_t const* instanceId, Device& device);
    bool acceptDevice(uint16_t vendorId, uint16_t productId, bool bluetooth, bool gamepadUsage) const;
    void configureHidOutput(Device& device, bool reportFits);
    bool probeReportId(HANDLE handle, uint8_t reportId);
    int  probeIoctl(HANDLE handle);
    bool vendorAllowed(uint16_t vid) const;
    bool sendDevice(Device& device, uint8_t bodyLeft, uint8_t bodyRight, uint8_t triggerLeft, uint8_t triggerRight);
    bool sendIoctl(Device& device, uint8_t bodyLeft, uint8_t bodyRight, uint8_t triggerLeft, uint8_t triggerRight);

    std::array<Device, kMaxDevices> devices_{};
    int       count_         = 0;
    HidConfig config_;
    uint64_t  lastScanMs_    = 0;
    bool      hasScanned_    = false;
    bool      reportedEmpty_ = false;
};

} // namespace gpxinput
