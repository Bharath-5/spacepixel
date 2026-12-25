#include "backend/d3d11/stress.h"
#include <chrono>

namespace dx {
namespace {
constexpr uint32_t kHashN = 65536, kPic = 512, kMemWords = 4u << 20, kChunks = 64, kCubes = 2000, kLinks = 12;
constexpr double kBatchMs = 8;
using Load = Stress::Load;
uint32_t hashOf(uint32_t i, uint32_t seed, uint32_t rounds) { uint32_t x = i * 2654435761u ^ seed; for (uint32_t r = 0; r < rounds; r++) { x = x * 1664525u + 1013904223u; x ^= x >> 13; } return x; }
uint32_t seedOf(size_t k) { return 0x9e3779b9u * (uint32_t)(k + 1); }
[[noreturn]] void wrong(const char* what, size_t i, uint32_t got, uint32_t want) { throw std::runtime_error(strf("%s: element %zu is 0x%08x, expected 0x%08x", what, i, got, want)); }
void same(Env& e, const Buf& b, const std::vector<uint32_t>& want, const char* what) { auto v = e.data<uint32_t>(b); for (size_t i = 0; i < want.size(); i++) if (v[i] != want[i]) wrong(what, i, v[i], want[i]); }
PC args(uint32_t a, uint32_t u) { PC p; p.a = a; p.u[0] = u; return p; }
struct Job { virtual ~Job() = default; virtual void run(uint32_t n) = 0; };

// Long integer computation, compared with the same computation on the CPU.
struct ComputeJob : Job {
    Env& e; const Load& l; Buf out; ComPtr<ID3D11ComputeShader> s;
    ComputeJob(Env& e, const Load& l) : e(e), l(l), out(e.buf(kHashN * 4)), s(e.cs("st_hash")) {}
    void go(uint32_t seed, uint32_t rounds) { e.run([&](Ctx c) { e.go(c, s, {out.u.Get()}, {}, kHashN / 64, 1, 1, args(rounds, seed)); }); }
    void run(uint32_t n) override { go(seedOf(n % 4), l.rounds); same(e, out, l.hash[n % 4], "compute result"); }
};
// Fills video memory, moves it around in pieces, reads all of it back.
struct MemoryJob : Job {
    Env& e; Buf a, b; ComPtr<ID3D11ComputeShader> s;
    MemoryJob(Env& e, const Load&) : e(e), a(e.buf(kMemWords * 4)), b(e.buf(kMemWords * 4)), s(e.cs("st_fill")) {}
    void run(uint32_t n) override {
        const uint32_t w = kMemWords / kChunks, m = 2654435761u, x = seedOf(n);
        e.run([&](Ctx c) { e.go(c, s, {a.u.Get()}, {}, kMemWords / 256, 1, 1, args(m, x)); for (UINT k = 0; k < kChunks; k++) { UINT from = (kChunks - 1 - k) * w * 4; D3D11_BOX r{from, 0, 0, from + w * 4, 1, 1}; c->CopySubresourceRegion(b.b.Get(), 0, k * w * 4, 0, 0, a.b.Get(), 0, &r); } });
        auto v = e.data<uint32_t>(b); for (uint32_t i = 0; i < kMemWords; i++) { uint32_t q = (kChunks - 1 - i / w) * w + i % w, want = (q * m) ^ x; if (v[i] != want) wrong("copied memory", i, v[i], want); }
    }
};
// A crowded 3D scene with depth testing. The same scene must give exactly the same picture every time.
struct RenderJob : Job {
    Env& e; const Load& l; Tex color, depth; Pipe p;
    RenderJob(Env& e, const Load& l) : e(e), l(l), color(e.tex({.w = kPic, .h = kPic})), depth(e.depth(DXGI_FORMAT_D32_FLOAT, kPic, kPic)), p(e.pipe("st_cube", "st_cube")) { e.depthState(p, [](auto&) {}); }
    uint64_t draw(uint32_t seed, uint32_t* covered = nullptr) {
        e.run([&](Ctx c) { e.begin(c, color, {0, 0, 0, 0}, &depth); e.bind(c, p); e.pc(c, args(seed, 0)); c->DrawInstanced(36, kCubes, 0, 0); });
        uint64_t h = 1469598103934665603ull; uint32_t n = 0; for (uint32_t x : e.px(color)) { h = (h ^ x) * 1099511628211ull; n += x != 0; } if (covered) *covered = n; return h;
    }
    void run(uint32_t n) override { if (draw(n % 4) != l.picture[n % 4]) throw std::runtime_error("the same 3D scene gave a different picture"); }
};
// Creates and destroys shaders, buffers, textures and states while other threads do the same.
struct ChurnJob : Job {
    Env& e; std::vector<uint32_t> want, texels;
    ChurnJob(Env& e, const Load&) : e(e), want(4096), texels(4096) { for (uint32_t i = 0; i < 4096; i++) { want[i] = hashOf(i, 77, 8); texels[i] = i * 2654435761u; } }
    void run(uint32_t) override {
        for (int k = 0; k < 4; k++) {
            Env t(e.dx); t.inject = e.inject; auto o = t.buf(16384); auto s = t.cs("st_hash"); t.buf(1 << 20); t.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR); t.pipe("quad", "color"); D3D11_SUBRESOURCE_DATA in{texels.data(), 256, 0}; auto i = t.tex({.init = &in});
            t.run([&](Ctx c) { t.go(c, s, {o.u.Get()}, {}, 64, 1, 1, args(8, 77)); }); same(t, o, want, "result from new objects"); if (t.px(i) != texels) throw std::runtime_error("a new texture lost its contents");
        }
    }
};
// Records command lists while other threads use the device, then runs them in order: x = x * odd + k, so a wrong order gives a wrong answer.
struct ListJob : Job {
    Env& e; Buf out; ComPtr<ID3D11ComputeShader> fill, step; ComPtr<ID3D11DeviceContext> d; std::vector<uint32_t> want;
    ListJob(Env& e, const Load&) : e(e), out(e.buf(16384)), fill(e.cs("st_fill")), step(e.cs("st_step")), want(4096) { HR(e.dev->CreateDeferredContext(0, &d)); for (uint32_t i = 0; i < 4096; i++) { uint32_t x = i * 3; for (uint32_t k = 1; k < kLinks; k++) x = x * (2 * k + 3) + k; want[i] = x; } }
    void run(uint32_t) override {
        std::array<ComPtr<ID3D11CommandList>, kLinks> l; for (uint32_t k = 0; k < kLinks; k++) { e.go(d.Get(), k ? step : fill, {out.u.Get()}, {}, k ? 64 : 16, 1, 1, args(2 * k + 3, k)); HR(d->FinishCommandList(FALSE, &l[k])); }
        e.run([&](Ctx c) { for (auto& x : l) c->ExecuteCommandList(x.Get(), FALSE); }); same(e, out, want, "ordered command lists");
    }
};
// Holds a large part of the GPU memory for the whole run. Every visit checks one block and gives it new contents.
constexpr uint32_t kBlockWords = 8u << 20;               // 32 MB
struct FillJob : Job {
    Env& e; Stress::Held& h; Buf out; ComPtr<ID3D11ComputeShader> s;
    FillJob(Env& e, Stress::Held& h) : e(e), h(h), s(e.cs("st_check")) { uint32_t z[2] = {0, ~0u}; out = e.buf(8, z); }
    void run(uint32_t) override {
        size_t k = h.next++ % h.blocks.size(); auto& b = *h.blocks[k]; std::lock_guard l(b.lock); const uint32_t start[2] = {0, ~0u}; PC p = args(2654435761u, b.seed); p.u[1] = b.seed * 1664525u + 1013904223u;
        e.run([&](Ctx c) { c->UpdateSubresource(out.b.Get(), 0, nullptr, start, 0, 0); e.go(c, s, {b.mem.u.Get(), out.u.Get()}, {}, kBlockWords / 256, 1, 1, p); }); b.seed = p.u[1];
        auto v = e.data<uint32_t>(out); if (v[0]) throw std::runtime_error(strf("%u of %u values changed in held memory block %zu, first at %u", v[0], kBlockWords, k, v[1]));
    }
};
template <class J> std::unique_ptr<Job> make(Env& e, const Load& l) { return std::make_unique<J>(e, l); }
const struct Kind { const char *id, *name; std::unique_ptr<Job> (*create)(Env&, const Load&); } kKinds[] = {
    {"compute", "Long computation, checked against the CPU", make<ComputeJob>}, {"memory", "16 MB of video memory filled, moved, read back", make<MemoryJob>},
    {"render", "Crowded 3D scene, must repeat exactly", make<RenderJob>}, {"churn", "Shaders, textures, buffers created and destroyed", make<ChurnJob>}, {"lists", "Command lists recorded on every thread", make<ListJob>},
};
class DxWorker final : public StressPool::Worker {
    Dx& dx_; Env e_; std::vector<std::unique_ptr<Job>> jobs_;
public:
    DxWorker(Dx& d, const Load& l, Stress::Held& h) : dx_(d), e_(d) { for (auto& k : kKinds) jobs_.push_back(k.create(e_, l)); if (!h.blocks.empty()) jobs_.push_back(std::make_unique<FillJob>(e_, h)); }
    void run(size_t k, uint32_t n) override { e_.inject = dx_.opt.injectFail == "all" || dx_.opt.injectFail == (k < std::size(kKinds) ? kKinds[k].id : "fill"); jobs_[k]->run(n); }
};
}
static bool budget(const Dx& dx, double& used, double& free) {
    ComPtr<IDXGIAdapter3> a; if (FAILED(dx.adapter.As(&a))) return false; used = free = 0;
    // An integrated GPU has little or no memory of its own: count the shared memory as well, but fill only one kind.
    for (auto g : {DXGI_MEMORY_SEGMENT_GROUP_LOCAL, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL}) { DXGI_QUERY_VIDEO_MEMORY_INFO i{}; if (FAILED(a->QueryVideoMemoryInfo(0, g, &i))) return false; used += (double)i.CurrentUsage; if (g == DXGI_MEMORY_SEGMENT_GROUP_LOCAL && i.Budget > i.CurrentUsage) free = (double)(i.Budget - i.CurrentUsage); }
    return true;
}
double usedGpuMemoryMB(const Dx& dx) { double u, f; return budget(dx, u, f) ? u / 1048576 : -1; }
double freeGpuMemory(const Dx& dx) { double u, f; return budget(dx, u, f) ? f : -1; }
void Stress::hold(Dx& dx) {
    double free = freeGpuMemory(dx); if (free < 0) throw std::runtime_error("--fill-memory: the driver does not say how much memory is free"); size_t n = (size_t)(free * dx.opt.fillMemory / 100 / (kBlockWords * 4.));
    if (!n) throw std::runtime_error("--fill-memory: less than one 32 MB block would be filled"); Env e(dx); auto s = e.cs("st_fill");
    for (size_t k = 0; k < n; k++) {
        auto b = std::make_unique<Block>(); b->mem.size = kBlockWords * 4; D3D11_BUFFER_DESC d{kBlockWords * 4, D3D11_USAGE_DEFAULT, kUav, 0, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, 4}; HRESULT r = dx.dev->CreateBuffer(&d, nullptr, &b->mem.b);
        if (r == E_OUTOFMEMORY && k) { std::printf("NOTE: the driver gave only %zu MB of the %zu MB wanted\n", k * 32, n * 32); break; } HR(r);   // full earlier than promised: carry on with that
        HR(dx.dev->CreateUnorderedAccessView(b->mem.b.Get(), nullptr, &b->mem.u)); b->seed = seedOf(k); e.run([&](Ctx c) { e.go(c, s, {b->mem.u.Get()}, {}, kBlockWords / 256, 1, 1, args(2654435761u, b->seed)); }); held_.blocks.push_back(std::move(b));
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
