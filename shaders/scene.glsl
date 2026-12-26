//@ fs.vert
layout(location=0) out vec2 uv;
void main(){ uv=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2); gl_Position=vec4(uv*2-1,0,1); }
//@ bg.frag
layout(binding=2) uniform U{mat4 vp;vec4 tint;};
layout(location=0) in vec2 uv; layout(location=0) out vec4 o;
float h(vec2 p){p=fract(p*vec2(123.34,456.21));p+=dot(p,p+45.32);return fract(p.x*p.y);}
float n(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3-2*f);return mix(mix(h(i),h(i+vec2(1,0)),f.x),mix(h(i+vec2(0,1)),h(i+vec2(1,1)),f.x),f.y);}
float fbm(vec2 p){return n(p)*.68+n(p*2.3+7)*.32;}
void main(){
  vec2 p=uv*vec2(16./9.,1); vec2 s=vec2(pc.a*7.3,pc.a*3.1-pc.t*.12);
  float g=n(p*1.3+s*.5+20), f=fbm(p*2.6+s+g*1.5), f2=f*f;   // g bends the clouds and moves their colour between the sector's and violet
  vec3 c=mix(vec3(.012,.02,.055),vec3(.04,.02,.085),uv.y)+tint.rgb*.1;
  c+=mix(vec3(.1,.06,.27),tint.rgb*1.05,smoothstep(.25,.7,g))*smoothstep(.35,.95,f)+tint.rgb*f2*f2*f*.8;
  c*=1.1-1.1*dot(uv-.5,uv-.5); c+=(fract(52.98*fract(dot(gl_FragCoord.xy,vec2(.0671,.00584))))-.5)/255;   // darker corners; noise against visible steps between shades
  for(int l=1;l<4;l++){ vec2 q=p*(14.*l)+vec2(l*3.7,-pc.t*(4.5/l+pc.x*30)); vec2 g=floor(q); float r=h(g+l); if(r>.93){ vec2 d=fract(q)-.5; d.y/=1+pc.x*8; c+=vec3(.8,.9,1)*smoothstep(.13,.0,length(d))*(r-.93)*14/l; } }
  o=vec4(c,1);
}
//@ cube.vert
struct Cube{mat4 m;vec4 c;};
layout(std430,binding=1) readonly buffer B{Cube q[];}; layout(binding=2) uniform U{mat4 vp;};
layout(location=0) out vec3 n; layout(location=1) out vec4 col; layout(location=2) out float dist;
void main(){
  int f=gl_VertexIndex/6, v=gl_VertexIndex%6; vec2 c=vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1))[v];
  float s=(f&1)==0?1:-1; int ax=f/2; vec3 p,m=vec3(0); p[ax]=s; p[(ax+1)%3]=c.x; p[(ax+2)%3]=c.y; m[ax]=s;
  mat4 M=q[gl_InstanceIndex].m; gl_Position=vp*(M*vec4(p,1)); n=normalize(mat3(M)*(m/vec3(dot(M[0],M[0]),dot(M[1],M[1]),dot(M[2],M[2])))); col=q[gl_InstanceIndex].c; dist=gl_Position.w;
}
//@ cube.frag
layout(location=0) in vec3 n; layout(location=1) in vec4 col; layout(location=2) in float dist; layout(location=0) out vec4 o;
void main(){ float l=.25+.75*max(0,dot(normalize(n),normalize(vec3(.4,.8,.5)))); o=vec4(col.rgb*l*exp(-dist*.025),1); }
//@ sprite.vert
struct S{vec2 p,h;float r;uint s,p0,p1;vec4 c;};
layout(std430,binding=0) readonly buffer B{S q[];};
layout(location=0) out vec2 uv; layout(location=1) flat out uint id;
void main(){
  S s=q[gl_InstanceIndex]; uv=vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1))[gl_VertexIndex]; id=gl_InstanceIndex;
  vec2 v=uv*s.h; float c=cos(s.r),n=sin(s.r); v=vec2(v.x*c-v.y*n,v.x*n+v.y*c)+s.p; v+=vec2(sin(pc.t*91),cos(pc.t*77))*pc.y*.4;
  gl_Position=vec4(v/pc.v.xy*2-1,0,1);
}
//@ sprite.frag
struct S{vec2 p,h;float r;uint s,p0,p1;vec4 c;};
layout(std430,binding=0) readonly buffer B{S q[];}; layout(binding=3) uniform sampler2D fx;
layout(location=0) in vec2 uv; layout(location=1) flat in uint id; layout(location=0) out vec4 o;
float tri(vec2 p,vec2 a,vec2 b,vec2 c){vec2 e0=b-a,e1=c-b,e2=a-c,v0=p-a,v1=p-b,v2=p-c;vec2 q0=v0-e0*clamp(dot(v0,e0)/dot(e0,e0),0,1),q1=v1-e1*clamp(dot(v1,e1)/dot(e1,e1),0,1),q2=v2-e2*clamp(dot(v2,e2)/dot(e2,e2),0,1);
 float s=sign(e0.x*e2.y-e0.y*e2.x);vec2 d=min(min(vec2(dot(q0,q0),s*(v0.x*e0.y-v0.y*e0.x)),vec2(dot(q1,q1),s*(v1.x*e1.y-v1.y*e1.x))),vec2(dot(q2,q2),s*(v2.x*e2.y-v2.y*e2.x)));return -sqrt(d.x)*sign(d.y);}
float box(vec2 p,vec2 b){vec2 d=abs(p)-b;return length(max(d,0))+min(max(d.x,d.y),0);}
void main(){
  S s=q[id]; vec4 c=s.c; vec2 p=uv, m=vec2(abs(uv.x),uv.y); float w=1.5/min(s.h.x,s.h.y), d=-1; vec3 k=c.rgb;
  switch(s.s){
  case 0: break;
  case 1: d=length(p)-.95; break;
  case 2: { float g=max(0,1-length(p)); g*=g; o=vec4(k*g*c.a,0); return; }
  case 3: d=min(tri(m,vec2(0,-.95),vec2(.22,.6),vec2(-.22,.6)),tri(m,vec2(.1,-.05),vec2(.95,.75),vec2(.1,.55))); k*=.55+.45*smoothstep(.3,-.6,d*4); if(length((p-vec2(0,-.15))*vec2(1.8,1))<.2)k=vec3(.15,.35,.6); break;
  case 4: d=min(abs(length(p)-.7)-.13,length(p)-.32); if(length(p)<.2)k=vec3(1,.9,.4); break;
  case 5: d=min(tri(m,vec2(0,.95),vec2(.25,-.5),vec2(-.25,-.5)),tri(m,vec2(.1,.1),vec2(.95,-.8),vec2(.1,-.55))); if(length(p-vec2(0,.1))<.13)k=vec3(1,.9,.3); break;
  case 6: d=min(box(p,vec2(.3,.8)),min(tri(m,vec2(.2,.5),vec2(.98,-.35),vec2(.2,-.7)),box(m-vec2(.75,.1),vec2(.07,.5)))); k*=.6+.4*step(.5,fract(p.y*6)); if(length(p-vec2(0,.35))<.17)k=mix(vec3(1,.9,.3),vec3(1,.3,.1),.5+.5*sin(pc.t*9)); break;
  case 7: d=box(p,vec2(.6,.8)); break;
  case 8: { float a=atan(p.y,p.x); d=abs(length(p)-.9)-.05; if(fract(a*1.2732)<.18)d=1; break; }
  case 9: { float a=atan(p.y,p.x),z=float(s.p0); d=length(p)-(.72+.09*sin(a*3+z)+.06*sin(a*7+z*2)); k*=.6+.5*dot(p,vec2(-.5,-.6))+.15*step(length(p-vec2(.2,.1)),.17); break; }
  case 10:{ ivec2 g=ivec2((uv*.5+.5)*vec2(5,7)); int b=clamp(g.x,0,4)*7+clamp(g.y,0,6); uint on=b<32?(s.p0>>b)&1u:(s.p1>>(b-32))&1u; if(on==0u)discard; break; }
  case 11: d=length(p)-.98; k=texture(fx,uv*.5+.5).rgb; break;
  case 12: d=min(abs(box(p,vec2(.62)))-.09,min(box(p,vec2(.4,.1)),box(p,vec2(.1,.4)))); break;
  case 13: { float g=max(0,1-abs(p.x)-max(0,p.y))*smoothstep(1.,-.6,p.y); o=vec4(mix(k,vec3(1),g*.6)*g*1.6,0); return; }
  }
  float a=c.a*(1-smoothstep(-w,w*.3,d)); if(s.s==0||s.s==10)a=c.a; o=vec4(k*a,a);
}
