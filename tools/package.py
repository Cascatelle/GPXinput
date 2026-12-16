#!/usr/bin/env python3
"""把已构建的 GpxInput 打成可发布的 zip。

用法（在 client-mods/GpxInput 下，先运行 python tools/build.py）：
    python tools/package.py

产物在 dist/：
    GpxInput-<version>-windows-x64.zip       可直接解压到 mods/GpxInput 的模组包
    GpxInput-<version>-sdk-windows-x64.zip   供其它模组链接的 SDK（头文件 + GpxInput.lib）
    SHA256SUMS.txt
"""

from __future__ import annotations

import hashlib
import json
import sys
import zipfile
from pathlib import Path

PROJECT_ROOT = Path(__file__).resolve().parents[1]
BUILD_DIR = PROJECT_ROOT / "build"
DIST_DIR = PROJECT_ROOT / "dist"


def die(message: str) -> None:
    print(f"[package] 错误：{message}", file=sys.stderr)
    raise SystemExit(1)


def require(path: Path) -> Path:
    if not path.exists():
        die(f"缺少文件：{path}（请先运行 python tools/build.py 与 python tests/build_tests.py）")
    return path


def add_file(archive: zipfile.ZipFile, source: Path, arcname: str) -> None:
    archive.write(source, arcname)


def make_zip(output: Path, entries: list[tuple[Path, str]]) -> None:
    output.parent.mkdir(parents=True, exist_ok=True)
    with zipfile.ZipFile(output, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for source, arcname in entries:
            add_file(archive, source, arcname)
    print(f"[package] 已生成：{output}（{output.stat().st_size} 字节）")


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main() -> int:
    manifest_path = require(PROJECT_ROOT / "manifest.json")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    version = manifest.get("version")
    if not version:
        die("manifest.json 缺少 version")

    dll = require(BUILD_DIR / "GpxInput.dll")
    pdb = BUILD_DIR / "GpxInput.pdb"
    lib = require(BUILD_DIR / "GpxInput.lib")
    header = require(PROJECT_ROOT / "include" / "GpxInput" / "Api.h")
    readme = require(PROJECT_ROOT / "README.md")
    license_file = require(PROJECT_ROOT / "LICENSE")
    config = require(PROJECT_ROOT / "config.json")

    mod_entries: list[tuple[Path, str]] = [
        (manifest_path, "GpxInput/manifest.json"),
        (dll, "GpxInput/GpxInput.dll"),
    ]
    if pdb.exists():
        mod_entries.append((pdb, "GpxInput/GpxInput.pdb"))
    mod_entries.extend(
        [
            (config, "GpxInput/config.json"),
            (readme, "GpxInput/README.md"),
            (license_file, "GpxInput/LICENSE"),
        ]
    )

    sdk_entries: list[tuple[Path, str]] = [
        (header, "GpxInput-sdk/include/GpxInput/Api.h"),
        (lib, "GpxInput-sdk/lib/GpxInput.lib"),
        (readme, "GpxInput-sdk/README.md"),
        (license_file, "GpxInput-sdk/LICENSE"),
    ]

    mod_zip = DIST_DIR / f"GpxInput-{version}-windows-x64.zip"
    sdk_zip = DIST_DIR / f"GpxInput-{version}-sdk-windows-x64.zip"
    DIST_DIR.mkdir(parents=True, exist_ok=True)
    make_zip(mod_zip, mod_entries)
    make_zip(sdk_zip, sdk_entries)

    sums = [f"{sha256(mod_zip)}  {mod_zip.name}", f"{sha256(sdk_zip)}  {sdk_zip.name}"]
    sums_path = DIST_DIR / "SHA256SUMS.txt"
    sums_path.write_text("\n".join(sums) + "\n", encoding="utf-8")
    print(f"[package] 已生成：{sums_path}")
    for line in sums:
        print(f"[package] {line}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
