// Direct3D 12 backend internals: device, and Env, the toolbox a test works with. Windows only.
#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <initializer_list>
#include <d3d12.h>
#include <d3d12sdklayers.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include "backend/backend.h"
#include "platform.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string_view>
#include <utility>

namespace dx { const std::string& hlsl(std::string_view name); }  // generated from hlsl/*.hlsl, shared with Direct3D 11
namespace d12 {
const std::map<std::string, std::vector<uint8_t>, std::less<>>& dxil();   // generated from hlsl6/*.hlsl; empty if dxc was not found
using Microsoft::WRL::ComPtr;
std::string strf(const char* fmt, ...) PRINTF_LIKE(1, 2);
void hr(HRESULT, const char* call);                              // throws; DeviceLost if the device was removed
#define HR12(x) ::d12::hr((x), #x)
using State = D3D12_RESOURCE_STATES;
constexpr State kCommon = D3D12_RESOURCE_STATE_COMMON, kUavState = D3D12_RESOURCE_STATE_UNORDERED_ACCESS, kSrvState = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, kFrom = D3D12_RESOURCE_STATE_COPY_SOURCE, kTo = D3D12_RESOURCE_STATE_COPY_DEST, kRt = D3D12_RESOURCE_STATE_RENDER_TARGET, kDepth = D3D12_RESOURCE_STATE_DEPTH_WRITE;

struct Dx {
    Options opt; ComPtr<IDXGIFactory4> factory; ComPtr<IDXGIAdapter1> adapter; ComPtr<ID3D12Device> dev; ComPtr<ID3D12CommandQueue> queue; ComPtr<ID3D12InfoQueue> info; ComPtr<ID3D12RootSignature> root;
    D3D_FEATURE_LEVEL fl{}; DXGI_ADAPTER_DESC1 desc{}; std::string name, driver, layer; int sm = 0x51; bool warp = false, wine = false;   // sm: highest shader model, 0x66 for 6.6
   
    std::atomic<bool> hung{false};                               // nothing may be waited for any more, only abandoned
    explicit Dx(const Options&); ~Dx();
    std::string levelName() const { return strf("%d_%d", fl >> 12, fl >> 8 & 15); }
    std::string missing(const std::string& need) const;          // empty if the device has it
    template <class T> T feature(D3D12_FEATURE f) const { T t{}; if (FAILED(dev->CheckFeatureSupport(f, &t, sizeof t))) t = T{}; return t; }
    std::vector<uint8_t> code(const std::string& name, const std::string& top = "");   // compiled once, then cached; top: extra first lines, never cached
    ComPtr<ID3D12RootSignature> rootSignature(const D3D12_ROOT_SIGNATURE_DESC&) const, rootSignature(const D3D12_VERSIONED_ROOT_SIGNATURE_DESC&) const;
    uint64_t submit(ID3D12CommandList*);                         // on the direct queue; returns the fence value to wait for
    uint64_t signal();
    bool done(uint64_t v) const { return fence_->GetCompletedValue() >= v; }
    void wait(uint64_t v) { wait(fence_.Get(), v); }
    void wait(ID3D12Fence*, uint64_t v);                         // DeviceHung after --gpu-timeout
    void wait() { wait(signal()); }                              // until everything submitted so far has finished
    void block();                                                // --inject-hang: the queue waits for a fence nobody signals
    void valCheck();                                             // throws if the debug layer reported errors since the last call
    void valClear() { if (info) info->ClearStoredMessages(); }
private:
    std::map<std::string, std::vector<uint8_t>> code_; std::mutex codeLock_, submitLock_; ComPtr<ID3D12Fence> fence_; uint64_t last_ = 0;
};

// A resource with the state it is in. Copies share the state. Buffers fall back to COMMON after every submission, as Direct3D defines.
struct Res {
    struct Track { State s = kCommon; uint64_t list = 0; };
    ComPtr<ID3D12Resource> r; std::shared_ptr<Track> track; UINT stride = 4; bool buffer = false, fixed = false;   // fixed: upload and readback memory never changes state
    ID3D12Resource* get() const { return r.Get(); }
};
struct Buf : Res { UINT size = 0; D3D12_GPU_VIRTUAL_ADDRESS va() const { return r->GetGPUVirtualAddress(); } };
struct Tex : Res { DXGI_FORMAT f{}; UINT w = 1, h = 1, d = 1, mips = 1, layers = 1, samples = 1; bool cube = false; D3D12_CPU_DESCRIPTOR_HANDLE rtv{}, dsv{}; };
constexpr auto kRtv = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, kDsv = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, kUav = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, kNone = D3D12_RESOURCE_FLAG_NONE;
struct TexDesc { DXGI_FORMAT f = DXGI_FORMAT_R8G8B8A8_UNORM; UINT w = 64, h = 64, d = 1, mips = 1, layers = 1, samples = 1; D3D12_RESOURCE_FLAGS flags = kRtv; bool cube = false; };

// One command list being recorded.
struct Cmd {
    ID3D12GraphicsCommandList* c; uint64_t id;                   // id: unique for each recording
    explicit Cmd(ID3D12GraphicsCommandList* l) : c(l), id(++next()) {}
    ID3D12GraphicsCommandList* operator->() const { return c; }
    void to(const Res&, State);                                  // barrier into a state; between two UAV uses, a UAV barrier
    static std::atomic<uint64_t>& next() { static std::atomic<uint64_t> n{0}; return n; }
};

// The root signature all ordinary tests share: b0 as 16 root constants, one table with t0-t7, u0-u7 and b1-b4, one with s0-s3.
constexpr UINT kSrvs = 8, kUavs = 8, kCbvs = 4, kSmps = 4, kTable = kSrvs + kUavs + kCbvs;
struct PC { float t = 0, x = 0, y = 0; uint32_t a = 0; float v[4] = {1, 1, 1, 1}; float p[4] = {}; uint32_t u[4] = {}; };   // as in tools/embed_hlsl.py
using Smp = D3D12_SAMPLER_DESC;
struct Views { std::vector<Res> srv, uav; std::vector<Buf> cbv; std::vector<Smp> smp; };
struct Set { ID3D12DescriptorHeap *views = nullptr, *samplers = nullptr; UINT at = 0; D3D12_GPU_DESCRIPTOR_HANDLE v{}, s{}; std::shared_ptr<const Views> keep; };   // keep: descriptors do not hold on to their resources, so this does

// A graphics pipeline to be. d starts with the usual defaults: no culling, no depth test, one RGBA8 target.
struct Gp {
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d{}; std::string vs, ps, gs, hs, ds; std::vector<D3D12_INPUT_ELEMENT_DESC> il; std::vector<D3D12_SO_DECLARATION_ENTRY> so; std::vector<UINT> strides; std::vector<uint8_t> psCode;   // psCode: compiled code in place of the name ps
    explicit Gp(std::string v = "", std::string p = "");
    D3D12_RENDER_TARGET_BLEND_DESC& rt(int i = 0) { return d.BlendState.RenderTarget[i]; }
    void depth(D3D12_COMPARISON_FUNC f = D3D12_COMPARISON_FUNC_LESS, DXGI_FORMAT z = DXGI_FORMAT_D32_FLOAT) { d.DepthStencilState.DepthEnable = TRUE; d.DepthStencilState.DepthFunc = f; d.DSVFormat = z; }
    void type(D3D12_PRIMITIVE_TOPOLOGY_TYPE t) { d.PrimitiveTopologyType = t; }
};
using Pso = ComPtr<ID3D12PipelineState>;

class Env {
    std::string err_; ComPtr<ID3D12DescriptorHeap> views_, smps_, rtvs_, dsvs_; UINT nv_ = 0, ns_ = 0, nr_ = 0, nd_ = 0, sv_, ss_, sr_, sd_; ComPtr<ID3D12CommandAllocator> alloc_; ComPtr<ID3D12GraphicsCommandList> list_; Res view_;
    void corrupt(void* p, size_t n) const { if (inject) for (size_t i = 0; i < n; i++) ((uint8_t*)p)[i] ^= 0x5A; }
public:
    Dx& dx; ID3D12Device* dev; bool inject = false; std::shared_ptr<Witness> seen = std::make_shared<Witness>(); IDXGISwapChain3* swap = nullptr;   // swap: null when headless
    std::function<void(Cmd&, float)> frame;                      // records GPU work, once per game frame
    std::function<void()> check;                                 // compares the results of frame(0)
    explicit Env(Dx&);
    ~Env();
    Env(const Env&) = delete;
    // --- objects. Everything is reference counted; what a test captures lives until it ends ---
    Res resource(const D3D12_RESOURCE_DESC&, D3D12_HEAP_TYPE = D3D12_HEAP_TYPE_DEFAULT, State = kCommon, const D3D12_CLEAR_VALUE* = nullptr);
    static D3D12_RESOURCE_DESC bufDesc(UINT64 size, D3D12_RESOURCE_FLAGS f = kNone) { return {D3D12_RESOURCE_DIMENSION_BUFFER, 0, size, 1, 1, 1, DXGI_FORMAT_UNKNOWN, {1, 0}, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, f}; }
    static D3D12_RESOURCE_DESC texDesc(const TexDesc&);
    static D3D12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE t) { return {t, D3D12_CPU_PAGE_PROPERTY_UNKNOWN, D3D12_MEMORY_POOL_UNKNOWN, 0, 0}; }
    Buf buf(UINT size, const void* init = nullptr, UINT stride = 4, D3D12_RESOURCE_FLAGS = kUav);   // default memory, zeroed without init
    template <class T> Buf bufv(const std::vector<T>& v, D3D12_RESOURCE_FLAGS f = kUav) { return buf((UINT)(v.size() * sizeof(T)), v.data(), sizeof(T), f); }
    Buf host(UINT size, const void* init = nullptr, D3D12_HEAP_TYPE = D3D12_HEAP_TYPE_UPLOAD);       // memory the CPU can map
    Buf out() { auto b = buf(16384); show(b); return b; }        // 4096 values, shown as a 64x64 picture
    Tex tex(TexDesc = {}, const void* init = nullptr);           // init: tightly packed first mip of every layer
    Tex wrap(const Res&, const TexDesc&);                        // views for a resource made elsewhere
    Tex target() { auto t = tex(); show(t); return t; }
    Tex depth(DXGI_FORMAT f = DXGI_FORMAT_D32_FLOAT, UINT w = 64, UINT h = 64) { return tex({.f = f, .w = w, .h = h, .flags = kDsv}); }
    static Smp smp(D3D12_FILTER f = D3D12_FILTER_MIN_MAG_MIP_POINT, D3D12_TEXTURE_ADDRESS_MODE m = D3D12_TEXTURE_ADDRESS_MODE_CLAMP) { return {f, m, m, m, 0, 1, D3D12_COMPARISON_FUNC_NEVER, {}, 0, D3D12_FLOAT32_MAX}; }
    Set set(const Views&);                                       // writes a table; what it does not name becomes a null view
    void srv(const Set&, UINT slot, ID3D12Resource*, const D3D12_SHADER_RESOURCE_VIEW_DESC*); void uav(const Set&, UINT slot, ID3D12Resource*, const D3D12_UNORDERED_ACCESS_VIEW_DESC*, ID3D12Resource* counter = nullptr);   // replaces one view
    D3D12_CPU_DESCRIPTOR_HANDLE rtv(const Res&, const D3D12_RENDER_TARGET_VIEW_DESC*), dsv(const Res&, const D3D12_DEPTH_STENCIL_VIEW_DESC*);
    Pso cs(const std::string& name, ID3D12RootSignature* = nullptr); Pso gfx(const Gp&, ID3D12RootSignature* = nullptr);
    ComPtr<ID3D12QueryHeap> queries(D3D12_QUERY_HEAP_TYPE t, UINT n) { ComPtr<ID3D12QueryHeap> q; D3D12_QUERY_HEAP_DESC d{t, n, 0}; HR12(dev->CreateQueryHeap(&d, IID_PPV_ARGS(&q))); return q; }
    // --- work ---
    void heaps(Cmd&) const; void pc(Cmd&, const PC&) const;      // pc: graphics root constants
    void go(Cmd&, const Pso&, const Set&, UINT x = 64, UINT y = 1, UINT z = 1, const PC& = {}) const;
    void begin(Cmd&, const Tex& color, std::array<float, 4> clear = {0, 0, 0, 1}, const Tex* depth = nullptr, float cd = 1, UINT8 cs = 0);   // barriers, clears, targets and viewport
    void bind(Cmd&, const Pso&, const Set* = nullptr, D3D12_PRIMITIVE_TOPOLOGY = D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST) const;
    static void viewport(Cmd&, float w, float h);
    void run(const std::function<void(Cmd&)>&);                  // executes now and waits
    void upload(const Res&, const void*, size_t row, UINT sub = 0);  // tightly packed rows into one subresource, now
    void show(const Res& r) { view_ = r; }                       // a 2D colour texture, or 4096 packed RGBA8 values
    const Res& view() const { return view_; }
    // --- observations. All of them are corrupted by --inject-fail, so checks must go through these ---
    template <class T> std::vector<T> data(const Buf& b) { std::vector<T> v(b.size / sizeof(T)); readBuffer(b, v.data(), b.size); corrupt(v.data(), v.size() * sizeof(T)); seen->sawData(v.data(), sizeof(T), v.size()); return v; }
    template <class T = uint32_t> std::vector<T> px(const Tex& t, UINT mip = 0, UINT layer = 0) {   // T: one texel; all slices of a 3D texture
        UINT w = std::max(1u, t.w >> mip), h = std::max(1u, t.h >> mip), d = std::max(1u, t.d >> mip); std::vector<T> v((size_t)w * h * d); readTexture(t, layer * t.mips + mip, v.data(), w * sizeof(T), h, d); corrupt(v.data(), v.size() * sizeof(T)); seen->saw(v.data(), sizeof(T), w, (size_t)h * d); return v;
    }
    template <class T> T obs(T v) { corrupt(&v, sizeof v); return v; }
    bool obs(bool v) { return v != inject; }
    void expect(bool ok, const std::string& msg) { if (!ok && err_.empty()) { err_ = msg; seen->failed(); } }
    template <class A, class B> void eq(const A& got, B want, const char* what) { bool ok = got == (A)want; if constexpr (std::is_same_v<A, uint32_t>) seen->checked(got, (A)want, ok, false); if (!ok) expect(false, strf("%s: got %llu, expected %llu", what, (unsigned long long)got, (unsigned long long)want)); }
    void close(const uint32_t& got, std::array<int, 4> want, const char* what, int tol = 3);   // colours, tolerance in 1/255
    void grid(const Buf& b, const std::function<uint32_t(uint32_t)>& f, const char* what) { compare(data<uint32_t>(b), f, what); }
    void grid(const Tex& t, const std::function<uint32_t(uint32_t)>& f, const char* what) { compare(px(t), f, what); }
    void raise() { if (!err_.empty()) throw std::runtime_error(std::exchange(err_, {})); }
    void verify();                                               // frame(0) and check; throws on a mismatch
private:
    void readBuffer(const Buf&, void*, UINT size); void readTexture(const Tex&, UINT sub, void*, size_t row, UINT h, UINT d); void compare(const std::vector<uint32_t>&, const std::function<uint32_t(uint32_t)>&, const char*);
};
constexpr uint32_t rgba(int r, int g, int b, int a = 255) { return (uint32_t)r | (uint32_t)g << 8 | (uint32_t)b << 16 | (uint32_t)a << 24; }
constexpr int at(int x, int y, int w = 64) { return y * w + x; }

struct TestDef { int sector; std::string id, name; std::vector<std::string> need, covers; std::function<void(Env&)> fn; };
using Tests = std::vector<TestDef>;
struct Suite { int sector; void (*fill)(Tests&); static std::vector<Suite>& all() { static std::vector<Suite> v; return v; } };
#define D12_SUITE(n) static void fillSuite##n(Tests&); static const bool regSuite##n = (Suite::all().push_back({n, fillSuite##n}), true); static void fillSuite##n([[maybe_unused]] Tests& T)
}
