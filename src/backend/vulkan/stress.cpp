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
template <class J> std::unique_ptr<Job> make(Env& e, const Load& l) { return std::make_unique<J>(e, l); }
const struct Kind { const char *id, *name; std::unique_ptr<Job> (*create)(Env&, const Load&); bool computeOnly = false; } kKinds[] = {
    {"compute", "Long computation, checked against the CPU", make<ComputeJob>, true},
    {"memory", "16 MB of video memory filled, moved, read back", make<MemoryJob>, true},
    {"render", "Crowded 3D scene, must repeat exactly", make<RenderJob>},
    {"churn", "Pipelines, images, buffers created and destroyed", make<ChurnJob>},
    {"sync", "Chained submissions across queues", make<SyncJob>},
};
template <class F> double ms(F f) { auto t = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); }
}

Stress::Stress(Vk& vk) : vk_(vk), counts_(std::size(kKinds)) {
    {   // Scale the work to this GPU, then record the reference answers before anything runs in parallel.
        Env e(vk); ComputeJob c(e, load_); RenderJob r(e, load_); c.go(1, 1); r.draw(0, 1);
        while (load_.rounds < 8192 && ms([&] { c.go(1, load_.rounds); }) < kBatchMs) load_.rounds *= 2;
        while (load_.cubes < 65536 && ms([&] { r.draw(0, load_.cubes); }) < kBatchMs) load_.cubes *= 2;
        for (size_t k = 0; k < 4; k++) {
            load_.hash[k].resize(kHashN); for (uint32_t i = 0; i < kHashN; i++) load_.hash[k][i] = hashOf(i, seedOf(k), load_.rounds);
            uint32_t covered = 0; load_.picture[k] = r.draw((uint32_t)k, load_.cubes, &covered); if (covered < kPic * kPic / 10) throw std::runtime_error("the stress scene is nearly empty");
        }
    }
    unsigned n = std::clamp(std::thread::hardware_concurrency(), 4u, 8u);
    try { for (unsigned i = 0; i < n; i++) threads_.emplace_back([this, i] { worker(i); }); } catch (...) { stop(); throw; }
}
void Stress::stop() { stop_ = true; for (auto& t : threads_) if (t.joinable()) t.join(); }
void Stress::worker(unsigned w) {
    auto die = [&](const std::exception& x, bool hung) { std::lock_guard g(m_); if (fatal_.empty()) { fatal_ = x.what(); hung_ = hung; } stop_ = true; };
    try {
        Env e(vk_, w & 1 ? vk_.q2 : vk_.q); std::unique_ptr<Env> ec; if (w & 1 && vk_.qc) ec = std::make_unique<Env>(vk_, vk_.qc, vk_.cf);
        std::vector<std::unique_ptr<Job>> jobs; for (auto& k : kKinds) jobs.push_back(k.create(ec && k.computeOnly ? *ec : e, load_));   // half the threads use the separate compute queue, if there is one
        for (uint32_t n = w; !stop_; n++) {              // each thread starts at a different job, so all kinds overlap
            size_t k = n % jobs.size(); auto& c = counts_[k]; e.inject = vk_.opt.injectFail == "all" || vk_.opt.injectFail == kKinds[k].id; if (ec) ec->inject = e.inject;
            try { jobs[k]->run(n); c.runs++; }
            catch (DeviceLost&) { throw; }
            catch (std::exception& x) { std::lock_guard g(m_); if (!c.failures++) c.error = x.what(); }
        }
    } catch (DeviceHung& x) { die(x, true); } catch (std::exception& x) { die(x, false); }
}
StressState Stress::state() const {
    std::lock_guard g(m_); if (!fatal_.empty()) { if (hung_) throw DeviceHung(fatal_); throw DeviceLost(fatal_); }
    StressState s; s.threads = (int)threads_.size(); for (size_t i = 0; i < counts_.size(); i++) s.jobs.push_back({kKinds[i].id, kKinds[i].name, counts_[i].runs, counts_[i].failures, counts_[i].error}); return s;
}
