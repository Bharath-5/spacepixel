//@ full.rgen
#extension GL_EXT_ray_tracing : require
layout(binding=0,rgba8) uniform image2D im; layout(binding=1) uniform accelerationStructureEXT as; layout(location=0) rayPayloadEXT vec3 c; layout(location=0) callableDataEXT vec3 d;
void main(){ vec2 p=(vec2(gl_LaunchIDEXT.xy)+.5)/vec2(gl_LaunchSizeEXT.xy)*2-1; c=vec3(0); traceRayEXT(as,gl_RayFlagsNoneEXT,255,0,0,0,vec3(p,-1),0,vec3(0,0,1),10,0); d=c; executeCallableEXT(0,0); imageStore(im,ivec2(gl_LaunchIDEXT.xy),vec4(d,1)); }
//@ reorder.rgen
#extension GL_EXT_ray_tracing : require
#extension GL_EXT_shader_invocation_reorder : require
layout(binding=0,rgba8) uniform image2D im; layout(binding=1) uniform accelerationStructureEXT as; layout(location=0) rayPayloadEXT vec3 c; layout(location=0) callableDataEXT vec3 d;
void main(){ vec2 p=(vec2(gl_LaunchIDEXT.xy)+.5)/vec2(gl_LaunchSizeEXT.xy)*2-1; c=vec3(0); hitObjectEXT h; hitObjectTraceRayEXT(h,as,gl_RayFlagsNoneEXT,255,0,0,0,vec3(p,-1),0,vec3(0,0,1),10,0); reorderThreadEXT(h); hitObjectExecuteShaderEXT(h,0); d=c; executeCallableEXT(0,0); imageStore(im,ivec2(gl_LaunchIDEXT.xy),vec4(d,1)); }
//@ box.rint
#extension GL_EXT_ray_tracing : require
hitAttributeEXT vec2 a; void main(){ a=vec2(.4,.8); reportIntersectionEXT(2,0); }
//@ attr.rchit
#extension GL_EXT_ray_tracing : require
layout(location=0) rayPayloadInEXT vec3 c; hitAttributeEXT vec2 a; void main(){ c=vec3(a,0); }
//@ green.rchit
#extension GL_EXT_ray_tracing : require
layout(location=0) rayPayloadInEXT vec3 c; void main(){ c=vec3(0,1,0); }
//@ stripes.rahit
#extension GL_EXT_ray_tracing : require
void main(){ if((gl_LaunchIDEXT.x/8&1)==1) ignoreIntersectionEXT; }
//@ swap.rcall
#extension GL_EXT_ray_tracing : require
layout(location=0) callableDataInEXT vec3 d; void main(){ d=d.bgr; }
//@ omm.comp
#extension GL_EXT_ray_query : require
#extension GL_EXT_opacity_micromap : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform accelerationStructureEXT as;
void main(){ uint i=gl_GlobalInvocationID.x; vec2 p=(vec2(i&63,i>>6)+.5)/32-1; rayQueryEXT q; rayQueryInitializeEXT(q,as,gl_RayFlagsNoneEXT,255,vec3(p,-1),0,vec3(0,0,1),10); while(rayQueryProceedEXT(q)); o[i]=rayQueryGetIntersectionTypeEXT(q,true)==gl_RayQueryCommittedIntersectionTriangleEXT?0xff00ff00u:0xff0000ffu; }
//@ coop32.comp
#extension GL_KHR_cooperative_matrix : require
#extension GL_KHR_memory_scope_semantics : require
layout(local_size_x=64) in; layout(constant_id=0) const int M=8; layout(constant_id=1) const int K=8; layout(constant_id=2) const int N=8;
layout(std430,binding=0) buffer O{float o[];}; layout(std430,binding=1) readonly buffer A{float a[];}; layout(std430,binding=2) readonly buffer B{float b[];};
void main(){ coopmat<float,gl_ScopeSubgroup,M,K,gl_MatrixUseA> x; coopmat<float,gl_ScopeSubgroup,K,N,gl_MatrixUseB> y; coopMatLoad(x,a,0,K,gl_CooperativeMatrixLayoutRowMajor); coopMatLoad(y,b,0,N,gl_CooperativeMatrixLayoutRowMajor);
  coopmat<float,gl_ScopeSubgroup,M,N,gl_MatrixUseAccumulator> z=coopmat<float,gl_ScopeSubgroup,M,N,gl_MatrixUseAccumulator>(1.); z=coopMatMulAdd(x,y,z); coopMatStore(z,o,0,N,gl_CooperativeMatrixLayoutRowMajor); }
//@ coop16.comp
#extension GL_KHR_cooperative_matrix : require
#extension GL_KHR_memory_scope_semantics : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
#extension GL_EXT_shader_16bit_storage : require
layout(local_size_x=64) in; layout(constant_id=0) const int M=8; layout(constant_id=1) const int K=8; layout(constant_id=2) const int N=8;
layout(std430,binding=0) buffer O{float16_t o[];}; layout(std430,binding=1) readonly buffer A{float16_t a[];}; layout(std430,binding=2) readonly buffer B{float16_t b[];};
void main(){ coopmat<float16_t,gl_ScopeSubgroup,M,K,gl_MatrixUseA> x; coopmat<float16_t,gl_ScopeSubgroup,K,N,gl_MatrixUseB> y; coopMatLoad(x,a,0,K,gl_CooperativeMatrixLayoutRowMajor); coopMatLoad(y,b,0,N,gl_CooperativeMatrixLayoutRowMajor);
  coopmat<float16_t,gl_ScopeSubgroup,M,N,gl_MatrixUseAccumulator> z=coopmat<float16_t,gl_ScopeSubgroup,M,N,gl_MatrixUseAccumulator>(1.); z=coopMatMulAdd(x,y,z); coopMatStore(z,o,0,N,gl_CooperativeMatrixLayoutRowMajor); }
//@ bfloat.comp
#extension GL_EXT_bfloat16 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; bfloat16_t b=bfloat16_t(float(i&255u)); o[i]=uint(float(b))*2+(i>>8); }
//@ float8.comp
#extension GL_EXT_float_e4m3 : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; floate4m3_t b=floate4m3_t(float(i&15u)); o[i]=uint(float(b))*2+(i>>4); }
//@ bary.frag
#extension GL_EXT_fragment_shader_barycentric : require
layout(location=0) out vec4 o; void main(){ o=vec4(gl_BaryCoordEXT.yz,0,1); }
//@ fminmax.comp
#extension GL_EXT_shader_atomic_float2 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) buffer A{float lo,hi;};
void main(){ uint i=gl_GlobalInvocationID.x; float v=float(i*37u%4096u)-100; atomicMin(lo,v); atomicMax(hi,v); o[i]=pat(i); }
//@ fexch.comp
#extension GL_EXT_shader_atomic_float : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) buffer A{float s[];}; layout(binding=2,r32f) uniform image2D im;
void main(){ uint i=gl_GlobalInvocationID.x; ivec2 p=ivec2(i&63u,i>>6); atomicExchange(s[i],float(i)); float a=imageAtomicExchange(im,p,float(i)+1); memoryBarrier(); float b=imageAtomicExchange(im,p,0.); o[i]=uint(a)+uint(b); }
//@ fshared.comp
#extension GL_EXT_shader_atomic_float : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; shared float s;
void main(){ uint i=gl_GlobalInvocationID.x; if(gl_LocalInvocationIndex==0) s=0; barrier(); atomicAdd(s,float(gl_LocalInvocationIndex)+.5); barrier(); o[i]=uint(s)+i; }
//@ img64.comp
#extension GL_EXT_shader_image_int64 : require
#extension GL_ARB_gpu_shader_int64 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1,r64ui) uniform u64image2D im;
void main(){ uint i=gl_GlobalInvocationID.x; ivec2 p=ivec2(i&63u,i>>6); if(pc.a==0) imageStore(im,p,u64vec4(0)); else if(pc.a<3) imageAtomicMax(im,p,(uint64_t(pc.a==1?i+5:i)<<33)|uint64_t(pc.a)); else { uvec2 v=unpackUint2x32(imageLoad(im,p).x); o[i]=v.y/2+v.x*65536; } }
//@ dgc.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x+pc.a; o[i]=pat(i); }
//@ rateimg.frag
#extension GL_EXT_fragment_shading_rate : require
layout(location=0) out vec4 o; void main(){ o=vec4(gl_ShadingRateEXT==5?1:0,gl_ShadingRateEXT==0?1:0,0,1); }
//@ coopvec.comp
#extension GL_NV_cooperative_vector : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
#extension GL_EXT_shader_16bit_storage : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) readonly buffer W{float16_t w[];};
void main(){ uint i=gl_GlobalInvocationID.x; coopvecNV<float16_t,4> v; for(int k=0;k<4;k++) v[k]=float16_t(float((i>>k)&1u)); coopvecNV<float16_t,4> r; coopVecMatMulAddNV(r,v,gl_ComponentTypeFloat16NV,w,0,gl_ComponentTypeFloat16NV,w,64,gl_ComponentTypeFloat16NV,4,4,gl_CooperativeVectorMatrixLayoutRowMajorNV,false,8); o[i]=uint(r[0])|uint(r[1])<<8|uint(r[2])<<16|uint(r[3])<<24; }
