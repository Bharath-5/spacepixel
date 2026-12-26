//@ old_vertex.vs   For feature level 9: positions are ready to use, no vertex index, no integers
void main(float4 p : POS, float4 t : UV, float4 c : COLOR, out float4 ot : UV, out float4 oc : COLOR, out float4 op : SV_Position) { ot = t; oc = c; op = p; }
//@ old_blit.ps
Texture2D t : register(t0); SamplerState s : register(s0); float4 main(float4 u : UV) : SV_Target { return float4(t.Sample(s, u.xy).rgb, 1); }
//@ old_color.ps
float4 main(float4 u : UV, float4 c : COLOR) : SV_Target { return c; }
//@ old_const.ps
float4 main() : SV_Target { return V; }
//@ old_tex.ps
Texture2D t : register(t0); SamplerState s : register(s0); float4 main(float4 u : UV) : SV_Target { return t.Sample(s, u.xy); }
//@ old_cube.ps
TextureCube t : register(t0); SamplerState s : register(s0); float4 main(float4 u : UV) : SV_Target { return t.Sample(s, u.xyz); }
//@ old_volume.ps
Texture3D t : register(t0); SamplerState s : register(s0); float4 main(float4 u : UV) : SV_Target { return t.Sample(s, u.xyz); }
//@ old_targets.ps
void main(float4 u : UV, float4 k : COLOR, out float4 a : SV_Target0, out float4 b : SV_Target1, out float4 c : SV_Target2, out float4 d : SV_Target3) { a = float4(1, 0, 0, 1); b = float4(0, 1, 0, 1); c = float4(0, 0, 1, 1); d = k; }
//@ old_instance.vs
void main(float4 p : POS, float4 t : UV, float4 c : COLOR, float2 of : OFFSET, out float4 ot : UV, out float4 oc : COLOR, out float4 op : SV_Position) { ot = t; oc = c; op = float4(p.xy + of, p.zw); }
//@ old_background.ps
Texture2D fog : register(t0); Texture2D stars : register(t1); SamplerState s : register(s0);
float4 main(float4 u : UV) : SV_Target {
  float3 c = lerp(float3(.012, .02, .055), float3(.05, .025, .11), u.y) + V.rgb * .08 + V.rgb * fog.Sample(s, u.xy * float2(.6667, .375) + P.xy).r;
  c += stars.Sample(s, u.xy * float2(1.5556, .875) + float2(.23, P.z)).rgb; c += stars.Sample(s, u.xy * float2(3.1111, 1.75) + float2(.46, P.w)).rgb * .5; c += stars.Sample(s, u.xy * float2(4.6667, 2.625) + float2(.69, X)).rgb * .33; return float4(c, 1);
}
//@ old_sprite.ps
Texture2D look : register(t0); Texture2D mask : register(t1); SamplerState s : register(s0);
float4 main(float4 u : UV, float4 c : COLOR) : SV_Target { float4 k = look.Sample(s, u.xy); float2 m = mask.Sample(s, u.xy).rg; float a = m.x * c.a; return float4((k.rgb + c.rgb * k.a) * a, a * (1 - m.y)); }
//@ old_core.ps
Texture2D fx : register(t2); Texture2D mask : register(t1); SamplerState s : register(s0); SamplerState e : register(s1);
float4 main(float4 u : UV, float4 c : COLOR) : SV_Target { float a = mask.Sample(s, u.xy).r * c.a; return float4(fx.Sample(e, u.zw).rgb * a, a); }
