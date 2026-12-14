#include <Windows.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

using GetApiVersionFn = unsigned int (*)();
using GetApiFn        = void const* (*)();
using GetLastErrorFn  = char const* (*)();

struct Export {
    char const* name;
    bool        required;
};

} // namespace

int wmain(int argc, wchar_t** argv) {
    std::wstring dllPath = argc > 1 ? argv[1] : L"GpxInput.dll";
    if (argc > 2) {
        SetDllDirectoryW(argv[2]);
    }

    bool    resolved = true;
    HMODULE module   = LoadLibraryW(dllPath.c_str());
    if (module == nullptr) {
        // 游戏 DLL 依赖 LeviLamina/PreLoader，独立进程通常解析不了导入表。
        // 用 DONT_RESOLVE_DLL_REFERENCES 只验证 PE 导出表；不执行任何 API。
        resolved = false;
        module   = LoadLibraryExW(dllPath.c_str(), nullptr, DONT_RESOLVE_DLL_REFERENCES);
    }
    if (module == nullptr) {
        std::printf("[FAIL] LoadLibrary(%ls) error=%lu\n", dllPath.c_str(), GetLastError());
        return 1;
    }
    if (!resolved) {
        std::printf("[INFO] 导入表未解析（正常：需在游戏进程内运行）；只做 PE 导出表检查\n");
    }

    std::vector<Export> exports = {
        {"GpxInput_GetApiVersion", true},
        {"GpxInput_GetApi", true},
        {"GpxInput_GetState", true},
        {"GpxInput_GetControllerCount", true},
        {"GpxInput_SetVibration", true},
        {"GpxInput_PlayEffect", true},
        {"GpxInput_Pulse", true},
        {"GpxInput_StopVibration", true},
        {"GpxInput_GetCapabilities", true},
        {"GpxInput_GetLastError", true},
        {"ll_mod_load", true},
        {"ll_memory_operator_overrided", true},
    };

    bool ok = true;
    for (auto const& item : exports) {
        FARPROC address = GetProcAddress(module, item.name);
        std::printf("[%s] %s = %p\n", address != nullptr ? " OK " : "FAIL", item.name, address);
        if (item.required && address == nullptr) {
            ok = false;
        }
    }

    if (!resolved) {
        FreeLibrary(module);
        std::printf(ok ? "[PASS] GpxInput 导出表检查（静态）\n" : "[FAIL] GpxInput 导出表检查（静态）\n");
        return ok ? 0 : 1;
    }

    auto getVersion = reinterpret_cast<GetApiVersionFn>(GetProcAddress(module, "GpxInput_GetApiVersion"));
    auto getApi     = reinterpret_cast<GetApiFn>(GetProcAddress(module, "GpxInput_GetApi"));
    auto getError   = reinterpret_cast<GetLastErrorFn>(GetProcAddress(module, "GpxInput_GetLastError"));
    if (getVersion == nullptr || getApi == nullptr || getError == nullptr) {
        std::printf("[FAIL] required API entry is missing\n");
        FreeLibrary(module);
        return 1;
    }

    unsigned int version = getVersion();
    auto const*  api     = getApi();
    std::printf("[INFO] apiVersion=%u apiTable=%p\n", version, static_cast<void const*>(api));
    if (version != 1 || api == nullptr) {
        ok = false;
    }
    if (api != nullptr) {
        // 第一个字段是 structSize，第二个是 apiVersion；与 GpxInputApiV1 布局一致。
        auto const* words = static_cast<unsigned int const*>(api);
        std::printf("[INFO] structSize=%u tableVersion=%u\n", words[0], words[1]);
        if (words[1] != 1 || words[0] < sizeof(void*) * 2) {
            ok = false;
        }
    }
    // 进程外（GpxInput 未启用）时调用查询接口应可安全返回 0。
    auto const* lastError = getError();
    std::printf("[INFO] lastError=%s\n", lastError != nullptr ? lastError : "(null)");

    FreeLibrary(module);
    std::printf(ok ? "[PASS] GpxInput C ABI probe\n" : "[FAIL] GpxInput C ABI probe\n");
    return ok ? 0 : 1;
}
