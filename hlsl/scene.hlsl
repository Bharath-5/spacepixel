//@ full.vs
void main(uint id : SV_VertexID, out float2 uv : UV, out float4 p : SV_Position) { uv = float2((id << 1) & 2, id & 2); p = float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1); }
//@ bg.ps
cbuffer S : register(b1) { float4 vp[4]; float4 tint; uint4 core; };
float h(float2 p) { p = frac(p * float2(123.34, 456.21)); p += dot(p, p + 45.32); return frac(p.x * p.y); }
float n(float2 p) { float2 i = floor(p), f = frac(p); f = f * f * (3 - 2 * f); return lerp(lerp(h(i), h(i + float2(1, 0)), f.x), lerp(h(i + float2(0, 1)), h(i + float2(1, 1)), f.x), f.y); }
float fbm(float2 p) { return n(p) * .68 + n(p * 2.3 + 7) * .32; }
float4 main(float2 uv : UV, float4 at : SV_Position) : SV_Target {
  float2 p = uv * float2(16. / 9., 1), s = float2(A * 7.3, A * 3.1 - T * .12);
  float cloud = n(p * 1.3 + s * .5 + 20), f = fbm(p * 2.6 + s + cloud * 1.5), f2 = f * f;   // cloud bends the clouds and moves their colour between the sector's and violet
  float3 c = lerp(float3(.012, .02, .055), float3(.04, .02, .085), uv.y) + tint.rgb * .1;
  c += lerp(float3(.1, .06, .27), tint.rgb * 1.05, smoothstep(.25, .7, cloud)) * smoothstep(.35, .95, f) + tint.rgb * f2 * f2 * f * .8;
  c *= 1.1 - 1.1 * dot(uv - .5, uv - .5); c += (frac(52.98 * frac(dot(at.xy, float2(.0671, .00584)))) - .5) / 255;   // darker corners; noise against visible steps between shades
  [unroll] for (int l = 1; l < 4; l++) {
    float2 q = p * (14. * l) + float2(l * 3.7, -T * (4.5 / l + X * 30)); float2 g = floor(q); float r = h(g + l);
    if (r > .93) { float2 d = frac(q) - .5; d.y /= 1 + X * 8; c += float3(.8, .9, 1) * (1 - smoothstep(0, .13, length(d))) * (r - .93) * 14 / l; }
  }
  return float4(c, 1);
}
//@ cube.vs
struct Cube { float4 m[4]; float4 c; };
StructuredBuffer<Cube> q : register(t1); cbuffer S : register(b1) { float4 vp[4]; float4 tint; uint4 core; };
void main(uint id : SV_VertexID, uint inst : SV_InstanceID, out float3 nn : NORMAL, out float4 col : COLOR, out float dist : DIST, out float4 pos : SV_Position) {
  static const float2 k[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};
  uint f = id / 6; float2 c = k[id % 6]; float s = (f & 1) == 0 ? 1 : -1; float3 p, m;
  if (f < 2) { p = float3(s, c.x, c.y); m = float3(s, 0, 0); } else if (f < 4) { p = float3(c.y, s, c.x); m = float3(0, s, 0); } else { p = float3(c.x, c.y, s); m = float3(0, 0, s); }
  Cube b = q[inst]; float4 w = b.m[0] * p.x + b.m[1] * p.y + b.m[2] * p.z + b.m[3]; pos = vp[0] * w.x + vp[1] * w.y + vp[2] * w.z + vp[3] * w.w; pos.y = -pos.y;
  m /= float3(dot(b.m[0], b.m[0]), dot(b.m[1], b.m[1]), dot(b.m[2], b.m[2])); nn = normalize(b.m[0].xyz * m.x + b.m[1].xyz * m.y + b.m[2].xyz * m.z); col = b.c; dist = pos.w;
}
//@ cube.ps
float4 main(float3 n : NORMAL, float4 col : COLOR, float dist : DIST) : SV_Target { float l = .25 + .75 * max(0, dot(normalize(n), normalize(float3(.4, .8, .5)))); return float4(col.rgb * l * exp(-dist * .025), 1); }
//@ sprite.vs
struct Spr { float2 p, h; float r; uint s, p0, p1; float4 c; };
StructuredBuffer<Spr> q : register(t0);
void main(uint v : SV_VertexID, uint inst : SV_InstanceID, out float2 uv : UV, out nointerpolation uint id : ID, out float4 pos : SV_Position) {
  static const float2 k[6] = {float2(-1, -1), float2(1, -1), float2(1, 1), float2(-1, -1), float2(1, 1), float2(-1, 1)};
  Spr s = q[inst]; uv = k[v]; id = inst; float2 a = uv * s.h; float c = cos(s.r), n = sin(s.r); a = float2(a.x * c - a.y * n, a.x * n + a.y * c) + s.p; a += float2(sin(T * 91), cos(T * 77)) * Y * .4;
  pos = float4(a.x / V.x * 2 - 1, 1 - a.y / V.y * 2, 0, 1);
}
//@ sprite.ps
struct Spr { float2 p, h; float r; uint s, p0, p1; float4 c; };
StructuredBuffer<Spr> q : register(t0); Texture2D fx : register(t2); StructuredBuffer<uint> fxb : register(t3); SamplerState smp : register(s0); cbuffer S : register(b1) { float4 vp[4]; float4 tint; uint4 core; };
float tri(float2 p, float2 a, float2 b, float2 c) {
  float2 e0 = b - a, e1 = c - b, e2 = a - c, v0 = p - a, v1 = p - b, v2 = p - c; float2 q0 = v0 - e0 * saturate(dot(v0, e0) / dot(e0, e0)), q1 = v1 - e1 * saturate(dot(v1, e1) / dot(e1, e1)), q2 = v2 - e2 * saturate(dot(v2, e2) / dot(e2, e2));
  float s = sign(e0.x * e2.y - e0.y * e2.x); float2 d = min(min(float2(dot(q0, q0), s * (v0.x * e0.y - v0.y * e0.x)), float2(dot(q1, q1), s * (v1.x * e1.y - v1.y * e1.x))), float2(dot(q2, q2), s * (v2.x * e2.y - v2.y * e2.x))); return -sqrt(d.x) * sign(d.y);
}
float box(float2 p, float2 b) { float2 d = abs(p) - b; return length(max(d, 0)) + min(max(d.x, d.y), 0); }
float3 coreColour(float2 uv) {
  if (core.x == 1) return fx.SampleLevel(smp, uv, 0).rgb;
  if (core.x == 2) { uint2 c = (uint2)clamp(uv * 64, 0, 63); uint v = fxb[c.y * 64 + c.x]; return float3(v & 255, v >> 8 & 255, v >> 16 & 255) / 255; }
  return core.x == 3 ? float3(.9, .35, .1) : float3(.05, .1, .2);
}
float4 main(float2 uv : UV, nointerpolation uint id : ID) : SV_Target {
  Spr s = q[id]; float4 c = s.c; float2 p = uv, m = float2(abs(uv.x), uv.y); float w = 1.5 / min(s.h.x, s.h.y), d = -1; float3 k = c.rgb;
  if (s.s == 1) d = length(p) - .95;
  else if (s.s == 2) { float g = max(0, 1 - length(p)); g *= g; return float4(k * g * c.a, 0); }
  else if (s.s == 3) { d = min(tri(m, float2(0, -.95), float2(.22, .6), float2(-.22, .6)), tri(m, float2(.1, -.05), float2(.95, .75), float2(.1, .55))); k *= .55 + .45 * (1 - smoothstep(-.6, .3, d * 4)); if (length((p - float2(0, -.15)) * float2(1.8, 1)) < .2) k = float3(.15, .35, .6); }
  else if (s.s == 4) { d = min(abs(length(p) - .7) - .13, length(p) - .32); if (length(p) < .2) k = float3(1, .9, .4); }
  else if (s.s == 5) { d = min(tri(m, float2(0, .95), float2(.25, -.5), float2(-.25, -.5)), tri(m, float2(.1, .1), float2(.95, -.8), float2(.1, -.55))); if (length(p - float2(0, .1)) < .13) k = float3(1, .9, .3); }
  else if (s.s == 6) { d = min(box(p, float2(.3, .8)), min(tri(m, float2(.2, .5), float2(.98, -.35), float2(.2, -.7)), box(m - float2(.75, .1), float2(.07, .5)))); k *= .6 + .4 * step(.5, frac(p.y * 6)); if (length(p - float2(0, .35)) < .17) k = lerp(float3(1, .9, .3), float3(1, .3, .1), .5 + .5 * sin(T * 9)); }
  else if (s.s == 7) d = box(p, float2(.6, .8));
  else if (s.s == 8) { float a = atan2(p.y, p.x); d = abs(length(p) - .9) - .05; if (frac(a * 1.2732) < .18) d = 1; }
  else if (s.s == 9) { float a = atan2(p.y, p.x), z = float(s.p0); d = length(p) - (.72 + .09 * sin(a * 3 + z) + .06 * sin(a * 7 + z * 2)); k *= .6 + .5 * dot(p, float2(-.5, -.6)) + .15 * step(length(p - float2(.2, .1)), .17); }
  else if (s.s == 10) { int2 g = (int2)((uv * .5 + .5) * float2(5, 7)); uint b = (uint)(clamp(g.x, 0, 4) * 7 + clamp(g.y, 0, 6)); uint on = b < 32 ? (s.p0 >> b) & 1u : (s.p1 >> (b - 32)) & 1u; if (on == 0u) discard; }
  else if (s.s == 11) { d = length(p) - .98; k = coreColour(uv * .5 + .5); }
  else if (s.s == 12) d = min(abs(box(p, float2(.62, .62))) - .09, min(box(p, float2(.4, .1)), box(p, float2(.1, .4))));
  else if (s.s == 13) { float g = max(0, 1 - abs(p.x) - max(0, p.y)) * (1 - smoothstep(-.6, 1, p.y)); return float4(lerp(k, float3(1, 1, 1), g * .6) * g * 1.6, 0); }
  float a = s.s == 0 || s.s == 10 ? c.a : c.a * (1 - smoothstep(-w, w * .3, d)); return float4(k * a, a);
}
