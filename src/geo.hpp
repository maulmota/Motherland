#pragma once
#include <raylib.h>
#include <raymath.h>
#include <vector>
#include <cstdint>

namespace ml {
// Public art contract. sRGB color, additive emission measured in linear light.
// Sunlit paint ~0.0, illuminated armor .25, neon 2..6, plasma cores 8..20.
// All triangles are double-sided. Keep winding consistent for flat lighting.
enum class Surface : uint8_t { Default, Asphalt, Sand, Concrete, Metal, Ruin, Glass, Cloth, Skin, Unlit };
struct Mat {
    Color color;
    float emission;
    Surface surface;
    constexpr Mat(Color c = WHITE, float e=0, Surface s=Surface::Default)
        :color(c),emission(e),surface(s){}
    constexpr Mat(unsigned char r,unsigned char g,unsigned char b,unsigned char a=255)
        :color{r,g,b,a},emission(0),surface(Surface::Default){}
};
struct Light {
    Vector3 pos{};
    Color color{255,255,255,255};
    float radius{4}, intensity{1}; // metre falloff, peak linear-light multiplier
};
struct Vertex {
    Vector3 pos, normal;
    Color color;
    float emission;
    // Patch origin follows the emitted primitive even as the rig turns.
    // Four byte attributes share the former float surface slot.
    uint8_t surface{},u{},v{},quad{};
};
static_assert(sizeof(Vertex)==36);
struct Geo {
    std::vector<Vertex> vertices;
    void clear() { vertices.clear(); }
    void reserve(size_t count) { vertices.reserve(count); } // number of vertices
    void tri(Vector3 a,Vector3 b,Vector3 c,Mat material);
    void tri(Vector3 a,Vector3 b,Vector3 c,Mat ma,Mat mb,Mat mc);
    void quad(Vector3 a,Vector3 b,Vector3 c,Vector3 d,Mat material);
    void quad(Vector3 a,Vector3 b,Vector3 c,Vector3 d,Mat ma,Mat mb,Mat mc,Mat md);
    // Box dimensions are FULL size. Positive yaw rotates +X toward +Z.
    void box(Vector3 center,Vector3 size,Mat material,float yaw=0);
    // Arbitrarily oriented box, axes include HALF extents.
    void obox(Vector3 center,Vector3 halfX,Vector3 halfY,Vector3 halfZ,Mat material);
    void tube(Vector3 a,Vector3 b,float rA,float rB,Mat material,int sides=8,bool caps=true);
    void sphere(Vector3 center,float radius,Mat material,int sides=10,int rings=6);
    void ellipsoid(Vector3 center,Vector3 radii,Mat material,int sides=10,int rings=6,float yaw=0);
};
} // namespace ml
