//@ narrow.comp
#define NO_PRELUDE
#extension GL_EXT_shader_16bit_storage : require
#extension GL_EXT_shader_8bit_storage : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
layout(local_size_x=64) in; layout(push_constant) uniform P{uint16_t a; uint8_t b,c;} pc; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform U{uint16_t x; uint8_t y,z;} u;
void main(){ uint i=gl_GlobalInvocationID.x; o[i]=(uint(pc.a)+uint(u.x))*(i&15)+uint(pc.b)*uint(u.y)+uint(pc.c)+uint(u.z); }
//@ shared64.comp
#extension GL_EXT_shader_atomic_int64 : require
#extension GL_ARB_gpu_shader_int64 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; shared uint64_t s;
void main(){ uint i=gl_GlobalInvocationID.x; if(gl_LocalInvocationIndex==0) s=0ul; barrier(); atomicAdd(s,(uint64_t(i)<<32)+uint64_t(1)); barrier(); uvec2 r=unpackUint2x32(s); o[i]=r.y*4+r.x+i; }
//@ sgext.comp
#extension GL_KHR_shader_subgroup_arithmetic : require
#extension GL_KHR_shader_subgroup_ballot : require
#extension GL_EXT_shader_subgroup_extended_types_int16 : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint i=gl_GlobalInvocationID.x; uint a=subgroupAdd(i&63u); uint16_t b=subgroupAdd(uint16_t(i&63u)); uint last=pc.a%gl_SubgroupSize, z=subgroupBroadcast(gl_SubgroupInvocationID,last); o[i]=a==uint(b)&&z==last?pat(i):0xffu; }
//@ mv.geom
#extension GL_EXT_multiview : require
layout(triangles) in; layout(triangle_strip,max_vertices=3) out; layout(location=0) out vec4 c;
void main(){ for(int i=0;i<3;i++){ gl_Position=gl_in[i].gl_Position; gl_Position.x=gl_Position.x*.5+(gl_ViewIndex==0?-.5:.5); c=vec4(1,gl_ViewIndex,0,1); EmitVertex(); } EndPrimitive(); }
//@ mv.tesc
layout(vertices=3) out; void main(){ gl_out[gl_InvocationID].gl_Position=gl_in[gl_InvocationID].gl_Position; gl_TessLevelOuter[0]=gl_TessLevelOuter[1]=gl_TessLevelOuter[2]=gl_TessLevelInner[0]=3; }
//@ mv.tese
#extension GL_EXT_multiview : require
layout(triangles,equal_spacing,ccw) in; layout(location=0) out vec4 c;
void main(){ vec4 p=gl_in[0].gl_Position*gl_TessCoord.x+gl_in[1].gl_Position*gl_TessCoord.y+gl_in[2].gl_Position*gl_TessCoord.z; p.x=p.x*.5+(gl_ViewIndex==0?-.5:.5)*p.w; gl_Position=p; c=vec4(0,gl_ViewIndex,1,1); }
//@ minlod.frag
#extension GL_ARB_sparse_texture_clamp : require
layout(binding=0) uniform sampler2D s; layout(location=0) in vec2 uv; layout(location=0) out vec4 o; void main(){ o=textureClampARB(s,uv,pc.x); }
//@ ext_store.comp
layout(local_size_x=8,local_size_y=8) in; layout(binding=0,r16f) uniform image2D a; layout(std430,binding=1) buffer O{uint o[];};
void main(){ ivec2 p=ivec2(gl_GlobalInvocationID.xy); if(pc.a==0) imageStore(a,p,vec4(p.x*.5+p.y)); else o[p.y*64+p.x]=uint(imageLoad(a,p).x*2); }
//@ ms_store.comp
#extension GL_EXT_shader_image_load_formatted : require
layout(local_size_x=8,local_size_y=8) in; layout(binding=0) uniform image2DMS a; layout(std430,binding=1) buffer O{uint o[];};
void main(){ ivec2 p=ivec2(gl_GlobalInvocationID.xy); if(pc.a==0) for(int k=0;k<4;k++) imageStore(a,p,k,vec4(p.x,p.y,k*50,255)/255.); else { uint s=0; for(int k=0;k<4;k++) s+=uint(round(imageLoad(a,p,k).z*255))*(k+1); vec4 v=imageLoad(a,p,1); o[p.y*64+p.x]=pack(v)+(s<<16); } }
//@ arrays.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform U{uvec4 v;} u[4]; layout(binding=2,rgba8) uniform readonly image2D im[4];
void main(){ uint i=gl_GlobalInvocationID.x; uint k=pc.a; o[i]=u[k].v.x+pack(imageLoad(im[3-k],ivec2(i&63,i>>6))); }
//@ std430ubo.comp
#extension GL_EXT_scalar_block_layout : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) uniform U{uint v[16];}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=v[i&15]; }
//@ bigpoint.geom
layout(points) in; layout(points,max_vertices=1) out; layout(location=0) out vec4 c; void main(){ gl_Position=gl_in[0].gl_Position; gl_PointSize=8; c=vec4(0,1,0,1); EmitVertex(); EndPrimitive(); }
//@ io16.vert
#extension GL_EXT_shader_16bit_storage : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
layout(location=0) flat out u16vec2 a; layout(location=1) out f16vec2 b;
void main(){ vec2 u=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2); gl_Position=vec4(u*2-1,0,1); a=u16vec2(200,100); b=f16vec2(u); }
//@ io16.frag
#extension GL_EXT_shader_16bit_storage : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
layout(location=0) flat in u16vec2 a; layout(location=1) in f16vec2 b; layout(location=0) out vec4 o; void main(){ o=vec4(vec2(a)/255,b.x,1); }
//@ fc2.spvasm
; (x + 2^24) - 2^24 with all fast-math permissions removed: the rounding must be visible.
OpCapability Shader
OpCapability FloatControls2
OpExtension "SPV_KHR_float_controls2"
OpMemoryModel Logical GLSL450
OpEntryPoint GLCompute %main "main" %gid %O
OpExecutionMode %main LocalSize 64 1 1
OpDecorate %gid BuiltIn GlobalInvocationId
OpDecorate %arr ArrayStride 4
OpMemberDecorate %blk 0 Offset 0
OpDecorate %blk Block
OpDecorate %O DescriptorSet 0
OpDecorate %O Binding 0
OpDecorate %s FPFastMathMode None
OpDecorate %r FPFastMathMode None
%void = OpTypeVoid
%fn = OpTypeFunction %void
%uint = OpTypeInt 32 0
%float = OpTypeFloat 32
%v3 = OpTypeVector %uint 3
%c0 = OpConstant %uint 0
%big = OpConstant %float 16777216
%arr = OpTypeRuntimeArray %uint
%blk = OpTypeStruct %arr
%pblk = OpTypePointer StorageBuffer %blk
%pu = OpTypePointer StorageBuffer %uint
%pin = OpTypePointer Input %v3
%gid = OpVariable %pin Input
%O = OpVariable %pblk StorageBuffer
%main = OpFunction %void None %fn
%l = OpLabel
%g = OpLoad %v3 %gid
%i = OpCompositeExtract %uint %g 0
%x = OpConvertUToF %float %i
%s = OpFAdd %float %x %big
%r = OpFSub %float %s %big
%u = OpConvertFToU %uint %r
%p = OpAccessChain %pu %O %c0 %i
OpStore %p %u
OpReturn
OpFunctionEnd
