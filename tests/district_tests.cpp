#include "district.hpp"
#include "themes.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string_view>
#include <vector>

using namespace ml;

namespace {
struct Counts {
    std::size_t chunks{},triangles{},lamps{},water{},lit{},glass{};
    std::vector<std::array<float,12>> samples;
    bool operator==(const Counts&) const = default;
};

// Exercise the new corner props with the same three-metre walk-around
// clearance as the actual map. Ignore tiny surface debris below a boot.
void occupiedLots(const Map& map,const std::vector<DistrictChunk>& chunks) {
    for(size_t i=RoomCount;i<map.props.size();++i) {
        const auto& p=map.props[i];
        const bool corner=p.room>=0 && p.half==Vec2{1.5f,1.5f} && p.kind!=PropKind::Pylon;
        const bool shelter=p.room<0 && p.kind==PropKind::Kiosk &&
            std::any_of(map.stashes.begin(),map.stashes.end(),[&](Vec2 q){return dist(q,p.center)<8.f;});
        if(!corner && !shelter)continue;
        float highest=0.f;
        size_t cloth=0;
        for(const auto& c:chunks) {
            if(dist(p.center,{c.center.x,c.center.z})>c.radius+3.f)continue;
            for(const auto& v:c.geo.vertices) {
                const auto q=v.pos;
                if(q.y<.31f)continue;
                float over=std::max(std::abs(q.x-p.center.x)-p.half.x,std::abs(q.z-p.center.z)-p.half.z);
                if(over>0) {
                    // A cable can cross high above the corner. Nothing at
                    // actor height should spill into the adjacent passage.
                    if(corner && over<.36f)assert(q.y>3.f);
                    continue;
                }
                highest=std::max(highest,q.y);
                if(v.surface==uint8_t(Surface::Cloth))++cloth;
            }
        }
        if(corner)assert(highest>.73f && highest<1.6f);
        if(shelter)assert(cloth>=48);
    }
}

// Hold the layout, footprint transforms and prop seeds still. A change to
// colour, sand or adjacent street furniture cannot count as a new skyline.
using Outline=std::array<std::uint64_t,16>;
void constructionPlans(unsigned biome) {
    auto map=generateMap(24017u+biome);
    std::array<std::array<Outline,RoomCount>,3> plans{};
    for(unsigned i=0;i<plans.size();++i) {
        map.seed=24013u+biome+4*i;
        std::vector<DistrictChunk> chunks;
        std::vector<Light> lamps;
        buildDistrict(map,chunks,lamps);
        for(int r=0;r<RoomCount;++r) {
            const auto& p=map.props[r];
            assert(p.room==r);
            auto& shape=plans[i][r];
            for(const auto& c:chunks) {
                if(dist(p.center,{c.center.x,c.center.z})>c.radius+4.f)continue;
                for(const auto& v:c.geo.vertices) {
                    const Vec2 d{v.pos.x-p.center.x,v.pos.z-p.center.z};
                    if(v.pos.y<.48f || std::abs(d.x)>=p.half.x || std::abs(d.z)>=p.half.z)continue;
                    const int column=std::clamp(int(8.f+8.f*(d.x-d.z)/(p.half.x+p.half.z)),0,15);
                    shape[column]|=std::uint64_t{1}<<std::min(63,int(v.pos.y*8.f));
                }
            }
            for(unsigned k=0;k<i;++k) {
                int changed=0;
                for(size_t j=0;j<shape.size();++j)changed+=std::popcount(shape[j]^plans[k][r][j]);
                assert(changed>=5);
            }
        }
    }
}

// A single unbroken bridge in open water. Verify that a wire really spans
// the lane and that neither its supports nor a raised crossbar block it.
void bridge(int halfWidth) {
    Map map;
    const Vec2 from{20.5f,54.5f},to{76.5f,54.5f};
    map.rooms[0]={from,11.f};
    map.rooms[1]={to,11.f};
    for(int r=2;r<RoomCount;++r)map.rooms[r]={{20.5f+(r-2)*30.f,91.5f},11.f};
    map.roads[0]={from,to};
    for(int x=10;x<=86;++x)for(int z=54-halfWidth;z<=54+halfWidth;++z)
        map.tiles[z*MapSize+x]=Tile::Metal;
    int overhead=0;
    for(unsigned seed:{24014u,24018u,24022u}) {
        map.seed=seed;
        std::vector<DistrictChunk> chunks;
        std::vector<Light> lights;
        buildDistrict(map,chunks,lights);
        bool cable=false;
        for(const auto& c:chunks)for(const auto& v:c.geo.vertices) {
            const auto q=v.pos;
            if(q.x<31 || q.x>66 || !map.walkable({q.x,q.z},.16f))continue;
            assert(q.y<.21f || q.y>3.65f);
            if(q.y>3.65f && std::abs(q.z-from.z)<.74f)cable=true;
        }
        if(cable)++overhead;
    }
    assert(overhead==1);
}

Counts district(std::uint32_t seed,bool full) {
    const Theme t=themeFor(seed);
    const auto map=generateMap(seed);
    const auto original=map.tiles;
    std::vector<DistrictChunk> chunks;
    std::vector<Light> lamps;
    buildDistrict(map,chunks,lamps);
    assert(original==map.tiles && map.seed==seed);
    occupiedLots(map,chunks);
    Counts count{};
    count.chunks=chunks.size();
    count.lamps=lamps.size();
    std::array<unsigned,MapSize*MapSize> wet{};
    for(const auto& chunk:chunks) {
        const auto& v=chunk.geo.vertices;
        assert(!v.empty() && v.size()%3==0);
        assert(chunk.radius>0 && std::isfinite(chunk.radius));
        count.triangles+=v.size()/3;
        for(std::size_t i=0;i<v.size();i+=3) {
            const auto& p=v[i];
            // Coordinates, palette and materials belong to the static mesh.
            // Check all vertices in the regular test, sample in a long sweep.
            if(i%193==0)count.samples.push_back({p.pos.x,p.pos.y,p.pos.z,p.normal.x,p.normal.y,p.normal.z,p.emission,
                float(p.surface),float(p.color.r),float(p.color.g),float(p.color.b),float(p.color.a)});
            if(full || i%193==0)for(int j=0;j<3;++j) {
                const auto& vert=v[i+j];
                assert(Vector3DistanceSqr(vert.pos,chunk.center)<=chunk.radius*chunk.radius);
                assert(std::abs(Vector3LengthSqr(vert.normal)-1.f)<.0005f);
                assert(std::isfinite(vert.emission) && vert.emission>=0);
            }
            if(p.emission>=.7f)++count.lit;
            if(p.surface!=static_cast<uint8_t>(Surface::Glass))continue;
            ++count.glass;
            if(p.pos.y<-.405f || p.pos.y>-.345f || p.normal.y<.9999f)continue;
            const auto& q=v[i+1];const auto& r=v[i+2];
            if(t!=Theme::Brine || q.pos.y!=p.pos.y || r.pos.y!=p.pos.y)continue;
            // The canal pass is a horizontal, opaque mirror recessed from
            // the street. It may only appear on the far side of collision.
            assert(p.pos.y==-.375f && p.color.a==255 && p.emission==0.f);
            const int x=int(std::floor((p.pos.x+q.pos.x+r.pos.x)/3));
            const int z=int(std::floor((p.pos.z+q.pos.z+r.pos.z)/3));
            assert(!isFloor(map.tile(x,z)) && map.tile(x,z)!=Tile::Block);
            if(x>=0 && x<MapSize && z>=0 && z<MapSize)++wet[z*MapSize+x];
            ++count.water;
        }
    }
    assert(count.triangles>0 && count.triangles<=900000);
    assert(count.lamps>0 && count.lamps<=384 && count.lit>0);
    for(const auto& l:lamps) {
        assert(std::isfinite(l.pos.x) && std::isfinite(l.pos.y) && std::isfinite(l.pos.z));
        assert(std::isfinite(l.radius) && l.radius>0 && std::isfinite(l.intensity) && l.intensity>0);
    }
    if(t==Theme::Brine) {
        assert(count.water>0);
        for(int i=0;i<MapSize*MapSize;++i) {
            if(map.tiles[i]==Tile::Pit)assert(wet[i]==2);
            else assert(wet[i]==0 || wet[i]==2);
        }
    }
    if(t==Theme::Glass)assert(count.glass>100);
    const auto vents=districtVents(map);
    assert(vents.size()>=2*RoomCount);
    if(t!=Theme::Salt)assert(vents.size()==2*RoomCount);
    for(auto v:vents) {
        if(v.y>=1.f)continue;
        assert(map.walkable({v.x,v.z},.1f));
        assert(v.y>roadVertexHeight(map,{v.x,v.z}));
    }
    return count;
}
}

int main(int argc,char** argv) {
    const bool sweep=argc==2 && std::string_view(argv[1])=="--sweep";
    const int n=sweep?32:1;
    bridge(2);
    bridge(6);
    for(unsigned i=0;i<4;++i) {
        constructionPlans(i);
        std::size_t minTris=1400000,maxTris=0,maxLights=0;
        for(int j=0;j<n;++j) {
            auto seed=24017u+i+4u*unsigned(j);
            const auto c=district(seed,!sweep);
            if(!sweep)assert(c==district(seed,false));
            minTris=std::min(minTris,c.triangles);
            maxTris=std::max(maxTris,c.triangles);
            maxLights=std::max(maxLights,c.lamps);
        }
        std::printf("%s (%d maps)  %zu to %zu static triangles, %zu peak lamps\n",
            themeName(themeFor(24017u+i)),n,minTris,maxTris,maxLights);
    }
}
