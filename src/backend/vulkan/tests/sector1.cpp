// Launch Bay: memory, transfer, command buffers, synchronization, descriptors.
#include "common.h"
#include <memory>

SUITE(1) {
T.push_back({1, "memory_types", "MEMORY TYPES AND HEAPS", {}, {}, [](Env& e) {
    auto src = e.bufv(pattern()); auto out = e.out(); auto chain = std::make_shared<std::vector<VkBuffer>>(); chain->push_back(src.b);
    for (uint32_t i = 0; i < e.vk.mem.memoryTypeCount; i++) {
        auto fl = e.vk.mem.memoryTypes[i].propertyFlags; if (fl & (VK_MEMORY_PROPERTY_PROTECTED_BIT | VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT | VK_MEMORY_PROPERTY_DEVICE_COHERENT_BIT_AMD)) continue;
        VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; ci.size = 16384; ci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        VkBuffer b; VK(vkCreateBuffer(e.dev, &ci, nullptr, &b)); e.defer([d = e.dev, b] { vkDestroyBuffer(d, b, nullptr); });
        VkMemoryRequirements r; vkGetBufferMemoryRequirements(e.dev, b, &r); if (!(r.memoryTypeBits >> i & 1)) continue;
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, r.size, i}; VkDeviceMemory m; VK(vkAllocateMemory(e.dev, &ai, nullptr, &m)); e.defer([d = e.dev, m] { vkFreeMemory(d, m, nullptr); });
        VK(vkBindBufferMemory(e.dev, b, m, 0)); chain->push_back(b);
        if (fl & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) {   // host write, flush, invalidate, host read
            void* p; VK(vkMapMemory(e.dev, m, 0, VK_WHOLE_SIZE, 0, &p)); std::memset(p, 0x40 + i, 16384); VkMappedMemoryRange mr{VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE, nullptr, m, 0, VK_WHOLE_SIZE};
            VK(vkFlushMappedMemoryRanges(e.dev, 1, &mr)); VK(vkInvalidateMappedMemoryRanges(e.dev, 1, &mr)); uint32_t v; std::memcpy(&v, p, 4); e.eq(e.obs(v), 0x01010101u * (0x40 + i), "mapped memory"); vkUnmapMemory(e.dev, m);
        }
    }
    e.frame = [=](VkCommandBuffer c, float) { VkBufferCopy r{0, 0, 16384}; for (size_t i = 0; i < chain->size(); i++) { vkCmdCopyBuffer(c, (*chain)[i], i + 1 < chain->size() ? (*chain)[i + 1] : out.b, 1, &r); Env::bar(c); } };
    e.check = [=, &e] { e.grid(out, pat, "copy through every memory type"); };
}});
T.push_back({1, "buffer_ops", "BUFFER FILL / UPDATE / COPY", {}, {}, [](Env& e) {
    auto src = e.bufv(pattern()); auto out = e.out();
    e.frame = [=](VkCommandBuffer c, float t) {
        vkCmdFillBuffer(c, out.b, 0, VK_WHOLE_SIZE, rgba(16, 32, 48)); Env::bar(c);
        std::vector<uint32_t> up(256, rgba(255, 128, 0)); vkCmdUpdateBuffer(c, out.b, 0, 1024, up.data());
        uint32_t o = (uint32_t)(t * 20) % 16 * 256; VkBufferCopy r[2]{{4096, 8192 + o, 4096 - o}, {0, 2048, 1024}}; vkCmdCopyBuffer(c, src.b, out.b, 2, r);
    };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return i < 256 ? rgba(255, 128, 0) : i >= 512 && i < 768 ? pat(i - 512) : i >= 2048 && i < 3072 ? pat(i - 1024) : rgba(16, 32, 48); }, "buffer contents"); };
}});
T.push_back({1, "image_copy", "BUFFER / IMAGE COPIES", {}, {}, [](Env& e) {
    auto src = e.bufv(pattern()); auto a = e.img(), b = e.img(); auto out = e.out();
    e.frame = [=](VkCommandBuffer c, float) {
        VkBufferImageCopy r{0, 0, 0, {1, 0, 0, 1}, {}, {64, 64, 1}}; vkCmdCopyBufferToImage(c, src.b, a.i, VK_IMAGE_LAYOUT_GENERAL, 1, &r); Env::bar(c);
        VkImageCopy q[4]; for (int i = 0; i < 4; i++) q[i] = {{1, 0, 0, 1}, {i % 2 * 32, i / 2 * 32, 0}, {1, 0, 0, 1}, {(1 - i % 2) * 32, (1 - i / 2) * 32, 0}, {32, 32, 1}};   // swap diagonal quadrants
        vkCmdCopyImage(c, a.i, VK_IMAGE_LAYOUT_GENERAL, b.i, VK_IMAGE_LAYOUT_GENERAL, 4, q); Env::bar(c); vkCmdCopyImageToBuffer(c, b.i, VK_IMAGE_LAYOUT_GENERAL, out.b, 1, &r);
    };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return pat(at((i & 63) ^ 32, (i >> 6) ^ 32)); }, "image copy round trip"); };
}});
T.push_back({1, "image_clear", "IMAGE AND ATTACHMENT CLEARS", {}, {}, [](Env& e) {
    auto i = e.target(); e.frame = [=, &e](VkCommandBuffer c, float t) {
        VkClearColorValue k{{0, 0, 1, 1}}; auto r = i.range(); vkCmdClearColorImage(c, i.i, VK_IMAGE_LAYOUT_GENERAL, &k, 1, &r); Env::bar(c);
        VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO}; a.imageView = i.v; a.imageLayout = VK_IMAGE_LAYOUT_GENERAL; a.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO}; ri.renderArea = {{}, {64, 64}}; ri.layerCount = 1; ri.colorAttachmentCount = 1; ri.pColorAttachments = &a; vkCmdBeginRendering(c, &ri);
        VkClearAttachment ca{1, 0, {{{1, 1, 0, 1}}}}; VkClearRect cr{{{16 + (int)sway(t, 15), 16}, {32, 32}}, 0, 1}; vkCmdClearAttachments(c, 1, &ca, 1, &cr); e.end(c);
    };
    e.check = [=, &e] { auto p = e.px(i); e.near(p[at(2, 2)], iBLUE, "cleared image"); e.near(p[at(32, 32)], {255, 255, 0, 255}, "cleared rectangle"); e.near(p[at(15, 32)], iBLUE, "outside rectangle"); };
}});
T.push_back({1, "secondary_cmds", "SECONDARY COMMAND BUFFERS", {}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "color.frag", l); auto p = e.gfx(g); std::array<VkCommandBuffer, 2> s;
    for (int k = 0; k < 2; k++) {
        s[k] = e.cmd(VK_COMMAND_BUFFER_LEVEL_SECONDARY); VkCommandBufferInheritanceRenderingInfo ri{VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO}; ri.colorAttachmentCount = 1; ri.pColorAttachmentFormats = &i.d.f; ri.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkCommandBufferInheritanceInfo in{VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO, &ri}; VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT | VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT, &in};
        VK(vkBeginCommandBuffer(s[k], &b)); Env::viewport(s[k], 64, 64); e.bind(s[k], p); drawQuad(e, s[k], l, quad(k ? 0 : -1, -1, k ? 1 : 0, 1, k ? GREEN : RED)); VK(vkEndCommandBuffer(s[k]));
    }
    e.frame = [=, &e](VkCommandBuffer c, float) { e.rflags = VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT; e.begin(c, i); vkCmdExecuteCommands(c, 2, s.data()); e.end(c); e.rflags = 0; };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 30)], iRED, "first secondary"); e.near(q[at(50, 30)], iGREEN, "second secondary"); };
}});
T.push_back({1, "semaphores_fences", "SEMAPHORES AND FENCES", {}, {}, [](Env& e) {
    auto out = e.out(); auto a = e.cs("pat.comp", {sb(0, out)}), x = e.cs("xor.comp", {sb(0, out)}); VkSemaphore s[2]; VkFence f; VkCommandBuffer c[3];
    VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; for (auto& q : s) { VK(vkCreateSemaphore(e.dev, &si, nullptr, &q)); e.defer([d = e.dev, q] { vkDestroySemaphore(d, q, nullptr); }); }
    VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VK(vkCreateFence(e.dev, &fi, nullptr, &f)); e.defer([d = e.dev, f] { vkDestroyFence(d, f, nullptr); });
    for (auto& q : c) q = e.cmd();
    e.step = [=, &e](float t) {
        PC p; p.t = t;
        for (int i = 0; i < 3; i++) { VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; VK(vkBeginCommandBuffer(c[i], &b)); Env::bar(c[i]); p.a = i == 1 ? 0x00ff00 : 0x0000ff; e.go(c[i], i ? x : a, 64, 1, 1, p); Env::bar(c[i]); VK(vkEndCommandBuffer(c[i])); }
        e.expect(e.obs(vkGetFenceStatus(e.dev, f) == VK_NOT_READY), "fence was signalled before submit");
        VkPipelineStageFlags w = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; VkSubmitInfo q[3]; for (int i = 0; i < 3; i++) q[i] = {VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, i ? 1u : 0u, i ? &s[i - 1] : nullptr, &w, 1, &c[i], i < 2 ? 1u : 0u, i < 2 ? &s[i] : nullptr};
        VK(vkQueueSubmit(e.vk.q, 1, &q[0], VK_NULL_HANDLE)); VK(vkQueueSubmit(e.vk.q, 2, &q[1], f)); e.wait(f);
        e.expect(e.obs(vkGetFenceStatus(e.dev, f) == VK_SUCCESS), "fence not signalled after wait"); VK(vkResetFences(e.dev, 1, &f));
    };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return pat(i) ^ 0x00ffff; }, "chained submits"); };
}});
T.push_back({1, "events", "EVENTS", {}, {}, [](Env& e) {
    auto tmp = e.buf(16384); auto out = e.out(); auto a = e.cs("pat.comp", {sb(0, tmp)}); VkEvent ev, h; VkEventCreateInfo ci{VK_STRUCTURE_TYPE_EVENT_CREATE_INFO};
    for (auto* x : {&ev, &h}) { VK(vkCreateEvent(e.dev, &ci, nullptr, x)); e.defer([d = e.dev, y = *x] { vkDestroyEvent(d, y, nullptr); }); }
    e.frame = [=, &e](VkCommandBuffer c, float t) {
        PC p; p.t = t; e.go(c, a, 64, 1, 1, p); vkCmdSetEvent(c, ev, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT); VkMemoryBarrier m{VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT};
        vkCmdWaitEvents(c, 1, &ev, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 1, &m, 0, nullptr, 0, nullptr); VkBufferCopy r{0, 0, 16384}; vkCmdCopyBuffer(c, tmp.b, out.b, 1, &r); Env::bar(c); vkCmdResetEvent(c, ev, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT); Env::bar(c);
    };
    e.check = [=, &e] { e.grid(out, pat, "copy after event"); e.expect(e.obs(vkGetEventStatus(e.dev, ev) == VK_EVENT_RESET), "device reset"); VK(vkSetEvent(e.dev, h)); e.expect(e.obs(vkGetEventStatus(e.dev, h) == VK_EVENT_SET), "host set"); VK(vkResetEvent(e.dev, h)); e.expect(e.obs(vkGetEventStatus(e.dev, h) == VK_EVENT_RESET), "host reset"); };
}});
T.push_back({1, "pipeline_barriers", "PIPELINE BARRIERS", {}, {}, [](Env& e) {
    auto out = e.out(); auto a = e.cs("accum.comp", {sb(0, out)});
    e.frame = [=, &e](VkCommandBuffer c, float) {
        vkCmdFillBuffer(c, out.b, 0, VK_WHOLE_SIZE, 1); VkBufferMemoryBarrier m{VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, out.b, 0, VK_WHOLE_SIZE};
        for (int i = 0; i < 12; i++) { vkCmdPipelineBarrier(c, i ? VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT : VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 1, &m, 0, nullptr); m.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; e.go(c, a, 64); }
    };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { uint32_t v = 1; for (int k = 0; k < 12; k++) v = v * 3 + (i & 15); return v; }, "12 dependent dispatches"); };
}});
T.push_back({1, "push_constants", "PUSH CONSTANTS", {}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "color.frag", l); auto p = e.gfx(g);
    e.frame = [=, &e](VkCommandBuffer c, float t) {
        e.begin(c, i); e.bind(c, p); drawQuad(e, c, l, quad(-1, -1, 0, 0, RED)); float r[3][4] = {{0, -1, 1, 0}, {-1, 0, 0, 1}, {sway(t), 0, 1, 1}}; const std::array<float, 4>* k[3] = {&GREEN, &BLUE, &WHITE};
        for (int q = 0; q < 3; q++) { vkCmdPushConstants(c, l, VK_SHADER_STAGE_ALL, offsetof(PC, p) + 16, 16, r[q]); vkCmdPushConstants(c, l, VK_SHADER_STAGE_ALL, offsetof(PC, v), 16, k[q]->data()); vkCmdDraw(c, 6, 1, 0, 0); }
        e.end(c);
    };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 10)], iRED, "full push"); e.near(q[at(50, 10)], iGREEN, "partial push 1"); e.near(q[at(10, 50)], iBLUE, "partial push 2"); e.near(q[at(50, 50)], iWHITE, "partial push 3"); };
}});
T.push_back({1, "descriptor_types", "DESCRIPTOR TYPES AND DYNAMIC OFFSETS", {}, {}, [](Env& e) {
    auto out = e.out(); uint32_t al = 256, U[4] = {40}; std::vector<uint32_t> dyn(al), tb(16), s1{1, 2, 3, 4}; for (int i = 0; i < 4; i++) dyn[i * al / 4] = 50 * (i + 1); for (int i = 0; i < 16; i++) tb[i] = i * 5;
    auto u = e.buf(16, U), d = e.bufv(dyn), t = e.bufv(tb), ib = e.buf(16384), s = e.bufv(s1); auto im = e.img(); e.upload(im, pattern().data(), 16384);
    auto bv = [&](const Buf& b) { VkBufferViewCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO}; ci.buffer = b.b; ci.format = VK_FORMAT_R32_UINT; ci.range = VK_WHOLE_SIZE; VkBufferView v; VK(vkCreateBufferView(e.dev, &ci, nullptr, &v)); e.defer([x = e.dev, v] { vkDestroyBufferView(x, v, nullptr); }); return v; };
    Write wd{2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC}, wt{3, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER}, wi{4, VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER}, w5{5, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE}, w6{6, VK_DESCRIPTOR_TYPE_SAMPLER};
    wd.buf = {d.b, 0, 16}; wt.tex = bv(t); wi.tex = bv(ib); w5.img = {VK_NULL_HANDLE, im.v, VK_IMAGE_LAYOUT_GENERAL}; w6.img.sampler = e.sampler();
    auto s0 = e.set({sb(0, out), ub(1, u), wd, wt, wi, w5, w6}), s2 = e.set({sb(0, s)}); auto l = e.layout({s0.l, s2.l}); auto p = e.comp("allsets.comp", l);
    e.frame = [=, &e](VkCommandBuffer c, float tm) { vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, p); int k = (int)(tm * 4); for (uint32_t i = 0; i < 4; i++) { VkDescriptorSet q[2] = {s0.s, s2.s}; uint32_t off = (i + k) % 4 * al; vkCmdBindDescriptorSets(c, VK_PIPELINE_BIND_POINT_COMPUTE, l, 0, 2, q, 1, &off); PC pc; pc.a = i * 1024; e.pc(c, l, pc); vkCmdDispatch(c, 16, 1, 1); } };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return 0xff000000u | 50 * (i / 1024 + 1) | (40 + (i & 3) + 1) << 8 | (((pat(i) >> 16 & 255) ^ (i & 15) * 5) & 255) << 16; }, "descriptor reads"); auto v = e.data<uint32_t>(ib); e.eq(v[1000], 7000u, "storage texel buffer"); };
}});
T.push_back({1, "pipeline_cache", "PIPELINE CACHE", {}, {}, [](Env& e) {
    auto out = e.out(); auto s = e.set({sb(0, out)}); VkPipelineCache pc[3]; VkPipeline p[2];
    auto mk = [&](int i, size_t n, const void* d) { VkPipelineCacheCreateInfo ci{VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO, nullptr, 0, n, d}; VK(vkCreatePipelineCache(e.dev, &ci, nullptr, &pc[i])); e.defer([x = e.dev, c = pc[i]] { vkDestroyPipelineCache(x, c, nullptr); }); };
    auto pipe = [&](int i) { VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO}; ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_COMPUTE_BIT, e.module("pat.comp"), "main", nullptr}; ci.layout = s.pl; VK(vkCreateComputePipelines(e.dev, pc[i], 1, &ci, nullptr, &p[i])); e.defer([x = e.dev, q = p[i]] { vkDestroyPipeline(x, q, nullptr); }); };
    mk(0, 0, nullptr); pipe(0); size_t n = 0; VK(vkGetPipelineCacheData(e.dev, pc[0], &n, nullptr)); auto d = std::make_shared<std::vector<uint8_t>>(n); VK(vkGetPipelineCacheData(e.dev, pc[0], &n, d->data()));
    mk(1, n, d->data()); pipe(1); mk(2, 0, nullptr); VK(vkMergePipelineCaches(e.dev, pc[2], 2, pc)); VkPipeline use = p[1];
    e.frame = [=, &e](VkCommandBuffer c, float t) { PC k; k.t = t; e.go(c, {use, s}, 64, 1, 1, k); };
    e.check = [=, &e] { VkPipelineCacheHeaderVersionOne h{}; std::memcpy(&h, d->data(), std::min(sizeof h, d->size())); e.corrupt(&h, sizeof h); e.eq(h.vendorID, e.vk.props.vendorID, "cache header vendor"); e.eq(h.deviceID, e.vk.props.deviceID, "cache header device"); e.expect(!std::memcmp(h.pipelineCacheUUID, e.vk.props.pipelineCacheUUID, 16), "cache header UUID"); e.grid(out, pat, "pipeline from cache"); };
}});
T.push_back({1, "specialization", "SPECIALIZATION CONSTANTS", {}, {}, [](Env& e) {
    auto out = e.out(); auto a = e.cs("spec.comp", {sb(0, out)}, {{32, 200, 0}}), b = e.cs("spec.comp", {sb(0, out)}, {{128, 16, 1}});
    e.frame = [=, &e](VkCommandBuffer c, float t) { PC p; bool f = (int)(t * 4) & 1; p.a = f ? 2048 : 0; e.go(c, a, 64, 1, 1, p); p.a = 2048 - p.a; e.go(c, b, 16, 1, 1, p); };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return 0xff000000u | (i < 2048 ? 200u | 32 << 8 : (i & 15) * 16 | 128 << 8); }, "specialized shaders"); };
}});
T.push_back({1, "nested_draws", "NESTED SECONDARY COMMAND BUFFERS", {"nestedCommandBuffer", "nestedCommandBufferRendering"}, {}, [](Env& e) {
    auto i = e.target(); auto l = e.layout(); GP g("quad.vert", "color.frag", l); auto p = e.gfx(g); auto next = std::make_shared<size_t>(0); std::array<std::array<VkCommandBuffer, 3>, 4> sets;   // of each three, the last one only runs the other two; four sets, because earlier frames may still be running
    for (auto& s : sets) for (int k = 0; k < 3; k++) {
        VkCommandBuffer c = s[(size_t)k] = e.cmd(VK_COMMAND_BUFFER_LEVEL_SECONDARY); VkCommandBufferInheritanceRenderingInfo ri{VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_RENDERING_INFO}; ri.colorAttachmentCount = 1; ri.pColorAttachmentFormats = &i.d.f; ri.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT; ri.flags = VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT;
        VkCommandBufferInheritanceInfo in{VK_STRUCTURE_TYPE_COMMAND_BUFFER_INHERITANCE_INFO, &ri}; VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_RENDER_PASS_CONTINUE_BIT, &in}; VK(vkBeginCommandBuffer(c, &b));
        if (k == 2) vkCmdExecuteCommands(c, 2, s.data()); else { Env::viewport(c, 64, 64); e.bind(c, p); drawQuad(e, c, l, quad(k ? 0.f : -1.f, -1, k ? 1.f : 0.f, 1, k ? GREEN : RED)); } VK(vkEndCommandBuffer(c));
    }
    e.frame = [=, &e](VkCommandBuffer c, float) { e.rflags = VK_RENDERING_CONTENTS_SECONDARY_COMMAND_BUFFERS_BIT; e.begin(c, i); vkCmdExecuteCommands(c, 1, &sets[++*next % 4][2]); e.end(c); e.rflags = 0; };
    e.check = [=, &e] { auto q = e.px(i); e.near(q[at(10, 32)], iRED, "first inner buffer"); e.near(q[at(50, 32)], iGREEN, "second inner buffer"); };
}});
}
