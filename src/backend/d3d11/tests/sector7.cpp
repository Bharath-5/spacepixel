// Event Horizon: tests within the limits of feature level 9: vertex buffers, simple shaders, no integers. They run on every level.
#include "common.h"
#include "backend/d3d11/old_renderer.h"
#include "backend/raycast.h"
namespace dx {
namespace {
using Verts = std::vector<OldVertex>;
struct Uv { float x0 = 0, y0 = 0, x1 = 1, y1 = 1; };
// A rectangle in pixels of a 64x64 picture.
void add(Verts& v, float x0, float y0, float x1, float y1, vec4 c, float z = 0, Uv u = {}) { for (auto k : {glm::vec2(0, 0), {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}) v.push_back({{(x0 + (x1 - x0) * k.x) / 32 - 1, 1 - (y0 + (y1 - y0) * k.y) / 32, z, 1}, {u.x0 + (u.x1 - u.x0) * k.x, u.y0 + (u.y1 - u.y0) * k.y, 0, 0}, c}); }
const vec4 R(1, 0, 0, 1), G(0, 1, 0, 1), B(0, 0, 1, 1), W(1);
Pipe pipe(Env& e, const char* ps) { auto p = e.pipe("old_vertex", ps); OldRenderer::layout(e, p); e.depthState(p, [](auto& d) { d.DepthEnable = FALSE; }); return p; }
ComPtr<ID3D11Buffer> verts(Env& e, const Verts& v) { return e.plain(v, D3D11_BIND_VERTEX_BUFFER); }
void use(Ctx c, const ComPtr<ID3D11Buffer>& b) { UINT s = sizeof(OldVertex), z = 0; c->IASetVertexBuffers(0, 1, b.GetAddressOf(), &s, &z); }
bool in(uint32_t i, int x0, int y0, int x1, int y1) { int x = i & 63, y = (int)(i >> 6); return x >= x0 && x < x1 && y >= y0 && y < y1; }
// Draws all of v with one texture.
void textured(Env& e, const Tex& i, const char* ps, ComPtr<ID3D11ShaderResourceView> t, ComPtr<ID3D11SamplerState> s, const Verts& v) { auto p = pipe(e, ps); auto b = verts(e, v); auto n = (UINT)v.size(); e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); use(c, b); sample(c, t.Get(), s); c->Draw(n, 0); }; }
}
DX_SUITE(7) {
T.push_back({7, "fl9_rectangles", "FL9 VERTEX COLOURS", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = pipe(e, "old_color"); Verts v; add(v, 0, 0, 32, 32, R); add(v, 32, 0, 64, 32, G); add(v, 0, 32, 32, 64, B); add(v, 32, 32, 64, 64, W); auto b = verts(e, v);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); use(c, b); c->Draw(24, 0); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 0, 0, 32, 32) ? uRED : in(k, 32, 0, 64, 32) ? uGREEN : in(k, 0, 32, 32, 64) ? uBLUE : uWHITE; }, "quadrants"); };
}, L9_1});
T.push_back({7, "fl9_interpolation", "FL9 INTERPOLATION", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = pipe(e, "old_color"); auto b = verts(e, {{{-1, 1, 0, 1}, vec4(0), R}, {{1, 1, 0, 1}, vec4(0), G}, {{-1, -1, 0, 1}, vec4(0), B}}); e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); use(c, b); c->Draw(3, 0); };
    e.check = [=, &e] { auto q = e.px(i); for (int y = 0; y < 62; y++) for (int x = 0; x < 62 - y; x++) { double g = (x + .5) / 64, l = (y + .5) / 64; e.close(q[at(x, y)], {(int)std::lround((1 - g - l) * 255), (int)std::lround(g * 255), (int)std::lround(l * 255), 255}, strf("colour at (%d,%d)", x, y).c_str(), 3); } e.close(q[at(60, 60)], {0, 0, 0, 255}, "outside"); };
}, L9_1});
T.push_back({7, "fl9_indexed", "FL9 INDEX BUFFER", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = pipe(e, "old_color"); Verts v; add(v, 0, 0, 64, 64, R); add(v, 8, 8, 40, 48, G); auto b = verts(e, v); auto x = e.plain(std::vector<uint16_t>{6, 7, 8, 9, 10, 11}, D3D11_BIND_INDEX_BUFFER);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); use(c, b); c->IASetIndexBuffer(x.Get(), DXGI_FORMAT_R16_UINT, 0); c->DrawIndexed(6, 0, 0); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 8, 8, 40, 48) ? uGREEN : uBLACK; }, "indexed rectangle"); };
}, L9_1});
T.push_back({7, "fl9_constants", "FL9 CONSTANT BUFFERS", {}, {}, [](Env& e) {   // the buffer changes between draws, and each draw must see its own value
    auto i = e.target(); auto p = pipe(e, "old_const"); Verts v; for (int k = 0; k < 16; k++) add(v, k * 4.f, 0, k * 4.f + 4, 64, W); auto b = verts(e, v);
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i); e.bind(c, p); use(c, b); for (UINT k = 0; k < 16; k++) { PC q; q.v[0] = (float)k * 17 / 255; q.v[1] = std::abs(sway(t, 1)); q.v[2] = 1; e.pc(c, q); c->Draw(6, k * 6); } }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return rgba((int)(k & 63) / 4 * 17, 0, 255); }, "one value per draw"); };
}, L9_1});
T.push_back({7, "fl9_point_sampling", "FL9 NEAREST SAMPLING", {}, {}, [](Env& e) {
    std::vector<uint32_t> px(16); for (uint32_t k = 0; k < 16; k++) px[k] = pat(k * 263 % 4096); auto t = picture(e, 4, 4, px); auto i = e.target(); Verts v; add(v, 0, 0, 64, 64, W); textured(e, i, "old_tex", t.s, e.sampler(), v); e.check = [=, &e] { e.grid(i, [=](uint32_t k) { return px[(k >> 6) / 16 * 4 + (k & 63) / 16]; }, "magnified texels"); };
}, L9_1});
T.push_back({7, "fl9_bilinear", "FL9 BILINEAR FILTERING", {}, {}, [](Env& e) {
    auto t = picture(e, 2, 2, {uBLACK, uRED, uGREEN, rgba(255, 255, 0)}); auto i = e.target(); Verts v; add(v, 0, 0, 64, 64, W); textured(e, i, "old_tex", t.s, e.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR), v);
    e.check = [=, &e] { auto q = e.px(i); auto w = [](int x) { return (int)std::lround(255 * std::clamp((x + .5) / 32 - .5, 0., 1.)); }; for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) e.close(q[at(x, y)], {w(x), w(y), 0, 255}, strf("blend at (%d,%d)", x, y).c_str(), 3); };
}, L9_1});
T.push_back({7, "fl9_address_modes", "FL9 ADDRESS MODES", {}, {}, [](Env& e) {
    const std::vector<uint32_t> px{uRED, uGREEN, uBLUE, uWHITE}; auto t = picture(e, 4, 1, px); auto i = e.target(); auto p = pipe(e, "old_tex"); std::vector<ComPtr<ID3D11SamplerState>> s; for (auto m : {D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_MIRROR, D3D11_TEXTURE_ADDRESS_CLAMP}) s.push_back(e.sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, m)); Verts v; for (int k = 0; k < 3; k++) add(v, 0, k * 16.f, 64, k * 16.f + 16, W, 0, {-1, .5f, 2, .5f}); auto b = verts(e, v);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); use(c, b); for (UINT k = 0; k < 3; k++) { sample(c, t.s.Get(), s[k]); c->Draw(6, k * 6); } };
    e.check = [=, &e] { e.grid(i, [=](uint32_t k) { int x = (int)std::floor(((k & 63) + .5) / 64 * 12) - 4, m = (x + 8) % 8; switch (k >> 10) { case 0: return px[(size_t)(x + 4) % 4]; case 1: return px[(size_t)(m < 4 ? m : 7 - m)]; case 2: return px[(size_t)std::clamp(x, 0, 3)]; default: return uBLACK; } }, "wrap, mirror, clamp"); };
}, L9_1});
T.push_back({7, "fl9_mip_levels", "FL9 MIP LEVELS", {}, {}, [](Env& e) {
    std::vector<std::vector<uint32_t>> d; std::vector<D3D11_SUBRESOURCE_DATA> in; const uint32_t c4[4] = {uRED, uGREEN, uBLUE, uWHITE}; for (int k = 0; k < 4; k++) d.emplace_back((size_t)(256 >> 2 * k), c4[k]); for (int k = 0; k < 4; k++) in.push_back({d[(size_t)k].data(), 64u >> k, 0}); auto t = e.tex({.w = 16, .h = 16, .mips = 4, .bind = kSrv, .init = in.data()});
    auto i = e.target(); Verts v; for (int k = 0; k < 4; k++) add(v, k * 16.f, 0, k * 16.f + 16, 64, W, 0, {0, 0, (float)(1 << k), (float)(4 << k)}); textured(e, i, "old_tex", t.s, e.sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_WRAP), v); e.check = [=, &e] { e.grid(i, [=](uint32_t k) { return c4[(k & 63) / 16]; }, "level chosen by size"); };
}, L9_1});
T.push_back({7, "fl9_compression", "FL9 COMPRESSED TEXTURES", {}, {}, [](Env& e) {
    struct K { DXGI_FORMAT f; std::vector<uint8_t> b; std::array<int, 4> want; const char* name; }; const std::vector<K> ks{{DXGI_FORMAT_BC1_UNORM, {0x00, 0xf8, 0x00, 0xf8, 0, 0, 0, 0}, {255, 0, 0, 255}, "BC1"}, {DXGI_FORMAT_BC2_UNORM, {0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x88, 0x1f, 0, 0x1f, 0, 0, 0, 0, 0}, {0, 0, 255, 136}, "BC2"}, {DXGI_FORMAT_BC3_UNORM, {0x80, 0x80, 0, 0, 0, 0, 0, 0, 0xe0, 0x07, 0xe0, 0x07, 0, 0, 0, 0}, {0, 255, 0, 128}, "BC3"}};
    std::vector<Tex> t; Verts v; for (auto& k : ks) { std::vector<uint8_t> d; for (int n = 0; n < 16; n++) d.insert(d.end(), k.b.begin(), k.b.end()); D3D11_SUBRESOURCE_DATA in{d.data(), (UINT)k.b.size() * 4, 0}; add(v, (float)t.size() * 20, 0, (float)t.size() * 20 + 20, 64, W); t.push_back(e.tex({.f = k.f, .w = 16, .h = 16, .bind = kSrv, .init = &in})); }
    auto i = e.target(); auto p = pipe(e, "old_tex"); auto s = e.sampler(); auto b = verts(e, v); e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); use(c, b); for (UINT k = 0; k < 3; k++) { sample(c, t[k].s.Get(), s); c->Draw(6, k * 6); } }; e.check = [=, &e] { auto q = e.px(i); for (size_t k = 0; k < 3; k++) e.close(q[at((int)k * 20 + 10, 30)], ks[k].want, ks[k].name, 1); };
}, L9_1});
T.push_back({7, "fl9_cube_map", "FL9 CUBE MAP", {}, {}, [](Env& e) {
    auto f = [](uint32_t k) { return rgba((int)k * 40, 255 - (int)k * 40, k & 1 ? 255 : 0); }; std::vector<std::vector<uint32_t>> d; std::vector<D3D11_SUBRESOURCE_DATA> in; for (uint32_t k = 0; k < 6; k++) d.emplace_back(16, f(k)); for (auto& x : d) in.push_back({x.data(), 16, 0}); auto t = e.tex({.w = 4, .h = 4, .layers = 6, .bind = kSrv, .misc = D3D11_RESOURCE_MISC_TEXTURECUBE, .init = in.data()});
    Verts v; for (int k = 0; k < 6; k++) { add(v, k * 10.f, 0, k * 10.f + 10, 64, W); vec4 dir(.2f, .3f, .1f, 0); dir[k / 2] = k & 1 ? -1.f : 1.f; for (size_t n = v.size() - 6; n < v.size(); n++) v[n].uv = dir; } auto i = e.target(); textured(e, i, "old_cube", t.s, e.sampler(), v); e.check = [=, &e] { e.grid(i, [=](uint32_t k) { return (k & 63) < 60 ? f((k & 63) / 10) : uBLACK; }, "face chosen by direction"); };
}, L9_1});
T.push_back({7, "fl9_volume", "FL9 3D TEXTURE", {}, {}, [](Env& e) {
    std::vector<uint32_t> px(64); for (int k = 0; k < 64; k++) px[(size_t)k] = rgba((k & 3) * 80, (k >> 2 & 3) * 80, (k >> 4) * 80); D3D11_TEXTURE3D_DESC d{4, 4, 4, 1, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_USAGE_DEFAULT, kSrv, 0, 0}; D3D11_SUBRESOURCE_DATA in{px.data(), 16, 64}; ComPtr<ID3D11Texture3D> x; HR(e.dev->CreateTexture3D(&d, &in, &x)); ComPtr<ID3D11ShaderResourceView> sv; HR(e.dev->CreateShaderResourceView(x.Get(), nullptr, &sv));
    Verts v; for (int k = 0; k < 4; k++) { add(v, k * 16.f, 0, k * 16.f + 16, 64, W); for (size_t n = v.size() - 6; n < v.size(); n++) v[n].uv.z = ((float)k + .5f) / 4; } auto i = e.target(); textured(e, i, "old_volume", sv, e.sampler(), v); e.check = [=, &e] { e.grid(i, [=](uint32_t k) { uint32_t a = k & 63, y = k >> 6; return px[a / 16 * 16 + y / 16 * 4 + a % 16 / 4]; }, "four slices"); };
}, L9_1});
T.push_back({7, "fl9_blending", "FL9 ALPHA BLENDING", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = pipe(e, "old_color"); e.blend(p, [](auto& d) { auto& t = d.RenderTarget[0]; t.BlendEnable = TRUE; t.SrcBlend = t.SrcBlendAlpha = D3D11_BLEND_SRC_ALPHA; t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; }); Verts v; add(v, 8, 8, 40, 40, {1, 0, 0, .5f}); add(v, 24, 24, 56, 56, {0, 1, 0, .25f}); auto b = verts(e, v);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i, BLUE); e.bind(c, p); use(c, b); c->Draw(12, 0); }; e.check = [=, &e] { auto q = e.px(i); e.close(q[at(12, 12)], {128, 0, 128, 191}, "one layer", 2); e.close(q[at(30, 30)], {96, 64, 96, 159}, "two layers", 2); e.close(q[at(2, 2)], {0, 0, 255, 255}, "background"); };
}, L9_1});
T.push_back({7, "fl9_depth", "FL9 DEPTH TEST", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(DXGI_FORMAT_D24_UNORM_S8_UINT); auto p = pipe(e, "old_color"); e.depthState(p, [](auto&) {}); Verts v; add(v, 0, 0, 40, 40, R, .25f); add(v, 20, 20, 64, 64, G, .5f); auto b = verts(e, v); e.frame = [=, &e](Ctx c, float) { e.begin(c, i, BLACK, &z); e.bind(c, p); use(c, b); c->Draw(12, 0); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 0, 0, 40, 40) ? uRED : in(k, 20, 20, 64, 64) ? uGREEN : uBLACK; }, "visible surfaces"); };
}, L9_1});
T.push_back({7, "fl9_stencil", "FL9 STENCIL", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(DXGI_FORMAT_D24_UNORM_S8_UINT); auto w = pipe(e, "old_color"), r = w; e.depthState(w, [](auto& d) { d.DepthEnable = FALSE; d.StencilEnable = TRUE; d.FrontFace.StencilPassOp = d.BackFace.StencilPassOp = D3D11_STENCIL_OP_INCR_SAT; }); e.depthState(r, [](auto& d) { d.DepthEnable = FALSE; d.StencilEnable = TRUE; d.FrontFace.StencilFunc = d.BackFace.StencilFunc = D3D11_COMPARISON_EQUAL; }); r.ref = 2; Verts v; add(v, 0, 0, 40, 40, R); add(v, 20, 20, 64, 64, R); add(v, 0, 0, 64, 64, G); auto b = verts(e, v);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i, BLACK, &z); use(c, b); e.bind(c, w); c->Draw(12, 0); e.bind(c, r); c->Draw(6, 12); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 20, 20, 40, 40) ? uGREEN : in(k, 0, 0, 40, 40) || in(k, 20, 20, 64, 64) ? uRED : uBLACK; }, "area where the stencil is 2"); };
}, L9_1});
T.push_back({7, "fl9_scissor_culling", "FL9 SCISSOR AND CULLING", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = pipe(e, "old_color"), q = p; e.raster(p, [](auto& d) { d.CullMode = D3D11_CULL_BACK; d.ScissorEnable = TRUE; }); e.raster(q, [](auto& d) { d.CullMode = D3D11_CULL_FRONT; d.ScissorEnable = TRUE; }); Verts v; add(v, 0, 0, 64, 32, G); add(v, 0, 32, 64, 64, R); auto b = verts(e, v);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); D3D11_RECT r{10, 6, 50, 60}; c->RSSetScissorRects(1, &r); use(c, b); e.bind(c, p); c->Draw(6, 0); e.bind(c, q); c->Draw(6, 6); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 10, 6, 50, 32) ? uGREEN : uBLACK; }, "front face inside the scissor"); };
}, L9_1});
T.push_back({7, "fl9_mesh_3d", "FL9 3D SCENE", {}, {}, [](Env& e) {
    vec3 eye(2.6f, 2.2f, 4.2f); auto vp = camera(eye, vec3(0)); const std::vector<Box> bs = {{{0, 0, 0}, 1}, {{.9f, .5f, .9f}, .6f}, {{-1.2f, -.3f, -1.4f}, .8f}}; Verts v;
    for (auto& b : bs) for (int f = 0; f < 6; f++) { int ax = f / 2; vec3 n(0); n[ax] = f & 1 ? -1.f : 1.f; for (auto k : {glm::vec2(-1, -1), {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}}) { vec3 p = n; p[(ax + 1) % 3] = k.x; p[(ax + 2) % 3] = k.y; vec4 q = vp * vec4(p * b.s + b.c, 1); q.y = -q.y; v.push_back({q, vec4(0), vec4(n * .5f + .5f, 1)}); } }
    auto i = e.target(), z = e.depth(DXGI_FORMAT_D24_UNORM_S8_UINT); auto p = pipe(e, "old_color"); e.depthState(p, [](auto&) {}); auto b = verts(e, v); auto n = (UINT)v.size(); e.frame = [=, &e](Ctx c, float) { e.begin(c, i, BLACK, &z); e.bind(c, p); use(c, b); c->Draw(n, 0); };
    e.check = [=, &e] { auto inv = glm::inverse(vp); std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); float best = 1e9f; vec3 c(0), m; for (auto& x : bs) { float t = hit(eye, dir, x, m); if (t > 0 && t < best) { best = t; c = m * .5f + .5f; } } w[(size_t)k] = col(c); } auto got = e.px(i); eachInnerPixel(w, 1, [&](int x, int y, uint32_t q) { e.close(got[(size_t)at(x, y)], {(int)(q & 255), (int)(q >> 8 & 255), (int)(q >> 16 & 255), 255}, strf("nearest face at (%d,%d)", x, y).c_str(), 2); }); };
}, L9_1});
T.push_back({7, "fl9_occlusion", "FL9 OCCLUSION QUERY", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = pipe(e, "old_color"); Verts v; add(v, 10, 0, 40, 32, G); auto b = verts(e, v); auto q = e.query(D3D11_QUERY_OCCLUSION); e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); use(c, b); c->Begin(q.Get()); c->Draw(6, 0); c->End(q.Get()); }; e.check = [=, &e] { e.eq(e.result<UINT64>(q.Get()), 30ull * 32, "visible pixels"); };
}, L9_2});
T.push_back({7, "fl9_instancing", "FL9 INSTANCING", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("old_instance", "old_color"); e.depthState(p, [](auto& d) { d.DepthEnable = FALSE; }); e.input(p, "old_instance", {{"POS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"UV", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 1}});
    Verts v; add(v, 0, 0, 6, 6, G); auto b = verts(e, v); std::vector<float> o; for (int k = 0; k < 64; k++) { o.push_back((k & 7) * .25f); o.push_back((k >> 3) * -.25f); } auto of = e.plain(o, D3D11_BIND_VERTEX_BUFFER);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); ID3D11Buffer* bs[2] = {b.Get(), of.Get()}; UINT s[2] = {sizeof(OldVertex), 8}, z[2] = {}; c->IASetVertexBuffers(0, 2, bs, s, z); c->DrawInstanced(6, 60, 0, 0); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6; return x % 8 < 6 && y % 8 < 6 && y / 8 * 8 + x / 8 < 60 ? uGREEN : uBLACK; }, "60 instances"); };
}, L9_3});
T.push_back({7, "fl9_render_targets", "FL9 FOUR RENDER TARGETS", {}, {}, [](Env& e) {
    std::vector<Tex> i{e.target(), e.tex(), e.tex(), e.tex()}; auto p = pipe(e, "old_targets"); Verts v; add(v, 0, 0, 32, 64, W); auto b = verts(e, v); e.frame = [=, &e](Ctx c, float) { ID3D11RenderTargetView* r[4]; for (size_t k = 0; k < 4; k++) { r[k] = i[k].t.Get(); c->ClearRenderTargetView(r[k], BLACK.data()); } c->OMSetRenderTargets(4, r, nullptr); e.viewport(c, 64, 64); e.bind(c, p); use(c, b); c->Draw(6, 0); };
    e.check = [=, &e] { const uint32_t w[4] = {uRED, uGREEN, uBLUE, uWHITE}; for (size_t k = 0; k < 4; k++) e.grid(i[k], [&](uint32_t n) { return in(n, 0, 0, 32, 64) ? w[k] : uBLACK; }, "target"); };
}, L9_3});
}
}
