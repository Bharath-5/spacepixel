// Launch Bay: buffers, constant buffers, mapping, copies, clears, state.
#include "common.h"
namespace dx {
DX_SUITE(1) {
T.push_back({1, "structured_buffer", "STRUCTURED BUFFERS", {}, {}, [](Env& e) {
    auto o = e.out(); auto s = e.cs("pat"); e.frame = [=, &e](Ctx c, float t) { PC p; p.a = shift(t); e.go(c, s, {o.u.Get()}, {}, 64, 1, 1, p); }; e.check = [=, &e] { e.grid(o, pat, "shader output"); };
}});
T.push_back({1, "buffer_copy", "BUFFER COPY AND UPDATE", {}, {}, [](Env& e) {
    auto a = e.bufv(pattern()), o = e.out(); std::vector<uint32_t> patch(64, 0xff123456);
    e.frame = [=](Ctx c, float t) {
        for (UINT k = 0; k < 4; k++) { UINT from = (3 - k + shift(t) / 20) % 4; D3D11_BOX b{from * 4096, 0, 0, from * 4096 + 4096, 1, 1}; c->CopySubresourceRegion(o.b.Get(), 0, k * 4096, 0, 0, a.b.Get(), 0, &b); }
        D3D11_BOX b{8192, 0, 0, 8192 + 256, 1, 1}; c->UpdateSubresource(o.b.Get(), 0, &b, patch.data(), 0, 0);
    };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return i >= 2048 && i < 2112 ? 0xff123456 : pat((3 - i / 1024) * 1024 + i % 1024); }, "copied quarters and updated row"); };
}});
T.push_back({1, "copy_overlap", "OVERLAPPING COPY", {"copy_overlap"}, {}, [](Env& e) {
    ComPtr<ID3D11DeviceContext1> probe; HR(e.dx.ctx.As(&probe)); auto a = e.bufv(pattern()), o = e.out();
    e.frame = [=](Ctx c, float) { ComPtr<ID3D11DeviceContext1> c1; HR(c->QueryInterface(IID_PPV_ARGS(&c1))); copy(c, o.b.Get(), a.b.Get()); D3D11_BOX b{0, 0, 0, 12288, 1, 1}; c1->CopySubresourceRegion1(o.b.Get(), 0, 4096, 0, 0, o.b.Get(), 0, &b, 0); };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return pat(i < 1024 ? i : i - 1024); }, "buffer copied onto itself"); };
}});
T.push_back({1, "map_discard", "MAPPING WITH DISCARD", {}, {}, [](Env& e) {   // each dispatch must see the contents written just before it
    auto cb = e.raw({16, D3D11_USAGE_DYNAMIC, D3D11_BIND_CONSTANT_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0}); auto o = e.out(); auto s = e.cs("cbquarter");
    e.frame = [=, &e](Ctx c, float t) { for (uint32_t k = 0; k < 4; k++) { D3D11_MAPPED_SUBRESOURCE m; HR(c->Map(cb.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m)); uint32_t v[4] = {k, 0xff000000u | (k + 1) * 50 | (shift(t) & 255) << 8}; std::memcpy(m.pData, v, 16); c->Unmap(cb.Get(), 0); c->CSSetConstantBuffers(1, 1, cb.GetAddressOf()); e.go(c, s, {o.u.Get()}, {}, 16); } };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return 0xff000000u | (i / 1024 + 1) * 50; }, "value from its own mapping"); };
}});
T.push_back({1, "map_no_overwrite", "MAPPING WITHOUT OVERWRITE", {}, {}, [](Env& e) {
    struct V { float x, y; uint32_t c; float ox, oy; }; auto vb = e.raw({24 * sizeof(V), D3D11_USAGE_DYNAMIC, D3D11_BIND_VERTEX_BUFFER, D3D11_CPU_ACCESS_WRITE, 0, 0}); auto i = e.target(); auto p = e.pipe("vin", "vcol");
    e.input(p, "vin", {{"POS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}});
    e.frame = [=, &e](Ctx c, float) {
        e.begin(c, i); e.bind(c, p); e.pc(c, {}); UINT st = sizeof(V), z = 0; c->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &st, &z); const uint32_t col[4] = {uRED, uGREEN, uBLUE, uWHITE};
        for (UINT k = 0; k < 4; k++) { D3D11_MAPPED_SUBRESOURCE m; HR(c->Map(vb.Get(), 0, k ? D3D11_MAP_WRITE_NO_OVERWRITE : D3D11_MAP_WRITE_DISCARD, 0, &m)); auto v = (V*)m.pData + k * 6; float x = (k & 1) - 1.f, y = -(float)(k >> 1); int n = 0; for (auto q : {std::pair{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}) v[n++] = {x + q.first, y + q.second, col[k], 0, 0}; c->Unmap(vb.Get(), 0); c->Draw(6, k * 6); }
    };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { bool r = (k & 63) > 31, b = k >> 11; return b ? r ? uWHITE : uBLUE : r ? uGREEN : uRED; }, "four appended rectangles"); };
}, L10_0});
T.push_back({1, "raw_buffer", "RAW BUFFERS", {}, {}, [](Env& e) {
    auto v = pattern(); auto a = e.plain(v, kSrv, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS), b = e.plain(v, kUav, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS); auto o = e.out(); auto s = e.cs("raw");
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{}; sd.Format = DXGI_FORMAT_R32_TYPELESS; sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX; sd.BufferEx = {0, 4096, D3D11_BUFFEREX_SRV_FLAG_RAW}; ComPtr<ID3D11ShaderResourceView> sv; HR(e.dev->CreateShaderResourceView(a.Get(), &sd, &sv));
    D3D11_UNORDERED_ACCESS_VIEW_DESC ud{}; ud.Format = DXGI_FORMAT_R32_TYPELESS; ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; ud.Buffer = {0, 4096, D3D11_BUFFER_UAV_FLAG_RAW}; ComPtr<ID3D11UnorderedAccessView> uv; HR(e.dev->CreateUnorderedAccessView(b.Get(), &ud, &uv));
    e.frame = [=, &e](Ctx c, float) { e.go(c, s, {uv.Get()}, {sv.Get()}); copy(c, o.b.Get(), b.Get()); }; e.check = [=, &e] { e.grid(o, [](uint32_t i) { return pat(i ^ 1); }, "swapped pairs"); };
}});
T.push_back({1, "typed_buffer", "TYPED BUFFERS", {}, {}, [](Env& e) {
    auto a = e.plain(pattern(), kSrv), b = e.plain(std::vector<uint32_t>(4096), kUav); auto o = e.out(); auto s = e.cs("typed");
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{}; sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.ViewDimension = D3D11_SRV_DIMENSION_BUFFER; sd.Buffer.NumElements = 4096; ComPtr<ID3D11ShaderResourceView> sv; HR(e.dev->CreateShaderResourceView(a.Get(), &sd, &sv));
    D3D11_UNORDERED_ACCESS_VIEW_DESC ud{}; ud.Format = DXGI_FORMAT_R32_UINT; ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; ud.Buffer.NumElements = 4096; ComPtr<ID3D11UnorderedAccessView> uv; HR(e.dev->CreateUnorderedAccessView(b.Get(), &ud, &uv));
    e.frame = [=, &e](Ctx c, float) { e.go(c, s, {uv.Get()}, {sv.Get()}); copy(c, o.b.Get(), b.Get()); }; e.check = [=, &e] { e.grid(o, pat, "colour through typed views"); };
}});
T.push_back({1, "constant_buffers", "CONSTANT BUFFER LAYOUT", {}, {}, [](Env& e) {
    // HLSL packing: a vector never crosses a 16-byte row, and each array element starts a new row.
    std::vector<float> f(16); f[0] = 1; f[1] = 2; f[3] = 3; f[5] = 4; f[8] = 5; f[13] = 6; auto a = e.plain(f, D3D11_BIND_CONSTANT_BUFFER), b = e.plain(std::vector<uint32_t>{11, 0, 0, 14}, D3D11_BIND_CONSTANT_BUFFER); auto o = e.buf(32); auto s = e.cs("cbuf"); auto pic = e.out(); auto ps = e.cs("pat");
    e.frame = [=, &e](Ctx c, float t) { ID3D11Buffer* v[2] = {a.Get(), b.Get()}; c->CSSetConstantBuffers(1, 2, v); e.go(c, s, {o.u.Get()}, {}, 1); PC p; p.a = shift(t); e.go(c, ps, {pic.u.Get()}, {}, 64, 1, 1, p); };
    e.check = [=, &e] { auto v = e.data<uint32_t>(o); for (int k = 0; k < 6; k++) { float x; std::memcpy(&x, &v[k], 4); e.expect(x == k + 1, strf("member %d is %g, expected %d", k, x, k + 1)); } e.eq(v[6], 11u, "second buffer, first value"); e.eq(v[7], 14u, "second buffer, last value"); };
}});
T.push_back({1, "constant_offsets", "CONSTANT BUFFER OFFSETS", {"cb_offsets"}, {}, [](Env& e) {
    std::vector<uint32_t> v(256); for (uint32_t k = 0; k < 4; k++) { v[k * 64] = k; v[k * 64 + 1] = rgba(40 * (int)k, 200, 90); } auto cb = e.plain(v, D3D11_BIND_CONSTANT_BUFFER); auto o = e.out(); auto s = e.cs("cbquarter");
    e.frame = [=, &e](Ctx c, float) { ComPtr<ID3D11DeviceContext1> c1; HR(c->QueryInterface(IID_PPV_ARGS(&c1))); for (UINT k = 0; k < 4; k++) { UINT first = k * 16, n = 16; c1->CSSetConstantBuffers1(1, 1, cb.GetAddressOf(), &first, &n); e.go(c, s, {o.u.Get()}, {}, 16); } };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return rgba(40 * (int)(i / 1024), 200, 90); }, "part of a large constant buffer"); };
}});
T.push_back({1, "texture_copy", "TEXTURE COPIES", {}, {}, [](Env& e) {
    auto a = picture(e, 64, 64, pattern()); auto o = e.target();
    e.frame = [=](Ctx c, float) { for (UINT k = 0; k < 4; k++) { UINT x = (k & 1) * 32, y = (k >> 1) * 32; D3D11_BOX b{x, y, 0, x + 32, y + 32, 1}; c->CopySubresourceRegion(o.r.Get(), 0, 32 - x, 32 - y, 0, a.r.Get(), 0, &b); } };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return pat(i ^ 32 ^ 32 << 6); }, "swapped quadrants"); };
}, L10_0});
T.push_back({1, "immutable", "IMMUTABLE TEXTURE WITH MIPS", {}, {}, [](Env& e) {
    std::vector<uint32_t> m0 = pattern(), m1(1024, rgba(9, 80, 200)); D3D11_SUBRESOURCE_DATA in[2] = {{m0.data(), 256, 0}, {m1.data(), 128, 0}}; D3D11_TEXTURE2D_DESC d{64, 64, 2, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_IMMUTABLE, kSrv, 0, 0}; ComPtr<ID3D11Texture2D> t; HR(e.dev->CreateTexture2D(&d, in, &t)); ComPtr<ID3D11ShaderResourceView> v; HR(e.dev->CreateShaderResourceView(t.Get(), nullptr, &v));
    auto o = e.out(), o1 = e.buf(16384); auto s = e.cs("texload"); e.frame = [=, &e](Ctx c, float) { e.go(c, s, {o.u.Get()}, {v.Get()}, 8, 8); PC p; p.a = 1; e.go(c, s, {o1.u.Get()}, {v.Get()}, 8, 8, 1, p); };
    e.check = [=, &e] { e.grid(o, pat, "first mip"); e.grid(o1, [](uint32_t) { return rgba(9, 80, 200); }, "second mip"); };
}});
T.push_back({1, "clears", "CLEARS OF EVERY VIEW TYPE", {}, {}, [](Env& e) {
    auto i = e.target(); auto z = e.depth(); auto b = e.buf(16384); auto w = e.tex({.bind = kUav});
    e.frame = [=](Ctx c, float t) { float k[4] = {.2f + std::abs(sway(t, .5f)), .4f, .6f, 1}; c->ClearRenderTargetView(i.t.Get(), k); c->ClearDepthStencilView(z.z.Get(), D3D11_CLEAR_DEPTH, .25f, 0); UINT u[4] = {0xdeadbeef, 0, 0, 0}; c->ClearUnorderedAccessViewUint(b.u.Get(), u); float f[4] = {1, .2f, 0, 1}; c->ClearUnorderedAccessViewFloat(w.u.Get(), f); };
    e.check = [=, &e] { e.grid(i, [](uint32_t) { return rgba(51, 102, 153); }, "render target"); for (float f : e.px<float>(z)) if (f != .25f) { e.expect(false, strf("depth is %g, expected 0.25", f)); break; } e.grid(b, [](uint32_t) { return 0xdeadbeef; }, "buffer"); e.grid(w, [](uint32_t) { return rgba(255, 51, 0); }, "writable texture"); };
}});
T.push_back({1, "clear_view", "CLEARING RECTANGLES", {"clear_view"}, {}, [](Env& e) {
    auto i = e.target(); e.frame = [=](Ctx c, float) { ComPtr<ID3D11DeviceContext1> c1; HR(c->QueryInterface(IID_PPV_ARGS(&c1))); c->ClearRenderTargetView(i.t.Get(), BLACK.data()); D3D11_RECT r[2] = {{4, 4, 20, 30}, {40, 10, 60, 50}}; c1->ClearView(i.t.Get(), GREEN.data(), r, 2); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { int x = k & 63, y = k >> 6; return (x >= 4 && x < 20 && y >= 4 && y < 30) || (x >= 40 && x < 60 && y >= 10 && y < 50) ? uGREEN : uBLACK; }, "two rectangles"); };
}, L10_0});
T.push_back({1, "state_objects", "STATE OBJECTS", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("quad", "color"), q = e.pipe("quad", "color"); e.frame = [=, &e](Ctx c, float t) { e.begin(c, i); e.bind(c, p); quad(e, c, rect(16, 16, 48, 48, GREEN, 0, sway(t))); };
    e.check = [=, &e] {
        e.expect(e.obs(p.rs.Get() == q.rs.Get()), "equal descriptions must return the same state object");
        std::lock_guard l(e.dx.lock); Ctx c = e.dx.ctx.Get(); e.bind(c, p); ComPtr<ID3D11RasterizerState> r; c->RSGetState(&r); e.expect(e.obs(r == p.rs), "the bound state is not returned"); c->ClearState(); r.Reset(); c->RSGetState(&r); e.expect(e.obs(!r), "ClearState left a state bound");
    };
}, L10_0});
T.push_back({1, "stage_constants", "CONSTANTS IN EVERY SHADER STAGE", {"cb_offsets"}, {}, [](Env& e) {
    std::vector<float> v(6 * 64, 1.f); for (int k = 0; k < 5; k++) v[(size_t)(k + 1) * 64] = (float)(k + 1) * 40 / 255; auto cb = e.plain(v, D3D11_BIND_CONSTANT_BUFFER);   // a different part for each stage; the first one is a trap
    auto i = e.target(); auto p = e.pipe("stages", "stages"); e.tess(p, "stages", "stages"); e.geometry(p, "stages"); p.topo = D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST;
    e.frame = [=, &e](Ctx c, float) {
        ComPtr<ID3D11DeviceContext1> d; HR(c->QueryInterface(IID_PPV_ARGS(&d))); e.begin(c, i); e.bind(c, p); e.pc(c, {}); const UINT at[5] = {16, 32, 48, 64, 80}, n = 16; auto b = cb.GetAddressOf();
        d->VSSetConstantBuffers1(1, 1, b, &at[0], &n); d->HSSetConstantBuffers1(1, 1, b, &at[1], &n); d->DSSetConstantBuffers1(1, 1, b, &at[2], &n); d->GSSetConstantBuffers1(1, 1, b, &at[3], &n); d->PSSetConstantBuffers1(1, 1, b, &at[4], &n); c->Draw(4, 0);
    };
    e.check = [=, &e] { auto q = e.px(i); for (int k = 0; k < 4096; k++) if ((k & 63) < 32) e.close(q[(size_t)k], {40, 80, 120, 255}, "vertex, hull and domain shader", 1); else e.close(q[(size_t)k], {160, 200, 0, 255}, "geometry and pixel shader", 1); };
}});
T.push_back({1, "state_readback", "READING STATE BACK", {}, {}, [](Env& e) {
    struct Seen { std::vector<std::pair<const char*, bool>> v; }; auto seen = std::make_shared<Seen>(); auto o = e.out(); auto pat = e.cs("pat");
    auto p = e.pipe("stages", "stages"); e.tess(p, "stages", "stages"); e.geometry(p, "stages"); e.blend(p, [](auto&) {}); e.depthState(p, [](auto&) {}); auto in = e.pipe("vin", "vcol"); e.input(in, "vin", {{"POS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D11_INPUT_PER_VERTEX_DATA, 0}});
    std::array<ComPtr<ID3D11Buffer>, 6> cb; std::array<ComPtr<ID3D11SamplerState>, 6> sm; std::array<Tex, 6> tx; for (size_t k = 0; k < 6; k++) { cb[k] = e.plain(std::vector<uint32_t>(4), D3D11_BIND_CONSTANT_BUFFER); sm[k] = e.sampler(D3D11_FILTER_MIN_MAG_MIP_POINT, D3D11_TEXTURE_ADDRESS_WRAP, [&](auto& d) { d.MinLOD = (float)k; }); tx[k] = e.tex({.w = 4, .h = 4}); }
    auto vb = e.plain(std::vector<uint32_t>(64), D3D11_BIND_VERTEX_BUFFER), ib = e.plain(std::vector<uint32_t>(64), D3D11_BIND_INDEX_BUFFER), so = e.plain(std::vector<uint32_t>(64), D3D11_BIND_STREAM_OUTPUT); auto rt = e.tex(), z = e.depth(); auto u = e.buf(256), cu = e.buf(256); ComPtr<ID3D11Predicate> pr; D3D11_QUERY_DESC qd{D3D11_QUERY_OCCLUSION_PREDICATE, 0}; HR(e.dev->CreatePredicate(&qd, &pr));
    e.frame = [=, &e](Ctx c, float t) {
        auto& v = seen->v; v.clear(); c->ClearState(); e.bind(c, p); c->CSSetShader(pat.Get(), nullptr, 0);
#define STAGE(S, T, k, shader) { \
        c->S##SetConstantBuffers(3, 1, cb[k].GetAddressOf()); c->S##SetSamplers(5, 1, sm[k].GetAddressOf()); c->S##SetShaderResources(7, 1, tx[k].s.GetAddressOf()); \
        ComPtr<T> s; ComPtr<ID3D11Buffer> b; ComPtr<ID3D11SamplerState> m; ComPtr<ID3D11ShaderResourceView> r; c->S##GetShader(&s, nullptr, nullptr); c->S##GetConstantBuffers(3, 1, &b); c->S##GetSamplers(5, 1, &m); c->S##GetShaderResources(7, 1, &r); \
        v.push_back({#S "GetShader", s == shader}); v.push_back({#S "GetConstantBuffers", b == cb[k]}); v.push_back({#S "GetSamplers", m == sm[k]}); v.push_back({#S "GetShaderResources", r == tx[k].s}); }
        STAGE(VS, ID3D11VertexShader, 0, p.vs) STAGE(HS, ID3D11HullShader, 1, p.hs) STAGE(DS, ID3D11DomainShader, 2, p.ds) STAGE(GS, ID3D11GeometryShader, 3, p.gs) STAGE(PS, ID3D11PixelShader, 4, p.ps) STAGE(CS, ID3D11ComputeShader, 5, pat)
#undef STAGE
        {   UINT keep = ~0u; c->CSSetUnorderedAccessViews(2, 1, cu.u.GetAddressOf(), &keep); ComPtr<ID3D11UnorderedAccessView> x; c->CSGetUnorderedAccessViews(2, 1, &x); v.push_back({"CSGetUnorderedAccessViews", x == cu.u}); }
        {   UINT st = 20, of = 40; c->IASetInputLayout(in.il.Get()); c->IASetVertexBuffers(2, 1, vb.GetAddressOf(), &st, &of); c->IASetIndexBuffer(ib.Get(), DXGI_FORMAT_R16_UINT, 6); ComPtr<ID3D11InputLayout> l; ComPtr<ID3D11Buffer> a, b; UINT s2 = 0, o2 = 0, o3 = 0; DXGI_FORMAT f{}; D3D11_PRIMITIVE_TOPOLOGY tp{};
            c->IAGetInputLayout(&l); c->IAGetVertexBuffers(2, 1, &a, &s2, &o2); c->IAGetIndexBuffer(&b, &f, &o3); c->IAGetPrimitiveTopology(&tp); v.push_back({"IAGetInputLayout", l == in.il}); v.push_back({"IAGetVertexBuffers", a == vb && s2 == st && o2 == of}); v.push_back({"IAGetIndexBuffer", b == ib && f == DXGI_FORMAT_R16_UINT && o3 == 6}); v.push_back({"IAGetPrimitiveTopology", tp == p.topo}); }
        {   UINT keep = ~0u, m = 0, ref = 0; const float bf[4] = {.1f, .2f, .3f, .4f}; float g[4] = {}; c->OMSetRenderTargetsAndUnorderedAccessViews(1, rt.t.GetAddressOf(), z.z.Get(), 1, 1, u.u.GetAddressOf(), &keep); c->OMSetBlendState(p.bs.Get(), bf, 0xabcd1234); c->OMSetDepthStencilState(p.dss.Get(), 77); ComPtr<ID3D11RenderTargetView> r, r2; ComPtr<ID3D11DepthStencilView> d, d2; ComPtr<ID3D11UnorderedAccessView> x; ComPtr<ID3D11BlendState> b; ComPtr<ID3D11DepthStencilState> ds;
            c->OMGetRenderTargets(1, &r, &d); c->OMGetRenderTargetsAndUnorderedAccessViews(1, &r2, &d2, 1, 1, &x); c->OMGetBlendState(&b, g, &m); c->OMGetDepthStencilState(&ds, &ref); v.push_back({"OMGetRenderTargets", r == rt.t && d == z.z}); v.push_back({"OMGetRenderTargetsAndUnorderedAccessViews", r2 == rt.t && d2 == z.z && x == u.u}); v.push_back({"OMGetBlendState", b == p.bs && !std::memcmp(g, bf, sizeof g) && m == 0xabcd1234}); v.push_back({"OMGetDepthStencilState", ds == p.dss && ref == 77}); }
        {   const D3D11_VIEWPORT vp[2] = {{1, 2, 3, 4, .25f, .5f}, {5, 6, 7, 8, 0, 1}}; const D3D11_RECT sc[2] = {{1, 2, 3, 4}, {5, 6, 7, 8}}; D3D11_VIEWPORT w[2] = {}; D3D11_RECT s[2] = {}; UINT n = 2, m = 2; c->RSSetViewports(2, vp); c->RSSetScissorRects(2, sc); c->RSGetViewports(&n, w); c->RSGetScissorRects(&m, s); ComPtr<ID3D11RasterizerState> r; c->RSGetState(&r);
            v.push_back({"RSGetViewports", n == 2 && !std::memcmp(vp, w, sizeof w)}); v.push_back({"RSGetScissorRects", m == 2 && !std::memcmp(sc, s, sizeof s)}); v.push_back({"RSGetState", r == p.rs}); }
        {   UINT of = 0; c->SOSetTargets(1, so.GetAddressOf(), &of); ComPtr<ID3D11Buffer> b; c->SOGetTargets(1, &b); v.push_back({"SOGetTargets", b == so}); c->SetPredication(pr.Get(), TRUE); ComPtr<ID3D11Predicate> x; BOOL on = FALSE; c->GetPredication(&x, &on); v.push_back({"GetPredication", x == pr && on}); }
        c->ClearState(); { ComPtr<ID3D11PixelShader> s; c->PSGetShader(&s, nullptr, nullptr); ComPtr<ID3D11RenderTargetView> r; c->OMGetRenderTargets(1, &r, nullptr); UINT n = 0; c->RSGetViewports(&n, nullptr); v.push_back({"ClearState", !s && !r && !n}); }
        PC k; k.a = shift(t); e.go(c, pat, {o.u.Get()}, {}, 64, 1, 1, k);
    };
    e.check = [=, &e] { e.eq(seen->v.size(), (size_t)39, "states read"); for (auto& [what, ok] : seen->v) e.expect(e.obs(ok), std::string(what) + " did not return what was set"); e.grid(o, dx::pat, "work after ClearState"); };
}});
T.push_back({1, "discard", "DISCARDING OLD CONTENTS", {}, {}, [](Env& e) {
    { ComPtr<ID3D11DeviceContext1> probe; if (FAILED(e.dx.ctx.As(&probe))) throw SkipTest("needs ID3D11DeviceContext1"); }
    auto i = e.target(), whole = e.tex(); auto o = e.buf(16384); auto p = e.pipe("quad", "color"); auto s = e.cs("pat");
    e.frame = [=, &e](Ctx c, float) {
        ComPtr<ID3D11DeviceContext1> d; HR(c->QueryInterface(IID_PPV_ARGS(&d))); d->DiscardResource(o.b.Get()); e.go(c, s, {o.u.Get()});
        e.begin(c, whole, RED); d->DiscardView(whole.t.Get()); e.bind(c, p); quad(e, c, rect(0, 0, 64, 64, BLUE));
        e.begin(c, i, RED); const D3D11_RECT left{0, 0, 32, 64}; d->DiscardView1(i.t.Get(), &left, 1); quad(e, c, rect(0, 0, 32, 64, GREEN));   // the right half must survive
    };
    e.check = [=, &e] { e.grid(o, pat, "buffer written after DiscardResource"); e.grid(whole, [](uint32_t) { return uBLUE; }, "target drawn after DiscardView"); e.grid(i, [](uint32_t k) { return (k & 63) < 32 ? uGREEN : uRED; }, "DiscardView1 of the left half"); };
}});
T.push_back({1, "context_state", "SWAPPING THE WHOLE STATE", {}, {}, [](Env& e) {
    ComPtr<ID3D11Device1> d; ComPtr<ID3D11DeviceContext1> probe; if (FAILED(e.dx.dev.As(&d)) || FAILED(e.dx.ctx.As(&probe))) throw SkipTest("needs ID3D11Device1");
    ComPtr<ID3DDeviceContextState> other; HR(d->CreateDeviceContextState(0, &e.dx.fl, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device1), nullptr, &other)); auto i = e.target(); auto p = e.pipe("quad", "color"); auto ok = std::make_shared<std::array<bool, 3>>();
    e.frame = [=, &e](Ctx c, float) {
        ComPtr<ID3D11DeviceContext1> x; HR(c->QueryInterface(IID_PPV_ARGS(&x))); auto width = [&] { D3D11_VIEWPORT v{}; UINT n = 1; c->RSGetViewports(&n, &v); return n ? v.Width : 0.f; }; ComPtr<ID3DDeviceContextState> mine;
        e.begin(c, i); e.bind(c, p); e.pc(c, rect(0, 0, 64, 32, GREEN));
        x->SwapDeviceContextState(other.Get(), &mine); c->ClearState(); (*ok)[0] = width() == 0; e.viewport(c, 7, 7); x->SwapDeviceContextState(mine.Get(), nullptr);
        (*ok)[1] = width() == 64; c->Draw(6, 0);                 // needs everything that was set before the swap
        x->SwapDeviceContextState(other.Get(), nullptr); (*ok)[2] = width() == 7; c->ClearState(); c->OMSetRenderTargets(1, i.t.GetAddressOf(), nullptr); e.viewport(c, 64, 64); e.bind(c, p); quad(e, c, rect(0, 32, 64, 64, BLUE)); c->ClearState(); x->SwapDeviceContextState(mine.Get(), nullptr);
    };
    e.check = [=, &e] { const char* m[3] = {"the second state is not empty", "the first state was not restored", "the second state was not kept"}; for (size_t k = 0; k < 3; k++) e.expect(e.obs((*ok)[k]), m[k]); e.grid(i, [](uint32_t k) { return k < 2048 ? uGREEN : uBLUE; }, "one half drawn with each state"); };
}});
}
}
