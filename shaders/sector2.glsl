//@ vin.vert
layout(location=0) in vec2 p; layout(location=1) in vec4 c; layout(location=2) in vec2 off; layout(location=0) out vec4 o;
void main(){ gl_Position=vec4(p+off+vec2(pc.x,0),0,1); o=c; gl_PointSize=pc.y; }
//@ vcol.frag
layout(location=0) in vec4 c; layout(location=0) out vec4 o; void main(){ o=c; }
//@ inst.vert
layout(location=0) out vec4 o;
void main(){ int i=gl_InstanceIndex; vec2 c=vec2[](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1))[gl_VertexIndex%6]; vec2 g=vec2(i&3,i>>2);
 gl_Position=vec4((g+.1+c*.8)*.5-1+vec2(0,pc.x*float(i&1)),0,1); o=vec4(g/3,(i&1)==1?1:0,1); }
//@ two.frag
layout(location=0) out vec4 a; layout(location=1) out vec4 b; void main(){ a=pc.v; b=pc.v; }
//@ dual.frag
layout(location=0,index=0) out vec4 a; layout(location=0,index=1) out vec4 b; void main(){ a=vec4(1,0,0,1); b=vec4(pc.x,1-pc.x,0,1); }
//@ vp.geom
layout(triangles) in; layout(triangle_strip,max_vertices=12) out; layout(location=0) out vec4 c;
void main(){ for(int v=0;v<4;v++){ for(int i=0;i<3;i++){ gl_Position=gl_in[i].gl_Position; gl_ViewportIndex=v; c=vec4(v&1,v>>1,v==0?1:0,1); EmitVertex(); } EndPrimitive(); } }
//@ tex.frag
layout(binding=0) uniform sampler2D s; layout(location=0) in vec2 uv; layout(location=0) out vec4 o; void main(){ o=texture(s,uv*pc.x+pc.y); }
//@ lod.frag
layout(binding=0) uniform sampler2D s; layout(location=0) in vec2 uv; layout(location=0) out vec4 o; void main(){ o=textureLod(s,uv,pc.x); }
//@ grad.frag
layout(binding=0) uniform sampler2D s; layout(location=0) in vec2 uv; layout(location=0) out vec4 o; void main(){ o=textureGrad(s,vec2(.5),vec2(16./64,0),vec2(0,1./64)); }
//@ shadow.frag
layout(binding=0) uniform sampler2DShadow s; layout(location=0) in vec2 uv; layout(location=0) out vec4 o; void main(){ float d=texture(s,vec3(uv,pc.x)); o=vec4(d,1-d,0,1); }
//@ textypes.comp
layout(local_size_x=64) in; layout(std430,binding=0) buffer O{uint o[];}; layout(binding=1) uniform sampler1D t1; layout(binding=2) uniform sampler2DArray ta; layout(binding=3) uniform sampler3D t3; layout(binding=4) uniform samplerCube tc; layout(binding=5) uniform samplerCubeArray tca;
void main(){ uint i=gl_GlobalInvocationID.x,x=i&63u,y=i>>6; float u=(x+.5)/64; vec4 c; uint r=y/12; vec3 D[6]=vec3[](vec3(1,0,0),vec3(-1,0,0),vec3(0,1,0),vec3(0,-1,0),vec3(0,0,1),vec3(0,0,-1)); uint f=x*6/64;
 if(r==0)c=texture(t1,u); else if(r==1)c=textureLod(ta,vec3(.5,.5,x/16),0); else if(r==2)c=textureLod(t3,vec3(.5,.5,(x/16+.5)/4),0); else if(r==3)c=textureLod(tc,D[f],0); else c=textureLod(tca,vec4(D[f],1),0); o[i]=pack(c); }
//@ sid.frag
layout(location=0) out vec4 o; void main(){ o=vec4(gl_SampleID*.25,0,pc.x,1); }
//@ clip.vert
out gl_PerVertex{vec4 gl_Position; float gl_ClipDistance[1]; float gl_CullDistance[1];};
void main(){ vec2 c=vec2[](vec2(0,0),vec2(1,0),vec2(1,1),vec2(0,0),vec2(1,1),vec2(0,1))[gl_VertexIndex%6]; gl_Position=vec4(c*2-1,0,1); gl_ClipDistance[0]=pc.a==0?(.5+pc.x-c.x):1; gl_CullDistance[0]=pc.a==1?-1:1; }
