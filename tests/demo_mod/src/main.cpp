// GpxInput 消费者示例：按 A 键触发一次「右侧体感 + 右扳机」震荡脉冲。
// 这是独立模组源码，不编入 GpxInput.dll，只用来说明前置 API 的用法。

#include "GpxInput/Api.h"

#include "ll/api/event/EventBus.h"
#include "ll/api/event/ListenerBase.h"
#include "ll/api/event/world/ClientLevelTickEvent.h"
#include "ll/api/io/Logger.h"
#include "ll/api/mod/NativeMod.h"
#include "ll/api/mod/RegisterHelper.h"

namespace gpx_demo {

class DemoMod {
public:
    bool load() {
        auto self = ll::mod::NativeMod::current();
        if (!self) {
            return false;
        }
        mSelf = self.get();
        mSelf->getLogger().info("GpxInputDemo 已加载");
        return true;
    }

    bool enable() {
        if (mSelf == nullptr) {
            return false;
        }
        auto const* api = GpxInput_GetApi();
        if (api == nullptr || api->apiVersion != GPXINPUT_API_VERSION ||
            api->structSize < sizeof(GpxInputApiV1)) {
            mSelf->getLogger().error("GpxInput API 不可用（未安装前置或版本不匹配）");
            return false;
        }
        mApi = api;
        if (mListener) {
            return true;
        }
        mListener = ll::event::EventBus::getInstance().emplaceListener<ll::event::ClientLevelTickEvent>(
            [this](ll::event::ClientLevelTickEvent&) { onTick(); }
        );
        if (!mListener) {
            mSelf->getLogger().error("订阅 ClientLevelTickEvent 失败");
            mApi = nullptr;
            return false;
        }
        mSelf->getLogger().info("GpxInputDemo 已启用：已连接手柄 {} 个", mApi->getControllerCount());
        return true;
    }

    bool disable() {
        if (mListener) {
            ll::event::EventBus::getInstance().removeListener(mListener);
            mListener.reset();
        }
        if (mApi != nullptr) {
            mApi->stopVibration(0);
            mApi = nullptr;
        }
        return true;
    }

    bool unload() {
        bool result = disable();
        mSelf       = nullptr;
        return result;
    }

    static DemoMod& getInstance() {
        static DemoMod instance;
        return instance;
    }

private:
    void onTick() {
        if (mApi == nullptr) {
            return;
        }
        GpxInputState state{};
        if (!mApi->getState(0, &state)) {
            mWasA = false;
            return;
        }
        bool const pressedA = (state.buttons & GPXINPUT_BTN_A) != 0;
        if (pressedA && !mWasA) {
            mApi->pulse(0, GPXINPUT_CH_BODY_RIGHT | GPXINPUT_CH_TRIGGER_RIGHT, 0.8f, 120);
        }
        mWasA = pressedA;
    }

    ll::mod::NativeMod*  mSelf = nullptr;
    GpxInputApiV1 const* mApi  = nullptr;
    ll::event::ListenerPtr mListener;
    bool                   mWasA = false;
};

} // namespace gpx_demo

LL_REGISTER_MOD(gpx_demo::DemoMod, gpx_demo::DemoMod::getInstance());
