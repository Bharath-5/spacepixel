//@ rq.comp
#extension GL_EXT_ray_query : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform accelerationStructureEXT as;
void main(){ uint i=gl_GlobalInvocationID.x; vec2 p=(vec2(i&63u,i>>6)+.5)/32-1; rayQueryEXT q; rayQueryInitializeEXT(q,as,gl_RayFlagsOpaqueEXT,255,vec3(p,-1),0,vec3(0,0,1),10); while(rayQueryProceedEXT(q)){}
 o[i]=0xff000000u; if(rayQueryGetIntersectionTypeEXT(q,true)==gl_RayQueryCommittedIntersectionTriangleEXT) o[i]|=uint(rayQueryGetIntersectionTEXT(q,true)*50+.5)|uint(rayQueryGetIntersectionInstanceCustomIndexEXT(q,true))<<8|255u<<16; }
//@ rt.rgen
#extension GL_EXT_ray_tracing : require
layout(binding=0,rgba8) uniform image2D im; layout(binding=1) uniform accelerationStructureEXT as; layout(location=0) rayPayloadEXT vec3 c;
void main(){ vec2 p=(vec2(gl_LaunchIDEXT.xy)+.5)/vec2(gl_LaunchSizeEXT.xy)*2-1; c=vec3(0); traceRayEXT(as,gl_RayFlagsOpaqueEXT,255,0,0,0,vec3(p,-1),0,vec3(0,0,1),10,0); imageStore(im,ivec2(gl_LaunchIDEXT.xy),vec4(c,1)); }
//@ rt.rmiss
#extension GL_EXT_ray_tracing : require
layout(location=0) rayPayloadInEXT vec3 c; void main(){ c=vec3(0,0,1); }
//@ rt.rchit
#extension GL_EXT_ray_tracing : require
layout(location=0) rayPayloadInEXT vec3 c; hitAttributeEXT vec2 b; void main(){ c=vec3(1,gl_InstanceCustomIndexEXT/255.,gl_HitTEXT/10); }
//@ pos.rchit
#extension GL_EXT_ray_tracing : require
#extension GL_EXT_ray_tracing_position_fetch : require
layout(location=0) rayPayloadInEXT vec3 c; void main(){ vec3 a=gl_HitTriangleVertexPositionsEXT[0],b=gl_HitTriangleVertexPositionsEXT[1],d=gl_HitTriangleVertexPositionsEXT[2]; c=vec3(-a.x,-b.y+.5,(a.z+b.z+d.z)/3+.25); }
//@ m.mesh
#extension GL_EXT_mesh_shader : require
layout(local_size_x=4) in; layout(triangles,max_vertices=16,max_primitives=8) out; layout(location=0) out vec4 c[];
void main(){ SetMeshOutputsEXT(16,8); uint q=gl_LocalInvocationID.x; vec2 b=vec2(q&1u,q>>1)-1; for(uint k=0;k<4;k++){ gl_MeshVerticesEXT[q*4+k].gl_Position=vec4(b+.1+vec2(k&1u,k>>1)*(.8+pc.x),0,1); c[q*4+k]=vec4(q&1u,q>>1,1-q/3.,1); } gl_PrimitiveTriangleIndicesEXT[q*2]=q*4+uvec3(0,1,2); gl_PrimitiveTriangleIndicesEXT[q*2+1]=q*4+uvec3(2,1,3); }
//@ t.task
#extension GL_EXT_mesh_shader : require
struct P{float y[4];}; taskPayloadSharedEXT P p; layout(local_size_x=1) in; void main(){ for(int i=0;i<4;i++)p.y[i]=-1+i*.5; EmitMeshTasksEXT(3,1,1); }
//@ t.mesh
#extension GL_EXT_mesh_shader : require
struct P{float y[4];}; taskPayloadSharedEXT P p; layout(local_size_x=1) in; layout(triangles,max_vertices=4,max_primitives=2) out; layout(location=0) out vec4 c[];
void main(){ uint g=gl_WorkGroupID.x; SetMeshOutputsEXT(4,2); for(uint k=0;k<4;k++){ gl_MeshVerticesEXT[k].gl_Position=vec4((k&1u)*2.-1+pc.x,p.y[g]+(k>>1)*.5,0,1); c[k]=vec4(g/2.,1,0,1); } gl_PrimitiveTriangleIndicesEXT[0]=uvec3(0,1,2); gl_PrimitiveTriangleIndicesEXT[1]=uvec3(2,1,3); }
//@ xfb.vert
layout(xfb_buffer=0,xfb_offset=0,xfb_stride=16,location=0) out vec4 o; void main(){ o=vec4(gl_VertexIndex*2,gl_VertexIndex*gl_VertexIndex,7,1); gl_Position=vec4(vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2)*2-1,0,1); }
//@ streams.geom
layout(points) in; layout(points,max_vertices=2) out;
layout(stream=0,xfb_buffer=0,xfb_offset=0,xfb_stride=4,location=0) out uint a; layout(stream=1,xfb_buffer=1,xfb_offset=0,xfb_stride=4,location=1) out uint b;
void main(){ uint n=uint(gl_PrimitiveIDIn); gl_Position=vec4(0,0,0,1); a=n*3+1; EmitStreamVertex(0); EndStreamPrimitive(0); if((n&1u)==1u){ b=n*5; EmitStreamVertex(1); EndStreamPrimitive(1); } }
//@ flat.vert
layout(location=0) flat out vec4 c; void main(){ int v=gl_VertexIndex; gl_Position=vec4(vec2((v<<1)&2,v&2)*2-1,0,1); c=vec4(v==0?1:0,v==1?1:0,v==2?1:0,1); }
//@ flat.frag
layout(location=0) flat in vec4 c; layout(location=0) out vec4 o; void main(){ o=c; }
//@ ilock.vert
layout(location=0) flat out uint id; void main(){ int v=gl_VertexIndex; gl_Position=vec4(vec2((v<<1)&2,v&2)*2-1,0,1); id=gl_InstanceIndex; }
//@ ilock.frag
#extension GL_ARB_fragment_shader_interlock : require
layout(pixel_interlock_ordered) in; layout(location=0) flat in uint id; layout(std430,binding=0) coherent buffer O{uint o[];}; void main(){ uint i=uint(gl_FragCoord.y)*64+uint(gl_FragCoord.x); beginInvocationInterlockARB(); o[i]=o[i]*3+id; endInvocationInterlockARB(); }
//@ afloat.comp
#extension GL_EXT_shader_atomic_float : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) buffer A{float s;}; void main(){ uint i=gl_GlobalInvocationID.x; atomicAdd(s,float(i&7u)*.5); o[i]=pat(i); }
//@ rate.frag
#extension GL_EXT_fragment_shading_rate : require
layout(location=0) out vec4 o; void main(){ o=vec4(gl_ShadingRateEXT/8.,fract(gl_FragCoord.xy/64),1); }
//@ clock.comp
#extension GL_ARB_shader_clock : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; uvec2 a=clock2x32ARB(); uint s=i; for(uint k=0;k<200;k++) s=s*1664525u+1013904223u; o[i]=s; memoryBarrierBuffer(); uvec2 b=clock2x32ARB(); bool ok=b.y>a.y||(b.y==a.y&&b.x>=a.x); o[i]=((a.x|a.y|b.x|b.y)!=0&&ok&&s!=1u)?0xff30c060u:0xff0000ffu; }
//@ stencil.frag
#extension GL_ARB_shader_stencil_export : require
void main(){ gl_FragStencilRefARB=int(gl_FragCoord.x)/16; }
