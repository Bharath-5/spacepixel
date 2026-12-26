// Results, FPS statistics and report writing. No graphics API.
#pragma once
#include "backend/backend.h"
#include <cstdio>
#include <memory>
#include <string>
#include <vector>
#include "platform.h"

enum class Status { NotRun, Pass, Fail, Skip };
const char* statusName(Status);
std::string jsonString(const std::string&);
std::string xml(const std::string&, bool lines = false);   // escaped for XML and HTML; lines: keep line breaks
struct Record {
    TestInfo info; Status status = Status::NotRun; std::string detail;
    double fps = 0, low1 = 0, gpuMs = -1; int frames = 0;
    std::string known;                           // why this driver is expected to fail it, whether it did or not
    Pictures pictures;                           // what a failed check saw
};
// Frame-time samples for the window in which one feature is active.
class FpsWindow {
    std::vector<double> dt_; double gpu_ = 0; int gpuN_ = 0, skip_ = 0;
public:
    void reset(int warmup) { dt_.clear(); gpu_ = 0; gpuN_ = 0; skip_ = warmup; }
    void add(double seconds, double gpuMs);
    void store(Record&) const;
    size_t size() const { return dt_.size(); }
};
std::string msText(double ms);   // "-" if negative, meaning not measured
struct RunResult {
    std::vector<Record> rec; Coverage cov;
    std::string device, api, gameHash, fatal;    // fatal: why the run stopped, if it could not continue
    bool capped = false, validate = false, headless = false; uint64_t seed = 0; int score = 0, deaths = 0; double seconds = 0;
    std::string repeat;                          // command that runs one test again, without the test's id at the end
    int count(Status, int sector = 0) const;
    int known() const;                           // failures that are known faults of the driver
};
// Strategy: one class per output format. Add a format by adding a sink in Report's constructor.
struct ReportSink { virtual ~ReportSink() = default; virtual const char* file() const = 0; virtual void write(std::FILE*, const RunResult&) const = 0; };
struct SummarySink : ReportSink { const char* file() const override { return "summary.txt"; } void write(std::FILE*, const RunResult&) const override; static void print(std::FILE*, const RunResult&, bool full); };
struct JsonSink : ReportSink { const char* file() const override { return "results.json"; } void write(std::FILE*, const RunResult&) const override; };
struct JUnitSink : ReportSink { const char* file() const override { return "junit.xml"; } void write(std::FILE*, const RunResult&) const override; };

class Report {
    struct Close { void operator()(std::FILE* f) const { std::fclose(f); } };
    using File = std::unique_ptr<std::FILE, Close>;
    std::string dir_; File log_; std::vector<std::unique_ptr<ReportSink>> sinks_;
public:
    Report(const std::string& root, const std::string& tag);
    void line(const char* fmt, ...) PRINTF_LIKE(2, 3);
    void finish(const RunResult&);
    void html(const std::string& title, const std::string& device, const std::string& api, int verdict, const std::string& result);   // report.html around the finished summary.txt
    const std::string& dir() const { return dir_; }
};
