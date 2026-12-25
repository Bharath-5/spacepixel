// Mothership: complete 3D scenes, compared pixel by pixel with a small CPU ray caster, and presentation.
#include "common.h"
#include "backend/raycast.h"
namespace dx {
namespace {
struct Vtx { vec3 p, n; };
struct Mesh { ComPtr<ID3D11Buffer> v, i; UINT count; };
Mesh cubeMesh(Env& e) {
    std::vector<Vtx> v; std::vector<uint16_t> ix;
    for (int ax = 0; ax < 3; ax++) for (float s : {1.f, -1.f}) {
        vec3 n(0), a(0), b(0); n[ax] = s; a[(ax + 1) % 3] = 1; b[(ax + 2) % 3] = s; auto o = (uint16_t)v.size();   // a x b = n: counter-clockwise from outside
        for (auto c : {-a - b, a - b, a + b, -a + b}) v.push_back({n + c, n});
        for (int k : {0, 1, 2, 0, 2, 3}) ix.push_back((uint16_t)(o + k));
    }
    return {e.plain(v, D3D11_BIND_VERTEX_BUFFER), e.plain(ix, D3D11_BIND_INDEX_BUFFER), (UINT)ix.size()};
}
Pipe meshPipe(Env& e, const char* vs, const char* ps, D3D11_CULL_MODE cull = D3D11_CULL_BACK) {
    auto p = e.pipe(vs, ps); e.input(p, vs, {{"POS", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}});
    e.raster(p, [=](auto& d) { d.CullMode = cull; d.FrontCounterClockwise = TRUE; }); e.depthState(p, [](auto&) {}); return p;
}
void scene(Ctx c, const Mesh& m, const ComPtr<ID3D11Buffer>& cam) { UINT s = sizeof(Vtx), z = 0; c->IASetVertexBuffers(0, 1, m.v.GetAddressOf(), &s, &z); c->IASetIndexBuffer(m.i.Get(), DXGI_FORMAT_R16_UINT, 0); c->VSSetConstantBuffers(1, 1, cam.GetAddressOf()); c->PSSetConstantBuffers(1, 1, cam.GetAddressOf()); }
void drawBox(Env& e, Ctx c, const Mesh& m, const Box& b, float t, uint32_t flag = 0) { PC p; p.t = b.floor ? 0 : t; p.x = b.sy; p.a = flag; p.v[0] = b.c.x; p.v[1] = b.c.y; p.v[2] = b.c.z; p.v[3] = b.s; e.pc(c, p); c->DrawIndexed(m.count, 0, 0); }
// Leaves out pixels within r of an edge, where rounding decides which side wins.
void compare(Env& e, const Tex& i, const std::vector<uint32_t>& want, int r, int tol, const char* what) { auto got = e.px(i); eachInnerPixel(want, r, [&](int x, int y, uint32_t w) { e.close(got[(size_t)at(x, y)], {(int)(w & 255), (int)(w >> 8 & 255), (int)(w >> 16 & 255), 255}, strf("%s at (%d,%d)", what, x, y).c_str(), tol); }); }
struct Cam { mat4 vp, light{1}; };
template <class T> ComPtr<ID3D11Buffer> constants(Env& e, const T& v) { return e.raw({sizeof v, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}, &v); }
}
DX_SUITE(6) {
T.push_back({6, "mesh_3d", "3D MESHES, CAMERA AND DEPTH", {}, {}, [](Env& e) {
    vec3 eye(2.6f, 2.2f, 4.2f); Cam cam{camera(eye, vec3(0))}; auto u = constants(e, cam); auto m = cubeMesh(e); auto i = e.target(), d = e.depth(); auto p = meshPipe(e, "m3d", "m3dnormal"); std::vector<Box> b = {{{0, 0, 0}, 1}, {{.9f, .5f, .9f}, .6f}, {{-1.2f, -.3f, -1.4f}, .8f}};   // they overlap, and are not drawn back to front
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i, BLACK, &d); e.bind(c, p); scene(c, m, u); for (auto& x : b) drawBox(e, c, m, x, t); };
    e.check = [=, &e] { auto inv = glm::inverse(cam.vp); std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); float best = 1e9f; vec3 c(0), n; for (auto& x : b) { float t = hit(eye, dir, x, n); if (t > 0 && t < best) { best = t; c = n * .5f + .5f; } } w[(size_t)k] = col(c); } compare(e, i, w, 1, 2, "nearest face"); };
}, L10_0});
T.push_back({6, "perspective_correct", "PERSPECTIVE-CORRECT TEXTURING", {}, {}, [](Env& e) {
    vec3 eye(0, 1.2f, 5.5f); Cam cam{camera(eye, vec3(0, 0, -1))}; auto u = constants(e, cam); auto m = cubeMesh(e); auto i = e.target(), d = e.depth(); auto p = meshPipe(e, "m3d", "m3duv"); Box f{{0, -.05f, 0}, 5, .05f}; e.frame = [=, &e](Ctx c, float t) { e.begin(c, i, BLUE, &d); e.bind(c, p); scene(c, m, u); drawBox(e, c, m, f, t); };
    e.check = [=, &e] { auto inv = glm::inverse(cam.vp); std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); vec3 n; float t = hit(eye, dir, f, n); w[(size_t)k] = col({0, 0, 1}); if (t > 0) { vec3 q = eye + dir * t; w[(size_t)k] = col({q.x / 10 + .5f, q.z / 10 + .5f, 0}); } } compare(e, i, w, 1, 3, "floor coordinates"); };
}, L10_0});
T.push_back({6, "shadow_mapping", "SHADOW MAPPING", {}, {}, [](Env& e) {
    vec3 eye(3, 5, 6), sun = glm::normalize(vec3(-.6f, 1, .3f)); Cam cam{camera(eye, vec3(0, -.2f, 0)), glm::orthoRH_ZO(-6.f, 6.f, -6.f, 6.f, .1f, 20.f) * glm::lookAtRH(sun * 10.f, vec3(0), vec3(0, 0, 1))}; auto u = constants(e, cam); auto i = e.target(), d = e.depth(), sm = e.tex({.f = DXGI_FORMAT_R32_TYPELESS, .w = 512, .h = 512, .bind = kSrv | kDsv});
    auto smp = e.sampler(D3D11_FILTER_COMPARISON_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_CLAMP, [](auto& x) { x.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL; }); auto m = cubeMesh(e); auto pl = meshPipe(e, "m3dlight", "", D3D11_CULL_NONE), p = meshPipe(e, "m3d", "m3dshadow"); Box floor{{0, -1.1f, 0}, 5, .1f, true}, box{{0, .2f, 0}, .7f};
    e.frame = [=, &e](Ctx c, float t) { c->ClearDepthStencilView(sm.z.Get(), D3D11_CLEAR_DEPTH, 1, 0); c->OMSetRenderTargets(0, nullptr, sm.z.Get()); e.viewport(c, 512, 512); e.bind(c, pl); scene(c, m, u); drawBox(e, c, m, box, t); e.begin(c, i, BLACK, &d); e.bind(c, p); sample(c, sm.s.Get(), smp); drawBox(e, c, m, floor, t); drawBox(e, c, m, box, t, 1); };
    e.check = [=, &e] { auto inv = glm::inverse(cam.vp); std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); vec3 n, n2; float a = hit(eye, dir, floor, n), b = hit(eye, dir, box, n2); vec3 c(0); if (b > 0 && (a < 0 || b < a)) c = {0, 0, 1}; else if (a > 0) c = vec3(hit(eye + dir * a, sun, box, n2) > 0 ? .2f : .8f); w[(size_t)k] = col(c); } compare(e, i, w, 1, 2, "lit or shadowed floor"); };
}, L10_0});
T.push_back({6, "skybox", "CUBE MAP SKYBOX", {}, {}, [](Env& e) {
    auto inv = glm::inverse(camera(vec3(0), vec3(1, .75f, .9f))); auto u = constants(e, inv); auto face = [](uint32_t k) { return rgba(k & 1 ? 40 : 230, (int)k / 2 * 100, 255 - (int)k * 45); }; std::vector<std::vector<uint32_t>> v; std::vector<D3D11_SUBRESOURCE_DATA> in; for (uint32_t k = 0; k < 6; k++) v.emplace_back(16, face(k)); for (auto& x : v) in.push_back({x.data(), 16, 0});
    auto t = e.tex({.w = 4, .h = 4, .layers = 6, .bind = kSrv, .misc = D3D11_RESOURCE_MISC_TEXTURECUBE, .init = in.data()}); D3D11_SHADER_RESOURCE_VIEW_DESC sd{}; sd.Format = t.f; sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE; sd.TextureCube = {0, 1}; ComPtr<ID3D11ShaderResourceView> sv; HR(e.dev->CreateShaderResourceView(t.r.Get(), &sd, &sv)); auto i = e.target(); auto p = e.pipe("full", "sky"); auto s = e.sampler();
    e.frame = [=, &e](Ctx c, float tm) { e.begin(c, i); e.bind(c, p); PC k; k.t = tm; e.pc(c, k); c->PSSetConstantBuffers(1, 1, u.GetAddressOf()); sample(c, sv.Get(), s); c->Draw(3, 0); };
    e.check = [=, &e] { std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto d = rayDir(inv, vec3(0), k & 63, k >> 6); auto a = glm::abs(d); int ax = a.x >= a.y && a.x >= a.z ? 0 : a.y >= a.z ? 1 : 2; w[(size_t)k] = face((uint32_t)(ax * 2 + (d[ax] < 0))); } compare(e, i, w, 1, 1, "sky direction"); };
}, L10_0});
T.push_back({6, "back_buffer", "WINDOW BACK BUFFER", {}, {}, [](Env& e) {
    if (!e.swap) throw SkipTest("needs a window");
    auto i = e.target(); e.frame = [=, &e](Ctx c, float t) { e.begin(c, i, {.2f, .6f + sway(t, .3f), .4f, 1}); };
    e.check = [=, &e] {   // the picture the window is about to show
        ComPtr<ID3D11Texture2D> t; HR(e.swap->GetBuffer(0, IID_PPV_ARGS(&t))); D3D11_TEXTURE2D_DESC d; t->GetDesc(&d); Tex b; b.r = t; b.w = d.Width; b.h = d.Height; HR(e.dev->CreateRenderTargetView(t.Get(), nullptr, &b.t)); e.run([&](Ctx c) { e.begin(c, b, {.2f, .6f, .4f, 1}); });
        auto q = e.px(b); size_t bad = 0; for (auto x : q) bad += x != rgba(51, 153, 102); e.eq(bad, 0, "wrong pixels in the back buffer"); HR(e.swap->Present(0, 0));
    };
}, L9_1});
}
}
