#include "backend/vulkan/vk.h"
#include <algorithm>
#include <cmath>
#include <utility>

static VkDescriptorBufferInfo bi(const Buf& b) { return {b.b, 0, VK_WHOLE_SIZE}; }
Write sb(uint32_t n, const Buf& b) { Write w{n, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER}; w.buf = bi(b); return w; }
Write ub(uint32_t n, const Buf& b) { Write w{n, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER}; w.buf = bi(b); return w; }
Write tx(uint32_t n, const Img& i, VkSampler s) { Write w{n, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER}; w.img = {s, i.v, VK_IMAGE_LAYOUT_GENERAL}; return w; }
Write si(uint32_t n, const Img& i) { Write w{n, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}; w.img = {VK_NULL_HANDLE, i.v, VK_IMAGE_LAYOUT_GENERAL}; return w; }

Env::Env(Vk& v, VkQueue only, uint32_t family) : shared_(!only), vk(v), dev(v.dev), queue(only ? only : v.q) {
    VkCommandPoolCreateInfo ci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, nullptr, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, family == ~0u ? vk.qf : family};
    VK(vkCreateCommandPool(dev, &ci, nullptr, &pool)); defer([this] { vkDestroyCommandPool(dev, pool, nullptr); });
}
Env::~Env() {
    if (shared_) try { vk.idle(); } catch (std::exception&) {}         // a lost device may still be cleaned up; a hung one is abandoned
    if (!*vk.hung) for (auto i = del_.rbegin(); i != del_.rend(); ++i) (*i)();
}
void Env::openSide(const Tests& t, const std::vector<std::string>& f) { sideVk_ = std::make_unique<Vk>(vk, t, f); side_ = std::make_unique<Env>(*sideVk_); side_->seen = seen; }
Buf Env::buf(VkDeviceSize size, const void* data, VkBufferUsageFlags extra, const void* next) {
    Buf b; b.size = size;
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, next}; ci.size = size;
    ci.usage = extra | VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT;
    bool bda = vk.feats.count("bufferDeviceAddress"); if (bda) ci.usage |= VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT;
    VK(vkCreateBuffer(dev, &ci, nullptr, &b.b)); defer([d = dev, x = b.b] { vkDestroyBuffer(d, x, nullptr); });
    VkMemoryRequirements r; vkGetBufferMemoryRequirements(dev, b.b, &r);
    VkMemoryAllocateFlagsInfo fi{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO, nullptr, bda ? (VkMemoryAllocateFlags)VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT : 0};
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &fi, r.size, vk.memType(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT)};
    VK(vkAllocateMemory(dev, &ai, nullptr, &b.m)); defer([d = dev, x = b.m] { vkFreeMemory(d, x, nullptr); });
    VK(vkBindBufferMemory(dev, b.b, b.m, 0)); VK(vkMapMemory(dev, b.m, 0, VK_WHOLE_SIZE, 0, &b.map));
    if (data) std::memcpy(b.map, data, size); else std::memset(b.map, 0, size);
    if (bda) { VkBufferDeviceAddressInfo a{VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO, nullptr, b.b}; b.addr = vkGetBufferDeviceAddress(dev, &a); }
    return b;
}
Buf Env::vram(VkDeviceSize size) {
    Buf b; b.size = size; VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; ci.size = size; ci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
    VK(vkCreateBuffer(dev, &ci, nullptr, &b.b)); defer([d = dev, x = b.b] { vkDestroyBuffer(d, x, nullptr); }); VkMemoryRequirements r; vkGetBufferMemoryRequirements(dev, b.b, &r);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, vk.memType(r.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)}; VK(vkAllocateMemory(dev, &ai, nullptr, &b.m)); defer([d = dev, x = b.m] { vkFreeMemory(d, x, nullptr); });
    VK(vkBindBufferMemory(dev, b.b, b.m, 0)); return b;
}
static VkImageAspectFlags aspect(VkFormat f) {
    switch (f) { case VK_FORMAT_D32_SFLOAT: case VK_FORMAT_D16_UNORM: return VK_IMAGE_ASPECT_DEPTH_BIT; case VK_FORMAT_S8_UINT: return VK_IMAGE_ASPECT_STENCIL_BIT;
        case VK_FORMAT_D32_SFLOAT_S8_UINT: case VK_FORMAT_D24_UNORM_S8_UINT: return VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT; default: return VK_IMAGE_ASPECT_COLOR_BIT; }
}
Img Env::img(ImgDesc d) {
    Img o; o.a = aspect(d.f);
    if (!d.usage) {
        auto f = vk.fmt(d.f); d.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        if (f & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) d.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        if (d.d == 1 && f & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) d.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        if (d.d == 1 && f & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) d.usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        if (d.s == 1 && f & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) d.usage |= VK_IMAGE_USAGE_STORAGE_BIT;
    }
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, d.next, d.flags}; ci.imageType = d.d > 1 ? VK_IMAGE_TYPE_3D : d.view == VK_IMAGE_VIEW_TYPE_1D ? VK_IMAGE_TYPE_1D : VK_IMAGE_TYPE_2D;
    ci.format = d.f; ci.extent = {d.w, d.h, d.d}; ci.mipLevels = d.mips; ci.arrayLayers = d.layers; ci.samples = d.s; ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = d.usage;
    VkImageFormatProperties fp;
    if (!d.next && vkGetPhysicalDeviceImageFormatProperties(vk.pd, ci.format, ci.imageType, ci.tiling, ci.usage, ci.flags, &fp) == VK_ERROR_FORMAT_NOT_SUPPORTED) throw SkipTest(strf("driver does not support image format %d with this usage", d.f));
    VK(vkCreateImage(dev, &ci, nullptr, &o.i)); defer([v = dev, x = o.i] { vkDestroyImage(v, x, nullptr); });
    VkMemoryRequirements r; vkGetImageMemoryRequirements(dev, o.i, &r);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, vk.memType(r.memoryTypeBits, 0, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    VK(vkAllocateMemory(dev, &ai, nullptr, &o.m)); defer([v = dev, x = o.m] { vkFreeMemory(v, x, nullptr); });
    VK(vkBindImageMemory(dev, o.i, o.m, 0));
    if (d.view == VK_IMAGE_VIEW_TYPE_MAX_ENUM) d.view = d.d > 1 ? VK_IMAGE_VIEW_TYPE_3D : d.layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    o.d = d;
    if (d.usage & ~(VkImageUsageFlags)(VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT)) {
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, d.viewNext}; vi.image = o.i; vi.viewType = d.view; vi.format = d.f; vi.subresourceRange = o.range();
        VK(vkCreateImageView(dev, &vi, nullptr, &o.v)); defer([v = dev, x = o.v] { vkDestroyImageView(v, x, nullptr); });
    }
    if (d.general) run([&](VkCommandBuffer c) { trans(c, o, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL); });
    return o;
}
VkImageView Env::viewOf(const Img& i, VkImageViewType t, VkImageSubresourceRange r, VkFormat f, VkComponentMapping m) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO}; vi.image = i.i; vi.viewType = t; vi.format = f ? f : i.d.f; vi.subresourceRange = r; vi.components = m;
    VkImageView v; VK(vkCreateImageView(dev, &vi, nullptr, &v)); defer([d = dev, v] { vkDestroyImageView(d, v, nullptr); }); return v;
}
void Env::upload(const Img& i, const void* p, size_t n, uint32_t mip, uint32_t layer) {
    Buf b = buf(n, p); VkBufferImageCopy r{0, 0, 0, {i.a, mip, layer, 1}, {}, {std::max(1u, i.d.w >> mip), std::max(1u, i.d.h >> mip), std::max(1u, i.d.d >> mip)}};
    run([&](VkCommandBuffer c) { vkCmdCopyBufferToImage(c, b.b, i.i, VK_IMAGE_LAYOUT_GENERAL, 1, &r); });
}
VkSampler Env::sampler(VkFilter f, VkSamplerAddressMode m, std::function<void(VkSamplerCreateInfo&)> fn) {
    VkSamplerCreateInfo s{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; s.magFilter = s.minFilter = f; s.addressModeU = s.addressModeV = s.addressModeW = m; s.maxLod = VK_LOD_CLAMP_NONE; if (fn) fn(s);
    VkSampler o; VK(vkCreateSampler(dev, &s, nullptr, &o)); defer([d = dev, o] { vkDestroySampler(d, o, nullptr); }); return o;
}
VkShaderModule Env::module(const std::string& n) {
    auto& c = spv(n); VkShaderModuleCreateInfo ci{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, c.size() * 4, c.data()};
    VkShaderModule m; VK(vkCreateShaderModule(dev, &ci, nullptr, &m)); defer([d = dev, m] { vkDestroyShaderModule(d, m, nullptr); }); return m;
}
VkPipelineLayout Env::layout(std::vector<VkDescriptorSetLayout> l, VkPipelineLayoutCreateFlags fl) {
    VkPushConstantRange r{VK_SHADER_STAGE_ALL, 0, sizeof(PC)}; VkPipelineLayoutCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, fl, (uint32_t)l.size(), l.data(), 1, &r};
    VkPipelineLayout p; VK(vkCreatePipelineLayout(dev, &ci, nullptr, &p)); defer([d = dev, p] { vkDestroyPipelineLayout(d, p, nullptr); }); return p;
}
Set Env::set(const std::vector<Write>& ws, VkDescriptorSetLayoutCreateFlags fl) {
    Set o; std::vector<VkDescriptorSetLayoutBinding> b; std::vector<VkDescriptorPoolSize> ps; std::vector<VkWriteDescriptorSet> w;
    for (auto& x : ws) { b.push_back({x.binding, x.type, x.count(), VK_SHADER_STAGE_ALL, nullptr}); ps.push_back({x.type, x.count()}); }
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, fl, (uint32_t)b.size(), b.data()};
    VK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &o.l)); defer([d = dev, x = o.l] { vkDestroyDescriptorSetLayout(d, x, nullptr); });
    o.pl = layout({o.l}); if (fl) return o;
    VkDescriptorPoolCreateInfo pi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 1, (uint32_t)ps.size(), ps.data()}; VkDescriptorPool p;
    VK(vkCreateDescriptorPool(dev, &pi, nullptr, &p)); defer([d = dev, p] { vkDestroyDescriptorPool(d, p, nullptr); });
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, p, 1, &o.l}; VK(vkAllocateDescriptorSets(dev, &ai, &o.s));
    for (auto& x : ws) w.push_back({VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, x.next, o.s, x.binding, 0, x.count(), x.type, x.imgs.empty() ? &x.img : x.imgs.data(), x.bufs.empty() ? &x.buf : x.bufs.data(), &x.tex});
    vkUpdateDescriptorSets(dev, (uint32_t)w.size(), w.data(), 0, nullptr); return o;
}
struct SpecInfo { std::vector<VkSpecializationMapEntry> e; VkSpecializationInfo i{}; explicit SpecInfo(const Spec& s) { for (uint32_t k = 0; k < s.v.size(); k++) e.push_back({k, k * 4, 4}); i = {(uint32_t)e.size(), e.data(), s.v.size() * 4, s.v.data()}; } };
VkPipeline Env::comp(const std::string& n, VkPipelineLayout l, const Spec& s, const void* next, const void* sn, VkPipelineShaderStageCreateFlags sf) {
    SpecInfo si(s); VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, next};
    ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, sn, sf, VK_SHADER_STAGE_COMPUTE_BIT, module(n), "main", &si.i}; ci.layout = l;
    VkPipeline p; VK(vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &ci, nullptr, &p)); defer([d = dev, p] { vkDestroyPipeline(d, p, nullptr); }); return p;
}
CS Env::cs(const std::string& n, const std::vector<Write>& w, const Spec& s) { CS c; c.s = set(w); c.p = comp(n, c.s.pl, s); return c; }
GP::GP() {
    rs.lineWidth = 1; ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT; ds.depthCompareOp = VK_COMPARE_OP_LESS; ds.maxDepthBounds = 1;
    VkPipelineColorBlendAttachmentState a{}; a.colorWriteMask = 15; blend = {a};
}
void GP::alpha(VkBlendFactor s, VkBlendFactor d, VkBlendOp op) { auto& b = blend[0]; b.blendEnable = 1; b.srcColorBlendFactor = b.srcAlphaBlendFactor = s; b.dstColorBlendFactor = b.dstAlphaBlendFactor = d; b.colorBlendOp = b.alphaBlendOp = op; }
VkPipeline Env::gfx(GP& g) {
    SpecInfo si(g.spec); std::vector<VkPipelineShaderStageCreateInfo> st; bool tess = false, mesh = false;
    for (auto& [s, n] : g.st) { st.push_back({VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, s, module(n), "main", &si.i}); tess |= s == VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT; mesh |= s == VK_SHADER_STAGE_MESH_BIT_EXT; }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, g.viNext, 0, (uint32_t)g.vb.size(), g.vb.data(), (uint32_t)g.va.size(), g.va.data()};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, nullptr, 0, g.topo, g.restart};
    VkPipelineTessellationStateCreateInfo ts{VK_STRUCTURE_TYPE_PIPELINE_TESSELLATION_STATE_CREATE_INFO, nullptr, 0, g.patch};
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, g.vpNext, 0, g.views, nullptr, g.views, nullptr};
    for (auto d : g.dyn) if (d == VK_DYNAMIC_STATE_VIEWPORT_WITH_COUNT) vp.viewportCount = vp.scissorCount = 0;
    while (g.blend.size() < g.fmts.size()) g.blend.push_back(g.blend.back());
    g.cb.attachmentCount = (uint32_t)std::min(g.blend.size(), g.fmts.size()); g.cb.pAttachments = g.blend.data();
    VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, (uint32_t)g.dyn.size(), g.dyn.data()};
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO, g.next, g.viewMask, (uint32_t)g.fmts.size(), g.fmts.data(), g.df, g.sf};
    VkGraphicsPipelineCreateInfo ci{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, g.rp ? g.next : &ri, g.flags, (uint32_t)st.size(), st.data(), mesh ? nullptr : &vi, mesh ? nullptr : &ia, tess ? &ts : nullptr, &vp, &g.rs, &g.ms, &g.ds, &g.cb, &dy, g.pl, g.rp, g.subpass};
    VkPipeline p; VK(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &ci, nullptr, &p)); defer([d = dev, p] { vkDestroyPipeline(d, p, nullptr); }); return p;
}
VkQueryPool Env::queries(VkQueryType t, uint32_t n, VkQueryPipelineStatisticFlags f, const void* next) {
    VkQueryPoolCreateInfo ci{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO, next, 0, t, n, f}; VkQueryPool q; VK(vkCreateQueryPool(dev, &ci, nullptr, &q)); defer([d = dev, q] { vkDestroyQueryPool(d, q, nullptr); }); return q;
}
VkCommandBuffer Env::cmd(VkCommandBufferLevel l) { VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, l, 1}; VkCommandBuffer c; VK(vkAllocateCommandBuffers(dev, &ai, &c)); cmds_++; return c; }
void Env::run(const std::function<void(VkCommandBuffer)>& fn) {
    VkCommandBuffer c = cmd(); VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    VK(vkBeginCommandBuffer(c, &b)); bar(c); fn(c); bar(c); VK(vkEndCommandBuffer(c));
    submit(c); free(c);
}
void Env::submit(VkCommandBuffer c, const void* next) {
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence f; VK(vkCreateFence(dev, &fi, nullptr, &f));
    VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO, next}; s.commandBufferCount = 1; s.pCommandBuffers = &c;
    try { VK(vk.submit(queue, s, f)); wait(f); } catch (DeviceHung&) { throw; } catch (...) { vkDestroyFence(dev, f, nullptr); throw; }
    vkDestroyFence(dev, f, nullptr);
}
void Env::bar(VkCommandBuffer c) {
    VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &m, 0, nullptr, 0, nullptr);
}
void Env::trans(VkCommandBuffer c, const Img& i, VkImageLayout a, VkImageLayout b) {
    VkImageMemoryBarrier m{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, nullptr, VK_ACCESS_MEMORY_WRITE_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, a, b, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, i.i, i.range()};
    vkCmdPipelineBarrier(c, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &m);
}
void Env::pc(VkCommandBuffer c, VkPipelineLayout l, const PC& p) { vkCmdPushConstants(c, l, VK_SHADER_STAGE_ALL, 0, sizeof p, &p); }
void Env::go(VkCommandBuffer c, const CS& s, uint32_t x, uint32_t y, uint32_t z, const PC& p) { bind(c, s.p, &s.s, VK_PIPELINE_BIND_POINT_COMPUTE); pc(c, s.s.pl, p); vkCmdDispatch(c, x, y, z); }
void Env::bind(VkCommandBuffer c, VkPipeline p, const Set* s, VkPipelineBindPoint b) { vkCmdBindPipeline(c, b, p); if (s) vkCmdBindDescriptorSets(c, b, s->pl, 0, 1, &s->s, 0, nullptr); }
void Env::viewport(VkCommandBuffer c, uint32_t w, uint32_t h) { VkViewport v{0, 0, (float)w, (float)h, 0, 1}; VkRect2D r{{}, {w, h}}; vkCmdSetViewport(c, 0, 1, &v); vkCmdSetScissor(c, 0, 1, &r); }
void Env::begin(VkCommandBuffer c, const Img& i, std::array<float, 4> cl, const Img* d, float cd, uint32_t cs, const Img* res) {
    VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; a.imageView = i.v; a.imageLayout = VK_IMAGE_LAYOUT_GENERAL; a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; a.storeOp = VK_ATTACHMENT_STORE_OP_STORE; std::memcpy(a.clearValue.color.float32, cl.data(), 16);
    if (res) { a.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT; a.resolveImageView = res->v; a.resolveImageLayout = VK_IMAGE_LAYOUT_GENERAL; }
    VkRenderingAttachmentInfo z{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; if (d) { z.imageView = d->v; z.imageLayout = VK_IMAGE_LAYOUT_GENERAL; z.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; z.storeOp = VK_ATTACHMENT_STORE_OP_STORE; z.clearValue.depthStencil = {cd, cs}; }
    VkRenderingInfo r{VK_STRUCTURE_TYPE_RENDERING_INFO}; r.flags = rflags; r.renderArea = {{}, {i.d.w, i.d.h}}; r.layerCount = 1; r.colorAttachmentCount = 1; r.pColorAttachments = &a;
    if (d && d->a & VK_IMAGE_ASPECT_DEPTH_BIT) r.pDepthAttachment = &z;
    if (d && d->a & VK_IMAGE_ASPECT_STENCIL_BIT) r.pStencilAttachment = &z;
    vkCmdBeginRendering(c, &r); if (!(rflags & VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT)) viewport(c, i.d.w, i.d.h);
}
void Env::corrupt(void* p, size_t n) const { if (inject) for (size_t i = 0; i < n; i++) ((uint8_t*)p)[i] ^= 0x5A; }
std::vector<uint32_t> Env::px(const Img& i, uint32_t mip, uint32_t layer) {
    uint32_t w = std::max(1u, i.d.w >> mip), h = std::max(1u, i.d.h >> mip); Buf b = buf(w * h * 4); VkBufferImageCopy r{0, 0, 0, {i.a & VK_IMAGE_ASPECT_DEPTH_BIT ? (VkImageAspectFlags)VK_IMAGE_ASPECT_DEPTH_BIT : i.a, mip, layer, 1}, {}, {w, h, 1}};
    run([&](VkCommandBuffer c) { vkCmdCopyImageToBuffer(c, i.i, VK_IMAGE_LAYOUT_GENERAL, b.b, 1, &r); }); auto v = data<uint32_t>(b); seen->saw(v.data(), 4, w, h); return v;
}
void Env::near(const uint32_t& g, std::array<int, 4> w, const char* what, int tol) {
    int c[4]; bool ok = true; for (int k = 0; k < 4; k++) { c[k] = g >> (8 * k) & 255; ok &= std::abs(c[k] - w[k]) <= tol; }
    seen->checked(g, colour(w), ok, true); expect(ok, strf("%s: got rgba(%d,%d,%d,%d), expected (%d,%d,%d,%d)", what, c[0], c[1], c[2], c[3], w[0], w[1], w[2], w[3]));
}
void Env::grid(const Buf& b, const std::function<uint32_t(uint32_t)>& f, const char* what) {
    auto v = data<uint32_t>(b); uint32_t bad = 0, at = 0; for (uint32_t i = 0; i < v.size(); i++) if (v[i] != f(i) && !bad++) at = i;
    if (bad) for (uint32_t i = 0; i < v.size(); i++) { uint32_t w = f(i); seen->checked(v[i], w, v[i] == w, false); }
    if (bad) expect(false, strf("%s: %u of %zu values wrong, first at %u: 0x%08x, expected 0x%08x", what, bad, v.size(), at, v[at], f(at)));
}
void Env::raise() { if (!err_.empty()) throw std::runtime_error(std::exchange(err_, {})); }
void Env::verify() {
    raise();                                             // failures recorded during setup or between frames
    vk.idle();
    if (step) step(0);
    if (frame) run([&](VkCommandBuffer c) { frame(c, 0); });
    if (!check) throw std::logic_error("test has no check");
    check(); raise();
}
