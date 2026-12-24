// The one place that defines sectors. Adding a row adds a sector to the game, CLI and reports.
#pragma once
#include <array>
#include <glm/glm.hpp>
struct SectorInfo { const char* name; glm::vec3 tint; };
inline constexpr std::array kSectors{
    SectorInfo{"LAUNCH BAY", {.05f, .12f, .28f}}, SectorInfo{"ASTEROID BELT", {.22f, .13f, .07f}}, SectorInfo{"NEBULA", {.32f, .06f, .34f}},
    SectorInfo{"WARP GATE", {.03f, .27f, .3f}}, SectorInfo{"ION STORM", {.12f, .15f, .42f}}, SectorInfo{"MOTHERSHIP", {.33f, .07f, .07f}},
    SectorInfo{"EVENT HORIZON", {.3f, .2f, .02f}}, SectorInfo{"DEEP FIELD", {.05f, .28f, .16f}}, SectorInfo{"DRY DOCK", {.2f, .22f, .26f}},
    SectorInfo{"NOVA CORE", {.4f, .3f, .1f}}, SectorInfo{"OUTER RIM", {.08f, .2f, .4f}}, SectorInfo{"XENOTECH", {.25f, .4f, .05f}},
};
inline constexpr int kSectorCount = (int)kSectors.size();
inline const SectorInfo& sectorInfo(int s) { return kSectors[(size_t)(s < 1 ? 0 : s > kSectorCount ? kSectorCount - 1 : s - 1)]; }
