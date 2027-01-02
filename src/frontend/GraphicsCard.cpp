#include "frontend/GraphicsCard.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>

namespace fs = std::filesystem;

bool isDedicatedCard(const std::string& vendor, const std::string& renderer) {
    const auto has = [&](const char* pattern) {
        return std::regex_search(vendor + " " + renderer, std::regex(pattern, std::regex::icase));
    };
    if (has("llvmpipe|softpipe|swiftshader|software|tegra")) return false;
    if (has("nvidia|geforce|quadro|nouveau|\\bNVK\\b|\\bNV[0-9A-F]{2,3}\\b")) return true;
    // The chips inside the processors are called "Radeon Graphics", "Radeon 780M" or "Radeon Vega 8 Graphics".
    if (has("radeon.*(\\bRX\\b|\\bPro\\b|\\bR[579] [0-9]{3}|\\bHD [0-9]{4}\\b|\\bVII\\b)|firepro")) return true;
    return has("\\barc\\b.*\\b[AB][0-9]{2,3}M?\\b");  // and "Arc Graphics" or "Arc 140V" for Intel
}

static std::string firstWord(const fs::path& file) {
    std::ifstream stream(file);
    std::string word;
    stream >> word;
    return word;
}

void preferDedicatedCard() {
#ifdef __linux__
    bool mainIsDedicated = false, nvidia = false, other = false;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator("/sys/class/drm", error)) {
        if (!std::regex_match(entry.path().filename().string(), std::regex("card[0-9]+"))) continue;
        const fs::path device = entry.path() / "device";
        const std::string vendor = firstWord(device / "vendor"), memory = firstWord(device / "mem_info_vram_total");
        // A chip inside an AMD processor borrows a small part of the memory of the computer.
        const bool amd = vendor == "0x1002" && !memory.empty() && std::strtoull(memory.c_str(), nullptr, 10) > 2'500'000'000ull;
        const bool dedicated = vendor == "0x10de" || amd;
        if (dedicated && firstWord(device / "boot_vga") == "1") mainIsDedicated = true;
        nvidia = nvidia || vendor == "0x10de";
        other = other || amd;
    }
    if (mainIsDedicated) return;
    // The last argument keeps the choice of the player, if there is one.
    if (nvidia && fs::exists("/proc/driver/nvidia/version", error)) {
        setenv("__NV_PRIME_RENDER_OFFLOAD", "1", 0);
        setenv("__GLX_VENDOR_LIBRARY_NAME", "nvidia", 0);
    } else if (nvidia || other) {
        setenv("DRI_PRIME", "1", 0);
    }
#endif
}
