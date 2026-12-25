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
}
}
