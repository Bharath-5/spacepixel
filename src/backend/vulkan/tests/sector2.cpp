// Asteroid Belt: rasterization, blending, depth/stencil, textures, multisampling.
#include "common.h"

struct V { float x, y; uint32_t c; };
static VkFormat stencilFormat(Env& e) { for (auto f : {VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT}) if (e.vk.fmt(f) & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) return f; throw SkipTest("no depth+stencil format"); }
static void vinput(GP& g, bool inst = false) {
    g.vb = {{0, sizeof(V), VK_VERTEX_INPUT_RATE_VERTEX}, {1, 8, inst ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX}};
    g.va = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0}, {1, 0, VK_FORMAT_R8G8B8A8_UNORM, 8}, {2, 1, VK_FORMAT_R32G32_SFLOAT, 0}};
}
static void vbind(VkCommandBuffer c, const Buf& a, const Buf& b) { VkBuffer v[2] = {a.b, b.b}; VkDeviceSize o[2] = {}; vkCmdBindVertexBuffers(c, 0, 2, v, o); }
static std::vector<V> rect(float x0, float y0, float x1, float y1, uint32_t c) { return {{x0, y0, c}, {x1, y0, c}, {x1, y1, c}, {x0, y0, c}, {x1, y1, c}, {x0, y1, c}}; }
static void compressed(Env& e, std::vector<VkFormat> f, std::vector<std::vector<uint8_t>> block, std::vector<std::array<int, 4>> want) {
    auto i = e.target(); std::vector<Set> sets; VkPipeline p{}; auto s = e.sampler();
    for (size_t k = 0; k < f.size(); k++) {
        auto t = e.img({.f = f[k], .w = 16, .h = 16, .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT}); std::vector<uint8_t> d; for (int b = 0; b < 16; b++) d.insert(d.end(), block[k].begin(), block[k].end()); e.upload(t, d.data(), d.size());
        sets.push_back(e.set({tx(0, t, s)})); if (!p) { GP g("quad.vert", "tex.frag", sets[0].pl); p = e.gfx(g); }
    }
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); float w = 2.f / sets.size(); for (size_t k = 0; k < sets.size(); k++) { auto q = quad(-1 + w * k, -1 + std::abs(sway(t)), -1 + w * (k + 1), 1, WHITE); q.x = 1; e.bind(c, p, &sets[k]); drawQuad(e, c, sets[k].pl, q); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int w = 64 / (int)sets.size(); for (size_t k = 0; k < sets.size(); k++) e.near(q[at(w * (int)k + w / 2, 32)], want[k], strf("format %d", f[k]).c_str(), 6); };
}

SUITE(2) {
T.push_back({2, "solid_rect", "SOLID RECTANGLE FILL", {}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "solid.frag", l); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p); drawQuad(e, c, l, quad(-1, -1, 0, 0, RED)); drawQuad(e, c, l, quad(0, -1, 1, 0, GREEN)); drawQuad(e, c, l, quad(-1, 0, 0, 1, BLUE)); drawQuad(e, c, l, quad(0, 0, 1, 1, WHITE)); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 10)], iRED, "top left"); e.near(q[at(50, 10)], iGREEN, "top right"); e.near(q[at(10, 50)], iBLUE, "bottom left"); e.near(q[at(50, 50)], iWHITE, "bottom right quadrant (known lavapipe linear-rasterizer bug, see README)"); };
}});
T.push_back({2, "vertex_input", "VERTEX BUFFERS AND FORMATS", {}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("vin.vert", "vcol.frag", l); vinput(g); auto p = e.gfx(g); std::vector<V> v{{-1, -1, rgba(255, 0, 0)}, {1, -1, rgba(0, 255, 0)}, {-1, 1, rgba(0, 0, 255)}}; auto vb = e.bufv(v), of = e.buf(24);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); e.bind(c, p); PC k; k.x = sway(t); e.pc(c, l, k); vbind(c, vb, of); vkCmdDraw(c, 3, 1, 0, 0); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(1, 1)], {247, 6, 6, 255}, "interpolated corner", 8); e.near(q[at(16, 16)], {123, 66, 66, 255}, "interpolated middle", 4); e.near(q[at(60, 60)], iBLACK, "outside triangle"); };
}});
T.push_back({2, "instancing", "INSTANCED DRAWING", {}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("vin.vert", "vcol.frag", l); vinput(g, true); auto p = e.gfx(g); auto vb = e.bufv(rect(0, 0, .2f, .2f, rgba(255, 200, 0))); std::vector<float> o; for (int k = 0; k < 64; k++) { o.push_back(-1 + (k & 7) * .25f); o.push_back(-1 + (k >> 3) * .25f); } auto of = e.bufv(o);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); e.bind(c, p); PC k; k.x = sway(t, .1f); e.pc(c, l, k); vbind(c, vb, of); vkCmdDraw(c, 6, 60, 0, 0); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int n = 0; for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) n += q[at(x * 8 + 3, y * 8 + 3)] == rgba(255, 200, 0); e.eq(n, 60, "instances visible"); e.near(q[at(7, 7)], iBLACK, "gap between instances"); };
}});
T.push_back({2, "indexed_draw", "INDEX BUFFERS AND RESTART", {}, {"fullDrawIndexUint32"}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("vin.vert", "vcol.frag", l); vinput(g); auto p = e.gfx(g); g.topo = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP; g.restart = 1; auto ps = e.gfx(g); uint32_t R = rgba(255, 0, 0), G = rgba(0, 255, 0);
    auto vb = e.bufv(std::vector<V>{{9, 9, 0}, {-1, -1, R}, {0, -1, R}, {-1, 0, R}, {0, 0, R}, {0, 0, G}, {.4f, 0, G}, {0, 1, G}, {.4f, 1, G}, {.6f, 0, G}, {1, 0, G}, {.6f, 1, G}, {1, 1, G}}), of = e.buf(8 * 13);
    auto i16 = e.bufv(std::vector<uint16_t>{0, 1, 2, 2, 1, 3}), i32 = e.bufv(std::vector<uint32_t>{5, 6, 7, 8, ~0u, 9, 10, 11, 12});
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); PC k; k.x = sway(t); vbind(c, vb, of); e.bind(c, p); e.pc(c, l, k); vkCmdBindIndexBuffer(c, i16.b, 0, VK_INDEX_TYPE_UINT16); vkCmdDrawIndexed(c, 6, 1, 0, 1, 0); e.bind(c, ps); vkCmdBindIndexBuffer(c, i32.b, 0, VK_INDEX_TYPE_UINT32); vkCmdDrawIndexed(c, 9, 1, 0, 0, 0); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(16, 16)], iRED, "16-bit indices with vertex offset"); e.near(q[at(38, 48)], iGREEN, "strip before restart"); e.near(q[at(58, 48)], iGREEN, "strip after restart"); e.near(q[at(48, 48)], iBLACK, "gap at primitive restart"); };
}});
T.push_back({2, "indirect_draw", "MULTI DRAW INDIRECT", {"multiDrawIndirect", "drawIndirectFirstInstance"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("inst.vert", "vcol.frag", l); auto p = e.gfx(g); std::vector<VkDrawIndirectCommand> d; for (uint32_t k = 0; k < 16; k += 2) d.push_back({6, 1, 0, k}); auto b = e.bufv(d);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); e.bind(c, p); PC k; k.x = sway(t); e.pc(c, l, k); vkCmdDrawIndirect(c, b.b, 0, 8, sizeof(VkDrawIndirectCommand)); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); for (int k = 0; k < 16; k++) e.near(q[at((k & 3) * 16 + 8, (k >> 2) * 16 + 8)], k & 1 ? iBLACK : std::array<int, 4>{(k & 3) * 85, (k >> 2) * 85, 0, 255}, "indirect cell"); };
}});
T.push_back({2, "topologies", "POINTS, LINES, STRIPS, FANS", {"largePoints"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); VkPipeline p[4]; VkPrimitiveTopology tp[4] = {VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN}; for (int k = 0; k < 4; k++) { GP g("vin.vert", "vcol.frag", l); vinput(g); g.topo = tp[k]; p[k] = e.gfx(g); }
    uint32_t w = rgba(255, 255, 255); float h = 1 / 64.f; auto vb = e.bufv(std::vector<V>{{-.5f, -.5f, w}, {.1f, -.5f + h, w}, {.9f, -.5f + h, w}, {-.9f, .1f, w}, {-.9f + h, .5f + h, w}, {-.1f, .5f + h, w}, {.5f, .5f, w}, {.1f, .1f, w}, {.9f, .1f, w}, {.9f, .9f, w}, {.1f, .9f, w}}), of = e.buf(8 * 11);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); vbind(c, vb, of); PC k; k.y = 16 + sway(t, 8); uint32_t f[4] = {0, 1, 3, 6}, n[4] = {1, 2, 3, 5}; for (int j = 0; j < 4; j++) { e.bind(c, p[j]); e.pc(c, l, k); vkCmdDraw(c, n[j], 1, f[j], 0); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int n = 0, ln = 0, st = 0; for (int y = 0; y < 32; y++) for (int x = 0; x < 64; x++) { bool on = q[at(x, y)] == rgba(255, 255, 255); (x < 32 ? n : ln) += on; } for (int x = 4; x < 28; x++) st += q[at(x, 48)] == rgba(255, 255, 255);
        e.expect(n >= 240 && n <= 272, strf("16px point covered %d pixels", n)); e.expect(ln >= 24 && ln <= 28, strf("line covered %d pixels", ln)); e.expect(st >= 22, strf("line strip covered %d pixels", st)); e.near(q[at(48, 38)], iWHITE, "triangle fan top"); e.near(q[at(56, 48)], iWHITE, "triangle fan right"); };
}});
T.push_back({2, "blending", "BLEND OPERATIONS", {}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); struct B { VkBlendFactor s, d; VkBlendOp o; int want; }; auto A = VK_BLEND_FACTOR_SRC_ALPHA, OA = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, O = VK_BLEND_FACTOR_ONE, C = VK_BLEND_FACTOR_DST_COLOR, Z = VK_BLEND_FACTOR_ZERO;
    std::vector<B> b{{O, O, VK_BLEND_OP_ADD, 153}, {A, OA, VK_BLEND_OP_ADD, 77}, {O, O, VK_BLEND_OP_SUBTRACT, 0}, {O, O, VK_BLEND_OP_REVERSE_SUBTRACT, 51}, {O, O, VK_BLEND_OP_MIN, 51}, {O, O, VK_BLEND_OP_MAX, 102}, {C, Z, VK_BLEND_OP_ADD, 20}, {Z, O, VK_BLEND_OP_ADD, 102}}; std::vector<VkPipeline> p;
    for (auto& x : b) { GP g("quad.vert", "color.frag", l); g.alpha(x.s, x.d, x.o); g.blend[0].colorWriteMask = 7; p.push_back(e.gfx(g)); }
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i, {.4f, .4f, .4f, 1}); for (size_t k = 0; k < p.size(); k++) { e.bind(c, p[k]); drawQuad(e, c, l, quad(-1 + k * .25f, -.5f + sway(t), -.75f + k * .25f, .5f + sway(t), {.2f, .2f, .2f, .5f})); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); for (int k = 0; k < 8; k++) { int w = b[k].want; e.near(q[at(k * 8 + 4, 32)], {w, w, w, 255}, strf("blend case %d", k).c_str(), 2); } };
}});
T.push_back({2, "independent_blend", "MULTIPLE TARGETS, INDEPENDENT BLEND", {"independentBlend"}, {}, [](Env& e) {
    auto a = e.target(), b = e.img(); auto l = e.layout(); GP g("quad.vert", "two.frag", l); g.fmts = {a.d.f, b.d.f}; g.blend.push_back(g.blend[0]); g.alpha(VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE); g.blend[1].colorWriteMask = 2; auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) {
        VkRenderingAttachmentInfo at[2]; for (int k = 0; k < 2; k++) { at[k] = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; at[k].imageView = k ? b.v : a.v; at[k].imageLayout = VK_IMAGE_LAYOUT_GENERAL; at[k].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; at[k].clearValue = {{{.2f, .2f, .2f, 1}}}; }
        VkRenderingInfo r{VK_STRUCTURE_TYPE_RENDERING_INFO}; r.renderArea = {{}, {64, 64}}; r.layerCount = 1; r.colorAttachmentCount = 2; r.pColorAttachments = at; vkCmdBeginRendering(c, &r); Env::viewport(c, 64, 64); e.bind(c, p); drawQuad(e, c, l, quad(-1, -.5f + sway(t), 1, .5f + sway(t), {.4f, .4f, 0, 0})); e.end(c); };
    e.check = [=, &e] { e.near(e.px(a)[at(32, 32)], {153, 153, 51, 255}, "blended target"); e.near(e.px(b)[at(32, 32)], {51, 102, 51, 255}, "masked target"); };
}});
T.push_back({2, "dual_src_blend", "DUAL SOURCE BLENDING", {"dualSrcBlend"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "dual.frag", l); g.alpha(VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC1_COLOR); g.blend[0].colorWriteMask = 7; auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i, {.4f, .4f, .4f, 1}); e.bind(c, p); PC q = quad(-1, -1, 1, 1, WHITE); q.x = std::abs(sway(t, 1)); drawQuad(e, c, l, q); e.end(c); };
    e.check = [=, &e] { e.near(e.px(i)[at(32, 32)], {255, 102, 0, 255}, "dual source result"); };
}});
T.push_back({2, "logic_op", "FRAMEBUFFER LOGIC OPS", {"logicOp"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.cb.logicOpEnable = 1; g.cb.logicOp = VK_LOGIC_OP_XOR; auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i, {1, 0, 1, 0}); e.bind(c, p); drawQuad(e, c, l, quad(-1, -1, .5f, .5f, WHITE)); drawQuad(e, c, l, quad(-.5f + sway(t), -.5f, 1, 1, {1, 1, 0, 0})); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(5, 5)], {0, 255, 0, 255}, "single XOR"); e.near(q[at(32, 32)], {255, 0, 0, 255}, "double XOR"); e.near(q[at(60, 60)], {0, 255, 255, 0}, "second XOR"); };
}});
T.push_back({2, "depth_test", "DEPTH TESTING", {}, {}, [](Env& e) {
    auto i = e.target(), d = e.img({.f = VK_FORMAT_D32_SFLOAT}); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.df = d.d.f; g.ds.depthTestEnable = g.ds.depthWriteEnable = 1; auto p = e.gfx(g); g.ds.depthWriteEnable = 0; g.ds.depthCompareOp = VK_COMPARE_OP_GREATER; auto pg = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i, {0, 0, 0, 1}, &d); e.bind(c, p); drawQuad(e, c, l, quad(-1, -1, .5f, .5f, RED, .3f)); drawQuad(e, c, l, quad(-.5f + sway(t), -.5f, 1, 1, GREEN, .6f)); e.bind(c, pg); drawQuad(e, c, l, quad(-1, -.25f, 1, .25f, BLUE, .5f)); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(20, 20)], iRED, "nearer quad kept"); e.near(q[at(60, 60)], iGREEN, "farther quad on clear depth"); e.near(q[at(30, 32)], iBLUE, "GREATER against 0.3"); e.near(q[at(60, 32)], iGREEN, "GREATER against 0.6"); auto z = e.px(d); float f; std::memcpy(&f, &z[at(20, 20)], 4); e.expect(std::abs(f - .3f) < 1e-5f, strf("depth value %f, expected 0.3", f)); };
}});
T.push_back({2, "stencil_test", "STENCIL MASKING", {}, {}, [](Env& e) {
    auto f = stencilFormat(e); auto i = e.target(), d = e.img({.f = f}); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.df = g.sf = f; g.ds.stencilTestEnable = 1; g.ds.front = {VK_STENCIL_OP_KEEP, VK_STENCIL_OP_INCREMENT_AND_CLAMP, VK_STENCIL_OP_KEEP, VK_COMPARE_OP_ALWAYS, 255, 255, 0}; g.ds.back = g.ds.front; g.blend[0].colorWriteMask = 0; auto pw = e.gfx(g);
    g.blend[0].colorWriteMask = 15; g.ds.front.compareOp = VK_COMPARE_OP_EQUAL; g.ds.front.reference = 2; g.ds.front.passOp = VK_STENCIL_OP_KEEP; g.ds.back = g.ds.front; auto pr = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i, {0, 0, 0, 1}, &d); e.bind(c, pw); drawQuad(e, c, l, quad(-1, -1, .5f, .5f, WHITE)); drawQuad(e, c, l, quad(-.5f + sway(t), -.5f, 1, 1, WHITE)); e.bind(c, pr); drawQuad(e, c, l, quad(-1, -1, 1, 1, {1, .5f, 0, 1})); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(32, 32)], {255, 128, 0, 255}, "stencil == 2"); e.near(q[at(5, 5)], iBLACK, "stencil == 1"); e.near(q[at(60, 60)], iBLACK, "stencil == 1"); };
}});
T.push_back({2, "depth_bias_clamp", "DEPTH BIAS AND CLAMP", {"depthClamp", "depthBiasClamp"}, {}, [](Env& e) {
    auto i = e.target(), d = e.img({.f = VK_FORMAT_D32_SFLOAT}); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.df = d.d.f; g.ds.depthTestEnable = g.ds.depthWriteEnable = 1; auto p = e.gfx(g); GP b = g; b.rs.depthBiasEnable = 1; b.rs.depthBiasConstantFactor = -1e6f; b.rs.depthBiasClamp = -.05f; auto pb = e.gfx(b); g.rs.depthClampEnable = 1; g.ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL; auto pc = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i, {0, 0, 0, 1}, &d); e.bind(c, p); drawQuad(e, c, l, quad(-1, -1, 1, 0, RED, .5f)); drawQuad(e, c, l, quad(-1, -1, -.2f, 0, GREEN, .5f)); e.bind(c, pb); drawQuad(e, c, l, quad(.2f + sway(t), -1, 1, 0, BLUE, .5f)); e.bind(c, p); drawQuad(e, c, l, quad(-1, .1f, -.1f, 1, RED, 1.5f)); e.bind(c, pc); drawQuad(e, c, l, quad(.1f, .1f, 1, 1, GREEN, 1.5f)); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 10)], iRED, "equal depth without bias"); e.near(q[at(55, 10)], iBLUE, "biased quad"); e.near(q[at(10, 50)], iBLACK, "clipped beyond far plane"); e.near(q[at(50, 50)], iGREEN, "clamped to far plane"); float z; auto v = e.px(d); std::memcpy(&z, &v[at(55, 10)], 4); e.expect(std::abs(z - .45f) < 1e-3f, strf("bias clamp gave depth %f, expected 0.45", z)); };
}});
T.push_back({2, "depth_bounds", "DEPTH BOUNDS TEST", {"depthBounds"}, {}, [](Env& e) {
    auto i = e.target(), d = e.img({.f = VK_FORMAT_D32_SFLOAT}); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.df = d.d.f; g.ds.depthTestEnable = g.ds.depthWriteEnable = 1; auto p = e.gfx(g); g.ds.depthTestEnable = g.ds.depthWriteEnable = 0; g.ds.depthBoundsTestEnable = 1; g.ds.minDepthBounds = .4f; g.ds.maxDepthBounds = .6f; auto pb = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i, {0, 0, 0, 1}, &d); e.bind(c, p); drawQuad(e, c, l, quad(-1, -1, 0, 1, RED, .5f)); drawQuad(e, c, l, quad(0, -1, 1, 1, RED, .8f)); e.bind(c, pb); drawQuad(e, c, l, quad(-1, -1, 1, 1, GREEN)); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 32)], iGREEN, "inside bounds"); e.near(q[at(50, 32)], iRED, "outside bounds"); };
}});
T.push_back({2, "multi_viewport", "VIEWPORT AND SCISSOR ARRAYS", {"multiViewport", "geometryShader"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "vcol.frag", l); g.st.push_back({VK_SHADER_STAGE_GEOMETRY_BIT, "vp.geom"}); g.views = 4; auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i, {0, 0, 0, 1}); e.bind(c, p); VkViewport v[4]; VkRect2D s[4]; for (int k = 0; k < 4; k++) { v[k] = {(float)(k & 1) * 32, (float)(k >> 1) * 32, 32, 32, 0, 1}; s[k] = {{(k & 1) * 32 + 4, (k >> 1) * 32 + 4}, {24u - (uint32_t)std::abs(sway(t, 12)), 24}}; } vkCmdSetViewport(c, 0, 4, v); vkCmdSetScissor(c, 0, 4, s); drawQuad(e, c, l, quad(-1, -1, 1, 1, WHITE)); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); for (int k = 0; k < 4; k++) e.near(q[at((k & 1) * 32 + 16, (k >> 1) * 32 + 16)], {(k & 1) * 255, (k >> 1) * 255, k ? 0 : 255, 255}, "viewport"); e.near(q[at(1, 1)], iBLACK, "scissored edge"); };
}});
T.push_back({2, "wireframe", "WIREFRAME FILL MODE", {"fillModeNonSolid"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.rs.polygonMode = VK_POLYGON_MODE_LINE; auto p = e.gfx(g); g.rs.polygonMode = VK_POLYGON_MODE_POINT; auto pp = e.gfx(g); (void)pp;
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); e.bind(c, p); float s = .5f + sway(t); drawQuad(e, c, l, quad(-s, -s, s, s, GREEN)); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int n = 0; for (auto v : q) n += v == rgba(0, 255, 0); e.expect(n >= 120 && n <= 260, strf("outline covered %d pixels, expected about 160-200", n)); e.near(q[at(40, 24)], iBLACK, "interior"); };
}});
T.push_back({2, "wide_lines", "WIDE LINES", {"wideLines"}, {}, [](Env& e) {
    float mx = e.vk.props.limits.lineWidthRange[1]; if (mx < 4) throw SkipTest("line width limit below 4"); auto i = e.target(); auto l = e.layout(); GP g("vin.vert", "vcol.frag", l); vinput(g); g.topo = VK_PRIMITIVE_TOPOLOGY_LINE_LIST; g.dyn.push_back(VK_DYNAMIC_STATE_LINE_WIDTH); auto p = e.gfx(g); uint32_t w = ~0u; auto vb = e.bufv(std::vector<V>{{-1, -.5f, w}, {1, -.5f, w}, {-1, .5f, w}, {1, .5f, w}}), of = e.buf(32);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); e.bind(c, p); PC k; e.pc(c, l, k); vbind(c, vb, of); vkCmdSetLineWidth(c, 1); vkCmdDraw(c, 2, 1, 0, 0); vkCmdSetLineWidth(c, 4 - std::abs(sway(t, 2))); vkCmdDraw(c, 2, 1, 2, 0); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int a = 0, b = 0; for (int y = 0; y < 64; y++) (y < 32 ? a : b) += q[at(32, y)] == ~0u; e.expect(a == 1 && b >= 3 && b <= 5, strf("line widths %d and %d, expected 1 and 4", a, b)); };
}});
T.push_back({2, "sampler_modes", "TEXTURE FILTERS AND WRAP MODES", {}, {}, [](Env& e) {
    auto i = e.target(), t = e.img({.w = 2, .h = 2}); uint32_t tex[4] = {rgba(255, 0, 0), rgba(0, 255, 0), rgba(0, 0, 255), ~0u}; e.upload(t, tex, 16); VkSampler s[4] = {e.sampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_REPEAT), e.sampler(VK_FILTER_LINEAR), e.sampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT), e.sampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, [](auto& x) { x.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE; })};
    std::array<Set, 4> st; for (int k = 0; k < 4; k++) st[k] = e.set({tx(0, t, s[k])}); GP g("quad.vert", "tex.frag", st[0].pl); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float tm) { e.begin(c, i); for (int k = 0; k < 4; k++) { e.bind(c, p, &st[k]); PC q = quad((k & 1) - 1.f, (k >> 1) - 1.f, (float)(k & 1), (float)(k >> 1), WHITE); q.x = k == 1 ? 1 : 2; q.y = k == 3 ? -.5f : 0; q.y += sway(tm); drawQuad(e, c, st[k].pl, q); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(4, 4)], iRED, "nearest"); e.near(q[at(20, 4)], iRED, "repeat"); e.near(q[at(48, 16)], {128, 128, 128, 255}, "bilinear centre", 10); e.near(q[at(4, 36)], iRED, "mirror start"); e.near(q[at(20, 36)], iGREEN, "mirrored"); e.near(q[at(28, 36)], iRED, "mirrored end"); e.near(q[at(34, 34)], iWHITE, "border"); e.near(q[at(42, 42)], iRED, "inside border"); };
}});
T.push_back({2, "anisotropy", "ANISOTROPIC FILTERING", {"samplerAnisotropy"}, {}, [](Env& e) {
    auto i = e.target(), t = e.img({.mips = 7}); for (uint32_t m = 0; m < 7; m++) { uint32_t n = 64 >> m, v = 30 * m + 20; std::vector<uint32_t> d(n * n, rgba(v, v, v)); e.upload(t, d.data(), d.size() * 4, m); }
    auto mk = [&](float a) { return e.set({tx(0, t, e.sampler(VK_FILTER_LINEAR, VK_SAMPLER_ADDRESS_MODE_REPEAT, [=](auto& s) { s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR; s.anisotropyEnable = a > 1; s.maxAnisotropy = a; }))}); }; auto a = mk(1), b = mk(e.vk.props.limits.maxSamplerAnisotropy); GP g("quad.vert", "grad.frag", a.pl); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p, &a); drawQuad(e, c, a.pl, quad(-1, -1, 0, 1, WHITE)); e.bind(c, p, &b); drawQuad(e, c, b.pl, quad(0, -1, 1, 1, WHITE)); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int iso = q[at(10, 32)] & 255, an = q[at(50, 32)] & 255; e.expect(std::abs(iso - 140) < 12, strf("isotropic mip shade %d, expected about 140", iso)); e.expect(an < iso - 30, strf("anisotropic shade %d is not sharper than isotropic %d", an, iso)); };
}});
T.push_back({2, "shadow_compare", "DEPTH COMPARE SAMPLER", {}, {}, [](Env& e) {
    auto i = e.target(), d = e.img({.f = VK_FORMAT_D32_SFLOAT}); auto s = e.set({tx(0, d, e.sampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, [](auto& x) { x.compareEnable = 1; x.compareOp = VK_COMPARE_OP_LESS; }))}); std::vector<float> z(4096); for (int k = 0; k < 4096; k++) z[k] = (k & 63) < 32 ? .25f : .75f; e.upload(d, z.data(), 16384); GP g("quad.vert", "shadow.frag", s.pl); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); e.bind(c, p, &s); PC q = quad(-1, -1, 1, 1, WHITE); q.x = .5f + sway(t, .4f); drawQuad(e, c, s.pl, q); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 32)], iGREEN, "0.5 < 0.25 is false"); e.near(q[at(50, 32)], iRED, "0.5 < 0.75 is true"); };
}});
T.push_back({2, "mipmap_blit", "MIPMAP GENERATION BY BLIT", {}, {}, [](Env& e) {
    auto i = e.target(), t = e.img({.mips = 7}); std::vector<uint32_t> d(4096); for (int k = 0; k < 4096; k++) d[k] = ((k & 1) ^ (k >> 6 & 1)) ? rgba(200, 40, 0) : rgba(0, 0, 100); e.upload(t, d.data(), 16384); auto s = e.set({tx(0, t, e.sampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_REPEAT, [](auto& x) { x.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST; }))}); GP g("quad.vert", "lod.frag", s.pl); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t2) { for (uint32_t m = 1; m < 7; m++) { int w = 64 >> m; VkImageBlit b{{1, m - 1, 0, 1}, {{}, {w * 2, w * 2, 1}}, {1, m, 0, 1}, {{}, {w, w, 1}}}; vkCmdBlitImage(c, t.i, VK_IMAGE_LAYOUT_GENERAL, t.i, VK_IMAGE_LAYOUT_GENERAL, 1, &b, VK_FILTER_LINEAR); Env::bar(c); } e.begin(c, i); e.bind(c, p, &s); PC q = quad(-1, -1, 1, 1, WHITE); q.x = 3 + sway(t2, 3); drawQuad(e, c, s.pl, q); e.end(c); };
    e.check = [=, &e] { for (uint32_t m : {1u, 3u, 6u}) e.near(e.px(t, m)[0], {100, 20, 50, 255}, strf("mip %u", m).c_str(), 3); e.near(e.px(i)[at(30, 30)], {100, 20, 50, 255}, "sampled mip"); };
}});
T.push_back({2, "texture_types", "1D, 3D, ARRAY AND CUBE TEXTURES", {"imageCubeArray"}, {}, [](Env& e) {
    auto out = e.out(); auto s = e.sampler(); auto C = [](int k) { return rgba(20 * k + 10, 255 - 20 * k, k * 13); };
    auto t1 = e.img({.h = 1, .view = VK_IMAGE_VIEW_TYPE_1D}); std::vector<uint32_t> d(64); for (int k = 0; k < 64; k++) d[k] = rgba(k * 4, 0, 255 - k * 4); e.upload(t1, d.data(), 256);
    auto fill = [&](const Img& i, int n, int base) { for (int k = 0; k < n; k++) { std::vector<uint32_t> p(i.d.w * i.d.h, C(base + k)); e.upload(i, p.data(), p.size() * 4, 0, k); } };
    auto ta = e.img({.w = 4, .h = 4, .layers = 4}); fill(ta, 4, 0); auto t3 = e.img({.w = 4, .h = 4, .d = 4}); std::vector<uint32_t> v; for (int k = 0; k < 4; k++) v.insert(v.end(), 16, C(4 + k)); e.upload(t3, v.data(), 256);
    auto tc = e.img({.w = 4, .h = 4, .layers = 6, .flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT, .view = VK_IMAGE_VIEW_TYPE_CUBE}); fill(tc, 6, 1); auto tca = e.img({.w = 4, .h = 4, .layers = 12, .flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT, .view = VK_IMAGE_VIEW_TYPE_CUBE_ARRAY}); fill(tca, 12, 0);
    auto a = e.cs("textypes.comp", {sb(0, out), tx(1, t1, s), tx(2, ta, s), tx(3, t3, s), tx(4, tc, s), tx(5, tca, s)}); e.frame = [=, &e](VkCommandBuffer c, float) { e.go(c, a, 64); };
    e.check = [=, &e] { e.grid(out, [=](uint32_t i) { int x = i & 63, r = (i >> 6) / 12, f = x * 6 / 64; return r == 0 ? d[x] : r == 1 ? C(x / 16) : r == 2 ? C(4 + x / 16) : r == 3 ? C(1 + f) : C(6 + f); }, "sampled texels"); };
}});
T.push_back({2, "bc_textures", "BC COMPRESSED TEXTURES", {"textureCompressionBC"}, {}, [](Env& e) {
    std::vector<uint8_t> bc1{0x00, 0xF8, 0x1F, 0x00, 0, 0, 0, 0}, bc4{200, 10, 0, 0, 0, 0, 0, 0}, bc3{255, 0, 0, 0, 0, 0, 0, 0, 0xE0, 0x07, 0, 0, 0, 0, 0, 0}; auto bc5 = bc4; std::vector<uint8_t> g{90, 10, 0, 0, 0, 0, 0, 0}; bc5.insert(bc5.end(), g.begin(), g.end());
    compressed(e, {VK_FORMAT_BC1_RGBA_UNORM_BLOCK, VK_FORMAT_BC3_UNORM_BLOCK, VK_FORMAT_BC4_UNORM_BLOCK, VK_FORMAT_BC5_UNORM_BLOCK}, {bc1, bc3, bc4, bc5}, {iRED, iGREEN, {200, 0, 0, 255}, {200, 90, 0, 255}});
}});
T.push_back({2, "etc2_textures", "ETC2 COMPRESSED TEXTURES", {"textureCompressionETC2"}, {}, [](Env& e) { compressed(e, {VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK, VK_FORMAT_ETC2_R8G8B8_UNORM_BLOCK}, {{0xFF, 0, 0, 0, 0, 0, 0, 0}, {0, 0x88, 0xFF, 0, 0, 0, 0, 0}}, {{255, 2, 2, 255}, {2, 138, 255, 255}}); }});
T.push_back({2, "astc_textures", "ASTC COMPRESSED TEXTURES", {"textureCompressionASTC_LDR"}, {}, [](Env& e) { auto b = [](uint8_t r, uint8_t g, uint8_t bl) { return std::vector<uint8_t>{0xFC, 0xFD, 255, 255, 255, 255, 255, 255, r, r, g, g, bl, bl, 255, 255}; }; compressed(e, {VK_FORMAT_ASTC_4x4_UNORM_BLOCK, VK_FORMAT_ASTC_4x4_UNORM_BLOCK}, {b(255, 100, 0), b(0, 50, 200)}, {{255, 100, 0, 255}, {0, 50, 200, 255}}); }});
T.push_back({2, "msaa_resolve", "MULTISAMPLING AND RESOLVE", {}, {}, [](Env& e) {
    auto i = e.target(), m = e.img({.s = VK_SAMPLE_COUNT_4_BIT, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}); auto l = e.layout(); GP g("vin.vert", "vcol.frag", l); vinput(g); g.ms.rasterizationSamples = VK_SAMPLE_COUNT_4_BIT; auto p = e.gfx(g); auto vb = e.bufv(std::vector<V>{{-1, -1, ~0u}, {1, -.9f, ~0u}, {-1, 1, ~0u}}), of = e.buf(24);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, m, {0, 0, 0, 1}, nullptr, 1, 0, &i); e.bind(c, p); PC k; k.x = sway(t); e.pc(c, l, k); vbind(c, vb, of); vkCmdDraw(c, 3, 1, 0, 0); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int mid = 0; for (auto v : q) { int r = v & 255; mid += r > 30 && r < 225; } e.expect(mid > 30 && mid < 400, strf("%d partially covered pixels, expected an antialiased edge", mid)); e.near(q[at(3, 10)], iWHITE, "interior"); e.near(q[at(60, 60)], iBLACK, "exterior"); };
}});
T.push_back({2, "sample_shading", "PER-SAMPLE SHADING", {"sampleRateShading"}, {}, [](Env& e) {
    auto i = e.target(), m = e.img({.s = VK_SAMPLE_COUNT_4_BIT, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}); auto l = e.layout(); GP g("fs.vert", "sid.frag", l); g.ms.rasterizationSamples = VK_SAMPLE_COUNT_4_BIT; g.ms.sampleShadingEnable = 1; g.ms.minSampleShading = 1; auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, m, {0, 0, 0, 1}, nullptr, 1, 0, &i); e.bind(c, p); PC k; k.x = std::abs(sway(t, 1)); e.pc(c, l, k); vkCmdDraw(c, 3, 1, 0, 0); e.end(c); };
    e.check = [=, &e] { e.near(e.px(i)[at(32, 32)], {96, 0, 0, 255}, "average of four sample IDs"); };
}});
T.push_back({2, "alpha_to_coverage", "ALPHA TO COVERAGE", {}, {}, [](Env& e) {
    auto i = e.target(), m = e.img({.s = VK_SAMPLE_COUNT_4_BIT, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.ms.rasterizationSamples = VK_SAMPLE_COUNT_4_BIT; g.ms.alphaToCoverageEnable = 1; auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, m, {0, 0, 0, 1}, nullptr, 1, 0, &i); e.bind(c, p); for (int k = 0; k < 3; k++) drawQuad(e, c, l, quad(-1 + k * .66f, -1, -.34f + k * .66f, 1, {1, 1, 1, k * .5f})); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int s = 0; for (int y = 28; y < 36; y++) for (int x = 28; x < 36; x++) s += q[at(x, y)] & 255; s /= 64; e.near(q[at(8, 32)], iBLACK, "alpha 0"); e.near(q[at(55, 32)], iWHITE, "alpha 1"); e.expect(s > 80 && s < 176, strf("alpha 0.5 average %d, expected about 128", s)); };
}});
T.push_back({2, "clip_cull_distance", "CLIP AND CULL DISTANCES", {"shaderClipDistance", "shaderCullDistance"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("clip.vert", "color.frag", l); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) { e.begin(c, i); e.bind(c, p); PC k = quad(0, 0, 0, 0, GREEN); k.x = sway(t); drawQuad(e, c, l, k); k.a = 1; k.v[0] = 1; drawQuad(e, c, l, k); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 32)], iGREEN, "kept by clip distance, second quad culled"); e.near(q[at(50, 32)], iBLACK, "clipped half"); };
}});
T.push_back({2, "alpha_to_one", "ALPHA TO ONE", {"alphaToOne"}, {}, [](Env& e) {
    auto i = e.target(), m = e.img({.s = VK_SAMPLE_COUNT_4_BIT, .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT}); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.ms.rasterizationSamples = VK_SAMPLE_COUNT_4_BIT; g.ms.alphaToOneEnable = 1; auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, m, {0, 0, 0, 0}, nullptr, 1, 0, &i); e.bind(c, p); drawQuad(e, c, l, quad(-1, -1, 0, 1, {1, .5f, 0, .25f})); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 32)], {255, 128, 0, 255}, "alpha .25 replaced by 1"); e.near(q[at(50, 32)], {0, 0, 0, 0}, "background"); };
}});
T.push_back({2, "packed_4444", "16-BIT 4444 TEXTURES", {"formatA4R4G4B4"}, {}, [](Env& e) {
    std::vector<uint16_t> v(4096); for (uint32_t k = 0; k < 4096; k++) v[k] = (uint16_t)(k * 40503u); auto t = e.img({.f = VK_FORMAT_A4R4G4B4_UNORM_PACK16, .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT}); e.upload(t, v.data(), 8192);
    auto i = e.target(); auto s = e.set({tx(0, t, e.sampler())}); GP g("quad.vert", "tex.frag", s.pl); auto p = e.gfx(g); e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p, &s); auto k = quad(-1, -1, 1, 1, WHITE); k.x = 1; drawQuad(e, c, s.pl, k); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); for (uint32_t k = 0; k < 4096; k++) { int x = v[k]; e.near(q[k], {(x >> 8 & 15) * 17, (x >> 4 & 15) * 17, (x & 15) * 17, (x >> 12) * 17}, "unpacked colour", 1); } };
}});
}
