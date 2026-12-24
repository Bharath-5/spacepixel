// Deep Field: complete 3D scenes, compared pixel by pixel with a small CPU ray caster.
#include "common.h"
#include <glm/gtc/matrix_transform.hpp>

using glm::vec3; using glm::vec4; using glm::mat4;
struct Vtx { vec3 p, n; };
struct Mesh { Buf v, i; uint32_t count; };
static Mesh cubeMesh(Env& e) {
    std::vector<Vtx> v; std::vector<uint16_t> ix;
    for (int ax = 0; ax < 3; ax++) for (float s : {1.f, -1.f}) {
        vec3 n(0), a(0), b(0); n[ax] = s; a[(ax + 1) % 3] = 1; b[(ax + 2) % 3] = s; auto o = (uint16_t)v.size();   // a x b = n: counter-clockwise from outside
        for (auto c : {-a - b, a - b, a + b, -a + b}) v.push_back({n + c, n});
        for (int k : {0, 1, 2, 0, 2, 3}) ix.push_back((uint16_t)(o + k));
    }
    return {e.bufv(v), e.bufv(ix), (uint32_t)ix.size()};
}
static GP meshPipe(const char* vs, const char* fs, VkPipelineLayout l) {
    GP g(vs, fs, l); if (!fs[0]) g.st.pop_back();
    g.vb = {{0, sizeof(Vtx), VK_VERTEX_INPUT_RATE_VERTEX}}; g.va = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0}, {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12}}; g.rs.cullMode = VK_CULL_MODE_BACK_BIT; g.rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE; g.ds.depthTestEnable = g.ds.depthWriteEnable = 1; g.df = VK_FORMAT_D32_SFLOAT; return g;
}
struct Box { vec3 c; float s, sy = 0; bool floor = false; vec3 half() const { return {s, sy > 0 ? sy : s, s}; } };
static void drawBox(Env& e, VkCommandBuffer c, VkPipelineLayout l, const Mesh& m, const Box& b, float t, uint32_t flag = 0) { PC p; p.t = b.floor ? 0 : t; p.x = b.sy; p.a = flag; p.v[0] = b.c.x; p.v[1] = b.c.y; p.v[2] = b.c.z; p.v[3] = b.s; e.pc(c, l, p); vkCmdDrawIndexed(c, m.count, 1, 0, 0, 0); }
static void bindMesh(VkCommandBuffer c, const Mesh& m) { VkDeviceSize z = 0; vkCmdBindVertexBuffers(c, 0, 1, &m.v.b, &z); vkCmdBindIndexBuffer(c, m.i.b, 0, VK_INDEX_TYPE_UINT16); }
static mat4 camera(vec3 eye, vec3 to) { auto p = glm::perspectiveRH_ZO(glm::radians(50.f), 1.f, .1f, 50.f); p[1][1] *= -1; return p * glm::lookAtRH(eye, to, vec3(0, 1, 0)); }
// Slab test. Returns the distance along d, or a negative value on a miss; n is the normal of the face that was hit.
static float hit(vec3 o, vec3 d, const Box& b, vec3& n) {
    float t0 = 0, t1 = 1e9f; int ax = -1;
    for (int k = 0; k < 3; k++) { float a = (b.c[k] - b.half()[k] - o[k]) / d[k], z = (b.c[k] + b.half()[k] - o[k]) / d[k]; if (a > z) std::swap(a, z); if (a > t0) { t0 = a; ax = k; } t1 = std::min(t1, z); }
    if (t0 > t1 || ax < 0) return -1;
    n = vec3(0); n[ax] = d[ax] > 0 ? -1.f : 1.f; return t0;
}
static vec3 rayDir(const mat4& inv, vec3 eye, int x, int y) { vec4 q = inv * vec4((x + .5f) / 32 - 1, (y + .5f) / 32 - 1, 1, 1); return glm::normalize(vec3(q) / q.w - eye); }
// Compares with the reference, leaving out pixels within r of an edge, where rounding decides which side wins.
static void compare(Env& e, const Img& i, const std::vector<uint32_t>& want, int r, int tol, const char* what) {
    auto got = e.px(i); int used = 0, colours = 0; std::vector<uint32_t> seen;
    for (int y = r; y < 64 - r; y++) for (int x = r; x < 64 - r; x++) {
        uint32_t w = want[at(x, y)]; bool edge = false;
        for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) for (int k = 0; k < 24; k += 8) edge |= std::abs((int)(want[at(x + dx, y + dy)] >> k & 255) - (int)(w >> k & 255)) > 24;
        if (edge) continue;
        used++; if (!std::count(seen.begin(), seen.end(), w) && seen.size() < 8) { seen.push_back(w); colours++; }
        e.near(got[at(x, y)], {(int)(w & 255), (int)(w >> 8 & 255), (int)(w >> 16 & 255), 255}, strf("%s at (%d,%d)", what, x, y).c_str(), tol);
    }
    if (used < 2000 || colours < 3) throw std::logic_error(strf("reference picture is too simple: %d pixels, %d colours", used, colours));
}
static uint32_t col(vec3 c) { return rgba((int)std::lround(c.x * 255), (int)std::lround(c.y * 255), (int)std::lround(c.z * 255)); }
struct Cam { mat4 vp, light{1}; };

SUITE(8) {
T.push_back({8, "mesh_3d", "3D MESHES, CAMERA AND DEPTH", {}, {}, [](Env& e) {
    vec3 eye(2.6f, 2.2f, 4.2f); Cam cam{camera(eye, vec3(0))}; auto u = e.buf(sizeof cam, &cam); auto s = e.set({ub(0, u)}); auto m = cubeMesh(e); auto i = e.target(), d = e.img({.f = VK_FORMAT_D32_SFLOAT}); auto g = meshPipe("m3d.vert", "m3dnormal.frag", s.pl); auto p = e.gfx(g);
    std::vector<Box> b = {{{0, 0, 0}, 1}, {{.9f, .5f, .9f}, .6f}, {{-1.2f, -.3f, -1.4f}, .8f}};   // they overlap, and are not drawn back to front
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i, {0, 0, 0, 1}, &d); e.bind(c, p, &s); bindMesh(c, m); for (auto& x : b) drawBox(e, c, s.pl, m, x, t); e.end(c); };
    e.check = [=, &e] {
        auto inv = glm::inverse(cam.vp); std::vector<uint32_t> w(4096);
        for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); float best = 1e9f; vec3 c(0), n; for (auto& x : b) { float t = hit(eye, dir, x, n); if (t > 0 && t < best) { best = t; c = n * .5f + .5f; } } w[k] = col(c); }
        compare(e, i, w, 1, 2, "nearest face");
    };
}});
T.push_back({8, "perspective_correct", "PERSPECTIVE-CORRECT TEXTURING", {}, {}, [](Env& e) {
    vec3 eye(0, 1.2f, 5.5f); Cam cam{camera(eye, vec3(0, 0, -1))}; auto u = e.buf(sizeof cam, &cam); auto s = e.set({ub(0, u)}); auto m = cubeMesh(e); auto i = e.target(), d = e.img({.f = VK_FORMAT_D32_SFLOAT}); auto g = meshPipe("m3d.vert", "m3duv.frag", s.pl); auto p = e.gfx(g); Box f{{0, -.05f, 0}, 5, .05f};
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i, {0, 0, 1, 1}, &d); e.bind(c, p, &s); bindMesh(c, m); drawBox(e, c, s.pl, m, f, t); e.end(c); };
    e.check = [=, &e] {
        auto inv = glm::inverse(cam.vp); std::vector<uint32_t> w(4096);   // texture coordinates on a floor seen at a flat angle: linear interpolation would be far off
        for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); vec3 n; float t = hit(eye, dir, f, n); w[k] = col({0, 0, 1}); if (t > 0) { vec3 q = eye + dir * t; w[k] = col({q.x / 10 + .5f, q.z / 10 + .5f, 0}); } }
        compare(e, i, w, 1, 3, "floor coordinates");
    };
}});
T.push_back({8, "shadow_mapping", "SHADOW MAPPING", {}, {}, [](Env& e) {
    vec3 eye(3, 5, 6), sun = glm::normalize(vec3(-.6f, 1, .3f)); Cam cam{camera(eye, vec3(0, -.2f, 0)), glm::orthoRH_ZO(-6.f, 6.f, -6.f, 6.f, .1f, 20.f) * glm::lookAtRH(sun * 10.f, vec3(0), vec3(0, 0, 1))};
    auto u = e.buf(sizeof cam, &cam); auto i = e.target(), d = e.img({.f = VK_FORMAT_D32_SFLOAT}), sm = e.img({.f = VK_FORMAT_D32_SFLOAT, .w = 512, .h = 512}); auto smp = e.sampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, [](auto& x) { x.compareEnable = 1; x.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL; });
    auto s0 = e.set({ub(0, u)}), s = e.set({ub(0, u), tx(1, sm, smp)}); auto m = cubeMesh(e); auto gl = meshPipe("m3dlight.vert", "", s0.pl); gl.fmts.clear(); gl.rs.cullMode = 0; auto pl = e.gfx(gl); auto g = meshPipe("m3d.vert", "m3dshadow.frag", s.pl); auto p = e.gfx(g); Box floor{{0, -1.1f, 0}, 5, .1f, true}, box{{0, .2f, 0}, .7f};
    e.frame = [=, &e](VkCommandBuffer c, float t) {
        VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; a.imageView = sm.v; a.imageLayout = VK_IMAGE_LAYOUT_GENERAL; a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; a.storeOp = VK_ATTACHMENT_STORE_OP_STORE; a.clearValue.depthStencil = {1, 0}; VkRenderingInfo r{VK_STRUCTURE_TYPE_RENDERING_INFO}; r.renderArea = {{}, {512, 512}}; r.layerCount = 1; r.pDepthAttachment = &a;
        vkCmdBeginRendering(c, &r); Env::viewport(c, 512, 512); e.bind(c, pl, &s0); bindMesh(c, m); drawBox(e, c, s0.pl, m, box, t); e.end(c); Env::bar(c);
        e.begin(c, i, {0, 0, 0, 1}, &d); e.bind(c, p, &s); bindMesh(c, m); drawBox(e, c, s.pl, m, floor, t); drawBox(e, c, s.pl, m, box, t, 1); e.end(c);
    };
    e.check = [=, &e] {
        auto inv = glm::inverse(cam.vp); std::vector<uint32_t> w(4096);
        for (int k = 0; k < 4096; k++) { auto dir = rayDir(inv, eye, k & 63, k >> 6); vec3 n, n2; float a = hit(eye, dir, floor, n), b = hit(eye, dir, box, n2); vec3 c(0); if (b > 0 && (a < 0 || b < a)) c = {0, 0, 1}; else if (a > 0) c = vec3(hit(eye + dir * a, sun, box, n2) > 0 ? .2f : .8f); w[k] = col(c); }
        compare(e, i, w, 1, 2, "lit or shadowed floor");
    };
}});
T.push_back({8, "skybox", "CUBE MAP SKYBOX", {}, {}, [](Env& e) {
    auto vp = camera(vec3(0), vec3(1, .75f, .9f)); auto inv = glm::inverse(vp); auto u = e.buf(64, &inv); auto t = e.img({.w = 4, .h = 4, .layers = 6, .flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT, .view = VK_IMAGE_VIEW_TYPE_CUBE}); auto face = [](uint32_t k) { return rgba(k & 1 ? 40 : 230, k / 2 * 100, 255 - k * 45); };
    for (uint32_t k = 0; k < 6; k++) { std::vector<uint32_t> v(16, face(k)); e.upload(t, v.data(), 64, 0, k); } auto s = e.set({ub(0, u), tx(1, t, e.sampler())}); auto i = e.target(); GP g("fs.vert", "sky.frag", s.pl); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float tm) { e.begin(c, i); e.bind(c, p, &s); PC k; k.t = tm; e.pc(c, s.pl, k); vkCmdDraw(c, 3, 1, 0, 0); e.end(c); };
    e.check = [=, &e] { std::vector<uint32_t> w(4096); for (int k = 0; k < 4096; k++) { auto d = rayDir(inv, vec3(0), k & 63, k >> 6); auto a = glm::abs(d); int ax = a.x >= a.y && a.x >= a.z ? 0 : a.y >= a.z ? 1 : 2; w[k] = face(ax * 2 + (d[ax] < 0)); } compare(e, i, w, 1, 1, "sky direction"); };
}});
}
