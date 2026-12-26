// Draws the game with Direct3D 12 and runs its tests.
#include "backend/d3d12/load.h"
#include <SDL3/SDL_video.h>
#include <cstdio>
#include <set>

namespace d12 {
namespace {
constexpr UINT kFrames = 3, kMaxSpr = 6000, kMaxCube = 600;
Tests collectTests() { auto s = Suite::all(); std::sort(s.begin(), s.end(), [](auto& a, auto& b) { return a.sector < b.sector; }); Tests t; for (auto& x : s) x.fill(t); return t; }
struct SceneCB { glm::mat4 vp; glm::vec4 tint; uint32_t core[4]; };   // core: 1 shows a texture, 2 a buffer, 0 a blank core
struct Slot { Buf cb, spr, cube; ComPtr<ID3D12CommandAllocator> alloc; uint64_t fence = 0; bool timed = false; };   // what one frame in flight needs

// The window's back buffers. Scales the finished picture to the window and keeps its proportions.
class Screen {
    Dx& dx_; Env& e_; SDL_Window* win_; ComPtr<IDXGISwapChain3> sc_; Tex back_[kFrames]; ComPtr<ID3D12DescriptorHeap> rtvs_; Pso blit_; Set set_; bool vsync_, tearing_ = false, stale_ = false; UINT w_ = 0, h_ = 0;
    void views() {
        DXGI_SWAP_CHAIN_DESC1 d; HR12(sc_->GetDesc1(&d)); w_ = d.Width; h_ = d.Height; auto h = rtvs_->GetCPUDescriptorHandleForHeapStart();
        for (UINT i = 0; i < kFrames; i++) { auto& b = back_[i]; b = {}; HR12(sc_->GetBuffer(i, IID_PPV_ARGS(&b.r))); b.track = std::make_shared<Res::Track>(); b.w = w_; b.h = h_; b.rtv = h; dx_.dev->CreateRenderTargetView(b.get(), nullptr, h); h.ptr += dx_.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV); }
    }
public:
    Screen(Dx& dx, Env& e, void* win, const Tex& scene) : dx_(dx), e_(e), win_((SDL_Window*)win), vsync_(dx.opt.vsync) {
        auto hwnd = (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(win_), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr); if (!hwnd) throw std::runtime_error("the window has no handle");
        ComPtr<IDXGIFactory5> f5; BOOL ok = FALSE; if (SUCCEEDED(dx.factory.As(&f5)) && SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &ok, sizeof ok))) tearing_ = ok;
        DXGI_SWAP_CHAIN_DESC1 d{0, 0, DXGI_FORMAT_R8G8B8A8_UNORM, FALSE, {1, 0}, DXGI_USAGE_RENDER_TARGET_OUTPUT, kFrames, DXGI_SCALING_STRETCH, DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_ALPHA_MODE_UNSPECIFIED, tearing_ ? (UINT)DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0};
        ComPtr<IDXGISwapChain1> s; HR12(dx.factory->CreateSwapChainForHwnd(dx.queue.Get(), hwnd, &d, nullptr, nullptr, &s)); HR12(s.As(&sc_)); dx.factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
        D3D12_DESCRIPTOR_HEAP_DESC h{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, kFrames, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0}; HR12(dx.dev->CreateDescriptorHeap(&h, IID_PPV_ARGS(&rtvs_))); views();
        blit_ = e.gfx(Gp("full", "tex")); set_ = e.set({.srv = {scene}, .smp = {Env::smp(D3D12_FILTER_MIN_MAG_MIP_LINEAR)}});
    }
    IDXGISwapChain3* chain() const { return sc_.Get(); }
    bool uncapped() const { return !vsync_ && tearing_; }
    void resize() { stale_ = true; }
    bool ready() {                                               // false while the window has no size
        if (!stale_) return true;
        int w = 0, h = 0; SDL_GetWindowSizeInPixels(win_, &w, &h); if (w <= 0 || h <= 0) return false; dx_.wait(); for (auto& b : back_) b = {};
        HR12(sc_->ResizeBuffers(0, (UINT)w, (UINT)h, DXGI_FORMAT_UNKNOWN, tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0)); views(); stale_ = false; return true;
    }
    void draw(Cmd& c, const Tex& scene) {
        auto& b = back_[sc_->GetCurrentBackBufferIndex()]; float s = std::min((float)w_ / kW, (float)h_ / kH), w = kW * s, h = kH * s; c.to(scene, kSrvState); e_.begin(c, b); e_.bind(c, blit_, &set_); D3D12_VIEWPORT v{std::floor((w_ - w) / 2), std::floor((h_ - h) / 2), w, h, 0, 1}; c->RSSetViewports(1, &v);
        PC p; p.v[2] = p.v[3] = 0; e_.pc(c, p); c->DrawInstanced(3, 1, 0, 0); c.to(b, D3D12_RESOURCE_STATE_PRESENT);
    }
    void present() { HR12(sc_->Present(vsync_ ? 1 : 0, uncapped() ? DXGI_PRESENT_ALLOW_TEARING : 0)); }
};
class D3D12Backend final : public Backend {
    // Destroyed bottom-up: stress threads, test, screen, renderer, device.
    const Tests defs; std::unique_ptr<Dx> dev; Dx& dx; std::unique_ptr<Env> base; std::unique_ptr<Screen> screen; std::unique_ptr<Env> env; std::unique_ptr<Stress> load; std::vector<TestInfo> infos; int cur = -1;
    Tex scene, depth; Pso pBg, pCube, pSpr; Slot slots[kFrames]; Set sets[kFrames], own[kFrames]; ComPtr<ID3D12GraphicsCommandList> list; ComPtr<ID3D12QueryHeap> times; Buf stamps; UINT64 freq = 0; UINT fi = 0; bool abandoned = false;

    void fill(const Buf& b, const void* p, size_t n) { void* m; D3D12_RANGE none{0, 0}; HR12(b.r->Map(0, &none, &m)); std::memcpy(m, p, n); b.r->Unmap(0, nullptr); }
    void makeSets(Env& e, Set* to, const Res& v) { for (UINT i = 0; i < kFrames; i++) { Views w{.srv = {slots[i].spr, slots[i].cube, {}, {}}, .cbv = {slots[i].cb}, .smp = {Env::smp(D3D12_FILTER_MIN_MAG_MIP_LINEAR)}}; if (v.r) w.srv[v.buffer ? 3 : 2] = v; to[i] = e.set(w); } }
    void drawScene(Cmd& c, const DrawList& d) {
        auto& s = slots[fi]; UINT ns = std::min<UINT>(kMaxSpr, (UINT)d.sprites.size()), nc = std::min<UINT>(kMaxCube, (UINT)d.cubes.size()); fill(s.spr, d.sprites.data(), ns * sizeof(Sprite)); fill(s.cube, d.cubes.data(), nc * sizeof(Cube));
        const Res* v = env && env->view().r ? &env->view() : nullptr; SceneCB u{d.viewProj, glm::vec4(d.tint, 1), {v ? v->buffer ? 2u : 1u : load ? 3u : 0u, 0, 0, 0}}; fill(s.cb, &u, sizeof u); if (v) c.to(*v, kSrvState);
        PC p; p.t = d.time; p.x = d.warp; p.y = d.shake; p.a = (uint32_t)d.sector; p.v[0] = kW; p.v[1] = kH; Env& e = v ? *env : *base; const Set* t = v ? &own[fi] : &sets[fi];
        e.begin(c, scene, {0, 0, 0, 1}, &depth); e.bind(c, pBg, t); e.pc(c, p); c->DrawInstanced(3, 1, 0, 0);
        if (nc) { c->SetPipelineState(pCube.Get()); c->DrawInstanced(36, nc, 0, 0); }
        if (ns) { c->SetPipelineState(pSpr.Get()); c->DrawInstanced(6, ns, 0, 0); }
    }
    // A hung GPU may never release anything, and waiting for it could block forever.
    void abandon() { (void)env.release(); (void)screen.release(); (void)base.release(); list.Detach(); for (auto& s : slots) s.alloc.Detach(); (void)dev.release(); abandoned = true; }
    void closeTest() { cur = -1; if (dx.hung) { (void)env.release(); throw DeviceHung("GPU did not finish while the test was cleaned up"); } dx.wait(); env.reset(); }
public:
    D3D12Backend(const Options& o, void* win) : defs(collectTests()), dev(std::make_unique<Dx>(o)), dx(*dev) {
        for (auto& d : defs) infos.push_back({d.id, d.name, d.sector});
        base = std::make_unique<Env>(dx); Env& e = *base; scene = e.tex({.w = kW, .h = kH}); depth = e.depth(DXGI_FORMAT_D32_FLOAT, kW, kH);
        for (auto& s : slots) { s.cb = e.host((sizeof(SceneCB) + 255) & ~255u); s.spr = e.host(kMaxSpr * sizeof(Sprite)); s.spr.stride = sizeof(Sprite); s.cube = e.host(kMaxCube * sizeof(Cube)); s.cube.stride = sizeof(Cube); HR12(dx.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&s.alloc))); }
        HR12(dx.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, slots[0].alloc.Get(), nullptr, IID_PPV_ARGS(&list))); HR12(list->Close()); makeSets(e, sets, {});
        pBg = e.gfx([] { Gp g("full", "bg"); g.d.DSVFormat = DXGI_FORMAT_D32_FLOAT; return g; }()); pCube = e.gfx([] { Gp g("cube", "cube"); g.depth(); return g; }());
        pSpr = e.gfx([] { Gp g("sprite", "sprite"); g.d.DSVFormat = DXGI_FORMAT_D32_FLOAT; g.rt().BlendEnable = TRUE; g.rt().DestBlend = g.rt().DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA; return g; }());
        times = e.queries(D3D12_QUERY_HEAP_TYPE_TIMESTAMP, kFrames * 2); stamps = e.host(kFrames * 16, nullptr, D3D12_HEAP_TYPE_READBACK); HR12(dx.queue->GetTimestampFrequency(&freq));
        if (win) screen = std::make_unique<Screen>(dx, *base, win, scene);
        dx.valCheck();
    }
    ~D3D12Backend() override { load.reset(); if (dx.hung) { abandon(); return; } try { dx.wait(); } catch (std::exception&) { if (dx.hung) abandon(); } }
    std::string deviceName() const override { return strf("%s [driver %s%s]", dx.name.c_str(), dx.driver.empty() ? "unknown" : dx.driver.c_str(), dx.wine ? (", " + (dx.layer == "wine" ? "" : dx.layer + " ") + "on Wine").c_str() : ""); }
    std::string deviceTag() const override { return std::string("d3d12-") + (dx.warp && !dx.wine ? "warp" : dx.desc.VendorId == 0x8086 ? "intel" : dx.desc.VendorId == 0x1002 ? "amd" : dx.desc.VendorId == 0x10DE ? "nvidia" : "gpu"); }
    std::string apiName() const override { return "Direct3D 12, feature level " + dx.levelName(); }
    Driver driver() const override { return {dx.wine ? dx.layer : dx.warp ? "warp" : dx.desc.VendorId == 0x8086 ? "intel-windows" : "", dx.driver}; }
    bool uncapped() const override { return !screen || screen->uncapped(); }
    const std::vector<TestInfo>& tests() const override { return infos; }
    std::string skipReason(int i) override { for (auto& n : defs[(size_t)i].need) if (auto m = dx.missing(n); !m.empty()) return m; return ""; }
    void beginTest(int i) override {
        auto& d = defs[(size_t)i]; cur = i; dx.valClear(); env = std::make_unique<Env>(dx); env->swap = screen ? screen->chain() : nullptr; env->seen->start(); env->inject = dx.opt.injectFail == d.id || dx.opt.injectFail == "all";
        d.fn(*env); env->verify(); dx.valCheck(); if (env->view().r) makeSets(*env, own, env->view());
        if (dx.opt.injectLost == d.id) { dx.opt.injectLost.clear(); throw DeviceLost("simulated by --inject-lost"); }
        if (dx.opt.injectHang == d.id) dx.block();
        for (auto& s : slots) s.timed = false;                   // no stale GPU times in the new window
    }
    void endTest() override { dx.wait(); env->verify(); dx.valCheck(); closeTest(); dx.valCheck(); }
    Pictures evidence() override { return env ? env->seen->take() : Pictures{}; }
    void abortTest() override { closeTest(); dx.valClear(); }
    void resized() override { if (screen) screen->resize(); }
    double render(const DrawList& d) override {
        auto& s = slots[fi]; dx.wait(s.fence); double ms = -1;   // three frames old: normally done, and a good place to notice a hang
        if (s.timed) { const UINT64* t; HR12(stamps.r->Map(0, nullptr, (void**)&t)); if (t[fi * 2 + 1] >= t[fi * 2] && freq) ms = (double)(t[fi * 2 + 1] - t[fi * 2]) * 1000 / (double)freq; D3D12_RANGE none{0, 0}; stamps.r->Unmap(0, &none); }
        bool shown = screen && screen->ready(); HR12(s.alloc->Reset()); HR12(list->Reset(s.alloc.Get(), nullptr)); Cmd c(list.Get());
        try {
            c->EndQuery(times.Get(), D3D12_QUERY_TYPE_TIMESTAMP, fi * 2); if (env && env->frame) env->frame(c, d.time);
            drawScene(c, d); if (shown) screen->draw(c, scene); c->EndQuery(times.Get(), D3D12_QUERY_TYPE_TIMESTAMP, fi * 2 + 1); c->ResolveQueryData(times.Get(), D3D12_QUERY_TYPE_TIMESTAMP, fi * 2, 2, stamps.get(), fi * 16);
        } catch (...) { list->Close(); throw; }
        HR12(list->Close()); s.fence = dx.submit(list.Get()); s.timed = true; if (shown) screen->present(); fi = (fi + 1) % kFrames;
        if (env) env->raise();
        HR12(dx.dev->GetDeviceRemovedReason()); dx.valCheck(); return ms;
    }
    void screenshot(const std::string& path) override {
        auto p = base->px(scene); std::FILE* f = std::fopen(path.c_str(), "wb"); if (!f) throw std::runtime_error("cannot write " + path);
        std::fprintf(f, "P6 %d %d 255\n", kW, kH); std::vector<uint8_t> o; o.reserve(p.size() * 3); for (auto x : p) { o.push_back((uint8_t)x); o.push_back((uint8_t)(x >> 8)); o.push_back((uint8_t)(x >> 16)); } bool ok = std::fwrite(o.data(), 1, o.size(), f) == o.size(); if (std::fclose(f) || !ok) throw std::runtime_error("cannot write " + path);
    }
    void stressStart() override { load = std::make_unique<Stress>(dx); if (dx.opt.injectHang == "all") dx.block(); }
    StressState stress() const override { return load ? load->state() : StressState{}; }
    double gpuMemoryMB() override { return usedGpuMemoryMB(dx); }
    void stressStop() override { if (load) load->stop(); }
    std::vector<BenchInfo> benches() const override { return benchList(); }
    BenchWork bench(size_t i) override { return makeBench(dx, i); }
    Coverage coverage() override { std::set<std::string> used; for (auto& d : defs) for (auto* l : {&d.need, &d.covers}) used.insert(l->begin(), l->end()); Coverage c; c.covered.assign(used.begin(), used.end()); return c; }
};
}
}
void registerD3D12Backend(BackendRegistry& r) { r.add("d3d12", [](const Options& o, void* w) -> std::unique_ptr<Backend> { return std::make_unique<d12::D3D12Backend>(o, w); }); }
