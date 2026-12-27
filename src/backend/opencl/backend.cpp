// Runs the OpenCL tests. OpenCL cannot draw, so another API's renderer shows the game and the tests' pictures.
#include "backend/opencl/bench.h"
#include "backend/opencl/stress.h"
#include <algorithm>

namespace ocl {
namespace {
Tests collectTests() { auto s = Suite::all(); std::sort(s.begin(), s.end(), [](auto& a, auto& b) { return a.sector < b.sector; }); Tests t; for (auto& x : s) x.fill(t); return t; }

class OpenClBackend final : public Backend {
    const Tests defs; Cl cl; std::unique_ptr<Renderer> screen; std::unique_ptr<Env> env; std::unique_ptr<Stress> load; std::vector<TestInfo> infos; std::vector<uint32_t> pic; int cur = -1; bool clockOk = false;
    void closeTest() { auto e = std::move(env); cur = -1; screen->show(nullptr); if (e) e->finish(); }
public:
    OpenClBackend(const Options& o, std::unique_ptr<Renderer> (*draw)(const Options&, void*), void* win) : defs(collectTests()), cl(o), screen(draw(o, win)) { for (auto& d : defs) infos.push_back({d.id, d.name, d.sector});
        if (!cl.opt.list) { Env e(cl); clockOk = testKernelClock(e).usable(); if (!clockOk) std::printf("NOTE: this driver reports wrong kernel times, so GPU times are left out\n"); }
    }
    std::string deviceName() const override { return strf("%s [%s %s]", cl.name.c_str(), cl.platName.c_str(), cl.driver.c_str()); }
    std::string deviceTag() const override { cl_uint v = cl.info<cl_uint>(CL_DEVICE_VENDOR_ID); return std::string("opencl-") + (cl.type & CL_DEVICE_TYPE_CPU ? "cpu" : v == 0x8086 ? "intel" : v == 0x1002 ? "amd" : v == 0x10DE ? "nvidia" : "device"); }
    std::string apiName() const override { return strf("OpenCL %d.%d", cl.version / 100, cl.version / 10 % 10); }
    Driver driver() const override { return {cl.platName.find("Portable Computing") != std::string::npos ? "pocl" : cl.platName == "rusticl" ? "rusticl" : thisSystem().windowsBuild && cl.platName.find("Intel") != std::string::npos ? "intel-windows" : "", cl.driver}; }
    bool uncapped() const override { return screen->uncapped(); }
    const std::vector<TestInfo>& tests() const override { return infos; }
    std::string skipReason(int i) override { for (auto& n : defs[(size_t)i].need) if (auto m = cl.missing(n); !m.empty()) return m; return ""; }
    void beginTest(int i) override {
        auto& d = defs[(size_t)i]; cur = i; env = std::make_unique<Env>(cl); env->seen->start(); env->inject = cl.opt.injectFail == d.id || cl.opt.injectFail == "all"; 
        cl.guard([&] { d.fn(*env); env->verify(); if (cl.opt.injectLost == d.id) { cl.simulateLost = true; throw ClError("simulated by --inject-lost"); } });   // an ordinary error, as many drivers report a fault
        if (cl.opt.injectHang == d.id) block();
    }
    // Makes the queue wait for an event nobody completes: a hang without crashing the real GPU. Deliberately never cleaned up.
    void block() { auto e = mk([&](cl_int* r) { return clCreateUserEvent(cl.ctx, r); }); CL(clEnqueueBarrierWithWaitList(env->q, 1, &e, nullptr)); }
    void endTest() override { cl.guard([&] { env->verify(); }); closeTest(); }
    Pictures evidence() override { return env ? env->seen->take() : Pictures{}; }
    void abortTest() override { closeTest(); }
    double render(const DrawList& d) override {
        double ms = -1;
        if (env) {
            cl.guard([&] { size_t live = env->live(); if (env->frame) { env->frame(d.time); ms = env->endFrame(); if (!clockOk) ms = -1; } else env->sync();
            if (env->live() != live) throw std::logic_error("test creates objects every frame");
            env->raise(); if (env->picture(pic)) screen->show(pic.data()); });
        }
        double gpu = screen->render(d); return cur >= 0 ? ms : gpu;
    }
    void resized() override { screen->resized(); }
    void screenshot(const std::string& p) override { screen->screenshot(p); }
    void stressStart() override { load = std::make_unique<Stress>(cl); }
    StressState stress() const override { return load ? load->state() : StressState{}; }
    void stressStop() override { if (load) load->stop(); }
    std::vector<BenchInfo> benches() const override { return benchList(); }
    BenchWork bench(size_t i) override { return makeBench(cl, i); }
    Coverage coverage() override {
        std::set<std::string> used; for (auto& d : defs) for (auto* l : {&d.need, &d.covers}) used.insert(l->begin(), l->end()); Coverage c;
        // Optional in OpenCL 1.0, part of every later version.
        const std::set<std::string> core{"cl_khr_global_int32_base_atomics", "cl_khr_global_int32_extended_atomics", "cl_khr_local_int32_base_atomics", "cl_khr_local_int32_extended_atomics", "cl_khr_byte_addressable_store"};
        for (auto* l : {&cl.exts, &cl.macros}) for (auto& x : *l) if (used.count(x)) c.covered.push_back(x); else if (core.count(x)) c.promotedExts.push_back(x); else (l == &cl.exts ? c.uncoveredExts : c.uncoveredFeatures).push_back(x);
        return c;
    }
};
}
}
void registerOpenClBackend(BackendRegistry& r, std::unique_ptr<Renderer> (*draw)(const Options&, void*)) { r.add("opencl", [draw](const Options& o, void* w) -> std::unique_ptr<Backend> { return std::make_unique<ocl::OpenClBackend>(o, draw, w); }); }
