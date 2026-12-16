# GpxInput（LL 客户端 · 手柄输入与四电机震动反馈前置）

**当前版本：26.60.1（修复 WGI 四电机写入后又被 XInputSetState 覆盖、导致扳机不震的问题；目标 MC 1.26.60 / LL 26.60.x 客户端）**

面向 **Minecraft Bedrock Windows 1.26.60 + LeviLamina 客户端 26.60.x** 的原生客户端模组。
它把 `gpxinput`（RDR2 手柄震动 mod）里的 **HID / Windows.Gaming.Input 震动输出、脉冲包络合成、扳机折算**
移植进客户端进程，并补上 XInput 输入轮询与稳定的 C ABI，作为**其它客户端模组的前置库**使用。

> 它本身不提供玩法功能：没有自己的按键绑定、没有游戏内 UI，不注入游戏、不改存档或资源包。
> 其它模组通过 `GpxInput_*` 导出读取手柄状态、设置持续震动或触发一次性的体感/扳机脉冲。

---

## 1. 功能

| 功能 | 说明 |
| ---- | ---- |
| 手柄输入 | 轮询 XInput 槽位 0..3（默认 125Hz）：按钮位掩码、左右扳机 0..255、双摇杆 -32768..32767、`packetNumber`、快照时间戳 |
| 持续震动 | `SetVibration` 设置体感左右 + 扳机左右四路 0..1 强度，一直保持到再次修改或停止 |
| 一次性震动 | `PlayEffect` / `Pulse` 触发带包络的脉冲：支持起振 `attackMs`、衰减指数 `decayPower`、任意通道组合；每控制器最多 8 条叠加 |
| 四种输出通道 | `Windows.Gaming.Input` 四电机、HID 9 字节输出报告、XInput 体感 + 驱动 IOCTL 扳机、XInput 双电机兜底 |
| 自动选路与回退 | 默认优先级 WGI > IOCTL > HID > XInput；没有四电机通道时把扳机按 `trigToBody`（默认 0.45）折算进同侧体感 |
| 能力查询 | `GetCapabilities` 返回当前输出通道、是否可直接驱动扳机、各通道可用性、已连接手柄数 |
| 线程安全 | 所有 API 可从任意线程调用；输入轮询与震动输出在工作线程完成，不阻塞游戏线程 |
| 安全退出 | 禁用/卸载时停止工作线程并向四个控制器写全零，不留残余震动 |

### 与原 `gpxinput` 的关系

| `gpxinput` 内容 | 本前置的处理 |
| ---- | ---- |
| `proxy/gp_hid.*`（HID 9 字节报告、Steam/微软 IOCTL、厂商/蓝牙过滤） | **移植**为 `src/HidScan.cpp`、`src/HidSend.cpp` |
| `proxy/gp_wgi.*`（`Windows.Gaming.Input` 的 `GamepadVibration`） | **移植**为 `src/Wgi.cpp`，扩展为最多 4 个手柄并把无手柄时的刷新从每拍降到每 1 秒 |
| `proxy/gp_haptics.*` 的一次性脉冲与包络 | **重写**为通用 `src/Haptics.cpp`（多效果叠加、显式通道掩码、无 RDR2 状态） |
| 125Hz 输出循环、`trigToBody` 折算、变化时重发 | **移植**进 `src/Engine.cpp` / `src/Output.cpp`；非零输出每拍重发一次以压住游戏自身写入 |
| XInput 代理 DLL、钩 `XInputSetState` / `WriteFile` / `DeviceIoControl` | **不需要**：作为进程内客户端模组直接调用系统 XInput/WGI/HID，不劫持游戏 |
| RDR2 脚本状态、武器/骑乘/瞄准/拉弓等玩法合成、共享内存 IPC、监视工具 | **未移植**：这些是 RDR2 专用逻辑；本前置只提供通用接口 |

工程结构：

```text
client-mods/GpxInput/
├─ manifest.json               # name=GpxInput, platform=client
├─ xmake.lua                   # 官方客户端包路线
├─ include/GpxInput/Api.h      # 对外唯一公共头文件（C ABI）
├─ src/
│  ├─ Api.cpp                  # 导出 GpxInput_* 与函数表
│  ├─ Config.cpp/.h            # config.json 读写
│  ├─ Engine.cpp/.h            # 工作线程与生命周期
│  ├─ GpxInputMod.cpp/.h       # LL 模组入口（load/enable/disable/unload）
│  ├─ Haptics.cpp/.h           # 心跳合成器（纯逻辑，可单测）
│  ├─ HidScan.cpp / HidSend.cpp / Hid.h  # HID 枚举/IOCTL/报告写出
│  ├─ Input.cpp/.h             # XInput 动态加载与快照缓存
│  ├─ Log.cpp/.h               # 无 LL 依赖的日志出口（转发到 LL Logger）
│  ├─ MemoryOperators.cpp      # LL 模组必须的统一内存分配器标记
│  ├─ Output.cpp/.h            # 输出通道选择与回退
│  ├─ Registry.h               # 引擎注册（enable/disable）
│  └─ Wgi.cpp/.h               # Windows.Gaming.Input 四电机通道
├─ tools/build.py              # 本机离线构建 + 部署
├─ tools/package.py            # 打发布 zip（模组包 + SDK 包）
├─ config.json                 # 随包默认配置
└─ tests/                      # 独立测试与消费者示例（不编进正式 DLL）
```

---

## 2. 安装

1. 完全退出 Minecraft。
2. 把 `GpxInput.dll`、`GpxInput.pdb`（可选）和 `manifest.json` 放到客户端模组的独立目录：
   ```text
   %LOCALAPPDATA%\LeviLauncher\Instances\<实例>\mods\GpxInput\
   ```
3. 启动客户端，日志应出现：
- `GpxInput v26.60.1 已加载（MC 1.26.60 / LL 26.60.x client）`
   - `GpxInput 已启用：轮询 125 Hz，输出偏好 auto，扳机折算 0.45`
4. 首次加载会在模组目录生成 `config.json`。

当前已部署到实例 `1.26.60.05`：`%LOCALAPPDATA%\LeviLauncher\Instances\1.26.60.05\mods\GpxInput\`。

---

## 3. 配置（`config.json`）

默认值如下，缺字段时自动补默认值；旧版本配置会自动升级：

```json
{
    "version": 1,
    "enabled": true,
    "logLevel": 3,
    "pollHz": 125,
    "output": "auto",
    "trigToBody": 0.45,
    "hid": {
        "vendorIds": [1118],
        "anyGamepad": false,
        "allowBluetooth": false,
        "pulseMode": false
    }
}
```

| 字段 | 默认 | 说明 |
| ---- | ---- | ---- |
| `version` | `1` | 配置版本；缺失或更旧时自动回写 |
| `enabled` | `true` | `false` 时模组只加载不启动引擎，API 返回未启用 |
| `logLevel` | `3` | LL 日志级别：-1 关闭，0 Fatal，1 Error，2 Warn，3 Info，4 Debug，5 Trace |
| `pollHz` | `125` | 工作线程频率（输入轮询 + 震动输出），范围 30..250 |
| `output` | `"auto"` | 输出偏好：`auto` / `wgi` / `hid` / `ioctl` / `xinput`；指定通道不可用时自动回退 |
| `trigToBody` | `0.45` | 没有四电机通道时扳机折算进同侧体感的比例，0..1 |
| `hid.vendorIds` | `[1118]`（0x045E） | 允许直写 HID 输出的厂商 ID 列表，最多 8 个 |
| `hid.anyGamepad` | `false` | 为 `true` 时允许任意厂商的游戏手柄 HID 接口（仍只接受手柄用途） |
| `hid.allowBluetooth` | `false` | 是否允许直写蓝牙 HID 报告（蓝牙报告布局与有线不同，默认关闭，改用 WGI/XInput） |
| `hid.pulseMode` | `false` | HID/IOCTL 报告使用脉冲模式（OnTime=128/OffTime=128）而非常亮（255/0） |

`output` 选择细节：

- `auto`：WGI 可用（检测到至少一个 WGI Gamepad）→ `wgi`；否则检测到驱动 IOCTL → `ioctl`；否则可写 HID 报告 → `hid`；否则 XInput → `xinput`；都没有则 `none`。
- `wgi`：`Windows.Gaming.Input` 四电机（不需要管理员权限，推荐）。
- `hid`：HID 9 字节输出报告（通常需要管理员权限，且手柄要暴露可写输出报告）。
- `ioctl`：XInput 体感 + 驱动层 IOCTL 扳机（Xbox 协议）。
- `xinput`：只用 XInput 双体感电机，扳机按 `trigToBody` 折算进同侧体感。

---

## 4. 给其它客户端模组使用

### 4.1 声明前置依赖

在被依赖模组的 `manifest.json` 里声明：

```json
{
    "dependencies": [
        { "name": "GpxInput" }
    ]
}
```

### 4.2 方式 A：包含头文件并链接导入库（推荐）

构建自己的模组时把 `client-mods/GpxInput/include` 加入头文件路径、把 `build/GpxInput.lib` 加入链接：

```cpp
#include "GpxInput/Api.h"

auto const* api = GpxInput_GetApi();
if (api == nullptr || api->apiVersion != GPXINPUT_API_VERSION ||
    api->structSize < sizeof(GpxInputApiV1)) {
    // 前置未安装或版本不兼容
}
```

### 4.3 方式 B：运行时 `GetProcAddress`

```cpp
HMODULE module = GetModuleHandleW(L"GpxInput.dll");
auto getApi = reinterpret_cast<GpxInputApiV1 const* (__cdecl*)()>(
    GetProcAddress(module, "GpxInput_GetApi")
);
```

完整的独立消费者示例见 [`tests/demo_mod/`](tests/demo_mod/)：进入世界后按 A 键，触发右侧体感 + 右扳机 120ms 脉冲。

### 4.4 输入读取示例（在客户端 tick 中轮询）

```cpp
GpxInputState state{};
if (api->getState(0, &state)) {
    if (state.buttons & GPXINPUT_BTN_A) { /* ... */ }
    float const rt = state.rightTrigger / 255.0f;
    float const lx = state.thumbLX / 32768.0f; // -1..1
}
```

### 4.5 震动示例

```cpp
// 持续震动：右侧体感 0.25，右扳机 0.8
api->setVibration(0, 0.0f, 0.25f, 0.0f, 0.8f);
// ... 不需要时
api->setVibration(0, 0.0f, 0.0f, 0.0f, 0.0f);

// 快捷脉冲：两侧体感 + 左扳机，0.7 强度，120ms（立即到峰值，1.5 次幂衰减）
api->pulse(0, GPXINPUT_CH_BODY | GPXINPUT_CH_TRIGGER_LEFT, 0.7f, 120);

// 自定义包络：10ms 起振、100ms 总长、decayPower=2.0，只打右扳机
GpxInputEffect fx{};
fx.structSize = sizeof(fx);
fx.channels   = GPXINPUT_CH_TRIGGER_RIGHT;
fx.strength   = 0.9f;
fx.durationMs = 100;
fx.attackMs   = 10;
fx.decayPower = 2.0f;
api->playEffect(0, &fx);

// 停止并清空该控制器的持续输出与所有效果
api->stopVibration(0);
```

### 4.6 API 参考

公共头文件：[`include/GpxInput/Api.h`](include/GpxInput/Api.h)。所有导出均为 `__cdecl`、`extern "C"`。

| 导出函数 | 说明 |
| ---- | ---- |
| `GpxInput_GetApiVersion()` | 返回 `GPXINPUT_API_VERSION`（当前 `1`） |
| `GpxInput_GetApi()` | 返回 `GpxInputApiV1` 函数表；推荐入口，按 `structSize`/`apiVersion` 判断兼容 |
| `GpxInput_GetState(controller, outState)` | 读取最近一次输入快照；已连接返回 1，未连接时清零 `outState` 并返回 0 |
| `GpxInput_GetControllerCount()` | 当前已连接的 XInput 手柄数（0..4） |
| `GpxInput_SetVibration(controller, bodyLeft, bodyRight, triggerLeft, triggerRight)` | 设置持续震动，四值 0..1（自动夹紧；NaN 视为 0）；四个 0 等价于停止持续输出 |
| `GpxInput_PlayEffect(controller, effect)` | 提交一次性包络效果，叠加在持续输出上；见 `GpxInputEffect` |
| `GpxInput_Pulse(controller, channels, strength, durationMs)` | `PlayEffect` 快捷版：`attackMs=0`、`decayPower=1.5` |
| `GpxInput_StopVibration(controller)` | 清空该控制器的持续输出与所有效果，并让工作线程在下一拍发送全零 |
| `GpxInput_GetCapabilities(outCapabilities)` | 读取能力快照；模组未启用时返回 0 |
| `GpxInput_GetLastError()` | 最近一次失败原因（线程局部字符串；下一次调用前有效） |

返回约定：**1 = 成功/已受理，0 = 失败**；失败原因通过 `GpxInput_GetLastError()` 读取，中文诊断信息。
`GpxInput_GetApiVersion`/`GpxInput_GetApi` 在模组未启用时也可调用。

#### 结构体与枚举

- `GpxInputState`：`connected`、`packetNumber`、`buttons`（XInput 位掩码，见 `GpxInputButton`）、
  `leftTrigger`/`rightTrigger`（0..255）、`thumbLX/LY/RX/RY`（-32768..32767，与 XInput 一致）、
  `timestampMs`（该快照的 `GetTickCount64()` 毫秒时间）。
- `GpxInputEffect`：
  - `structSize` 必须设为 `sizeof(GpxInputEffect)`；
  - `channels`：`GPXINPUT_CH_BODY_LEFT`/`BODY_RIGHT`/`TRIGGER_LEFT`/`TRIGGER_RIGHT` 的非零组合（`GPXINPUT_CH_ALL` 为全部）；
  - `strength`：0..1，必须 > 0；
  - `durationMs`：1..5000，越界自动夹紧；
  - `attackMs`：0..`durationMs`，0 表示立即到峰值；
  - `decayPower`：包络 `attack * (1 - x)^decayPower`，`<=0` 用默认 1.5，夹在 0.1..8；
  - `flags`：保留字段，必须为 0。
- `GpxInputCapabilities`：调用前清零。返回 `structSize`、`apiVersion`、`controllerCount`、
  `outputChannel`（`GPXINPUT_OUTPUT_*`）、`triggerChannels`（1 = 扳机可独立驱动，0 = 已按 `trigToBody` 折算）、
  `xinputAvailable`、`wgiAvailable`、`hidAvailable`、`ioctlAvailable`。
- 包络公式（与 gpxinput 的 aux 脉冲一致）：在效果存活期间 `t = now - startMs`，
  `x = t / durationMs`；`attack = (attackMs > 0 && t < attackMs) ? t / attackMs : 1`；
  输出贡献 `strength * attack * (1 - x)^decayPower * 255`；各通道把所有持续输出与活跃效果求和后夹到 0..255。

#### 线程与时序

- 所有 API 可在任意线程调用；内部用互斥锁保护引擎状态，输入/输出 I/O 只在工作线程执行。
- 输入快照由工作线程按 `pollHz` 刷新（默认约 8ms 一次），`GetState` 返回最近一次快照。
- 震动设置/效果在调用后 **下一拍**（最多约 `1000/pollHz` ms）开始输出；非零输出每拍都会重发，以便压住游戏自身的 XInput 震动写入。
- 所有控制器输出归零后，会发送一次全零帧；之后不再重复发送零帧。
- 停止/禁用的顺序是：清空 API 注册 → 停止工作线程（发送全零并释放 COM/HID 句柄）→ 释放引擎。

---

## 5. 构建

### 方式 A：本机离线构建（已验证）

```powershell
cd client-mods/GpxInput
python tools/build.py
python tools/build.py --deploy
```

前提：

- `clang-cl`、`llvm-readobj`、`llvm-dlltool` 在 `PATH`（LLVM 22.1.8 已验证）；
- `%LOCALAPPDATA%\.xmake\packages\l\levilamina` 下有客户端包（本机用 26.60.13 的客户端包头文件）；
- 客户端实例已安装 LeviLamina 26.60.x（本机实例 `1.26.60.05` 当前为 26.60.14）。

`tools/build.py` 会：从已安装客户端 `LeviLamina.dll` 生成 import lib → 编译 `src/*.cpp` →
链接 `build/GpxInput.dll` → 导出 `GpxInput_*` 生成 `build/GpxInput.lib`（供消费者链接）→
`--deploy` 时只复制 DLL/PDB/manifest 到 `mods/GpxInput`。

### 打发布包

```powershell
python tools/package.py
```

产物在 `dist/`：

- `GpxInput-26.60.1-windows-x64.zip`：模组安装包，解压后把 `GpxInput/` 放进实例的 `mods/`，
  内含 `manifest.json`、`GpxInput.dll`、`GpxInput.pdb`、`config.json`、`README.md`、`LICENSE`；
- `GpxInput-26.60.1-sdk-windows-x64.zip`：给其它模组的 SDK，内含 `include/GpxInput/Api.h`、
  `lib/GpxInput.lib`、`README.md`、`LICENSE`；
- `SHA256SUMS.txt`：两个 zip 的 SHA-256。

### 方式 B：xmake 官方客户端包

```powershell
cd client-mods/GpxInput
xmake f -m release -a x64 --toolchain=clang-cl -y
xmake build GpxInput
```

`xmake.lua` 使用 `levilamina 26.60.13` 客户端包与 `nlohmann_json`，需要能访问 `levimc-repo`；
离线/本机验证请用方式 A。

---

## 6. 测试

```powershell
cd client-mods/GpxInput
python tools/build.py
python tests/build_tests.py
```

测试产物都在 `tests/bin/`，不编入正式 DLL：

| 测试 | 内容 |
| ---- | ---- |
| `tests/haptics_test` | 仅编译 `src/Haptics.cpp`：持续输出、脉冲包络、起振、叠加夹紧、通道掩码、扳机折算、`stop`、槽位复用与参数拒绝 |
| `tests/runtime_probe` | 编译核心模块（不含 LL 入口），真实初始化 XInput / WGI / HID，打印能力并走零输出/停止路径 |
| `tests/api_probe` | 用 `DONT_RESOLVE_DLL_REFERENCES` 检查 `GpxInput.dll` 的 12 个导出（10 个 `GpxInput_*` + `ll_mod_load` + `ll_memory_operator_overrided`） |
| `tests/demo_mod` | 独立消费者模组源码，编译链接 `GpxInput.lib`，证明公共头文件与导入库可用 |

### 本轮验证记录（2026-12-17，版本 26.60.1）

- 编译器：`clang-cl 22.1.8`
- 头文件：xmake 缓存 `levilamina 26.60.13` 客户端包；import lib 由实例 `1.26.60.05` 的 `LeviLamina.dll`（26.60.14）导出表生成
- 构建：`python tools/build.py` 退出码 0；`build/GpxInput.dll` 448,512 字节，
  SHA-256 `8804B961FA7FCECCE966E9E5C32AA9BA32667156B520E408F04BF7C5DF5353C3`
- 26.60.1 修复：WGI 四电机分支在 `put_Vibration` 成功后不再补写 `XInputSetState`；
  参考 RDR2 `gpxinput-R2R` 的 WGI 路径（`gp_engine.cpp` 的 `ch == 3` 直接返回 `gpwgi::Set`）。
  旧版在 WGI 写入后又写 XInput，在本机手柄上会把扳机通道覆盖为零（体感正常、扳机不震）。
- 导出：`GpxInput_GetApiVersion`、`GpxInput_GetApi`、`GpxInput_GetState`、`GpxInput_GetControllerCount`、
  `GpxInput_SetVibration`、`GpxInput_PlayEffect`、`GpxInput_Pulse`、`GpxInput_StopVibration`、
  `GpxInput_GetCapabilities`、`GpxInput_GetLastError`、`ll_mod_load`、`ll_memory_operator_overrided`
- 测试：`python tests/build_tests.py` 退出码 0
  - Haptics 28 项检查全部 `[ OK ]`，`[PASS] GpxInput Haptics tests`
  - Runtime probe：`[PASS] GpxInput runtime probe`；本机环境探测到 1 个 XInput 手柄；
    WGI 工厂可用但枚举到 0 个 WGI 手柄，HID 无可用设备，因此自动通道为 `XInput 体感双电机`（`triggers=0`）
  - API probe：`[PASS] GpxInput 导出表检查（静态）`（12 个导出均在）
- Demo 消费者：编译并链接 `GpxInput.lib` 成功生成 `tests/bin/GpxInputDemo.dll`
- 已部署到 `%LOCALAPPDATA%\LeviLauncher\Instances\1.26.60.05\mods\GpxInput\`（DLL/PDB/manifest 26.60.1）

**未验证**：本机未在 26.60.1 下重新启动游戏做硬件验收；真实手柄的 WGI 四电机、HID 原始报告与
IOCTL 扳机路径、多手柄映射的最终手感仍待实机确认。

---

## 7. 已知限制与注意事项

- **输入只走 XInput**：非 XInput 兼容手柄（部分 DInput 手柄、非 Xbox 模式手柄）读取不到状态。
- **WGI 只做输出**：Windows.Gaming.Input 手柄列表与 XInput 槽位按枚举顺序对应，多手柄且设备类型混杂时
  可能错位；遇到错位可把 `output` 改为 `xinput`。
- **WGI 与 XInput 不要混写**：WGI 写四电机后再写同一手柄的 `XInputSetState`，会把扳机通道覆盖为零
  （26.60.1 已在本模组内修正，参考 RDR2 `gpxinput-R2R` 的 WGI 路径不写 XInput）；
  但游戏或其它模组若自行写 XInput，仍可能把扳机从外部清零，此时可尝试改走 HID/IOCTL 输出。
- **扳机通道**：XInput 只有两个体感电机；想独立驱动左右扳机需要 WGI 可用，或 HID/IOCTL 路径可用，
  否则按 `trigToBody`（默认 0.45）折算进同侧体感。
- **HID/IOCTL**：直写 HID 报告通常需要管理员权限且设备需暴露可写报告；蓝牙 HID 布局不同默认禁用；
  IOCTL 是 Xbox 协议专用。不可用时自动回退，不会报错中断。
- **效果数量**：每控制器最多 8 条活跃效果，满了会替换最早的一条；`durationMs`/`strength` 等越界会被夹紧。
- **LL/客户端升级**：升级 LeviLamina 或游戏版本后建议用新的客户端包头文件重新编译
  （当前验证组合：LL 26.60.13 头文件 + 客户端 26.60.14）。
- **单机/客户端**：只面向 Windows 客户端 1.26.60；不涉及服务端，也不做注入或反作弊相关内容。

---

## 8. 来源与致谢

- 震动输出通道与脉冲合成思路来自 `gpxinput`（Apache-2.0，R2R 仓库 `gpxinput-R2R-main`），
  特别是 `proxy/gp_hid.*`、`proxy/gp_wgi.*`、`proxy/gp_haptics.*` 与 `docs/驱动层振动控制文档.md`；
  原项目文档与许可证见原压缩包。
- 本仓库沿用 Apache License 2.0（见 [`LICENSE`](LICENSE)）。
- 客户端模组构建方式参考本工作区 `client-mods/AltCursor`（C ABI 导出、本机 build.py、测试与部署约定）。
- 对外的 `GpxInput_*` C ABI、引擎线程模型、输入轮询与本仓库测试为本次新增。
