add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")
add_requires("levilamina 26.60.13", {configs = {target_type = "client"}})

target("GpxInputDemo")
    set_kind("shared")
    set_languages("c++20")
    set_runtimes("MD")
    set_toolchains("clang-cl")
    set_targetdir("build")

    add_packages("levilamina")
    add_defines(
        "NOMINMAX",
        "WIN32_LEAN_AND_MEAN",
        "UNICODE",
        "_UNICODE",
        "_WIN32_WINNT=0x0A00",
        "_CRT_SECURE_NO_WARNINGS"
    )
    add_cxflags("/EHsc", "/utf-8", "/W3", "/WX-")
    add_includedirs("src", "../../include")
    add_files("src/*.cpp")
    -- 依赖前置的导入库（先运行 python tools/build.py 生成 build/GpxInput.lib）
    add_linkdirs("../../build")
    add_links("GpxInput")
target_end()
