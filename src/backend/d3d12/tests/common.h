#pragma once
#include "backend/d3d12/dx12.h"
namespace d12 {
// CPU twin of pat(i, 0) in the shader prelude.
inline uint32_t pat(uint32_t i) { uint32_t x = i & 63, y = i >> 6; return 0xff000000u | (x * 4 & 255) | (y * 4 & 255) << 8 | ((x ^ y) * 4 & 255) << 16; }
inline std::vector<uint32_t> pattern(uint32_t n = 4096) { std::vector<uint32_t> v(n); for (uint32_t i = 0; i < n; i++) v[i] = pat(i); return v; }
inline float sway(float t, float a = 8) { return std::sin(t * 3) * a; }   // 0 at t = 0
using C4 = std::array<float, 4>;
constexpr C4 RED{1, 0, 0, 1}, GREEN{0, 1, 0, 1}, BLUE{0, 0, 1, 1}, WHITE{1, 1, 1, 1}, BLACK{0, 0, 0, 1};
constexpr uint32_t uRED = rgba(255, 0, 0), uGREEN = rgba(0, 255, 0), uBLUE = rgba(0, 0, 255), uWHITE = ~0u, uBLACK = rgba(0, 0, 0);
// A rectangle for quad.vs in pixels of a 64x64 picture, origin top left, with a colour and a depth.
inline PC rect(float x0, float y0, float x1, float y1, C4 c = {1, 1, 0, 0}, float z = 0, float dx = 0) { PC p; float r[4] = {x0, y0, x1, y1}; std::memcpy(p.p, r, 16); std::memcpy(p.v, c.data(), 16); p.y = z; p.x = dx; return p; }
inline void quad(Env& e, Cmd& c, const PC& p, UINT inst = 1) { e.pc(c, p); c->DrawInstanced(6, inst, 0, 0); }
inline PC args(uint32_t a, uint32_t u = 0) { PC p; p.a = a; p.u[0] = u; return p; }
// One piece of a pipeline state stream.
template <D3D12_PIPELINE_STATE_SUBOBJECT_TYPE T, class V> struct alignas(void*) Part { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t = T; V v{}; };
// The most common test: one compute shader, 4096 results.
inline void simple(Env& e, const char* shader, const std::function<uint32_t(uint32_t)>& want, const char* what, UINT x = 64, UINT y = 1) { auto o = e.out(); auto s = e.cs(shader); auto t = e.set({.uav = {o}}); e.frame = [=, &e](Cmd& c, float) { c.to(o, kUavState); e.go(c, s, t, x, y); }; e.check = [=, &e] { e.grid(o, want, what); }; }
}
