#include "backend/opencl/stress.h"
#include <chrono>

namespace ocl {
namespace {
constexpr uint32_t kHashN = 65536, kMemWords = 4u << 20, kChunks = 64, kLinks = 12;
constexpr double kBatchMs = 8;
using Load = Stress::Load;
uint32_t hashOf(uint32_t i, uint32_t seed, uint32_t rounds) { uint32_t x = i * 2654435761u ^ seed; for (uint32_t r = 0; r < rounds; r++) { x = x * 1664525u + 1013904223u; x ^= x >> 13; } return x; }
uint32_t seedOf(size_t k) { return 0x9e3779b9u * (uint32_t)(k + 1); }
[[noreturn]] void wrong(const char* what, size_t i, uint32_t got, uint32_t want) { throw std::runtime_error(strf("%s: element %zu is 0x%08x, expected 0x%08x", what, i, got, want)); }
void same(Env& e, const Buf& b, const std::vector<uint32_t>& want, const char* what) { auto v = e.data<uint32_t>(b); for (size_t i = 0; i < want.size(); i++) if (v[i] != want[i]) wrong(what, i, v[i], want[i]); }
struct Job { virtual ~Job() = default; virtual void run(uint32_t n) = 0; };

// Long integer computation, compared with the same computation on the CPU.
struct ComputeJob : Job {
    Env& e; const Load& l; Buf out; cl_kernel k;
    ComputeJob(Env& e, const Load& l) : e(e), l(l), out(e.buf(kHashN * 4)), k(e.kernel("st_hash")) {}
    void go(uint32_t seed, uint32_t rounds) { e.go(e.args(k, out, seed, rounds), {kHashN}, {64}); e.endFrame(); }
    void run(uint32_t n) override { go(seedOf(n % 4), l.rounds); same(e, out, l.hash[n % 4], "compute result"); }
};
// Fills device memory, moves it around in pieces, reads all of it back.
struct MemoryJob : Job {
    Env& e; Buf a, b; cl_kernel k;
    MemoryJob(Env& e, const Load&) : e(e), a(e.buf(kMemWords * 4)), b(e.buf(kMemWords * 4)), k(e.kernel("st_fill")) {}
    void run(uint32_t n) override {
        const uint32_t w = kMemWords / kChunks, m = 2654435761u, x = seedOf(n); e.go(e.args(k, a, m, x), {kMemWords}, {64});
        for (uint32_t c = 0; c < kChunks; c++) CL(clEnqueueCopyBuffer(e.q, a.m, b.m, (kChunks - 1 - c) * w * 4ull, c * w * 4ull, w * 4ull, 0, nullptr, nullptr));
        e.endFrame(); auto v = e.data<uint32_t>(b); for (uint32_t i = 0; i < kMemWords; i++) { uint32_t s = (kChunks - 1 - i / w) * w + i % w, want = (s * m) ^ x; if (v[i] != want) wrong("copied memory", i, v[i], want); }
    }
};
// Creates and destroys programs, kernels, buffers and queues while other threads do the same.
struct ChurnJob : Job {
    Env& e; std::vector<uint32_t> want;
    ChurnJob(Env& e, const Load&) : e(e), want(4096) { for (uint32_t i = 0; i < 4096; i++) want[i] = hashOf(i, 77, 8); }
    void run(uint32_t) override { for (int k = 0; k < 4; k++) { Env t(e.cl); t.inject = e.inject; auto o = t.buf(16384); t.buf(1 << 20); t.go(t.args(t.kernel("st_hash"), o, 77u, 8u), {4096}, {64}); t.endFrame(); same(t, o, want, "result from new objects"); } }
};
// Commands on two queues, ordered only by events: x = x * odd + k, so a wrong order gives a wrong answer.
struct EventJob : Job {
    Env& e; Buf out; cl_kernel fill, step; cl_command_queue q2; std::vector<uint32_t> want;
    EventJob(Env& e, const Load&) : e(e), out(e.buf(16384)), fill(e.kernel("st_fill")), step(e.kernel("st_step")), q2(e.queue()), want(4096) { for (uint32_t i = 0; i < 4096; i++) { uint32_t x = i * 3; for (uint32_t k = 1; k < kLinks; k++) x = x * (2 * k + 3) + k; want[i] = x; } }
    void run(uint32_t) override {
        cl_event last = e.go(e.args(fill, out, 3u, 0u), {4096}, {64});
        for (uint32_t k = 1; k < kLinks; k++) { CL(clFlush(k & 1 ? e.q : q2)); last = e.go(e.args(step, out, 2 * k + 3, k), {4096}, {64}, {last}, k & 1 ? q2 : e.q); }
        CL(clFlush(q2)); e.sync(q2); e.endFrame(); same(e, out, want, "ordered commands");
    }
};
// All work-items add to the same few counters.
struct AtomicJob : Job {
    Env& e; Buf bins; cl_kernel k;
    AtomicJob(Env& e, const Load&) : e(e), bins(e.buf(64)), k(e.kernel("st_atomic")) {}
    void run(uint32_t) override { cl_uint z = 0; CL(clEnqueueFillBuffer(e.q, bins.m, &z, 4, 0, 64, 0, nullptr, nullptr)); e.go(e.args(k, bins), {kHashN}, {64}); e.endFrame(); same(e, bins, std::vector<uint32_t>(16, kHashN / 16), "counter"); }
};
template <class J> std::unique_ptr<Job> make(Env& e, const Load& l) { return std::make_unique<J>(e, l); }
const struct Kind { const char *id, *name; std::unique_ptr<Job> (*create)(Env&, const Load&); } kKinds[] = {
    {"compute", "Long computation, checked against the CPU", make<ComputeJob>}, {"memory", "16 MB of memory filled, moved, read back", make<MemoryJob>},
    {"churn", "Programs, kernels, buffers created and destroyed", make<ChurnJob>}, {"events", "Commands on two queues, ordered by events", make<EventJob>}, {"atomics", "Counters shared by all work-items", make<AtomicJob>},
};
class ClWorker final : public StressPool::Worker {
    Cl& cl_; Env e_; std::vector<std::unique_ptr<Job>> jobs_;
public:
    ClWorker(Cl& c, const Load& l) : cl_(c), e_(c) { for (auto& k : kKinds) jobs_.push_back(k.create(e_, l)); }
    void run(size_t k, uint32_t n) override { e_.inject = cl_.opt.injectFail == "all" || cl_.opt.injectFail == kKinds[k].id; try { cl_.guard([&] { jobs_[k]->run(n); }); } catch (DeviceHung&) { throw; } catch (...) { e_.discard(); throw; } }
};
}
Stress::Stress(Cl& cl) {
    {
        Env e(cl); ComputeJob c(e, load_); c.go(1, 1); auto ms = [&] { auto t = std::chrono::steady_clock::now(); c.go(1, load_.rounds); return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); };
        while (load_.rounds < 8192 && ms() < kBatchMs) load_.rounds *= 2;
        for (size_t k = 0; k < 4; k++) { load_.hash[k].resize(kHashN); for (uint32_t i = 0; i < kHashN; i++) load_.hash[k][i] = hashOf(i, seedOf(k), load_.rounds); }
    }
    std::vector<StressPool::JobInfo> info; for (auto& k : kKinds) info.push_back({k.id, k.name}); bool hang = cl.opt.injectHang == "all";
    pool_ = std::make_unique<StressPool>(std::move(info), [this, &cl, hang](unsigned w) -> std::unique_ptr<StressPool::Worker> {
        if (hang && w == 0) { auto e = mk([&](cl_int* r) { return clCreateUserEvent(cl.ctx, r); }); cl.wait(e); }   // an event nobody completes
        return std::make_unique<ClWorker>(cl, load_);
    }, cl.opt.test);
}
}
