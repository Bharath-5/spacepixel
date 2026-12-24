//@ intel_int.comp
#extension GL_INTEL_shader_integer_functions2 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=countLeadingZeros(i)+absoluteDifference(i,1000u)*64+(addSaturate(0xfffffff0u,i)==0xffffffffu?1u<<20:0u)+(average(i,i+3u)<<21); }
//@ nv_reduce.comp
#extension GL_KHR_cooperative_matrix : require
#extension GL_KHR_memory_scope_semantics : require
#extension GL_NV_cooperative_matrix2 : require
layout(local_size_x=64) in; layout(constant_id=0) const int M=8; layout(constant_id=1) const int N=8; layout(std430,binding=0) buffer O{float o[];}; layout(std430,binding=1) readonly buffer A{float a[];};
float add(const in float x,const in float y){ return x+y; }
void main(){ coopmat<float,gl_ScopeSubgroup,M,N,gl_MatrixUseAccumulator> x,y; coopMatLoad(x,a,0,N,gl_CooperativeMatrixLayoutRowMajor); coopMatReduceNV(y,x,gl_CooperativeMatrixReduceRowNV,add); coopMatStore(y,o,0,N,gl_CooperativeMatrixLayoutRowMajor); }
//@ amd_mid3.comp
#extension GL_AMD_shader_trinary_minmax : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x,a=i&255u,b=100u,c=i>>8; o[i]=min3(a,b,c)|mid3(a,b,c)<<8|max3(a,b,c)<<16; }
//@ amd_mbcnt.comp
#extension GL_ARB_gpu_shader_int64 : require
#extension GL_ARB_shader_ballot : require
#extension GL_AMD_shader_ballot : require
#extension GL_KHR_shader_subgroup_ballot : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=mbcntAMD(0xfffffffffffffffful)==(gl_SubgroupInvocationID&63u)?pat(i):0u; }
//@ amd_cube.comp
#extension GL_AMD_gcn_shader : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x,k=i%6u; vec3 d=vec3(.1,.2,.3); d[k/2]=(k&1u)==0?1:-1; o[i]=uint(cubeFaceIndexAMD(d))+i*8; }
//@ amd_vertex.frag
#extension GL_AMD_shader_explicit_vertex_parameter : require
layout(location=0) __explicitInterpAMD in vec2 uv; layout(location=0) out vec4 o; void main(){ vec2 a=interpolateAtVertexAMD(uv,0),b=interpolateAtVertexAMD(uv,1),c=interpolateAtVertexAMD(uv,2); o=vec4((a+b+c)*.25,0,1); }
//@ nv_sm.comp
#extension GL_NV_shader_sm_builtins : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=gl_SMIDNV<gl_SMCountNV&&gl_WarpIDNV<gl_WarpsPerSMNV?gl_WarpsPerSMNV*65536+gl_SMCountNV:0u; }
//@ nv_mask.vert
#extension GL_NV_viewport_array2 : require
layout(location=0) out vec4 c; void main(){ gl_Position=vec4(vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2)*2-1,0,1); gl_ViewportMask[0]=5; c=vec4(0,1,0,1); }
//@ nv_pass.geom
#extension GL_NV_geometry_shader_passthrough : require
layout(triangles) in; layout(passthrough) in gl_PerVertex{vec4 gl_Position;} gl_in[]; layout(location=0,passthrough) in vec2 uv[]; layout(location=1) flat out uint k; void main(){ k=gl_PrimitiveIDIn; gl_PrimitiveID=gl_PrimitiveIDIn; }
//@ nv_pass.frag
layout(location=0) in vec2 uv; layout(location=1) flat in uint k; layout(location=0) out vec4 o; void main(){ o=vec4(k==0?1:0,k==1?1:0,0,1); }
//@ nv_part.comp
#extension GL_KHR_shader_subgroup_ballot : require
#extension GL_NV_shader_subgroup_partitioned : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; uvec4 p=subgroupPartitionNV(i&1u); uint n=subgroupPartitionedAddNV(1u,p); o[i]=n==subgroupBallotBitCount(p)&&subgroupPartitionedMaxNV(i&1u,p)==(i&1u)?pat(i):0u; }
//@ arm_core.comp
#extension GL_ARM_shader_core_builtins : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=gl_CoreIDARM<=gl_CoreMaxIDARM?gl_CoreCountARM:0u; }
