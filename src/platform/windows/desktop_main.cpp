// Native desktop foundation: enumerate the graphics host and optionally map
// a local, already-extracted NSO with the very same loader as Android.
// The CPU translator is linked, but the complete game runtime is not bootable.
#include "platform/windows/desktop_vulkan.h"
#include "arch/arch.h"
#include "common/log.h"
#include "loader/module.h"
#include "loader/nso.h"

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
bool ReadLocalNso(const std::filesystem::path& path, std::vector<uint8_t>& bytes) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return false;
    const auto size = file.tellg();
    if (size < 0 || size > 512ll * 1024 * 1024) return false;
    bytes.resize(static_cast<size_t>(size));
    file.seekg(0);
    return bool(file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())));
}

int InspectGame(const std::filesystem::path& dir) {
    std::vector<uint8_t> bytes;
    if (!ReadLocalNso(dir / "exefs" / "main", bytes)) {
        LOGE("desktop", "Cannot read the local exefs/main (missing or invalid file).");
        return 1;
    }
    dsr::loader::NsoImage nso;
    std::string error;
    if (!dsr::loader::ParseNso(bytes, "main", &nso, &error)) {
        LOGE("desktop", "%s", error.c_str());
        return 1;
    }
    bytes.clear();
    bytes.shrink_to_fit();

    // All unresolved imports remain mapped only for analysis. Never execute
    // these AArch64 veneers: complete HLE binding is not present.
    dsr::loader::ImportResolver resolver;
    resolver.unimplemented_entry = dsr::arch::UnimplementedEntry();
    dsr::loader::Module module;
    if (!module.Load(nso, resolver, &error)) {
        LOGE("desktop", "%s", error.c_str());
        return 1;
    }
    LOGI("desktop", "NSO Build ID: %s", nso.build_id_hex.c_str());
    LOGI("desktop", "Mapped %zu MiB, %zu symbols, %zu relocations and %zu imports (unbound).",
        module.size() >> 20, nso.symbols.size(), nso.relocs.size(), module.imports().size());
    LOGI("desktop", "Dynarmic translation core is integrated; full game boot is not yet enabled.");
    return 0;
}

void Usage() {
    std::puts("DSRM Desktop Foundation\n"
        "  DSRM-Desktop-Foundation.exe                       Vulkan device information\n"
        "  DSRM-Desktop-Foundation.exe --inspect <game_dir>  Map local NSO without executing\n"
        "Windows x64 foundation only. No guest execution, no game data bundled.");
}
}

int wmain(int argc, wchar_t** argv) {
    if (argc != 1 && (argc != 3 || std::wcscmp(argv[1], L"--inspect") != 0)) {
        Usage();
        return argc == 2 && std::wcscmp(argv[1], L"--help") == 0 ? 0 : 2;
    }
    LOGI("desktop", "DSRM Desktop Foundation [%s]", DSR_BUILD_ID);
    dsr::desktop::VulkanHost host;
    std::string error;
    if (!host.Open(error)) {
        LOGE("desktop", "%s", error.c_str());
        return 1;
    }
    const auto& p = host.Properties();
    const auto& f = host.Features();
    LOGI("desktop", "GPU: %s; Vulkan %u.%u.%u; graphics/present family %u",
        p.deviceName, VK_API_VERSION_MAJOR(p.apiVersion), VK_API_VERSION_MINOR(p.apiVersion),
        VK_API_VERSION_PATCH(p.apiVersion), host.QueueFamily());
    LOGI("desktop", "Native texture support: BC=%u ASTC=%u ETC2=%u; anisotropy=%u",
        f.textureCompressionBC, f.textureCompressionASTC_LDR, f.textureCompressionETC2, f.samplerAnisotropy);
    if (argc == 3) return InspectGame(std::filesystem::path(argv[2]));
    Usage();
    return 0;
}
