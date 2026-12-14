#include "Config.h"

#include "ll/api/io/Logger.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>

namespace gpxinput {
namespace {

constexpr char const* kConfigFileName   = "config.json";
constexpr int         kMinPollHz        = 30;
constexpr int         kMaxPollHz        = 250;
constexpr int         kMinLogLevel      = -1;
constexpr int         kMaxLogLevel      = 5;
constexpr size_t      kMaxHidVendorIds  = 8;

std::string toLower(std::string text) {
    for (char& ch : text) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return text;
}

OutputPreference parseOutputPreference(std::string const& text, OutputPreference fallback) {
    std::string const lowered = toLower(text);
    if (lowered == "auto") return OutputPreference::Auto;
    if (lowered == "wgi") return OutputPreference::Wgi;
    if (lowered == "hid") return OutputPreference::Hid;
    if (lowered == "ioctl") return OutputPreference::Ioctl;
    if (lowered == "xinput") return OutputPreference::XInput;
    return fallback;
}

void writeConfig(std::filesystem::path const& path, Config const& config, ll::io::Logger& logger) {
    nlohmann::ordered_json json;
    json["version"]     = config.version;
    json["enabled"]     = config.enabled;
    json["logLevel"]    = config.logLevel;
    json["pollHz"]      = config.pollHz;
    json["output"]      = outputPreferenceName(config.output);
    json["trigToBody"]  = config.trigToBody;

    nlohmann::ordered_json hid;
    hid["vendorIds"]      = nlohmann::ordered_json::array();
    for (uint32_t vendorId : config.hid.vendorIds) {
        hid["vendorIds"].push_back(vendorId);
    }
    hid["anyGamepad"]     = config.hid.anyGamepad;
    hid["allowBluetooth"] = config.hid.allowBluetooth;
    hid["pulseMode"]      = config.hid.pulseMode;
    json["hid"]           = std::move(hid);

    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) {
        logger.warn("无法写入默认配置：{}", path.string());
        return;
    }
    output << json.dump(4) << '\n';
    if (!output) {
        logger.warn("默认配置写入不完整：{}", path.string());
    }
}

HidConfig parseHid(nlohmann::json const& json, ll::io::Logger& logger) {
    HidConfig hid;
    if (json.contains("vendorIds") && json["vendorIds"].is_array()) {
        std::vector<uint32_t> ids;
        for (auto const& item : json["vendorIds"]) {
            if (!item.is_number_unsigned() && !item.is_number_integer()) {
                continue;
            }
            long long value = item.get<long long>();
            if (value < 0 || value > 0xFFFF) {
                logger.warn("hid.vendorIds 中的 {} 不是 16 位 VID，已跳过", value);
                continue;
            }
            ids.push_back(static_cast<uint32_t>(value));
            if (ids.size() >= kMaxHidVendorIds) {
                break;
            }
        }
        if (!ids.empty()) {
            hid.vendorIds = std::move(ids);
        }
    }
    hid.anyGamepad     = json.value("anyGamepad", hid.anyGamepad);
    hid.allowBluetooth = json.value("allowBluetooth", hid.allowBluetooth);
    hid.pulseMode      = json.value("pulseMode", hid.pulseMode);
    return hid;
}

void validateConfig(Config& config, ll::io::Logger& logger) {
    if (config.pollHz < kMinPollHz || config.pollHz > kMaxPollHz) {
        logger.warn("pollHz={} 越界（{}..{}），恢复 125", config.pollHz, kMinPollHz, kMaxPollHz);
        config.pollHz = 125;
    }
    if (config.logLevel < kMinLogLevel || config.logLevel > kMaxLogLevel) {
        logger.warn("logLevel={} 越界（{}..{}），恢复 Info(3)", config.logLevel, kMinLogLevel, kMaxLogLevel);
        config.logLevel = 3;
    }
    if (config.trigToBody < 0.0f || config.trigToBody > 1.0f) {
        logger.warn("trigToBody={} 越界（0..1），恢复 0.45", config.trigToBody);
        config.trigToBody = 0.45f;
    }
}

} // namespace

char const* outputPreferenceName(OutputPreference preference) {
    switch (preference) {
    case OutputPreference::Auto: return "auto";
    case OutputPreference::Wgi: return "wgi";
    case OutputPreference::Hid: return "hid";
    case OutputPreference::Ioctl: return "ioctl";
    case OutputPreference::XInput: return "xinput";
    }
    return "auto";
}

Config loadConfig(std::filesystem::path const& modDir, ll::io::Logger& logger) {
    Config config{};
    auto   path = modDir / kConfigFileName;

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        writeConfig(path, config, logger);
        logger.info("已生成默认配置：{}", path.string());
        return config;
    }

    std::ifstream input(path, std::ios::binary);
    if (!input) {
        logger.warn("配置文件无法读取，使用默认值：{}", path.string());
        return config;
    }

    bool needsRewrite = false;
    try {
        auto json     = nlohmann::json::parse(input, nullptr, true, true);
        int  version  = json.value("version", 0);
        needsRewrite  = version < config.version;
        config.enabled    = json.value("enabled", config.enabled);
        config.logLevel   = json.value("logLevel", config.logLevel);
        config.pollHz     = json.value("pollHz", config.pollHz);
        config.trigToBody = json.value("trigToBody", config.trigToBody);
        if (json.contains("output") && json["output"].is_string()) {
            std::string const text = json["output"].get<std::string>();
            OutputPreference parsed = parseOutputPreference(text, config.output);
            if (parsed == config.output && toLower(text) != outputPreferenceName(config.output)) {
                logger.warn("未知的 output=\"{}\"，使用 auto", text);
                parsed = OutputPreference::Auto;
            }
            config.output = parsed;
        }
        if (json.contains("hid") && json["hid"].is_object()) {
            config.hid = parseHid(json["hid"], logger);
        }
    } catch (std::exception const& error) {
        logger.warn("配置解析失败，使用默认值：{}（{}）", path.string(), error.what());
        return config;
    }

    validateConfig(config, logger);
    if (needsRewrite) {
        writeConfig(path, config, logger);
        logger.info("已升级配置到 version {}：{}", config.version, path.string());
    }
    return config;
}

} // namespace gpxinput
