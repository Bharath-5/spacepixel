//@ st_hash.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];};
void main(){ uint i=gl_GlobalInvocationID.x,x=i*2654435761u^pc.b; for(uint r=0;r<pc.a;r++){ x=x*1664525u+1013904223u; x^=x>>13; } o[i]=x; }
//@ st_fill.comp
layout(local_size_x=256) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=i*pc.a^pc.b; }
//@ st_step.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; void main(){ uint i=gl_GlobalInvocationID.x; o[i]=o[i]*pc.a+pc.b; }
//@ st_cube.vert
layout(location=0) out vec3 n; layout(location=1) out vec3 q; layout(location=2) flat out uint id;
float rnd(uint k){ k=(k^61u)^(k>>16); k*=9u; k^=k>>4; k*=0x27d4eb2du; k^=k>>15; return float(k&0xffffu)/65535.; }
void main(){
  int f=gl_VertexIndex/6,v=gl_VertexIndex%6; vec2 c=vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),vec2(-1,-1),vec2(1,1),vec2(-1,1))[v]; float s=(f&1)==0?1:-1; int ax=f/2; vec3 p,m=vec3(0); p[ax]=s; p[(ax+1)%3]=c.x; p[(ax+2)%3]=c.y; m[ax]=s;
  uint k=gl_InstanceIndex*8u+pc.a*7919u; float a=rnd(k)*6.28,b=rnd(k+1u)*6.28; mat3 R=mat3(cos(a),sin(a),0,-sin(a),cos(a),0,0,0,1)*mat3(1,0,0,0,cos(b),sin(b),0,-sin(b),cos(b));
  vec3 w=R*(p*(.15+.35*rnd(k+2u)))+vec3(rnd(k+3u)*12-6,rnd(k+4u)*12-6,-3-rnd(k+5u)*17); n=R*m; q=w; id=gl_InstanceIndex; gl_Position=vec4(w.xy*1.5,-w.z*1.005-.1005,-w.z);
}
//@ st_cube.frag
layout(location=0) in vec3 n; layout(location=1) in vec3 q; layout(location=2) flat in uint id; layout(location=0) out vec4 o;
void main(){ vec3 c=fract(vec3(id*7u%31u,id*3u%17u,id*5u%23u)/vec3(31,17,23)); float s=0; for(int i=1;i<9;i++) s+=sin(q.x*i*3)*cos(q.y*i*2)/i; o=vec4(c*(.3+.7*abs(dot(normalize(n),normalize(vec3(.3,.8,.5)))))*(.8+.2*s),1); }
//@ st_check.comp
layout(local_size_x=256) in; layout(std430,binding=0) buffer O{uint o[];}; layout(std430,binding=1) buffer R{uint bad,at;} r;
void main(){ uint i=gl_GlobalInvocationID.x; if(o[i]!=(i*pc.a^pc.b)){ atomicAdd(r.bad,1u); atomicMin(r.at,i); } o[i]=i*pc.a^pc.c; }
