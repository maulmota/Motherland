#include "map.hpp"
#include "themes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <unordered_set>

using namespace ml;

namespace {
std::uint32_t currentSeed=0;
void fail(const char* check,int line) {
    std::fprintf(stderr,"map test failed at line %d seed %u: %s\n",line,currentSeed,check);
    std::exit(1);
}
#define CHECK(expr) do { if(!(expr)) fail(#expr,__LINE__); } while(false)
constexpr int N=MapSize;
constexpr int Count=N*N;
constexpr bool integrationSeed(std::uint32_t seed) {
    return seed>=24017u && seed<24017u+themeCount;
}

struct Fixture { std::uint32_t seed; std::uint64_t layout; };
constexpr std::array<Fixture,28> fixtures{{
    {0u,0x6be7609d3f32256dULL}, {0xffffffffu,0xba5a0673e930f13eULL},
    {1919u,0x168cd1dd21cf9af5ULL}, {78u,0xe0a05d55d5977ae2ULL},
    // Four route families, each ordered Salt through Rain.
    {24017u,0xd29d8efe4e541761ULL}, {24018u,0x49e56a89e84864f4ULL},
    {24019u,0xa5928e06462036b4ULL}, {24020u,0xe935dcdc4b94dc15ULL},
    {24021u,0x2c0cb3465e9c8bf6ULL}, {24022u,0x918a50ff9871c07fULL},
    {24035u,0xe652db1f967129c6ULL}, {24036u,0x2e6afdfea8956036ULL},
    {24037u,0x5647f7593d09c030ULL}, {24038u,0x28810bd6e58101e8ULL},
    {24039u,0x41b3292af44e4d22ULL}, {24040u,0x9b9d2946de861a93ULL},
    {24029u,0xc9ae17094ab29ba5ULL}, {24030u,0xbd6acbc18c73103eULL},
    {24031u,0xcc5dcc5a6a438ebfULL}, {24032u,0xf47c93ade333c644ULL},
    {24033u,0x7b16319f4c122e27ULL}, {24034u,0xae6fe4b915f55798ULL},
    {24041u,0x105ea59a566c3f25ULL}, {24042u,0x747b7527934f638aULL},
    {24043u,0x23fe5187a1039577ULL}, {24044u,0x176d5994ee65f596ULL},
    {24045u,0xb9a8878d5e79079eULL}, {24046u,0xf0a38b0f4b5f0a92ULL}
}};

bool close(Vec2 a,Vec2 b,float e=0.001f) { return lengthSq(a-b)<=e*e; }

std::uint64_t fingerprint(const Map& map) {
    // Field-by-field for a stable cross-platform regression check.
    std::uint64_t result=14695981039346656037ULL;
    const auto add=[&](std::uint32_t v) { result=(result^v)*1099511628211ULL; };
    const auto vec=[&](Vec2 p) {
        add(std::bit_cast<std::uint32_t>(p.x)); add(std::bit_cast<std::uint32_t>(p.z));
    };
    for(Tile t:map.tiles) add(std::uint32_t(t));
    vec(map.spawn);
    for(const auto& room:map.rooms) { vec(room.center); add(std::bit_cast<std::uint32_t>(room.radius)); }
    for(const auto& site:map.sites) { vec(site.center); add(std::bit_cast<std::uint32_t>(site.radius)); }
    for(const auto& road:map.roads) for(Vec2 p:road) vec(p);
    for(Vec2 p:map.stashes) vec(p);
    for(const auto& prop:map.props) {
        vec(prop.center); vec(prop.half); add(std::uint32_t(prop.kind));
        add(prop.seed); add(std::bit_cast<std::uint32_t>(prop.yaw)); add(std::uint32_t(prop.room));
    }
    return result;
}

void testCollision() {
    Map m;
    m.tiles.fill(Tile::Concrete);
    constexpr float R=0.38f;
    for(int z=0;z<90;++z) m.tiles[z*N+46]=Tile::Block;
    const Vec2 a{4,9}, b{98,9}, slide{100,40};
    CHECK(!m.clearSegment(a,b));
    CHECK(!m.clearSegment(b,a,R));
    CHECK(!m.walkable({46.5f,18.5f},0));
    CHECK(!m.walkable({0.1f,4},R));
    CHECK(m.walkable({0.5f,0.5f},0.5f));
    CHECK(m.clearSegment({45.5f,2},{45.5f,89},0.5f));
    CHECK(close(m.move(a,b-a,R),{46-R,a.z}));
    CHECK(close(m.move(a,{42,0},0),{46,a.z}));
    CHECK(close(m.move(b,a-b,R),{47+R,b.z}));
    CHECK(close(m.move(a,slide,R),{46-R,a.z+slide.z}));
    CHECK(close(m.move(a,{-100,0},R),{R,a.z}));
    CHECK(m.walkable(m.nearestFree({46.5f,81.25f},R),R));
    CHECK(m.walkable(m.nearestFree({-400,400},R),R));
    // Rounded corners must allow a legal diagonal that an inflated AABB would stop.
    CHECK(m.clearSegment({45.1f,89.7f},{46.3f,90.9f},R));
    CHECK(!m.clearSegment({45.1f,89.5f},{46.5f,90.9f},R));
    CHECK(!m.clearSegment({45.8f,90.2f},{45.8f,90.2f},R));
    CHECK(m.clearSegment({45.7f,90.3f},{45.7f,90.3f},R));
    CHECK(m.walkable(m.move({45,91},{5,-3},R),R));
    CHECK(m.walkable(m.move({45,91},{1e30f,-2e30f},R),R));
    CHECK(!m.walkable({std::numeric_limits<float>::quiet_NaN(),0},R));
    CHECK(!m.walkable(a,-R));
    // A ray at the seam between a rounded corner and a flat face.
    m.tiles.fill(Tile::Concrete); m.tiles[92*N+77]=Tile::Block;
    const Vec2 p{77.911255f,93.399628f}, target{86.5f,91.5f};
    CHECK(!m.clearSegment(p,target,R));
    const Vec2 slideCorner=m.move(p,normalized(target-p)*(6.8f/60.0f),R);
    CHECK(m.walkable(slideCorner,R) && dist(p,slideCorner)>0.1f);
    CHECK(m.move(a,{0,0},R)==a);
    CHECK(m.move(a,{0,std::numeric_limits<float>::infinity()},R)==a);
}

// Independent check against an isolated 1 m square. For a disjoint line
// and rectangle the closest point pair contains either a line endpoint
// or one of the four rectangle vertices. This does not use the game's cast.
double distanceToTile(Vec2 a,Vec2 b) {
    const double dx=double(b.x)-a.x, dz=double(b.z)-a.z;
    const auto square=[](double v) { return v*v; };
    const auto endpoint=[&](Vec2 p) {
        return square(p.x-std::clamp(double(p.x),42.0,43.0))+
               square(p.z-std::clamp(double(p.z),60.0,61.0));
    };
    const auto corner=[&](double x,double z) {
        const double t=std::clamp(((x-a.x)*dx+(z-a.z)*dz)/(dx*dx+dz*dz),0.0,1.0);
        return square(x-a.x-t*dx)+square(z-a.z-t*dz);
    };
    double x0=(42.0-a.x)/dx,x1=(43.0-a.x)/dx,z0=(60.0-a.z)/dz,z1=(61.0-a.z)/dz;
    if(x0>x1) std::swap(x0,x1);
    if(z0>z1) std::swap(z0,z1);
    if(std::max({x0,z0,0.0})<=std::min({x1,z1,1.0})) return 0.0;
    return std::min({endpoint(a),endpoint(b),corner(42,60),corner(42,61),corner(43,60),corner(43,61)});
}
void testSweepGeometry() {
    Map m;
    m.tiles.fill(Tile::Concrete);
    m.tiles[60*N+42]=Tile::Block;
    std::uint32_t state=456;
    const auto draw=[&]() {
        state=state*1664525u+1013904223u;
        return float(state>>8)/16777216.0f;
    };
    for(int i=0;i<14000;++i) {
        const float r=0.01f+draw()*2;
        // Also cross the whole district on long diagonals. The row clip
        // must include the nearest corner in both travel directions.
        const auto point=[&]() -> Vec2 {
            if(i<10000) return {31.5f+draw()*22,49.5f+draw()*22};
            return {3.f+draw()*(N-6),3.f+draw()*(N-6)};
        };
        const Vec2 a=point(), b=point();
        if(a.x==b.x || a.z==b.z || !m.walkable(a,r)) continue;
        const double gap=distanceToTile(a,b)-double(r)*r;
        if(std::abs(gap)>1e-5) {
            CHECK(m.clearSegment(a,b,r)==(gap>0));
            CHECK(m.clearSegment(b,a,r)==(gap>0));
        }
        CHECK(m.walkable(m.move(a,b-a,r),r));
    }
}

void testRoute(const Map& m) {
    for(const auto& road:m.roads) {
        const Vec2 start=road.front(), end=road.back(), span=end-start;
        CHECK(length(span)>=42 && length(span)<=58);
        switch(themeFor(m.seed)) {
        case Theme::Brine: {
            // Either deck must be accessible along its entire length. The
            // narrower return path isn't part of the main route polyline.
            CHECK(road.size()==6 && (span.x==0 || span.z==0));
            for(std::size_t j=1;j<road.size();++j) {
                const Vec2 d=road[j]-road[j-1];
                CHECK((d.x==0)!=(d.z==0));
            }
            const Vec2 offset=normalized(road[2]-road[1])*-5.f;
            CHECK(m.clearSegment(road[1],road[1]+offset,1.4f));
            CHECK(m.clearSegment(road[1]+offset,road[4]+offset,1.4f));
            CHECK(m.clearSegment(road[4]+offset,road[4],1.4f));
            break;
        }
        case Theme::Glass:
            CHECK(road.size()==2 && m.clearSegment(start,end,4.0f));
            break;
        case Theme::Graveyard: {
            CHECK(road.size()==4);
            const Vec2 left{-span.z,span.x};
            CHECK(dot(left,road[1]-start)*dot(left,road[2]-start)<0);
            break;
        }
        case Theme::Frost: {
            CHECK(road.size()==4);
            // Two opposing galleries peel away from the same chord.
            const Vec2 third{std::round(span.x/3),std::round(span.z/3)};
            const Vec2 offset=road[1]-(start+third);
            CHECK(length(offset)>=5 && road[2]==end-third+offset);
            const Vec2 c=start+third-offset, d=end-third-offset;
            CHECK(m.clearSegment(start,c,1.55f) && m.clearSegment(c,d,1.55f));
            CHECK(m.clearSegment(d,end,1.55f));
            break;
        }
        case Theme::Rain: {
            CHECK(road.size()==6);
            const Vec2 left{-span.z,span.x};
            const auto bank=[&](int i){ return dot(left,road[i]-start); };
            CHECK(bank(1)*bank(2)>0 && bank(2)*bank(3)<0 && bank(3)*bank(4)>0);
            CHECK(m.clearSegment(road[2],road[3],3.5f));
            break;
        }
        case Theme::Salt:
            CHECK(road.size()==4);
            break;
        }
    }
}

void testRotation() {
    for(const Fixture& example:fixtures) {
        currentSeed=example.seed;
        CHECK(districtSeed(currentSeed,1)==currentSeed);
        for(std::uint32_t first:{1u,2u,71u,0xffffffffu-(themeCount-1u)}) {
            unsigned mask=0;
            for(std::uint32_t j=0;j<themeCount;++j)
                mask|=1u<<unsigned(themeFor(districtSeed(currentSeed,first+j)));
            CHECK(mask==(1u<<themeCount)-1u);
        }
    }
}

void testCourseFamilies() {
    // Exclude props, paint, translation, rotation and reflection. The four
    // examples per theme must differ in the arrangement of the arenas.
    static_assert(fixtures.size()==4+4*themeCount);
    for(unsigned theme=0;theme<themeCount;++theme) {
        using Spans=std::array<int,RoomCount*(RoomCount-1)/2>;
        std::array<Spans,4> layouts{};
        for(unsigned family=0;family<layouts.size();++family) {
            currentSeed=fixtures[4+family*themeCount+theme].seed;
            CHECK(unsigned(themeFor(currentSeed))==theme);
            const auto m=generateMap(currentSeed);
            auto& spans=layouts[family];
            int index=0;
            for(int i=1;i<RoomCount;++i) for(int j=0;j<i;++j)
                spans[index++]=int(lengthSq(m.rooms[i].center-m.rooms[j].center));
            std::sort(spans.begin(),spans.end());
            for(unsigned j=0;j<family;++j) CHECK(spans!=layouts[j]);
        }
    }
}

// Close the central seven metres on either side of the marked road.
// A second route only counts if a player can walk around the closure
// and return to the same link, without circling the entire district.
bool canDetour(const Map& m,int edge,bool closeSiteBank=false) {
    const auto& road=m.roads[edge];
    const Vec2 a=road.front(), b=road.back();
    const Vec2 mid=.5f*(road[road.size()/2-1]+road[road.size()/2]);
    const Vec2 site=m.sites[edge].center;
    Vec2 side=normalized(Vec2{a.z-b.z,b.x-a.x});
    if(dot(site-a,side)<0) side=-side;
    const int start=int(a.z)*N+int(a.x), end=int(b.z)*N+int(b.x);
    std::array<bool,Count> seen{};
    std::array<std::uint16_t,Count> queue;
    int head=0, tail=1;
    seen[start]=true;
    queue[0]=std::uint16_t(start);
    while(head<tail) {
        const int at=queue[head++];
        if(at==end) return true;
        for(int neighbor:{at-1,at+1,at-N,at+N}) {
            if(seen[neighbor] || !isFloor(m.tiles[neighbor])) continue;
            seen[neighbor]=true;
            const Vec2 p{float(neighbor%N)+.5f,float(neighbor/N)+.5f};
            const float d2=lengthSq(p-mid);
            if(d2<7.f*7.f || d2>35.f*35.f) continue;
            if(closeSiteBank && (dot(p-a,side)>5.f || lengthSq(p-site)<81.f || !m.walkable(p,.55f))) continue;
            queue[tail++]=std::uint16_t(neighbor);
        }
    }
    return false;
}

bool canFlank(const Map& m,const Room& room) {
    for(const auto& prop:m.props) {
        if(prop.half!=Vec2{1.5f,1.5f} || dist(room.center,prop.center)>room.radius) continue;
        constexpr Vec2 corners[]{{3,3},{-3,3},{-3,-3},{3,-3}};
        bool ring=true, entrance=false;
        for(int i=0;i<4;++i) {
            const Vec2 p=prop.center+corners[i];
            ring&=m.clearSegment(p,prop.center+corners[(i+1)%4],1.35f);
            entrance|=m.clearSegment(room.center,p,1.2f);
        }
        if(ring && entrance) return true;
    }
    return false;
}

void testFlanks(const Map& m) {
    int covered=0;
    bool thirdRoute=false;
    for(int i=0;i<RoomCount-1;++i) {
        CHECK(canDetour(m,i));
        if(integrationSeed(m.seed) && canDetour(m,i,true)) thirdRoute=true;
    }
    // Each of the six integration districts includes a route that still
    // works when the site bank and the marked street both close.
    if(integrationSeed(m.seed)) CHECK(thirdRoute);
    for(const auto& room:m.rooms) {
        if(canFlank(m,room)) ++covered;
        for(Vec2 offset:{Vec2{12,0},Vec2{-12,0},Vec2{0,12},Vec2{0,-12}})
            CHECK(m.clearSegment(room.center,room.center+offset,1.55f));
    }
    CHECK(covered>=3);
}

void testGraph(const Map& m) {
    constexpr PropKind signature[]{PropKind::Tower,PropKind::Pylon,PropKind::Kiosk,
                                  PropKind::Overpass,PropKind::Tower};
    CHECK(m.seed==currentSeed && m.props.size()>=30);
    CHECK(m.walkable(m.spawn,1.7f));
    CHECK(close(m.spawn,m.rooms[0].center+Vec2{4,4}));
    CHECK(m.clearSegment(m.spawn,m.rooms.front().center,1.7f));
    for(int i=0;i<4;++i) CHECK(m.walkable(m.spawn+dir(float(i)*2.4f)*1.1f));
    CHECK(m.stashes.size()==2 && dist(m.stashes[0],m.stashes[1])>=14.0f);
    for(Vec2 s:m.stashes) {
        CHECK(m.walkable(s,2.0f));
        for(auto room:m.rooms) CHECK(dist(s,room.center)>=15.0f);
    }
    for(int i=0;i<RoomCount;++i) {
        const Room& room=m.rooms[i];
        CHECK(i==RoomCount-1 ? room.radius==17.f : room.radius>=13 && room.radius<=15);
        CHECK(m.walkable(room.center,i==RoomCount-1 ? 12.0f : 9.0f));
        CHECK(m.props[i].kind==signature[i] && m.props[i].room==i);
        for(int j=0;j<i;++j) CHECK(dist(room.center,m.rooms[j].center)>=40.0f);
        if(i==RoomCount-1) continue;
        const auto& road=m.roads[i];
        CHECK(road.size()>=2 && road.front()==room.center && road.back()==m.rooms[i+1].center);
        for(std::size_t j=1;j<road.size();++j)
            CHECK(m.clearSegment(road[j-1],road[j],2.0f));
    }
    testRoute(m);
    std::array<bool,Count> covered{};
    for(const auto& prop:m.props) {
        CHECK(prop.half.x>=0.5f && prop.half.z>=0.5f);
        const Vec2 a=prop.center-prop.half,b=prop.center+prop.half;
        CHECK(a.x==std::floor(a.x) && a.z==std::floor(a.z));
        CHECK(b.x==std::floor(b.x) && b.z==std::floor(b.z));
        for(int z=int(a.z);z<int(b.z);++z) for(int x=int(a.x);x<int(b.x);++x) {
            CHECK(m.tile(x,z)==Tile::Block);
            CHECK(!covered[z*N+x]);
            covered[z*N+x]=true;
        }
    }
    std::array<int,8> materials{};
    int floors=0;
    for(int i=0;i<Count;++i) {
        const Tile t=m.tiles[i];
        CHECK((t==Tile::Block)==covered[i]);
        ++materials[int(t)];
        if(isFloor(t)) ++floors;
    }
    CHECK(floors>5500 && floors<9000);
    for(Tile t:{Tile::Concrete,Tile::Sand,Tile::Asphalt,Tile::Metal}) CHECK(materials[int(t)]>40);
    CHECK(materials[int(Tile::Pit)]>0 && materials[int(Tile::Ruin)]>0);
    std::array<bool,Count> seen{};
    std::array<int,Count> queue;
    const int start=int(m.spawn.z)*N+int(m.spawn.x);
    seen[start]=true; queue[0]=start;
    int head=0, tail=1;
    while(head<tail) {
        const int k=queue[head++];
        CHECK(k%N>0 && k%N<N-1 && k/N>0 && k/N<N-1);
        for(int neighbor:{k-1,k+1,k-N,k+N}) {
            if(seen[neighbor] || !isFloor(m.tiles[neighbor])) continue;
            seen[neighbor]=true;
            queue[tail++]=neighbor;
        }
    }
    CHECK(floors==tail);
}
void travel(const Map& m,Vec2 a,Vec2 b,float radius,float step) {
    for(int k=0;k<2400;++k) {
        if(close(a,b,0.003f)) return;
        const Vec2 target=m.pathWaypoint(a,b,radius);
        CHECK(m.clearSegment(a,target,radius));
        Vec2 d=target-a;
        if(length(d)>step) d=normalized(d)*step;
        const Vec2 next=m.move(a,d,radius);
        CHECK(m.walkable(next,radius));
        if(close(next,a,0.00001f)) break;
        a=next;
    }
    std::fprintf(stderr,"stalled at %f %f toward %f %f r=%.3f step=%.3f\n",
                 a.x,a.z,b.x,b.z,radius,step);
    fail("travel reached destination",__LINE__);
}

void testPassageWidth() {
    // When a disc nearly fills an even-width L-shaped corridor, both
    // arms have a safe centreline on tile edges and no legal tile centre.
    Map m;
    for(int width:{2,4,2}) {
        m.tiles.fill(Tile::Block);
        for(int z=20;z<42;++z)for(int x=20;x<42;++x)
            if(z<20+width || x>=42-width) m.tiles[z*N+x]=Tile::Concrete;
        const Vec2 a{24.5f,20.f+width*.5f}, b{42.f-width*.5f,37.5f};
        for(float r:{width*.5f-.49f,width*.5f-.17f,width*.5f}) {
            CHECK(!m.clearSegment(a,b,r));
            travel(m,a,b,r,.0575f);
            travel(m,b,a,r,.38f);
            const Vec2 direct{32.5f,a.z};
            CHECK(m.pathWaypoint(a,direct,r)==direct);
        }
    }
    // A diagonal gap between two touching room corners admits a radius
    // below sqrt(.5), but the same passage refuses a larger body.
    m.tiles.fill(Tile::Block);
    for(int z=20;z<39;++z)for(int x=20;x<39;++x)
        if((x<30 && z<30) || (x>=29 && z>=29))m.tiles[z*N+x]=Tile::Concrete;
    const Vec2 a{22,25}, b{36,34};
    travel(m,a,b,.65f,.075f);
    CHECK(!m.clearSegment({29,29},{30,30},.71f));
    Vec2 p=a;
    for(int i=0;i<6;++i) {
        const Vec2 step=m.pathWaypoint(p,b,.71f);
        CHECK(m.clearSegment(p,step,.71f));
        p=m.move(p,step-p,.71f);
        CHECK(p.x<30 && p.z<30);
    }

    // A larger Elite can pass a 2 x 1 stagger on the centre lattice.
    m.tiles.fill(Tile::Block);
    for(int z=20;z<40;++z)for(int x=20;x<40;++x)
        if((x<31 && z<30) || (x>=29 && z>=29))m.tiles[z*N+x]=Tile::Concrete;
    travel(m,a,b,1.08f,.075f);
    travel(m,b,a,1.08f,.14f);
}

void testBlindPocket() {
    // Isolate the two original pursuit failures from the district layout.
    // A narrow stair below the pillar leads to a pocket in the lower wall.
    const auto fill=[](Map& m,int x0,int z0,int x1,int z1,Tile t=Tile::Concrete) {
        for(int z=z0;z<z1;++z) for(int x=x0;x<x1;++x) m.tiles[z*N+x]=t;
    };
    Map m;
    fill(m,85,52,102,62);
    fill(m,95,59,96,61,Tile::Block);
    fill(m,97,58,99,61,Tile::Block);
    fill(m,95,62,97,67);
    fill(m,93,63,95,67);
    fill(m,93,64,94,66,Tile::Block);
    const Vec2 start{88.5f,55.5f}, diver{95.3f,63.3f};
    CHECK(m.walkable(diver,.38f) && !m.clearSegment(start,diver,.05f));
    // A small body can round the corner. A larger one cannot enter this
    // pocket, but can reach an angle with a clear view of the actual diver.
    travel(m,start,m.nearestFree(diver,.45f),.45f,.07f);
    for(float r:{.51f,.53f,.56f,.65f}) for(Vec2 p:{start,Vec2{93.5f,60.5f}}) {
        for(int n=0;n<40 && !m.clearSegment(p,diver,.05f);++n) {
            const auto target=m.pathWaypoint(p,diver,r);
            CHECK(m.clearSegment(p,target,r));
            const Vec2 d=target-p;
            p=m.move(p,length(d)>.5f ? normalized(d)*.5f : d,r);
        }
        CHECK(m.clearSegment(p,diver,.05f) && dist(p,diver)<9.5f);
        CHECK(!m.clearSegment(p,diver,.24f));
        CHECK(!m.clearSegment(p,diver,r));
    }

    // A body projected to a free tile from the opposite side of cover
    // still needs a route to the real actor's side.
    Map other;
    fill(other,60,86,78,97);
    fill(other,60,97,77,98);
    fill(other,60,98,76,100);
    fill(other,60,100,75,102);
    fill(other,63,102,74,103);
    fill(other,65,103,73,104);
    fill(other,68,104,71,105);
    fill(other,73,94,75,98,Tile::Block);
    fill(other,69,100,72,102,Tile::Block);
    const Vec2 actor{72.53f,101.37f};
    Vec2 p{65.5f,91.5f};
    CHECK(!other.clearSegment(other.nearestFree(actor,1.72f),actor,.05f));
    for(int i=0;i<12 && !other.clearSegment(p,actor,.05f);++i) {
        const auto q=other.pathWaypoint(p,actor,1.72f);
        CHECK(other.clearSegment(p,q,1.72f));
        p=q;
    }
    CHECK(other.clearSegment(p,actor,.05f));
}

void testChangedObstacles() {
    Map m;
    m.tiles.fill(Tile::Concrete);
    // Same seed, same address, a changed barrier. A stale large-disc
    // clearance cache would still direct us toward the now narrow opening.
    const Vec2 a{30.5f,54.5f},b{55.5f,54.5f};
    for(int sign:{1,-1,1}) {
        for(int z=0;z<N;++z) {
            const int offset=(z-54)*sign;
            m.tiles[z*N+43]=(offset>=6 && offset<=12) || offset==-9 ? Tile::Asphalt : Tile::Block;
        }
        const Vec2 step=m.pathWaypoint(a,b,1.72f);
        CHECK((step.z-a.z)*sign>0.0f);
        travel(m,a,b,1.72f,0.43f);
    }
}

void testQueries(const Map& m) {
    std::uint32_t state=currentSeed;
    const auto draw=[&]() {
        state=state*1664525u+1013904223u;
        return float(state>>8)/16777216.0f;
    };
    for(int i=0;i<24;++i) {
        const float r=0.22f+1.5f*draw();
        const Vec2 a=m.nearestFree({draw()*N,draw()*N},r);
        const Vec2 d{(draw()-0.5f)*50,(draw()-0.5f)*50};
        const Vec2 b=a+d;
        CHECK(m.walkable(a,r));
        const Vec2 out=m.move(a,d,r);
        CHECK(m.walkable(out,r));
        if(!m.clearSegment(a,b,r)) continue;
        CHECK(close(out,b));
        for(int j=1;j<96;++j) CHECK(m.walkable(a+d*(float(j)/96.0f),r));
    }
}

} // namespace

int main(int argc,char** argv) {
    const int count=argc>1 ? std::max(1,std::atoi(argv[1])) : 128;
    const auto started=std::chrono::steady_clock::now();
    testCollision();
    testSweepGeometry();
    testChangedObstacles();
    testPassageWidth();
    testBlindPocket();
    testRotation();
    testCourseFamilies();
    std::unordered_set<std::uint64_t> shapes;
    for(int k=0;k<count;++k) {
        currentSeed=(argc>2 ? std::uint32_t(std::strtoul(argv[2],nullptr,0))+std::uint32_t(k)
                            : (k<int(fixtures.size()) ? fixtures[k].seed : std::uint32_t(k)*0x9e3779b9u));
        const Map m=generateMap(currentSeed);
        const auto id=fingerprint(m);
        if(k<int(fixtures.size())) std::printf("seed %u fingerprint %016llx\n",currentSeed,(unsigned long long)id);
        // The host sends the seed. A peer which lays out different geometry
        // must fail CI before it can silently desync a multiplayer session.
        for(const Fixture& example:fixtures)
            if(currentSeed==example.seed) CHECK(id==example.layout);
        CHECK(id==fingerprint(generateMap(currentSeed)));
        CHECK(shapes.insert(id).second);
        testGraph(m);
        testFlanks(m);
        testQueries(m);
        for(Vec2 s:m.stashes) travel(m,m.spawn,s,0.38f,200.0f);
        for(int i=1;i<RoomCount;++i)
            travel(m,m.rooms[i-1].center,m.rooms[i].center,1.55f,200.0f);
        // A stride coprime to the six themes exercises every kind of road
        // in consecutive-seed sweeps, including the long approach to a boss.
        if(k%17==0 || integrationSeed(currentSeed))
            travel(m,m.spawn,m.rooms.back().center,0.38f,0.22f);
    }
    const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
    std::printf("Map OK | %d distinct seeds, connected floor, stage clearance, forks, flanks, ingress, props, sweeps and navigation (%.2fs)\n",
                count,seconds);
}
