// Complete 3D scenes, compared pixel by pixel with a small CPU ray caster, and presentation.
#include "backend/d3d12/tests/common.h"
#include "backend/raycast.h"
namespace d12 {
namespace {
struct Vtx { vec3 p, n; };
struct Mesh { Buf v, i; UINT count; };
Mesh cubeMesh(Env& e) {
    std::vector<Vtx> v; std::vector<uint16_t> ix;
    for (int ax = 0; ax < 3; ax++) for (float s : {1.f, -1.f}) {
        vec3 n(0), a(0), b(0); n[ax] = s; a[(ax + 1) % 3] = 1; b[(ax + 2) % 3] = s; auto o = (uint16_t)v.size();   // a x b = n: counter-clockwise from outside
        for (auto c : {-a - b, a - b, a + b, -a + b}) v.push_back({n + c, n});
        for (int k : {0, 1, 2, 0, 2, 3}) ix.push_back((uint16_t)(o + k));
    }
    return {e.bufv(v), e.bufv(ix), (UINT)ix.size()};
}
Gp mesh(const char* vs, const char* ps, D3D12_CULL_MODE cull = D3D12_CULL_MODE_BACK) {
    Gp g(vs, ps); g.il = {{"POS", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}, {"NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}};
    g.d.RasterizerState.CullMode = cull; g.d.RasterizerState.FrontCounterClockwise = TRUE; g.depth(); return g;
}
void scene(Cmd& c, const Mesh& m) { c.to(m.v, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER); c.to(m.i, D3D12_RESOURCE_STATE_INDEX_BUFFER); D3D12_VERTEX_BUFFER_VIEW v{m.v.va(), m.v.size, sizeof(Vtx)}; D3D12_INDEX_BUFFER_VIEW i{m.i.va(), m.i.size, DXGI_FORMAT_R16_UINT}; c->IASetVertexBuffers(0, 1, &v); c->IASetIndexBuffer(&i); }
void drawBox(Env& e, Cmd& c, const Mesh& m, const Box& b, float t, uint32_t flag = 0) { PC p; p.t = b.floor ? 0 : t; p.x = b.sy; p.a = flag; p.v[0] = b.c.x; p.v[1] = b.c.y; p.v[2] = b.c.z; p.v[3] = b.s; e.pc(c, p); c->DrawIndexedInstanced(m.count, 1, 0, 0, 0); }
// Leaves out pixels within r of an edge, where rounding decides which side wins.
void compare(Env& e, const Tex& i, const std::vector<uint32_t>& want, int r, int tol, const char* what) { auto got = e.px(i); eachInnerPixel(want, r, [&](int x, int y, uint32_t w) { e.close(got[(size_t)at(x, y)], {(int)(w & 255), (int)(w >> 8 & 255), (int)(w >> 16 & 255), 255}, strf("%s at (%d,%d)", what, x, y).c_str(), tol); }); }
struct Cam { mat4 vp, light{1}; };
template <class T> Buf constants(Env& e, const T& v) { std::vector<uint8_t> b((sizeof v + 255) & ~size_t(255)); std::memcpy(b.data(), &v, sizeof v); return e.host((UINT)b.size(), b.data()); }
}
D12_SUITE(6) {
T.push_back({6, "mesh_3d", "3D MESHES, CAMERA AND DEPTH", {}, {}, [](Env& e) {
    vec3 eye(2.6f, 2.2f, 4.2f); Cam cam{camera(eye, vec3(0))}; auto s = e.set({.cbv = {constants(e, cam)}}); auto m = cubeMesh(e); auto i = e.target(), d = e.depth(); auto p = e.gfx(mesh("m3d", "m3dnormal")); std::vector<Box> b = {{{0, 0, 0}, 1}, {{.9f, .5f, .9f}, .6f}, {{-1.2f, -.3f, -1.4f}, .8f}};   // they overlap, and are not drawn back to front
    e.frame = [=, &e](Cmd& c, float t) { e.begin(c, i, BLACK, &d); e.bind(c, p, &s); scene(c, m); for (auto& x : b) drawBox(e, c, m, x, t); };
    e.check = [=, &e] { auto inv = glm::inverse(cam.vp); std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); float best = 1e9f; vec3 c(0), n; for (auto& x : b) { float t = hit(eye, dir, x, n); if (t > 0 && t < best) { best = t; c = n * .5f + .5f; } } w[(size_t)k] = col(c); } compare(e, i, w, 1, 2, "nearest face"); };
}});
T.push_back({6, "perspective_correct", "PERSPECTIVE-CORRECT TEXTURING", {}, {}, [](Env& e) {
    vec3 eye(0, 1.2f, 5.5f); Cam cam{camera(eye, vec3(0, 0, -1))}; auto s = e.set({.cbv = {constants(e, cam)}}); auto m = cubeMesh(e); auto i = e.target(), d = e.depth(); auto p = e.gfx(mesh("m3d", "m3duv")); Box f{{0, -.05f, 0}, 5, .05f}; e.frame = [=, &e](Cmd& c, float t) { e.begin(c, i, BLUE, &d); e.bind(c, p, &s); scene(c, m); drawBox(e, c, m, f, t); };
    e.check = [=, &e] { auto inv = glm::inverse(cam.vp); std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); vec3 n; float t = hit(eye, dir, f, n); w[(size_t)k] = col({0, 0, 1}); if (t > 0) { vec3 q = eye + dir * t; w[(size_t)k] = col({q.x / 10 + .5f, q.z / 10 + .5f, 0}); } } compare(e, i, w, 1, 3, "floor coordinates"); };
}});
T.push_back({6, "shadow_mapping", "SHADOW MAPPING", {}, {}, [](Env& e) {
    vec3 eye(3, 5, 6), sun = glm::normalize(vec3(-.6f, 1, .3f)); Cam cam{camera(eye, vec3(0, -.2f, 0)), glm::orthoRH_ZO(-6.f, 6.f, -6.f, 6.f, .1f, 20.f) * glm::lookAtRH(sun * 10.f, vec3(0), vec3(0, 0, 1))}; auto i = e.target(), d = e.depth(), sm = e.depth(DXGI_FORMAT_R32_TYPELESS, 512, 512);
    auto cmp = Env::smp(D3D12_FILTER_COMPARISON_MIN_MAG_MIP_POINT); cmp.ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; auto s = e.set({.srv = {sm}, .cbv = {constants(e, cam)}, .smp = {cmp}}); auto m = cubeMesh(e); auto g = mesh("m3dlight", "", D3D12_CULL_MODE_NONE); g.d.NumRenderTargets = 0; g.d.RTVFormats[0] = DXGI_FORMAT_UNKNOWN; auto pl = e.gfx(g), p = e.gfx(mesh("m3d", "m3dshadow")); Box floor{{0, -1.1f, 0}, 5, .1f, true}, box{{0, .2f, 0}, .7f};
    e.frame = [=, &e](Cmd& c, float t) { c.to(sm, kDepth); c->ClearDepthStencilView(sm.dsv, D3D12_CLEAR_FLAG_DEPTH, 1, 0, 0, nullptr); c->OMSetRenderTargets(0, nullptr, FALSE, &sm.dsv); Env::viewport(c, 512, 512); e.bind(c, pl, &s); scene(c, m); drawBox(e, c, m, box, t); c.to(sm, kSrvState); e.begin(c, i, BLACK, &d); e.bind(c, p, &s); drawBox(e, c, m, floor, t); drawBox(e, c, m, box, t, 1); };
    e.check = [=, &e] { auto inv = glm::inverse(cam.vp); std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); vec3 n, n2; float a = hit(eye, dir, floor, n), b = hit(eye, dir, box, n2); vec3 c(0); if (b > 0 && (a < 0 || b < a)) c = {0, 0, 1}; else if (a > 0) c = vec3(hit(eye + dir * a, sun, box, n2) > 0 ? .2f : .8f); w[(size_t)k] = col(c); } compare(e, i, w, 1, 2, "lit or shadowed floor"); };
}});
T.push_back({6, "skybox", "CUBE MAP SKYBOX", {}, {}, [](Env& e) {
    auto inv = glm::inverse(camera(vec3(0), vec3(1, .75f, .9f))); auto face = [](uint32_t k) { return rgba(k & 1 ? 40 : 230, (int)k / 2 * 100, 255 - (int)k * 45); }; std::vector<uint32_t> v; for (uint32_t k = 0; k < 6; k++) v.insert(v.end(), 16, face(k)); auto t = e.tex({.w = 4, .h = 4, .layers = 6, .flags = kNone}, v.data()); auto s = e.set({.srv = {t}, .cbv = {constants(e, inv)}});
    D3D12_SHADER_RESOURCE_VIEW_DESC sd{}; sd.Format = t.f; sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE; sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sd.TextureCube = {0, 1, 0}; e.srv(s, 0, t.get(), &sd); auto i = e.target(); auto p = e.gfx(Gp("full", "sky"));
    e.frame = [=, &e](Cmd& c, float tm) { c.to(t, kSrvState); e.begin(c, i); e.bind(c, p, &s); PC k; k.t = tm; e.pc(c, k); c->DrawInstanced(3, 1, 0, 0); };
    e.check = [=, &e] { std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto d = rayDir(inv, vec3(0), k & 63, k >> 6); auto a = glm::abs(d); int ax = a.x >= a.y && a.x >= a.z ? 0 : a.y >= a.z ? 1 : 2; w[(size_t)k] = face((uint32_t)(ax * 2 + (d[ax] < 0))); } compare(e, i, w, 1, 1, "sky direction"); };
}});
T.push_back({6, "back_buffer", "WINDOW BACK BUFFERS", {}, {}, [](Env& e) {
    if (!e.swap) throw SkipTest("needs a window");
    auto i = e.target(); e.frame = [=, &e](Cmd& c, float t) { e.begin(c, i, {.2f, .6f + sway(t, .3f), .4f, 1}); };
    e.check = [&e] {   // every buffer in turn: the index must advance, and the picture must be the one about to be shown
        for (UINT k = 0; k < 3; k++) {
            UINT n = e.swap->GetCurrentBackBufferIndex(); Res r; HR12(e.swap->GetBuffer(n, IID_PPV_ARGS(&r.r))); r.track = std::make_shared<Res::Track>(); auto d = r.r->GetDesc(); auto b = e.wrap(r, {.w = (UINT)d.Width, .h = d.Height}); e.run([&](Cmd& c) { e.begin(c, b, {.2f, .6f, .4f, 1}); c.to(b, D3D12_RESOURCE_STATE_PRESENT); });
            size_t bad = 0; for (auto x : e.px(b)) bad += x != rgba(51, 153, 102); e.eq(bad, 0, "wrong pixels in the back buffer"); HR12(e.swap->Present(0, 0)); e.dx.wait(); e.expect(e.obs(e.swap->GetCurrentBackBufferIndex() != n), "presenting did not move on to another buffer");
        }
    };
}});
}
}
