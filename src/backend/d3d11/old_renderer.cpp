#include "backend/d3d11/old_renderer.h"
#include <algorithm>

namespace dx {
using glm::vec2; using glm::vec3; using glm::vec4;
namespace {
constexpr int kTile = 128, kCols = 8, kRows = 4, kMips = 4, kRocks = 8; constexpr size_t kMaxVerts = 120000; constexpr float kInset = .92f;   // the part of a tile that is drawn; the rest keeps neighbours from bleeding in
float step(float a, float b) { return b < a ? 0.f : 1.f; }
float smooth(float a, float b, float x) { x = std::clamp((x - a) / (b - a), 0.f, 1.f); return x * x * (3 - 2 * x); }
float box(vec2 p, vec2 b) { vec2 d = glm::abs(p) - b; return glm::length(glm::max(d, 0.f)) + std::min(std::max(d.x, d.y), 0.f); }
float tri(vec2 p, vec2 a, vec2 b, vec2 c) {                      // signed distance, negative inside
    vec2 v[3] = {a, b, c}; float best = 1e9f, s = (b.x - a.x) * (a.y - c.y) - (b.y - a.y) * (a.x - c.x) < 0 ? -1.f : 1.f; bool in = true;
    for (int k = 0; k < 3; k++) { vec2 e = v[(k + 1) % 3] - v[k], w = p - v[k]; best = std::min(best, glm::length(w - e * std::clamp(glm::dot(w, e) / glm::dot(e, e), 0.f, 1.f))); in &= s * (w.x * e.y - w.y * e.x) > 0; }
    return in ? -best : best;
}
// The look of a shape at p, the same as sprite.ps: colour = fixed + shade * sprite colour, times alpha. glow: added to the background instead of covering it.
struct Texel { vec3 fixed{0}; float shade = 1, alpha = 0, glow = 0; };
Texel shape(uint32_t s, int rock, vec2 p) {
    Texel t; vec2 m(std::abs(p.x), p.y); float d = -1, r = glm::length(p); auto paint = [&](vec3 c) { t.fixed = c; t.shade = 0; };
    switch (s) {
    case S_CIRCLE: d = r - .95f; break;
    case S_GLOW: { float g = std::max(0.f, 1 - r); t.alpha = g * g; t.glow = 1; return t; }
    case S_SHIP: d = std::min(tri(m, {0, -.95f}, {.22f, .6f}, {-.22f, .6f}), tri(m, {.1f, -.05f}, {.95f, .75f}, {.1f, .55f})); t.shade = .55f + .45f * (1 - smooth(-.6f, .3f, d * 4)); if (glm::length((p - vec2(0, -.15f)) * vec2(1.8f, 1)) < .2f) paint({.15f, .35f, .6f}); break;
    case S_DRONE: d = std::min(std::abs(r - .7f) - .13f, r - .32f); if (r < .2f) paint({1, .9f, .4f}); break;
    case S_FIGHTER: d = std::min(tri(m, {0, .95f}, {.25f, -.5f}, {-.25f, -.5f}), tri(m, {.1f, .1f}, {.95f, -.8f}, {.1f, -.55f})); if (glm::length(p - vec2(0, .1f)) < .13f) paint({1, .9f, .3f}); break;
    case S_BOSS: d = std::min(box(p, {.3f, .8f}), std::min(tri(m, {.2f, .5f}, {.98f, -.35f}, {.2f, -.7f}), box(m - vec2(.75f, .1f), {.07f, .5f}))); t.shade = .6f + .4f * step(.5f, glm::fract(p.y * 6)); if (glm::length(p - vec2(0, .35f)) < .17f) paint({1, .6f, .2f}); break;
    case S_BULLET: d = box(p, {.6f, .8f}); break;
    case S_RING: d = std::abs(r - .9f) - .05f; if (glm::fract(std::atan2(p.y, p.x) * 1.2732f) < .18f) d = 1; break;
    case S_ROCK: { float a = std::atan2(p.y, p.x), z = (float)rock; d = r - (.72f + .09f * std::sin(a * 3 + z) + .06f * std::sin(a * 7 + z * 2)); t.shade = std::clamp(.6f + .5f * glm::dot(p, vec2(-.5f, -.6f)) + .15f * step(glm::length(p - vec2(.2f, .1f)), .17f), 0.f, 1.f); break; }
    case S_EFFECT: d = r - .98f; break;
    case S_POWER: d = std::min(std::abs(box(p, {.62f, .62f})) - .09f, std::min(box(p, {.4f, .1f}), box(p, {.1f, .4f}))); break;
    case S_FLAME: { float g = std::max(0.f, 1 - std::abs(p.x) - std::max(0.f, p.y)) * (1 - smooth(-.6f, 1, p.y)); t.fixed = vec3(.6f * g); t.shade = 1 - .6f * g; t.alpha = std::min(1.f, g * 1.6f); t.glow = 1; return t; }
    default: t.alpha = 1; return t;
    }
    t.alpha = 1 - smooth(-.02f, .01f, d); return t;
}
uint32_t pack(vec4 c) { c = glm::clamp(c, 0.f, 1.f) * 255.f + .5f; return rgba((int)c.x, (int)c.y, (int)c.z, (int)c.w); }
Tex image(Env& e, int w, int h, std::vector<uint32_t> px, int mips) {
    std::vector<std::vector<uint32_t>> l{std::move(px)}; std::vector<D3D11_SUBRESOURCE_DATA> in;
    for (int m = 1; m < mips; m++) { int pw = w >> (m - 1), nw = w >> m, nh = h >> m; auto& a = l.back(); std::vector<uint32_t> b((size_t)(nw * nh)); for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) for (int k = 0; k < 32; k += 8) { uint32_t s = 2; for (int j = 0; j < 4; j++) s += a[(size_t)((y * 2 + j / 2) * pw + x * 2 + j % 2)] >> k & 255; b[(size_t)(y * nw + x)] |= s / 4 << k; } l.push_back(std::move(b)); }
    for (int m = 0; m < mips; m++) in.push_back({l[(size_t)m].data(), (UINT)(w >> m) * 4, 0});
    return e.tex({.w = (UINT)w, .h = (UINT)h, .mips = (UINT)mips, .bind = kSrv, .init = in.data()});
}
float rnd(int x, int y) { uint32_t k = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; k = (k ^ k >> 13) * 1274126177u; return (float)((k ^ k >> 16) & 0xffff) / 65535.f; }
float noise(vec2 p, int period) { vec2 i = glm::floor(p), f = p - i; f = f * f * (3.f - 2.f * f); auto h = [&](int a, int b) { return rnd(((int)i.x + a) % period, ((int)i.y + b) % period); }; return glm::mix(glm::mix(h(0, 0), h(1, 0), f.x), glm::mix(h(0, 1), h(1, 1), f.x), f.y); }
void put(Ctx c, ID3D11Buffer* b, const std::vector<OldVertex>& v) { D3D11_MAPPED_SUBRESOURCE m; HR(c->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)); std::memcpy(m.pData, v.data(), v.size() * sizeof(OldVertex)); c->Unmap(b, 0); }
constexpr vec2 kCorner[6] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
}
void OldRenderer::layout(Env& e, Pipe& p) { e.input(p, "old_vertex", {{"POS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"UV", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0}}); }
ComPtr<ID3D11Buffer> OldRenderer::fullScreen(Env& e, Pipe& p) { layout(e, p); e.depthState(p, [](auto& d) { d.DepthEnable = FALSE; }); return e.plain(std::vector<OldVertex>{{{-1, 1, 0, 1}, {0, 0, 0, 0}, vec4(1)}, {{3, 1, 0, 1}, {2, 0, 0, 0}, vec4(1)}, {{-1, -3, 0, 1}, {0, 2, 0, 0}, vec4(1)}}, D3D11_BIND_VERTEX_BUFFER); }

OldRenderer::OldRenderer(Env& e) : e_(e) {
    auto off = [](auto& d) { d.DepthEnable = FALSE; }; auto over = [](auto& d) { auto& t = d.RenderTarget[0]; t.BlendEnable = TRUE; t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; };
    bg_ = e.pipe("old_vertex", "old_background"); full_ = fullScreen(e, bg_); cube_ = e.pipe("old_vertex", "old_color"); layout(e, cube_); e.depthState(cube_, [](auto&) {});
    sprite_ = e.pipe("old_vertex", "old_sprite"); core_ = e.pipe("old_vertex", "old_core"); for (auto* p : {&sprite_, &core_}) { layout(e, *p); e.depthState(*p, off); e.blend(*p, over); }
    vb_ = e.raw({(UINT)(kMaxVerts * sizeof(OldVertex)), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0}); wrap_ = e.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_WRAP); clamp_ = e.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR);
    const int w = kTile * kCols, h = kTile * kRows; std::vector<uint32_t> look((size_t)(w * h)), mask(look);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { int id = y / kTile * kCols + x / kTile; auto t = shape(id < 16 ? (uint32_t)id : (uint32_t)S_ROCK, id - 16, ((vec2(x % kTile, y % kTile) + .5f) / (kTile / 2.f) - 1.f) / kInset); look[(size_t)(y * w + x)] = pack({t.fixed, t.shade}); mask[(size_t)(y * w + x)] = pack({t.alpha, t.glow, 0, 1}); }
    look_ = image(e, w, h, std::move(look), kMips); mask_ = image(e, w, h, std::move(mask), kMips);
    std::vector<uint32_t> fog(65536), stars(65536); for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
        vec2 p = vec2(x, y) / 32.f; float f = smooth(.35f, .9f, noise(p, 8) * .6f + noise(p * 2.f, 16) * .28f + noise(p * 4.f, 32) * .12f); fog[(size_t)(y * 256 + x)] = pack(vec4(vec3(f), 1));
        float r = rnd(x / 16 + 91, y / 16 + 17), s = r > .93f ? smooth(-.13f, 0, -glm::length((vec2(x % 16, y % 16) + .5f) / 16.f - .5f)) * (r - .93f) * 14 : 0; stars[(size_t)(y * 256 + x)] = pack(vec4(vec3(.8f, .9f, 1) * s, 1)); }
    fog_ = image(e, 256, 256, std::move(fog), 1); stars_ = image(e, 256, 256, std::move(stars), 1); blank_ = image(e, 1, 1, {rgba(13, 26, 51)}, 1);
}
void OldRenderer::draw(Ctx c, const Tex& scene, const Tex& depth, const DrawList& d, ID3D11ShaderResourceView* core) {
    v_.clear(); auto tile = [](int id, vec2 q) { return (vec2(id % kCols, id / kCols) + q * (.5f * kInset) + .5f) / vec2(kCols, kRows); };
    const vec3 sun = glm::normalize(vec3(.4f, .8f, .5f));
    for (auto& b : d.cubes) for (int f = 0; f < 6 && v_.size() + 6 <= kMaxVerts / 2; f++) {
        int ax = f / 2; vec3 n(0); n[ax] = f & 1 ? -1.f : 1.f; vec3 wn = glm::normalize(glm::transpose(glm::inverse(glm::mat3(b.model))) * n); float light = .25f + .75f * std::max(0.f, glm::dot(wn, sun));
        for (auto k : kCorner) { vec3 p = n; p[(ax + 1) % 3] = k.x; p[(ax + 2) % 3] = k.y; vec4 q = d.viewProj * (b.model * vec4(p, 1)); q.y = -q.y; v_.push_back({q, vec4(0), vec4(vec3(b.color) * light * std::exp(-std::max(q.w, 0.f) * .025f), 1)}); }
    }
    const UINT cubes = (UINT)v_.size(); struct Run { UINT first, count; bool core; }; std::vector<Run> runs; const vec2 shake = vec2(std::sin(d.time * 91), std::cos(d.time * 77)) * d.shake * .4f;
    auto quad = [&](const Sprite& s, vec2 a, vec2 b, int id) {   // the part a..b of a sprite, both within -1..1
        if (v_.size() + 6 > kMaxVerts) return;
        bool isCore = s.shape == S_EFFECT; if (runs.empty() || runs.back().core != isCore) runs.push_back({(UINT)v_.size(), 0, isCore}); runs.back().count += 6; float cs = std::cos(s.rot), sn = std::sin(s.rot); vec4 col = s.color; if (s.shape == S_FLAME) col.a = 1;
        for (auto k : kCorner) { vec2 q = glm::mix(a, b, k * .5f + .5f), o = q * vec2(s.hx, s.hy); vec2 p = vec2(o.x * cs - o.y * sn, o.x * sn + o.y * cs) + vec2(s.x, s.y) + shake; v_.push_back({{p.x / kW * 2 - 1, 1 - p.y / kH * 2, 0, 1}, vec4(tile(id, id ? q : vec2(0)), q * .5f + .5f), col}); }
    };
    for (auto& s : d.sprites) {
        if (s.shape != S_GLYPH) { quad(s, vec2(-1), vec2(1), s.shape == S_ROCK ? 16 + (int)(s.p0 % kRocks) : (int)s.shape); continue; }
        for (int y = 0; y < 7; y++) for (int x = 0; x < 5; x++) { auto on = [&](int i) { int b = i * 7 + y; return i < 5 && (b < 32 ? s.p0 >> b & 1 : s.p1 >> (b - 32) & 1); }; if (!on(x)) continue; int from = x; while (on(x + 1)) x++; quad(s, vec2((float)from / 2.5f - 1, (float)y / 3.5f - 1), vec2((float)(x + 1) / 2.5f - 1, (float)(y + 1) / 3.5f - 1), 0); }
    }
    if (!v_.empty()) put(c, vb_.Get(), v_);
    PC p; for (int k = 0; k < 3; k++) p.v[k] = d.tint[k] * 1.3f; auto wrap = [](float x) { return x - std::floor(x); }; p.p[0] = wrap((float)d.sector * .9125f); p.p[1] = wrap((float)d.sector * .3875f - d.time * .015f); auto fall = [&](float l) { return wrap(-d.time * (4.5f / l + d.warp * 30) / 16); }; p.p[2] = fall(1); p.p[3] = fall(2); p.x = fall(3);
    e_.begin(c, scene, {0, 0, 0, 1}, &depth); e_.pc(c, p); UINT st = sizeof(OldVertex), z = 0; ID3D11SamplerState* ss[2] = {wrap_.Get(), clamp_.Get()}; c->PSSetSamplers(0, 2, ss);
    ID3D11ShaderResourceView* sky[2] = {fog_.s.Get(), stars_.s.Get()}; c->PSSetShaderResources(0, 2, sky); e_.bind(c, bg_); c->IASetVertexBuffers(0, 1, full_.GetAddressOf(), &st, &z); c->Draw(3, 0);
    c->IASetVertexBuffers(0, 1, vb_.GetAddressOf(), &st, &z); if (cubes) { e_.bind(c, cube_); c->Draw(cubes, 0); }
    ID3D11ShaderResourceView* t[3] = {look_.s.Get(), mask_.s.Get(), core ? core : blank_.s.Get()}; c->PSSetShaderResources(0, 3, t); for (auto& r : runs) { e_.bind(c, r.core ? core_ : sprite_); c->Draw(r.count, r.first); }
}
}
