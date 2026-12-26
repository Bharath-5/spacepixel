// Features that were added to Direct3D 12 over the years, most of them with a newer command list interface.
#include "backend/d3d12/tests/common.h"
#include "backend/d3d12/newer.h"
#include <d3d11_4.h>
namespace d12 {
namespace {
template <class T> ComPtr<T> as(Cmd& c) { ComPtr<T> l; HR12(c->QueryInterface(IID_PPV_ARGS(&l))); return l; }
template <class T> ComPtr<T> as(ID3D12Device* d) { ComPtr<T> l; HR12(d->QueryInterface(IID_PPV_ARGS(&l))); return l; }
D3D12_RESOURCE_DESC1 desc1(const D3D12_RESOURCE_DESC& d) { return {d.Dimension, d.Alignment, d.Width, d.Height, d.DepthOrArraySize, d.MipLevels, d.Format, d.SampleDesc, d.Layout, d.Flags, {}}; }
D3D12_CPU_DESCRIPTOR_HANDLE uavSlot(Env& e, const Set& s, UINT slot) { auto h = s.views->GetCPUDescriptorHandleForHeapStart(); h.ptr += (SIZE_T)(s.at + kSrvs + slot) * e.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); return h; }
constexpr uint32_t coarse(uint32_t i, uint32_t n) { return rgba((int)((i & 63) / n * n * 2 + n), (int)((i >> 6) / n * n * 2 + n), 0); }   // the middle of a block of n x n pixels, times two
}
D12_SUITE(9) {
T.push_back({9, "enhanced_barriers", "ENHANCED BARRIERS", {"enhanced"}, {}, [](Env& e) {   // the picture changes its layout only through these; the buffer keeps to the older ones
    auto d = desc1(Env::texDesc({})); auto h = Env::heap(D3D12_HEAP_TYPE_DEFAULT); Res r; r.track = std::make_shared<Res::Track>(); HR12(as<ID3D12Device10>(e.dev)->CreateCommittedResource3(&h, D3D12_HEAP_FLAG_NONE, &d, D3D12_BARRIER_LAYOUT_SHADER_RESOURCE, nullptr, nullptr, 0, nullptr, IID_PPV_ARGS(&r.r)));
    auto t = e.wrap(r, {}); auto o = e.out(); auto s = e.set({.srv = {t}, .uav = {o}}); auto p = e.gfx(Gp("quad", "color")), load = e.cs("texload");
    e.frame = [=, &e](Cmd& c, float tm) {
        auto l = as<ID3D12GraphicsCommandList7>(c); auto turn = [&](bool draw) {
            D3D12_TEXTURE_BARRIER b{}; b.pResource = t.get(); b.Subresources.IndexOrFirstMipLevel = ~0u; const auto read = D3D12_BARRIER_SYNC_COMPUTE_SHADING, write = D3D12_BARRIER_SYNC_RENDER_TARGET; b.SyncBefore = draw ? read : write; b.SyncAfter = draw ? write : read;
            b.AccessBefore = draw ? D3D12_BARRIER_ACCESS_SHADER_RESOURCE : D3D12_BARRIER_ACCESS_RENDER_TARGET; b.AccessAfter = draw ? D3D12_BARRIER_ACCESS_RENDER_TARGET : D3D12_BARRIER_ACCESS_SHADER_RESOURCE; b.LayoutBefore = draw ? D3D12_BARRIER_LAYOUT_SHADER_RESOURCE : D3D12_BARRIER_LAYOUT_RENDER_TARGET; b.LayoutAfter = draw ? D3D12_BARRIER_LAYOUT_RENDER_TARGET : D3D12_BARRIER_LAYOUT_SHADER_RESOURCE;
            D3D12_BARRIER_GROUP g{}; g.Type = D3D12_BARRIER_TYPE_TEXTURE; g.NumBarriers = 1; g.pTextureBarriers = &b; l->Barrier(1, &g);
        };
        turn(true); c->ClearRenderTargetView(t.rtv, BLUE.data(), 0, nullptr); c->OMSetRenderTargets(1, &t.rtv, FALSE, nullptr); Env::viewport(c, 64, 64); e.bind(c, p); quad(e, c, rect(8, 8, 40, 40, RED, 0, sway(tm))); turn(false); c.to(o, kUavState); e.go(c, load, s, 8, 8);
    };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { uint32_t x = i & 63, y = i >> 6; return x >= 8 && x < 40 && y >= 8 && y < 40 ? uRED : uBLUE; }, "picture read after the layout change"); };
}});
T.push_back({9, "root_signature_1_1", "ROOT SIGNATURE 1.1", {"sm:6.0", "root11"}, {}, [](Env& e) {   // promises that the data will not change, so that a driver may read it early
    auto in = e.bufv(pattern()), o = e.out(); auto s = e.set({.srv = {in}, .uav = {o}});
    const D3D12_DESCRIPTOR_RANGE1 r[2] = {{D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0, 0, D3D12_DESCRIPTOR_RANGE_FLAG_DATA_STATIC, 0}, {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, D3D12_DESCRIPTOR_RANGE_FLAG_DESCRIPTORS_VOLATILE | D3D12_DESCRIPTOR_RANGE_FLAG_DATA_VOLATILE, kSrvs}};
    D3D12_ROOT_PARAMETER1 p[2]{}; p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[0].Constants = {0, 0, sizeof(PC) / 4}; p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[1].DescriptorTable = {2, r};
    D3D12_VERSIONED_ROOT_SIGNATURE_DESC v{}; v.Version = D3D_ROOT_SIGNATURE_VERSION_1_1; v.Desc_1_1 = {2, p, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE}; auto rs = e.dx.rootSignature(v); auto cs = e.cs("copy6", rs.Get());
    e.frame = [=, &e](Cmd& c, float) { c.to(in, kSrvState); c.to(o, kUavState); e.heaps(c); c->SetComputeRootSignature(rs.Get()); c->SetPipelineState(cs.Get()); c->SetComputeRootDescriptorTable(1, s.v); c->Dispatch(64, 1, 1); }; e.check = [=, &e] { e.grid(o, pat, "copy through static descriptors"); };
}});
T.push_back({9, "gpu_upload_heap", "GPU MEMORY WRITTEN BY THE CPU", {"sm:6.0", "gpu_upload"}, {}, [](Env& e) {
    auto v = pattern(); auto in = e.host(16384, v.data(), kGpuUpload), o = e.out(); auto s = e.set({.srv = {in}, .uav = {o}}); auto p = e.cs("copy6"); e.frame = [=, &e](Cmd& c, float) { c.to(o, kUavState); e.go(c, p, s); }; e.check = [=, &e] { e.grid(o, pat, "values written by the CPU"); };
}});
T.push_back({9, "view_instancing", "VIEW INSTANCING", {"sm:6.1", "view_instancing"}, {}, [](Env& e) {   // one draw, two layers
    Gp g; auto vs = e.dx.code("views.vs"), ps = e.dx.code("views.ps"); const D3D12_VIEW_INSTANCE_LOCATION at[2] = {{0, 0}, {0, 1}};
    struct { Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE, ID3D12RootSignature*> root; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS, D3D12_SHADER_BYTECODE> vs; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS, D3D12_SHADER_BYTECODE> ps; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY, D3D12_PRIMITIVE_TOPOLOGY_TYPE> topo; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER, D3D12_RASTERIZER_DESC> raster;
        Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL, D3D12_DEPTH_STENCIL_DESC> depth; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS, D3D12_RT_FORMAT_ARRAY> rt; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VIEW_INSTANCING, D3D12_VIEW_INSTANCING_DESC> views; } s;
    s.root.v = e.dx.root.Get(); s.vs.v = {vs.data(), vs.size()}; s.ps.v = {ps.data(), ps.size()}; s.topo.v = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; s.raster.v = g.d.RasterizerState; s.depth.v = g.d.DepthStencilState; s.rt.v.NumRenderTargets = 1; s.rt.v.RTFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; s.views.v = {2, at, D3D12_VIEW_INSTANCING_FLAG_NONE};
    D3D12_PIPELINE_STATE_STREAM_DESC sd{sizeof s, &s}; Pso p; HR12(as<ID3D12Device2>(e.dev)->CreatePipelineState(&sd, IID_PPV_ARGS(&p))); auto t = e.tex({.layers = 2}); auto shown = e.target();
    e.frame = [=, &e](Cmd& c, float) {
        e.begin(c, t); e.bind(c, p, nullptr, D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); e.pc(c, {}); c->DrawInstanced(4, 1, 0, 0); c.to(t, kFrom); c.to(shown, kTo);
        D3D12_TEXTURE_COPY_LOCATION to{shown.get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}, from{t.get(), D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX, {}}; from.SubresourceIndex = 1; c->CopyTextureRegion(&to, 0, 0, 0, &from, nullptr);
    };
    e.check = [=, &e] { for (UINT l = 0; l < 2; l++) { auto v = e.px(t, 0, l); for (int k = 0; k < 4096; k++) if (((k & 63) < 32) == (l == 0)) e.close(v[(size_t)k], {l ? 0 : 255, l ? 255 : 0, 0, 255}, strf("view %u, drawn half", l).c_str(), 0); else e.close(v[(size_t)k], {0, 0, 0, 255}, strf("view %u, empty half", l).c_str(), 0); } };
}});
T.push_back({9, "sampler_feedback", "SAMPLER FEEDBACK", {"sm:6.5", "feedback"}, {}, [](Env& e) {   // 8 x 8 regions, of which four ask for a mip level
    auto t = e.tex({.mips = 7, .flags = kNone}); auto s = e.set({.srv = {t}}); auto d = desc1(Env::texDesc({.f = kMinMipFeedback, .mips = 7, .flags = kUav})); d.SamplerFeedbackMipRegion = {8, 8, 1}; auto h = Env::heap(D3D12_HEAP_TYPE_DEFAULT);
    auto dev8 = as<ID3D12Device8>(e.dev); Res f; f.track = std::make_shared<Res::Track>(); f.track->s = kUavState; HR12(dev8->CreateCommittedResource2(&h, D3D12_HEAP_FLAG_NONE, &d, kUavState, nullptr, nullptr, IID_PPV_ARGS(&f.r)));
    ComPtr<ID3D12DescriptorHeap> own; D3D12_DESCRIPTOR_HEAP_DESC hd{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0}; HR12(e.dev->CreateDescriptorHeap(&hd, IID_PPV_ARGS(&own))); auto cpu = own->GetCPUDescriptorHandleForHeapStart(); for (auto at : {uavSlot(e, s, 0), cpu}) dev8->CreateSamplerFeedbackUnorderedAccessView(t.get(), f.get(), at);
    auto gpu = s.v; gpu.ptr += (UINT64)kSrvs * e.dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); auto p = e.cs("feedback"); auto out = e.tex({.f = DXGI_FORMAT_R8_UINT, .w = 8, .h = 8});
    e.frame = [=, &e](Cmd& c, float) {
        const UINT zero[4]{}; c.to(t, kSrvState); e.heaps(c); c.to(f, kUavState); c->ClearUnorderedAccessViewUint(gpu, cpu, f.get(), zero, 0, nullptr); c.to(f, kUavState); e.go(c, p, s, 1); (void)own;
        c.to(f, D3D12_RESOURCE_STATE_RESOLVE_SOURCE); c.to(out, D3D12_RESOURCE_STATE_RESOLVE_DEST); as<ID3D12GraphicsCommandList1>(c)->ResolveSubresourceRegion(out.get(), 0, 0, 0, f.get(), 0, nullptr, DXGI_FORMAT_R8_UINT, D3D12_RESOLVE_MODE_DECODE_SAMPLER_FEEDBACK);
    };
    e.check = [=, &e] {   // a texel of mip level m covers 2^m times as much, so drivers may mark that whole block of regions and the ones next to it, but only with the level asked for there
        auto v = e.px<uint8_t>(out); const uint32_t mip[4] = {2, 0, 1, 3}; for (uint32_t k = 0; k < 64; k++) {
            int x = (int)k & 7, y = (int)k >> 3; auto at = strf("mip level asked for in region (%d,%d)", x, y); if ((x & 3) == 1 && (y & 3) == 1) { e.eq(v[k], mip[x / 4 + y / 4 * 2], at.c_str()); continue; }
            bool ok = v[k] == 255; for (int n = 0; n < 4; n++) { int s = 1 << mip[n], bx = (1 + (n & 1) * 4) / s * s, by = (1 + (n >> 1) * 4) / s * s; ok |= v[k] == mip[n] && x >= bx - 1 && x <= bx + s && y >= by - 1 && y <= by + s; }
            e.expect(ok, strf("%s: got %u, which no sample near it asked for", at.c_str(), (unsigned)v[k]));
        }
    };
}});
T.push_back({9, "two_stencil_refs", "FRONT AND BACK STENCIL VALUES", {"two_stencil_refs"}, {}, [](Env& e) {
    auto i = e.target(), d = e.depth(DXGI_FORMAT_D24_UNORM_S8_UINT); auto make = [&](bool write) { Gp g("quad", "color"); g.d.DSVFormat = d.f; auto& s = g.d.DepthStencilState; s.StencilEnable = TRUE; s.FrontFace.StencilFunc = write ? D3D12_COMPARISON_FUNC_ALWAYS : D3D12_COMPARISON_FUNC_EQUAL; s.FrontFace.StencilPassOp = write ? D3D12_STENCIL_OP_REPLACE : D3D12_STENCIL_OP_KEEP; s.BackFace = s.FrontFace; return e.gfx(g); }; auto w = make(true), r = make(false);
    e.frame = [=, &e](Cmd& c, float) { e.begin(c, i, BLACK, &d); e.bind(c, w); newer<List8>(c)->OMSetFrontAndBackStencilRef(1, 2); quad(e, c, rect(0, 0, 32, 64, BLACK)); quad(e, c, rect(64, 0, 32, 64, BLACK)); c->SetPipelineState(r.Get()); c->OMSetStencilRef(1); quad(e, c, rect(0, 0, 64, 64, RED)); c->OMSetStencilRef(2); quad(e, c, rect(0, 0, 64, 64, GREEN)); };   // the second one is mirrored, and so faces away
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 63) < 32 ? uRED : uGREEN; }, "front faces wrote 1, back faces 2"); };
}});
T.push_back({9, "dynamic_depth_bias", "DYNAMIC DEPTH BIAS", {"dynamic_bias"}, {}, [](Env& e) {
    auto i = e.target(), d = e.depth(); Gp g("quad", "color"); g.depth(); g.d.Flags = kDynamicDepthBias; auto p = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) { auto l = newer<List9>(c); e.begin(c, i, BLACK, &d); e.bind(c, p); l->RSSetDepthBias(0, 0, 0); quad(e, c, rect(0, 0, 64, 64, RED, .5f)); quad(e, c, rect(0, 0, 32, 64, GREEN, .5f)); l->RSSetDepthBias(-100000, 0, 0); quad(e, c, rect(32, 0, 64, 64, GREEN, .5f)); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 63) < 32 ? uRED : uGREEN; }, "only the biased half lies in front"); };
}});
T.push_back({9, "dynamic_strip_cut", "DYNAMIC STRIP CUT VALUE", {"sm:6.0", "strip_cut"}, {}, [](Env& e) {   // the same pipeline with both index sizes
    auto i = e.target(); Gp g("strips", "strips"); g.d.Flags = kDynamicStripCut; auto p = e.gfx(g); const uint16_t a[10] = {0, 1, 2, 3, 0xffff, 4, 5, 6, 7, 0xffff}; const uint32_t b[9] = {0, 1, 2, 3, ~0u, 4, 5, 6, 7}; auto i16 = e.buf(sizeof a, a), i32 = e.buf(sizeof b, b);
    e.frame = [=, &e](Cmd& c, float) {
        auto l = newer<List9>(c); e.begin(c, i); e.bind(c, p, nullptr, D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP); for (uint32_t k = 0; k < 2; k++) { auto& x = k ? i32 : i16; c.to(x, D3D12_RESOURCE_STATE_INDEX_BUFFER); D3D12_INDEX_BUFFER_VIEW v{x.va(), x.size, k ? DXGI_FORMAT_R32_UINT : DXGI_FORMAT_R16_UINT}; c->IASetIndexBuffer(&v); l->IASetIndexBufferStripCutValue(k ? D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFFFFFF : D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFF); e.pc(c, args(k)); c->DrawIndexedInstanced(9, 1, 0, 0, 0); }
    };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 31) < 16 ? uWHITE : uBLACK; }, "two separate bars, with 16 and with 32-bit indices"); };
}});
T.push_back({9, "shading_rate", "VARIABLE RATE SHADING", {"sm:6.4", "vrs:1"}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.gfx(Gp("coarse", "coarse")); e.frame = [=, &e](Cmd& c, float) { auto l = as<ID3D12GraphicsCommandList5>(c); e.begin(c, i); e.bind(c, p); e.pc(c, {}); l->RSSetShadingRate(D3D12_SHADING_RATE_2X2, nullptr); c->DrawInstanced(3, 1, 0, 0); l->RSSetShadingRate(D3D12_SHADING_RATE_1X1, nullptr); D3D12_RECT r{0, 0, 32, 64}; c->RSSetScissorRects(1, &r); c->DrawInstanced(3, 1, 0, 0); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return coarse(k, (k & 63) < 32 ? 1 : 2); }, "left at full rate, right one colour for 2 x 2 pixels"); };
}});
T.push_back({9, "shading_rate_image", "SHADING RATE IMAGE", {"sm:6.4", "vrs:2"}, {}, [](Env& e) {
    UINT tile = e.dx.feature<D3D12_FEATURE_DATA_D3D12_OPTIONS6>(D3D12_FEATURE_D3D12_OPTIONS6).ShadingRateImageTileSize, n = 64 / tile; std::vector<uint8_t> v(n * n); for (UINT k = 0; k < n * n; k++) v[k] = k % n < n / 2 ? D3D12_SHADING_RATE_1X1 : D3D12_SHADING_RATE_2X2;
    auto rates = e.tex({.f = DXGI_FORMAT_R8_UINT, .w = n, .h = n, .flags = kNone}, v.data()), i = e.target(); auto p = e.gfx(Gp("coarse", "coarse"));
    e.frame = [=, &e](Cmd& c, float) { auto l = as<ID3D12GraphicsCommandList5>(c); const D3D12_SHADING_RATE_COMBINER use[2] = {D3D12_SHADING_RATE_COMBINER_PASSTHROUGH, D3D12_SHADING_RATE_COMBINER_OVERRIDE}; c.to(rates, D3D12_RESOURCE_STATE_SHADING_RATE_SOURCE); e.begin(c, i); e.bind(c, p); e.pc(c, {}); l->RSSetShadingRate(D3D12_SHADING_RATE_1X1, use); l->RSSetShadingRateImage(rates.get()); c->DrawInstanced(3, 1, 0, 0); l->RSSetShadingRateImage(nullptr); l->RSSetShadingRate(D3D12_SHADING_RATE_1X1, nullptr); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return coarse(k, (k & 63) < 32 ? 1 : 2); }, "rates taken from the image"); };
}});
T.push_back({9, "shared_with_d3d11", "SHARED WITH DIRECT3D 11", {}, {}, [](Env& e) {   // one texture and one fence, used by both APIs in turn
    auto h = Env::heap(D3D12_HEAP_TYPE_DEFAULT); auto d = Env::texDesc({.flags = kRtv | D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS}); Res r; r.track = std::make_shared<Res::Track>(); HR12(e.dev->CreateCommittedResource(&h, D3D12_HEAP_FLAG_SHARED, &d, kCommon, nullptr, IID_PPV_ARGS(&r.r)));
    ComPtr<ID3D12Fence> fence; HR12(e.dev->CreateFence(0, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(&fence))); auto i = e.wrap(r, {}); e.show(i);
    ComPtr<ID3D11Device> d11; ComPtr<ID3D11DeviceContext> c11; ComPtr<ID3D11Device5> dev5; ComPtr<ID3D11DeviceContext4> c4; const D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_0; HR12(D3D11CreateDevice(e.dx.adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, &want, 1, D3D11_SDK_VERSION, &d11, nullptr, &c11));
    if (FAILED(d11.As(&dev5)) || FAILED(c11.As(&c4))) throw SkipTest("the Direct3D 11 driver has no shared fences");
    ComPtr<ID3D11Texture2D> t11, back; ComPtr<ID3D11Fence> f11;
    {
        struct Handle { HANDLE h = nullptr; ~Handle() { if (h) CloseHandle(h); } } a, b; HRESULT x = e.dev->CreateSharedHandle(i.get(), nullptr, GENERIC_ALL, nullptr, &a.h); if (SUCCEEDED(x)) x = e.dev->CreateSharedHandle(fence.Get(), nullptr, GENERIC_ALL, nullptr, &b.h);
        if (SUCCEEDED(x)) x = dev5->OpenSharedResource1(a.h, IID_PPV_ARGS(&t11)); if (SUCCEEDED(x)) x = dev5->OpenSharedFence(b.h, IID_PPV_ARGS(&f11)); if (FAILED(x) && e.dx.wine) throw SkipTest("Wine cannot share these between its Direct3D 11 and 12"); hr(x, "sharing a texture and a fence");
    }
    D3D11_TEXTURE2D_DESC sd{64, 64, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM, {1, 0}, D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ, 0}; HR12(d11->CreateTexture2D(&sd, nullptr, &back)); ComPtr<ID3D11RenderTargetView> rt; HR12(d11->CreateRenderTargetView(t11.Get(), nullptr, &rt)); auto p = e.gfx(Gp("quad", "color"));
    e.frame = [=, &e](Cmd& c, float tm) { e.begin(c, i, BLUE); e.bind(c, p); quad(e, c, rect(8, 8, 40, 40, RED, 0, sway(tm))); c.to(i, kCommon); };
    e.check = [=, &e] {
        HR12(e.dx.queue->Signal(fence.Get(), 1)); HR12(c4->Wait(f11.Get(), 1)); c4->CopyResource(back.Get(), t11.Get()); D3D11_MAPPED_SUBRESOURCE m; HR12(c4->Map(back.Get(), 0, D3D11_MAP_READ, 0, &m)); std::vector<uint32_t> v(4096); for (size_t y = 0; y < 64; y++) std::memcpy(&v[y * 64], (const uint8_t*)m.pData + y * m.RowPitch, 256); c4->Unmap(back.Get(), 0);
        for (uint32_t k = 0; k < 4096; k++) { uint32_t x = k & 63, y = k >> 6, w = x >= 8 && x < 40 && y >= 8 && y < 40 ? uRED : uBLUE; if (auto g = e.obs(v[k]); g != w) { e.expect(false, strf("seen by Direct3D 11 at (%u,%u): 0x%08x, expected 0x%08x", x, y, g, w)); break; } }
        c4->ClearRenderTargetView(rt.Get(), GREEN.data()); HR12(c4->Signal(f11.Get(), 2)); c4->Flush(); HR12(e.dx.queue->Wait(fence.Get(), 2)); e.grid(i, [](uint32_t) { return uGREEN; }, "drawn by Direct3D 11, seen by Direct3D 12");
    };
}});
T.push_back({9, "work_graph", "WORK GRAPH", {"sm:6.8", "work_graphs"}, {}, [](Env& e) {   // 64 records from the CPU, each split into eight by the first node, each of those filled in by the second
    auto o = e.out(); auto s = e.set({.uav = {o}}); auto code = e.dx.code("graph.lib"); D3D12_DXIL_LIBRARY_DESC lib{{code.data(), code.size()}, 0, nullptr}; D3D12_GLOBAL_ROOT_SIGNATURE rs{e.dx.root.Get()}; const GraphDesc g{L"graph", 1, 0, nullptr, 0, nullptr};
    const D3D12_STATE_SUBOBJECT sub[3] = {{D3D12_STATE_SUBOBJECT_TYPE_DXIL_LIBRARY, &lib}, {D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE, &rs}, {kWorkGraph, &g}}; D3D12_STATE_OBJECT_DESC od{kExecutable, 3, sub}; ComPtr<ID3D12StateObject> so; HR12(as<ID3D12Device5>(e.dev)->CreateStateObject(&od, IID_PPV_ARGS(&so)));
    SetProgramDesc set; newer<ProgramIds>(so.Get())->GetProgramIdentifier(&set.graph.id, L"graph"); auto info = newer<GraphInfo>(so.Get()); GraphMemory need{}; info->GetWorkGraphMemoryRequirements(info->GetWorkGraphIndex(L"graph"), &need);
    Buf mem; if (need.max) { mem = e.buf((UINT)need.max); set.graph.memory = {mem.va(), need.max}; } std::vector<uint32_t> records(64); for (uint32_t k = 0; k < 64; k++) records[k] = k * 64;
    e.frame = [=, &e](Cmd& c, float) {
        (void)so; if (mem.r) c.to(mem, kUavState); c.to(o, kUavState); e.heaps(c); c->SetComputeRootSignature(e.dx.root.Get()); c->SetComputeRootDescriptorTable(1, s.v); auto l = newer<List10>(c.c); l->SetProgram(&set);
        DispatchGraphDesc d; d.input.count = 64; d.input.records = records.data(); d.input.stride = 4; l->DispatchGraph(&d);
    };
    e.check = [=, &e] { e.grid(o, pat, "values written by the second node"); };
}});
}
}
