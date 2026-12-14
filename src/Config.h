#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace ll::io {
class Logger;
}

namespace gpxinput {

enum class OutputPreference {
    Auto   = 0, // WGI > IOCTL > HID > XInput
    Wgi    = 1,
    Hid    = 2,
    Ioctl  = 3,
    XInput = 4,
};

struct HidConfig {
    std::vector<uint32_t> vendorIds{0x045E};
    bool                  anyGamepad     = false;
    bool                  allowBluetooth = false;
    bool                  pulseMode      = false;
};

struct Config {
    int              version     = 1;
    bool             enabled     = true;
    int              logLevel    = 3;                      // ll::io::LogLevel::Info
    int              pollHz      = 125;                    // 30..250
    OutputPreference output      = OutputPreference::Auto; // 输出通道偏好
    float            trigToBody  = 0.45f;                  // 0..1：扳机折算进体感的比例
    HidConfig        hid;
};

Config      loadConfig(std::filesystem::path const& modDir, ll::io::Logger& logger);
char const* outputPreferenceName(OutputPreference preference);

} // namespace gpxinput
