//@ selfread.frag
layout(binding=0) uniform sampler2D s; layout(location=0) out vec4 o; void main(){ o=vec4(texelFetch(s,ivec2(gl_FragCoord.xy),0).gbr,1); }
//@ slice2d.comp
layout(local_size_x=8,local_size_y=8) in; layout(binding=0,rgba8) uniform writeonly image2D im; void main(){ ivec2 p=ivec2(gl_GlobalInvocationID.xy); imageStore(im,p,unpackUnorm4x8(pat(p.y*64+p.x))); }
//@ slice3d.comp
layout(local_size_x=8,local_size_y=8) in; layout(binding=0,rgba8) uniform writeonly image3D im; void main(){ ivec2 p=ivec2(gl_GlobalInvocationID.xy); imageStore(im,ivec3(p,0),unpackUnorm4x8(imageSize(im).z==1?pat(p.y*64+p.x):0u)); }
//@ seams.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform samplerCube a; layout(binding=2) uniform samplerCube b;
void main(){ uint i=gl_GlobalInvocationID.x; vec3 d=vec3(1,0,.98); o[i]=pack((i&63u)<32?textureLod(a,d,0):textureLod(b,d,0)); }
//@ quadany.frag
#extension GL_KHR_shader_subgroup_vote : require
#extension GL_KHR_shader_subgroup_quad : require
#extension GL_EXT_shader_quad_control : require
layout(full_quads) in; layout(location=0) out vec4 o; void main(){ bool odd=(int(gl_FragCoord.x)&1)==1&&(int(gl_FragCoord.y)&1)==1; o=vec4(subgroupQuadAll(odd)?1:0,subgroupQuadAny(odd)?1:0,0,1); }
//@ reconverge.comp
#extension GL_KHR_shader_subgroup_arithmetic : require
#extension GL_EXT_maximal_reconvergence : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main() [[maximally_reconverges]] { uint i=gl_GlobalInvocationID.x, n=subgroupAdd(1u), k=0; for(uint j=0;j<(i&7u);j++) k+=subgroupAdd(1u); if((i&1u)==0u) k+=3u; uint m=subgroupAdd(1u); o[i]=m==n&&k>0u?pat(i):0u; if((i&7u)==0u&&k!=3u) o[i]=0u; }
//@ cderiv.comp
#extension GL_KHR_compute_shader_derivatives : require
layout(local_size_x=8,local_size_y=8) in; layout(derivative_group_quadsKHR) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uvec2 p=gl_GlobalInvocationID.xy; float v=float(p.x)*3+float(p.y)*5; o[p.y*64+p.x]=uint(dFdx(v))+uint(dFdy(v))*256+(p.x<<16); }
//@ cderiv_nv.comp
#extension GL_NV_compute_shader_derivatives : require
layout(local_size_x=64) in; layout(derivative_group_linearNV) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint i=gl_GlobalInvocationID.x; float v=float(i&3u); o[i]=uint(dFdx(v*3))+i*16; }
//@ wgblock.comp
#extension GL_EXT_shared_memory_block : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; shared A{uint a[64];}; shared B{uvec2 b[32];};
void main(){ uint i=gl_GlobalInvocationID.x,l=gl_LocalInvocationIndex; a[l]=i*3; barrier(); uvec2 v=b[l/2]; o[i]=v.x+v.y; }
//@ fxchg.comp
#extension GL_EXT_shader_atomic_float : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; shared float s; shared uint sum;
void main(){ uint l=gl_LocalInvocationIndex; if(l==0){ s=0; sum=0; } barrier(); uint old=uint(atomicExchange(s,float(l+1))); atomicAdd(sum,old); barrier(); o[gl_GlobalInvocationID.x]=sum+uint(s)+gl_GlobalInvocationID.x; }
