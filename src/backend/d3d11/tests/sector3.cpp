// Nebula: textures, samplers and formats.
#include "common.h"
namespace dx {
namespace {
// Draws the whole picture with one texture.
void textured(Env& e, const Tex& i, const Pipe& p, ID3D11ShaderResourceView* v, const ComPtr<ID3D11SamplerState>& s, Ctx c, const PC& k) { e.begin(c, i); e.bind(c, p); sample(c, v, s); quad(e, c, k); }
struct Bits { std::array<uint8_t, 16> b{}; int n = 0; Bits& put(uint32_t v, int w) { for (int k = 0; k < w; k++, n++) b[(size_t)n / 8] |= (uint8_t)((v >> k & 1) << (n % 8)); return *this; } std::vector<uint8_t> bytes() const { return {b.begin(), b.end()}; } };
Tex cube(Env& e, UINT n, const std::function<uint32_t(uint32_t)>& face, ComPtr<ID3D11ShaderResourceView>& v) {
    std::vector<std::vector<uint32_t>> d(n * 6); std::vector<D3D11_SUBRESOURCE_DATA> in; for (uint32_t k = 0; k < n * 6; k++) { d[k].assign(16, face(k)); in.push_back({d[k].data(), 16, 0}); }
    auto t = e.tex({.w = 4, .h = 4, .layers = n * 6, .bind = kSrv, .misc = D3D11_RESOURCE_MISC_TEXTURECUBE, .init = in.data()}); D3D11_SHADER_RESOURCE_VIEW_DESC s{}; s.Format = t.f; if (n > 1) { s.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY; s.TextureCubeArray = {0, 1, 0, n}; } else { s.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE; s.TextureCube = {0, 1}; }
    HR(e.dev->CreateShaderResourceView(t.r.Get(), &s, &v)); return t;
}
}
DX_SUITE(3) {
T.push_back({3, "point_sampling", "NEAREST SAMPLING", {}, {}, [](Env& e) {
    std::vector<uint32_t> v(16); for (uint32_t k = 0; k < 16; k++) v[k] = pat(k * 263 % 4096); auto t = picture(e, 4, 4, v); auto i = e.target(); auto p = e.pipe("quad", "tex"); auto s = e.sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_WRAP);
    e.frame = [=, &e](Ctx c, float tm) { textured(e, i, p, t.s.Get(), s, c, rect(0, 0, 64, 64, {1, 1, sway(tm, .25f), 0})); }; e.check = [=, &e] { e.grid(i, [=](uint32_t k) { return v[(k >> 6) / 16 * 4 + (k & 63) / 16]; }, "magnified texels"); };
}, L10_0});
T.push_back({3, "bilinear", "BILINEAR FILTERING", {}, {}, [](Env& e) {
    auto t = picture(e, 2, 2, {uBLACK, uRED, uGREEN, rgba(255, 255, 0)}); auto i = e.target(); auto p = e.pipe("quad", "tex"); auto s = e.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR);
    e.frame = [=, &e](Ctx c, float tm) { textured(e, i, p, t.s.Get(), s, c, rect(0, 0, 64, 64, {1, 1, sway(tm, .3f), 0})); };
    e.check = [=, &e] { auto q = e.px(i); auto w = [](int x) { return (int)std::lround(255 * std::clamp((x + .5) / 32 - .5, 0., 1.)); }; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) e.close(q[at(x, y)], {w(x), w(y), 0, 255}, strf("blend at (%d,%d)", x, y).c_str(), 3); };
}, L10_0});
T.push_back({3, "address_modes", "TEXTURE ADDRESS MODES", {}, {}, [](Env& e) {
    const std::vector<uint32_t> v{uRED, uGREEN, uBLUE, uWHITE}; auto t = picture(e, 4, 1, v); auto i = e.target(); auto p = e.pipe("quad", "tex"); std::vector<ComPtr<ID3D11SamplerState>> s;
    for (auto m : {D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_MIRROR, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_BORDER}) s.push_back(e.sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, m, [](auto& d) { float b[4] = {1, 1, 0, 1}; std::memcpy(d.BorderColor, b, 16); }));
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); for (size_t k = 0; k < 4; k++) { sample(c, t.s.Get(), s[k]); quad(e, c, rect(0, k * 16.f, 64, k * 16.f + 16, {3, 0, -1, .5f})); } };   // u runs from -1 to 2
    e.check = [=, &e] { e.grid(i, [=](uint32_t k) { int x = (int)std::floor(((k & 63) + .5) / 64 * 12) - 4; switch (k >> 10) { case 0: return v[(size_t)(x + 4) % 4]; case 1: { int m = (x + 8) % 8; return v[(size_t)(m < 4 ? m : 7 - m)]; } case 2: return v[(size_t)std::clamp(x, 0, 3)]; default: return x < 0 || x > 3 ? rgba(255, 255, 0) : v[(size_t)x]; } }, "wrap, mirror, clamp, border"); };
}, L10_0});
T.push_back({3, "mip_levels", "MIP LEVELS AND TRILINEAR", {}, {}, [](Env& e) {
    std::vector<std::vector<uint32_t>> d; std::vector<D3D11_SUBRESOURCE_DATA> in; const uint32_t c4[4] = {uRED, uGREEN, uBLUE, uBLACK}; for (int k = 0; k < 4; k++) d.emplace_back((size_t)(64 >> 2 * k), c4[k]); for (int k = 0; k < 4; k++) in.push_back({d[(size_t)k].data(), 32u >> k, 0});
    auto t = e.tex({.w = 8, .h = 8, .mips = 4, .bind = kSrv, .init = in.data()}); auto i = e.target(); auto p = e.pipe("quad", "texlod"); auto s = e.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR), clamp = e.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_CLAMP, [](auto& x) { x.MinLOD = 2; });
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); sample(c, t.s.Get(), s); const float l[4] = {0, 1, .5f, 1.5f}; for (int k = 0; k < 4; k++) quad(e, c, rect(k * 12.f, 0, k * 12.f + 12, 64, {l[k], 0, 0, 0})); sample(c, t.s.Get(), clamp); quad(e, c, rect(48, 0, 64, 64, {0, 0, 0, 0})); };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(6, 30)], {255, 0, 0, 255}, "level 0"); e.close(q[at(18, 30)], {0, 255, 0, 255}, "level 1"); e.close(q[at(30, 30)], {128, 128, 0, 255}, "between 0 and 1"); e.close(q[at(42, 30)], {0, 128, 128, 255}, "between 1 and 2"); e.close(q[at(56, 30)], {0, 0, 255, 255}, "MinLOD"); };
}, L10_0});
T.push_back({3, "generate_mips", "MIP GENERATION", {}, {}, [](Env& e) {
    auto t = e.tex({.mips = 7, .misc = D3D11_RESOURCE_MISC_GENERATE_MIPS}); auto a = e.target(); auto p = e.pipe("quad", "color"); e.frame = [=, &e](Ctx c, float) { e.begin(c, a); e.bind(c, p); quad(e, c, rect(0, 0, 32, 64, WHITE)); copy(c, t.r.Get(), a.r.Get()); c->GenerateMips(t.s.Get()); };
    e.check = [=, &e] { for (UINT m = 1; m < 6; m++) { auto q = e.px(t, m); int n = 64 >> m; e.close(q[at(0, n / 2, n)], {255, 255, 255, 255}, strf("left half of level %u", m).c_str(), 2); e.close(q[at(n - 1, n / 2, n)], {0, 0, 0, 255}, strf("right half of level %u", m).c_str(), 2); } e.close(e.px(t, 6)[0], {128, 128, 128, 255}, "last level", 2); };
}, L10_0});
T.push_back({3, "texture_array", "TEXTURE ARRAYS", {}, {}, [](Env& e) {
    std::vector<std::vector<uint32_t>> d; std::vector<D3D11_SUBRESOURCE_DATA> in; for (int k = 0; k < 4; k++) d.emplace_back(16, rgba(k * 80, 255 - k * 60, 30)); for (auto& x : d) in.push_back({x.data(), 16, 0}); auto t = e.tex({.w = 4, .h = 4, .layers = 4, .bind = kSrv, .init = in.data()}); auto i = e.target(); auto p = e.pipe("quad", "texarr"); auto s = e.sampler();
    e.frame = [=, &e](Ctx c, float tm) { e.begin(c, i); e.bind(c, p); sample(c, t.s.Get(), s); for (uint32_t k = 0; k < 4; k++) { auto q = rect(k * 16.f, 0, k * 16.f + 16, 64); q.a = (k + shift(tm) / 15) % 4; quad(e, c, q); } }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { int l = (int)(k & 63) / 16; return rgba(l * 80, 255 - l * 60, 30); }, "layers"); };
}, L10_0});
T.push_back({3, "cube_map", "CUBE MAPS", {}, {}, [](Env& e) {
    auto f = [](uint32_t k) { return rgba((int)k * 40, 255 - (int)k * 40, k & 1 ? 255 : 0); }; ComPtr<ID3D11ShaderResourceView> v; auto t = cube(e, 1, f, v); auto o = e.out(); auto s = e.cs("cubemap"); auto smp = e.sampler();
    e.frame = [=, &e](Ctx c, float) { c->CSSetSamplers(0, 1, smp.GetAddressOf()); e.go(c, s, {o.u.Get()}, {v.Get()}); }; e.check = [=, &e] { e.grid(o, [=](uint32_t k) { return f((k >> 6) % 6); }, "face chosen by direction"); };
}});
T.push_back({3, "cube_array", "CUBE MAP ARRAYS", {}, {}, [](Env& e) {
    auto f = [](uint32_t k) { return rgba((int)k * 20, 255 - (int)k * 20, k & 1 ? 255 : 0); }; ComPtr<ID3D11ShaderResourceView> v; auto t = cube(e, 2, f, v); auto o = e.out(); auto s = e.cs("cubearr"); auto smp = e.sampler();
    e.frame = [=, &e](Ctx c, float) { c->CSSetSamplers(0, 1, smp.GetAddressOf()); e.go(c, s, {o.u.Get()}, {v.Get()}); }; e.check = [=, &e] { e.grid(o, [=](uint32_t k) { return f((k >> 6) % 12); }, "cube and face"); };
}});
T.push_back({3, "texture_3d", "3D TEXTURES", {}, {}, [](Env& e) {
    D3D11_TEXTURE3D_DESC d{16, 16, 16, 1, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_USAGE_DEFAULT, kSrv | kUav, 0, 0}; ComPtr<ID3D11Texture3D> x; HR(e.dev->CreateTexture3D(&d, nullptr, &x)); Tex t; t.r = x; t.w = t.h = t.d = 16; HR(e.dev->CreateShaderResourceView(x.Get(), nullptr, &t.s)); HR(e.dev->CreateUnorderedAccessView(x.Get(), nullptr, &t.u));
    auto o = e.out(); auto w = e.cs("write3d"), r = e.cs("read3d"); auto s = e.sampler(); e.frame = [=, &e](Ctx c, float) { e.go(c, w, {t.u.Get()}, {}, 4, 4, 4); c->CSSetSamplers(0, 1, s.GetAddressOf()); e.go(c, r, {o.u.Get()}, {t.s.Get()}); };
    e.check = [=, &e] { auto want = [](uint32_t i) { return rgba((int)(i & 15) * 17, (int)(i >> 4 & 15) * 17, (int)(i >> 8) * 17); }; e.grid(t, want, "written volume"); e.grid(o, want, "sampled volume"); };
}});
T.push_back({3, "texture_1d", "1D TEXTURES", {}, {}, [](Env& e) {
    std::vector<uint32_t> v(16); for (uint32_t k = 0; k < 16; k++) v[k] = rgba((int)k * 17, 100, 255 - (int)k * 17); D3D11_TEXTURE1D_DESC d{16, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_USAGE_DEFAULT, kSrv, 0, 0}; D3D11_SUBRESOURCE_DATA in{v.data(), 0, 0}; ComPtr<ID3D11Texture1D> x; HR(e.dev->CreateTexture1D(&d, &in, &x)); ComPtr<ID3D11ShaderResourceView> sv; HR(e.dev->CreateShaderResourceView(x.Get(), nullptr, &sv));
    auto i = e.target(); auto p = e.pipe("quad", "tex1d"); auto s = e.sampler(); e.frame = [=, &e](Ctx c, float) { textured(e, i, p, sv.Get(), s, c, rect(0, 0, 64, 64)); }; e.check = [=, &e] { e.grid(i, [=](uint32_t k) { return v[(k & 63) / 4]; }, "texel columns"); };
}, L10_0});
T.push_back({3, "block_compression", "COMPRESSED TEXTURES BC1 TO BC7", {}, {}, [](Env& e) {
    struct K { DXGI_FORMAT f; std::vector<uint8_t> b; std::array<int, 4> want; const char* name; };
    const std::vector<K> ks{
        {DXGI_FORMAT_BC1_UNORM, {0x00, 0xf8, 0x00, 0xf8, 0, 0, 0, 0}, {255, 0, 0, 255}, "BC1"},
        {DXGI_FORMAT_BC3_UNORM, {0x80, 0x80, 0, 0, 0, 0, 0, 0, 0xe0, 0x07, 0xe0, 0x07, 0, 0, 0, 0}, {0, 255, 0, 128}, "BC3"},
        {DXGI_FORMAT_BC4_UNORM, {0xc0, 0xc0, 0, 0, 0, 0, 0, 0}, {192, 0, 0, 255}, "BC4"},
        {DXGI_FORMAT_BC5_UNORM, {0x40, 0x40, 0, 0, 0, 0, 0, 0, 0xc0, 0xc0, 0, 0, 0, 0, 0, 0}, {64, 192, 0, 255}, "BC5"},
        {DXGI_FORMAT_BC6H_UF16, Bits().put(3, 5).put(495, 10).put(0, 10).put(495, 10).put(495, 10).put(0, 10).put(495, 10).bytes(), {255, 0, 255, 255}, "BC6H"},   // mode 11, both ends 1.0
        {DXGI_FORMAT_BC7_UNORM, Bits().put(32, 6).put(0, 2).put(127, 7).put(127, 7).put(64, 7).put(64, 7).put(0, 7).put(0, 7).put(255, 8).put(255, 8).bytes(), {255, 129, 0, 255}, "BC7"}};   // mode 5
    auto i = e.target(); auto p = e.pipe("quad", "tex"); auto s = e.sampler(); std::vector<Tex> t; for (auto& k : ks) { std::vector<uint8_t> d; for (int n = 0; n < 16; n++) d.insert(d.end(), k.b.begin(), k.b.end()); D3D11_SUBRESOURCE_DATA in{d.data(), (UINT)k.b.size() * 4, 0}; t.push_back(e.tex({.f = k.f, .w = 16, .h = 16, .bind = kSrv, .init = &in})); }
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); for (size_t k = 0; k < 6; k++) { sample(c, t[k].s.Get(), s); quad(e, c, rect(k * 10.f, 0, k * 10.f + 10, 64)); } }; e.check = [=, &e] { auto q = e.px(i); for (size_t k = 0; k < 6; k++) e.close(q[at((int)k * 10 + 5, 30)], ks[k].want, ks[k].name, 1); };
}});
T.push_back({3, "srgb", "SRGB CONVERSION", {}, {}, [](Env& e) {
    auto t = picture(e, 1, 1, {rgba(128, 64, 255)}, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB); auto lin = e.target(), enc = e.tex({.f = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB}); auto p = e.pipe("quad", "tex"); auto s = e.sampler();
    e.frame = [=, &e](Ctx c, float) { textured(e, lin, p, t.s.Get(), s, c, rect(0, 0, 64, 64)); textured(e, enc, p, t.s.Get(), s, c, rect(0, 0, 64, 64)); }; e.check = [=, &e] { e.close(e.px(lin)[at(9, 9)], {55, 13, 255, 255}, "decoded", 1); e.close(e.px(enc)[at(9, 9)], {128, 64, 255, 255}, "decoded and encoded again", 1); };
}, L10_0});
T.push_back({3, "render_formats", "RENDER TARGET FORMATS", {}, {}, [](Env& e) {
    std::vector<Tex> i; for (auto f : {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R11G11B10_FLOAT, DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R16G16_UNORM}) i.push_back(e.tex({.f = f})); e.show(i[0].s.Get()); auto p = e.pipe("quad", "color");
    e.frame = [=, &e](Ctx c, float) { for (auto& t : i) { e.begin(c, t); e.bind(c, p); quad(e, c, rect(0, 0, 64, 64, {0, .25f, 1, 1})); } };
    e.check = [=, &e] {   // the exact bits of (0, 0.25, 1, 1) in each format
        e.eq(e.px<uint64_t>(i[0])[99], 0x3c003c0034000000ull, "RGBA16F"); e.eq(e.px(i[1])[99], 0x340u << 11 | 0x1e0u << 22, "R11G11B10F"); e.eq(e.px(i[2])[99], 256u << 10 | 1023u << 20 | 3u << 30, "RGB10A2"); auto f = e.px<std::array<float, 4>>(i[3])[99]; e.expect(f[0] == 0 && f[1] == .25f && f[2] == 1 && f[3] == 1, "RGBA32F is not exact"); e.eq(e.px(i[4])[99] >> 16, 16384u, "RG16");
    };
}, L10_0});
T.push_back({3, "gather", "TEXTURE GATHER", {}, {}, [](Env& e) {
    auto t = picture(e, 2, 2, {rgba(10, 0, 0), rgba(20, 0, 0), rgba(30, 0, 0), rgba(40, 0, 0)}); auto o = e.out(); auto s = e.cs("gather"); auto smp = e.sampler(); e.frame = [=, &e](Ctx c, float) { c->CSSetSamplers(0, 1, smp.GetAddressOf()); e.go(c, s, {o.u.Get()}, {t.s.Get()}); }; e.check = [=, &e] { e.grid(o, [](uint32_t) { return rgba(30, 40, 20, 10); }, "four texels, counter-clockwise from the lower left"); };
}});
T.push_back({3, "comparison_sampler", "COMPARISON SAMPLERS", {}, {}, [](Env& e) {
    auto z = e.tex({.f = DXGI_FORMAT_R32_TYPELESS, .bind = kSrv | kDsv}); auto i = e.target(); auto w = e.pipe("quad", ""), p = e.pipe("quad", "compare"); e.depthState(w, [](auto&) {}); auto s = e.sampler(D3D11_FILTER_COMPARISON_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_CLAMP, [](auto& d) { d.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL; });
    e.frame = [=, &e](Ctx c, float) { c->ClearDepthStencilView(z.z.Get(), D3D11_CLEAR_DEPTH, 1, 0); c->OMSetRenderTargets(0, nullptr, z.z.Get()); e.viewport(c, 64, 64); e.bind(c, w); quad(e, c, rect(0, 0, 24, 64, WHITE, .25f)); quad(e, c, rect(24, 0, 64, 64, WHITE, .75f)); textured(e, i, p, z.s.Get(), s, c, rect(0, 0, 64, 64)); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 63) < 24 ? uGREEN : uRED; }, "0.5 compared with the stored depth"); };
}, L10_0});
T.push_back({3, "rw_texture", "WRITABLE TEXTURES", {}, {}, [](Env& e) {
    auto t = e.tex({.f = DXGI_FORMAT_R32_UINT, .bind = kUav}); auto s = e.cs("rwtex"); auto o = e.target(); e.frame = [=, &e](Ctx c, float) { UINT z[4] = {5, 5, 5, 5}; c->ClearUnorderedAccessViewUint(t.u.Get(), z); e.go(c, s, {t.u.Get()}, {}, 8, 8); e.begin(c, o, {.1f, .5f, .5f, 1}); }; e.check = [=, &e] { e.grid(t, [](uint32_t i) { return pat(i) + 5; }, "read, changed and written"); };
}});
T.push_back({3, "msaa_load", "READING SINGLE SAMPLES", {}, {}, [](Env& e) {
    auto m = e.tex({.samples = 4}); auto i = e.target(); auto p = e.pipe("quad", "color"), r = e.pipe("quad", "ms"); p.mask = 5; auto s = e.sampler(); e.frame = [=, &e](Ctx c, float) { e.begin(c, m); e.bind(c, p); quad(e, c, rect(0, 0, 32, 64, WHITE)); textured(e, i, r, m.s.Get(), s, c, rect(0, 0, 64, 64)); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 63) < 32 ? rgba(255, 0, 255) : uBLACK; }, "samples 0 and 2 of 0, 1, 2"); };
}, L10_1});
T.push_back({3, "vertex_texture", "TEXTURES IN VERTEX SHADERS", {}, {}, [](Env& e) {
    std::vector<uint32_t> v(16); for (int k = 0; k < 8; k++) { int h = 8 + k * 6; v[(size_t)k] = rgba(h - 4, 0, 0); v[(size_t)k + 8] = rgba(h + 4, 0, 0); } auto t = picture(e, 8, 2, v);   // the height is the average of two rows, so filtering is needed
    auto i = e.target(); auto p = e.pipe("bars", "vcol"); auto s = e.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR, D3D11_TEXTURE_ADDRESS_WRAP);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); e.pc(c, {}); c->VSSetShaderResources(0, 1, t.s.GetAddressOf()); c->VSSetSamplers(0, 1, s.GetAddressOf()); c->DrawInstanced(6, 8, 0, 0); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return 64 - (k >> 6) <= 8 + (k & 63) / 8 * 6 ? uGREEN : uBLACK; }, "bars with heights from a texture"); };
}, L10_0});
T.push_back({3, "geometry_texture", "TEXTURES IN GEOMETRY SHADERS", {}, {}, [](Env& e) {
    std::vector<uint32_t> v(16); for (int k = 0; k < 16; k++) v[(size_t)k] = rgba(k * 16, 255 - k * 16, 80, k + 1); auto t = picture(e, 4, 4, v); auto i = e.target(); auto p = e.pipe("point", "vcol"); e.geometry(p, "gstex"); p.topo = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST; auto s = e.sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_WRAP);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); e.pc(c, {}); c->GSSetShaderResources(0, 1, t.s.GetAddressOf()); c->GSSetSamplers(0, 1, s.GetAddressOf()); c->Draw(16, 0); };
    e.check = [=, &e] { e.grid(i, [=](uint32_t k) { uint32_t x = k & 63, y = k >> 6, n = y / 16 * 4 + x / 16; return x % 16 <= n && y % 16 <= n ? v[n] | 0xff000000u : uBLACK; }, "squares with sizes and colours from a texture"); };
}, L10_0});
T.push_back({3, "tessellation_textures", "TEXTURES IN TESSELLATION", {}, {}, [](Env& e) {
    auto a = picture(e, 2, 1, {rgba(4, 0, 0), rgba(200, 100, 50)}), b = picture(e, 5, 1, {16, 24, 32, 24, 16}); auto i = e.target(); auto p = e.pipe("patch", "vcol"); e.tess(p, "tesstex", "tesstex"); p.topo = D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST; auto s = e.sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_WRAP); auto q = e.query(D3D11_QUERY_PIPELINE_STATISTICS);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); e.pc(c, {}); c->HSSetShaderResources(0, 1, a.s.GetAddressOf()); c->HSSetSamplers(0, 1, s.GetAddressOf()); c->DSSetShaderResources(0, 1, b.s.GetAddressOf()); c->DSSetSamplers(0, 1, s.GetAddressOf()); c->Begin(q.Get()); c->Draw(4, 0); c->End(q.Get()); };
    e.check = [=, &e] { auto v = e.px(i); for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { double h = 32 - std::abs(x + .5 - 32) / 2; bool in = 63.5 - y < h; e.close(v[at(x, y)], in ? std::array<int, 4>{200, 100, 50, 255} : std::array<int, 4>{0, 0, 0, 255}, strf("roof at (%d,%d)", x, y).c_str(), 1); } e.eq(e.result<D3D11_QUERY_DATA_PIPELINE_STATISTICS>(q.Get()).CInvocations, 32ull, "triangles, from a factor in a texture"); };
}});
T.push_back({3, "resource_min_lod", "LIMITING THE MIP LEVEL", {}, {}, [](Env& e) {
    const std::array<uint32_t, 4> col{uRED, uGREEN, uBLUE, uWHITE}; std::vector<std::vector<uint32_t>> d; std::vector<D3D11_SUBRESOURCE_DATA> in; for (UINT m = 0; m < 4; m++) d.emplace_back((size_t)(8 >> m) * (8 >> m), col[m]); for (UINT m = 0; m < 4; m++) in.push_back({d[m].data(), (8u >> m) * 4, 0});
    auto t = e.tex({.w = 8, .h = 8, .mips = 4, .misc = D3D11_RESOURCE_MISC_RESOURCE_CLAMP, .init = in.data()}); auto i = e.target(); auto p = e.pipe("quad", "texlod"); auto s = e.sampler(); const std::array<std::pair<float, float>, 4> k{{{0, 0}, {2, 0}, {1, 3}, {3, 0}}};   // limit, level asked for
    auto got = std::make_shared<float>(0.f);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); sample(c, t.s.Get(), s); for (size_t n = 0; n < 4; n++) { c->SetResourceMinLOD(t.r.Get(), k[n].first); quad(e, c, rect(n * 16.f, 0, n * 16.f + 16, 64, {k[n].second, 0, 0, 0})); } *got = c->GetResourceMinLOD(t.r.Get()); c->SetResourceMinLOD(t.r.Get(), 0); };
    e.check = [=, &e] { e.grid(i, [=](uint32_t x) { auto& n = k[(x & 63) / 16]; return col[(size_t)std::max(n.first, n.second)]; }, "mip levels 0, 2, 3, 3"); float g = e.obs(*got); e.expect(g == 3, strf("GetResourceMinLOD returned %g, expected 3", g)); };
}});
}
}
