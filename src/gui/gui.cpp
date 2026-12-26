#include "gui/gui.h"
#include "gui/child.h"
#include "gui/plan.h"
#include "game/sectors.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstring>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlrenderer3.h>
#include <imgui_stdlib.h>
#include <map>
#include <memory>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using std::string; using std::vector;
const ImVec4 kGreen{.35f, .85f, .45f, 1}, kRed{1, .42f, .4f, 1}, kAmber{1, .75f, .3f, 1}, kGrey{.6f, .64f, .72f, 1}, kText{.9f, .92f, .96f, 1};

struct ModeInfo { const char *name, *help; };
const ModeInfo kModes[] = {
    {"Check my drivers", "Every test and a short stress run, on every API and GPU of this computer. Takes one to two minutes per GPU"},
    {"Test every feature", "Runs all tests one after another, without playing in between"},
    {"Play the game", "Arrow keys or WASD move, space fires, Esc quits and writes the report"},
    {"Watch it play itself", "The whole game with every test, without your help"},
    {"Stress the GPU", "Loads the GPU from several threads and checks every result"},
    {"Measure speed", "Benchmarks each kind of GPU work; no window"},
    {"Compare two runs", "What got better or worse, for example after a driver update"}};
const Mode kModeOrder[] = {Mode::Quick, Mode::Tests, Mode::Play, Mode::Demo, Mode::Stability, Mode::Bench, Mode::Compare};
struct ApiInfo { const char *id, *name; };
const ApiInfo kApis[] = {{"vulkan", "Vulkan"}, {"opencl", "OpenCL"},
#ifdef _WIN32
    {"d3d11", "Direct3D 11"}, {"d3d12", "Direct3D 12"},
#endif
};
struct Device { string id, name; };
struct Devices { Child child; vector<Device> found; string error; bool asked = false; };
struct Test { string id, name, why; int sector = 0; };           // why: the reason it cannot run here
struct Tests { Child child; vector<Test> found; string key, error; };

string lower(string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
fs::path path8(const string& s) { return fs::path(std::u8string(s.begin(), s.end())); }      // the GUI's text is UTF-8
string text8(const fs::path& p) { auto s = p.u8string(); return string(s.begin(), s.end()); }
bool has(const string& s, const char* w) { return s.find(w) != string::npos; }

class Gui {
    Plan p_; Child run_; std::map<string, Devices> devices_; Tests tests_; std::deque<string> log_; vector<string> runs_;
    string dir_, report_, search_, result_; ImVec4 resultColor_ = kText; int done_ = 0, total_ = 0, pass_ = 0, fail_ = 0, known_ = 0, skip_ = 0; float progress_ = -1; Uint64 started_ = 0, ended_ = 0; bool onlyProblems_ = false, ran_ = false; double minutes_ = 0; Mode mode_ = Mode::Quick; string now_;

    static void label(const char* t, const char* help = nullptr) {
        ImGui::AlignTextToFramePadding(); ImGui::TextUnformatted(t); if (help) ImGui::SetItemTooltip("%s", help);
        ImGui::SameLine(ImGui::GetFontSize() * 9); ImGui::SetNextItemWidth(-FLT_MIN);
    }
    static void field(const char* t, string& v, const char* hint, const char* help) { label(t, help); ImGui::InputTextWithHint((string("##") + t).c_str(), hint, &v); }
    static void check(const char* t, bool& v, bool can, const char* help) {
        ImGui::BeginDisabled(!can); bool off = false; ImGui::Checkbox(t, can ? &v : &off); ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip("%s", help);
    }
    static void number(const char* t, double& v, double least, double most, const char* unit, const char* help) { label(t, help); if (ImGui::InputDouble((string("##") + t).c_str(), &v, 1, 5, unit)) v = std::clamp(v, least, most); }
    static void number(const char* t, int& v, int least, int most, const char* help) { label(t, help); if (ImGui::InputInt((string("##") + t).c_str(), &v)) v = std::clamp(v, least, most); }

    void findRuns() {
        runs_.clear(); std::error_code e; fs::path root = p_.out.empty() ? fs::path("results") : path8(p_.out);
        for (fs::directory_iterator i(root, e), end; !e && i != end; i.increment(e)) if (std::error_code x; fs::exists(i->path() / "results.json", x)) runs_.push_back(text8(i->path()));
        std::sort(runs_.rbegin(), runs_.rend());                 // names start with the date: newest first
    }
    void chooseRun(const char* t, string& v, const char* help, bool none) {
        label(t, help); if (!ImGui::BeginCombo((string("##") + t).c_str(), v.empty() ? (none ? "None" : "Choose a run") : text8(path8(v).filename()).c_str())) return;
        if (ImGui::IsWindowAppearing()) findRuns();
        if (none && ImGui::Selectable("None", v.empty())) v.clear();
        for (auto& r : runs_) if (ImGui::Selectable(text8(path8(r).filename()).c_str(), r == v)) v = r;
        if (runs_.empty()) ImGui::TextDisabled("No finished runs in the results folder");
        ImGui::EndCombo();
    }
    Devices& devices() {
        auto& d = devices_[p_.api]; if (!d.asked) { d.asked = true; if (!d.child.start({"--devices", "--api", p_.api})) d.error = SDL_GetError(); }
        return d;
    }
    void deviceMenu() {
        auto& d = devices(); string now = "Automatic (the best one)"; for (auto& x : d.found) if (x.id == p_.device) now = x.name;
        label("Device", "The GPU or software renderer to test"); if (ImGui::BeginCombo("##device", now.c_str())) {
            if (ImGui::Selectable("Automatic (the best one)", p_.device.empty())) p_.device.clear();
            for (auto& x : d.found) { ImGui::PushID(x.id.c_str()); if (ImGui::Selectable(x.name.c_str(), x.id == p_.device)) p_.device = x.id; ImGui::PopID(); }
            ImGui::Separator(); if (ImGui::Selectable("Look again")) { d.asked = false; d.found.clear(); d.error.clear(); p_.device.clear(); }
            ImGui::EndCombo();
        }
        if (d.child.running()) ImGui::TextDisabled("Looking for devices..."); else if (!d.error.empty()) { ImGui::PushStyleColor(ImGuiCol_Text, kAmber); ImGui::TextWrapped("%s", d.error.c_str()); ImGui::PopStyleColor(); }
    }
    void testMenu() {
        string now = !p_.test.empty() ? p_.test : p_.sector ? "Sector " + std::to_string(p_.sector) + ": " + sectorInfo(p_.sector).name : "All";
        label("Tests", "All of them, one sector, or a single test"); if (!ImGui::BeginCombo("##tests", now.c_str(), ImGuiComboFlags_HeightLarge)) return;
        string key = p_.api + "/" + p_.device + "/" + p_.featureLevel;
        if (tests_.key != key) { tests_.key = key; tests_.found.clear(); tests_.error.clear(); Plan q; q.api = p_.api; q.device = p_.device; q.featureLevel = p_.featureLevel; auto a = q.args(); a[0] = "--list"; if (!tests_.child.start(a)) tests_.error = SDL_GetError(); }
        ImGui::SetNextItemWidth(-FLT_MIN); if (ImGui::IsWindowAppearing()) { search_.clear(); ImGui::SetKeyboardFocusHere(); } ImGui::InputTextWithHint("##search", "Search", &search_); string want = lower(search_);
        if (want.empty() && ImGui::Selectable("All", p_.test.empty() && !p_.sector)) p_.test.clear(), p_.sector = 0;
        if (tests_.child.running()) ImGui::TextDisabled("Asking the driver what it supports...");
        if (!tests_.error.empty()) ImGui::TextColored(kAmber, "%s", tests_.error.c_str());
        int sector = 0;
        for (auto& t : tests_.found) {
            if (!want.empty() && !has(lower(t.id + " " + t.name), want.c_str())) continue;
            if (t.sector != sector) { sector = t.sector; string s = "Sector " + std::to_string(sector) + ": " + sectorInfo(sector).name; ImGui::Separator(); if (ImGui::Selectable(s.c_str(), p_.test.empty() && p_.sector == sector)) p_.test.clear(), p_.sector = sector; }
            ImGui::PushStyleColor(ImGuiCol_Text, t.why.empty() ? kText : kGrey); if (ImGui::Selectable(("    " + t.id).c_str(), p_.test == t.id)) p_.test = t.id, p_.sector = 0; ImGui::PopStyleColor();
            ImGui::SetItemTooltip("%s%s%s", t.name.c_str(), t.why.empty() ? "" : "\nWill be skipped: ", t.why.c_str());
        }
        ImGui::EndCombo();
    }
    void settings() {
        ImGui::SeparatorText("What to do");
        for (size_t i = 0; i < std::size(kModes); i++) { if (ImGui::RadioButton(kModes[i].name, p_.mode == kModeOrder[i])) { p_.mode = kModeOrder[i]; findRuns(); if (p_.mode == Mode::Compare && runs_.size() > 1 && p_.before.empty() && p_.now.empty()) p_.now = runs_[0], p_.before = runs_[1]; } ImGui::SetItemTooltip("%s", kModes[i].help); if (i % 2 == 0) ImGui::SameLine(ImGui::GetFontSize() * 14); }
        ImGui::PushStyleColor(ImGuiCol_Text, kGrey); for (size_t i = 0; i < std::size(kModes); i++) if (kModeOrder[i] == p_.mode) ImGui::TextWrapped("%s", kModes[i].help); ImGui::PopStyleColor();
        if (p_.mode == Mode::Compare) {
            ImGui::SeparatorText("Runs"); chooseRun("Before", p_.before, "The older run", false); chooseRun("Now", p_.now, "The newer run", false);
            number("Tolerance", p_.tolerance, .1, 99, "%.1f %%", "How much slower counts as worse"); field("Results folder", p_.out, "results", "Where to look for runs"); return;
        }
        if (p_.mode != Mode::Quick) {
        ImGui::SeparatorText("What to test");
        const char* api = p_.api.c_str(); for (auto& a : kApis) if (p_.api == a.id) api = a.name;
        label("API"); if (ImGui::BeginCombo("##api", api)) { for (auto& a : kApis) if (ImGui::Selectable(a.name, p_.api == a.id) && p_.api != a.id) { p_.api = a.id; p_.device.clear(); p_.test.clear(); p_.sector = 0; p_.jobs.clear(); p_.benches.clear(); } ImGui::EndCombo(); }
        deviceMenu();
        if (p_.api == "d3d11") { label("Feature level", "Test Direct3D 11 as an older GPU would run it"); if (ImGui::BeginCombo("##level", p_.featureLevel.empty() ? "Highest" : p_.featureLevel.c_str())) { for (const char* l : {"", "11_1", "11_0", "10_1", "10_0", "9_3", "9_2", "9_1"}) if (ImGui::Selectable(*l ? l : "Highest", p_.featureLevel == l)) p_.featureLevel = l; ImGui::EndCombo(); } }
        if (p_.game()) testMenu();
        if (p_.mode == Mode::Stability) {
            number("Minutes", p_.minutes, .1, 1e5, "%.1f", "How long to stress the GPU"); field("Kinds of work", p_.jobs, "all", "Only these, separated by commas, e.g. churn. A wrong name lists the right ones");
            ImGui::BeginDisabled(!p_.canFill()); label("Fill memory", "Also fill this much of the free GPU memory and keep checking it"); ImGui::SliderInt("##fill", &p_.fillMemory, 0, 90, p_.fillMemory ? "%d %%" : "off", ImGuiSliderFlags_AlwaysClamp); ImGui::EndDisabled();
        }
        if (p_.mode == Mode::Bench) { field("Benchmark", p_.benches, "all", "The id of a single benchmark"); number("Seconds each", p_.benchSeconds, .1, 600, "%.1f", "Longer is steadier"); chooseRun("Compare with", p_.baseline, "An earlier benchmark; anything slower is reported", true); if (!p_.baseline.empty()) number("Tolerance", p_.tolerance, .1, 99, "%.1f %%", "How much slower counts as worse"); }
        }
        ImGui::SeparatorText("How to run it");
        check("Check API use", p_.validate, p_.canValidate(), "Validation layers: any wrong use of the API fails the test. They must be installed. Not for OpenCL and benchmarks"); ImGui::SameLine(ImGui::GetFontSize() * 14);
        check("Without a window", p_.headless, p_.canHide(), "Tests that need a window are skipped");
        check("Limit FPS (vsync)", p_.vsync, p_.hasWindow(), "Draws no faster than the display shows. Needs a window"); ImGui::SameLine(ImGui::GetFontSize() * 14);
        check("Disturb the window", p_.disrupt, p_.canDisrupt(), "Resizes, minimizes, hides and maximizes the window and toggles full screen all the time, and recreates the device between sectors");
        if (ImGui::CollapsingHeader("More options")) {
            if (p_.game()) { number("Time per test", p_.ticks, 1, 100000, "In 1/60 seconds"); number("Seed", p_.seed, 0, 2000000000, "The same seed plays the same game"); field("Skip", p_.skip, "test, test", "Do not run these, for example because the driver hangs in them"); field("Known failures", p_.allowFail, "test, test", "These may fail without failing the run"); }
            if (p_.mode == Mode::Quick) field("Skip", p_.skip, "test, test", "Do not run these, for example because the driver hangs in them");
            if (p_.game() || p_.mode == Mode::Quick) check("Accept known driver faults", p_.allowKnown, true, "The run counts as passed if nothing else fails");
            number("GPU timeout", p_.gpuTimeout, 1, 3600, "%.0f s", "After this long without finishing, the GPU counts as hung");
            field("Results folder", p_.out, "results", "Every run gets its own folder in here");
            if (p_.game() || p_.mode == Mode::Stability) field("Screenshots to", p_.shots, "off", "A folder for a picture of every test");
            if (p_.mode == Mode::Demo) { ImGui::BeginDisabled(!p_.canRecord()); field("Record to", p_.record, "off", "A folder for 20 pictures per second. Not together with disturbing the window"); ImGui::EndDisabled(); }
        }
        if (ImGui::CollapsingHeader("Simulate faults")) {
            ImGui::PushStyleColor(ImGuiCol_Text, kGrey); ImGui::TextWrapped("Proves that a fault would be noticed. These runs are meant to fail."); ImGui::PopStyleColor();
            field("Wrong results", p_.injectFail, "off", "The id of a test, or all"); field("Lost device", p_.injectLost, "off", "The id of a test"); field("Hanging GPU", p_.injectHang, "off", "The id of a test");
        }
    }
    void start() {
        log_.clear(); dir_.clear(); result_.clear(); done_ = total_ = pass_ = fail_ = known_ = skip_ = 0; report_.clear(); now_.clear(); progress_ = p_.runs() ? 0.f : -1.f; minutes_ = p_.minutes; mode_ = p_.mode; ran_ = true; started_ = ended_ = SDL_GetTicks();
        if (!run_.start(p_.args())) { result_ = string("Could not start: ") + SDL_GetError(); resultColor_ = kRed; }
    }
    void read(const string& l) {
        if (l.rfind("PROGRESS ", 0) == 0) { progress_ = SDL_clamp((float)SDL_atof(l.c_str() + 9), 0.f, 1.f); auto i = l.find(' ', 9); now_ = i == string::npos ? "" : l.substr(i + 1); return; }
        if (l.rfind("RESULT: ", 0) == 0 && mode_ == Mode::Quick) now_ = l.substr(8);
        log_.push_back(l); if (log_.size() > 20000) log_.pop_front();
        if (auto i = l.rfind("results in "); i != string::npos) dir_ = l.substr(i + 11);
        if (l.rfind("Results: ", 0) == 0) dir_ = l.substr(9);
        if (l.rfind("Report : ", 0) == 0) report_ = l.substr(9);
        if (auto i = l.find("] ["); i != string::npos) {         // "[12:00:00] [ 12/127] PASS    name"
            int a = 0, b = 0; char w[8] = {}; if (SDL_sscanf(l.c_str() + i + 3, "%d/%d] %7s", &a, &b, w) == 3 && b > 0) {
                string s = w; bool end = true; if (s == "PASS") pass_++; else if (s == "FAIL") fail_++, known_ += has(l, " [known fault: "); else if (s == "SKIPPED") skip_++; else end = false;
                total_ = b; if (end) { done_ = pass_ + fail_ + skip_; progress_ = std::min(1.f, (float)done_ / (float)b); }
            }
        }
        if (mode_ == Mode::Stability && l.size() > 11) { float m = 0; if (SDL_sscanf(l.c_str() + 11, "%f min", &m) == 1 && has(l, " min  ")) progress_ = std::min(1.f, m / (float)minutes_); }
    }
    void finish() {
        ended_ = SDL_GetTicks(); int c = run_.exitCode(); bool cmp = mode_ == Mode::Compare; findRuns();
        resultColor_ = c == 0 ? kGreen : (c == 1 && fail_ && fail_ == known_) || c == 3 || c == Child::kKilled ? kAmber : kRed;
        if (mode_ == Mode::Quick && c >= 0 && has(log_.empty() ? "" : report_, "report.html")) { result_ = now_; bool known = now_ == "Only known problems"; resultColor_ = known || c == 3 || c == 2 ? kAmber : c == 0 ? kGreen : kRed; if (c != 3) progress_ = 1; return; }
        result_ = c == 0 ? (cmp ? "Nothing got worse" : mode_ == Mode::Bench ? "Finished" : "Passed") : c == 1 ? (cmp || mode_ == Mode::Bench ? "Something got worse or failed" : mode_ == Mode::Stability ? "Problems found" : fail_ == known_ && fail_ ? "Only known faults of this driver" : "Some tests failed")
            : c == 2 ? "Stopped by an error, see the last lines" : c == 3 ? "Ended early" : c == Child::kKilled ? "Stopped by force; the report may be missing" : "The program ended without finishing, probably because the driver crashed it";
    }
    static void open(const string& path) {
        std::error_code e; string f = text8(fs::absolute(fs::path(path), e));
#ifndef _WIN32
        string u = "file://"; for (unsigned char c : f) if (std::isalnum(c) || std::strchr("/-_.~", c)) u += (char)c; else { char b[4]; SDL_snprintf(b, sizeof b, "%%%02X", c); u += b; }
        f = u;
#endif
        SDL_OpenURL(f.c_str());
    }
    void output() {
        if (!ran_) { ImGui::SeparatorText("Output"); ImGui::TextWrapped("Choose what to do on the left and press Start. Every setting shows an explanation when you point at it."); return; }
        ImGui::SeparatorText(run_.running() ? "Running" : "Result"); Uint64 s = ((run_.running() ? SDL_GetTicks() : ended_) - started_) / 1000;
        if (run_.running()) ImGui::TextUnformatted(run_.stopping() ? "Stopping..." : mode_ == Mode::Play ? "Playing" : mode_ == Mode::Quick && !now_.empty() ? now_.c_str() : "Running"); else ImGui::TextColored(resultColor_, "%s", result_.c_str());
        ImGui::SameLine(); ImGui::TextDisabled("%d:%02d", (int)(s / 60), (int)(s % 60));
        if (total_) { ImGui::TextColored(kGreen, "%d passed", pass_); ImGui::SameLine(); ImGui::TextColored(fail_ > known_ ? kRed : fail_ ? kAmber : kGrey, "%d failed", fail_); if (known_) { ImGui::SameLine(); ImGui::TextColored(kAmber, "(%d known)", known_); ImGui::SetItemTooltip("Known faults of this driver. The report describes them"); } ImGui::SameLine(); ImGui::TextColored(skip_ ? kAmber : kGrey, "%d skipped", skip_); ImGui::SameLine(); ImGui::TextDisabled("of %d", total_); }
        if (progress_ >= 0 && mode_ != Mode::Bench) ImGui::ProgressBar(progress_, {-FLT_MIN, 0});
        ImGui::BeginDisabled(report_.empty()); if (ImGui::Button("Open report")) open(report_); ImGui::EndDisabled(); ImGui::SetItemTooltip("The results as one page, with pictures of the failures. You can send the file to others"); ImGui::SameLine();
        ImGui::BeginDisabled(dir_.empty()); if (ImGui::Button("Open results folder")) open(dir_); ImGui::EndDisabled(); ImGui::SameLine();
        if (ImGui::Button("Copy output")) { string t; for (auto& l : log_) t += l + "\n"; ImGui::SetClipboardText(t.c_str()); }
        ImGui::SameLine(); ImGui::Checkbox("Only problems", &onlyProblems_);
        ImGui::BeginChild("log", {0, 0}, ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
        auto bad = [](const string& l) { return has(l, "] FAIL ") || has(l, "  FAIL  ") || has(l, "FAILURE") || has(l, "Run stopped") || has(l, "CRASH") || has(l, "VALIDATION: ") || l.rfind("PROBLEM ", 0) == 0 || has(l, "]   PROBLEM ") || l.rfind("error:", 0) == 0; };
        auto show = [&](const string& l) { ImGui::PushStyleColor(ImGuiCol_Text, bad(l) ? (has(l, " [known fault: ") ? kAmber : kRed) : l.rfind("KNOWN ", 0) == 0 ? kAmber : has(l, "SKIPPED") ? kGrey : has(l, "] PASS") ? kGreen : kText); ImGui::TextUnformatted(l.c_str()); ImGui::PopStyleColor(); };
        if (onlyProblems_) { for (auto& l : log_) if (bad(l)) show(l); }
        else { ImGuiListClipper c; c.Begin((int)log_.size()); while (c.Step()) for (int i = c.DisplayStart; i < c.DisplayEnd; i++) show(log_[(size_t)i]); }
        if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) ImGui::SetScrollHereY(1);
        ImGui::EndChild();
    }
public:
    Gui() = default;
    bool busy() const { if (run_.running() || tests_.child.running()) return true; return std::any_of(devices_.begin(), devices_.end(), [](auto& d) { return d.second.child.running(); }); }
    void poll() {
        if (run_.running()) { for (auto& l : run_.poll()) read(l); if (!run_.running()) finish(); }
        for (auto& [api, d] : devices_) if (d.child.running()) {
            string last; for (auto& l : d.child.poll()) { auto c = l.find(": "); string id = l.substr(0, c); if (c != string::npos && (id == "warp" || id.find_first_not_of("0123456789") == string::npos)) d.found.push_back({id, l.substr(c + 2)}); else if (!l.empty()) last = l; }
            if (!last.empty()) d.error = last;
            if (!d.child.running()) { vector<string> lines; for (auto& x : d.found) lines.push_back(x.id + ": " + x.name); for (size_t k = 0; k < lines.size(); k++) { auto s = deviceChoice(lines, k); if (p_.api == api && p_.device == d.found[k].id) p_.device = s; d.found[k].id = s; } }
            if (!d.child.running() && d.found.empty() && d.error.empty()) d.error = "No devices found"; else if (!d.found.empty()) d.error.clear();
        }
        if (tests_.child.running()) {
            for (auto& l : tests_.child.poll()) {                // "7  wave_match               WAVE MATCH                             supported"
                int s = 0, n = 0; char id[64]; if (SDL_sscanf(l.c_str(), "%d  %63s%n", &s, id, &n) >= 2 && s >= 1 && s <= kSectorCount && l.size() > 28 && l.compare(1, 2, "  ") == 0) {
                    string rest = l.substr((size_t)std::max(28, n)); string why = rest.size() > 39 ? rest.substr(39) : ""; string name = rest.substr(0, 38); name.erase(name.find_last_not_of(' ') + 1); tests_.found.push_back({id, name, why == "supported" ? "" : why, s});
                } else if (l.rfind("error:", 0) == 0) tests_.error = l;
            }
        }
    }
    void draw() {
        auto* v = ImGui::GetMainViewport(); ImGui::SetNextWindowPos(v->WorkPos); ImGui::SetNextWindowSize(v->WorkSize); ImGui::Begin("SpacePixel", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        float fs = ImGui::GetFontSize(), line = ImGui::GetFrameHeightWithSpacing(); ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.5f); ImGui::TextUnformatted("SpacePixel"); ImGui::PopFont(); ImGui::SameLine(); ImGui::SetCursorPosY(ImGui::GetCursorPosY() + fs * .4f); ImGui::TextDisabled("tests the graphics driver of your GPU");
        ImGui::BeginChild("left", {fs * 29, 0});
        ImGui::BeginChild("settings", {0, -line * 3.4f}); ImGui::BeginDisabled(run_.running()); settings(); ImGui::EndDisabled(); ImGui::EndChild();
        ImGui::Separator(); string cmd = commandLine("spacepixel", p_.args()), why = p_.problem(); bool copy = ImGui::Button("Copy"); ImGui::SetItemTooltip("The same run as a command, for a terminal or a script"); ImGui::SameLine(); ImGui::SetNextItemWidth(-FLT_MIN); ImGui::InputText("##cmd", &cmd, ImGuiInputTextFlags_ReadOnly); if (copy) ImGui::SetClipboardText(cmd.c_str());
        if (run_.running()) { if (ImGui::Button(run_.stopping() ? "Stop at once" : "Stop", {-FLT_MIN, line * 1.2f})) run_.stop(); ImGui::SetItemTooltip("%s", run_.stopping() ? "For a driver that hangs; the report may be missing" : "Ends the run and writes the report"); }
        else { ImGui::BeginDisabled(!why.empty()); ImGui::PushStyleColor(ImGuiCol_Button, {.13f, .5f, .3f, 1}); ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {.17f, .62f, .37f, 1}); if (ImGui::Button("Start", {-FLT_MIN, line * 1.2f})) start(); ImGui::PopStyleColor(2); ImGui::EndDisabled(); }
        if (!why.empty()) ImGui::TextColored(kAmber, "%s", why.c_str()); else if (p_.runs() && !(p_.injectFail + p_.injectLost + p_.injectHang).empty()) ImGui::TextColored(kAmber, "Faults are being simulated: this run is meant to fail");
        ImGui::EndChild(); ImGui::SameLine(); ImGui::BeginChild("right"); output(); ImGui::EndChild(); ImGui::End();
    }
};
void must(bool ok, const char* what) { if (!ok) throw std::runtime_error(string(what) + ": " + SDL_GetError()); }
}  // namespace

int runGui() {
    try {
        must(SDL_Init(SDL_INIT_VIDEO), "Cannot open a window; --help shows the options for use without one");
        float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()); if (!(scale > 0)) scale = 1;
        int w = (int)(1180 * scale), h = (int)(760 * scale); SDL_Rect screen; if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &screen) && screen.w > 0 && screen.h > 0) w = std::min(w, screen.w * 95 / 100), h = std::min(h, screen.h * 90 / 100);   // room for the title bar
        struct Quit { SDL_Window* w = nullptr; SDL_Renderer* r = nullptr; bool ui = false; ~Quit() { if (ui) { ImGui_ImplSDLRenderer3_Shutdown(); ImGui_ImplSDL3_Shutdown(); ImGui::DestroyContext(); } if (r) SDL_DestroyRenderer(r); if (w) SDL_DestroyWindow(w); SDL_Quit(); } } q;
        must(q.w = SDL_CreateWindow("SpacePixel", w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY), "Cannot open a window"); SDL_SetWindowMinimumSize(q.w, std::min(w, (int)(760 * scale)), std::min(h, (int)(480 * scale)));
        must(q.r = SDL_CreateRenderer(q.w, SDL_SOFTWARE_RENDERER), "Cannot draw");   // on the CPU: works whatever state the graphics driver is in
        ImGui::CreateContext(); auto& io = ImGui::GetIO(); io.IniFilename = nullptr; io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard; io.Fonts->AddFontDefaultVector();
        ImGui::StyleColorsDark(); auto& st = ImGui::GetStyle(); st.FontSizeBase = 16; st.WindowPadding = {14, 12}; st.FramePadding = {8, 5}; st.ItemSpacing = {8, 7}; st.FrameRounding = st.ChildRounding = st.PopupRounding = st.GrabRounding = 4; st.Colors[ImGuiCol_WindowBg] = {.06f, .07f, .1f, 1}; st.Colors[ImGuiCol_PopupBg] = {.09f, .1f, .15f, 1}; st.Colors[ImGuiCol_FrameBg] = {.15f, .18f, .25f, 1}; st.Colors[ImGuiCol_FrameBgHovered] = {.2f, .25f, .35f, 1}; st.Colors[ImGuiCol_FrameBgActive] = {.24f, .3f, .42f, 1}; st.Colors[ImGuiCol_TextDisabled] = kGrey; st.Colors[ImGuiCol_PlotHistogram] = {.2f, .42f, .7f, 1}; st.ScaleAllSizes(scale); st.FontScaleDpi = scale;
        ImGui_ImplSDL3_InitForSDLRenderer(q.w, q.r); ImGui_ImplSDLRenderer3_Init(q.r); q.ui = true;
        Gui gui; int fresh = 5;                                  // draw only when something happens, since the CPU does the drawing
        for (;;) {
            SDL_Event e; bool got = SDL_WaitEventTimeout(&e, fresh > 0 ? 10 : gui.busy() ? 50 : 500);
            for (; got; got = SDL_PollEvent(&e)) { fresh = 3; ImGui_ImplSDL3_ProcessEvent(&e); if (e.type == SDL_EVENT_QUIT || (e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && e.window.windowID == SDL_GetWindowID(q.w))) return 0; }
            gui.poll(); if (gui.busy()) fresh = std::max(fresh, 2); if (SDL_GetWindowFlags(q.w) & SDL_WINDOW_MINIMIZED) continue;
            fresh--; ImGui_ImplSDLRenderer3_NewFrame(); ImGui_ImplSDL3_NewFrame(); ImGui::NewFrame(); gui.draw(); ImGui::Render();
            SDL_SetRenderScale(q.r, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y); SDL_SetRenderDrawColor(q.r, 15, 18, 26, 255); SDL_RenderClear(q.r); ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), q.r); SDL_RenderPresent(q.r);
        }
    } catch (std::exception& e) { std::fprintf(stderr, "error: %s\n", e.what()); SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SpacePixel", e.what(), nullptr); return 2; }
}
