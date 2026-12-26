// Draws the game with Direct3D 11 and runs its tests.
#include "backend/d3d11/bench.h"
#include "backend/d3d11/old_renderer.h"
#include "backend/d3d11/stress.h"
#include <SDL3/SDL_video.h>
#include <algorithm>
#include <cstdio>
#include <set>

namespace dx {
namespace {
constexpr UINT kFrames = 3, kMaxSpr = 6000, kMaxCube = 600;
Tests collectTests() { auto s = Suite::all(); std::sort(s.begin(), s.end(), [](auto& a, auto& b) { return a.sector < b.sector; }); Tests t; for (auto& x : s) x.fill(t); return t; }
struct SceneCB { glm::mat4 vp; glm::vec4 tint; uint32_t core[4]; };   // core: 1 shows a texture, 2 a buffer, 0 a blank core

// The window's back buffers. Scales the finished picture to the window and keeps its proportions.
class Screen {
    Dx& dx_; Env& e_; SDL_Window* win_; ComPtr<IDXGISwapChain1> sc_; ComPtr<ID3D11RenderTargetView> rtv_; Pipe blit_; ComPtr<ID3D11Buffer> vb_; ComPtr<ID3D11SamplerState> smp_; bool vsync_, tearing_ = false, stale_ = false; UINT w_ = 0, h_ = 0;
    void views() { ComPtr<ID3D11Texture2D> t; HR(sc_->GetBuffer(0, IID_PPV_ARGS(&t))); HR(dx_.dev->CreateRenderTargetView(t.Get(), nullptr, rtv_.ReleaseAndGetAddressOf())); D3D11_TEXTURE2D_DESC d; t->GetDesc(&d); w_ = d.Width; h_ = d.Height; }
public:
    Screen(Dx& dx, Env& e, void* win) : dx_(dx), e_(e), win_((SDL_Window*)win), vsync_(dx.opt.vsync) {
        auto hwnd = (HWND)SDL_GetPointerProperty(SDL_GetWindowProperties(win_), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr); if (!hwnd) throw std::runtime_error("the window has no handle");
        ComPtr<IDXGIFactory5> f5; BOOL ok = FALSE; if (SUCCEEDED(dx.factory.As(&f5)) && SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &ok, sizeof ok))) tearing_ = ok;
        DXGI_SWAP_CHAIN_DESC1 d{0, 0, DXGI_FORMAT_R8G8B8A8_UNORM, FALSE, {1, 0}, DXGI_USAGE_RENDER_TARGET_OUTPUT, 3, DXGI_SCALING_STRETCH, DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_ALPHA_MODE_UNSPECIFIED, tearing_ ? (UINT)DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0};
        HR(dx.factory->CreateSwapChainForHwnd(dx.dev.Get(), hwnd, &d, nullptr, nullptr, &sc_)); dx.factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER); views();
        blit_ = e.pipe("old_vertex", "old_blit"); vb_ = OldRenderer::fullScreen(e, blit_); smp_ = e.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR);
    }
    IDXGISwapChain1* chain() const { return sc_.Get(); }
    bool uncapped() const { return !vsync_ && tearing_; }
    void resize() { stale_ = true; }
    void present(Ctx c, const Tex& scene) {
        if (stale_) { int w = 0, h = 0; SDL_GetWindowSizeInPixels(win_, &w, &h); if (w <= 0 || h <= 0) return; c->ClearState(); rtv_.Reset(); c->Flush(); HR(sc_->ResizeBuffers(0, (UINT)w, (UINT)h, DXGI_FORMAT_UNKNOWN, tearing_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0)); views(); stale_ = false; }
        const float black[4] = {0, 0, 0, 1}; float s = std::min((float)w_ / kW, (float)h_ / kH), w = kW * s, h = kH * s; c->ClearState(); c->ClearRenderTargetView(rtv_.Get(), black);
        D3D11_VIEWPORT v{std::floor((w_ - w) / 2), std::floor((h_ - h) / 2), w, h, 0, 1}; e_.bind(c, blit_); c->RSSetViewports(1, &v); c->OMSetRenderTargets(1, rtv_.GetAddressOf(), nullptr); c->PSSetShaderResources(0, 1, scene.s.GetAddressOf()); c->PSSetSamplers(0, 1, smp_.GetAddressOf()); UINT st = sizeof(OldVertex), z = 0; c->IASetVertexBuffers(0, 1, vb_.GetAddressOf(), &st, &z); c->Draw(3, 0);
        HR(sc_->Present(vsync_ ? 1 : 0, uncapped() ? DXGI_PRESENT_ALLOW_TEARING : 0)); c->ClearState();
    }
};
class D3D11Backend final : public Backend {
    // Destroyed bottom-up: stress threads, screen, test, renderer, device.
    const Tests defs; std::unique_ptr<Dx> dev; Dx& dx; std::unique_ptr<Env> base, env; std::unique_ptr<Screen> screen; std::unique_ptr<Stress> load; std::vector<TestInfo> infos; int cur = -1;
    std::unique_ptr<OldRenderer> old; Tex scene, depth; Pipe pBg, pCube, pSpr; ComPtr<ID3D11SamplerState> smp; ComPtr<ID3D11Buffer> cb, spr, cube; ComPtr<ID3D11ShaderResourceView> sprV, cubeV;
    struct Timer { ComPtr<ID3D11Query> dis, a, b; bool pending = false; } timers[kFrames]; UINT fi = 0, frames = 0; bool abandoned = false;

    ComPtr<ID3D11Buffer> upload(UINT n, UINT stride, ComPtr<ID3D11ShaderResourceView>& v) { auto b = base->raw({n * stride, D3D11_USAGE_DYNAMIC, kSrv, D3D11_CPU_ACCESS_WRITE, D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, stride}); HR(dx.dev->CreateShaderResourceView(b.Get(), nullptr, &v)); return b; }
    static void fill(Ctx c, ID3D11Buffer* b, const void* p, size_t n) { if (!n) return; D3D11_MAPPED_SUBRESOURCE m; HR(c->Map(b, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)); std::memcpy(m.pData, p, n); c->Unmap(b, 0); }
    void drawScene(Ctx c, const DrawList& d) {
        if (old) return old->draw(c, scene, depth, d, env ? env->view() : nullptr);
        UINT ns = std::min<UINT>(kMaxSpr, (UINT)d.sprites.size()), nc = std::min<UINT>(kMaxCube, (UINT)d.cubes.size()); fill(c, spr.Get(), d.sprites.data(), ns * sizeof(Sprite)); fill(c, cube.Get(), d.cubes.data(), nc * sizeof(Cube));
        ID3D11ShaderResourceView* v = env ? env->view() : nullptr; bool isBuf = false; if (v) { D3D11_SHADER_RESOURCE_VIEW_DESC vd; v->GetDesc(&vd); isBuf = vd.ViewDimension == D3D11_SRV_DIMENSION_BUFFER; }
        SceneCB u{d.viewProj, glm::vec4(d.tint, 1), {v ? isBuf ? 2u : 1u : load ? 3u : 0u, 0, 0, 0}}; c->UpdateSubresource(cb.Get(), 0, nullptr, &u, 0, 0);
        PC p; p.t = d.time; p.x = d.warp; p.y = d.shake; p.a = (uint32_t)d.sector; p.v[0] = kW; p.v[1] = kH;
        base->begin(c, scene, {0, 0, 0, 1}, &depth); base->pc(c, p); c->VSSetConstantBuffers(1, 1, cb.GetAddressOf()); c->PSSetConstantBuffers(1, 1, cb.GetAddressOf());
        ID3D11ShaderResourceView* r[4] = {sprV.Get(), cubeV.Get(), isBuf ? nullptr : v, isBuf ? v : nullptr}; c->VSSetShaderResources(0, 2, r); c->PSSetShaderResources(0, 4, r); c->PSSetSamplers(0, 1, smp.GetAddressOf());
        base->bind(c, pBg); c->Draw(3, 0);
        if (nc) { base->bind(c, pCube); c->DrawInstanced(36, nc, 0, 0); }
        if (ns) { base->bind(c, pSpr); c->DrawInstanced(6, ns, 0, 0); }
    }
    // A hung GPU may never release anything, and waiting for it could block forever.
    void abandon() { (void)env.release(); (void)base.release(); (void)screen.release(); (void)dev.release(); abandoned = true; }
    void closeTest() { cur = -1; if (dx.hung) { (void)env.release(); throw DeviceHung("GPU did not finish while the test was cleaned up"); } { std::lock_guard l(dx.lock); dx.ctx->ClearState(); } dx.wait(); env.reset(); }
public:
    D3D11Backend(const Options& o, void* win) : defs(collectTests()), dev(std::make_unique<Dx>(o)), dx(*dev) {
        for (auto& d : defs) infos.push_back({d.id, d.name, d.sector});
        base = std::make_unique<Env>(dx); Env& e = *base;
        scene = e.tex({.w = kW, .h = kH}); bool modern = dx.fl >= D3D_FEATURE_LEVEL_11_0; if (!modern && dx.opt.stability > 0) throw Unsupported("--stability needs feature level 11_0, because its jobs use compute shaders"); depth = e.depth(modern ? DXGI_FORMAT_D32_FLOAT : DXGI_FORMAT_D24_UNORM_S8_UINT, kW, kH);
        if (modern) makeRenderer(e); else old = std::make_unique<OldRenderer>(e);
        if (dx.fl >= L10_0) for (auto& t : timers) { t.dis = e.query(D3D11_QUERY_TIMESTAMP_DISJOINT); t.a = e.query(D3D11_QUERY_TIMESTAMP); t.b = e.query(D3D11_QUERY_TIMESTAMP); }
        if (win) screen = std::make_unique<Screen>(dx, *base, win);
        dx.valCheck();
    }
    void makeRenderer(Env& e) {
        smp = e.sampler(D3D11_FILTER_MIN_MAG_MIP_LINEAR); cb = e.raw({sizeof(SceneCB), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0});
        spr = upload(kMaxSpr, sizeof(Sprite), sprV); cube = upload(kMaxCube, sizeof(Cube), cubeV); auto off = [](auto& d) { d.DepthEnable = FALSE; };
        pBg = e.pipe("full", "bg"); e.depthState(pBg, off); pCube = e.pipe("cube", "cube"); e.depthState(pCube, [](auto&) {}); pSpr = e.pipe("sprite", "sprite"); e.depthState(pSpr, off);
        e.blend(pSpr, [](auto& d) { auto& t = d.RenderTarget[0]; t.BlendEnable = TRUE; t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; });
    }
    ~D3D11Backend() override { load.reset(); if (abandoned) return; if (!dx.hung) try { std::lock_guard l(dx.lock); dx.ctx->ClearState(); dx.ctx->Flush(); } catch (std::exception&) {} else abandon(); }
    std::string deviceName() const override { return strf("%s [driver %s%s]", dx.name.c_str(), dx.driver.empty() ? "unknown" : dx.driver.c_str(), dx.wine ? (", " + (dx.layer == "wine" ? "" : dx.layer + " ") + "on Wine").c_str() : ""); }
    std::string deviceTag() const override { return std::string("d3d11-") + (dx.warp && !dx.wine ? "warp" : dx.desc.VendorId == 0x8086 ? "intel" : dx.desc.VendorId == 0x1002 ? "amd" : dx.desc.VendorId == 0x10DE ? "nvidia" : "gpu"); }
    std::string apiName() const override { return "Direct3D 11, feature level " + dx.levelName(); }
    Driver driver() const override { return {dx.wine ? dx.layer : dx.warp ? "warp" : dx.desc.VendorId == 0x8086 ? "intel-windows" : "", dx.driver}; }
    bool uncapped() const override { return !screen || screen->uncapped(); }
    const std::vector<TestInfo>& tests() const override { return infos; }
    std::string skipReason(int i) override { auto l = defs[(size_t)i].level; if (dx.fl < l) return strf("needs feature level %d_%d", l >> 12, l >> 8 & 15); for (auto& n : defs[(size_t)i].need) if (auto m = dx.missing(n); !m.empty()) return m; return ""; }
    void beginTest(int i) override {
        auto& d = defs[(size_t)i]; cur = i; dx.valClear(); env = std::make_unique<Env>(dx); env->swap = screen ? screen->chain() : nullptr; env->seen->start(); env->inject = dx.opt.injectFail == d.id || dx.opt.injectFail == "all";
        d.fn(*env); env->verify(); dx.valCheck();
        if (dx.opt.injectLost == d.id) { dx.opt.injectLost.clear(); throw DeviceLost("simulated by --inject-lost"); }
        if (dx.opt.injectHang == d.id) dx.block();
        for (auto& t : timers) t.pending = false;                // no stale GPU times in the new window
    }
    void endTest() override { env->verify(); dx.valCheck(); closeTest(); dx.valCheck(); }
    Pictures evidence() override { return env ? env->seen->take() : Pictures{}; }
    void abortTest() override { closeTest(); dx.valClear(); }
    void resized() override { if (screen) screen->resize(); }
    double render(const DrawList& d) override {
        auto& t = timers[fi]; fi = (fi + 1) % kFrames; double ms = -1;
        if (t.pending) {                                         // three frames old: normally done, and a good place to notice a hang
            BOOL ready = FALSE; D3D11_QUERY_DATA_TIMESTAMP_DISJOINT j{}; UINT64 a = 0, b = 0; HRESULT r; { std::lock_guard l(dx.lock); r = dx.ctx->GetData(t.dis.Get(), &j, sizeof j, 0); } HR(r); ready = r == S_OK;
            if (!ready) { dx.wait(); std::lock_guard l(dx.lock); ready = dx.ctx->GetData(t.dis.Get(), &j, sizeof j, 0) == S_OK; }
            std::lock_guard l(dx.lock); if (ready && !j.Disjoint && dx.ctx->GetData(t.a.Get(), &a, 8, 0) == S_OK && dx.ctx->GetData(t.b.Get(), &b, 8, 0) == S_OK && b >= a && j.Frequency) ms = (double)(b - a) * 1000 / (double)j.Frequency;
            t.pending = false;
        }
        {
            std::lock_guard l(dx.lock); Ctx c = dx.ctx.Get(); c->ClearState(); if (t.dis) { c->Begin(t.dis.Get()); c->End(t.a.Get()); }
            if (env && env->frame) { env->frame(c, d.time); c->ClearState(); }
            drawScene(c, d); if (t.dis) { c->End(t.b.Get()); c->End(t.dis.Get()); t.pending = true; } else if (++frames % 3 == 0) dx.wait();   // without timers, notice a hang here
            c->ClearState();
            if (screen) screen->present(c, scene); else c->Flush();
        }
        if (env) env->raise();
        HR(dx.dev->GetDeviceRemovedReason()); dx.valCheck(); return ms;
    }
    void screenshot(const std::string& path) override {
        Env e(dx); auto p = e.px(scene); std::FILE* f = std::fopen(path.c_str(), "wb"); if (!f) throw std::runtime_error("cannot write " + path);
        std::fprintf(f, "P6 %d %d 255\n", kW, kH); std::vector<uint8_t> o; o.reserve(p.size() * 3); for (auto x : p) { o.push_back((uint8_t)x); o.push_back((uint8_t)(x >> 8)); o.push_back((uint8_t)(x >> 16)); } bool ok = std::fwrite(o.data(), 1, o.size(), f) == o.size(); if (std::fclose(f) || !ok) throw std::runtime_error("cannot write " + path);
    }
    void stressStart() override { load = std::make_unique<Stress>(dx); if (dx.opt.injectHang == "all") dx.block(); }
    StressState stress() const override { return load ? load->state() : StressState{}; }
    double gpuMemoryMB() override { return usedGpuMemoryMB(dx); }
    void stressStop() override { if (load) load->stop(); }
    std::vector<BenchInfo> benches() const override { return benchList(); }
    BenchWork bench(size_t i) override { return makeBench(dx, i); }
    Coverage coverage() override {
        std::set<std::string> used; for (auto& d : defs) for (auto* l : {&d.need, &d.covers}) used.insert(l->begin(), l->end()); Coverage c; c.covered.assign(used.begin(), used.end()); return c;   // D3D11 has no list of extensions to compare with
    }
};
}
}
void registerD3D11Backend(BackendRegistry& r) { r.add("d3d11", [](const Options& o, void* w) -> std::unique_ptr<Backend> { return std::make_unique<dx::D3D11Backend>(o, w); }); }
