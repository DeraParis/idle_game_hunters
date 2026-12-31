#include "frontend/AiProcess.hpp"

#include <SDL3/SDL.h>

#include <string>
#include <vector>

namespace fs = std::filesystem;

AiProcess::AiProcess(const fs::path& folder) {
    if (!fs::exists(folder / "engine/companion") || !fs::exists(folder / "engine/model.gguf")) {
        SDL_Log("No AI in %s: tools/install_ai.sh installs it", folder.string().c_str());
        return;
    }
    std::vector<std::string> command = {"bwrap", "--unshare-all", "--die-with-parent", "--new-session", "--clearenv", "--cap-drop", "ALL"};
    for (const char* library : {"ld-linux-x86-64.so.2", "libc.so.6", "libm.so.6", "libstdc++.so.6", "libgcc_s.so.1"})
        for (const char* place : {"/lib64/", "/lib/x86_64-linux-gnu/"})
            if (const std::string file = std::string(place) + library; fs::exists(file)) command.insert(command.end(), {"--ro-bind", file, file});
    const std::string engine = (folder / "engine").string();
    command.insert(command.end(), {"--bind", folder.string(), "/IA", "--ro-bind", engine, "/IA/engine", "--chdir", "/IA", "/IA/engine/companion", "/IA"});
    std::vector<const char*> arguments;
    for (const std::string& part : command) arguments.push_back(part.c_str());
    arguments.push_back(nullptr);
    process_ = SDL_CreateProcess(arguments.data(), false);
    if (!process_) SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "The AI does not run, because bwrap cannot lock it: %s", SDL_GetError());
}

AiProcess::~AiProcess() {
    if (!process_) return;
    SDL_KillProcess(process_, true);  // it has nothing to save
    SDL_DestroyProcess(process_);
}
