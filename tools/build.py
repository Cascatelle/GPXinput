#!/usr/bin/env python3
"""GpxInput 本机构建脚本。

为什么需要它：xmake 官方客户端 SDK 包在离线或慢网环境下不可用。本脚本直接使用
本机 xmake 缓存里的 levilamina 客户端包头文件 + 本机客户端 LeviLamina.dll 导出表
生成 import lib，再用 clang-cl 编译链接。

用法（在 client-mods/GpxInput 下）：
    python tools/build.py
    python tools/build.py --deploy
    python tools/build.py --ll-dll C:/path/to/LeviLamina.dll --deploy
    python tools/build.py --ll-pkg C:/Users/.../.xmake/packages/l/levilamina/26.60.13/<hash>

前提：
    * LLVM（clang-cl、llvm-readobj、llvm-dlltool）在 PATH。
    * %LOCALAPPDATA%/.xmake/packages/l/levilamina 下已有客户端包（含 ll/api/mod/NativeMod.h）。
    * 客户端实例里已安装 LeviLamina 26.60.x client（默认实例 1.26.60.05）。
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parents[1]
SRC_DIR = PROJECT_ROOT / "src"
INCLUDE_DIR = PROJECT_ROOT / "include"
BUILD_DIR = PROJECT_ROOT / "build"
OBJ_DIR = BUILD_DIR / "obj"
SDK_DIR = BUILD_DIR / "sdk"

DEFAULT_INSTANCE = Path(os.environ.get("LOCALAPPDATA", "")) / "LeviLauncher" / "Instances" / "1.26.60.05"
DEFAULT_LL_DLL = DEFAULT_INSTANCE / "mods" / "LeviLamina" / "LeviLamina.dll"


def die(message: str) -> None:
    print(f"[build] 错误：{message}", file=sys.stderr)
    raise SystemExit(1)


def which(name: str) -> str:
    path = shutil.which(name)
    if not path:
        die(f"找不到 {name}，请把 LLVM 的 bin 目录加入 PATH")
    return path


def run(command: list[str], cwd: Path | None = None) -> None:
    printable = " ".join(command)
    print(f"[build] {printable}")
    result = subprocess.run(command, cwd=cwd, text=True)
    if result.returncode != 0:
        die(f"命令失败，退出码 {result.returncode}")


def find_client_package(explicit: Path | None) -> Path:
    if explicit is not None:
        pkg = explicit.resolve()
        pc = pkg / "lib" / "pkgconfig" / "levilamina.pc"
        if not pc.exists() or not (pkg / "include" / "ll" / "api" / "mod" / "NativeMod.h").exists():
            die(f"--ll-pkg 不是 levilamina 客户端包目录：{pkg}")
        return pkg

    local = os.environ.get("LOCALAPPDATA")
    if not local:
        die("LOCALAPPDATA 未设置")
    root = Path(local) / ".xmake" / "packages" / "l" / "levilamina"
    candidates = []
    for pc in root.glob("*/*/lib/pkgconfig/levilamina.pc"):
        text = pc.read_text(encoding="utf-8", errors="replace")
        if "-DLL_PLAT_C" not in text:
            continue
        pkg = pc.parents[2]
        if not (pkg / "include" / "ll" / "api" / "mod" / "NativeMod.h").exists():
            continue
        version = pc.parents[3].name
        numbers = tuple(int(part) for part in re.findall(r"\d+", version))
        candidates.append((numbers, pc.stat().st_mtime, version, pkg))
    if not candidates:
        die(f"没有找到 levilamina 客户端包（{root}/<版本>/<hash>/lib/pkgconfig/levilamina.pc）")
    candidates.sort(key=lambda item: (item[0], item[1]))
    _, _, version, pkg = candidates[-1]
    print(f"[build] LL 客户端包：levilamina {version} -> {pkg}")
    return pkg


def parse_pc_cflags(pc: Path) -> tuple[list[str], list[str], Path | None]:
    includes: list[str] = []
    defines: list[str] = []
    fmt_lib: Path | None = None
    for line in pc.read_text(encoding="utf-8", errors="replace").splitlines():
        if not line.startswith("Cflags:"):
            continue
        for token in line[len("Cflags:"):].split():
            if token.startswith("-I"):
                include = token[2:]
                if "$" in include:
                    continue
                includes.append(include)
                if "fmt" in Path(include).parts:
                    candidate = Path(include).parent / "lib" / "fmt.lib"
                    if candidate.exists():
                        fmt_lib = candidate
            elif token.startswith("-D"):
                value = token[2:]
                # 服务端包带 LL_PLAT_S；客户端包带 LL_PLAT_C。统一在编译参数里显式定义。
                if value.startswith("LL_PLAT_") or value.startswith("ENTT_"):
                    continue
                defines.append(value)
    return includes, defines, fmt_lib


def export_names(llvm_readobj: str, dll: Path) -> list[str]:
    result = subprocess.run(
        [llvm_readobj, "--coff-exports", str(dll)],
        capture_output=True,
        text=True,
    )
    if result.returncode != 0:
        die(f"读取导出表失败：{dll}")
    names = []
    for line in result.stdout.splitlines():
        line = line.strip()
        if line.startswith("Name:"):
            names.append(line[len("Name:"):].strip())
    if not names:
        die(f"{dll} 没有导出符号")
    return names


def make_import_lib(
    llvm_readobj: str,
    llvm_dlltool: str,
    dll: Path,
    output: Path,
    library_name: str,
    prefix: str | None = None,
) -> None:
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists() and output.stat().st_mtime >= dll.stat().st_mtime:
        return

    names = export_names(llvm_readobj, dll)
    if prefix is not None:
        names = [name for name in names if name.startswith(prefix)]
    if not names:
        die(f"{dll} 没有匹配 {prefix} 的导出符号")

    def_path = output.with_suffix(".def")
    lines = [f"LIBRARY {library_name}", "EXPORTS"]
    lines.extend(f"    {name}" for name in names)
    def_path.write_text("\n".join(lines) + "\n", encoding="ascii", errors="replace")

    run([llvm_dlltool, "-m", "i386:x86-64", "-d", str(def_path), "-l", str(output)])
    print(f"[build] 已生成 import lib：{output}（{len(names)} 个导出）")


def make_compile_rsp(pc: Path, pkg: Path) -> Path:
    includes, defines, _ = parse_pc_cflags(pc)
    lines = [
        "/std:c++20",
        "/EHsc",
        "/MD",
        "/c",
        f"/Fo{OBJ_DIR}\\",
        f"/I{SRC_DIR}",
        f"/I{INCLUDE_DIR}",
        f"/I{pkg / 'include'}",
    ]
    lines.extend(f"/I{include}" for include in includes)
    lines.extend(f"/D{define}" for define in defines)
    lines.extend(
        [
            "/DGPXINPUT_BUILD",
            "/DNOMINMAX",
            "/DWIN32_LEAN_AND_MEAN",
            "/DUNICODE",
            "/D_UNICODE",
            "/D_WIN32_WINNT=0x0A00",
            "/D_CRT_SECURE_NO_WARNINGS",
            "/utf-8",
            "/W3",
            "/WX-",
        ]
    )
    lines.extend(str(path) for path in sorted(SRC_DIR.glob("*.cpp")))
    rsp = BUILD_DIR / "compile.rsp"
    rsp.parent.mkdir(parents=True, exist_ok=True)
    rsp.write_text("\n".join(lines) + "\n", encoding="utf-8")
    return rsp


def compile_all(clang_cl: str, pc: Path, pkg: Path) -> None:
    OBJ_DIR.mkdir(parents=True, exist_ok=True)
    for object_file in OBJ_DIR.glob("*.obj"):
        object_file.unlink()
    rsp = make_compile_rsp(pc, pkg)
    run([clang_cl, f"@{rsp}"])


def find_fmt_lib(pc: Path) -> Path:
    _, _, fmt_lib = parse_pc_cflags(pc)
    if fmt_lib is not None:
        return fmt_lib
    local = Path(os.environ["LOCALAPPDATA"])
    candidates = sorted((local / ".xmake" / "packages" / "f" / "fmt").glob("*/*/lib/fmt.lib"))
    if not candidates:
        die("找不到 fmt.lib（应为 %LOCALAPPDATA%/.xmake/packages/f/fmt/*/*/lib/fmt.lib）")
    return candidates[-1]


def link(clang_cl: str, pc: Path, ll_dll: Path, output: Path) -> None:
    objects = sorted(OBJ_DIR.glob("*.obj"))
    if not objects:
        die("没有编译产物")
    fmt_lib = find_fmt_lib(pc)

    sdk_lib = SDK_DIR / "LeviLamina.lib"
    if not sdk_lib.exists():
        die(f"缺少 {sdk_lib}")

    output.parent.mkdir(parents=True, exist_ok=True)
    command = [
        clang_cl,
        *[str(obj) for obj in objects],
        "/link",
        "/DLL",
        f"/OUT:{output}",
        f"/PDB:{output.with_suffix('.pdb')}",
        "/DEBUG",
        "/OPT:REF",
        f"/LIBPATH:{SDK_DIR}",
        "LeviLamina.lib",
        str(fmt_lib),
        "SetupAPI.lib",
        "Hid.lib",
        "RuntimeObject.lib",
        "User32.lib",
        "Ole32.lib",
    ]
    run(command)
    print(f"[build] 已生成：{output}")
    print(f"[build] 目标 LeviLamina：{ll_dll}")


def deploy(output: Path, target_dir: Path) -> None:
    target_dir.mkdir(parents=True, exist_ok=True)
    for name in ("GpxInput.dll", "GpxInput.pdb"):
        source = output.with_name(name)
        if source.exists():
            shutil.copy2(source, target_dir / name)
    manifest = PROJECT_ROOT / "manifest.json"
    if not manifest.exists():
        die("manifest.json 不存在")
    shutil.copy2(manifest, target_dir / "manifest.json")
    print(f"[build] 已部署到：{target_dir}")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--ll-pkg", type=Path, default=None, help="levilamina 客户端包目录（含 include/ 与 lib/pkgconfig）")
    parser.add_argument("--ll-dll", type=Path, default=DEFAULT_LL_DLL, help="本机客户端 LeviLamina.dll")
    parser.add_argument("--deploy", action="store_true", help="构建后复制到客户端 mods/GpxInput")
    parser.add_argument("--deploy-dir", type=Path, default=DEFAULT_INSTANCE / "mods" / "GpxInput")
    args = parser.parse_args()

    pkg = find_client_package(args.ll_pkg)
    pc = pkg / "lib" / "pkgconfig" / "levilamina.pc"

    clang_cl = which("clang-cl")
    llvm_readobj = which("llvm-readobj")
    llvm_dlltool = which("llvm-dlltool")

    sdk_lib = SDK_DIR / "LeviLamina.lib"
    if args.ll_dll.exists():
        print(f"[build] 客户端 LL：{args.ll_dll}")
        make_import_lib(llvm_readobj, llvm_dlltool, args.ll_dll, sdk_lib, "LeviLamina.dll")
    else:
        package_lib = pkg / "lib" / "LeviLamina.lib"
        if not package_lib.exists():
            die(f"客户端 LeviLamina.dll 不存在：{args.ll_dll}，且包内没有 {package_lib}")
        sdk_lib.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(package_lib, sdk_lib)
        print(f"[build] 未找到客户端 LL，改用包内 import lib：{package_lib}")

    compile_all(clang_cl, pc, pkg)
    output = BUILD_DIR / "GpxInput.dll"
    link(clang_cl, pc, args.ll_dll, output)
    make_import_lib(
        llvm_readobj,
        llvm_dlltool,
        output,
        BUILD_DIR / "GpxInput.lib",
        "GpxInput.dll",
        prefix="GpxInput_",
    )
    if args.deploy:
        deploy(output, args.deploy_dir)


if __name__ == "__main__":
    main()
