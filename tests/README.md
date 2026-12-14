# GpxInput 测试目录

正式 DLL 的源码在 `../src/`，只包含前置库本体（输入轮询、震动合成、输出通道、LL 入口与 C ABI）。
**测试、探针和消费者示例都不参与 `../tools/build.py` 的正式 DLL 编译。**

| 路径 | 用途 | 是否编入正式 DLL |
| ---- | ---- | ---- |
| `haptics_test/` | 纯逻辑单测：包络、叠加、通道掩码、扳机折算、参数拒绝 | 否 |
| `runtime_probe/` | 编译核心模块（不含 LL 入口），真实探测 XInput/WGI/HID 通道并走零输出/停止路径 | 否 |
| `api_probe/` | 独立控制台探针：检查 `build/GpxInput.dll` 的导出表（12 个导出） | 否 |
| `demo_mod/` | 独立消费者客户端模组源码 + manifest：进入世界后按 A 触发右侧体感+右扳机脉冲 | 否 |
| `bin/` | 测试构建产物（exe/obj/演示 DLL），可随时删除重建 | 否 |

## 运行

先构建正式模组，再运行测试：

```powershell
cd client-mods/GpxInput
python tools/build.py
python tests/build_tests.py
```

参数：`--skip-run` 只编译不运行；`--skip-demo` 跳过消费者模组编译（不需要 `GpxInput.lib` 的场景）。

## 说明

- `api_probe` 在独立进程里通常无法解析 `LeviLamina.dll` 依赖，此时会用
  `DONT_RESOLVE_DLL_REFERENCES` 只做 PE 导出表检查（正常现象）。
- `runtime_probe` 会在真实机器上加载 XInput / WinRT / HID 接口；没有手柄或没有管理员权限时应
  安全退化为 XInput/无通道，不应崩溃。它只调用停止/清空路径，不会主动让真实手柄震动。
- `demo_mod` 以 `GpxInput` 为前置，编译时使用 `../build/compile.rsp` 里的 LL 头文件/宏和
  `../build/GpxInput.lib`、`../build/sdk/LeviLamina.lib`；产物在 `bin/GpxInputDemo.dll`。
  该示例不会被部署到客户端实例。
