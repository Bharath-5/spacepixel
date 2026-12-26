#include "harness/quick.h"
#include "harness/compare.h"
#include "harness/runner.h"
#include <algorithm>
#include <filesystem>

QuickState verdict(const QuickResult& r) {
    auto any = [&](QuickState s) { return std::any_of(r.parts.begin(), r.parts.end(), [&](auto& p) { return p.state == s; }); };
    if (any(QuickState::Bad)) return QuickState::Bad;
    if (r.stopped || any(QuickState::Stopped)) return QuickState::Stopped;
    return any(QuickState::Known) ? QuickState::Known : any(QuickState::Good) ? QuickState::Good : QuickState::Missing;
}
const char* verdictText(QuickState s) {
    switch (s) { case QuickState::Good: return "No problems found"; case QuickState::Known: return "Only known problems"; case QuickState::Bad: return "New problems found"; case QuickState::Stopped: return "Not finished"; default: return "Nothing to test: no GPU driver found"; }
}
int quickExitCode(QuickState s, bool allowKnown) { return s == QuickState::Good || (s == QuickState::Known && allowKnown) ? kOk : s == QuickState::Stopped ? kIncomplete : s == QuickState::Missing ? kError : kTestFailed; }
static const char* word(QuickState s) { switch (s) { case QuickState::Good: return "OK"; case QuickState::Known: return "KNOWN"; case QuickState::Bad: return "PROBLEM"; case QuickState::Missing: return "-"; default: return "STOPPED"; } }

void printQuick(std::FILE* f, const QuickResult& r) {
    std::fprintf(f, "\n================ QUICK CHECK ================\n");
    for (auto& p : r.parts) {
        std::fprintf(f, "%-8s %-12s %s%s%s: %s\n", word(p.state), p.api.c_str(), p.device.c_str(), p.device.empty() || p.what.empty() ? "" : ", ", p.what.c_str(), p.text.c_str());
        for (auto& x : p.problems) std::fprintf(f, "           %s%s: %s\n", x.known.empty() ? "" : "known: ", x.id.c_str(), x.known.empty() ? x.detail.c_str() : x.known.c_str());
    }
    std::fprintf(f, "\nTime  : %d:%02d\nRESULT: %s\n", (int)r.seconds / 60, (int)r.seconds % 60, verdictText(verdict(r)));
}
static std::string plural(size_t n, const char* one) { return std::to_string(n) + " " + one + (n == 1 ? "" : "s"); }

void judge(QuickPart& p, const QuickEnd& e) {
    std::string dir, last, error; const std::string no = "error: not supported: ";
    for (auto& l : e.lines) {
        if (auto i = l.rfind("results in "); i != l.npos) dir = l.substr(i + 11);
        if (auto i = l.find("] START   "); i != l.npos) last = l.substr(i + 10); else if (l.find("] PASS ") != l.npos || l.find("] FAIL ") != l.npos || l.find("] SKIPPED") != l.npos) last.clear();
        if (l.rfind("error: ", 0) == 0) error = l;
    }
    auto bad = [&](const std::string& id, const std::string& detail) { p.state = QuickState::Bad; p.problems.push_back({id, detail, "", ""}); };
    if (dir.empty() && !e.crashed && !e.silent && !e.stopped && error.rfind(no, 0) == 0) { p.state = QuickState::Missing; p.text = "not supported: " + error.substr(no.size()); return; }
    p.state = QuickState::Good; SavedRun r; bool loaded = false;
    if (!dir.empty()) {
        p.folder = std::filesystem::path(dir).filename().string();
        try { r = loadRun(dir, true); loaded = true; if (!r.device.empty()) p.device = r.device; } catch (std::exception& x) { if (!e.crashed && !e.silent && !e.stopped) bad("report", x.what()); }
    }
    size_t pass = 0, skip = 0, known = 0, fresh = 0, open = 0; bool told = false;
    for (auto& t : r.tests) {
        if (t.status == "PASS") pass++; else if (t.status == "SKIPPED") skip += t.detail != kLeftOut; else if (t.status != "FAIL") open++;
        if (t.status == "PASS" || t.status == "FAIL" || (t.status == "SKIPPED" && t.detail != kLeftOut)) p.finished.push_back(t.id);
        if (t.status != "FAIL") continue;
        (t.known.empty() ? fresh : known)++; told |= !r.fatal.empty() && t.detail == r.fatal;
        std::string pics = dir + "/failures/" + t.id; std::error_code x; if (!std::filesystem::exists(pics + "-actual.png", x)) pics.clear();
        p.problems.push_back({t.id, t.detail, t.known, pics});
    }
    std::stable_sort(p.problems.begin(), p.problems.end(), [](auto& a, auto& b) { return a.known.empty() && !b.known.empty(); });   // new ones first
    if (fresh) p.state = QuickState::Bad; else if (known && p.state == QuickState::Good) p.state = QuickState::Known;
    for (auto& x : r.problems) bad("stress", x);
    // Without a report, the log says which tests were done.
    if (!loaded) for (auto& l : e.lines) if (auto i = l.find("] ["); i != l.npos && l.find(kLeftOut) == l.npos) for (const char* w : {"] PASS    ", "] FAIL    ", "] SKIPPED "}) if (auto j = l.find(w, i + 3); j != l.npos) { auto s = l.substr(j + 10); p.finished.push_back(s.substr(0, s.find(' '))); }
    if (!last.empty() && !loaded) p.finished.push_back(last);
    p.broken = (e.crashed || e.silent || !r.fatal.empty()) && !p.finished.empty() && (!loaded || open);
    std::string at = last.empty() ? "" : " in " + last;
    if (!r.fatal.empty()) { if (!told) bad("stopped", r.fatal); }   // a test that ended the run has been counted above, as new or known
    else if (e.silent) bad(last.empty() ? "hang" : last, "nothing happened for too long" + at + ", so the check ended it. The driver probably hangs");
    else if (e.crashed) bad(last.empty() ? "crash" : last, "the program ended without finishing" + at + ". The driver probably crashed it");
    else if (e.stopped || e.code == kIncomplete) { if (p.state != QuickState::Bad) p.state = QuickState::Stopped; }
    else if (!loaded && p.state != QuickState::Bad) bad("start", error.empty() ? "ended with code " + std::to_string(e.code) + " and left no results" : error.substr(7));
    else if (e.code != kOk && p.state == QuickState::Good) bad("result", "ended with code " + std::to_string(e.code) + (error.empty() ? "" : ": " + error.substr(7)));
    if (!r.tests.empty()) p.text = std::to_string(pass) + " passed, " + (fresh ? plural(fresh, "new failure") : "no new failures") + (known ? ", " + plural(known, "known fault") : "") + ", " + std::to_string(skip) + " skipped" + (open ? ", " + std::to_string(open) + " not run" : "");
    else p.text = p.state == QuickState::Good ? "every result was correct" : p.state == QuickState::Stopped ? "ended early" : p.problems.empty() ? "failed" : plural(p.problems.size(), "problem");
}
