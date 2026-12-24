// Everything a backend needs to draw one game frame. No graphics API types here.
#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

constexpr int kW = 1280, kH = 720;
enum Shape : uint32_t { S_RECT, S_CIRCLE, S_GLOW, S_SHIP, S_DRONE, S_FIGHTER, S_BOSS, S_BULLET, S_RING, S_ROCK, S_GLYPH, S_EFFECT, S_POWER, S_FLAME };
struct Sprite { float x, y, hx, hy, rot; uint32_t shape, p0, p1; glm::vec4 color; };
struct Cube { glm::mat4 model; glm::vec4 color; };
struct DrawList {
    std::vector<Sprite> sprites;
    std::vector<Cube> cubes;      // 3D layer, drawn behind the sprites
    glm::mat4 viewProj{1};
    float time = 0, warp = 0, shake = 0;
    int sector = 1;
    glm::vec3 tint{0};           // background colour of the sector
};
