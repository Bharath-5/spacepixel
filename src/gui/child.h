// Runs this program again with other options, so that a driver that crashes or hangs cannot take the GUI down.
#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <vector>

class Child {
    SDL_Process* p_ = nullptr; std::string part_; bool asked_ = false, killed_ = false; int code_ = -1;
    void take(std::vector<std::string>& lines);
public:
    static constexpr int kCrashed = -1, kKilled = -2;
    ~Child() { close(); }
    Child() = default; Child(const Child&) = delete;
    bool start(const std::vector<std::string>& args);            // false: see SDL_GetError
    bool running() const { return p_ != nullptr; }
    bool stopping() const { return asked_; }
    std::vector<std::string> poll();                             // new complete lines; also notices the end
    void stop();                                                 // first call: end the run cleanly and write the report; second call: at once
    int exitCode() const { return code_; }
    void close();                                                // ends the program if it still runs
};
