#include "harness/bench.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace { constexpr int kPasses = 3; }      // spread over the run, so that a short disturbance spoils only one of them
BenchRunner::BenchRunner(const Options& o, Runner::Factory f, Host& h) : opt_(o), host_(h), be_(f(false)) {
    if (!o.baseline.empty()) { base_ = loadRun(o.baseline); if (base_.bench.empty()) throw std::runtime_error(o.baseline + " does not come from --bench"); }   // before measuring, not after
    res_.device = be_->deviceName(); res_.api = be_->apiName();
}
void BenchRunner::measure(size_t i, BenchResult& r) {
    auto w = be_->bench(i); const double share = opt_.benchSeconds / kPasses, batch = std::clamp(share / 10, .005, .06);
    auto time = [&](uint32_t n) { double t = w.run(n); dog_->beat(); if (!(t > 0)) throw std::runtime_error("the measured time is zero"); return t; };
    // Enough rounds that starting and waiting for the GPU no longer matter, and few enough that the driver does not take it for a hang.
    uint32_t n = 1; double t = time(1); while (t < batch * .8 && n < 1u << 24) { n = (uint32_t)std::clamp(n * batch / t, n + 1., n * 8.); t = time(n); }
    for (double warm = 0; warm < share * .3;) warm += time(n);   // lets the GPU raise its clock
    std::vector<double> v; for (double sum = 0; v.size() < 10 || (sum < share && v.size() < 100);) { double s = time(n); sum += s; v.push_back(n * w.amount / s); }
    w.check(); std::sort(v.begin(), v.end()); auto at = [&](double q) { return v[(size_t)std::lround(q * (double)(v.size() - 1))]; };
    // Other programs can slow a measurement down, but not make it faster: the best pass counts. The range covers all of them.
    r.low = r.rate > 0 ? std::min(r.low, at(.1)) : at(.1); r.high = std::max(r.high, at(.9)); r.rate = std::max(r.rate, at(.5));
}
template <class F> void BenchRunner::guarded(BenchResult& r, F f) {
    try { f(); }
    catch (SkipTest& e) { r.skipped = e.what(); }
    catch (DeviceLost& e) { r.error = e.what(); r.rate = 0; throw; }
    catch (std::exception& e) { r.error = e.what(); r.rate = 0; }
}
int BenchRunner::run() {
    rep_ = std::make_unique<Report>(opt_.out, be_->deviceTag() + "-bench"); rep_->line("Device: %s (%s)", res_.device.c_str(), res_.api.c_str());
    dog_ = std::make_unique<Watchdog>(opt_.stallLimit > 0 ? opt_.stallLimit : 2 * opt_.gpuTimeout + 10, [this] { if (int rc = exit_; rc >= 0) std::_Exit(rc); res_.fatal = "a graphics driver call never returned"; int rc = finish(); std::fflush(nullptr); std::_Exit(rc); });
    try {
        auto all = be_->benches(); bool found = opt_.test.empty(); if (all.empty()) throw std::runtime_error("this graphics API has no benchmarks");
        for (auto& b : all) res_.bench.push_back({b.id, b.name, b.unit});
        std::vector<bool> wanted; for (auto& b : all) { wanted.push_back(opt_.test.empty() || b.id == opt_.test); found = found || wanted.back(); }
        if (!found) { res_.bench.clear(); throw std::runtime_error("unknown benchmark " + opt_.test); }
        auto ok = [&](size_t i) { return wanted[i] && res_.bench[i].error.empty() && res_.bench[i].skipped.empty(); };
        for (int pass = 0; pass < kPasses && !ended_; pass++) {
            rep_->line("Pass %d of %d", pass + 1, kPasses);
            for (size_t i = 0; i < all.size() && !ended_; i++) if (ok(i)) { ended_ = host_.poll().quit; if (!ended_) guarded(res_.bench[i], [&] { measure(i, res_.bench[i]); }); }
        }
        // Before calling something a regression, measure it again.
        for (size_t k = 0; k < 3 * all.size() && !ended_; k++) if (size_t i = k % all.size(); ok(i))
            if (auto o = std::find_if(base_.bench.begin(), base_.bench.end(), [&](auto& x) { return x.id == all[i].id; }); o != base_.bench.end() && slower(res_.bench[i], *o, opt_.tolerance)) { rep_->line("%s looks slower than before, measuring again", all[i].name.c_str()); guarded(res_.bench[i], [&] { measure(i, res_.bench[i]); }); }
        if (ended_) rep_->line("Run ended early by user");
        std::erase_if(res_.bench, [&](auto& r) { return r.rate <= 0 && r.error.empty() && r.skipped.empty(); });   // not wanted, or not reached
    } catch (DeviceHung& e) { res_.fatal = e.what(); abandoned_ = true; } catch (std::exception& e) { res_.fatal = e.what(); }
    int rc = finish(); exit_ = rc; if (abandoned_) { std::fflush(nullptr); (void)be_.release(); } else be_.reset();
    dog_.reset(); return rc;
}
int BenchRunner::finish() {
    int rc = kOk; for (auto& r : res_.bench) if (!r.error.empty()) rc = kTestFailed;
    auto text = [&](std::FILE* f) {
        std::fprintf(f, "\n================ SPACEPIXEL BENCHMARK ================\nDevice : %s\nAPI    : %s\n\n%-34s %10s %-12s %8s\n", res_.device.c_str(), res_.api.c_str(), "Work", "Rate", "", "Spread");
        for (auto& r : res_.bench) if (r.rate > 0) std::fprintf(f, "%-34s %10.2f %-12s %7.1f%%%s\n", r.name.c_str(), r.rate, r.unit.c_str(), r.spread() * 100, r.spread() > .1 ? "  unsteady: close other programs and repeat" : ""); else std::fprintf(f, "%-34s %s: %s\n", r.name.c_str(), r.error.empty() ? "SKIPPED" : "FAILED", (r.error.empty() ? r.skipped : r.error).c_str());
        if (!res_.fatal.empty()) std::fprintf(f, "\nSTOPPED BY AN ERROR: %s\n", res_.fatal.c_str());
        if (!base_.bench.empty() && !res_.bench.empty() && compareRuns(f, base_, res_, opt_.tolerance) != kOk && rc == kOk) rc = kTestFailed;
    };
    text(stdout); if (std::FILE* f = std::fopen((rep_->dir() + "/summary.txt").c_str(), "w")) { text(f); std::fclose(f); }
    if (std::FILE* f = std::fopen((rep_->dir() + "/results.json").c_str(), "w")) {
        std::fprintf(f, "{\n\"fatal\":%s,\"device\":%s,\"api\":%s,\n\"bench\":[\n", jsonString(res_.fatal).c_str(), jsonString(res_.device).c_str(), jsonString(res_.api).c_str());
        for (size_t i = 0; i < res_.bench.size(); i++) { auto& r = res_.bench[i]; std::fprintf(f, "{\"id\":%s,\"name\":%s,\"unit\":%s,\"rate\":%.6g,\"low\":%.6g,\"high\":%.6g,\"error\":%s,\"skipped\":%s}%s\n", jsonString(r.id).c_str(), jsonString(r.name).c_str(), jsonString(r.unit).c_str(), r.rate, r.low, r.high, jsonString(r.error).c_str(), jsonString(r.skipped).c_str(), i + 1 < res_.bench.size() ? "," : ""); }
        std::fprintf(f, "]\n}\n"); std::fclose(f);
    } else { std::fprintf(stderr, "cannot write %s/results.json\n", rep_->dir().c_str()); if (rc == kOk) rc = kError; }
    bool bad = rc || !res_.fatal.empty(); rep_->html("SpacePixel benchmark", res_.device, res_.api, bad ? 1 : ended_ ? 2 : 0, !res_.fatal.empty() ? "Stopped by an error" : bad ? "Something failed or got slower" : ended_ ? "Ended early" : base_.bench.empty() ? "Finished" : "Nothing got slower");
    std::printf("Results: %s\nReport : %s/report.html\n", rep_->dir().c_str(), rep_->dir().c_str()); std::fflush(stdout); return !res_.fatal.empty() ? kError : rc ? rc : ended_ ? kIncomplete : kOk;
}
