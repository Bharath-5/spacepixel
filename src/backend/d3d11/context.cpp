#include "backend/d3d11/dx.h"
#include <d3dcompiler.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace dx {
std::string strf(const char* fmt, ...) { char b[1024]; va_list a; va_start(a, fmt); std::vsnprintf(b, sizeof b, fmt, a); va_end(a); return b; }
static std::atomic<ID3D11Device*> current{nullptr};           // the device in use, to ask why it was lost
void hr(HRESULT r, const char* call) {
    if (SUCCEEDED(r)) return;
    std::string m = strf("%.160s returned 0x%08lx", call, (unsigned long)r);
    if (auto* d = current.load(); d && r == DXGI_ERROR_DEVICE_REMOVED) m += strf(", reason 0x%08lx", (unsigned long)d->GetDeviceRemovedReason());
    for (HRESULT l : {DXGI_ERROR_DEVICE_REMOVED, DXGI_ERROR_DEVICE_RESET, DXGI_ERROR_DEVICE_HUNG, DXGI_ERROR_DRIVER_INTERNAL_ERROR}) if (r == l) throw DeviceLost(m);
    throw std::runtime_error(m);
}
static std::string narrow(const wchar_t* w) { std::string s; for (; *w; w++) s += *w < 128 ? (char)*w : '?'; return s; }
static std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }

Dx::~Dx() { ID3D11Device* mine = dev.Get(); current.compare_exchange_strong(mine, nullptr); }
Dx::Dx(const Options& o) : opt(o) {
    if (auto nt = GetModuleHandleA("ntdll.dll")) wine = GetProcAddress(nt, "wine_get_version") != nullptr;
    HR(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
    std::string want = lower(o.device); warp = want == "warp" || want == "cpu";
    if (!warp) {
        std::vector<ComPtr<IDXGIAdapter1>> all; ComPtr<IDXGIAdapter1> a;
        for (UINT i = 0; factory->EnumAdapters1(i, a.ReleaseAndGetAddressOf()) == S_OK; i++) { DXGI_ADAPTER_DESC1 d; HR(a->GetDesc1(&d)); if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) all.push_back(a); }
        bool index = !want.empty() && want.size() < 4 && std::all_of(want.begin(), want.end(), [](unsigned char c) { return std::isdigit(c); }); std::string names; std::vector<std::string> list;
        for (size_t i = 0; i < all.size(); i++) {
            DXGI_ADAPTER_DESC1 d; HR(all[i]->GetDesc1(&d)); auto n = narrow(d.Description); names += strf(" [%zu] %s", i, n.c_str()); list.push_back(strf("%zu: %s", i, n.c_str()));
            bool match = want.empty() || (index ? (size_t)std::stoi(want) == i : lower(n).find(want) != std::string::npos);
            if (match && (!adapter || d.DedicatedVideoMemory > desc.DedicatedVideoMemory)) { adapter = all[i]; desc = d; }
        }
        if (o.devices) { list.push_back("warp: Microsoft's software renderer"); throw NoDevice("", list); }
        if (all.empty() && want.empty()) { warp = true; std::printf("NOTE: no GPU driver found, using WARP, Microsoft's software renderer\n"); }
        else if (!adapter) throw std::runtime_error(all.empty() ? "no Direct3D 11 GPU found; --device warp uses Microsoft's software renderer" : "no GPU matches --device " + o.device + "; available:" + names);
    }
    std::vector<D3D_FEATURE_LEVEL> levels{D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, L10_1, L10_0, L9_3, L9_2, L9_1};
    if (!o.featureLevel.empty()) { std::erase_if(levels, [&](auto l) { fl = l; return levelName() != o.featureLevel; }); if (levels.empty()) throw std::runtime_error("unknown --feature-level " + o.featureLevel + "; use 9_1, 9_2, 9_3, 10_0, 10_1, 11_0 or 11_1"); }
    UINT flags = o.validate ? D3D11_CREATE_DEVICE_DEBUG : 0;
    HRESULT r = D3D11CreateDevice(adapter.Get(), warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_UNKNOWN, nullptr, flags, levels.data(), (UINT)levels.size(), D3D11_SDK_VERSION, &dev, &fl, &ctx);
    if (r == DXGI_ERROR_SDK_COMPONENT_MISSING) throw std::runtime_error("--validate needs the Direct3D debug layer: install \"Graphics Tools\" in the optional features of Windows");
    if (r == DXGI_ERROR_UNSUPPORTED) throw Unsupported("this GPU does not support Direct3D feature level " + (o.featureLevel.empty() ? "9_1" : o.featureLevel));
    HR(r);
    if (o.validate) {
        if (FAILED(dev.As(&info))) throw std::runtime_error("--validate: this Direct3D 11 implementation has no debug layer");
        info->SetMuteDebugOutput(TRUE); info->SetMessageCountLimit(1024);
    }
    ComPtr<IDXGIDevice> dd; HR(dev.As(&dd)); ComPtr<IDXGIAdapter> da; HR(dd->GetAdapter(&da)); HR(da.As(&adapter)); HR(adapter->GetDesc1(&desc)); HR(adapter->GetParent(IID_PPV_ARGS(factory.ReleaseAndGetAddressOf()))); name = narrow(desc.Description);
    if (wine) { static const GUID k{0xe2ef5fa5, 0xdc21, 0x4af7, {0x90, 0xc4, 0xf6, 0x7e, 0xf6, 0xa0, 0x93, 0x23}}; ComPtr<IUnknown> x; layer = SUCCEEDED(dev->QueryInterface(k, (void**)x.GetAddressOf())) ? "dxvk" : "wine"; }   // Wine has its own Direct3D, but another one may have been installed over it. Both offer an interface to their Vulkan objects.
    LARGE_INTEGER v{}; if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v))) driver = strf("%u.%u.%u.%u", HIWORD(v.HighPart), LOWORD(v.HighPart), HIWORD(v.LowPart), LOWORD(v.LowPart));
    current = dev.Get();
}
std::string Dx::missing(const std::string& n) const {
    auto need = [&](bool ok, const char* what) { return ok ? std::string() : std::string("needs ") + what; };
    auto o = feature<D3D11_FEATURE_DATA_D3D11_OPTIONS>(D3D11_FEATURE_D3D11_OPTIONS); auto o2 = feature<D3D11_FEATURE_DATA_D3D11_OPTIONS2>(D3D11_FEATURE_D3D11_OPTIONS2);
    if (n == "fl11_1") return need(fl >= D3D_FEATURE_LEVEL_11_1, "feature level 11_1");
    if (n == "doubles") return need(feature<D3D11_FEATURE_DATA_DOUBLES>(D3D11_FEATURE_DOUBLES).DoublePrecisionFloatShaderOps, "double precision in shaders");
    if (n == "logic_op") return need(o.OutputMergerLogicOp, "logic operations");
    if (n == "clear_view") return need(o.ClearView, "ClearView");
    if (n == "cb_offsets") return need(o.ConstantBufferOffsetting, "constant buffer offsets");
    if (n == "copy_overlap") return need(o.CopyWithOverlap, "overlapping copies");
    if (n == "conservative") return need(o2.ConservativeRasterizationTier >= D3D11_CONSERVATIVE_RASTERIZATION_TIER_1, "conservative rasterization");
    if (n == "tiled") return need(o2.TiledResourcesTier >= D3D11_TILED_RESOURCES_TIER_1, "tiled resources");
    if (n == "layer_from_vs") return need(feature<D3D11_FEATURE_DATA_D3D11_OPTIONS3>(D3D11_FEATURE_D3D11_OPTIONS3).VPAndRTArrayIndexFromAnyShaderFeedingRasterizer, "the array index as a vertex shader output");
    if (n == "fence") { ComPtr<ID3D11Device5> d; ComPtr<ID3D11Fence> f; return need(SUCCEEDED(dev.As(&d)) && SUCCEEDED(d->CreateFence(0, D3D11_FENCE_FLAG_NONE, IID_PPV_ARGS(&f))), "ID3D11Fence"); }
    throw std::logic_error("unknown need " + n);
}
std::vector<uint8_t> Dx::code(const std::string& n, const std::string& top) {
    std::lock_guard l(codeLock_); if (auto i = code_.find(n); top.empty() && i != code_.end()) return i->second;
    static const auto compile = [] { auto m = LoadLibraryA("d3dcompiler_47.dll"); return m ? (pD3DCompile)(void*)GetProcAddress(m, "D3DCompile") : nullptr; }();
    if (!compile) throw std::runtime_error("d3dcompiler_47.dll not found; it is part of Windows 8.1 and later");
    auto s = top + hlsl(n); ComPtr<ID3DBlob> b, e; auto target = n.substr(n.rfind('.') + 1) + (fl >= D3D_FEATURE_LEVEL_11_0 ? "_5_0" : fl == L10_1 ? "_4_1" : fl == L10_0 ? "_4_0" : fl == L9_3 ? "_4_0_level_9_3" : "_4_0_level_9_1");
    HRESULT r = compile(s.data(), s.size(), n.c_str(), nullptr, nullptr, "main", target.c_str(), D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &b, &e);
    if (FAILED(r)) {
        std::string m = e ? std::string((const char*)e->GetBufferPointer(), strnlen((const char*)e->GetBufferPointer(), e->GetBufferSize())) : strf("0x%08lx", (unsigned long)r); for (auto& c : m) if (c == '\n' || c == '\r') c = ' ';
        if (auto p = m.find("error"); p != std::string::npos && !wine) m = m.substr(p);
        if (wine) throw SkipTest("Wine's HLSL compiler cannot build " + n + ": " + m.substr(0, 160));   // Microsoft's compiler must accept every shader, so there it is a failure
        throw std::runtime_error("shader " + n + " does not compile: " + m.substr(0, 600));
    }
    auto p = (const uint8_t*)b->GetBufferPointer(); std::vector<uint8_t> v(p, p + b->GetBufferSize()); if (top.empty()) code_[n] = v; return v;
}
void Dx::wait() {
    if (hung) throw DeviceHung("the GPU has already been given up");
    // Sleeping between polls would round every wait up to Windows' timer tick, 15.6 ms. An event wakes us at once.
    // The event belongs to the thread and is never closed, since a driver may still signal it later.
    thread_local HANDLE ev = nullptr; if (!ev && useEvents) ev = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    ComPtr<ID3D11Query> q; D3D11_QUERY_DESC d{D3D11_QUERY_EVENT, 0}; HR(dev->CreateQuery(&d, &q)); bool armed = false;
    {
        std::lock_guard l(lock); ctx->End(q.Get()); ComPtr<IDXGIDevice2> g;
        if (useEvents && ev && SUCCEEDED(dev.As(&g))) armed = SUCCEEDED(g->EnqueueSetEvent(ev));
        if (!armed) useEvents = false;
        ctx->Flush();
    }
    auto t0 = std::chrono::steady_clock::now(); bool signalled = false;
    for (int n = 0;; n++) {
        if (armed && !signalled) signalled = WaitForSingleObject(ev, 50) == WAIT_OBJECT_0;
        BOOL done = FALSE; HRESULT r; { std::lock_guard l(lock); r = ctx->GetData(q.Get(), &done, sizeof done, 0); } HR(r);
        if (r == S_OK) { if (armed && !signalled && WaitForSingleObject(ev, 1000) != WAIT_OBJECT_0) { useEvents = false; ev = nullptr; } return; }   // finished without a signal: do not rely on events again
        if (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > opt.gpuTimeout) { ev = nullptr; hung = true; throw DeviceHung(strf("GPU did not finish within %g s", opt.gpuTimeout)); }
        if (n > 200) shortPause(); else std::this_thread::yield();
    }
}
void Dx::block() {
    ComPtr<ID3D11Device5> d; ComPtr<ID3D11DeviceContext4> c; ComPtr<ID3D11Fence> f;
    if (FAILED(dev.As(&d)) || FAILED(ctx.As(&c)) || FAILED(d->CreateFence(0, D3D11_FENCE_FLAG_NONE, IID_PPV_ARGS(&f)))) throw std::runtime_error("--inject-hang needs ID3D11Fence, which this driver lacks");
    std::lock_guard l(lock); HR(c->Wait(f.Get(), 1)); f.Detach();   // never signalled, and never cleaned up
}
void Dx::valCheck() {
    if (!info) return;
    std::string first; int n = 0;
    for (UINT64 i = 0, c = info->GetNumStoredMessages(); i < c; i++) {
        SIZE_T len = 0; if (FAILED(info->GetMessage(i, nullptr, &len))) continue;
        std::vector<char> b(len); auto m = (D3D11_MESSAGE*)b.data(); if (FAILED(info->GetMessage(i, m, &len)) || m->Severity > D3D11_MESSAGE_SEVERITY_ERROR) continue;
        if (!n++) first = m->pDescription;
    }
    info->ClearStoredMessages(); if (n) throw std::runtime_error(strf("%d validation error(s): %.400s", n, first.c_str()));
}
}
