// Stand-alone program, independent of SpacePixel, for a memory growth seen in its Direct3D 11 stability run on NVIDIA
// (RTX 3050 Laptop GPU, driver 610.91) but not on Intel. Threads read back 16 MB buffers and 1 MB textures, alone and in
// turn, and the private memory of the process is compared at the start and end of each phase. Every object is released after use, and all context calls are made under one lock.
//
// Build:  cl /std:c++17 /O2 /EHsc d3d11_memory_growth.cpp
// Run:    d3d11_memory_growth [part of the GPU's name] [seconds per phase, default 60]
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <psapi.h>
#include <wrl/client.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cwctype>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifdef _MSC_VER
#pragma comment(lib, "d3d11")
#pragma comment(lib, "dxgi")
#endif
using Microsoft::WRL::ComPtr;

static void check(HRESULT r, const char* what) { if (FAILED(r)) { std::printf("%s failed: 0x%08lx\n", what, (unsigned long)r); std::fflush(stdout); std::_Exit(2); } }
#define HR(x) check((x), #x)
static double privateMB() { PROCESS_MEMORY_COUNTERS_EX c{}; K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&c, sizeof c); return (c.PrivateUsage ? c.PrivateUsage : c.WorkingSetSize) / 1048576.; }

constexpr UINT kBig = 16u << 20, kPic = 512, kChunks = 64;
struct Phase { const char* name; bool buffers, textures, reuse; unsigned threads; };
struct Gpu { ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; std::mutex lock; };

class Worker {
    Gpu& g; const Phase& p; HANDLE ev = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    ComPtr<ID3D11Buffer> a, b, keepBuffer; ComPtr<ID3D11UnorderedAccessView> view; ComPtr<ID3D11Texture2D> pic, keepPic; ComPtr<ID3D11RenderTargetView> target;
    void wait() {
        ComPtr<ID3D11Query> q; D3D11_QUERY_DESC d{D3D11_QUERY_EVENT, 0}; HR(g.dev->CreateQuery(&d, &q)); ComPtr<IDXGIDevice2> x; bool armed;
        { std::lock_guard<std::mutex> l(g.lock); g.ctx->End(q.Get()); armed = SUCCEEDED(g.dev.As(&x)) && SUCCEEDED(x->EnqueueSetEvent(ev)); g.ctx->Flush(); }
        if (armed) WaitForSingleObject(ev, 5000);
        for (;;) { BOOL done = FALSE; HRESULT r; { std::lock_guard<std::mutex> l(g.lock); r = g.ctx->GetData(q.Get(), &done, sizeof done, 0); } HR(r); if (r == S_OK) return; std::this_thread::yield(); }
    }
    void readBack(ID3D11Resource* from, ID3D11Resource* staging, UINT rows, UINT rowBytes, UINT32 want) {
        { std::lock_guard<std::mutex> l(g.lock); g.ctx->CopyResource(staging, from); } wait();
        std::lock_guard<std::mutex> l(g.lock); D3D11_MAPPED_SUBRESOURCE m{}; HR(g.ctx->Map(staging, 0, D3D11_MAP_READ, 0, &m));
        for (UINT y = 0; y < rows; y++) { auto v = (const UINT32*)((const char*)m.pData + (size_t)y * m.RowPitch); for (UINT i = 0; i < rowBytes / 4; i += 256) if (v[i] != want) { std::printf("wrong data read back\n"); std::fflush(stdout); std::_Exit(3); } }
        g.ctx->Unmap(staging, 0);
    }
    ComPtr<ID3D11Buffer> buffer(D3D11_USAGE u, UINT bind, UINT cpu) { ComPtr<ID3D11Buffer> r; D3D11_BUFFER_DESC d{kBig, u, bind, cpu, bind ? (UINT)D3D11_RESOURCE_MISC_BUFFER_STRUCTURED : 0u, bind ? 4u : 0u}; HR(g.dev->CreateBuffer(&d, nullptr, &r)); return r; }
    ComPtr<ID3D11Texture2D> texture(D3D11_USAGE u, UINT bind, UINT cpu) { ComPtr<ID3D11Texture2D> r; D3D11_TEXTURE2D_DESC d{kPic, kPic, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, u, bind, cpu, 0}; HR(g.dev->CreateTexture2D(&d, nullptr, &r)); return r; }
public:
    Worker(Gpu& g, const Phase& p) : g(g), p(p) {
        a = buffer(D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0); b = buffer(D3D11_USAGE_DEFAULT, D3D11_BIND_UNORDERED_ACCESS, 0); HR(g.dev->CreateUnorderedAccessView(a.Get(), nullptr, &view));
        pic = texture(D3D11_USAGE_DEFAULT, D3D11_BIND_RENDER_TARGET, 0); HR(g.dev->CreateRenderTargetView(pic.Get(), nullptr, &target));
    }
    ~Worker() { CloseHandle(ev); }   // every wait has finished
    void readBuffer(UINT n) {
        const UINT c[4] = {n, n, n, n};
        { std::lock_guard<std::mutex> l(g.lock); g.ctx->ClearState(); g.ctx->ClearUnorderedAccessViewUint(view.Get(), c); for (UINT k = 0; k < kChunks; k++) { UINT s = kBig / kChunks, f = (kChunks - 1 - k) * s; D3D11_BOX r{f, 0, 0, f + s, 1, 1}; g.ctx->CopySubresourceRegion(b.Get(), 0, k * s, 0, 0, a.Get(), 0, &r); } } wait();
        ComPtr<ID3D11Buffer> st = keepBuffer; if (!st) st = buffer(D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ); if (p.reuse) keepBuffer = st;
        readBack(b.Get(), st.Get(), 1, kBig, n);
    }
    void readTexture() {
        const float white[4] = {1, 1, 1, 1}; { std::lock_guard<std::mutex> l(g.lock); g.ctx->ClearState(); g.ctx->ClearRenderTargetView(target.Get(), white); } wait();
        ComPtr<ID3D11Texture2D> st = keepPic; if (!st) st = texture(D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ); if (p.reuse) keepPic = st;
        readBack(pic.Get(), st.Get(), kPic, kPic * 4, ~0u);
    }
};

int main(int argc, char** argv) {
    std::wstring want; if (argc > 1) for (char c : std::string(argv[1])) want += (wchar_t)std::towlower((unsigned char)c);
    double seconds = argc > 2 ? std::atof(argv[2]) : 60; if (seconds < 1) { std::printf("usage: d3d11_memory_growth [GPU name] [seconds per phase]\n"); return 1; }
    ComPtr<IDXGIFactory1> f; HR(CreateDXGIFactory1(IID_PPV_ARGS(&f))); ComPtr<IDXGIAdapter1> a, pick; DXGI_ADAPTER_DESC1 d{};
    for (UINT i = 0; f->EnumAdapters1(i, a.ReleaseAndGetAddressOf()) == S_OK && !pick; i++) { a->GetDesc1(&d); std::wstring n = d.Description; for (auto& c : n) c = (wchar_t)std::towlower(c); if (n.find(want) != std::wstring::npos) pick = a; }
    if (!pick) { std::printf("no GPU with that name\n"); return 1; }
    LARGE_INTEGER v{}; pick->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v); std::printf("%ls, driver %u.%u.%u.%u\n\n", d.Description, HIWORD(v.HighPart), LOWORD(v.HighPart), HIWORD(v.LowPart), LOWORD(v.LowPart));
    const Phase phases[] = {{"16 MB buffers only", true, false, false, 8}, {"1 MB textures only", false, true, false, 8}, {"both", true, true, false, 8}, {"both, 1 thread", true, true, false, 1}, {"both, staging reused", true, true, true, 8}};
    std::printf("%-22s %8s %10s %10s %10s %12s\n", "Phase", "Rounds", "Start MB", "End MB", "Closed MB", "KB per round");
    for (auto& p : phases) {
        double start = 0, end = 0; unsigned long long n0 = 0, n1 = 0;
        {
            Gpu g; HR(D3D11CreateDevice(pick.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &g.dev, nullptr, &g.ctx));
            std::atomic<bool> stop{false}; std::atomic<unsigned long long> rounds{0}; std::vector<std::thread> t;
            for (unsigned w = 0; w < p.threads; w++) t.emplace_back([&, w] { Worker x(g, p); for (UINT n = w; !stop; n++) { if (p.buffers) x.readBuffer(n); if (p.textures) x.readTexture(); rounds++; } });
            // Averages of the last tenth of the warm-up and of the run, since short-lived buffers make single values jump.
            auto sample = [&](unsigned long long& n) { double sum = 0; for (int i = 0; i < 50; i++) { sum += privateMB(); std::this_thread::sleep_for(std::chrono::duration<double>(seconds / 500)); } n = rounds; return sum / 50; };
            std::this_thread::sleep_for(std::chrono::duration<double>(seconds * .15)); start = sample(n0);
            std::this_thread::sleep_for(std::chrono::duration<double>(seconds * .65)); end = sample(n1);
            stop = true; for (auto& x : t) x.join(); g.ctx->ClearState(); g.ctx->Flush();
        }
        std::printf("%-22s %8llu %10.0f %10.0f %10.0f %12.2f\n", p.name, n1, start, end, privateMB(), n1 > n0 ? (end - start) * 1024 / (double)(n1 - n0) : 0.); std::fflush(stdout);
    }
}
