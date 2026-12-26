#include "harness/harness.h"
#include "harness/html.h"
#include "game/sectors.h"
#include <algorithm>
#include <cstdarg>
#include <ctime>
#include <filesystem>
#include <numeric>

const char* statusName(Status s) {
    switch (s) { case Status::Pass: return "PASS"; case Status::Fail: return "FAIL"; case Status::Skip: return "SKIPPED"; default: return "NOT RUN"; }
}
void FpsWindow::add(double s, double g) {
    if (skip_ > 0) { skip_--; return; }
    dt_.push_back(s);
    if (g >= 0) { gpu_ += g; gpuN_++; }
}
void FpsWindow::store(Record& r) const {
    r.frames = (int)dt_.size();
    if (dt_.empty()) return;
    double sum = std::accumulate(dt_.begin(), dt_.end(), 0.0);
    r.fps = dt_.size() / sum;
    auto v = dt_; std::sort(v.rbegin(), v.rend());
    size_t n = std::max<size_t>(1, v.size() / 100);
    r.low1 = n / std::accumulate(v.begin(), v.begin() + n, 0.0);
    if (gpuN_) r.gpuMs = gpu_ / gpuN_;
}
Report::Report(const std::string& root, const std::string& tag) {
    char ts[32]; std::time_t t = std::time(nullptr); std::strftime(ts, sizeof ts, "%Y%m%d-%H%M%S", std::localtime(&t));
    std::string base = root + "/" + ts + "-" + tag; std::filesystem::create_directories(root); dir_ = base;
    // create_directory reports whether it made the folder, so parallel runs never share one.
    for (int i = 2; !std::filesystem::create_directory(dir_); i++) dir_ = base + "-" + std::to_string(i);
    log_.reset(std::fopen((dir_ + "/run.log").c_str(), "w"));
    if (!log_) throw std::runtime_error("cannot write " + dir_ + "/run.log");
    sinks_.push_back(std::make_unique<SummarySink>()); sinks_.push_back(std::make_unique<JsonSink>()); sinks_.push_back(std::make_unique<JUnitSink>()); sinks_.push_back(std::make_unique<HtmlSink>());
}
void Report::line(const char* fmt, ...) {
    char ts[16]; std::time_t t = std::time(nullptr); std::strftime(ts, sizeof ts, "%H:%M:%S", std::localtime(&t));
    va_list a, b; va_start(a, fmt); va_copy(b, a);
    std::printf("[%s] ", ts); std::vprintf(fmt, a); std::puts(""); std::fflush(stdout);
    std::fprintf(log_.get(), "[%s] ", ts); std::vfprintf(log_.get(), fmt, b); std::fputc('\n', log_.get()); std::fflush(log_.get());
    va_end(a); va_end(b);
}
int RunResult::count(Status s, int sector) const {
    return (int)std::count_if(rec.begin(), rec.end(), [&](auto& r) { return r.status == s && (!sector || r.info.sector == sector); });
}
int RunResult::known() const { return (int)std::count_if(rec.begin(), rec.end(), [](auto& r) { return r.status == Status::Fail && !r.known.empty(); }); }
std::string jsonString(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += c; }
        else if (c < 32) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += c;
    }
    return o + "\"";
}
static std::string arr(const std::vector<std::string>& v) {
    std::string o = "["; for (size_t i = 0; i < v.size(); i++) o += (i ? "," : "") + jsonString(v[i]); return o + "]";
}
std::string msText(double v) { char b[32]; std::snprintf(b, sizeof b, "%.2f", v); return v < 0 ? "-" : b; }
void SummarySink::print(std::FILE* f, const RunResult& r0, bool full) {
    int P = r0.count(Status::Pass), F = r0.count(Status::Fail), S = r0.count(Status::Skip), N = r0.count(Status::NotRun);
    auto p = [&](const char* fmt, auto... a) { if constexpr (sizeof...(a)) std::fprintf(f, fmt, a...); else std::fputs(fmt, f); };
    p("%s", "\n================ SPACEPIXEL SUMMARY ================\n");
    p("Device : %s\nAPI    : %s\nSeed   : %llu   Score: %d   Deaths: %d   Game hash: %s\n", r0.device.c_str(), r0.api.c_str(), (unsigned long long)r0.seed, r0.score, r0.deaths, r0.gameHash.c_str());
    p("Time   : %.1f s   Validation layers: %s   Mode: %s\n\n", r0.seconds, r0.validate ? "on" : "off", r0.headless ? "headless" : "windowed");
    p("%-38s %-8s %8s %8s %8s\n", "Feature", "Result", "Avg FPS", "1% low", "GPU ms");
    int sec = 0;
    auto result = [](const Record& r) { return r.status == Status::Fail && !r.known.empty() ? "KNOWN" : statusName(r.status); };
    for (auto& r : r0.rec) {
        if (r.info.sector != sec) { sec = r.info.sector; p("--- Sector %d: %s ---\n", sec, sectorInfo(sec).name); }
        if (r.frames) p("%-38s %-8s %8.1f %8.1f %8s\n", r.info.name.c_str(), result(r), r.fps, r.low1, msText(r.gpuMs).c_str());
        else p("%-38s %-8s %8s %8s %8s\n", r.info.name.c_str(), result(r), "-", "-", "-");
    }
    p("%s", "\nFPS is the whole scene's frame rate while the feature was active, not the feature's isolated cost.\n");
    if (r0.capped) p("%s", "NOTE: presentation was limited by vsync, so FPS values are capped.\n");
    if (r0.validate) p("%s", "NOTE: validation layers were on, so FPS values are lower than normal.\n");
    int K = r0.known(), gone = (int)std::count_if(r0.rec.begin(), r0.rec.end(), [](auto& r) { return r.status == Status::Pass && !r.known.empty(); });
    if (F > K) { p("%s", K ? "\nNew failures:\n" : "\nFailures:\n"); for (auto& r : r0.rec) if (r.status == Status::Fail && r.known.empty()) p("  %s: %s\n", r.info.id.c_str(), r.detail.c_str()); }
    if (K) { p("%s", "\nKnown faults of this driver:\n"); for (auto& r : r0.rec) if (r.status == Status::Fail && !r.known.empty()) p("  %s: %s\n    %s\n", r.info.id.c_str(), r.detail.c_str(), r.known.c_str()); }
    if (gone) { p("%s", "\nKnown faults that did not occur, so the driver may have been fixed:\n"); for (auto& r : r0.rec) if (r.status == Status::Pass && !r.known.empty()) p("  %s: %s\n", r.info.id.c_str(), r.known.c_str()); }
    if (S) { p("%s", "\nSkipped:\n"); for (auto& r : r0.rec) if (r.status == Status::Skip) p("  %s: %s\n", r.info.id.c_str(), r.detail.c_str()); }
    p("%s", "\nPer sector:\n");
    for (int s = 1; s <= kSectorCount; s++) if (std::any_of(r0.rec.begin(), r0.rec.end(), [&](auto& r) { return r.info.sector == s; })) p("  Sector %d: %d pass, %d fail, %d skipped\n", s, r0.count(Status::Pass, s), r0.count(Status::Fail, s), r0.count(Status::Skip, s));
    p("\nDriver-reported items no test covers: %zu feature bits, %zu extensions\n", r0.cov.uncoveredFeatures.size(), r0.cov.uncoveredExts.size());
    if (full) {
        for (auto& x : r0.cov.uncoveredFeatures) p("  feature   %s\n", x.c_str());
        for (auto& x : r0.cov.uncoveredExts) p("  extension %s\n", x.c_str());
        if (!r0.cov.untestable.empty()) p("%s", "\nReported by the driver, but with nothing to test:\n");
        for (auto& x : r0.cov.untestable) p("  %s\n", x.c_str());
        p("%s", "\nExtensions promoted to core (exercised through core where a test exists):\n");
        for (auto& x : r0.cov.promotedExts) p("  %s\n", x.c_str());
    } else p("  (listed in summary.txt)\n");
    p("\nPASS %d   FAIL %d   SKIPPED %d   TOTAL %d\n", P, F, S, (int)r0.rec.size());
    if (K) p("Of the failures, %d %s known and %d new\n", K, K == 1 ? "is" : "are", F - K);
    if (!r0.fatal.empty()) p("STOPPED BY AN ERROR: %s\n", r0.fatal.c_str());
    if (N) p("NOT RUN %d (run ended early)\n", N);
}
void SummarySink::write(std::FILE* f, const RunResult& r) const { print(f, r, true); }
void JsonSink::write(std::FILE* f, const RunResult& r0) const {
    int P = r0.count(Status::Pass), F = r0.count(Status::Fail), S = r0.count(Status::Skip), N = r0.count(Status::NotRun);
    std::fprintf(f, "{\n\"fatal\":%s,\"device\":%s,\"api\":%s,\"seed\":%llu,\"score\":%d,\"deaths\":%d,\"game_hash\":%s,\"seconds\":%.2f,\"fps_capped\":%s,\"validation\":%s,\"headless\":%s,\n",
        jsonString(r0.fatal).c_str(), jsonString(r0.device).c_str(), jsonString(r0.api).c_str(), (unsigned long long)r0.seed, r0.score, r0.deaths, jsonString(r0.gameHash).c_str(), r0.seconds,
        r0.capped ? "true" : "false", r0.validate ? "true" : "false", r0.headless ? "true" : "false");
    std::fprintf(f, "\"totals\":{\"pass\":%d,\"fail\":%d,\"skipped\":%d,\"not_run\":%d,\"known_failures\":%d},\n\"tests\":[\n", P, F, S, N, r0.known());
    for (size_t i = 0; i < r0.rec.size(); i++) {
        auto& r = r0.rec[i];
        std::fprintf(f, "{\"id\":%s,\"name\":%s,\"sector\":%d,\"status\":\"%s\",\"detail\":%s", jsonString(r.info.id).c_str(), jsonString(r.info.name).c_str(), r.info.sector, statusName(r.status), jsonString(r.detail).c_str());
        if (!r.known.empty()) std::fprintf(f, ",\"known_fault\":%s", jsonString(r.known).c_str());
        if (r.frames) std::fprintf(f, ",\"frames\":%d,\"avg_fps\":%.2f,\"low1_fps\":%.2f", r.frames, r.fps, r.low1);
        if (r.gpuMs >= 0) std::fprintf(f, ",\"gpu_ms\":%.4f", r.gpuMs);
        std::fprintf(f, "}%s\n", i + 1 < r0.rec.size() ? "," : "");
    }
    std::fprintf(f, "],\n\"uncovered_features\":%s,\n\"uncovered_extensions\":%s\n}\n", arr(r0.cov.uncoveredFeatures).c_str(), arr(r0.cov.uncoveredExts).c_str());
}
std::string xml(const std::string& s, bool lines) { std::string o; for (unsigned char c : s) switch (c) { case '<': o += "&lt;"; break; case '>': o += "&gt;"; break; case '&': o += "&amp;"; break; case '"': o += "&quot;"; break; default: o += c < 32 && !(lines && c == '\n') ? ' ' : (char)c; } return o; }
void JUnitSink::write(std::FILE* f, const RunResult& r0) const {
    std::fprintf(f, "<testsuite name=\"spacepixel %s\" tests=\"%zu\" failures=\"%d\" skipped=\"%d\" time=\"%.2f\">\n", xml(r0.device).c_str(), r0.rec.size(), r0.count(Status::Fail), r0.count(Status::Skip) + r0.count(Status::NotRun), r0.seconds);
    for (auto& r : r0.rec) {
        std::fprintf(f, "<testcase classname=\"sector%d\" name=\"%s\">", r.info.sector, xml(r.info.id).c_str());
        if (r.status == Status::Fail) std::fprintf(f, "<failure message=\"%s\"/>", xml((r.known.empty() ? "" : "known fault of this driver: ") + r.detail).c_str());
        else if (r.status != Status::Pass) std::fprintf(f, "<skipped message=\"%s\"/>", xml(r.status == Status::NotRun ? "not run" : r.detail).c_str());
        std::fputs("</testcase>\n", f);
    }
    std::fputs("</testsuite>\n", f);
}
void Report::html(const std::string& title, const std::string& device, const std::string& api, int verdict, const std::string& result) {
    std::string text; if (File f{std::fopen((dir_ + "/summary.txt").c_str(), "r")}) for (int c; (c = std::fgetc(f.get())) != EOF;) text += (char)c;
    if (File f{std::fopen((dir_ + "/report.html").c_str(), "w")}) writeHtmlText(f.get(), title, device, api, verdict, result, text); else std::fprintf(stderr, "cannot write %s/report.html\n", dir_.c_str());
}
void Report::finish(const RunResult& r) {
    SummarySink::print(stdout, r, false); std::printf("Results: %s\nReport : %s/report.html\n", dir_.c_str(), dir_.c_str()); std::fflush(stdout);
    for (auto& s : sinks_) { File f(std::fopen((dir_ + "/" + s->file()).c_str(), "w")); if (f) s->write(f.get(), r); else std::fprintf(stderr, "cannot write %s/%s\n", dir_.c_str(), s->file()); }
}
