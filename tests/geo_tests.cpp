#include "district.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {
using namespace ml;

bool finitePoint(Vector3 p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

void checkVertex(const Vertex& v) {
    assert(finitePoint(v.pos) && finitePoint(v.normal));
    assert(std::abs(Vector3LengthSqr(v.normal)-1.f)<.0005f);
    assert(std::isfinite(v.emission) && v.emission>=0);
    assert(v.surface>=0 && v.surface<=float(Surface::Unlit));
}

void primitives() {
    Geo geo;
    // Collapsed contacts should never create NaN normals.
    geo.tri({0,0,0},{0,0,0},{1,0,0},WHITE);
    geo.tube({1,1,1},{1,1,1},1,1,WHITE);
    assert(geo.vertices.empty());

    Mat red{RED,2,Surface::Unlit},blue{BLUE,.5f,Surface::Glass};
    geo.quad({0,0,0},{0,0,1},{1,0,1},{1,0,0},red,blue,blue,red);
    assert(geo.vertices.size()==6 && geo.vertices[0].normal.y>.999f);
    assert(geo.vertices[0].emission==2 && geo.vertices[1].emission==.5f);
    assert(geo.vertices[5].surface==float(Surface::Unlit));
    geo.clear();
    geo.obox({0,0,0},{1,0,0},{0,2,0},{0,0,3},WHITE);
    assert(geo.vertices.size()==36);
    for(const auto& v:geo.vertices) assert(Vector3DotProduct(v.pos,v.normal)>.99f);
    geo.tube({0,0,0},{0,2,0},.3f,0,WHITE,7);
    geo.tube({0,0,0},{1,0,0},.2f,.3f,WHITE,7);
    geo.ellipsoid({0,0,0},{1,2,3},WHITE,9,5,.43f);
    for(const auto& v:geo.vertices) checkVertex(v);
}

// Compare fields explicitly. Padding and math-library rounding across platforms
// are not part of the presentation contract.
void repeat(const Map& map,const std::vector<DistrictChunk>& chunks,
            const std::vector<Light>& lights) {
    std::vector<DistrictChunk> again;
    std::vector<Light> lamps;
    buildDistrict(map,again,lamps);
    assert(chunks.size()==again.size() && lights.size()==lamps.size());
    for(size_t i=0;i<chunks.size();++i) {
        const auto& a=chunks[i].geo.vertices;
        const auto& b=again[i].geo.vertices;
        assert(a.size()==b.size());
        for(size_t j=0;j<a.size();j+=73) {
            assert(Vector3DistanceSqr(a[j].pos,b[j].pos)<1.e-10f);
            assert(Vector3DistanceSqr(a[j].normal,b[j].normal)<1.e-10f);
            assert(a[j].emission==b[j].emission && a[j].surface==b[j].surface);
            assert(a[j].color.r==b[j].color.r && a[j].color.g==b[j].color.g &&
                   a[j].color.b==b[j].color.b && a[j].color.a==b[j].color.a);
        }
    }
    for(size_t i=0;i<lamps.size();++i) {
        assert(Vector3DistanceSqr(lights[i].pos,lamps[i].pos)<1.e-10f);
        assert(lights[i].radius==lamps[i].radius && lights[i].intensity==lamps[i].intensity);
    }
}

void district(std::uint32_t seed,bool twice) {
    const auto map=generateMap(seed);
    std::vector<Light> lights;
    std::vector<DistrictChunk> chunks;
    buildDistrict(map,chunks,lights);
    size_t triangles=0,mixed=0,checkedRoadPoints=0;
    for(const auto& chunk:chunks) {
        assert(finitePoint(chunk.center) && chunk.radius>0 && std::isfinite(chunk.radius));
        const auto& vertices=chunk.geo.vertices;
        assert(!vertices.empty() && vertices.size()%3==0);
        triangles+=vertices.size()/3;
        float radiusSquared=chunk.radius*chunk.radius;
        for(const auto& vertex:vertices) {
            checkVertex(vertex);
            assert(Vector3DistanceSqr(vertex.pos,chunk.center)<=radiusSquared);
            if(vertex.surface!=float(Surface::Asphalt) || vertex.color.a==255 || !vertex.color.a) continue;
            // Crossing from a puddle into a dune must include a graded edge.
            if((++mixed%191)!=0)continue;
            Vec2 p{vertex.pos.x,vertex.pos.z};
            assert(std::abs(roadVertexHeight(map,p)-vertex.pos.y)<1.e-4f);
            ++checkedRoadPoints;
        }
    }
    assert(checkedRoadPoints>1 && triangles>0 && triangles<=1400000);
    assert(!lights.empty());
    for(const auto& l:lights) {
        assert(finitePoint(l.pos) && std::isfinite(l.radius) && std::isfinite(l.intensity));
        assert(l.radius>0 && l.intensity>0);
    }

    auto vents=districtVents(map);
    assert(vents.size()>=RoomCount*2);
    for(auto v:vents) {
        assert(finitePoint(v));
        if(v.y<1.f) {
            Vec2 p{v.x,v.z};
            assert(map.walkable(p,.1f) && v.y>roadVertexHeight(map,p));
        }
    }
    Geo smoke;
    Vector3 axis=Vector3Normalize({1,1.42f,1});
    for(int i=0;i<RoomCount;++i) {
        auto p=map.rooms[i].center;
        smoke.clear();
        drawDistrictAir(smoke,vents,{p.x,.61f,p.z},axis,i*.913f);
        assert(!smoke.vertices.empty());
        for(const auto& v:smoke.vertices) checkVertex(v);
    }
    smoke.clear();
    drawDistrictAir(smoke,vents,{-500,.61f,-500},axis,31.f);
    assert(smoke.vertices.empty());
    if(twice) repeat(map,chunks,lights);
    std::printf("Seed %u produced %zu chunks, %zu triangles and %zu lights\n",
                seed,chunks.size(),triangles,lights.size());
}
} // namespace

int main() {
    primitives();
    district(24017,true);
    district(730,false);
    district(91,false);
}
