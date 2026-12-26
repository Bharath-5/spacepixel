// Every shader stage, and what shaders can compute.
#include "backend/d3d12/tests/common.h"
#include <bit>
namespace d12 {
namespace {
constexpr auto kPoints = D3D_PRIMITIVE_TOPOLOGY_POINTLIST;
void shape(Env& e, Gp g, D3D12_PRIMITIVE_TOPOLOGY t, UINT n, const Tex& i, const std::function<float(float)>& x = {}) { auto p = e.gfx(g); e.frame = [=, &e](Cmd& c, float tm) { e.begin(c, i); e.bind(c, p, nullptr, t); PC k; if (x) k.x = x(tm); e.pc(c, k); c->DrawInstanced(n, 1, 0, 0); }; }
Gp tess(const char* name) { Gp g("patch", "vcol"); g.hs = g.ds = name; g.type(D3D12_PRIMITIVE_TOPOLOGY_TYPE_PATCH); return g; }
// A structured view whose hidden counter is the first value of n.
void counted(Env& e, const Set& s, UINT slot, const Buf& b, const Buf& n) { D3D12_UNORDERED_ACCESS_VIEW_DESC d{}; d.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; d.Buffer.NumElements = b.size / 4; d.Buffer.StructureByteStride = 4; e.uav(s, slot, b.get(), &d, n.get()); }
}
D12_SUITE(4) {
T.push_back({4, "compute_ids", "COMPUTE SHADER INDICES", {}, {}, [](Env& e) { simple(e, "ids", [](uint32_t i) { uint32_t x = i & 63, y = i >> 6; return x / 8 | y / 8 << 4 | (x & 7) << 8 | (y & 7) << 12 | ((y & 7) * 8 + (x & 7)) << 16; }, "group and thread index", 8, 8); }});
T.push_back({4, "groupshared", "GROUPSHARED MEMORY", {}, {}, [](Env& e) { simple(e, "shared", [](uint32_t i) { return pat((i & ~63u) + 63 - (i & 63)); }, "values exchanged within a group"); }});
T.push_back({4, "integer_math", "INTEGER MATHS", {}, {}, [](Env& e) { simple(e, "intmath", [](uint32_t i) { uint32_t x = i * 2654435761u, d = i % 97 + 1; return (x / d) ^ (x % d) * 31 ^ (uint32_t)((int32_t)x >> 5) ^ (x << (i & 31)); }, "division, remainder, shifts"); }});
T.push_back({4, "bit_counting", "BIT COUNTING", {}, {}, [](Env& e) { simple(e, "bits", [](uint32_t i) { uint32_t x = i * 2654435761u + 1; return (uint32_t)std::popcount(x) | (uint32_t)(31 - std::countl_zero(x)) << 8 | (uint32_t)std::countr_zero(x) << 16; }, "countbits, firstbithigh, firstbitlow"); }});
T.push_back({4, "bit_reverse", "BIT REVERSAL", {}, {}, [](Env& e) { simple(e, "reverse", [](uint32_t i) { uint32_t x = i * 2654435761u, r = 0; for (int k = 0; k < 32; k++) r |= (x >> k & 1) << (31 - k); return r; }, "reversebits"); }});
T.push_back({4, "half_floats", "HALF FLOAT CONVERSION", {}, {}, [](Env& e) { simple(e, "half", [](uint32_t i) { return i * 7; }, "to float and back"); }});
T.push_back({4, "doubles", "DOUBLE PRECISION", {"doubles"}, {}, [](Env& e) { simple(e, "double", [](uint32_t i) { double d = std::bit_cast<double>(0x3ff0000000000000ull | i); volatile double sq = d * d; auto b = std::bit_cast<uint64_t>(sq - 1); return (uint32_t)b ^ (uint32_t)(b >> 32); }, "exact 64-bit result"); }});
T.push_back({4, "float_math", "FLOATING POINT ACCURACY", {}, {}, [](Env& e) {
    auto o = e.buf(16384); auto s = e.set({.uav = {o}}); auto p = e.cs("math"); e.frame = [=, &e](Cmd& c, float) { c.to(o, kUavState); e.go(c, p, s); };
    e.check = [=, &e] { auto v = e.data<float>(o); const char* n[8] = {"sqrt", "rsqrt", "exp2", "log2", "sin", "cos", "mad", "divide"}; for (uint32_t i = 0; i < 4096; i++) { double x = (double)(.01f + (float)(i >> 3) * .01f), w = 0; int k = i & 7; switch (k) { case 0: w = std::sqrt(x); break; case 1: w = 1 / std::sqrt(x); break; case 2: w = std::exp2(x); break; case 3: w = std::log2(x); break; case 4: w = std::sin(x); break; case 5: w = std::cos(x); break; case 6: w = x * 3 - 1; break; default: w = x / 7; } double tol = k == 4 || k == 5 ? 1e-3 : 2e-5 * std::max(1., std::abs(w)); if (!(std::abs(v[i] - w) <= tol)) { e.expect(false, strf("%s(%g) is %.9g, expected %.9g", n[k], x, v[i], w)); break; } } };
}});
T.push_back({4, "atomics", "ATOMIC OPERATIONS", {}, {}, [](Env& e) {
    auto o = e.buf(28), seen = e.out(), init = e.bufv(std::vector<uint32_t>{0, 0, ~0u, 0, 0, ~0u, 7}), zero = e.buf(16384); auto s = e.set({.uav = {o, seen}}); auto p = e.cs("atomics"); e.frame = [=, &e](Cmd& c, float) { c.to(init, kFrom); c.to(zero, kFrom); c.to(o, kTo); c.to(seen, kTo); c->CopyResource(o.get(), init.get()); c->CopyResource(seen.get(), zero.get()); c.to(o, kUavState); c.to(seen, kUavState); e.go(c, p, s); };
    e.check = [=, &e] { auto v = e.data<uint32_t>(o); uint32_t x = 0; for (uint32_t i = 0; i < 4096; i++) x ^= i * 2654435761u; const uint32_t w[7] = {4096, 4095, 5, ~0u, x, 0xffff0000, 9}; const char* n[7] = {"add", "max", "min", "or", "xor", "and", "compare exchange"}; for (size_t k = 0; k < 7; k++) e.eq(v[k], w[k], n[k]); e.grid(seen, [](uint32_t) { return ~0u; }, "each old value returned once"); };
}});
T.push_back({4, "append_consume", "APPEND AND CONSUME BUFFERS", {}, {}, [](Env& e) {   // unlike in Direct3D 11, the program supplies the memory of the counter
    auto a = e.buf(16384), o = e.out(), n = e.buf(4), zero = e.buf(16384), got = e.buf(8); auto s1 = e.set({}), s2 = e.set({.uav = {{}, o}}); counted(e, s1, 0, a, n); counted(e, s2, 0, a, n); auto p1 = e.cs("append"), p2 = e.cs("consume");
    e.frame = [=, &e](Cmd& c, float) { c.to(zero, kFrom); c.to(n, kTo); c.to(o, kTo); c.to(got, kTo); c->CopyBufferRegion(n.get(), 0, zero.get(), 0, 4); c->CopyResource(o.get(), zero.get()); for (auto* x : {&n, &a, &o}) c.to(*x, kUavState); e.go(c, p1, s1); c.to(n, kFrom); c->CopyBufferRegion(got.get(), 0, n.get(), 0, 4); c.to(n, kUavState); c.to(a, kUavState); e.go(c, p2, s2, 16); c.to(n, kFrom); c->CopyBufferRegion(got.get(), 4, n.get(), 0, 4); };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return i & 3 ? 0u : ~0u; }, "consumed values"); auto v = e.data<uint32_t>(got); e.eq(v[0], 1024u, "elements appended"); e.eq(v[1], 0u, "elements left after consuming"); };
}});
T.push_back({4, "geometry_shader", "GEOMETRY SHADERS", {}, {}, [](Env& e) {
    auto i = e.target(); Gp g("point", "vcol"); g.gs = "expand"; g.type(D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT); shape(e, g, kPoints, 4, i, [](float t) { return std::abs(sway(t)); });
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6, n = (y / 32) * 2 + x / 32 + 1; return x % 32 < 24 && y % 32 < 24 ? rgba(n & 1 ? 255 : 0, n & 2 ? 255 : 0, n & 4 ? 255 : 0) : uBLACK; }, "points grown to squares"); };
}});
T.push_back({4, "layered_rendering", "RENDERING TO LAYERS", {}, {}, [](Env& e) {
    auto t = e.tex({.layers = 4}); Gp g("point", "vcol"); g.gs = "layers"; g.type(D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT); shape(e, g, kPoints, 1, t); e.check = [=, &e] { for (UINT l = 0; l < 4; l++) { auto q = e.px(t, 0, l); for (size_t k : {0, 2000, 4095}) e.close(q[k], {(int)l * 60, 255 - (int)l * 60, 255, 255}, strf("layer %u", l).c_str(), 1); } };
}});
T.push_back({4, "layer_from_vs", "LAYER CHOSEN BY VERTEX SHADER", {"layer_from_vs"}, {}, [](Env& e) {
    auto t = e.tex({.layers = 4}); auto p = e.gfx(Gp("layer", "vcol")); e.frame = [=, &e](Cmd& c, float) { e.begin(c, t); e.bind(c, p); e.pc(c, {}); c->DrawInstanced(3, 4, 0, 0); }; e.check = [=, &e] { for (UINT l = 0; l < 4; l++) e.close(e.px(t, 0, l)[2000], {(int)l * 60, 255 - (int)l * 60, 255, 255}, strf("layer %u", l).c_str(), 1); };
}});
T.push_back({4, "tessellate_quads", "TESSELLATED QUADS", {}, {}, [](Env& e) {
    auto i = e.target(); shape(e, tess("quads"), D3D_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST, 4, i);
    e.check = [=, &e] { auto q = e.px(i); for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) e.close(q[(size_t)at(x, y)], {(int)std::lround((x + .5) * 255 / 64), (int)std::lround((y + .5) * 255 / 64), 0, 255}, strf("domain location at (%d,%d)", x, y).c_str(), 2); };   // any crack between the small triangles would be black
}});
T.push_back({4, "tessellate_triangles", "TESSELLATED TRIANGLES", {}, {}, [](Env& e) {
    auto i = e.target(); shape(e, tess("tris"), D3D_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST, 3, i);
    e.check = [=, &e] { auto v = e.px(i); for (int y = 0; y < 62; y++) for (int x = 0; x < 62 - y; x++) { double a = (x + .5) / 64, b = (y + .5) / 64; e.close(v[(size_t)at(x, y)], {(int)std::lround((1 - a - b) * 255), (int)std::lround(a * 255), (int)std::lround(b * 255), 255}, strf("barycentric at (%d,%d)", x, y).c_str(), 2); } e.close(v[at(60, 60)], {0, 0, 0, 255}, "outside"); };
}});
T.push_back({4, "stream_output", "STREAM OUTPUT", {}, {}, [](Env& e) {   // captures one triangle, checks it and how much was written, and draws it from there
    Gp g("stream", ""); g.gs = "stream"; g.so = {{0, "SV_Position", 0, 0, 4, 0}, {0, "COLOR", 0, 0, 4, 0}}; g.strides = {32}; g.d.StreamOutput.RasterizedStream = D3D12_SO_NO_RASTERIZED_STREAM; g.d.NumRenderTargets = 0; g.d.RTVFormats[0] = DXGI_FORMAT_UNKNOWN; auto a = e.gfx(g); auto b = e.buf(96), n = e.buf(16), zero = e.buf(16); auto i = e.target();
    Gp v("vin", "vcol"); v.il = {{"POS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}}; auto p = e.gfx(v);
    e.frame = [=, &e](Cmd& c, float) { c.to(zero, kFrom); c.to(n, kTo); c->CopyResource(n.get(), zero.get()); c.to(n, D3D12_RESOURCE_STATE_STREAM_OUT); c.to(b, D3D12_RESOURCE_STATE_STREAM_OUT); e.bind(c, a); e.pc(c, {}); D3D12_STREAM_OUTPUT_BUFFER_VIEW s{b.va(), 96, n.va()}, none{}; c->SOSetTargets(0, 1, &s); c->DrawInstanced(3, 1, 0, 0); c->SOSetTargets(0, 1, &none);
        c.to(b, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER); e.begin(c, i); e.bind(c, p); e.pc(c, {}); D3D12_VERTEX_BUFFER_VIEW x{b.va(), 96, 32}; c->IASetVertexBuffers(0, 1, &x); c->DrawInstanced(3, 1, 0, 0); };
    e.check = [=, &e] { auto f = e.data<float>(b); const float w[24] = {-1, 1, 0, 1, 1, 0, 0, 1, 3, 1, 0, 1, 0, 1, 0, 1, -1, -3, 0, 1, 0, 0, 1, 1}; std::string all; for (float x : f) all += strf(" %g", x); for (size_t k = 0; k < 24; k++) e.expect(f[k] == w[k], strf("captured value %zu is %g, expected %g; all:%s; %u bytes written", k, f[k], w[k], all.c_str(), e.data<uint32_t>(n)[0])); e.eq(e.data<uint32_t>(n)[0], 96u, "bytes written"); e.expect(e.px(i)[at(2, 2)] != uBLACK, "the captured triangle was not drawn"); };
}});
T.push_back({4, "pixel_uav", "PIXEL SHADER WRITES", {}, {}, [](Env& e) {
    auto i = e.tex(); auto o = e.out(), zero = e.buf(16384); auto p = e.gfx(Gp("quad", "psuav")); auto s = e.set({.uav = {{}, o}}); e.frame = [=, &e](Cmd& c, float) { c.to(zero, kFrom); c.to(o, kTo); c->CopyResource(o.get(), zero.get()); c.to(o, kUavState); e.begin(c, i); e.bind(c, p, &s); quad(e, c, rect(0, 0, 64, 48, RED)); }; e.check = [=, &e] { e.grid(o, [](uint32_t k) { return k < 48 * 64 ? pat(k) : 0; }, "one value per pixel"); };
}});
T.push_back({4, "early_depth", "EARLY DEPTH TEST", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(); auto o = e.buf(16), zero = e.buf(16); Gp a("quad", "color"), b("quad", "early"); a.depth(); b.depth(); auto p = e.gfx(a), q = e.gfx(b); auto s = e.set({.uav = {{}, o}});
    e.frame = [=, &e](Cmd& c, float) { c.to(zero, kFrom); c.to(o, kTo); c->CopyResource(o.get(), zero.get()); c.to(o, kUavState); e.begin(c, i, BLACK, &z); e.bind(c, p, &s); quad(e, c, rect(0, 0, 24, 64, BLUE, .2f)); c->SetPipelineState(q.Get()); quad(e, c, rect(0, 0, 64, 64, GREEN, .5f)); }; e.check = [=, &e] { e.eq(e.data<uint32_t>(o)[0], 40u * 64, "shader runs, hidden pixels excluded"); e.grid(i, [](uint32_t k) { return (k & 63) < 24 ? uBLUE : uGREEN; }, "picture"); };
}});
T.push_back({4, "derivatives", "DERIVATIVES", {}, {}, [](Env& e) { auto i = e.target(); auto p = e.gfx(Gp("quad", "deriv")); e.frame = [=, &e](Cmd& c, float) { e.begin(c, i); e.bind(c, p); quad(e, c, rect(0, 0, 64, 64)); }; e.check = [=, &e] { auto q = e.px(i); for (size_t k : {0, 777, 2080, 4095}) e.close(q[k], {128, 64, 64, 255}, "ddx, ddy, fwidth", 1); }; }});
}
}
