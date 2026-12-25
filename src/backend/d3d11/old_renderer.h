// Draws the game below feature level 11_0, where shaders cannot read structured buffers.
// The CPU builds every vertex, and the sprite shapes, fog and stars come from textures made at the start.
#pragma once
#include "backend/d3d11/dx.h"

namespace dx {
struct OldVertex { glm::vec4 pos, uv, color; };                  // uv: xy in the texture atlas, zw within the sprite
class OldRenderer {
public:
    explicit OldRenderer(Env&);
    void draw(Ctx, const Tex& scene, const Tex& depth, const DrawList&, ID3D11ShaderResourceView* core);
    static void layout(Env&, Pipe&);                             // the vertex layout of old_vertex.vs
    static ComPtr<ID3D11Buffer> fullScreen(Env&, Pipe&);         // three vertices that cover the target; also sets the layout
private:
    Env& e_; Pipe bg_, cube_, sprite_, core_; ComPtr<ID3D11Buffer> vb_, full_; ComPtr<ID3D11SamplerState> wrap_, clamp_; Tex look_, mask_, fog_, stars_, blank_; std::vector<OldVertex> v_;
};
}
