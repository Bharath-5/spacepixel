// Shared by the --bench workloads of all graphics APIs, so that the same id means the same amount of work.
#pragma once
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace benchmark {
constexpr uint32_t kPic = 1024, kGrid = 512, kDraws = 4096, kTex = 2048, kCopyBytes = 32u << 20, kHashN = 65536, kHashRounds = 64, kLaunches = 1024;
template <class F> double seconds(F f) { auto t = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); }
inline uint32_t hashOf(uint32_t i, uint32_t seed, uint32_t rounds) { uint32_t x = i * 2654435761u ^ seed; for (uint32_t r = 0; r < rounds; r++) { x = x * 1664525u + 1013904223u; x ^= x >> 13; } return x; }
inline uint32_t noise(uint32_t i) { i = (i ^ i >> 15) * 2246822519u; i = (i ^ i >> 13) * 3266489917u; return i ^ i >> 16; }
// 24 bits that no earlier shader used, in this run or (almost certainly) in one before it.
inline uint32_t unique() { static uint32_t n = std::random_device{}(); return ++n & 0xffffff; }
// Red and green add up to 255 in every texel, and so after any filtering.
inline std::vector<uint32_t> texels() { std::vector<uint32_t> v(kTex * kTex); for (uint32_t i = 0; i < v.size(); i++) { uint32_t r = noise(i) & 255; v[i] = 0xff000000u | (255 - r) << 8 | r; } return v; }
template <class F> void expect(const std::vector<uint32_t>& got, F want, const char* what) {
    for (size_t i = 0; i < got.size(); i++) if (uint32_t w = want((uint32_t)i); got[i] != w) { char b[160]; std::snprintf(b, sizeof b, "%s: value %zu is 0x%08x, expected 0x%08x", what, i, got[i], w); throw std::runtime_error(b); }
}
inline void expectTexture(const std::vector<uint32_t>& got) { for (uint32_t x : got) if (int s = (int)(x & 255) + (int)(x >> 8 & 255); s < 252 || s > 258 || (x & 255) < 5) throw std::runtime_error("filtered texture is wrong: red + green is " + std::to_string(s) + ", expected 255"); }
inline uint32_t layerColour(uint32_t n) { n--; return 0xffff0000u | (n & 0xffff); }
inline uint32_t blended(uint32_t n) { return (n > 255 ? 255 : n) * 0x01010101u; }
inline uint32_t triangleColour(uint32_t i) { return 0xff000000u | (i / kPic / 2 * kGrid + i % kPic / 2); }
inline uint32_t drawColour(uint32_t i) { return 0xffff0000u | (i / kPic / 16 * 64 + i % kPic / 16); }
}
