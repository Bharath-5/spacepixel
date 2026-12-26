#include "backend/d3d11/dx.h"
#include <algorithm>
#include <cstdlib>

namespace dx {
Env::Env(Dx& d) : dx(d), dev(d.dev.Get()) { pc_ = raw({sizeof(PC), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0}); }
ComPtr<ID3D11Buffer> Env::raw(D3D11_BUFFER_DESC d, const void* init) { D3D11_SUBRESOURCE_DATA s{init, 0, 0}; ComPtr<ID3D11Buffer> b; HR(dev->CreateBuffer(&d, init ? &s : nullptr, &b)); return b; }
Buf Env::buf(UINT size, const void* init, UINT stride, UINT bind, UINT misc, UINT uf) {
    Buf b; b.size = size; std::vector<uint8_t> zero; if (!init) { zero.resize(size); init = zero.data(); }
    b.b = raw({size, D3D11_USAGE_DEFAULT, bind, 0, misc | D3D11_RESOURCE_MISC_BUFFER_STRUCTURED, stride}, init);
    if (bind & kSrv) HR(dev->CreateShaderResourceView(b.b.Get(), nullptr, &b.s));
    if (bind & kUav) { D3D11_UNORDERED_ACCESS_VIEW_DESC u{}; u.ViewDimension = D3D11_UAV_DIMENSION_BUFFER; u.Buffer.NumElements = size / stride; u.Buffer.Flags = uf; HR(dev->CreateUnorderedAccessView(b.b.Get(), &u, &b.u)); }
    return b;
}
Tex Env::tex(TexDesc d) {
    Tex t; t.f = d.f; t.w = d.w; t.h = d.h; t.mips = d.mips; t.layers = d.layers;
    D3D11_TEXTURE2D_DESC c{d.w, d.h, d.mips, d.layers, d.f, {d.samples, 0}, D3D11_USAGE_DEFAULT, d.bind, 0, d.misc}; ComPtr<ID3D11Texture2D> x; HR(dev->CreateTexture2D(&c, d.init, &x)); t.r = x;
    bool zs = d.f == DXGI_FORMAT_R32_TYPELESS;                  // depth that shaders can read
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = DXGI_FORMAT_R32_FLOAT; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1; D3D11_DEPTH_STENCIL_VIEW_DESC dv{}; dv.Format = DXGI_FORMAT_D32_FLOAT; dv.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    if (d.bind & kSrv) HR(dev->CreateShaderResourceView(x.Get(), zs ? &sv : nullptr, &t.s));
    if (d.bind & kUav) HR(dev->CreateUnorderedAccessView(x.Get(), nullptr, &t.u));
    if (d.bind & kRtv) HR(dev->CreateRenderTargetView(x.Get(), nullptr, &t.t));
    if (d.bind & kDsv) HR(dev->CreateDepthStencilView(x.Get(), zs ? &dv : nullptr, &t.z));
    return t;
}
ComPtr<ID3D11SamplerState> Env::sampler(D3D11_FILTER f, D3D11_TEXTURE_ADDRESS_MODE m, const std::function<void(D3D11_SAMPLER_DESC&)>& fn) {
    D3D11_SAMPLER_DESC d{f, m, m, m, 0, 1, D3D11_COMPARISON_NEVER, {}, 0, D3D11_FLOAT32_MAX}; if (fn) fn(d); ComPtr<ID3D11SamplerState> s; HR(dev->CreateSamplerState(&d, &s)); return s;
}
ComPtr<ID3D11ComputeShader> Env::cs(const std::string& n) { auto c = dx.code(n + ".cs"); ComPtr<ID3D11ComputeShader> s; HR(dev->CreateComputeShader(c.data(), c.size(), nullptr, &s)); return s; }
Pipe Env::pipe(const std::string& vs, const std::string& ps) {
    Pipe p;
    if (!vs.empty()) { auto c = dx.code(vs + ".vs"); HRESULT r = dev->CreateVertexShader(c.data(), c.size(), nullptr, &p.vs); if (r == E_INVALIDARG && dx.wine && dx.fl < L10_0) throw std::runtime_error("Wine's own Direct3D cannot run shaders for feature level 9; use DXVK"); HR(r); }
    if (!ps.empty()) { auto c = dx.code(ps + ".ps"); HR(dev->CreatePixelShader(c.data(), c.size(), nullptr, &p.ps)); }
    raster(p, [](auto&) {}); return p;
}
void Env::geometry(Pipe& p, const std::string& n) { auto c = dx.code(n + ".gs"); HR(dev->CreateGeometryShader(c.data(), c.size(), nullptr, &p.gs)); }
void Env::tess(Pipe& p, const std::string& h, const std::string& d) { auto a = dx.code(h + ".hs"), b = dx.code(d + ".ds"); HR(dev->CreateHullShader(a.data(), a.size(), nullptr, &p.hs)); HR(dev->CreateDomainShader(b.data(), b.size(), nullptr, &p.ds)); }
void Env::input(Pipe& p, const std::string& vs, const std::vector<D3D11_INPUT_ELEMENT_DESC>& e) { auto c = dx.code(vs + ".vs"); HR(dev->CreateInputLayout(e.data(), (UINT)e.size(), c.data(), c.size(), &p.il)); }
void Env::raster(Pipe& p, const std::function<void(D3D11_RASTERIZER_DESC&)>& fn) { D3D11_RASTERIZER_DESC d{D3D11_FILL_SOLID, D3D11_CULL_NONE, FALSE, 0, 0, 0, TRUE, FALSE, FALSE, FALSE}; fn(d); HR(dev->CreateRasterizerState(&d, p.rs.ReleaseAndGetAddressOf())); }
void Env::blend(Pipe& p, const std::function<void(D3D11_BLEND_DESC&)>& fn) {
    D3D11_BLEND_DESC d{}; for (auto& t : d.RenderTarget) t = {FALSE, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_BLEND_ONE, D3D11_BLEND_ZERO, D3D11_BLEND_OP_ADD, D3D11_COLOR_WRITE_ENABLE_ALL}; fn(d); HR(dev->CreateBlendState(&d, p.bs.ReleaseAndGetAddressOf()));
}
void Env::depthState(Pipe& p, const std::function<void(D3D11_DEPTH_STENCIL_DESC&)>& fn) {
    D3D11_DEPTH_STENCILOP_DESC s{D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_COMPARISON_ALWAYS}; D3D11_DEPTH_STENCIL_DESC d{TRUE, D3D11_DEPTH_WRITE_MASK_ALL, D3D11_COMPARISON_LESS, FALSE, 255, 255, s, s}; fn(d); HR(dev->CreateDepthStencilState(&d, p.dss.ReleaseAndGetAddressOf()));
}
void Env::pc(Ctx c, const PC& p) {
    c->UpdateSubresource(pc_.Get(), 0, nullptr, &p, 0, 0); auto b = pc_.GetAddressOf();
    c->VSSetConstantBuffers(0, 1, b); c->PSSetConstantBuffers(0, 1, b); if (dx.fl >= L10_0) c->GSSetConstantBuffers(0, 1, b); if (dx.fl < D3D_FEATURE_LEVEL_11_0) return;
    c->HSSetConstantBuffers(0, 1, b); c->DSSetConstantBuffers(0, 1, b); c->CSSetConstantBuffers(0, 1, b);
}
void Env::go(Ctx c, const ComPtr<ID3D11ComputeShader>& s, const Uavs& u, const Srvs& r, UINT x, UINT y, UINT z, const PC& p) {
    pc(c, p); c->CSSetShader(s.Get(), nullptr, 0); if (!r.empty()) c->CSSetShaderResources(0, (UINT)r.size(), r.data());
    std::vector<UINT> keep(u.size(), ~0u); if (!u.empty()) c->CSSetUnorderedAccessViews(0, (UINT)u.size(), u.data(), keep.data());
    c->Dispatch(x, y, z);
    // A resource cannot be read while it is still bound for writing, so nothing stays bound.
    Uavs nu(u.size()); Srvs nr(r.size()); if (!u.empty()) c->CSSetUnorderedAccessViews(0, (UINT)u.size(), nu.data(), keep.data()); if (!r.empty()) c->CSSetShaderResources(0, (UINT)r.size(), nr.data());
}
void Env::viewport(Ctx c, float w, float h) { D3D11_VIEWPORT v{0, 0, w, h, 0, 1}; c->RSSetViewports(1, &v); }
void Env::begin(Ctx c, const Tex& t, std::array<float, 4> cl, const Tex* d, float cd, UINT8 cs) {
    c->ClearRenderTargetView(t.t.Get(), cl.data()); if (d) c->ClearDepthStencilView(d->z.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, cd, cs);
    c->OMSetRenderTargets(1, t.t.GetAddressOf(), d ? d->z.Get() : nullptr); viewport(c, (float)t.w, (float)t.h);
}
void Env::bind(Ctx c, const Pipe& p) {
    c->IASetInputLayout(p.il.Get()); c->IASetPrimitiveTopology(p.topo); c->VSSetShader(p.vs.Get(), nullptr, 0); if (dx.fl >= D3D_FEATURE_LEVEL_11_0) { c->HSSetShader(p.hs.Get(), nullptr, 0); c->DSSetShader(p.ds.Get(), nullptr, 0); } if (dx.fl >= L10_0) c->GSSetShader(p.gs.Get(), nullptr, 0); c->PSSetShader(p.ps.Get(), nullptr, 0);
    c->RSSetState(p.rs.Get()); c->OMSetBlendState(p.bs.Get(), p.factor.data(), p.mask); c->OMSetDepthStencilState(p.dss.Get(), p.ref);
}
void Env::run(const std::function<void(Ctx)>& fn) { { std::lock_guard l(dx.lock); dx.ctx->ClearState(); fn(dx.ctx.Get()); dx.ctx->ClearState(); } dx.wait(); }

// All results come back the same way: copy to CPU-readable memory, wait with a time limit, map.
void Env::read(ID3D11Resource* r, UINT sub, const std::function<void(const D3D11_MAPPED_SUBRESOURCE&)>& fn, ID3D11Resource* st) {
    { std::lock_guard l(dx.lock); dx.ctx->CopySubresourceRegion(st, 0, 0, 0, 0, r, sub, nullptr); } dx.wait();
    std::lock_guard l(dx.lock); D3D11_MAPPED_SUBRESOURCE m{}; HR(dx.ctx->Map(st, 0, D3D11_MAP_READ, 0, &m)); fn(m); dx.ctx->Unmap(st, 0);
}
void Env::readBuffer(ID3D11Buffer* b, void* p, UINT n) { auto s = raw({n, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0, 0}); read(b, 0, [&](auto& m) { std::memcpy(p, m.pData, n); }, s.Get()); }
void Env::readTexture(const Tex& t, UINT mip, UINT layer, void* p, size_t row, UINT h, UINT d) {
    ComPtr<ID3D11Resource> st; D3D11_RESOURCE_DIMENSION k; t.r->GetType(&k);
    if (k == D3D11_RESOURCE_DIMENSION_TEXTURE3D) { D3D11_TEXTURE3D_DESC c; ((ID3D11Texture3D*)t.r.Get())->GetDesc(&c); c = {std::max(1u, c.Width >> mip), h, d, 1, c.Format, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0}; ComPtr<ID3D11Texture3D> x; HR(dev->CreateTexture3D(&c, nullptr, &x)); st = x; }
    else if (k == D3D11_RESOURCE_DIMENSION_TEXTURE1D) { D3D11_TEXTURE1D_DESC c; ((ID3D11Texture1D*)t.r.Get())->GetDesc(&c); c = {std::max(1u, c.Width >> mip), 1, 1, c.Format, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0}; ComPtr<ID3D11Texture1D> x; HR(dev->CreateTexture1D(&c, nullptr, &x)); st = x; }
    else { D3D11_TEXTURE2D_DESC c; ((ID3D11Texture2D*)t.r.Get())->GetDesc(&c); c = {std::max(1u, c.Width >> mip), h, 1, 1, c.Format, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0}; ComPtr<ID3D11Texture2D> x; HR(dev->CreateTexture2D(&c, nullptr, &x)); st = x; }
    read(t.r.Get(), layer * t.mips + mip, [&](auto& m) { for (UINT z = 0; z < d; z++) for (UINT y = 0; y < h; y++) std::memcpy((uint8_t*)p + (z * h + y) * row, (const uint8_t*)m.pData + (size_t)z * m.DepthPitch + (size_t)y * m.RowPitch, row); }, st.Get());
}
void Env::readQuery(ID3D11Asynchronous* q, void* p, UINT n) { dx.wait(); std::lock_guard l(dx.lock); HRESULT r = S_FALSE; for (int i = 0; i < 1000 && r == S_FALSE; i++) { r = dx.ctx->GetData(q, p, n, 0); if (r == S_FALSE) Sleep(1); } HR(r); if (r != S_OK) throw std::runtime_error("query result never became available"); }

void Env::close(const uint32_t& g, std::array<int, 4> w, const char* what, int tol) {
    int c[4]; bool ok = true; for (int k = 0; k < 4; k++) { c[k] = g >> (8 * k) & 255; ok &= std::abs(c[k] - w[k]) <= tol; }
    seen->checked(g, colour(w), ok, true); expect(ok, strf("%s: got rgba(%d,%d,%d,%d), expected (%d,%d,%d,%d)", what, c[0], c[1], c[2], c[3], w[0], w[1], w[2], w[3]));
}
void Env::compare(const std::vector<uint32_t>& v, const std::function<uint32_t(uint32_t)>& f, const char* what) {
    size_t bad = 0, first = 0; for (size_t i = 0; i < v.size(); i++) if (v[i] != f((uint32_t)i) && !bad++) first = i;
    if (bad) for (size_t i = 0; i < v.size(); i++) { uint32_t w = f((uint32_t)i); seen->checked(v[i], w, v[i] == w, false); }
    if (bad) expect(false, strf("%s: %zu of %zu values wrong, first at %zu: 0x%08x, expected 0x%08x", what, bad, v.size(), first, v[first], f((uint32_t)first)));
}
void Env::grid(const Buf& b, const std::function<uint32_t(uint32_t)>& f, const char* what) { compare(data<uint32_t>(b), f, what); }
void Env::grid(const Tex& t, const std::function<uint32_t(uint32_t)>& f, const char* what) { compare(px(t), f, what); }
void Env::verify() { raise(); if (frame) run([&](Ctx c) { frame(c, 0); }); if (!check) throw std::logic_error("test has no check"); check(); raise(); }
}
