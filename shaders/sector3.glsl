//@ shared.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; shared uint s[64];
void main(){ uint l=gl_LocalInvocationID.x,i=gl_GlobalInvocationID.x; s[l]=l+gl_WorkGroupID.x; barrier(); uint a=0; for(uint k=0;k<=l;k++)a+=s[k]; o[i]=0xff000000u|a; }
//@ simg.comp
layout(local_size_x=8,local_size_y=8) in; layout(binding=0,rgba8) uniform image2D a; layout(binding=1) writeonly uniform image2D b;
void main(){ ivec2 p=ivec2(gl_GlobalInvocationID.xy); if(pc.a==0)imageStore(a,p,unpackUnorm4x8(pat(uint(p.y*64+p.x)))); else imageStore(b,p,imageLoad(a,ivec2(63-p.x,p.y)).bgra); }
//@ atomics.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) buffer A{uint add,mn,mx,orr,xr,cs,ex; int neg;} q; layout(binding=2,r32ui) uniform uimage2D im;
void main(){ uint i=gl_GlobalInvocationID.x; atomicAdd(q.add,i); atomicMin(q.mn,i+5); atomicMax(q.mx,i); atomicOr(q.orr,1u<<(i&31u)); atomicXor(q.xr,i); atomicCompSwap(q.cs,7u,i+100); atomicExchange(q.ex,42u); atomicAdd(q.neg,-1);
 imageAtomicAdd(im,ivec2(i&7u,0),1u); o[i]=pat(i); }
//@ tess.vert
void main(){ gl_Position=vec4(gl_VertexIndex&1,gl_VertexIndex>>1,0,1); }
//@ tess.tesc
layout(vertices=4) out; void main(){ gl_out[gl_InvocationID].gl_Position=gl_in[gl_InvocationID].gl_Position; for(int i=0;i<4;i++)gl_TessLevelOuter[i]=pc.x; gl_TessLevelInner[0]=gl_TessLevelInner[1]=pc.x; }
//@ tess.tese
layout(quads,equal_spacing,ccw) in; layout(location=0) out vec4 c; layout(std430,binding=0) buffer O{uint n;};
void main(){ vec2 u=gl_TessCoord.xy; vec2 p=mix(mix(gl_in[0].gl_Position.xy,gl_in[1].gl_Position.xy,u.x),mix(gl_in[2].gl_Position.xy,gl_in[3].gl_Position.xy,u.x),u.y); gl_Position=vec4(p.x*2-1,p.y*1.4-1+.6*sin(p.x*3.14159),0,1); c=vec4(u,gl_TessLevelInner[0]/64,1); }
//@ point.vert
void main(){ gl_Position=vec4((gl_VertexIndex&3)*.5-.75,(gl_VertexIndex>>2)*.5-.75,0,1); }
//@ expand.geom
layout(points) in; layout(triangle_strip,max_vertices=4) out; layout(location=0) out vec4 c;
void main(){ for(int i=0;i<4;i++){ gl_Position=gl_in[0].gl_Position+vec4((i&1)*2-1,(i>>1)*2-1,0,0)*(.15+pc.x); c=vec4(gl_PrimitiveIDIn/15.,1,0,1); EmitVertex(); } }
//@ store.vert
layout(std430,binding=0) buffer O{uint fsn; uint vs[6];}; void main(){ vec2 c=vec2[](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1))[gl_VertexIndex]; vs[gl_VertexIndex]=gl_VertexIndex*11+3; gl_Position=vec4(c*2-1,0,1); }
//@ store.frag
layout(std430,binding=0) buffer O{uint fsn; uint vs[6];}; layout(location=0) out vec4 o; void main(){ uint n=atomicAdd(fsn,1u); o=vec4(fract(n/4096.+pc.t),.5,1,1); }
//@ subin.frag
layout(input_attachment_index=0,binding=0) uniform subpassInput s; layout(location=0) out vec4 o; void main(){ vec4 c=subpassLoad(s); o=vec4(1-c.rgb,1); }
//@ f64.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; double d=double(i&~1u)*4294967296.0lf+1.0lf; uvec2 u=unpackDouble2x32(d*3.0lf); o[i]=(i&1u)==0?u.x:u.y; }
//@ i64.comp
#extension GL_ARB_gpu_shader_int64 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; uint64_t v=uint64_t(i&~1u)*0x9E3779B97F4A7C15ul; v^=v>>29; v+=uint64_t(pc.a); uvec2 u=unpackUint2x32(v); o[i]=(i&1u)==0?u.x:u.y; }
//@ i16.comp
#extension GL_EXT_shader_explicit_arithmetic_types_int16 : require
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; uint16_t a=uint16_t(i)*uint16_t(517)+uint16_t(40000); int16_t s=int16_t(a)>>int16_t(3); o[i]=uint(a)|(uint(uint16_t(s))<<16); }
//@ dynidx.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform sampler2D t[4]; layout(std430,binding=2) readonly buffer S{uint v[];} s[4];
void main(){ uint i=gl_GlobalInvocationID.x+pc.a*1024; o[i]=pack(textureLod(t[pc.a],vec2(.5),0))+s[pc.a].v[i&3u]; }
//@ gather.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform sampler2D t;
void main(){ uint i=gl_GlobalInvocationID.x; ivec2 p=ivec2(i&63u,i>>6); vec4 g=textureGatherOffset(t,(vec2(p&31)+1.)/64,ivec2(pc.a,pc.b),0); o[i]=pack(g); }
//@ write.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; if(i<4096)o[i]=pat(i); }
//@ sparseimg.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform sampler2D t; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=pack(texelFetch(t,ivec2(i&63u,i>>6),0)); }
