// Runner behaviour without a GPU: a scripted backend and a fake clock.
#include "harness/stability.h"
#include "game/sectors.h"
#include <filesystem>
#include <fstream>
#include <iterator>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #x); bad++; } } while (0)

struct Script { std::map<std::string, std::string> act; int creates = 0, fresh = 0, resized = 0, failCreateAt = -1, idleFailures = 0, aborts = 0, shots = 0; mutable int polls = 0; int stressFailAt = -1, stressLostAt = -1; bool stopped = false, idleJob = false; };
struct Fake : Backend {
    Script& s; std::vector<TestInfo> t; std::string cur;
    explicit Fake(Script& x) : s(x) { for (int k = 0; k < 12; k++) t.push_back({"t" + std::to_string(k), "T", k / 6 + 1}); }
    std::string deviceName() const override { return "fake <&\">"; }
    std::string deviceTag() const override { return "fake"; }
    std::string apiName() const override { return "Fake"; }
    bool uncapped() const override { return true; }
    const std::vector<TestInfo>& tests() const override { return t; }
    std::string act(int i) { auto f = s.act.find(t[(size_t)i].id); return f == s.act.end() ? "" : f->second; }
    std::string skipReason(int i) override { return act(i) == "unsupported" ? "no feature" : ""; }
    void run(const char* when) { if (cur == std::string("fail-") + when) throw std::runtime_error("boom"); if (cur == std::string("lost-") + when) throw DeviceLost("lost"); if (cur == std::string("hang-") + when) throw DeviceHung("hung"); if (cur == std::string("block-") + when) for (;;) std::this_thread::sleep_for(std::chrono::hours(1)); }
    void beginTest(int i) override { cur = act(i); if (cur == "skip") throw SkipTest("found late"); run("begin"); }
    void endTest() override { run("end"); cur.clear(); }
    void abortTest() override { s.aborts++; bool h = cur == "fail-then-hang"; cur.clear(); if (h) throw DeviceHung("cleanup hung"); }
    double render(const DrawList&) override { if (cur == "fail-then-hang") throw std::runtime_error("boom"); if (!cur.empty()) run("render"); else if (s.idleFailures > 0) { s.idleFailures--; throw std::runtime_error("surface lost"); } return 1; }
    void resized() override { s.resized++; }
    void screenshot(const std::string&) override { s.shots++; throw std::runtime_error("disk full"); }
    Coverage coverage() override { return {}; }
    void stressStart() override {}
    void stressStop() override { s.stopped = true; }
    StressState stress() const override {
        int n = s.polls++; if (s.stressLostAt >= 0 && n >= s.stressLostAt) throw DeviceLost("lost under load"); bool f = s.stressFailAt >= 0 && n >= s.stressFailAt;
        return {4, {{"a", "Job A", (uint64_t)n + 1, f ? 3u : 0u, f ? "bad \"data\"" : ""}, {"b", "Job B", s.idleJob ? 0u : 5u, 0, ""}}};
    }
};
struct FakeHost : Host {
    double t = 0, dt; int polls = 0, quitAt = -1;
    explicit FakeHost(double d) : dt(d) {}
    Events poll() override { polls++; return {polls == quitAt, polls == 5}; }
    Input input() override { return {}; }
    double now() override { return t += dt / 2; }
};
struct Out { int rc; RunResult r; std::string dir; bool hung; };
static Out go(Script& s, Options o = {}, double dt = 1 / 50., int quitAt = -1) {
    o.demo = true; o.ticks = 20; o.out = "runner_test_results"; FakeHost h(dt); h.quitAt = quitAt;
    Runner r(o, [&](bool fresh) -> std::unique_ptr<Backend> { if (s.creates++ == s.failCreateAt) throw std::runtime_error("no device"); s.fresh += fresh; return std::make_unique<Fake>(s); }, h);
    int rc = r.run(); return {rc, r.result(), r.reportDir(), r.hung()};
}
struct SOut { int rc; StabilityResult r; std::string text, json; };
static std::string slurp(const std::string&);
static SOut soak(Script& s, double minutes, int quitAt = -1) {
    Options o; o.demo = true; o.stability = minutes; o.out = "runner_test_soak"; std::filesystem::remove_all(o.out); FakeHost h(1 / 30.); h.quitAt = quitAt;
    StabilityRunner r(o, [&](bool) { return std::make_unique<Fake>(s); }, h); int rc = r.run(); std::string d; for (auto& e : std::filesystem::directory_iterator(o.out)) d = e.path().string();
    return {rc, r.result(), slurp(d + "/summary.txt"), slurp(d + "/results.json")};
}
static std::string slurp(const std::string& p) { std::ifstream f(p); return {std::istreambuf_iterator<char>(f), {}}; }
static Status st(const Out& o, int i) { return o.r.rec[(size_t)i].status; }

int main() {
    { Script s; auto o = go(s); CHECK(o.rc == kOk && o.r.count(Status::Pass) == 12 && s.resized == 1 && !o.hung); CHECK(o.r.rec[3].frames > 0); }
    { Script s; s.act = {{"t1", "unsupported"}, {"t2", "skip"}, {"t3", "fail-begin"}, {"t4", "fail-render"}, {"t5", "fail-end"}};
      auto o = go(s); CHECK(o.rc == kTestFailed); CHECK(st(o, 1) == Status::Skip && st(o, 2) == Status::Skip); for (int i : {3, 4, 5}) CHECK(st(o, i) == Status::Fail); CHECK(o.r.count(Status::Pass) == 7 && s.aborts == 4 && s.creates == 1);
      auto x = slurp(o.dir + "/junit.xml"); CHECK(x.find("failures=\"3\"") != x.npos && x.find("fake &lt;&amp;&quot;&gt;") != x.npos); CHECK(slurp(o.dir + "/results.json").find("\"fail\":3,\"skipped\":2") != std::string::npos); }
    { Script s; s.act = {{"t2", "lost-begin"}, {"t3", "lost-render"}, {"t7", "hang-end"}, {"t8", "fail-then-hang"}}; auto o = go(s); CHECK(o.rc == kTestFailed && o.r.count(Status::Fail) == 4 && o.r.count(Status::Pass) == 8); CHECK(s.creates == 5 && s.fresh == 2 && o.hung); }
    // An error between tests replaces the device and loses no results.
    { Script s; s.idleFailures = 1; auto o = go(s); CHECK(o.rc == kOk && s.creates == 2 && o.r.count(Status::Pass) == 12); }
    { Script s; s.idleFailures = 1000; auto o = go(s); CHECK(o.rc == kError && !o.r.fatal.empty()); CHECK(std::filesystem::exists(o.dir + "/summary.txt")); }
    // If the device cannot be recreated, finished results are still reported.
    { Script s; s.act = {{"t9", "lost-render"}}; s.failCreateAt = 1; auto o = go(s); CHECK(o.rc == kError && o.r.count(Status::Pass) == 9 && st(o, 9) == Status::Fail && o.r.count(Status::NotRun) == 2); CHECK(slurp(o.dir + "/summary.txt").find("STOPPED BY AN ERROR: no device") != std::string::npos); }
    { Script s; auto o = go(s, {}, 1 / 50., 700); CHECK(o.rc == kIncomplete && o.r.count(Status::NotRun) > 0 && o.r.count(Status::Pass) > 0); }
    { Script s; Options p; p.shots = "unused"; auto o = go(s, p); CHECK(o.rc == kOk && s.shots == 12 + 2 + 1); }   // one per test, sector and victory; screenshot errors are only warnings
    { Script s; s.act = {{"t3", "hang-end"}, {"t5", "fail-end"}}; Options p; p.skip = "t3,t5"; auto o = go(s, p); CHECK(o.rc == kOk && s.creates == 1 && st(o, 3) == Status::Skip && st(o, 5) == Status::Skip && o.r.count(Status::Pass) == 10); }
    { Script s; s.act = {{"t3", "fail-end"}}; Options p; p.allowFail = "t3"; auto o = go(s, p); CHECK(o.rc == kOk && o.r.count(Status::Fail) == 1); }
    { Script a, b; Options p; p.seed = 9; auto x = go(a, p, 1 / 150.), y = go(b, p, 1 / 23.); CHECK(x.r.gameHash == y.r.gameHash && x.r.score == y.r.score); p.seed = 10; Script c; CHECK(go(c, p).r.gameHash != x.r.gameHash); }
#ifndef _WIN32                                           // needs fork
    // A driver call that never returns: the watchdog reports and ends the process.
    { Script s; s.act = {{"t4", "block-render"}}; Options p; p.stallLimit = .5; std::fflush(stdout); std::filesystem::remove_all("runner_test_stall"); p.out = "runner_test_stall";
      pid_t c = fork(); if (!c) { p.demo = true; p.ticks = 20; FakeHost h(1 / 50.); Runner r(p, [&](bool) { return std::make_unique<Fake>(s); }, h); std::_Exit(r.run() + 50); }
      int w = 0; waitpid(c, &w, 0); CHECK(WIFEXITED(w) && WEXITSTATUS(w) == kError); std::string t; for (auto& d : std::filesystem::directory_iterator("runner_test_stall")) t = slurp(d.path().string() + "/summary.txt");
      CHECK(t.find("never returned") != t.npos && t.find("PASS 4   FAIL 1") != t.npos); }
#endif
    { Script s; Options p; p.test = "nope"; bool threw = false; try { go(s, p); } catch (std::exception&) { threw = true; } CHECK(threw); }
    // Stability runs: time limit, wrong results, a lost device, a job that never finishes, and an early exit.
    { Script s; auto o = soak(s, 2); CHECK(o.rc == kOk && o.r.finished && s.stopped && o.r.timeline.size() >= 9 && o.r.seconds >= 120 && o.r.seconds < 121); CHECK(o.text.find("RESULT: STABLE") != o.text.npos && o.json.find("\"result\":\"stable\"") != o.json.npos); }
    { Script s; s.stressFailAt = 6; auto o = soak(s, 1); CHECK(o.rc == kTestFailed && o.text.find("UNSTABLE") != o.text.npos && o.json.find("bad \\\"data\\\"") != o.json.npos); }
    { Script s; s.stressLostAt = 6; auto o = soak(s, 1); CHECK(o.rc == kTestFailed && !o.r.finished && s.stopped && o.text.find("lost under load") != o.text.npos); }
    { Script s; s.idleJob = true; auto o = soak(s, 1); CHECK(o.rc == kTestFailed && o.text.find("never completed") != o.text.npos); }
    { Script s; auto o = soak(s, 1, 300); CHECK(o.rc == kIncomplete && o.text.find("NOT FINISHED") != o.text.npos); }
    { StabilityResult r; for (int i = 0; i < 6; i++) r.timeline.push_back({i * 60., i < 3 ? 100. : 50., 0, 0, 100. + i * 40, 0, 0}); CHECK(r.warnings().size() == 2 && r.problems().empty()); }
    // The last boss must be gone, and nothing may shoot, once the run is won.
    { Game g(3); g.startSector(kSectorCount, 1); g.spawnBoss(); for (int i = 0; i < 300; i++) g.tick({}); CHECK(g.bossAlive()); g.victory(); CHECK(!g.bossAlive()); int d = g.deaths, sc = g.score; for (int i = 0; i < 300; i++) g.tick({}); CHECK(g.deaths == d && g.score >= sc); }
    std::filesystem::remove_all("runner_test_stall"); std::filesystem::remove_all("runner_test_results"); std::filesystem::remove_all("runner_test_soak");
    std::printf(bad ? "%d checks failed\n" : "all runner checks passed\n", bad); return bad != 0;
}
