#include "map.hpp"
#include "themes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <limits>
#include <optional>
#include <utility>

namespace ml {
namespace {

constexpr int N = MapSize;
constexpr int Area = N*N;
static_assert(Area<0xffff); // The navigation queue stores indices and parent+1 in 16 bits.
constexpr int Inset = 22;
constexpr int MinSpan = 42, MaxSpan = 58;
constexpr float Pi = 3.14159265358979323846f;

// The floor plan uses only integer geometry and integer random streams. Network
// peers reconstruct the district from the seed, including blocked footprints.
struct Cell {
    int x{}, z{};
    constexpr Cell operator+(Cell v) const { return {x+v.x,z+v.z}; }
    constexpr Cell operator-(Cell v) const { return {x-v.x,z-v.z}; }
    constexpr Cell operator*(int f) const { return {x*f,z*f}; }
    constexpr int index() const { return z*N+x; }
    constexpr Vec2 center() const { return {float(x)+0.5f,float(z)+0.5f}; }
};
constexpr Cell cellAt(int i) { return {i%N,i/N}; }
constexpr bool inside(Cell p, int margin=0) {
    return p.x>=margin && p.x<N-margin && p.z>=margin && p.z<N-margin;
}
constexpr int sq(int a) { return a*a; }
constexpr int norm(Cell a) { return sq(a.x)+sq(a.z); }
constexpr int cross(Cell a, Cell b) { return a.x*b.z-a.z*b.x; }
constexpr int inner(Cell a, Cell b) { return a.x*b.x+a.z*b.z; }
constexpr int roundDiv(int a, int b) { return (a+(a>=0 ? b/2 : -b/2))/b; }
constexpr Cell divide(Cell a, int b) { return {roundDiv(a.x,b),roundDiv(a.z,b)}; }
constexpr Cell perp(Cell v) { return {-v.z,v.x}; }
int maxAxis(Cell v) { return std::max(std::abs(v.x),std::abs(v.z)); }
constexpr bool overlaps(Cell p, Cell a, Cell b, int diameter) {
    // Distance to a closed line segment, with half-cell precision and no sqrt.
    const Cell v=b-a, w=p-a;
    const int t=inner(v,w), n=norm(v);
    if(t<=0) return 4*norm(w)<=sq(diameter);
    if(t>=n) return 4*norm(p-b)<=sq(diameter);
    const int side=cross(w,v);
    return 4LL*side*side<=std::int64_t(n)*sq(diameter);
}
constexpr bool crosses(Cell a,Cell b,Cell c,Cell d) {
    const bool s=cross(b-a,c-a)<0, t=cross(b-a,d-a)<0;
    const bool u=cross(d-c,a-c)<0, v=cross(d-c,b-c)<0;
    return s!=t && u!=v;
}
constexpr std::uint32_t mix(std::uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15;
    x *= 0x846ca68bu; return x ^ (x >> 16);
}
struct Random {
    std::uint32_t stream;
    std::uint32_t next() { return mix(stream+=0x9e3779b9u); }
    int between(int low, int high) { return low+int(next()%std::uint32_t(high-low+1)); }
    bool coin() { return (next() & 1u)!=0; }
};

template<class Function>
void region(Cell a, Cell b, int pad, Function f) {
    const int x0=std::max(0,std::min(a.x,b.x)-pad), x1=std::min(N-1,std::max(a.x,b.x)+pad);
    const int z0=std::max(0,std::min(a.z,b.z)-pad), z1=std::min(N-1,std::max(a.z,b.z)+pad);
    for(int z=z0; z<=z1; ++z) for(int x=x0; x<=x1; ++x) f(Cell{x,z});
}
constexpr std::array<Cell,4> Axes{{{1,0},{0,1},{-1,0},{0,-1}}};

struct District {
    Map map{};
    const Theme theme;
    const int family;
    Random rng;
    std::array<Cell,RoomCount> center{};
    std::array<int,RoomCount> radius{};
    std::array<bool,Area> keepOpen{}; // Stage, spawn and road clearance envelopes.
    std::array<bool,Area> raised{};   // Keep arena motifs underneath intersections.
    std::array<bool,Area> traffic{};
    std::array<Cell,RoomCount-1> middle{};

    explicit District(std::uint32_t seed):theme(themeFor(seed)),
        family(int((mix((seed+1u)/themeCount)>>8u)&3u)),rng{seed} {
        map.seed=seed;
        map.props.reserve(64);
    }

    bool candidate(int i, Cell p) const {
        const Cell a=center[i-1];
        if(norm(a-p)<sq(MinSpan) || norm(a-p)>sq(MaxSpan)) return false;
        for(int k=0;k<i-1;++k) {
            const Cell b=center[k], c=center[k+1];
            if(norm(p-b)<sq(40) || overlaps(b,a,p,52) || overlaps(p,b,c,52)) return false;
            if(k<i-2 && crosses(b,c,a,p)) return false;
        }
        return true;
    }

    // A harbor is a walk between rows of piles. Enumerate the four possible
    // axes in shuffled order and backtrack only if a spur dead-ends. There are
    // nine docks and four links, so this search cannot grow with the run.
    bool dockWalk(int i,Cell dock,std::array<Cell,RoomCount>& path) {
        if(dock.x<0 || dock.x>2 || dock.z<0 || dock.z>2) return false;
        for(int k=0;k<i;++k) if(!norm(dock-path[k])) return false;
        path[i]=dock;
        if(i==RoomCount-1) return true;
        auto dirs=Axes;
        for(int k=3;k>0;--k) std::swap(dirs[k],dirs[rng.between(0,k)]);
        for(Cell axis:dirs) if(dockWalk(i+1,dock+axis,path)) return true;
        return false;
    }

    void docks() {
        std::array<Cell,RoomCount> path{};
        dockWalk(0,{rng.between(0,2),rng.between(0,2)},path);
        // Independent row and column spacing keeps every bridge square to
        // both decks while changing the length and position of each span.
        const int x[]={rng.between(23,30),rng.between(73,78),rng.between(121,128)};
        const int z[]={rng.between(23,30),rng.between(73,78),rng.between(121,128)};
        for(int i=0;i<RoomCount;++i) center[i]={x[path[i].x],z[path[i].z]};
    }

    void orbit() {
        // Glass leaves one collector missing on a six-station ring. The
        // observatory follows a wider angular sweep, then heads inward to
        // the Polar Eye. Integer vectors avoid platform trig drift.
        constexpr Cell ring[]={{1000,0},{966,259},{866,500},{707,707},{500,866},{259,966}};
        const bool frost=theme==Theme::Frost;
        const Cell hub{rng.between(73,78),rng.between(73,78)};
        const int start=rng.between(0,23), step=(rng.coin() ? 1 : -1)*(frost ? 5 : 4);
        center.back()=hub;
        for(int i=0;i<RoomCount-int(frost);++i) {
            const int angle=(start+i*step+24)%24;
            Cell v=ring[angle%6];
            for(int k=0;k<angle/6;++k) v=perp(v);
            center[i]=hub+divide(v*(frost ? rng.between(43,47) : rng.between(46,51)),1000);
        }
    }

    void berths() {
        // Each fight crosses the keel to the opposite bank. A pair of
        // adjacent berths on one bank must still be at least 40 m apart.
        const bool swap=rng.coin();
        const int along=rng.coin() ? 1 : -1;
        const int side=rng.coin() ? 1 : -1;
        const int keel=rng.between(47,104);
        for(int i=0;i<RoomCount;++i) {
            const int u=76+along*((i-2)*24+rng.between(-3,3));
            const int v=keel+(i%2 ? side : -side)*rng.between(20,24);
            center[i]=swap ? Cell{v,u} : Cell{u,v};
        }
    }

    void floodplain() {
        // Three raised islands on the near levee. The channel then doubles
        // back along the opposite bank, downstream of the first two islands.
        const int high=rng.between(25,64);
        const int low=high+rng.between(47,53);
        const int x=rng.between(23,29), bend=rng.between(46,50);
        center={Cell{x,high+rng.between(0,6)},Cell{x+bend,high},
                Cell{x+bend*2,high+rng.between(2,5)},
                Cell{x+bend*2-rng.between(12,16),low},Cell{x+bend-rng.between(12,16),low+rng.between(4,10)}};
        const bool mirror=rng.coin(), transpose=rng.coin();
        for(auto& p:center) {
            if(mirror) p.x=N-1-p.x;
            if(transpose) std::swap(p.x,p.z);
        }
    }

    void survey() {
        // A guide sets the turns of a route, never the exact play space.
        // Walk the sites in either direction, mirror across either axis,
        // then move each site independently within a five metre allowance.
        // The original generators supply the fourth family of each district.
        constexpr Cell guides[][3][RoomCount]{
            { // Salt: folded viaduct, open beltway, street through the blocks.
                {{24,39},{71,23},{120,45},{76,72},{102,117}},
                {{30,52},{33,105},{78,126},{120,98},{105,46}},
                {{24,30},{29,83},{72,112},{73,58},{122,41}}
            },
            { // Brine: returning quay, stepped locks, outside breakwater.
                {{24,24},{75,24},{125,24},{125,78},{72,78}},
                {{24,24},{24,69},{76,69},{76,124},{126,124}},
                {{29,24},{29,75},{29,124},{78,124},{124,124}}
            },
            { // Glass: overlapping reflector rows, open fan, divided array.
                {{24,56},{60,92},{99,61},{65,24},{120,24}},
                {{24,73},{60,38},{109,26},{122,79},{92,122}},
                {{41,27},{24,73},{48,118},{83,82},{122,112}}
            },
            { // Iron: twin slipways, scissor cut, dry dock around the bay.
                {{24,26},{27,73},{75,49},{122,73},{122,23}},
                {{27,63},{60,103},{99,71},{64,27},{117,27}},
                {{46,24},{29,71},{53,120},{102,124},{102,71}}
            },
            { // Rime: two meridians, folded telescope arm, polar spiral.
                {{25,77},{62,39},{101,77},{63,115},{119,124}},
                {{24,32},{73,51},{119,26},{122,78},{85,118}},
                {{27,122},{25,69},{64,30},{111,53},{76,91}}
            },
            { // Floodline: tidal basin, braided sluices, switchback levee.
                {{25,37},{73,56},{116,29},{124,82},{79,110}},
                {{22,87},{65,116},{108,91},{82,48},{32,32}},
                {{24,29},{77,29},{56,77},{109,77},{85,124}}
            }
        };
        static_assert(std::size(guides)==themeCount);
        const auto& guide=guides[unsigned(theme)][family-1];
        const bool reverse=rng.coin(), mirrorX=rng.coin(), mirrorZ=rng.coin(), swap=rng.coin();
        for(int i=0;i<RoomCount;++i) {
            Cell p=guide[reverse ? RoomCount-1-i : i];
            if(mirrorX) p.x=N-1-p.x;
            if(mirrorZ) p.z=N-1-p.z;
            if(swap) std::swap(p.x,p.z);
            center[i]=p;
        }
        // Reject bad moves locally. Check both incident spans and all
        // non-adjacent links, so the original guide remains a safe fallback.
        for(int i=0;i<RoomCount;++i) {
            const auto original=center;
            const Cell origin=original[i];
            for(int attempt=0;attempt<16;++attempt) {
                const Cell p=origin+Cell{rng.between(-5,5),rng.between(-5,5)};
                if(theme==Theme::Brine) {
                    // A corner slides together with its row or column.
                    const bool row=rng.coin();
                    for(auto& q:center) {
                        if(row && q.z==origin.z) q.z=p.z;
                        if(!row && q.x==origin.x) q.x=p.x;
                    }
                } else center[i]=p;
                if(validSurvey()) break;
                center=original;
            }
        }
    }

    bool validSurvey() const {
        for(int i=0;i<RoomCount;++i)
            if(!inside(center[i],Inset) || (i && !candidate(i,center[i]))) return false;
        return true;
    }

    void plan() {
        if(family) return survey();
        if(theme==Theme::Brine) return docks();
        if(theme==Theme::Glass || theme==Theme::Frost) return orbit();
        if(theme==Theme::Graveyard) return berths();
        if(theme==Theme::Rain) return floodplain();
        // Sample the street graph in traversal order. A route may wrap around
        // itself but no later node is allowed to swallow an earlier street.
        for(int attempt=0;attempt<32;++attempt) {
            center[0]={rng.between(Inset,35),rng.between(Inset,N-1-Inset)};
            if(rng.coin()) center[0].x=N-1-center[0].x;
            if(rng.coin()) std::swap(center[0].x,center[0].z);
            int placed=1;
            for(;placed<RoomCount;++placed) {
                bool found=false;
                for(int k=0;k<160;++k) {
                    Cell q{rng.between(Inset,N-1-Inset), rng.between(Inset,N-1-Inset)};
                    if(candidate(placed,q)) { center[placed]=q; found=true; break; }
                }
                if(!found) break;
            }
            if(placed==RoomCount) return;
        }
        // Deterministic bounded fallback for particularly unlucky streams.
        center={Cell{27,107},Cell{39,57},Cell{83,31},Cell{117,69},Cell{90,118}};
    }

    int dune(Cell p) const {
        // Coherent, wind-stretched noise. Broad patches survive the camera scale.
        const int u=(p.x*2+p.z)/2, v=p.z;
        const int x=u/9, z=v/5, fx=u%9, fz=v%5;
        const auto sample=[&](int a,int b) {
            return int(mix(map.seed ^ std::uint32_t(48611*a+7877*b)) & 255u);
        };
        return ((sample(x,z)*(9-fx)+sample(x+1,z)*fx)*(5-fz)
            + (sample(x,z+1)*(9-fx)+sample(x+1,z+1)*fx)*fz)/45;
    }

    bool apron(int i,int r,int u,int w,bool floor) const {
        // Recut the shoulders independently of the main site's markings.
        // Only the perimeter changes. The centre is protected in arena().
        if(!family) return floor;
        const int x=std::abs(u), z=std::abs(w);
        switch(mix(map.seed+std::uint32_t(i)*0xa511e9b3u)%4u) {
        case 0: return floor;
        case 1: // Two landing strips on opposite sides of the yard.
            return (floor && z<=r-1) || (x<=r+2 && std::abs(w-u/2)<=4);
        case 2: // A wide fan feeding into a clipped exit.
            return (floor && x+2*z<=2*r+5) || (u<=-4 && u>=-r && z<=r+1);
        default: // A central channel with two offset loading platforms.
            return (floor && (x<=7 || z<=6)) || (z<=r+2 && std::abs(u+w/2)<=5);
        }
    }

    void yard(int i,Cell c,int r,int safe,int flip) {
        // Align each stage with its working axis, not the camera. The tide
        // locks and mirror arrays face the next span. A ship runs lengthwise
        // down the line of berths and is cut across by the travel path.
        const Cell approach=i+1<RoomCount ? center[i+1]-c : c-center[i-1];
        const Cell axis=theme==Theme::Graveyard ? center.back()-center.front() : approach;
        const bool transpose=std::abs(axis.x)<std::abs(axis.z);
        region(c,c,r+3,[&](Cell p) {
            const Cell v=p-c;
            const int u=transpose ? v.z : v.x, w=(transpose ? v.x : v.z)*flip;
            const int x=std::abs(u), z=std::abs(w), n=norm(v), j=p.index();
            const int noise=dune(p);
            bool in=false;
            Tile tile=Tile::Metal;
            if(theme==Theme::Brine) {
                switch(i) {
                case 0: in=x<=r+1 && z<=r && (x<=7 || z<=6 || z>=9); break;
                case 1: in=(x<=r+2 && z<=7) || (z<=r+2 && x<=6); break;
                case 2: in=x<=r+3 && (z<=7 || (x<=3 && z<=r)); break;
                case 3: in=x<=r && z<=r && (x<=6 || std::abs(w-u/3)<=7); break;
                default: in=(x<=r && z<=r && x+z<=r+4) || (x<=4 && z<=r+1); break;
                }
                // Two grating seams lead to the walkways. A salt line marks
                // the reach of the last high tide across the outer plates.
                if(z==4 || z==5 || (i==4 && n<=16)) tile=Tile::Asphalt;
                else if(x==3 || x==7 || z==7 || (i==1 && z<2)) tile=Tile::Concrete;
                if((n>=36 && n<=62 && z<4) || (n>64 && noise>188)) tile=Tile::Sand;
            } else if(theme==Theme::Glass) {
                // The sun gate, inner and outer mirror rows, notched lens
                // and central aperture use a common six-sided foundation.
                const int hex=std::max(2*z,2*x+z);
                switch(i) {
                case 0: in=hex<=2*r+2 || (x<=r+3 && z<=2); break;
                case 1: in=hex<=2*r || (x<=4 && z<=r+2); break;
                case 2: in=(x<=r+2 && z<=8) || (x<=6 && z<=r+1); break;
                case 3: in=n<=sq(r+1) && (z<9 || x<2 || x>4); break;
                default: in=hex<=2*r+1 || (n<=sq(r+1) && (z<=2 || std::abs(2*x-z)<=3)); break;
                }
                if(!in && n<=sq(r+2) && noise>151) in=true;
                tile=Tile::Sand;
                if(n<=sq(i==4 ? 5 : 2) || (z<=1 && x<=r-2)) tile=Tile::Asphalt;
                else if(hex==12 || hex==13 || (i==4 && n>=81 && n<=100)) tile=Tile::Metal;
                else if(std::abs(2*x-z)<=1 || (n<=64 && noise<88)) tile=Tile::Concrete;
            } else if(theme==Theme::Frost) {
                // The lip of each observatory is cut by radial instrument
                // rails. A pair of sighting arms runs past the circular rim.
                const int spoke=std::min({x,z,std::abs(x-z)});
                switch(i) {
                case 0: in=x+z<=r+5 || (x<=r+2 && z<=4); break;
                case 1: in=(x<=r && z<=r && x+z<=r+4) || (x<=4 && z<=r+3); break;
                case 2: in=n<=sq(r) || (x<=r+2 && std::abs(w-u/2)<=3); break;
                case 3: in=n<=sq(r+2) && (n<sq(r-2) || spoke<=3); break;
                default: in=n<=sq(r) || (n<=sq(r+3) && spoke<=2); break;
                }
                tile=Tile::Concrete;
                if((n>=sq(6) && n<sq(7)) || (n>=sq(r-3) && n<sq(r-1))) tile=Tile::Metal;
                else if(spoke==0 || n<=sq(i==4 ? 4 : 2)) tile=Tile::Asphalt;
                else if(noise>142 || n>sq(r-2)) tile=Tile::Sand;
            } else if(theme==Theme::Rain) {
                // Sluice mouths and offset banks taper into the floodway.
                // The grated drains cross the direction of the current.
                const int bank=std::abs(w-u/3);
                switch(i) {
                case 0: in=x<=r+2 && bank<=r-x/3; break;
                case 1: in=(x<=r && z<=8) || (z<=r+2 && std::abs(u-w/3)<=6); break;
                case 2: in=x<=r+1 && z<=r+1 && (bank<=8 || (x+z<=r+5)); break;
                case 3: in=(x<=r && bank<=7) || (z<=r && std::abs(u+w/2)<=7); break;
                default: in=n<=sq(r+1) && (x<=r-2 || z<=4); break;
                }
                tile=bank<=3 ? Tile::Asphalt : Tile::Concrete;
                if(x%6==0 || bank==5 || (i==4 && n>=sq(8) && n<=sq(10))) tile=Tile::Metal;
                else if(bank>=7 && noise>98) tile=Tile::Sand;
            } else {
                // Sky-facing cutaways along the bulkheads, staggered loading
                // ramps and exposed keel create pockets along each flank.
                switch(i) {
                case 0: in=x<=r && z<=r+2 && (x<=6 || z<=8); break;
                case 1: in=x<=r+1 && z<=r+1 && std::abs(u-w)<=r+2; break;
                case 2: in=x<=r && z<=r+2 && (x<=6 || (w+15)/4%2==int(u>0)); break;
                case 3: in=x<=r+2 && std::abs(w-u/4)<=r-2; break;
                default: in=x<=r && z<=r && (x<=9 || z<=9) && 2*x+z<=2*r+3; break;
                }
                tile=Tile::Concrete;
                if(x<=2 || (i==4 && z<=2)) tile=Tile::Asphalt;
                else if(z%4==0 || x==6 || (i==3 && w>3)) tile=Tile::Metal;
                if((x>=4 && x<=6 && z<=3) || (n>64 && noise>134)) tile=Tile::Sand;
            }
            in=apron(i,r,u,w,in);
            if(n<=sq(safe)) { in=true; keepOpen[j]=true; }
            if(!in) return;
            if(n<=sq(r-3)) raised[j]=true;
            map.tiles[j]=tile;
        });
    }

    void arena(int i) {
        const Cell c=center[i];
        const int r=radius[i]=(i==RoomCount-1 ? 17 : rng.between(13,15));
        map.rooms[i]={c.center(),float(r)};
        const int safe=i==RoomCount-1 ? 13 : 10;
        const int flip=rng.coin() ? -1 : 1;
        if(theme!=Theme::Salt) return yard(i,c,r,safe,flip);
        region(c,c,r+4,[&](Cell p){
            const Cell v=p-c;
            const int x=std::abs(v.x), z=std::abs(v.z), n=norm(v);
            const int noise=dune(p);
            // A square transit yard, two circular industrial courts, a
            // staggered market and a sheared deck. Sand cuts into the edges.
            bool in=false;
            Tile t=Tile::Concrete;
            switch(i) {
            case 0:
                in=x<=r && z<=r && x+z<=r+5;
                if(std::abs(v.x-v.z)<=4) t=Tile::Asphalt;
                else if(std::abs(v.x-v.z)==6) t=Tile::Metal;
                break;
            case 1:
                in=n<=sq(r+1) || (x<=4 && z<=r+2);
                t=(n<sq(4) || (n>=sq(7) && n<=sq(9))) ? Tile::Metal : Tile::Asphalt;
                if(x<=1 || z<=1) t=Tile::Concrete;
                break;
            case 2:
                in=(x<=r+2 && std::abs(v.z-(v.x*flip)/4)<=r-2) || (x<=6 && z<=r+2);
                if(x<=3 || z<=2) t=Tile::Asphalt;
                else if(z==4 || x==6) t=Tile::Metal;
                break;
            case 3:
                in=x<=r+1 && z<=r+1 && std::abs(v.x+flip*v.z)<=r+1 && x+z<=r+6;
                t=std::abs(v.x+flip*v.z)<=5 ? Tile::Asphalt : Tile::Metal;
                if(std::abs(v.x-flip*v.z)>r) t=Tile::Concrete;
                break;
            default:
                in=n<=sq(r) || (std::min(x,z)<3 && std::max(x,z)<=r+1);
                t=(n<sq(3) || (n>=sq(7) && n<sq(9)) || n>=sq(12)) ? Tile::Metal : Tile::Asphalt;
                if((x==0 || z==0) && n>sq(3)) t=Tile::Concrete;
                break;
            }
            // Cell-center guard includes the half-diagonal of a metre tile.
            in=apron(i,r,v.x,v.z*flip,in);
            if(n<=sq(safe)) { in=true; keepOpen[p.index()]=true; }
            if(!in && n<=sq(r+2) && noise>165) in=true;
            if(!in) return;
            if(i!=4 && (noise>165 || (n>=sq(r-2) && noise>93))) t=Tile::Sand;
            if(i==4 && n>sq(11) && noise>143) t=Tile::Sand;
            if(n<=sq(r-3)) raised[p.index()]=true;
            map.tiles[p.index()]=t;
        });
    }

    void lane(Cell a,Cell b,int width,bool primary) {
        region(a,b,width/2+3,[&](Cell p) {
            const int j=p.index();
            // Reserve the road core through the elbows. Leave the outside
            // metre on both shoulders available for vehicles and debris.
            const bool hard=overlaps(p,a,b,width-2);
            if(hard) keepOpen[j]=true;
            if(raised[j] || (!primary && traffic[j])) return;
            if(!overlaps(p,a,b,width)) {
                if(theme!=Theme::Brine && theme!=Theme::Frost && !isFloor(map.tiles[j]) &&
                   overlaps(p,a,b,width+3) && dune(p)>111)
                    map.tiles[j]=Tile::Sand;
                return;
            }
            if(theme!=Theme::Salt) {
                if(traffic[j] && !hard) return;
                if(primary && hard) traffic[j]=true;
                if(theme==Theme::Brine) {
                    map.tiles[j]=hard ? (primary ? Tile::Metal : Tile::Asphalt) : Tile::Concrete;
                } else if(theme==Theme::Glass) {
                    // Flat unobstructed sightline along the service track.
                    map.tiles[j]=primary && overlaps(p,a,b,3) ? Tile::Asphalt :
                        (overlaps(p,a,b,5) && dune(p)<94 ? Tile::Metal : Tile::Sand);
                } else if(theme==Theme::Frost) {
                    map.tiles[j]=!hard ? Tile::Sand :
                        (primary && overlaps(p,a,b,3) ? Tile::Metal : Tile::Concrete);
                } else if(theme==Theme::Rain) {
                    map.tiles[j]=!hard ? Tile::Sand :
                        (primary ? Tile::Asphalt : (p.x+p.z)%5==0 ? Tile::Metal : Tile::Concrete);
                } else {
                    map.tiles[j]=!hard ? Tile::Sand :
                        (primary && overlaps(p,a,b,4) ? Tile::Concrete : Tile::Metal);
                }
                return;
            }
            const int drift=dune(p);
            Tile floor=drift>133 ? Tile::Sand : Tile::Concrete;
            if(hard) {
                if(primary) {
                    floor=Tile::Asphalt;
                    traffic[j]=true;
                } else floor=drift>94 ? Tile::Sand : Tile::Metal;
            }
            if(!traffic[j] || (primary && hard)) map.tiles[j]=floor;
        });
    }

    void boulevard(int i,bool compact) {
        const Cell a=center[i], b=center[i+1], v=b-a;
        if(theme==Theme::Brine) {
            // A wide conveyor bridge and a parallel, narrower return path.
            // The elbows sit on the deck so both exits lead to open water.
            const Cell along=divide(v,maxAxis(v)), end=along*8;
            Cell side=perp(along)*(rng.coin() ? 1 : -1);
            if(compact && inner(side,a-Cell{N/2,N/2})>0) side=side*(-1);
            const Cell out=side*rng.between(5,6), back=side*5;
            const Cell c=a+end, d=b-end;
            middle[i]=divide(c+d,2)+out;
            map.roads[i]={a.center(),c.center(),(c+out).center(),
                          (d+out).center(),d.center(),b.center()};
            lane(a,c,8,true); lane(c,c+out,8,true); lane(c+out,d+out,8,true);
            lane(d+out,d,8,true); lane(d,b,8,true);
            lane(c,c-back,5,false); lane(c-back,d-back,5,false); lane(d-back,d,5,false);
            return;
        }
        if(theme==Theme::Glass) {
            middle[i]=divide(a+b,2);
            map.roads[i]={a.center(),b.center()};
            lane(a,b,rng.between(12,14),true);
            return;
        }
        if(theme==Theme::Frost) {
            // Two faceted galleries surround a long crevasse. Either arc
            // reaches the next observatory without retracing a step.
            const int sign=rng.coin() ? 1 : -1;
            const int shift=compact ? 5 : rng.between(5,7);
            const Cell off=divide(perp(v)*(sign*shift),maxAxis(v));
            const Cell c=a+divide(v,3), d=b-divide(v,3);
            middle[i]=divide(c+d,2)+off;
            map.roads[i]={a.center(),(c+off).center(),(d+off).center(),b.center()};
            lane(a,c+off,9,true); lane(c+off,d+off,9,true); lane(d+off,b,9,true);
            lane(a,c-off,7,false); lane(c-off,d-off,7,false); lane(d-off,b,7,false);
            region(c,d,4,[&](Cell p) {
                if(map.tiles[p.index()]==Tile::Void && overlaps(p,c,d,8))
                    map.tiles[p.index()]=Tile::Pit;
            });
            return;
        }
        if(theme==Theme::Rain) {
            // Follow one bank, ford the channel, then follow the other.
            // A wide central crossing gives a horde room to fan out.
            const int sign=rng.coin() ? 1 : -1;
            const int shift=compact ? 3 : rng.between(4,6);
            const Cell off=divide(perp(v)*(sign*shift),maxAxis(v));
            const Cell c=a+divide(v,5)+off, d=a+divide(v*2,5)+off;
            const Cell e=b-divide(v*2,5)-off, f=b-divide(v,5)-off;
            middle[i]=divide(d+e,2);
            map.roads[i]={a.center(),c.center(),d.center(),e.center(),f.center(),b.center()};
            lane(a,c,9,true); lane(c,d,9,true); lane(d,e,11,true);
            lane(e,f,9,true); lane(f,b,9,true);
            return;
        }
        if(theme==Theme::Graveyard) {
            // Stagger the two ends of the ramp around stacks of scrap.
            // The seed crosses compilers. Keep the sign and magnitude in
            // separate statements so MSVC and Clang consume the same draws.
            const int sign=rng.coin()?1:-1;
            const int kick=sign*(compact ? 2 : rng.between(3,5));
            const Cell off=divide(perp(v)*kick,maxAxis(v));
            const Cell c=a+divide(v,3)+off, d=b-divide(v,3)-off;
            middle[i]=divide(c+d,2);
            map.roads[i]={a.center(),c.center(),d.center(),b.center()};
            lane(a,c,9,true); lane(c,d,8,true); lane(d,b,9,true);
            return;
        }
        const int shift=compact ? 0 : rng.between(-5,5);
        const Cell off=divide(perp(v)*shift,maxAxis(v));
        const Cell c=a+divide(v*3,8)+off, d=b-divide(v*3,8)+off;
        middle[i]=divide(c+d,2);
        const int width=rng.between(8,10);
        map.roads[i]={a.center(),c.center(),d.center(),b.center()};
        lane(a,c,width,true); lane(c,d,width,true); lane(d,b,width,true);
    }

    using Sites=std::array<Cell,RoomCount-1>;
    using Banks=std::array<std::uint64_t,RoomCount-1>;
    struct Fork {
        Cell site;
        int score;
        std::optional<Banks> links{}; // Compatible choices on each later road.
    };
    static constexpr std::array shifts{0,-3,3,-6,6}, steps{14,17,20,23,26};
    static_assert(2*shifts.size()*steps.size()<64);
    struct Options {
        std::array<Fork,2*shifts.size()*steps.size()> forks{};
        int count{};
    };
    using Survey=std::array<Options,RoomCount-1>;

    // Survey either bank of each link. Both legs have to clear a seven
    // metre closure of the main road, including bends in the boulevard.
    Options options(int edge) {
        Options out;
        const Cell a=center[edge], b=center[edge+1], v=b-a;
        const auto& link=map.roads[edge];
        // Road vertices lie exactly on cell centres. In doubled cell
        // coordinates an odd span keeps its half metre at the midpoint.
        const Vec2 m=link[link.size()/2-1]+link[link.size()/2];
        const Cell doubledMid{int(m.x)-1,int(m.z)-1};
        const Cell mid=middle[edge];
        for(int side:{-1,1}) for(int shift:shifts) for(int step:steps) {
            Cell c=divide(a+b,2)+divide(perp(v)*(side*step)+v*shift,maxAxis(v));
            c.x=std::clamp(c.x,9,N-10);
            c.z=std::clamp(c.z,9,N-10);
            if(overlaps(doubledMid,a*2,c*2,28) || overlaps(doubledMid,c*2,b*2,28)) continue;
            if(norm(c-mid)<sq(18) || norm(c-mid)>sq(32) || overlaps(c,a,b,22)) continue;
            // Leave the full combat disc outside every room trigger,
            // including the last room. Keep both legs off unrelated stages.
            bool clear=true;
            for(int k=0;k<RoomCount;++k) {
                const Cell p=center[k];
                if(norm(c-p)<sq(22) || overlaps(p,mid,c,34)) clear=false;
                if(k!=edge && k!=edge+1 && (overlaps(p,a,c,34) || overlaps(p,c,b,34)))
                    clear=false;
            }
            for(const auto& road:map.roads) for(std::size_t k=1;k<road.size();++k) {
                const Cell u{int(road[k-1].x),int(road[k-1].z)};
                const Cell w{int(road[k].x),int(road[k].z)};
                if(overlaps(c,u,w,20)) clear=false;
                for(Cell end:{a,b})
                    if(norm(end-u) && norm(end-w) && crosses(c,end,u,w)) clear=false;
            }
            if(!clear) continue;
            int score=rng.between(0,32)-std::abs(norm(c-mid)-sq(23))/8;
            region(c,c,6,[&](Cell p){ if(isFloor(map.tiles[p.index()])) --score; });
            out.forks[out.count++]={c,score};
        }
        std::sort(out.forks.begin(),out.forks.begin()+out.count,[](const Fork& l,const Fork& r){
            return l.score!=r.score ? l.score>r.score : l.site.index()<r.site.index();
        });
        return out;
    }

    bool separate(int i,Cell c,int k,Cell p) const {
        if(norm(c-p)<sq(21)) return false;
        for(int end:{0,1}) {
            const Cell a=center[i+end];
            if(overlaps(p,c,a,22) || overlaps(c,p,center[k+end],22)) return false;
            for(int other:{k,k+1})
                if(other!=i+end && crosses(c,a,p,center[other])) return false;
        }
        return true;
    }

    // Visit candidates in score order. Cache the compatible sites only for
    // forks we try, then intersect their masks before descending. A blocked
    // final bend never needs testing again for each pair of earlier rooms.
    bool choose(Survey& choices,Sites& sites,Banks available,int i=0) const {
        if(i==RoomCount-1) return true;
        for(auto bank=available[i];bank;bank&=bank-1) {
            auto& fork=choices[i].forks[std::countr_zero(bank)];
            if(!fork.links) {
                auto& links=fork.links.emplace(Banks{});
                for(int k=i+1;k<RoomCount-1;++k) for(int j=0;j<choices[k].count;++j)
                    if(separate(i,fork.site,k,choices[k].forks[j].site)) links[k]|=1ULL<<j;
            }
            Banks next=available;
            bool clear=true;
            for(int k=i+1;k<RoomCount-1;++k) {
                next[k]&=(*fork.links)[k];
                if(!next[k]) { clear=false; break; }
            }
            if(!clear) continue;
            sites[i]=fork.site;
            if(choose(choices,sites,next,i+1)) return true;
        }
        return false;
    }

    bool surveySites(Sites& sites,Survey& choices) {
        Banks available{};
        for(int i=0;i<RoomCount-1;++i) {
            choices[i]=options(i);
            if(!choices[i].count) return false;
            available[i]=(1ULL<<choices[i].count)-1;
        }
        return choose(choices,sites,available);
    }

    // A second unused bank can carry an unmarked escape road. It must
    // rejoin without crossing another route and carries no extra terminal.
    std::optional<Cell> escape(int i,const Sites& sites,const Options& options,int previous,Cell bend) const {
        const Cell a=center[i], b=center[i+1];
        for(int j=0;j<options.count;++j) {
            const Cell c=options.forks[j].site;
            if((cross(b-a,c-a)<0)==(cross(b-a,sites[i]-a)<0)) continue;
            if(previous>=0 && !separate(i,c,previous,bend)) continue;
            bool free=true;
            for(int k=0;k<RoomCount-1;++k)
                if(!separate(i,c,k,sites[k])) { free=false; break; }
            if(free) return c;
        }
        return {};
    }

    void sideRoads(const Sites& sites,const Survey& choices) {
        // Give each road fight a turning space. In each half of the district
        // a cross street closes a short circuit back to the previous room
        // through the site, clear of the next room's activation radius.
        for(Cell mid:middle) lane(mid,mid,13,false);
        int previous=-1;
        Cell bend{};
        for(int first:{0,2}) {
            int cut=first+int(rng.coin());
            if(theme!=Theme::Brine && theme!=Theme::Frost) {
                // Prefer to add a bypass on the neighbouring link. Swap
                // their roles when only one bank has enough space.
                for(int i:{cut^1,cut}) {
                    const auto c=escape(i,sites,choices[i],previous,bend);
                    if(!c) continue;
                    lane(center[i],*c,7,false);
                    lane(*c,center[i+1],7,false);
                    previous=i;
                    bend=*c;
                    cut=i^1;
                    break;
                }
            }
            lane(middle[cut],sites[cut],8,false);
        }
    }

    void detour(int i,Cell c) {
        const Cell a=center[i], b=center[i+1], v=b-a;
        map.sites[i]={c.center(),6.f};
        lane(a,c,8,false);
        lane(c,b,8,false);
        const bool swap=std::abs(v.x)<std::abs(v.z);
        const Cell out=c-middle[i];
        const int side=(swap ? out.x : out.z)<0 ? -1 : 1;
        // A guard tile beyond the combat disc keeps the corners of prop
        // footprints clear. Keep the main track and room markings intact.
        region(c,c,8,[&](Cell p){
            const Cell d=p-c;
            const int w=side*(swap ? d.x : d.z);
            const int x=std::abs(swap ? d.z : d.x), z=std::abs(w);
            const int n=norm(d), j=p.index();
            if(n<=sq(7)) keepOpen[j]=true;
            const bool tally=w>=3 && w<=4 && x<=3;
            if(!inside(p,1) || (traffic[j] && !tally) || raised[j]) return;
            Tile tile=Tile::Concrete;
            switch(theme) {
            case Theme::Salt: // Chamfered motor court, twin tracks in the dust.
                if(n>sq(7) && (x>7 || z>7 || x+z>10)) return;
                if(z==3 || z==4) tile=Tile::Asphalt;
                else if(x+z==6) tile=Tile::Metal;
                else if(n>36) tile=Tile::Sand;
                break;
            case Theme::Brine: // Square pump deck with paired gratings.
                if(n>sq(7) && (x>7 || z>6)) return;
                tile=z==5 || x==5 ? Tile::Concrete : Tile::Metal;
                if((x==3 || x==4) && z<=4) tile=Tile::Asphalt;
                break;
            case Theme::Glass: // A broken lens with six silver spokes.
                if(n>sq(7) && (z>6 || 2*x+z>15)) return;
                tile=n<12 ? Tile::Asphalt : Tile::Sand;
                if(z==0 || std::abs(2*x-z)<=1) tile=Tile::Concrete;
                else if(n>=24 && n<=35) tile=Tile::Metal;
                break;
            case Theme::Graveyard: // Ribbed plates across an exposed keel.
                if(n>sq(7) && z>2) return;
                if(z<=1) tile=Tile::Asphalt;
                else if(x%3==0 || z==5) tile=Tile::Metal;
                else if(n>36) tile=Tile::Sand;
                break;
            case Theme::Frost: // A compass rose in a ring of brushed ice.
                if(n>sq(7) && std::min(x,z)>1) return;
                if(x==z || x==0 || z==0) tile=Tile::Asphalt;
                else if(n>=20 && n<=30) tile=Tile::Metal;
                else if(n>36) tile=Tile::Sand;
                break;
            case Theme::Rain: // A dry loading island flanked by grated drains.
                if(n>sq(7) && (x>5 || w<0)) return;
                tile=x<3 ? Tile::Asphalt : (x==4 || z==4 ? Tile::Metal : Tile::Concrete);
                break;
            }
            // One to four bright tally bars at the back of the deck.
            if(tally) tile=x<=i && (x+i)%2==0 ? Tile::Concrete : Tile::Asphalt;
            map.tiles[j]=n<=2 ? Tile::Metal : tile;
            if(n<=sq(7)) raised[j]=true;
        });
        const Cell gap=divide(middle[i]+c,2);
        region(gap,gap,6,[&](Cell p){
            if(norm(p-gap)<=sq(6) && map.tiles[p.index()]==Tile::Void)
                map.tiles[p.index()]=Tile::Pit;
        });
    }

    void salvage(const Sites& sites) {
        // One cache per half, four metres down the exit side of a site.
        // Both sides fit the reserved disc and stay 15 m from every room.
        Cell previous{};
        for(int first:{0,2}) {
            const int i=first+int(rng.coin());
            const Cell c=sites[i], v=center[i+1]-c;
            const Cell off=(std::abs(v.x)>std::abs(v.z) ? Cell{v.x>0 ? 4 : -4,0}
                                                        : Cell{0,v.z>0 ? 4 : -4});
            Cell cache=c+off;
            if(first && norm(cache-previous)<sq(14)) cache=c-off;
            previous=cache;
            map.stashes.push_back(cache.center());
            region(cache,cache,2,[&](Cell p){
                if(norm(p-cache)<=sq(2)) map.tiles[p.index()]=Tile::Metal;
            });
        }
    }

    bool furniture(int room, PropKind kind, Cell goal, Cell toward, int width, int depth, int search) {
        // Exact, grid-aligned footprints. Use a small packing search instead
        // of moving the actor collision independently of the visual prop.
        const bool anchor=room>=0 && int(map.props.size())<RoomCount;
        int best=std::numeric_limits<int>::max();
        Cell at{}, size{};
        const bool preferZ=std::abs(goal.x-toward.x)>std::abs(goal.z-toward.z);
        for(int turn=0; turn<(width==depth ? 1 : 2); ++turn) {
            const bool swap=preferZ!=(turn!=0);
            const Cell extent=swap ? Cell{depth,width} : Cell{width,depth};
            const Cell start=goal-Cell{extent.x/2,extent.z/2};
            region(start,start,search,[&](Cell q){
                if(!inside(q,1) || !inside(q+extent,1)) return;
                const Cell d=q-start;
                int score=norm(d)*4+turn*7;
                if(anchor && q.x+q.z>=toward.x+toward.z-4) score+=2100;
                if(score>=best) return;
                int along=0;
                for(int z=-1;z<=extent.z;++z) for(int x=-1;x<=extent.x;++x) {
                    const Cell p=q+Cell{x,z};
                    const int j=p.index();
                    if(map.tiles[j]==Tile::Block) return;
                    const bool inner=x>=0 && z>=0 && x<extent.x && z<extent.z;
                    if(inner && keepOpen[j]) return;
                    if(!inner && isFloor(map.tiles[j])) ++along;
                }
                if(!anchor && !along) return;
                if(!along) score+=80;
                if(score>=best) return;
                best=score; at=q; size=extent;
            });
        }
        if(best==std::numeric_limits<int>::max()) return false;
        for(int z=0;z<size.z;++z) for(int x=0;x<size.x;++x)
            map.tiles[(at+Cell{x,z}).index()]=Tile::Block;
        const Vec2 half{size.x*0.5f,size.z*0.5f};
        const Vec2 mid{float(at.x)+half.x,float(at.z)+half.z};
        const Vec2 facing=toward.center()-mid;
        const bool longX=size.x>size.z || (size.x==size.z && std::abs(facing.z)>std::abs(facing.x));
        const float heading=longX ? (facing.z>0 ? 0.5f*Pi : -0.5f*Pi) : (facing.x>0 ? 0.0f : Pi);
        map.props.push_back({mid,half,kind,rng.next(),heading,room});
        return true;
    }

    void ingress(Cell c) {
        // Four guaranteed reinforcement lanes at 12 m. A 5-cell strip
        // gives the leading heavy room to cross its threshold and turn.
        for(Cell axis:Axes) {
            for(int depth=8;depth<=14;++depth) for(int w=-2;w<=2;++w) {
                const Cell p=c+axis*depth+perp(axis)*w;
                keepOpen[p.index()]=true;
                Tile& t=map.tiles[p.index()];
                if(!isFloor(t)) t=theme==Theme::Brine ? Tile::Metal : Tile::Concrete;
            }
        }
    }

    bool flank(int i) {
        // Wrap a continuous three metre passage around a solid obstruction
        // just beyond the open combat disc. The entrance at its inner corner
        // is shared with the stage. The two exits straddle the obstacle.
        const Cell c=center[i];
        const int r=i==RoomCount-1 ? 11 : 9;
        const int start=rng.between(0,7);
        for(int j=0;j<16;++j) {
            const int side=(start+j)%8;
            const Cell axis=Axes[side/2], turn=perp(axis)*(side%2 ? 1 : -1);
            // Try the diagonal corners first. If a bridge or a return
            // path occupies them all, slide closer to a cardinal lane.
            const Cell p=j<8 ? c+axis*r+turn*(r-1) : c+axis*(r+1)+turn*(r-3);
            bool free=true;
            region(p,p,4,[&](Cell q){
                if(map.tiles[q.index()]==Tile::Block ||
                   (maxAxis(q-p)<=1 && keepOpen[q.index()])) free=false;
            });
            if(!free) continue;
            region(p,p,4,[&](Cell q){
                if(maxAxis(q-p)<=1) return;
                keepOpen[q.index()]=true;
                Tile& t=map.tiles[q.index()];
                if(!isFloor(t)) t=theme==Theme::Glass ? Tile::Sand : Tile::Metal;
            });
            constexpr PropKind cover[]{PropKind::Vehicle,PropKind::Kiosk,PropKind::Rock,
                                       PropKind::Rubble,PropKind::Rock,PropKind::Vehicle};
            static_assert(std::size(cover)==themeCount);
            return furniture(i,cover[unsigned(theme)],p,c,3,3,0);
        }
        return false;
    }

    void dress() {
        for(Cell c:center) ingress(c);
        // The first five records are district-specific skyline anchors.
        constexpr PropKind anchors[]{PropKind::Tower,PropKind::Pylon,PropKind::Kiosk,
                                     PropKind::Overpass,PropKind::Tower};
        constexpr Cell footprints[]{{4,3},{3,3},{4,3},{6,2},{6,4}};
        for(int i=0;i<RoomCount;++i) {
            const int back=(radius[i]*7+5)/10;
            const Cell c=center[i], box=footprints[i];
            furniture(i,anchors[i],c-Cell{back,back},c,box.x,box.z,22);
        }
        for(int i=0;i<RoomCount;++i) {
            if(flank(i) && i!=RoomCount-1 && rng.coin()) flank(i);
            const Cell c=center[i];
            const int r=radius[i]-1;
            const int side=rng.coin() ? 1 : -1;
            const auto place=[&](PropKind kind,int x,int z,int width,int depth) {
                furniture(i,kind,c+Cell{x,z},c,width,depth,5);
            };
            if(theme==Theme::Brine) {
                // Pump pairs and signal posts flank open working decks.
                place(PropKind::Pylon,-r,3*side,3,3);
                place(PropKind::Pylon,3*side,-r,2,2);
                place(PropKind::Kiosk,-r,-5*side,3,2);
                place(PropKind::Sign,r,-3,2,1);
                place(PropKind::Sign,-2,r,2,1);
                place(PropKind::Rubble,5,r-1,3,2);
                place(i%2 ? PropKind::Overpass : PropKind::Kiosk,7,-r,4,2);
            } else if(theme==Theme::Glass) {
                // Banks of heliostats face the open dune in the foreground.
                place(PropKind::Pylon,-r,0,3,3);
                place(PropKind::Pylon,0,-r,3,3);
                place(PropKind::Pylon,-r+2,6,2,2);
                place(PropKind::Pylon,6,-r+2,2,2);
                place(PropKind::Rock,r,5*side,3,2);
                place(PropKind::Rock,5*side,r,3,2);
                place(PropKind::Sign,-3,r,2,1);
                place(PropKind::Sign,r,-3,2,1);
            } else if(theme==Theme::Frost) {
                // Low ice shelves between paired antenna masts.
                place(PropKind::Pylon,-r,-4,2,2);
                place(PropKind::Pylon,-4,-r,2,2);
                place(PropKind::Kiosk,-r,6,3,2);
                place(PropKind::Rock,r,4*side,4,2);
                place(PropKind::Rock,-5*side,r,4,2);
                place(PropKind::Sign,r-3,-8,2,1);
                place(PropKind::Sign,7,r-3,2,1);
            } else if(theme==Theme::Rain) {
                // A canopy and market stalls above the bank, abandoned
                // vehicles facing downstream along the lower embankment.
                place(PropKind::Overpass,-r,3*side,5,2);
                place(PropKind::Kiosk,3*side,-r,4,2);
                place(PropKind::Kiosk,8,-r+2,3,2);
                place(PropKind::Pylon,-r,-6,2,2);
                place(PropKind::Vehicle,r,-4*side,4,2);
                place(PropKind::Rubble,6,r,3,2);
                place(PropKind::Sign,-4,r,2,1);
            } else if(theme==Theme::Graveyard) {
                // Long broken hulls on the far bank, vehicle cover on the
                // camera side, and a low piece of debris between the bays.
                place(PropKind::Overpass,-r,3*side,6,2);
                place(PropKind::Overpass,3*side,-r,5,2);
                place(PropKind::Vehicle,r,-4,4,2);
                place(PropKind::Vehicle,-4,r,3,2);
                place(PropKind::Rubble,r,2,3,2);
                place(PropKind::Rubble,2,r,3,2);
                place(PropKind::Sign,6,r-3,2,1);
                place(PropKind::Sign,r-3,6,2,1);
            } else switch(i) {
            case 0:
                // Frame spawn, keeping the foreground silhouette low.
                place(PropKind::Sign,-2,r,2,1);
                place(PropKind::Sign,r,-2,2,1);
                place(PropKind::Vehicle,r-2,5,4,2);
                place(PropKind::Rock,5,r-1,3,2);
                place(PropKind::Rubble,r/2,-r,3,2);
                place(PropKind::Kiosk,-r,4*side,3,2);
                furniture(i,PropKind::Rubble,c+Cell{-1,-r-1},c,2,2,4);
                break;
            case 1:
                // Staggered converter pylons with mineral spill beneath them.
                place(PropKind::Pylon,-r,3*side,3,3);
                place(PropKind::Pylon,4*side,-r,2,2);
                place(PropKind::Rock,r-2,-5,3,2);
                place(PropKind::Rock,r,0,3,2);
                place(PropKind::Sign,-4,r-1,2,1);
                place(PropKind::Rubble,4,r,3,2);
                break;
            case 2:
                // A market row, a second stall opposite it and a loading bay.
                place(PropKind::Kiosk,-r,-1,3,2);
                place(PropKind::Kiosk,-r+1,5,3,2);
                place(PropKind::Kiosk,3*side,-r,3,2);
                place(PropKind::Sign,r-1,-6,2,1);
                place(PropKind::Sign,-6,r-1,2,1);
                place(PropKind::Vehicle,r,3*side,3,2);
                place(PropKind::Rubble,1,r,2,2);
                break;
            case 3:
                // A second severed span above a two-vehicle pile-up.
                place(PropKind::Overpass,4,-r-1,5,2);
                place(PropKind::Pylon,-r,2*side,2,2);
                place(PropKind::Vehicle,r-1,-4,4,2);
                place(PropKind::Vehicle,r+1,2,3,2);
                place(PropKind::Rubble,r-2,6,3,2);
                place(PropKind::Rubble,2,r-1,3,2);
                place(PropKind::Sign,-5,r,2,1);
                break;
            default:
                // A broken containment ring. Leave the foreground unbuilt.
                place(PropKind::Pylon,-r,3*side,2,2);
                place(PropKind::Pylon,3*side,-r,2,2);
                place(PropKind::Rock,r-2,-6,3,2);
                place(PropKind::Rock,-6,r-2,3,2);
                place(PropKind::Rock,r,2,3,2);
                place(PropKind::Rubble,1,r,2,2);
                break;
            }
            const Cell gulf=c+Cell{-r-3,3*side};
            region(gulf,gulf,5,[&](Cell p){
                if(norm(p-gulf)<=sq(4) && map.tiles[p.index()]==Tile::Void)
                    map.tiles[p.index()]=Tile::Pit;
            });
        }
        for(int i=0;i<RoomCount-1;++i) {
            const Cell v=center[i+1]-center[i];
            const Cell off=divide(perp(v)*6,maxAxis(v));
            if(theme==Theme::Brine) {
                const Cell mid=divide(center[i]+center[i+1],2);
                const Cell edge=divide(perp(v)*8,maxAxis(v));
                furniture(-1,PropKind::Pylon,mid+edge,mid,2,2,3);
                furniture(-1,PropKind::Pylon,mid-edge,mid,2,2,3);
            } else {
                const bool wreck=theme==Theme::Graveyard;
                const auto first=wreck ? PropKind::Vehicle : PropKind::Pylon;
                furniture(-1,first,middle[i]+off,middle[i],wreck ? 4 : 2,2,4);
                const auto second=theme==Theme::Glass ? PropKind::Rock :
                    (wreck || rng.coin() ? PropKind::Vehicle : PropKind::Rock);
                furniture(-1,second,middle[i]-off,middle[i],3,2,4);
            }
        }
        for(Vec2 cache:map.stashes) {
            const Cell p{int(cache.x),int(cache.z)};
            furniture(-1,PropKind::Kiosk,p-Cell{3,3},p,3,2,5);
        }
    }

    void margins() {
        // Delete isolated pockets left by collapsed buildings. The outer
        // three metres are exposed foundations. Everything farther is void.
        std::array<bool,Area> reached{};
        std::array<std::uint16_t,Area> queue{};
        int head=0,tail=0;
        const auto visit=[&](Cell p) {
            if(inside(p) && !reached[p.index()] && isFloor(map.tiles[p.index()])) {
                reached[p.index()]=true;
                queue[tail++]=std::uint16_t(p.index());
            }
        };
        visit(center[0]);
        while(head<tail) {
            const Cell p=cellAt(queue[head++]);
            for(Cell d:Axes) visit(p+d);
        }
        for(int i=0;i<Area;++i)
            if(isFloor(map.tiles[i]) && !reached[i]) map.tiles[i]=Tile::Void;
        for(int i=0;i<tail;++i) {
            const Cell p=cellAt(queue[i]);
            bool edge=false;
            for(Cell d:Axes) if(!isFloor(map.tile(p.x+d.x,p.z+d.z))) { edge=true; break; }
            if(edge) region(p,p,3,[&](Cell q) {
                if(map.tiles[q.index()]==Tile::Void && norm(q-p)<=10) {
                    const bool water=(theme==Theme::Brine && (traffic[p.index()] || dune(q)<181)) ||
                                     (theme==Theme::Rain && dune(q)<159);
                    map.tiles[q.index()]=water ? Tile::Pit : Tile::Ruin;
                }
            });
        }
    }

    bool generate(int attempt) {
        // Keep the original rooms on the second pass and turn tight
        // bridges inward. Only re-plan if the compact roads still fail.
        constexpr int maxSurveys=8;
        Sites sites{};
        Survey choices{};
        if(attempt>1) rng.stream=mix(map.seed^std::uint32_t(attempt)*0x7f4a7c15u);
        if(attempt<maxSurveys) plan();
        else {
            // A fixed right-angle quay can fit four separate outer decks
            // even with the widest offsets on the highway.
            center={Cell{32,32},Cell{76,32},Cell{119,32},Cell{119,76},Cell{119,120}};
            sites={Cell{54,9},Cell{98,9},Cell{142,54},Cell{142,98}};
        }
        for(int i=0;i<RoomCount;++i) arena(i);
        map.spawn=(center[0]+Cell{4,4}).center();
        for(int i=0;i<RoomCount-1;++i) boulevard(i,attempt>0);
        if(attempt<maxSurveys && !surveySites(sites,choices)) return false;
        sideRoads(sites,choices);
        for(int i=0;i<RoomCount-1;++i) detour(i,sites[i]);
        salvage(sites);
        dress();
        margins();
        return true;
    }
};

// The Minkowski sum of a wall tile and a moving disc has four flats and
// four *round* corners. Intersection with the expanded box alone makes
// diagonal dodges stick on the invisible square corners.
struct Impact {
    float t{1.0f};
    Vec2 normal{};
};
bool finite(Vec2 p) { return std::isfinite(p.x) && std::isfinite(p.z); }
bool validRadius(float r) { return std::isfinite(r) && r>=0.0f && r<=N*0.5f; }

Impact cast(const Map& map, Vec2 p, Vec2 d, float r, bool anyHit=false) {
    Impact hit;
    const float d2=lengthSq(d);
    if(d2<1e-14f) return hit;
    const Vec2 q=p+d;
    const int x0=std::max(-1,int(std::floor(std::min(p.x,q.x)-r)));
    const int z0=std::max(-1,int(std::floor(std::min(p.z,q.z)-r)));
    const int x1=std::min(N,int(std::floor(std::max(p.x,q.x)+r)));
    const int z1=std::min(N,int(std::floor(std::max(p.z,q.z)+r)));
    const float skinTime=0.00003f/std::sqrt(d2);
    const auto consider=[&](float t,Vec2 n) {
        if(t>=-skinTime && t<hit.t && dot(d,n)<0.0f)
            hit={std::max(0.0f,t),n};
    };
    // Intersect a long sweep with each row's expanded strip. Testing the
    // whole bounding rectangle makes a diagonal visibility check quadratic.
    // Round the strip outward by a tile to keep tangent contacts conservative.
    const bool clip=std::abs(d.z)>6.f && std::abs(d.x)>6.f;
    const double slope=clip ? double(d.x)/d.z : 0.0;
    const double reach=(double(r)+.5)*std::abs(slope)+r;
    for(int z=z0;z<=z1;++z) {
        int begin=x0, end=x1;
        if(clip) {
            const double middle=p.x+(double(z)+.5-p.z)*slope;
            begin=std::max(begin,int(std::floor(middle-reach))-1);
            end=std::min(end,int(std::floor(middle+reach))+1);
        }
        for(int x=begin;x<=end;++x) {
            if(isFloor(map.tile(x,z))) continue;
            const float left=float(x), right=left+1, top=float(z), bottom=top+1;
            if(d.x!=0) {
                const float nx=d.x>0 ? -1.0f : 1.0f;
                // Keep the expanded face and corner on the same contact plane.
                // Float-rounding the plane before solving can leave a hairline seam.
                const double t=((d.x>0 ? double(left) : right)+double(r)*nx-p.x)/d.x;
                const double at=p.z+t*d.z;
                if(at>=top && at<=bottom) consider(float(t),{nx,0});
            }
            if(d.z!=0) {
                const float nz=d.z>0 ? -1.0f : 1.0f;
                const double t=((d.z>0 ? double(top) : bottom)+double(r)*nz-p.z)/d.z;
                const double at=p.x+t*d.x;
                if(at>=left && at<=right) consider(float(t),{0,nz});
            }
            if(r==0) continue;
            // Compute the discriminant from the perpendicular distance. This
            // avoids catastrophic cancellation on long rays parallel to a wall.
            const auto corner=[&](float x0c,float z0c,float sx,float sz) {
                const double vx=double(p.x)-x0c, vz=double(p.z)-z0c;
                const double along=vx*d.x+vz*d.z;
                if(along>=0.0) return;
                const double side=vx*d.z-vz*d.x;
                const double a=double(d.x)*d.x+double(d.z)*d.z;
                const double discriminant=double(r)*r*a-side*side;
                if(discriminant<=0.0) return;
                const double t=(-along-std::sqrt(discriminant))/a;
                if(t>=hit.t || t< -skinTime) return;
                const Vec2 n{float(vx+d.x*t),float(vz+d.z*t)};
                if(n.x*sx>=0 && n.z*sz>=0) consider(float(t),normalized(n));
            };
            corner(left,top,-1,-1); corner(right,top,1,-1);
            corner(left,bottom,-1,1); corner(right,bottom,1,1);
        }
        if(anyHit && hit.t<1.0f) return hit;
    }
    return hit;
}

// Use the centreline of the narrowest whole-tile passage a disc fits.
// Odd widths run through tile centres. Even widths run along tile edges,
// with junctions at vertices. Both grids use the same number of nodes.
Vec2 pathPoint(Cell p,bool vertex) {
    return vertex ? Vec2{float(p.x),float(p.z)} : p.center();
}

// On either lattice 4 * (distance to nearest wall)^2 is integral. Cache
// exact clearances for the active lattice. Comparing tile bytes handles
// changes in place as well as a new district at an old address.
struct Clearance {
    std::array<Tile,Area> source{};
    std::array<std::uint8_t,Area> centres{},vertices{};
    void select(const Map& map) {
        if(std::memcmp(source.data(),map.tiles.data(),sizeof(Tile)*Area)==0) return;
        source=map.tiles;
        centres.fill(0);
        vertices.fill(0);
    }
    bool fits(Cell p,float threshold,bool vertex) {
        auto& cached=(vertex ? vertices : centres)[p.index()];
        if(cached) return float(cached-1)>=threshold;
        int value=25;
        for(int z=-2;z<=2;++z) for(int x=-2;x<=2;++x) {
            const Cell q=p+Cell{x,z};
            if(inside(q) && isFloor(source[q.index()])) continue;
            const int dx=std::max(0,std::abs(2*x+int(vertex))-1);
            const int dz=std::max(0,std::abs(2*z+int(vertex))-1);
            value=std::min(value,sq(dx)+sq(dz));
        }
        cached=std::uint8_t(value+1); // A vertex touching a wall has zero clearance.
        return float(value)>=threshold;
    }
};

int anchorCell(const Map& map,Vec2 p,float r,bool vertex) {
    const float bias=vertex ? .5f : 0.f;
    const Cell root{int(p.x+bias),int(p.z+bias)};
    if(map.clearSegment(p,pathPoint(root,vertex),r)) return root.index();
    float best=std::numeric_limits<float>::max();
    int answer=-1;
    region(root,root,2,[&](Cell candidate) {
        const Vec2 point=pathPoint(candidate,vertex);
        const float d=lengthSq(point-p);
        if(d<best && map.clearSegment(p,point,r)) {
            answer=candidate.index();
            best=d;
        }
    });
    return answer;
}

template<class Function>
void ringAround(Cell origin,int ring,Function visit) {
    for(int k=-ring;k<=ring;++k) {
        visit(origin+Cell{k,ring});
        if(ring>0) visit(origin+Cell{k,-ring});
        if(k>-ring && k<ring) {
            visit(origin+Cell{ring,k});
            visit(origin+Cell{-ring,k});
        }
    }
}

} // namespace

Map generateMap(std::uint32_t seed) {
    for(int attempt=0;;++attempt) {
        District district(seed);
        if(district.generate(attempt)) return std::move(district.map);
    }
}

bool Map::walkable(Vec2 p, float r) const {
    if(!finite(p) || !validRadius(r) || p.x<r || p.z<r || p.x>N-r || p.z>N-r) return false;
    if(!isFloor(tile(int(p.x),int(p.z)))) return false;
    if(r==0.0f) return true;
    for(int z=int(p.z-r);z<=int(p.z+r);++z) {
        for(int x=int(p.x-r);x<=int(p.x+r);++x) {
            if(isFloor(tile(x,z))) continue;
            const float dx=p.x-std::clamp(p.x,float(x),float(x+1));
            const float dz=p.z-std::clamp(p.z,float(z),float(z+1));
            if(dx*dx+dz*dz<r*r) return false;
        }
    }
    return true;
}

bool Map::clearSegment(Vec2 from, Vec2 to, float r) const {
    return walkable(from,r) && walkable(to,r) && cast(*this,from,to-from,r,true).t>=1.0f;
}

Vec2 Map::nearestFree(Vec2 p, float r) const {
    if(!finite(p)) p=finite(spawn) ? spawn : Vec2{};
    if(!validRadius(r)) return p;
    if(walkable(p,r)) return p;
    p.x=std::clamp(p.x,0.0f,float(N)-0.001f);
    p.z=std::clamp(p.z,0.0f,float(N)-0.001f);
    const Cell a{int(p.x),int(p.z)};
    Vec2 best=p;
    float d2=std::numeric_limits<float>::max();
    const auto consider=[&](Cell q) {
        if(!inside(q)) return;
        const float score=lengthSq(q.center()-p);
        if(score<d2 && walkable(q.center(),r)) { d2=score; best=q.center(); }
    };
    for(int ring=0;ring<N;++ring) {
        ringAround(a,ring,consider);
        if(d2<=float(sq(ring))) break;
    }
    if(d2==std::numeric_limits<float>::max()) return p; // no safe center in this map
    // Settle as close as possible to the requested point without crossing
    // a wall or placing an actor at an arbitrary half-tile offset.
    const Vec2 d=p-best;
    const Impact hit=cast(*this,best,d,r);
    const Vec2 adjusted=best+d*std::max(0.0f,hit.t-0.001f/std::max(0.001f,length(d)));
    return walkable(adjusted,r) ? adjusted : best;
}

Vec2 Map::move(Vec2 p, Vec2 delta, float r) const {
    if(!walkable(p,r)) p=nearestFree(p,r);
    if(!finite(delta) || !walkable(p,r)) return p;
    // A valid straight line cannot travel farther than the map diagonal.
    // Limit untrusted extreme movement before converting swept bounds to ints.
    const float scale=std::max(std::abs(delta.x),std::abs(delta.z));
    if(scale>2*N) delta*=float(2*N)/scale;
    for(int slide=0;slide<5 && lengthSq(delta)>1e-14f;++slide) {
        const Impact impact=cast(*this,p,delta,r);
        if(impact.t>=1.0f) {
            const Vec2 to=p+delta;
            if(walkable(to,r)) return to;
            // An exact endpoint can be rounded across the contact plane.
            const Vec2 shortOfContact=to-delta*std::min(1.0f,0.00025f/length(delta));
            return walkable(shortOfContact,r) ? shortOfContact : p;
        }
        const float advance=std::max(0.0f,impact.t-0.00025f/length(delta));
        const Vec2 q=p+delta*advance;
        if(walkable(q,r)) p=q;
        delta*=1.0f-impact.t;
        delta-=impact.normal*dot(delta,impact.normal);
    }
    return p;
}

Vec2 Map::pathWaypoint(Vec2 from, Vec2 to, float r) const {
    // Chasing an actor in the same arena is usually one unobstructed cast.
    if(!walkable(from,r)) return nearestFree(from,r);
    constexpr float sight=.05f; // Same sight test as chase().
    const Vec2 requested=to;
    if(!walkable(to,r)) to=nearestFree(to,r);
    // nearestFree can project a smaller actor onto the wrong side of a
    // wall. Do not end the search there if the real target stays hidden.
    const bool blind=r>.5f && to!=requested && walkable(requested,sight) &&
                     !clearSegment(to,requested,sight);
    if(!blind && clearSegment(from,to,r)) return to;
    // A terminal is reached from the preceding room. An obstacle on its
    // rim can make the grid's shortest path go through the next encounter.
    // Rejoin the visible part of the approach before searching the grid.
    for(int i=0;i<RoomCount-1;++i) {
        if(sites[i].radius<=0 || to!=sites[i].center) continue;
        const Vec2 origin=rooms[i].center;
        if(lengthSq(from-origin)>lengthSq(to-origin)) break;
        for(float t:{.75f,.5f,.25f,0.f}) {
            const Vec2 point=origin+(to-origin)*t;
            if(clearSegment(from,point,r) && clearSegment(point,to,r)) return point;
        }
        break;
    }
    const bool vertex=r>.5f && int(std::ceil(2*r))%2==0;
    const auto point=[&](int at){return pathPoint(cellAt(at),vertex);};
    const int start=anchorCell(*this,from,r,vertex);
    if(start<0) return from;
    const int goal=blind ? -1 : anchorCell(*this,to,r,vertex);
    thread_local Clearance clearance;
    const bool cached=r>0.5f && r<=2.5f;
    if(cached) clearance.select(*this);
    const float threshold=4*r*r;
    // A staggered pair of corners can leave a diagonal opening without
    // space for a cardinal turn. The closest corners are sqrt(2) m apart
    // across a 1 x 1 step and sqrt(5) m apart across a 2 x 1 step.
    constexpr Cell steps[]={{1,0},{0,1},{-1,0},{0,-1},{1,1},{-1,1},{-1,-1},{1,-1},
                            {2,1},{1,2},{-1,2},{-2,1},{-2,-1},{-1,-2},{1,-2},{2,-1}};
    const int directions=vertex && threshold<=2.f ? 8 : threshold>4 && threshold<=5 ? 16 : 4;
    constexpr std::uint16_t wall=0xffff;
    std::array<std::uint16_t,Area> parent{}; // parent+1; zero = unvisited
    std::array<std::uint16_t,Area> queue;
    int head=0,tail=0,closest=start;
    float best=lengthSq(point(start)-to);
    queue[tail++]=std::uint16_t(start);
    parent[start]=std::uint16_t(start+1);
    while(head<tail) {
        const int at=queue[head++];
        if(at==goal) { closest=at; break; }
        const Cell p=cellAt(at);
        // Only inspect diagonal exits along a blocked cardinal edge.
        int count=4;
        for(int k=0;k<count;++k) {
            const Cell next=p+steps[k];
            if(!inside(next)) continue;
            const int j=next.index();
            if(parent[j]) {
                if(parent[j]==wall) count=directions;
                continue;
            }
            if(!isFloor(tiles[j]) ||
               (r>.5f && !(cached ? clearance.fits(next,threshold,vertex) : walkable(point(j),r)))) {
                parent[j]=wall;
                count=directions;
                continue;
            }
            parent[j]=std::uint16_t(at+1);
            queue[tail++]=std::uint16_t(j);
            const float score=lengthSq(point(j)-to);
            if(score<best) { best=score; closest=j; }
        }
    }
    // A smaller target can occupy a pocket the pursuer cannot enter.
    // Prefer a reachable sightline to the actual target over a closer
    // blind wall. Never use that sightline as a movement segment.
    if(r>.5f && closest!=goal && walkable(requested,sight) &&
       !clearSegment(point(closest),requested,sight)) {
        const Cell origin{int(requested.x),int(requested.z)};
        constexpr int reach=15;
        float distanceSq=float(sq(reach));
        const auto look=[&](Cell p) {
            if(!inside(p)) return;
            const int j=p.index();
            if(!parent[j] || parent[j]==wall) return;
            const Vec2 pos=point(j);
            const float d=lengthSq(pos-requested);
            if(d<distanceSq && clearSegment(pos,requested,sight)) {
                closest=j;
                distanceSq=d;
            }
        };
        for(int ring=0;ring<=reach;++ring) {
            ringAround(origin,ring,look);
            if(distanceSq<=float(sq(ring))) break;
        }
    }
    int count=0;
    for(int at=closest; at!=start; at=parent[at]-1) queue[count++]=std::uint16_t(at);
    Vec2 waypoint=point(start);
    while(count>0) {
        const Vec2 candidate=point(queue[--count]);
        if(!clearSegment(from,candidate,r)) break;
        waypoint=candidate;
    }
    return waypoint;
}

} // namespace ml
