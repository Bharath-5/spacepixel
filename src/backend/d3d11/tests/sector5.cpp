// Ion Storm: queries, predication, command lists, fences, and features beyond level 11_0.
#include "common.h"
#include <thread>
namespace dx {
DX_SUITE(5) {
T.push_back({5, "occlusion_query", "OCCLUSION QUERIES", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(); auto p = e.pipe("quad", "color"); e.depthState(p, [](auto&) {}); auto q = e.query(D3D11_QUERY_OCCLUSION);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i, BLACK, &z); e.bind(c, p); quad(e, c, rect(0, 0, 20, 64, BLUE, .2f)); c->Begin(q.Get()); quad(e, c, rect(10, 0, 50, 32, GREEN, .5f)); c->End(q.Get()); }; e.check = [=, &e] { e.eq(e.result<UINT64>(q.Get()), 30ull * 32, "visible pixels"); };
}, L10_0});
T.push_back({5, "predication", "PREDICATED DRAWING", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(); auto p = e.pipe("quad", "color"); e.depthState(p, [](auto&) {}); ComPtr<ID3D11Predicate> a, b; D3D11_QUERY_DESC d{D3D11_QUERY_OCCLUSION_PREDICATE, 0}; HR(e.dev->CreatePredicate(&d, &a)); HR(e.dev->CreatePredicate(&d, &b));
    e.frame = [=, &e](Ctx c, float) {
        e.begin(c, i, BLACK, &z); e.bind(c, p); quad(e, c, rect(0, 0, 32, 32, BLUE, .1f));
        c->Begin(a.Get()); quad(e, c, rect(0, 0, 32, 32, RED, .5f)); c->End(a.Get()); c->Begin(b.Get()); quad(e, c, rect(16, 0, 48, 32, RED, .5f)); c->End(b.Get());   // hidden; half visible
        e.pc(c, rect(0, 32, 32, 64, GREEN, .5f)); c->SetPredication(a.Get(), FALSE); c->Draw(6, 0); c->SetPredication(nullptr, FALSE); e.pc(c, rect(32, 32, 64, 64, GREEN, .5f)); c->SetPredication(b.Get(), FALSE); c->Draw(6, 0); c->SetPredication(nullptr, FALSE);
    };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(10, 50)], {0, 0, 0, 255}, "draw that depends on a hidden object"); e.close(q[at(50, 50)], {0, 255, 0, 255}, "draw that depends on a visible object"); };
}, L10_0});
T.push_back({5, "pipeline_statistics", "PIPELINE STATISTICS", {}, {}, [](Env& e) {
    auto i = e.target(); auto o = e.buf(16384); auto p = e.pipe("quad", "color"); auto s = e.cs("pat"); auto q = e.query(D3D11_QUERY_PIPELINE_STATISTICS); e.frame = [=, &e](Ctx c, float) { e.begin(c, i); c->Begin(q.Get()); e.bind(c, p); quad(e, c, rect(0, 0, 64, 64, GREEN), 3); e.go(c, s, {o.u.Get()}); c->End(q.Get()); };
    e.check = [=, &e] { auto r = e.result<D3D11_QUERY_DATA_PIPELINE_STATISTICS>(q.Get()); e.eq(r.IAVertices, 18ull, "vertices"); e.eq(r.IAPrimitives, 6ull, "primitives"); e.eq(r.CInvocations, 6ull, "primitives entering the rasterizer"); e.eq(r.CSInvocations, 4096ull, "compute shader runs"); e.expect(r.PSInvocations >= 3 * 4096 && r.PSInvocations < 6 * 4096, strf("%llu pixel shader runs, expected about 12288", (unsigned long long)r.PSInvocations)); };
}});
T.push_back({5, "timestamps", "TIMESTAMP QUERIES", {}, {}, [](Env& e) {
    auto o = e.buf(262144), pic = e.out(); auto s = e.cs("st_hash"), ps = e.cs("pat"); auto dis = e.query(D3D11_QUERY_TIMESTAMP_DISJOINT), a = e.query(D3D11_QUERY_TIMESTAMP), m = e.query(D3D11_QUERY_TIMESTAMP), b = e.query(D3D11_QUERY_TIMESTAMP);
    auto work = [=, &e](Ctx c, uint32_t rounds) { PC p; p.a = 1; PC q; q.a = rounds; e.go(c, s, {o.u.Get()}, {}, 1024, 1, 1, p); c->Begin(dis.Get()); c->End(a.Get()); e.go(c, s, {o.u.Get()}, {}, 1024, 1, 1, p); c->End(m.Get()); for (int k = 0; k < 4; k++) e.go(c, s, {o.u.Get()}, {}, 1024, 1, 1, q); c->End(b.Get()); c->End(dis.Get()); };   // the first one is not timed: it may include waking the GPU
    e.frame = [=, &e](Ctx c, float t) { work(c, 512); PC r; r.a = shift(t); e.go(c, ps, {pic.u.Get()}, {}, 64, 1, 1, r); };
    e.check = [=, &e] {
        for (uint32_t rounds = 512;; rounds *= 4) {              // a fast GPU does 2048 times almost nothing in no time: then the work must grow
            if (rounds > 512) e.run([&](Ctx c) { work(c, rounds); });
            auto d = e.result<D3D11_QUERY_DATA_TIMESTAMP_DISJOINT>(dis.Get()); UINT64 x = e.result<UINT64>(a.Get()), y = e.result<UINT64>(m.Get()), z = e.result<UINT64>(b.Get()); if (!e.inject && d.Disjoint) return;
            e.expect(d.Frequency > 1000 && d.Frequency < 1000000000000ull, "implausible clock frequency"); e.expect(x <= y && y < z, "timestamps are not in order"); if (z - y > y - x) return;
            if (rounds >= 32768) return e.expect(false, strf("%u times the work took %llu ticks, the small part %llu", rounds * 4, (unsigned long long)(z - y), (unsigned long long)(y - x)));
        }
    };
}});
T.push_back({5, "command_lists", "DEFERRED CONTEXTS", {}, {}, [](Env& e) {
    ComPtr<ID3D11DeviceContext> d; HR(e.dev->CreateDeferredContext(0, &d)); auto i = e.target(); auto p = e.pipe("quad", "color"); e.blend(p, [](auto& x) { auto& t = x.RenderTarget[0]; t.BlendEnable = TRUE; t.DestBlend = D3D11_BLEND_ONE; }); Ctx c = d.Get(); c->OMSetRenderTargets(1, i.t.GetAddressOf(), nullptr); e.viewport(c, 64, 64); e.bind(c, p); quad(e, c, rect(16, 16, 48, 48, {.2f, 0, .2f, 1})); ComPtr<ID3D11CommandList> l; HR(c->FinishCommandList(FALSE, &l));
    e.frame = [=, &e](Ctx m, float) { m->ClearRenderTargetView(i.t.Get(), BLACK.data()); D3D11_VIEWPORT v{1, 2, 3, 4, 0, 1}, w{}; UINT n = 1; m->RSSetViewports(1, &v); for (int k = 0; k < 3; k++) m->ExecuteCommandList(l.Get(), TRUE); m->RSGetViewports(&n, &w); e.expect(w.Width == 3 && w.Height == 4, "the state was not restored after the command list"); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6; return x >= 16 && x < 48 && y >= 16 && y < 48 ? rgba(153, 0, 153) : uBLACK; }, "list executed three times"); };
}, L10_0});
T.push_back({5, "parallel_recording", "RECORDING ON FOUR THREADS", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("quad", "color"); auto lists = std::make_shared<std::array<ComPtr<ID3D11CommandList>, 4>>(); std::array<std::string, 4> err; struct Threads : std::vector<std::thread> { void join() { for (auto& t : *this) if (t.joinable()) t.join(); } ~Threads() { join(); } } th;   // joined even if one cannot be started
    for (int k = 0; k < 4; k++) th.emplace_back([&, k] { try { Env own(e.dx); ComPtr<ID3D11DeviceContext> d; HR(own.dev->CreateDeferredContext(0, &d)); Ctx c = d.Get(); c->OMSetRenderTargets(1, i.t.GetAddressOf(), nullptr); own.viewport(c, 64, 64); own.bind(c, p); for (int n = 0; n < 64; n++) { float x = (n & 7) * 4.f + (k & 1) * 32, y = (n >> 3) * 4.f + (k >> 1) * 32; quad(own, c, rect(x, y, x + 4, y + 4, {k / 3.f, n / 63.f, 1, 1})); } HR(c->FinishCommandList(FALSE, &(*lists)[(size_t)k])); } catch (std::exception& x) { err[(size_t)k] = x.what(); } });
    th.join(); for (auto& s : err) if (!s.empty()) throw std::runtime_error(s);
    e.frame = [=](Ctx c, float) { c->ClearRenderTargetView(i.t.Get(), BLACK.data()); for (auto& l : *lists) c->ExecuteCommandList(l.Get(), FALSE); }; e.check = [=, &e] { auto q = e.px(i); for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { int k = x / 32 + y / 32 * 2, n = x % 32 / 4 + y % 32 / 4 * 8; e.close(q[at(x, y)], {k * 85, (int)std::lround(n * 255 / 63.), 255, 255}, strf("tile at (%d,%d)", x, y).c_str(), 1); } };
}, L10_0});
T.push_back({5, "fence", "FENCES", {"fence"}, {}, [](Env& e) {
    ComPtr<ID3D11Device5> d; HR(e.dx.dev.As(&d)); ComPtr<ID3D11Fence> f; HR(d->CreateFence(3, D3D11_FENCE_FLAG_NONE, IID_PPV_ARGS(&f))); auto o = e.out(); auto s = e.cs("pat"); auto v = std::make_shared<UINT64>(3); e.expect(e.obs(f->GetCompletedValue()) == 3, "initial fence value");
    e.frame = [=, &e](Ctx c, float t) { PC p; p.a = shift(t); e.go(c, s, {o.u.Get()}, {}, 64, 1, 1, p); ComPtr<ID3D11DeviceContext4> c4; HR(c->QueryInterface(IID_PPV_ARGS(&c4))); HR(c4->Signal(f.Get(), ++*v)); HR(c4->Wait(f.Get(), *v)); };
    e.check = [=, &e] { std::shared_ptr<void> ev(CreateEventA(nullptr, FALSE, FALSE, nullptr), CloseHandle); HR(f->SetEventOnCompletion(*v, ev.get())); e.expect(e.obs(WaitForSingleObject(ev.get(), 5000) == WAIT_OBJECT_0), "the fence event never fired"); e.eq(e.obs(f->GetCompletedValue()), *v, "fence value"); e.grid(o, pat, "work before the signal"); };
}});
T.push_back({5, "conservative_raster", "CONSERVATIVE RASTERIZATION", {"conservative"}, {}, [](Env& e) {
    ComPtr<ID3D11Device3> d; HR(e.dx.dev.As(&d)); D3D11_RASTERIZER_DESC2 r{D3D11_FILL_SOLID, D3D11_CULL_NONE, FALSE, 0, 0, 0, TRUE, FALSE, FALSE, FALSE, 0, D3D11_CONSERVATIVE_RASTERIZATION_MODE_ON}; ComPtr<ID3D11RasterizerState2> s; HR(d->CreateRasterizerState2(&r, &s)); auto i = e.target(), n = e.tex(); auto p = e.pipe("quad", "color"), q = p; HR(s.As(&q.rs));
    e.frame = [=, &e](Ctx c, float) { for (bool on : {false, true}) { e.begin(c, on ? i : n); e.bind(c, on ? q : p); for (int k = 0; k < 8; k++) quad(e, c, rect(k * 8 + 3.1f, 20.1f, k * 8 + 3.3f, 20.3f, WHITE)); } };   // much smaller than a pixel, and away from its centre
    e.check = [=, &e] { auto a = e.px(n), b = e.px(i); int off = 0, on = 0; for (int k = 0; k < 4096; k++) { off += a[(size_t)k] != uBLACK; on += b[(size_t)k] == uWHITE; } e.eq(off, 0, "normal rasterization"); for (int k = 0; k < 8; k++) e.close(b[at(k * 8 + 3, 20)], {255, 255, 255, 255}, "touched pixel"); e.expect(on >= 8 && on <= 72, strf("%d pixels, expected 8 or a few more", on)); };
}});
T.push_back({5, "tiled_resources", "TILED RESOURCES", {"tiled"}, {}, [](Env& e) {
    ComPtr<ID3D11DeviceContext2> c2; HR(e.dx.ctx.As(&c2)); constexpr UINT kTile = 65536; auto pool = e.raw({2 * kTile, D3D11_USAGE_DEFAULT, 0, 0, D3D11_RESOURCE_MISC_TILE_POOL, 0}), b = e.raw({4 * kTile, D3D11_USAGE_DEFAULT, kSrv | kUav, 0, D3D11_RESOURCE_MISC_TILED, 0});
    {   std::lock_guard l(e.dx.lock); const UINT to[3] = {1, 0, 1};   // tiles 0 and 2 share memory
        for (UINT k = 0; k < 3; k++) { D3D11_TILED_RESOURCE_COORDINATE at{k, 0, 0, 0}; D3D11_TILE_REGION_SIZE n{1, FALSE, 0, 0, 0}; UINT fl = 0, cnt = 1; HR(c2->UpdateTileMappings(b.Get(), 1, &at, &n, pool.Get(), 1, &fl, &to[k], &cnt, 0)); } }
    auto src = e.bufv(pattern()), o = e.out(); auto one = e.buf(16384);
    e.frame = [=](Ctx c, float) { ComPtr<ID3D11DeviceContext2> x; HR(c->QueryInterface(IID_PPV_ARGS(&x))); UINT z[4] = {}; c->ClearUnorderedAccessViewUint(one.u.Get(), z); c->CopySubresourceRegion(b.Get(), 0, 0, 0, 0, src.b.Get(), 0, nullptr); c->CopySubresourceRegion(b.Get(), 0, kTile, 0, 0, one.b.Get(), 0, nullptr); x->TiledResourceBarrier(b.Get(), b.Get()); D3D11_BOX r{2 * kTile, 0, 0, 2 * kTile + 16384, 1, 1}; c->CopySubresourceRegion(o.b.Get(), 0, 0, 0, 0, b.Get(), 0, &r); };
    e.check = [=, &e] { e.grid(o, pat, "data written through tile 0, read through tile 2"); };
}});
T.push_back({5, "tile_copies", "COPYING TILES", {"tiled"}, {}, [](Env& e) {
    ComPtr<ID3D11DeviceContext2> c2; HR(e.dx.ctx.As(&c2)); ComPtr<ID3D11Device2> d2; HR(e.dx.dev.As(&d2)); constexpr UINT kTile = 65536; auto pool = e.raw({2 * kTile, D3D11_USAGE_DEFAULT, 0, 0, D3D11_RESOURCE_MISC_TILE_POOL, 0}), b = e.raw({4 * kTile, D3D11_USAGE_DEFAULT, kSrv | kUav, 0, D3D11_RESOURCE_MISC_TILED, 0}), line = e.raw({2 * kTile, D3D11_USAGE_DEFAULT, kSrv, 0, 0, 0});
    UINT tiles = 0; d2->GetResourceTiling(b.Get(), &tiles, nullptr, nullptr, nullptr, 0, nullptr); e.eq(e.obs(tiles), 4u, "tiles of the buffer"); const D3D11_TILE_REGION_SIZE one{1, FALSE, 0, 0, 0}; const D3D11_TILED_RESOURCE_COORDINATE t0{0, 0, 0, 0}, t1{1, 0, 0, 0}, t3{3, 0, 0, 0};
    {   std::lock_guard l(e.dx.lock); const D3D11_TILED_RESOURCE_COORDINATE at[2] = {t0, t1}; const D3D11_TILE_REGION_SIZE n[2] = {one, one}; UINT fl = 0, from = 0, cnt = 2; HR(c2->UpdateTileMappings(b.Get(), 2, at, n, pool.Get(), 1, &fl, &from, &cnt, 0)); HR(c2->CopyTileMappings(b.Get(), &t3, b.Get(), &t1, &one, 0)); }   // tile 3 is now the same memory as tile 1
    auto src = pattern(kTile / 4); auto o = e.out();
    e.frame = [=](Ctx c, float) {
        ComPtr<ID3D11DeviceContext2> x; HR(c->QueryInterface(IID_PPV_ARGS(&x))); x->UpdateTiles(b.Get(), &t1, &one, src.data(), 0); x->TiledResourceBarrier(b.Get(), b.Get());
        x->CopyTiles(b.Get(), &t3, &one, line.Get(), kTile, D3D11_TILE_COPY_SWIZZLED_TILED_RESOURCE_TO_LINEAR_BUFFER); x->CopyTiles(b.Get(), &t0, &one, line.Get(), kTile, D3D11_TILE_COPY_LINEAR_BUFFER_TO_SWIZZLED_TILED_RESOURCE); D3D11_BOX r{0, 0, 0, 16384, 1, 1}; c->CopySubresourceRegion(o.b.Get(), 0, 0, 0, 0, b.Get(), 0, &r);
    };
    e.check = [=, &e] { e.grid(o, pat, "updated in tile 1, read from tile 3, copied to tile 0"); };
}});
T.push_back({5, "shared_texture", "TEXTURE SHARED BY TWO DEVICES", {}, {}, [](Env& e) {
    if (e.dx.wine) throw SkipTest("Wine cannot share textures between devices");   // DXVK crashes there
    ComPtr<ID3D11Device> dev; ComPtr<ID3D11DeviceContext> ctx; HR(D3D11CreateDevice(e.dx.adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, &e.dx.fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx));
    auto i = e.target(); Tex t; ComPtr<ID3D11Texture2D> remote; ComPtr<IDXGIKeyedMutex> a, b;
    t = e.tex({.misc = D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX}); ComPtr<IDXGIResource> r; HR(t.r.As(&r)); HANDLE h{}; HR(r->GetSharedHandle(&h)); HR(dev->OpenSharedResource(h, IID_PPV_ARGS(&remote))); HR(t.r.As(&a)); HR(remote.As(&b));
    auto v = pattern(); auto lock = [](const ComPtr<IDXGIKeyedMutex>& m, UINT64 key) { HRESULT r = m->AcquireSync(key, 5000); HR(r); if (r != S_OK) throw std::runtime_error(strf("AcquireSync(%llu) returned 0x%08lx", (unsigned long long)key, (unsigned long)r)); };   // a timeout counts as success
    e.frame = [=](Ctx c, float) { lock(b, 0); ctx->UpdateSubresource(remote.Get(), 0, nullptr, v.data(), 256, 0); HR(b->ReleaseSync(1)); lock(a, 1); copy(c, i.r.Get(), t.r.Get()); HR(a->ReleaseSync(0)); };   // the second device writes, ours reads
    e.check = [=, &e] { e.grid(i, pat, "written by the other device"); };
}, L10_0});
}
}
