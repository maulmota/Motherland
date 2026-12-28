#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ml {

struct Vec2 {
    float x{}, z{};
    constexpr Vec2 operator+() const { return *this; }
    constexpr Vec2 operator-() const { return {-x, -z}; }
    constexpr Vec2& operator+=(Vec2 b) { x += b.x; z += b.z; return *this; }
    constexpr Vec2& operator-=(Vec2 b) { x -= b.x; z -= b.z; return *this; }
    constexpr Vec2& operator*=(float f) { x *= f; z *= f; return *this; }
    constexpr Vec2& operator/=(float f) { x /= f; z /= f; return *this; }
    constexpr bool operator==(const Vec2&) const = default;
};

constexpr Vec2 operator+(Vec2 a, Vec2 b) { return a += b; }
constexpr Vec2 operator-(Vec2 a, Vec2 b) { return a -= b; }
constexpr Vec2 operator*(Vec2 a, float f) { return a *= f; }
constexpr Vec2 operator*(float f, Vec2 a) { return a *= f; }
constexpr Vec2 operator/(Vec2 a, float f) { return a /= f; }
constexpr float dot(Vec2 a, Vec2 b) { return a.x*b.x + a.z*b.z; }
constexpr float lengthSq(Vec2 v) { return dot(v, v); }
inline float length(Vec2 v) { return std::sqrt(lengthSq(v)); }
inline float dist(Vec2 a, Vec2 b) { return length(a-b); }
inline Vec2 normalized(Vec2 v) { const float d = length(v); return d > 1e-6f ? v/d : Vec2{}; }
inline Vec2 dir(float yaw) { return {std::cos(yaw), std::sin(yaw)}; }
inline float yaw(Vec2 v) { return std::atan2(v.z, v.x); }

inline constexpr int MapSize = 152;
inline constexpr int RoomCount = 5;
enum class Tile : std::uint8_t { Void, Sand, Asphalt, Concrete, Metal, Pit, Ruin, Block };
constexpr bool isFloor(Tile tile) {
    return tile == Tile::Sand || tile == Tile::Asphalt || tile == Tile::Concrete || tile == Tile::Metal;
}

enum class PropKind : std::uint8_t { Tower, Overpass, Kiosk, Vehicle, Sign, Rubble, Rock, Pylon };
struct Prop {
    Vec2 center{}, half{}; // Half-extents on world X/Z. Footprints occupy Block tiles exactly.
    PropKind kind{};
    std::uint32_t seed{};
    float yaw{}; // Facing in radians, 0 along +X. A quarter turn faces along +Z.
    int room{-1}; // Nearest arena, -1 for road furniture.
};
struct Room {
    Vec2 center{};
    float radius{};
};

struct Map {
    std::array<Tile, MapSize*MapSize> tiles{};
    std::array<Room, RoomCount> rooms{};
    Vec2 spawn{};
    std::vector<Vec2> stashes;
    std::vector<Prop> props;
    std::uint32_t seed{};

    // Ordered, even-length polylines. The midpoint of each central segment
    // clears a four metre radius for a fight away from the room triggers.
    std::array<std::vector<Vec2>, RoomCount-1> roads;
    std::array<Room,RoomCount-1> sites{}; // Both straight legs to rooms[i] and rooms[i+1] clear 2 m.
    constexpr Tile tile(int x, int z) const {
        return x >= 0 && z >= 0 && x < MapSize && z < MapSize ? tiles[z*MapSize+x] : Tile::Void;
    }
    bool walkable(Vec2 p, float r = 0.38f) const;
    Vec2 move(Vec2 p, Vec2 delta, float r = 0.38f) const;
    Vec2 nearestFree(Vec2 p, float r = 0.38f) const;
    bool clearSegment(Vec2 from, Vec2 to, float r = 0.0f) const;
    Vec2 pathWaypoint(Vec2 from, Vec2 to, float r = 0.38f) const;
};

Map generateMap(std::uint32_t seed);

} // namespace ml
