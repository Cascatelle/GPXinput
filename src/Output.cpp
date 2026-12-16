#include "Output.h"

#include "Hid.h"
#include "Input.h"
#include "Log.h"
#include "Wgi.h"

namespace gpxinput {
namespace {

char const* channelName(int channel) {
    switch (channel) {
    case GPXINPUT_OUTPUT_XINPUT: return "XInput 体感双电机";
    case GPXINPUT_OUTPUT_WGI: return "Windows.Gaming.Input 四电机";
    case GPXINPUT_OUTPUT_HID: return "HID 9 字节输出报告";
    case GPXINPUT_OUTPUT_IOCTL: return "XInput 体感 + 驱动 IOCTL 扳机";
    default: return "无可用输出通道";
    }
}

} // namespace

OutputManager::OutputManager(Config const& config, InputPoller& input, WgiOutput& wgi, HidOutput& hid)
    : config_(config),
      input_(input),
      wgi_(wgi),
      hid_(hid) {}

bool OutputManager::channelSupportsTriggers(int channel) {
    return channel == GPXINPUT_OUTPUT_WGI || channel == GPXINPUT_OUTPUT_HID ||
           channel == GPXINPUT_OUTPUT_IOCTL;
}

int OutputManager::selectChannel() const {
    bool const canWgi    = wgi_.count() > 0;
    bool const canIoctl  = hid_.ioctlCount() > 0;
    bool const canHid    = hid_.count() > 0;
    bool const canXInput = input_.outputAvailable();

    switch (config_.output) {
    case OutputPreference::Wgi:
        if (canWgi) return GPXINPUT_OUTPUT_WGI;
        break;
    case OutputPreference::Hid:
        if (canHid) return GPXINPUT_OUTPUT_HID;
        break;
    case OutputPreference::Ioctl:
        if (canIoctl) return GPXINPUT_OUTPUT_IOCTL;
        break;
    case OutputPreference::XInput:
        if (canXInput) return GPXINPUT_OUTPUT_XINPUT;
        break;
    case OutputPreference::Auto:
        break;
    }

    if (canWgi) return GPXINPUT_OUTPUT_WGI;
    if (canIoctl) return GPXINPUT_OUTPUT_IOCTL;
    if (canHid) return GPXINPUT_OUTPUT_HID;
    if (canXInput) return GPXINPUT_OUTPUT_XINPUT;
    return GPXINPUT_OUTPUT_NONE;
}

void OutputManager::onTick(uint64_t nowMs) {
    if (config_.output == OutputPreference::Hid || config_.output == OutputPreference::Ioctl) {
        hid_.ensureScanned(nowMs);
    } else if (config_.output == OutputPreference::Auto && wgi_.count() == 0) {
        hid_.ensureScanned(nowMs);
    }

    int const channel = selectChannel();
    if (channel != channel_) {
        channel_         = channel;
        triggerChannels_ = channelSupportsTriggers(channel);
        if (triggerChannels_) {
            GPX_LOG_INFO("震动输出通道：%s（扳机独立驱动）", channelName(channel));
        } else {
            GPX_LOG_INFO(
                "震动输出通道：%s（扳机按 trigToBody=%.2f 折算进体感）",
                channelName(channel),
                static_cast<double>(config_.trigToBody)
            );
        }
    }
}

void OutputManager::applyXInput(uint32_t controller, MotorOutput const& output) {
    input_.setState(controller, output.bodyLeft, output.bodyRight);
}

void OutputManager::dispatch(uint32_t controller, MotorOutput const& output) {
    switch (channel_) {
    case GPXINPUT_OUTPUT_WGI: {
        bool const sent = wgi_.set(
            controller, output.bodyLeft, output.bodyRight, output.triggerLeft, output.triggerRight
        );
        // 参考 gpxinput-R2R 的 WGI 分支：四电机已由 WGI 一次写入，不能再补一次 XInputSetState，
        // 否则同一手柄的 XInput 写入可能把扳机通道覆盖/清零，表现为“体感正常、扳机不震”。
        if (!sent) {
            MotorOutput folded = output;
            foldTriggersToBody(folded, config_.trigToBody);
            applyXInput(controller, folded);
        }
        break;
    }
    case GPXINPUT_OUTPUT_HID: {
        if (!hid_.sendMapped(
                controller, output.bodyLeft, output.bodyRight, output.triggerLeft, output.triggerRight
            )) {
            MotorOutput folded = output;
            foldTriggersToBody(folded, config_.trigToBody);
            applyXInput(controller, folded);
        }
        break;
    }
    case GPXINPUT_OUTPUT_IOCTL: {
        applyXInput(controller, MotorOutput{output.bodyLeft, output.bodyRight, 0, 0});
        if (!hid_.sendIoctlAll(output.bodyLeft, output.bodyRight, output.triggerLeft, output.triggerRight)) {
            if (wgi_.count() > 0 &&
                wgi_.set(controller, output.bodyLeft, output.bodyRight, output.triggerLeft, output.triggerRight)) {
                break;
            }
            MotorOutput folded = output;
            foldTriggersToBody(folded, config_.trigToBody);
            applyXInput(controller, folded);
        }
        break;
    }
    case GPXINPUT_OUTPUT_XINPUT: {
        MotorOutput folded = output;
        foldTriggersToBody(folded, config_.trigToBody);
        applyXInput(controller, folded);
        break;
    }
    default:
        break;
    }
}

void OutputManager::send(uint32_t controller, MotorOutput const& output) {
    if (controller >= GPXINPUT_MAX_CONTROLLERS) {
        return;
    }
    bool const zero = isZero(output);
    if (zero && sentZero_[controller]) {
        return;
    }
    dispatch(controller, output);
    sentZero_[controller] = zero;
}

void OutputManager::panicStop() {
    for (uint32_t controller = 0; controller < GPXINPUT_MAX_CONTROLLERS; ++controller) {
        MotorOutput zero{};
        sentZero_[controller] = false;
        send(controller, zero);
        if (channel_ == GPXINPUT_OUTPUT_NONE) {
            applyXInput(controller, zero);
        }
    }
}

GpxInputCapabilities OutputManager::capabilities() const {
    GpxInputCapabilities caps{};
    caps.structSize       = sizeof(GpxInputCapabilities);
    caps.apiVersion       = GPXINPUT_API_VERSION;
    caps.controllerCount  = input_.controllerCount();
    caps.outputChannel    = channel_;
    caps.triggerChannels  = triggerChannels_ ? 1 : 0;
    caps.xinputAvailable  = input_.inputAvailable() ? 1 : 0;
    caps.wgiAvailable     = wgi_.count() > 0 ? 1 : 0;
    caps.hidAvailable     = hid_.count() > 0 ? 1 : 0;
    caps.ioctlAvailable   = hid_.ioctlCount() > 0 ? 1 : 0;
    return caps;
}

} // namespace gpxinput
