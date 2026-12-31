#pragma once
#include <filesystem>

struct SDL_Process;

// Runs the AI while the game runs, locked by bubblewrap: it sees the folder of the AI, where its
// engine is read only, and a few system libraries. No other file, no network, no other process. If
// it cannot be locked, it does not run.
class AiProcess {
public:
    explicit AiProcess(const std::filesystem::path& folder);
    ~AiProcess();
    AiProcess(const AiProcess&) = delete;
    AiProcess& operator=(const AiProcess&) = delete;

private:
    SDL_Process* process_ = nullptr;
};
