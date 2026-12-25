// Performance run (--bench): measures one kind of GPU work at a time and can compare with an earlier run.
#pragma once
#include "harness/compare.h"
#include "harness/runner.h"

class BenchRunner {
public:
    BenchRunner(const Options&, Runner::Factory, Host&);
    int run();                                   // returns an ExitCode; always writes the report
    const SavedRun& result() const { return res_; }
    bool abandoned() const { return abandoned_; }
private:
    void measure(size_t i, BenchResult&); template <class F> void guarded(BenchResult&, F); int finish();
    Options opt_; Host& host_; std::unique_ptr<Backend> be_; std::unique_ptr<Report> rep_; SavedRun res_, base_; bool abandoned_ = false, ended_ = false; std::atomic<int> exit_{-1}; std::unique_ptr<Watchdog> dog_;
};
