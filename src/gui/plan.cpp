#include "gui/plan.h"
#include "options.h"
#include <cctype>
#include <cstdio>
#include <stdexcept>

static std::string number(double v) { char b[40]; std::snprintf(b, sizeof b, "%.10g", v); return b; }

std::vector<std::string> Plan::args() const {
    std::vector<std::string> a;
    auto flag = [&](bool on, const char* n) { if (on) a.push_back(n); };
    auto text = [&](bool on, const char* n, const std::string& v) { if (on && !v.empty()) { a.push_back(n); a.push_back(v); } };
    if (mode == Mode::Compare) { a = {"--compare", before, now}; text(tolerance != 10, "--tolerance", number(tolerance)); return a; }
    if (mode == Mode::Quick) {
        a = {"--quick"}; flag(validate, "--validate"); flag(headless, "--headless"); flag(allowKnown, "--allow-known"); text(true, "--skip", skip);
        text(gpuTimeout != 20, "--gpu-timeout", number(gpuTimeout)); text(true, "--out", out);
        text(true, "--inject-fail", injectFail); text(true, "--inject-lost", injectLost); text(true, "--inject-hang", injectHang); return a;
    }
    flag(mode == Mode::Play, "--play"); flag(mode == Mode::Tests, "--tests-only"); flag(mode == Mode::Demo, "--demo"); flag(mode == Mode::Bench, "--bench");
    text(mode == Mode::Stability, "--stability", number(minutes));
    a.push_back("--api"); a.push_back(api); text(true, "--device", device); text(api == "d3d11", "--feature-level", featureLevel);
    text(game(), "--test", test); text(game() && test.empty() && sector > 0, "--sector", std::to_string(sector));
    text(mode == Mode::Stability, "--test", jobs); text(mode == Mode::Bench, "--test", benches);
    text(canFill() && fillMemory > 0, "--fill-memory", std::to_string(fillMemory));
    text(mode == Mode::Bench && benchSeconds != 1, "--bench-seconds", number(benchSeconds)); text(mode == Mode::Bench, "--baseline", baseline); text(mode == Mode::Bench && !baseline.empty() && tolerance != 10, "--tolerance", number(tolerance));
    flag(canValidate() && validate, "--validate"); flag(canHide() && headless, "--headless"); flag(hasWindow() && vsync, "--vsync"); flag(canDisrupt() && disrupt, "--disrupt");
    text(game() && ticks != 120, "--window-ticks", std::to_string(ticks)); text(game() && seed != 1, "--seed", std::to_string(seed));
    text(game(), "--skip", skip); text(game(), "--allow-fail", allowFail); flag(game() && allowKnown, "--allow-known"); text(game() || mode == Mode::Stability, "--shots", shots); text(canRecord(), "--record", record);
    text(gpuTimeout != 20, "--gpu-timeout", number(gpuTimeout)); text(true, "--out", out);
    text(true, "--inject-fail", injectFail); text(true, "--inject-lost", injectLost); text(true, "--inject-hang", injectHang);
    return a;
}
std::string Plan::problem() const {
    if (mode == Mode::Compare) return before.empty() || now.empty() ? "Choose the two runs to compare" : before == now ? "Choose two different runs" : "";
    try { Options o; parseOptions(args(), o); return ""; } catch (std::exception& e) { return e.what(); }   // the same rules as on the command line
}
std::string commandLine(const std::string& program, const std::vector<std::string>& args) {
    std::string s; auto add = [&](const std::string& x) { if (!s.empty()) s += ' '; s += x.empty() || x.find_first_of(" \t'&()|<>;$*") != std::string::npos ? '"' + x + '"' : x; };
    add(program); for (auto& a : args) add(a); return s;
}
std::string deviceChoice(const std::vector<std::string>& lines, size_t i) {
    auto name = [&](size_t k) { auto& l = lines[k]; auto c = l.find(": "); std::string n = c == l.npos ? l : l.substr(c + 2), soft = kSoftware; if (n.size() > soft.size() && n.compare(n.size() - soft.size(), soft.size(), soft) == 0) n.resize(n.size() - soft.size()); for (auto& x : n) x = (char)std::tolower((unsigned char)x); return n; };
    std::string id = lines[i].substr(0, lines[i].find(": ")), mine = name(i); if (id == "warp" || mine.empty() || mine.find_first_not_of("0123456789") == mine.npos) return id;
    for (size_t k = 0; k < lines.size(); k++) if (k != i && name(k).find(mine) != std::string::npos) return id;
    return lines[i].substr(id.size() + 2, mine.size());
}
