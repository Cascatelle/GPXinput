#include "Log.h"

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <utility>

namespace gpxinput::log {
namespace {

std::mutex g_sinkMutex;
Sink       g_sink;
constexpr int kMessageBytes = 1024;

} // namespace

void setSink(Sink sink) {
    std::lock_guard lock(g_sinkMutex);
    g_sink = std::move(sink);
}

void write(Level level, char const* format, ...) {
    if (format == nullptr) {
        return;
    }

    Sink sink;
    {
        std::lock_guard lock(g_sinkMutex);
        if (!g_sink) {
            return;
        }
        sink = g_sink;
    }

    char    buffer[kMessageBytes];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    sink(level, std::string_view{buffer});
}

} // namespace gpxinput::log
