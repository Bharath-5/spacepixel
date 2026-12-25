// Warp Gate: every shader stage, and what shaders can compute.
#include "common.h"
#include <bit>
namespace dx {
// Captures one triangle in a buffer, checks it, and draws it again from there.
static void capture(Env& e, const char* shader) {
    auto code = e.dx.code(shader); D3D11_SO_DECLARATION_ENTRY d[2] = {{0, "SV_Position", 0, 0, 4, 0}, {0, "COLOR", 0, 0, 4, 0}}; UINT stride = 32; ComPtr<ID3D11GeometryShader> gs; HR(e.dev->CreateGeometryShaderWithStreamOutput(code.data(), code.size(), d, 2, &stride, 1, D3D11_SO_NO_RASTERIZED_STREAM, nullptr, &gs));
    auto b = e.raw({96, D3D11_USAGE_DEFAULT, D3D11_BIND_STREAM_OUTPUT | D3D11_BIND_VERTEX_BUFFER, 0, 0, 0}); auto a = e.pipe("stream", ""), p = e.pipe("vin", "vcol"); a.gs = gs; e.depthState(a, [](auto& x) { x.DepthEnable = FALSE; }); auto i = e.target(); auto q = e.query(D3D11_QUERY_SO_STATISTICS);
    e.input(p, "vin", {{"POS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0}});
    e.frame = [=, &e](Ctx c, float) { UINT z = 0; e.pc(c, {}); e.bind(c, a); c->SOSetTargets(1, b.GetAddressOf(), &z); c->Begin(q.Get()); c->Draw(3, 0); c->End(q.Get()); ID3D11Buffer* none = nullptr; c->SOSetTargets(1, &none, &z); e.begin(c, i); e.bind(c, p); c->IASetVertexBuffers(0, 1, b.GetAddressOf(), &stride, &z); c->DrawAuto(); };
    e.check = [=, &e] { auto v = e.data<float>(b.Get()); const float w[24] = {-1, 1, 0, 1, 1, 0, 0, 1, 3, 1, 0, 1, 0, 1, 0, 1, -1, -3, 0, 1, 0, 0, 1, 1}; for (int k = 0; k < 24; k++) e.expect(v[(size_t)k] == w[k], strf("captured value %d is %g, expected %g", k, v[(size_t)k], w[k])); auto r = e.result<D3D11_QUERY_DATA_SO_STATISTICS>(q.Get()); e.eq(r.NumPrimitivesWritten, 1ull, "primitives written"); e.expect(e.px(i)[at(2, 2)] != uBLACK, "DrawAuto drew nothing"); };   // the offset (0,1) moves the triangle up by one half screen
}
namespace {
Buf counted(Env& e) { auto b = e.buf(16384, nullptr, 4, kSrv | kUav, 0, D3D11_BUFFER_UAV_FLAG_COUNTER); e.show(b); return b; }
ComPtr<ID3D11Buffer> counts(Env& e) { return e.plain(std::vector<uint32_t>(4, 0xdeadu), D3D11_BIND_VERTEX_BUFFER); }   // a value no test expects, to tell "not written" from "zero"
void startCount(Env& e, Ctx c, const Buf& o, const ComPtr<ID3D11ComputeShader>& s) { UINT z[4] = {}; c->ClearUnorderedAccessViewUint(o.u.Get(), z); e.pc(c, {}); c->CSSetShader(s.Get(), nullptr, 0); c->CSSetUnorderedAccessViews(0, 1, o.u.GetAddressOf(), z); }
}
DX_SUITE(4) {
T.push_back({4, "compute_ids", "COMPUTE SHADER INDICES", {}, {}, [](Env& e) { simple(e, "ids", [](uint32_t i) { uint32_t x = i & 63, y = i >> 6; return x / 8 | y / 8 << 4 | (x & 7) << 8 | (y & 7) << 12 | ((y & 7) * 8 + (x & 7)) << 16; }, "group and thread index", 8, 8); }});
T.push_back({4, "groupshared", "GROUPSHARED MEMORY", {}, {}, [](Env& e) { simple(e, "shared", [](uint32_t i) { return pat((i & ~63u) + 63 - (i & 63)); }, "values exchanged within a group"); }});
T.push_back({4, "atomics", "ATOMIC OPERATIONS", {}, {}, [](Env& e) {
    auto o = e.buf(28), seen = e.out(), init = e.bufv(std::vector<uint32_t>{0, 0, ~0u, 0, 0, ~0u, 7}); auto s = e.cs("atomics"); e.frame = [=, &e](Ctx c, float) { UINT z[4] = {}; c->ClearUnorderedAccessViewUint(seen.u.Get(), z); copy(c, o.b.Get(), init.b.Get()); e.go(c, s, {o.u.Get(), seen.u.Get()}); };
    e.check = [=, &e] { auto v = e.data<uint32_t>(o); uint32_t x = 0; for (uint32_t i = 0; i < 4096; i++) x ^= i * 2654435761u; const uint32_t w[7] = {4096, 4095, 5, ~0u, x, 0xffff0000, 9}; const char* n[7] = {"add", "max", "min", "or", "xor", "and", "compare exchange"}; for (int k = 0; k < 7; k++) e.eq(v[(size_t)k], w[k], n[k]); e.grid(seen, [](uint32_t) { return ~0u; }, "each old value returned once"); };
}});
T.push_back({4, "append_consume", "APPEND AND CONSUME BUFFERS", {}, {}, [](Env& e) {
    auto a = e.buf(16384, nullptr, 4, kSrv | kUav, 0, D3D11_BUFFER_UAV_FLAG_APPEND), o = e.out(); auto n = counts(e); auto sa = e.cs("append"), sc = e.cs("consume");
    e.frame = [=, &e](Ctx c, float) { UINT z[4] = {}; c->ClearUnorderedAccessViewUint(o.u.Get(), z); e.pc(c, {}); ID3D11UnorderedAccessView* u[2] = {a.u.Get(), o.u.Get()}; c->CSSetUnorderedAccessViews(0, 2, u, z); c->CSSetShader(sa.Get(), nullptr, 0); c->Dispatch(64, 1, 1); c->CopyStructureCount(n.Get(), 0, a.u.Get()); c->CSSetShader(sc.Get(), nullptr, 0); c->Dispatch(16, 1, 1); c->CopyStructureCount(n.Get(), 4, a.u.Get()); };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return i & 3 ? 0u : ~0u; }, "consumed values"); auto v = e.data<uint32_t>(n.Get()); e.eq(v[0], 1024u, "elements appended"); e.eq(v[1], 0u, "elements left after consuming"); };
}});
// The hidden counter of a buffer view, in the usual way and then with one unusual step each.
T.push_back({4, "uav_counter", "BUFFER COUNTERS", {}, {}, [](Env& e) {
    auto o = counted(e); auto n = counts(e); auto s = e.cs("counter"); e.frame = [=, &e](Ctx c, float) { startCount(e, c, o, s); c->Dispatch(64, 1, 1); c->CopyStructureCount(n.Get(), 0, o.u.Get()); };
    e.check = [=, &e] { e.grid(o, pat, "slots handed out"); e.eq(e.data<uint32_t>(n.Get())[0], 4096u, "counter"); };
}});
T.push_back({4, "counter_to_structured", "COUNTER TO STRUCTURED BUFFER", {}, {}, [](Env& e) {
    auto o = counted(e), n = e.buf(16); e.show(o); auto s = e.cs("counter"); e.frame = [=, &e](Ctx c, float) { startCount(e, c, o, s); c->Dispatch(64, 1, 1); c->CopyStructureCount(n.b.Get(), 4, o.u.Get()); };
    e.check = [=, &e] { e.grid(o, pat, "slots handed out"); e.eq(e.data<uint32_t>(n)[1], 4096u, "counter copied to a structured buffer"); };
}});
T.push_back({4, "counter_after_unbind", "COUNTER KEPT WHEN UNBOUND", {}, {}, [](Env& e) {
    auto o = counted(e); auto n = counts(e); auto s = e.cs("counter");
    e.frame = [=, &e](Ctx c, float) { UINT keep = ~0u; ID3D11UnorderedAccessView* none = nullptr; startCount(e, c, o, s); c->Dispatch(32, 1, 1); c->CSSetUnorderedAccessViews(0, 1, &none, &keep); c->CopyStructureCount(n.Get(), 0, o.u.Get()); c->CSSetUnorderedAccessViews(0, 1, o.u.GetAddressOf(), &keep); c->Dispatch(32, 1, 1); c->CopyStructureCount(n.Get(), 4, o.u.Get()); };
    e.check = [=, &e] { e.grid(o, pat, "slots handed out"); auto v = e.data<uint32_t>(n.Get()); e.eq(v[0], 2048u, "counter read while unbound"); e.eq(v[1], 4096u, "counter after binding again"); };
}});
T.push_back({4, "counter_bound_twice", "COUNTER BOUND TWICE", {}, {}, [](Env& e) {
    auto o = counted(e); auto n = counts(e); auto s = e.cs("counter"); e.frame = [=, &e](Ctx c, float) { UINT keep = ~0u; startCount(e, c, o, s); c->CSSetUnorderedAccessViews(0, 1, o.u.GetAddressOf(), &keep); c->Dispatch(64, 1, 1); c->CopyStructureCount(n.Get(), 0, o.u.Get()); };
    e.check = [=, &e] { e.grid(o, pat, "slots handed out"); e.eq(e.data<uint32_t>(n.Get())[0], 4096u, "counter"); };
}});
T.push_back({4, "dispatch_indirect", "INDIRECT DISPATCH", {}, {}, [](Env& e) {
    auto a = e.plain(std::vector<uint32_t>{9, 9, 9, 32, 1, 1}, D3D11_BIND_VERTEX_BUFFER, D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS); auto o = e.out(); auto s = e.cs("pat");
    e.frame = [=, &e](Ctx c, float) { UINT z[4] = {}, k = ~0u; c->ClearUnorderedAccessViewUint(o.u.Get(), z); e.pc(c, {}); c->CSSetShader(s.Get(), nullptr, 0); c->CSSetUnorderedAccessViews(0, 1, o.u.GetAddressOf(), &k); c->DispatchIndirect(a.Get(), 12); }; e.check = [=, &e] { e.grid(o, [](uint32_t i) { return i < 2048 ? pat(i) : 0; }, "32 groups from a buffer"); };
}});
T.push_back({4, "integer_math", "INTEGER MATHS", {}, {}, [](Env& e) { simple(e, "intmath", [](uint32_t i) { uint32_t x = i * 2654435761u, d = i % 97 + 1; return (x / d) ^ (x % d) * 31 ^ (uint32_t)((int32_t)x >> 5) ^ (x << (i & 31)); }, "division, remainder, shifts"); }});
T.push_back({4, "bit_counting", "BIT COUNTING", {}, {}, [](Env& e) { simple(e, "bits", [](uint32_t i) { uint32_t x = i * 2654435761u + 1; return (uint32_t)std::popcount(x) | (uint32_t)(31 - std::countl_zero(x)) << 8 | (uint32_t)std::countr_zero(x) << 16; }, "countbits, firstbithigh, firstbitlow"); }});
T.push_back({4, "bit_reverse", "BIT REVERSAL", {}, {}, [](Env& e) { simple(e, "reverse", [](uint32_t i) { uint32_t x = i * 2654435761u, r = 0; for (int k = 0; k < 32; k++) r |= (x >> k & 1) << (31 - k); return r; }, "reversebits"); }});
T.push_back({4, "half_floats", "HALF FLOAT CONVERSION", {}, {}, [](Env& e) { simple(e, "half", [](uint32_t i) { return i * 7; }, "to float and back"); }});   // 7 * 4095 stays below infinity (0x7c00)
T.push_back({4, "float_math", "FLOATING POINT ACCURACY", {}, {}, [](Env& e) {
    auto o = e.buf(16384), pic = e.out(); auto s = e.cs("math"), ps = e.cs("pat"); e.frame = [=, &e](Ctx c, float t) { e.go(c, s, {o.u.Get()}); PC p; p.a = shift(t); e.go(c, ps, {pic.u.Get()}, {}, 64, 1, 1, p); };
    e.check = [=, &e] { auto v = e.data<float>(o); const char* n[8] = {"sqrt", "rsqrt", "exp2", "log2", "sin", "cos", "mad", "divide"}; for (uint32_t i = 0; i < 4096; i++) { double x = (double)(.01f + (float)(i >> 3) * .01f), w = 0; int k = i & 7; switch (k) { case 0: w = std::sqrt(x); break; case 1: w = 1 / std::sqrt(x); break; case 2: w = std::exp2(x); break; case 3: w = std::log2(x); break; case 4: w = std::sin(x); break; case 5: w = std::cos(x); break; case 6: w = x * 3 - 1; break; default: w = x / 7; } double tol = k == 4 || k == 5 ? 1e-3 : 2e-5 * std::max(1., std::abs(w)); if (!(std::abs(v[i] - w) <= tol)) { e.expect(false, strf("%s(%g) is %.9g, expected %.9g", n[k], x, v[i], w)); break; } } };
}});
T.push_back({4, "doubles", "DOUBLE PRECISION", {"doubles"}, {}, [](Env& e) { simple(e, "double", [](uint32_t i) { double d = std::bit_cast<double>(0x3ff0000000000000ull | i); volatile double sq = d * d; auto b = std::bit_cast<uint64_t>(sq - 1); return (uint32_t)b ^ (uint32_t)(b >> 32); }, "exact 64-bit result"); }});   // rounded after each step on both sides, never fused
T.push_back({4, "geometry_shader", "GEOMETRY SHADERS", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("point", "vcol"); e.geometry(p, "expand"); p.topo = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST; e.frame = [=, &e](Ctx c, float t) { e.begin(c, i); e.bind(c, p); PC k; k.x = std::abs(sway(t)); e.pc(c, k); c->Draw(4, 0); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6, n = (y / 32) * 2 + x / 32 + 1; return x % 32 < 24 && y % 32 < 24 ? rgba(n & 1 ? 255 : 0, n & 2 ? 255 : 0, n & 4 ? 255 : 0) : uBLACK; }, "points grown to squares"); };
}, L10_0});
T.push_back({4, "layered_rendering", "RENDERING TO LAYERS", {}, {}, [](Env& e) {
    auto t = e.tex({.layers = 4}); auto i = e.target(); auto p = e.pipe("point", "vcol"); e.geometry(p, "layers"); p.topo = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST; e.frame = [=, &e](Ctx c, float) { e.begin(c, t); e.bind(c, p); e.pc(c, {}); c->Draw(1, 0); c->CopySubresourceRegion(i.r.Get(), 0, 0, 0, 0, t.r.Get(), 2, nullptr); };
    e.check = [=, &e] { for (UINT l = 0; l < 4; l++) { auto q = e.px(t, 0, l); for (int k : {0, 2000, 4095}) e.close(q[(size_t)k], {(int)l * 60, 255 - (int)l * 60, 255, 255}, strf("layer %u", l).c_str(), 1); } };
}, L10_0});
T.push_back({4, "layer_from_vs", "LAYER CHOSEN BY VERTEX SHADER", {"layer_from_vs"}, {}, [](Env& e) {
    auto t = e.tex({.layers = 4}); auto i = e.target(); auto p = e.pipe("layer", "vcol"); e.frame = [=, &e](Ctx c, float) { e.begin(c, t); e.bind(c, p); e.pc(c, {}); c->DrawInstanced(3, 4, 0, 0); c->CopySubresourceRegion(i.r.Get(), 0, 0, 0, 0, t.r.Get(), 1, nullptr); };
    e.check = [=, &e] { for (UINT l = 0; l < 4; l++) e.close(e.px(t, 0, l)[2000], {(int)l * 60, 255 - (int)l * 60, 255, 255}, strf("layer %u", l).c_str(), 1); };
}});
T.push_back({4, "stream_output", "STREAM OUTPUT", {}, {}, [](Env& e) { capture(e, "stream.gs"); }});
T.push_back({4, "stream_output_vs", "STREAM OUTPUT WITHOUT GEOMETRY SHADER", {}, {}, [](Env& e) { capture(e, "stream.vs"); }});
T.push_back({4, "tessellate_quads", "TESSELLATED QUADS", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("patch", "vcol"); e.tess(p, "quads", "quads"); p.topo = D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST; auto w = p; e.raster(w, [](auto& d) { d.FillMode = D3D11_FILL_WIREFRAME; }); e.frame = [=, &e](Ctx c, float t) { e.begin(c, i); e.bind(c, t > 0 ? w : p); e.pc(c, {}); c->Draw(4, 0); };
    e.check = [=, &e] { auto q = e.px(i); for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) e.close(q[at(x, y)], {(int)std::lround((x + .5) * 255 / 64), (int)std::lround((y + .5) * 255 / 64), 0, 255}, strf("domain location at (%d,%d)", x, y).c_str(), 2); };   // any crack between the small triangles would be black
}});
T.push_back({4, "tessellate_triangles", "TESSELLATED TRIANGLES", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("patch", "vcol"); e.tess(p, "tris", "tris"); p.topo = D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST; auto w = p; e.raster(w, [](auto& d) { d.FillMode = D3D11_FILL_WIREFRAME; }); auto q = e.query(D3D11_QUERY_PIPELINE_STATISTICS); e.frame = [=, &e](Ctx c, float t) { e.begin(c, i); e.bind(c, t > 0 ? w : p); e.pc(c, {}); c->Begin(q.Get()); c->Draw(3, 0); c->End(q.Get()); };
    e.check = [=, &e] { auto v = e.px(i); for (int y = 0; y < 62; y++) for (int x = 0; x < 62 - y; x++) { double a = (x + .5) / 64, b = (y + .5) / 64; e.close(v[at(x, y)], {(int)std::lround((1 - a - b) * 255), (int)std::lround(a * 255), (int)std::lround(b * 255), 255}, strf("barycentric at (%d,%d)", x, y).c_str(), 2); } e.close(v[at(60, 60)], {0, 0, 0, 255}, "outside"); auto r = e.result<D3D11_QUERY_DATA_PIPELINE_STATISTICS>(q.Get()); e.eq(r.CInvocations, 24ull, "triangles made from one patch"); };
}});
T.push_back({4, "pixel_uav", "PIXEL SHADER WRITES", {}, {}, [](Env& e) {
    auto i = e.tex(); auto o = e.out(); auto p = e.pipe("quad", "psuav"); e.frame = [=, &e](Ctx c, float) { UINT z[4] = {}, k = ~0u; c->ClearUnorderedAccessViewUint(o.u.Get(), z); e.begin(c, i); c->OMSetRenderTargetsAndUnorderedAccessViews(1, i.t.GetAddressOf(), nullptr, 1, 1, o.u.GetAddressOf(), &k); e.bind(c, p); quad(e, c, rect(0, 0, 64, 48, RED)); }; e.check = [=, &e] { e.grid(o, [](uint32_t k) { return k < 48 * 64 ? pat(k) : 0; }, "one value per pixel"); };
}});
T.push_back({4, "early_depth", "EARLY DEPTH TEST", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(); auto o = e.buf(16); auto p = e.pipe("quad", "color"), q = e.pipe("quad", "early"); e.depthState(p, [](auto&) {}); e.depthState(q, [](auto&) {});
    e.frame = [=, &e](Ctx c, float) { UINT n[4] = {}, k = ~0u; c->ClearUnorderedAccessViewUint(o.u.Get(), n); e.begin(c, i, BLACK, &z); e.bind(c, p); quad(e, c, rect(0, 0, 24, 64, BLUE, .2f)); c->OMSetRenderTargetsAndUnorderedAccessViews(1, i.t.GetAddressOf(), z.z.Get(), 1, 1, o.u.GetAddressOf(), &k); e.bind(c, q); quad(e, c, rect(0, 0, 64, 64, GREEN, .5f)); }; e.check = [=, &e] { e.eq(e.data<uint32_t>(o)[0], 40u * 64, "shader runs, hidden pixels excluded"); e.grid(i, [](uint32_t k) { return (k & 63) < 24 ? uBLUE : uGREEN; }, "picture"); };
}});
T.push_back({4, "derivatives", "DERIVATIVES", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("quad", "deriv"); e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); quad(e, c, rect(0, 0, 64, 64)); }; e.check = [=, &e] { auto q = e.px(i); for (int k : {0, 777, 2080, 4095}) e.close(q[(size_t)k], {128, 64, 64, 255}, "ddx, ddy, fwidth", 1); };
}, L10_0});
}
}
