"""构建并运行 GpxInput 独立测试。

测试与正式 DLL 分离：
    * haptics_test   仅编译 src/Haptics.cpp，验证包络/叠加/折算逻辑；
    * runtime_probe  编译核心模块（不含 LL 入口），真实探测输入/XInput/WGI/HID 通道；
    * api_probe      静态检查 build/GpxInput.dll 的导出表；
    * demo_mod       独立消费者模组，证明 GpxInput/Api.h + GpxInput.lib 可被其它模组链接。

用法（在 client-mods/GpxInput 下，先运行 python tools/build.py）：
    python tests/build_tests.py
    python tests/build_tests.py --skip-run
    python tests/build_tests.py --skip-demo
"""

from __future__ import annotations

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

TESTS_ROOT = Path(__file__).resolve().parent
PROJECT_ROOT = TESTS_ROOT.parent
SRC_DIR = PROJECT_ROOT / "src"
INCLUDE_DIR = PROJECT_ROOT / "include"
BUILD_DIR = PROJECT_ROOT / "build"
BIN_DIR = TESTS_ROOT / "bin"
CORE_DLL = BUILD_DIR / "GpxInput.dll"
CORE_LIB = BUILD_DIR / "GpxInput.lib"
LL_SDK_LIB = BUILD_DIR / "sdk" / "LeviLamina.lib"
COMPILE_RSP = BUILD_DIR / "compile.rsp"


def die(message: str) -> None:
    print(f"[tests] 错误：{message}", file=sys.stderr)
    raise SystemExit(2)


def find_clang_cl() -> str:
    candidates = [
        os.environ.get("CLANG_CL"),
        r"C:\Program Files\LLVM\bin\clang-cl.exe",
        shutil.which("clang-cl"),
    ]
    for candidate in candidates:
        if candidate and Path(candidate).exists():
            return candidate
    die("clang-cl not found; set CLANG_CL or install LLVM")
    return ""


def run(command: list[str]) -> None:
    print("[tests] " + " ".join(command))
    subprocess.run(command, check=True)


def run_exe(exe: Path, *args: str) -> int:
    command = [str(exe), *args]
    print("[tests] " + " ".join(command))
    return subprocess.run(command).returncode


def build_haptics_test(clang_cl: str) -> Path:
    BIN_DIR.mkdir(parents=True, exist_ok=True)
    output = BIN_DIR / "haptics_test.exe"
    run(
        [
            clang_cl,
            "/nologo",
            "/std:c++20",
            "/EHsc",
            "/MD",
            "/utf-8",
            "/W3",
            "/WX-",
            f"/I{SRC_DIR}",
            f"/Fe:{output}",
            str(TESTS_ROOT / "haptics_test" / "haptics_test.cpp"),
            str(SRC_DIR / "Haptics.cpp"),
        ]
    )
    return output


def build_runtime_probe(clang_cl: str) -> Path:
    BIN_DIR.mkdir(parents=True, exist_ok=True)
    output = BIN_DIR / "runtime_probe.exe"
    sources = [
        TESTS_ROOT / "runtime_probe" / "runtime_probe.cpp",
        SRC_DIR / "Haptics.cpp",
        SRC_DIR / "Input.cpp",
        SRC_DIR / "Wgi.cpp",
        SRC_DIR / "HidScan.cpp",
        SRC_DIR / "HidSend.cpp",
        SRC_DIR / "Output.cpp",
        SRC_DIR / "Log.cpp",
    ]
    run(
        [
            clang_cl,
            "/nologo",
            "/std:c++20",
            "/EHsc",
            "/MD",
            "/utf-8",
            "/W3",
            "/WX-",
            "/DNOMINMAX",
            "/DWIN32_LEAN_AND_MEAN",
            "/DUNICODE",
            "/D_UNICODE",
            "/D_WIN32_WINNT=0x0A00",
            "/D_CRT_SECURE_NO_WARNINGS",
            f"/I{SRC_DIR}",
            f"/I{INCLUDE_DIR}",
            f"/Fe:{output}",
            *[str(source) for source in sources],
            "/link",
            "SetupAPI.lib",
            "Hid.lib",
            "RuntimeObject.lib",
            "User32.lib",
            "Ole32.lib",
        ]
    )
    return output


def build_api_probe(clang_cl: str) -> Path:
    BIN_DIR.mkdir(parents=True, exist_ok=True)
    output = BIN_DIR / "api_probe.exe"
    run(
        [
            clang_cl,
            "/nologo",
            "/std:c++20",
            "/EHsc",
            "/MD",
            "/utf-8",
            "/W3",
            "/WX-",
            f"/Fe:{output}",
            str(TESTS_ROOT / "api_probe" / "api_probe.cpp"),
        ]
    )
    return output


def find_fmt_lib() -> Path | None:
    local = Path(os.environ.get("LOCALAPPDATA", ""))
    candidates = sorted((local / ".xmake" / "packages" / "f" / "fmt").glob("*/*/lib/fmt.lib"))
    return candidates[-1] if candidates else None


def build_demo(clang_cl: str) -> Path:
    if not COMPILE_RSP.exists() or not LL_SDK_LIB.exists():
        die("build/compile.rsp 或 build/sdk/LeviLamina.lib 缺失；请先运行 tools/build.py")
    if not CORE_LIB.exists():
        die("build/GpxInput.lib 缺失；请先运行 tools/build.py")

    object_dir = BIN_DIR / "demo_obj"
    object_dir.mkdir(parents=True, exist_ok=True)
    for old in object_dir.glob("*.obj"):
        old.unlink()

    flags = []
    for line in COMPILE_RSP.read_text(encoding="utf-8").splitlines():
        if not (line.startswith("/I") or line.startswith("/D")):
            continue
        if line == "/DGPXINPUT_BUILD":
            continue
        flags.append(line)

    rsp = BIN_DIR / "demo_compile.rsp"
    rsp.write_text(
        "\n".join(
            ["/std:c++20", "/EHsc", "/MD", "/c", f"/Fo{object_dir}\\", "/utf-8", "/W3", "/WX-"]
            + flags
            + [
                str(TESTS_ROOT / "demo_mod" / "src" / "main.cpp"),
                str(TESTS_ROOT / "demo_mod" / "src" / "MemoryOperators.cpp"),
            ]
        )
        + "\n",
        encoding="utf-8",
    )
    run([clang_cl, f"@{rsp}"])

    output = BIN_DIR / "GpxInputDemo.dll"
    command = [
        clang_cl,
        *[str(path) for path in sorted(object_dir.glob("*.obj"))],
        "/link",
        "/DLL",
        f"/OUT:{output}",
        f"/PDB:{output.with_suffix('.pdb')}",
        "/DEBUG",
        "/OPT:REF",
        f"/LIBPATH:{LL_SDK_LIB.parent}",
        "LeviLamina.lib",
        f"/LIBPATH:{BUILD_DIR}",
        "GpxInput.lib",
        "SetupAPI.lib",
        "Hid.lib",
        "RuntimeObject.lib",
        "User32.lib",
        "Ole32.lib",
    ]
    fmt_lib = find_fmt_lib()
    if fmt_lib is not None:
        command.append(str(fmt_lib))
    run(command)

    manifest_dir = BIN_DIR / "GpxInputDemo"
    manifest_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(TESTS_ROOT / "demo_mod" / "manifest.json", manifest_dir / "manifest.json")
    shutil.copy2(output, manifest_dir / "GpxInputDemo.dll")
    return output


def dependency_dir() -> Path:
    local_app_data = Path(os.environ.get("LOCALAPPDATA", ""))
    return local_app_data / "LeviLauncher" / "Instances" / "1.26.60.05" / "mods" / "LeviLamina"


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--skip-run", action="store_true")
    parser.add_argument("--skip-demo", action="store_true")
    args = parser.parse_args()

    if not CORE_DLL.exists():
        die(f"核心 DLL 不存在：{CORE_DLL}；请先运行 python tools/build.py")

    clang_cl = find_clang_cl()
    haptics_test = build_haptics_test(clang_cl)
    runtime_probe = build_runtime_probe(clang_cl)
    api_probe = build_api_probe(clang_cl)
    if not args.skip_demo:
        demo = build_demo(clang_cl)
        print(f"[tests] 独立演示模组：{demo}")

    if args.skip_run:
        return 0

    failures = 0
    if run_exe(haptics_test) != 0:
        failures += 1
    if run_exe(runtime_probe) != 0:
        failures += 1

    deps = dependency_dir()
    probe_args = [str(CORE_DLL)]
    if deps.is_dir():
        probe_args.append(str(deps))
    else:
        print(f"[tests] warning: dependency dir not found: {deps}")
    if run_exe(api_probe, *probe_args) != 0:
        failures += 1

    if failures:
        print(f"[tests] {failures} 个测试失败")
        return 1
    print("[tests] 全部通过")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
