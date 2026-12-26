// Outer Rim, continued: more dynamic state, memory layouts and smaller extensions.
#include "common.h"
#ifndef _WIN32
#include <sys/mman.h>
#endif

static constexpr auto G = VK_IMAGE_LAYOUT_GENERAL;
static void compute(Env& e, const char* sh, const std::function<uint32_t(uint32_t)>& want, const char* what) { auto out = e.out(); auto a = e.cs(sh, {sb(0, out)}); e.frame = [=, &e](VkCommandBuffer c, float) { e.go(c, a, 64); }; e.check = [=, &e] { e.grid(out, want, what); }; }
static void half(VkCommandBuffer c, int k, int n = 2) { VkRect2D s{{k * 64 / n, 0}, {64u / n, 64}}; vkCmdSetScissor(c, 0, 1, &s); }
static void ycbcr(Env& e, VkFormat f, uint32_t cw, uint32_t layers) {   // left half red, right half grey; the second layer is all grey
    if (!(e.vk.fmt(f) & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT)) throw SkipTest("the format cannot be sampled");
    auto loc = e.vk.fmt(f) & VK_FORMAT_FEATURE_MIDPOINT_CHROMA_SAMPLES_BIT ? VK_CHROMA_LOCATION_MIDPOINT : VK_CHROMA_LOCATION_COSITED_EVEN;
    VkSamplerYcbcrConversionCreateInfo ci{VK_STRUCTURE_TYPE_SAMPLER_YCBCR_CONVERSION_CREATE_INFO, nullptr, f, VK_SAMPLER_YCBCR_MODEL_CONVERSION_YCBCR_709, VK_SAMPLER_YCBCR_RANGE_ITU_FULL, {}, loc, loc, VK_FILTER_NEAREST, VK_FALSE}; VkSamplerYcbcrConversion cv; VK(vkCreateSamplerYcbcrConversion(e.dev, &ci, nullptr, &cv)); e.defer([d = e.dev, cv] { vkDestroySamplerYcbcrConversion(d, cv, nullptr); });
    VkSamplerYcbcrConversionInfo in{VK_STRUCTURE_TYPE_SAMPLER_YCBCR_CONVERSION_INFO, nullptr, cv}; auto y = e.img({.f = f, .layers = layers, .usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, .view = VK_IMAGE_VIEW_TYPE_2D_ARRAY, .viewNext = &in});
    for (uint32_t n = 0; n < layers; n++) {
        std::vector<uint8_t> Y(4096), C(cw * cw * 2); for (uint32_t k = 0; k < 4096; k++) Y[k] = !n && (k & 63) < 32 ? 54 : 128; for (uint32_t k = 0; k < cw * cw; k++) { bool l = !n && k % cw < cw / 2; C[k * 2] = l ? 99 : 128; C[k * 2 + 1] = l ? 255 : 128; } auto by = e.bufv(Y), bc = e.bufv(C);
        e.run([&](VkCommandBuffer c) { VkBufferImageCopy r[2] = {{0, 0, 0, {VK_IMAGE_ASPECT_PLANE_0_BIT, 0, n, 1}, {}, {64, 64, 1}}, {0, 0, 0, {VK_IMAGE_ASPECT_PLANE_1_BIT, 0, n, 1}, {}, {cw, cw, 1}}}; vkCmdCopyBufferToImage(c, by.b, y.i, G, 1, r); vkCmdCopyBufferToImage(c, bc.b, y.i, G, 1, r + 1); });
    }
    auto s = e.sampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, [&](auto& x) { x.pNext = &in; }); auto st = rawSet(e, {.b = {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_ALL, &s}}, .ps = {{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4}}}); put(e, st, tx(0, y, s));
    auto i = e.target(); GP g("quad.vert", "ylayer.frag", st.pl); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p, &st); for (uint32_t n = 0; n < layers; n++) { auto q = quad(-1, n - 1.f, 1, (float)n, WHITE); q.a = n; drawQuad(e, c, st.pl, q); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 16)], {254, 0, 0, 255}, "red half", 4); e.near(q[at(50, 16)], {128, 128, 128, 255}, "grey half"); if (layers > 1) e.near(q[at(10, 48)], {128, 128, 128, 255}, "second layer"); };
}
static void tess(Env& e, GP& g, const Set& s) { g.st = {{VK_SHADER_STAGE_VERTEX_BIT, "tess.vert"}, {VK_SHADER_STAGE_FRAGMENT_BIT, "vcol.frag"}, {VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT, "tess.tesc"}, {VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT, "tess.tese"}}; g.topo = VK_PRIMITIVE_TOPOLOGY_PATCH_LIST; g.patch = 4; g.pl = s.pl; (void)e; }

SUITE(11) {
// ---- dynamic state ----
T.push_back({11, "dynamic_provoking_vertex", "DYNAMIC PROVOKING VERTEX", {"extendedDynamicState3ProvokingVertexMode", "provokingVertexLast"}, {}, [](Env& e) {
    auto i = e.target(); GP g("flat.vert", "flat.frag", e.layout()); g.dyn.push_back(VK_DYNAMIC_STATE_PROVOKING_VERTEX_MODE_EXT); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p); for (int k = 0; k < 2; k++) { half(c, k); vkCmdSetProvokingVertexModeEXT(c, k ? VK_PROVOKING_VERTEX_MODE_LAST_VERTEX_EXT : VK_PROVOKING_VERTEX_MODE_FIRST_VERTEX_EXT); vkCmdDraw(c, 3, 1, 0, 0); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 32)], iRED, "first vertex"); e.near(q[at(50, 32)], iBLUE, "last vertex"); };
}});
T.push_back({11, "dynamic_depth_clip", "DYNAMIC DEPTH CLIPPING", {"extendedDynamicState3DepthClipEnable", "depthClipEnable", "depthClamp"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.rs.depthClampEnable = 1; g.dyn.push_back(VK_DYNAMIC_STATE_DEPTH_CLIP_ENABLE_EXT); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p); for (int k = 0; k < 2; k++) { vkCmdSetDepthClipEnableEXT(c, (VkBool32)k); drawQuad(e, c, l, quad(k - 1.f, -1, (float)k, 1, GREEN, 1.5f)); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 32)], iGREEN, "clipping off"); e.near(q[at(50, 32)], iBLACK, "clipping on"); };
}});
T.push_back({11, "dynamic_depth_range", "DYNAMIC OPENGL-STYLE DEPTH", {"extendedDynamicState3DepthClipNegativeOneToOne", "depthClipControl"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "color.frag", l); g.dyn.push_back(VK_DYNAMIC_STATE_DEPTH_CLIP_NEGATIVE_ONE_TO_ONE_EXT); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p); for (int k = 0; k < 2; k++) { vkCmdSetDepthClipNegativeOneToOneEXT(c, (VkBool32)k); drawQuad(e, c, l, quad(k - 1.f, -1, (float)k, 1, GREEN, -.5f)); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 32)], iBLACK, "z of -0.5 with a range from 0"); e.near(q[at(50, 32)], iGREEN, "z of -0.5 with a range from -1"); };
}});
T.push_back({11, "dynamic_lines", "DYNAMIC LINE MODE AND STIPPLE", {"extendedDynamicState3LineRasterizationMode", "extendedDynamicState3LineStippleEnable", "bresenhamLines", "stippledBresenhamLines"}, {}, [](Env& e) {
    struct V { float x, y; uint32_t c; }; auto i = e.target(); auto l = e.layout(); GP g("vin.vert", "vcol.frag", l); g.vb = {{0, 12, VK_VERTEX_INPUT_RATE_VERTEX}, {1, 8, VK_VERTEX_INPUT_RATE_VERTEX}}; g.va = {{0, 0, VK_FORMAT_R32G32_SFLOAT, 0}, {1, 0, VK_FORMAT_R8G8B8A8_UNORM, 8}, {2, 1, VK_FORMAT_R32G32_SFLOAT, 0}}; g.topo = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    for (auto d : {VK_DYNAMIC_STATE_LINE_RASTERIZATION_MODE_EXT, VK_DYNAMIC_STATE_LINE_STIPPLE_ENABLE_EXT, VK_DYNAMIC_STATE_LINE_STIPPLE}) g.dyn.push_back(d); auto p = e.gfx(g); float h = 1 / 64.f; auto vb = e.bufv(std::vector<V>{{-1, -.5f + h, ~0u}, {1, -.5f + h, ~0u}, {-1, .5f + h, ~0u}, {1, .5f + h, ~0u}}), of = e.buf(32);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p); e.pc(c, l, {}); VkBuffer b[2] = {vb.b, of.b}; VkDeviceSize o[2] = {}; vkCmdBindVertexBuffers(c, 0, 2, b, o); vkCmdSetLineRasterizationModeEXT(c, VK_LINE_RASTERIZATION_MODE_BRESENHAM); vkCmdSetLineStipple(c, 1, 0x00ff); for (uint32_t k = 0; k < 2; k++) { vkCmdSetLineStippleEnableEXT(c, k); vkCmdDraw(c, 2, 1, k * 2, 0); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int a = 0, b = 0; for (int x = 0; x < 64; x++) { a += q[at(x, 16)] == ~0u; b += q[at(x, 48)] == ~0u; } e.expect(a >= 63, strf("stipple off covered %d of 64 pixels", a)); e.expect(b >= 30 && b <= 34, strf("stipple on covered %d pixels, expected 32", b)); };
}});
T.push_back({11, "dynamic_conservative", "DYNAMIC CONSERVATIVE RASTERIZATION", {"extendedDynamicState3ConservativeRasterizationMode", "VK_EXT_conservative_rasterization"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "color.frag", l); VkPipelineRasterizationConservativeStateCreateInfoEXT cs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_CONSERVATIVE_STATE_CREATE_INFO_EXT, nullptr, 0, VK_CONSERVATIVE_RASTERIZATION_MODE_DISABLED_EXT, 0}; g.rs.pNext = &cs; g.dyn.push_back(VK_DYNAMIC_STATE_CONSERVATIVE_RASTERIZATION_MODE_EXT); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p); float s = .3f / 32; for (int k = 0; k < 2; k++) { vkCmdSetConservativeRasterizationModeEXT(c, k ? VK_CONSERVATIVE_RASTERIZATION_MODE_OVERESTIMATE_EXT : VK_CONSERVATIVE_RASTERIZATION_MODE_DISABLED_EXT); float x = k ? .25f : -.75f; drawQuad(e, c, l, quad(x + .1f / 32, .1f / 32, x + s, s, WHITE)); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(8, 32)], iBLACK, "sub-pixel quad, normal"); e.near(q[at(40, 32)], iWHITE, "sub-pixel quad, conservative"); };
}});
T.push_back({11, "dynamic_sample_locations", "DYNAMIC SAMPLE LOCATIONS", {"extendedDynamicState3SampleLocationsEnable", "VK_EXT_sample_locations"}, {}, [](Env& e) {
    auto pr = e.vk.propsOf<VkPhysicalDeviceSampleLocationsPropertiesEXT>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SAMPLE_LOCATIONS_PROPERTIES_EXT); if (!(pr.sampleLocationSampleCounts & 4)) throw SkipTest("not available for 4 samples"); auto m = e.img({.s = VK_SAMPLE_COUNT_4_BIT}), i = e.target(); auto l = e.layout();
    VkSampleLocationEXT at4[4] = {{.125f, .125f}, {.25f, .375f}, {.125f, .625f}, {.25f, .875f}}; GP g("quad.vert", "color.frag", l); g.ms.rasterizationSamples = VK_SAMPLE_COUNT_4_BIT; VkPipelineSampleLocationsStateCreateInfoEXT s{VK_STRUCTURE_TYPE_PIPELINE_SAMPLE_LOCATIONS_STATE_CREATE_INFO_EXT, nullptr, VK_FALSE, {VK_STRUCTURE_TYPE_SAMPLE_LOCATIONS_INFO_EXT, nullptr, VK_SAMPLE_COUNT_4_BIT, {1, 1}, 4, at4}}; g.ms.pNext = &s; g.dyn.push_back(VK_DYNAMIC_STATE_SAMPLE_LOCATIONS_ENABLE_EXT); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, m, {0, 0, 0, 1}, nullptr, 1, 0, &i); e.bind(c, p); for (int k = 0; k < 2; k++) { vkCmdSetSampleLocationsEnableEXT(c, (VkBool32)k); drawQuad(e, c, l, quad(-1, k - 1.f, 1 / 64.f, (float)k, WHITE)); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); int v = q[at(32, 10)] & 255; e.expect(v > 50 && v < 205, strf("standard locations gave %d, expected a mix", v)); e.near(q[at(32, 50)], iWHITE, "all samples moved into the covered half"); };
}});
T.push_back({11, "dynamic_tess_origin", "DYNAMIC TESSELLATION ORIGIN", {"extendedDynamicState3TessellationDomainOrigin", "tessellationShader"}, {}, [](Env& e) {   // the origin turns the winding round, so culling hides one of the two
    auto i = e.target(); auto s = e.set({sb(0, e.buf(16))}); GP g; tess(e, g, s); g.rs.cullMode = VK_CULL_MODE_BACK_BIT; g.dyn.push_back(VK_DYNAMIC_STATE_TESSELLATION_DOMAIN_ORIGIN_EXT); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p, &s); PC q; q.x = 4; e.pc(c, s.pl, q); for (int k = 0; k < 2; k++) { half(c, k); vkCmdSetTessellationDomainOriginEXT(c, k ? VK_TESSELLATION_DOMAIN_ORIGIN_LOWER_LEFT : VK_TESSELLATION_DOMAIN_ORIGIN_UPPER_LEFT); vkCmdDraw(c, 4, 1, 0, 0); } e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); bool a = (q[at(16, 32)] & 0xffffff) != 0, b = (q[at(48, 32)] & 0xffffff) != 0; e.expect(a != b, a ? "both origins gave a front face" : "both origins gave a back face"); };
}});
T.push_back({11, "dynamic_feedback_loop", "DYNAMIC FEEDBACK LOOPS", {"attachmentFeedbackLoopDynamicState", "attachmentFeedbackLoopLayout"}, {}, [](Env& e) {
    constexpr auto F = VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT; auto i = e.img({.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_ATTACHMENT_FEEDBACK_LOOP_BIT_EXT}); e.show(i); auto w = tx(0, i, e.sampler()); w.img.imageLayout = F; auto s = e.set({w});
    GP h("quad.vert", "selfread.frag", s.pl); h.dyn.push_back(VK_DYNAMIC_STATE_ATTACHMENT_FEEDBACK_LOOP_ENABLE_EXT); auto p = e.gfx(h);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i, {0, 0, 1, 1}); e.end(c); Env::bar(c); Env::trans(c, i, G, F); VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; a.imageView = i.v; a.imageLayout = F; a.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; VkRenderingInfo r{VK_STRUCTURE_TYPE_RENDERING_INFO}; r.renderArea = {{}, {64, 64}}; r.layerCount = 1; r.colorAttachmentCount = 1; r.pColorAttachments = &a; vkCmdBeginRendering(c, &r); Env::viewport(c, 64, 64); e.bind(c, p, &s); vkCmdSetAttachmentFeedbackLoopEnableEXT(c, VK_IMAGE_ASPECT_COLOR_BIT); drawQuad(e, c, s.pl, quad(-1, -1, 1, 0, WHITE)); e.end(c); Env::trans(c, i, F, G); };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(32, 10)], iGREEN, "blue read back and rotated"); e.near(q[at(32, 50)], iBLUE, "untouched"); };
}});
T.push_back({11, "patch_restart", "PRIMITIVE RESTART FOR PATCHES", {"primitiveTopologyPatchListRestart", "tessellationShader"}, {}, [](Env& e) {   // the marker drops an unfinished patch
    auto i = e.target(); auto s = e.set({sb(0, e.buf(16))}); GP g; tess(e, g, s); g.restart = 1; auto p = e.gfx(g); auto ib = e.bufv(std::vector<uint32_t>{0, 1, ~0u, 0, 1, 2, 3});
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p, &s); PC q; q.x = 4; e.pc(c, s.pl, q); vkCmdBindIndexBuffer(c, ib.b, 0, VK_INDEX_TYPE_UINT32); vkCmdDrawIndexed(c, 7, 1, 0, 0, 0); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); for (int x : {8, 32, 56}) e.expect((q[at(x, 32)] & 0xffffff) != 0, strf("the patch is missing at x = %d", x)); e.near(q[at(8, 62)], iBLACK, "below the patch"); };
}});
// ---- depth, samples, fragments ----
T.push_back({11, "depth_clamp_zero_one", "DEPTH CLAMPED TO 0 AND 1", {"depthClampZeroOne"}, {}, [](Env& e) {   // the shader writes 3 on the left and -2 on the right
    auto i = e.target(), d = e.img({.f = VK_FORMAT_D32_SFLOAT}); auto l = e.layout(); GP g("quad.vert", "outdepth.frag", l); g.df = d.d.f; g.ds.depthTestEnable = g.ds.depthWriteEnable = 1; g.ds.depthCompareOp = VK_COMPARE_OP_ALWAYS; auto p = e.gfx(g); auto out = e.buf(16384);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i, {0, 0, 0, 1}, &d, .5f); e.bind(c, p); drawQuad(e, c, l, quad(-1, -1, 0, 1, GREEN, .75f)); drawQuad(e, c, l, quad(0, -1, 1, 1, GREEN, .25f)); e.end(c); Env::bar(c); VkBufferImageCopy r{0, 0, 0, {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 0, 1}, {}, {64, 64, 1}}; vkCmdCopyImageToBuffer(c, d.i, G, out.b, 1, &r); };
    e.check = [=, &e] { auto v = e.data<float>(out); e.expect(v[at(10, 32)] == 1, strf("3 was stored as %g, expected 1", v[at(10, 32)])); e.expect(v[at(50, 32)] == 0, strf("-2 was stored as %g, expected 0", v[at(50, 32)])); };
}});
T.push_back({11, "post_depth_coverage", "SAMPLE MASK AFTER THE DEPTH TEST", {"VK_EXT_post_depth_coverage", "fragmentStoresAndAtomics"}, {}, [](Env& e) {   // half the samples of column 32 fail the depth test
    auto m = e.img({.s = VK_SAMPLE_COUNT_4_BIT}), d = e.img({.f = VK_FORMAT_D32_SFLOAT, .s = VK_SAMPLE_COUNT_4_BIT}); auto out = e.out(); auto i = e.img(); auto s = e.set({sb(0, out)}); VkPipeline p[2];
    for (int k = 0; k < 2; k++) { GP g(k ? "fs.vert" : "quad.vert", k ? "postdepth.frag" : "color.frag", s.pl); g.df = d.d.f; g.ds.depthTestEnable = 1; g.ds.depthWriteEnable = !k; g.ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL; g.ms.rasterizationSamples = VK_SAMPLE_COUNT_4_BIT; p[k] = e.gfx(g); }
    e.frame = [=, &e](VkCommandBuffer c, float) { vkCmdFillBuffer(c, out.b, 0, VK_WHOLE_SIZE, 0); Env::bar(c); e.begin(c, m, {0, 0, 0, 1}, &d, 0, 0, &i); e.bind(c, p[0], &s); drawQuad(e, c, s.pl, quad(-1, -1, 1 / 64.f, 1, RED, .5f)); e.bind(c, p[1], &s); vkCmdDraw(c, 3, 1, 0, 0); e.end(c); };
    e.check = [=, &e] { e.grid(out, [](uint32_t k) { uint32_t x = k & 63; return x < 32 ? 0u : x == 32 ? 2u : 4u; }, "samples that passed the depth test"); auto q = e.px(i); for (int y : {4, 28, 36, 60}) e.near(q[at(32, y)], {255, 128, 128, 255}, "colour of the half-covered column"); };
}});
T.push_back({11, "sample_interlock", "SAMPLE INTERLOCK", {"fragmentShaderSampleInterlock", "fragmentStoresAndAtomics"}, {}, [](Env& e) {
    auto i = e.img(); auto out = e.out(); auto s = e.set({sb(0, out)}); GP g("ilock.vert", "ilocksample.frag", s.pl); g.blend[0].colorWriteMask = 0; auto p = e.gfx(g); e.frame = [=, &e](VkCommandBuffer c, float) { vkCmdFillBuffer(c, out.b, 0, VK_WHOLE_SIZE, 1); Env::bar(c); e.begin(c, i); e.bind(c, p, &s); vkCmdDraw(c, 3, 16, 0, 0); e.end(c); };
    e.check = [=, &e] { uint32_t v = 1; for (uint32_t k = 0; k < 16; k++) v = v * 3 + k; e.grid(out, [=](uint32_t) { return v; }, "ordered read-modify-write"); };
}});
T.push_back({11, "legacy_dithering", "LEGACY DITHERING", {"legacyDithering", "api:1.4"}, {}, [](Env& e) {   // the pattern is up to the driver, but a pixel may only move to one of the two nearest values
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "color.frag", l); VkPipelineCreateFlags2CreateInfo f{VK_STRUCTURE_TYPE_PIPELINE_CREATE_FLAGS_2_CREATE_INFO, nullptr, VK_PIPELINE_CREATE_2_ENABLE_LEGACY_DITHERING_BIT_EXT}; g.next = &f; auto p = e.gfx(g); e.rflags = VK_RENDERING_ENABLE_LEGACY_DITHERING_BIT_EXT; float v = 127.5f / 255;
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p); drawQuad(e, c, l, quad(-1, -1, 1, 1, {v, 0, 1, 1})); e.end(c); };
    e.check = [=, &e] { auto q = e.px(i); for (uint32_t k = 0; k < 4096; k++) { uint32_t r = q[k] & 255; e.expect(r == 127 || r == 128, strf("pixel %u is %u, expected 127 or 128", k, r)); } };
}});
// ---- textures and buffers ----
T.push_back({11, "border_color_swizzle", "BORDER COLORS WITH SWIZZLE", {"borderColorSwizzle", "customBorderColors"}, {}, [](Env& e) {
    const VkComponentMapping bgra{VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_A}; auto i = e.target(), t = e.img({.w = 1, .h = 1}); uint32_t w = rgba(255, 0, 0); e.upload(t, &w, 4); Img v = t; v.v = e.viewOf(t, VK_IMAGE_VIEW_TYPE_2D, t.range(), VK_FORMAT_R8G8B8A8_UNORM, bgra);
    VkSamplerBorderColorComponentMappingCreateInfoEXT sw{VK_STRUCTURE_TYPE_SAMPLER_BORDER_COLOR_COMPONENT_MAPPING_CREATE_INFO_EXT, nullptr, bgra, VK_FALSE}; VkSamplerCustomBorderColorCreateInfoEXT bc{VK_STRUCTURE_TYPE_SAMPLER_CUSTOM_BORDER_COLOR_CREATE_INFO_EXT, &sw, {{.2f, .6f, 1, 1}}, VK_FORMAT_R8G8B8A8_UNORM};
    auto s = e.set({tx(0, v, e.sampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, [&](auto& x) { x.pNext = &bc; x.borderColor = VK_BORDER_COLOR_FLOAT_CUSTOM_EXT; }))}); GP g("quad.vert", "tex.frag", s.pl); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p, &s); auto q = quad(-1, -1, 1, 1, WHITE); q.x = 2; q.y = -.5f; drawQuad(e, c, s.pl, q); e.end(c); }; e.check = [=, &e] { auto q = e.px(i); e.near(q[at(32, 32)], iBLUE, "texel with red and blue exchanged"); e.near(q[at(4, 4)], {255, 153, 51, 255}, "border with red and blue exchanged"); };
}});
T.push_back({11, "border_color_no_format", "BORDER COLORS WITHOUT FORMAT", {"customBorderColorWithoutFormat", "customBorderColors"}, {}, [](Env& e) {
    auto i = e.target(), t = e.img({.w = 1, .h = 1}); uint32_t w = ~0u; e.upload(t, &w, 4); VkSamplerCustomBorderColorCreateInfoEXT bc{VK_STRUCTURE_TYPE_SAMPLER_CUSTOM_BORDER_COLOR_CREATE_INFO_EXT, nullptr, {{.2f, .6f, 1, 1}}, VK_FORMAT_UNDEFINED};
    auto s = e.set({tx(0, t, e.sampler(VK_FILTER_NEAREST, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, [&](auto& x) { x.pNext = &bc; x.borderColor = VK_BORDER_COLOR_FLOAT_CUSTOM_EXT; }))}); GP g("quad.vert", "tex.frag", s.pl); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p, &s); auto q = quad(-1, -1, 1, 1, WHITE); q.x = 2; q.y = -.5f; drawQuad(e, c, s.pl, q); e.end(c); }; e.check = [=, &e] { auto q = e.px(i); e.near(q[at(4, 4)], {51, 153, 255, 255}, "border"); e.near(q[at(32, 32)], iWHITE, "texel"); };
}});
T.push_back({11, "ycbcr_arrays", "YCBCR IMAGE ARRAYS", {"ycbcrImageArrays", "samplerYcbcrConversion"}, {}, [](Env& e) { ycbcr(e, VK_FORMAT_G8_B8R8_2PLANE_420_UNORM, 32, 2); }});
T.push_back({11, "ycbcr_444", "TWO-PLANE 4:4:4 IMAGES", {"ycbcr2plane444Formats", "samplerYcbcrConversion"}, {}, [](Env& e) { ycbcr(e, VK_FORMAT_G8_B8R8_2PLANE_444_UNORM, 64, 1); }});
T.push_back({11, "texel_buffer_offset", "TEXEL BUFFER OFFSETS", {"texelBufferAlignment"}, {}, [](Env& e) {   // the smallest offset the driver allows
    auto a = e.vk.propsOf<VkPhysicalDeviceTexelBufferAlignmentProperties>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TEXEL_BUFFER_ALIGNMENT_PROPERTIES); VkDeviceSize o = std::max<VkDeviceSize>(4, a.uniformTexelBufferOffsetSingleTexelAlignment ? 4 : a.uniformTexelBufferOffsetAlignmentBytes);
    std::vector<uint32_t> v(o / 4, 0xdeadu); for (auto x : pattern()) v.push_back(x); auto b = e.bufv(v, VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT); VkBufferViewCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, nullptr, 0, b.b, VK_FORMAT_R32_UINT, o, 16384}; VkBufferView w; VK(vkCreateBufferView(e.dev, &ci, nullptr, &w)); e.defer([d = e.dev, w] { vkDestroyBufferView(d, w, nullptr); });
    Write t{1, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER}; t.tex = w; auto out = e.out(); auto cs = e.cs("texelbuf.comp", {sb(0, out), t}); e.frame = [=, &e](VkCommandBuffer c, float) { e.go(c, cs, 64); }; e.check = [=, &e] { e.grid(out, pat, "texels behind the offset"); };
}});
T.push_back({11, "vertex_unaligned", "UNALIGNED VERTEX DATA", {"legacyVertexAttributes", "vertexInputDynamicState"}, {}, [](Env& e) {   // 13-byte vertices that start at an odd address
    auto i = e.target(); auto l = e.layout(); GP g("vin.vert", "vcol.frag", l); g.dyn.push_back(VK_DYNAMIC_STATE_VERTEX_INPUT_EXT); auto p = e.gfx(g); std::vector<uint8_t> v(80); float q[6][2] = {{-1, -1}, {0, -1}, {0, 1}, {-1, -1}, {0, 1}, {-1, 1}}; uint32_t col = rgba(0, 255, 0); for (size_t k = 0; k < 6; k++) { std::memcpy(&v[k * 13 + 1], q[k], 8); std::memcpy(&v[k * 13 + 9], &col, 4); } auto b = e.bufv(v), of = e.buf(48);
    e.frame = [=, &e](VkCommandBuffer c, float) { e.begin(c, i); e.bind(c, p); e.pc(c, l, {}); constexpr auto B = VK_STRUCTURE_TYPE_VERTEX_INPUT_BINDING_DESCRIPTION_2_EXT; constexpr auto A = VK_STRUCTURE_TYPE_VERTEX_INPUT_ATTRIBUTE_DESCRIPTION_2_EXT; VkVertexInputBindingDescription2EXT d[2] = {{B, nullptr, 0, 13, VK_VERTEX_INPUT_RATE_VERTEX, 1}, {B, nullptr, 1, 8, VK_VERTEX_INPUT_RATE_VERTEX, 1}}; VkVertexInputAttributeDescription2EXT a[3] = {{A, nullptr, 0, 0, VK_FORMAT_R32G32_SFLOAT, 1}, {A, nullptr, 1, 0, VK_FORMAT_R8G8B8A8_UNORM, 9}, {A, nullptr, 2, 1, VK_FORMAT_R32G32_SFLOAT, 0}}; vkCmdSetVertexInputEXT(c, 2, d, 3, a); VkBuffer vb[2] = {b.b, of.b}; VkDeviceSize o[2] = {}; vkCmdBindVertexBuffers(c, 0, 2, vb, o); vkCmdDraw(c, 6, 1, 0, 0); e.end(c); };
    e.check = [=, &e] { auto r = e.px(i); e.near(r[at(10, 50)], iGREEN, "inside"); e.near(r[at(20, 10)], iGREEN, "inside, other triangle"); e.near(r[at(50, 32)], iBLACK, "outside"); };
}});
T.push_back({11, "map_memory_placed", "MEMORY MAPPED AT A CHOSEN ADDRESS", {"memoryMapPlaced", "api:1.4"}, {}, [](Env& e) {
#ifdef _WIN32
    (void)e; throw SkipTest("only tested on Linux");
#else
    const size_t N = 1 << 16; auto b = e.buf(N); auto out = e.out(); vkUnmapMemory(e.dev, b.m); VkMemoryRequirements r; vkGetBufferMemoryRequirements(e.dev, b.b, &r); auto lim = e.vk.propsOf<VkPhysicalDeviceMapMemoryPlacedPropertiesEXT>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAP_MEMORY_PLACED_PROPERTIES_EXT); if (r.size % lim.minPlacedMemoryMapAlignment) throw SkipTest("the driver needs a larger alignment");
    size_t al = (size_t)std::max<VkDeviceSize>(lim.minPlacedMemoryMapAlignment, 4096), len = (size_t)r.size + al; void* area = mmap(nullptr, len, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); if (area == MAP_FAILED) throw std::runtime_error("no address space"); e.defer([=] { munmap(area, len); }); void* want = (void*)(((uintptr_t)area + al - 1) / al * al);
    VkMemoryMapPlacedInfoEXT at{VK_STRUCTURE_TYPE_MEMORY_MAP_PLACED_INFO_EXT, nullptr, want}; VkMemoryMapInfo mi{VK_STRUCTURE_TYPE_MEMORY_MAP_INFO, &at, VK_MEMORY_MAP_PLACED_BIT_EXT, b.m, 0, VK_WHOLE_SIZE}; void* got = nullptr; VK(vkMapMemory2(e.dev, &mi, &got)); std::memcpy(got, pattern().data(), 16384);
    bool keep = e.vk.missing("memoryUnmapReserve").empty(); VkMemoryUnmapInfo ui{VK_STRUCTURE_TYPE_MEMORY_UNMAP_INFO, nullptr, keep ? (VkMemoryUnmapFlags)VK_MEMORY_UNMAP_RESERVE_BIT_EXT : 0, b.m}; VK(vkUnmapMemory2(e.dev, &ui));
    e.frame = [=](VkCommandBuffer c, float) { VkBufferCopy q{0, 0, 16384}; vkCmdCopyBuffer(c, b.b, out.b, 1, &q); }; e.check = [=, &e] { e.expect(e.obs(got == want), "mapped at another address"); e.grid(out, pat, "data written through the mapping"); };
#endif
}});
T.back().covers = {"memoryUnmapReserve"};
T.push_back({11, "conditional_inherited", "CONDITIONAL SECONDARY COMMANDS", {"inheritedConditionalRendering", "conditionalRendering"}, {}, [](Env& e) {
    auto a = e.out(), b = e.buf(16384); auto pr = e.bufv(std::vector<uint32_t>{1, 0}, VK_BUFFER_USAGE_CONDITIONAL_RENDERING_BIT_EXT); CS cs[2] = {e.cs("pat.comp", {sb(0, a)}), e.cs("pat.comp", {sb(0, b)})}; std::array<VkCommandBuffer, 2> s;
    for (int k = 0; k < 2; k++) { s[k] = e.cmd(VK_COMMAND_BUFFER_LEVEL_SECONDARY); VkCommandBufferInheritanceConditionalRenderingInfoEXT ci{VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_CONDITIONAL_RENDERING_INFO_EXT, nullptr, VK_TRUE}; VkCommandBufferInheritanceInfo in{VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO, &ci}; VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT, &in}; VK(vkBeginCommandBuffer(s[k], &bi)); e.go(s[k], cs[k], 64); VK(vkEndCommandBuffer(s[k])); }
    e.frame = [=](VkCommandBuffer c, float) { for (auto& x : {a, b}) vkCmdFillBuffer(c, x.b, 0, VK_WHOLE_SIZE, 5); Env::bar(c); for (uint32_t k = 0; k < 2; k++) { VkConditionalRenderingBeginInfoEXT ci{VK_STRUCTURE_TYPE_CONDITIONAL_RENDERING_BEGIN_INFO_EXT, nullptr, pr.b, k * 4, 0}; vkCmdBeginConditionalRenderingEXT(c, &ci); vkCmdExecuteCommands(c, 1, &s[k]); vkCmdEndConditionalRenderingEXT(c); } };
    e.check = [=, &e] { e.grid(a, pat, "condition true"); e.grid(b, [](uint32_t) { return 5u; }, "condition false"); };
}});
// ---- shaders ----
T.push_back({11, "shader_fma", "FUSED MULTIPLY-ADD", {"shaderFmaFloat32"}, {}, [](Env& e) { compute(e, "fma.spvasm", [](uint32_t i) { return i * i; }, "bits lost by rounding twice"); }});
T.push_back({11, "replicated_composites", "REPLICATED VECTORS", {"shaderReplicatedComposites"}, {}, [](Env& e) { compute(e, "replicate.spvasm", [](uint32_t i) { return i * 4 + 28; }, "sum of the repeated values"); }});
T.push_back({11, "uniform_control_flow", "SUBGROUPS STAY TOGETHER", {"shaderSubgroupUniformControlFlow"}, {}, [](Env& e) { auto s = e.vk.propsOf<VkPhysicalDeviceSubgroupProperties>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES); if (!(s.supportedOperations & VK_SUBGROUP_FEATURE_ARITHMETIC_BIT)) throw SkipTest("subgroup arithmetic missing"); compute(e, "sucf.comp", pat, "whole subgroup after the branches"); }});
T.push_back({11, "workgroup_bytes", "WORKGROUP MEMORY AS BYTES", {"workgroupMemoryExplicitLayout8BitAccess", "workgroupMemoryExplicitLayout16BitAccess", "workgroupMemoryExplicitLayout", "shaderInt8", "shaderInt16"}, {}, [](Env& e) { compute(e, "wgbytes.comp", pat, "words written, bytes and halves read"); }});
T.push_back({11, "workgroup_scalar", "PACKED WORKGROUP MEMORY", {"workgroupMemoryExplicitLayoutScalarBlockLayout", "workgroupMemoryExplicitLayout"}, {}, [](Env& e) { compute(e, "wgscalar.comp", pat, "words written, packed vec3 read"); }});
T.push_back({11, "workgroup_float_minmax", "WORKGROUP FLOAT MIN AND MAX", {"shaderSharedFloat32AtomicMinMax"}, {}, [](Env& e) { compute(e, "wgminmax.comp", [](uint32_t i) { return 53010u + i * 100000; }, "extremes of each workgroup"); }});
T.push_back({11, "device_clock", "DEVICE CLOCK", {"shaderDeviceClock"}, {}, [](Env& e) { compute(e, "devclock.comp", pat, "clock runs forward"); }});
static const auto image = [](Env& e, const char* sh, const std::function<float(uint32_t)>& want) {
    VkFormatProperties f; vkGetPhysicalDeviceFormatProperties(e.vk.pd, VK_FORMAT_R32_SFLOAT, &f); if (!(f.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_ATOMIC_BIT)) throw SkipTest("R32 float images have no atomics");
    auto i = e.img({.f = VK_FORMAT_R32_SFLOAT, .usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT}); auto out = e.out(); auto cs = e.cs(sh, {si(0, i)});
    e.frame = [=, &e](VkCommandBuffer c, float) { VkClearColorValue z{}; auto r = i.range(); vkCmdClearColorImage(c, i.i, G, &z, 1, &r); Env::bar(c); e.go(c, cs, 512); Env::bar(c); VkBufferImageCopy q{0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {}, {64, 64, 1}}; vkCmdCopyImageToBuffer(c, i.i, G, out.b, 1, &q); };
    e.check = [=, &e] { auto v = e.data<float>(out); for (uint32_t k = 0; k < 4096; k++) e.expect(v[k] == want(k), strf("texel %u is %g, expected %g", k, v[k], want(k))); };
};
T.push_back({11, "image_float_add", "FLOAT ADD ON IMAGES", {"shaderImageFloat32AtomicAdd", "shaderImageFloat32Atomics"}, {}, [](Env& e) { image(e, "imgadd.comp", [](uint32_t) { return 36.f; }); }});
T.push_back({11, "image_float_minmax", "FLOAT MIN AND MAX ON IMAGES", {"shaderImageFloat32AtomicMinMax", "shaderImageFloat32Atomics"}, {}, [](Env& e) { image(e, "imgmax.comp", [](uint32_t k) { return k & 1 ? -10.f : 17.f; }); }});
}
