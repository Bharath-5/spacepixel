//@ inline.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform U{uvec4 u;}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=u[i&3u]; }
//@ sgsize.comp
#extension GL_KHR_shader_subgroup_arithmetic : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ o[gl_GlobalInvocationID.x+pc.a]=0xff000000u|gl_SubgroupSize|subgroupAdd(1u)<<8; }
//@ demote.frag
#extension GL_EXT_demote_to_helper_invocation : require
layout(location=0) in vec2 uv; layout(location=0) out vec4 o; void main(){ ivec2 p=ivec2(gl_FragCoord.xy); if((p.x&1)==1) demote; bool h=helperInvocationEXT(); float d=dFdx(uv.x*64); o=vec4(h?1:0,d,0,1); }
//@ terminate.frag
#extension GL_EXT_terminate_invocation : require
layout(location=0) out vec4 o; void main(){ o=vec4(0,0,1,1); if((int(gl_FragCoord.y)&1)==1) terminateInvocation; }
//@ idot.comp
#extension GL_EXT_integer_dot_product : require
#extension GL_EXT_shader_explicit_arithmetic_types : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; uint a=i*0x01030507u; o[i]=dotPacked4x8EXT(a,0x04030201u)+dotEXT(uvec3(i,1,2),uvec3(3,i,5)); }
//@ zeroinit.comp
#extension GL_EXT_null_initializer : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; shared uint z[2048]={}; void main(){ uint l=gl_LocalInvocationID.x,s=0; for(uint k=0;k<32;k++) s|=z[l*32+k]; barrier(); for(uint k=0;k<32;k++) z[l*32+k]=~0u; o[gl_GlobalInvocationID.x]=s|0xff000000u; }
//@ localread.frag
layout(input_attachment_index=0,binding=0) uniform subpassInput s; layout(location=1) out vec4 o; void main(){ o=vec4(1-subpassLoad(s).rgb,1); }
//@ expect.comp
#extension GL_EXT_expect_assume : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; assumeEXT(i<4096u); o[i]=expectEXT((i&63u)==7u,false)?1u:pat(i); }
//@ sgrotate.comp
#extension GL_KHR_shader_subgroup_basic : require
#extension GL_KHR_shader_subgroup_rotate : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint id=gl_SubgroupInvocationID; o[gl_GlobalInvocationID.x]=subgroupRotate(id,1u)|subgroupClusteredRotate(id,1u,4u)<<8|gl_SubgroupSize<<16|id<<24; }
//@ oob.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) buffer S{uint s[];}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=s[i*64u]; if(i>=4u) s[i*64u]=9u; }
