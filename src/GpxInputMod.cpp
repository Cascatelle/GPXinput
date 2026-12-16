#include "GpxInputMod.h"

#include "Engine.h"
#include "Log.h"
#include "Registry.h"

#include "ll/api/mod/RegisterHelper.h"

#include <string>
#include <string_view>
#include <utility>

namespace gpxinput {
namespace {

constexpr char const* kModVersion = "26.60.0";

} // namespace

GpxInputMod& GpxInputMod::getInstance() {
    static GpxInputMod instance;
    return instance;
}

void GpxInputMod::installLogSink() {
    auto* logger = &mSelf->getLogger();
    log::setSink([logger](log::Level level, std::string_view message) {
        std::string text(message);
        switch (level) {
        case log::Level::Error:
            logger->error(std::move(text));
            break;
        case log::Level::Warn:
            logger->warn(std::move(text));
            break;
        case log::Level::Info:
            logger->info(std::move(text));
            break;
        case log::Level::Debug:
            logger->debug(std::move(text));
            break;
        }
    });
}

bool GpxInputMod::load() {
    if (mSelf != nullptr) {
        return true;
    }
    auto self = ll::mod::NativeMod::current();
    if (!self) {
        return false;
    }
    mSelf = self.get();

    mConfig = loadConfig(mSelf->getModDir(), mSelf->getLogger());
    mSelf->getLogger().setLevel(static_cast<ll::io::LogLevel>(mConfig.logLevel));
    installLogSink();
    logger().info("GpxInput v{} 已加载（MC 1.26.60 / LL 26.60.x client）", kModVersion);
    return true;
}

bool GpxInputMod::enable() {
    if (mSelf == nullptr) {
        return false;
    }
    if (mEngine) {
        return true;
    }
    if (!mConfig.enabled) {
        logger().warn("配置中 enabled=false，GpxInput 不启用（API 将返回未启用）");
        return true;
    }

    auto engine = std::make_shared<Engine>(mConfig);
    if (!engine->start()) {
        logger().error("GpxInput 工作线程启动失败，模组不启用");
        return false;
    }
    mEngine = engine;
    api::setEngine(engine);
    logger().info(
        "GpxInput 已启用：轮询 {} Hz，输出偏好 {}，扳机折算 {}",
        mConfig.pollHz,
        outputPreferenceName(mConfig.output),
        mConfig.trigToBody
    );
    return true;
}

bool GpxInputMod::disable() {
    if (mSelf == nullptr) {
        return true;
    }
    if (mEngine) {
        api::clearEngine();
        mEngine->stop();
        mEngine.reset();
    }
    logger().info("GpxInput 已禁用");
    return true;
}

bool GpxInputMod::unload() {
    bool result = disable();
    log::setSink(log::Sink{});
    mSelf = nullptr;
    return result;
}

ll::io::Logger& GpxInputMod::logger() const {
    return mSelf->getLogger();
}

std::filesystem::path const& GpxInputMod::modDir() const {
    return mSelf->getModDir();
}

} // namespace gpxinput

LL_REGISTER_MOD(gpxinput::GpxInputMod, gpxinput::GpxInputMod::getInstance());
