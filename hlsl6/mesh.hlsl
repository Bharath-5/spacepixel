// Mesh and amplification shaders. The picture is made of 8 x 8 tiles of 8 x 8 pixels each.
struct Vert { float4 p : SV_Position; float4 c : COLOR; };
float4 corner(uint tile, uint i) { float2 q = float2(tile & 7, tile >> 3) + float2(i & 1, i >> 1); return float4(q.x / 4 - 1, 1 - q.y / 4, 0, 1); }
float4 paint(uint tile) { return float4((tile & 7) * 32, (tile >> 3) * 32, 255, 255) / 255; }
struct Load { uint tile[8]; };
//@ tile.ps 6_5
float4 main(Vert v) : SV_Target { return v.c; }
//@ mesh_tiles.ms 6_5
[outputtopology("triangle")][numthreads(4, 1, 1)] void main(uint g : SV_GroupID, uint i : SV_GroupIndex, out vertices Vert v[4], out indices uint3 t[2]) {
  SetMeshOutputCounts(4, 2); v[i].p = corner(g, i); v[i].c = paint(g); if (i < 2) t[i] = i ? uint3(1, 3, 2) : uint3(0, 1, 2);
}
//@ mesh_cull.ms 6_5
struct Corner { float4 p : SV_Position; }; struct Prim { nointerpolation float4 c : COLOR; bool gone : SV_CullPrimitive; };
[outputtopology("triangle")][numthreads(128, 1, 1)] void main(uint g : SV_GroupID, uint i : SV_GroupIndex, out vertices Corner v[128], out indices uint3 t[64], out primitives Prim p[64]) {
  SetMeshOutputCounts(128, 64); v[i].p = corner(g * 32 + i / 4, i & 3); if (i >= 64) return;
  uint tile = g * 32 + i / 2, b = i / 2 * 4; t[i] = i & 1 ? uint3(b + 1, b + 3, b + 2) : uint3(b, b + 1, b + 2); p[i].c = paint(tile); p[i].gone = (tile ^ tile >> 3) & 1;
}
//@ mesh_cull.ps 6_5
float4 main(nointerpolation float4 c : COLOR) : SV_Target { return c; }
//@ amplify.as 6_5
groupshared Load l;
[numthreads(16, 1, 1)] void main(uint g : SV_GroupID, uint i : SV_GroupIndex) {   // each group looks at 16 tiles and passes on every other one
  uint tile = g * 16 + i; if (!((tile ^ tile >> 3) & 1)) l.tile[i / 2] = tile;
  GroupMemoryBarrierWithGroupSync(); DispatchMesh(8, 1, 1, l);
}
//@ amplify.ms 6_5
[outputtopology("triangle")][numthreads(4, 1, 1)] void main(uint g : SV_GroupID, uint i : SV_GroupIndex, in payload Load l, out vertices Vert v[4], out indices uint3 t[2]) {
  SetMeshOutputCounts(4, 2); uint tile = l.tile[g]; v[i].p = corner(tile, i); v[i].c = paint(tile); if (i < 2) t[i] = i ? uint3(1, 3, 2) : uint3(0, 1, 2);
}
