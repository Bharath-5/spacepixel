// Base renderer (background, 3D cubes, 2D sprites), swapchain, and test lifecycle.
#include "backend/vulkan/bench.h"
#include "backend/vulkan/stress.h"
#include "backend/vulkan/swapchain.h"
#include <algorithm>
#include <memory>

Coverage buildCoverage(const Vk&, const Tests&);
std::string missingSide(const Vk&, const std::string&);
namespace {
constexpr uint32_t kFrames = 2, kMaxSpr = 6000, kMaxCube = 600;
struct Uniform { glm::mat4 vp; glm::vec4 tint; };
Tests collectTests() { auto s = Suite::all(); std::stable_sort(s.begin(), s.end(), [](auto& a, auto& b) { return a.sector < b.sector; }); Tests t; for (auto& x : s) x.fill(t); return t; }

class VulkanBackend final : public Backend {
    // Destroyed bottom-up: stress threads, swapchain, test, renderer, device.
    const Tests defs; Vk vk; std::unique_ptr<Env> base, env; std::unique_ptr<Swapchain> swap; std::unique_ptr<Stress> load; std::vector<TestInfo> infos; int cur = -1;
    Img scene, depth, effect; VkSampler smp{};
    struct Frame { VkCommandBuffer c{}; VkFence f{}; VkSemaphore acq{}; Buf spr, cube, uni, pic; Set set; bool pending = false; } fr[kFrames];
    VkQueryPool qp{}; uint32_t fi = 0;
    VkPipeline pBg{}, pCube{}, pSpr{};
    VkDriverId driverId{}; std::string name; std::vector<uint32_t> picture;   // shown while no Vulkan test is active; empty: none

    void drawScene(VkCommandBuffer c, Frame& f, const DrawList& d) {
        uint32_t ns = std::min<uint32_t>(kMaxSpr, d.sprites.size()), nc = std::min<uint32_t>(kMaxCube, d.cubes.size());
        std::memcpy(f.spr.map, d.sprites.data(), ns * sizeof(Sprite)); std::memcpy(f.cube.map, d.cubes.data(), nc * sizeof(Cube)); Uniform u{d.viewProj, glm::vec4(d.tint, 1)}; std::memcpy(f.uni.map, &u, sizeof u);
        PC p; p.t = d.time; p.x = d.warp; p.y = d.shake; p.a = d.sector; p.v[0] = kW; p.v[1] = kH;
        base->begin(c, scene, {0, 0, 0, 1}, &depth);
        base->bind(c, pBg, &f.set); base->pc(c, f.set.pl, p); vkCmdDraw(c, 3, 1, 0, 0);
        if (nc) { vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pCube); vkCmdDraw(c, 36, nc, 0, 0); }
        if (ns) { vkCmdBindPipeline(c, VK_PIPELINE_BIND_POINT_GRAPHICS, pSpr); vkCmdDraw(c, 6, ns, 0, 0); }
        base->end(c);
    }
    void showEffect(VkCommandBuffer c) {
        if (env->view) {
            auto& v = *env->view; VkImageBlit b{{1, 0, (uint32_t)env->viewLayer, 1}, {{0, 0, 0}, {(int)v.d.w, (int)v.d.h, 1}}, {1, 0, 0, 1}, {{0, 0, 0}, {64, 64, 1}}};
            vkCmdBlitImage(c, v.i, VK_IMAGE_LAYOUT_GENERAL, effect.i, VK_IMAGE_LAYOUT_GENERAL, 1, &b, VK_FILTER_NEAREST);
        } else if (env->viewBuf.b) { VkBufferImageCopy r{0, 0, 0, {1, 0, 0, 1}, {}, {64, 64, 1}}; vkCmdCopyBufferToImage(c, env->viewBuf.b, effect.i, VK_IMAGE_LAYOUT_GENERAL, 1, &r); }
        Env::bar(c);
    }
public:
    VulkanBackend(const Options& o, void* win, Tests t) : defs(std::move(t)), vk(o, win, defs) {
        base = std::make_unique<Env>(vk); Env& e = *base;
        for (auto& d : defs) infos.push_back({d.id, d.name, d.sector});
        scene = e.img({.w = kW, .h = kH}); depth = e.img({.f = VK_FORMAT_D32_SFLOAT, .w = kW, .h = kH}); effect = e.img(); smp = e.sampler(VK_FILTER_LINEAR);
        qp = e.queries(VK_QUERY_TYPE_TIMESTAMP, kFrames * 2);
        for (auto& f : fr) {
            f.c = e.cmd(); VkFenceCreateInfo ci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VK(vkCreateFence(vk.dev, &ci, nullptr, &f.f)); e.defer([d = vk.dev, x = f.f] { vkDestroyFence(d, x, nullptr); });
            VkSemaphoreCreateInfo sc{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO}; VK(vkCreateSemaphore(vk.dev, &sc, nullptr, &f.acq)); e.defer([d = vk.dev, x = f.acq] { vkDestroySemaphore(d, x, nullptr); });
            f.spr = e.buf(kMaxSpr * sizeof(Sprite)); f.cube = e.buf(kMaxCube * sizeof(Cube)); f.uni = e.buf(sizeof(Uniform)); f.pic = e.buf(16384);
            f.set = e.set({sb(0, f.spr), sb(1, f.cube), ub(2, f.uni), tx(3, effect, smp)});
        }
        auto pl = fr[0].set.pl;
        GP bg("fs.vert", "bg.frag", pl); bg.df = depth.d.f; pBg = e.gfx(bg);
        GP cu("cube.vert", "cube.frag", pl); cu.df = depth.d.f; cu.ds.depthTestEnable = cu.ds.depthWriteEnable = 1; pCube = e.gfx(cu);
        GP sp("sprite.vert", "sprite.frag", pl); sp.df = depth.d.f; sp.alpha(VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA); pSpr = e.gfx(sp);
        if (vk.surf) swap = std::make_unique<Swapchain>(vk, *base, scene, win, o.vsync);
        auto dp = vk.propsOf<VkPhysicalDeviceDriverProperties>(VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES);
        driverId = dp.driverID; name = strf("%s [%s %s]", vk.props.deviceName, dp.driverName, dp.driverInfo);
        if (driverId == VK_DRIVER_ID_INTEL_PROPRIETARY_WINDOWS) name.insert(name.size() - 1, strf(" %u.%u", vk.props.driverVersion >> 14, vk.props.driverVersion & 0x3fff));   // the last two parts of the version Windows shows, which its texts leave out
    }
    ~VulkanBackend() override { load.reset(); try { vk.idle(); } catch (std::exception&) {} }
    std::string deviceName() const override { return name; }
    std::string deviceTag() const override { return vk.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? "lavapipe" : vk.props.vendorID == 0x8086 ? "intel" : vk.props.vendorID == 0x1002 ? "amd" : vk.props.vendorID == 0x10DE ? "nvidia" : "gpu"; }
    std::string apiName() const override { return strf("Vulkan %u.%u.%u", VK_API_VERSION_MAJOR(vk.props.apiVersion), VK_API_VERSION_MINOR(vk.props.apiVersion), VK_API_VERSION_PATCH(vk.props.apiVersion)); }
    Driver driver() const override { return {driverId == VK_DRIVER_ID_NVIDIA_PROPRIETARY ? "nvidia" : driverId == VK_DRIVER_ID_INTEL_PROPRIETARY_WINDOWS ? "intel-windows" : driverId == VK_DRIVER_ID_INTEL_OPEN_SOURCE_MESA ? "intel-mesa" : driverId == VK_DRIVER_ID_MESA_LLVMPIPE ? "lavapipe" : "", name}; }
    bool uncapped() const override { return !swap || swap->uncapped(); }
    const std::vector<TestInfo>& tests() const override { return infos; }
    std::string skipReason(int i) override { for (auto& n : defs[i].need) if (auto m = vk.missing(n); !m.empty()) return m; for (auto& n : defs[i].side) if (auto m = missingSide(vk, n); !m.empty()) return m; return ""; }
    void valCheck() { if (vk.valErrors) { std::lock_guard l(vk.valLock); auto m = strf("%d validation error(s): %.400s", vk.valErrors.load(), vk.valFirst.c_str()); vk.valErrors = 0; throw std::runtime_error(m); } }
    void beginTest(int i) override {
        cur = i; vk.valErrors = 0; vk.idle();
        env = std::make_unique<Env>(vk); env->wsi = swap.get(); if (!defs[i].side.empty()) env->openSide(defs, defs[i].side); env->seen->start(); env->inject = vk.opt.injectFail == defs[i].id || vk.opt.injectFail == "all";
        env->run([&](VkCommandBuffer c) { VkClearColorValue k{{.05f, .1f, .2f, 1}}; auto r = effect.range(); vkCmdClearColorImage(c, effect.i, VK_IMAGE_LAYOUT_GENERAL, &k, 1, &r); });
        defs[i].fn(*env); env->verify(); valCheck();
        if (vk.opt.injectLost == defs[i].id) { vk.opt.injectLost.clear(); throw DeviceLost("simulated by --inject-lost"); }
        if (vk.opt.injectHang == defs[i].id) blockQueue();
        for (auto& f : fr) f.pending = false;   // no stale GPU times in the new window
    }
    // A queue that waits for a signal nobody sends: a hang without crashing the real GPU. Deliberately never cleaned up.
    void blockQueue() {
        VkSemaphoreTypeCreateInfo ti{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, nullptr, VK_SEMAPHORE_TYPE_TIMELINE, 0}; VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &ti}; VkSemaphore s; VK(vkCreateSemaphore(vk.dev, &ci, nullptr, &s));
        uint64_t v = 1; VkPipelineStageFlags w = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; VkTimelineSemaphoreSubmitInfo t{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, nullptr, 1, &v, 0, nullptr}; VkSubmitInfo i{VK_STRUCTURE_TYPE_SUBMIT_INFO, &t, 1, &s, &w}; VK(vkQueueSubmit(vk.q, 1, &i, VK_NULL_HANDLE));
    }
    void closeTest() { env.reset(); cur = -1; if (*vk.hung) throw DeviceHung("GPU did not finish while the test was cleaned up"); }
    void endTest() override { env->verify(); valCheck(); closeTest(); valCheck(); }   // the second check covers teardown
    Pictures evidence() override { return env ? env->seen->take() : Pictures{}; }
    void abortTest() override { closeTest(); vk.valErrors = 0; }
    void resized() override { if (swap) swap->invalidate(); }
    double render(const DrawList& d) override {
        Frame& f = fr[fi]; double ms = -1;
        // f.f is unsignalled only while the frame is in flight or before first use.
        if (f.c && started[fi]) {
            base->wait(f.f);
            uint64_t t[2]; if (f.pending && vk.qprops.timestampValidBits && vkGetQueryPoolResults(vk.dev, qp, fi * 2, 2, 16, t, 8, VK_QUERY_RESULT_64_BIT) == VK_SUCCESS) ms = vk.ticksToUs(t[0], t[1]) / 1000;
        }
        size_t live = env ? env->live() : 0;
        if (env && env->step) { env->step(d.time); env->raise(); }   // before acquiring, so a failure leaves the swapchain untouched
        uint32_t idx = 0; bool present = swap && swap->acquire(f.acq, idx);
        try { record(f, d, present, idx); }
        catch (...) { vkResetCommandBuffer(f.c, 0); if (present) swap->abandon(f.acq); throw; }
        if (env && env->live() != live) throw std::logic_error("test creates objects every frame");   // would leak for as long as the feature is shown
        VkPipelineStageFlags ws = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; VkSubmitInfo s{VK_STRUCTURE_TYPE_SUBMIT_INFO}; s.commandBufferCount = 1; s.pCommandBuffers = &f.c; VkSemaphore done = present ? swap->done(idx) : VK_NULL_HANDLE;
        if (present) { s.waitSemaphoreCount = 1; s.pWaitSemaphores = &f.acq; s.pWaitDstStageMask = &ws; s.signalSemaphoreCount = 1; s.pSignalSemaphores = &done; }
        VK(vk.submit(vk.q, s, f.f)); started[fi] = true; f.pending = true;
        if (present) swap->present(idx);
        fi = (fi + 1) % kFrames;
        valCheck();                                      // also between tests: an error in the base renderer must not go unnoticed
        return ms;
    }
    void record(Frame& f, const DrawList& d, bool present, uint32_t idx) {
        VK(vkResetFences(vk.dev, 1, &f.f)); started[fi] = false;
        VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT}; VK(vkBeginCommandBuffer(f.c, &b));
        vkCmdResetQueryPool(f.c, qp, fi * 2, 2); vkCmdWriteTimestamp(f.c, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp, fi * 2); Env::bar(f.c);
        if (env) { if (env->frame) env->frame(f.c, d.time); Env::bar(f.c); showEffect(f.c); }
        else if (!picture.empty()) { std::memcpy(f.pic.map, picture.data(), 16384); VkBufferImageCopy r{0, 0, 0, {1, 0, 0, 1}, {}, {64, 64, 1}}; vkCmdCopyBufferToImage(f.c, f.pic.b, effect.i, VK_IMAGE_LAYOUT_GENERAL, 1, &r); Env::bar(f.c); }
        drawScene(f.c, f, d); Env::bar(f.c);
        if (present) swap->blit(f.c, idx);
        vkCmdWriteTimestamp(f.c, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, fi * 2 + 1); VK(vkEndCommandBuffer(f.c));
    }
    void screenshot(const std::string& path) override {
        vk.idle(); Env e(vk); auto p = e.px(scene); std::FILE* f = std::fopen(path.c_str(), "wb"); if (!f) throw std::runtime_error("cannot write " + path);
        std::fprintf(f, "P6 %d %d 255\n", kW, kH); std::vector<uint8_t> o; o.reserve(p.size() * 3); for (auto x : p) { o.push_back(x); o.push_back(x >> 8); o.push_back(x >> 16); } bool ok = std::fwrite(o.data(), 1, o.size(), f) == o.size(); if (std::fclose(f) || !ok) throw std::runtime_error("cannot write " + path);
    }
    void stressStart() override {
        base->run([&](VkCommandBuffer c) { VkClearColorValue k{{.9f, .35f, .1f, 1}}; auto r = effect.range(); vkCmdClearColorImage(c, effect.i, VK_IMAGE_LAYOUT_GENERAL, &k, 1, &r); });
        load = std::make_unique<Stress>(vk); if (vk.opt.injectHang == "all") blockQueue();
    }
    StressState stress() const override { return load ? load->state() : StressState{}; }
    double gpuMemoryMB() override { return usedGpuMemoryMB(vk); }
    void stressStop() override { if (load) load->stop(); }
    void show(const uint32_t* rgba) { if (rgba) picture.assign(rgba, rgba + 4096); else picture.assign(4096, 0xff331a0d); }
    std::vector<BenchInfo> benches() const override { return benchList(); }
    BenchWork bench(size_t i) override { return makeBench(vk, i); }
    Coverage coverage() override { return buildCoverage(vk, defs); }
private:
    bool started[kFrames] = {};
};
}
void registerVulkanBackend(BackendRegistry& r) { r.add("vulkan", [](const Options& o, void* w) -> std::unique_ptr<Backend> { return std::make_unique<VulkanBackend>(o, w, collectTests()); }); }

// The same backend without tests, behind the smaller interface.
namespace {
class VulkanRenderer final : public Renderer {
    VulkanBackend b_;
public:
    VulkanRenderer(const Options& o, void* win) : b_(o, win, {}) { b_.show(nullptr); }
    bool uncapped() const override { return b_.uncapped(); }
    double render(const DrawList& d) override { return b_.render(d); }
    void resized() override { b_.resized(); }
    void screenshot(const std::string& p) override { b_.screenshot(p); }
    void show(const uint32_t* rgba) override { b_.show(rgba); }
};
}
std::unique_ptr<Renderer> createVulkanRenderer(const Options& o, void* win) {
    Options r = o; r.device = r.injectFail = r.injectLost = r.injectHang = ""; r.cpuFallback = true; return std::make_unique<VulkanRenderer>(r, win);   // those options are meant for the API under test
}
