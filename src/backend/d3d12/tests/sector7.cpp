// Shader model 6: wave operations, 64 and 16-bit types, and descriptors picked by index. The shaders are in hlsl6, compiled at build time.
#include "backend/d3d12/tests/common.h"
#include <bit>
namespace d12 {
namespace {
constexpr uint32_t mix(uint32_t x) { return x * 2654435761u ^ x >> 7; }   // as in sm6.hlsl
constexpr uint32_t byteOf(uint32_t x, int k) { return x >> (8 * k) & 255; }
uint32_t bytes(const std::function<uint32_t(int)>& f) { uint32_t r = 0; for (int k = 0; k < 4; k++) r |= (f(k) & 255) << (8 * k); return r; }
ComPtr<ID3D12RootSignature> root(Env& e, std::initializer_list<D3D12_ROOT_PARAMETER> p, D3D12_ROOT_SIGNATURE_FLAGS f = D3D12_ROOT_SIGNATURE_FLAG_NONE) { return e.dx.rootSignature({(UINT)p.size(), p.begin(), 0, nullptr, f}); }
D3D12_ROOT_PARAMETER constants() { D3D12_ROOT_PARAMETER p{}; p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p.Constants = {0, 0, sizeof(PC) / 4}; return p; }
std::vector<Res> eight(Env& e) { std::vector<Res> v; for (uint32_t k = 0; k < 8; k++) { auto p = pattern(); for (auto& x : p) x += k; v.push_back(e.bufv(p)); } return v; }
// One triangle whose corners have w = 1, 2 and 3. mode 0 shows the weights, 1 the attribute of a corner (a different one in each third of the picture), 4 the weighted sum.
using Corners = std::array<std::array<double, 2>, 3>;
constexpr Corners kInside{{{-.9, -.8}, {.1, .9}, {.8, -.7}}}, kBeyond{{{-1, -1}, {-1, 7}, {7, -1}}};
void bary(Env& e, Corners k, uint32_t mode, const char* what) {
    auto i = e.target(); auto p = e.gfx(Gp("bary", "bary")); PC c0; for (int n = 0; n < 4; n++) c0.p[n] = (float)k[(size_t)n / 2][(size_t)n % 2]; c0.v[0] = (float)k[2][0]; c0.v[1] = (float)k[2][1];
    e.frame = [=, &e](Cmd& c, float) { e.begin(c, i); e.bind(c, p); for (uint32_t n = 0; n < (mode == 1 ? 3u : 1u); n++) { PC q = c0; q.a = mode + n; if (mode == 1) { D3D12_RECT r{(LONG)n * 22, 0, (LONG)n * 22 + 22, 64}; c->RSSetScissorRects(1, &r); } e.pc(c, q); c->DrawInstanced(3, 1, 0, 0); } };
    e.check = [=, &e] {
        auto v = e.px(i); auto cross = [](std::array<double, 2> a, std::array<double, 2> b, double x, double y) { return (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]); }; auto attr = [](int n, int ch) { return (n == ch ? .5 : 0) + (ch + 1) * .1 * n; };
        for (int q = 0; q < 4096; q++) {
            double x = ((q & 63) + .5) / 32 - 1, y = 1 - ((q >> 6) + .5) / 32, l[3], s = 0, area = cross(k[0], k[1], k[2][0], k[2][1]); bool edge = false, in = true;
            for (int n = 0; n < 3; n++) { l[n] = cross(k[(size_t)(n + 1) % 3], k[(size_t)(n + 2) % 3], x, y) / area; edge |= std::abs(l[n]) < .02; in &= l[n] > 0; } if (edge) continue;
            std::array<int, 4> w{0, 0, 0, 255}; if (in) { for (int n = 0; n < 3; n++) s += l[n] /= n + 1; for (int ch = 0; ch < 3; ch++) { double z = mode == 0 ? l[ch] / s : mode == 1 ? attr((q & 63) / 22, ch) : (attr(0, ch) * l[0] + attr(1, ch) * l[1] + attr(2, ch) * l[2]) / s; w[(size_t)ch] = (int)std::lround(std::clamp(z, 0., 1.) * 255); } }
            e.close(v[(size_t)q], w, strf("%s at (%d,%d)", what, q & 63, q >> 6).c_str(), 2);
        }
    };
}
uint32_t fromEight(uint32_t i) { return pat(i) + (i & 7); }
}
D12_SUITE(7) {
T.push_back({7, "wave_lanes", "WAVE LANES", {"sm:6.0", "wave"}, {}, [](Env& e) { simple(e, "wave_lanes", pat, "lane index, count, ballot and first lane"); }});
T.push_back({7, "wave_vote", "WAVE VOTES", {"sm:6.0", "wave"}, {}, [](Env& e) { simple(e, "wave_vote", pat, "all, any and equal"); }});
T.push_back({7, "wave_arithmetic", "WAVE ARITHMETIC", {"sm:6.0", "wave"}, {}, [](Env& e) { simple(e, "wave_arithmetic", [](uint32_t i) { uint32_t s = 0; for (uint32_t k = i & ~63u; k < (i | 63) + 1; k++) if (k % 3) s += mix(k); return s; }, "sum of the group, added up wave by wave"); }});
T.push_back({7, "wave_prefix", "WAVE PREFIX SUMS", {"sm:6.0", "wave"}, {}, [](Env& e) { simple(e, "wave_prefix", pat, "prefix sum, product and count"); }});
T.push_back({7, "wave_append", "WAVE APPEND", {"sm:6.0", "wave"}, {}, [](Env& e) {
    auto o = e.out(), n = e.buf(4), zero = e.buf(4); auto s = e.set({.uav = {o, n}}); auto p = e.cs("wave_append"); e.frame = [=, &e](Cmd& c, float) { c.to(zero, kFrom); c.to(n, kTo); c->CopyBufferRegion(n.get(), 0, zero.get(), 0, 4); c.to(n, kUavState); c.to(o, kUavState); e.go(c, p, s); };
    e.check = [=, &e] { e.eq(e.data<uint32_t>(n)[0], 2048, "number of values appended"); auto v = e.data<uint32_t>(o); v.resize(2048); std::sort(v.begin(), v.end()); for (uint32_t k = 0; k < 2048; k++) if (v[k] != k * 2) { e.eq(v[k], k * 2, "appended values in order"); break; } };
}});
T.push_back({7, "wave_match", "WAVE MATCH AND MULTI PREFIX", {"sm:6.5", "wave"}, {}, [](Env& e) { simple(e, "wave_match", pat, "sums of the lanes with the same key"); }});
T.push_back({7, "wave_size", "FIXED WAVE SIZES", {"sm:6.6", "wave"}, {}, [](Env& e) {
    auto w = e.dx.feature<D3D12_FEATURE_DATA_D3D12_OPTIONS1>(D3D12_FEATURE_D3D12_OPTIONS1); struct One { UINT n; Buf o; Pso p; Set s; }; std::vector<One> v;
    for (UINT n : {4u, 8u, 16u, 32u, 64u}) if (n >= w.WaveLaneCountMin && n <= w.WaveLaneCountMax) { auto o = v.empty() ? e.out() : e.buf(16384); v.push_back({n, o, e.cs("wave_size" + std::to_string(n)), e.set({.uav = {o}})}); }
    if (v.empty()) throw SkipTest("needs a wave size from 4 to 64");
    e.frame = [=, &e](Cmd& c, float) { for (auto& x : v) { c.to(x.o, kUavState); e.go(c, x.p, x.s); } }; e.check = [=, &e] { for (auto& x : v) e.grid(x.o, [&](uint32_t) { return x.n; }, strf("lanes with WaveSize(%u)", x.n).c_str()); };
}});
T.push_back({7, "quad_ops", "QUAD OPERATIONS", {"sm:6.0", "wave"}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.gfx(Gp("screen6", "quads")); e.frame = [=, &e](Cmd& c, float) { e.begin(c, i); e.bind(c, p); e.pc(c, {}); c->DrawInstanced(3, 1, 0, 0); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { int x = (int)(k & 63) ^ 1, y = (int)(k >> 6) ^ 1; return rgba(x, y, x + y); }, "values of the neighbours"); };
}});
T.push_back({7, "int64", "64-BIT INTEGERS", {"sm:6.0", "int64"}, {}, [](Env& e) { simple(e, "int64", [](uint32_t i) { uint64_t a = (uint64_t)(i + 1) * 0x9E3779B97F4A7C15ull, r = (a * a + (a >> 13)) ^ (a << 7); r = r / (i + 3) + r % (i + 7); auto s = (int64_t)(r * a) >> 5; r ^= (uint64_t)s; return (uint32_t)r ^ (uint32_t)(r >> 32); }, "multiply, divide, shift"); }});
T.push_back({7, "native16", "NATIVE 16-BIT TYPES", {"sm:6.2", "native16"}, {}, [](Env& e) { simple(e, "native16", [](uint32_t i) { uint32_t a = i * 40503u & 65535; return ((a * a + 7) & 65535) | (0x6400u + (i & 1023)) << 16; }, "16-bit integers and floats"); }});
T.push_back({7, "packed_dot", "PACKED DOT PRODUCTS", {"sm:6.4"}, {}, [](Env& e) { simple(e, "packed_dot", [](uint32_t i) { uint32_t a = mix(i), b = mix(i + 4096), u = i; int s = -7; for (int k = 0; k < 4; k++) { u += byteOf(a, k) * byteOf(b, k); s += (int8_t)byteOf(a, k) * (int8_t)byteOf(b, k); } return u ^ (uint32_t)s << 8; }, "dot4add"); }});
T.push_back({7, "pack_unpack", "PACKING BYTES", {"sm:6.6"}, {}, [](Env& e) { simple(e, "pack_unpack", [](uint32_t i) { uint32_t x = mix(i); auto s = [&](int k) { return (int)(int8_t)byteOf(x, k); }; return bytes([&](int k) { return byteOf(x, 3 - k); }) ^ bytes([&](int k) { return (uint32_t)std::clamp(s(k) * 3, 0, 255); }) * 5 ^ bytes([&](int k) { return (uint32_t)std::clamp(s(k) * 2, -128, 127); }) * 9; }, "pack, unpack and clamp"); }});
T.push_back({7, "atomic64_shared", "64-BIT ATOMICS, GROUPSHARED", {"sm:6.6", "int64", "atomic64_shared"}, {}, [](Env& e) { simple(e, "atomic64_shared", [](uint32_t i) { uint64_t s = 0, t = 0; for (uint32_t k = i & ~63u; k < (i | 63) + 1; k++) { uint64_t v = (uint64_t)mix(k) << 20 | k; s += v; t = std::max(t, v); } return (uint32_t)s ^ (uint32_t)(s >> 32) * 3 ^ (uint32_t)t * 5 ^ (uint32_t)(t >> 32) * 7; }, "64-bit sum and maximum"); }});
T.push_back({7, "atomic64_buffer", "64-BIT ATOMICS IN BUFFERS", {"sm:6.6", "int64", "atomic64_buffer"}, {}, [](Env& e) {
    auto b = e.buf(48 * 8, nullptr, 8), zero = e.buf(48 * 8); auto s = e.set({.uav = {b}}); auto p = e.cs("atomic64_buffer"); e.frame = [=, &e](Cmd& c, float) { c.to(zero, kFrom); c.to(b, kTo); c->CopyBufferRegion(b.get(), 0, zero.get(), 0, 48 * 8); c.to(b, kUavState); e.go(c, p, s); };
    e.check = [=, &e] { uint64_t w[48]{}; for (uint32_t i = 0; i < 4096; i++) { uint64_t v = (uint64_t)mix(i) << 20 | i; auto* x = w + (i & 15) * 3; x[0] += v; x[1] = std::max(x[1], v); x[2] ^= v; } auto v = e.data<uint64_t>(b); for (size_t k = 0; k < 48; k++) e.eq(v[k], w[k], strf("slot %zu (sum, maximum, xor)", k).c_str()); };
}});
T.push_back({7, "compute_derivatives", "DERIVATIVES IN COMPUTE", {"sm:6.6"}, {}, [](Env& e) { simple(e, "compute_derivatives", [](uint32_t i) { uint32_t x = i & 63, y = i >> 6; return ((x & ~1u) * 2 + 1) | ((y & ~1u) * 2 + 1) << 8 | (x ^ 1) << 16; }, "ddx, ddy and the diagonal neighbour", 8, 8); }});
T.push_back({7, "heap_index", "DESCRIPTOR HEAP BY INDEX", {"sm:6.6", "binding:3"}, {}, [](Env& e) {
    auto o = e.out(); auto in = eight(e); auto s = e.set({.srv = in, .uav = {o}}); auto r = root(e, {constants()}, (D3D12_ROOT_SIGNATURE_FLAGS)0x400); auto p = e.cs("heap_index", r.Get());   // 0x400: CBV_SRV_UAV_HEAP_DIRECTLY_INDEXED
    e.frame = [=, &e](Cmd& c, float) { for (auto& b : in) c.to(b, kSrvState); c.to(o, kUavState); PC k; k.a = s.at; k.u[0] = s.at + kSrvs; e.heaps(c); c->SetComputeRootSignature(r.Get()); c->SetPipelineState(p.Get()); c->SetComputeRoot32BitConstants(0, sizeof k / 4, &k, 0); c->Dispatch(64, 1, 1); };
    e.check = [=, &e] { (void)s; e.grid(o, fromEight, "buffers taken straight from the heap"); };
}});
T.push_back({7, "unbounded_array", "UNBOUNDED DESCRIPTOR ARRAY", {"sm:6.0", "binding:2"}, {}, [](Env& e) {
    auto o = e.out(); auto in = eight(e); auto s = e.set({.srv = in}); const D3D12_DESCRIPTOR_RANGE all{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, ~0u, 0, 1, 0};
    D3D12_ROOT_PARAMETER t{}, u{}; t.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; t.DescriptorTable = {1, &all}; u.ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV; auto r = root(e, {constants(), t, u}); auto p = e.cs("unbounded", r.Get());
    e.frame = [=, &e](Cmd& c, float) { for (auto& b : in) c.to(b, kSrvState); c.to(o, kUavState); e.heaps(c); c->SetComputeRootSignature(r.Get()); c->SetPipelineState(p.Get()); c->SetComputeRootDescriptorTable(1, s.v); c->SetComputeRootUnorderedAccessView(2, o.va()); c->Dispatch(64, 1, 1); };
    e.check = [=, &e] { e.grid(o, fromEight, "a different buffer for each thread"); };
}});
T.push_back({7, "texture_offset", "TEXTURE OFFSETS FROM VARIABLES", {"sm:6.7", "texture_ops"}, {}, [](Env& e) {
    auto t = e.tex({.flags = kNone}, pattern().data()); auto o = e.out(); auto s = e.set({.srv = {t}, .uav = {o}, .smp = {Env::smp(D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE_WRAP)}}); auto p = e.cs("texture_offset"); e.frame = [=, &e](Cmd& c, float) { c.to(t, kSrvState); c.to(o, kUavState); e.go(c, p, s, 8, 8); };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { uint32_t x = i & 63, y = i >> 6; return pat(((y + (x & 3)) & 63) << 6 | ((x + (y & 7) - 4) & 63)); }, "shifted texels"); };
}});
T.push_back({7, "barycentrics", "BARYCENTRIC COORDINATES", {"sm:6.1", "barycentrics"}, {}, [](Env& e) { bary(e, kInside, 0, "weights of the corners"); }});
T.push_back({7, "vertex_attributes", "ATTRIBUTES OF EACH CORNER", {"sm:6.1", "barycentrics"}, {}, [](Env& e) { bary(e, kInside, 1, "corner values"); }});
T.push_back({7, "barycentrics_clipped", "BARYCENTRICS OF A CLIPPED TRIANGLE", {"sm:6.1", "barycentrics"}, {}, [](Env& e) { bary(e, kBeyond, 4, "values blended by hand"); }});
T.push_back({7, "start_values", "START VERTEX AND INSTANCE", {"sm:6.8", "start_values"}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.gfx(Gp("start6", "start6")); e.frame = [=, &e](Cmd& c, float) { e.begin(c, i); e.bind(c, p); e.pc(c, {}); c->DrawInstanced(3, 1, 30, 5); };
    e.check = [=, &e] { e.grid(i, [](uint32_t) { return rgba(30, 5, 0); }, "start vertex and start instance"); };
}});
}
}
