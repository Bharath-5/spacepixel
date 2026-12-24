//@ m3d.vert
layout(location=0) in vec3 p; layout(location=1) in vec3 m; layout(binding=0) uniform U{mat4 vp,light;};
layout(location=0) out vec3 n; layout(location=1) out vec3 w; layout(location=2) out vec2 uv;
void main(){ float a=pc.t*1.2; mat3 R=mat3(cos(a),0,-sin(a),0,1,0,sin(a),0,cos(a)); w=R*(p*vec3(pc.v.w,pc.x>0?pc.x:pc.v.w,pc.v.w))+pc.v.xyz; n=R*m; uv=p.xz*.5+.5; gl_Position=vp*vec4(w,1); }
//@ m3dlight.vert
layout(location=0) in vec3 p; layout(location=1) in vec3 m; layout(binding=0) uniform U{mat4 vp,light;};
void main(){ float a=pc.t*1.2; mat3 R=mat3(cos(a),0,-sin(a),0,1,0,sin(a),0,cos(a)); gl_Position=light*vec4(R*(p*vec3(pc.v.w,pc.x>0?pc.x:pc.v.w,pc.v.w))+pc.v.xyz,1); }
//@ m3dnormal.frag
layout(location=0) in vec3 n; layout(location=0) out vec4 o; void main(){ o=vec4(normalize(n)*.5+.5,1); }
//@ m3duv.frag
layout(location=2) in vec2 uv; layout(location=0) out vec4 o; void main(){ o=vec4(uv,0,1); }
//@ m3dshadow.frag
layout(location=0) in vec3 n; layout(location=1) in vec3 w; layout(binding=0) uniform U{mat4 vp,light;}; layout(binding=1) uniform sampler2DShadow sm; layout(location=0) out vec4 o;
void main(){ if(pc.a!=0){ o=vec4(0,0,1,1); return; } vec4 l=light*vec4(w,1); float s=texture(sm,vec3(l.xy*.5+.5,l.z-.01)); o=vec4(vec3(mix(.2,.8,s)),1); }
//@ sky.frag
layout(location=0) in vec2 uv; layout(binding=0) uniform U{mat4 inv;}; layout(binding=1) uniform samplerCube c; layout(location=0) out vec4 o;
void main(){ vec4 a=inv*vec4(uv*2-1,1,1); vec3 d=a.xyz/a.w; float k=pc.t; d.xz=mat2(cos(k),sin(k),-sin(k),cos(k))*d.xz; o=textureLod(c,d,0); }
