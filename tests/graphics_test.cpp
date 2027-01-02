// Which graphics cards get the high quality.
#include <cstdio>

#include "core/Parameters.hpp"
#include "frontend/GraphicsCard.hpp"

int main(int, char** argv) {
    struct Case { const char *vendor, *renderer; bool dedicated; };
    const Case cases[] = {
        {"NVIDIA Corporation", "NVIDIA GeForce RTX 5060/PCIe/SSE2", true},
        {"Mesa", "NV176", true},
        {"Mesa", "zink Vulkan 1.3(NVIDIA GeForce GTX 1660 (NVK TU116))", true},
        {"AMD", "AMD Radeon RX 6700 XT (radeonsi, navi22, LLVM 17.0.6, DRM 3.54)", true},
        {"AMD", "AMD Radeon Pro W6600 (radeonsi, navi23)", true},
        {"AMD", "AMD Radeon R9 200 Series (radeonsi, hawaii)", true},
        {"Intel", "Mesa Intel(R) Arc(tm) A770 Graphics (DG2)", true},
        {"Intel", "Mesa Intel(R) Arc(tm) B580 Graphics (BMG G21)", true},
        {"Intel", "Mesa Intel(R) Arc(tm) Graphics (MTL)", false},
        {"Intel", "Mesa Intel(R) Arc(tm) 140V GPU (LNL)", false},
        {"Intel", "Mesa Intel(R) Iris(R) Plus Graphics (ICL GT2)", false},
        {"Intel", "Mesa Intel(R) UHD Graphics 620 (KBL GT2)", false},
        {"AMD", "AMD Radeon Graphics (radeonsi, renoir, LLVM 17.0.6, DRM 3.54)", false},
        {"AMD", "AMD Radeon 780M Graphics (radeonsi, phoenix)", false},
        {"AMD", "AMD Radeon Vega 8 Graphics (radeonsi, raven)", false},
        {"Mesa", "llvmpipe (LLVM 21.1.0, 256 bits)", false},
    };
    int errors = 0;
    for (const Case& c : cases)
        if (isDedicatedCard(c.vendor, c.renderer) != c.dedicated) std::printf("wrong: %s\n", c.renderer), ++errors;
    const std::string quality = loadParameters(argv[1]).graphics.quality;
    if (quality != "auto") std::printf("graphics.quality is %s, not auto\n", quality.c_str()), ++errors;
    std::printf(errors ? "%d errors\n" : "ok\n", errors);
    return errors != 0;
}
