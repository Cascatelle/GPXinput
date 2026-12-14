#include "Config.h"
#include "Hid.h"
#include "Input.h"
#include "Log.h"
#include "Output.h"
#include "Wgi.h"

#include <cstdio>
#include <string_view>

namespace {

void printCapabilities(GpxInputCapabilities const& caps) {
    std::printf(
        "[probe] controllers=%d channel=%d triggers=%d xinput=%d wgi=%d hid=%d ioctl=%d\n",
        caps.controllerCount,
        caps.outputChannel,
        caps.triggerChannels,
        caps.xinputAvailable,
        caps.wgiAvailable,
        caps.hidAvailable,
        caps.ioctlAvailable
    );
}

} // namespace

int main() {
    gpxinput::log::setSink([](gpxinput::log::Level level, std::string_view message) {
        char const* name = "INFO";
        switch (level) {
        case gpxinput::log::Level::Error: name = "ERROR"; break;
        case gpxinput::log::Level::Warn:  name = "WARN";  break;
        case gpxinput::log::Level::Info:  name = "INFO";  break;
        case gpxinput::log::Level::Debug: name = "DEBUG"; break;
        }
        std::printf("[probe][%s] %.*s\n", name, static_cast<int>(message.size()), message.data());
    });

    gpxinput::Config config;
    gpxinput::InputPoller input;
    input.init();
    uint64_t now = GetTickCount64();
    input.poll(now);

    gpxinput::WgiOutput wgi;
    wgi.tick(now);
    gpxinput::HidOutput hid;
    hid.setConfig(config.hid);
    gpxinput::OutputManager output(config, input, wgi, hid);
    output.onTick(now);

    auto caps = output.capabilities();
    printCapabilities(caps);
    bool ok = caps.structSize == sizeof(GpxInputCapabilities) &&
              caps.apiVersion == GPXINPUT_API_VERSION &&
              caps.outputChannel == output.channel();

    // 只走零输出路径：避免测试时给真实手柄来一下；通道写出逻辑由 haptics/编译期覆盖。
    output.panicStop();

    wgi.shutdown();
    hid.shutdown();
    input.shutdown();

    std::printf(ok ? "[PASS] GpxInput runtime probe\n" : "[FAIL] GpxInput runtime probe\n");
    return ok ? 0 : 1;
}
