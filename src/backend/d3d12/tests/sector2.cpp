// Drawing: geometry input, blending, depth, stencil, targets, multisampling, indirect draws.
#include "backend/d3d12/tests/common.h"
namespace d12 {
D12_SUITE(2) {
T.push_back({2, "solid_rect", "FILLED RECTANGLE", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.gfx(Gp("quad", "color")); e.frame = [=, &e](Cmd& c, float t) { e.begin(c, i); e.bind(c, p); quad(e, c, rect(16, 16, 48, 48, GREEN, 0, sway(t))); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6; return x >= 16 && x < 48 && y >= 16 && y < 48 ? uGREEN : uBLACK; }, "rectangle"); };
}});
T.push_back({2, "vertex_index_buffers", "VERTEX AND INDEX BUFFERS", {}, {}, [](Env& e) {
    struct V { float x, y; uint32_t c; }; const std::vector<V> v{{9, 9, 0}, {-1, 1, uRED}, {0, 1, uRED}, {-1, -1, uRED}, {0, -1, uRED}}; const std::vector<uint16_t> ix{3, 0, 1, 2, 1, 2, 3}; const std::vector<float> of{0, 0, 1, 0}; auto vb = e.bufv(v), ib = e.bufv(ix), in = e.bufv(of); auto i = e.target();
    Gp g("vin", "vcol"); g.il = {{"POS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1}}; auto p = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) { c.to(vb, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER); c.to(in, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER); c.to(ib, D3D12_RESOURCE_STATE_INDEX_BUFFER); e.begin(c, i); e.bind(c, p); e.pc(c, {}); D3D12_VERTEX_BUFFER_VIEW b[2] = {{vb.va(), vb.size, sizeof(V)}, {in.va(), in.size, 8}}; D3D12_INDEX_BUFFER_VIEW x{ib.va(), ib.size, DXGI_FORMAT_R16_UINT}; c->IASetVertexBuffers(0, 2, b); c->IASetIndexBuffer(&x); c->DrawIndexedInstanced(6, 1, 1, 1, 0); c->DrawIndexedInstanced(3, 1, 1, 1, 1); };
    e.check = [=, &e] { auto q = e.px(i); e.eq(q[at(4, 4)], uRED, "left half, first triangle"); e.eq(q[at(28, 60)], uRED, "left half, second triangle"); e.eq(q[at(36, 4)], uRED, "moved by the instance data"); e.eq(q[at(60, 60)], uBLACK, "not drawn"); };
}});
T.push_back({2, "blending", "BLENDING", {}, {}, [](Env& e) {
    auto i = e.target(); Gp g("quad", "color"); auto& r = g.rt(); r.BlendEnable = TRUE; r.SrcBlend = D3D12_BLEND_SRC_ALPHA; r.DestBlend = D3D12_BLEND_INV_SRC_ALPHA; auto p = e.gfx(g); r.SrcBlend = D3D12_BLEND_BLEND_FACTOR; r.DestBlend = D3D12_BLEND_ONE; auto p2 = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) { e.begin(c, i, {0, 0, 1, 1}); e.bind(c, p); quad(e, c, rect(0, 0, 32, 64, {1, 0, 0, .5f})); const float f[4] = {.25f, .5f, 0, 0}; c->OMSetBlendFactor(f); c->SetPipelineState(p2.Get()); quad(e, c, rect(32, 0, 64, 64, WHITE)); };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(10, 10)], {128, 0, 128, 128}, "half red over blue"); e.close(q[at(50, 10)], {64, 128, 255, 255}, "blend factor"); };
}});
T.push_back({2, "logic_op", "LOGIC OPERATIONS", {"logic_op"}, {}, [](Env& e) {
    auto i = e.tex({.f = DXGI_FORMAT_R8G8B8A8_UINT}); Gp g("quad", "uint"); g.d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UINT; g.rt().LogicOpEnable = TRUE; g.rt().LogicOp = D3D12_LOGIC_OP_XOR; auto p = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) { e.begin(c, i, {240, 15, 255, 1}); e.bind(c, p); auto k = rect(0, 0, 32, 64); k.u[0] = 255; k.u[1] = 255; k.u[2] = 1; quad(e, c, k); }; e.check = [=, &e] { auto q = e.px(i); e.eq(q[at(10, 10)], (uint32_t)rgba(15, 240, 254, 1), "XOR"); e.eq(q[at(50, 10)], (uint32_t)rgba(240, 15, 255, 1), "background"); };
}});
T.push_back({2, "depth_test", "DEPTH TEST", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(); Gp g("quad", "color"); g.depth(); auto p = e.gfx(g); e.frame = [=, &e](Cmd& c, float) { e.begin(c, i, BLACK, &z); e.bind(c, p); quad(e, c, rect(0, 0, 40, 64, RED, .5f)); quad(e, c, rect(20, 0, 64, 32, GREEN, .25f)); quad(e, c, rect(20, 32, 64, 64, BLUE, .75f)); };
    e.check = [=, &e] { auto q = e.px(i); e.eq(q[at(30, 10)], uGREEN, "nearer"); e.eq(q[at(30, 50)], uRED, "hidden"); e.eq(q[at(50, 50)], uBLUE, "nothing in front"); auto d = e.px<float>(z); e.expect(std::abs(d[at(30, 10)] - .25f) < 1e-6f && std::abs(d[at(30, 50)] - .5f) < 1e-6f, "wrong value in the depth buffer"); };
}});
T.push_back({2, "stencil", "STENCIL TEST", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(DXGI_FORMAT_D24_UNORM_S8_UINT); Gp g("quad", "color"); auto& s = g.d.DepthStencilState; g.d.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT; s.StencilEnable = TRUE; s.FrontFace.StencilPassOp = s.BackFace.StencilPassOp = D3D12_STENCIL_OP_INCR; auto mark = e.gfx(g); s.FrontFace.StencilPassOp = s.BackFace.StencilPassOp = D3D12_STENCIL_OP_KEEP; s.FrontFace.StencilFunc = s.BackFace.StencilFunc = D3D12_COMPARISON_FUNC_EQUAL; auto test = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) { e.begin(c, i, BLACK, &z); e.bind(c, mark); quad(e, c, rect(0, 0, 40, 64)); quad(e, c, rect(20, 0, 64, 64)); c->SetPipelineState(test.Get()); c->OMSetStencilRef(2); quad(e, c, rect(0, 0, 64, 64, GREEN)); c->OMSetStencilRef(0); };
    e.check = [=, &e] { auto q = e.px(i); e.eq(q[at(30, 10)], uGREEN, "marked twice"); e.expect(q[at(10, 10)] != uGREEN && q[at(50, 10)] != uGREEN, "drawn where the stencil value is 1"); };
}});
T.push_back({2, "mrt", "FOUR RENDER TARGETS", {}, {}, [](Env& e) {
    std::array<Tex, 4> t; for (auto& x : t) x = e.tex(); e.show(t[3]); Gp g("quad", "mrt"); g.d.NumRenderTargets = 4; for (auto& f : g.d.RTVFormats) f = DXGI_FORMAT_UNKNOWN; for (int k = 0; k < 4; k++) g.d.RTVFormats[k] = DXGI_FORMAT_R8G8B8A8_UNORM; auto p = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) { D3D12_CPU_DESCRIPTOR_HANDLE h[4]; for (int k = 0; k < 4; k++) { e.begin(c, t[(size_t)k]); h[k] = t[(size_t)k].rtv; } c->OMSetRenderTargets(4, h, FALSE, nullptr); e.bind(c, p); quad(e, c, rect(0, 0, 64, 64, WHITE)); };
    e.check = [=, &e] { const uint32_t w[4] = {uRED, uGREEN, uBLUE, uWHITE}; for (size_t k = 0; k < 4; k++) e.grid(t[k], [&](uint32_t) { return w[k]; }, "render target"); };
}});
T.push_back({2, "viewport_scissor", "VIEWPORT AND SCISSOR", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.gfx(Gp("quad", "color")); e.frame = [=, &e](Cmd& c, float) { e.begin(c, i); e.bind(c, p); D3D12_VIEWPORT v{16, 16, 32, 32, 0, 1}; D3D12_RECT r{0, 0, 32, 64}; c->RSSetViewports(1, &v); c->RSSetScissorRects(1, &r); quad(e, c, rect(0, 0, 64, 64, GREEN)); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6; return x >= 16 && x < 32 && y >= 16 && y < 48 ? uGREEN : uBLACK; }, "viewport cut by the scissor"); };
}});
T.push_back({2, "msaa_resolve", "4X MULTISAMPLING", {}, {}, [](Env& e) {
    auto i = e.target(), m = e.tex({.samples = 4}); Gp g("quad", "color"); g.d.SampleDesc.Count = 4; g.d.RasterizerState.MultisampleEnable = TRUE; g.d.SampleMask = 1; auto one = e.gfx(g); g.d.SampleMask = ~0u; auto all = e.gfx(g);
    e.frame = [=, &e](Cmd& c, float) { e.begin(c, m); e.bind(c, one); quad(e, c, rect(0, 0, 32, 64, WHITE)); c->SetPipelineState(all.Get()); quad(e, c, rect(32, 0, 64, 32, GREEN)); c.to(m, D3D12_RESOURCE_STATE_RESOLVE_SOURCE); c.to(i, D3D12_RESOURCE_STATE_RESOLVE_DEST); c->ResolveSubresource(i.get(), 0, m.get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM); };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(10, 10)], {64, 64, 64, 255}, "one of four samples"); e.eq(q[at(50, 10)], uGREEN, "all samples"); e.eq(q[at(50, 50)], uBLACK, "background"); };
}});
T.push_back({2, "draw_indirect", "INDIRECT DRAWS", {}, {}, [](Env& e) {   // four commands, but the count in the second buffer says three
    struct V { float x, y; uint32_t c; }; std::vector<V> v; const uint32_t col[4] = {uRED, uGREEN, uBLUE, uWHITE}; for (int k = 0; k < 4; k++) { float x = (float)(k % 2) - 1, y = (float)-(k / 2); for (int n : {0, 1, 3, 0, 3, 2}) v.push_back({x + (float)(n & 1), y + 1 - (float)(n >> 1), col[k]}); }
    std::vector<uint32_t> a; for (uint32_t k = 0; k < 4; k++) a.insert(a.end(), {6, 1, k * 6, 0}); auto vb = e.bufv(v), b = e.bufv(a), n = e.bufv(std::vector<uint32_t>{3}), z = e.bufv(std::vector<float>{0, 0}); D3D12_INDIRECT_ARGUMENT_DESC t{}; t.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW; D3D12_COMMAND_SIGNATURE_DESC d{16, 1, &t, 0}; ComPtr<ID3D12CommandSignature> s; HR12(e.dev->CreateCommandSignature(&d, nullptr, IID_PPV_ARGS(&s)));
    Gp g("vin", "vcol"); g.il = {{"POS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 8, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 1, 0, D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA, 1}}; auto p = e.gfx(g); auto i = e.target();
    e.frame = [=, &e](Cmd& c, float) { for (auto* x : {&vb, &z}) c.to(*x, D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER); c.to(b, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT); c.to(n, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT); e.begin(c, i); e.bind(c, p); e.pc(c, {}); D3D12_VERTEX_BUFFER_VIEW w[2] = {{vb.va(), vb.size, sizeof(V)}, {z.va(), z.size, 8}}; c->IASetVertexBuffers(0, 2, w); c->ExecuteIndirect(s.Get(), 4, b.get(), 0, n.get(), 0); };
    e.check = [=, &e] { auto q = e.px(i); e.eq(q[at(10, 10)], uRED, "first command"); e.eq(q[at(50, 10)], uGREEN, "second command"); e.eq(q[at(10, 50)], uBLUE, "third command"); e.eq(q[at(50, 50)], uBLACK, "beyond the count in the buffer"); };
}});
T.push_back({2, "indirect_constants", "INDIRECT DRAWS WITH ROOT CONSTANTS", {}, {}, [](Env& e) {   // each command brings its own root constants, which Direct3D 11 cannot do
    struct A { PC k; D3D12_DRAW_ARGUMENTS d; }; static_assert(sizeof(A) == 80); std::vector<A> v; const C4 col[4] = {RED, GREEN, BLUE, WHITE}; for (int k = 0; k < 4; k++) { float x = (float)(k % 2) * 32, y = (float)(k / 2) * 32; v.push_back({rect(x, y, x + 32, y + 32, col[k]), {6, 1, 0, 0}}); }
    auto b = e.bufv(v), n = e.bufv(std::vector<uint32_t>{3}); D3D12_INDIRECT_ARGUMENT_DESC a[2]{}; a[0].Type = D3D12_INDIRECT_ARGUMENT_TYPE_CONSTANT; a[0].Constant = {0, 0, 16}; a[1].Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW; D3D12_COMMAND_SIGNATURE_DESC d{sizeof(A), 2, a, 0}; ComPtr<ID3D12CommandSignature> s; HR12(e.dev->CreateCommandSignature(&d, e.dx.root.Get(), IID_PPV_ARGS(&s)));
    auto i = e.target(); auto p = e.gfx(Gp("quad", "color")); e.frame = [=, &e](Cmd& c, float) { c.to(b, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT); c.to(n, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT); e.begin(c, i); e.bind(c, p); c->ExecuteIndirect(s.Get(), 4, b.get(), 0, n.get(), 0); };
    e.check = [=, &e] { auto q = e.px(i); e.eq(q[at(10, 10)], uRED, "first command"); e.eq(q[at(50, 10)], uGREEN, "second command"); e.eq(q[at(10, 50)], uBLUE, "third command"); e.eq(q[at(50, 50)], uBLACK, "beyond the count in the buffer"); };
}});
T.push_back({2, "dispatch_indirect", "INDIRECT DISPATCH", {}, {}, [](Env& e) {
    auto b = e.bufv(std::vector<uint32_t>{9, 9, 9, 32, 1, 1}); D3D12_INDIRECT_ARGUMENT_DESC a{}; a.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH; D3D12_COMMAND_SIGNATURE_DESC d{12, 1, &a, 0}; ComPtr<ID3D12CommandSignature> s; HR12(e.dev->CreateCommandSignature(&d, nullptr, IID_PPV_ARGS(&s))); auto o = e.out(); auto t = e.set({.uav = {o}}); auto p = e.cs("pat");
    e.frame = [=, &e](Cmd& c, float) { c.to(b, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT); c.to(o, kUavState); e.go(c, p, t, 0); c->ExecuteIndirect(s.Get(), 1, b.get(), 12, nullptr, 0); }; e.check = [=, &e] { e.grid(o, [](uint32_t i) { return i < 2048 ? pat(i) : 0; }, "32 of 64 groups"); };
}});
}
}
