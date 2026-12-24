#pragma once
#include "backend/opencl/cl.h"
#include <algorithm>
namespace ocl {
// CPU twin of pat(i, 0) in the kernel prelude.
inline uint32_t pat(uint32_t i) { uint32_t x = i & 63, y = i >> 6; return 0xff000000u | (x * 4 & 255) | (y * 4 & 255) << 8 | ((x ^ y) * 4 & 255) << 16; }
inline std::vector<uint32_t> pattern(uint32_t n = 4096) { std::vector<uint32_t> v(n); for (uint32_t i = 0; i < n; i++) v[i] = pat(i); return v; }
inline uint32_t shift(float t) { return (uint32_t)(t * 60); }   // 0 at t = 0
// The most common test: one kernel, 4096 results.
inline void simple(Env& e, const char* kernel, const std::function<uint32_t(uint32_t)>& want, const char* what, std::vector<size_t> local = {64}, const std::string& opt = "") {
    auto out = e.out(); auto k = e.args(e.kernel(kernel, opt), out); e.frame = [=, &e](float) { e.go(k, {4096}, local); }; e.check = [=, &e] { e.grid(out, want, what); };
}
}
