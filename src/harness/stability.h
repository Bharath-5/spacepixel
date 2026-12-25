// Stability run (--stability): the game plays itself for a set time while the backend keeps the GPU busy from
// several threads. Every stress job checks its own output, so silent corruption counts as a failure too.
#pragma once
#include "harness/runner.h"

struct StabilityResult {
    struct Interval { double t, fps, low1, gpuMs, memMB; uint64_t runs, failures; double gpuMB = -1, privMB = -1, ownMB = -1; };
    std::string device, api, fatal; bool capped = false, validate = false, headless = false, finished = false;
    double wanted = 0, seconds = 0; int threads = 0; std::vector<StressStat> jobs; std::vector<Interval> timeline; Record total;
    std::vector<std::string> problems() const;   // reasons to fail
    std::vector<std::string> warnings() const;   // slowdown or memory growth: worth a look, not a failure
};
void writeStability(std::FILE*, const StabilityResult&);
void writeStabilityJson(std::FILE*, const StabilityResult&);

class StabilityRunner {
public:
    StabilityRunner(const Options&, Runner::Factory, Host&);
    int run();                                   // returns an ExitCode; always writes the report
    const StabilityResult& result() const { return res_; }
    bool abandoned() const { return abandoned_; }
private:
    void loop(); void script(); void checkpoint(); void closeInterval(); int finish();
    Options opt_; Host& host_; std::unique_ptr<Backend> be_; std::unique_ptr<Report> rep_; StabilityResult res_;
    Game game_; DrawList dl_; Hud hud_; FpsWindow slice_, all_; int tick_ = 0, sector_ = 0, warp_ = 0;
    double start_ = 0, sliceStart_ = 0, sliceLen_ = 0; uint64_t seenFailures_ = 0; bool abandoned_ = false; std::atomic<int> exit_{-1};
    std::unique_ptr<Watchdog> dog_;
};
