// Shader model 6. The text before the first section is added to every shader of this file.
static uint4 active;
bool on(uint l) { return active[l / 32] >> (l % 32) & 1; }          // whether lane l takes part; reading any other lane is undefined
uint mix(uint x) { return x * 2654435761u ^ x >> 7; }
//@ wave_lanes.cs 6_0
RWStructuredBuffer<uint> o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) {
  active = WaveActiveBallot(true); uint n = WaveGetLaneCount(), l = WaveGetLaneIndex(), c = WaveActiveCountBits(true), first = WaveReadLaneFirst(l);
  bool ok = l < n && c >= 1 && c <= n && on(l) && countbits(active.x) + countbits(active.y) + countbits(active.z) + countbits(active.w) == c;
  ok = ok && WaveIsFirstLane() == (l == first) && first == WaveActiveMin(l) && WaveReadLaneAt(i.x, first) == WaveReadLaneFirst(i.x);
  o[i.x] = ok ? pat(i.x, 0) : 1;
}
//@ wave_vote.cs 6_0
RWStructuredBuffer<uint> o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID, uint3 g : SV_GroupID) {
  bool one = WaveActiveCountBits(true) == 1, first = WaveIsFirstLane();
  bool ok = WaveActiveAllEqual(g.x) && WaveActiveAllEqual(i.x) == one && WaveActiveAnyTrue(first) && WaveActiveAllTrue(first) == one && !WaveActiveAnyTrue(i.x > 4095) && WaveActiveAllTrue(i.x < 4096);
  o[i.x] = ok ? pat(i.x, 0) : 1;
}
//@ wave_arithmetic.cs 6_0
RWStructuredBuffer<uint> o : register(u0); groupshared uint total;
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID, uint g : SV_GroupIndex) {
  if (g == 0) total = 0;
  GroupMemoryBarrierWithGroupSync();
  uint v = mix(i.x); bool ok = true;
  if (i.x % 3) {   // some lanes of each wave do not take part
    active = WaveActiveBallot(true); uint s = 0, p = 1, lo = ~0u, hi = 0, a = ~0u, r = 0, x = 0;
    for (uint l = 0; l < WaveGetLaneCount(); l++) if (on(l)) { uint q = WaveReadLaneAt(v, l); s += q; p *= q; lo = min(lo, q); hi = max(hi, q); a &= q; r |= q; x ^= q; }
    uint sum = WaveActiveSum(v); ok = sum == s && WaveActiveProduct(v) == p && WaveActiveMin(v) == lo && WaveActiveMax(v) == hi && WaveActiveBitAnd(v) == a && WaveActiveBitOr(v) == r && WaveActiveBitXor(v) == x;
    if (WaveIsFirstLane()) InterlockedAdd(total, sum);
  }
  GroupMemoryBarrierWithGroupSync();
  o[i.x] = ok ? total : 1;
}
//@ wave_prefix.cs 6_0
RWStructuredBuffer<uint> o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) {
  uint v = mix(i.x); bool ok = true;
  if (i.x % 5) {
    active = WaveActiveBallot(true); uint s = 0, p = 1, n = 0;
    for (uint l = 0; l < WaveGetLaneCount(); l++) if (on(l)) { uint q = WaveReadLaneAt(v, l); if (l < WaveGetLaneIndex()) { s += q; p *= q; n += q & 1; } }
    ok = WavePrefixSum(v) == s && WavePrefixProduct(v) == p && WavePrefixCountBits(v & 1) == n;
  }
  o[i.x] = ok ? pat(i.x, 0) : 1;
}
//@ wave_append.cs 6_0
RWStructuredBuffer<uint> o : register(u0); RWStructuredBuffer<uint> n : register(u1);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) {
  if (i.x & 1) return;
  uint count = WaveActiveCountBits(true), at = 0; if (WaveIsFirstLane()) InterlockedAdd(n[0], count, at);
  o[WaveReadLaneFirst(at) + WavePrefixCountBits(true)] = i.x;
}
//@ wave_match.cs 6_5
RWStructuredBuffer<uint> o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) {
  uint v = mix(i.x), key = v >> 9 & 3; active = WaveActiveBallot(true); uint4 m = WaveMatch(key); uint s = 0, n = 0; bool ok = true;
  for (uint l = 0; l < WaveGetLaneCount(); l++) if (on(l)) { bool same = WaveReadLaneAt(key, l) == key; ok = ok && same == (bool)(m[l / 32] >> (l % 32) & 1); uint q = WaveReadLaneAt(v, l); if (same && l < WaveGetLaneIndex()) { s += q; n += q & 1; } }
  o[i.x] = ok && WaveMultiPrefixSum(v, m) == s && WaveMultiPrefixCountBits((bool)(v & 1), m) == n ? pat(i.x, 0) : 1;
}
//@ wave_size4.cs 6_6
RWStructuredBuffer<uint> o : register(u0); [WaveSize(4)][numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = WaveGetLaneIndex() < 4 ? WaveGetLaneCount() : 0; }
//@ wave_size8.cs 6_6
RWStructuredBuffer<uint> o : register(u0); [WaveSize(8)][numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = WaveGetLaneIndex() < 8 ? WaveGetLaneCount() : 0; }
//@ wave_size16.cs 6_6
RWStructuredBuffer<uint> o : register(u0); [WaveSize(16)][numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = WaveGetLaneIndex() < 16 ? WaveGetLaneCount() : 0; }
//@ wave_size32.cs 6_6
RWStructuredBuffer<uint> o : register(u0); [WaveSize(32)][numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = WaveGetLaneIndex() < 32 ? WaveGetLaneCount() : 0; }
//@ wave_size64.cs 6_6
RWStructuredBuffer<uint> o : register(u0); [WaveSize(64)][numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = WaveGetLaneIndex() < 64 ? WaveGetLaneCount() : 0; }
//@ int64.cs 6_0
RWStructuredBuffer<uint> o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) {
  uint64_t a = (uint64_t)(i.x + 1) * 0x9E3779B97F4A7C15ull, r = a * a + (a >> 13) ^ (a << 7); r = r / (i.x + 3) + r % (i.x + 7); int64_t s = (int64_t)(r * a) >> 5; r ^= (uint64_t)s;
  o[i.x] = (uint)r ^ (uint)(r >> 32);
}
//@ native16.cs 6_2 16bit
RWStructuredBuffer<uint> o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) {
  uint16_t a = (uint16_t)(i.x * 40503u); a = a * a + (uint16_t)7; float16_t f = (float16_t)(i.x & 1023) + (float16_t)1024; f += (float16_t).25;   // too small to change a 16-bit number of this size
  o[i.x] = (uint)a | (uint)asuint16(f) << 16;
}
//@ packed_dot.cs 6_4
RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { uint a = mix(i.x), b = mix(i.x + 4096); o[i.x] = dot4add_u8packed(a, b, i.x) ^ (uint)dot4add_i8packed(a, b, -7) << 8; }
//@ pack_unpack.cs 6_6
RWStructuredBuffer<uint> o : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { uint x = mix(i.x); uint32_t4 u = unpack_u8u32((uint8_t4_packed)x); int32_t4 s = unpack_s8s32((int8_t4_packed)x); o[i.x] = (uint)pack_u8(u.wzyx) ^ (uint)pack_clamp_u8(s * 3) * 5 ^ (uint)pack_clamp_s8(s * 2) * 9; }
//@ atomic64_shared.cs 6_6
RWStructuredBuffer<uint> o : register(u0); groupshared uint64_t sum, top;
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID, uint g : SV_GroupIndex) {
  if (g == 0) { sum = 0; top = 0; }
  GroupMemoryBarrierWithGroupSync(); uint64_t v = (uint64_t)mix(i.x) << 20 | i.x; InterlockedAdd(sum, v); InterlockedMax(top, v); GroupMemoryBarrierWithGroupSync();
  o[i.x] = (uint)sum ^ (uint)(sum >> 32) * 3 ^ (uint)top * 5 ^ (uint)(top >> 32) * 7;
}
//@ atomic64_buffer.cs 6_6
RWStructuredBuffer<uint64_t> b : register(u0);
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { uint64_t v = (uint64_t)mix(i.x) << 20 | i.x; uint k = i.x & 15; InterlockedAdd(b[k * 3], v); InterlockedMax(b[k * 3 + 1], v); InterlockedXor(b[k * 3 + 2], v); }
//@ compute_derivatives.cs 6_6
RWStructuredBuffer<uint> o : register(u0);
[numthreads(8, 8, 1)] void main(uint3 i : SV_DispatchThreadID) { float2 q = i.xy; o[i.y * 64 + i.x] = (uint)ddx_fine(q.x * q.x + q.y) | (uint)ddy_fine(q.y * q.y + q.x) << 8 | QuadReadAcrossDiagonal(i.x) << 16; }
//@ heap_index.cs 6_6
[numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { StructuredBuffer<uint> a = ResourceDescriptorHeap[NonUniformResourceIndex(A + (i.x & 7))]; RWStructuredBuffer<uint> o = ResourceDescriptorHeap[U.x]; o[i.x] = a[i.x]; }
//@ unbounded.cs 6_0
StructuredBuffer<uint> a[] : register(t0, space1); RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = a[NonUniformResourceIndex(i.x & 7)][i.x]; }
//@ texture_offset.cs 6_7
Texture2D t : register(t0); SamplerState s : register(s0); RWStructuredBuffer<uint> o : register(u0);
[numthreads(8, 8, 1)] void main(uint3 i : SV_DispatchThreadID) { int2 by = int2((int)(i.y & 7) - 4, i.x & 3); o[i.y * 64 + i.x] = pack(t.SampleLevel(s, (i.xy + .5) / 64, 0, by)); }

//@ screen6.vs 6_0
void main(uint id : SV_VertexID, out float4 p : SV_Position) { p = float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1); }
//@ quads.ps 6_0
float4 main(float4 p : SV_Position) : SV_Target { uint2 q = (uint2)p.xy; return float4(QuadReadAcrossX(q.x), QuadReadAcrossY(q.y), QuadReadAcrossDiagonal(q.x + q.y), 255) / 255; }
//@ bary.vs 6_1
void main(uint id : SV_VertexID, out nointerpolation float3 each : EACH, out float4 p : SV_Position) {   // corners in P and V, with w = 1, 2 and 3
  float2 k[3] = {P.xy, P.zw, V.xy}; float w = 1 + id; each = float3(id == 0, id == 1, id == 2) * .5 + float3(.1, .2, .3) * id; p = float4(k[id], 0, 1) * w;
}
//@ bary.ps 6_1
float4 main(nointerpolation float3 each : EACH, float3 b : SV_Barycentrics) : SV_Target {
  if (A == 0) return float4(b, 1);
  if (A == 1) return float4(GetAttributeAtVertex(each, 0), 1);
  if (A == 2) return float4(GetAttributeAtVertex(each, 1), 1);
  if (A == 3) return float4(GetAttributeAtVertex(each, 2), 1);
  return float4(GetAttributeAtVertex(each, 0) * b.x + GetAttributeAtVertex(each, 1) * b.y + GetAttributeAtVertex(each, 2) * b.z, 1);
}
//@ start6.vs 6_8
void main(uint id : SV_VertexID, int v : SV_StartVertexLocation, uint n : SV_StartInstanceLocation, out float4 c : COLOR, out float4 p : SV_Position) { c = float4(v, n, id == 99, 255) / 255; p = float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1); }
//@ start6.ps 6_8
float4 main(float4 c : COLOR) : SV_Target { return c; }
