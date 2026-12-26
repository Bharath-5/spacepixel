#include "gui/quick_run.h"
#include "gui/child.h"
#include "gui/plan.h"
#include "harness/harness.h"
#include "harness/quick.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>

namespace {
const struct { const char *id, *name; } kApis[] = {{"vulkan", "Vulkan"}, {"opencl", "OpenCL"},
#ifdef _WIN32
    {"d3d11", "Direct3D 11"}, {"d3d12", "Direct3D 12"},
#endif
};
constexpr int kMaxRestarts = 8;
struct Device { size_t api; std::string id, name; };
std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
// Only GPUs, unless a software renderer is asked for.
bool wanted(const Device& d, const std::string& want) {
    bool soft = d.id == "warp" || d.name.find(kSoftware) != std::string::npos; auto n = lower(d.name);
    if (want == "cpu") return soft;
    if (want == "warp") return d.id == "warp";
    if (want == "lavapipe" || want == "llvmpipe") return soft && n.find("llvmpipe") != std::string::npos;
    return !soft && n.find(want) != std::string::npos;
}
}
int runQuick(const Options& o, const std::function<bool()>& stop, bool tell, double silence) {
    Uint64 begin = SDL_GetTicks(); Report rep(o.out, "quick-check"); QuickResult res; double from = 0, share = 0;
    auto progress = [&](double p, const std::string& what) { if (tell) { std::printf("PROGRESS %.3f %s\n", p, what.c_str()); std::fflush(stdout); } };
    auto run = [&](const std::vector<std::string>& args, const std::string& what) {
        QuickEnd e; Child c; if (!c.start(args)) { e.code = 2; e.lines.push_back(std::string("error: cannot start: ") + SDL_GetError()); return e; }
        Uint64 heard = SDL_GetTicks(), asked = 0;
        while (c.running()) {
            for (auto& l : c.poll()) {
                heard = SDL_GetTicks(); e.lines.push_back(l); int a = 0, b = 0;
                if (auto i = l.find("] ["); i != l.npos && SDL_sscanf(l.c_str() + i + 3, "%d/%d]", &a, &b) == 2 && b > 0) {
                    if (auto f = l.find("] FAIL "); f != l.npos) rep.line("  %s", l.substr(f + 2).c_str()); else progress(from + share * a / b, what);
                }
            }
            Uint64 now = SDL_GetTicks();
            if (!asked && stop()) { e.stopped = true; asked = now; c.stop(); }
            else if (asked && c.stopping() && now - asked > 10000) { asked = now; c.stop(); }                    // it does not end by itself
            else if (!asked && now - heard > (Uint64)(silence * 1000)) { e.silent = true; asked = now; c.stop(); c.stop(); }
            if (c.running()) SDL_Delay(5);
        }
        e.code = c.exitCode(); e.crashed = e.code == Child::kCrashed; if (e.stopped) e.crashed = false;
        return e;
    };
    rep.line("Quick check, results in %s", rep.dir().c_str()); progress(0, "Looking for GPUs");
    std::vector<Device> all;
    for (size_t i = 0; i < std::size(kApis) && !stop(); i++) {
        if (o.apiGiven && o.api != kApis[i].id) continue;
        auto e = run({"--devices", "--api", kApis[i].id}, ""); size_t found = 0; std::vector<std::string> lines;
        for (auto& l : e.lines) {
            auto c = l.find(": "); std::string id = l.substr(0, c); if (c == l.npos || (id != "warp" && (id.empty() || id.find_first_not_of("0123456789") != l.npos))) continue;
            lines.push_back(l);
        }
        for (size_t k = 0; k < lines.size(); k++) { auto c = lines[k].find(": "); Device d{i, lines[k].substr(0, c), lines[k].substr(c + 2)}; if (wanted(d, lower(o.device))) { found++; d.id = deviceChoice(lines, k); all.push_back(d); } }
        if (found) continue;
        QuickPart p; p.api = kApis[i].name;
        if (e.code == 0) p.state = QuickState::Missing, p.text = o.device.empty() ? "no GPU driver found" : "no device matches " + o.device; else judge(p, e);
        if (e.stopped) res.stopped = true;
        res.parts.push_back(p); rep.line("%s: %s", p.api.c_str(), p.text.c_str());
    }
    std::vector<std::string> common; auto text = [&](const char* n, const std::string& v) { if (!v.empty()) { common.push_back(n); common.push_back(v); } };
    text("--out", rep.dir()); text("--skip", o.skip); if (o.gpuTimeout != 20) text("--gpu-timeout", std::to_string(o.gpuTimeout));
    for (size_t i = 0; i < all.size() && !stop(); i++) {
        auto& d = all[i]; bool usable = true;
        for (bool stress : {false, true}) {
            if (!usable || stop()) break;
            QuickPart p; p.api = kApis[d.api].name; p.device = d.name; p.what = stress ? "Stress" : "Tests";
            auto what = p.api + " on " + d.name + (stress ? ": stress" : ": all tests");
            from = ((double)i + (stress ? .75 : 0)) / (double)all.size(); share = (stress ? .25 : .75) / (double)all.size();
            rep.line("%s", what.c_str()); progress(from, what);
            std::vector<std::string> a{"--api", kApis[d.api].id, "--device", d.id};
            // The tests need no window; the stress run opens one, so that showing pictures is tested as well.
            if (stress) a.insert(a.end(), {"--stability", "0.1"}); else a.insert(a.end(), {"--tests-only", "--window-ticks", "2", "--headless"});
            if (stress && o.headless) a.push_back("--headless");
            if (o.validate && std::string(kApis[d.api].id) != "opencl") a.push_back("--validate");
            a.insert(a.end(), common.begin(), common.end());
            if (!stress) for (auto& [n, v] : {std::pair{"--inject-fail", o.injectFail}, {"--inject-lost", o.injectLost}, {"--inject-hang", o.injectHang}}) if (!v.empty()) a.insert(a.end(), {n, v});
            auto e = run(a, what); judge(p, e);
            if (stress && !o.headless && p.state == QuickState::Missing && !stop()) {   // some GPUs cannot reach the display, which is no fault
                rep.line("  %s. Again without a window", p.text.c_str()); a.push_back("--headless"); e = run(a, what); judge(p, e); p.text += " (without a window, which this GPU cannot open here)";
            }
            res.stopped |= e.stopped;
            // Where the driver crashed or hung, go on behind that test, as long as that gets any further.
            std::string done = o.skip;
            for (int again = 0; !stress && p.broken && again < kMaxRestarts && !stop(); again++) {
                for (auto& x : p.problems) if (x.known.empty()) rep.line("  PROBLEM %s: %s", x.id.c_str(), x.detail.c_str());
                rep.line("  %s. Going on with the other tests", p.text.c_str()); for (auto& id : p.finished) done += (done.empty() ? "" : ",") + id;
                auto b = a; if (o.skip.empty()) { b.push_back("--skip"); b.push_back(done); } else *(std::find(b.begin(), b.end(), "--skip") + 1) = done;
                QuickPart q; q.api = p.api; q.device = p.device; q.what = "Tests, continued"; res.parts.push_back(std::move(p)); e = run(b, what); judge(q, e); res.stopped |= e.stopped; p = std::move(q);
            }
            usable = p.state != QuickState::Missing;
            if (p.state != QuickState::Good && p.state != QuickState::Known) for (auto& x : p.problems) rep.line("  PROBLEM %s: %s", x.id.c_str(), x.detail.c_str());
            rep.line("  %s", p.text.c_str()); res.parts.push_back(std::move(p));
        }
    }
    res.stopped |= stop(); res.seconds = (double)(SDL_GetTicks() - begin) / 1000; printQuick(stdout, res);
    auto save = [&](const char* name, void (*write)(std::FILE*, const QuickResult&)) {
        auto path = rep.dir() + "/" + name; std::FILE* f = std::fopen(path.c_str(), "w"); if (!f) { std::fprintf(stderr, "cannot write %s\n", path.c_str()); return; }
        write(f, res); std::fclose(f);
    };
    save("summary.txt", printQuick); save("report.html", writeQuickHtml);
    std::printf("Results: %s\nReport : %s/report.html\n", rep.dir().c_str(), rep.dir().c_str()); std::fflush(stdout); return quickExitCode(verdict(res), o.allowKnown);
}
