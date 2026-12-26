// Textures, samplers and formats.
#include "backend/d3d12/tests/common.h"
namespace d12 {
namespace {
struct Bits { std::array<uint8_t, 16> b{}; int n = 0; Bits& put(uint32_t v, int w) { for (int k = 0; k < w; k++, n++) b[(size_t)n / 8] |= (uint8_t)((v >> k & 1) << (n % 8)); return *this; } std::vector<uint8_t> bytes() const { return {b.begin(), b.end()}; } };
D3D12_SHADER_RESOURCE_VIEW_DESC view(DXGI_FORMAT f, D3D12_SRV_DIMENSION k) { D3D12_SHADER_RESOURCE_VIEW_DESC d{}; d.Format = f; d.ViewDimension = k; d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; return d; }
constexpr auto kWrap = D3D12_TEXTURE_ADDRESS_MODE_WRAP; constexpr auto kLinear = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
constexpr auto kPlain = kNone;                                   // a texture that is only read
// Draws rectangles that read one texture each.
struct Draw { Tex t; Set s; PC k; };
void draws(Env& e, Cmd& c, const Tex& i, const Pso& p, const std::vector<Draw>& v) { for (auto& d : v) c.to(d.t, kSrvState); e.begin(c, i); for (auto& d : v) { e.bind(c, p, &d.s); quad(e, c, d.k); } }
void cubes(Env& e, const char* shader, UINT n, int step) {
    auto f = [step](uint32_t k) { return rgba((int)k * step, 255 - (int)k * step, k & 1 ? 255 : 0); }; std::vector<uint32_t> px; for (uint32_t k = 0; k < n * 6; k++) px.insert(px.end(), 16, f(k)); auto t = e.tex({.w = 4, .h = 4, .layers = n * 6, .flags = kPlain}, px.data()); auto o = e.out(); auto s = e.set({.srv = {t}, .uav = {o}});
    auto d = view(t.f, n > 1 ? D3D12_SRV_DIMENSION_TEXTURECUBEARRAY : D3D12_SRV_DIMENSION_TEXTURECUBE); if (n > 1) d.TextureCubeArray = {0, 1, 0, n, 0}; else d.TextureCube = {0, 1, 0}; e.srv(s, 0, t.get(), &d); auto p = e.cs(shader);
    e.frame = [=, &e](Cmd& c, float) { c.to(t, kSrvState); c.to(o, kUavState); e.go(c, p, s); }; e.check = [=, &e] { e.grid(o, [=](uint32_t k) { return f((k >> 6) % (n * 6)); }, "face chosen by direction"); };
}
}
D12_SUITE(3) {
T.push_back({3, "point_sampling", "NEAREST SAMPLING", {}, {}, [](Env& e) {
    std::vector<uint32_t> v(16); for (uint32_t k = 0; k < 16; k++) v[k] = pat(k * 263 % 4096); auto t = e.tex({.w = 4, .h = 4, .flags = kPlain}, v.data()); auto i = e.target(); auto p = e.gfx(Gp("quad", "tex")); auto s = e.set({.srv = {t}, .smp = {Env::smp(D3D12_FILTER_MIN_MAG_MIP_POINT, kWrap)}});
    e.frame = [=, &e](Cmd& c, float tm) { draws(e, c, i, p, {{t, s, rect(0, 0, 64, 64, {1, 1, sway(tm, .25f), 0})}}); }; e.check = [=, &e] { e.grid(i, [=](uint32_t k) { return v[(k >> 6) / 16 * 4 + (k & 63) / 16]; }, "magnified texels"); };
}});
T.push_back({3, "bilinear", "BILINEAR FILTERING", {}, {}, [](Env& e) {
    const uint32_t v[4] = {uBLACK, uRED, uGREEN, rgba(255, 255, 0)}; auto t = e.tex({.w = 2, .h = 2, .flags = kPlain}, v); auto i = e.target(); auto p = e.gfx(Gp("quad", "tex")); auto s = e.set({.srv = {t}, .smp = {Env::smp(kLinear)}}); e.frame = [=, &e](Cmd& c, float tm) { draws(e, c, i, p, {{t, s, rect(0, 0, 64, 64, {1, 1, sway(tm, .3f), 0})}}); };
    e.check = [=, &e] { auto q = e.px(i); auto w = [](int x) { return (int)std::lround(255 * std::clamp((x + .5) / 32 - .5, 0., 1.)); }; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) e.close(q[(size_t)at(x, y)], {w(x), w(y), 0, 255}, strf("blend at (%d,%d)", x, y).c_str(), 3); };
}});
T.push_back({3, "address_modes", "TEXTURE ADDRESS MODES", {}, {}, [](Env& e) {
    const std::vector<uint32_t> v{uRED, uGREEN, uBLUE, uWHITE}; auto t = e.tex({.w = 4, .h = 1, .flags = kPlain}, v.data()); auto i = e.target(); auto p = e.gfx(Gp("quad", "tex")); std::vector<Draw> d;
    for (auto m : {kWrap, D3D12_TEXTURE_ADDRESS_MODE_MIRROR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_BORDER}) { auto s = Env::smp(D3D12_FILTER_MIN_MAG_MIP_POINT, m); s.BorderColor[3] = 1; float y = (float)d.size() * 16; d.push_back({t, e.set({.srv = {t}, .smp = {s}}), rect(0, y, 64, y + 16, {3, 0, -1, .5f})}); }   // u runs from -1 to 2; the border is opaque black
    e.frame = [=, &e](Cmd& c, float) { draws(e, c, i, p, d); };
    e.check = [=, &e] { e.grid(i, [=](uint32_t k) { int x = (int)std::floor(((k & 63) + .5) / 64 * 12) - 4; switch (k >> 10) { case 0: return v[(size_t)(x + 4) % 4]; case 1: { int m = (x + 8) % 8; return v[(size_t)(m < 4 ? m : 7 - m)]; } case 2: return v[(size_t)std::clamp(x, 0, 3)]; default: return x < 0 || x > 3 ? uBLACK : v[(size_t)x]; } }, "wrap, mirror, clamp, border"); };
}});
T.push_back({3, "mip_levels", "MIP LEVELS AND TRILINEAR", {}, {}, [](Env& e) {
    auto t = e.tex({.w = 8, .h = 8, .mips = 4, .flags = kPlain}); const uint32_t col[4] = {uRED, uGREEN, uBLUE, uBLACK}; for (UINT m = 0; m < 4; m++) { std::vector<uint32_t> v(64, col[m]); e.upload(t, v.data(), 32u >> m, m); } auto low = Env::smp(kLinear); low.MinLOD = 2; auto s = e.set({.srv = {t}, .smp = {Env::smp(kLinear)}}), s2 = e.set({.srv = {t}, .smp = {low}});
    auto i = e.target(); auto p = e.gfx(Gp("quad", "texlod")); std::vector<Draw> d; const float l[4] = {0, 1, .5f, 1.5f}; for (int k = 0; k < 4; k++) d.push_back({t, s, rect(k * 12.f, 0, k * 12.f + 12, 64, {l[k], 0, 0, 0})}); d.push_back({t, s2, rect(48, 0, 64, 64, {0, 0, 0, 0})}); e.frame = [=, &e](Cmd& c, float) { draws(e, c, i, p, d); };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(6, 30)], {255, 0, 0, 255}, "level 0"); e.close(q[at(18, 30)], {0, 255, 0, 255}, "level 1"); e.close(q[at(30, 30)], {128, 128, 0, 255}, "between 0 and 1"); e.close(q[at(42, 30)], {0, 128, 128, 255}, "between 1 and 2"); e.close(q[at(56, 30)], {0, 0, 255, 255}, "MinLOD"); };
}});
T.push_back({3, "texture_array", "TEXTURE ARRAYS", {}, {}, [](Env& e) {
    std::vector<uint32_t> v; for (int k = 0; k < 4; k++) v.insert(v.end(), 16, rgba(k * 80, 255 - k * 60, 30)); auto t = e.tex({.w = 4, .h = 4, .layers = 4, .flags = kPlain}, v.data()); auto s = e.set({.srv = {t}}); auto i = e.target(); auto p = e.gfx(Gp("quad", "texarr"));
    e.frame = [=, &e](Cmd& c, float tm) { std::vector<Draw> d; for (uint32_t k = 0; k < 4; k++) { d.push_back({t, s, rect(k * 16.f, 0, k * 16.f + 16, 64)}); d.back().k.a = (k + (uint32_t)(tm * 4)) % 4; } draws(e, c, i, p, d); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { int l = (int)(k & 63) / 16; return rgba(l * 80, 255 - l * 60, 30); }, "layers"); };
}});
T.push_back({3, "cube_map", "CUBE MAPS", {}, {}, [](Env& e) { cubes(e, "cubemap", 1, 40); }});
T.push_back({3, "cube_array", "CUBE MAP ARRAYS", {}, {}, [](Env& e) { cubes(e, "cubearr", 2, 20); }});
T.push_back({3, "texture_3d", "3D TEXTURES", {}, {}, [](Env& e) {
    auto t = e.tex({.w = 16, .h = 16, .d = 16, .flags = kUav}); auto o = e.out(); auto w = e.cs("write3d"), r = e.cs("read3d"); auto sw = e.set({.uav = {t}}), sr = e.set({.srv = {t}, .uav = {o}}); e.frame = [=, &e](Cmd& c, float) { c.to(t, kUavState); e.go(c, w, sw, 4, 4, 4); c.to(t, kSrvState); c.to(o, kUavState); e.go(c, r, sr); };
    e.check = [=, &e] { auto want = [](uint32_t i) { return rgba((int)(i & 15) * 17, (int)(i >> 4 & 15) * 17, (int)(i >> 8) * 17); }; e.grid(t, want, "written volume"); e.grid(o, want, "sampled volume"); };
}});
T.push_back({3, "block_compression", "COMPRESSED TEXTURES BC1 TO BC7", {}, {}, [](Env& e) {
    struct K { DXGI_FORMAT f; std::vector<uint8_t> b; std::array<int, 4> want; const char* name; };
    const std::vector<K> ks{
        {DXGI_FORMAT_BC1_UNORM, {0x00, 0xf8, 0x00, 0xf8, 0, 0, 0, 0}, {255, 0, 0, 255}, "BC1"},
        {DXGI_FORMAT_BC3_UNORM, {0x80, 0x80, 0, 0, 0, 0, 0, 0, 0xe0, 0x07, 0xe0, 0x07, 0, 0, 0, 0}, {0, 255, 0, 128}, "BC3"},
        {DXGI_FORMAT_BC4_UNORM, {0xc0, 0xc0, 0, 0, 0, 0, 0, 0}, {192, 0, 0, 255}, "BC4"},
        {DXGI_FORMAT_BC5_UNORM, {0x40, 0x40, 0, 0, 0, 0, 0, 0, 0xc0, 0xc0, 0, 0, 0, 0, 0, 0}, {64, 192, 0, 255}, "BC5"},
        {DXGI_FORMAT_BC6H_UF16, Bits().put(3, 5).put(495, 10).put(0, 10).put(495, 10).put(495, 10).put(0, 10).put(495, 10).bytes(), {255, 0, 255, 255}, "BC6H"},   // mode 11, both ends 1.0
        {DXGI_FORMAT_BC7_UNORM, Bits().put(32, 6).put(0, 2).put(127, 7).put(127, 7).put(64, 7).put(64, 7).put(0, 7).put(0, 7).put(255, 8).put(255, 8).bytes(), {255, 129, 0, 255}, "BC7"}};   // mode 5
    auto i = e.target(); auto p = e.gfx(Gp("quad", "tex")); std::vector<Draw> d; for (auto& k : ks) { std::vector<uint8_t> b; for (int n = 0; n < 16; n++) b.insert(b.end(), k.b.begin(), k.b.end()); auto t = e.tex({.f = k.f, .w = 16, .h = 16, .flags = kPlain}, b.data()); float x = (float)d.size() * 10; d.push_back({t, e.set({.srv = {t}}), rect(x, 0, x + 10, 64)}); }
    e.frame = [=, &e](Cmd& c, float) { draws(e, c, i, p, d); }; e.check = [=, &e] { auto q = e.px(i); for (size_t k = 0; k < 6; k++) e.close(q[k * 10 + 5 + 30 * 64], ks[k].want, ks[k].name, 1); };
}});
T.push_back({3, "srgb", "SRGB CONVERSION", {}, {}, [](Env& e) {
    const uint32_t v = rgba(128, 64, 255); auto t = e.tex({.f = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, .w = 1, .h = 1, .flags = kPlain}, &v); auto lin = e.target(), enc = e.tex({.f = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB}); Gp g("quad", "tex"); auto p = e.gfx(g); g.d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; auto p2 = e.gfx(g); auto s = e.set({.srv = {t}});
    e.frame = [=, &e](Cmd& c, float) { draws(e, c, lin, p, {{t, s, rect(0, 0, 64, 64)}}); draws(e, c, enc, p2, {{t, s, rect(0, 0, 64, 64)}}); }; e.check = [=, &e] { e.close(e.px(lin)[at(9, 9)], {55, 13, 255, 255}, "decoded", 1); e.close(e.px(enc)[at(9, 9)], {128, 64, 255, 255}, "decoded and encoded again", 1); };
}});
T.push_back({3, "render_formats", "RENDER TARGET FORMATS", {}, {}, [](Env& e) {
    std::vector<Tex> i; std::vector<Pso> p; for (auto f : {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT, DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R16G16_UNORM}) { i.push_back(e.tex({.f = f})); Gp g("quad", "color"); g.d.RTVFormats[0] = f; p.push_back(e.gfx(g)); } e.show(i[0]);
    e.frame = [=, &e](Cmd& c, float) { for (size_t k = 0; k < i.size(); k++) { e.begin(c, i[k]); e.bind(c, p[k]); quad(e, c, rect(0, 0, 64, 64, {0, .25f, 1, 1})); } };
    e.check = [=, &e] {   // the exact bits of (0, 0.25, 1, 1) in each format
        e.eq(e.px<uint64_t>(i[0])[99], 0x3c003c0034000000ull, "RGBA16F"); e.eq(e.px(i[1])[99], 0x340u << 11 | 0x1e0u << 22, "R11G11B10F"); e.eq(e.px(i[2])[99], 256u << 10 | 1023u << 20 | 3u << 30, "RGB10A2"); auto f = e.px<std::array<float, 4>>(i[3])[99]; e.expect(f[0] == 0 && f[1] == .25f && f[2] == 1 && f[3] == 1, "RGBA32F is not exact"); e.eq(e.px(i[4])[99] >> 16, 16384u, "RG16");
    };
}});
T.push_back({3, "gather", "TEXTURE GATHER", {}, {}, [](Env& e) {
    const uint32_t v[4] = {rgba(10, 0, 0), rgba(20, 0, 0), rgba(30, 0, 0), rgba(40, 0, 0)}; auto t = e.tex({.w = 2, .h = 2, .flags = kPlain}, v); auto o = e.out(); auto p = e.cs("gather"); auto s = e.set({.srv = {t}, .uav = {o}}); e.frame = [=, &e](Cmd& c, float) { c.to(t, kSrvState); c.to(o, kUavState); e.go(c, p, s); }; e.check = [=, &e] { e.grid(o, [](uint32_t) { return rgba(30, 40, 20, 10); }, "four texels, counter-clockwise from the lower left"); };
}});
T.push_back({3, "shadow_sampler", "DEPTH TEXTURES AND COMPARISON SAMPLERS", {}, {}, [](Env& e) {
    auto z = e.depth(DXGI_FORMAT_R32_TYPELESS); auto a = e.tex(), i = e.target(); Gp g("quad", "color"); g.depth(); auto fill = e.gfx(g); auto p = e.gfx(Gp("quad", "compare")); auto sm = Env::smp(D3D12_FILTER_COMPARISON_MIN_MAG_MIP_POINT); sm.ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; auto s = e.set({.srv = {z}, .smp = {sm}});
    e.frame = [=, &e](Cmd& c, float) { e.begin(c, a, BLACK, &z); e.bind(c, fill); quad(e, c, rect(0, 0, 32, 64, WHITE, .25f)); c.to(z, kSrvState); e.begin(c, i); e.bind(c, p, &s); quad(e, c, rect(0, 0, 64, 64)); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 63) < 32 ? uGREEN : uRED; }, "0.5 compared with the depth picture"); };
}});
T.push_back({3, "texture_uav", "SHADERS WRITING TEXTURES", {}, {}, [](Env& e) {
    auto t = e.tex({.f = DXGI_FORMAT_R32_UINT, .flags = kUav}); auto p = e.cs("rwtex"); auto s = e.set({.uav = {t}}); D3D12_CPU_DESCRIPTOR_HANDLE h{}; ComPtr<ID3D12DescriptorHeap> heap; D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0}; HR12(e.dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&heap))); h = heap->GetCPUDescriptorHandleForHeapStart(); e.dev->CreateUnorderedAccessView(t.get(), nullptr, nullptr, h);
    auto g = s.v; g.ptr += (UINT64)kSrvs * e.dev->GetDescriptorHandleIncrementSize(hd.Type); e.frame = [=, &e, keep = heap](Cmd& c, float) { e.heaps(c); c.to(t, kUavState); const UINT one[4] = {1, 0, 0, 0}; c->ClearUnorderedAccessViewUint(g, h, t.get(), one, 0, nullptr); c.to(t, kUavState); e.go(c, p, s, 8, 8); }; e.check = [=, &e] { e.grid(t, [](uint32_t i) { return pat(i) + 1; }, "read, added and written"); };
}});
T.push_back({3, "copy_regions", "COPYING PARTS OF TEXTURES", {}, {}, [](Env& e) {
    auto px = pattern(); auto a = e.tex({}, px.data()), i = e.target(); e.frame = [=](Cmd& c, float) { c.to(a, kFrom); c.to(i, kTo); for (UINT k = 0; k < 16; k++) { D3D12_TEXTURE_COPY_LOCATION to{i.get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, from{a.get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; UINT x = (15 - k) % 4 * 16, y = (15 - k) / 4 * 16; D3D12_BOX b{x, y, 0, x + 16, y + 16, 1}; c->CopyTextureRegion(&to, k % 4 * 16, k / 4 * 16, 0, &from, &b); } };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6; return pat(((3 - y / 16) * 16 + y % 16) * 64 + (3 - x / 16) * 16 + x % 16); }, "tiles in reverse order"); };
}});
T.push_back({3, "static_samplers", "SAMPLERS IN THE ROOT SIGNATURE", {}, {}, [](Env& e) {
    const uint32_t v[2] = {uRED, uGREEN}; auto t = e.tex({.w = 2, .h = 1, .flags = kPlain}, v); auto i = e.target(); D3D12_DESCRIPTOR_RANGE r{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, 0}; D3D12_ROOT_PARAMETER p[2]{}; p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[0].Constants = {0, 0, 16}; p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[1].DescriptorTable = {1, &r};
    D3D12_STATIC_SAMPLER_DESC sd{}; sd.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT; sd.AddressU = sd.AddressV = sd.AddressW = kWrap; sd.MaxLOD = D3D12_FLOAT32_MAX; sd.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER; auto rs = e.dx.rootSignature({2, p, 1, &sd, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT}); auto ps = e.gfx(Gp("quad", "tex"), rs.Get()); auto s = e.set({.srv = {t}});
    e.frame = [=, &e](Cmd& c, float) { c.to(t, kSrvState); e.begin(c, i); e.bind(c, ps); c->SetGraphicsRootSignature(rs.Get()); c->SetGraphicsRootDescriptorTable(1, s.v); quad(e, c, rect(0, 0, 64, 64, {4, 1, 0, 0})); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 15) < 8 ? uRED : uGREEN; }, "texture repeated four times"); };
}});
}
}
