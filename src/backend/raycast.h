// Reference pictures for the 3D tests: a small CPU ray caster for boxes, shared by every API that draws.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <stdexcept>
#include <string>
#include <vector>

using glm::vec3; using glm::vec4; using glm::mat4;
struct Box { vec3 c; float s, sy = 0; bool floor = false; vec3 half() const { return {s, sy > 0 ? sy : s, s}; } };
// y points down in the result, as in Vulkan. Shaders for APIs where it points up negate it.
inline mat4 camera(vec3 eye, vec3 to) { auto p = glm::perspectiveRH_ZO(glm::radians(50.f), 1.f, .1f, 50.f); p[1][1] *= -1; return p * glm::lookAtRH(eye, to, vec3(0, 1, 0)); }
// Slab test. Returns the distance along d, or a negative value on a miss; n is the normal of the face that was hit.
inline float hit(vec3 o, vec3 d, const Box& b, vec3& n) {
    float t0 = 0, t1 = 1e9f; int ax = -1;
    for (int k = 0; k < 3; k++) { float a = (b.c[k] - b.half()[k] - o[k]) / d[k], z = (b.c[k] + b.half()[k] - o[k]) / d[k]; if (a > z) std::swap(a, z); if (a > t0) { t0 = a; ax = k; } t1 = std::min(t1, z); }
    if (t0 > t1 || ax < 0) return -1;
    n = vec3(0); n[ax] = d[ax] > 0 ? -1.f : 1.f; return t0;
}
inline vec3 rayDir(const mat4& inv, vec3 eye, int x, int y) { vec4 q = inv * vec4((x + .5f) / 32 - 1, (y + .5f) / 32 - 1, 1, 1); return glm::normalize(vec3(q) / q.w - eye); }
inline uint32_t col(vec3 c) { auto b = [](float f) { return (uint32_t)std::lround(f * 255); }; return b(c.x) | b(c.y) << 8 | b(c.z) << 16 | 0xff000000u; }
// Calls fn(x, y, expected) for the pixels of a 64x64 reference that are not within r of an edge.
template <class F> void eachInnerPixel(const std::vector<uint32_t>& want, int r, F fn) {
    int used = 0; std::vector<uint32_t> seen;
    for (int y = r; y < 64 - r; y++) for (int x = r; x < 64 - r; x++) {
        uint32_t w = want[(size_t)(y * 64 + x)]; bool edge = false;
        for (int dy = -r; dy <= r; dy++) for (int dx = -r; dx <= r; dx++) for (int k = 0; k < 24; k += 8) edge |= std::abs((int)(want[(size_t)((y + dy) * 64 + x + dx)] >> k & 255) - (int)(w >> k & 255)) > 24;
        if (edge) continue;
        used++; if (!std::count(seen.begin(), seen.end(), w) && seen.size() < 8) seen.push_back(w);
        fn(x, y, w);
    }
    if (used < 2000 || seen.size() < 3) throw std::logic_error("reference picture is too simple: " + std::to_string(used) + " pixels, " + std::to_string(seen.size()) + " colours");
}
