// Every combination the GUI can produce must be a command line the program accepts, and the GUI must cope with whatever
// the program it starts does. No window or GPU needed.
#include "gui/child.h"
#include "gui/plan.h"
#include "options.h"
#include "platform.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <set>

static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #x); bad++; } } while (0)
static bool holds(const std::vector<std::string>& a, const char* x) { return std::find(a.begin(), a.end(), x) != a.end(); }

// This test starts itself in place of the real program.
static std::atomic<bool> gEnd{false};
static int act(const std::string& what) {
    if (what != "hang") onInputClosed([] { gEnd = true; });
    std::printf("hello %s\n", what.c_str()); std::fflush(stdout); std::fprintf(stderr, "an error message\n");
    if (what == "crash") std::_Exit(77);                         // ends without saying EXIT, like a crash
    if (what == "many") for (int i = 0; i < 50000; i++) std::printf("line %d\n", i);
    while (what == "wait" && !gEnd) SDL_Delay(5);
    if (what == "hang") for (;;) SDL_Delay(1000);
    std::printf("the end\nEXIT %d\n", what == "wait" ? 3 : 0); return 0;
}
struct Seen { std::vector<std::string> lines; int code = 99; bool ended = false; };
static Seen watch(Child& c, const char* what, int stops) {
    Seen s; if (!c.start({"--act", what})) { std::printf("cannot start: %s\n", SDL_GetError()); return s; }
    for (int i = 0; i < 3000 && c.running(); i++) {              // at most 15 s
        for (auto& l : c.poll()) s.lines.push_back(l);
        if (stops && !s.lines.empty() && i % 40 == 39) { c.stop(); stops--; }
        SDL_Delay(5);
    }
    s.ended = !c.running(); s.code = c.exitCode(); return s;
}
static void children() {
    Child c; auto s = watch(c, "fine", 0); CHECK(s.ended && s.code == 0); CHECK(holds(s.lines, "hello fine") && holds(s.lines, "the end") && holds(s.lines, "an error message")); CHECK(!holds(s.lines, "EXIT 0"));
    s = watch(c, "many", 0); CHECK(s.ended && s.code == 0); CHECK(holds(s.lines, "line 0") && holds(s.lines, "line 49999") && s.lines.size() == 50003);
    s = watch(c, "wait", 1); CHECK(s.ended && s.code == 3);      // asked to stop, it ends by itself and says how
    s = watch(c, "crash", 0); CHECK(s.ended && s.code == Child::kCrashed);
    s = watch(c, "hang", 2); CHECK(s.ended && s.code == Child::kKilled);
    CHECK(c.start({"--act", "hang"})); Uint64 t = SDL_GetTicks(); c.close(); CHECK(!c.running() && SDL_GetTicks() - t < 5000);
}

int main(int argc, char** argv) {
    if (argc > 2 && std::string(argv[1]) == "--act") return act(argv[2]);
    children();
    std::set<std::string> used; int n = 0;
    for (Mode m : {Mode::Play, Mode::Tests, Mode::Demo, Mode::Stability, Mode::Bench}) for (const char* api : {"vulkan", "opencl", "d3d11", "d3d12"}) for (int bits = 0; bits < 1 << 11; bits++) {
        auto on = [&](int i) { return (bits >> i & 1) != 0; }; Plan p; p.mode = m; p.api = api;
        p.validate = on(0); p.headless = on(1); p.vsync = on(2); p.disrupt = on(3); if (on(4)) p.record = "r";
        if (on(5)) p.fillMemory = 50;
        if (on(6)) p.test = p.jobs = p.benches = "x";
        if (on(7)) p.sector = 2;
        if (on(8)) p.baseline = "b", p.tolerance = 5;
        if (on(9)) p.device = "0", p.featureLevel = "10_0", p.skip = p.allowFail = p.shots = p.out = "s";
        if (on(10)) p.allowKnown = true, p.ticks = 5, p.seed = 7, p.minutes = .5, p.benchSeconds = 2, p.gpuTimeout = 9, p.injectFail = p.injectLost = p.injectHang = "all";
        auto a = p.args(); auto why = p.problem(); n++; if (!why.empty()) { std::printf("%s: %s\n", commandLine("spacepixel", a).c_str(), why.c_str()); if (++bad > 5) return 1; continue; }
        for (auto& x : a) if (x.rfind("--", 0) == 0) used.insert(x);
        Options o; parseOptions(a, o); CHECK(!a.empty()); CHECK(o.api == api); CHECK(o.bench == (m == Mode::Bench)); CHECK((o.stability > 0) == (m == Mode::Stability)); CHECK(o.nogame == (m == Mode::Tests));
        CHECK(m != Mode::Play || !o.demo); CHECK(!(o.disrupt && o.headless)); CHECK(!(o.validate && o.api == "opencl")); CHECK(o.disrupt == (p.disrupt && p.canDisrupt()));
        if (on(10) && p.game()) CHECK(o.ticks == 5 && o.seed == 7 && o.allowKnown);
        if (on(10)) CHECK(o.gpuTimeout == 9 && o.injectHang == "all");
    }
    // Everything the command line offers can be chosen, apart from what the GUI uses itself.
    for (const char* x : {"--play", "--demo", "--tests-only", "--stability", "--bench", "--api", "--device", "--feature-level", "--headless", "--validate", "--sector", "--test", "--seed", "--window-ticks", "--disrupt", "--vsync", "--gpu-timeout", "--out",
        "--shots", "--record", "--skip", "--allow-fail", "--allow-known", "--inject-fail", "--inject-lost", "--inject-hang", "--fill-memory", "--baseline", "--tolerance", "--bench-seconds"}) if (!used.count(x)) { std::printf("%s cannot be chosen\n", x); bad++; }
    Plan c; c.mode = Mode::Compare; CHECK(!c.problem().empty()); c.before = "a b"; c.now = c.before; CHECK(!c.problem().empty()); c.now = "c"; CHECK(c.problem().empty()); CHECK(holds(c.args(), "--compare")); CHECK(commandLine("spacepixel", c.args()) == "spacepixel --compare \"a b\" c");
    Plan w; w.api = "vulkan"; w.out = "x"; w.mode = Mode::Stability; w.minutes = -1; CHECK(!w.problem().empty());
    std::printf("%d combinations checked, %d problems\n", n, bad); return bad != 0;
}
