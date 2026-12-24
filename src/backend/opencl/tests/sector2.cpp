#include "common.h"
namespace ocl {
static void near(Env& e, uint32_t g, std::array<int, 4> w, const char* what, int tol = 3) { int c[4]; bool ok = true; for (int k = 0; k < 4; k++) { c[k] = g >> 8 * k & 255; ok &= std::abs(c[k] - w[(size_t)k]) <= tol; } e.expect(ok, strf("%s: got rgba(%d,%d,%d,%d), expected (%d,%d,%d,%d)", what, c[0], c[1], c[2], c[3], w[0], w[1], w[2], w[3])); }
static void needFormat(Env& e, cl_image_format f, cl_mem_object_type t, cl_mem_flags fl) { cl_uint n = 0; CL(clGetSupportedImageFormats(e.cl.ctx, fl, t, 0, nullptr, &n)); std::vector<cl_image_format> v(n); CL(clGetSupportedImageFormats(e.cl.ctx, fl, t, n, v.data(), nullptr)); for (auto& x : v) if (x.image_channel_order == f.image_channel_order && x.image_channel_data_type == f.image_channel_data_type) return; throw SkipTest("image format not supported"); }
static constexpr cl_image_format R32{CL_R, CL_UNSIGNED_INT32}, RGBA8{CL_RGBA, CL_UNORM_INT8};
static void pixels(Env& e, const Img& i, const std::function<uint32_t(uint32_t)>& want, const char* what) { auto v = e.px(i); for (uint32_t k = 0; k < v.size(); k++) if (v[k] != want(k)) return e.expect(false, strf("%s: pixel %u is 0x%08x, expected 0x%08x", what, k, v[k], want(k))); }
// Reads 4096 values from an image of any shape.
static void reads(Env& e, const char* kernel, cl_image_desc d, cl_mem_object_type t) { needFormat(e, R32, t, CL_MEM_READ_ONLY); d.image_type = t; auto v = pattern(); auto i = e.img(R32, d, v.data(), CL_MEM_READ_ONLY); auto out = e.out(); auto k = e.args(e.kernel(kernel), out, i); e.frame = [=, &e](float) { e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, pat, "values read from the image"); }; }

OCL_SUITE(2) {
T.push_back({2, "image_write", "WRITING 2D IMAGES", {"images"}, {"__opencl_c_images"}, [](Env& e) { auto i = e.img(64, 64); e.show(i); auto k = e.kernel("img_write"); e.frame = [=, &e](float t) { e.go(e.args(k, i, shift(t)), {64, 64}); }; e.check = [=, &e] { pixels(e, i, pat, "written image"); }; }});
T.push_back({2, "image_sampling", "IMAGE SAMPLERS", {"images"}, {}, [](Env& e) {
    uint32_t v[2] = {0xff0000ff, 0xffff0000}; auto i = e.img(2, 1, RGBA8, v, CL_MEM_READ_ONLY); auto out = e.out(); auto k = e.args(e.kernel("img_sample"), out, i, e.sampler(true, CL_ADDRESS_CLAMP_TO_EDGE, CL_FILTER_LINEAR), e.sampler(true, CL_ADDRESS_REPEAT, CL_FILTER_NEAREST)); e.frame = [=, &e](float) { e.go(k, {4096}); };
    e.check = [=, &e] { auto q = e.data<uint32_t>(out); near(e, q[5 * 64 + 2], {255, 0, 0, 255}, "clamped edge"); near(e, q[5 * 64 + 32], {124, 0, 131, 255}, "linear filter", 4); near(e, q[40 * 64 + 20], {0, 0, 255, 255}, "nearest"); near(e, q[40 * 64 + 40], {255, 0, 0, 255}, "repeated"); };
}});
T.push_back({2, "image_1d", "1D IMAGES", {"images"}, {}, [](Env& e) { cl_image_desc d{}; d.image_width = 4096; reads(e, "img_1d", d, CL_MEM_OBJECT_IMAGE1D); }});
T.push_back({2, "image_1d_buffer", "1D IMAGES FROM BUFFERS", {"images"}, {}, [](Env& e) {
    needFormat(e, R32, CL_MEM_OBJECT_IMAGE1D_BUFFER, CL_MEM_READ_ONLY); auto b = e.bufv(pattern()), out = e.out(); cl_image_desc d{}; d.image_type = CL_MEM_OBJECT_IMAGE1D_BUFFER; d.image_width = 4096; d.buffer = b.m; auto i = e.img(R32, d, nullptr, CL_MEM_READ_ONLY); auto k = e.args(e.kernel("img_1d_buffer"), out, i); e.frame = [=, &e](float) { e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, pat, "buffer read as an image"); };
}});
T.push_back({2, "image_3d", "3D IMAGES", {"images"}, {}, [](Env& e) { cl_image_desc d{}; d.image_width = d.image_height = d.image_depth = 16; reads(e, "img_3d", d, CL_MEM_OBJECT_IMAGE3D); }});
T.push_back({2, "image_3d_write", "WRITING 3D IMAGES", {"images", "cl_khr_3d_image_writes"}, {"__opencl_c_3d_image_writes"}, [](Env& e) {
    needFormat(e, R32, CL_MEM_OBJECT_IMAGE3D, CL_MEM_WRITE_ONLY); cl_image_desc d{}; d.image_type = CL_MEM_OBJECT_IMAGE3D; d.image_width = d.image_height = d.image_depth = 16; auto i = e.img(R32, d); auto out = e.out(); auto k = e.args(e.kernel("img_3d_write"), i); e.frame = [=, &e](float) { e.go(k, {16, 16, 16}); size_t o[3] = {}, r[3] = {16, 16, 16}; CL(clEnqueueCopyImageToBuffer(e.q, i.m, out.m, o, r, 0, 0, nullptr, nullptr)); }; e.check = [=, &e] { e.grid(out, pat, "written volume"); };
}});
T.push_back({2, "image_array", "IMAGE ARRAYS", {"images"}, {}, [](Env& e) { cl_image_desc d{}; d.image_width = 64; d.image_height = 8; d.image_array_size = 8; reads(e, "img_array", d, CL_MEM_OBJECT_IMAGE2D_ARRAY); }});
T.push_back({2, "image_fill", "IMAGE FILLS", {"images"}, {}, [](Env& e) {
    auto i = e.img(64, 64); e.show(i); e.frame = [=, &e](float) { cl_float4 a{{1, 0, 0, 1}}, b{{0, 1, 0, 1}}; size_t o[3] = {}, r[3] = {64, 64, 1}, o2[3] = {16, 8, 0}, r2[3] = {32, 48, 1}; CL(clEnqueueFillImage(e.q, i.m, &a, o, r, 0, nullptr, nullptr)); CL(clEnqueueFillImage(e.q, i.m, &b, o2, r2, 0, nullptr, nullptr)); };
    e.check = [=, &e] { pixels(e, i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6; return x >= 16 && x < 48 && y >= 8 && y < 56 ? 0xff00ff00u : 0xff0000ffu; }, "filled regions"); };
}});
T.push_back({2, "image_copy", "IMAGE COPIES", {"images"}, {}, [](Env& e) {
    auto src = e.bufv(pattern()), out = e.out(); auto a = e.img(64, 64), b = e.img(64, 64); e.frame = [=, &e](float) { size_t o[3] = {}, r[3] = {64, 64, 1}, top[3] = {}, mid[3] = {0, 32, 0}, h[3] = {64, 32, 1}; CL(clEnqueueCopyBufferToImage(e.q, src.m, a.m, 0, o, r, 0, nullptr, nullptr)); CL(clEnqueueCopyImage(e.q, a.m, b.m, top, mid, h, 0, nullptr, nullptr)); CL(clEnqueueCopyImage(e.q, a.m, b.m, mid, top, h, 0, nullptr, nullptr)); CL(clEnqueueCopyImageToBuffer(e.q, b.m, out.m, o, r, 0, 0, nullptr, nullptr)); };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return pat(i ^ 2048); }, "halves exchanged through two images"); };
}});
T.push_back({2, "image_map", "MAPPED IMAGES", {"images"}, {}, [](Env& e) {
    auto i = e.img(64, 64); e.show(i); e.frame = [=, &e](float t) { size_t o[3] = {}, r[3] = {64, 64, 1}, pitch = 0; auto ev = e.event(); auto* p = (char*)mk([&](cl_int* c) { return clEnqueueMapImage(e.q, i.m, CL_FALSE, CL_MAP_WRITE, o, r, &pitch, nullptr, 0, nullptr, ev, c); }); CL(clFlush(e.q)); e.cl.wait(*ev); for (uint32_t k = 0; k < 4096; k++) { uint32_t v = pat((k + shift(t) * 64) & 4095); std::memcpy(p + (k >> 6) * pitch + (k & 63) * 4, &v, 4); } CL(clEnqueueUnmapMemObject(e.q, i.m, p, 0, nullptr, nullptr)); }; e.check = [=, &e] { pixels(e, i, pat, "image written through the mapping"); };
}});
T.push_back({2, "image_formats", "IMAGE FORMATS", {"images"}, {}, [](Env& e) {   // the same colour written and read back in several formats
    static const std::pair<cl_image_format, const char*> F[] = {{{CL_RGBA, CL_UNORM_INT8}, "8-bit"}, {{CL_RGBA, CL_UNORM_INT16}, "16-bit"}, {{CL_RGBA, CL_HALF_FLOAT}, "half float"}, {{CL_RGBA, CL_FLOAT}, "float"}}; auto w = e.kernel("img_format_write"), r = e.kernel("img_format_read"); std::vector<Img> im; std::vector<Buf> b; for (auto& f : F) { im.push_back(e.img(8, 8, f.first)); b.push_back(e.buf(1024)); }
    e.frame = [=, &e](float) { for (size_t k = 0; k < im.size(); k++) { e.go(e.args(w, im[k]), {8, 8}); e.go(e.args(r, b[k], im[k]), {64}); } }; e.check = [=, &e] { for (size_t k = 0; k < b.size(); k++) { auto v = e.data<float>(b[k]); for (size_t j = 0; j < 256; j++) { float want = .25f * (float)(j % 4 + 1); if (!(std::abs(v[j] - want) < .003f)) return e.expect(false, strf("%s: channel %zu is %g, expected %g", F[k].second, j % 4, v[j], want)); } } };
}});
T.push_back({2, "image_read_write", "READ-WRITE IMAGES", {"images", "__opencl_c_read_write_images"}, {}, [](Env& e) {
    auto i = e.img(64, 64); e.show(i); auto a = e.args(e.kernel("img_write"), i, 0u), k = e.args(e.kernel("img_rw"), i); e.frame = [=, &e](float) { e.go(a, {64, 64}); e.go(k, {64, 64}); }; e.check = [=, &e] { pixels(e, i, [](uint32_t j) { uint32_t p = pat(j); return (p & 0xff00ff00) | (p & 255) << 16 | (p >> 16 & 255); }, "red and blue exchanged in place"); };
}});
T.push_back({2, "image_from_buffer", "2D IMAGES FROM BUFFERS", {"images", "cl_khr_image2d_from_buffer"}, {}, [](Env& e) {
    size_t align = std::max(e.cl.info<cl_uint>(CL_DEVICE_IMAGE_PITCH_ALIGNMENT), 1u), pitch = (65 + align - 1) / align * align;   // in pixels; always longer than the 64 used
    auto b = e.buf(pitch * 64 * 4); cl_image_desc d{}; d.image_type = CL_MEM_OBJECT_IMAGE2D; d.image_width = d.image_height = 64; d.image_row_pitch = pitch * 4; d.buffer = b.m; auto i = e.img(RGBA8, d); e.show(i); auto k = e.args(e.kernel("img_write"), i, 0u); e.frame = [=, &e](float) { e.go(k, {64, 64}); };
    e.check = [=, &e] { auto v = e.data<uint32_t>(b); for (uint32_t y = 0; y < 64; y++) for (uint32_t x = 0; x < 64; x++) e.eq(v[y * pitch + x], pat(y * 64 + x), "image write seen in the buffer"); };
}});
T.push_back({2, "depth_image", "DEPTH IMAGES", {"images", "cl_khr_depth_images"}, {}, [](Env& e) {
    cl_image_format f{CL_DEPTH, CL_FLOAT}; needFormat(e, f, CL_MEM_OBJECT_IMAGE2D, CL_MEM_READ_ONLY); std::vector<float> v(4096); for (size_t i = 0; i < 4096; i++) v[i] = (float)i / 4096; auto i = e.img(64, 64, f, v.data(), CL_MEM_READ_ONLY); auto out = e.out(); auto k = e.args(e.kernel("img_depth"), out, i); e.frame = [=, &e](float) { e.go(k, {4096}); }; e.check = [=, &e] { e.grid(out, [](uint32_t j) { return j; }, "depth values"); };
}});
}
}
