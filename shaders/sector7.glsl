//@ robustbuf.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) readonly buffer S{uint s[];}; layout(std430,binding=2) buffer W{uint w[];};
void main(){ uint i=gl_GlobalInvocationID.x; o[i]=s[i]; w[i]=0x11111111u; }
//@ robustimg.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform sampler2D t; layout(binding=2,rgba8) uniform readonly image2D m;
void main(){ uint i=gl_GlobalInvocationID.x; ivec2 p=ivec2(i&63u,i>>6)-24; o[i]=pack((i&1u)==0?texelFetch(t,p,0):imageLoad(m,p)); }
//@ nulldesc.comp
#extension GL_EXT_samplerless_texture_functions : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) buffer S{uint s[];}; layout(binding=2) uniform texture2D t; layout(binding=3,rgba8) uniform image2D m; layout(binding=4) uniform U{uvec4 u;};
void main(){ uint i=gl_GlobalInvocationID.x; ivec2 p=ivec2(i&63u,i>>6); uvec2 z=uvec2(textureSize(t,0)+imageSize(m)); o[i]=pat(i)^(s[i]|u.x|uint(s.length())|z.x|z.y|((pack(texelFetch(t,p,0))|pack(imageLoad(m,p)))&0xffffffu)); s[i]=7u; imageStore(m,p,vec4(1)); }
//@ heapmap.comp
#extension GL_EXT_nonuniform_qualifier : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform sampler2D t[8]; void main(){ uint i=gl_GlobalInvocationID.x; uint k=(i+uint(pc.t*8))&7u; o[i]=pack(textureLod(t[nonuniformEXT(k)],vec2(.5),0)); }
//@ heapdirect.comp
#define NO_PRELUDE
#extension GL_EXT_descriptor_heap : require
#extension GL_EXT_nonuniform_qualifier : require
layout(local_size_x=64) in; layout(push_constant) uniform PC{uint a,b,c,d;} pc;
layout(descriptor_heap,std430) buffer O{uint o[];} bufs[]; layout(descriptor_heap) uniform texture2D tex[]; layout(descriptor_heap) uniform sampler smp[];
void main(){ uint i=gl_GlobalInvocationID.x; bufs[pc.a].o[i]=packUnorm4x8(textureLod(sampler2D(tex[nonuniformEXT(pc.b+((i+pc.d)&7u))],smp[pc.c]),vec2(.5),0)); }
//@ mutimg.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1,rgba8) uniform readonly image2D m;
void main(){ uint i=gl_GlobalInvocationID.x+2048u; o[i]=pack(imageLoad(m,ivec2(i&63u,i>>6))); }
//@ mutbuf.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) readonly buffer S{uint s[];};
void main(){ uint i=gl_GlobalInvocationID.x; o[i]=s[i]; }
//@ idxbuf.comp
#extension GL_EXT_nonuniform_qualifier : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) readonly buffer S{uint s[];} sb[8]; layout(binding=2) uniform U{uvec4 u;} ub[8];
void main(){ uint i=gl_GlobalInvocationID.x,k=(i+uint(pc.t*8))&7u; o[i]=sb[nonuniformEXT(k)].s[i>>3]+ub[nonuniformEXT(7u-k)].u.x; }
//@ idximg.comp
#extension GL_EXT_nonuniform_qualifier : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1,rgba8) uniform readonly image2D m[8];
void main(){ uint i=gl_GlobalInvocationID.x,k=(i+uint(pc.t*8))&7u; o[i]=pack(imageLoad(m[nonuniformEXT(k)],ivec2(0))); }
//@ idxtexel.comp
#extension GL_EXT_nonuniform_qualifier : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform usamplerBuffer t[8]; layout(binding=2,r32ui) uniform readonly uimageBuffer m[8];
void main(){ uint i=gl_GlobalInvocationID.x,k=(i+uint(pc.t*8))&7u; int j=int(i>>3); o[i]=texelFetch(t[nonuniformEXT(k)],j).x+imageLoad(m[nonuniformEXT(7u-k)],j).x+texelFetch(t[pc.a],0).x+imageLoad(m[pc.b],0).x; }
//@ idxpend.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) readonly buffer S{uint s[];} sb[2];
void main(){ uint i=gl_GlobalInvocationID.x+pc.a*2048u; o[i]=sb[pc.a].s[i]; }
//@ varptr.spvasm
; Pointers chosen at run time with OpSelect: between two storage buffers, then between two workgroup arrays.
OpCapability Shader
OpCapability VariablePointers
OpMemoryModel Logical GLSL450
OpEntryPoint GLCompute %main "main" %gid %lid %A %B %O %w0 %w1
OpExecutionMode %main LocalSize 64 1 1
OpDecorate %gid BuiltIn GlobalInvocationId
OpDecorate %lid BuiltIn LocalInvocationIndex
OpDecorate %arr ArrayStride 4
OpMemberDecorate %blk 0 Offset 0
OpDecorate %blk Block
OpDecorate %O DescriptorSet 0
OpDecorate %O Binding 0
OpDecorate %A DescriptorSet 0
OpDecorate %A Binding 1
OpDecorate %B DescriptorSet 0
OpDecorate %B Binding 2
%void = OpTypeVoid
%fn = OpTypeFunction %void
%bool = OpTypeBool
%uint = OpTypeInt 32 0
%v3 = OpTypeVector %uint 3
%c0 = OpConstant %uint 0
%c1 = OpConstant %uint 1
%c2 = OpConstant %uint 2
%c64 = OpConstant %uint 64
%c255 = OpConstant %uint 255
%c264 = OpConstant %uint 264
%arr = OpTypeRuntimeArray %uint
%blk = OpTypeStruct %arr
%pblk = OpTypePointer StorageBuffer %blk
%psb = OpTypePointer StorageBuffer %uint
%warr = OpTypeArray %uint %c64
%pwarr = OpTypePointer Workgroup %warr
%pw = OpTypePointer Workgroup %uint
%pin3 = OpTypePointer Input %v3
%pin1 = OpTypePointer Input %uint
%gid = OpVariable %pin3 Input
%lid = OpVariable %pin1 Input
%A = OpVariable %pblk StorageBuffer
%B = OpVariable %pblk StorageBuffer
%O = OpVariable %pblk StorageBuffer
%w0 = OpVariable %pwarr Workgroup
%w1 = OpVariable %pwarr Workgroup
%main = OpFunction %void None %fn
%l = OpLabel
%g = OpLoad %v3 %gid
%i = OpCompositeExtract %uint %g 0
%li = OpLoad %uint %lid
%pa = OpAccessChain %psb %A %c0 %i
%pb = OpAccessChain %psb %B %c0 %i
%i1 = OpBitwiseAnd %uint %i %c1
%even = OpIEqual %bool %i1 %c0
%p = OpSelect %psb %even %pa %pb
%v = OpLoad %uint %p
%q0 = OpAccessChain %pw %w0 %li
%q1 = OpAccessChain %pw %w1 %li
OpStore %q0 %v
%x = OpBitwiseXor %uint %v %c255
OpStore %q1 %x
OpControlBarrier %c2 %c2 %c264
%i2 = OpBitwiseAnd %uint %i %c2
%low = OpIEqual %bool %i2 %c0
%q = OpSelect %pw %low %q0 %q1
%r = OpLoad %uint %q
%po = OpAccessChain %psb %O %c0 %i
OpStore %po %r
OpReturn
OpFunctionEnd
