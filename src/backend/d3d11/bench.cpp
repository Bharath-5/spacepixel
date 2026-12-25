#include "backend/d3d11/bench.h"
#include "harness/bench_util.h"

namespace dx {
using namespace benchmark;
namespace {
using E = std::shared_ptr<Env>;
struct Last { uint32_t n = 1; };
Pipe pipe(const E& e, const char* vs, const char* ps) { auto p = e->pipe(vs, ps); e->depthState(p, [](auto& d) { d.DepthEnable = FALSE; }); return p; }
Tex big(const E& e, const std::vector<uint32_t>* init = nullptr) { D3D11_SUBRESOURCE_DATA d{init ? init->data() : nullptr, kTex * 4, 0}; return e->tex({.w = kTex, .h = kTex, .bind = kSrv, .init = init ? &d : nullptr}); }
// n full-screen layers in one draw.
BenchWork layers(const E& e, const char* ps, bool blend, double amount, std::function<void(const std::vector<uint32_t>&, uint32_t)> check, ComPtr<ID3D11ShaderResourceView> t = {}, ComPtr<ID3D11SamplerState> s = {}) {
    auto i = e->tex({.w = kPic, .h = kPic}); auto p = pipe(e, "bn_full", ps); auto last = std::make_shared<Last>(); if (blend) e->blend(p, [](auto& d) { auto& r = d.RenderTarget[0]; r.BlendEnable = TRUE; r.DestBlend = r.DestBlendAlpha = D3D11_BLEND_ONE; });
    return {[=](uint32_t n) { last->n = n; return seconds([&] { e->run([&](Ctx c) { e->begin(c, i, {0, 0, 0, 0}); e->bind(c, p); c->PSSetShaderResources(0, 1, t.GetAddressOf()); c->PSSetSamplers(0, 1, s.GetAddressOf()); c->DrawInstanced(3, n, 0, 0); }); }); }, kPic * kPic * amount / 1e9, [=] { check(e->px(i), last->n); }};
}
BenchWork fill(const E& e) { return layers(e, "bn_fill", false, 1, [](auto& v, uint32_t n) { expect(v, [&](uint32_t) { return layerColour(n); }, "last layer"); }); }
BenchWork blend(const E& e) { return layers(e, "bn_blend", true, 1, [](auto& v, uint32_t n) { expect(v, [&](uint32_t) { return blended(n); }, "sum of all layers"); }); }
BenchWork texture(const E& e) { auto px = texels(); return layers(e, "bn_tex", false, 8, [](auto& v, uint32_t) { expectTexture(v); }, big(e, &px).s, e->sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_WRAP)); }
BenchWork triangles(const E& e) {
    auto i = e->tex({.w = kPic, .h = kPic}); auto p = pipe(e, "bn_tri", "bn_flat");
    return {[=](uint32_t n) { return seconds([&] { e->run([&](Ctx c) { e->begin(c, i); e->bind(c, p); c->DrawInstanced(kGrid * kGrid * 6, n, 0, 0); }); }); }, kGrid * kGrid * 2 / 1e6, [=] { expect(e->px(i), triangleColour, "grid of triangles"); }};
}
BenchWork draws(const E& e) {
    auto i = e->tex({.w = kPic, .h = kPic}); auto p = pipe(e, "bn_draw", "bn_flat"); auto b = e->raw({sizeof(PC), D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0});
    return {[=](uint32_t n) { return seconds([&] { e->run([&](Ctx c) { e->begin(c, i); e->bind(c, p); c->VSSetConstantBuffers(0, 1, b.GetAddressOf()); PC k; for (uint32_t r = 0; r < n; r++) for (k.a = 0; k.a < kDraws; k.a++) { D3D11_MAPPED_SUBRESOURCE m; HR(c->Map(b.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m)); std::memcpy(m.pData, &k, sizeof k); c->Unmap(b.Get(), 0); c->Draw(6, 0); } }); }); }, kDraws / 1e6, [=] { expect(e->px(i), drawColour, "separately drawn squares"); }};
}
BenchWork upload(const E& e) {
    auto i = big(e); auto px = std::make_shared<std::vector<uint32_t>>(texels());
    return {[=](uint32_t n) { return seconds([&] { for (uint32_t k = 0; k < n; k++) e->run([&](Ctx c) { c->UpdateSubresource(i.r.Get(), 0, nullptr, px->data(), kTex * 4, 0); }); }); }, kTex * kTex * 4 / 1e9, [=] { expect(e->px(i), [&](uint32_t k) { return (*px)[k]; }, "uploaded texture"); }};
}
BenchWork readback(const E& e) {
    auto px = texels(); auto i = big(e, &px); D3D11_TEXTURE2D_DESC d{kTex, kTex, 1, 1, i.f, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0}; ComPtr<ID3D11Texture2D> st; HR(e->dev->CreateTexture2D(&d, nullptr, &st)); auto got = std::make_shared<std::vector<uint32_t>>(px.size());
    return {[=](uint32_t n) { return seconds([&] { for (uint32_t k = 0; k < n; k++) { e->run([&](Ctx c) { c->CopyResource(st.Get(), i.r.Get()); }); std::lock_guard l(e->dx.lock); auto c = e->dx.ctx.Get(); D3D11_MAPPED_SUBRESOURCE m; HR(c->Map(st.Get(), 0, D3D11_MAP_READ, 0, &m)); for (UINT y = 0; y < kTex; y++) std::memcpy(got->data() + y * kTex, (const uint8_t*)m.pData + (size_t)y * m.RowPitch, kTex * 4); c->Unmap(st.Get(), 0); } }); },
        kTex * kTex * 4 / 1e9, [=] { auto v = *got; for (auto& x : v) x = e->obs(x); expect(v, [&](uint32_t k) { return px[k]; }, "texture read back"); }};
}
BenchWork copy(const E& e) {
    std::vector<uint32_t> v(kCopyBytes / 4); for (uint32_t i = 0; i < v.size(); i++) v[i] = i * 2654435761u ^ 77u; auto a = e->bufv(v), b = e->buf(kCopyBytes);
    // CopySubresourceRegion with changing halves, so that repeated copies are not redundant.
    return {[=](uint32_t n) { return seconds([&] { e->run([&](Ctx c) { for (uint32_t r = 0; r < n; r++) for (UINT h = 0; h < 2; h++) { UINT at = h * kCopyBytes / 2; D3D11_BOX x{at, 0, 0, at + kCopyBytes / 2, 1, 1}; c->CopySubresourceRegion(b.b.Get(), 0, at, 0, 0, a.b.Get(), 0, &x); } }); }); }, kCopyBytes / 1e9, [=] { expect(e->data<uint32_t>(b), [](uint32_t i) { return i * 2654435761u ^ 77u; }, "copied memory"); }};
}
BenchWork compute(const E& e) {
    auto o = e->buf(kHashN * 4); auto cs = e->cs("st_hash"); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) { last->n = n; PC k; k.a = n * kHashRounds; k.u[0] = 5; return seconds([&] { e->run([&](Ctx c) { e->go(c, cs, {o.u.Get()}, {}, kHashN / 64, 1, 1, k); }); }); }, 4. * kHashN * kHashRounds / 1e9, [=] { auto v = e->data<uint32_t>(o); v.resize(16); expect(v, [&](uint32_t i) { return hashOf(i, 5, last->n * kHashRounds); }, "compute result"); }};
}
BenchWork shaders(const E& e) {                          // creates shaders and uses each one, so a driver cannot put the work off
    auto i = e->tex(); auto p = pipe(e, "bn_full", "bn_blend"); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) {
        std::vector<std::vector<uint8_t>> code; for (uint32_t k = 0; k < n; k++) code.push_back(e->dx.code("bn_pipe.ps", strf("#define K %uu\n", last->n = unique())));   // HLSL to bytecode is not the driver's work, so it is not timed
        return seconds([&] { e->run([&](Ctx c) { e->begin(c, i); e->bind(c, p); for (auto& b : code) { ComPtr<ID3D11PixelShader> s; HR(e->dev->CreatePixelShader(b.data(), b.size(), nullptr, &s)); c->PSSetShader(s.Get(), nullptr, 0); c->Draw(3, 0); } }); });
    }, 1, [=] { expect(e->px(i), [&](uint32_t) { return 0xff000000u | last->n; }, "picture from the last new shader"); }};
}
const struct Kind { const char *id, *name, *unit; BenchWork (*make)(const E&); } kKinds[] = {
    {"fill", "Fill rate", "Gpixel/s", fill}, {"blend", "Fill rate with blending", "Gpixel/s", blend}, {"texture", "Filtered texture samples", "Gtexel/s", texture}, {"triangles", "Small triangles", "Mtriangle/s", triangles}, {"draws", "Draw calls with changing data", "Mdraw/s", draws},
    {"compute", "Integer compute", "Gop/s", compute}, {"copy", "Copy within GPU memory", "GB/s", copy}, {"upload", "Upload to a texture", "GB/s", upload}, {"readback", "Read a texture back", "GB/s", readback}, {"shaders", "New shaders compiled and used", "shader/s", shaders}};
}
std::vector<BenchInfo> benchList() { std::vector<BenchInfo> v; for (auto& k : kKinds) v.push_back({k.id, k.name, k.unit}); return v; }
BenchWork makeBench(Dx& dx, size_t i) {
    if (dx.fl < D3D_FEATURE_LEVEL_11_0) throw SkipTest("needs feature level 11_0");
    auto e = std::make_shared<Env>(dx); e->inject = dx.opt.injectFail == "all" || dx.opt.injectFail == kKinds[i].id; return kKinds[i].make(e);
}
}
