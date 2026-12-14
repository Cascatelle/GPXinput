#pragma once

#include <filesystem>
#include <memory>

#include "Config.h"
#include "ll/api/io/Logger.h"
#include "ll/api/mod/NativeMod.h"

namespace gpxinput {

class Engine;

// LL 客户端模组入口：只负责生命周期与配置，全部功能由 Engine 提供。
class GpxInputMod {
public:
    GpxInputMod() = default;

    bool load();
    bool enable();
    bool disable();
    bool unload();

    [[nodiscard]] ll::io::Logger& logger() const;
    [[nodiscard]] std::filesystem::path const& modDir() const;

    static GpxInputMod& getInstance();

private:
    void installLogSink();

    ll::mod::NativeMod*     mSelf   = nullptr;
    Config                  mConfig;
    std::shared_ptr<Engine> mEngine;
};

} // namespace gpxinput
