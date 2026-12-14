#include "Wgi.h"

#include "Log.h"

#include <windows.h>
#include <windows.foundation.collections.h>
#include <windows.gaming.input.h>
#include <roapi.h>
#include <winstring.h>

namespace gpxinput {
namespace {

using ABI::Windows::Foundation::Collections::IVectorView;
using ABI::Windows::Gaming::Input::Gamepad;
using ABI::Windows::Gaming::Input::GamepadVibration;
using ABI::Windows::Gaming::Input::IGamepad;
using ABI::Windows::Gaming::Input::IGamepadStatics;
using GamepadView = IVectorView<Gamepad*>;

constexpr uint64_t kRefreshAbsentMs  = 1000;
constexpr uint64_t kRefreshPresentMs = 5000;

double toUnit(uint8_t value) {
    return static_cast<double>(value) / 255.0;
}

} // namespace

void WgiOutput::start() {
    started_ = true;

    HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
        GPX_LOG_INFO("WGI 通道不可用：WinRT 初始化失败 hr=0x%08lX", static_cast<unsigned long>(hr));
        return;
    }
    initialized_ = SUCCEEDED(hr);

    HSTRING        classId   = nullptr;
    wchar_t const* className = RuntimeClass_Windows_Gaming_Input_Gamepad;
    hr = WindowsCreateString(
        className,
        static_cast<UINT32>(wcslen(className)),
        &classId
    );
    if (FAILED(hr) || classId == nullptr) {
        GPX_LOG_INFO("WGI 通道不可用：创建运行时类字符串失败 hr=0x%08lX", static_cast<unsigned long>(hr));
        return;
    }

    IGamepadStatics* statics = nullptr;
    hr = RoGetActivationFactory(classId, __uuidof(IGamepadStatics), reinterpret_cast<void**>(&statics));
    WindowsDeleteString(classId);
    if (FAILED(hr) || statics == nullptr) {
        GPX_LOG_INFO("WGI 通道不可用：取 Gamepad 工厂失败 hr=0x%08lX", static_cast<unsigned long>(hr));
        return;
    }

    statics_ = statics;
    GPX_LOG_INFO("WGI 通道可用（Windows.Gaming.Input GamepadVibration）");
}

void WgiOutput::tick(uint64_t nowMs) {
    if (!started_) {
        start();
    }
    if (statics_ == nullptr) {
        return;
    }
    uint64_t const interval = padCount_ > 0 ? kRefreshPresentMs : kRefreshAbsentMs;
    if (lastRefreshMs_ != 0 && nowMs >= lastRefreshMs_ && (nowMs - lastRefreshMs_) < interval) {
        return;
    }
    lastRefreshMs_ = nowMs;
    refresh();
}

void WgiOutput::refresh() {
    auto* statics = static_cast<IGamepadStatics*>(statics_);
    if (statics == nullptr) {
        return;
    }

    GamepadView* view = nullptr;
    HRESULT      hr   = statics->get_Gamepads(&view);
    if (FAILED(hr) || view == nullptr) {
        releasePads();
        return;
    }

    unsigned size = 0;
    view->get_Size(&size);

    int const oldCount = padCount_;
    releasePads();
    int newCount = 0;
    for (unsigned i = 0; i < size && newCount < static_cast<int>(kMaxPads); ++i) {
        IGamepad* pad = nullptr;
        if (SUCCEEDED(view->GetAt(i, &pad)) && pad != nullptr) {
            pads_[static_cast<size_t>(newCount++)] = pad;
        }
    }
    view->Release();
    padCount_ = newCount;

    if (newCount != oldCount) {
        GPX_LOG_INFO("WGI 手柄数量：%d -> %d", oldCount, newCount);
    }
}

void WgiOutput::releasePads() {
    for (auto& pad : pads_) {
        if (pad != nullptr) {
            static_cast<IGamepad*>(pad)->Release();
            pad = nullptr;
        }
    }
    padCount_ = 0;
}

bool WgiOutput::set(
    uint32_t controller,
    uint8_t  bodyLeft,
    uint8_t  bodyRight,
    uint8_t  triggerLeft,
    uint8_t  triggerRight
) {
    if (controller >= static_cast<uint32_t>(padCount_)) {
        return false;
    }
    auto* pad = static_cast<IGamepad*>(pads_[controller]);
    if (pad == nullptr) {
        return false;
    }

    GamepadVibration vibration{};
    vibration.LeftMotor    = toUnit(bodyLeft);
    vibration.RightMotor   = toUnit(bodyRight);
    vibration.LeftTrigger  = toUnit(triggerLeft);
    vibration.RightTrigger = toUnit(triggerRight);

    HRESULT hr = pad->put_Vibration(vibration);
    if (FAILED(hr)) {
        GPX_LOG_DEBUG("WGI put_Vibration 失败 hr=0x%08lX，准备重扫手柄", static_cast<unsigned long>(hr));
        releasePads();
        lastRefreshMs_ = 0;
        return false;
    }
    return true;
}

void WgiOutput::shutdown() {
    releasePads();
    if (statics_ != nullptr) {
        static_cast<IGamepadStatics*>(statics_)->Release();
        statics_ = nullptr;
    }
    if (initialized_) {
        RoUninitialize();
        initialized_ = false;
    }
}

} // namespace gpxinput
