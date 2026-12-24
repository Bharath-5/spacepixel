//@ quad.vert
layout(location=0) out vec2 uv;
void main(){ vec4 r=vec4(uintBitsToFloat(pc.p2),uintBitsToFloat(pc.p3)); uv=vec2[](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1))[gl_VertexIndex%6]; gl_Position=vec4(mix(r.xy,r.zw,uv),pc.z,1); }
//@ color.frag
// The gl_FragCoord.w term (always true) keeps this off lavapipe's linear-rasterizer fast path, which zeroes some
// solid rectangles. The solid_rect test uses solid.frag to report that bug on its own.
layout(location=0) out vec4 o; void main(){ o=gl_FragCoord.w>0?pc.v:vec4(0); }
//@ solid.frag
layout(location=0) out vec4 o; void main(){ o=pc.v; }
//@ pat.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint i=gl_GlobalInvocationID.x; o[i]=pat(i); }
//@ xor.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint i=gl_GlobalInvocationID.x; o[i]^=pc.a; }
//@ accum.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint i=gl_GlobalInvocationID.x; o[i]=o[i]*3+(i&15u); }
//@ allsets.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
layout(std140,binding=1) uniform U{uvec4 u;}; layout(std140,binding=2) uniform D{uvec4 dyn;}; layout(binding=3) uniform usamplerBuffer tb;
layout(binding=4,r32ui) uniform uimageBuffer ib; layout(binding=5) uniform texture2D im; layout(binding=6) uniform sampler sm;
layout(set=1,binding=0) readonly buffer S{uint s1[];};
void main(){ uint i=gl_GlobalInvocationID.x+pc.a; vec4 t=texelFetch(sampler2D(im,sm),ivec2(i&63u,i>>6),0);
 imageStore(ib,int(i),uvec4(i*7)); memoryBarrierImage(); o[i]=0xff000000u|(dyn.x&255u)|(((u.x+s1[i&3u])&255u)<<8)|(((uint(t.b*255+.5)^texelFetch(tb,int(i&15u)).x)&255u)<<16); }
//@ spec.comp
layout(local_size_x_id=0) in; layout(constant_id=1) const uint K=1; layout(constant_id=2) const bool F=false; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint i=gl_GlobalInvocationID.x+pc.a; o[i]=0xff000000u|(F?K*(i&15u):K)|(gl_WorkGroupSize.x<<8); }
