#include "backend/vulkan/bench.h"
#include "harness/bench_util.h"

using namespace benchmark;
namespace {
using E = std::shared_ptr<Env>;
struct Last { uint32_t n = 1; };
GP additive(const std::string& vs, const std::string& fs, VkPipelineLayout l) { GP g(vs, fs, l); g.alpha(VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE); return g; }
// n full-screen layers in one draw.
BenchWork layers(const E& e, const char* fs, bool blend, double amount, std::function<void(const std::vector<uint32_t>&, uint32_t)> check, const std::vector<Write>& w = {}) {
    auto i = e->img({.w = kPic, .h = kPic}); Set s; if (!w.empty()) s = e->set(w); auto pl = w.empty() ? e->layout() : s.pl; GP g = blend ? additive("bn_full.vert", fs, pl) : GP("bn_full.vert", fs, pl); auto p = e->gfx(g); auto last = std::make_shared<Last>(); bool tex = !w.empty();
    return {[=](uint32_t n) { last->n = n; return seconds([&] { e->run([&](VkCommandBuffer c) { e->begin(c, i, {0, 0, 0, 0}); e->bind(c, p, tex ? &s : nullptr); vkCmdDraw(c, 3, n, 0, 0); e->end(c); }); }); }, kPic * kPic * amount / 1e9, [=] { check(e->px(i), last->n); }};
}
BenchWork fill(const E& e) { return layers(e, "bn_fill.frag", false, 1, [](auto& v, uint32_t n) { expect(v, [&](uint32_t) { return layerColour(n); }, "last layer"); }); }
BenchWork blend(const E& e) { return layers(e, "bn_blend.frag", true, 1, [](auto& v, uint32_t n) { expect(v, [&](uint32_t) { return blended(n); }, "sum of all layers"); }); }
BenchWork texture(const E& e) { auto t = e->img({.w = kTex, .h = kTex}); auto px = texels(); e->upload(t, px.data(), px.size() * 4); return layers(e, "bn_tex.frag", false, 8, [](auto& v, uint32_t) { expectTexture(v); }, {tx(0, t, e->sampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT))}); }
BenchWork triangles(const E& e) {
    auto i = e->img({.w = kPic, .h = kPic}); GP g("bn_tri.vert", "bn_flat.frag", e->layout()); auto p = e->gfx(g);
    return {[=](uint32_t n) { return seconds([&] { e->run([&](VkCommandBuffer c) { e->begin(c, i); e->bind(c, p); vkCmdDraw(c, kGrid * kGrid * 6, n, 0, 0); e->end(c); }); }); }, kGrid * kGrid * 2 / 1e6, [=] { expect(e->px(i), triangleColour, "grid of triangles"); }};
}
BenchWork draws(const E& e) {
    auto i = e->img({.w = kPic, .h = kPic}); auto pl = e->layout(); GP g("bn_draw.vert", "bn_flat.frag", pl); auto p = e->gfx(g);
    return {[=](uint32_t n) { return seconds([&] { e->run([&](VkCommandBuffer c) { e->begin(c, i); e->bind(c, p); PC k; for (uint32_t r = 0; r < n; r++) for (k.a = 0; k.a < kDraws; k.a++) { e->pc(c, pl, k); vkCmdDraw(c, 6, 1, 0, 0); } e->end(c); }); }); }, kDraws / 1e6, [=] { expect(e->px(i), drawColour, "separately drawn squares"); }};
}
VkBufferImageCopy whole() { return {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {kTex, kTex, 1}}; }
BenchWork upload(const E& e) {
    auto i = e->img({.w = kTex, .h = kTex}); auto b = e->buf(kTex * kTex * 4); auto px = std::make_shared<std::vector<uint32_t>>(texels());
    return {[=](uint32_t n) { return seconds([&] { for (uint32_t k = 0; k < n; k++) { std::memcpy(b.map, px->data(), b.size); e->run([&](VkCommandBuffer c) { Env::bar(c); auto r = whole(); vkCmdCopyBufferToImage(c, b.b, i.i, VK_IMAGE_LAYOUT_GENERAL, 1, &r); }); } }); }, kTex * kTex * 4 / 1e9, [=] { expect(e->px(i), [&](uint32_t k) { return (*px)[k]; }, "uploaded texture"); }};
}
BenchWork readback(const E& e) {
    auto i = e->img({.w = kTex, .h = kTex}); auto b = e->buf(kTex * kTex * 4); auto px = texels(); e->upload(i, px.data(), px.size() * 4); auto got = std::make_shared<std::vector<uint32_t>>(px.size());
    return {[=](uint32_t n) { return seconds([&] { for (uint32_t k = 0; k < n; k++) { e->run([&](VkCommandBuffer c) { auto r = whole(); vkCmdCopyImageToBuffer(c, i.i, VK_IMAGE_LAYOUT_GENERAL, b.b, 1, &r); Env::bar(c); }); std::memcpy(got->data(), b.map, b.size); } }); }, kTex * kTex * 4 / 1e9, [=] { auto v = *got; for (auto& x : v) x = e->obs(x); expect(v, [&](uint32_t k) { return px[k]; }, "texture read back"); }};
}
BenchWork copy(const E& e) {
    auto a = e->vram(kCopyBytes), b = e->vram(kCopyBytes), host = e->buf(kCopyBytes); auto f = e->cs("st_fill.comp", {sb(0, a)}); PC k; k.a = 2654435761u; k.b = 77; VkBufferCopy all{0, 0, kCopyBytes}; e->run([&](VkCommandBuffer c) { e->go(c, f, kCopyBytes / 1024, 1, 1, k); });
    return {[=](uint32_t n) { return seconds([&] { e->run([&](VkCommandBuffer c) { for (uint32_t r = 0; r < n; r++) { vkCmdCopyBuffer(c, a.b, b.b, 1, &all); Env::bar(c); } }); }); }, kCopyBytes / 1e9,
        [=] { e->run([&](VkCommandBuffer c) { vkCmdCopyBuffer(c, b.b, host.b, 1, &all); Env::bar(c); }); expect(e->data<uint32_t>(host), [](uint32_t i) { return i * 2654435761u ^ 77u; }, "copied memory"); }};
}
BenchWork compute(const E& e) {
    auto o = e->buf(kHashN * 4); auto cs = e->cs("st_hash.comp", {sb(0, o)}); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) { last->n = n; PC k; k.a = n * kHashRounds; k.b = 5; return seconds([&] { e->run([&](VkCommandBuffer c) { e->go(c, cs, kHashN / 64, 1, 1, k); }); }); }, 4. * kHashN * kHashRounds / 1e9, [=] { auto v = e->data<uint32_t>(o); v.resize(16); expect(v, [&](uint32_t i) { return hashOf(i, 5, last->n * kHashRounds); }, "compute result"); }};
}
BenchWork shaders(const E& e) {                          // creates pipelines and uses each one, so a driver cannot put the work off
    auto i = e->img({.w = 64, .h = 64}); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) { Env t(e->vk); auto pl = t.layout(); return seconds([&] { t.run([&](VkCommandBuffer c) { t.begin(c, i); for (uint32_t k = 0; k < n; k++) { GP g("bn_full.vert", "bn_pipe.frag", pl); g.spec.v = {last->n = unique()}; t.bind(c, t.gfx(g)); vkCmdDraw(c, 3, 1, 0, 0); } t.end(c); }); }); }, 1,
        [=] { expect(e->px(i), [&](uint32_t) { return 0xff000000u | last->n; }, "picture from the last new shader"); }};
}
const struct Kind { const char *id, *name, *unit; BenchWork (*make)(const E&); } kKinds[] = {
    {"fill", "Fill rate", "Gpixel/s", fill}, {"blend", "Fill rate with blending", "Gpixel/s", blend}, {"texture", "Filtered texture samples", "Gtexel/s", texture}, {"triangles", "Small triangles", "Mtriangle/s", triangles}, {"draws", "Draw calls with changing data", "Mdraw/s", draws},
    {"compute", "Integer compute", "Gop/s", compute}, {"copy", "Copy within GPU memory", "GB/s", copy}, {"upload", "Upload to a texture", "GB/s", upload}, {"readback", "Read a texture back", "GB/s", readback}, {"shaders", "New shaders compiled and used", "shader/s", shaders}};
}
std::vector<BenchInfo> benchList() { std::vector<BenchInfo> v; for (auto& k : kKinds) v.push_back({k.id, k.name, k.unit}); return v; }
BenchWork makeBench(Vk& vk, size_t i) { auto e = std::make_shared<Env>(vk); e->inject = vk.opt.injectFail == "all" || vk.opt.injectFail == kKinds[i].id; return kKinds[i].make(e); }
