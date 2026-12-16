-- 官方客户端包路线：需要能访问 LiteLDev/xmake-repo。
-- 离线/本机验证请用 tools/build.py（README「构建」）。
add_rules("mode.debug", "mode.release")
set_project("GpxInput")
set_version("26.60.1")
add_repositories("levimc-repo https://github.com/LiteLDev/xmake-repo.git")
add_requires("levilamina 26.60.13", {configs = {target_type = "client"}})
add_requires("nlohmann_json v3.12.0")

target("GpxInput")
    set_kind("shared")
    set_languages("c++20")
    set_runtimes("MD")
    set_toolchains("clang-cl")
    set_targetdir("build")

    add_packages("levilamina", "nlohmann_json")
    add_defines(
        "GPXINPUT_BUILD",
        "NOMINMAX",
        "WIN32_LEAN_AND_MEAN",
        "UNICODE",
        "_UNICODE",
        "_WIN32_WINNT=0x0A00",
        "_CRT_SECURE_NO_WARNINGS"
    )
    add_cxflags("/EHsc", "/utf-8", "/W3", "/WX-")
    add_includedirs("src", "include")
    add_files("src/*.cpp")
    add_syslinks("setupapi", "hid", "runtimeobject", "user32", "ole32")
target_end()
