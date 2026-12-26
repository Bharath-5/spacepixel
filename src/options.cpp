#include "options.h"
#include "game/sectors.h"
#include <cstdio>
#include <functional>
#include <map>
#include <stdexcept>

void usage() {
    std::printf("SpacePixel - a space shooter that validates graphics features as you play\n"
        "Without options it opens a window in which everything can be chosen\n"
        "  --quick             check every driver: all tests and a short stress run, on every API and GPU, with one report;\n"
        "                      --api or --device NAME limit it. Works with --headless, --validate, --skip and --allow-known\n"
        "  --play              play the game; ends with a report like every other run\n"
        "  --version           print the version\n"
        "  --devices           list the devices of the chosen --api\n"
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
        "  --allow-known       do not let known faults of this driver change the exit code\n"
        "  --inject-fail ID    corrupt a test's readbacks ('all' for every test) to prove it can fail\n"
        "  --inject-lost ID    simulate a lost device during a test\n"
        "  --inject-hang ID    make the GPU queue wait forever during a test\n"
        "Exit code: 0 passed, 1 a test failed, 2 error, 3 ended early\n"
        "Play: arrows/WASD move, space fires, Esc quits\n", kSectorCount);
}
bool parseOptions(const std::vector<std::string>& v, Options& o) {
    const std::map<std::string, std::function<void()>> flags{
        {"--play", [] {}}, {"--quick", [&] { o.quick = true; }}, {"--demo", [&] { o.demo = true; }}, {"--devices", [&] { o.devices = true; }}, {"--stop-on-eof", [&] { o.stopOnEof = true; }}, {"--headless", [&] { o.headless = o.demo = true; }}, {"--validate", [&] { o.validate = true; }},
        {"--bench", [&] { o.bench = o.headless = true; }}, {"--list", [&] { o.list = o.headless = true; }}, {"--tests-only", [&] { o.nogame = o.demo = true; }}, {"--vsync", [&] { o.vsync = true; }}, {"--disrupt", [&] { o.disrupt = o.demo = true; }}, {"--allow-known", [&] { o.allowKnown = true; }}};
    const std::map<std::string, std::function<void(const std::string&)>> values{
        {"--api", [&](auto& s) { o.api = s; o.apiGiven = true; }}, {"--feature-level", [&](auto& s) { o.featureLevel = s; }}, {"--device", [&](auto& s) { o.device = s; }}, {"--test", [&](auto& s) { o.test = s; }}, {"--out", [&](auto& s) { o.out = s; }}, {"--shots", [&](auto& s) { o.shots = s; }}, {"--record", [&](auto& s) { o.record = s; }},
        {"--stability", [&](auto& s) { o.stability = std::stod(s); if (!(o.stability > 0 && o.stability <= 1e5)) throw std::invalid_argument(s); }},
        {"--baseline", [&](auto& s) { o.baseline = s; }}, {"--bench-seconds", [&](auto& s) { o.benchSeconds = std::stod(s); if (!(o.benchSeconds > 0 && o.benchSeconds <= 600)) throw std::invalid_argument(s); }},
        {"--tolerance", [&](auto& s) { o.tolerance = std::stod(s) / 100; if (!(o.tolerance > 0 && o.tolerance < 1)) throw std::invalid_argument(s); }},
        {"--fill-memory", [&](auto& s) { o.fillMemory = std::stoi(s); if (o.fillMemory < 1 || o.fillMemory > 90) throw std::invalid_argument(s); }},
        {"--skip", [&](auto& s) { o.skip = s; }}, {"--allow-fail", [&](auto& s) { o.allowFail = s; }}, {"--inject-fail", [&](auto& s) { o.injectFail = s; }}, {"--inject-lost", [&](auto& s) { o.injectLost = s; }}, {"--inject-hang", [&](auto& s) { o.injectHang = s; }},
        {"--sector", [&](auto& s) { o.sector = std::stoi(s); if (o.sector < 1 || o.sector > kSectorCount) throw std::invalid_argument(s); }},
        {"--seed", [&](auto& s) { o.seed = std::stoull(s); }}, {"--window-ticks", [&](auto& s) { o.ticks = std::stoi(s); if (o.ticks < 1) throw std::invalid_argument(s); }},
        {"--gpu-timeout", [&](auto& s) { o.gpuTimeout = std::stod(s); if (!(o.gpuTimeout > 0)) throw std::invalid_argument(s); }}};
    for (size_t i = 0; i < v.size(); i++) {
        const std::string& a = v[i];
        if (a == "--version") { std::printf("SpacePixel %s\n", SPACEPIXEL_VERSION); return false; }
        if (a == "--help" || a == "-h") { usage(); return false; }
        if (auto f = flags.find(a); f != flags.end()) { f->second(); continue; }
        auto f = values.find(a);
        if (f == values.end()) throw std::runtime_error("unknown option " + a + " (see --help)");
        if (++i >= v.size()) throw std::runtime_error(a + " needs a value");
        try { f->second(v[i]); } catch (std::logic_error&) { throw std::runtime_error("bad value for " + a + ": " + v[i]); }
    }
    if (o.quick && (o.sector || o.nogame || o.demo != o.headless || o.list || o.devices || o.bench || o.stability > 0 || o.fillMemory || o.disrupt || !(o.test + o.record + o.shots + o.baseline + o.allowFail + o.featureLevel).empty())) throw std::runtime_error("--quick chooses its own tests; it works with --api, --device, --headless, --validate, --skip, --allow-known, --gpu-timeout and --out");
    if (o.stability > 0 && (o.sector || o.nogame || o.list || !o.record.empty())) throw std::runtime_error("--stability runs its own workload; it cannot be combined with --sector, --tests-only, --list or --record");
    if (o.bench && (o.sector || o.nogame || o.list || o.validate || o.stability > 0 || !o.record.empty())) throw std::runtime_error("--bench runs its own workload; it cannot be combined with --sector, --tests-only, --list, --validate, --stability or --record");
    if (o.disrupt && (o.bench || o.list || !o.record.empty())) throw std::runtime_error("--disrupt cannot be combined with --bench, --list or --record");
    if (o.fillMemory && (!(o.stability > 0) || o.api == "opencl")) throw std::runtime_error("--fill-memory needs --stability, with --api vulkan, d3d11 or d3d12");
    if (!o.baseline.empty() && !o.bench) throw std::runtime_error("--baseline needs --bench; to compare finished runs use --compare OLD NEW");
    if (!o.featureLevel.empty() && o.api != "d3d11") throw std::runtime_error("--feature-level needs --api d3d11");
    return true;
}
