#pragma once
#include "backend/d3d11/dx.h"
#include <algorithm>
namespace dx {
// CPU twin of pat(i, 0) in the shader prelude.
inline uint32_t pat(uint32_t i) { uint32_t x = i & 63, y = i >> 6; return 0xff000000u | (x * 4 & 255) | (y * 4 & 255) << 8 | ((x ^ y) * 4 & 255) << 16; }
inline std::vector<uint32_t> pattern(uint32_t n = 4096) { std::vector<uint32_t> v(n); for (uint32_t i = 0; i < n; i++) v[i] = pat(i); return v; }
inline uint32_t shift(float t) { return (uint32_t)(t * 60); }                      // these two are 0 at t = 0
inline float sway(float t, float a = 8) { return std::sin(t * 3) * a; }
using C4 = std::array<float, 4>;
constexpr C4 RED{1, 0, 0, 1}, GREEN{0, 1, 0, 1}, BLUE{0, 0, 1, 1}, WHITE{1, 1, 1, 1}, BLACK{0, 0, 0, 1};
constexpr uint32_t uRED = rgba(255, 0, 0), uGREEN = rgba(0, 255, 0), uBLUE = rgba(0, 0, 255), uWHITE = ~0u, uBLACK = rgba(0, 0, 0);
// A rectangle for quad.vs in pixels of a 64x64 picture, origin top left, with a colour and a depth.
inline PC rect(float x0, float y0, float x1, float y1, C4 c = {1, 1, 0, 0}, float z = 0, float dx = 0) { PC p; float r[4] = {x0, y0, x1, y1}; std::memcpy(p.p, r, 16); std::memcpy(p.v, c.data(), 16); p.y = z; p.x = dx; return p; }
inline void quad(Env& e, Ctx c, const PC& p, UINT inst = 1) { e.pc(c, p); c->DrawInstanced(6, inst, 0, 0); }
inline void sample(Ctx c, ID3D11ShaderResourceView* t, const ComPtr<ID3D11SamplerState>& s) { c->PSSetShaderResources(0, 1, &t); c->PSSetSamplers(0, 1, s.GetAddressOf()); }
inline void copy(Ctx c, ID3D11Resource* to, ID3D11Resource* from) { c->CopySubresourceRegion(to, 0, 0, 0, 0, from, 0, nullptr); }
inline Tex picture(Env& e, UINT w, UINT h, const std::vector<uint32_t>& v, DXGI_FORMAT f = DXGI_FORMAT_R8G8B8A8_UNORM, UINT bind = kSrv) { D3D11_SUBRESOURCE_DATA s{v.data(), w * 4, 0}; return e.tex({.f = f, .w = w, .h = h, .bind = bind, .init = &s}); }
// The most common test: one compute shader, 4096 results.
inline void simple(Env& e, const char* shader, const std::function<uint32_t(uint32_t)>& want, const char* what, UINT x = 64, UINT y = 1) { auto o = e.out(); auto s = e.cs(shader); e.frame = [=, &e](Ctx c, float) { e.go(c, s, {o.u.Get()}, {}, x, y); }; e.check = [=, &e] { e.grid(o, want, what); }; }
}
