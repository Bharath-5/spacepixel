#include "backend/d3d12/load.h"
#include <chrono>

namespace d12 {
namespace {
constexpr uint32_t kHashN = 65536, kPic = 512, kMemWords = 4u << 20, kChunks = 64, kCubes = 2000, kLinks = 12, kMul = 2654435761u, kBlockWords = 8u << 20;   // a held block: 32 MB
constexpr double kBatchMs = 8;
using Load = Stress::Load;
uint32_t hashOf(uint32_t i, uint32_t seed, uint32_t rounds) { uint32_t x = i * kMul ^ seed; for (uint32_t r = 0; r < rounds; r++) { x = x * 1664525u + 1013904223u; x ^= x >> 13; } return x; }
uint32_t seedOf(size_t k) { return 0x9e3779b9u * (uint32_t)(k + 1); }
[[noreturn]] void wrong(const char* what, size_t i, uint32_t got, uint32_t want) { throw std::runtime_error(strf("%s: element %zu is 0x%08x, expected 0x%08x", what, i, got, want)); }
void same(Env& e, const Buf& b, const std::vector<uint32_t>& want, const char* what) { auto v = e.data<uint32_t>(b); for (size_t i = 0; i < want.size(); i++) if (v[i] != want[i]) wrong(what, i, v[i], want[i]); }
PC args(uint32_t a, uint32_t u) { PC p; p.a = a; p.u[0] = u; return p; }
struct Job { virtual ~Job() = default; virtual void run(uint32_t n) = 0; };

// Long integer computation, compared with the same computation on the CPU.
struct ComputeJob : Job {
    Env& e; const Load& l; Buf out; Set s; Pso p;
    ComputeJob(Env& e, const Load& l) : e(e), l(l), out(e.buf(kHashN * 4)), s(e.set({.uav = {out}})), p(e.cs("st_hash")) {}
    void go(uint32_t seed, uint32_t rounds) { e.run([&](Cmd& c) { c.to(out, kUavState); e.go(c, p, s, kHashN / 64, 1, 1, args(rounds, seed)); }); }
    void run(uint32_t n) override { go(seedOf(n % 4), l.rounds); same(e, out, l.hash[n % 4], "compute result"); }
};
// Fills video memory, moves it around in pieces, reads all of it back.
struct MemoryJob : Job {
    Env& e; Buf a, b; Set s; Pso p;
    MemoryJob(Env& e, const Load&) : e(e), a(e.buf(kMemWords * 4)), b(e.buf(kMemWords * 4)), s(e.set({.uav = {a}})), p(e.cs("st_fill")) {}
    void run(uint32_t n) override {
        const uint32_t w = kMemWords / kChunks, x = seedOf(n);
        e.run([&](Cmd& c) { c.to(a, kUavState); e.go(c, p, s, kMemWords / 256, 1, 1, args(kMul, x)); c.to(a, kFrom); c.to(b, kTo); for (UINT k = 0; k < kChunks; k++) c->CopyBufferRegion(b.get(), k * w * 4, a.get(), (kChunks - 1 - k) * w * 4, w * 4); });
        auto v = e.data<uint32_t>(b); for (uint32_t i = 0; i < kMemWords; i++) { uint32_t q = (kChunks - 1 - i / w) * w + i % w, want = q * kMul ^ x; if (v[i] != want) wrong("copied memory", i, v[i], want); }
    }
};
// A crowded 3D scene with depth testing. The same scene must give exactly the same picture every time.
struct RenderJob : Job {
    Env& e; const Load& l; Tex color, depth; Pso p;
    RenderJob(Env& e, const Load& l) : e(e), l(l), color(e.tex({.w = kPic, .h = kPic})), depth(e.depth(DXGI_FORMAT_D32_FLOAT, kPic, kPic)) { Gp g("st_cube", "st_cube"); g.depth(); p = e.gfx(g); }
    uint64_t draw(uint32_t seed, uint32_t* covered = nullptr) {
        e.run([&](Cmd& c) { e.begin(c, color, {0, 0, 0, 0}, &depth); e.bind(c, p); e.pc(c, args(seed, 0)); c->DrawInstanced(36, kCubes, 0, 0); });
        uint64_t h = 1469598103934665603ull; uint32_t n = 0; for (uint32_t x : e.px(color)) { h = (h ^ x) * 1099511628211ull; n += x != 0; } if (covered) *covered = n; return h;
    }
    void run(uint32_t n) override { if (draw(n % 4) != l.picture[n % 4]) throw std::runtime_error("the same 3D scene gave a different picture"); }
};
// Creates and destroys pipelines, buffers, textures and descriptor heaps while other threads do the same.
struct ChurnJob : Job {
    Env& e; std::vector<uint32_t> want, texels;
    ChurnJob(Env& e, const Load&) : e(e), want(4096), texels(4096) { for (uint32_t i = 0; i < 4096; i++) { want[i] = hashOf(i, 77, 8); texels[i] = i * kMul; } }
    void run(uint32_t) override {
        for (int k = 0; k < 4; k++) {
            Env t(e.dx); t.inject = e.inject; auto o = t.buf(16384); auto s = t.set({.uav = {o}}); auto p = t.cs("st_hash"); t.buf(1 << 20); t.gfx(Gp("quad", "color")); auto i = t.tex({}, texels.data());
            t.run([&](Cmd& c) { c.to(o, kUavState); t.go(c, p, s, 64, 1, 1, args(8, 77)); }); same(t, o, want, "result from new objects"); if (t.px(i) != texels) throw std::runtime_error("a new texture lost its contents");
        }
    }
};
// A chain of small steps that alternates between the shared direct queue and a compute queue, ordered only by GPU fences.
// x = x * odd + k, so a step that runs too early gives a wrong answer.
struct SyncJob : Job {
    Env& e; Buf out; Set s; Pso fill, step; ComPtr<ID3D12CommandQueue> q; ComPtr<ID3D12Fence> f; uint64_t v = 0; std::vector<uint32_t> want; struct Link { ComPtr<ID3D12CommandAllocator> a; ComPtr<ID3D12GraphicsCommandList> l; }; std::array<Link, kLinks> links;
    SyncJob(Env& e, const Load&) : e(e), out(e.buf(16384)), s(e.set({.uav = {out}})), fill(e.cs("st_fill")), step(e.cs("st_step")), want(4096) {
        D3D12_COMMAND_QUEUE_DESC d{D3D12_COMMAND_LIST_TYPE_COMPUTE, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0}; HR12(e.dev->CreateCommandQueue(&d, IID_PPV_ARGS(&q))); HR12(e.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&f)));
        for (uint32_t k = 0; k < kLinks; k++) { auto t = k & 1 ? D3D12_COMMAND_LIST_TYPE_COMPUTE : D3D12_COMMAND_LIST_TYPE_DIRECT; auto& x = links[k]; HR12(e.dev->CreateCommandAllocator(t, IID_PPV_ARGS(&x.a))); HR12(e.dev->CreateCommandList(0, t, x.a.Get(), nullptr, IID_PPV_ARGS(&x.l))); HR12(x.l->Close()); }
        for (uint32_t i = 0; i < 4096; i++) { uint32_t x = i * 3; for (uint32_t k = 1; k < kLinks; k++) x = x * (2 * k + 3) + k; want[i] = x; }
    }
    ~SyncJob() override { try { if (!e.dx.hung) e.dx.wait(f.Get(), v); } catch (std::exception&) {} }
    void run(uint32_t) override {
        e.dx.wait(f.Get(), v);
        for (uint32_t k = 0; k < kLinks; k++) {
            auto& x = links[k]; HR12(x.a->Reset()); HR12(x.l->Reset(x.a.Get(), nullptr)); Cmd c(x.l.Get()); c.to(out, kUavState); e.go(c, k ? step : fill, s, k ? 64 : 16, 1, 1, args(2 * k + 3, k)); HR12(x.l->Close());
            auto* on = k & 1 ? q.Get() : e.dx.queue.Get(); ID3D12CommandList* l = x.l.Get(); if (k) HR12(on->Wait(f.Get(), v)); on->ExecuteCommandLists(1, &l); HR12(on->Signal(f.Get(), ++v));
        }
        e.dx.wait(f.Get(), v); same(e, out, want, "steps ordered by fences");
    }
};
// Holds a large part of the GPU memory for the whole run. Every visit checks one block and gives it new contents.
struct FillJob : Job {
    Env& e; Stress::Held& h; Buf out, start; std::vector<Set> sets; Pso p;
    FillJob(Env& e, Stress::Held& h) : e(e), h(h), p(e.cs("st_check")) { const uint32_t z[2] = {0, ~0u}; out = e.buf(8); start = e.host(8, z); }
    void run(uint32_t) override {
        size_t k = h.next++ % h.blocks.size(); auto& b = *h.blocks[k]; std::lock_guard l(b.lock); PC a = args(kMul, b.seed); a.u[1] = b.seed * 1664525u + 1013904223u; Env t(e.dx); auto s = t.set({.uav = {b.mem, out}});
        t.run([&](Cmd& c) { c.to(out, kTo); c->CopyBufferRegion(out.get(), 0, start.get(), 0, 8); c.to(out, kUavState); c.to(b.mem, kUavState); t.go(c, p, s, kBlockWords / 256, 1, 1, a); }); b.seed = a.u[1];
        auto v = e.data<uint32_t>(out); if (v[0]) throw std::runtime_error(strf("%u of %u values changed in held memory block %zu, first at %u", v[0], kBlockWords, k, v[1]));
    }
};
template <class J> std::unique_ptr<Job> make(Env& e, const Load& l) { return std::make_unique<J>(e, l); }
const struct Kind { const char *id, *name; std::unique_ptr<Job> (*create)(Env&, const Load&); } kKinds[] = {
    {"compute", "Long computation, checked against the CPU", make<ComputeJob>}, {"memory", "16 MB of video memory filled, moved, read back", make<MemoryJob>},
    {"render", "Crowded 3D scene, must repeat exactly", make<RenderJob>}, {"churn", "Pipelines, textures, buffers created and destroyed", make<ChurnJob>}, {"sync", "Steps on two queues, ordered by fences", make<SyncJob>},
};
class DxWorker final : public StressPool::Worker {
    Dx& dx_; Env e_; std::vector<std::unique_ptr<Job>> jobs_;
public:
    DxWorker(Dx& d, const Load& l, Stress::Held& h) : dx_(d), e_(d) { for (auto& k : kKinds) jobs_.push_back(k.create(e_, l)); if (!h.blocks.empty()) jobs_.push_back(std::make_unique<FillJob>(e_, h)); }
    void run(size_t k, uint32_t n) override { e_.inject = dx_.opt.injectFail == "all" || dx_.opt.injectFail == (k < std::size(kKinds) ? kKinds[k].id : "fill"); jobs_[k]->run(n); }
};
bool budget(const Dx& dx, double& used, double& free) {
    ComPtr<IDXGIAdapter3> a; if (FAILED(dx.adapter.As(&a))) return false; used = free = 0;
    // An integrated GPU has little or no memory of its own: count the shared memory as well, but fill only one kind.
    for (auto g : {DXGI_MEMORY_SEGMENT_GROUP_LOCAL, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL}) { DXGI_QUERY_VIDEO_MEMORY_INFO i{}; if (FAILED(a->QueryVideoMemoryInfo(0, g, &i))) return false; used += (double)i.CurrentUsage; if (g == DXGI_MEMORY_SEGMENT_GROUP_LOCAL && i.Budget > i.CurrentUsage) free = (double)(i.Budget - i.CurrentUsage); }
    return true;
}
}
double usedGpuMemoryMB(const Dx& dx) { double u, f; return budget(dx, u, f) ? u / 1048576 : -1; }
void Stress::hold(Dx& dx) {
    double used, free; if (!budget(dx, used, free)) throw std::runtime_error("--fill-memory: the driver does not say how much memory is free"); size_t n = (size_t)(free * dx.opt.fillMemory / 100 / (kBlockWords * 4.));
    if (!n) throw std::runtime_error("--fill-memory: less than one 32 MB block would be filled"); Env first(dx); auto p = first.cs("st_fill");
    for (size_t k = 0; k < n; k++) {
        auto b = std::make_unique<Block>(); Env e(dx); auto d = Env::bufDesc(kBlockWords * 4, kUav); auto h = Env::heap(D3D12_HEAP_TYPE_DEFAULT); HRESULT r = dx.dev->CreateCommittedResource(&h, D3D12_HEAP_FLAG_NONE, &d, kCommon, nullptr, IID_PPV_ARGS(&b->mem.r));
        if (r == E_OUTOFMEMORY && k) { std::printf("NOTE: the driver gave only %zu MB of the %zu MB wanted\n", k * 32, n * 32); break; } HR12(r);   // full earlier than promised: carry on with that
        b->mem.track = std::make_shared<Res::Track>(); b->mem.buffer = true; b->mem.size = kBlockWords * 4; b->seed = seedOf(k); auto s = e.set({.uav = {b->mem}}); e.run([&](Cmd& c) { c.to(b->mem, kUavState); e.go(c, p, s, kBlockWords / 256, 1, 1, args(kMul, b->seed)); }); held_.blocks.push_back(std::move(b));
    }
}
Stress::Stress(Dx& dx) {
    {   // Scale the work to this GPU, then record the reference answers before anything runs in parallel.
        Env e(dx); ComputeJob c(e, load_); RenderJob r(e, load_); c.go(1, 1); auto ms = [&] { auto t = std::chrono::steady_clock::now(); c.go(1, load_.rounds); return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); };
        while (load_.rounds < 8192 && ms() < kBatchMs) load_.rounds *= 2;
        for (size_t k = 0; k < 4; k++) {
            load_.hash[k].resize(kHashN); for (uint32_t i = 0; i < kHashN; i++) load_.hash[k][i] = hashOf(i, seedOf(k), load_.rounds);
            uint32_t covered = 0; load_.picture[k] = r.draw((uint32_t)k, &covered); if (covered < kPic * kPic / 10) throw std::runtime_error("the stress scene is nearly empty");
        }
    }
    std::vector<StressPool::JobInfo> info; for (auto& k : kKinds) info.push_back({k.id, k.name});
    if (dx.opt.fillMemory) { hold(dx); info.push_back({"fill", strf("%zu MB of GPU memory held, checked in turn", held_.blocks.size() * 32)}); }
    pool_ = std::make_unique<StressPool>(std::move(info), [this, &dx](unsigned) { return std::make_unique<DxWorker>(dx, load_, held_); }, dx.opt.test);
}
}
