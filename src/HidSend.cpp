#include "Hid.h"

#include "Log.h"

namespace gpxinput {

int HidOutput::ioctlCount() const {
    int total = 0;
    for (int i = 0; i < count_; ++i) {
        if (devices_[static_cast<size_t>(i)].ioctlKind != 0) {
            ++total;
        }
    }
    return total;
}

bool HidOutput::sendDevice(
    Device& device,
    uint8_t bodyLeft,
    uint8_t bodyRight,
    uint8_t triggerLeft,
    uint8_t triggerRight
) {
    if (!device.usable || device.handle == INVALID_HANDLE_VALUE || device.writeEvent == nullptr) {
        return false;
    }

    bool const pulse = config_.pulseMode;
    BYTE report[kReportBytes] = {};
    report[0] = device.reportId;
    report[1] = kMotorMaskAll;
    report[2] = triggerLeft;
    report[3] = triggerRight;
    report[4] = bodyLeft;
    report[5] = bodyRight;
    report[6] = pulse ? kPulseOnTime : kContinuousOnTime;
    report[7] = pulse ? kPulseOffTime : kContinuousOffTime;
    report[8] = kRepeatForever;

    ResetEvent(device.writeEvent);
    OVERLAPPED overlapped{};
    overlapped.hEvent = device.writeEvent;
    DWORD written     = 0;
    BOOL  ok          = WriteFile(device.handle, report, kReportBytes, &written, &overlapped);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        ok = GetOverlappedResult(device.handle, &overlapped, &written, TRUE);
    }
    if (!ok) {
        GPX_LOG_DEBUG("HID 写报告失败 (err=%lu)，关闭该设备稍后重扫", GetLastError());
        closeDevice(device);
        return false;
    }
    return true;
}

bool HidOutput::sendMapped(
    uint32_t controller,
    uint8_t  bodyLeft,
    uint8_t  bodyRight,
    uint8_t  triggerLeft,
    uint8_t  triggerRight
) {
    if (count_ == 0) {
        return false;
    }
    int index = static_cast<int>(controller % static_cast<uint32_t>(count_));
    if (sendDevice(devices_[static_cast<size_t>(index)], bodyLeft, bodyRight, triggerLeft, triggerRight)) {
        return true;
    }

    init();
    if (count_ == 0) {
        return false;
    }
    index = static_cast<int>(controller % static_cast<uint32_t>(count_));
    return sendDevice(devices_[static_cast<size_t>(index)], bodyLeft, bodyRight, triggerLeft, triggerRight);
}

bool HidOutput::sendIoctl(
    Device& device,
    uint8_t bodyLeft,
    uint8_t bodyRight,
    uint8_t triggerLeft,
    uint8_t triggerRight
) {
    if (device.ioctlKind == 0 || device.handle == INVALID_HANDLE_VALUE) {
        return false;
    }

    bool const pulse = config_.pulseMode;
    DWORD returned   = 0;
    BOOL  ok         = FALSE;
    if (device.ioctlKind == 1) {
        BYTE payload[7] = {
            triggerLeft,
            triggerRight,
            bodyLeft,
            bodyRight,
            static_cast<BYTE>(pulse ? kPulseOnTime : kContinuousOnTime),
            static_cast<BYTE>(pulse ? kPulseOffTime : kContinuousOffTime),
            kRepeatForever,
        };
        ok = DeviceIoControl(
            device.handle, kIoctlSteamSetState, payload, sizeof(payload), nullptr, 0, &returned, nullptr
        );
    } else {
        BYTE payload[4] = {0, 0, bodyLeft, bodyRight};
        ok = DeviceIoControl(
            device.handle, kIoctlMicrosoftSetState, payload, sizeof(payload), nullptr, 0, &returned, nullptr
        );
    }
    if (!ok) {
        GPX_LOG_DEBUG("HID IOCTL 写震动失败 (err=%lu)，该设备改用其它通道", GetLastError());
        device.ioctlKind = 0;
        return false;
    }
    return true;
}

bool HidOutput::sendIoctlAll(
    uint8_t bodyLeft,
    uint8_t bodyRight,
    uint8_t triggerLeft,
    uint8_t triggerRight
) {
    for (int i = 0; i < count_; ++i) {
        Device& device = devices_[static_cast<size_t>(i)];
        if (device.ioctlKind == 0) {
            continue;
        }
        if (sendIoctl(device, bodyLeft, bodyRight, triggerLeft, triggerRight)) {
            return true;
        }
    }
    return false;
}

} // namespace gpxinput
