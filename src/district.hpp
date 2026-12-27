#pragma once
#include "geo.hpp"
#include "map.hpp"
#include <vector>

namespace ml {

// Bounds include the entire silhouette of every mesh assigned to this chunk.
struct DistrictChunk {
    Vector3 center{};
    float radius{};
    Geo geo;
};

// All district geometry and spill lights are immutable for a given run.
void buildDistrict(const Map& map, std::vector<DistrictChunk>& chunks, std::vector<Light>& lights);

// Floor mesh vertices are at integer multiples of 1/RoadSubdivisions metres.
// Quads split from low X, low Z to high X, high Z. Excludes props and decals.
inline constexpr int RoadSubdivisions=4;
float roadVertexHeight(const Map& map, Vec2 p);

// Cache these positions when the level changes. viewAxis points toward the camera.
std::vector<Vector3> districtVents(const Map& map);
void drawDistrictAir(Geo& additive, const std::vector<Vector3>& vents, Vector3 cameraTarget,
                     Vector3 viewAxis, float seconds);

} // namespace ml
