#include "harness/stability.h"
#include "game/sectors.h"
#include "platform.h"
#include <algorithm>
#include <cstdlib>

static constexpr double kTick = 1 / 60.;
static constexpr int kSectorTicks = 45 * 60, kWarpTicks = 150, kCheckTicks = 4 * 60, kCells = 60;

StabilityRunner::StabilityRunner(const Options& o, Runner::Factory f, Host& h) : opt_(o), host_(h), be_(f(false)), game_(o.seed) {
    res_.device = be_->deviceName(); res_.api = be_->apiName(); res_.validate = o.validate; res_.headless = o.headless; res_.wanted = o.stability * 60;
    hud_.cells.assign(kCells, 0); hud_.demo = true; hud_.feature = "STABILITY RUN"; hud_.device = "TESTING " + res_.api + ": " + res_.device;
    sliceLen_ = std::clamp(res_.wanted / 10, 5., 60.);
}
int StabilityRunner::run() {
    rep_ = std::make_unique<Report>(opt_.out, be_->deviceTag() + "-stability");
    rep_->line("Device: %s (%s)", res_.device.c_str(), res_.api.c_str());
    dog_ = std::make_unique<Watchdog>(opt_.stallLimit > 0 ? opt_.stallLimit : 2 * opt_.gpuTimeout + 10, [this] {
        if (int rc = exit_; rc >= 0) std::_Exit(rc);
        res_.fatal = "a graphics driver call never returned"; int rc = finish(); std::fflush(nullptr); std::_Exit(rc);
    });
    start_ = host_.now();
    try {
        be_->stressStart(); auto s = be_->stress(); res_.threads = s.threads; start_ = host_.now();
        rep_->line("Stability run: %.1f minutes, %d threads, %zu kinds of work, results in %s", res_.wanted / 60, s.threads, s.jobs.size(), rep_->dir().c_str());
        loop();
    } catch (DeviceHung& e) { res_.fatal = e.what(); abandoned_ = true; } catch (std::exception& e) { res_.fatal = e.what(); }
    res_.seconds = host_.now() - start_;
    dog_->beat(); be_->stressStop();             // the watchdog covers a worker that never comes back
    try { res_.jobs = be_->stress().jobs; } catch (std::exception& e) { if (res_.fatal.empty()) res_.fatal = e.what(); }
    int rc = finish(); exit_ = rc;
    if (abandoned_) { std::fflush(nullptr); (void)be_.release(); } else be_.reset();
    dog_.reset(); return rc;
}
int StabilityRunner::finish() {
    all_.store(res_.total); res_.capped = !be_->uncapped();
    writeStability(stdout, res_); std::printf("Results: %s\nReport : %s/report.html\n", rep_->dir().c_str(), rep_->dir().c_str()); std::fflush(stdout);
    for (bool json : {false, true}) if (std::FILE* f = std::fopen((rep_->dir() + (json ? "/results.json" : "/summary.txt")).c_str(), "w")) { (json ? writeStabilityJson : writeStability)(f, res_); std::fclose(f); }
    bool bad = !res_.problems().empty(); rep_->html("SpacePixel stability run", res_.device, res_.api, bad ? 1 : res_.finished ? 0 : 2, bad ? "Unstable: problems found" : res_.finished ? "Stable: every result was correct" : "Not finished; no problem found so far");
    return !res_.problems().empty() ? kTestFailed : res_.finished ? kOk : kIncomplete;
}
void StabilityRunner::loop() {
    double last = host_.now(), acc = 0, hudT = 0; int hudN = 0; sliceStart_ = last; slice_.reset(3); all_.reset(3);
    for (;;) {
        dog_->beat();
        auto ev = host_.poll(); if (ev.quit) { rep_->line("Run ended early by user"); if (slice_.size()) closeInterval(); return; }
        if (ev.resized) be_->resized();
        double now = host_.now(), dt = now - last, t = now - start_; last = now;
        if (t >= res_.wanted) { checkpoint(); if (slice_.size()) closeInterval(); res_.finished = true; return; }
        hudT += dt; hudN++; if (hudT > .5) { hud_.fps = hudN / hudT; hudT = 0; hudN = 0; }
        int cell = std::min(kCells - 1, (int)(t / res_.wanted * kCells)); if (!hud_.cells[(size_t)cell]) hud_.cells[(size_t)cell] = 4;
        for (int i = 0; i < cell; i++) if (hud_.cells[(size_t)i] == 4 || !hud_.cells[(size_t)i]) hud_.cells[(size_t)i] = 1;
        int left = (int)(res_.wanted - t); char b[120];
        std::snprintf(b, sizeof b, "STABILITY %d:%02d LEFT   %d THREADS   FAILURES %llu", left / 60, left % 60, res_.threads, (unsigned long long)seenFailures_); hud_.progress = b;
        for (acc += std::min(dt, 10 * kTick); acc >= kTick; acc -= kTick) { script(); game_.tick(game_.autopilot()); }
        game_.draw(dl_, hud_); double gpu = be_->render(dl_); slice_.add(dt, gpu); all_.add(dt, gpu);
        if (now - sliceStart_ >= sliceLen_) {
            closeInterval(); slice_.reset(1);
            if (!opt_.shots.empty()) be_->screenshot(opt_.shots + "/stability" + std::to_string(res_.timeline.size()) + ".ppm");
            sliceStart_ = now; }
    }
}
// Keeps the game varied: all sectors in turn, each with a boss, and a new target every few seconds.
void StabilityRunner::script() {
    if (opt_.disrupt && tick_ % kDisruptTicks == 0) host_.disrupt(tick_ / kDisruptTicks);
    int k = tick_++ % kSectorTicks;
    if (k == 0) { sector_ = sector_ % kSectorCount + 1; game_.retreatBoss(); game_.startSector(sector_, warp_ = kWarpTicks); }
    if (k == kSectorTicks / 2) game_.spawnBoss();
    if (k > kWarpTicks && k % kCheckTicks == 0) checkpoint();
}
void StabilityRunner::checkpoint() {
    auto s = be_->stress(); uint64_t f = 0;      // throws if a worker lost the device
    for (auto& j : s.jobs) { f += j.failures; if (j.failures && !j.error.empty() && !seenFailures_) rep_->line("FAILURE in %s: %s", j.id.c_str(), j.error.c_str()); }
    bool bad = f > seenFailures_; seenFailures_ = f;
    if (bad) for (auto& c : hud_.cells) if (c == 4) c = 2;
    hud_.status = f ? "FAILURES FOUND" : "ALL RESULTS CORRECT"; game_.featureEnd(bad ? 2 : 1); game_.featureBegin();
}
static std::string mb(double v) { char b[32]; std::snprintf(b, sizeof b, "%.0f", v); return v < 0 ? "-" : b; }
void StabilityRunner::closeInterval() {
    Record r; slice_.store(r); auto s = be_->stress(); uint64_t n = 0, f = 0; for (auto& j : s.jobs) { n += j.runs; f += j.failures; }
    res_.timeline.push_back({host_.now() - start_, r.fps, r.low1, r.gpuMs, processMemoryMB(), n, f, be_->gpuMemoryMB(), privateMemoryMB(), ownMemoryMB()}); auto& i = res_.timeline.back();
    rep_->line("%5.1f min  %.1f FPS, 1%% low %.1f, GPU %.2f ms, memory %.0f MB, GPU memory %s MB, %llu jobs done, %llu failures", i.t / 60, i.fps, i.low1, i.gpuMs, i.memMB, mb(i.gpuMB).c_str(), (unsigned long long)n, (unsigned long long)f);
}
std::vector<std::string> StabilityResult::problems() const {
    std::vector<std::string> v; if (!fatal.empty()) v.push_back(fatal);
    for (auto& j : jobs) { if (j.failures) v.push_back(j.id + ": " + std::to_string(j.failures) + " wrong results, first: " + j.error); else if (finished && !j.runs) v.push_back(j.id + ": never completed once"); }
    return v;
}
std::vector<std::string> StabilityResult::warnings() const {
    std::vector<std::string> v; char b[160]; size_t n = timeline.size(); if (n < 4) return v;   // the first interval is warm-up
    double early = (timeline[1].fps + timeline[2].fps) / 2, late = (timeline[n - 2].fps + timeline[n - 1].fps) / 2;
    if (late < early * .75) { std::snprintf(b, sizeof b, "FPS fell from %.0f to %.0f during the run; the GPU may be throttling because of heat or power", early, late); v.push_back(b); }
    // The game's FPS can hide that the stress jobs slow down. The last interval may be very short, so it is left out.
    auto rate = [&](size_t i) { double d = timeline[i].t - timeline[i - 1].t; return d > 0 ? (double)(timeline[i].runs - timeline[i - 1].runs) / d : 0; };
    if (n >= 6) { double x = (rate(1) + rate(2)) / 2, y = (rate(n - 3) + rate(n - 2)) / 2; if (y < x * .75) { std::snprintf(b, sizeof b, "the stress jobs slowed down from %.1f to %.1f per second; the GPU may be throttling because of heat or power", x, y); v.push_back(b); } }
    auto grew = [&](const char* what, double Interval::*m) {
        double a = timeline[1].*m, z = timeline[n - 1].*m; if (a <= 0) return;
        // A large jump, or a small leak that shows as steady growth: every late value above every early one.
        double early = 0, late = 1e30; size_t third = (n - 1) / 3; for (size_t i = 0; i < third; i++) { early = std::max(early, timeline[1 + i].*m); late = std::min(late, timeline[n - 1 - i].*m); }
        if ((z > a * 1.2 && z > a + 64) || (third >= 3 && late > early + 16)) { std::snprintf(b, sizeof b, "%s grew from %.0f to %.0f MB, which may be a leak in the driver or the game", what, a, z); v.push_back(b); }
    };
    grew("memory", &Interval::memMB); grew("private memory", &Interval::privMB); grew("the program's own data", &Interval::ownMB); grew("GPU memory", &Interval::gpuMB);
    return v;
}
void writeStability(std::FILE* f, const StabilityResult& r) {
    auto bad = r.problems(); std::fprintf(f, "\n================ SPACEPIXEL STABILITY ================\nDevice : %s\nAPI    : %s\n", r.device.c_str(), r.api.c_str());
    std::fprintf(f, "Time   : %.1f of %.1f minutes   Threads: %d   Validation layers: %s   Mode: %s\n", r.seconds / 60, r.wanted / 60, r.threads, r.validate ? "on" : "off", r.headless ? "headless" : "windowed");
    std::fprintf(f, "\n%-10s %-50s %12s %10s\n", "Job", "What it does", "Completed", "Failures");
    for (auto& j : r.jobs) std::fprintf(f, "%-10s %-50s %12llu %10llu\n", j.id.c_str(), j.name.c_str(), (unsigned long long)j.runs, (unsigned long long)j.failures);
    std::fprintf(f, "\n%8s %8s %8s %8s %10s %10s %10s %10s %12s\n", "Minute", "Avg FPS", "1% low", "GPU ms", "Memory MB", "Private MB", "Own MB", "GPU MB", "Jobs done");
    for (auto& i : r.timeline) std::fprintf(f, "%8.1f %8.1f %8.1f %8.2f %10.0f %10s %10s %10s %12llu\n", i.t / 60, i.fps, i.low1, i.gpuMs, i.memMB, mb(i.privMB).c_str(), mb(i.ownMB).c_str(), mb(i.gpuMB).c_str(), (unsigned long long)i.runs);
    if (r.total.frames) std::fprintf(f, "%8s %8.1f %8.1f %8.2f\n", "Overall", r.total.fps, r.total.low1, r.total.gpuMs);
    std::fprintf(f, "\nFPS is the game's frame rate while sharing the GPU with the stress jobs.\nMemory is what the process has in RAM, Private what it has reserved, Own only the program's own data without the driver's.\n");
    if (r.capped) std::fprintf(f, "NOTE: presentation was limited by vsync, so FPS values are capped.\n");
    for (auto& w : r.warnings()) std::fprintf(f, "WARNING: %s\n", w.c_str());
    for (auto& b : bad) std::fprintf(f, "FAILED: %s\n", b.c_str());
    std::fprintf(f, "\nRESULT: %s\n", !bad.empty() ? "UNSTABLE" : r.finished ? "STABLE" : "NOT FINISHED (no problem found so far)");
}
void writeStabilityJson(std::FILE* f, const StabilityResult& r) {
    auto arr = [](const std::vector<std::string>& v) { std::string o; for (auto& s : v) o += (o.empty() ? "" : ",") + jsonString(s); return "[" + o + "]"; };
    std::fprintf(f, "{\n\"result\":\"%s\",\"device\":%s,\"api\":%s,\"seconds\":%.1f,\"wanted_seconds\":%.1f,\"threads\":%d,\"avg_fps\":%.2f,\"low1_fps\":%.2f,\"problems\":%s,\"warnings\":%s,\n\"jobs\":[",
        !r.problems().empty() ? "unstable" : r.finished ? "stable" : "not_finished", jsonString(r.device).c_str(), jsonString(r.api).c_str(), r.seconds, r.wanted, r.threads, r.total.fps, r.total.low1, arr(r.problems()).c_str(), arr(r.warnings()).c_str());
    for (size_t i = 0; i < r.jobs.size(); i++) { auto& j = r.jobs[i]; std::fprintf(f, "%s\n{\"id\":%s,\"completed\":%llu,\"failures\":%llu,\"error\":%s}", i ? "," : "", jsonString(j.id).c_str(), (unsigned long long)j.runs, (unsigned long long)j.failures, jsonString(j.error).c_str()); }
    std::fprintf(f, "],\n\"timeline\":[");
    for (size_t i = 0; i < r.timeline.size(); i++) { auto& t = r.timeline[i]; std::fprintf(f, "%s\n{\"seconds\":%.1f,\"avg_fps\":%.2f,\"low1_fps\":%.2f,\"gpu_ms\":%.3f,\"memory_mb\":%.1f,\"private_memory_mb\":%.1f,\"own_memory_mb\":%.3f,\"gpu_memory_mb\":%.1f,\"jobs\":%llu,\"failures\":%llu}", i ? "," : "", t.t, t.fps, t.low1, t.gpuMs, t.memMB, t.privMB, t.ownMB, t.gpuMB, (unsigned long long)t.runs, (unsigned long long)t.failures); }
    std::fprintf(f, "]\n}\n");
}
