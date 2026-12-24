// Event Horizon: robustness, descriptor heaps, mutable and update-after-bind descriptors, variable pointers, present timing.
#include "common.h"
#include <memory>

static VkDeviceAddress alignUp(VkDeviceAddress a, VkDeviceSize n) { return n ? (a + n - 1) / n * n : a; }
static VkBufferView texelView(Env& e, const Buf& b) { VkBufferViewCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, nullptr, 0, b.b, VK_FORMAT_R32_UINT, 0, VK_WHOLE_SIZE}; VkBufferView v; VK(vkCreateBufferView(e.dev, &ci, nullptr, &v)); e.defer([d = e.dev, v] { vkDestroyBufferView(d, v, nullptr); }); return v; }
static Write texel(uint32_t n, VkDescriptorType t, VkBufferView v) { Write w{n, t}; w.tex = v; return w; }
static Write part(Write w, VkDeviceSize range) { w.buf.range = range; return w; }
static uint32_t colour(uint32_t k) { return rgba(30 * k, 255 - 30 * k, k & 1 ? 200 : 40); }
static Img dot(Env& e, uint32_t v) { auto i = e.img({.w = 1, .h = 1}); e.upload(i, &v, 4); return i; }

// Runs a shader on the test's own device and copies its results into a buffer the game can show and the checks can read.
static void onSide(Env& e, std::vector<std::pair<Buf, Buf>> results, std::function<void(VkCommandBuffer, float)> rec) {
    e.step = [=, &e](float t) { e.side().run([&](VkCommandBuffer c) { rec(c, t); }); for (auto& [from, to] : results) std::memcpy(to.map, from.map, to.size); };
}
// Update-after-bind: the command buffer is recorded with decoys bound; the real descriptors are written only before submit.
struct Slot { Write decoy, real; uint32_t el; };
static void afterBind(Env& e, const char* shader, std::vector<VkDescriptorSetLayoutBinding> bind, const Buf& out, std::vector<Slot> slots, PC pc = {}) {
    auto UAB = VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT; bind.insert(bind.begin(), {0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_ALL, nullptr}); std::vector<VkDescriptorBindingFlags> fl(bind.size(), UAB); fl[0] = 0;
    VkDescriptorSetLayoutBindingFlagsCreateInfo fi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO, nullptr, (uint32_t)fl.size(), fl.data()};
    auto s = rawSet(e, {.b = bind, .ln = &fi, .lf = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT, .pf = VK_DESCRIPTOR_POOL_CREATE_UPDATE_AFTER_BIND_BIT}); put(e, s, sb(0, out));
    auto p = e.comp(shader, s.pl); auto c = e.cmd();
    e.step = [=, &e](float t) {
        for (auto& x : slots) put(e, s, x.decoy, x.el);
        PC k = pc; k.t = t; VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; VK(vkBeginCommandBuffer(c, &b)); Env::bar(c); e.go(c, {p, s}, 64, 1, 1, k); Env::bar(c); VK(vkEndCommandBuffer(c));
        for (auto& x : slots) put(e, s, x.real, x.el);
        e.submit(c);
    };
}
// Descriptor heap memory: `user` bytes for the application, then the range the driver reserves for itself.
struct Heap { char* cpu; VkBindHeapInfoEXT bind; };
static Heap makeHeap(Env& s, VkDeviceSize user, VkDeviceSize align, VkDeviceSize reserved) {
    user = alignUp(user, align); auto b = s.buf(user + reserved + align, nullptr, VK_BUFFER_USAGE_DESCRIPTOR_HEAP_BIT_EXT); auto base = alignUp(b.addr, align);
    return {(char*)b.map + (base - b.addr), {VK_STRUCTURE_TYPE_BIND_HEAP_INFO_EXT, nullptr, {base, user + reserved}, user, reserved}};
}
// One output buffer (slot 0), eight 1x1 images (slots 8-15) and one sampler, all written straight into heaps.
struct Heaps { Heap res, smp; VkDeviceSize img, buf; Buf out; };
static Heaps fillHeaps(Env& s) {
    auto hp = s.vk.propsOf<VkPhysicalDeviceDescriptorHeapPropertiesEXT>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_HEAP_PROPERTIES_EXT);
    Heaps h; h.img = alignUp(hp.imageDescriptorSize, hp.imageDescriptorAlignment); h.buf = alignUp(hp.bufferDescriptorSize, hp.bufferDescriptorAlignment); h.out = s.buf(16384);
    h.res = makeHeap(s, 16 * std::max(h.img, h.buf), hp.resourceHeapAlignment, hp.minResourceHeapReservedRange); h.smp = makeHeap(s, alignUp(hp.samplerDescriptorSize, hp.samplerDescriptorAlignment), hp.samplerHeapAlignment, hp.minSamplerHeapReservedRange);
    VkDeviceAddressRangeEXT ar{h.out.addr, h.out.size}; VkResourceDescriptorInfoEXT ri{VK_STRUCTURE_TYPE_RESOURCE_DESCRIPTOR_INFO_EXT, nullptr, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER}; ri.data.pAddressRange = &ar; VkHostAddressRangeEXT to{h.res.cpu, (size_t)hp.bufferDescriptorSize}; VK(vkWriteResourceDescriptorsEXT(s.dev, 1, &ri, &to));
    for (uint32_t k = 0; k < 8; k++) {
        auto i = dot(s, colour(k)); VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, nullptr, 0, i.i, VK_IMAGE_VIEW_TYPE_2D, i.d.f, {}, i.range()}; VkImageDescriptorInfoEXT ii{VK_STRUCTURE_TYPE_IMAGE_DESCRIPTOR_INFO_EXT, nullptr, &vi, VK_IMAGE_LAYOUT_GENERAL};
        ri.type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE; ri.data.pImage = &ii; to = {h.res.cpu + (8 + k) * h.img, (size_t)hp.imageDescriptorSize}; VK(vkWriteResourceDescriptorsEXT(s.dev, 1, &ri, &to));
    }
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO}; si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; to = {h.smp.cpu, (size_t)hp.samplerDescriptorSize}; VK(vkWriteSamplerDescriptorsEXT(s.dev, 1, &si, &to)); return h;
}
static void heapTest(Env& e, const Heaps& h, VkPipeline p, bool direct) {
    auto out = e.out();
    onSide(e, {{h.out, out}}, [=](VkCommandBuffer c, float t) {
        vkCmdBindSamplerHeapEXT(c, &h.smp.bind); vkCmdBindResourceHeapEXT(c, &h.res.bind); vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_COMPUTE, p);
        PC k; k.t = t; uint32_t d[4] = {0, 8, 0, (uint32_t)(t * 8)}; VkPushDataInfoEXT pi{VK_STRUCTURE_TYPE_PUSH_DATA_INFO_EXT, nullptr, 0, {&k, sizeof k}}; if (direct) pi.data = {d, sizeof d};
        vkCmdPushDataEXT(c, &pi); vkCmdDispatch(c, 64, 1, 1);
    });
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return colour(i & 7); }, "textures read through the heap"); };
}
static VkPipeline heapPipe(Env& s, const char* shader, const void* mapping) { VkPipelineCreateFlags2CreateInfo f{VK_STRUCTURE_TYPE_PIPELINE_CREATE_FLAGS_2_CREATE_INFO, nullptr, VK_PIPELINE_CREATE_2_DESCRIPTOR_HEAP_BIT_EXT}; return s.comp(shader, VK_NULL_HANDLE, {}, &f, mapping); }
static const uint64_t kShown = 2000000000ull;   // a visible window shows a frame well within this

SUITE(7) {
T.push_back({7, "robust_buffer", "OUT-OF-BOUNDS BUFFER ACCESS", {}, {}, [](Env& e) {
    auto& s = e.side(); auto out = e.out(), wr = e.buf(16384); auto o = s.buf(16384), src = s.bufv(std::vector<uint32_t>(4096, 0xdeadbeef)), w = s.buf(16384); auto p = pattern(); std::memcpy(src.map, p.data(), 1024);
    auto a = s.cs("robustbuf.comp", {sb(0, o), part(sb(1, src), 1024), part(sb(2, w), 1024)});   // 1024 bytes bound, 16384 accessed
    onSide(e, {{o, out}, {w, wr}}, [=, &s](VkCommandBuffer c, float) { vkCmdFillBuffer(c, w.b, 0, VK_WHOLE_SIZE, 0x22222222); Env::bar(c); s.go(c, a, 64); });
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return i < 256 ? pat(i) : 0; }, "reads past the bound range"); e.grid(wr, [](uint32_t i) { return i < 256 ? 0x11111111u : 0x22222222u; }, "writes past the bound range"); };
}, {"robustBufferAccess", "robustBufferAccess2"}});
T.push_back({7, "robust_image", "OUT-OF-BOUNDS IMAGE ACCESS", {}, {}, [](Env& e) {
    auto& s = e.side(); auto out = e.out(); auto o = s.buf(16384); auto i = s.img({.w = 16, .h = 16}); std::vector<uint32_t> v(256); for (uint32_t k = 0; k < 256; k++) v[k] = rgba(k, 255 - k, 128); s.upload(i, v.data(), 1024);
    auto a = s.cs("robustimg.comp", {sb(0, o), tx(1, i, s.sampler()), si(2, i)}); onSide(e, {{o, out}}, [=, &s](VkCommandBuffer c, float) { s.go(c, a, 64); });
    e.check = [=, &e] { e.grid(out, [&](uint32_t k) { int x = (int)(k & 63) - 24, y = (int)(k >> 6) - 24; return x >= 0 && x < 16 && y >= 0 && y < 16 ? v[at(x, y, 16)] : 0; }, "texels outside the image"); };
}, {"robustImageAccess", "robustImageAccess2"}});
T.push_back({7, "null_descriptor", "NULL DESCRIPTORS", {}, {}, [](Env& e) {
    auto& s = e.side(); auto out = e.out(); auto o = s.buf(16384); Write nb{1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER}, nt{2, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE}, ni{3, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}, nu{4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER}; nb.buf = nu.buf = {VK_NULL_HANDLE, 0, VK_WHOLE_SIZE}; nt.img = ni.img = {VK_NULL_HANDLE, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_GENERAL};
    auto a = s.cs("nulldesc.comp", {sb(0, o), nb, nt, ni, nu}); onSide(e, {{o, out}}, [=, &s](VkCommandBuffer c, float t) { PC p; p.t = t; s.go(c, a, 64, 1, 1, p); });
    e.check = [=, &e] { e.grid(out, pat, "null buffer, texture and image read as zero with zero size"); };
}, {"nullDescriptor"}});
T.push_back({7, "descriptor_heap", "DESCRIPTOR HEAP, MAPPED BINDINGS", {"bufferDeviceAddress"}, {}, [](Env& e) {
    auto& s = e.side(); auto h = fillHeaps(s); VkDescriptorSetAndBindingMappingEXT m[2]; for (auto& x : m) { x = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_AND_BINDING_MAPPING_EXT}; x.bindingCount = 1; x.resourceMask = VK_SPIRV_RESOURCE_TYPE_ALL_EXT; x.source = VK_DESCRIPTOR_MAPPING_SOURCE_HEAP_WITH_CONSTANT_OFFSET_EXT; }
    m[1].firstBinding = 1; m[1].sourceData.constantOffset.heapOffset = (uint32_t)(8 * h.img); m[1].sourceData.constantOffset.heapArrayStride = (uint32_t)h.img;   // sampler stride 0: every texture shares one sampler
    VkShaderDescriptorSetAndBindingMappingInfoEXT mi{VK_STRUCTURE_TYPE_SHADER_DESCRIPTOR_SET_AND_BINDING_MAPPING_INFO_EXT, nullptr, 2, m}; heapTest(e, h, heapPipe(s, "heapmap.comp", &mi), false);
}, {"descriptorHeap"}});
T.push_back({7, "descriptor_heap_direct", "DESCRIPTOR HEAP, INDEXED IN SHADER", {"bufferDeviceAddress"}, {}, [](Env& e) { auto& s = e.side(); auto h = fillHeaps(s); heapTest(e, h, heapPipe(s, "heapdirect.comp", nullptr), true); }, {"descriptorHeap", "shaderUntypedPointers"}});
T.push_back({7, "mutable_descriptor", "MUTABLE DESCRIPTOR TYPES", {"mutableDescriptorType"}, {}, [](Env& e) {
    auto SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, SI = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, MU = VK_DESCRIPTOR_TYPE_MUTABLE_EXT; VkDescriptorType both[2] = {SB, SI}; VkMutableDescriptorTypeListEXT l[2] = {{0, nullptr}, {2, both}}; VkMutableDescriptorTypeCreateInfoEXT mi{VK_STRUCTURE_TYPE_MUTABLE_DESCRIPTOR_TYPE_CREATE_INFO_EXT, nullptr, 2, l};
    auto out = e.out(), src = e.bufv(pattern()); auto i = e.img(); auto v = pattern(); for (auto& x : v) x ^= 0xffffff; e.upload(i, v.data(), 16384);
    // One layout: the same binding holds a buffer in the first set and an image in the second.
    RawSet r{.b = {{0, SB, 1, VK_SHADER_STAGE_ALL, nullptr}, {1, MU, 1, VK_SHADER_STAGE_ALL, nullptr}}, .ln = &mi, .pn = &mi}; auto a = rawSet(e, r), b = rawSet(e, r); put(e, a, sb(0, out)); put(e, b, sb(0, out)); put(e, a, sb(1, src)); put(e, b, si(1, i));
    CS ca{e.comp("mutbuf.comp", a.pl), a}, cb{e.comp("mutimg.comp", b.pl), b}; e.frame = [=, &e](VkCommandBuffer c, float) { e.go(c, ca, 32); e.go(c, cb, 32); };
    e.check = [=, &e] { e.grid(out, [](uint32_t k) { return k < 2048 ? pat(k) : pat(k) ^ 0xffffff; }, "buffer half, image half"); };
}});
T.push_back({7, "variable_pointers", "VARIABLE POINTERS", {"variablePointers", "variablePointersStorageBuffer"}, {}, [](Env& e) {
    auto out = e.out(), a = e.bufv(pattern()); auto v = pattern(); for (auto& x : v) x ^= 0xffff00; auto b = e.bufv(v); auto p = e.cs("varptr.spvasm", {sb(0, out), sb(1, a), sb(2, b)});
    e.frame = [=, &e](VkCommandBuffer c, float) { e.go(c, p, 64); }; e.check = [=, &e] { e.grid(out, [](uint32_t i) { return pat(i) ^ (i & 1 ? 0xffff00 : 0) ^ (i & 2 ? 0xff : 0); }, "values read through selected pointers"); };
}});
T.push_back({7, "indexing_buffers", "NON-UNIFORM BUFFER INDEXING", {"shaderStorageBufferArrayNonUniformIndexing", "shaderUniformBufferArrayNonUniformIndexing", "descriptorBindingStorageBufferUpdateAfterBind", "descriptorBindingUniformBufferUpdateAfterBind"}, {}, [](Env& e) {
    auto out = e.out(), bad = e.bufv(std::vector<uint32_t>(4096, 0xbad)); std::vector<Slot> sl;
    for (uint32_t k = 0; k < 8; k++) { std::vector<uint32_t> v(512); for (uint32_t j = 0; j < 512; j++) v[j] = j | k << 12; sl.push_back({sb(1, bad), sb(1, e.bufv(v)), k}); sl.push_back({part(ub(2, bad), 16), ub(2, e.bufv(std::vector<uint32_t>{0xff000000u | k << 20, 0, 0, 0})), k}); }
    afterBind(e, "idxbuf.comp", {{1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 8, VK_SHADER_STAGE_ALL, nullptr}, {2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 8, VK_SHADER_STAGE_ALL, nullptr}}, out, sl);
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { uint32_t k = i & 7; return (i >> 3) + (k << 12) + (0xff000000u | (7 - k) << 20); }, "storage and uniform buffer arrays"); };
}});
T.push_back({7, "indexing_images", "NON-UNIFORM STORAGE IMAGE INDEXING", {"shaderStorageImageArrayNonUniformIndexing", "descriptorBindingStorageImageUpdateAfterBind"}, {}, [](Env& e) {
    auto out = e.out(); auto bad = dot(e, 0xbad); std::vector<Slot> sl; for (uint32_t k = 0; k < 8; k++) sl.push_back({si(1, bad), si(1, dot(e, colour(k))), k});
    afterBind(e, "idximg.comp", {{1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 8, VK_SHADER_STAGE_ALL, nullptr}}, out, sl); e.check = [=, &e] { e.grid(out, [](uint32_t i) { return colour(i & 7); }, "storage image array"); };
}});
T.push_back({7, "indexing_texel_buffers", "TEXEL BUFFER INDEXING", {"shaderUniformTexelBufferArrayNonUniformIndexing", "shaderStorageTexelBufferArrayNonUniformIndexing", "shaderUniformTexelBufferArrayDynamicIndexing", "shaderStorageTexelBufferArrayDynamicIndexing", "descriptorBindingUniformTexelBufferUpdateAfterBind", "descriptorBindingStorageTexelBufferUpdateAfterBind"}, {}, [](Env& e) {
    auto UT = VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, ST = VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER; auto out = e.out(); auto bad = texelView(e, e.bufv(std::vector<uint32_t>(512, 0xbad))); std::vector<Slot> sl;
    for (uint32_t k = 0; k < 8; k++) { std::vector<uint32_t> a(512), b(512); for (uint32_t j = 0; j < 512; j++) { a[j] = j | k << 12; b[j] = k << 20; } sl.push_back({texel(1, UT, bad), texel(1, UT, texelView(e, e.bufv(a))), k}); sl.push_back({texel(2, ST, bad), texel(2, ST, texelView(e, e.bufv(b))), k}); }
    PC p; p.a = 3; p.b = 5; afterBind(e, "idxtexel.comp", {{1, UT, 8, VK_SHADER_STAGE_ALL, nullptr}, {2, ST, 8, VK_SHADER_STAGE_ALL, nullptr}}, out, sl, p);
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { uint32_t k = i & 7; return (i >> 3) + (k << 12) + ((7 - k) << 20) + (3u << 12) + (5u << 20); }, "texel buffer arrays"); };
}});
T.push_back({7, "update_while_pending", "DESCRIPTOR UPDATES WHILE PENDING", {"descriptorBindingUpdateUnusedWhilePending", "descriptorBindingPartiallyBound", "timelineSemaphore"}, {}, [](Env& e) {
    auto SB = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; VkDescriptorBindingFlags fl[2] = {0, VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT | VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT}; VkDescriptorSetLayoutBindingFlagsCreateInfo fi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO, nullptr, 2, fl};
    auto out = e.out(), a = e.bufv(pattern()), bad = e.bufv(std::vector<uint32_t>(4096, 0xbad)); auto v = pattern(); for (auto& x : v) x ^= 0xff00ff; auto b = e.bufv(v); auto s = rawSet(e, {.b = {{0, SB, 1, VK_SHADER_STAGE_ALL, nullptr}, {1, SB, 2, VK_SHADER_STAGE_ALL, nullptr}}, .ln = &fi}); put(e, s, sb(0, out)); put(e, s, sb(1, a), 0);
    CS cs{e.comp("idxpend.comp", s.pl), s}; auto c = e.cmd(), c2 = e.cmd(); auto n = std::make_shared<uint64_t>(0); VkSemaphoreTypeCreateInfo ti{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, nullptr, VK_SEMAPHORE_TYPE_TIMELINE, 0}; VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &ti}; VkSemaphore sem; VK(vkCreateSemaphore(e.dev, &ci, nullptr, &sem)); e.defer([d = e.dev, sem] { vkDestroySemaphore(d, sem, nullptr); });
    auto rec = [=, &e](VkCommandBuffer x, uint32_t slot) { VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; VK(vkBeginCommandBuffer(x, &bi)); Env::bar(x); PC p; p.a = slot; e.go(x, cs, 32, 1, 1, p); Env::bar(x); VK(vkEndCommandBuffer(x)); };
    e.step = [=, &e](float) {
        put(e, s, sb(1, bad), 1); rec(c, 0); uint64_t go = ++*n; VkPipelineStageFlags w = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; VkTimelineSemaphoreSubmitInfo t{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, nullptr, 1, &go, 0, nullptr}; VkSubmitInfo i{VK_STRUCTURE_TYPE_SUBMIT_INFO, &t, 1, &sem, &w, 1, &c}; VK(vkQueueSubmit(e.vk.q, 1, &i, VK_NULL_HANDLE));
        put(e, s, sb(1, b), 1);                          // the set is in use by a submission that cannot finish yet, but this slot is not
        VkSemaphoreSignalInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO, nullptr, sem, go}; VK(vkSignalSemaphore(e.dev, &si)); rec(c2, 1); e.submit(c2);
    };
    e.check = [=, &e] { e.grid(out, [](uint32_t i) { return i < 2048 ? pat(i) : pat(i) ^ 0xff00ff; }, "both slots"); };
}});
T.push_back({7, "present_wait", "PRESENT ID AND WAIT", {"wsi", "presentId", "presentWait"}, {}, [](Env& e) { e.check = [&e] { e.wsi->session(0, [&](VkSwapchainKHR sc, const Wsi::Present& present) {
    for (uint64_t id : {5, 6, 9}) { VkPresentIdKHR pi{VK_STRUCTURE_TYPE_PRESENT_ID_KHR, nullptr, 1, &id}; VK(present(&pi)); VkResult r = vkWaitForPresentKHR(e.dev, sc, id, kShown); e.expect(e.obs(r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR), strf("waiting for present %d returned %d (is the window visible?)", (int)id, r)); }
    VkResult r = vkWaitForPresentKHR(e.dev, sc, 50, 1000000); e.expect(e.obs(r == VK_TIMEOUT), strf("waiting for a present that never happened returned %d", r));
}); }; }});
T.push_back({7, "present_wait2", "PRESENT ID 2 AND WAIT 2", {"wsi", "presentId2", "presentWait2"}, {}, [](Env& e) { e.check = [&e] {
    VkSurfaceCapabilitiesPresentWait2KHR w{VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_PRESENT_WAIT_2_KHR}; VkSurfaceCapabilitiesPresentId2KHR i{VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_PRESENT_ID_2_KHR, &w}; e.wsi->surfaceCaps(&i); if (!w.presentWait2Supported || !i.presentId2Supported) throw SkipTest("the window system lacks present id 2 or wait 2");
    e.wsi->session(VK_SWAPCHAIN_CREATE_PRESENT_ID_2_BIT_KHR | VK_SWAPCHAIN_CREATE_PRESENT_WAIT_2_BIT_KHR, [&](VkSwapchainKHR sc, const Wsi::Present& present) {
        auto wait = [&](uint64_t id, uint64_t ns) { VkPresentWait2InfoKHR wi{VK_STRUCTURE_TYPE_PRESENT_WAIT_2_INFO_KHR, nullptr, id, ns}; return vkWaitForPresent2KHR(e.dev, sc, &wi); };
        for (uint64_t id : {3, 4, 8}) { VkPresentId2KHR pi{VK_STRUCTURE_TYPE_PRESENT_ID_2_KHR, nullptr, 1, &id}; VK(present(&pi)); VkResult r = wait(id, kShown); e.expect(e.obs(r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR), strf("waiting for present %d returned %d (is the window visible?)", (int)id, r)); }
    });
}; }});
T.push_back({7, "present_timing", "PRESENTATION TIMING", {"wsi", "presentTiming", "presentId2", "presentWait2", "VK_KHR_calibrated_timestamps"}, {}, [](Env& e) { e.check = [&e] {
    VkSurfaceCapabilitiesPresentWait2KHR w2{VK_STRUCTURE_TYPE_SURFACE_CAPABILITIES_PRESENT_WAIT_2_KHR}; VkPresentTimingSurfaceCapabilitiesEXT cap{VK_STRUCTURE_TYPE_PRESENT_TIMING_SURFACE_CAPABILITIES_EXT, &w2}; e.wsi->surfaceCaps(&cap); if (!cap.presentTimingSupported || !w2.presentWait2Supported) throw SkipTest("the window system does not report presentation times");
    VkPresentStageFlagsEXT stage = 0; for (auto s : {VK_PRESENT_STAGE_IMAGE_FIRST_PIXEL_OUT_BIT_EXT, VK_PRESENT_STAGE_IMAGE_FIRST_PIXEL_VISIBLE_BIT_EXT, VK_PRESENT_STAGE_REQUEST_DEQUEUED_BIT_EXT, VK_PRESENT_STAGE_QUEUE_OPERATIONS_END_BIT_EXT}) if (!stage && cap.presentStageQueries & s) stage = s;
    if (!stage) throw SkipTest("the window system reports no presentation stage");
    e.wsi->session(VK_SWAPCHAIN_CREATE_PRESENT_TIMING_BIT_EXT | VK_SWAPCHAIN_CREATE_PRESENT_ID_2_BIT_KHR | VK_SWAPCHAIN_CREATE_PRESENT_WAIT_2_BIT_KHR, [&](VkSwapchainKHR sc, const Wsi::Present& present) {
        VK(vkSetSwapchainPresentTimingQueueSizeEXT(e.dev, sc, 8)); VkSwapchainTimeDomainPropertiesEXT dp{VK_STRUCTURE_TYPE_SWAPCHAIN_TIME_DOMAIN_PROPERTIES_EXT}; VK(vkGetSwapchainTimeDomainPropertiesEXT(e.dev, sc, &dp, nullptr)); std::vector<VkTimeDomainKHR> dom(dp.timeDomainCount); std::vector<uint64_t> ids(dp.timeDomainCount); dp.pTimeDomains = dom.data(); dp.pTimeDomainIds = ids.data(); VK(vkGetSwapchainTimeDomainPropertiesEXT(e.dev, sc, &dp, nullptr)); if (ids.empty()) throw std::runtime_error("no time domain for the swapchain");
        const uint64_t N = 4; std::vector<uint64_t> at(N + 1);
        for (uint64_t id = 1; id <= N; id++) { VkPresentTimingInfoEXT ti{VK_STRUCTURE_TYPE_PRESENT_TIMING_INFO_EXT}; ti.timeDomainId = ids[0]; ti.presentStageQueries = stage; VkPresentTimingsInfoEXT ts{VK_STRUCTURE_TYPE_PRESENT_TIMINGS_INFO_EXT, nullptr, 1, &ti}; VkPresentId2KHR pi{VK_STRUCTURE_TYPE_PRESENT_ID_2_KHR, &ts, 1, &id}; VK(present(&pi)); VkPresentWait2InfoKHR wi{VK_STRUCTURE_TYPE_PRESENT_WAIT_2_INFO_KHR, nullptr, id, kShown}; vkWaitForPresent2KHR(e.dev, sc, &wi); }
        size_t got = 0; for (int tries = 0; tries < 200 && got < N; tries++) {
            VkPresentStageTimeEXT st[8][4]{}; VkPastPresentationTimingEXT pt[8]; for (int k = 0; k < 8; k++) { pt[k] = {VK_STRUCTURE_TYPE_PAST_PRESENTATION_TIMING_EXT}; pt[k].presentStageCount = 4; pt[k].pPresentStages = st[k]; }
            VkPastPresentationTimingInfoEXT in{VK_STRUCTURE_TYPE_PAST_PRESENTATION_TIMING_INFO_EXT, nullptr, 0, sc}; VkPastPresentationTimingPropertiesEXT pr{VK_STRUCTURE_TYPE_PAST_PRESENTATION_TIMING_PROPERTIES_EXT}; pr.presentationTimingCount = 8; pr.pPresentationTimings = pt; VK(vkGetPastPresentationTimingEXT(e.dev, &in, &pr));
            for (uint32_t k = 0; k < pr.presentationTimingCount; k++) if (pt[k].reportComplete && pt[k].presentId >= 1 && pt[k].presentId <= N && pt[k].presentStageCount && !at[pt[k].presentId]) { at[pt[k].presentId] = st[k][0].time; got++; }
            if (got < N) e.pause(5);
        }
        e.eq(e.obs((uint32_t)got), (uint32_t)N, "presents with a reported time"); for (uint64_t k = 2; k <= N; k++) e.expect(e.obs(at[k] > at[k - 1]), strf("present %d was not shown after present %d", (int)k, (int)k - 1));
    });
}; }});
}
