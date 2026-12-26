#include "backend/d3d12/load.h"
#include "harness/bench_util.h"

namespace d12 {
using namespace benchmark;
namespace {
using E = std::shared_ptr<Env>;
struct Last { uint32_t n = 1; };
Tex big(const E& e, const std::vector<uint32_t>* init = nullptr) { return e->tex({.w = kTex, .h = kTex, .flags = kNone}, init ? init->data() : nullptr); }
double timed(const E& e, const std::function<void(Cmd&)>& f) { return seconds([&] { e->run(f); }); }
// n full-screen layers in one draw.
BenchWork layers(const E& e, const char* ps, bool blend, double amount, std::function<void(const std::vector<uint32_t>&, uint32_t)> check, const Views& v = {}) {
    auto i = e->tex({.w = kPic, .h = kPic}); Gp g("bn_full", ps); if (blend) { g.rt().BlendEnable = TRUE; g.rt().DestBlend = g.rt().DestBlendAlpha = D3D12_BLEND_ONE; } auto p = e->gfx(g); auto s = e->set(v); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) { last->n = n; return timed(e, [&](Cmd& c) { for (auto& t : s.keep->srv) c.to(t, kSrvState); e->begin(c, i, {0, 0, 0, 0}); e->bind(c, p, &s); c->DrawInstanced(3, n, 0, 0); }); }, kPic * kPic * amount / 1e9, [=] { check(e->px(i), last->n); }};
}
BenchWork fill(const E& e) { return layers(e, "bn_fill", false, 1, [](auto& v, uint32_t n) { expect(v, [&](uint32_t) { return layerColour(n); }, "last layer"); }); }
BenchWork blend(const E& e) { return layers(e, "bn_blend", true, 1, [](auto& v, uint32_t n) { expect(v, [&](uint32_t) { return blended(n); }, "sum of all layers"); }); }
BenchWork texture(const E& e) { auto px = texels(); return layers(e, "bn_tex", false, 8, [](auto& v, uint32_t) { expectTexture(v); }, {.srv = {big(e, &px)}, .smp = {Env::smp(D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_WRAP)}}); }
BenchWork triangles(const E& e) {
    auto i = e->tex({.w = kPic, .h = kPic}); auto p = e->gfx(Gp("bn_tri", "bn_flat"));
    return {[=](uint32_t n) { return timed(e, [&](Cmd& c) { e->begin(c, i); e->bind(c, p); c->DrawInstanced(kGrid * kGrid * 6, n, 0, 0); }); }, kGrid * kGrid * 2 / 1e6, [=] { expect(e->px(i), triangleColour, "grid of triangles"); }};
}
BenchWork draws(const E& e) {                            // a root constant changes before every draw
    auto i = e->tex({.w = kPic, .h = kPic}); auto p = e->gfx(Gp("bn_draw", "bn_flat"));
    return {[=](uint32_t n) { return timed(e, [&](Cmd& c) { e->begin(c, i); e->bind(c, p); e->pc(c, {}); for (uint32_t r = 0; r < n; r++) for (uint32_t k = 0; k < kDraws; k++) { c->SetGraphicsRoot32BitConstant(0, k, 3); c->DrawInstanced(6, 1, 0, 0); } }); }, kDraws / 1e6, [=] { expect(e->px(i), drawColour, "separately drawn squares"); }};
}
BenchWork upload(const E& e) {
    auto i = big(e); auto px = std::make_shared<std::vector<uint32_t>>(texels()); return {[=](uint32_t n) { return seconds([&] { for (uint32_t k = 0; k < n; k++) e->upload(i, px->data(), kTex * 4); }); }, kTex * kTex * 4 / 1e9, [=] { expect(e->px(i), [&](uint32_t k) { return (*px)[k]; }, "uploaded texture"); }};
}
BenchWork readback(const E& e) {
    auto px = std::make_shared<std::vector<uint32_t>>(texels()); auto i = big(e, px.get()); auto got = std::make_shared<std::vector<uint32_t>>(); return {[=](uint32_t n) { return seconds([&] { for (uint32_t k = 0; k < n; k++) *got = e->px(i); }); }, kTex * kTex * 4 / 1e9, [=] { expect(*got, [&](uint32_t k) { return (*px)[k]; }, "texture read back"); }};
}
BenchWork copy(const E& e) {
    std::vector<uint32_t> v(kCopyBytes / 4); for (uint32_t i = 0; i < v.size(); i++) v[i] = i * 2654435761u ^ 77u; auto a = e->bufv(v), b = e->buf(kCopyBytes);
    // Changing halves, with a barrier between rounds, so that repeated copies are neither redundant nor overlapping.
    return {[=](uint32_t n) { return timed(e, [&](Cmd& c) { c.to(a, kFrom); for (uint32_t r = 0; r < n; r++) { if (r) c.to(b, kCommon); c.to(b, kTo); for (UINT64 h = 0; h < 2; h++) c->CopyBufferRegion(b.get(), h * kCopyBytes / 2, a.get(), h * kCopyBytes / 2, kCopyBytes / 2); } }); }, kCopyBytes / 1e9, [=] { expect(e->data<uint32_t>(b), [](uint32_t i) { return i * 2654435761u ^ 77u; }, "copied memory"); }};
}
BenchWork compute(const E& e) {
    auto o = e->buf(kHashN * 4); auto s = e->set({.uav = {o}}); auto p = e->cs("st_hash"); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) { last->n = n; PC k; k.a = n * kHashRounds; k.u[0] = 5; return timed(e, [&](Cmd& c) { c.to(o, kUavState); e->go(c, p, s, kHashN / 64, 1, 1, k); }); }, 4. * kHashN * kHashRounds / 1e9, [=] { auto v = e->data<uint32_t>(o); v.resize(16); expect(v, [&](uint32_t i) { return hashOf(i, 5, last->n * kHashRounds); }, "compute result"); }};
}
BenchWork pipelines(const E& e) {                        // creates pipelines and uses each one, so a driver cannot put the work off
    auto i = e->tex(); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) {
        std::vector<Gp> g; for (uint32_t k = 0; k < n; k++) { g.emplace_back("bn_full", ""); g.back().psCode = e->dx.code("bn_pipe.ps", strf("#define K %uu\n", last->n = unique())); }   // HLSL to bytecode is not the driver's work, so it is not timed
        std::vector<Pso> p; return seconds([&] { e->run([&](Cmd& c) { e->begin(c, i); for (auto& x : g) { p.push_back(e->gfx(x)); e->bind(c, p.back()); c->DrawInstanced(3, 1, 0, 0); } }); });
    }, 1, [=] { expect(e->px(i), [&](uint32_t) { return 0xff000000u | last->n; }, "picture from the last new pipeline"); }};
}
const struct Kind { const char *id, *name, *unit; BenchWork (*make)(const E&); } kKinds[] = {
    {"fill", "Fill rate", "Gpixel/s", fill}, {"blend", "Fill rate with blending", "Gpixel/s", blend}, {"texture", "Filtered texture samples", "Gtexel/s", texture}, {"triangles", "Small triangles", "Mtriangle/s", triangles}, {"draws", "Draw calls with changing data", "Mdraw/s", draws},
    {"compute", "Integer compute", "Gop/s", compute}, {"copy", "Copy within GPU memory", "GB/s", copy}, {"upload", "Upload to a texture", "GB/s", upload}, {"readback", "Read a texture back", "GB/s", readback}, {"pipelines", "New pipelines compiled and used", "pipeline/s", pipelines}};
}
std::vector<BenchInfo> benchList() { std::vector<BenchInfo> v; for (auto& k : kKinds) v.push_back({k.id, k.name, k.unit}); return v; }
BenchWork makeBench(Dx& dx, size_t i) { auto e = std::make_shared<Env>(dx); e->inject = dx.opt.injectFail == "all" || dx.opt.injectFail == kKinds[i].id; return kKinds[i].make(e); }
}
