#include "map.hpp"
#include "themes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <utility>

namespace ml {
namespace {

constexpr int N = MapSize;
constexpr int Area = N*N;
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
    return 4LL*sq(cross(w,v))<=std::int64_t(n)*sq(diameter);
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
        family(int((mix((seed-1u)>>2u)>>2u)&3u)),rng{seed} {
        map.seed=seed;
        map.props.reserve(64);
    }

    bool candidate(int i, Cell p) const {
        const Cell a=center[i-1];
        if(norm(a-p)<sq(31) || norm(a-p)>sq(43)) return false;
        for(int k=0;k<i-1;++k) {
            const Cell b=center[k], c=center[k+1];
            if(norm(p-b)<sq(30) || overlaps(b,a,p,39) || overlaps(p,b,c,39)) return false;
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
        const int x[]={rng.between(17,22),rng.between(54,57),rng.between(89,94)};
        const int z[]={rng.between(17,22),rng.between(54,57),rng.between(89,94)};
        for(int i=0;i<RoomCount;++i) center[i]={x[path[i].x],z[path[i].z]};
    }

    void collectors() {
        // Five of six collectors orbit an open heat sink. The gap changes
        // direction with the seed. Integer vectors avoid platform trig drift.
        constexpr Cell ring[]={{1000,0},{966,259},{866,500},{707,707},{500,866},{259,966}};
        const Cell hub{rng.between(54,57),rng.between(54,57)};
        const int start=rng.between(0,23), step=rng.coin() ? 4 : -4;
        for(int i=0;i<RoomCount;++i) {
            const int angle=(start+i*step+24)%24;
            Cell v=ring[angle%6];
            for(int k=0;k<angle/6;++k) v=perp(v);
            center[i]=hub+divide(v*rng.between(34,37),1000);
        }
    }

    void berths() {
        // Each fight crosses the keel to the opposite bank. A pair of
        // adjacent berths on one bank must still be at least 30 m apart.
        const bool swap=rng.coin();
        const int along=rng.coin() ? 1 : -1;
        const int side=rng.coin() ? 1 : -1;
        const int keel=rng.between(37,74);
        for(int i=0;i<RoomCount;++i) {
            const int u=56+along*((i-2)*18+rng.between(-2,2));
            const int v=keel+(i%2 ? side : -side)*rng.between(15,18);
            center[i]=swap ? Cell{v,u} : Cell{u,v};
        }
    }

    void survey() {
        // A guide sets the turns of a route, never the exact play space.
        // Walk the sites in either direction, mirror across either axis,
        // then move each site independently within a four metre allowance.
        // The original generators supply the fourth family of each district.
        constexpr Cell guides[4][3][RoomCount]{
            { // Salt: folded viaduct, open beltway, street through the blocks.
                {{18,29},{52,17},{88,33},{56,53},{75,86}},
                {{22,38},{24,77},{57,93},{88,72},{77,34}},
                {{18,22},{21,61},{53,82},{54,43},{90,30}}
            },
            { // Brine: returning quay, stepped locks, outside breakwater.
                {{18,18},{55,18},{92,18},{92,57},{53,57}},
                {{18,18},{18,51},{56,51},{56,91},{93,91}},
                {{21,18},{21,55},{21,91},{57,91},{91,91}}
            },
            { // Glass: overlapping reflector rows, open fan, divided array.
                {{18,41},{44,68},{73,45},{48,18},{88,18}},
                {{18,54},{44,28},{80,19},{90,58},{68,90}},
                {{30,20},{18,54},{35,87},{61,60},{90,82}}
            },
            { // Iron: twin slipways, scissor cut, dry dock around the bay.
                {{18,19},{20,54},{55,36},{90,54},{90,17}},
                {{20,46},{44,76},{73,52},{47,20},{86,20}},
                {{34,18},{21,52},{39,88},{75,91},{75,52}}
            }
        };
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
                const Cell p=origin+Cell{rng.between(-4,4),rng.between(-4,4)};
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
            if(!inside(center[i],17) || (i && !candidate(i,center[i]))) return false;
        return true;
    }

    void plan() {
        if(family) return survey();
        if(theme==Theme::Brine) return docks();
        if(theme==Theme::Glass) return collectors();
        if(theme==Theme::Graveyard) return berths();
        // Sample the street graph in traversal order. A route may wrap around
        // itself but no later node is allowed to swallow an earlier street.
        for(int attempt=0;attempt<32;++attempt) {
            center[0]={rng.between(17,26),rng.between(17,N-18)};
            if(rng.coin()) center[0].x=N-1-center[0].x;
            if(rng.coin()) std::swap(center[0].x,center[0].z);
            int placed=1;
            for(;placed<RoomCount;++placed) {
                bool found=false;
                for(int k=0;k<160;++k) {
                    Cell q{rng.between(17,N-18), rng.between(17,N-18)};
                    if(candidate(placed,q)) { center[placed]=q; found=true; break; }
                }
                if(!found) break;
            }
            if(placed==RoomCount) return;
        }
        // Deterministic bounded fallback for particularly unlucky streams.
        center={Cell{20,79},Cell{29,42},Cell{61,23},Cell{86,51},Cell{66,87}};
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
        const int r=radius[i]=(i==4 ? 14 : rng.between(10,family ? 13 : 12));
        map.rooms[i]={c.center(),float(r)};
        const int safe=i==4 ? 11 : 8;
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
            // Square-ended traffic bends need the diagonal tile beyond the
            // elbow reserved too. A 2.5 m envelope protects a 2 m turn.
            const bool hard=overlaps(p,a,b,theme==Theme::Brine && primary ? 5 : width-2);
            if(hard) keepOpen[j]=true;
            if(raised[j] || (!primary && traffic[j])) return;
            const int drift=dune(p);
            if(!overlaps(p,a,b,width)) {
                if(theme!=Theme::Brine && overlaps(p,a,b,width+3) && drift>111 && !isFloor(map.tiles[j]))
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
                        (overlaps(p,a,b,5) && drift<94 ? Tile::Metal : Tile::Sand);
                } else {
                    map.tiles[j]=!hard ? Tile::Sand :
                        (primary && overlaps(p,a,b,4) ? Tile::Concrete : Tile::Metal);
                }
                return;
            }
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
            const Cell along=divide(v,maxAxis(v)), end=along*6;
            Cell side=perp(along)*(rng.coin() ? 1 : -1);
            if(compact && inner(side,a-Cell{N/2,N/2})>0) side=side*(-1);
            const Cell out=side*rng.between(4,5), back=side*4;
            const Cell c=a+end, d=b-end;
            middle[i]=divide(c+d,2)+out;
            map.roads[i]={a.center(),c.center(),(c+out).center(),
                          (d+out).center(),d.center(),b.center()};
            lane(a,c,6,true); lane(c,c+out,6,true); lane(c+out,d+out,6,true);
            lane(d+out,d,6,true); lane(d,b,6,true);
            lane(c,c-back,4,false); lane(c-back,d-back,4,false); lane(d-back,d,4,false);
            return;
        }
        if(theme==Theme::Glass) {
            middle[i]=divide(a+b,2);
            map.roads[i]={a.center(),b.center()};
            lane(a,b,rng.between(12,14),true);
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
    struct Fork { Cell site; int score; };
    static constexpr std::array shifts{0,-2,2,-5,5}, steps{9,11,13,16,19};
    struct Options {
        std::array<Fork,2*shifts.size()*steps.size()> forks{};
        int count{};
    };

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
            c.x=std::clamp(c.x,7,N-8);
            c.z=std::clamp(c.z,7,N-8);
            if(overlaps(doubledMid,a*2,c*2,28) || overlaps(doubledMid,c*2,b*2,28)) continue;
            if(norm(c-mid)>sq(32) || overlaps(c,a,b,16)) continue;
            // Leave the full combat disc outside every room trigger,
            // including the last room. Keep both legs off unrelated stages.
            bool clear=true;
            for(int k=0;k<RoomCount;++k) {
                const Cell p=center[k];
                if(norm(c-p)<sq(19)) clear=false;
                if(k!=edge && k!=edge+1 && (overlaps(p,a,c,28) || overlaps(p,c,b,28)))
                    clear=false;
            }
            for(const auto& road:map.roads) for(std::size_t k=1;k<road.size();++k) {
                const Cell u{int(road[k-1].x),int(road[k-1].z)};
                const Cell w{int(road[k].x),int(road[k].z)};
                if(overlaps(c,u,w,16)) clear=false;
                for(Cell end:{a,b})
                    if(norm(end-u) && norm(end-w) && crosses(c,end,u,w)) clear=false;
            }
            if(!clear) continue;
            int score=rng.between(0,32)-std::abs(norm(c-mid)-sq(17))/6;
            region(c,c,6,[&](Cell p){ if(isFloor(map.tiles[p.index()])) --score; });
            out.forks[out.count++]={c,score};
        }
        std::sort(out.forks.begin(),out.forks.begin()+out.count,[](Fork l,Fork r){
            return l.score!=r.score ? l.score>r.score : l.site.index()<r.site.index();
        });
        return out;
    }

    // Joint choice prevents two good cuts around a hairpin from meeting
    // in the same alley. Only four links, with a fixed survey per link.
    bool choose(const std::array<Options,RoomCount-1>& choices,Sites& sites,int i=0) const {
        if(i==RoomCount-1) return true;
        for(int j=0;j<choices[i].count;++j) {
            const Cell c=choices[i].forks[j].site;
            bool clear=true;
            for(int k=0;k<i;++k) {
                const Cell p=sites[k];
                if(norm(c-p)<sq(18)) clear=false;
                for(int end:{0,1}) {
                    const Cell a=center[i+end];
                    if(overlaps(p,c,a,18) || overlaps(c,p,center[k+end],18)) clear=false;
                    for(int other:{k,k+1})
                        if(other!=i+end && crosses(c,a,p,center[other])) clear=false;
                }
            }
            if(!clear) continue;
            sites[i]=c;
            if(choose(choices,sites,i+1)) return true;
        }
        return false;
    }

    bool surveySites(Sites& sites) {
        std::array<Options,RoomCount-1> choices{};
        for(int i=0;i<RoomCount-1;++i) {
            choices[i]=options(i);
            if(!choices[i].count) return false;
        }
        return choose(choices,sites);
    }

    void detour(int i,Cell c) {
        const Cell a=center[i], b=center[i+1], v=b-a;
        map.sites[i]={c.center(),6.f};
        lane(a,c,7,false);
        lane(c,b,7,false);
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
        // Four guaranteed reinforcement lanes at 10 m. A 5-cell strip
        // gives the leading heavy room to cross its threshold and turn.
        for(Cell axis:Axes) {
            for(int depth=6;depth<=12;++depth) for(int w=-2;w<=2;++w) {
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
        const int r=i==RoomCount-1 ? 10 : 8;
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
            constexpr PropKind cover[]{PropKind::Vehicle,PropKind::Kiosk,PropKind::Rock,PropKind::Rubble};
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
                    const bool water=theme==Theme::Brine && (traffic[p.index()] || dune(q)<181);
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
        if(attempt>1) rng.stream=mix(map.seed^std::uint32_t(attempt)*0x7f4a7c15u);
        if(attempt<maxSurveys) plan();
        else {
            // A fixed right-angle quay can fit four separate outer decks
            // even with the widest offsets on the highway.
            center={Cell{24,24},Cell{56,24},Cell{88,24},Cell{88,56},Cell{88,88}};
            sites={Cell{40,8},Cell{72,8},Cell{103,40},Cell{103,72}};
        }
        for(int i=0;i<RoomCount;++i) arena(i);
        map.spawn=(center[0]+Cell{4,4}).center();
        for(int i=0;i<RoomCount-1;++i) boulevard(i,attempt>0);
        if(attempt<maxSurveys && !surveySites(sites)) return false;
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

Impact cast(const Map& map, Vec2 p, Vec2 d, float r) {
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
    for(int z=z0;z<=z1;++z) for(int x=x0;x<=x1;++x) {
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
    return walkable(from,r) && walkable(to,r) && cast(*this,from,to-from,r).t>=1.0f;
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
