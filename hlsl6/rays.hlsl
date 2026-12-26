// Ray tracing. One ray per pixel, straight into the picture: x and y are pixels, and the scene lies at z >= 0.
RaytracingAccelerationStructure scene : register(t0); RWStructuredBuffer<uint> o : register(u0);
RayDesc ray(uint2 p) { RayDesc r; r.Origin = float3(p + .4, -1); r.Direction = float3(0, 0, 1); r.TMin = 0; r.TMax = 1000; return r; }
uint show(uint id, uint prim, float t) { return 0xff000000u | id | prim << 8 | (uint)round(t) << 16; }
//@ ray_query.cs 6_5
[numthreads(8, 8, 1)] void main(uint3 i : SV_DispatchThreadID) {
  RayQuery<RAY_FLAG_NONE> q; q.TraceRayInline(scene, RAY_FLAG_NONE, A, ray(i.xy));
  while (q.Proceed()) if (q.CandidateType() == CANDIDATE_NON_OPAQUE_TRIANGLE) q.CommitNonOpaqueTriangleHit();   // the geometry is not marked opaque, so each hit has to be accepted
  o[i.y * 64 + i.x] = q.CommittedStatus() == COMMITTED_TRIANGLE_HIT ? show(q.CommittedInstanceID(), q.CommittedPrimitiveIndex(), q.CommittedRayT()) : 0;
}
//@ ray_boxes.cs 6_5
[numthreads(8, 8, 1)] void main(uint3 i : SV_DispatchThreadID) {   // the boxes hold discs, which only this shader knows about
  RayQuery<RAY_FLAG_NONE> q; q.TraceRayInline(scene, RAY_FLAG_NONE, 0xff, ray(i.xy));
  while (q.Proceed()) if (q.CandidateType() == CANDIDATE_PROCEDURAL_PRIMITIVE) { float2 d = q.CandidateObjectRayOrigin().xy - .5; if (dot(d, d) < .16) q.CommitProceduralPrimitiveHit(2 + q.CandidateInstanceID()); }
  o[i.y * 64 + i.x] = q.CommittedStatus() == COMMITTED_PROCEDURAL_PRIMITIVE_HIT ? show(q.CommittedInstanceID(), q.CommittedPrimitiveIndex(), q.CommittedRayT()) : 0;
}
//@ rays.lib 6_3
struct Pay { uint v; };
[shader("raygeneration")] void raygen() { uint2 i = DispatchRaysIndex().xy; Pay p = {1}; TraceRay(scene, RAY_FLAG_NONE, 0xff, 0, 1, 0, ray(i), p); o[i.y * DispatchRaysDimensions().x + i.x] = p.v; }
[shader("miss")] void miss(inout Pay p) { p.v = 0xff00ff00u; }
[shader("closesthit")] void nearest(inout Pay p, BuiltInTriangleIntersectionAttributes a) { p.v = show(InstanceID(), PrimitiveIndex(), RayTCurrent()); }
[shader("anyhit")] void any(inout Pay p, BuiltInTriangleIntersectionAttributes a) { float2 d = ObjectRayOrigin().xy - .5; if (dot(d, d) < .04) IgnoreHit(); }   // a hole in each tile
