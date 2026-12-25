//@ bn_full.vs
void main(uint id : SV_VertexID, uint inst : SV_InstanceID, out nointerpolation uint n : N, out float2 uv : UV, out float4 p : SV_Position) { uv = float2((id << 1) & 2, id & 2); n = inst; p = float4(uv.x * 2 - 1, 1 - uv.y * 2, 0, 1); }
//@ bn_fill.ps
float4 main(nointerpolation uint n : N) : SV_Target { return float4(n & 255u, (n >> 8) & 255u, 255, 255) / 255.; }
//@ bn_blend.ps
float4 main() : SV_Target { return 1 / 255.; }
//@ bn_tex.ps
Texture2D t : register(t0); SamplerState s : register(s0);
float4 main(nointerpolation uint n : N, float2 uv : UV) : SV_Target { float2 c = 0; for (int k = 0; k < 8; k++) c += t.Sample(s, uv * 1.37 + float2(k * .173, k * .291)).rg; return float4(c / 8, 0, 1); }
//@ bn_tri.vs
static const float2 k6[6] = {float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 0), float2(1, 1), float2(0, 1)};
void main(uint id : SV_VertexID, out nointerpolation float4 c : C, out float4 p : SV_Position) { uint q = id / 6; float2 k = (float2(q % 512, q / 512) + k6[id % 6]) / 256; c = float4(q & 255u, (q >> 8) & 255u, (q >> 16) & 255u, 255) / 255.; p = float4(k.x - 1, 1 - k.y, 0, 1); }
//@ bn_draw.vs
static const float2 k6[6] = {float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 0), float2(1, 1), float2(0, 1)};
void main(uint id : SV_VertexID, out nointerpolation float4 c : C, out float4 p : SV_Position) { uint q = A; float2 k = (float2(q % 64, q / 64) + k6[id % 6]) / 32; c = float4(q & 255u, (q >> 8) & 255u, 255, 255) / 255.; p = float4(k.x - 1, 1 - k.y, 0, 1); }
//@ bn_flat.ps
float4 main(nointerpolation float4 c : C) : SV_Target { return c; }
//@ bn_pipe.ps   K is defined differently every time, so no cache can answer
float4 main(nointerpolation uint n : N, float2 uv : UV) : SV_Target { float s = 0; for (uint i = 0; i < 12; i++) s += sin(uv.x * float(i + K % 97u)) * cos(uv.y * float(i * 3u + K % 89u)) / float(i + 1u); float4 o = float4(K & 255u, (K >> 8) & 255u, (K >> 16) & 255u, 255) / 255.; if (s > 1e6) o = s; return o; }
