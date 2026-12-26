// Command line, window and input. The run itself lives in harness/runner.
#include "game/sectors.h"
#include "harness/bench.h"
#include "harness/stability.h"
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

static void usage() {
    std::printf("SpacePixel - a space shooter that validates graphics features as you play\n"
        "  --demo              play itself start to finish, print the summary and exit\n"
        "  --stability MIN     stress the GPU from several threads for MIN minutes and check every result;\n"
        "                      --test JOB,JOB runs only these kinds of work, e.g. churn\n"
        "  --fill-memory PCT   with --stability: also fill PCT%% of the free GPU memory (1-90) and keep checking it\n"
        "  --bench             measure the speed of each kind of GPU work (no window); --test ID measures one\n"
        "  --baseline PATH     with --bench: results folder of an earlier run; exit code 1 if something got slower\n"
        "  --compare OLD NEW   compare two results folders: new failures, fixes, speed. Uses no GPU\n"
        "  --tolerance PCT     slowdown that counts as a regression (default 10)\n"
        "  --bench-seconds S   measuring time per benchmark (default 1)\n"
        "  --api NAME          vulkan (default), opencl, d3d11 or d3d12 (Windows only)\n"
        "  --device NAME       part of the name (e.g. nvidia, radeon), intel, lavapipe, cpu (OpenCL), warp (Direct3D), or a device index\n"
        "  --feature-level L   D3D11: 9_1, 9_2, 9_3, 10_0, 10_1, 11_0 or 11_1 (default: the highest)\n"
        "  --headless          no window; implies --demo\n"
        "  --validate          enable validation layers; any error fails the active test\n"
        "  --sector N          only run sector N (1-%d)\n"
        "  --test ID           only run one test\n"
        "  --list              list tests with their support on this device\n"
        "  --seed N            game seed (default 1)\n"
        "  --window-ticks N    length of each feature window in 1/60 s ticks (default 120)\n"
        "  --tests-only        no game time between tests (quick check, implies --demo)\n"
        "  --disrupt           resize, minimize, hide and maximize the window and toggle full screen all the time, and\n"
        "                      close and create the device between sectors; also works with --stability (window only)\n"
        "  --vsync             cap to the display refresh rate\n"
        "  --gpu-timeout S     seconds before a GPU that does not finish counts as hung (default 20)\n"
        "  --out DIR           results root (default ./results)\n"
        "  --shots DIR         save a screenshot during every feature window\n"
        "  --record DIR        save 20 pictures per second of game time (for GIFs; FPS is not meaningful)\n"
        "  --skip IDS          do not run these tests (comma-separated), for example because the driver hangs in them\n"
        "  --allow-fail IDS    do not let these known failures (comma-separated) change the exit code\n"
        "  --inject-fail ID    corrupt a test's readbacks ('all' for every test) to prove it can fail\n"
        "  --inject-lost ID    simulate a lost device during a test\n"
        "  --inject-hang ID    make the GPU queue wait forever during a test\n"
        "Exit code: 0 passed, 1 a test failed, 2 error, 3 ended early\n"
        "Play: arrows/WASD move, space fires, Esc quits\n", kSectorCount);
}
static bool parse(int c, char** v, Options& o) {
    const std::map<std::string, std::function<void()>> flags{
        {"--demo", [&] { o.demo = true; }}, {"--headless", [&] { o.headless = o.demo = true; }}, {"--validate", [&] { o.validate = true; }},
        {"--bench", [&] { o.bench = o.headless = true; }}, {"--list", [&] { o.list = o.headless = true; }}, {"--tests-only", [&] { o.nogame = o.demo = true; }}, {"--vsync", [&] { o.vsync = true; }}, {"--disrupt", [&] { o.disrupt = o.demo = true; }}};
    const std::map<std::string, std::function<void(const std::string&)>> values{
        {"--api", [&](auto& s) { o.api = s; }}, {"--feature-level", [&](auto& s) { o.featureLevel = s; }}, {"--device", [&](auto& s) { o.device = s; }}, {"--test", [&](auto& s) { o.test = s; }}, {"--out", [&](auto& s) { o.out = s; }}, {"--shots", [&](auto& s) { o.shots = s; }}, {"--record", [&](auto& s) { o.record = s; }},
        {"--stability", [&](auto& s) { o.stability = std::stod(s); if (!(o.stability > 0 && o.stability <= 1e5)) throw std::invalid_argument(s); }},
        {"--baseline", [&](auto& s) { o.baseline = s; }}, {"--bench-seconds", [&](auto& s) { o.benchSeconds = std::stod(s); if (!(o.benchSeconds > 0 && o.benchSeconds <= 600)) throw std::invalid_argument(s); }},
        {"--tolerance", [&](auto& s) { o.tolerance = std::stod(s) / 100; if (!(o.tolerance > 0 && o.tolerance < 1)) throw std::invalid_argument(s); }},
        {"--fill-memory", [&](auto& s) { o.fillMemory = std::stoi(s); if (o.fillMemory < 1 || o.fillMemory > 90) throw std::invalid_argument(s); }},
        {"--skip", [&](auto& s) { o.skip = s; }}, {"--allow-fail", [&](auto& s) { o.allowFail = s; }}, {"--inject-fail", [&](auto& s) { o.injectFail = s; }}, {"--inject-lost", [&](auto& s) { o.injectLost = s; }}, {"--inject-hang", [&](auto& s) { o.injectHang = s; }},
        {"--sector", [&](auto& s) { o.sector = std::stoi(s); if (o.sector < 1 || o.sector > kSectorCount) throw std::invalid_argument(s); }},
        {"--seed", [&](auto& s) { o.seed = std::stoull(s); }}, {"--window-ticks", [&](auto& s) { o.ticks = std::stoi(s); if (o.ticks < 1) throw std::invalid_argument(s); }},
        {"--gpu-timeout", [&](auto& s) { o.gpuTimeout = std::stod(s); if (!(o.gpuTimeout > 0)) throw std::invalid_argument(s); }}};
    for (int i = 1; i < c; i++) {
        std::string a = v[i];
        if (a == "--help" || a == "-h") { usage(); return false; }
        if (auto f = flags.find(a); f != flags.end()) { f->second(); continue; }
        auto f = values.find(a);
        if (f == values.end()) throw std::runtime_error("unknown option " + a + " (see --help)");
        if (++i >= c) throw std::runtime_error(a + " needs a value");
        try { f->second(v[i]); } catch (std::logic_error&) { throw std::runtime_error("bad value for " + a + ": " + v[i]); }
    }
    if (o.stability > 0 && (o.sector || o.nogame || o.list || !o.record.empty())) throw std::runtime_error("--stability runs its own workload; it cannot be combined with --sector, --tests-only, --list or --record");
    if (o.bench && (o.sector || o.nogame || o.list || o.validate || o.stability > 0 || !o.record.empty())) throw std::runtime_error("--bench runs its own workload; it cannot be combined with --sector, --tests-only, --list, --validate, --stability or --record");
    if (o.disrupt && (o.bench || o.list || !o.record.empty())) throw std::runtime_error("--disrupt cannot be combined with --bench, --list or --record");
    if (o.fillMemory && (!(o.stability > 0) || o.api == "opencl")) throw std::runtime_error("--fill-memory needs --stability, with --api vulkan, d3d11 or d3d12");
    if (!o.baseline.empty() && !o.bench) throw std::runtime_error("--baseline needs --bench; to compare finished runs use --compare OLD NEW");
    if (!o.featureLevel.empty() && o.api != "d3d11") throw std::runtime_error("--feature-level needs --api d3d11");
    return true;
}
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
int main(int argc, char** argv) {
    auto stop = [](int) { if (gStop) std::_Exit(kIncomplete); gStop = 1; };   // the first signal ends the run cleanly, a second one at once
    std::signal(SIGINT, stop); std::signal(SIGTERM, stop);
    try {
        Options o;
        if (argc > 1 && std::string(argv[1]) == "--compare") {
            if (argc != 4 && !(argc == 6 && std::string(argv[4]) == "--tolerance")) throw std::runtime_error("use: --compare OLD NEW [--tolerance PCT]");
            if (argc == 6) { char *a[] = {argv[0], argv[4], argv[5]}; parse(3, a, o); }
            return compareRuns(stdout, loadRun(argv[2]), loadRun(argv[3]), o.tolerance);
        }
        if (!parse(argc, argv, o)) return kOk;
        for (auto& d : {o.shots, o.record}) if (!d.empty()) std::filesystem::create_directories(d);
        BackendRegistry reg; registerVulkanBackend(reg); registerOpenClBackend(reg, createVulkanRenderer);
#ifdef _WIN32
        registerD3D11Backend(reg); registerD3D12Backend(reg);
#endif
        SdlHost host(o.headless, o.api != "d3d11" && o.api != "d3d12");
        Runner::Factory make = [&](bool fresh) { if (fresh && host.window()) host.open(); return reg.create(o, host.window()); };
        if (o.stability > 0) { StabilityRunner st(o, make, host); int rc = st.run(); if (st.abandoned()) std::_Exit(rc); return rc; }
        if (o.bench) { BenchRunner b(o, make, host); int rc = b.run(); if (b.abandoned()) std::_Exit(rc); return rc; }
        Runner run(o, make, host);
        int rc = o.list ? run.list() : run.run();
        if (run.hung()) { std::fflush(nullptr); std::_Exit(rc); }   // driver threads may still be stuck; a normal exit could block
        return rc;
    } catch (std::exception& e) { std::fprintf(stderr, "error: %s\n", e.what()); return kError; }
}
