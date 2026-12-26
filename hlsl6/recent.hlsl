// Features added to Direct3D 12 over the years.
//@ copy6.cs 6_0
StructuredBuffer<uint> a : register(t0); RWStructuredBuffer<uint> o : register(u0); [numthreads(64, 1, 1)] void main(uint3 i : SV_DispatchThreadID) { o[i.x] = a[i.x]; }
//@ views.vs 6_1
void main(uint id : SV_VertexID, uint view : SV_ViewID, out float4 c : COLOR, out float4 p : SV_Position) {   // view 0 fills the left half in red, view 1 the right half in green
  float2 q = float2((id & 1) + view, (id >> 1) * 2); p = float4(q - 1, 0, 1); p.y = -p.y; c = float4(view == 0, view == 1, 0, 1);
}
//@ views.ps 6_1
float4 main(float4 c : COLOR) : SV_Target { return c; }
//@ feedback.cs 6_5
Texture2D t : register(t0); FeedbackTexture2D<SAMPLER_FEEDBACK_MIN_MIP> f : register(u0); SamplerState s : register(s0);
[numthreads(4, 1, 1)] void main(uint i : SV_DispatchThreadID) { static const float mip[4] = {2, 0, 1, 3}; f.WriteSamplerFeedbackLevel(t, s, (float2(1 + (i & 1) * 4, 1 + (i >> 1) * 4) + .5) / 8, mip[i]); }
//@ strips.vs 6_0
void main(uint id : SV_VertexID, out float4 p : SV_Position) { float2 q = float2((id >> 2) * 32 + (id >> 1 & 1) * 16, A * 32 + (id & 1) * 32); p = float4(q.x / 32 - 1, 1 - q.y / 32, 0, 1); }   // two bars of 16 pixels with a gap between them
//@ strips.ps 6_0
float4 main() : SV_Target { return float4(1, 1, 1, 1); }
//@ coarse.vs 6_4
void main(uint id : SV_VertexID, out float4 p : SV_Position) { p = float4(id == 1 ? 3 : -1, id == 2 ? 3 : -1, 0, 1); }
//@ coarse.ps 6_4
float4 main(float4 p : SV_Position) : SV_Target { return float4(p.xy * 2, 0, 255) / 255; }
//@ graph.lib 6_8
struct Rec { uint at; }; RWStructuredBuffer<uint> o : register(u0);
[Shader("node")][NodeIsProgramEntry][NodeLaunch("broadcasting")][NodeDispatchGrid(1, 1, 1)][numthreads(8, 1, 1)]   // each record becomes eight, which the GPU itself passes on to the next node
void split(DispatchNodeInputRecord<Rec> r, uint i : SV_GroupThreadID, [MaxRecords(8)] NodeOutput<Rec> fill) { ThreadNodeOutputRecords<Rec> n = fill.GetThreadNodeOutputRecords(1); n.Get().at = r.Get().at + i * 8; n.OutputComplete(); }
[Shader("node")][NodeLaunch("broadcasting")][NodeDispatchGrid(1, 1, 1)][numthreads(8, 1, 1)]
void fill(DispatchNodeInputRecord<Rec> r, uint i : SV_GroupThreadID) { uint k = r.Get().at + i; o[k] = pat(k, 0); }
