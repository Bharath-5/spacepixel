//@ pat.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = pat(i.x, A); }
//@ raw.cs
ByteAddressBuffer a : register(t0); RWByteAddressBuffer o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { if (i.x & 1) return; uint2 v = a.Load2(i.x * 4); o.Store2(i.x * 4, v.yx); }
//@ typed.cs
Buffer<float4> a : register(t0); RWBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = pack(a[i.x]); }
//@ cbuf.cs
cbuffer C : register(b1) { float a; float3 b; float2 c; float2 d[2]; }; cbuffer D : register(b2) { uint4 e; };
RWStructuredBuffer<uint> o : register(u0);
[numthreads(1, 1, 1)] void main() { o[0] = asuint(a); o[1] = asuint(b.x); o[2] = asuint(b.z); o[3] = asuint(c.y); o[4] = asuint(d[0].x); o[5] = asuint(d[1].y); o[6] = e.x; o[7] = e.w; }
//@ cbquarter.cs
cbuffer C : register(b1) { uint4 v; }; RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[v.x * 1024 + i.x] = v.y; }
//@ texload.cs
Texture2D t : register(t0); RWStructuredBuffer<uint> o : register(u0); [numthreads(8, 8, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.y * 64 + i.x] = pack(t.Load(int3(i.xy >> A, A))); }

//@ quad.vs
void main(uint id : SV_VertexID, out float2 uv : UV, out float4 p : SV_Position) {
  static const float2 k[6] = {float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 0), float2(1, 1), float2(0, 1)};
  uv = k[id]; float2 q = lerp(P.xy, P.zw, uv); q.x += X; p = float4(q.x / 32 - 1, 1 - q.y / 32, Y, 1);
}
//@ color.ps
float4 main() : SV_Target { return V; }
//@ vin.vs
void main(float2 p : POS, float4 c : COLOR, float2 of : OFFSET, out float4 oc : COLOR, out float4 pos : SV_Position) { oc = c; pos = float4(p + of + float2(X, 0), 0, 1); }
//@ vcol.ps
float4 main(float4 c : COLOR) : SV_Target { return c; }
//@ mrt.ps
void main(out float4 a : SV_Target0, out float4 b : SV_Target1, out float4 c : SV_Target2, out float4 d : SV_Target3) { a = float4(1, 0, 0, 1); b = float4(0, 1, 0, 1); c = float4(0, 0, 1, 1); d = V; }
//@ dual.ps
void main(out float4 a : SV_Target0, out float4 b : SV_Target1) { a = V; b = float4(.5, 0, 1, 1); }
//@ uint.ps
uint4 main() : SV_Target { return U; }
//@ sampleindex.ps
float4 main(uint s : SV_SampleIndex) : SV_Target { return float4(s == 1, s >= 2, s == 9, 1); }
//@ depthout.ps
float4 main(float2 uv : UV, out float d : SV_Depth) : SV_Target { d = uv.x; return V; }

//@ tex.ps
Texture2D t : register(t0); SamplerState s : register(s0); float4 main(float2 uv : UV) : SV_Target { return t.Sample(s, uv * V.xy + V.zw); }
//@ texlod.ps
Texture2D t : register(t0); SamplerState s : register(s0); float4 main(float2 uv : UV) : SV_Target { return t.SampleLevel(s, uv, V.x); }
//@ texarr.ps
Texture2DArray t : register(t0); SamplerState s : register(s0); float4 main(float2 uv : UV) : SV_Target { return t.Sample(s, float3(uv, A)); }
//@ tex1d.ps
Texture1D t : register(t0); SamplerState s : register(s0); float4 main(float2 uv : UV) : SV_Target { return t.Sample(s, uv.x); }
//@ cubemap.cs
TextureCube t : register(t0); SamplerState s : register(s0); RWStructuredBuffer<uint> o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { static const float3 d[6] = {float3(1, .2, .3), float3(-1, .2, .3), float3(.2, 1, .3), float3(.2, -1, .3), float3(.2, .3, 1), float3(.2, .3, -1)}; o[i.x] = pack(t.SampleLevel(s, d[(i.x >> 6) % 6], 0)); }
//@ cubearr.cs
TextureCubeArray t : register(t0); SamplerState s : register(s0); RWStructuredBuffer<uint> o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { static const float3 d[6] = {float3(1, .2, .3), float3(-1, .2, .3), float3(.2, 1, .3), float3(.2, -1, .3), float3(.2, .3, 1), float3(.2, .3, -1)}; uint k = (i.x >> 6) % 12; o[i.x] = pack(t.SampleLevel(s, float4(d[k % 6], k / 6), 0)); }
//@ write3d.cs
RWTexture3D<unorm float4> o : register(u0); [numthreads(4, 4, 4)] void main(uint3 i : SV_DispatchThreadID) { o[i] = float4(i * 17 / 255., 1); }
//@ read3d.cs
Texture3D t : register(t0); SamplerState s : register(s0); RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { uint3 c = uint3(i.x & 15, i.x >> 4 & 15, i.x >> 8); o[i.x] = pack(t.SampleLevel(s, (c + .5) / 16, 0)); }
//@ gather.cs
Texture2D t : register(t0); SamplerState s : register(s0); RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = pack(t.Gather(s, float2(.5, .5))); }
//@ compare.ps
Texture2D t : register(t0); SamplerComparisonState s : register(s0); float4 main(float2 uv : UV) : SV_Target { float c = t.SampleCmpLevelZero(s, uv, .5); return float4(c, 1 - c, 0, 1); }
//@ rwtex.cs
RWTexture2D<uint> o : register(u0); [numthreads(8, 8, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.xy] = o[i.xy] + pat(i.y * 64 + i.x, 0); }
//@ ms.ps
Texture2DMS<float4> t : register(t0); float4 main(float2 uv : UV, float4 p : SV_Position) : SV_Target { int2 c = (int2)p.xy; return float4(t.Load(c, 0).r, t.Load(c, 1).r, t.Load(c, 2).r, 1); }

//@ ids.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(8, 8, 1)] void main(uint3 i : SV_DispatchThreadID, uint3 g : SV_GroupID, uint3 l : SV_GroupThreadID, uint n : SV_GroupIndex) { o[i.y * 64 + i.x] = g.x | g.y << 4 | l.x << 8 | l.y << 12 | n << 16; }
//@ shared.cs
RWStructuredBuffer<uint> o : register(u0); groupshared uint m[64];
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID, uint l : SV_GroupIndex) { m[l] = pat(i.x, 0); GroupMemoryBarrierWithGroupSync(); o[i.x] = m[63 - l]; }
//@ atomics.cs
RWStructuredBuffer<uint> o : register(u0); RWStructuredBuffer<uint> seen : register(u1);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { uint v; InterlockedAdd(o[0], 1, v); seen[v] = 0xffffffff; InterlockedMax(o[1], i.x); InterlockedMin(o[2], i.x + 5); InterlockedOr(o[3], 1u << (i.x & 31)); InterlockedXor(o[4], i.x * 2654435761u); InterlockedAnd(o[5], ~(1u << (i.x & 15))); InterlockedCompareExchange(o[6], 7, 9, v); }
//@ append.cs
AppendStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { if ((i.x & 3) == 0) o.Append(i.x); }
//@ consume.cs
ConsumeStructuredBuffer<uint> a : register(u0); RWStructuredBuffer<uint> o : register(u1); [numthreads(64, 1, 1)] void main() { uint v = a.Consume(); o[v] = 0xffffffff; }
//@ counter.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main() { uint k = o.IncrementCounter(); o[k] = pat(k, 0); }
//@ intmath.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { uint x = i.x * 2654435761u, d = i.x % 97 + 1; int s = (int)x; o[i.x] = (x / d) ^ (x % d) * 31 ^ (uint)(s >> 5) ^ (x << (i.x & 31)); }
//@ bits.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { uint x = i.x * 2654435761u + 1; o[i.x] = countbits(x) | firstbithigh(x) << 8 | firstbitlow(x) << 16; }
//@ reverse.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = reversebits(i.x * 2654435761u); }
//@ half.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = f32tof16(f16tof32(i.x * 7)); }
//@ math.cs
RWStructuredBuffer<float> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { float x = .01 + (i.x >> 3) * .01; uint k = i.x & 7; o[i.x] = k == 0 ? sqrt(x) : k == 1 ? rsqrt(x) : k == 2 ? exp2(x) : k == 3 ? log2(x) : k == 4 ? sin(x) : k == 5 ? cos(x) : k == 6 ? mad(x, 3, -1) : x / 7; }
//@ double.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { precise double d = asdouble(i.x, 0x3ff00000u); d = d * d; d = d - 1; uint lo, hi; asuint(d, lo, hi); o[i.x] = lo ^ hi; }
//@ point.vs
void main(uint id : SV_VertexID, out float4 p : POINT) { p = float4((id & 1) * 32 + X, (id >> 1) * 32, id, 1); }
//@ expand.gs
struct I { float4 p : POINT; }; struct O { float4 c : COLOR; float4 p : SV_Position; };
[maxvertexcount(4)] void main(point I v[1], inout TriangleStream<O> s) { O o; uint n = (uint)v[0].p.z + 1; o.c = float4(n & 1, n >> 1 & 1, n >> 2 & 1, 1); for (uint k = 0; k < 4; k++) { float2 q = v[0].p.xy + float2(k & 1, k >> 1) * 24; o.p = float4(q.x / 32 - 1, 1 - q.y / 32, 0, 1); s.Append(o); } s.RestartStrip(); }
//@ layers.gs
struct O { float4 c : COLOR; float4 p : SV_Position; uint l : SV_RenderTargetArrayIndex; };
[maxvertexcount(12)] void main(point float4 v[1] : POINT, inout TriangleStream<O> s) { for (uint n = 0; n < 4; n++) { O o; o.l = n; o.c = float4(n * 60 / 255., 1 - n * 60 / 255., 1, 1); for (uint k = 0; k < 3; k++) { o.p = float4(k == 1 ? 3 : -1, k == 2 ? -3 : 1, 0, 1); s.Append(o); } s.RestartStrip(); } }
//@ layer.vs
void main(uint id : SV_VertexID, uint n : SV_InstanceID, out float4 c : COLOR, out float4 p : SV_Position, out uint l : SV_RenderTargetArrayIndex) { l = n; c = float4(n * 60 / 255., 1 - n * 60 / 255., 1, 1); p = float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1); }
//@ stream.vs
void main(uint id : SV_VertexID, out float4 c : COLOR, out float4 p : SV_Position) { c = float4(id == 0, id == 1, id == 2, 1); p = float4(id == 1 ? 3 : -1, id == 2 ? -3 : 1, 0, 1); }
//@ stream.gs
struct O { float4 c : COLOR; float4 p : SV_Position; }; [maxvertexcount(3)] void main(triangle O v[3], inout TriangleStream<O> s) { for (uint k = 0; k < 3; k++) s.Append(v[k]); }
//@ patch.vs
void main(uint id : SV_VertexID, out float4 p : POS) { p = float4((id & 1) * 2. - 1, 1 - (id >> 1) * 2., 0, 1); }
//@ quads.hs
struct V4 { float4 p : POS; }; struct F { float e[4] : SV_TessFactor; float i[2] : SV_InsideTessFactor; };
F fac(InputPatch<V4, 4> p) { F f; f.e[0] = 5; f.e[1] = 3; f.e[2] = 7; f.e[3] = 4; f.i[0] = 6; f.i[1] = 3; return f; }
[domain("quad")] [partitioning("integer")] [outputtopology("triangle_cw")] [outputcontrolpoints(4)] [patchconstantfunc("fac")] V4 main(InputPatch<V4, 4> p, uint i : SV_OutputControlPointID) { return p[i]; }
//@ quads.ds
struct V4 { float4 p : POS; }; struct F { float e[4] : SV_TessFactor; float i[2] : SV_InsideTessFactor; };
[domain("quad")] void main(F f, float2 d : SV_DomainLocation, const OutputPatch<V4, 4> p, out float4 c : COLOR, out float4 o : SV_Position) { o = lerp(lerp(p[0].p, p[1].p, d.x), lerp(p[2].p, p[3].p, d.x), d.y); c = float4(d, 0, 1); }
//@ tris.hs
struct V4 { float4 p : POS; }; struct F { float e[3] : SV_TessFactor; float i : SV_InsideTessFactor; };
F fac(InputPatch<V4, 3> p) { F f; f.e[0] = f.e[1] = f.e[2] = 4; f.i = 4; return f; }
[domain("tri")] [partitioning("integer")] [outputtopology("triangle_cw")] [outputcontrolpoints(3)] [patchconstantfunc("fac")] V4 main(InputPatch<V4, 3> p, uint i : SV_OutputControlPointID) { return p[i]; }
//@ tris.ds
struct V4 { float4 p : POS; }; struct F { float e[3] : SV_TessFactor; float i : SV_InsideTessFactor; };
[domain("tri")] void main(F f, float3 b : SV_DomainLocation, const OutputPatch<V4, 3> p, out float4 c : COLOR, out float4 o : SV_Position) { o = p[0].p * b.x + p[1].p * b.y + p[2].p * b.z; c = float4(b, 1); }
//@ bars.vs
Texture2D t : register(t0); SamplerState s : register(s0);
void main(uint id : SV_VertexID, uint n : SV_InstanceID, out float4 c : COLOR, out float4 p : SV_Position) {
  static const float2 k[6] = {float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 0), float2(1, 1), float2(0, 1)};
  float h = round(t.SampleLevel(s, float2((n + .5) / 8 + 1, .5), 0).x * 255); float2 q = float2((n + k[id].x) * 8, 64 - k[id].y * h); c = float4(0, 1, 0, 1); p = float4(q.x / 32 - 1, 1 - q.y / 32, 0, 1);
}
//@ gstex.gs
Texture2D t : register(t0); SamplerState s : register(s0); struct O { float4 c : COLOR; float4 p : SV_Position; };
[maxvertexcount(4)] void main(point float4 v[1] : POINT, inout TriangleStream<O> o) {
  uint n = (uint)v[0].z; float2 a = float2(n % 4, n / 4); float4 x = t.SampleLevel(s, (a + .5) / 4 + 1, 0); float size = round(x.w * 255); O r; r.c = float4(x.xyz, 1);
  for (uint k = 0; k < 4; k++) { float2 q = a * 16 + float2(k & 1, k >> 1) * size; r.p = float4(q.x / 32 - 1, 1 - q.y / 32, 0, 1); o.Append(r); }
}
//@ tesstex.hs
Texture2D t : register(t0); SamplerState s : register(s0);
struct V4 { float4 p : POS; }; struct F { float e[4] : SV_TessFactor; float i[2] : SV_InsideTessFactor; float4 c : TINT; };
F fac(InputPatch<V4, 4> p) { F f; float n = round(t.SampleLevel(s, float2(1.25, .5), 0).x * 255); f.e[0] = n; f.e[1] = n; f.e[2] = n; f.e[3] = n; f.i[0] = n; f.i[1] = n; f.c = t.SampleLevel(s, float2(1.75, .5), 0); return f; }
[domain("quad")] [partitioning("integer")] [outputtopology("triangle_cw")] [outputcontrolpoints(4)] [patchconstantfunc("fac")] V4 main(InputPatch<V4, 4> p, uint i : SV_OutputControlPointID) { return p[i]; }
//@ tesstex.ds
Texture2D t : register(t0); SamplerState s : register(s0);
struct V4 { float4 p : POS; }; struct F { float e[4] : SV_TessFactor; float i[2] : SV_InsideTessFactor; float4 c : TINT; };
[domain("quad")] void main(F f, float2 d : SV_DomainLocation, const OutputPatch<V4, 4> p, out float4 c : COLOR, out float4 o : SV_Position) { float h = round(t.SampleLevel(s, float2((d.x * 4 + .5) / 5 + 1, .5), 0).x * 255); c = f.c; o = float4(lerp(p[0].p.x, p[1].p.x, d.x), d.y * h / 32 - 1, 0, 1); }
//@ stages.vs
cbuffer K : register(b1) { float4 k; }; void main(uint id : SV_VertexID, out float4 p : POS, out float4 c : COL) { p = float4((id & 1) * 2. - 1, 1 - (id >> 1) * 2., 0, 1); c = float4(k.x, 0, 0, 0); }
//@ stages.hs
cbuffer K : register(b1) { float4 k; }; struct V4 { float4 p : POS; float4 c : COL; }; struct F { float e[4] : SV_TessFactor; float i[2] : SV_InsideTessFactor; float h : HULL; };
F fac(InputPatch<V4, 4> p) { F f; f.e[0] = 1; f.e[1] = 1; f.e[2] = 1; f.e[3] = 1; f.i[0] = 1; f.i[1] = 1; f.h = k.x; return f; }
[domain("quad")] [partitioning("integer")] [outputtopology("triangle_cw")] [outputcontrolpoints(4)] [patchconstantfunc("fac")] V4 main(InputPatch<V4, 4> p, uint i : SV_OutputControlPointID) { return p[i]; }
//@ stages.ds
cbuffer K : register(b1) { float4 k; }; struct V4 { float4 p : POS; float4 c : COL; }; struct F { float e[4] : SV_TessFactor; float i[2] : SV_InsideTessFactor; float h : HULL; };
[domain("quad")] void main(F f, float2 d : SV_DomainLocation, const OutputPatch<V4, 4> p, out float4 c : COL, out float4 o : SV_Position) { o = lerp(lerp(p[0].p, p[1].p, d.x), lerp(p[2].p, p[3].p, d.x), d.y); c = float4(p[0].c.x, f.h, k.x, 0); }
//@ stages.gs
cbuffer K : register(b1) { float4 k; }; struct O { float4 c : COL; float4 p : SV_Position; };
[maxvertexcount(3)] void main(triangle O v[3], inout TriangleStream<O> s) { for (uint n = 0; n < 3; n++) { O o; o.c = float4(v[n].c.xyz, k.x); o.p = v[n].p; s.Append(o); } }
//@ stages.ps
cbuffer K : register(b1) { float4 k; }; float4 main(float4 c : COL, float4 p : SV_Position) : SV_Target { return p.x < 32 ? float4(c.xyz, 1) : float4(c.w, k.x, 0, 1); }
//@ psuav.ps
RWStructuredBuffer<uint> o : register(u1); float4 main(float2 uv : UV, float4 p : SV_Position) : SV_Target { uint i = (uint)p.y * 64 + (uint)p.x; o[i] = pat(i, 0); return V; }
//@ early.ps
RWStructuredBuffer<uint> o : register(u1); [earlydepthstencil] float4 main() : SV_Target { InterlockedAdd(o[0], 1); return V; }
//@ deriv.ps
float4 main(float2 uv : UV) : SV_Target { return float4(ddx(uv.x) * 32, ddy(uv.y) * 16, fwidth(uv.x + uv.y) * 8, 1); }

//@ m3d.vs
cbuffer M : register(b1) { float4 vp[4]; float4 light[4]; };
void main(float3 p : POS, float3 m : NORMAL, out float3 n : NORMAL, out float3 w : WORLD, out float2 uv : UV, out float4 o : SV_Position) {
  float a = T * 1.2, c = cos(a), s = sin(a); float3 q = p * float3(V.w, X > 0 ? X : V.w, V.w); w = float3(c * q.x + s * q.z, q.y, -s * q.x + c * q.z) + V.xyz; n = float3(c * m.x + s * m.z, m.y, -s * m.x + c * m.z); uv = p.xz * .5 + .5;
  o = vp[0] * w.x + vp[1] * w.y + vp[2] * w.z + vp[3]; o.y = -o.y;
}
//@ m3dlight.vs
cbuffer M : register(b1) { float4 vp[4]; float4 light[4]; };
void main(float3 p : POS, float3 m : NORMAL, out float4 o : SV_Position) { float a = T * 1.2, c = cos(a), s = sin(a); float3 q = p * float3(V.w, X > 0 ? X : V.w, V.w), w = float3(c * q.x + s * q.z, q.y, -s * q.x + c * q.z) + V.xyz; o = light[0] * w.x + light[1] * w.y + light[2] * w.z + light[3]; }
//@ m3dnormal.ps
float4 main(float3 n : NORMAL) : SV_Target { return float4(normalize(n) * .5 + .5, 1); }
//@ m3duv.ps
float4 main(float3 n : NORMAL, float3 w : WORLD, float2 uv : UV) : SV_Target { return float4(uv, 0, 1); }
//@ m3dshadow.ps
cbuffer M : register(b1) { float4 vp[4]; float4 light[4]; }; Texture2D sm : register(t0); SamplerComparisonState s : register(s0);
float4 main(float3 n : NORMAL, float3 w : WORLD) : SV_Target { if (A != 0) return float4(0, 0, 1, 1); float4 l = light[0] * w.x + light[1] * w.y + light[2] * w.z + light[3]; float v = lerp(.2, .8, sm.SampleCmpLevelZero(s, float2(l.x * .5 + .5, .5 - l.y * .5), l.z - .01)); return float4(v, v, v, 1); }
//@ sky.ps
cbuffer M : register(b1) { float4 inv[4]; }; TextureCube t : register(t0); SamplerState s : register(s0);
float4 main(float2 uv : UV) : SV_Target { float2 q = uv * 2 - 1; float4 a = inv[0] * q.x + inv[1] * q.y + inv[2] + inv[3]; float3 d = a.xyz / a.w; float c = cos(T), n = sin(T); d = float3(c * d.x - n * d.z, d.y, n * d.x + c * d.z); return t.SampleLevel(s, d, 0); }

//@ st_hash.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { uint x = i.x * 2654435761u ^ U.x; for (uint r = 0; r < A; r++) { x = x * 1664525u + 1013904223u; x ^= x >> 13; } o[i.x] = x; }
//@ st_fill.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(256, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = i.x * A ^ U.x; }
//@ st_check.cs
RWStructuredBuffer<uint> o : register(u0); RWStructuredBuffer<uint> r : register(u1);
[numthreads(256, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { if (o[i.x] != (i.x * A ^ U.x)) { InterlockedAdd(r[0], 1u); InterlockedMin(r[1], i.x); } o[i.x] = i.x * A ^ U.y; }
//@ st_step.cs
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = o[i.x] * A + U.x; }
//@ st_cube.vs
float rnd(uint k) { k = (k ^ 61u) ^ (k >> 16); k *= 9u; k ^= k >> 4; k *= 0x27d4eb2du; k ^= k >> 15; return float(k & 0xffffu) / 65535.; }
void main(uint id : SV_VertexID, uint inst : SV_InstanceID, out float3 n : NORMAL, out float3 q : LOCAL, out nointerpolation uint who : ID, out float4 pos : SV_Position) {
  static const float2 c6[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};
  uint f = id / 6; float2 c = c6[id % 6]; float s = (f & 1) == 0 ? 1 : -1; float3 p, m; if (f < 2) { p = float3(s, c.x, c.y); m = float3(s, 0, 0); } else if (f < 4) { p = float3(c.y, s, c.x); m = float3(0, s, 0); } else { p = float3(c.x, c.y, s); m = float3(0, 0, s); }
  uint k = inst * 8u + A * 7919u; float a = rnd(k) * 6.28, b = rnd(k + 1u) * 6.28; float3 r0 = float3(cos(a), sin(a), 0), r1 = float3(-sin(a) * cos(b), cos(a) * cos(b), sin(b)), r2 = float3(sin(a) * sin(b), -cos(a) * sin(b), cos(b));
  float3 l = p * (.15 + .35 * rnd(k + 2u)), w = r0 * l.x + r1 * l.y + r2 * l.z + float3(rnd(k + 3u) * 12 - 6, rnd(k + 4u) * 12 - 6, -3 - rnd(k + 5u) * 17); n = r0 * m.x + r1 * m.y + r2 * m.z; q = w; who = inst; pos = float4(w.xy * 1.5, -w.z * 1.005 - .1005, -w.z);
}
//@ st_cube.ps
float4 main(float3 n : NORMAL, float3 q : LOCAL, nointerpolation uint id : ID) : SV_Target { float3 c = frac(float3(id * 7u % 31u, id * 3u % 17u, id * 5u % 23u) / float3(31, 17, 23)); float s = 0; for (int i = 1; i < 9; i++) s += sin(q.x * i * 3) * cos(q.y * i * 2) / i; return float4(c * (.3 + .7 * abs(dot(normalize(n), normalize(float3(.3, .8, .5))))) * (.8 + .2 * s), 1); }
