#include "harness/compare.h"
#include "harness/runner.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

namespace {
// Just enough JSON to read our own reports.
struct Json {
    enum Kind { Null, Bool, Number, Text, List, Object } kind = Null; double num = 0; std::string text; std::vector<Json> list; std::map<std::string, Json> obj;
    const Json& at(const std::string& k) const { static const Json none; auto i = obj.find(k); return i == obj.end() ? none : i->second; }
};
class Parser {
    const std::string& s_; size_t i_ = 0; int depth_ = 0;
    [[noreturn]] void bad() const { throw std::runtime_error("not valid JSON at character " + std::to_string(i_)); }
    void space() { while (i_ < s_.size() && std::isspace((unsigned char)s_[i_])) i_++; }
    char peek() { space(); if (i_ >= s_.size()) bad(); return s_[i_]; }
    bool take(char c) { if (peek() != c) return false; i_++; return true; }
    void need(char c) { if (!take(c)) bad(); }
    void word(const char* w) { std::string x = w; if (s_.compare(i_, x.size(), x)) bad(); i_ += x.size(); }
    std::string string() {
        need('"'); std::string o;
        for (;;) {
            if (i_ >= s_.size()) bad();
            char c = s_[i_++]; if (c == '"') return o;
            if (c != '\\') { o += c; continue; }
            if (i_ >= s_.size()) bad();
            c = s_[i_++];
            if (c == 'u') { if (i_ + 4 > s_.size()) bad(); o += (char)std::strtol(s_.substr(i_, 4).c_str(), nullptr, 16); i_ += 4; }   // the reports use this for control characters only
            else o += c == 'n' ? '\n' : c == 't' ? '\t' : c;
        }
    }
    Json value() {
        if (++depth_ > 50) bad();
        Json j; char c = peek();
        if (c == '{') { j.kind = Json::Object; i_++; if (!take('}')) { do { auto k = string(); need(':'); j.obj[k] = value(); } while (take(',')); need('}'); } }
        else if (c == '[') { j.kind = Json::List; i_++; if (!take(']')) { do j.list.push_back(value()); while (take(',')); need(']'); } }
        else if (c == '"') { j.kind = Json::Text; j.text = string(); }
        else if (c == 't') { word("true"); j.kind = Json::Bool; j.num = 1; }
        else if (c == 'f') { word("false"); j.kind = Json::Bool; }
        else if (c == 'n') word("null");
        else { j.kind = Json::Number; const char* b = s_.c_str() + i_; char* e; j.num = std::strtod(b, &e); if (e == b) bad(); i_ += (size_t)(e - b); }
        depth_--; return j;
    }
public:
    explicit Parser(const std::string& s) : s_(s) {}
    Json parse() { auto j = value(); space(); if (i_ != s_.size()) bad(); return j; }
};
}
SavedRun loadRun(const std::string& path, bool stability) {
    auto p = std::filesystem::is_directory(path) ? path + "/results.json" : path; std::ifstream f(p, std::ios::binary); if (!f) throw std::runtime_error("cannot read " + p);
    std::string s{std::istreambuf_iterator<char>(f), {}}; Json j; try { j = Parser(s).parse(); } catch (std::exception& e) { throw std::runtime_error(p + ": " + e.what()); }
    SavedRun r; r.device = j.at("device").text; r.api = j.at("api").text; r.fatal = j.at("fatal").text; r.capped = j.at("fps_capped").num != 0;
    for (auto& t : j.at("tests").list) r.tests.push_back({t.at("id").text, t.at("status").text, t.at("detail").text, t.at("known_fault").text, t.at("avg_fps").num, (int)t.at("frames").num});
    for (auto& b : j.at("bench").list) r.bench.push_back({b.at("id").text, b.at("name").text, b.at("unit").text, b.at("error").text, b.at("skipped").text, b.at("rate").num, b.at("low").num, b.at("high").num});
    for (auto& p : j.at("problems").list) r.problems.push_back(p.text);
    if (stability && j.at("problems").kind == Json::List) return r;
    if (r.tests.empty() && r.bench.empty()) throw std::runtime_error(p + " holds neither test results nor --bench results");
    return r;
}
bool slower(const BenchResult& now, const BenchResult& before, double tol) { return before.rate > 0 && now.rate > 0 && now.rate < before.rate * (1 - tol) && now.high < before.low; }

int compareRuns(std::FILE* f, const SavedRun& a, const SavedRun& b, double tol) {
    if (a.tests.empty() != b.tests.empty()) throw std::runtime_error("one run has test results and the other --bench results; they cannot be compared");
    std::fprintf(f, "\n================ COMPARISON ================\nBefore : %s (%s)\nNow    : %s (%s)\n", a.device.c_str(), a.api.c_str(), b.device.c_str(), b.api.c_str());
    int worse = 0, unsure = 0; if (!b.fatal.empty()) { std::fprintf(f, "The new run was stopped by an error: %s\n", b.fatal.c_str()); worse++; }
    if (!b.bench.empty()) {
        std::fprintf(f, "\n%-34s %12s %12s %9s\n", "Benchmark", "Before", "Now", "Change");
        for (auto& n : b.bench) {
            auto o = std::find_if(a.bench.begin(), a.bench.end(), [&](auto& x) { return x.id == n.id; });
            const char* note = ""; if (!n.error.empty()) { worse++; note = "FAILED"; } else if (o == a.bench.end() || o->rate <= 0) note = "new"; else if (n.rate <= 0) { worse++; note = "NO LONGER RUNS"; } else if (slower(n, *o, tol)) { worse++; note = "SLOWER"; } else if (n.rate < o->rate * (1 - tol)) { unsure++; note = "slower? too unsteady to tell"; } else if (slower(*o, n, tol / (1 + tol))) note = "faster";
            bool both = o != a.bench.end() && o->rate > 0 && n.rate > 0; std::fprintf(f, "%-34s %12.2f %12.2f %8.1f%%  %s %s\n", n.name.c_str(), o == a.bench.end() ? 0. : o->rate, n.rate, both ? (n.rate / o->rate - 1) * 100 : 0., n.unit.c_str(), note);
        }
        for (auto& o : a.bench) if (o.rate > 0 && std::none_of(b.bench.begin(), b.bench.end(), [&](auto& x) { return x.id == o.id; })) std::fprintf(f, "%-34s was not run this time\n", o.name.c_str());
    } else {
        std::vector<std::string> broken, fixed, lost, gained, other, slow; std::map<std::string, const SavedRun::Test*> old; for (auto& t : a.tests) old[t.id] = &t;
        for (auto& t : b.tests) {
            auto i = old.find(t.id); if (i == old.end()) { if (t.status == "FAIL") broken.push_back(t.id + " (new test): " + t.detail); else other.push_back(t.id + ": new test, " + t.status); continue; }
            auto& o = *i->second; old.erase(i);
            if (t.status != o.status) {
                if (t.status == "FAIL") broken.push_back(t.id + ": " + t.detail);
                else if (o.status == "FAIL" && t.status == "PASS") fixed.push_back(t.id);
                else if (o.status == "PASS" && t.status == "SKIPPED") lost.push_back(t.id + ": " + t.detail);
                else if (o.status == "SKIPPED" && t.status == "PASS") gained.push_back(t.id);
                else other.push_back(t.id + ": " + o.status + " -> " + t.status);
            }
            if (!a.capped && !b.capped && o.frames >= 60 && t.frames >= 60 && t.fps < o.fps * (1 - tol)) { char x[160]; std::snprintf(x, sizeof x, "%s: %.0f -> %.0f FPS", t.id.c_str(), o.fps, t.fps); slow.push_back(x); }
        }
        for (auto& [id, t] : old) other.push_back(id + ": not in the new run");
        auto list = [&](const char* title, const std::vector<std::string>& v) { if (v.empty()) return; std::fprintf(f, "\n%s (%zu):\n", title, v.size()); for (auto& x : v) std::fprintf(f, "  %s\n", x.c_str()); };
        list("New failures", broken); list("No longer supported", lost); list("Fixed", fixed); list("Newly supported", gained); list("Lower frame rate, for information; use --bench to be sure", slow); list("Other changes", other);
        worse += (int)(broken.size() + lost.size());
    }
    std::fprintf(f, "\nRESULT: %s\n", worse ? "WORSE" : unsure ? "NOT CERTAIN: the measurements are too unsteady; close other programs and measure both again" : "NOTHING GOT WORSE"); return worse ? kTestFailed : kOk;
}
