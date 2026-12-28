#include "district.hpp"
#include "atmosphere.hpp"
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
constexpr unsigned reference=24017u;
// A plan family comprises three successive complete rotations of the themes.
constexpr unsigned planSeed(Theme theme,unsigned i) {
    const auto seed=seedForTheme(reference,theme);
    return seed-(seed/themeCount%3u)*themeCount+i*themeCount;
}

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
void constructionPlans(Theme theme) {
    auto map=generateMap(seedForTheme(reference,theme));
    std::array<std::array<Outline,RoomCount>,3> plans{};
    for(unsigned i=0;i<plans.size();++i) {
        map.seed=planSeed(theme,i);
        assert(themeFor(map.seed)==theme);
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
    for(unsigned i=0;i<3;++i) {
        map.seed=planSeed(Theme::Brine,i);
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

void precipitationTest(Theme theme) {
    const auto air=atmosphereFor(theme);
    assert(air.theme==theme && std::abs(Vector3LengthSqr(air.sun)-1.f)<.005f);
    // One half of a street at each water height. Sample at a fractional
    // camera position so a particle cannot rely on integer tile alignment.
    Map map;
    for(int z=0;z<MapSize;++z)for(int x=0;x<MapSize/2;++x)map.tiles[z*MapSize+x]=Tile::Metal;
    const Vector3 center{MapSize*.5f+.31f,.62f,MapSize*.5f-.12f};
    const Vector3 axis=Vector3Normalize({1,1.51f,1});
    const Vector3 right=Vector3Normalize({1,0,-1}),up=Vector3CrossProduct(axis,right);
    auto draw=[&](float time,bool high) {
        std::array<Geo,2> batch;
        drawWeather(batch[0],batch[1],air,center,right,up,time,&map,high);
        const size_t n=batch[0].vertices.size()+batch[1].vertices.size();
        // No more than 4,200 weather triangles at full detail, independent
        // of map area. The smaller budget is exercised by the same call.
        assert(n>0 && n%3==0 && n<=3u*(high?4200u:2250u));
        int low=0,highStreet=0;
        for(const auto& g:batch)for(const auto& v:g.vertices) {
            assert(std::abs(Vector3LengthSqr(v.normal)-1.f)<.0005f);
            assert(std::abs(v.pos.x-center.x)<24.f && std::abs(v.pos.z-center.z)<24.f);
            assert(v.pos.y>FloodWaterY-.03f && v.pos.y<8.31f);
            assert(v.surface==unsigned(Surface::Unlit) && v.emission>=0.f && std::isfinite(v.emission));
            // Only the first vertex of each spray triangle is the impact.
            // A tip can also fade all the way to transparent at a cell edge.
            if(theme==Theme::Rain && !v.quad && v.u==0 && v.v==0) {
                if(v.pos.x<MapSize*.5f) {
                    assert(std::abs(v.pos.y-.011f)<.0001f);
                    ++highStreet;
                } else {
                    assert(std::abs(v.pos.y-(FloodWaterY+.011f))<.0001f);
                    ++low;
                }
            }
        }
        if(theme==Theme::Frost)assert(!batch[0].vertices.empty() && !batch[1].vertices.empty());
        if(theme==Theme::Rain)assert(low>0 && highStreet>0);
        return batch;
    };
    const auto full=draw(.731f,true),repeat=draw(.731f,true),moving=draw(.812f,true),low=draw(.731f,false);
    for(size_t i=0;i<full.size();++i) {
        const auto& v=full[i].vertices;
        if(v.empty())continue;
        assert(v.size()==repeat[i].vertices.size() && v.size()>low[i].vertices.size());
        for(size_t j=0;j<v.size();j+=37) {
            assert(Vector3DistanceSqr(v[j].pos,repeat[i].vertices[j].pos)<1.e-9f);
            assert(v[j].color.a==repeat[i].vertices[j].color.a);
        }
        assert(Vector3DistanceSqr(v[0].pos,moving[i].vertices[0].pos)>.00001f);
    }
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
    std::size_t snowOnProps=0,deep=0,shallow=0,transition=0;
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
                // Check the edges of the narrow signs as well as the large
                // corner lots. A pedestrian lane must have no solid details
                // between ankle height and the utility lines overhead.
                if((t==Theme::Frost || t==Theme::Rain) && vert.pos.y>.31f && vert.pos.y<3.f)
                    assert(!map.walkable({vert.pos.x,vert.pos.z},.15f));
            }
            if(p.emission>=.7f)++count.lit;
            if(t==Theme::Frost && p.surface==unsigned(Surface::Sand) && p.pos.y>.32f &&
               map.tile(int(p.pos.x),int(p.pos.z))==Tile::Block)++snowOnProps;
            if(t==Theme::Rain && p.surface==unsigned(Surface::Asphalt)) {
                assert(p.pos.y>=0 && p.pos.y<.01f);
                if(p.color.a>155)++deep;
                else if(p.color.a<96)++shallow;
                else ++transition;
            }
            if(p.surface!=static_cast<uint8_t>(Surface::Glass))continue;
            ++count.glass;
            if((t!=Theme::Brine && t!=Theme::Rain) || p.normal.y<.9999f)continue;
            const float waterline=t==Theme::Brine?-.375f:FloodWaterY;
            if(std::abs(p.pos.y-waterline)>.03f)continue;
            const auto& q=v[i+1];const auto& r=v[i+2];
            if(q.pos.y!=p.pos.y || r.pos.y!=p.pos.y)continue;
            // The canal pass is a horizontal, opaque mirror recessed from
            // the street. It may only appear on the far side of collision.
            assert(p.pos.y==waterline && p.color.a==255 && p.emission==0.f);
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
    if(t==Theme::Frost)assert(snowOnProps>100 && count.glass>100);
    if(t==Theme::Rain) {
        const auto road=deep+shallow+transition;
        assert(deep>road/5 && shallow>road/5 && transition>road/12);
    }
    if(t==Theme::Brine || t==Theme::Rain) {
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
    for(auto theme:{Theme::Frost,Theme::Rain})precipitationTest(theme);
    // A long, heavily built-up city on the 152 m plan. Exercise the original
    // triangle limit on this layout even in the fast run.
    if(!sweep)district(seedForTheme(reference,Theme::Salt)+2u*themeCount,false);
    for(unsigned i=0;i<themeCount;++i) {
        const Theme theme=Theme(i);
        constructionPlans(theme);
        std::size_t minTris=1400000,maxTris=0,maxLights=0;
        for(int j=0;j<n;++j) {
            auto seed=seedForTheme(reference,theme)+themeCount*unsigned(j);
            assert(themeFor(seed)==theme);
            const auto c=district(seed,!sweep);
            if(!sweep)assert(c==district(seed,false));
            minTris=std::min(minTris,c.triangles);
            maxTris=std::max(maxTris,c.triangles);
            maxLights=std::max(maxLights,c.lamps);
        }
        std::printf("%s (%d maps)  %zu to %zu static triangles, %zu peak lamps\n",
            themeName(theme),n,minTris,maxTris,maxLights);
    }
}
