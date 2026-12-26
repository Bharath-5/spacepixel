#include "game/game.h"
#include "game/sectors.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>

using glm::vec4;
static const uint8_t kFont[64][5] = {
{0,0,0,0,0},{0,0,0x5F,0,0},{0,7,0,7,0},{0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,8,0x64,0x62},{0x36,0x49,0x55,0x22,0x50},{0,5,3,0,0},
{0,0x1C,0x22,0x41,0},{0,0x41,0x22,0x1C,0},{0x14,8,0x3E,8,0x14},{8,8,0x3E,8,8},{0,0x50,0x30,0,0},{8,8,8,8,8},{0,0x60,0x60,0,0},{0x20,0x10,8,4,2},
{0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{1,0x71,9,5,3},
{0x36,0x49,0x49,0x49,0x36},{6,0x49,0x49,0x29,0x1E},{0,0x36,0x36,0,0},{0,0x56,0x36,0,0},{8,0x14,0x22,0x41,0},{0x14,0x14,0x14,0x14,0x14},{0,0x41,0x22,0x14,8},{2,1,0x51,9,6},
{0x32,0x49,0x79,0x41,0x3E},{0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,9,9,9,1},{0x3E,0x41,0x49,0x49,0x7A},
{0x7F,8,8,8,0x7F},{0,0x41,0x7F,0x41,0},{0x20,0x40,0x41,0x3F,1},{0x7F,8,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},{0x7F,2,0xC,2,0x7F},{0x7F,4,8,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
{0x7F,9,9,9,6},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,9,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{1,1,0x7F,1,1},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},
{0x63,0x14,8,0x14,0x63},{7,8,0x70,8,7},{0x61,0x51,0x49,0x45,0x43},{0,0x7F,0x41,0x41,0},{2,4,8,0x10,0x20},{0,0x41,0x41,0x7F,0},{4,2,1,2,4},{0x40,0x40,0x40,0x40,0x40}};

static void spr(DrawList& d, uint32_t sh, float x, float y, float hx, float hy, vec4 c, float rot = 0, uint32_t p0 = 0, uint32_t p1 = 0) {
    d.sprites.push_back({x, y, hx, hy, rot, sh, p0, p1, c});
}
void drawText(DrawList& d, float x, float y, float px, const std::string& s, vec4 c, bool center) {
    if (center) x -= s.size() * px * 3.f;
    for (char ch : s) {
        int g = std::toupper((unsigned char)ch) - 32;
        if (g > 0 && g < 64) {
            uint64_t bits = 0;
            for (int i = 0; i < 5; i++) bits |= (uint64_t)kFont[g][i] << (7 * i);
            spr(d, S_GLYPH, x + px * 2.5f, y + px * 3.5f, px * 2.5f, px * 3.5f, c, 0, (uint32_t)bits, (uint32_t)(bits >> 32));
        }
        x += px * 6;
    }
}
// Ends the run: nothing hostile stays on screen, because the player can no longer shoot.
void Game::victory() { victory_ = true; foes_.clear(); bullets_.clear(); boss_ = {}; core_ = {}; }
Game::Game(uint64_t seed) : rng_(seed * 0x9E3779B97F4A7C15ull + 0x1234567) {}
uint32_t Game::rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 7; rng_ ^= rng_ << 17; return (uint32_t)(rng_ >> 32); }
float Game::rf(float a, float b) { return a + (b - a) * (rnd() / 4294967296.f); }
void Game::boom(float x, float y, vec4 c, int n, float sp) {
    for (int i = 0; i < n && parts_.size() < 900; i++) {
        float a = rf(0, 6.283f), s = rf(.1f, 1) * sp, l = rf(15, 45);
        parts_.push_back({x, y, std::cos(a) * s, std::sin(a) * s, l, l, rf(2, 7), c});
    }
}
void Game::startSector(int s, int w) { sector_ = s; warp_ = warpLen_ = std::max(1, w); foes_.clear(); bullets_.clear(); boss_ = {}; core_ = {}; }
void Game::featureBegin() {
    core_ = {}; core_.x = rf(330, kW - 330); core_.y = -70; core_.vx = rf(-1.5f, 1.5f); core_.vy = 10; core_.r = 62; core_.hp = 24 + sector_ * 3;
}
void Game::featureEnd(int r) {
    vec4 c = r == 1 ? vec4(.3, 1, .5, 1) : r == 2 ? vec4(1, .25, .2, 1) : vec4(1, .8, .3, 1);
    if (core_.hp > 0) { boom(core_.x, core_.y, c, 40, 6); pop(core_.x, core_.y, r == 1 ? "VALIDATED" : r == 2 ? "FAILED" : "SKIPPED", c); }
    else pop(kW / 2.f, 150, r == 1 ? "VALIDATED" : r == 2 ? "FAILED" : "SKIPPED", c);
    core_ = {};
}
void Game::spawnBoss() { boss_ = {}; boss_.x = kW / 2.f; boss_.y = -120; boss_.r = 80; boss_.hp = 110 + sector_ * 25; boss_.vx = 2; boss_.kind = boss_.hp; pop(kW / 2.f, 260, "WARNING: BOSS", vec4(1, .3, .2, 1)); }
void Game::retreatBoss() { if (boss_.hp > 0) { pop(boss_.x, 200, "BOSS RETREATED", vec4(1, .8, .3, 1)); boss_ = {}; } }
void Game::shootAt(float x, float y, float sp, float spread) {
    float a = std::atan2(py_ - y, px_ - x) + rf(-spread, spread);
    Ent b; b.x = x; b.y = y; b.vx = std::cos(a) * sp; b.vy = std::sin(a) * sp; b.r = 6; b.hp = 1; bullets_.push_back(b);
}
void Game::kill(Ent& e) {
    combo_++; comboT_ = 120;
    int mult = std::min(1 + combo_ / 8, 8);
    score += (e.kind == 2 ? 50 : 100) * mult;
    boom(e.x, e.y, e.kind == 2 ? vec4(.7, .6, .5, 1) : vec4(1, .55, .15, 1), 18, 5);
    if (rnd() % 9 == 0) { Ent i; i.x = e.x; i.y = e.y; i.vy = 2.2f; i.r = 16; i.hp = 1; items_.push_back(i); }
    e.hp = 0;
}
void Game::hitPlayer() {
    if (inv_ > 0) return;
    boom(px_, py_, vec4(.4, .8, 1, 1), 50, 7); shake_ = 18; inv_ = 120; combo_ = 0; power_ = std::max(1, power_ - 1);
    if (--lives_ < 0) { lives_ = 3; deaths++; score = std::max(0, score - 2000); px_ = kW / 2.f; py_ = 600; pop(kW / 2.f, 360, "SHIP LOST -2000", vec4(1, .3, .3, 1)); }
}
void Game::tick(Input in) {
    t_++;
    if (inv_ > 0) inv_--;
    if (shake_ > 0) shake_--;
    if (comboT_ > 0 && --comboT_ == 0) combo_ = 0;
    float l = std::hypot(in.mx, in.my); if (l > 1) { in.mx /= l; in.my /= l; }
    px_ = std::clamp(px_ + in.mx * 8.5f, 30.f, kW - 30.f); py_ = std::clamp(py_ + in.my * 8.5f, 120.f, kH - 40.f);
    tilt_ += (in.mx * .3f - tilt_) * .2f;
    if (cool_ > 0) cool_--;
    if (in.fire && cool_ == 0 && !warp_ && !victory_) {
        cool_ = 5;
        for (int i = 0; i < power_; i++) {
            Ent s; float o = i - (power_ - 1) / 2.f; s.x = px_ + o * 13; s.y = py_ - 26; s.vx = o * .9f; s.vy = -17; s.r = 5; s.hp = 1; shots_.push_back(s);
        }
    }
    if (warp_ > 0) warp_--;
    else if (!victory_) {
        int every = std::max(16, 44 - sector_ * 4);
        if (t_ % every == 0 && foes_.size() < 26) {
            Ent e; e.kind = sector_ == 2 ? (rnd() % 3 ? 2 : 0) : rnd() % 3; e.x = rf(60, kW - 60); e.y = -40;
            e.vy = rf(2, 3.2f) + sector_ * .2f; e.vx = rf(-1, 1); e.r = e.kind == 2 ? rf(18, 40) : 22; e.hp = e.kind == 2 ? 3 : e.kind == 1 ? 3 : 2; e.t = rnd() % 60;
            foes_.push_back(e);
        }
    }
    for (auto& e : foes_) {
        e.t++; e.x += e.vx; e.y += e.vy; e.rot += .03f;
        if (e.kind == 0) e.x += std::sin(e.t * .06f) * 2.6f;
        if (e.kind == 1) { e.vx += (px_ > e.x ? .04f : -.04f); e.vx = std::clamp(e.vx, -2.5f, 2.5f); }
        if (e.kind != 2 && e.t % std::max(40, 100 - sector_ * 6) == 0 && e.y > 0 && e.y < 460) shootAt(e.x, e.y, 4.6f + sector_ * .25f, .12f);
        if (e.y > kH + 60) e.hp = 0;
    }
    if (core_.hp > 0) {
        core_.t++; core_.y += core_.vy; core_.vy = std::max(0.f, core_.vy - .18f); core_.x += core_.vx;
        if (core_.x < 240 || core_.x > kW - 240) core_.vx = -core_.vx;
        core_.y = std::min(core_.y, 230.f);
    }
    if (boss_.hp > 0) {
        boss_.t++; boss_.y = std::min(boss_.y + 2.f, 190.f); boss_.x += boss_.vx; if (boss_.x < 200 || boss_.x > kW - 200) boss_.vx = -boss_.vx;
        if (boss_.t % 48 == 0) for (int i = -2; i <= 2; i++) { shootAt(boss_.x + i * 30, boss_.y + 40, 5, 0); auto& b = bullets_.back(); b.vx += i * .9f; }
        if (boss_.t % 170 == 0) for (int i = 0; i < 18; i++) { Ent b; float a = i * .349f; b.x = boss_.x; b.y = boss_.y; b.vx = std::cos(a) * 3.6f; b.vy = std::sin(a) * 3.6f; b.r = 6; b.hp = 1; bullets_.push_back(b); }
    }
    auto hit = [](const Ent& a, const Ent& b) { float dx = a.x - b.x, dy = a.y - b.y, r = a.r + b.r; return dx * dx + dy * dy < r * r; };
    for (auto& s : shots_) {
        s.x += s.vx; s.y += s.vy; if (s.y < -20) s.hp = 0;
        for (auto& e : foes_) if (s.hp > 0 && e.hp > 0 && hit(s, e)) { s.hp = 0; boom(s.x, s.y, vec4(1, .9, .5, 1), 2, 3); if (--e.hp <= 0) kill(e); }
        if (s.hp > 0 && core_.hp > 0 && hit(s, core_)) {
            s.hp = 0; score += 5; boom(s.x, s.y, vec4(.5, .9, 1, 1), 2, 3);
            if (--core_.hp <= 0) { score += 1500; shake_ = 10; boom(core_.x, core_.y, vec4(.4, 1, 1, 1), 70, 8); pop(core_.x, core_.y, "CORE CRACKED +1500", vec4(.5, 1, 1, 1)); }
        }
        if (s.hp > 0 && boss_.hp > 0 && hit(s, boss_)) {
            s.hp = 0; score += 10; boom(s.x, s.y, vec4(1, .6, .3, 1), 2, 3);
            if (--boss_.hp <= 0) { score += 10000; shake_ = 40; boom(boss_.x, boss_.y, vec4(1, .5, .1, 1), 250, 12); pop(boss_.x, boss_.y, "BOSS DOWN +10000", vec4(1, .9, .4, 1)); bullets_.clear(); }
        }
    }
    Ent me; me.x = px_; me.y = py_; me.r = 9;
    for (auto& b : bullets_) { b.x += b.vx; b.y += b.vy; if (b.x < -20 || b.x > kW + 20 || b.y < -20 || b.y > kH + 20) b.hp = 0; else if (inv_ == 0 && hit(b, me)) { b.hp = 0; hitPlayer(); } }
    for (auto& e : foes_) if (e.hp > 0 && inv_ == 0 && hit(e, me)) { kill(e); hitPlayer(); }
    me.r = 30;
    for (auto& i : items_) { i.y += i.vy; i.rot += .05f; if (i.y > kH + 20) i.hp = 0; else if (hit(i, me)) { i.hp = 0; power_ = std::min(5, power_ + 1); score += 250; pop(i.x, i.y, "POWER UP", vec4(.5, 1, .6, 1)); } }
    for (auto& p : parts_) { p.x += p.vx; p.y += p.vy; p.vx *= .96f; p.vy *= .96f; p.life--; }
    for (auto& p : pops_) p.t++;
    auto dead = [](const Ent& e) { return e.hp <= 0; };
    std::erase_if(foes_, dead); std::erase_if(shots_, dead); std::erase_if(bullets_, dead); std::erase_if(items_, dead);
    std::erase_if(parts_, [](auto& p) { return p.life <= 0; }); std::erase_if(pops_, [](auto& p) { return p.t > 70; });
}
// Looks a short way ahead along nine moves and takes the safest, preferring to line up with a target.
Input Game::autopilot() const {
    float tx = kW / 2.f, best = 1e9f;
    if (boss_.hp > 0) tx = boss_.x; else if (core_.hp > 0 && core_.y > 0) tx = core_.x;
    else for (auto& e : foes_) if (e.y > 0 && e.y < py_ - 60 && std::abs(e.x - px_) < best) { best = std::abs(e.x - px_); tx = e.x + e.vx * 10; }
    for (auto& i : items_) if (i.y > 200) { tx = i.x; break; }
    Input out; out.fire = true; best = 1e18f;
    for (int ix = -1; ix <= 1; ix++) for (int iy = -1; iy <= 1; iy++) {
        float n = ix && iy ? .7071f : 1, cost = 0, x = px_, y = py_;
        for (int k = 1; k <= 22; k++) {
            x = std::clamp(x + ix * n * 8.5f * (k < 10), 30.f, kW - 30.f); y = std::clamp(y + iy * n * 8.5f * (k < 10), 120.f, kH - 40.f);
            auto risk = [&](const Ent& e, float pad) { float dx = e.x + e.vx * k - x, dy = e.y + e.vy * k - y, r = e.r + pad, q = dx * dx + dy * dy; if (q < r * r) cost += 4000.f / k; else if (q < r * r * 4) cost += 150.f / k; };
            for (auto& b : bullets_) risk(b, 18);
            for (auto& e : foes_) risk(e, 22);
        }
        cost += std::abs(tx - x) * .5f + std::abs(590 - y) * .3f + (ix || iy ? 1 : 0);
        if (cost < best) { best = cost; out.mx = (float)ix; out.my = (float)iy; }
    }
    if (std::abs(tx - px_) < 9 && out.mx * (tx - px_) > 0) out.mx = (tx - px_) / 8.5f;
    return out;
}
uint64_t Game::hash() const {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* p, size_t n) { auto* b = (const uint8_t*)p; while (n--) h = (h ^ *b++) * 1099511628211ull; };
    mix(&rng_, 8); mix(&score, 4); mix(&deaths, 4); mix(&t_, 4); mix(&px_, 4); mix(&py_, 4);
    return h;
}
void Game::draw(DrawList& d, const Hud& h) const {
    float T = t_ / 60.f;
    d.sprites.clear(); d.cubes.clear();
    d.time = T; d.sector = sector_; d.tint = sectorInfo(sector_).tint; d.warp = warp_ ? std::sin(3.1416f * warp_ / warpLen_) : 0; d.shake = (float)shake_;
    // --- 3D layer: warp tunnel between sectors, mothership in sector 6, drifting station elsewhere ---
    auto proj = glm::perspective(glm::radians(60.f), kW / (float)kH, .1f, 200.f); proj[1][1] *= -1;
    proj[2][2] = 200.f / (.1f - 200.f); proj[3][2] = -(200.f * .1f) / (200.f - .1f); // depth 0..1
    glm::mat4 I(1);
    if (warp_) {
        d.viewProj = proj * glm::rotate(I, T * .5f, glm::vec3(0, 0, 1));
        for (int r = 0; r < 26; r++) for (int i = 0; i < 14; i++) {
            float z = -(float)std::fmod(r * 4.f + 104 - std::fmod(T * 46, 104.f), 104.f), a = i * .4488f + r * .12f;
            auto m = glm::translate(I, glm::vec3(std::cos(a) * 5, std::sin(a) * 5, z)); m = glm::rotate(m, a, glm::vec3(0, 0, 1)); m = glm::scale(m, glm::vec3(.15f, .7f, 1.5f));
            float f = .5f + .5f * std::sin(r * .7f + sector_);
            d.cubes.push_back({m, vec4(.2f + .7f * f, .4f, 1.f - .5f * f, 1)});
        }
    } else if (sector_ == 6) {
        d.viewProj = proj * glm::lookAt(glm::vec3(std::sin(T * .2f) * 5, 7, 17), glm::vec3(0, 3, -4), glm::vec3(0, 1, 0));
        auto base = glm::rotate(glm::translate(I, glm::vec3(0, 4, -9)), std::sin(T * .3f) * .25f, glm::vec3(0, 1, 0));
        auto box = [&](glm::vec3 p, glm::vec3 s, vec4 c, float r = 0) { d.cubes.push_back({glm::scale(glm::rotate(glm::translate(base, p), r, glm::vec3(0, 0, 1)), s), c}); };
        box({0, 0, 0}, {3, .8f, 6}, {.32f, .34f, .42f, 1}); box({0, 1.1f, -2}, {1.4f, .6f, 2.2f}, {.4f, .42f, .52f, 1}); box({0, 1.9f, -2.6f}, {.7f, .4f, .8f}, {.9f, .35f, .2f, 1});
        for (int s = -1; s <= 1; s += 2) { box({s * 5.f, -.2f, -1}, {2.6f, .25f, 2.5f}, {.27f, .29f, .38f, 1}, s * -.12f); box({s * 7.4f, -.4f, 0}, {.35f, .35f, 4.2f}, {.75f, .25f, .2f, 1}); }
        for (int i = 0; i < 12; i++) { float a = i * .5236f + T * .6f; box({std::cos(a) * 9.5f, std::sin(a) * 4, -3}, {.5f, .5f, .5f}, {.3f, .7f, 1, 1}, a); }
    } else {
        d.viewProj = proj * glm::lookAt(glm::vec3(0, 0, 20), glm::vec3(0), glm::vec3(0, 1, 0));
        for (int i = 0; i < 5; i++) {
            float y = 14 - std::fmod(T * (.6f + i * .15f) + i * 6.1f, 28.f), x = -13 + i * 6.7f;
            auto m = glm::rotate(glm::translate(I, glm::vec3(x, y, -6 - i * 2)), T * (.3f + i * .1f), glm::normalize(glm::vec3(1, i * .4f, .3f)));
            d.cubes.push_back({glm::scale(m, glm::vec3(1.1f, .35f, .35f)), vec4(.16, .2, .3, 1)}); d.cubes.push_back({glm::scale(m, glm::vec3(.3f, 1.2f, .2f)), vec4(.12, .16, .26, 1)});
        }
    }
    // --- 2D layer ---
    for (auto& p : parts_) { vec4 c = p.c; c.a *= p.life / p.max; spr(d, S_GLOW, p.x, p.y, p.size * 2, p.size * 2, c); }
    for (auto& i : items_) spr(d, S_POWER, i.x, i.y, 18, 18, {.4, 1, .6, 1}, i.rot);
    for (auto& e : foes_) {
        if (e.kind == 2) spr(d, S_ROCK, e.x, e.y, e.r * 1.25f, e.r * 1.25f, {.55, .48, .42, 1}, e.rot, (uint32_t)(e.r * 10));
        else spr(d, e.kind ? S_FIGHTER : S_DRONE, e.x, e.y, 26, 26, e.kind ? vec4(1, .4, .35, 1) : vec4(.9, .5, 1, 1), e.kind ? 0 : e.rot);
    }
    if (core_.hp > 0) {
        spr(d, S_GLOW, core_.x, core_.y, 130, 130, {.2, .6, 1, .45});
        spr(d, S_EFFECT, core_.x, core_.y, 54, 54, vec4(1));
        spr(d, S_RING, core_.x, core_.y, 70, 70, {.5, .9, 1, 1}, T * 2);
        spr(d, S_RECT, core_.x, core_.y + 80, 50, 3, {.1, .2, .3, .8});
        float f = core_.hp / (24.f + sector_ * 3); spr(d, S_RECT, core_.x - 50 * (1 - f), core_.y + 80, 50 * f, 3, {.4, .9, 1, 1});
    }
    if (boss_.hp > 0) {
        spr(d, S_GLOW, boss_.x, boss_.y, 180, 150, {1, .2, .1, .35}); spr(d, S_BOSS, boss_.x, boss_.y, 110, 85, {.85, .3, .3, 1});
        float f = boss_.hp / (float)boss_.kind; spr(d, S_RECT, kW / 2.f, 70, 300, 5, {.25, .05, .05, .9}); spr(d, S_RECT, kW / 2.f - 300 * (1 - f), 70, 300 * f, 5, {1, .3, .2, 1});
    }
    for (auto& s : shots_) { spr(d, S_GLOW, s.x, s.y, 12, 22, {.2, .7, 1, .6}); spr(d, S_BULLET, s.x, s.y, 3, 12, {.8, 1, 1, 1}); }
    for (auto& b : bullets_) { spr(d, S_GLOW, b.x, b.y, 18, 18, {1, .3, .3, .7}); spr(d, S_CIRCLE, b.x, b.y, 6, 6, {1, .85, .7, 1}); }
    if (!(inv_ / 5 % 2)) {
        float fl = 16 + 5 * std::sin(T * 60); spr(d, S_FLAME, px_, py_ + 26 + fl * .5f, 8, fl, {.4, .7, 1, 1}); spr(d, S_SHIP, px_, py_, 28, 30, {.65, .85, 1, 1}, tilt_);
    }
    for (auto& p : pops_) drawText(d, p.x, p.y - p.t * .7f, 3, p.s, vec4(glm::vec3(p.c), 1 - p.t / 70.f), true);
    // --- HUD ---
    int n = (int)h.cells.size(), done = 0, cnt[5] = {};
    for (auto c : h.cells) { cnt[c]++; done += c >= 1 && c <= 3; }
    spr(d, S_RECT, kW / 2.f, 31, kW / 2.f, 33, {.02, .04, .09, .8});
    float w = (kW - 40.f) / std::max(1, n);
    static const vec4 col[5] = {{.18, .22, .32, 1}, {.2, .85, .4, 1}, {1, .25, .2, 1}, {.85, .65, .2, 1}, {.4, .9, 1, 1}};
    for (int i = 0; i < n; i++) spr(d, S_RECT, 20 + w * (i + .5f), 14, std::max(1.f, w / 2 - .8f), 7, h.cells[i] == 4 ? col[4] * (.6f + .4f * std::sin(T * 10)) : col[h.cells[i]]);
    char b[200];
    std::snprintf(b, sizeof b, "COVERED %d/%d (%d%%)  LEFT %d   PASS %d  FAIL %d  SKIP %d", done, n, n ? done * 100 / n : 0, n - done, cnt[1], cnt[2], cnt[3]);
    drawText(d, 20, 28, 2, h.progress.empty() ? b : h.progress, {.8, .9, 1, 1});
    std::snprintf(b, sizeof b, "FPS %.0f", h.fps); drawText(d, kW - 110, 28, 2, b, {.5, 1, .6, 1});
    drawText(d, 20, 46, std::clamp((kW - 40) / 6.f / (float)std::max<size_t>(1, h.device.size()), 1.f, 2.f), h.device, {1, .9, .5, 1});   // long names shrink to fit
    spr(d, S_RECT, kW / 2.f, kH - 13.f, kW / 2.f, 14, {.02, .04, .09, .8});
    if (!h.feature.empty()) { drawText(d, 20, kH - 20, 2, "SECTOR " + std::to_string(sector_) + ": " + h.feature + "  " + h.status, {.5, .9, 1, 1}); }
    std::snprintf(b, sizeof b, "SCORE %d  X%d  SHIELD %d%s", score, std::min(1 + combo_ / 8, 8), lives_, h.demo ? "  DEMO" : "");
    drawText(d, kW - 20 - std::strlen(b) * 12.f, kH - 20, 2, b, {1, .9, .5, 1});
    if (warp_) { drawText(d, kW / 2.f, 300, 7, "SECTOR " + std::to_string(sector_), {.8, .95, 1, 1}, true); drawText(d, kW / 2.f, 370, 4, sectorInfo(sector_).name, {.5, .8, 1, 1}, true); }
    if (victory_) {
        drawText(d, kW / 2.f, 240, 8, cnt[2] ? "RUN COMPLETE" : "ALL CLEAR", cnt[2] ? vec4(1, .6, .3, 1) : vec4(.5, 1, .6, 1), true);
        std::snprintf(b, sizeof b, "PASS %d   FAIL %d   SKIPPED %d", cnt[1], cnt[2], cnt[3]); drawText(d, kW / 2.f, 330, 4, b, vec4(1), true);
        std::snprintf(b, sizeof b, "SCORE %d", score); drawText(d, kW / 2.f, 380, 4, b, {1, .9, .5, 1}, true);
    }
}
