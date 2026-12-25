#include "backend/opencl/bench.h"
#include "harness/bench_util.h"

namespace ocl {
using namespace benchmark;
namespace {
using E = std::shared_ptr<Env>;
struct Last { uint32_t n = 1; };
BenchWork compute(const E& e) {
    auto o = e->buf(kHashN * 4); auto k = e->kernel("st_hash"); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) { last->n = n; return seconds([&] { e->go(e->args(k, o, 5u, n * kHashRounds), {kHashN}, {64}); e->endFrame(); }); }, 4. * kHashN * kHashRounds / 1e9, [=] { auto v = e->data<uint32_t>(o); v.resize(16); expect(v, [&](uint32_t i) { return hashOf(i, 5, last->n * kHashRounds); }, "compute result"); }};
}
BenchWork launches(const E& e) {
    auto o = e->buf(256); auto k = e->kernel("bn_small"); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) { return seconds([&] { for (uint32_t r = 0; r < n; r++) { for (uint32_t j = 0; j < kLaunches; j++) e->go(e->args(k, o, last->n = r * kLaunches + j), {64}, {64}); e->endFrame(); } }); }, kLaunches / 1e3, [=] { expect(e->data<uint32_t>(o), [&](uint32_t) { return last->n; }, "result of the last kernel"); }};
}
BenchWork copy(const E& e) {
    auto a = e->buf(kCopyBytes), b = e->buf(kCopyBytes); e->go(e->args(e->kernel("st_fill"), a, 2654435761u, 77u), {kCopyBytes / 4}, {64}); e->endFrame();
    return {[=](uint32_t n) { return seconds([&] { for (uint32_t r = 0; r < n; r++) CL(clEnqueueCopyBuffer(e->q, a.m, b.m, 0, 0, kCopyBytes, 0, nullptr, nullptr)); e->sync(); }); }, kCopyBytes / 1e9, [=] { expect(e->data<uint32_t>(b), [](uint32_t i) { return i * 2654435761u ^ 77u; }, "copied memory"); }};
}
BenchWork upload(const E& e) {
    auto b = e->buf(kTex * kTex * 4); auto px = std::make_shared<std::vector<uint32_t>>(texels());
    return {[=](uint32_t n) { return seconds([&] { for (uint32_t r = 0; r < n; r++) { CL(clEnqueueWriteBuffer(e->q, b.m, CL_FALSE, 0, b.size, px->data(), 0, nullptr, nullptr)); e->sync(); } }); }, kTex * kTex * 4 / 1e9, [=] { expect(e->data<uint32_t>(b), [&](uint32_t k) { return (*px)[k]; }, "uploaded buffer"); }};
}
BenchWork readback(const E& e) {
    auto px = texels(); auto b = e->bufv(px); auto got = std::make_shared<std::vector<uint32_t>>(px.size());
    return {[=](uint32_t n) { return seconds([&] { for (uint32_t r = 0; r < n; r++) { CL(clEnqueueReadBuffer(e->q, b.m, CL_FALSE, 0, b.size, got->data(), 0, nullptr, nullptr)); e->sync(); } }); }, kTex * kTex * 4 / 1e9, [=] { auto v = *got; for (auto& x : v) x = e->obs(x); expect(v, [&](uint32_t k) { return px[k]; }, "buffer read back"); }};
}
BenchWork shaders(const E& e) {
    auto o = e->buf(4096); auto last = std::make_shared<Last>();
    return {[=](uint32_t n) { return seconds([&] { for (uint32_t r = 0; r < n; r++) { Env t(e->cl); t.go(t.args(t.kernel("bn_build", strf("-DK=%uu", last->n = unique())), o), {1024}, {64}); t.endFrame(); } }); }, 1, [=] { expect(e->data<uint32_t>(o), [&](uint32_t) { return last->n; }, "result from the last new kernel"); }};
}
const struct Kind { const char *id, *name, *unit; BenchWork (*make)(const E&); } kKinds[] = {
    {"compute", "Integer compute", "Gop/s", compute}, {"launches", "Small kernels started", "kkernel/s", launches}, {"copy", "Copy within device memory", "GB/s", copy}, {"upload", "Upload to a buffer", "GB/s", upload}, {"readback", "Read a buffer back", "GB/s", readback}, {"shaders", "New kernels compiled and used", "kernel/s", shaders}};
// Reports a driver fault the way the runner expects, see Cl::guard.
template <class F> auto guarded(Cl& cl, F f) { return [&cl, f](auto... a) { if constexpr (std::is_void_v<decltype(f(a...))>) cl.guard([&] { f(a...); }); else { decltype(f(a...)) r{}; cl.guard([&] { r = f(a...); }); return r; } }; }
}
std::vector<BenchInfo> benchList() { std::vector<BenchInfo> v; for (auto& k : kKinds) v.push_back({k.id, k.name, k.unit}); return v; }
BenchWork makeBench(Cl& cl, size_t i) {
    auto e = std::make_shared<Env>(cl); e->inject = cl.opt.injectFail == "all" || cl.opt.injectFail == kKinds[i].id; BenchWork w; cl.guard([&] { w = kKinds[i].make(e); });
    return {guarded(cl, w.run), w.amount, guarded(cl, w.check)};
}
}
