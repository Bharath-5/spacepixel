#include "backend/d3d12/dx12.h"
#include <d3dcompiler.h>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <thread>

namespace d12 {
std::string strf(const char* fmt, ...) { char b[1024]; va_list a; va_start(a, fmt); std::vsnprintf(b, sizeof b, fmt, a); va_end(a); return b; }
static std::atomic<ID3D12Device*> current{nullptr};           // the device in use, to ask why it was lost
void hr(HRESULT r, const char* call) {
    if (SUCCEEDED(r)) return;
    std::string m = strf("%.160s returned 0x%08lx", call, (unsigned long)r);
    if (auto* d = current.load(); d && r == DXGI_ERROR_DEVICE_REMOVED) m += strf(", reason 0x%08lx", (unsigned long)d->GetDeviceRemovedReason());
    for (HRESULT l : {DXGI_ERROR_DEVICE_REMOVED, DXGI_ERROR_DEVICE_RESET, DXGI_ERROR_DEVICE_HUNG, DXGI_ERROR_DRIVER_INTERNAL_ERROR}) if (r == l) throw DeviceLost(m);
    throw std::runtime_error(m);
}
static std::string narrow(const wchar_t* w) { std::string s; for (; *w; w++) s += *w < 128 ? (char)*w : '?'; return s; }
static std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
// Loaded at run time, so that the program still starts on a Windows without Direct3D 12.
template <class F> static F entry(const char* name) {
    static const HMODULE m = LoadLibraryA("d3d12.dll"); if (!m) throw Unsupported("d3d12.dll not found; Direct3D 12 needs Windows 10 or later");
    auto f = (F)(void*)GetProcAddress(m, name); if (!f) throw std::runtime_error(std::string("d3d12.dll has no ") + name); return f;
}

Dx::~Dx() { ID3D12Device* mine = dev.Get(); current.compare_exchange_strong(mine, nullptr); }
Dx::Dx(const Options& o) : opt(o) {
    if (auto nt = GetModuleHandleA("ntdll.dll")) wine = GetProcAddress(nt, "wine_get_version") != nullptr;
    auto create = entry<PFN_D3D12_CREATE_DEVICE>("D3D12CreateDevice");
    if (o.validate) {                                            // must come before the device
        ComPtr<ID3D12Debug> d; if (FAILED(entry<PFN_D3D12_GET_DEBUG_INTERFACE>("D3D12GetDebugInterface")(IID_PPV_ARGS(&d)))) throw std::runtime_error("--validate needs the Direct3D debug layer: install \"Graphics Tools\" in the optional features of Windows");
        d->EnableDebugLayer();
    }
    HR12(CreateDXGIFactory1(IID_PPV_ARGS(&factory)));
    std::string want = lower(o.device); warp = want == "warp" || want == "cpu";
    if (!warp) {
        std::vector<ComPtr<IDXGIAdapter1>> all; ComPtr<IDXGIAdapter1> a;
        for (UINT i = 0; factory->EnumAdapters1(i, a.ReleaseAndGetAddressOf()) == S_OK; i++) { DXGI_ADAPTER_DESC1 d; HR12(a->GetDesc1(&d)); if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && SUCCEEDED(create(a.Get(), D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr))) all.push_back(a); }
        bool index = !want.empty() && want.size() < 4 && std::all_of(want.begin(), want.end(), [](unsigned char c) { return std::isdigit(c); }); std::string names; std::vector<std::string> list;
        for (size_t i = 0; i < all.size(); i++) {
            DXGI_ADAPTER_DESC1 d; HR12(all[i]->GetDesc1(&d)); auto n = narrow(d.Description); names += strf(" [%zu] %s", i, n.c_str()); list.push_back(strf("%zu: %s", i, n.c_str()));
            bool match = want.empty() || (index ? (size_t)std::stoi(want) == i : lower(n).find(want) != std::string::npos);
            if (match && (!adapter || d.DedicatedVideoMemory > desc.DedicatedVideoMemory)) { adapter = all[i]; desc = d; }
        }
        if (o.devices) { list.push_back("warp: Microsoft's software renderer"); throw NoDevice("", list); }
        if (all.empty() && want.empty()) { warp = true; std::printf("NOTE: no GPU driver found, using WARP, Microsoft's software renderer\n"); }
        else if (!adapter) throw std::runtime_error(all.empty() ? "no Direct3D 12 GPU found; --device warp uses Microsoft's software renderer" : "no GPU matches --device " + o.device + "; available:" + names);
    }
    if (warp) HR12(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)));
    HR12(adapter->GetDesc1(&desc)); name = narrow(desc.Description);
    for (auto l : {D3D_FEATURE_LEVEL_12_2, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0, D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0}) if (SUCCEEDED(create(adapter.Get(), l, IID_PPV_ARGS(&dev)))) { fl = l; break; }
    if (!dev) HR12(create(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)));
    for (int m = 0x69; m > sm; m--) { D3D12_FEATURE_DATA_SHADER_MODEL s{(D3D_SHADER_MODEL)m}; if (SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &s, sizeof s))) { sm = std::max(sm, (int)s.HighestShaderModel); break; } }   // models the system does not know yet are errors
    if (o.validate && SUCCEEDED(dev.As(&info))) info->SetMessageCountLimit(4096);
    D3D12_COMMAND_QUEUE_DESC q{D3D12_COMMAND_LIST_TYPE_DIRECT, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0}; HR12(dev->CreateCommandQueue(&q, IID_PPV_ARGS(&queue))); HR12(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)));
    const D3D12_DESCRIPTOR_RANGE v[3] = {{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, kSrvs, 0, 0, 0}, {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, kUavs, 0, 0, kSrvs}, {D3D12_DESCRIPTOR_RANGE_TYPE_CBV, kCbvs, 1, 0, kSrvs + kUavs}}, s{D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, kSmps, 0, 0, 0};
    D3D12_ROOT_PARAMETER p[3]{}; p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[0].Constants = {0, 0, sizeof(PC) / 4};
    p[1].ParameterType = p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[1].DescriptorTable = {3, v}; p[2].DescriptorTable = {1, &s};
    root = rootSignature({3, p, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT | D3D12_ROOT_SIGNATURE_FLAG_ALLOW_STREAM_OUTPUT});
    if (wine) { static const GUID k{0x39da4e09, 0xbd1c, 0x4198, {0x9f, 0xae, 0x86, 0xbb, 0xe3, 0xbe, 0x41, 0xfd}}; ComPtr<IUnknown> x; layer = SUCCEEDED(dev->QueryInterface(k, (void**)x.GetAddressOf())) ? "vkd3d-proton" : "wine"; }   // Wine has its own Direct3D, but another one may have been installed over it. Both offer an interface to their Vulkan objects.
    LARGE_INTEGER u{}; if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &u))) driver = strf("%u.%u.%u.%u", HIWORD(u.HighPart), LOWORD(u.HighPart), HIWORD(u.LowPart), LOWORD(u.LowPart));
    current = dev.Get();
}
static ComPtr<ID3D12RootSignature> makeRoot(ID3D12Device* dev, HRESULT r, ID3DBlob* b, ID3DBlob* e) {    if (FAILED(r)) throw std::runtime_error("root signature: " + (e ? std::string((const char*)e->GetBufferPointer(), strnlen((const char*)e->GetBufferPointer(), e->GetBufferSize())) : strf("0x%08lx", (unsigned long)r)));
    ComPtr<ID3D12RootSignature> s; HR12(dev->CreateRootSignature(0, b->GetBufferPointer(), b->GetBufferSize(), IID_PPV_ARGS(&s))); return s;
}
ComPtr<ID3D12RootSignature> Dx::rootSignature(const D3D12_ROOT_SIGNATURE_DESC& d) const {
    ComPtr<ID3DBlob> b, e; HRESULT r = entry<PFN_D3D12_SERIALIZE_ROOT_SIGNATURE>("D3D12SerializeRootSignature")(&d, D3D_ROOT_SIGNATURE_VERSION_1, &b, &e); return makeRoot(dev.Get(), r, b.Get(), e.Get());
}
ComPtr<ID3D12RootSignature> Dx::rootSignature(const D3D12_VERSIONED_ROOT_SIGNATURE_DESC& d) const {
    ComPtr<ID3DBlob> b, e; HRESULT r = entry<PFN_D3D12_SERIALIZE_VERSIONED_ROOT_SIGNATURE>("D3D12SerializeVersionedRootSignature")(&d, &b, &e); return makeRoot(dev.Get(), r, b.Get(), e.Get());
}
std::string Dx::missing(const std::string& n) const {
    auto need = [&](bool ok, const char* what) { return ok ? std::string() : std::string("needs ") + what; }; auto o = feature<D3D12_FEATURE_DATA_D3D12_OPTIONS>(D3D12_FEATURE_D3D12_OPTIONS);
    if (n == "doubles") return need(o.DoublePrecisionFloatShaderOps, "double precision in shaders");
    if (n == "logic_op") return need(o.OutputMergerLogicOp, "logic operations");
    if (n == "conservative") return need(o.ConservativeRasterizationTier >= D3D12_CONSERVATIVE_RASTERIZATION_TIER_1, "conservative rasterization");
    if (n == "tiled") return need(o.TiledResourcesTier >= D3D12_TILED_RESOURCES_TIER_1, "tiled resources");
    if (n == "rov") return need(o.ROVsSupported, "rasterizer ordered views");
    if (n == "depth_bounds") return need(feature<D3D12_FEATURE_DATA_D3D12_OPTIONS2>(D3D12_FEATURE_D3D12_OPTIONS2).DepthBoundsTestSupported, "the depth bounds test");
    if (n == "layer_from_vs") return need(o.VPAndRTArrayIndexFromAnyShaderFeedingRasterizerSupportedWithoutGSEmulation, "the array index as a vertex shader output");
    if (n == "list4") { ComPtr<ID3D12Device5> d; return need(SUCCEEDED(dev.As(&d)), "ID3D12Device5"); }
    // Written out, with the numbers of the features, because older Windows SDKs do not have these.
    struct Options9 { BOOL a, b, typed64, shared64, c; int d; }; struct Options11 { BOOL heap64; }; struct Options12 { int a; BOOL enhanced, b; }; struct Options14 { BOOL textureOps, a, stencilRefs; }; struct Options15 { BOOL a, stripCut; }; struct Options16 { BOOL depthBias, gpuUpload; }; struct Options21 { int a, b; BOOL c, startValues; };
    auto o1 = feature<D3D12_FEATURE_DATA_D3D12_OPTIONS1>(D3D12_FEATURE_D3D12_OPTIONS1);
    if (n.starts_with("sm:")) { if (dxil().empty()) return "needs a program built with the dxc compiler"; return need(sm >= (n[3] - '0') * 16 + n[5] - '0', ("shader model " + n.substr(3)).c_str()); }
    if (n.starts_with("binding:")) return need(o.ResourceBindingTier >= n[8] - '0', ("resource binding tier " + n.substr(8)).c_str());
    if (n.starts_with("rays:")) return need(feature<D3D12_FEATURE_DATA_D3D12_OPTIONS5>(D3D12_FEATURE_D3D12_OPTIONS5).RaytracingTier >= std::stoi(n.substr(5)), n == "rays:10" ? "ray tracing" : "ray tracing tier 1.1");
    if (n == "mesh") return need(feature<D3D12_FEATURE_DATA_D3D12_OPTIONS7>(D3D12_FEATURE_D3D12_OPTIONS7).MeshShaderTier >= D3D12_MESH_SHADER_TIER_1, "mesh shaders");
    if (n == "enhanced") return need(feature<Options12>((D3D12_FEATURE)41).enhanced, "enhanced barriers");
    if (n == "root11") { D3D12_FEATURE_DATA_ROOT_SIGNATURE r{D3D_ROOT_SIGNATURE_VERSION_1_1}; return need(SUCCEEDED(dev->CheckFeatureSupport(D3D12_FEATURE_ROOT_SIGNATURE, &r, sizeof r)) && r.HighestVersion >= D3D_ROOT_SIGNATURE_VERSION_1_1, "root signature 1.1"); }
    if (n == "gpu_upload") return need(feature<Options16>((D3D12_FEATURE)45).gpuUpload, "GPU upload heaps (resizable BAR)");
    if (n == "dynamic_bias") return need(feature<Options16>((D3D12_FEATURE)45).depthBias, "dynamic depth bias");
    if (n == "strip_cut") return need(feature<Options15>((D3D12_FEATURE)44).stripCut, "a dynamic strip cut value");
    if (n == "two_stencil_refs") return need(feature<Options14>((D3D12_FEATURE)43).stencilRefs, "separate stencil values for front and back");
    if (n == "view_instancing") return need(feature<D3D12_FEATURE_DATA_D3D12_OPTIONS3>(D3D12_FEATURE_D3D12_OPTIONS3).ViewInstancingTier >= D3D12_VIEW_INSTANCING_TIER_1, "view instancing");
    if (n == "feedback") return need(feature<D3D12_FEATURE_DATA_D3D12_OPTIONS7>(D3D12_FEATURE_D3D12_OPTIONS7).SamplerFeedbackTier >= D3D12_SAMPLER_FEEDBACK_TIER_0_9, "sampler feedback");
    if (n.starts_with("vrs:")) return need(feature<D3D12_FEATURE_DATA_D3D12_OPTIONS6>(D3D12_FEATURE_D3D12_OPTIONS6).VariableShadingRateTier >= n[4] - '0', ("variable rate shading tier " + n.substr(4)).c_str());
    if (n == "wave") return need(o1.WaveOps, "wave operations");
    if (n == "int64") return need(o1.Int64ShaderOps, "64-bit integers in shaders");
    if (n == "native16") return need(feature<D3D12_FEATURE_DATA_D3D12_OPTIONS4>(D3D12_FEATURE_D3D12_OPTIONS4).Native16BitShaderOpsSupported, "16-bit types in shaders");
    if (n == "barycentrics") return need(feature<D3D12_FEATURE_DATA_D3D12_OPTIONS3>(D3D12_FEATURE_D3D12_OPTIONS3).BarycentricsSupported, "barycentric coordinates");
    if (n == "atomic64_shared") return need(feature<Options9>((D3D12_FEATURE)37).shared64, "64-bit atomics on groupshared memory");
    if (n == "atomic64_buffer") return need(feature<Options11>((D3D12_FEATURE)40).heap64, "64-bit atomics on buffers in a descriptor heap");
    if (n == "texture_ops") return need(feature<Options14>((D3D12_FEATURE)43).textureOps, "advanced texture operations");
    if (n == "work_graphs") return need(feature<Options21>((D3D12_FEATURE)53).a >= 10, "work graphs");
    if (n == "start_values") return need(feature<Options21>((D3D12_FEATURE)53).startValues, "start vertex and instance in shaders");
    throw std::logic_error("unknown need " + n);
}
std::vector<uint8_t> Dx::code(const std::string& n, const std::string& top) {
    if (auto i = dxil().find(n); i != dxil().end()) return i->second;   // shader model 6, compiled at build time
    std::lock_guard l(codeLock_); if (auto i = code_.find(n); top.empty() && i != code_.end()) return i->second;
    static const auto compile = [] { auto m = LoadLibraryA("d3dcompiler_47.dll"); return m ? (pD3DCompile)(void*)GetProcAddress(m, "D3DCompile") : nullptr; }();
    if (!compile) throw std::runtime_error("d3dcompiler_47.dll not found; it is part of Windows 8.1 and later");
    auto s = top + dx::hlsl(n); ComPtr<ID3DBlob> b, e; HRESULT r = compile(s.data(), s.size(), n.c_str(), nullptr, nullptr, "main", (n.substr(n.rfind('.') + 1) + "_5_0").c_str(), D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL1, 0, &b, &e);
    if (FAILED(r)) {
        std::string m = e ? std::string((const char*)e->GetBufferPointer(), strnlen((const char*)e->GetBufferPointer(), e->GetBufferSize())) : strf("0x%08lx", (unsigned long)r); for (auto& c : m) if (c == '\n' || c == '\r') c = ' ';
        if (wine) throw SkipTest("Wine's HLSL compiler cannot build " + n + ": " + m.substr(0, 160));   // Microsoft's compiler must accept every shader, so there it is a failure
        throw std::runtime_error("shader " + n + " does not compile: " + m.substr(0, 600));
    }
    auto p = (const uint8_t*)b->GetBufferPointer(); std::vector<uint8_t> v(p, p + b->GetBufferSize()); if (top.empty()) code_[n] = v; return v;
}
uint64_t Dx::submit(ID3D12CommandList* c) { std::lock_guard l(submitLock_); queue->ExecuteCommandLists(1, &c); HR12(queue->Signal(fence_.Get(), ++last_)); return last_; }
uint64_t Dx::signal() { std::lock_guard l(submitLock_); HR12(queue->Signal(fence_.Get(), ++last_)); return last_; }
void Dx::wait(ID3D12Fence* f, uint64_t v) {
    if (hung) throw DeviceHung("the GPU has already been given up");
    // The event belongs to the thread. It may still be set by an earlier wait, so the fence value decides.
    thread_local HANDLE ev = CreateEventA(nullptr, FALSE, FALSE, nullptr); auto t0 = std::chrono::steady_clock::now(); bool armed = false;
    for (;;) {
        uint64_t x = f->GetCompletedValue(); if (x == UINT64_MAX) { HR12(dev->GetDeviceRemovedReason()); throw DeviceLost("the device was removed"); } if (x >= v) return;
        if (!armed) { HR12(f->SetEventOnCompletion(v, ev)); armed = true; }
        WaitForSingleObject(ev, 50);
        if (f->GetCompletedValue() < v && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() > opt.gpuTimeout) { hung = true; throw DeviceHung(strf("GPU did not finish within %g s", opt.gpuTimeout)); }
    }
}
void Dx::block() { ComPtr<ID3D12Fence> f; HR12(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&f))); HR12(queue->Wait(f.Get(), 1)); f.Detach(); }   // never signalled, and never cleaned up
void Dx::valCheck() {
    if (!info) return;
    std::string first; int n = 0;
    for (UINT64 i = 0, c = info->GetNumStoredMessages(); i < c; i++) {
        SIZE_T len = 0; if (FAILED(info->GetMessage(i, nullptr, &len))) continue;
        std::vector<char> b(len); auto m = (D3D12_MESSAGE*)b.data(); if (FAILED(info->GetMessage(i, m, &len)) || m->Severity > D3D12_MESSAGE_SEVERITY_ERROR) continue;
        if (!n++) first = m->pDescription;
    }
    info->ClearStoredMessages(); if (n) throw std::runtime_error(strf("%d validation error(s): %.400s", n, first.c_str()));
}
}
