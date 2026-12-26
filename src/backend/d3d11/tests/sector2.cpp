// Asteroid Belt: drawing, rasterization, blending, depth and stencil, multisampling.
#include "common.h"
namespace dx {
namespace {
struct V { float x, y; uint32_t c; };
void input(Env& e, Pipe& p, bool inst = false) { e.input(p, "vin", {{"POS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 1, 0, inst ? D3D11_INPUT_PER_INSTANCE_DATA : D3D11_INPUT_PER_VERTEX_DATA, inst ? 1u : 0u}}); }
void vbs(Ctx c, const ComPtr<ID3D11Buffer>& a, const ComPtr<ID3D11Buffer>& b) { ID3D11Buffer* v[2] = {a.Get(), b.Get()}; UINT s[2] = {sizeof(V), 8}, o[2] = {}; c->IASetVertexBuffers(0, 2, v, s, o); }
// Vertices in pixels of the 64x64 picture.
V px(float x, float y, uint32_t c) { return {x / 32 - 1, 1 - y / 32, c}; }
std::vector<V> box(float x0, float y0, float x1, float y1, uint32_t c) { return {px(x0, y0, c), px(x1, y0, c), px(x1, y1, c), px(x0, y0, c), px(x1, y1, c), px(x0, y1, c)}; }
bool in(uint32_t i, int x0, int y0, int x1, int y1) { int x = i & 63, y = (int)(i >> 6); return x >= x0 && x < x1 && y >= y0 && y < y1; }
}
DX_SUITE(2) {
T.push_back({2, "solid_rect", "SOLID RECTANGLE FILL", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("quad", "color"); e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); quad(e, c, rect(0, 0, 32, 32, RED)); quad(e, c, rect(32, 0, 64, 32, GREEN)); quad(e, c, rect(0, 32, 32, 64, BLUE)); quad(e, c, rect(32, 32, 64, 64, WHITE)); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 0, 0, 32, 32) ? uRED : in(k, 32, 0, 64, 32) ? uGREEN : in(k, 0, 32, 32, 64) ? uBLUE : uWHITE; }, "quadrants"); };
}, L10_0});
T.push_back({2, "vertex_input", "VERTEX BUFFERS", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("vin", "vcol"); input(e, p); auto vb = e.plain(std::vector<V>{px(0, 0, uRED), px(64, 0, uGREEN), px(0, 64, uBLUE)}, D3D11_BIND_VERTEX_BUFFER), of = e.plain(std::vector<float>(6), D3D11_BIND_VERTEX_BUFFER);
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i); e.bind(c, p); PC k; k.x = sway(t, .2f); e.pc(c, k); vbs(c, vb, of); c->Draw(3, 0); };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(1, 1)], {243, 6, 6, 255}, "interpolated corner"); e.close(q[at(16, 16)], {124, 66, 66, 255}, "interpolated middle"); e.close(q[at(60, 60)], {0, 0, 0, 255}, "outside triangle"); };
}, L10_0});
T.push_back({2, "vertex_formats", "PACKED VERTEX FORMATS", {}, {}, [](Env& e) {
    struct P { int16_t x, y; uint32_t c; uint16_t ox, oy; }; const uint32_t c10 = 1023u | 512u << 10 | 0u << 20 | 3u << 30; std::vector<P> v; for (auto q : {std::pair{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}}) v.push_back({(int16_t)(q.first ? 0 : -32767), (int16_t)(q.second ? 0 : 32767), c10, 0x3800, 0xb800});   // half floats .5, -.5
    auto i = e.target(); auto p = e.pipe("vin", "vcol"); e.input(p, "vin", {{"POS", 0, DXGI_FORMAT_R16G16_SNORM, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R10G10B10A2_UNORM, 0, 4, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R16G16_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0}}); auto vb = e.plain(v, D3D11_BIND_VERTEX_BUFFER);
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i); e.bind(c, p); PC k; k.x = sway(t, .2f); e.pc(c, k); UINT s = sizeof(P), o = 0; c->IASetVertexBuffers(0, 1, vb.GetAddressOf(), &s, &o); c->Draw(6, 0); };
    e.check = [=, &e] { auto q = e.px(i); int n = 0; for (uint32_t k = 0; k < 4096; k++) if (in(k, 16, 16, 48, 48)) e.close(q[k], {255, 128, 0, 255}, "inside", 1); else n += q[k] != uBLACK; e.eq(n, 0, "stray pixels"); };
}, L10_0});
T.push_back({2, "instancing", "INSTANCED DRAWING", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("vin", "vcol"); input(e, p, true); auto vb = e.plain(box(0, 0, 6, 6, uGREEN), D3D11_BIND_VERTEX_BUFFER); std::vector<float> o(8, 9.f); for (int k = 0; k < 64; k++) { o.push_back((k & 7) * .25f); o.push_back((k >> 3) * -.25f); } auto of = e.plain(o, D3D11_BIND_VERTEX_BUFFER);
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i); e.bind(c, p); PC k; k.x = sway(t, .1f); e.pc(c, k); vbs(c, vb, of); c->DrawInstanced(6, 60, 0, 4); };   // the first 4 offsets are off screen and must be skipped
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6; return x % 8 < 6 && y % 8 < 6 && y / 8 * 8 + x / 8 < 60 ? uGREEN : uBLACK; }, "60 instances"); };
}, L10_0});
T.push_back({2, "indexed_draw", "INDEX BUFFERS AND STRIP CUT", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("vin", "vcol"); input(e, p); auto q = p; q.topo = D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
    auto vb = e.plain(std::vector<V>{px(0, 0, uBLUE), px(0, 0, uRED), px(32, 0, uRED), px(0, 32, uRED), px(32, 32, uRED), px(32, 32, uGREEN), px(44, 32, uGREEN), px(32, 64, uGREEN), px(44, 64, uGREEN), px(52, 32, uGREEN), px(64, 32, uGREEN), px(52, 64, uGREEN), px(64, 64, uGREEN)}, D3D11_BIND_VERTEX_BUFFER), of = e.plain(std::vector<float>(26), D3D11_BIND_VERTEX_BUFFER);
    auto i16 = e.plain(std::vector<uint16_t>{0, 1, 2, 2, 1, 3}, D3D11_BIND_INDEX_BUFFER), i32 = e.plain(std::vector<uint32_t>{5, 6, 7, 8, ~0u, 9, 10, 11, 12}, D3D11_BIND_INDEX_BUFFER);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); e.pc(c, {}); vbs(c, vb, of); c->IASetIndexBuffer(i16.Get(), DXGI_FORMAT_R16_UINT, 0); c->DrawIndexed(6, 0, 1); e.bind(c, q); c->IASetIndexBuffer(i32.Get(), DXGI_FORMAT_R32_UINT, 0); c->DrawIndexed(9, 0, 0); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 0, 0, 32, 32) ? uRED : in(k, 32, 32, 44, 64) || in(k, 52, 32, 64, 64) ? uGREEN : uBLACK; }, "base vertex and strip cut"); };
}, L10_0});
T.push_back({2, "indexed_instancing", "INDEXED INSTANCES", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("vin", "vcol"); e.input(p, "vin", {{"POS", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0}, {"OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 1, 0, D3D11_INPUT_PER_INSTANCE_DATA, 2}});
    e.blend(p, [](auto& d) { auto& t = d.RenderTarget[0]; t.BlendEnable = TRUE; t.DestBlend = D3D11_BLEND_ONE; }); const uint32_t g = rgba(0, 100, 0);   // every offset serves two instances, which add up
    auto vb = e.plain(std::vector<V>{px(0, 0, uRED), px(64, 0, uRED), px(0, 64, uRED), px(0, 0, g), px(6, 0, g), px(6, 6, g), px(0, 6, g)}, D3D11_BIND_VERTEX_BUFFER), ib = e.plain(std::vector<uint16_t>{7, 8, 10, 11, 12, 10, 12, 13}, D3D11_BIND_INDEX_BUFFER);
    std::vector<float> o(8, 9.f); for (int k = 0; k < 64; k++) { o.push_back((k & 7) * .25f); o.push_back((k >> 3) * -.25f); } auto of = e.plain(o, D3D11_BIND_VERTEX_BUFFER);
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i); e.bind(c, p); PC k; k.x = sway(t, .1f); e.pc(c, k); vbs(c, vb, of); c->IASetIndexBuffer(ib.Get(), DXGI_FORMAT_R16_UINT, 0); c->DrawIndexedInstanced(6, 120, 2, -7, 4); };   // indices 10 to 13 minus 7 are the last four vertices
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { uint32_t x = k & 63, y = k >> 6; return x % 8 < 6 && y % 8 < 6 && y / 8 * 8 + x / 8 < 60 ? rgba(0, 200, 0) : uBLACK; }, "60 squares drawn twice"); };
}, L10_0});
T.push_back({2, "draw_indirect", "INDIRECT DRAWS", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("quad", "color"); auto a = e.plain(std::vector<uint32_t>{0, 0, 0, 0, 6, 1, 0, 0, 3, 1, 3, 0, 0}, D3D11_BIND_VERTEX_BUFFER, D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS), ib = e.plain(std::vector<uint32_t>{0, 0, 0, 0, 1, 2}, D3D11_BIND_INDEX_BUFFER);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); e.pc(c, rect(0, 0, 32, 64, RED)); c->DrawInstancedIndirect(a.Get(), 16); e.pc(c, rect(32, 0, 64, 32, GREEN)); c->IASetIndexBuffer(ib.Get(), DXGI_FORMAT_R32_UINT, 0); c->DrawIndexedInstancedIndirect(a.Get(), 32); };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(10, 50)], {255, 0, 0, 255}, "DrawInstancedIndirect"); e.close(q[at(56, 6)], {0, 255, 0, 255}, "DrawIndexedInstancedIndirect, upper triangle"); e.close(q[at(40, 28)], {0, 0, 0, 255}, "half that was not drawn"); };
}});
T.push_back({2, "topologies", "POINTS AND LINES", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("vin", "vcol"); input(e, p); p.topo = D3D11_PRIMITIVE_TOPOLOGY_POINTLIST; auto l = p, s = p; l.topo = D3D11_PRIMITIVE_TOPOLOGY_LINELIST; s.topo = D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP; std::vector<V> v; for (int k = 0; k < 8; k++) v.push_back(px(k * 8 + 2.5f, 5.5f, uRED));
    for (auto x : {px(10, 20.5f, uGREEN), px(50, 20.5f, uGREEN), px(10.5f, 40.5f, uBLUE), px(40.5f, 40.5f, uBLUE), px(40.5f, 60.5f, uBLUE)}) v.push_back(x);
    auto vb = e.plain(v, D3D11_BIND_VERTEX_BUFFER), of = e.plain(std::vector<float>(26), D3D11_BIND_VERTEX_BUFFER);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.pc(c, {}); vbs(c, vb, of); e.bind(c, p); c->Draw(8, 0); e.bind(c, l); c->Draw(2, 8); e.bind(c, s); c->Draw(3, 10); };
    e.check = [=, &e] { auto q = e.px(i); int n = 0; for (int y = 0; y < 10; y++) for (int x = 0; x < 64; x++) { bool on = q[at(x, y)] == uRED; n += on; if (on) e.expect(y == 5 && x % 8 == 2, strf("stray point at (%d,%d)", x, y)); } e.eq(n, 8, "points"); for (int x = 12; x < 48; x++) e.close(q[at(x, 20)], {0, 255, 0, 255}, "line list"); for (int x = 12; x < 39; x++) e.close(q[at(x, 40)], {0, 0, 255, 255}, "strip, first line"); for (int y = 42; y < 59; y++) e.close(q[at(40, y)], {0, 0, 255, 255}, "strip, second line"); };
}, L10_0});
T.push_back({2, "viewport_scissor", "VIEWPORT AND SCISSOR", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("quad", "color"); e.raster(p, [](auto& d) { d.ScissorEnable = TRUE; });
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.bind(c, p); D3D11_VIEWPORT v{8, 8, 40, 40, 0, 1}; D3D11_RECT r{20, 0, 64, 30}; c->RSSetViewports(1, &v); c->RSSetScissorRects(1, &r); quad(e, c, rect(0, 0, 64, 64, GREEN)); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 20, 8, 48, 30) ? uGREEN : uBLACK; }, "overlap of viewport and scissor"); };
}, L10_0});
T.push_back({2, "culling", "CULLING AND WIREFRAME", {}, {}, [](Env& e) {
    auto i = e.target(); auto mk = [&](auto f) { auto p = e.pipe("vin", "vcol"); input(e, p); e.raster(p, f); return p; }; auto back = mk([](auto& d) { d.CullMode = D3D11_CULL_BACK; }), front = mk([](auto& d) { d.CullMode = D3D11_CULL_FRONT; }), wire = mk([](auto& d) { d.FillMode = D3D11_FILL_WIREFRAME; });
    std::vector<V> v = box(0, 0, 20, 20, uRED); for (auto& x : box(40, 0, 60, 20, uRED)) v.push_back(x); for (auto& x : {px(4, 30, uWHITE), px(60, 30, uWHITE), px(4, 60, uWHITE)}) v.push_back(x); auto vb = e.plain(v, D3D11_BIND_VERTEX_BUFFER), of = e.plain(std::vector<float>(30), D3D11_BIND_VERTEX_BUFFER);
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i); e.pc(c, {}); vbs(c, vb, of); e.bind(c, back); c->Draw(6, 0); e.bind(c, front); c->Draw(6, 6); e.bind(c, wire); c->Draw(3, 12); };   // clockwise is the front
    e.check = [=, &e] { auto q = e.px(i); int n = 0; for (uint32_t k = 0; k < 4096; k++) if (in(k, 0, 0, 20, 20)) e.close(q[k], {255, 0, 0, 255}, "front face"); else if (in(k, 40, 0, 60, 20)) e.close(q[k], {0, 0, 0, 255}, "culled face"); else n += q[k] == uWHITE; e.close(q[at(18, 40)], {0, 0, 0, 255}, "inside of the wireframe"); e.expect(n > 100 && n < 220, strf("wireframe has %d pixels, expected about 150", n)); };
}, L10_0});
T.push_back({2, "alpha_blending", "ALPHA BLENDING", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("quad", "color"); e.blend(p, [](auto& d) { auto& t = d.RenderTarget[0]; t.BlendEnable = TRUE; t.SrcBlend = D3D11_BLEND_SRC_ALPHA; t.DestBlend = D3D11_BLEND_INV_SRC_ALPHA; });
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i, BLUE); e.bind(c, p); quad(e, c, rect(8, 8, 40, 40, {1, 0, 0, .5f}, 0, sway(t))); quad(e, c, rect(24, 24, 56, 56, {0, 1, 0, .25f}, 0, -sway(t))); };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(12, 12)], {128, 0, 128, 128}, "one layer", 2); e.close(q[at(30, 30)], {96, 64, 96, 64}, "two layers", 2); e.close(q[at(2, 2)], {0, 0, 255, 255}, "background"); };
}, L10_0});
T.push_back({2, "blend_ops", "BLEND OPERATIONS", {}, {}, [](Env& e) {
    auto i = e.target(); std::vector<Pipe> ps; for (auto op : {D3D11_BLEND_OP_MIN, D3D11_BLEND_OP_MAX, D3D11_BLEND_OP_SUBTRACT, D3D11_BLEND_OP_REV_SUBTRACT}) { auto p = e.pipe("quad", "color"); e.blend(p, [&](auto& d) { auto& t = d.RenderTarget[0]; t.BlendEnable = TRUE; t.DestBlend = D3D11_BLEND_ONE; t.BlendOp = op; }); ps.push_back(p); }
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i, {.2f, .6f, .4f, 1}); for (int k = 0; k < 4; k++) { e.bind(c, ps[(size_t)k]); quad(e, c, rect(k * 16.f, 0, k * 16.f + 16, 64, {.6f, .2f, .4f, 1})); } };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(8, 8)], {51, 51, 102, 255}, "min", 1); e.close(q[at(24, 8)], {153, 153, 102, 255}, "max", 1); e.close(q[at(40, 8)], {102, 0, 0, 255}, "subtract", 1); e.close(q[at(56, 8)], {0, 102, 0, 255}, "reverse subtract", 1); };
}, L10_0});
T.push_back({2, "dual_source", "DUAL SOURCE BLENDING", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("quad", "dual"); e.blend(p, [](auto& d) { auto& t = d.RenderTarget[0]; t.BlendEnable = TRUE; t.DestBlend = D3D11_BLEND_SRC1_COLOR; });
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i, {.8f, .8f, .8f, 1}); e.bind(c, p); quad(e, c, rect(16, 16, 48, 48, {.2f, 0, 0, 1}, 0, sway(t))); }; e.check = [=, &e] { e.close(e.px(i)[at(32, 32)], {153, 0, 204, 255}, "second colour as factor", 2); };
}, L10_0});
T.push_back({2, "logic_op", "LOGIC OPERATIONS", {"logic_op"}, {}, [](Env& e) {
    ComPtr<ID3D11Device1> d1; HR(e.dx.dev.As(&d1)); D3D11_BLEND_DESC1 d{}; auto& t = d.RenderTarget[0]; t.LogicOpEnable = TRUE; t.LogicOp = D3D11_LOGIC_OP_XOR; t.SrcBlend = t.SrcBlendAlpha = D3D11_BLEND_ONE; t.DestBlend = t.DestBlendAlpha = D3D11_BLEND_ZERO; t.BlendOp = t.BlendOpAlpha = D3D11_BLEND_OP_ADD; t.RenderTargetWriteMask = 15; ComPtr<ID3D11BlendState1> bs; HR(d1->CreateBlendState1(&d, &bs));
    auto i = e.tex({.f = DXGI_FORMAT_R8G8B8A8_UINT}); auto pic = e.target(); auto p = e.pipe("quad", "uint"); auto x = p; HR(bs.As(&x.bs));
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i, {0, 0, 0, 0}); PC a = rect(0, 0, 40, 64), b = rect(24, 0, 64, 64); uint32_t u[4] = {0xf0, 0xff, 0x0f, 255}, w[4] = {0xff, 0xf0, 0x0f, 0}; std::memcpy(a.u, u, 16); std::memcpy(b.u, w, 16); e.bind(c, p); quad(e, c, a); e.bind(c, x); quad(e, c, b); c->CopyResource(pic.r.Get(), i.r.Get()); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { int x = k & 63; return x < 24 ? rgba(0xf0, 0xff, 0x0f, 255) : x < 40 ? rgba(0x0f, 0x0f, 0, 255) : rgba(0xff, 0xf0, 0x0f, 0); }, "XOR of two rectangles"); };
}});
T.push_back({2, "write_mask", "COLOUR WRITE MASK", {}, {}, [](Env& e) {
    auto i = e.target(); auto p = e.pipe("quad", "color"); e.blend(p, [](auto& d) { d.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_RED | D3D11_COLOR_WRITE_ENABLE_BLUE; });
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i, {0, .4f, 0, 1}); e.bind(c, p); quad(e, c, rect(0, 0, 32, 64, {1, 1, 1, 0}, 0, std::abs(sway(t)))); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 0, 0, 32, 64) ? rgba(255, 102, 255) : rgba(0, 102, 0); }, "masked channels"); };
}, L10_0});
T.push_back({2, "depth_test", "DEPTH TEST", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(); auto p = e.pipe("quad", "color"), g = p; e.depthState(p, [](auto&) {}); e.depthState(g, [](auto& d) { d.DepthFunc = D3D11_COMPARISON_GREATER; d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; });
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i, BLACK, &z); e.bind(c, p); quad(e, c, rect(0, 0, 40, 40, RED, .25f)); quad(e, c, rect(20, 20, 64, 64, GREEN, .5f)); e.bind(c, g); quad(e, c, rect(0, 0, 10, 64, BLUE, .75f)); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 0, 0, 10, 40) ? uBLUE : in(k, 0, 0, 40, 40) ? uRED : in(k, 20, 20, 64, 64) ? uGREEN : uBLACK; }, "visible surfaces"); auto d = e.px<float>(z); for (uint32_t k = 0; k < 4096; k++) { float w = in(k, 0, 0, 40, 40) ? .25f : in(k, 20, 20, 64, 64) ? .5f : 1; if (std::abs(d[k] - w) > 1e-6f) { e.expect(false, strf("depth %u is %g, expected %g", k, d[k], w)); break; } } };
}, L10_0});
T.push_back({2, "stencil", "STENCIL", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(DXGI_FORMAT_D24_UNORM_S8_UINT); auto w = e.pipe("quad", "color"), r = w; e.depthState(w, [](auto& d) { d.DepthEnable = FALSE; d.StencilEnable = TRUE; d.FrontFace.StencilPassOp = d.BackFace.StencilPassOp = D3D11_STENCIL_OP_INCR_SAT; }); e.depthState(r, [](auto& d) { d.DepthEnable = FALSE; d.StencilEnable = TRUE; d.FrontFace.StencilFunc = d.BackFace.StencilFunc = D3D11_COMPARISON_EQUAL; }); r.ref = 2;
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i, BLACK, &z); e.bind(c, w); quad(e, c, rect(0, 0, 40, 40, RED)); quad(e, c, rect(20, 20, 64, 64, RED)); e.bind(c, r); quad(e, c, rect(0, 0, 64, 64, GREEN)); };
    e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 20, 20, 40, 40) ? uGREEN : in(k, 0, 0, 40, 40) || in(k, 20, 20, 64, 64) ? uRED : uBLACK; }, "area where the stencil is 2"); };
}, L10_0});
T.push_back({2, "depth_bias", "DEPTH BIAS", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(); auto p = e.pipe("quad", "color"); e.depthState(p, [](auto&) {}); auto b = p; e.raster(b, [](auto& d) { d.DepthBias = -1000; });
    e.frame = [=, &e](Ctx c, float) { e.begin(c, i, BLACK, &z); e.bind(c, p); quad(e, c, rect(0, 0, 64, 64, RED, .5f)); quad(e, c, rect(0, 0, 32, 64, BLUE, .5f)); e.bind(c, b); quad(e, c, rect(32, 0, 64, 64, GREEN, .5f)); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return in(k, 0, 0, 32, 64) ? uRED : uGREEN; }, "surfaces at equal depth"); };
}, L10_0});
T.push_back({2, "depth_output", "DEPTH FROM THE PIXEL SHADER", {}, {}, [](Env& e) {
    auto i = e.target(), z = e.depth(); auto a = e.pipe("quad", "depthout"), p = e.pipe("quad", "color"); e.depthState(a, [](auto&) {}); e.depthState(p, [](auto&) {});
    e.frame = [=, &e](Ctx c, float t) { e.begin(c, i, BLACK, &z); e.bind(c, a); quad(e, c, rect(0, 0, 64, 64, BLUE)); e.bind(c, p); quad(e, c, rect(0, 0, 64, 64, GREEN, .5f + sway(t, .3f))); }; e.check = [=, &e] { e.grid(i, [](uint32_t k) { return (k & 63) < 32 ? uBLUE : uGREEN; }, "plane cut by a slope"); };
}, L10_0});
T.push_back({2, "render_targets", "MULTIPLE RENDER TARGETS", {}, {}, [](Env& e) {
    std::vector<Tex> i{e.target(), e.tex(), e.tex(), e.tex()}; auto p = e.pipe("quad", "mrt"); e.frame = [=, &e](Ctx c, float t) { ID3D11RenderTargetView* v[4]; for (int k = 0; k < 4; k++) { v[k] = i[(size_t)k].t.Get(); c->ClearRenderTargetView(v[k], BLACK.data()); } c->OMSetRenderTargets(4, v, nullptr); e.viewport(c, 64, 64); e.bind(c, p); quad(e, c, rect(0, 0, 32, 64, WHITE, 0, std::abs(sway(t)))); };
    e.check = [=, &e] { const uint32_t w[4] = {uRED, uGREEN, uBLUE, uWHITE}; for (int k = 0; k < 4; k++) e.grid(i[(size_t)k], [&](uint32_t n) { return in(n, 0, 0, 32, 64) ? w[k] : uBLACK; }, "target"); };
}, L10_0});
T.push_back({2, "msaa_resolve", "MULTISAMPLING AND RESOLVE", {}, {}, [](Env& e) {
    auto m = e.tex({.samples = 4, .bind = kRtv}); auto i = e.target(); auto p = e.pipe("quad", "color"); e.frame = [=, &e](Ctx c, float t) { e.begin(c, m); e.bind(c, p); quad(e, c, rect(10.5f, 0, 40, 64, WHITE, 0, sway(t))); c->ResolveSubresource(i.r.Get(), 0, m.r.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM); };
    e.check = [=, &e] { auto q = e.px(i); e.close(q[at(9, 30)], {0, 0, 0, 255}, "outside"); e.close(q[at(10, 30)], {128, 128, 128, 255}, "half covered pixel", 2); e.close(q[at(11, 30)], {255, 255, 255, 255}, "inside"); };
}, L10_1});
T.push_back({2, "sample_mask", "SAMPLE MASK", {}, {}, [](Env& e) {
    auto m = e.tex({.samples = 4, .bind = kRtv}); auto i = e.target(); auto p = e.pipe("quad", "color"); e.frame = [=, &e](Ctx c, float) { e.begin(c, m); for (int k = 0; k < 4; k++) { auto q = p; q.mask = (1u << (k + 1)) - 1; e.bind(c, q); quad(e, c, rect(k * 16.f, 0, k * 16.f + 16, 64, WHITE)); } c->ResolveSubresource(i.r.Get(), 0, m.r.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM); };
    e.check = [=, &e] { auto q = e.px(i); for (int k = 0; k < 4; k++) { int w = 255 * (k + 1) / 4; e.close(q[at(k * 16 + 8, 30)], {w, w, w, 255}, strf("%d of 4 samples", k + 1).c_str(), 2); } };
}, L10_1});
T.push_back({2, "alpha_to_coverage", "ALPHA TO COVERAGE", {}, {}, [](Env& e) {
    auto m = e.tex({.samples = 4, .bind = kRtv}); auto i = e.target(); auto p = e.pipe("quad", "color"); e.blend(p, [](auto& d) { d.AlphaToCoverageEnable = TRUE; }); e.frame = [=, &e](Ctx c, float) { e.begin(c, m); e.bind(c, p); for (int k = 0; k < 3; k++) quad(e, c, rect(k * 20.f, 0, k * 20.f + 20, 64, {1, 1, 1, k / 2.f})); c->ResolveSubresource(i.r.Get(), 0, m.r.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM); };
    e.check = [=, &e] { auto q = e.px(i); double sum = 0; for (int y = 16; y < 48; y++) for (int x = 24; x < 36; x++) sum += q[at(x, y)] & 255; sum /= 32 * 12; e.close(q[at(10, 30)], {0, 0, 0, 255}, "alpha 0"); e.expect(sum > 60 && sum < 195, strf("alpha 0.5 covers %.0f of 255, expected about 128", sum)); e.close(q[at(50, 30)], {255, 255, 255, 255}, "alpha 1"); };   // which samples are chosen is up to the driver
}, L10_1});
T.push_back({2, "sample_shading", "PER-SAMPLE SHADING", {}, {}, [](Env& e) {
    auto m = e.tex({.samples = 4, .bind = kRtv}); auto i = e.target(); auto p = e.pipe("quad", "sampleindex"); e.frame = [=, &e](Ctx c, float t) { e.begin(c, m); e.bind(c, p); quad(e, c, rect(8, 8, 56, 56, WHITE, 0, sway(t))); c->ResolveSubresource(i.r.Get(), 0, m.r.Get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM); };
    e.check = [=, &e] { e.close(e.px(i)[at(32, 32)], {64, 128, 0, 255}, "average of four samples", 2); };
}, L10_1});
}
}
