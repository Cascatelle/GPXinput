#include "Hid.h"

#include "Log.h"

#include <hidsdi.h>
#include <hidpi.h>
#include <setupapi.h>
#include <wchar.h>

#include <vector>

namespace gpxinput {
namespace {

constexpr uint64_t kRescanIntervalMs        = 2000;
constexpr DWORD    kMaxInterfaces           = 256;
constexpr uint16_t kUsagePageGenericDesktop = 0x01;
constexpr uint16_t kUsageJoystick           = 0x04;
constexpr uint16_t kUsageGamepad            = 0x05;

bool isBluetoothInstance(wchar_t const* instanceId, wchar_t const* path) {
    if (instanceId != nullptr && (wcsstr(instanceId, L"BTHENUM") != nullptr ||
                                  wcsstr(instanceId, L"BTHLEDEVICE") != nullptr)) {
        return true;
    }
    return path != nullptr && wcsstr(path, L"BTHENUM") != nullptr;
}

bool readCaps(HANDLE handle, HIDP_CAPS& caps) {
    PHIDP_PREPARSED_DATA preparsed = nullptr;
    if (!HidD_GetPreparsedData(handle, &preparsed)) {
        return false;
    }
    bool const ok = HidP_GetCaps(preparsed, &caps) == HIDP_STATUS_SUCCESS;
    HidD_FreePreparsedData(preparsed);
    return ok;
}

} // namespace

void HidOutput::setConfig(HidConfig const& config) {
    config_ = config;
}

bool HidOutput::vendorAllowed(uint16_t vid) const {
    if (config_.anyGamepad) {
        return true;
    }
    size_t const limit = config_.vendorIds.size() < 8 ? config_.vendorIds.size() : 8;
    for (size_t i = 0; i < limit; ++i) {
        if ((config_.vendorIds[i] & 0xFFFFu) == vid) {
            return true;
        }
    }
    return false;
}

bool HidOutput::probeReportId(HANDLE handle, uint8_t reportId) {
    BYTE report[kReportBytes] = {};
    report[0] = reportId;
    report[1] = kMotorMaskAll;
    report[6] = kContinuousOnTime;
    report[7] = kContinuousOffTime;
    report[8] = kRepeatForever;

    DWORD written = 0;
    return WriteFile(handle, report, kReportBytes, &written, nullptr) != FALSE;
}

int HidOutput::probeIoctl(HANDLE handle) {
    if (handle == nullptr || handle == INVALID_HANDLE_VALUE) {
        return 0;
    }
    BYTE  payload[7] = {};
    DWORD returned   = 0;
    if (DeviceIoControl(handle, kIoctlSteamSetState, payload, 7, nullptr, 0, &returned, nullptr)) {
        return 1;
    }
    if (DeviceIoControl(handle, kIoctlMicrosoftSetState, payload, 4, nullptr, 0, &returned, nullptr)) {
        return 2;
    }
    return 0;
}

void HidOutput::configureHidOutput(Device& device, bool reportFits) {
    uint8_t const first  = device.bluetooth ? 0x03 : 0x00;
    uint8_t const second = device.bluetooth ? 0x00 : 0x03;
    if (reportFits && probeReportId(device.handle, first)) {
        device.reportId = first;
        device.usable   = true;
        return;
    }
    if (reportFits && probeReportId(device.handle, second)) {
        device.reportId = second;
        device.usable   = true;
        return;
    }
    device.reportId = reportFits ? first : 0;
    device.usable   = false;
}

bool HidOutput::acceptDevice(uint16_t vendorId, uint16_t productId, bool bluetooth, bool gamepadUsage) const {
    if (bluetooth && !config_.allowBluetooth) {
        GPX_LOG_DEBUG("HID 跳过蓝牙手柄 VID=%04X PID=%04X（输出报告布局与有线不同）", vendorId, productId);
        return false;
    }
    return vendorAllowed(vendorId) || (config_.anyGamepad && gamepadUsage);
}

bool HidOutput::openOne(wchar_t const* path, wchar_t const* instanceId, Device& device) {
    HANDLE handle = CreateFileW(
        path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr
    );
    if (handle == INVALID_HANDLE_VALUE) {
        return false;
    }

    HIDD_ATTRIBUTES attributes{};
    attributes.Size = sizeof(attributes);
    if (!HidD_GetAttributes(handle, &attributes)) {
        CloseHandle(handle);
        return false;
    }
    HIDP_CAPS  caps{};
    bool const haveCaps     = readCaps(handle, caps);
    bool const bluetooth    = isBluetoothInstance(instanceId, path);
    bool const gamepadUsage = haveCaps && caps.UsagePage == kUsagePageGenericDesktop &&
                              (caps.Usage == kUsageGamepad || caps.Usage == kUsageJoystick);
    if (!acceptDevice(attributes.VendorID, attributes.ProductID, bluetooth, gamepadUsage)) {
        CloseHandle(handle);
        return false;
    }

    device = Device{};
    device.handle              = handle;
    device.vid                 = attributes.VendorID;
    device.pid                 = attributes.ProductID;
    device.bluetooth           = bluetooth;
    device.gamepadUsage        = gamepadUsage;
    device.trustedFormat       = attributes.VendorID == 0x045E;
    device.outputReportBytes   = haveCaps ? caps.OutputReportByteLength : 0;
    wcsncpy_s(device.path, kPathChars, path, _TRUNCATE);
    wcsncpy_s(device.instanceId, kPathChars, instanceId, _TRUNCATE);

    configureHidOutput(device, haveCaps && device.outputReportBytes >= kReportBytes);
    device.ioctlKind = probeIoctl(handle);
    if (device.ioctlKind == 0 && !device.usable) {
        closeDevice(device);
        return false;
    }
    if (device.usable) {
        device.writeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (device.writeEvent == nullptr) {
            device.usable = false;
        }
    }

    GPX_LOG_DEBUG(
        "HID 接口：VID=%04X PID=%04X %ls 报告ID=0x%02X 可写=%s IOCTL=%d",
        device.vid,
        device.pid,
        device.bluetooth ? L"蓝牙" : L"有线/2.4G",
        device.reportId,
        device.usable ? "是" : "否",
        device.ioctlKind
    );
    return device.usable || device.ioctlKind != 0;
}

void HidOutput::enumerate() {
    GUID hidGuid{};
    HidD_GetHidGuid(&hidGuid);
    HDEVINFO deviceInfo = SetupDiGetClassDevsW(
        &hidGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE
    );
    if (deviceInfo == INVALID_HANDLE_VALUE) {
        GPX_LOG_WARN("HID 枚举失败 (err=%lu)", GetLastError());
        return;
    }

    SP_DEVICE_INTERFACE_DATA interfaceData{};
    interfaceData.cbSize = sizeof(interfaceData);
    for (DWORD index = 0; index < kMaxInterfaces && count_ < kMaxDevices; ++index) {
        if (!SetupDiEnumDeviceInterfaces(deviceInfo, nullptr, &hidGuid, index, &interfaceData)) {
            break;
        }
        DWORD needed = 0;
        SetupDiGetDeviceInterfaceDetailW(deviceInfo, &interfaceData, nullptr, 0, &needed, nullptr);
        if (needed == 0) {
            continue;
        }
        std::vector<BYTE> buffer(needed);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buffer.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

        SP_DEVINFO_DATA deviceData{};
        deviceData.cbSize = sizeof(deviceData);
        if (!SetupDiGetDeviceInterfaceDetailW(deviceInfo, &interfaceData, detail, needed, nullptr, &deviceData)) {
            continue;
        }
        wchar_t instanceId[kPathChars] = {};
        SetupDiGetDeviceInstanceIdW(deviceInfo, &deviceData, instanceId, kPathChars, nullptr);

        Device device;
        if (openOne(detail->DevicePath, instanceId, device)) {
            devices_[static_cast<size_t>(count_++)] = device;
        }
    }
    SetupDiDestroyDeviceInfoList(deviceInfo);
}

void HidOutput::init() {
    closeAll();
    enumerate();

    if (count_ > 0) {
        int usableCount = 0;
        for (int i = 0; i < count_; ++i) {
            if (devices_[static_cast<size_t>(i)].usable) {
                ++usableCount;
            }
        }
        GPX_LOG_INFO("HID 输出接口：枚举到 %d 个（可写报告 %d 个，可用 IOCTL %d 个）",
                     count_, usableCount, ioctlCount());
        for (int i = 0; i < count_; ++i) {
            Device const& device = devices_[static_cast<size_t>(i)];
            GPX_LOG_INFO("HID [%d] VID=%04X PID=%04X %ls ReportID=0x%02X 可写=%s IOCTL=%d",
                         i, device.vid, device.pid,
                         device.bluetooth ? L"蓝牙" : L"有线/2.4G",
                         device.reportId, device.usable ? "是" : "否", device.ioctlKind);
        }
    } else if (!reportedEmpty_) {
        reportedEmpty_ = true;
        GPX_LOG_INFO("HID 输出接口：未发现可用设备（可能需要管理员权限，或手柄只暴露 XInput 接口）");
    }
}

void HidOutput::ensureScanned(uint64_t nowMs) {
    if (count_ > 0) {
        return;
    }
    if (hasScanned_ && nowMs >= lastScanMs_ && (nowMs - lastScanMs_) < kRescanIntervalMs) {
        return;
    }
    lastScanMs_ = nowMs;
    hasScanned_ = true;
    init();
}

void HidOutput::closeDevice(Device& device) {
    if (device.handle != INVALID_HANDLE_VALUE && device.handle != nullptr) {
        CloseHandle(device.handle);
    }
    if (device.writeEvent != nullptr) {
        CloseHandle(device.writeEvent);
    }
    device.handle     = INVALID_HANDLE_VALUE;
    device.writeEvent = nullptr;
    device.usable     = false;
    device.ioctlKind  = 0;
}

void HidOutput::closeAll() {
    for (int i = 0; i < count_; ++i) {
        closeDevice(devices_[static_cast<size_t>(i)]);
    }
    count_ = 0;
}

void HidOutput::shutdown() {
    closeAll();
    lastScanMs_    = 0;
    hasScanned_    = false;
    reportedEmpty_ = false;
}

} // namespace gpxinput
