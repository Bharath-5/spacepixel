#include "harness/runner.h"
#include "game/sectors.h"
#include "harness/picture.h"
#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <cstdlib>
#include <filesystem>

static constexpr double kTick = 1 / 60.;
static constexpr int kMaxCatchUp = 10, kMaxRecoveries = 5, kBossTicks = 900, kBossLead = 4;

static bool listed(const std::string& ids, const std::string& id) { return ("," + ids + ",").find("," + id + ",") != std::string::npos; }
std::string Runner::skipReason(int i, const std::string& id) { return listed(opt_.skip, id) ? kLeftOut : be_->skipReason(i); }
Runner::Runner(const Options& o, Factory f, Host& h) : opt_(o), make_(std::move(f)), host_(h), game_(o.seed), solo_(!o.test.empty() || o.nogame) {
    be_ = make_(false);
    auto& all = be_->tests();
    for (int i = 0; i < (int)all.size(); i++)
        if ((!o.sector || all[i].sector == o.sector) && (o.test.empty() || all[i].id == o.test)) { order_.push_back(i); res_.rec.emplace_back().info = all[i]; }
    if (order_.empty()) throw std::runtime_error("no test matches (see --list)");
    driver_ = be_->driver(); res_.device = be_->deviceName(); res_.api = be_->apiName(); res_.cov = be_->coverage();
    res_.validate = o.validate; res_.headless = o.headless; res_.seed = o.seed;
    auto quoted = [](const std::string& s) { return s.find(' ') == s.npos ? s : '"' + s + '"'; };
    res_.repeat = "spacepixel --api " + o.api + (o.device.empty() ? "" : " --device " + quoted(o.device)) + (o.featureLevel.empty() ? "" : " --feature-level " + o.featureLevel) + (o.validate ? " --validate" : "") + (o.headless ? " --headless" : "") + " --tests-only --test ";
    hud_.cells.assign(order_.size(), 0); hud_.demo = o.demo; hud_.device = "TESTING " + res_.api + ": " + res_.device;
}
int Runner::list() {
    for (size_t i = 0; i < order_.size(); i++) { auto& t = res_.rec[i].info; auto s = skipReason(order_[i], t.id); std::printf("%d  %-24s %-38s %s\n", t.sector, t.id.c_str(), t.name.c_str(), s.empty() ? "supported" : ("SKIP: " + s).c_str()); }
    std::printf("%zu tests on %s\n", order_.size(), res_.device.c_str());
    return kOk;
}
int Runner::run() {
    rep_ = std::make_unique<Report>(opt_.out, be_->deviceTag());
    rep_->line("Device: %s (%s)", res_.device.c_str(), res_.api.c_str());
    rep_->line("%zu tests, results in %s", order_.size(), rep_->dir().c_str());
    start_ = host_.now();
    dog_ = std::make_unique<Watchdog>(opt_.stallLimit > 0 ? opt_.stallLimit : 2 * opt_.gpuTimeout + 10, [this] { stalled(); });
    onCrash([this](const std::string& what) {   // where the driver or a test brings the whole program down, the results so far still count
        std::string id = active_ ? rec().info.id : ""; giveUp("the program crashed: " + what + (id.empty() ? "" : "; use --skip " + id + " to test the rest"));
    });
    try { loop(); }
    catch (std::exception& e) { res_.fatal = e.what(); rep_->line("Run stopped: %s", e.what()); if (active_) finish(Status::Fail, res_.fatal); }
    if (active_) { active_ = false; try { be_->abortTest(); } catch (std::exception&) {} }
    res_.capped = be_ && !be_->uncapped(); fillTotals();
    rep_->finish(res_);
    int rc = res_.count(Status::NotRun) ? kIncomplete : kOk;
    for (auto& r : res_.rec) if (r.status == Status::Fail && !listed(opt_.allowFail, r.info.id) && !(opt_.allowKnown && !r.known.empty())) rc = kTestFailed;
    if (!res_.fatal.empty()) rc = kError;
    exit_ = rc;
    be_.reset(); dog_.reset(); onCrash({});      // the watchdog also covers shutting the device down
    return rc;
}
void Runner::fillTotals() {
    res_.seconds = host_.now() - start_; res_.score = game_.score; res_.deaths = game_.deaths;
    char h[32]; std::snprintf(h, sizeof h, "%016" PRIx64, game_.hash()); res_.gameHash = h;
}
void Runner::stalled() {
    if (int rc = exit_; rc >= 0) std::_Exit(rc);
    // The main thread is stuck inside the driver, so nothing else touches this state any more.
    giveUp("a graphics driver call never returned");
}
// Reports what is known and ends the process, because the normal flow cannot go on.
void Runner::giveUp(const std::string& why) {
    res_.fatal = why;
    rep_->line("Run stopped: %s", res_.fatal.c_str());
    if (active_) finish(Status::Fail, res_.fatal);
    fillTotals(); rep_->finish(res_); std::fflush(nullptr); std::_Exit(kError);
}
Watchdog::Watchdog(double limit, std::function<void()> onStall) : t_([this, limit, onStall] {
    std::unique_lock l(m_); unsigned seen = beats_;
    while (!cv_.wait_for(l, std::chrono::duration<double>(limit), [this] { return stop_; })) { unsigned n = beats_; if (n == seen) onStall(); seen = n; }
}) {}
Watchdog::~Watchdog() { { std::lock_guard l(m_); stop_ = true; } cv_.notify_all(); t_.join(); }
void Runner::loop() {
    last_ = host_.now();
    for (double acc = 0; !done_;) {
        dog_->beat();
        auto ev = host_.poll();
        if (ev.quit) { if (phase_ != Phase::Victory) rep_->line("Run ended early by user"); return; }
        if (ev.resized) be_->resized();
        double now = host_.now(), dt = now - last_; last_ = now;
        hudTime_ += dt; hudFrames_++;
        bool recording = !opt_.record.empty(); if (recording) dt = 3 * kTick;   // 20 frames per second of game time, however long saving takes
        if (hudTime_ > .25) { hud_.fps = hudFrames_ / hudTime_; hudTime_ = 0; hudFrames_ = 0; }
        // All progress is counted in ticks, so a seed gives the same run at any frame rate.
        for (acc += std::min(dt, kMaxCatchUp * kTick); acc >= kTick && !done_; acc -= kTick) {
            resync_ = false;
            tick();
            game_.tick(opt_.demo ? game_.autopilot() : host_.input());
            if (resync_) { last_ = host_.now(); acc = 0; break; }   // setup time is neither measured nor caught up on
        }
        game_.draw(dl_, hud_);
        renderFrame(dt);
        if (recording) { char n[16]; std::snprintf(n, sizeof n, "/%05d.ppm", recorded_++); be_->screenshot(opt_.record + n); }
    }
}
void Runner::tick() {
    if (opt_.disrupt && phase_ != Phase::Victory && ++ticks_ % kDisruptTicks == 0) host_.disrupt(ticks_ / kDisruptTicks - 1);
    if (phase_ == Phase::Next) return next();
    bool elapsed = --left_ <= 0;
    switch (phase_) {
    case Phase::Window: if (elapsed) endWindow(); break;
    case Phase::BossWait: if (elapsed || !game_.bossAlive()) { game_.retreatBoss(); phase_ = Phase::Next; } break;
    case Phase::Victory: done_ = elapsed; break;
    default: if (elapsed) phase_ = Phase::Next;
    }
}
void Runner::next() {
    int n = (int)order_.size(), i = cur_ + 1;
    bool leaving = i >= n || res_.rec[(size_t)i].info.sector != sector_;
    if (leaving && !solo_ && game_.bossAlive()) return go(Phase::BossWait, kBossTicks);
    if (i >= n) { game_.victory(); hud_.feature.clear(); if (opt_.disrupt) host_.disrupt(-1); return go(Phase::Victory, solo_ ? 1 : 240); }
    if (leaving) {
        if (opt_.disrupt && sector_) { be_.reset(); be_ = make_(false); resync_ = true; rep_->line("Device closed and created again"); }
        sector_ = res_.rec[(size_t)i].info.sector; bossSpawned_ = false; hud_.feature.clear();
        rep_->line("=== Sector %d: %s ===", sector_, sectorInfo(sector_).name);
        go(Phase::Warp, solo_ ? 1 : 150); return game_.startSector(sector_, left_);
    }
    if (!solo_ && !bossSpawned_ && std::count_if(res_.rec.begin() + i, res_.rec.end(), [&](auto& r) { return r.info.sector == sector_; }) <= kBossLead) { bossSpawned_ = true; game_.spawnBoss(); }
    cur_ = i; beginTest();
}
void Runner::beginTest() {
    auto& r = rec(); int n = (int)order_.size(), id = order_[(size_t)cur_];
    hud_.feature = r.info.name; hud_.status = "TESTING"; hud_.cells[(size_t)cur_] = 4;
    fps_.reset(3); game_.featureBegin(); active_ = true; shot_ = false; resync_ = true;
    if (auto why = skipReason(id, rec().info.id); !why.empty()) { finish(Status::Skip, why); return go(Phase::Rest, solo_ ? 1 : 25); }
    rep_->line("[%3d/%d] START   %s", cur_ + 1, n, r.info.id.c_str());
    if (attempt([&] { be_->beginTest(id); })) go(Phase::Window, opt_.ticks); else go(Phase::Rest, solo_ ? 1 : 25);
}
void Runner::endWindow() {
    resync_ = true;
    if (attempt([&] { be_->endTest(); })) { recoveries_ = 0; finish(Status::Pass, ""); }
    go(Phase::Rest, solo_ ? 1 : 12);
}
void Runner::renderFrame(double dt) {
    if (active_) {
        double gpu = -1;
        if (!attempt([&] { gpu = be_->render(dl_); })) return go(Phase::Rest, solo_ ? 1 : 25);
        fps_.add(dt, gpu);
        if (!shot_ && left_ < opt_.ticks / 2) { shot_ = true; screenshot(rec().info.id); }
        return;
    }
    // Nothing is under test, so a failure here belongs to no feature: replace the device and carry on.
    try { be_->render(dl_); }
    catch (DeviceHung& e) { recover(e.what(), true); }
    catch (std::exception& e) { recover(e.what(), false); }
    if (!solo_ && !shot_ && left_ <= 60 && (phase_ == Phase::Warp || phase_ == Phase::Victory)) { shot_ = true; screenshot(phase_ == Phase::Warp ? "sector" + std::to_string(sector_) : "victory"); }
}
void Runner::screenshot(const std::string& name) {
    if (opt_.shots.empty()) return;
    try { be_->screenshot(opt_.shots + "/" + name + ".ppm"); }
    catch (DeviceLost&) { throw; }
    catch (std::exception& e) { rep_->line("WARNING: screenshot %s: %s", name.c_str(), e.what()); }
    last_ = host_.now();
}
void Runner::finish(Status s, const std::string& d) {
    auto& r = rec(); r.status = s; r.detail = d; fps_.store(r); active_ = false;
    auto simulated = [&](const std::string& ids) { return ids == "all" || ids == r.info.id; };
    if ((s == Status::Pass || s == Status::Fail) && !simulated(opt_.injectFail) && !simulated(opt_.injectLost) && !simulated(opt_.injectHang)) r.known = knownFault(r.info.id, opt_.api, driver_, thisSystem(), s == Status::Fail);
    int code = s == Status::Pass ? 1 : s == Status::Fail ? 2 : 3;
    hud_.cells[(size_t)cur_] = (uint8_t)code; hud_.status = statusName(s); game_.featureEnd(code);
    std::string tail = d.empty() ? "" : " - " + d; if (s == Status::Fail && !r.known.empty()) tail = " [known fault: " + r.known + "]" + tail;   // first, since d can have several lines
    if (r.frames) rep_->line("[%3d/%zu] %-7s %-24s %.1f FPS, 1%% low %.1f, GPU %s ms (%d frames)%s", cur_ + 1, order_.size(), statusName(s), r.info.id.c_str(), r.fps, r.low1, msText(r.gpuMs).c_str(), r.frames, tail.c_str());
    else rep_->line("[%3d/%zu] %-7s %-24s%s", cur_ + 1, order_.size(), statusName(s), r.info.id.c_str(), tail.c_str());
}
void Runner::savePictures() {
    auto& r = rec(); if (r.pictures.empty()) return;
    auto p = drawFailure(r.pictures); auto dir = rep_->dir() + "/failures"; std::error_code e; std::filesystem::create_directory(dir, e);
    auto save = [&](const Image& i, const char* name) {
        auto path = dir + "/" + r.info.id + "-" + name + ".png"; auto b = png(i); std::FILE* f = std::fopen(path.c_str(), "wb");
        bool ok = f && std::fwrite(b.data(), 1, b.size(), f) == b.size(); if (f && std::fclose(f)) ok = false;
        if (!ok) rep_->line("WARNING: cannot write %s", path.c_str());
    };
    save(p.actual, "actual"); if (p.compared) save(p.expected, "expected"), save(p.difference, "difference");
}
bool Runner::attempt(const std::function<void()>& fn) {
    Status s = Status::Fail; std::string why;
    try { fn(); return true; }
    catch (DeviceHung& e) { finish(s, e.what()); recover(e.what(), true); return false; }
    catch (DeviceLost& e) { finish(s, e.what()); recover(e.what(), false); return false; }
    catch (SkipTest& e) { s = Status::Skip; why = e.what(); }
    catch (std::exception& e) { why = e.what(); rec().pictures = be_->evidence(); }
    finish(s, why); savePictures();
    try { be_->abortTest(); }                    // cleaning up after a failure can itself find a dead device
    catch (DeviceHung& e) { recover(e.what(), true); }
    catch (DeviceLost& e) { recover(e.what(), false); }
    return false;
}
void Runner::recover(const std::string& why, bool fresh) {
    hung_ |= fresh;
    if (++recoveries_ > kMaxRecoveries) throw std::runtime_error("device failed " + std::to_string(recoveries_) + " times in a row, last: " + why);
    dog_->beat();
    rep_->line("Device unusable (%s); recreating it", why.c_str());
    be_.reset(); be_ = make_(fresh); resync_ = true; last_ = host_.now();
}
