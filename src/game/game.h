// Fixed-timestep (60 Hz) shooter simulation. Fully determined by seed + inputs.
#pragma once
#include "game/drawlist.h"
#include <string>
#include <vector>

struct Input { float mx = 0, my = 0; bool fire = false; };
struct Hud {
    std::vector<uint8_t> cells;            // per test: 0 pending, 1 pass, 2 fail, 3 skip, 4 active
    std::string feature, status, device, progress;   // device: the API and driver being tested; progress: replaces the covered/left line
    double fps = 0; bool demo = false;
};
class Game {
public:
    explicit Game(uint64_t seed);
    void tick(Input in);
    Input autopilot() const;
    void startSector(int s, int warpTicks);
    void featureBegin();
    void featureEnd(int result);           // 1 pass, 2 fail, 3 skip
    void spawnBoss();
    void retreatBoss();
    bool bossAlive() const { return boss_.hp > 0; }
    void victory();
    void draw(DrawList& d, const Hud& h) const;
    uint64_t hash() const;
    int score = 0, deaths = 0;
private:
    struct Ent { float x = 0, y = 0, vx = 0, vy = 0, r = 0; int hp = 0, kind = 0, t = 0; float rot = 0; };
    struct Part { float x, y, vx, vy, life, max, size; glm::vec4 c; };
    struct Pop { float x, y; int t; std::string s; glm::vec4 c; };
    uint32_t rnd(); float rf(float a, float b);
    void boom(float x, float y, glm::vec4 c, int n, float sp);
    void shootAt(float x, float y, float speed, float spread);
    void kill(Ent& e);
    void hitPlayer();
    void pop(float x, float y, std::string s, glm::vec4 c) { pops_.push_back({x, y, 0, std::move(s), c}); }
    uint64_t rng_;
    int t_ = 0, sector_ = 1, warp_ = 0, warpLen_ = 1, cool_ = 0, inv_ = 0, combo_ = 0, comboT_ = 0, power_ = 1, lives_ = 3, shake_ = 0;
    bool victory_ = false;
    float px_ = kW / 2.f, py_ = 600, tilt_ = 0;
    Ent core_, boss_;
    std::vector<Ent> foes_, shots_, bullets_, items_;
    std::vector<Part> parts_; std::vector<Pop> pops_;
};
void drawText(DrawList& d, float x, float y, float px, const std::string& s, glm::vec4 c, bool center = false);
