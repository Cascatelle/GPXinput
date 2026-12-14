#pragma once

#include <memory>

namespace gpxinput {

class Engine;

namespace api {

// 由模组入口在 enable/disable 时调用；API 调用期间持有 shared_ptr，卸载不会悬空。
void setEngine(std::shared_ptr<Engine> engine);
void clearEngine();

} // namespace api

} // namespace gpxinput
