// Reads results.json files back and compares two runs, for example before and after a driver update.
#pragma once
#include "harness/harness.h"

struct BenchResult {
    std::string id, name, unit, error, skipped; double rate = 0, low = 0, high = 0;   // the best pass's median, and the range of the samples without the outer 10%
    double spread() const { return rate > 0 ? (high - low) / 2 / rate : 0; }
};
struct SavedRun {
    struct Test { std::string id, status, detail, known; double fps = 0; int frames = 0; };
    std::string device, api, fatal; bool capped = false; std::vector<Test> tests; std::vector<BenchResult> bench;
    std::vector<std::string> problems;           // of a --stability run
};
SavedRun loadRun(const std::string& path, bool stability = false);   // stability: accept such a run too; a results.json, or the folder it is in; throws if it cannot be used
// Slower only if the median fell by more than `tolerance` (0.1 = 10%) and the two ranges do not even touch.
bool slower(const BenchResult& now, const BenchResult& before, double tolerance);
// Prints what changed. Returns kTestFailed if something got worse, otherwise kOk.
int compareRuns(std::FILE*, const SavedRun& before, const SavedRun& now, double tolerance);
