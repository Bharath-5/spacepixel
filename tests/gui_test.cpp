// Every combination the GUI can produce must be a command line the program accepts, and the GUI must cope with whatever
// the program it starts does. No window or GPU needed.
#include "gui/child.h"
#include "gui/plan.h"
#include "gui/quick_run.h"
#include "harness/quick.h"
#include "options.h"
#include "platform.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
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

// The quick check with this program in the driver's place. FAKE says what it does wrong.
static std::string gFake;
static int fake(const std::vector<std::string>& a) {
    auto value = [&](const char* n) { auto i = std::find(a.begin(), a.end(), n); return i == a.end() || i + 1 == a.end() ? std::string() : *(i + 1); };
    auto end = [](int rc) { std::printf("EXIT %d\n", rc); std::fflush(stdout); return rc; };
    if (holds(a, "--devices")) {
        if (gFake == "none") { std::printf("0: llvmpipe%s\nwarp: Microsoft's software renderer\n", kSoftware); return end(0); }
        if (gFake == "missing") { std::printf("error: %s\n", Unsupported("nothing is installed").what()); return end(2); }
        if (gFake == "list-crash") std::_Exit(77);
        std::printf("a warning: from a library\n0: Good GPU\n1: llvmpipe%s\n", kSoftware); return end(0);
    }
    if (value("--device") != "Good GPU") { std::printf("error: wrong device\n"); return end(2); }   // not its number, which can change
    if (gFake == "old") { std::printf("error: %s\n", Unsupported("this device has 1.2").what()); return end(2); }
    if (gFake == "start") { std::printf("error: vkCreateDevice failed\n"); return end(2); }
    bool stress = holds(a, "--stability"); if (gFake == "no-window" && stress && !holds(a, "--headless")) { std::printf("error: %s\n", Unsupported("no window").what()); return end(2); }
    std::string dir = value("--out") + (stress ? "/stress" : "/tests"); std::filesystem::create_directories(dir);
    bool rest = value("--skip").find("one") != std::string::npos; if (rest) dir += "-rest", std::filesystem::create_directories(dir);
    std::printf("[12:00:00] 3 tests, results in %s\n[12:00:00] [  1/3] START   one\n", dir.c_str()); std::fflush(stdout);
    if (gFake == "crash" && !stress && !rest) std::_Exit(77);
    if (gFake == "hang" && !stress && !rest) for (;;) SDL_Delay(1000);
    if (gFake == "wait") { onInputClosed([] { gEnd = true; }); while (!gEnd) SDL_Delay(5); }
    std::ofstream f(dir + "/results.json"); int rc = 0;
    if (stress) { bool bad = gFake == "unstable"; f << "{\"result\":\"" << (bad ? "unstable" : "stable") << "\",\"device\":\"Good GPU [1.0]\",\"problems\":[" << (bad ? "\"compute: wrong result\"" : "") << "]}"; rc = bad; }
    else {
        bool both = gFake == "both", known = gFake == "known" || both, fresh = gFake == "wrong" || both, fatal = gFake == "fatal" || gFake == "known-fatal"; rc = fatal ? 2 : gFake == "wait" ? 3 : known || fresh;
        f << "{\"fatal\":\"" << (fatal ? "the program crashed: X" : "") << "\",\"device\":\"Good GPU [1.0]\",\"tests\":[{\"id\":\"one\",\"status\":\"" << (known ? "FAIL" : "PASS") << "\",\"detail\":\"d1\"" << (known ? ",\"known_fault\":\"it is known\"" : "")
          << "},{\"id\":\"two\",\"status\":\"" << (fresh || fatal ? "FAIL" : gFake == "wait" ? "NOT RUN" : "PASS") << "\",\"detail\":\"" << (fatal ? "the program crashed: X" : "<wrong>") << "\"" << (gFake == "known-fatal" ? ",\"known_fault\":\"known crash\"" : "") << "},{\"id\":\"three\",\"status\":\"SKIPPED\",\"detail\":\"\"}]}";
    }
    return end(rc);
}
static void quick() {
    std::error_code e; auto root = std::filesystem::temp_directory_path() / ("spacepixel-quick-test-" + std::to_string(SDL_GetPerformanceCounter()));
    struct Case { const char *fake; int code; const char *result, *has; };
    for (auto& c : {Case{"fine", 0, "No problems found", "2 passed, no new failures, 1 skipped"}, {"no-window", 0, "No problems found", "every result was correct (without a window"}, {"known", 1, "Only known problems", "known: one: it is known"}, {"wrong", 1, "New problems found", "two: <wrong>"}, {"both", 1, "New problems found", "1 new failure, 1 known fault"},
        {"fatal", 1, "New problems found", "two: the program crashed: X"}, {"known-fatal", 1, "Only known problems", "known: two: known crash"}, {"crash", 1, "New problems found", "one: the program ended without finishing"}, {"hang", 1, "New problems found", "one: nothing happened for too long"}, {"unstable", 1, "New problems found", "stress: compute: wrong result"},
        {"start", 1, "New problems found", "start: vkCreateDevice failed"}, {"old", 2, "Nothing to test", "not supported: this device has 1.2"}, {"none", 2, "Nothing to test", "no GPU driver found"}, {"missing", 2, "Nothing to test", "nothing is installed"},
        {"list-crash", 1, "New problems found", "crash: the program ended"}, {"wait", 3, "Not finished", "1 passed, no new failures, 1 skipped, 1 not run"}}) {
        std::string name = c.fake; SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "SPACEPIXEL_FAKE", c.fake, true);
        Options o; o.out = (root / name).string(); o.api = "vulkan"; o.apiGiven = true; Uint64 t = SDL_GetTicks();
        int rc = runQuick(o, [&] { return name == "wait" && SDL_GetTicks() - t > 700; }, false, name == "hang" ? 1.5 : 60); CHECK(rc == c.code);
        std::string text, page; for (auto& d : std::filesystem::directory_iterator(o.out)) { std::ifstream a(d.path() / "summary.txt"), b(d.path() / "report.html"); text.assign(std::istreambuf_iterator<char>(a), {}); page.assign(std::istreambuf_iterator<char>(b), {}); }
        if (text.find(c.has) == text.npos || text.find(std::string("RESULT: ") + c.result) == text.npos) { std::printf("%s: missing in the summary: %s / %s\n%s\n", c.fake, c.has, c.result, text.c_str()); bad++; }
        CHECK(page.find(c.result) != page.npos && page.find("</html>") != page.npos && page.find("<wrong>") == page.npos);
        CHECK((name != "crash" && name != "hang") || text.find("Tests, continued: 2 passed") != text.npos);
        CHECK(name != "crash" || text.find("Stress: every result was correct") != text.npos);   // a crash ends only its own part
    }
    std::vector<std::string> l{"0: NV 3050", "1: NV 3050 Ti", "2: Intel(R) UHD (Intel(R) CL)", "3: Twin", "4: twin", "5: llvmpipe" + std::string(kSoftware), "warp: Microsoft's software renderer"};
    const char* choice[] = {"0", "NV 3050 Ti", "Intel(R) UHD (Intel(R) CL)", "3", "4", "llvmpipe", "warp"}; for (size_t i = 0; i < l.size(); i++) CHECK(deviceChoice(l, i) == choice[i]);
    QuickResult r; CHECK(verdict(r) == QuickState::Missing); CHECK(quickExitCode(QuickState::Known, true) == 0 && quickExitCode(QuickState::Known, false) == 1 && quickExitCode(QuickState::Bad, true) == 1);
    std::filesystem::remove_all(root, e);
}

int main(int argc, char** argv) {
    if (argc > 2 && std::string(argv[1]) == "--act") return act(argv[2]);
    if (const char* f = SDL_getenv("SPACEPIXEL_FAKE"); f && argc > 1) { gFake = f; return fake({argv + 1, argv + argc}); }
    children(); quick();
    for (int bits = 0; bits < 64; bits++) {
        Plan p; p.api = "opencl"; p.validate = bits & 1; p.headless = bits & 2; p.allowKnown = bits & 4; if (bits & 8) p.skip = "a,b"; if (bits & 16) p.gpuTimeout = 9; if (bits & 32) p.out = "x", p.injectFail = "all"; p.disrupt = p.vsync = true; p.record = p.shots = "r"; p.test = "t"; p.sector = 2;
        CHECK(p.mode == Mode::Quick && p.problem().empty()); Options o; parseOptions(p.args(), o); CHECK(o.quick && !o.apiGiven && o.validate == p.validate && o.headless == p.headless && o.allowKnown == p.allowKnown && o.skip == p.skip && !o.disrupt);
    }
    for (std::vector<std::string> a : {std::vector<std::string>{"--quick", "--sector", "2"}, {"--quick", "--demo"}, {"--quick", "--bench"}, {"--quick", "--test", "x"}}) { bool threw = false; try { Options o; parseOptions(a, o); } catch (std::exception&) { threw = true; } CHECK(threw); }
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
