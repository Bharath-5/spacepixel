// Runner behaviour without a GPU: a scripted backend and a fake clock.
#include "harness/bench.h"
#include "harness/stability.h"
#include "game/sectors.h"
#include <csignal>
#include <filesystem>
#include <fstream>
#include <iterator>
#ifndef _WIN32
#include <sys/wait.h>
#include <unistd.h>
#endif

static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #x); bad++; } } while (0)

struct Script { double costB = 1e-3; bool jitter = false; int runs = 0, measured[2] = {}; std::map<std::string, std::string> act; int creates = 0, fresh = 0, resized = 0, failCreateAt = -1, idleFailures = 0, aborts = 0, shots = 0; mutable int polls = 0; int stressFailAt = -1, stressLostAt = -1; bool stopped = false, idleJob = false; };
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
    void run(const char* when) { if (cur == std::string("fail-") + when) throw std::runtime_error("boom"); if (cur == std::string("lost-") + when) throw DeviceLost("lost"); if (cur == std::string("crash-") + when) { std::fflush(nullptr); std::raise(SIGSEGV); } if (cur == std::string("hang-") + when) throw DeviceHung("hung"); if (cur == std::string("block-") + when) for (;;) std::this_thread::sleep_for(std::chrono::hours(1)); }
    void beginTest(int i) override { cur = act(i); if (cur == "skip") throw SkipTest("found late"); run("begin"); }
    void endTest() override { run("end"); cur.clear(); }
    void abortTest() override { s.aborts++; bool h = cur == "fail-then-hang"; cur.clear(); if (h) throw DeviceHung("cleanup hung"); }
    double render(const DrawList&) override { if (cur == "fail-then-hang") throw std::runtime_error("boom"); if (!cur.empty()) run("render"); else if (s.idleFailures > 0) { s.idleFailures--; throw std::runtime_error("surface lost"); } return 1; }
    void resized() override { s.resized++; }
    void screenshot(const std::string&) override { s.shots++; throw std::runtime_error("disk full"); }
    Coverage coverage() override { return {}; }
    std::vector<BenchInfo> benches() const override { return {{"a", "Work A", "op/s"}, {"b", "Work B", "op/s"}, {"c", "Work C", "op/s"}}; }
    BenchWork bench(size_t i) override {
        if (i == 2) throw SkipTest("no C");
        s.measured[i]++;
        return {[this, i](uint32_t n) { if (act("bench") == "lost" && i) throw DeviceLost("lost"); return .001 + n * (i ? s.costB : 1e-4) * (s.jitter && ++s.runs % 2 ? 1.2 : 1); }, 1, [this, i] { if (act("bench") == "wrong" && i) throw std::runtime_error("wrong picture"); }};
    }
    std::string act(const std::string& k) { auto f = s.act.find(k); return f == s.act.end() ? "" : f->second; }
    void stressStart() override {}
    void stressStop() override { s.stopped = true; }
    StressState stress() const override {
        int n = s.polls++; if (s.stressLostAt >= 0 && n >= s.stressLostAt) throw DeviceLost("lost under load"); bool f = s.stressFailAt >= 0 && n >= s.stressFailAt;
        return {4, {{"a", "Job A", (uint64_t)n + 1, f ? 3u : 0u, f ? "bad \"data\"" : ""}, {"b", "Job B", s.idleJob ? 0u : 5u, 0, ""}}};
    }
};
struct FakeHost : Host {
    double t = 0, dt; int polls = 0, quitAt = -1, disrupted = 0, last = 0;
    void disrupt(int k) override { CHECK(k < 0 || k == disrupted); disrupted++; last = k; }
    explicit FakeHost(double d) : dt(d) {}
    Events poll() override { polls++; return {polls == quitAt, polls == 5}; }
    Input input() override { return {}; }
    double now() override { return t += dt / 2; }
};
struct Out { int rc; RunResult r; std::string dir; bool hung; int disrupted, last; };
static Out go(Script& s, Options o = {}, double dt = 1 / 50., int quitAt = -1) {
    o.demo = true; o.ticks = 20; o.out = "runner_test_results"; FakeHost h(dt); h.quitAt = quitAt;
    Runner r(o, [&](bool fresh) -> std::unique_ptr<Backend> { if (s.creates++ == s.failCreateAt) throw std::runtime_error("no device"); s.fresh += fresh; return std::make_unique<Fake>(s); }, h);
    int rc = r.run(); return {rc, r.result(), r.reportDir(), r.hung(), h.disrupted, h.last};
}
struct SOut { int rc; StabilityResult r; std::string text, json; };
static std::string slurp(const std::string&);
static SOut soak(Script& s, double minutes, int quitAt = -1) {
    Options o; o.demo = true; o.stability = minutes; o.out = "runner_test_soak"; std::filesystem::remove_all(o.out); FakeHost h(1 / 30.); h.quitAt = quitAt;
    StabilityRunner r(o, [&](bool) { return std::make_unique<Fake>(s); }, h); int rc = r.run(); std::string d; for (auto& e : std::filesystem::directory_iterator(o.out)) d = e.path().string();
    return {rc, r.result(), slurp(d + "/summary.txt"), slurp(d + "/results.json")};
}
static std::string slurp(const std::string& p) { std::ifstream f(p); return {std::istreambuf_iterator<char>(f), {}}; }
struct BOut { int rc; SavedRun r; std::string dir, text; };
static BOut bench(Script& s, const std::string& out, const std::string& baseline = "", const std::string& only = "") {
    Options o; o.bench = true; o.out = out; o.baseline = baseline; o.test = only; std::filesystem::remove_all(out); FakeHost h(1 / 30.);
    BenchRunner r(o, [&](bool) { return std::make_unique<Fake>(s); }, h); int rc = r.run(); std::string d; for (auto& e : std::filesystem::directory_iterator(out)) d = e.path().string(); return {rc, r.result(), d, slurp(d + "/summary.txt")};
}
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
    // --disrupt changes the window all the time, replaces the device between the two sectors, and puts the window back at the end.
    { Script s; Options p; p.disrupt = true; auto o = go(s, p); CHECK(o.rc == kOk && s.creates == 2 && !s.fresh && o.disrupted > 20 && o.last == -1 && o.r.count(Status::Pass) == 12); Script n; CHECK(go(n).disrupted == 0 && n.creates == 1); }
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
    // A crash inside a test: the results so far are reported, with the name of the test.
    { Script s; s.act = {{"t4", "crash-render"}}; Options p; std::fflush(stdout); std::filesystem::remove_all("runner_test_stall"); p.out = "runner_test_stall";
      pid_t c = fork(); if (!c) { p.demo = true; p.ticks = 20; FakeHost h(1 / 50.); Runner r(p, [&](bool) { return std::make_unique<Fake>(s); }, h); std::_Exit(r.run() + 50); }
      int w = 0; waitpid(c, &w, 0); std::string t; for (auto& d : std::filesystem::directory_iterator("runner_test_stall")) t = slurp(d.path().string() + "/summary.txt");
      if (WIFEXITED(w)) { CHECK(WEXITSTATUS(w) == kError && t.find("crashed: invalid memory access") != t.npos && t.find("--skip t4") != t.npos && t.find("PASS 4   FAIL 1") != t.npos); } }
#endif
    { Script s; Options p; p.test = "nope"; bool threw = false; try { go(s, p); } catch (std::exception&) { threw = true; } CHECK(threw); }
    // Stability runs: time limit, wrong results, a lost device, a job that never finishes, and an early exit.
    { Script s; auto o = soak(s, 2); CHECK(o.rc == kOk && o.r.finished && s.stopped && o.r.timeline.size() >= 9 && o.r.seconds >= 120 && o.r.seconds < 121); CHECK(o.text.find("RESULT: STABLE") != o.text.npos && o.json.find("\"result\":\"stable\"") != o.json.npos); }
    { Script s; s.stressFailAt = 6; auto o = soak(s, 1); CHECK(o.rc == kTestFailed && o.text.find("UNSTABLE") != o.text.npos && o.json.find("bad \\\"data\\\"") != o.json.npos); }
    { Script s; s.stressLostAt = 6; auto o = soak(s, 1); CHECK(o.rc == kTestFailed && !o.r.finished && s.stopped && o.text.find("lost under load") != o.text.npos); }
    { Script s; s.idleJob = true; auto o = soak(s, 1); CHECK(o.rc == kTestFailed && o.text.find("never completed") != o.text.npos); }
    { Script s; auto o = soak(s, 1, 300); CHECK(o.rc == kIncomplete && o.text.find("NOT FINISHED") != o.text.npos); }
    { StabilityResult r; for (int i = 0; i < 6; i++) r.timeline.push_back({i * 60., i < 3 ? 100. : 50., 0, 0, 100. + i * 40, 0, 0}); CHECK(r.warnings().size() == 2 && r.problems().empty()); }
    { StabilityResult r; auto fill = [&](double leak, double slow) { r.timeline.clear(); uint64_t runs = 0; for (int i = 0; i < 12; i++) { runs += (uint64_t)(600 * (i > 5 ? slow : 1)); r.timeline.push_back({(i + 1) * 60., 100, 0, 0, 200. + i % 2 * 10, runs, 0, 500 + i * leak}); } return r.warnings(); };
      CHECK(fill(0, 1).empty()); auto a = fill(4, 1); CHECK(a.size() == 1 && a[0].find("GPU memory grew") == 0); auto b = fill(0, .5); CHECK(b.size() == 1 && b[0].find("slowed down") != std::string::npos); }
    // Benchmarks: rates, the saved file, a baseline, noise, wrong output and a lost device.
    { const std::string A = "runner_test_bench_a", B = "runner_test_bench_b"; Script s; auto o = bench(s, A); CHECK(o.rc == kOk && o.r.bench.size() == 3 && !o.r.bench[2].skipped.empty()); CHECK(o.r.bench[0].rate > 8000 && o.r.bench[0].rate < 10000 && o.r.bench[1].rate > 900 && o.r.bench[1].rate < 1000);
      auto l = loadRun(o.dir); CHECK(l.device == "fake <&\">" && l.bench.size() == 3 && std::abs(l.bench[1].rate - o.r.bench[1].rate) < .1 && l.bench[2].skipped == "no C");
      { Script t; auto p = bench(t, B, o.dir); CHECK(p.rc == kOk && t.measured[1] == 3 && p.text.find("NOTHING GOT WORSE") != p.text.npos); }
      { Script t; t.costB = 1.05e-3; CHECK(bench(t, B, o.dir).rc == kOk); }
      { Script t; t.costB = 1.3e-3; auto p = bench(t, B, o.dir); CHECK(p.rc == kTestFailed && t.measured[0] == 3 && t.measured[1] == 6 && p.text.find("SLOWER") != p.text.npos && p.text.find("RESULT: WORSE") != p.text.npos); }
      { Script t; t.costB = .7e-3; auto p = bench(t, B, o.dir); CHECK(p.rc == kOk && p.text.find("faster") != p.text.npos); }
      { Script t; t.jitter = true; t.costB = .95e-3; CHECK(bench(t, B, o.dir).rc == kOk); }
      { Script t; t.act = {{"bench", "wrong"}}; auto p = bench(t, B); CHECK(p.rc == kTestFailed && p.r.bench[0].rate > 0 && p.r.bench[1].rate == 0 && p.text.find("wrong picture") != p.text.npos); }
      { Script t; t.act = {{"bench", "lost"}}; auto p = bench(t, B); CHECK(p.rc == kError && p.r.fatal == "lost" && loadRun(p.dir).fatal == "lost"); }
      { Script t; CHECK(bench(t, B, "", "a").r.bench.size() == 1); CHECK(bench(t, B, "", "nope").rc == kError); }
      bool threw = false; try { loadRun("runner_test.cpp"); } catch (std::exception&) { threw = true; } CHECK(threw); std::filesystem::remove_all(A); std::filesystem::remove_all(B); }
    // Comparing two test runs.
    { Script a, b; a.act = {{"t1", "fail-end"}, {"t2", "unsupported"}}; b.act = {{"t3", "fail-end"}, {"t4", "unsupported"}}; auto x = go(a), y = go(b); auto p = loadRun(x.dir), q = loadRun(y.dir); CHECK(p.tests.size() == 12 && p.tests[1].status == "FAIL" && p.tests[1].detail == "boom");
      std::FILE* f = std::fopen("runner_test_cmp.txt", "w"); CHECK(compareRuns(f, p, q, .1) == kTestFailed); std::fclose(f); auto t = slurp("runner_test_cmp.txt"); for (auto w : {"New failures (1):\n  t3: boom", "No longer supported (1):\n  t4", "Fixed (1):\n  t1", "Newly supported (1):\n  t2"}) CHECK(t.find(w) != t.npos);
      f = std::fopen("runner_test_cmp.txt", "w"); CHECK(compareRuns(f, p, p, .1) == kOk); q.tests[3].status = "PASS"; q.tests[4].status = "PASS"; CHECK(compareRuns(f, p, q, .1) == kOk); std::fclose(f); std::filesystem::remove("runner_test_cmp.txt"); }
    // The last boss must be gone, and nothing may shoot, once the run is won.
    { Game g(3); g.startSector(kSectorCount, 1); g.spawnBoss(); for (int i = 0; i < 300; i++) g.tick({}); CHECK(g.bossAlive()); g.victory(); CHECK(!g.bossAlive()); int d = g.deaths, sc = g.score; for (int i = 0; i < 300; i++) g.tick({}); CHECK(g.deaths == d && g.score >= sc); }
    std::filesystem::remove_all("runner_test_stall"); std::filesystem::remove_all("runner_test_results"); std::filesystem::remove_all("runner_test_soak");
    std::printf(bad ? "%d checks failed\n" : "all runner checks passed\n", bad); return bad != 0;
}
