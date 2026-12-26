// Memory, buffers, copies, descriptors, submission.
#include "backend/d3d12/tests/common.h"
namespace d12 {
D12_SUITE(1) {
T.push_back({1, "structured_buffer", "STRUCTURED BUFFERS", {}, {}, [](Env& e) { simple(e, "pat", pat, "shader output"); }});
T.push_back({1, "buffer_copy", "BUFFER COPIES", {}, {}, [](Env& e) {
    auto o = e.out(); auto a = e.bufv(pattern()); e.frame = [=](Cmd& c, float) { c.to(a, kFrom); c.to(o, kTo); for (UINT k = 0; k < 64; k++) c->CopyBufferRegion(o.get(), k * 256, a.get(), (63 - k) * 256, 256); }; e.check = [=, &e] { e.grid(o, [](uint32_t i) { return pat((63 - i / 64) * 64 + i % 64); }, "rows in reverse order"); };
}});
T.push_back({1, "copy_resource", "WHOLE RESOURCE COPIES", {}, {}, [](Env& e) {
    auto p = pattern(); auto a = e.tex({}, p.data()), i = e.target(); e.frame = [=](Cmd& c, float) { c.to(a, kFrom); c.to(i, kTo); c->CopyResource(i.get(), a.get()); }; e.check = [=, &e] { e.grid(i, pat, "copied texture"); };
}});
T.push_back({1, "raw_buffer", "RAW BUFFERS", {}, {}, [](Env& e) {
    auto o = e.out(), a = e.bufv(pattern()); auto s = e.set({}); auto p = e.cs("raw"); D3D12_SHADER_RESOURCE_VIEW_DESC r{}; r.Format = DXGI_FORMAT_R32_TYPELESS; r.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; r.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; r.Buffer = {0, 4096, 0, D3D12_BUFFER_SRV_FLAG_RAW}; e.srv(s, 0, a.get(), &r);
    D3D12_UNORDERED_ACCESS_VIEW_DESC u{}; u.Format = DXGI_FORMAT_R32_TYPELESS; u.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; u.Buffer.NumElements = 4096; u.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW; e.uav(s, 0, o.get(), &u);
    e.frame = [=, &e](Cmd& c, float) { c.to(a, kSrvState); c.to(o, kUavState); e.go(c, p, s); }; e.check = [=, &e] { e.grid(o, [](uint32_t i) { return pat(i ^ 1); }, "swapped pairs"); };
}});
T.push_back({1, "typed_buffer", "TYPED BUFFERS", {}, {}, [](Env& e) {
    auto o = e.out(), a = e.bufv(pattern()); auto s = e.set({}); auto p = e.cs("typed"); D3D12_SHADER_RESOURCE_VIEW_DESC r{}; r.Format = DXGI_FORMAT_R8G8B8A8_UNORM; r.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; r.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; r.Buffer.NumElements = 4096; e.srv(s, 0, a.get(), &r);
    D3D12_UNORDERED_ACCESS_VIEW_DESC u{}; u.Format = DXGI_FORMAT_R32_UINT; u.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; u.Buffer.NumElements = 4096; e.uav(s, 0, o.get(), &u);
    e.frame = [=, &e](Cmd& c, float) { c.to(a, kSrvState); c.to(o, kUavState); e.go(c, p, s); }; e.check = [=, &e] { e.grid(o, pat, "converted values"); };
}});
T.push_back({1, "constant_buffers", "CONSTANT BUFFERS", {}, {}, [](Env& e) {
    float f[64] = {1.5f, 2.5f, 3.5f, 4.5f, 5.5f, 6.5f, 0, 0, 7.5f, 8.5f, 0, 0, 9.5f, 10.5f}; uint32_t u[64] = {11, 12, 13, 14}; auto a = e.host(256, f), b = e.host(256, u); auto o = e.out(); auto s = e.set({.uav = {o}, .cbv = {a, b}}); auto p = e.cs("cbuf");
    e.frame = [=, &e](Cmd& c, float) { c.to(o, kUavState); e.go(c, p, s, 1); };
    e.check = [=, &e] { auto v = e.data<uint32_t>(o); const float w[6] = {1.5f, 2.5f, 4.5f, 6.5f, 7.5f, 10.5f}; for (size_t i = 0; i < 6; i++) { uint32_t x; std::memcpy(&x, &w[i], 4); e.eq(v[i], x, "packed float"); } e.eq(v[6], 11u, "first integer"); e.eq(v[7], 14u, "last integer"); };
}});
T.push_back({1, "constant_ring", "ONE CONSTANT BUFFER, MANY OFFSETS", {}, {}, [](Env& e) {   // the usual way to give every draw its own data
    std::vector<uint32_t> v(256); for (uint32_t k = 0; k < 4; k++) { v[k * 64] = k; v[k * 64 + 1] = 0xff000000u | 60 * (k + 1); } auto b = e.host(1024, v.data()); auto o = e.out(); std::array<Set, 4> s; for (UINT k = 0; k < 4; k++) { s[k] = e.set({.uav = {o}}); D3D12_CONSTANT_BUFFER_VIEW_DESC d{b.va() + k * 256, 256}; auto h = s[k].views->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)(s[k].at + kSrvs + kUavs) * e.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); e.dev->CreateConstantBufferView(&d, h); } auto p = e.cs("cbquarter");
    e.frame = [=, &e, keep = b](Cmd& c, float) { c.to(o, kUavState); for (auto& x : s) e.go(c, p, x, 16); }; e.check = [=, &e] { e.grid(o, [](uint32_t i) { return 0xff000000u | 60 * (i / 1024 + 1); }, "quarter from its own offset"); };
}});
T.push_back({1, "root_descriptors", "ROOT DESCRIPTORS", {}, {}, [](Env& e) {   // buffer addresses straight in the root signature, without any heap
    D3D12_ROOT_PARAMETER p[4]{}; p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_UAV; p[1].ParameterType = p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[1].Descriptor.ShaderRegister = 1; p[2].Descriptor.ShaderRegister = 2; p[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[3].Constants = {0, 0, 16};
    auto r = e.dx.rootSignature({4, p, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE}); auto s = e.cs("cbquarter", r.Get()); std::vector<uint32_t> v(256); for (uint32_t k = 0; k < 4; k++) { v[k * 64] = k; v[k * 64 + 1] = 0xff000000u | 50 * (k + 1); } auto b = e.host(1024, v.data()); auto o = e.out();
    e.frame = [=](Cmd& c, float) { c.to(o, kUavState); c->SetComputeRootSignature(r.Get()); c->SetPipelineState(s.Get()); c->SetComputeRootUnorderedAccessView(0, o.va()); for (UINT k = 0; k < 4; k++) { c->SetComputeRootConstantBufferView(1, b.va() + k * 256); c->Dispatch(16, 1, 1); } };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return 0xff000000u | 50 * (i / 1024 + 1); }, "quarter from its own address"); };
}});
T.push_back({1, "root_constants", "ROOT CONSTANTS", {}, {}, [](Env& e) {
    auto o = e.out(); auto s = e.cs("st_fill"); auto t = e.set({.uav = {o}}); e.frame = [=, &e](Cmd& c, float) { c.to(o, kUavState); e.go(c, s, t, 16, 1, 1, args(3, 0xff000000u)); }; e.check = [=, &e] { e.grid(o, [](uint32_t i) { return i * 3 ^ 0xff000000u; }, "computed from constants"); };
}});
T.push_back({1, "descriptor_copies", "COPYING DESCRIPTORS", {}, {}, [](Env& e) {   // written in a heap only the CPU sees, then copied into the visible one
    auto o = e.out(); auto px = pattern(); auto a = e.tex({}, px.data()); D3D12_DESCRIPTOR_HEAP_DESC d{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0}; ComPtr<ID3D12DescriptorHeap> h; HR12(e.dev->CreateDescriptorHeap(&d, IID_PPV_ARGS(&h))); UINT n = e.dev->GetDescriptorHandleIncrementSize(d.Type); auto from = h->GetCPUDescriptorHandleForHeapStart(), second = from; second.ptr += n;
    D3D12_SHADER_RESOURCE_VIEW_DESC r{}; r.Format = DXGI_FORMAT_R8G8B8A8_UNORM; r.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; r.Shader4ComponentMapping = D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(2, 1, 0, 3); r.Texture2D.MipLevels = 1; e.dev->CreateShaderResourceView(a.get(), &r, from); D3D12_UNORDERED_ACCESS_VIEW_DESC u{}; u.Format = DXGI_FORMAT_UNKNOWN; u.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; u.Buffer.NumElements = 4096; u.Buffer.StructureByteStride = 4; e.dev->CreateUnorderedAccessView(o.get(), nullptr, &u, second);
    auto s = e.set({}); auto to = s.views->GetCPUDescriptorHandleForHeapStart(); to.ptr += (SIZE_T)s.at * n; e.dev->CopyDescriptorsSimple(1, to, from, d.Type); to.ptr += (SIZE_T)kSrvs * n; e.dev->CopyDescriptorsSimple(1, to, second, d.Type); auto p = e.cs("texload");
    e.frame = [=, &e](Cmd& c, float) { c.to(a, kSrvState); c.to(o, kUavState); e.go(c, p, s, 8, 8); }; e.check = [=, &e] { e.grid(o, [](uint32_t i) { uint32_t x = pat(i); return (x & 0xff00ff00u) | (x >> 16 & 255) | (x & 255) << 16; }, "red and blue exchanged by the view"); };
}});
T.push_back({1, "placed_resources", "PLACED RESOURCES", {}, {}, [](Env& e) {   // two buffers in one heap must not touch each other
    D3D12_HEAP_DESC d{4 << 16, Env::heap(D3D12_HEAP_TYPE_DEFAULT), 0, D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS}; ComPtr<ID3D12Heap> h; HR12(e.dev->CreateHeap(&d, IID_PPV_ARGS(&h))); std::array<Buf, 4> b; auto rd = Env::bufDesc(65536, kUav); std::array<Set, 4> s; auto p = e.cs("st_fill"); auto o = e.out();
    for (UINT k = 0; k < 4; k++) { HR12(e.dev->CreatePlacedResource(h.Get(), k << 16, &rd, kCommon, nullptr, IID_PPV_ARGS(&b[k].r))); b[k].track = std::make_shared<Res::Track>(); b[k].buffer = true; b[k].size = 65536; s[k] = e.set({.uav = {b[k]}}); }
    e.frame = [=, &e, keep = h](Cmd& c, float) { for (UINT k = 0; k < 4; k++) { c.to(b[k], kUavState); e.go(c, p, s[k], 64, 1, 1, args(k + 1, 0xff000000u)); } c.to(o, kTo); for (UINT k = 0; k < 4; k++) { c.to(b[k], kFrom); c->CopyBufferRegion(o.get(), k * 4096, b[k].get(), 61440, 4096); } };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return (15360 + i % 1024) * (i / 1024 + 1) ^ 0xff000000u; }, "end of each buffer"); };
}});
T.push_back({1, "aliasing", "TWO RESOURCES IN THE SAME MEMORY", {}, {}, [](Env& e) {
    D3D12_HEAP_DESC d{65536, Env::heap(D3D12_HEAP_TYPE_DEFAULT), 0, D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS}; ComPtr<ID3D12Heap> h; HR12(e.dev->CreateHeap(&d, IID_PPV_ARGS(&h))); std::array<Buf, 2> b; auto rd = Env::bufDesc(65536, kUav); std::array<Set, 2> s; auto p = e.cs("st_fill"); auto o = e.out();
    for (UINT k = 0; k < 2; k++) { HR12(e.dev->CreatePlacedResource(h.Get(), 0, &rd, kCommon, nullptr, IID_PPV_ARGS(&b[k].r))); b[k].track = std::make_shared<Res::Track>(); b[k].buffer = true; b[k].size = 65536; s[k] = e.set({.uav = {b[k]}}); }
    e.frame = [=, &e, keep = h](Cmd& c, float) { c.to(o, kTo); for (UINT k = 0; k < 2; k++) { D3D12_RESOURCE_BARRIER a{}; a.Type = D3D12_RESOURCE_BARRIER_TYPE_ALIASING; a.Aliasing = {b[1 - k].get(), b[k].get()}; c->ResourceBarrier(1, &a); c.to(b[k], kUavState); e.go(c, p, s[k], 64, 1, 1, args(k + 5, 0xff000000u)); c.to(b[k], kFrom); c->CopyBufferRegion(o.get(), k * 8192, b[k].get(), 0, 8192); } };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return i % 2048 * (i / 2048 + 5) ^ 0xff000000u; }, "contents while each resource was active"); };
}});
T.push_back({1, "zeroed_memory", "NEW MEMORY IS ZERO", {}, {}, [](Env& e) {   // the driver must not show what another program left behind
    e.check = [&e] { for (int k = 0; k < 4; k++) { auto b = e.buf(1 << 20); size_t bad = 0; for (uint32_t x : e.data<uint32_t>(b)) bad += x != 0; e.eq(bad, 0, "values that are not zero in new memory"); auto p = e.cs("st_fill"); auto s = e.set({.uav = {b}}); e.run([&](Cmd& c) { c.to(b, kUavState); e.go(c, p, s, 1024, 1, 1, args(77, 5)); }); } };
}});
T.push_back({1, "clear_uav", "CLEARING FROM THE COMMAND LIST", {}, {}, [](Env& e) {
    auto o = e.out(); auto s = e.set({}); D3D12_UNORDERED_ACCESS_VIEW_DESC u{}; u.Format = DXGI_FORMAT_R32_UINT; u.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; u.Buffer.NumElements = 4096; e.uav(s, 0, o.get(), &u); D3D12_DESCRIPTOR_HEAP_DESC d{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0}; ComPtr<ID3D12DescriptorHeap> h; HR12(e.dev->CreateDescriptorHeap(&d, IID_PPV_ARGS(&h))); e.dev->CreateUnorderedAccessView(o.get(), nullptr, &u, h->GetCPUDescriptorHandleForHeapStart());
    auto g = s.v; g.ptr += (UINT64)kSrvs * e.dev->GetDescriptorHandleIncrementSize(d.Type); e.frame = [=, &e](Cmd& c, float) { e.heaps(c); c.to(o, kUavState); const UINT v[4] = {0xff204060u, 1, 2, 3}; c->ClearUnorderedAccessViewUint(g, h->GetCPUDescriptorHandleForHeapStart(), o.get(), v, 0, nullptr); }; e.check = [=, &e] { e.grid(o, [](uint32_t) { return 0xff204060u; }, "cleared value"); };
}});
T.push_back({1, "immediate_writes", "WRITES FROM THE COMMAND STREAM", {}, {}, [](Env& e) {
    ComPtr<ID3D12GraphicsCommandList2> probe; e.run([&](Cmd& c) { (void)c->QueryInterface(IID_PPV_ARGS(&probe)); }); if (!probe) throw SkipTest("needs ID3D12GraphicsCommandList2"); auto o = e.out();
    e.frame = [=](Cmd& c, float) { ComPtr<ID3D12GraphicsCommandList2> l; HR12(c->QueryInterface(IID_PPV_ARGS(&l))); c.to(o, kTo); std::vector<D3D12_WRITEBUFFERIMMEDIATE_PARAMETER> p(64); for (UINT k = 0; k < 64; k++) p[k] = {o.va() + k * 260, pat(k * 65)}; l->WriteBufferImmediate(64, p.data(), nullptr); };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return i % 65 ? 0 : pat(i); }, "the diagonal"); };
}});
T.push_back({1, "fences", "FENCES SIGNALLED BY CPU AND GPU", {}, {}, [](Env& e) {
    e.check = [&e] {
        ComPtr<ID3D12Fence> f; HR12(e.dev->CreateFence(5, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&f))); e.eq(e.obs(f->GetCompletedValue()), 5u, "first value"); HR12(f->Signal(7)); e.eq(e.obs(f->GetCompletedValue()), 7u, "set by the CPU");
        HR12(e.dx.queue->Wait(f.Get(), 8)); HR12(e.dx.queue->Signal(f.Get(), 9)); uint64_t early = f->GetCompletedValue(); HR12(f->Signal(8)); e.eq(e.obs(early), 7u, "while the queue has to wait"); e.dx.wait(f.Get(), 9); e.eq(e.obs(f->GetCompletedValue()), 9u, "set by the queue");
    };
}});
T.push_back({1, "bundles", "BUNDLES", {}, {}, [](Env& e) {   // recorded once, used in every frame
    auto i = e.target(); auto p = e.gfx(Gp("quad", "color")); ComPtr<ID3D12CommandAllocator> a; HR12(e.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_BUNDLE, IID_PPV_ARGS(&a))); ComPtr<ID3D12GraphicsCommandList> b; HR12(e.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_BUNDLE, a.Get(), p.Get(), IID_PPV_ARGS(&b)));
    { Cmd c(b.Get()); b->SetGraphicsRootSignature(e.dx.root.Get()); b->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); quad(e, c, rect(0, 0, 32, 64, RED)); quad(e, c, rect(32, 0, 64, 32, GREEN)); HR12(b->Close()); }
    e.frame = [=, &e, keep = std::make_pair(a, p)](Cmd& c, float) { e.begin(c, i, BLUE); e.heaps(c); c->SetGraphicsRootSignature(e.dx.root.Get()); c->ExecuteBundle(b.Get()); }; e.check = [=, &e] { auto q = e.px(i); e.eq(q[at(10, 30)], uRED, "first draw"); e.eq(q[at(50, 10)], uGREEN, "second draw"); e.eq(q[at(50, 50)], uBLUE, "background"); };
}});
}
}
