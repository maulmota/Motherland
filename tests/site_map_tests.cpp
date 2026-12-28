#include "map.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>

using namespace ml;

namespace {
std::uint32_t seed;
int edge;
void fail(const char* expression,int line) {
    std::fprintf(stderr,"site map test failed at line %d seed %u link %d: %s\n",line,seed,edge,expression);
    std::exit(1);
}
#define CHECK(expr) do { if(!(expr)) fail(#expr,__LINE__); } while(false)

float clearance(Vec2 p,Vec2 a,Vec2 b) {
    const Vec2 d=b-a;
    const float t=std::clamp(dot(p-a,d)/lengthSq(d),0.f,1.f);
    return dist(p,a+d*t);
}

bool crosses(Vec2 a,Vec2 b,Vec2 c,Vec2 d) {
    const auto side=[](Vec2 v,Vec2 w){ return v.x*w.z-v.z*w.x; };
    return side(b-a,c-a)*side(b-a,d-a)<0 && side(d-c,a-c)*side(d-c,b-c)<0;
}

void leg(const Map& map,Vec2 a,Vec2 b) {
    // A small crew should be able to take each leg on either side of
    // the drawn line. The pilot can use the two endpoints directly.
    CHECK(map.clearSegment(a,b,2.f));
    CHECK(map.pathWaypoint(a,b)==b);
    CHECK(dist(map.move(a,b-a,2.f),b)<.001f);
    CHECK(map.clearSegment(b,a,2.f));
}

void approach(std::uint32_t example,float step) {
    seed=example;
    edge=RoomCount-2;
    const auto map=generateMap(seed);
    const Vec2 goal=map.sites[edge].center;
    const auto& boss=map.rooms.back();
    // Approach from both sides of cover at the edge of the cleared room.
    // A changed seed layout must still exercise a blocked line of sight.
    const Vec2 out=normalized(goal-map.rooms[edge].center);
    const Vec2 side{-out.z,out.x};
    int blocked=0;
    for(float sign:{-1.f,1.f}) {
        Vec2 start=map.rooms[edge].center+side*(sign*8.5f);
        CHECK(map.walkable(start));
        if(!map.clearSegment(start,goal,.38f)) ++blocked;
        for(int n=0;n<500 && dist(start,goal)>.001f;++n) {
            const Vec2 via=map.pathWaypoint(start,goal);
            CHECK(map.clearSegment(start,via,.38f));
            const Vec2 next=map.move(start,normalized(via-start)*std::min(dist(via,start),step));
            CHECK(dist(start,next)>.00001f);
            CHECK(clearance(boss.center,start,next)>.85f*boss.radius);
            start=next;
        }
        CHECK(dist(start,goal)<=.001f);
    }
    CHECK(blocked>0);
}

void checkSites(const Map& map) {
    CHECK(map.stashes.size()==2);
    int caches[2]{},loops[2]{};
    for(edge=0;edge<RoomCount-1;++edge) {
        const Room& site=map.sites[edge];
        const Vec2 c=site.center, a=map.rooms[edge].center, b=map.rooms[edge+1].center;
        CHECK(site.radius==6.f && map.walkable(c,site.radius));
        CHECK(map.tile(int(c.x),int(c.z))==Tile::Metal);
        unsigned materials=0;
        for(int z=-6;z<=6;++z) for(int x=-6;x<=6;++x)
            if(x*x+z*z<=36) materials|=1u<<unsigned(map.tile(int(c.x)+x,int(c.z)+z));
        CHECK(std::popcount(materials)>=3);
        leg(map,a,c);
        leg(map,c,b);

        // A blocked line of sight from the edge of a cleared fight must
        // not send the pilot through the next room to reach the terminal.
        const float triggerRadius=.85f*map.rooms[edge+1].radius;
        for(Vec2 offset:{Vec2{4,4},Vec2{-4,4},Vec2{-4,-4},Vec2{4,-4}}) {
            const Vec2 start=a+offset, via=map.pathWaypoint(start,c);
            CHECK(map.clearSegment(start,via,.38f) && map.clearSegment(via,c,.38f));
            CHECK(clearance(b,start,via)>triggerRadius);
            if(via!=c) CHECK(clearance(b,via,c)>triggerRadius);
        }

        // The bypass is usable even if the main road's centre is closed.
        // Check the actual bend, including a half-cell midpoint on odd spans.
        const auto& link=map.roads[edge];
        const auto half=link.size()/2;
        const Vec2 mid=.5f*(link[half-1]+link[half]);
        CHECK(clearance(mid,a,c)>7.f && clearance(mid,c,b)>7.f);
        CHECK(dist(mid,c)>17.f && dist(mid,c)<33.f);
        CHECK(map.walkable(mid,4.f));
        if(map.clearSegment(mid,c,1.55f)) {
            // A party can run from the previous room along the main road,
            // across to the site and home without entering another room.
            CHECK(map.clearSegment(c,mid,1.55f));
            for(int k=0;k<RoomCount;++k) {
                const auto& room=map.rooms[k];
                CHECK(clearance(room.center,mid,c)>.85f*room.radius+1.55f);
                if(k==edge) continue;
                for(std::size_t j=1;j<=half;++j)
                    CHECK(clearance(room.center,link[j-1],j==half ? mid : link[j])>.85f*room.radius);
            }
            ++loops[edge/2];
        }
        const bool swap=std::abs((b-a).x)<std::abs((b-a).z);
        const int side=(swap ? (c-mid).x : (c-mid).z)<0 ? -1 : 1;
        for(int w:{3,4}) {
            int bars=0;
            for(int x=-3;x<=3;++x) {
                const Tile tile=map.tile(int(c.x)+(swap ? side*w : x),int(c.z)+(swap ? x : side*w));
                CHECK(tile==Tile::Asphalt || tile==Tile::Concrete);
                if(tile==Tile::Concrete) ++bars;
            }
            CHECK(bars==edge+1);
        }
        for(const auto& road:map.roads) for(std::size_t j=1;j<road.size();++j) {
            CHECK(clearance(c,road[j-1],road[j])>=site.radius+2.f);
            for(Vec2 end:{a,b}) CHECK(!crosses(c,end,road[j-1],road[j]));
        }
        for(int i=0;i<RoomCount;++i) {
            const Room& room=map.rooms[i];
            const float trigger=.85f*room.radius;
            CHECK(dist(room.center,c)>trigger+site.radius);
            if(i!=edge) CHECK(clearance(room.center,a,c)>trigger);
            if(i!=edge+1) CHECK(clearance(room.center,c,b)>trigger);
        }
        for(int i=0;i<RoomCount-1;++i) if(i!=edge) {
            const Vec2 other=map.sites[i].center;
            CHECK(dist(other,c)>=21.f);
            CHECK(clearance(other,a,c)>11.f && clearance(other,c,b)>11.f);
            for(Vec2 end:{a,b}) for(int k:{i,i+1}) CHECK(!crosses(c,end,other,map.rooms[k].center));
        }
        for(Vec2 cache:map.stashes) if(dist(c,cache)<=site.radius) {
            CHECK(dist(c,cache)>=3.5f && map.clearSegment(c,cache,2.f));
            ++caches[edge/2];
        }
    }
    CHECK(caches[0]==1 && caches[1]==1);
    CHECK(loops[0]>=1 && loops[1]>=1);
}
}

int main(int argc,char** argv) {
    approach(1u,.13f);
    approach(2752156464u,.63f);
    approach(24021u,.13f);
    approach(24022u,.63f);
    const int count=argc>1 ? std::max(1,std::atoi(argv[1])) : 128;
    // Include tight zigzags, folded waterfronts, an old crossing pair, an
    // impossible set of banks and a map using the fallback quay.
    constexpr std::uint32_t fixtures[]{0u,0xffffffffu,24017u,24018u,24019u,24020u,24021u,24022u,
                                       24034u,3816266640u,2734062869u,3066443385u,
                                       3423894628u,2142016285u,2128677677u,2254357440u,2388162210u,3921659029u};
    for(int i=0;i<count;++i) {
        seed=argc>2 ? std::uint32_t(std::strtoul(argv[2],nullptr,0))+std::uint32_t(i)
                    : (i<int(std::size(fixtures)) ? fixtures[i] : std::uint32_t(i)*0x9e3779b9u);
        const auto map=generateMap(seed);
        checkSites(map);
        const auto peer=generateMap(seed);
        for(edge=0;edge<RoomCount-1;++edge) {
            CHECK(peer.sites[edge].center==map.sites[edge].center);
            CHECK(peer.sites[edge].radius==map.sites[edge].radius);
        }
    }
    std::printf("Site maps OK | %d seeds, four open forks, road loops, approach, return, activation and caches\n",count);
}

