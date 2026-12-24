#pragma once
#include "backend/vulkan/vk.h"
#include <cmath>
// CPU twin of pat() in the shader prelude, at t = 0.
inline uint32_t pat(uint32_t i) { uint32_t x = i & 63, y = i >> 6; return 0xff000000u | (x * 4 & 255) | (y * 4 & 255) << 8 | ((x ^ y) * 4 & 255) << 16; }
inline std::vector<uint32_t> pattern() { std::vector<uint32_t> v(4096); for (uint32_t i = 0; i < 4096; i++) v[i] = pat(i); return v; }
// Push constants for quad.vert: an NDC rectangle, a colour and a depth.
inline PC quad(float x0, float y0, float x1, float y1, std::array<float, 4> c, float z = 0) { PC p; float r[4] = {x0, y0, x1, y1}; std::memcpy(&p.p[2], r, 16); std::memcpy(p.v, c.data(), 16); p.z = z; return p; }
inline void drawQuad(Env& e, VkCommandBuffer c, VkPipelineLayout l, const PC& p, uint32_t inst = 1) { e.pc(c, l, p); vkCmdDraw(c, 6, inst, 0, 0); }
inline float sway(float t, float a = .25f) { return std::sin(t * 3) * a; }   // 0 at t = 0
constexpr std::array<float, 4> RED{1, 0, 0, 1}, GREEN{0, 1, 0, 1}, BLUE{0, 0, 1, 1}, WHITE{1, 1, 1, 1}, BLACK{0, 0, 0, 1};
constexpr std::array<int, 4> iRED{255, 0, 0, 255}, iGREEN{0, 255, 0, 255}, iBLUE{0, 0, 255, 255}, iWHITE{255, 255, 255, 255}, iBLACK{0, 0, 0, 255};
// Descriptor set with full control over layout, pool and allocation, for tests that need special flags or pNext chains.
struct RawSet { std::vector<VkDescriptorSetLayoutBinding> b; const void* ln = nullptr; VkDescriptorSetLayoutCreateFlags lf = 0; std::vector<VkDescriptorPoolSize> ps; const void* pn = nullptr; VkDescriptorPoolCreateFlags pf = 0; const void* an = nullptr; bool alloc = true; };
inline Set rawSet(Env& e, const RawSet& r) {
    Set s; VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, r.ln, r.lf, (uint32_t)r.b.size(), r.b.data()}; VK(vkCreateDescriptorSetLayout(e.dev, &li, nullptr, &s.l)); e.defer([d = e.dev, q = s.l] { vkDestroyDescriptorSetLayout(d, q, nullptr); }); s.pl = e.layout({s.l}); if (!r.alloc) return s;
    std::vector<VkDescriptorPoolSize> ps = r.ps; if (ps.empty()) for (auto& b : r.b) ps.push_back({b.descriptorType, b.descriptorCount});
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, r.pn, r.pf, 1, (uint32_t)ps.size(), ps.data()}; VkDescriptorPool p; VK(vkCreateDescriptorPool(e.dev, &pi, nullptr, &p)); e.defer([d = e.dev, p] { vkDestroyDescriptorPool(d, p, nullptr); });
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, r.an, p, 1, &s.l}; VK(vkAllocateDescriptorSets(e.dev, &ai, &s.s)); return s;
}
inline void put(Env& e, const Set& s, const Write& x, uint32_t el = 0) { VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, x.next, s.s, x.binding, el, 1, x.type, &x.img, &x.buf, &x.tex}; vkUpdateDescriptorSets(e.dev, 1, &w, 0, nullptr); }
