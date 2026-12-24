//@ view.frag
#extension GL_EXT_multiview : require
layout(location=0) out vec4 o; void main(){ o=gl_ViewIndex==0?vec4(1,.5,0,1):vec4(0,.5,1,1); }
//@ sgarith.comp
#extension GL_KHR_shader_subgroup_arithmetic : require
#extension GL_KHR_shader_subgroup_ballot : require
#extension GL_KHR_shader_subgroup_vote : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint id=gl_SubgroupInvocationID; bool ok=subgroupAll(id<gl_SubgroupSize)&&!subgroupAny(id>=gl_SubgroupSize)&&subgroupBallotBitCount(subgroupBallot(true))==subgroupAdd(1u); o[gl_GlobalInvocationID.x]=ok?(subgroupAdd(1u)|subgroupMax(id)<<8|subgroupExclusiveAdd(1u)<<16|id<<24):0; }
//@ sgshuffle.comp
#extension GL_KHR_shader_subgroup_shuffle : require
#extension GL_KHR_shader_subgroup_ballot : require
#extension GL_KHR_shader_subgroup_quad : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint id=gl_SubgroupInvocationID; o[gl_GlobalInvocationID.x]=subgroupShuffle(id,id^1u)|(subgroupBroadcastFirst(id+7))<<8|subgroupQuadSwapVertical(id)<<16|id<<24; }
//@ copybuf.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) readonly buffer S{uint s[];}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=s[i]^pc.a; }
//@ drawid.vert
#extension GL_ARB_shader_draw_parameters : require
layout(location=0) out vec4 o; void main(){ int v=gl_VertexIndex-gl_BaseVertexARB; vec2 c=vec2[](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1))[v]; gl_Position=vec4((gl_DrawIDARB+c.x)*.5-1,c.y*2-1+pc.x,0,1); o=vec4(gl_DrawIDARB/3.,gl_BaseInstanceARB/10.,gl_BaseVertexARB/100.,1); }
//@ base.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ o[gl_GlobalInvocationID.x]=0xff000000u|gl_WorkGroupID.x*5u; }
//@ store816.comp
#extension GL_EXT_shader_16bit_storage : require
#extension GL_EXT_shader_8bit_storage : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint8_t o[];}; layout(std430,binding=1) readonly buffer S{uint16_t s[];};
void main(){ uint i=gl_GlobalInvocationID.x; uint16_t v=s[i]; o[i*2]=uint8_t(v)+uint8_t(1); o[i*2+1]=uint8_t(v>>uint16_t(8)); }
//@ f16.comp
#extension GL_EXT_shader_explicit_arithmetic_types_float16 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; float16_t f=float16_t(i&1023u)*0.5hf; f16vec2 r=f16vec2(f+1.0hf,-f*2.0hf); o[i]=packFloat2x16(r); }
//@ bda.comp
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
layout(local_size_x=64) in; layout(buffer_reference,std430,buffer_reference_align=8) buffer N{uvec2 next; uint val; uint pad;}; layout(buffer_reference,std430) buffer O{uint o[];};
void main(){ uint i=gl_GlobalInvocationID.x; N n=N(pc.p0); uint s=0; for(uint k=0;k<=(i&7u);k++){ s+=n.val; n=N(n.next); } O(pc.p1).o[i]=0xff000000u|s; }
//@ bindless.comp
#extension GL_EXT_nonuniform_qualifier : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform sampler2D t[]; void main(){ uint i=gl_GlobalInvocationID.x; uint k=((i&7u)+uint(pc.t*8))&7u; o[i]=pack(textureLod(t[nonuniformEXT(k*3)],vec2(.5),0)); }
//@ scalar.comp
#extension GL_EXT_scalar_block_layout : require
layout(local_size_x=64) in; struct P{vec3 a;float b;vec3 c;}; layout(scalar,binding=0) buffer O{uint o[];}; layout(scalar,binding=1) readonly buffer S{P p[];}; layout(scalar,binding=2) uniform U{float f[5];};
void main(){ uint i=gl_GlobalInvocationID.x; P q=p[i&7u]; o[i]=uint(q.a.z+q.b*2+q.c.y*4+f[i%5]*1000); }
//@ a64.comp
#extension GL_EXT_shader_atomic_int64 : require
#extension GL_ARB_gpu_shader_int64 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) buffer A{uint64_t s,m;}; void main(){ uint i=gl_GlobalInvocationID.x; atomicAdd(s,uint64_t(i)*4294967297ul); atomicMax(m,uint64_t(i)<<33); o[i]=pat(i); }
//@ layer.vert
#extension GL_ARB_shader_viewport_layer_array : require
layout(location=0) out vec4 o; void main(){ gl_Position=vec4(vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2)*2-1,0,1); gl_Layer=gl_InstanceIndex; gl_ViewportIndex=gl_InstanceIndex&1; o=vec4(gl_InstanceIndex/3.,1,0,1); }
//@ memmodel.comp
#extension GL_KHR_memory_scope_semantics : require
#pragma use_vulkan_memory_model
layout(local_size_x=64) in; layout(std430,binding=0) workgroupcoherent buffer O{uint o[];}; shared uint flag; shared uint data;
void main(){ uint i=gl_GlobalInvocationID.x,l=gl_LocalInvocationID.x; if(l==0){ atomicStore(flag,0u,gl_ScopeWorkgroup,gl_StorageSemanticsShared,gl_SemanticsRelease); } controlBarrier(gl_ScopeWorkgroup,gl_ScopeWorkgroup,gl_StorageSemanticsShared,gl_SemanticsAcquireRelease);
 if(l==5){ data=gl_WorkGroupID.x+9; atomicStore(flag,1u,gl_ScopeWorkgroup,gl_StorageSemanticsShared,gl_SemanticsRelease); } controlBarrier(gl_ScopeWorkgroup,gl_ScopeWorkgroup,gl_StorageSemanticsShared,gl_SemanticsAcquireRelease);
 uint f=atomicLoad(flag,gl_ScopeWorkgroup,gl_StorageSemanticsShared,gl_SemanticsAcquire); o[i]=f==1u?data:0u; atomicAdd(o[4096],1u,gl_ScopeDevice,gl_StorageSemanticsBuffer,gl_SemanticsAcquireRelease); }
