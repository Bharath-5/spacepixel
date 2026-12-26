// Mesh shaders and ray tracing. Shaders: hlsl6/mesh.hlsl and hlsl6/rays.hlsl.
#include "backend/d3d12/tests/common.h"
namespace d12 {
namespace {
// --- mesh shaders ---
template <D3D12_PIPELINE_STATE_SUBOBJECT_TYPE T, class V> struct alignas(void*) Part { D3D12_PIPELINE_STATE_SUBOBJECT_TYPE t = T; V v{}; };
Pso meshPipe(Env& e, const std::string& ms, const std::string& ps, const std::string& as = "") {
    struct {
        Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE, ID3D12RootSignature*> root; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_AS, D3D12_SHADER_BYTECODE> as; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_MS, D3D12_SHADER_BYTECODE> ms; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS, D3D12_SHADER_BYTECODE> ps;
        Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER, D3D12_RASTERIZER_DESC> raster; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND, D3D12_BLEND_DESC> blend; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL, D3D12_DEPTH_STENCIL_DESC> depth;
        Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS, D3D12_RT_FORMAT_ARRAY> rt; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_DESC, DXGI_SAMPLE_DESC> sample; Part<D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_MASK, UINT> mask;
    } s;
    Gp g; auto a = as.empty() ? std::vector<uint8_t>{} : e.dx.code(as + ".as"), m = e.dx.code(ms + ".ms"), p = e.dx.code(ps + ".ps");
    s.root.v = e.dx.root.Get(); s.as.v = {a.data(), a.size()}; s.ms.v = {m.data(), m.size()}; s.ps.v = {p.data(), p.size()}; s.raster.v = g.d.RasterizerState; s.blend.v = g.d.BlendState; s.depth.v = g.d.DepthStencilState; s.rt.v.NumRenderTargets = 1; s.rt.v.RTFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; s.sample.v = {1, 0}; s.mask.v = ~0u;
    ComPtr<ID3D12Device2> d; HR12(e.dev->QueryInterface(IID_PPV_ARGS(&d))); D3D12_PIPELINE_STATE_STREAM_DESC sd{sizeof s, &s}; Pso r; HR12(d->CreatePipelineState(&sd, IID_PPV_ARGS(&r))); return r;
}
constexpr uint32_t paint(uint32_t i) { return rgba((int)(i & 63) / 8 * 32, (int)(i >> 6) / 8 * 32, 255); }
constexpr bool even(uint32_t i) { return !(((i & 63) / 8 ^ (i >> 6) / 8) & 1); }
void meshTest(Env& e, const Pso& p, UINT groups, const std::function<uint32_t(uint32_t)>& want, const char* what) {
    auto i = e.target(); e.frame = [=, &e](Cmd& c, float) { ComPtr<ID3D12GraphicsCommandList6> l; HR12(c->QueryInterface(IID_PPV_ARGS(&l))); e.begin(c, i); e.bind(c, p); e.pc(c, {}); l->DispatchMesh(groups, 1, 1); }; e.check = [=, &e] { e.grid(i, want, what); };
}
// --- ray tracing ---
constexpr auto kAs = D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE;
using Inputs = D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS; using BuildFlags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAGS;
Buf memory(Env& e, UINT64 size, State s) { Buf b; (Res&)b = e.resource(Env::bufDesc(size, kUav), D3D12_HEAP_TYPE_DEFAULT, s); b.size = (UINT)size; return b; }
D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO sizes(Env& e, const Inputs& in) { ComPtr<ID3D12Device5> d; HR12(e.dev->QueryInterface(IID_PPV_ARGS(&d))); D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO i{}; d->GetRaytracingAccelerationStructurePrebuildInfo(&in, &i); e.expect(i.ResultDataMaxSizeInBytes > 0, "the driver needs no memory for an acceleration structure"); return i; }
ComPtr<ID3D12GraphicsCommandList4> list4(Cmd& c) { ComPtr<ID3D12GraphicsCommandList4> l; HR12(c->QueryInterface(IID_PPV_ARGS(&l))); return l; }
void build(Cmd& c, const Inputs& in, const Buf& to, const Buf& scratch, bool update = false) {
    D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC d{}; d.DestAccelerationStructureData = to.va(); d.Inputs = in; d.ScratchAccelerationStructureData = scratch.va(); if (update) { d.SourceAccelerationStructureData = to.va(); d.Inputs.Flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE; }
    list4(c)->BuildRaytracingAccelerationStructure(&d, 0, nullptr); D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; c->ResourceBarrier(1, &b);   // for every resource, the scratch memory included
}
// The unit square: as two triangles, or as a box that a shader gives its shape.
struct Shape { Buf mem; };
Shape shape(Env& e, bool boxes, bool compact = false) {
    const float tri[18] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 1, 1, 0, 0, 1, 0}; const D3D12_RAYTRACING_AABB box{0, 0, 0, 1, 1, 1}; auto src = boxes ? e.host(sizeof box, &box) : e.host(sizeof tri, tri);
    D3D12_RAYTRACING_GEOMETRY_DESC g{}; if (boxes) { g.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_PROCEDURAL_PRIMITIVE_AABBS; g.AABBs = {1, {src.va(), sizeof box}}; } else { g.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES; g.Triangles.VertexFormat = DXGI_FORMAT_R32G32B32_FLOAT; g.Triangles.VertexCount = 6; g.Triangles.VertexBuffer = {src.va(), 12}; }
    Inputs in{}; in.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL; in.Flags = compact ? D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_COMPACTION : D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_NONE; in.NumDescs = 1; in.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY; in.pGeometryDescs = &g;
    auto z = sizes(e, in); auto mem = memory(e, z.ResultDataMaxSizeInBytes, kAs), tmp = memory(e, z.ScratchDataSizeInBytes, kCommon); e.run([&](Cmd& c) { build(c, in, mem, tmp); }); if (!compact) return {mem};
    // Ask for the size it really needs, and move it into memory of that size.
    auto info = memory(e, 8, kCommon); e.run([&](Cmd& c) { c.to(info, kUavState); D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_DESC d{info.va(), D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_COMPACTED_SIZE}; auto at = mem.va(); list4(c)->EmitRaytracingAccelerationStructurePostbuildInfo(&d, 1, &at); });
    UINT64 n = e.data<uint64_t>(info)[0]; if (!n || n > z.ResultDataMaxSizeInBytes) throw std::runtime_error(strf("compacted size is %llu, but %llu bytes were enough for the original", (unsigned long long)n, (unsigned long long)z.ResultDataMaxSizeInBytes));
    auto small = memory(e, n, kAs); e.run([&](Cmd& c) { list4(c)->CopyRaytracingAccelerationStructure(small.va(), mem.va(), D3D12_RAYTRACING_ACCELERATION_STRUCTURE_COPY_MODE_COMPACT); }); return {small};
}
// 32 instances on every other tile of 8 x 8 pixels. Instance k lies at depth k.
constexpr uint32_t tileOf(uint32_t k) { uint32_t y = k / 4; return y * 8 + k % 4 * 2 + (y & 1); }
struct Scene { Buf mem, tmp, inst; Inputs in{}; Set set; };
Buf instances(Env& e, const Shape& s, float dx = 0) {
    std::vector<D3D12_RAYTRACING_INSTANCE_DESC> v(32); for (uint32_t k = 0; k < 32; k++) { auto& d = v[k]; uint32_t t = tileOf(k); const float m[3][4] = {{8, 0, 0, (float)(t & 7) * 8 + dx}, {0, 8, 0, (float)(t >> 3) * 8}, {0, 0, 1, (float)k}}; std::memcpy(d.Transform, m, sizeof m); d.InstanceID = k; d.InstanceMask = k & 1 ? 2 : 1; d.AccelerationStructure = s.mem.va(); }
    return e.host((UINT)(v.size() * sizeof v[0]), v.data());
}
Scene scene(Env& e, const Shape& s, const Buf& out, BuildFlags f = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_NONE, float dx = 0) {
    Scene r; r.inst = instances(e, s, dx); r.in.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL; r.in.Flags = f; r.in.NumDescs = 32; r.in.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY; r.in.InstanceDescs = r.inst.va();
    auto z = sizes(e, r.in); r.mem = memory(e, z.ResultDataMaxSizeInBytes, kAs); r.tmp = memory(e, std::max(z.ScratchDataSizeInBytes, z.UpdateScratchDataSizeInBytes), kCommon); e.run([&](Cmd& c) { build(c, r.in, r.mem, r.tmp); });
    r.set = e.set({.uav = {out}}); D3D12_SHADER_RESOURCE_VIEW_DESC d{}; d.ViewDimension = D3D12_SRV_DIMENSION_RAYTRACING_ACCELERATION_STRUCTURE; d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; d.RaytracingAccelerationStructure.Location = r.mem.va(); e.srv(r.set, 0, nullptr, &d); return r;
}
// What the ray of pixel i hits: rays pass at .4 of a pixel, clear of the diagonal between the two triangles.
uint32_t hits(uint32_t i, uint32_t mask, uint32_t miss, const std::function<bool(float, float)>& in = {}, bool boxes = false) {
    uint32_t x = i & 63, y = i >> 6, tx = x / 8, ty = y / 8; if ((tx ^ ty) & 1) return miss; uint32_t k = ty * 4 + tx / 2; if (!((k & 1 ? 2 : 1) & mask)) return miss;
    float fx = ((float)(x & 7) + .4f) / 8, fy = ((float)(y & 7) + .4f) / 8; if (in && !in(fx - .5f, fy - .5f)) return miss; return 0xff000000u | k | (!boxes && fx + fy > 1 ? 1u : 0u) << 8 | (k + (boxes ? 2 : 1)) << 16;
}
void trace(Env& e, const char* shader, const Shape& s, const Scene& w, const Buf& o, uint32_t mask, const std::function<uint32_t(uint32_t)>& want, const char* what) {
    auto p = e.cs(shader); e.frame = [=, &e](Cmd& c, float) { (void)s; c.to(o, kUavState); PC k; k.a = mask; e.go(c, p, w.set, 8, 8, 1, k); }; e.check = [=, &e] { e.grid(o, want, what); };
}
}
D12_SUITE(8) {
T.push_back({8, "mesh_shader", "MESH SHADER", {"sm:6.5", "mesh"}, {}, [](Env& e) { meshTest(e, meshPipe(e, "mesh_tiles", "tile"), 64, paint, "one tile from each group"); }});
T.push_back({8, "mesh_primitives", "PRIMITIVE ATTRIBUTES AND CULLING", {"sm:6.5", "mesh"}, {}, [](Env& e) { meshTest(e, meshPipe(e, "mesh_cull", "mesh_cull"), 2, [](uint32_t i) { return even(i) ? paint(i) : uBLACK; }, "colour of each primitive, every other tile culled"); }});
T.push_back({8, "amplification", "AMPLIFICATION SHADER", {"sm:6.5", "mesh"}, {}, [](Env& e) { meshTest(e, meshPipe(e, "amplify", "tile", "amplify"), 4, [](uint32_t i) { return even(i) ? paint(i) : uBLACK; }, "tiles that the first shader passed on"); }});
T.push_back({8, "ray_query", "RAY QUERIES", {"sm:6.5", "rays:11"}, {}, [](Env& e) { auto o = e.out(); auto s = shape(e, false); trace(e, "ray_query", s, scene(e, s, o), o, 255, [](uint32_t i) { return hits(i, 255, 0); }, "instance, triangle and distance"); }});
T.push_back({8, "ray_masks", "RAY INSTANCE MASKS", {"sm:6.5", "rays:11"}, {}, [](Env& e) { auto o = e.out(); auto s = shape(e, false); trace(e, "ray_query", s, scene(e, s, o), o, 2, [](uint32_t i) { return hits(i, 2, 0); }, "only instances with mask bit 1"); }});
T.push_back({8, "ray_boxes", "RAYS AND PROCEDURAL SHAPES", {"sm:6.5", "rays:11"}, {}, [](Env& e) { auto o = e.out(); auto s = shape(e, true); trace(e, "ray_boxes", s, scene(e, s, o), o, 255, [](uint32_t i) { return hits(i, 255, 0, [](float x, float y) { return x * x + y * y < .16f; }, true); }, "discs inside the boxes"); }});
T.push_back({8, "ray_compaction", "COMPACTED ACCELERATION STRUCTURE", {"sm:6.5", "rays:11"}, {}, [](Env& e) { auto o = e.out(); auto s = shape(e, false, true); trace(e, "ray_query", s, scene(e, s, o), o, 255, [](uint32_t i) { return hits(i, 255, 0); }, "hits in the compacted copy"); }});
T.push_back({8, "ray_update", "UPDATED ACCELERATION STRUCTURE", {"sm:6.5", "rays:11"}, {}, [](Env& e) {   // built one tile too far to the right, and moved into place by every frame
    auto o = e.out(); auto s = shape(e, false); auto w = scene(e, s, o, D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE, 8); auto right = instances(e, s); auto p = e.cs("ray_query");
    e.frame = [=, &e](Cmd& c, float) { (void)s; auto in = w.in; in.InstanceDescs = right.va(); build(c, in, w.mem, w.tmp, true); c.to(o, kUavState); PC k; k.a = 255; e.go(c, p, w.set, 8, 8, 1, k); }; e.check = [=, &e] { e.grid(o, [](uint32_t i) { return hits(i, 255, 0); }, "instances moved into place"); };
}});
T.push_back({8, "ray_pipeline", "RAY TRACING PIPELINE", {"sm:6.3", "rays:10"}, {}, [](Env& e) {
    auto o = e.out(); auto s = shape(e, false); auto w = scene(e, s, o); auto code = e.dx.code("rays.lib"); D3D12_DXIL_LIBRARY_DESC lib{{code.data(), code.size()}, 0, nullptr}; D3D12_HIT_GROUP_DESC hit{L"hits", D3D12_HIT_GROUP_TYPE_TRIANGLES, L"any", L"nearest", nullptr};
    D3D12_RAYTRACING_SHADER_CONFIG sc{4, 8}; D3D12_RAYTRACING_PIPELINE_CONFIG pc{1}; D3D12_GLOBAL_ROOT_SIGNATURE rs{e.dx.root.Get()}; const D3D12_STATE_SUBOBJECT sub[5] = {{D3D12_STATE_SUBOBJECT_TYPE_DXIL_LIBRARY, &lib}, {D3D12_STATE_SUBOBJECT_TYPE_HIT_GROUP, &hit}, {D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_SHADER_CONFIG, &sc}, {D3D12_STATE_SUBOBJECT_TYPE_RAYTRACING_PIPELINE_CONFIG, &pc}, {D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE, &rs}};
    ComPtr<ID3D12Device5> d; HR12(e.dev->QueryInterface(IID_PPV_ARGS(&d))); D3D12_STATE_OBJECT_DESC od{D3D12_STATE_OBJECT_TYPE_RAYTRACING_PIPELINE, 5, sub}; ComPtr<ID3D12StateObject> so; HR12(d->CreateStateObject(&od, IID_PPV_ARGS(&so))); ComPtr<ID3D12StateObjectProperties> props; HR12(so.As(&props));
    std::vector<uint8_t> t(192); int at = 0; for (auto* n : {L"raygen", L"miss", L"hits"}) { auto id = props->GetShaderIdentifier(n); if (!id) throw std::runtime_error("a shader of the pipeline has no identifier"); std::memcpy(&t[(size_t)at++ * 64], id, D3D12_SHADER_IDENTIFIER_SIZE_IN_BYTES); } auto table = e.host(192, t.data());
    e.frame = [=, &e](Cmd& c, float) {
        (void)s; auto l = list4(c); c.to(o, kUavState); e.heaps(c); c->SetComputeRootSignature(e.dx.root.Get()); c->SetComputeRootDescriptorTable(1, w.set.v); c->SetComputeRootDescriptorTable(2, w.set.s); l->SetPipelineState1(so.Get());
        D3D12_DISPATCH_RAYS_DESC r{}; auto a = table.va(); r.RayGenerationShaderRecord = {a, 32}; r.MissShaderTable = {a + 64, 32, 32}; r.HitGroupTable = {a + 128, 32, 32}; r.Width = r.Height = 64; r.Depth = 1; l->DispatchRays(&r);
    };
    e.check = [=, &e] { e.grid(o, [](uint32_t i) { return hits(i, 255, uGREEN, [](float x, float y) { return x * x + y * y >= .04f; }); }, "nearest hit, any hit and miss shaders"); };
}});
}
}
