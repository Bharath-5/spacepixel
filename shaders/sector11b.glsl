//@ outdepth.frag
layout(location=0) out vec4 o; void main(){ o=pc.v; gl_FragDepth=gl_FragCoord.z<.5?-2:3; }
//@ postdepth.frag
// Adds up, because clipping may split a triangle, and a pixel on the seam is then shaded once for each part.
#extension GL_ARB_post_depth_coverage : require
layout(post_depth_coverage) in; layout(location=0) out vec4 o; layout(std430,binding=0) buffer O{uint n[];};
void main(){ atomicAdd(n[uint(gl_FragCoord.y)*64+uint(gl_FragCoord.x)],bitCount(gl_SampleMaskIn[0])); o=vec4(1); }
//@ ilocksample.frag
#extension GL_ARB_fragment_shader_interlock : require
layout(sample_interlock_ordered) in; layout(location=0) flat in uint id; layout(std430,binding=0) coherent buffer O{uint o[];}; void main(){ uint i=uint(gl_FragCoord.y)*64+uint(gl_FragCoord.x); beginInvocationInterlockARB(); o[i]=o[i]*3+id; endInvocationInterlockARB(); }
//@ wgbytes.comp
#extension GL_EXT_shared_memory_block : require
#extension GL_EXT_shader_explicit_arithmetic_types_int8 : require
#extension GL_EXT_shader_explicit_arithmetic_types_int16 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; shared A{uint a[64];}; shared B{uint8_t b[256];}; shared C{uint16_t s[128];};
void main(){ uint i=gl_GlobalInvocationID.x,l=gl_LocalInvocationIndex; a[l]=pat(i); barrier(); o[i]=uint(b[l*4])|uint(b[l*4+1])<<8|uint(s[l*2+1])<<16; }
//@ wgscalar.comp
#extension GL_EXT_shared_memory_block : require
#extension GL_EXT_scalar_block_layout : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(scalar) shared A{uint a[66];}; layout(scalar) shared B{uvec3 b[22];};
void main(){ uint i=gl_GlobalInvocationID.x,l=gl_LocalInvocationIndex; a[l]=pat(i); barrier(); o[i]=b[l/3][l%3]; }
//@ wgminmax.comp
#extension GL_EXT_shader_atomic_float2 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; shared float lo,hi;
void main(){ uint i=gl_GlobalInvocationID.x,l=gl_LocalInvocationIndex; if(l==0){ lo=1e9; hi=-1e9; } barrier(); float v=float(l*37u%64u)-10; atomicMin(lo,v); atomicMax(hi,v); barrier(); o[i]=uint(hi)*1000+uint(-lo)+i*100000; }
//@ imgadd.comp
#extension GL_EXT_shader_atomic_float : require
layout(local_size_x=64) in; layout(binding=0,r32f) uniform image2D im;
void main(){ uint i=gl_GlobalInvocationID.x; imageAtomicAdd(im,ivec2(i&63u,i>>6&63u),float((i>>12)+1u)); }
//@ imgmax.comp
#extension GL_EXT_shader_atomic_float2 : require
layout(local_size_x=64) in; layout(binding=0,r32f) uniform image2D im;
void main(){ uint i=gl_GlobalInvocationID.x; ivec2 p=ivec2(i&63u,i>>6&63u); float v=float((i>>12)*5u%8u); if((i&1u)==0u) imageAtomicMax(im,p,v+10); else imageAtomicMin(im,p,v-10); }
//@ devclock.comp
#extension GL_EXT_shader_realtime_clock : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint i=gl_GlobalInvocationID.x; uvec2 a=clockRealtime2x32EXT(); memoryBarrierBuffer(); uvec2 b=clockRealtime2x32EXT(); bool ok=(a.x|a.y)!=0u&&(b.y>a.y||(b.y==a.y&&b.x>=a.x)); o[i]=ok?pat(i):0u; }
//@ sucf.comp
#extension GL_KHR_shader_subgroup_arithmetic : require
#extension GL_EXT_subgroup_uniform_control_flow : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main() [[subgroup_uniform_control_flow]] { uint i=gl_GlobalInvocationID.x,n=subgroupAdd(1u),k=0; if((gl_WorkGroupID.x&1u)==0u){ for(uint j=0;j<8u;j++){ if(j==(i&7u)) break; k+=j; } if((i&3u)==1u) k+=100u; } uint m=subgroupAdd(1u); uint r=i&7u,w=(gl_WorkGroupID.x&1u)==0u?(r*(r-1u))/2u+((i&3u)==1u?100u:0u):0u; o[i]=m==n&&k==w?pat(i):0u; }
//@ texelbuf.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform usamplerBuffer b;
void main(){ uint i=gl_GlobalInvocationID.x; o[i]=texelFetch(b,int(i)).x; }
//@ ylayer.frag
layout(binding=0) uniform sampler2DArray s; layout(location=0) in vec2 uv; layout(location=0) out vec4 o; void main(){ o=texture(s,vec3(uv,float(pc.a))); }
//@ fma.spvasm
; a*a - (1 + 2i/4096) with a = 1 + i/4096. Only a fused multiply-add, which rounds once, keeps the last bits: i*i / 2^24.
OpCapability Shader
OpCapability FMAKHR
OpExtension "SPV_KHR_fma"
OpMemoryModel Logical GLSL450
OpEntryPoint GLCompute %main "main" %gid %O
OpExecutionMode %main LocalSize 64 1 1
OpDecorate %gid BuiltIn GlobalInvocationId
OpDecorate %arr ArrayStride 4
OpMemberDecorate %blk 0 Offset 0
OpDecorate %blk Block
OpDecorate %O DescriptorSet 0
OpDecorate %O Binding 0
%void = OpTypeVoid
%fn = OpTypeFunction %void
%uint = OpTypeInt 32 0
%float = OpTypeFloat 32
%v3 = OpTypeVector %uint 3
%c0 = OpConstant %uint 0
%one = OpConstant %float 1
%step = OpConstant %float 0.000244140625
%step2 = OpConstant %float 0.00048828125
%scale = OpConstant %float 16777216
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
%xs = OpFMul %float %x %step
%a = OpFAdd %float %xs %one
%xt = OpFMul %float %x %step2
%b = OpFAdd %float %xt %one
%c = OpFNegate %float %b
%f = OpFmaKHR %float %a %a %c
%r = OpFMul %float %f %scale
%u = OpConvertFToU %uint %r
%p = OpAccessChain %pu %O %c0 %i
OpStore %p %u
OpReturn
OpFunctionEnd
//@ replicate.spvasm
; Vectors made by repeating one value: a constant (7,7,7,7) and a run-time (i,i,i,i). The sum of all parts is 4i + 28.
OpCapability Shader
OpCapability ReplicatedCompositesEXT
OpExtension "SPV_EXT_replicated_composites"
OpMemoryModel Logical GLSL450
OpEntryPoint GLCompute %main "main" %gid %O
OpExecutionMode %main LocalSize 64 1 1
OpDecorate %gid BuiltIn GlobalInvocationId
OpDecorate %arr ArrayStride 4
OpMemberDecorate %blk 0 Offset 0
OpDecorate %blk Block
OpDecorate %O DescriptorSet 0
OpDecorate %O Binding 0
%void = OpTypeVoid
%fn = OpTypeFunction %void
%uint = OpTypeInt 32 0
%v3 = OpTypeVector %uint 3
%v4 = OpTypeVector %uint 4
%c0 = OpConstant %uint 0
%c7 = OpConstant %uint 7
%k = OpConstantCompositeReplicateEXT %v4 %c7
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
%r = OpCompositeConstructReplicateEXT %v4 %i
%s = OpIAdd %v4 %r %k
%s0 = OpCompositeExtract %uint %s 0
%s1 = OpCompositeExtract %uint %s 1
%s2 = OpCompositeExtract %uint %s 2
%s3 = OpCompositeExtract %uint %s 3
%t0 = OpIAdd %uint %s0 %s1
%t1 = OpIAdd %uint %s2 %s3
%t = OpIAdd %uint %t0 %t1
%p = OpAccessChain %pu %O %c0 %i
OpStore %p %t
OpReturn
OpFunctionEnd
