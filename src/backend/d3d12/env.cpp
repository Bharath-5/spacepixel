#include "backend/d3d12/dx12.h"
#include <cstdlib>

namespace d12 {
namespace {
constexpr UINT kViews = 64 * kTable, kSamplers = 64 * kSmps, kTargets = 64;
D3D12_CPU_DESCRIPTOR_HANDLE cpu(ID3D12DescriptorHeap* h, UINT i, UINT step) { auto p = h->GetCPUDescriptorHandleForHeapStart(); p.ptr += (SIZE_T)i * step; return p; }
D3D12_GPU_DESCRIPTOR_HANDLE gpu(ID3D12DescriptorHeap* h, UINT i, UINT step) { auto p = h->GetGPUDescriptorHandleForHeapStart(); p.ptr += (UINT64)i * step; return p; }
UINT take(UINT& n, UINT count, UINT max) { UINT i = n; if (i + count > max) throw std::logic_error("the test uses too many descriptors"); n += count; return i; }
}
void Cmd::to(const Res& r, State s) {
    if (r.fixed) return;
    auto& t = *r.track; if (r.buffer && t.list != id) t.s = kCommon; t.list = id;
    D3D12_RESOURCE_BARRIER b{}; if (t.s == s) { if (s != kUavState) return; b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; b.UAV.pResource = r.get(); }
    else { b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition = {r.get(), D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, t.s, s}; }
    c->ResourceBarrier(1, &b); t.s = s;
}
Gp::Gp(std::string v, std::string p) : vs(std::move(v)), ps(std::move(p)) {
    d.SampleMask = ~0u; d.SampleDesc = {1, 0}; d.NumRenderTargets = 1; d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
    d.RasterizerState = {D3D12_FILL_MODE_SOLID, D3D12_CULL_MODE_NONE, FALSE, 0, 0, 0, TRUE, FALSE, FALSE, 0, D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF};
    for (auto& t : d.BlendState.RenderTarget) t = {FALSE, FALSE, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_BLEND_ONE, D3D12_BLEND_ZERO, D3D12_BLEND_OP_ADD, D3D12_LOGIC_OP_NOOP, D3D12_COLOR_WRITE_ENABLE_ALL};
    const D3D12_DEPTH_STENCILOP_DESC s{D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS}; d.DepthStencilState = {FALSE, D3D12_DEPTH_WRITE_MASK_ALL, D3D12_COMPARISON_FUNC_LESS, FALSE, 255, 255, s, s};
}
Env::Env(Dx& d) : dx(d), dev(d.dev.Get()) {
    auto make = [&](D3D12_DESCRIPTOR_HEAP_TYPE t, UINT n, bool visible, ComPtr<ID3D12DescriptorHeap>& h, UINT& step) { D3D12_DESCRIPTOR_HEAP_DESC c{t, n, visible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0}; HR12(dev->CreateDescriptorHeap(&c, IID_PPV_ARGS(&h))); step = dev->GetDescriptorHandleIncrementSize(t); };
    make(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kViews, true, views_, sv_); make(D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, kSamplers, true, smps_, ss_); make(D3D12_DESCRIPTOR_HEAP_TYPE_RTV, kTargets, false, rtvs_, sr_); make(D3D12_DESCRIPTOR_HEAP_TYPE_DSV, kTargets, false, dsvs_, sd_);
    HR12(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&alloc_))); HR12(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc_.Get(), nullptr, IID_PPV_ARGS(&list_))); HR12(list_->Close());
}
Env::~Env() { if (!dx.hung) try { dx.wait(); } catch (std::exception&) {} }   // nothing may be released while the GPU still uses it
Res Env::resource(const D3D12_RESOURCE_DESC& d, D3D12_HEAP_TYPE t, State s, const D3D12_CLEAR_VALUE* cv) {
    Res r; auto h = heap(t); r.buffer = d.Dimension == D3D12_RESOURCE_DIMENSION_BUFFER; r.fixed = t != D3D12_HEAP_TYPE_DEFAULT; if (t == D3D12_HEAP_TYPE_UPLOAD) s = D3D12_RESOURCE_STATE_GENERIC_READ; if (t == D3D12_HEAP_TYPE_READBACK) s = kTo;
    HR12(dev->CreateCommittedResource(&h, D3D12_HEAP_FLAG_NONE, &d, s, cv, IID_PPV_ARGS(&r.r))); r.track = std::make_shared<Res::Track>(); r.track->s = s; return r;
}
D3D12_RESOURCE_DESC Env::texDesc(const TexDesc& d) { bool v = d.d > 1; return {v ? D3D12_RESOURCE_DIMENSION_TEXTURE3D : D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, d.w, d.h, (UINT16)(v ? d.d : d.layers), (UINT16)d.mips, d.f, {d.samples, 0}, D3D12_TEXTURE_LAYOUT_UNKNOWN, d.flags}; }
Buf Env::host(UINT size, const void* init, D3D12_HEAP_TYPE t) { Buf b; (Res&)b = resource(bufDesc(size), t); b.size = size; if (init) { void* p; D3D12_RANGE none{0, 0}; HR12(b.r->Map(0, &none, &p)); std::memcpy(p, init, size); b.r->Unmap(0, nullptr); } return b; }
Buf Env::buf(UINT size, const void* init, UINT stride, D3D12_RESOURCE_FLAGS f) {
    Buf b; (Res&)b = resource(bufDesc(size, f)); b.size = size; b.stride = stride; std::vector<uint8_t> zero; if (!init) { zero.resize(size); init = zero.data(); }   // new memory is only "almost always" zero, says Microsoft
    auto up = host(size, init); run([&](Cmd& c) { c.to(b, kTo); c->CopyBufferRegion(b.get(), 0, up.get(), 0, size); }); return b;
}
Tex Env::wrap(const Res& r, const TexDesc& d) {
    Tex t; (Res&)t = r; t.f = d.f; t.w = d.w; t.h = d.h; t.d = d.d; t.mips = d.mips; t.layers = d.layers; t.samples = d.samples; t.cube = d.cube;
    if (d.flags & kRtv) t.rtv = rtv(t, nullptr);
    if (d.flags & kDsv) { D3D12_DEPTH_STENCIL_VIEW_DESC v{DXGI_FORMAT_D32_FLOAT, D3D12_DSV_DIMENSION_TEXTURE2D, D3D12_DSV_FLAG_NONE, {}}; t.dsv = dsv(t, d.f == DXGI_FORMAT_R32_TYPELESS ? &v : nullptr); }
    return t;
}
Tex Env::tex(TexDesc d, const void* init) {
    auto t = wrap(resource(texDesc(d)), d); if (!init) return t;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; UINT rows; UINT64 row, total; auto rd = t.r->GetDesc(); dev->GetCopyableFootprints(&rd, 0, 1, 0, &fp, &rows, &row, &total);
    for (UINT l = 0; l < d.layers; l++) upload(t, (const uint8_t*)init + l * (size_t)row * rows * d.d, (size_t)row, l * d.mips); return t;
}
void Env::upload(const Res& r, const void* p, size_t row, UINT sub) {
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; UINT rows; UINT64 bytes, total; auto d = r.r->GetDesc(); dev->GetCopyableFootprints(&d, sub, 1, 0, &fp, &rows, &bytes, &total);
    auto up = host((UINT)total); uint8_t* m; HR12(up.r->Map(0, nullptr, (void**)&m)); for (UINT z = 0; z < fp.Footprint.Depth; z++) for (UINT y = 0; y < rows; y++) std::memcpy(m + ((size_t)z * rows + y) * fp.Footprint.RowPitch, (const uint8_t*)p + ((size_t)z * rows + y) * row, row); up.r->Unmap(0, nullptr);
    run([&](Cmd& c) { c.to(r, kTo); D3D12_TEXTURE_COPY_LOCATION to{r.get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, from{up.get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}}; to.SubresourceIndex = sub; from.PlacedFootprint = fp; c->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr); });
}
D3D12_CPU_DESCRIPTOR_HANDLE Env::rtv(const Res& r, const D3D12_RENDER_TARGET_VIEW_DESC* d) { auto h = cpu(rtvs_.Get(), take(nr_, 1, kTargets), sr_); dev->CreateRenderTargetView(r.get(), d, h); return h; }
D3D12_CPU_DESCRIPTOR_HANDLE Env::dsv(const Res& r, const D3D12_DEPTH_STENCIL_VIEW_DESC* d) { auto h = cpu(dsvs_.Get(), take(nd_, 1, kTargets), sd_); dev->CreateDepthStencilView(r.get(), d, h); return h; }
void Env::srv(const Set& s, UINT i, ID3D12Resource* r, const D3D12_SHADER_RESOURCE_VIEW_DESC* d) { dev->CreateShaderResourceView(r, d, cpu(s.views, s.at + i, sv_)); }
void Env::uav(const Set& s, UINT i, ID3D12Resource* r, const D3D12_UNORDERED_ACCESS_VIEW_DESC* d, ID3D12Resource* n) { dev->CreateUnorderedAccessView(r, n, d, cpu(s.views, s.at + kSrvs + i, sv_)); }
// Buffers become structured views.
Set Env::set(const Views& v) {
    Set s{views_.Get(), smps_.Get(), take(nv_, kTable, kViews), {}, {}, std::make_shared<const Views>(v)}; UINT ns = take(ns_, kSmps, kSamplers); s.v = gpu(s.views, s.at, sv_); s.s = gpu(s.samplers, ns, ss_);
    for (UINT i = 0; i < kSrvs; i++) {
        D3D12_SHADER_RESOURCE_VIEW_DESC d{}; d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; d.Texture2D.MipLevels = 1;
        if (i >= v.srv.size() || !v.srv[i].r) { srv(s, i, nullptr, &d); continue; }
        auto& r = v.srv[i]; auto rd = r.r->GetDesc(); if (!r.buffer && rd.Format != DXGI_FORMAT_R32_TYPELESS) { srv(s, i, r.get(), nullptr); continue; }
        if (r.buffer) { UINT n = r.stride; d.Format = DXGI_FORMAT_UNKNOWN; d.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; d.Buffer = {0, (UINT)(rd.Width / n), n, D3D12_BUFFER_SRV_FLAG_NONE}; } else d.Format = DXGI_FORMAT_R32_FLOAT;
        srv(s, i, r.get(), &d);
    }
    for (UINT i = 0; i < kUavs; i++) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC d{}; d.Format = DXGI_FORMAT_R32_UINT; d.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; d.Buffer.NumElements = 1;
        if (i >= v.uav.size() || !v.uav[i].r) { uav(s, i, nullptr, &d); continue; }
        auto& r = v.uav[i]; if (!r.buffer) { uav(s, i, r.get(), nullptr); continue; }
        UINT n = r.stride; d.Format = DXGI_FORMAT_UNKNOWN; d.Buffer.NumElements = (UINT)(r.r->GetDesc().Width / n); d.Buffer.StructureByteStride = n; uav(s, i, r.get(), &d);
    }
    for (UINT i = 0; i < kCbvs; i++) { D3D12_CONSTANT_BUFFER_VIEW_DESC d{}; if (i < v.cbv.size()) d = {v.cbv[i].va(), (v.cbv[i].size + 255) & ~255u}; dev->CreateConstantBufferView(&d, cpu(s.views, s.at + kSrvs + kUavs + i, sv_)); }
    for (UINT i = 0; i < kSmps; i++) { auto d = i < v.smp.size() ? v.smp[i] : smp(); dev->CreateSampler(&d, cpu(s.samplers, ns + i, ss_)); }
    return s;
}
Pso Env::cs(const std::string& n, ID3D12RootSignature* r) { auto c = dx.code(n + ".cs"); D3D12_COMPUTE_PIPELINE_STATE_DESC d{}; d.pRootSignature = r ? r : dx.root.Get(); d.CS = {c.data(), c.size()}; Pso p; HR12(dev->CreateComputePipelineState(&d, IID_PPV_ARGS(&p))); return p; }
Pso Env::gfx(const Gp& g, ID3D12RootSignature* r) {
    auto d = g.d; std::vector<uint8_t> c[5]; d.pRootSignature = r ? r : dx.root.Get(); const std::string* n[5] = {&g.vs, &g.ps, &g.gs, &g.hs, &g.ds}; const char* stage[5] = {".vs", ".ps", ".gs", ".hs", ".ds"}; D3D12_SHADER_BYTECODE* to[5] = {&d.VS, &d.PS, &d.GS, &d.HS, &d.DS};
    for (int i = 0; i < 5; i++) if (!n[i]->empty()) { c[i] = dx.code(*n[i] + stage[i]); *to[i] = {c[i].data(), c[i].size()}; }
    if (!g.psCode.empty()) d.PS = {g.psCode.data(), g.psCode.size()};
    d.InputLayout = {g.il.data(), (UINT)g.il.size()}; if (!g.so.empty()) d.StreamOutput = {g.so.data(), (UINT)g.so.size(), g.strides.data(), (UINT)g.strides.size(), d.StreamOutput.RasterizedStream};
    Pso p; HR12(dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&p))); return p;
}
void Env::heaps(Cmd& c) const { ID3D12DescriptorHeap* h[2] = {views_.Get(), smps_.Get()}; c->SetDescriptorHeaps(2, h); }
void Env::pc(Cmd& c, const PC& p) const { c->SetGraphicsRoot32BitConstants(0, sizeof p / 4, &p, 0); }
void Env::go(Cmd& c, const Pso& p, const Set& s, UINT x, UINT y, UINT z, const PC& k) const { heaps(c); c->SetComputeRootSignature(dx.root.Get()); c->SetPipelineState(p.Get()); c->SetComputeRoot32BitConstants(0, sizeof k / 4, &k, 0); c->SetComputeRootDescriptorTable(1, s.v); c->SetComputeRootDescriptorTable(2, s.s); c->Dispatch(x, y, z); }
void Env::viewport(Cmd& c, float w, float h) { D3D12_VIEWPORT v{0, 0, w, h, 0, 1}; D3D12_RECT r{0, 0, (LONG)w, (LONG)h}; c->RSSetViewports(1, &v); c->RSSetScissorRects(1, &r); }
void Env::begin(Cmd& c, const Tex& t, std::array<float, 4> cl, const Tex* d, float cd, UINT8 cs) {
    c.to(t, kRt); if (d) c.to(*d, kDepth); c->ClearRenderTargetView(t.rtv, cl.data(), 0, nullptr);
    if (d) c->ClearDepthStencilView(d->dsv, d->f == DXGI_FORMAT_D24_UNORM_S8_UINT || d->f == DXGI_FORMAT_D32_FLOAT_S8X24_UINT ? D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL : D3D12_CLEAR_FLAG_DEPTH, cd, cs, 0, nullptr);
    c->OMSetRenderTargets(1, &t.rtv, FALSE, d ? &d->dsv : nullptr); viewport(c, (float)t.w, (float)t.h);
}
void Env::bind(Cmd& c, const Pso& p, const Set* s, D3D12_PRIMITIVE_TOPOLOGY t) const { heaps(c); c->SetGraphicsRootSignature(dx.root.Get()); c->SetPipelineState(p.Get()); c->IASetPrimitiveTopology(t); if (s) { c->SetGraphicsRootDescriptorTable(1, s->v); c->SetGraphicsRootDescriptorTable(2, s->s); } }
void Env::run(const std::function<void(Cmd&)>& fn) { HR12(alloc_->Reset()); HR12(list_->Reset(alloc_.Get(), nullptr)); Cmd c(list_.Get()); try { fn(c); } catch (...) { list_->Close(); throw; } HR12(list_->Close()); dx.wait(dx.submit(list_.Get())); HR12(dev->GetDeviceRemovedReason()); }
void Env::readBuffer(const Buf& b, void* p, UINT n) {
    Buf s = b; if (!b.fixed) { s = host(n, nullptr, D3D12_HEAP_TYPE_READBACK); run([&](Cmd& c) { c.to(b, kFrom); c->CopyBufferRegion(s.get(), 0, b.get(), 0, n); }); } else dx.wait();
    void* m; HR12(s.r->Map(0, nullptr, &m)); std::memcpy(p, m, n); D3D12_RANGE none{0, 0}; s.r->Unmap(0, &none);
}
void Env::readTexture(const Tex& t, UINT sub, void* p, size_t row, UINT h, UINT d) {
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; UINT64 total; auto rd = t.r->GetDesc(); dev->GetCopyableFootprints(&rd, sub, 1, 0, &fp, nullptr, nullptr, &total); auto s = host((UINT)total, nullptr, D3D12_HEAP_TYPE_READBACK); State was = t.track->s;
    run([&](Cmd& c) { c.to(t, kFrom); D3D12_TEXTURE_COPY_LOCATION to{s.get(), D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT, {}}, from{t.get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; to.PlacedFootprint = fp; from.SubresourceIndex = sub; c->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr); c.to(t, was); });
    const uint8_t* m; HR12(s.r->Map(0, nullptr, (void**)&m)); for (size_t y = 0; y < (size_t)h * d; y++) std::memcpy((uint8_t*)p + y * row, m + y * fp.Footprint.RowPitch, row); D3D12_RANGE none{0, 0}; s.r->Unmap(0, &none);
}
void Env::close(const uint32_t& g, std::array<int, 4> w, const char* what, int tol) {
    int c[4]; bool ok = true; for (int k = 0; k < 4; k++) { c[k] = g >> (8 * k) & 255; ok &= std::abs(c[k] - w[k]) <= tol; }
    seen->checked(g, colour(w), ok, true); expect(ok, strf("%s: got rgba(%d,%d,%d,%d), expected (%d,%d,%d,%d)", what, c[0], c[1], c[2], c[3], w[0], w[1], w[2], w[3]));
}
void Env::compare(const std::vector<uint32_t>& v, const std::function<uint32_t(uint32_t)>& f, const char* what) {
    size_t bad = 0, first = 0; for (size_t i = 0; i < v.size(); i++) if (v[i] != f((uint32_t)i) && !bad++) first = i;
    if (bad) for (size_t i = 0; i < v.size(); i++) { uint32_t w = f((uint32_t)i); seen->checked(v[i], w, v[i] == w, false); }
    if (bad) expect(false, strf("%s: %zu of %zu values wrong, first at %zu: 0x%08x, expected 0x%08x", what, bad, v.size(), first, v[first], f((uint32_t)first)));
}
void Env::verify() { raise(); if (frame) run([&](Cmd& c) { frame(c, 0); }); if (!check) throw std::logic_error("test has no check"); check(); raise(); }
}
