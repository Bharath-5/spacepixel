#include "backend/vulkan/stress.h"
#include <chrono>

namespace {
constexpr uint32_t kHashN = 65536, kPic = 512, kMemWords = 4u << 20, kChunks = 64;
constexpr double kBatchMs = 8;                           // GPU time per batch: long enough to load the GPU, short enough to keep the desktop alive
using Load = Stress::Load;
uint32_t hashOf(uint32_t i, uint32_t seed, uint32_t rounds) { uint32_t x = i * 2654435761u ^ seed; for (uint32_t r = 0; r < rounds; r++) { x = x * 1664525u + 1013904223u; x ^= x >> 13; } return x; }
uint32_t seedOf(size_t k) { return 0x9e3779b9u * (uint32_t)(k + 1); }
[[noreturn]] void wrong(const char* what, size_t i, uint32_t got, uint32_t want) { throw std::runtime_error(strf("%s: element %zu is 0x%08x, expected 0x%08x", what, i, got, want)); }
void same(Env& e, const Buf& b, const std::vector<uint32_t>& want, const char* what) { auto v = e.data<uint32_t>(b); for (size_t i = 0; i < want.size(); i++) if (v[i] != want[i]) wrong(what, i, v[i], want[i]); }

struct Job { virtual ~Job() = default; virtual void run(uint32_t n) = 0; };

// Long integer computation, compared with the same computation on the CPU.
struct ComputeJob : Job {
    Env& e; const Load& l; Buf out; CS cs;
    ComputeJob(Env& e, const Load& l) : e(e), l(l), out(e.buf(kHashN * 4)), cs(e.cs("st_hash.comp", {sb(0, out)})) {}
    void go(uint32_t seed, uint32_t rounds) { PC p; p.a = rounds; p.b = seed; e.run([&](VkCommandBuffer c) { e.go(c, cs, kHashN / 64, 1, 1, p); }); }
    void run(uint32_t n) override { go(seedOf(n % 4), l.rounds); same(e, out, l.hash[n % 4], "compute result"); }
};
// Fills video memory, moves it around in pieces, reads all of it back.
struct MemoryJob : Job {
    Env& e; Buf a, b, host; CS fill;
    MemoryJob(Env& e, const Load&) : e(e), a(e.vram(kMemWords * 4)), b(e.vram(kMemWords * 4)), host(e.buf(kMemWords * 4)), fill(e.cs("st_fill.comp", {sb(0, a)})) {}
    void run(uint32_t n) override {
        PC p; p.a = 2654435761u; p.b = seedOf(n); const uint32_t w = kMemWords / kChunks; std::array<VkBufferCopy, kChunks> r; for (uint32_t k = 0; k < kChunks; k++) r[k] = {(kChunks - 1 - k) * w * 4ull, k * w * 4ull, w * 4ull};
        e.run([&](VkCommandBuffer c) { e.go(c, fill, kMemWords / 256, 1, 1, p); Env::bar(c); vkCmdCopyBuffer(c, a.b, b.b, kChunks, r.data()); Env::bar(c); VkBufferCopy all{0, 0, kMemWords * 4ull}; vkCmdCopyBuffer(c, b.b, host.b, 1, &all); });
        auto v = e.data<uint32_t>(host); for (uint32_t i = 0; i < kMemWords; i++) { uint32_t s = (kChunks - 1 - i / w) * w + i % w, want = s * p.a ^ p.b; if (v[i] != want) wrong("copied memory", i, v[i], want); }
    }
};
// A crowded 3D scene with depth testing. The same scene must give exactly the same picture every time.
struct RenderJob : Job {
    Env& e; const Load& l; Img color, depth; VkPipelineLayout pl; VkPipeline p; Buf host;
    RenderJob(Env& e, const Load& l) : e(e), l(l), color(e.img({.w = kPic, .h = kPic})), depth(e.img({.f = VK_FORMAT_D32_SFLOAT, .w = kPic, .h = kPic})), pl(e.layout()), host(e.buf(kPic * kPic * 4)) {
        GP g("st_cube.vert", "st_cube.frag", pl); g.df = depth.d.f; g.ds.depthTestEnable = g.ds.depthWriteEnable = 1; p = e.gfx(g);
    }
    uint64_t draw(uint32_t seed, uint32_t cubes, uint32_t* covered = nullptr) {
        PC k; k.a = seed; k.b = cubes; VkBufferImageCopy r{0, 0, 0, {1, 0, 0, 1}, {}, {kPic, kPic, 1}};
        e.run([&](VkCommandBuffer c) { e.begin(c, color, {0, 0, 0, 0}, &depth); e.bind(c, p); e.pc(c, pl, k); vkCmdDraw(c, 36, cubes, 0, 0); e.end(c); Env::bar(c); vkCmdCopyImageToBuffer(c, color.i, VK_IMAGE_LAYOUT_GENERAL, host.b, 1, &r); });
        uint64_t h = 1469598103934665603ull; uint32_t n = 0; for (uint32_t x : e.data<uint32_t>(host)) { h = (h ^ x) * 1099511628211ull; n += x != 0; } if (covered) *covered = n; return h;
    }
    void run(uint32_t n) override { if (draw((uint32_t)(n % 4), l.cubes) != l.picture[n % 4]) throw std::runtime_error("the same 3D scene gave a different picture"); }
};
// Creates and destroys pipelines, buffers, images and descriptors while other threads do the same.
struct ChurnJob : Job {
    Env& e; std::vector<uint32_t> want, texels;
    ChurnJob(Env& e, const Load&) : e(e), want(4096), texels(64 * 64) { for (uint32_t i = 0; i < 4096; i++) { want[i] = hashOf(i, 77, 8); texels[i] = i * 2654435761u; } }
    void run(uint32_t) override {
        Env t(e.vk, e.queue); t.inject = e.inject; PC p; p.a = 8; p.b = 77;
        for (int k = 0; k < 4; k++) {
            auto o = t.buf(16384); auto cs = t.cs("st_hash.comp", {sb(0, o)}); auto i = t.img(); t.sampler(VK_FILTER_LINEAR); GP g("quad.vert", "color.frag", t.layout()); t.gfx(g);
            t.run([&](VkCommandBuffer c) { t.go(c, cs, 64, 1, 1, p); }); same(t, o, want, "result from new objects"); t.upload(i, texels.data(), 16384); if (t.px(i) != texels) throw std::runtime_error("a new image lost its contents");
        }
    }
};
// Chains of submissions that hop between queues, ordered only by a timeline semaphore.
struct SyncJob : Job {
    static constexpr uint32_t kLinks = 12;
    Env& e; Buf out; VkSemaphore sem{}; std::array<VkCommandBuffer, kLinks> c; std::vector<uint32_t> want; uint64_t v = 0;
    SyncJob(Env& e, const Load&) : e(e), out(e.buf(16384)), want(4096) {
        VkSemaphoreTypeCreateInfo ti{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO, nullptr, VK_SEMAPHORE_TYPE_TIMELINE, 0}; VkSemaphoreCreateInfo ci{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &ti}; VK(vkCreateSemaphore(e.dev, &ci, nullptr, &sem)); e.defer([d = e.dev, s = sem] { vkDestroySemaphore(d, s, nullptr); });
        auto first = e.cs("st_fill.comp", {sb(0, out)}), next = e.cs("st_step.comp", {sb(0, out)});   // x = x * odd + k: wrong order gives a wrong answer
        for (uint32_t k = 0; k < kLinks; k++) { c[k] = e.cmd(); VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO}; VK(vkBeginCommandBuffer(c[k], &b)); Env::bar(c[k]); PC p; p.a = 2 * k + 3; p.b = k; e.go(c[k], k ? next : first, k ? 64 : 16, 1, 1, p); Env::bar(c[k]); VK(vkEndCommandBuffer(c[k])); }
        for (uint32_t i = 0; i < 4096; i++) { uint32_t x = i * 3; for (uint32_t k = 1; k < kLinks; k++) x = x * (2 * k + 3) + k; want[i] = x; }
    }
    void run(uint32_t) override {
        for (uint32_t k = 0; k < kLinks; k++) {
            uint64_t from = v, to = ++v; VkPipelineStageFlags w = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT; VkTimelineSemaphoreSubmitInfo t{VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, nullptr, 1, &from, 1, &to}; VkSubmitInfo i{VK_STRUCTURE_TYPE_SUBMIT_INFO, &t, 1, &sem, &w, 1, &c[k], 1, &sem};
            VK(e.vk.submit(k & 1 ? e.vk.q2 : e.vk.q, i));
        }
        VkSemaphoreWaitInfo wi{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO, nullptr, 0, 1, &sem, &v};
        if (VK(vkWaitSemaphores(e.dev, &wi, (uint64_t)(e.vk.opt.gpuTimeout * 1e9))) == VK_TIMEOUT) { *e.vk.hung = true; throw DeviceHung("a chain of submissions did not finish"); }
        same(e, out, want, "ordered submissions");
    }
};
// Holds a large part of the GPU memory for the whole run. Every visit checks one block and gives it new contents.
constexpr uint32_t kBlockWords = 8u << 20;               // 32 MB
struct FillJob : Job {
    Env& e; Stress::Held& h; Buf out; std::vector<CS> cs; 
    FillJob(Env& e, Stress::Held& h) : e(e), h(h), out(e.buf(8)) { for (auto& b : h.blocks) cs.push_back(e.cs("st_check.comp", {sb(0, b->mem), sb(1, out)})); }
    void run(uint32_t) override {
        size_t k = h.next++ % h.blocks.size(); auto& b = *h.blocks[k]; std::lock_guard l(b.lock); uint32_t start[2] = {0, ~0u}; std::memcpy(out.map, start, 8);
        PC p; p.a = 2654435761u; p.b = b.seed; p.c = b.seed * 1664525u + 1013904223u; e.run([&](VkCommandBuffer c) { Env::bar(c); e.go(c, cs[k], kBlockWords / 256, 1, 1, p); Env::bar(c); }); b.seed = p.c;
        auto v = e.data<uint32_t>(out); if (v[0]) throw std::runtime_error(strf("%u of %u values changed in held memory block %zu, first at %u", v[0], kBlockWords, k, v[1]));
    }
};
template <class J> std::unique_ptr<Job> make(Env& e, const Load& l) { return std::make_unique<J>(e, l); }
const struct Kind { const char *id, *name; std::unique_ptr<Job> (*create)(Env&, const Load&); bool computeOnly = false; } kKinds[] = {
    {"compute", "Long computation, checked against the CPU", make<ComputeJob>, true},
    {"memory", "16 MB of video memory filled, moved, read back", make<MemoryJob>, true},
    {"render", "Crowded 3D scene, must repeat exactly", make<RenderJob>},
    {"churn", "Pipelines, images, buffers created and destroyed", make<ChurnJob>},
    {"sync", "Chained submissions across queues", make<SyncJob>},
};
class VkWorker final : public StressPool::Worker {
    Vk& vk_; Env e_; std::unique_ptr<Env> compute_; std::vector<std::unique_ptr<Job>> jobs_;   // jobs go before the objects they use
public:
    VkWorker(Vk& vk, const Load& l, Stress::Held& h, unsigned w) : vk_(vk), e_(vk, w & 1 ? vk.q2 : vk.q) {
        if (w & 1 && vk.qc) compute_ = std::make_unique<Env>(vk, vk.qc, vk.cf);   // half the threads use the separate compute queue, if there is one
        for (auto& k : kKinds) jobs_.push_back(k.create(compute_ && k.computeOnly ? *compute_ : e_, l));
        if (!h.blocks.empty()) jobs_.push_back(std::make_unique<FillJob>(e_, h));
    }
    void run(size_t k, uint32_t n) override { bool bad = vk_.opt.injectFail == "all" || vk_.opt.injectFail == (k < std::size(kKinds) ? kKinds[k].id : "fill"); e_.inject = bad; if (compute_) compute_->inject = bad; jobs_[k]->run(n); }
};
template <class F> double ms(F f) { auto t = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
}

void Stress::hold(Vk& vk) {
    double free = freeGpuMemory(vk); if (free < 0) throw std::runtime_error("--fill-memory needs VK_EXT_memory_budget, to know how much memory is free"); size_t n = (size_t)(free * vk.opt.fillMemory / 100 / (kBlockWords * 4.));
    if (!n) throw std::runtime_error("--fill-memory: less than one 32 MB block would be filled"); held_.env = std::make_unique<Env>(vk); Env& e = *held_.env;
    for (size_t k = 0; k < n; k++) {
        auto b = std::make_unique<Block>(); try { b->mem = e.vram(kBlockWords * 4ull); } catch (VkError&) { if (!k) throw; std::printf("NOTE: the driver gave only %zu MB of the %zu MB wanted\n", k * 32, n * 32); break; }   // full earlier than promised: carry on with that
        b->seed = seedOf(k); auto s = e.cs("st_fill.comp", {sb(0, b->mem)}); PC p; p.a = 2654435761u; p.b = b->seed; e.run([&](VkCommandBuffer c) { e.go(c, s, kBlockWords / 256, 1, 1, p); Env::bar(c); }); held_.blocks.push_back(std::move(b));
    }
}
Stress::Stress(Vk& vk) {
    {   // Scale the work to this GPU, then record the reference answers before anything runs in parallel.
        Env e(vk); ComputeJob c(e, load_); RenderJob r(e, load_); c.go(1, 1); r.draw(0, 1);
        while (load_.rounds < 8192 && ms([&] { c.go(1, load_.rounds); }) < kBatchMs) load_.rounds *= 2;
        while (load_.cubes < 65536 && ms([&] { r.draw(0, load_.cubes); }) < kBatchMs) load_.cubes *= 2;
        for (size_t k = 0; k < 4; k++) {
            load_.hash[k].resize(kHashN); for (uint32_t i = 0; i < kHashN; i++) load_.hash[k][i] = hashOf(i, seedOf(k), load_.rounds);
            uint32_t covered = 0; load_.picture[k] = r.draw((uint32_t)k, load_.cubes, &covered); if (covered < kPic * kPic / 10) throw std::runtime_error("the stress scene is nearly empty");
        }
    }
    std::vector<StressPool::JobInfo> info; for (auto& k : kKinds) info.push_back({k.id, k.name});
    if (vk.opt.fillMemory) { hold(vk); info.push_back({"fill", strf("%zu MB of GPU memory held, checked in turn", held_.blocks.size() * 32)}); }
    pool_ = std::make_unique<StressPool>(std::move(info), [this, &vk](unsigned w) { return std::make_unique<VkWorker>(vk, load_, held_, w); }, vk.opt.test);
}

static bool budget(const Vk& vk, VkPhysicalDeviceMemoryBudgetPropertiesEXT& b, VkPhysicalDeviceMemoryProperties& m) {
    if (!vk.allExts.count("VK_EXT_memory_budget")) return false;
    b = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT}; VkPhysicalDeviceMemoryProperties2 p{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2, &b}; vkGetPhysicalDeviceMemoryProperties2(vk.pd, &p); m = p.memoryProperties; return true;
}
double usedGpuMemoryMB(const Vk& vk) { VkPhysicalDeviceMemoryBudgetPropertiesEXT b; VkPhysicalDeviceMemoryProperties m; if (!budget(vk, b, m)) return -1; double s = 0; for (uint32_t i = 0; i < m.memoryHeapCount; i++) s += (double)b.heapUsage[i]; return s / 1048576; }
double freeGpuMemory(const Vk& vk) {
    VkPhysicalDeviceMemoryBudgetPropertiesEXT b; VkPhysicalDeviceMemoryProperties m; if (!budget(vk, b, m)) return -1; uint32_t h = 0; VkDeviceSize most = 0;
    for (uint32_t i = 0; i < m.memoryHeapCount; i++) if (m.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT && m.memoryHeaps[i].size > most) { most = m.memoryHeaps[i].size; h = i; }
    return b.heapBudget[h] > b.heapUsage[h] ? (double)(b.heapBudget[h] - b.heapUsage[h]) : 0;
}
