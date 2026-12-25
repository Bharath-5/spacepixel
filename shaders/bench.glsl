//@ bn_full.vert
layout(location=0) flat out uint n; layout(location=1) out vec2 uv; void main(){ uv=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2); n=gl_InstanceIndex; gl_Position=vec4(uv*2-1,0,1); }
//@ bn_fill.frag
layout(location=0) flat in uint n; layout(location=0) out vec4 o; void main(){ o=vec4(n&255u,(n>>8)&255u,255,255)/255.; }
//@ bn_blend.frag
layout(location=0) out vec4 o; void main(){ o=vec4(1/255.); }
//@ bn_tex.frag
layout(location=1) in vec2 uv; layout(binding=0) uniform sampler2D s; layout(location=0) out vec4 o;
void main(){ vec2 c=vec2(0); for(int k=0;k<8;k++) c+=texture(s,uv*1.37+vec2(k*.173,k*.291)).rg; o=vec4(c/8,0,1); }
//@ bn_tri.vert
layout(location=0) flat out vec4 c; void main(){ uint q=gl_VertexIndex/6; vec2 k=vec2[](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1))[gl_VertexIndex%6]; c=vec4(q&255u,(q>>8)&255u,(q>>16)&255u,255)/255.; gl_Position=vec4((vec2(q%512,q/512)+k)/256-1,0,1); }
//@ bn_draw.vert
layout(location=0) flat out vec4 c; void main(){ uint q=pc.a; vec2 k=vec2[](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1))[gl_VertexIndex%6]; c=vec4(q&255u,(q>>8)&255u,255,255)/255.; gl_Position=vec4((vec2(q%64,q/64)+k)/32-1,0,1); }
//@ bn_flat.frag
layout(location=0) flat in vec4 c; layout(location=0) out vec4 o; void main(){ o=c; }
//@ bn_pipe.frag
// K differs every time, so no cache can answer
layout(constant_id=0) const uint K=0; layout(location=1) in vec2 uv; layout(location=0) out vec4 o;
void main(){ float s=0; for(uint i=0;i<12;i++) s+=sin(uv.x*float(i+K%97u))*cos(uv.y*float(i*3u+K%89u))/float(i+1u); o=vec4(K&255u,(K>>8)&255u,(K>>16)&255u,255)/255.; if(s>1e6) o=vec4(s); }
