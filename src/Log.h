#pragma once

#include <functional>
#include <string_view>

namespace gpxinput::log {

enum class Level {
    Error,
    Warn,
    Info,
    Debug,
};

// 日志出口由模组入口安装（转发到 LL 的 Logger）；未安装时静默丢弃。
using Sink = std::function<void(Level, std::string_view)>;

void setSink(Sink sink);
void write(Level level, char const* format, ...);

} // namespace gpxinput::log

#define GPX_LOG_ERROR(...) ::gpxinput::log::write(::gpxinput::log::Level::Error, __VA_ARGS__)
#define GPX_LOG_WARN(...)  ::gpxinput::log::write(::gpxinput::log::Level::Warn, __VA_ARGS__)
#define GPX_LOG_INFO(...)  ::gpxinput::log::write(::gpxinput::log::Level::Info, __VA_ARGS__)
#define GPX_LOG_DEBUG(...) ::gpxinput::log::write(::gpxinput::log::Level::Debug, __VA_ARGS__)
