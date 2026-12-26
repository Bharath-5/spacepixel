#include "harness/html.h"
#include "game/sectors.h"
#include "harness/picture.h"
#include "harness/quick.h"
#include "platform.h"
#include <ctime>

namespace {
constexpr int kEmbedded = 40;                                    // failures with pictures inside the page; more would make it too large to send
const char kStyle[] = R"(<style>
:root{color-scheme:light dark;--bg:#f6f7f9;--card:#fff;--ink:#1b1f27;--dim:#5d6675;--line:#dde1e8;--good:#1a7f43;--bad:#c62828;--known:#9a5b00;--skip:#5d6675}
@media(prefers-color-scheme:dark){:root{--bg:#11141b;--card:#1a1f29;--ink:#e7eaf0;--dim:#9aa4b5;--line:#2c3442;--good:#55c882;--bad:#ff7b72;--known:#f0b04f;--skip:#9aa4b5}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--ink);font:16px/1.5 system-ui,sans-serif}main{max-width:1080px;margin:auto;padding:28px 18px 60px}
h1{font-size:26px;margin:0 0 2px}h2{font-size:19px;margin:34px 0 10px}h3{font-size:16px;margin:0;font-family:ui-monospace,monospace;overflow-wrap:anywhere}p{margin:6px 0}.dim{color:var(--dim)}
.verdict{font-size:18px;font-weight:600;margin:14px 0}.good{color:var(--good)}.bad{color:var(--bad)}.known{color:var(--known)}.skip{color:var(--skip)}
dl{display:grid;grid-template-columns:max-content 1fr;gap:2px 18px;margin:14px 0}dt{color:var(--dim)}dd{margin:0;overflow-wrap:anywhere}
.card{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:14px 16px;margin:12px 0}.pics{display:flex;flex-wrap:wrap;gap:14px;margin:12px 0 4px}figure{margin:0}figcaption{font-size:14px;color:var(--dim)}
img{width:256px;max-width:100%;image-rendering:pixelated;border:1px solid var(--line);display:block}code,pre{font:13.5px/1.5 ui-monospace,monospace;overflow-wrap:anywhere}pre{overflow-x:auto;background:var(--card);border:1px solid var(--line);border-radius:8px;padding:14px}
.wide{overflow-x:auto}table{border-collapse:collapse;width:100%;font-size:14.5px}th,td{text-align:left;padding:5px 10px 5px 0;border-bottom:1px solid var(--line);vertical-align:top}th{color:var(--dim);font-weight:500}.num{text-align:right;font-variant-numeric:tabular-nums}
summary{cursor:pointer;font-weight:600;margin:10px 0}input{font:inherit;padding:6px 10px;width:min(320px,100%);border:1px solid var(--line);border-radius:6px;background:var(--card);color:var(--ink)}
</style>)";
std::string number(double v) { char b[32]; std::snprintf(b, sizeof b, "%.1f", v); return b; }
void put(std::FILE* f, const std::string& s) { std::fwrite(s.data(), 1, s.size(), f); }
void head(std::FILE* f, const std::string& title, const std::string& device, const char* colour, const std::string& verdict) {
    put(f, "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>" + xml(title + ": " + device) + "</title>\n" + kStyle + "</head><body><main>\n<h1>" + xml(title) + "</h1>\n<p class=\"verdict " + colour + "\">" + xml(verdict) + "</p>\n<dl>");
}
void row(std::FILE* f, const char* k, const std::string& v) { put(f, std::string("<dt>") + k + "</dt><dd>" + xml(v) + "</dd>\n"); }
void where(std::FILE* f, const std::string& device, const std::string& api) {
    char d[40]; std::time_t t = std::time(nullptr); std::strftime(d, sizeof d, "%Y-%m-%d %H:%M", std::localtime(&t));
    row(f, "Device", device); row(f, "API", api); row(f, "System", systemName() + ", " + std::to_string(sizeof(void*) * 8) + "-bit program, SpacePixel " SPACEPIXEL_VERSION); row(f, "Date", d);
}
void failure(std::FILE* f, const RunResult& r0, const Record& r, int& shown) {
    put(f, "<div class=\"card\" id=\"" + xml(r.info.id) + "\"><h3>" + xml(r.info.id) + "</h3>\n<p class=\"dim\">" + xml(r.info.name) + "</p>\n<p>" + xml(r.detail) + "</p>\n");
    if (!r.known.empty()) put(f, "<p class=\"known\">Known fault: " + xml(r.known) + "</p>\n");
    if (!r.pictures.empty()) {
        auto p = drawFailure(r.pictures); bool inside = shown++ < kEmbedded; put(f, "<div class=\"pics\">");
        auto pic = [&](const Image& i, const char* name, const char* caption) {
            std::string src = inside ? "data:image/png;base64," + base64(png(i)) : "failures/" + r.info.id + "-" + name + ".png";
            put(f, "<figure><img src=\"" + xml(src) + "\" alt=\"" + caption + "\"><figcaption>" + caption + "</figcaption></figure>");
        };
        if (p.compared) pic(p.expected, "expected", "Expected");
        pic(p.actual, "actual", p.compared ? "Actual" : "Actual: the last picture the test read");
        if (p.compared) pic(p.difference, "difference", "Difference");
        put(f, "</div>\n");
    }
    if (!r0.repeat.empty()) put(f, "<p class=\"dim\">Repeat: <code>" + xml(r0.repeat + r.info.id) + "</code></p>\n");
    put(f, "</div>\n");
}
void names(std::FILE* f, const char* title, const std::vector<std::string>& v) {
    if (v.empty()) return;
    put(f, std::string("<details><summary>") + title + " (" + std::to_string(v.size()) + ")</summary><p>"); for (size_t i = 0; i < v.size(); i++) put(f, (i ? ", <code>" : "<code>") + xml(v[i]) + "</code>"); put(f, "</p></details>\n");
}
}
void HtmlSink::write(std::FILE* f, const RunResult& r0) const {
    int P = r0.count(Status::Pass), F = r0.count(Status::Fail), S = r0.count(Status::Skip), N = r0.count(Status::NotRun), K = r0.known(), fresh = F - K, shown = 0;
    std::string v = fresh ? std::to_string(fresh) + (fresh == 1 ? " new failure" : " new failures") : K ? "No new failures" : N ? "No failures so far" : "Everything passed";
    if (K) v += ", " + std::to_string(K) + (K == 1 ? " known fault of this driver" : " known faults of this driver");
    if (!r0.fatal.empty()) v = "Stopped by an error" + (F ? "; " + v : ""); else if (N) v += "; the run ended early";
    head(f, "SpacePixel driver test", r0.device, fresh || !r0.fatal.empty() ? "bad" : K || N ? "known" : "good", v);
    where(f, r0.device, r0.api);
    row(f, "Results", std::to_string(P) + " passed, " + std::to_string(F) + " failed, " + std::to_string(S) + " skipped" + (N ? ", " + std::to_string(N) + " not run" : "") + ", of " + std::to_string(r0.rec.size()));
    row(f, "Run", number(r0.seconds) + " s, " + (r0.headless ? "without a window" : "in a window") + ", validation layers " + (r0.validate ? "on" : "off") + (r0.capped ? ", FPS limited by vsync" : ""));
    if (!r0.fatal.empty()) row(f, "Error", r0.fatal);
    put(f, "</dl>\n");
    bool pictures = false; for (auto& r : r0.rec) pictures |= !r.pictures.empty();
    if (pictures) put(f, "<p class=\"dim\">In the difference pictures, red pixels are wrong, green ones are right, and the test did not check the dark ones. Single checked points are drawn larger. Data without colours is shown in greys.</p>\n");
    if (fresh) { put(f, "<h2>New failures</h2>\n"); for (auto& r : r0.rec) if (r.status == Status::Fail && r.known.empty()) failure(f, r0, r, shown); }
    if (K) { put(f, "<h2>Known faults of this driver</h2>\n"); for (auto& r : r0.rec) if (r.status == Status::Fail && !r.known.empty()) failure(f, r0, r, shown); }
    std::string gone; for (auto& r : r0.rec) if (r.status == Status::Pass && !r.known.empty()) gone += "<li><code>" + xml(r.info.id) + "</code>: " + xml(r.known) + "</li>\n";
    if (!gone.empty()) put(f, "<h2>Known faults that did not occur</h2>\n<p>These tests passed, so the driver may have been fixed.</p>\n<ul>" + gone + "</ul>\n");
    put(f, "<h2>All tests</h2>\n<p><input id=\"q\" type=\"search\" placeholder=\"Search, e.g. skipped\" aria-label=\"Search the tests\"></p>\n<div class=\"wide\"><table><thead><tr><th>Test</th><th>Result</th><th class=\"num\">FPS</th><th class=\"num\">1% low</th><th class=\"num\">GPU ms</th><th>Notes</th></tr></thead>");
    int sector = 0;
    for (auto& r : r0.rec) {
        if (r.info.sector != sector) { put(f, (sector ? "</tbody>" : "") + std::string("<tbody><tr class=\"s\"><th colspan=\"6\">Sector ") + std::to_string(r.info.sector) + ": " + xml(sectorInfo(r.info.sector).name) + "</th></tr>\n"); sector = r.info.sector; }
        bool fail = r.status == Status::Fail, known = fail && !r.known.empty(); const char* c = known ? "known" : fail ? "bad" : r.status == Status::Pass ? "good" : "skip";
        put(f, "<tr><td>" + (fail ? "<a href=\"#" + xml(r.info.id) + "\">" + xml(r.info.id) + "</a>" : xml(r.info.id)) + "</td><td class=\"" + c + "\">" + (known ? "KNOWN" : statusName(r.status)) + "</td><td class=\"num\">" + (r.frames ? number(r.fps) : "-") + "</td><td class=\"num\">" + (r.frames ? number(r.low1) : "-") + "</td><td class=\"num\">" + msText(r.gpuMs) + "</td><td class=\"dim\">" + xml(fail ? r.info.name : r.detail.empty() ? r.info.name : r.detail) + "</td></tr>\n");
    }
    put(f, std::string(sector ? "</tbody>" : "") + "</table></div>\n<p class=\"dim\">FPS is the frame rate of the whole scene while the test was active, not the cost of the feature alone.</p>\n");
    names(f, "Features of this driver that no test covers", r0.cov.uncoveredFeatures); names(f, "Extensions of this driver that no test covers", r0.cov.uncoveredExts);
    put(f, "<script>const q=document.getElementById('q');q.oninput=()=>{const w=q.value.toLowerCase();document.querySelectorAll('tbody').forEach(b=>{let n=0;b.querySelectorAll('tr:not(.s)').forEach(r=>{const ok=r.textContent.toLowerCase().includes(w);r.hidden=!ok;n+=ok});b.hidden=!n})}</script>\n</main></body></html>\n");
}
void writeHtmlText(std::FILE* f, const std::string& title, const std::string& device, const std::string& api, int verdict, const std::string& result, const std::string& text) {
    head(f, title, device, verdict == 0 ? "good" : verdict == 1 ? "bad" : "known", result); where(f, device, api); put(f, "</dl>\n<pre>" + xml(text, true) + "</pre>\n</main></body></html>\n");
}

void writeQuickHtml(std::FILE* f, const QuickResult& r) {
    auto colour = [](QuickState s) { return s == QuickState::Good ? "good" : s == QuickState::Bad ? "bad" : s == QuickState::Missing ? "skip" : "known"; };
    auto v = verdict(r); char d[40]; std::time_t t = std::time(nullptr); std::strftime(d, sizeof d, "%Y-%m-%d %H:%M", std::localtime(&t));
    head(f, "SpacePixel quick check", systemName(), colour(v), verdictText(v));
    row(f, "System", systemName() + ", " + std::to_string(sizeof(void*) * 8) + "-bit program, SpacePixel " SPACEPIXEL_VERSION); row(f, "Date", d); row(f, "Time", number(r.seconds) + " s");
    put(f, "</dl>\n<div class=\"wide\"><table><thead><tr><th>API</th><th>Device</th><th>Part</th><th>Result</th></tr></thead><tbody>\n");
    for (auto& p : r.parts) put(f, "<tr><td>" + xml(p.api) + "</td><td>" + xml(p.device) + "</td><td>" + (p.folder.empty() ? xml(p.what) : "<a href=\"" + xml(p.folder) + "/report.html\">" + xml(p.what) + "</a>") + "</td><td class=\"" + colour(p.state) + "\">" + xml(p.text) + "</td></tr>\n");
    put(f, "</tbody></table></div>\n<p class=\"dim\">The links open the full reports, if this page is still in its folder. A check without problems does not prove that a driver has none.</p>\n");
    int shown = 0;
    for (bool known : {false, true}) {
        bool first = true;
        for (auto& p : r.parts) for (auto& x : p.problems) {
            if (x.known.empty() == known) continue;
            if (first) put(f, known ? "<h2>Known faults of these drivers</h2>\n" : "<h2>New problems</h2>\n");
            first = false; put(f, "<div class=\"card\"><h3>" + xml(x.id) + "</h3>\n<p class=\"dim\">" + xml(p.api + " on " + p.device) + "</p>\n<p>" + xml(x.detail) + "</p>\n");
            if (known) put(f, "<p class=\"known\">Known fault: " + xml(x.known) + "</p>\n");
            if (!x.pictures.empty() && shown++ < kEmbedded) {
                put(f, "<div class=\"pics\">");
                for (auto [name, caption] : {std::pair{"expected", "Expected"}, {"actual", "Actual"}, {"difference", "Difference"}}) {
                    std::string b; if (std::FILE* i = std::fopen((x.pictures + "-" + name + ".png").c_str(), "rb")) { for (int c; (c = std::fgetc(i)) != EOF;) b += (char)c; std::fclose(i); }
                    if (!b.empty()) put(f, std::string("<figure><img src=\"data:image/png;base64,") + base64(b) + "\" alt=\"" + caption + "\"><figcaption>" + caption + "</figcaption></figure>");
                }
                put(f, "</div>\n");
            }
            put(f, "</div>\n");
        }
    }
    put(f, "</main></body></html>\n");
}
