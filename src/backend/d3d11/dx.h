// Direct3D 11 backend internals: device, and Env, the toolbox a test works with. Windows only.
#pragma once
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11_4.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include "backend/backend.h"
#include "platform.h"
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

namespace dx {
using Microsoft::WRL::ComPtr;
std::string strf(const char* fmt, ...) PRINTF_LIKE(1, 2);
const std::string& hlsl(std::string_view name);                  // generated from hlsl/*.hlsl
void hr(HRESULT, const char* call);                              // throws; DeviceLost if the device was removed
#define HR(x) ::dx::hr((x), #x)
using Ctx = ID3D11DeviceContext*;

struct Dx {
    Options opt; ComPtr<IDXGIFactory2> factory; ComPtr<IDXGIAdapter1> adapter; ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; ComPtr<ID3D11InfoQueue> info;
    D3D_FEATURE_LEVEL fl{}; DXGI_ADAPTER_DESC1 desc{}; std::string name, driver, layer; bool warp = false, wine = false;
    // The immediate context belongs to one thread at a time. Hold this from the first state change to the last draw.
    std::recursive_mutex lock;
    std::atomic<bool> hung{false};                               // nothing may be waited for any more, only abandoned
    std::atomic<bool> useEvents{true};                           // wait() sleeps until the GPU signals; off if the driver cannot do that
    explicit Dx(const Options&); ~Dx();
    std::string levelName() const { return strf("%d_%d", fl >> 12, fl >> 8 & 15); }
    std::string missing(const std::string& need) const;          // empty if the device has it
    template <class T> T feature(D3D11_FEATURE f) const { T t{}; if (FAILED(dev->CheckFeatureSupport(f, &t, sizeof t))) t = T{}; return t; }
    UINT format(DXGI_FORMAT f) const { UINT s = 0; return SUCCEEDED(dev->CheckFormatSupport(f, &s)) ? s : 0; }
    std::vector<uint8_t> code(const std::string& name, const std::string& top = "");   // top: extra first lines, never cached
           // compiled once, then cached
    void wait();                                                 // until the GPU has finished; DeviceHung after --gpu-timeout
    void block();                                                // --inject-hang: the GPU waits for a fence nobody signals
    void valCheck();                                             // throws if the debug layer reported errors since the last call
    void valClear() { if (info) info->ClearStoredMessages(); }
private:
    std::map<std::string, std::vector<uint8_t>> code_; std::mutex codeLock_;
};

struct Buf { ComPtr<ID3D11Buffer> b; ComPtr<ID3D11ShaderResourceView> s; ComPtr<ID3D11UnorderedAccessView> u; UINT size = 0; };
struct Tex {
    ComPtr<ID3D11Resource> r; ComPtr<ID3D11ShaderResourceView> s; ComPtr<ID3D11UnorderedAccessView> u; ComPtr<ID3D11RenderTargetView> t; ComPtr<ID3D11DepthStencilView> z;
    DXGI_FORMAT f{}; UINT w = 1, h = 1, d = 1, mips = 1, layers = 1;
};
constexpr UINT kSrv = D3D11_BIND_SHADER_RESOURCE, kUav = D3D11_BIND_UNORDERED_ACCESS, kRtv = D3D11_BIND_RENDER_TARGET, kDsv = D3D11_BIND_DEPTH_STENCIL;
struct TexDesc { DXGI_FORMAT f = DXGI_FORMAT_R8G8B8A8_UNORM; UINT w = 64, h = 64, mips = 1, layers = 1, samples = 1, bind = kSrv | kRtv, misc = 0; const D3D11_SUBRESOURCE_DATA* init = nullptr; };
// The first constant buffer of every shader, see tools/embed_hlsl.py.
struct PC { float t = 0, x = 0, y = 0; uint32_t a = 0; float v[4] = {1, 1, 1, 1}; float p[4] = {}; uint32_t u[4] = {}; };
// Shaders and fixed-function state of a draw. Empty members mean the D3D11 defaults, except that culling is off.
struct Pipe {
    ComPtr<ID3D11VertexShader> vs; ComPtr<ID3D11PixelShader> ps; ComPtr<ID3D11GeometryShader> gs; ComPtr<ID3D11HullShader> hs; ComPtr<ID3D11DomainShader> ds; ComPtr<ID3D11InputLayout> il;
    ComPtr<ID3D11RasterizerState> rs; ComPtr<ID3D11BlendState> bs; ComPtr<ID3D11DepthStencilState> dss; UINT mask = ~0u, ref = 0; std::array<float, 4> factor{1, 1, 1, 1}; D3D11_PRIMITIVE_TOPOLOGY topo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
};
using Srvs = std::vector<ID3D11ShaderResourceView*>; using Uavs = std::vector<ID3D11UnorderedAccessView*>;

class Env {
    ComPtr<ID3D11Buffer> pc_; std::string err_; ComPtr<ID3D11ShaderResourceView> view_;
    void read(ID3D11Resource*, UINT sub, const std::function<void(const D3D11_MAPPED_SUBRESOURCE&)>&, ID3D11Resource* staging);
    void corrupt(void* p, size_t n) const { if (inject) for (size_t i = 0; i < n; i++) ((uint8_t*)p)[i] ^= 0x5A; }
public:
    Dx& dx; ID3D11Device* dev; bool inject = false; std::shared_ptr<Witness> seen = std::make_shared<Witness>(); IDXGISwapChain1* swap = nullptr;   // swap: null when headless
    std::function<void(Ctx, float)> frame;                       // issues GPU work, once per game frame
    std::function<void()> check;                                 // compares the results of frame(0)
    explicit Env(Dx&);
    Env(const Env&) = delete;
    // --- objects. Everything is reference counted; what a test captures lives until it ends ---
    Buf buf(UINT size, const void* init = nullptr, UINT stride = 4, UINT bind = kSrv | kUav, UINT misc = 0, UINT uavFlags = 0);   // structured, default memory
    template <class T> Buf bufv(const std::vector<T>& v) { return buf((UINT)(v.size() * sizeof(T)), v.data(), sizeof(T)); }
    ComPtr<ID3D11Buffer> raw(D3D11_BUFFER_DESC, const void* init = nullptr);
    template <class T> ComPtr<ID3D11Buffer> plain(const std::vector<T>& v, UINT bind, UINT misc = 0) { return raw({(UINT)(v.size() * sizeof(T)), D3D11_USAGE_DEFAULT, bind, 0, misc, 0}, v.data()); }
    Buf out() { auto b = buf(16384); show(b); return b; }        // 4096 values, shown as a 64x64 picture
    Tex tex(TexDesc = {});                                       // 2D, with a view for each bind flag
    Tex target() { auto t = tex(); show(t.s.Get()); return t; }
    Tex depth(DXGI_FORMAT f = DXGI_FORMAT_D32_FLOAT, UINT w = 64, UINT h = 64) { return tex({.f = f, .w = w, .h = h, .bind = kDsv}); }
    ComPtr<ID3D11SamplerState> sampler(D3D11_FILTER = D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_MODE = D3D11_TEXTURE_ADDRESS_CLAMP, const std::function<void(D3D11_SAMPLER_DESC&)>& = {});
    ComPtr<ID3D11ComputeShader> cs(const std::string& name);
    Pipe pipe(const std::string& vs, const std::string& ps);     // names without the stage; either may be empty
    void geometry(Pipe&, const std::string& gs);
    void tess(Pipe&, const std::string& hs, const std::string& ds);
    void input(Pipe&, const std::string& vs, const std::vector<D3D11_INPUT_ELEMENT_DESC>&);
    void raster(Pipe&, const std::function<void(D3D11_RASTERIZER_DESC&)>&);
    void blend(Pipe&, const std::function<void(D3D11_BLEND_DESC&)>&);
    void depthState(Pipe&, const std::function<void(D3D11_DEPTH_STENCIL_DESC&)>&);
    // --- work ---
    void pc(Ctx, const PC&);                                     // fills and binds b0 for all stages
    void go(Ctx, const ComPtr<ID3D11ComputeShader>&, const Uavs&, const Srvs& = {}, UINT x = 64, UINT y = 1, UINT z = 1, const PC& = {});
    void begin(Ctx, const Tex& color, std::array<float, 4> clear = {0, 0, 0, 1}, const Tex* depth = nullptr, float cd = 1, UINT8 cs = 0);   // clears and binds, sets the viewport
    void bind(Ctx, const Pipe&);
    static void viewport(Ctx, float w, float h);
    void run(const std::function<void(Ctx)>&);                   // executes now and waits; leaves clean state
    ComPtr<ID3D11Query> query(D3D11_QUERY q, UINT misc = 0) { ComPtr<ID3D11Query> r; D3D11_QUERY_DESC d{q, misc}; HR(dev->CreateQuery(&d, &r)); return r; }
    void show(ID3D11ShaderResourceView* s) { view_ = s; }        // a 2D colour texture
    void show(const Buf& b) { view_ = b.s; }                     // 4096 packed RGBA8 values
    ID3D11ShaderResourceView* view() const { return view_.Get(); }
    // --- observations. All of them are corrupted by --inject-fail, so checks must go through these ---
    template <class T> std::vector<T> data(ID3D11Buffer* b) { D3D11_BUFFER_DESC d; b->GetDesc(&d); std::vector<T> v(d.ByteWidth / sizeof(T)); readBuffer(b, v.data(), d.ByteWidth); corrupt(v.data(), v.size() * sizeof(T)); seen->sawData(v.data(), sizeof(T), v.size()); return v; }
    template <class T> std::vector<T> data(const Buf& b) { return data<T>(b.b.Get()); }
    template <class T = uint32_t> std::vector<T> px(const Tex& t, UINT mip = 0, UINT layer = 0) {   // T: one texel; all slices of a 3D texture
        UINT w = std::max(1u, t.w >> mip), h = std::max(1u, t.h >> mip), d = std::max(1u, t.d >> mip); std::vector<T> v((size_t)w * h * d); readTexture(t, mip, layer, v.data(), w * sizeof(T), h, d); corrupt(v.data(), v.size() * sizeof(T)); seen->saw(v.data(), sizeof(T), w, (size_t)h * d); return v;
    }
    template <class T> T result(ID3D11Asynchronous* q) { T t{}; readQuery(q, &t, sizeof t); corrupt(&t, sizeof t); return t; }
    template <class T> T obs(T v) { corrupt(&v, sizeof v); return v; }
    bool obs(bool v) { return v != inject; }
    void expect(bool ok, const std::string& msg) { if (!ok && err_.empty()) { err_ = msg; seen->failed(); } }
    template <class A, class B> void eq(const A& got, B want, const char* what) { bool ok = got == (A)want; if constexpr (std::is_same_v<A, uint32_t>) seen->checked(got, (A)want, ok, false); if (!ok) expect(false, strf("%s: got %llu, expected %llu", what, (unsigned long long)got, (unsigned long long)want)); }
    void close(const uint32_t& got, std::array<int, 4> want, const char* what, int tol = 3);   // colours, tolerance in 1/255
    void grid(const Buf&, const std::function<uint32_t(uint32_t)>& want, const char* what);
    void grid(const Tex&, const std::function<uint32_t(uint32_t)>& want, const char* what);
    void raise() { if (!err_.empty()) throw std::runtime_error(std::exchange(err_, {})); }
    void verify();                                               // frame(0) and check; throws on a mismatch
private:
    void readBuffer(ID3D11Buffer*, void*, UINT size); void readTexture(const Tex&, UINT mip, UINT layer, void*, size_t row, UINT h, UINT d); void readQuery(ID3D11Asynchronous*, void*, UINT size);
    void compare(const std::vector<uint32_t>&, const std::function<uint32_t(uint32_t)>&, const char*);
};
constexpr uint32_t rgba(int r, int g, int b, int a = 255) { return (uint32_t)r | (uint32_t)g << 8 | (uint32_t)b << 16 | (uint32_t)a << 24; }
constexpr int at(int x, int y, int w = 64) { return y * w + x; }

struct TestDef { int sector; std::string id, name; std::vector<std::string> need, covers; std::function<void(Env&)> fn; D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0; };   // level: the lowest that can run it
constexpr auto L9_1 = D3D_FEATURE_LEVEL_9_1, L9_2 = D3D_FEATURE_LEVEL_9_2, L9_3 = D3D_FEATURE_LEVEL_9_3, L10_0 = D3D_FEATURE_LEVEL_10_0, L10_1 = D3D_FEATURE_LEVEL_10_1;
using Tests = std::vector<TestDef>;
struct Suite { int sector; void (*fill)(Tests&); static std::vector<Suite>& all() { static std::vector<Suite> v; return v; } };
#define DX_SUITE(n) static void fillSuite##n(Tests&); static const bool regSuite##n = (Suite::all().push_back({n, fillSuite##n}), true); static void fillSuite##n([[maybe_unused]] Tests& T)
}
