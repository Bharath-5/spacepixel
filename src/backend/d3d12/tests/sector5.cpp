// Queues, threads, queries, render passes, pipeline caching, residency and optional hardware features.
#include "backend/d3d12/tests/common.h"
#include <thread>
namespace d12 {
namespace {
// Another queue with one command list of its own.
struct Queue {
    Env& e; ComPtr<ID3D12CommandQueue> q; ComPtr<ID3D12CommandAllocator> a; ComPtr<ID3D12GraphicsCommandList> l; ComPtr<ID3D12Fence> f; UINT64 n = 0;
    Queue(Env& e, D3D12_COMMAND_LIST_TYPE t) : e(e) { D3D12_COMMAND_QUEUE_DESC d{t, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0}; HR12(e.dev->CreateCommandQueue(&d, IID_PPV_ARGS(&q))); HR12(e.dev->CreateCommandAllocator(t, IID_PPV_ARGS(&a))); HR12(e.dev->CreateCommandList(0, t, a.Get(), nullptr, IID_PPV_ARGS(&l))); HR12(l->Close()); HR12(e.dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&f))); }
    ~Queue() { try { if (!e.dx.hung) wait(); } catch (std::exception&) {} }
    void wait() { e.dx.wait(f.Get(), n); }
    UINT64 run(const std::function<void(Cmd&)>& fn) { wait(); HR12(a->Reset()); HR12(l->Reset(a.Get(), nullptr)); Cmd c(l.Get()); fn(c); HR12(l->Close()); ID3D12CommandList* x = l.Get(); q->ExecuteCommandLists(1, &x); HR12(q->Signal(f.Get(), ++n)); return n; }
};
}
D12_SUITE(5) {
T.push_back({5, "compute_queue", "COMPUTE QUEUE", {}, {}, [](Env& e) {
    auto a = e.buf(16384), o = e.out(); auto s = e.set({.uav = {a}}); auto p = e.cs("pat");
    e.check = [=, &e] { Queue q(e, D3D12_COMMAND_LIST_TYPE_COMPUTE); for (uint32_t r = 0; r < 8; r++) { auto n = q.run([&](Cmd& c) { c.to(a, kUavState); e.go(c, p, s, 64, 1, 1, args(r * 4)); }); HR12(e.dx.queue->Wait(q.f.Get(), n)); e.run([&](Cmd& c) { c.to(a, kFrom); c.to(o, kTo); c->CopyResource(o.get(), a.get()); }); e.grid(o, [=](uint32_t i) { uint32_t x = i & 63, y = i >> 6, k = r * 4; return 0xff000000u | ((x * 4 + k) & 255) | (y * 4 & 255) << 8 | (((x ^ y) * 4 + k) & 255) << 16; }, "computed on one queue, copied on another"); } };
}});
T.push_back({5, "copy_queue", "COPY QUEUE", {}, {}, [](Env& e) {
    auto px = pattern(); auto up = e.host(16384, px.data()); auto a = e.buf(16384), o = e.out(); e.check = [=, &e] { Queue q(e, D3D12_COMMAND_LIST_TYPE_COPY); auto n = q.run([&](Cmd& c) { for (UINT k = 0; k < 16; k++) c->CopyBufferRegion(a.get(), k * 1024, up.get(), (15 - k) * 1024, 1024); }); HR12(e.dx.queue->Wait(q.f.Get(), n)); e.run([&](Cmd& c) { c.to(a, kFrom); c.to(o, kTo); c->CopyResource(o.get(), a.get()); }); e.grid(o, [](uint32_t i) { return pat((15 - i / 256) * 256 + i % 256); }, "blocks in reverse order"); };
}});
T.push_back({5, "parallel_queues", "THREE QUEUES AT ONCE", {}, {}, [](Env& e) {   // each has its own memory, so none may disturb another
    std::array<Buf, 3> b; std::array<Set, 3> s; for (size_t k = 0; k < 3; k++) { b[k] = e.buf(1 << 20); s[k] = e.set({.uav = {b[k]}}); } auto p = e.cs("st_fill"); auto src = e.buf(1 << 20); auto ss = e.set({.uav = {src}});
    e.check = [=, &e] { Queue c1(e, D3D12_COMMAND_LIST_TYPE_COMPUTE), c2(e, D3D12_COMMAND_LIST_TYPE_COPY), d(e, D3D12_COMMAND_LIST_TYPE_DIRECT); e.run([&](Cmd& c) { c.to(src, kUavState); e.go(c, p, ss, 1024, 1, 1, args(7, 3)); });
        c1.run([&](Cmd& c) { for (int k = 0; k < 8; k++) { c.to(b[0], kUavState); e.go(c, p, s[0], 1024, 1, 1, args(5, 1)); } }); d.run([&](Cmd& c) { for (int k = 0; k < 8; k++) { c.to(b[1], kUavState); e.go(c, p, s[1], 1024, 1, 1, args(6, 2)); } }); c2.run([&](Cmd& c) { for (int k = 0; k < 8; k++) c->CopyBufferRegion(b[2].get(), 0, src.get(), 0, 1 << 20); }); c1.wait(); c2.wait(); d.wait();
        for (uint32_t k = 0; k < 3; k++) { auto v = e.data<uint32_t>(b[k]); for (uint32_t i = 0; i < v.size(); i++) if (v[i] != (i * (k + 5) ^ (k + 1))) { e.eq(v[i], i * (k + 5) ^ (k + 1), "value from one queue"); break; } } };
}});
T.push_back({5, "threaded_recording", "RECORDING ON EIGHT THREADS", {}, {}, [](Env& e) {   // x = x * odd + k, so lists run in the wrong order give a wrong answer
    auto o = e.out(); auto s = e.set({.uav = {o}}); auto fill = e.cs("st_fill"), step = e.cs("st_step"); struct L { ComPtr<ID3D12CommandAllocator> a; ComPtr<ID3D12GraphicsCommandList> l; }; auto ls = std::make_shared<std::array<L, 8>>(); for (auto& x : *ls) { HR12(e.dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&x.a))); HR12(e.dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, x.a.Get(), nullptr, IID_PPV_ARGS(&x.l))); HR12(x.l->Close()); }
    e.check = [=, &e] {
        std::array<std::string, 8> err; std::vector<std::thread> t; for (uint32_t k = 0; k < 8; k++) t.emplace_back([&, k] { try { auto& x = (*ls)[k]; HR12(x.a->Reset()); HR12(x.l->Reset(x.a.Get(), nullptr)); Cmd c(x.l.Get()); D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; b.UAV.pResource = o.get(); c->ResourceBarrier(1, &b); e.go(c, k ? step : fill, s, k ? 64 : 16, 1, 1, args(2 * k + 3, k)); c->ResourceBarrier(1, &b); HR12(x.l->Close()); } catch (std::exception& x) { err[k] = x.what(); } });
        for (auto& x : t) x.join(); for (auto& x : err) if (!x.empty()) throw std::runtime_error(x); ID3D12CommandList* l[8]; for (size_t k = 0; k < 8; k++) l[k] = (*ls)[k].l.Get(); e.dx.queue->ExecuteCommandLists(8, l); e.dx.wait();
        e.grid(o, [](uint32_t i) { uint32_t x = i * 3; for (uint32_t k = 1; k < 8; k++) x = x * (2 * k + 3) + k; return x; }, "lists executed in order");
    };
}});
T.push_back({5, "occlusion_query", "OCCLUSION QUERIES", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(); auto h = e.queries(D3D12_QUERY_HEAP_TYPE_OCCLUSION, 3); auto r = e.buf(24, nullptr, 8); Gp g("quad", "color"); g.depth(); auto p = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) { e.begin(c, i, BLACK, &z); e.bind(c, p); quad(e, c, rect(0, 0, 32, 64, BLUE, .2f)); const D3D12_QUERY_TYPE k[3] = {D3D12_QUERY_TYPE_OCCLUSION, D3D12_QUERY_TYPE_OCCLUSION, D3D12_QUERY_TYPE_BINARY_OCCLUSION}; const PC d[3] = {rect(0, 0, 64, 32, GREEN, .5f), rect(0, 0, 32, 64, RED, .5f), rect(40, 40, 41, 41, RED, .5f)}; for (UINT n = 0; n < 3; n++) { c->BeginQuery(h.Get(), k[n], n); quad(e, c, d[n]); c->EndQuery(h.Get(), k[n], n); } c.to(r, kTo); for (UINT n = 0; n < 3; n++) c->ResolveQueryData(h.Get(), k[n], n, 1, r.get(), n * 8); };
    e.check = [=, &e] { auto v = e.data<uint64_t>(r); e.eq(v[0], 1024ull, "visible pixels"); e.eq(v[1], 0ull, "hidden rectangle"); e.eq(v[2], 1ull, "yes or no"); };
}});
T.push_back({5, "pipeline_statistics", "PIPELINE STATISTICS", {}, {}, [](Env& e) {
    auto i = e.target(); auto h = e.queries(D3D12_QUERY_HEAP_TYPE_PIPELINE_STATISTICS, 1); auto r = e.buf(sizeof(D3D12_QUERY_DATA_PIPELINE_STATISTICS), nullptr, 8); auto p = e.gfx(Gp("quad", "color")); e.frame = [=, &e](Cmd& c, float) { e.begin(c, i); e.bind(c, p); c->BeginQuery(h.Get(), D3D12_QUERY_TYPE_PIPELINE_STATISTICS, 0); quad(e, c, rect(0, 0, 64, 64, GREEN), 3); c->EndQuery(h.Get(), D3D12_QUERY_TYPE_PIPELINE_STATISTICS, 0); c.to(r, kTo); c->ResolveQueryData(h.Get(), D3D12_QUERY_TYPE_PIPELINE_STATISTICS, 0, 1, r.get(), 0); };
    e.check = [=, &e] { auto v = e.data<uint64_t>(r); e.eq(v[0], 18ull, "vertices read"); e.eq(v[1], 6ull, "triangles read"); e.eq(v[5], 6ull, "triangles sent to the rasterizer"); e.expect(v[7] >= 3 * 4096, strf("%llu pixel shader runs for 12288 pixels", (unsigned long long)v[7])); };
}});
T.push_back({5, "timestamps", "GPU AND CPU CLOCKS", {}, {}, [](Env& e) {
    auto h = e.queries(D3D12_QUERY_HEAP_TYPE_TIMESTAMP, 2); auto r = e.buf(16, nullptr, 8), b = e.buf(1 << 20); auto s = e.set({.uav = {b}}); auto p = e.cs("st_hash");
    e.check = [=, &e] { UINT64 f = 0, g0, g1, c0, c1; HR12(e.dx.queue->GetTimestampFrequency(&f)); HR12(e.dx.queue->GetClockCalibration(&g0, &c0)); e.run([&](Cmd& c) { c->EndQuery(h.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0); c.to(b, kUavState); e.go(c, p, s, 4096, 1, 1, args(64, 1)); c.to(b, kUavState); c->EndQuery(h.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 1); c.to(r, kTo); c->ResolveQueryData(h.Get(), D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, r.get(), 0); }); HR12(e.dx.queue->GetClockCalibration(&g1, &c1)); auto v = e.data<uint64_t>(r);
        e.expect(f > 0 && v[0] < v[1], "time does not advance during a dispatch"); double slack = (double)f / 500; e.expect((double)v[0] >= (double)g0 - slack && (double)v[1] <= (double)g1 + slack, "the work is outside the time between two clock calibrations"); };
}});
T.push_back({5, "predication", "PREDICATION", {}, {}, [](Env& e) {
    auto b = e.bufv(std::vector<uint64_t>{0, 1}, kNone); auto i = e.target(); auto p = e.gfx(Gp("quad", "color")); e.frame = [=, &e](Cmd& c, float) { c.to(b, D3D12_RESOURCE_STATE_PREDICATION); e.begin(c, i); e.bind(c, p); c->SetPredication(b.get(), 0, D3D12_PREDICATION_OP_EQUAL_ZERO); quad(e, c, rect(0, 0, 32, 64, RED)); c->SetPredication(b.get(), 8, D3D12_PREDICATION_OP_EQUAL_ZERO); quad(e, c, rect(32, 0, 64, 32, GREEN)); c->SetPredication(b.get(), 0, D3D12_PREDICATION_OP_NOT_EQUAL_ZERO); quad(e, c, rect(32, 32, 64, 64, BLUE)); c->SetPredication(nullptr, 0, D3D12_PREDICATION_OP_EQUAL_ZERO); };
    e.check = [=, &e] { auto q = e.px(i); e.eq(q[at(10, 30)], uBLACK, "skipped because the value is 0"); e.eq(q[at(50, 10)], uGREEN, "drawn because the value is 1"); e.eq(q[at(50, 50)], uBLUE, "drawn with the opposite rule"); };
}});
T.push_back({5, "render_passes", "RENDER PASSES", {"list4"}, {}, [](Env& e) {
    { ComPtr<ID3D12GraphicsCommandList4> l; e.run([&](Cmd& c) { (void)c->QueryInterface(IID_PPV_ARGS(&l)); }); if (!l) throw SkipTest("needs ID3D12GraphicsCommandList4"); } auto i = e.target(), m = e.tex({.samples = 4}); Gp g("quad", "color"); g.d.SampleDesc.Count = 4; auto p = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) {
        ComPtr<ID3D12GraphicsCommandList4> l; HR12(c->QueryInterface(IID_PPV_ARGS(&l))); c.to(m, kRt); c.to(i, D3D12_RESOURCE_STATE_RESOLVE_DEST); D3D12_RENDER_PASS_ENDING_ACCESS_RESOLVE_SUBRESOURCE_PARAMETERS sub{0, 0, 0, 0, {0, 0, 64, 64}}; D3D12_RENDER_PASS_RENDER_TARGET_DESC t{}; t.cpuDescriptor = m.rtv; t.BeginningAccess.Type = D3D12_RENDER_PASS_BEGINNING_ACCESS_TYPE_CLEAR; t.BeginningAccess.Clear.ClearValue = {DXGI_FORMAT_R8G8B8A8_UNORM, {{0, 0, 1, 1}}};
        t.EndingAccess.Type = D3D12_RENDER_PASS_ENDING_ACCESS_TYPE_RESOLVE; t.EndingAccess.Resolve = {m.get(), i.get(), 1, &sub, DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOLVE_MODE_AVERAGE, FALSE}; Env::viewport(c, 64, 64); e.bind(c, p); l->BeginRenderPass(1, &t, nullptr, D3D12_RENDER_PASS_FLAG_NONE); quad(e, c, rect(0, 0, 32, 64, RED)); l->EndRenderPass();
    };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 63) < 32 ? uRED : uBLUE; }, "cleared, drawn and resolved by the pass"); };
}});
T.push_back({5, "cached_pipeline", "PIPELINES FROM SAVED DATA", {}, {}, [](Env& e) {
    auto i = e.target(); auto keep = std::make_shared<Pso>(); auto first = e.gfx(Gp("quad", "color")); ComPtr<ID3DBlob> b; HR12(first->GetCachedBlob(&b)); if (!b || !b->GetBufferSize()) throw std::runtime_error("the driver gave no saved data"); Gp g("quad", "color"); g.d.CachedPSO = {b->GetBufferPointer(), b->GetBufferSize()}; *keep = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) { e.begin(c, i); e.bind(c, *keep); quad(e, c, rect(16, 0, 48, 64, GREEN)); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63; return x >= 16 && x < 48 ? uGREEN : uBLACK; }, "picture"); };
}});
T.push_back({5, "pipeline_library", "PIPELINE LIBRARIES", {}, {}, [](Env& e) {   // stored under a name, saved, opened again as a later start of a game would
    ComPtr<ID3D12Device1> d; if (FAILED(e.dev->QueryInterface(IID_PPV_ARGS(&d)))) throw SkipTest("needs ID3D12Device1"); auto code = e.dx.code("pat.cs"); D3D12_COMPUTE_PIPELINE_STATE_DESC c{}; c.pRootSignature = e.dx.root.Get(); c.CS = {code.data(), code.size()}; ComPtr<ID3D12PipelineLibrary> l; HRESULT r = d->CreatePipelineLibrary(nullptr, 0, IID_PPV_ARGS(&l)); if (r == DXGI_ERROR_UNSUPPORTED) throw SkipTest("the driver has no pipeline libraries"); HR12(r);
    HR12(l->StorePipeline(L"pat", e.cs("pat").Get())); std::vector<uint8_t> v(l->GetSerializedSize()); HR12(l->Serialize(v.data(), v.size())); ComPtr<ID3D12PipelineLibrary> again; HR12(d->CreatePipelineLibrary(v.data(), v.size(), IID_PPV_ARGS(&again))); Pso p; HR12(again->LoadComputePipeline(L"pat", &c, IID_PPV_ARGS(&p))); auto o = e.out(); auto s = e.set({.uav = {o}}); auto data = std::make_shared<std::vector<uint8_t>>(std::move(v)); auto cs = std::make_shared<std::vector<uint8_t>>(std::move(code));   // both must outlive the library
   
    e.frame = [=, &e, keep = data](Cmd& c, float) { c.to(o, kUavState); e.go(c, p, s); }; e.check = [=, &e] { Pso none; auto x = c; x.CS.pShaderBytecode = cs->data(); e.expect(e.obs(again->LoadComputePipeline(L"other", &x, IID_PPV_ARGS(&none)) == E_INVALIDARG), "an unknown name must be refused"); e.grid(o, pat, "output of the loaded pipeline"); };
}});
T.push_back({5, "residency", "EVICTING MEMORY AND BRINGING IT BACK", {}, {}, [](Env& e) {
    auto a = e.bufv(pattern()); auto o = e.out(); e.check = [=, &e] { for (int k = 0; k < 4; k++) { e.dx.wait(); ID3D12Pageable* p = a.get(); HR12(e.dev->Evict(1, &p)); auto other = e.buf(1 << 22); HR12(e.dev->MakeResident(1, &p)); e.run([&](Cmd& c) { c.to(a, kFrom); c.to(o, kTo); c->CopyResource(o.get(), a.get()); }); e.grid(o, pat, "contents after coming back"); } };
}});
T.push_back({5, "split_barriers", "SPLIT BARRIERS", {}, {}, [](Env& e) {
    auto a = e.tex({}), b = e.tex(), i = e.target(); auto p = e.gfx(Gp("quad", "color")); e.frame = [=, &e](Cmd& c, float) { e.begin(c, a); e.bind(c, p); quad(e, c, rect(0, 0, 32, 64, GREEN)); D3D12_RESOURCE_BARRIER x{}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition = {a.get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, kRt, kFrom}; x.Flags = D3D12_RESOURCE_BARRIER_FLAG_BEGIN_ONLY; c->ResourceBarrier(1, &x); e.begin(c, b); quad(e, c, rect(0, 0, 64, 64, RED)); x.Flags = D3D12_RESOURCE_BARRIER_FLAG_END_ONLY; c->ResourceBarrier(1, &x); a.track->s = kFrom; c.to(i, kTo); c->CopyResource(i.get(), a.get()); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 63) < 32 ? uGREEN : uBLACK; }, "copied after other drawing"); };
}});
T.push_back({5, "conservative_raster", "CONSERVATIVE RASTERIZATION", {"conservative"}, {}, [](Env& e) {   // a rectangle between pixel centres: normally invisible
    auto i = e.target(); Gp g("quad", "color"); auto n = e.gfx(g); g.d.RasterizerState.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_ON; auto p = e.gfx(g); e.frame = [=, &e](Cmd& c, float) { e.begin(c, i); e.bind(c, n); quad(e, c, rect(40.6f, 40.6f, 41.4f, 41.4f, RED)); c->SetPipelineState(p.Get()); quad(e, c, rect(10.6f, 10.6f, 11.4f, 11.4f, GREEN)); };
    e.check = [=, &e] { auto q = e.px(i); e.eq(q[at(40, 40)], uBLACK, "ordinary rasterization"); e.eq(q[at(10, 10)], uGREEN, "touched pixel"); e.eq(q[at(11, 11)], uGREEN, "touched pixel on the other side"); e.eq(q[at(14, 14)], uBLACK, "untouched pixel"); };
}});
T.push_back({5, "reserved_buffer", "RESERVED RESOURCES", {"tiled"}, {}, [](Env& e) {   // four tiles of address space, two of them backed by memory in exchanged order
    Buf b; auto d = Env::bufDesc(4 << 16, kUav); HR12(e.dev->CreateReservedResource(&d, kCommon, nullptr, IID_PPV_ARGS(&b.r))); b.track = std::make_shared<Res::Track>(); b.buffer = true; b.size = 4 << 16; D3D12_HEAP_DESC hd{2 << 16, Env::heap(D3D12_HEAP_TYPE_DEFAULT), 0, D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS}; ComPtr<ID3D12Heap> h; HR12(e.dev->CreateHeap(&hd, IID_PPV_ARGS(&h)));
    for (UINT k = 0; k < 2; k++) { D3D12_TILED_RESOURCE_COORDINATE at{k * 2, 0, 0, 0}; D3D12_TILE_REGION_SIZE n{1, FALSE, 0, 0, 0}; D3D12_TILE_RANGE_FLAGS f = D3D12_TILE_RANGE_FLAG_NONE; UINT from = 1 - k, count = 1; e.dx.queue->UpdateTileMappings(b.get(), 1, &at, &n, h.Get(), 1, &f, &from, &count, D3D12_TILE_MAPPING_FLAG_NONE); } auto px = e.host(65536); auto o = e.out(); auto p = pattern(16384); { void* m; HR12(px.r->Map(0, nullptr, &m)); std::memcpy(m, p.data(), 65536); px.r->Unmap(0, nullptr); }
    e.frame = [=, keep = h](Cmd& c, float) { c.to(b, kTo); for (UINT k : {0u, 2u}) c->CopyBufferRegion(b.get(), k << 16, px.get(), k * 8192, 8192); c.to(b, kFrom); c.to(o, kTo); c->CopyBufferRegion(o.get(), 0, b.get(), 0, 8192); c->CopyBufferRegion(o.get(), 8192, b.get(), 2 << 16, 8192); };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return i < 2048 ? pat(i) : pat((i - 2048) + 4096); }, "both tiles"); };
}});
T.push_back({5, "depth_bounds", "DEPTH BOUNDS TEST", {"depth_bounds"}, {}, [](Env& e) {
    ComPtr<ID3D12Device2> d2; if (FAILED(e.dev->QueryInterface(IID_PPV_ARGS(&d2)))) throw SkipTest("needs ID3D12Device2"); auto vs = e.dx.code("quad.vs"), ps = e.dx.code("color.ps"); Gp g("quad", "color"); g.depth(D3D12_COMPARISON_FUNC_ALWAYS); g.d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
#define PART(type, name, id) struct alignas(void*) { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t = D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_##id; type v{}; } name
    struct { PART(ID3D12RootSignature*, root, ROOT_SIGNATURE); PART(D3D12_SHADER_BYTECODE, vs, VS); PART(D3D12_SHADER_BYTECODE, ps, PS); PART(D3D12_RASTERIZER_DESC, rs, RASTERIZER); PART(D3D12_DEPTH_STENCIL_DESC1, ds, DEPTH_STENCIL1); PART(DXGI_FORMAT, dsv, DEPTH_STENCIL_FORMAT); PART(D3D12_RT_FORMAT_ARRAY, rt, RENDER_TARGET_FORMATS); PART(D3D12_PRIMITIVE_TOPOLOGY_TYPE, topo, PRIMITIVE_TOPOLOGY); } s;
#undef PART
    s.root.v = e.dx.root.Get(); s.vs.v = {vs.data(), vs.size()}; s.ps.v = {ps.data(), ps.size()}; s.rs.v = g.d.RasterizerState; auto& z = g.d.DepthStencilState; s.ds.v = {z.DepthEnable, z.DepthWriteMask, z.DepthFunc, z.StencilEnable, z.StencilReadMask, z.StencilWriteMask, z.FrontFace, z.BackFace, TRUE}; s.dsv.v = DXGI_FORMAT_D32_FLOAT; s.rt.v.NumRenderTargets = 1; s.rt.v.RTFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; s.topo.v = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    D3D12_PIPELINE_STATE_STREAM_DESC sd{sizeof s, &s}; Pso p; HR12(d2->CreatePipelineState(&sd, IID_PPV_ARGS(&p))); Gp f("quad", "color"); f.depth(D3D12_COMPARISON_FUNC_ALWAYS); auto fill = e.gfx(f); auto i = e.target(), dz = e.depth();
    e.frame = [=, &e](Cmd& c, float) { ComPtr<ID3D12GraphicsCommandList1> l; HR12(c->QueryInterface(IID_PPV_ARGS(&l))); e.begin(c, i, BLACK, &dz); e.bind(c, fill); for (int k = 0; k < 4; k++) quad(e, c, rect(k * 16.f, 0, k * 16.f + 16, 64, RED, .2f + k * .2f)); c->SetPipelineState(p.Get()); l->OMSetDepthBounds(.3f, .7f); quad(e, c, rect(0, 0, 64, 64, GREEN)); l->OMSetDepthBounds(0, 1); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = (k & 63) / 16; return x == 1 || x == 2 ? uGREEN : uRED; }, "only where the stored depth is between 0.3 and 0.7"); };
}});
}
}
