// Command line, window and input. The run itself lives in harness/runner.
#include "game/sectors.h"
#include "harness/bench.h"
#include "harness/stability.h"
#include "gui/gui.h"
#include "gui/quick_run.h"
#include "options.h"
#include <SDL3/SDL.h>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <filesystem>

void registerVulkanBackend(BackendRegistry&);
std::unique_ptr<Renderer> createVulkanRenderer(const Options&, void* window);
void registerOpenClBackend(BackendRegistry&, std::unique_ptr<Renderer> (*draw)(const Options&, void*));
#ifdef _WIN32
void registerD3D11Backend(BackendRegistry&);
void registerD3D12Backend(BackendRegistry&);
#endif
static volatile std::sig_atomic_t gStop = 0;
static bool gTell = false;       // print the exit code last, for the GUI
[[noreturn]] static void leave(int rc) { if (gTell) std::printf("EXIT %d\n", rc); std::fflush(nullptr); std::_Exit(rc); }

class SdlHost final : public Host {
    SDL_Window* win_ = nullptr; SDL_WindowFlags api_;
public:
    SdlHost(bool headless, bool vulkan) : api_(vulkan ? SDL_WINDOW_VULKAN : 0) { if (!headless) { if (!SDL_Init(SDL_INIT_VIDEO)) throw std::runtime_error(std::string("SDL: ") + SDL_GetError()); open(); } }
    ~SdlHost() override { if (win_) SDL_DestroyWindow(win_); SDL_Quit(); }
    SdlHost(const SdlHost&) = delete;
    void open() {
        if (win_) SDL_DestroyWindow(win_);
        win_ = SDL_CreateWindow("SpacePixel", kW, kH, api_ | SDL_WINDOW_RESIZABLE);
        if (!win_) throw std::runtime_error(std::string("window: ") + SDL_GetError());
    }
    SDL_Window* window() const { return win_; }
    Events poll() override {
        Events e; e.quit = gStop; SDL_Event ev;
        while (win_ && SDL_PollEvent(&ev)) {
            e.quit |= ev.type == SDL_EVENT_QUIT || (ev.type == SDL_EVENT_KEY_DOWN && ev.key.key == SDLK_ESCAPE);
            e.resized |= ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED;
        }
        return e;
    }
    Input input() override {
        const bool* k = SDL_GetKeyboardState(nullptr); Input in;
        in.mx = (float)(k[SDL_SCANCODE_RIGHT] || k[SDL_SCANCODE_D]) - (float)(k[SDL_SCANCODE_LEFT] || k[SDL_SCANCODE_A]);
        in.my = (float)(k[SDL_SCANCODE_DOWN] || k[SDL_SCANCODE_S]) - (float)(k[SDL_SCANCODE_UP] || k[SDL_SCANCODE_W]);
        in.fire = k[SDL_SCANCODE_SPACE]; return in;
    }
    void disrupt(int step) override {
        if (!win_) return;
        auto size = [&](int w, int h) { SDL_SetWindowSize(win_, w, h); };   // a window manager may refuse any of this, which is fine
        switch (step < 0 ? 12 : step % 13) {
        case 0: return size(640, 360);
        case 1: return size(1600, 900);
        case 2: return size(200, 700);
        case 3: SDL_SetWindowFullscreen(win_, true); return;
        case 4: SDL_SetWindowFullscreen(win_, false); return;
        case 5: SDL_MinimizeWindow(win_); return;
        case 6: SDL_RestoreWindow(win_); return;
        case 7: SDL_HideWindow(win_); return;
        case 8: SDL_ShowWindow(win_); return;
        case 9: SDL_MaximizeWindow(win_); return;
        case 10: SDL_RestoreWindow(win_); return;
        case 11: return size(1, 1);
        default: SDL_SetWindowFullscreen(win_, false); SDL_ShowWindow(win_); SDL_RestoreWindow(win_); size(kW, kH);
        }
    }
    double now() override { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
};
static int run(int argc, char** argv) {
    auto stop = [](int) { if (gStop) std::_Exit(kIncomplete); gStop = 1; };   // the first signal ends the run cleanly, a second one at once
    std::signal(SIGINT, stop); std::signal(SIGTERM, stop);
    try {
        Options o;
        if (argc > 1 && std::string(argv[1]) == "--compare") {
            if (std::string(argv[argc - 1]) == "--stop-on-eof") { argc--; gTell = true; }
            if (argc != 4 && !(argc == 6 && std::string(argv[4]) == "--tolerance")) throw std::runtime_error("use: --compare OLD NEW [--tolerance PCT]");
            if (argc == 6) parseOptions({argv[4], argv[5]}, o);
            return compareRuns(stdout, loadRun(argv[2]), loadRun(argv[3]), o.tolerance);
        }
        if (argc == 1) { leaveOwnConsole(); return runGui(); }
        if (!parseOptions(std::vector<std::string>(argv + 1, argv + argc), o)) return kOk;
        if (o.stopOnEof) gTell = true, onInputClosed([] { gStop = 1; });
        if (o.quick) return runQuick(o, [] { return gStop != 0; }, gTell);
        for (auto& d : {o.shots, o.record}) if (!d.empty()) std::filesystem::create_directories(d);
        BackendRegistry reg; registerVulkanBackend(reg); registerOpenClBackend(reg, createVulkanRenderer);
#ifdef _WIN32
        registerD3D11Backend(reg); registerD3D12Backend(reg);
#endif
        if (o.devices) { try { reg.create(o, nullptr); } catch (NoDevice& e) { for (auto& d : e.devices) std::puts(d.c_str()); } return kOk; }
        SdlHost host(o.headless, o.api != "d3d11" && o.api != "d3d12");
        Runner::Factory make = [&](bool fresh) { if (fresh && host.window()) host.open(); return reg.create(o, host.window()); };
        if (o.stability > 0) { StabilityRunner st(o, make, host); int rc = st.run(); if (st.abandoned()) leave(rc); return rc; }
        if (o.bench) { BenchRunner b(o, make, host); int rc = b.run(); if (b.abandoned()) leave(rc); return rc; }
        Runner run(o, make, host);
        int rc = o.list ? run.list() : run.run();
        if (run.hung()) { std::fflush(nullptr); leave(rc); }   // driver threads may still be stuck; a normal exit could block
        return rc;
    } catch (std::exception& e) { std::fprintf(stderr, "error: %s\n", e.what()); return kError; }
}
int main(int argc, char** argv) { int rc = run(argc, argv); if (gTell) std::printf("EXIT %d\n", rc); return rc; }
