#include "gui/child.h"
#include "platform.h"
#include <cstdlib>

bool Child::start(const std::vector<std::string>& args) {
    close(); part_.clear(); asked_ = killed_ = false; code_ = kCrashed;
    std::string exe = programPath(); std::vector<const char*> v{exe.c_str()}; for (auto& a : args) v.push_back(a.c_str());
    v.push_back("--stop-on-eof"); v.push_back(nullptr);
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void*)v.data());
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP); SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
#ifdef _WIN32
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);   // no console window. SDL then hides the exit code, which is why the program prints it
#endif
    p_ = SDL_CreateProcessWithProperties(p); SDL_DestroyProperties(p); return p_ != nullptr;
}
void Child::take(std::vector<std::string>& lines) {
    SDL_IOStream* out = SDL_GetProcessOutput(p_); char b[4096];
    for (size_t n; out && (n = SDL_ReadIO(out, b, sizeof b)) > 0;) part_.append(b, n);
    for (size_t e; (e = part_.find('\n')) != std::string::npos; part_.erase(0, e + 1)) {
        std::string l = part_.substr(0, e); if (!l.empty() && l.back() == '\r') l.pop_back();
        if (l.rfind("EXIT ", 0) == 0) code_ = std::atoi(l.c_str() + 5); else lines.push_back(l);
    }
}
std::vector<std::string> Child::poll() {
    std::vector<std::string> lines; if (!p_) return lines;
    bool ended = SDL_WaitProcess(p_, false, nullptr); take(lines);          // in this order, so that nothing written before the end is missed
    if (ended) { if (!part_.empty()) lines.push_back(part_); part_.clear(); if (killed_ && code_ == kCrashed) code_ = kKilled; SDL_DestroyProcess(p_); p_ = nullptr; }
    return lines;
}
void Child::stop() {
    if (!p_) return;
    if (asked_) { killed_ = true; SDL_KillProcess(p_, true); return; }
    asked_ = true; if (SDL_IOStream* in = SDL_GetProcessInput(p_)) SDL_CloseIO(in);   // see --stop-on-eof
}
void Child::close() { if (!p_) return; SDL_KillProcess(p_, true); SDL_WaitProcess(p_, true, nullptr); SDL_DestroyProcess(p_); p_ = nullptr; }
