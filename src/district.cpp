#include "district.hpp"
#include "atmosphere.hpp"
#include "themes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <utility>

// Everything in this file is presentation only. The map is authoritative for
// floor continuity, blockers and travel. District detail never consumes sim RNG.
namespace ml {
namespace {
using V = Vector3;
using C = Color;
constexpr float tau = 6.28318530718f;
constexpr float quarter = tau * .25f;
constexpr float rootHalf = .70710678118f;

constexpr C ink(unsigned value) {
    return {static_cast<unsigned char>(value >> 16), static_cast<unsigned char>(value >> 8),
            static_cast<unsigned char>(value), 255};
}
C tint(C c, float v) {
    auto channel = [v](unsigned char k) { return static_cast<unsigned char>(std::clamp(k*v,0.f,255.f)); };
    return {channel(c.r),channel(c.g),channel(c.b),c.a};
}
C mixInk(C a,C b,float t) {
    auto lerp=[t](unsigned char x,unsigned char y) { return static_cast<unsigned char>(x+(y-x)*t+.5f); };
    return {lerp(a.r,b.r),lerp(a.g,b.g),lerp(a.b,b.b),255};
}
float smooth(float a,float b,float v) {
    float x=std::clamp((v-a)/(b-a),0.f,1.f);
    return x*x*(3.f-2.f*x);
}

// Enamel in deep shade. Light comes from lamps, windows and signs rather than
// uniformly bright albedo. Yellow is reserved for traffic and maintenance.
constexpr C tar=ink(0x10151e), rubber=ink(0x171821), cavity=ink(0x090f17);
constexpr C steel=ink(0x435565), zinc=ink(0x77838a), steelBlue=ink(0x303e50);
constexpr C slate=ink(0x3e4853), concrete=ink(0x6e6e73), bone=ink(0xb0a08c);
constexpr C petrol=ink(0x234854), oxblood=ink(0x763b39), rust=ink(0x9f5136);
constexpr C brass=ink(0xdc9447), vitrified=ink(0x162a36), dirt=ink(0x88604c);
constexpr C cyan=ink(0x32e4fe), frost=ink(0xb9fbff), amber=ink(0xff8236);
constexpr C rose=ink(0xff306b), gold=ink(0xffca76);
constexpr C jade=ink(0x39ffc0), scarlet=ink(0xff3322);
constexpr C heater=ink(0xffa453), signalIce=ink(0x91edff), polarPaint=ink(0xcc5521);
constexpr C floodLamp=ink(0x70e5ff), ferryPaint=ink(0xf1ae45), neonLilac=ink(0xcc89ff);
// Keep the static Motherwell inlays distinct from the pink warning circles.
constexpr C spentAmber=ink(0xb46b30);

struct Noise {
    std::uint32_t state;
    static std::uint32_t hash(std::uint32_t z) {
        z ^= z >> 16; z *= 0x7feb352dU; z ^= z >> 15; z *= 0x846ca68bU; return z ^ (z >> 16);
    }
    float u() { return float(hash(state += 0x9e3779b9U) >> 8) * (1.f/16777216.f); }
    float range(float a, float b) { return a + u()*(b-a); }
    int index(int n) { return int(u()*float(n)); }
    bool rolls(float p) { return u() < p; }
};

V add(V a, V b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
V sub(V a, V b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
V mul(V a, float f) { return {a.x*f,a.y*f,a.z*f}; }
V lerp3(V a,V b,float f) { return add(a,mul(sub(b,a),f)); }
V lifted(Vec2 p, float h=0.f) { return {p.x,h,p.z}; }

// Local +Z faces the visitor. A front-facing XY detail uses CCW winding.
struct Frame {
    V origin{}, x{1,0,0}, y{0,1,0}, z{0,0,1};
    V axis(V p) const { return add(add(mul(x,p.x),mul(y,p.y)),mul(z,p.z)); }
    V at(V p) const { return add(origin,axis(p)); }
    Frame shift(V p) const { return {at(p),x,y,z}; }
    Frame yawed(float a) const {
        float c=std::cos(a),s=std::sin(a);
        return {origin,axis({c,0,-s}),y,axis({s,0,c})};
    }
    Frame roll(float a) const {
        float c=std::cos(a),s=std::sin(a);
        return {origin,axis({c,s,0}),axis({-s,c,0}),z};
    }
    Frame pitch(float a) const {
        float c=std::cos(a),s=std::sin(a);
        return {origin,x,axis({0,c,s}),axis({0,-s,c})};
    }
};

Frame towardsCamera(Vec2 p,float h=0) {
    return {lifted(p,h),{rootHalf,0,-rootHalf},{0,1,0},{rootHalf,0,rootHalf}};
}
constexpr std::array<C,RoomCount> neon{cyan,amber,rose,cyan,scarlet};
constexpr std::array<C,RoomCount> trim{amber,gold,cyan,amber,rose};

int nearestRoom(const Map& m, Vec2 pos) {
    int r=0;
    for(int i=1;i<RoomCount;++i)
        if(lengthSq(m.rooms[i].center-pos)<lengthSq(m.rooms[r].center-pos)) r=i;
    return r;
}
Tile surface(const Map& m, Vec2 p) { return m.tile(int(std::floor(p.x)),int(std::floor(p.z))); }

// Shuffle a set of three construction plans per district. Every site has
// its own use for the plan. Neighbouring sites never repeat a plan, and a
// run of three layouts in the same set shows all three versions of a site.
int worksPlan(const Map& m,int room) {
    const unsigned run=m.seed/themeCount;
    const unsigned order=Noise::hash((run/3u)^0xc00d56a7u);
    return int((run%3u+order%3u+unsigned(room)*(1u+((order>>8)&1u)))%3u);
}

// Measure the actual corridor, including the sweep around bends. Pull the
// entire pair of tracks in together on narrow routes to keep joints aligned.
float railOffset(const Map& m,int room,float desired,float margin) {
    const auto& road=m.roads[room];
    for(size_t j=1;j<road.size();++j)
        while(desired>1.18f && !m.clearSegment(road[j-1],road[j],desired+margin))
            desired-=.18f;
    return desired;
}

Mat alloy(C c) { return {c,0,Surface::Metal}; }
Mat stone(C c) { return {c,0,Surface::Concrete}; }
Mat glass(C c,float e=0.f) { return {c,e,Surface::Glass}; }
Mat glow(C c,float e=2.f) { return {c,e,Surface::Unlit}; }

// Compact modelling tools. Build into the destination chunk from the outset.
struct Shop {
    Geo& geo;
    std::vector<Light>& lights;
    Noise n;
    void spill(const Frame& f,V p,C c,float radius,float intensity) {
        lights.push_back({f.at(p),c,radius,intensity});
    }
    void box(const Frame& f,V p,V size,Mat m) {
        geo.obox(f.at(p),mul(f.x,size.x*.5f),mul(f.y,size.y*.5f),mul(f.z,size.z*.5f),m);
    }
    void rod(const Frame& f,V a,V b,float r,Mat m,int sides=6,bool caps=true) {
        geo.tube(f.at(a),f.at(b),r,r,m,sides,caps);
    }
    void cone(const Frame& f,V a,V b,float ra,float rb,Mat m,int sides=8) {
        geo.tube(f.at(a),f.at(b),ra,rb,m,sides,true);
    }
    // Bevels catch direct light even in a near-black scene. Dimensions are full extents.
    void hull(const Frame& f,V p,V size,float bevel,Mat m) {
        float x=.5f*size.x,y=.5f*size.y,z=.5f*size.z;
        float a=std::min({x*.94f,z*.94f,bevel});
        const Vec2 pts[]={{-x+a,-z},{-x,-z+a},{-x,z-a},{-x+a,z},
                          {x-a,z},{x,z-a},{x,-z+a},{x-a,-z}};
        V top[8],bottom[8];
        for(int i=0;i<8;++i) {
            top[i]=f.at(add(p,{pts[i].x,y,pts[i].z}));
            bottom[i]=f.at(add(p,{pts[i].x,-y,pts[i].z}));
        }
        for(int i=0;i<8;++i) {
            int j=(i+1)%8;
            geo.quad(bottom[i],bottom[j],top[j],top[i],m);
        }
        for(int i=1;i<7;++i) {
            geo.tri(top[0],top[i],top[i+1],m);
            geo.tri(bottom[0],bottom[i+1],bottom[i],m);
        }
    }
    // Front-facing decal on an XY face.
    void plaque(const Frame& f,V p,float w,float h,Mat m) {
        const V a=f.at(p),dx=mul(f.x,.5f*w),dy=mul(f.y,.5f*h);
        geo.quad(sub(sub(a,dx),dy),sub(add(a,dx),dy),add(add(a,dx),dy),add(sub(a,dx),dy),m);
    }
    // Low relief inserted into an existing surface. No hidden cylinder,
    // back cap or coincident face behind a gauge, wheel or bearing.
    void disc(const Frame& f,float r,Mat m,int sides=12) {
        V prev=f.at({r,0,0});
        for(int i=1;i<=sides;++i) {
            Vec2 d=dir(i*tau/sides)*r;
            V next=f.at({d.x,d.z,0});
            geo.tri(f.origin,prev,next,m);
            prev=next;
        }
    }
    // Continuous metre-wide edging. Ends butt against the next tile and
    // the reverse face is buried in the bank. +Z points into the bank.
    void bank(const Frame& f,float y,float z,float height,float depth,Mat m) {
        plaque(f,{0,y,z-depth*.5f},1,height,m);
        if(depth>0)plaque(f.pitch(-quarter),{0,-z,y+height*.5f},1,depth,m);
    }
    // Flat cut strip, also used for neon letter forms. The radius of a physical
    // tube is not enough to keep a small sign readable at combat camera scale.
    void bar(const Frame& f,Vec2 a,Vec2 b,float w,Mat m) {
        Vec2 t=normalized(b-a),v=Vec2{-t.z,t.x}*(w*.5f);
        a-=t*w*.35f; b+=t*w*.35f;
        auto at=[&f](Vec2 u){return f.at({u.x,u.z,0});};
        geo.quad(at(a-v),at(b-v),at(b+v),at(a+v),m);
    }
    void line(const Frame& f,std::initializer_list<Vec2> pts,float w,Mat m) {
        auto p=pts.begin();
        if(p==pts.end())return;
        Vec2 a=*p++;
        while(p!=pts.end()) { bar(f,a,*p,w,m); a=*p++; }
    }
    void arc(const Frame& f,float radius,float width,float start,float sweep,Mat m,int pieces=24) {
        auto polar=[&](float a,float r){return f.at({std::cos(a)*r,std::sin(a)*r,0});};
        const float ri=radius-width*.5f,ro=radius+width*.5f;
        for(int i=0;i<pieces;++i) {
            float a=start+sweep*float(i)/float(pieces),b=start+sweep*float(i+1)/float(pieces);
            geo.quad(polar(a,ri),polar(a,ro),polar(b,ro),polar(b,ri),m);
        }
    }
    // Suspended leads and damage to roadside infrastructure.
    void lead(const Frame& f,V a,V b,float sag,float r,Mat m,int steps=8) {
        V prev=a;
        for(int i=1;i<=steps;++i) {
            float u=float(i)/float(steps);
            V p=lerp3(a,b,u); p.y-=4*sag*u*(1-u);
            rod(f,prev,p,r,m,4,false);
            prev=p;
        }
    }
    void vents(const Frame& f,float width,float height,int count,bool vertical=false) {
        plaque(f,{0,0,0},width,height,tar);
        for(int i=0;i<count;++i) {
            float t=(float(i)+.5f)/float(count)-.5f;
            if(vertical) plaque(f,{t*width,0,.008f},width*.44f/float(count),height*.91f,alloy(steel));
            else plaque(f,{0,t*height,.008f},width*.93f,height*.48f/float(count),alloy(steel));
        }
    }
    void number(const Frame& f,int digit,float h,Mat m) {
        static constexpr int mask[]={0x3f,6,0x5b,0x4f,0x66,0x6d,0x7d,7,0x7f,0x6f};
        static constexpr Vec2 a[]={{.00f,1.f},{.57f,1.f},{.57f,.49f},{0,0},{0,.47f},{0,1},{0,.5f}};
        static constexpr Vec2 b[]={{.54f,1.f},{.57f,.53f},{.57f,0},{.54f,0},{0,0},{0,.53f},{.54f,.5f}};
        for(int i=0;i<7;++i) if(mask[digit%10] & (1<<i))
            bar(f,a[i]*h,b[i]*h,.105f*h,m);
    }
    void slash(const Frame& f,float w,float h,int count,C c) {
        plaque(f,{0,0,0},w,h,tar);
        float d=w/float(count);
        for(int i=0;i<count;++i) {
            float x=d*float(i)-w*.5f;
            geo.quad(f.at({x,-.5f*h,.004f}),f.at({x+.5f*d,-.5f*h,.004f}),
                     f.at({x+d,.5f*h,.004f}),f.at({x+.5f*d,.5f*h,.004f}),c);
        }
    }
    void fan(const Frame& f,float r) {
        rod(f,{0,0,-.045f},{0,0,.015f},r,alloy(steel),16);
        rod(f,{0,0,.015f},{0,0,.024f},r*.9f,cavity,16);
        for(int i=0;i<7;++i) {
            Frame fin=f.roll(float(i)*tau/7.f);
            geo.quad(fin.at({0,0,.03f}),fin.at({.14f*r,.13f*r,.03f}),
                     fin.at({.22f*r,.81f*r,.03f}),fin.at({-.22f*r,.71f*r,.07f}),alloy(steelBlue));
        }
        rod(f,{0,0,.03f},{0,0,.091f},r*.21f,alloy(zinc),8);
        for(int i=0;i<3;++i) {
            Frame guard=f.roll(float(i)*tau/6.f);
            box(guard,{0,0,.096f},{1.9f*r,.018f,.018f},alloy(rubber));
        }
    }
};

// A natural height field under the outskirts. Distance to the playable floor
// limits the relief at the road edge. All shared corner evaluations are exact.
constexpr int pad=12, side=MapSize+pad*2;
// Keep the original eight-metre rows. The renderer merges adjacent visible
// ranges in a row, so splitting only X cuts overdraw without doubling calls.
constexpr int cellX=4,cellZ=8,across=(side+cellX-1)/cellX,rows=(side+cellZ-1)/cellZ;
struct Terrain {
    std::array<float,side*side> distance{};
    Vec2 sandWind{};
    static int index(int x,int z){ return (z+pad)*side+x+pad; }
    float d(int x,int z) const {
        if(x< -pad || x>=MapSize+pad || z< -pad || z>=MapSize+pad) return float(pad+1);
        return distance[index(x,z)];
    }
    explicit Terrain(const Map& m) {
        // Seed the direction of the long dune crests independently of the
        // street sediment. Relief still tapers to zero at every floor cell.
        Noise weather{m.seed^0x8d37c55fu};
        sandWind=dir(weather.range(-1.17f,1.17f));
        for(int z=-pad;z<MapSize+pad;++z) for(int x=-pad;x<MapSize+pad;++x) {
            Tile k=m.tile(x,z);
            distance[index(x,z)]=(isFloor(k)||k==Tile::Block||k==Tile::Pit)?0.f:1000.f;
        }
        for(int s:{1,-1}) {
            int first=s>0?-pad:MapSize+pad-1;
            for(int j=0,z=first;j<side;++j,z+=s) for(int i=0,x=first;i<side;++i,x+=s) {
                auto& t=distance[index(x,z)];
                t=std::min({t,d(x-s,z)+1,d(x,z-s)+1,d(x-s,z-s)+1.41421f,d(x+s,z-s)+1.41421f});
            }
        }
    }
    float height(int x,int z) const {
        float depth=std::min({d(x,z),d(x-1,z),d(x,z-1),d(x-1,z-1)});
        if(depth<=0) return 0;
        const float u=sandWind.x*x+sandWind.z*z,v=sandWind.x*z-sandWind.z*x;
        float wind=std::sin(u*.32f+v*.5f+.75f*std::sin(v*.47f));
        float wave=std::sin(v*.2f+u*.12f);
        float grit=std::sin(u*.97f-v*.31f+wave*2.5f);
        return std::min(depth*.31f,2.4f)*(.53f+.22f*wind+.38f*wave+.12f*grit);
    }
};

// Height limit in the camera's view corridor. Test the far edge of each prop,
// where a player could be immediately behind it. Preserve the character's torso
// and head over cutaway silhouettes in the foreground.
float headroom(const Map& m,Vec2 p,float radius) {
    for(float d=.25f;d<16;d+=.52f) for(float t=-radius;t<=radius+.01f;t+=.45f) {
        Vec2 probe=p+Vec2{t-d,-t-d}*rootHalf;
        if(isFloor(surface(m,probe))) return std::max(.54f,.38f+(d-radius*.68f)*.68f);
    }
    return 11.f;
}


void shard(Shop& a,const Frame& f,float w,float h,float depth,Mat m) {
    const V p=f.at({-.4f*w,0,-.45f*depth});
    const V q=f.at({-.5f*w,0,.42f*depth});
    const V r=f.at({.39f*w,0,.48f*depth});
    const V u=f.at({-.08f*w,h,.12f*depth});
    // A sub-decimetre stone resolves to only a few pixels in play. Keep
    // its angular top and three lit flanks, omitting the second fracture.
    if(w<.1f && depth<.1f && m.surface==Surface::Concrete) {
        a.geo.tri(p,q,u,m); a.geo.tri(q,r,u,m); a.geo.tri(r,p,u,m);
        return;
    }
    const V s=f.at({w*.5f,0,-depth*.31f});
    const V v=f.at({.31f*w,h*.65f,-.23f*depth});
    a.geo.tri(p,q,u,m); a.geo.tri(q,r,u,m);
    a.geo.tri(r,v,u,m); a.geo.tri(r,s,v,m); a.geo.tri(s,p,v,m); a.geo.tri(p,u,v,m);
}


// Fracture a slightly bevelled slab before it is tilted into a collapse pile.
// The ragged cross-section exposes a dark structural core and kinked bars.
void spall(Shop& a,const Frame& f,float w,float d,float h,C c,bool rebar) {
    constexpr int count=10;
    constexpr Vec2 contour[count]={{-.42f,-.48f},{-.5f,-.22f},{-.48f,.36f},{-.21f,.5f},{.07f,.41f},
                                    {.24f,.49f},{.49f,.34f},{.46f,-.12f},{.5f,-.33f},{.35f,-.5f}};
    V foot[count],edge[count],lip[count];
    for(int j=0;j<count;++j) {
        float x=(contour[j].x+a.n.range(-.042f,.042f))*w;
        float z=(contour[j].z+a.n.range(-.045f,.045f))*d;
        float y=h*.48f+a.n.range(-.084f,.04f)*h;
        foot[j]=f.at({x,-.51f*h,z});
        edge[j]=f.at({x*1.033f,y-h*a.n.range(.07f,.26f),z*1.023f});
        lip[j]=f.at({x*.91f,y,z*.95f});
    }
    const V top=f.at({0,.49f*h,0}),base=f.at({0,-.51f*h,0});
    for(int i=0;i<count;++i) {
        int j=(i+1)%count;
        auto edgeMat=stone(tint(c,a.n.range(.42f,.74f)));
        a.geo.quad(foot[i],foot[j],edge[j],edge[i],edgeMat);
        a.geo.quad(edge[i],edge[j],lip[j],lip[i],stone(tint(c,a.n.range(.72f,1.17f))));
        a.geo.tri(lip[i],lip[j],top,stone(c));
        a.geo.tri(foot[j],foot[i],base,stone(tint(c,.54f)));
    }
    if(!rebar)return;
    for(int i=0;i<3;++i) {
        Frame arm=f.shift({(i-1)*w*.24f,h*.13f,d*.24f});
        float reach=d*.19f+a.n.range(.13f,.31f);
        V bend{0,0,reach},tip{a.n.range(-.08f,.081f),a.n.range(-.16f,.26f),reach+.22f};
        a.rod(arm,{0,0,0},bend,.016f,alloy(rust),4,false);
        a.rod(arm,bend,tip,.016f,alloy(oxblood),4,false);
    }
}

// Rolled roofing ripped across the ribs. Fold distortion varies along its
// length so broken walls read as buckled sheet rather than intact cubes.
void sheet(Shop& a,const Frame& f,float w,float d,C c) {
    V back{},mid{},front{};
    for(int i=0;i<=15;++i) {
        float x=(float(i)/15.f-.5f)*w;
        float y=(i%2?.017f:-.019f)+.14f*x*x;
        V p=f.at({x,y,-d*.5f}),q=f.at({x,y+.037f,-d*.04f});
        V r=f.at({x,y+a.n.range(-.18f,.07f),a.n.range(.34f,.52f)*d});
        if(i) {
            a.geo.quad(back,mid,q,p,alloy(c));
            a.geo.quad(mid,front,r,q,alloy(tint(c,a.n.range(.63f,.97f))));
        }
        back=p;mid=q;front=r;
    }
}

void spillScrap(Shop& a,const Frame& f,float extent,float depth,int count) {
    constexpr C scraps[]={ink(0x434951),rubber,slate,rust,ink(0x302b2c),steel,ink(0x545353)};
    for(int j=0;j<count;++j) {
        float a0=a.n.u(),a1=a.n.u(),a2=a.n.u(),a3=a.n.u();
        float x=(a0+a1-1.f)*extent;
        float z=(a2+a3-1.f)*depth;
        Frame g=f.shift({x,.003f,z}).yawed(a.n.u()*tau);
        float r=.024f+.18f*std::pow(a.n.u(),2.f);
        C c=scraps[a.n.index(7)];
        if(j%5==1) {
            const Frame foil=g.roll(a.n.range(-.21f,.23f));
            if(r<.111f) {
                // A kinked strip of sheet metal, with the two sides of the
                // fold catching different highlights. No buried box faces.
                const V left=foil.at({-.75f*r,.026f,0}),right=foil.at({.75f*r,.026f,0});
                for(float sideSign:{-1.f,1.f}) {
                    const V edge=foil.axis({0,-.017f,.31f*r*sideSign});
                    a.geo.quad(left,right,right+edge,left+edge,alloy(c));
                }
            } else a.box(foil,{0,.014f,0},{1.5f*r,.022f,.62f*r},alloy(c));
        } else shard(a,g,r,r*a.n.range(.36f,.81f),r*.8f,stone(c));
    }
}


// Wind-scoured boulders, with a broken cap and stratified flank.
void boulder(Shop& a,const Frame& f,float r,float h,C c) {
    constexpr int count=7;
    float slant=a.n.range(-.22f,.22f);
    V base[count],belt[count],cap[count];
    for(int i=0;i<count;++i) {
        Vec2 d=dir(tau*float(i)/float(count)+a.n.range(-.11f,.11f));
        float v=r*a.n.range(.85f,1.19f);
        base[i]=f.at({v*d.x,-h*.31f,v*d.z*.8f});
        belt[i]=f.at({v*d.x*.9f,h*(.53f+slant*d.x),v*d.z*.72f});
        float top=a.n.range(.57f,.79f);
        cap[i]=f.at({v*d.x*top,h*(.93f+slant*d.x+.05f*d.z),v*d.z*.8f*top});
    }
    Mat baseMat{tint(c,.58f),0,Surface::Ruin},sideMat{c,0,Surface::Ruin};
    for(int i=0;i<count;++i) {
        int j=(i+1)%count;
        a.geo.quad(base[j],base[i],belt[i],belt[j],baseMat,baseMat,sideMat,sideMat);
        a.geo.quad(belt[j],belt[i],cap[i],cap[j],sideMat);
    }
    for(int i=1;i+1<count;++i) a.geo.tri(cap[0],cap[i+1],cap[i],{tint(c,1.19f),0,Surface::Ruin});
}

// Deep accumulations in the wind shadow of wrecks. All edges taper into the
// sand below the level of the street. Ordinary dust is part of the terrain.
void drift(Shop& a,const Frame& f,float span,float width,float height,C c) {
    constexpr int slices=16,cols=12;
    V old[cols+1]{};
    float phase=a.n.u()*tau;
    for(int i=0;i<=slices;++i) {
        float x=2.f*i/slices-1.f;
        V line[cols+1];
        for(int j=0;j<=cols;++j) {
            float z=2.f*j/cols-1.f;
            float edge=x*x+z*z+.09f*std::sin(4.1f*x+phase+z*2.7f);
            float y=height*(1.f-smooth(.02f,1.06f,edge))-.024f;
            line[j]=f.at({x*span*.5f,y,z*width*.57f+.085f*std::sin(x*5.f)});
            if(i && j && edge<1.46f)
                a.geo.quad(old[j-1],old[j],line[j],line[j-1],Mat(tint(c,1.12f),0,Surface::Sand));
        }
        std::copy_n(line,cols+1,old);
    }
}

void agave(Shop& a,const Frame& f,float h,bool living) {
    C root=living?ink(0x25433d):ink(0x633b2c), tip=living?ink(0x73a9a0):ink(0xc29767);
    for(int i=0;i<14;++i) {
        Frame leaf=f.yawed(float(i)*2.40f);
        float v=(i+.5f)/14.f;
        float width=h*(.08f-v*.05f);
        float rise=h*(.11f+.89f*v)*a.n.range(.78f,1.12f);
        float s=h*(.73f-.61f*v)*a.n.range(.82f,1.14f);
        V base=leaf.at({0,-.03f,0}),l=leaf.at({-width,rise*.43f,s*.43f});
        V r=leaf.at({width,rise*.40f,s*.43f}),p=leaf.at({0,rise*.34f,s*.5f});
        V end=leaf.at({.009f,rise,s});
        Mat t{tip,living?.23f:0.f},m{tint(tip,.69f)};
        a.geo.tri(base,r,p,root,m,m); a.geo.tri(base,p,l,root,m,m);
        a.geo.tri(p,r,end,m,m,t); a.geo.tri(l,p,end,m,m,t);
    }
    if(living && h>.41f) {
        a.cone(f,{0,0,0},{.07f,h*1.27f,.02f},.017f,.011f,root,4);
        for(int i=0;i<5;++i) {
            Frame head=f.shift({.07f,h*1.22f,.02f}).yawed(i*tau/5.f);
            a.cone(head,{0,0,0},{0,h*.15f,h*.09f},.025f,.008f,glow(jade,1.18f),4);
        }
    }
}
void cactus(Shop& a,const Frame& f,float h) {
    C skin=ink(0x386660), rib=ink(0x547268);
    float r=.108f*h;
    a.cone(f,{0,-.09f,0},{0,h,0},r,r*.75f,skin,9);
    a.cone(f,{0,h,0},{0,h+r*.6f,0},r*.75f,.012f,rib,9);
    for(int i=0;i<6;++i) {
        Frame b=f.yawed(i*tau/6.f);
        a.rod(b,{0,.02f,r},{0,h,r*.74f},.013f,rib,3,false);
    }
    for(int sideSign:{-1,1}) {
        float y=h*a.n.range(.27f,.61f),w=sideSign*r*2.48f;
        a.rod(f,{0,y,0},{w,y+r,0},r*.56f,skin,7);
        a.cone(f,{w,y+r*.74f,0},{w,y+h*.36f,0},r*.58f,r*.4f,skin,7);
        a.cone(f,{w,y+h*.36f,0},{w+.022f,y+h*.41f,0},r*.43f,.014f,glow(rose,1.6f),6);
    }
}

C groundInk(Tile k) {
    switch(k) {
    case Tile::Sand: return ink(0x976a49);
    case Tile::Concrete: return ink(0x43474e);
    case Tile::Metal: return ink(0x34404c);
    case Tile::Asphalt: return ink(0x222a34);
    case Tile::Void: case Tile::Ruin: return ink(0x80593f);
    default: return ink(0x33323b);
    }
}
Surface finish(Tile k) {
    switch(k) {
    case Tile::Sand: case Tile::Void: case Tile::Ruin: return Surface::Sand;
    case Tile::Metal: return Surface::Metal;
    case Tile::Asphalt: return Surface::Asphalt;
    default: return Surface::Concrete;
    }
}

struct Corner { V v; C c; };
Corner corner(const Map& m,const Terrain& t,int x,int z) {
    float xx=float(x),zz=float(z),y=t.height(x,z);
    int r=0,g=0,b=0;
    for(int dz=-1;dz<=0;++dz) for(int dx=-1;dx<=0;++dx) {
        Tile k=m.tile(x+dx,z+dz); C c=groundInk(k);
        r+=c.r;g+=c.g;b+=c.b;
    }
    float shade=1.f+.073f*std::sin(xx*.48f+zz*.75f)+.056f*std::cos(xx*.89f-zz*.31f);
    C c{static_cast<unsigned char>(r/4),static_cast<unsigned char>(g/4),static_cast<unsigned char>(b/4),255};
    return {{xx,y,zz},tint(c,shade)};
}

float grainAt(float x,float z,std::uint32_t seed) {
    const int i=int(std::floor(x)),j=int(std::floor(z));
    const float u=smooth(0,1,x-i),v=smooth(0,1,z-j);
    auto p=[seed](int a,int b) {
        const auto k=seed^std::uint32_t(a)*36949u^std::uint32_t(b)*827221u;
        return float(Noise::hash(k)&65535u)/65535.f;
    };
    return (1-v)*((1-u)*p(i,j)+u*p(i+1,j))+v*((1-u)*p(i,j+1)+u*p(i+1,j+1));
}

constexpr Vec2 ventOffset[]={{4.69f,1.33f},{4.25f,2.28f},{4.46f,3.48f},{5.05f,-2.16f},{5.89f,2.47f}};
// Sediment is a continuous field over the combat plane. The collision grid
// controls its broad extent only. Material alpha stores exposed pavement so
// the shader can vary wetness without a visible boundary between metre cells.
Corner roadPoint(const Map& m,Vec2 p) {
    const Theme theme=themeFor(m.seed);
    int x=int(std::floor(p.x)),z=int(std::floor(p.z));
    float covered=0,total=0,metal=0,slab=0,edge=1;
    for(int dz=-2;dz<=2;++dz) for(int dx=-2;dx<=2;++dx) {
        const float xx=std::abs(p.x-(x+dx+.5f)),zz=std::abs(p.z-(z+dz+.5f));
        float importance=1.f-(xx*xx+zz*zz)/3.92f;
        if(importance<=0)continue;
        importance*=importance;
        Tile k=m.tile(x+dx,z+dz);
        if(!isFloor(k)) edge=std::min(edge,std::max(xx,zz)-.5f);
        if(k==Tile::Sand || k==Tile::Ruin || k==Tile::Void) covered+=importance;
        if(k==Tile::Concrete) slab+=importance;
        if(k==Tile::Metal) metal+=importance;
        total+=importance;
    }
    // Warp the windrows with a finer current. Avoid repeating one wave over
    // the whole floor or letting sand uniformly bury the first landing.
    const float u=.88f*p.x-.39f*p.z,v=.39f*p.x+.88f*p.z;
    float broad=grainAt(.39f*u,.77f*v,m.seed);
    float ripple=grainAt(.71f*u+broad,2.44f*v+broad,m.seed+71);
    float profile=covered/total+.52f*(broad-.51f)+.28f*(ripple-.5f);
    // The plough clears the traffic lane, leaving long ridges in the lee of
    // banks and a wind-scoured crust across the more sheltered hardstand.
    if(theme==Theme::Frost) {
        const float sweep=grainAt(.17f*u+.41f*broad,1.03f*v+.23f*ripple,m.seed+829u);
        profile+=.315f+.51f*(sweep-.5f)+.32f*(1.f-smooth(.0f,.96f,edge));
    }
    Vec2 arrival=p-m.rooms[0].center;
    float median=std::abs((arrival.x-arrival.z)*rootHalf+.56f*(broad-.5f));
    float along=std::abs((arrival.x+arrival.z)*rootHalf);
    profile*=.37f+.63f*std::max(smooth(1.65f,4.62f,median),smooth(7.11f,9.37f,along));
    // Exhaust keeps the outlet of each steam vent clear of sand.
    for(int room=0;room<RoomCount;++room) {
        Vec2 r=p-m.rooms[room].center;
        if(lengthSq(r)>90.f)continue;
        Vec2 d{(r.x-r.z)*rootHalf,-(r.x+r.z)*rootHalf};
        const Vec2 k=ventOffset[room];
        float distance2=std::min(lengthSq(d-k),lengthSq(d+k));
        profile*=.28f+.72f*smooth(.75f,4.41f,distance2);
    }
    // A thin layer of loose dust extends beyond the raised sand. Its colour
    // and wetness can change independently of the aftermath placement mesh.
    float sand=smooth(.12f,.74f,profile);
    float depth=smooth(.16f,.93f,profile);
    // Aftermath placement uses the same height function as the visible mesh.
    struct Pigment { C asphalt,slab,metal,low,high; };
    static constexpr Pigment deck[] {
        {ink(0x222a34),ink(0x43474e),ink(0x34404c),ink(0x83583f),ink(0xb58358)},
        {ink(0x1e313b),ink(0x35505a),ink(0x29434d),ink(0x465953),ink(0x7f9180)},
        {ink(0x292536),ink(0x51465e),ink(0x352f46),ink(0x765576),ink(0xba9dbb)},
        {ink(0x322b29),ink(0x504038),ink(0x473931),ink(0x644337),ink(0x976144)},
        {ink(0x37485d),ink(0x677987),ink(0x465d73),ink(0x9ab8cf),ink(0xf3fcff)},
        {ink(0x23273a),ink(0x394456),ink(0x2c3752),ink(0x4a464e),ink(0x71645c)}
    };
    static_assert(std::size(deck)==themeCount);
    const auto climate=unsigned(theme);
    const auto& mix=deck[climate];
    C base=mixInk(mix.asphalt,mix.slab,slab/total);
    base=mixInk(base,mix.metal,metal/total);
    C dust=mixInk(mix.low,mix.high,.71f*broad+.29f*ripple);
    // Mineral deposits vary across expeditions. Only the sediment takes
    // this additional pigment. Keep exposed asphalt and its wetness intact.
    static constexpr C mineral[][3]{
        {ink(0x8a4634),ink(0xa2967b),ink(0x77553d)},
        {ink(0x2e6765),ink(0x89976f),ink(0x415d6c)},
        {ink(0x754c82),ink(0xae7978),ink(0x655688)},
        {ink(0x78402f),ink(0x69544e),ink(0x9c6a34)},
        {ink(0xdef5ff),ink(0xb8dbf5),ink(0xd0e4fc)},
        {ink(0x66544d),ink(0x445166),ink(0x34465f)}
    };
    static_assert(std::size(mineral)==themeCount);
    if(sand>.0f) dust=mixInk(dust,mineral[climate][Noise::hash(m.seed^0x237d1u)%3u],.31f);
    C color=mixInk(base,dust,sand);
    color=tint(color,.86f+.24f*grainAt(p.x*.52f,p.z*.42f,m.seed+131));
    color.a=static_cast<unsigned char>(255.f*(1.f-sand)+.5f);
    float height=depth*depth*(.021f+.059f*ripple+.037f*broad)*smooth(0,.71f,edge);
    if(theme==Theme::Rain) {
        // Floodline stores water depth in the road's alpha channel. A broad
        // depression can span many slabs. A second, finer field splits its
        // shallows and the fragment shader picks out the last wet millimetres.
        const float pool=grainAt(.29f*u+.23f*ripple,.35f*v+.31f*broad,m.seed+347u);
        const float runoff=grainAt(.92f*u+.8f*pool,.51f*v,m.seed+179u);
        const float water=.57f*pool+.26f*runoff+.17f*broad-.041f*metal/total;
        color.a=static_cast<unsigned char>(255.f*smooth(.29f,.693f,water)+.5f);
        height*=.056f; // Silt stays under the rain sheet and ten millimetre lip.
    }
    return {lifted(p,height),color};
}

// The reactor sits in a former evaporation pan. A scalloped high-water mark
// runs through the outer pavement, with dark brine inside and a dry ochre
// shelf beyond it. This pass only paints the existing tessellated surface.
struct Salt {
    float level{}, crust{}, grain{};
};
// Irregular drying cells. The two closest crystal centres become equally
// distant along a fissure. Wind stretches the flakes across the road.
float saltCell(Vec2 p,unsigned seed) {
    int x=int(std::floor(p.x)),z=int(std::floor(p.z));
    float near1=9.f,near2=9.f;
    for(int i=x-1;i<=x+1;++i)for(int j=z-1;j<=z+1;++j) {
        auto bits=Noise::hash(seed^(std::uint32_t(i)*32609U)^(std::uint32_t(j)*52879U));
        Vec2 center{i+.14f+.72f*float(bits&255U)/255.f,j+.14f+.72f*float(bits>>24)/255.f};
        float d=lengthSq(p-center);
        if(d<near1){near2=near1;near1=d;}
        else near2=std::min(d,near2);
    }
    return near2-near1;
}
Salt motherwellSalt(const Map& m,Corner& q) {
    Vec2 p=Vec2{q.v.x,q.v.z}-m.rooms[4].center;
    float r=length(p);
    if(r<5.3f || r>14.f)return {};
    float x=(p.x-p.z)*rootHalf,y=-(p.x+p.z)*rootHalf;
    float bank=grainAt(.33f*x+.14f*y,.38f*y-.06f*x,m.seed+213);
    float warp=grainAt(.93f*x+.42f*bank,1.35f*y+.57f*bank,m.seed+89);
    float grains=grainAt(3.23f*x,3.91f*y,m.seed+311);
    float seam=grainAt(.51f*y+warp*.31f,.37f*x+.24f*y,m.seed+151);
    float surge=3.61f*(bank-.5f)+1.34f*(warp-.5f)+.45f*(grains-.5f);
    float tide=r-9.75f+surge;
    // Brackish run-off also drains down either side of the service vents.
    Vec2 v=ventOffset[4];
    float runoff=std::min(dist({x,y},v),dist({x,y},-v))-1.64f+.44f*surge;
    float active=smooth(5.3f,6.49f,r)*(1-smooth(12.19f,14.f,r));
    float lee=smooth(.22f,.63f,seam+.18f*(warp-.5f));
    float line=std::max(tide,-runoff),edge=std::abs(line);
    float crust=(1-smooth(.035f,.42f,edge))*active*(.11f+.89f*lee);
    float shelf=smooth(-.55f,.55f,tide);
    float brine=(1-smooth(.15f,1.56f,edge))*(1-shelf)*active*(.33f+.67f*lee);
    float ridge=1-smooth(.057f,.37f,std::abs(r-8.55f+.14f*surge));
    float silt=std::min(1.f,(.74f*shelf+.61f*ridge)*lee*active);
    if(silt>.16f) {
        float crack=saltCell({.87f*x+.31f*y+.13f*warp,1.13f*y-.17f*x},m.seed);
        float flats=smooth(.16f,.76f,silt);
        crust=std::max(crust,flats*(1-smooth(.024f,.16f,crack)));
        // Keep most of the fissures in the pavement colour. Reserve sharp,
        // pale edges for the driest, most exposed parts of the shelf.
        if(tide>.48f && flats>.95f)line=std::min(line,crack-.035f);
    }
    C c=mixInk(q.c,ink(0x30545b),brine*.71f);
    c=mixInk(c,mixInk(ink(0x91664b),ink(0xb4a17b),warp),silt);
    c=mixInk(c,ink(0xd7d3b8),crust*(.44f+.42f*grains));
    c.a=static_cast<unsigned char>(q.c.a*(1.f-.81f*std::max(crust,silt))+.5f);
    q.c=c;
    return {line,crust,grains};
}

// The narrow, fractured lip is a pigment layer a millimetre above each
// triangle. Barycentric placement follows the slope even at the dune edges.
void saltLip(Geo& g,V a,V b,V c,Salt u,Salt v,Salt w) {
    if(std::max({u.crust,v.crust,w.crust})<.37f)return;
    if((u.level<0)==(v.level<0) && (v.level<0)==(w.level<0))return;
    if((u.level<0)==(v.level<0)){std::swap(u,w);std::swap(a,c);}
    else if((u.level<0)==(w.level<0)){std::swap(u,v);std::swap(a,b);}
    a.y+=.0016f;b.y+=.0016f;c.y+=.0016f;
    V p=lerp3(a,b,u.level/(u.level-v.level)),q=lerp3(a,c,u.level/(u.level-w.level));
    V s=lerp3(lerp3(p,q,w.grain),a,.27f+.36f*u.grain);
    Mat pale=stone(tint(ink(0xf1eada),.74f+.22f*v.grain));
    Mat old=stone(ink(0x665443));
    g.tri(p,q,s,pale,pale,old);
    if(v.grain>.61f) {
        V k=lerp3(lerp3(p,q,w.grain),b,.27f);
        g.tri(k,lerp3(k,b,.32f),lerp3(k,c,.16f),pale,old,old);
    }
}

// Construction visits cells in row order. Cache just the north and west
// edges, before any local salt painting. Test coordinates so a gap, a prop
// or a new row cannot donate a sample to the wrong side of the street.
struct RoadEdges {
    std::array<Corner,MapSize*RoadSubdivisions+1> north{};
    std::array<Corner,RoadSubdivisions+1> west{};

    Corner sample(const Map& m,int x,int z,int i,int j) {
        constexpr int steps=RoadSubdivisions;
        const Vec2 p{float(x)+float(i)/steps,float(z)+float(j)/steps};
        auto& top=north[x*steps+i];
        Corner q;
        if(i==0 && x>0 && west[j].v.x==p.x && west[j].v.z==p.z)q=west[j];
        else if(j==0 && z>0 && top.v.z==p.z)q=top;
        else q=roadPoint(m,p);
        if(i==steps)west[j]=q;
        if(j==steps)top=q;
        return q;
    }
};

void roadSurface(Geo& g,const Map& m,int x,int z,RoadEdges& edges) {
    constexpr int steps=RoadSubdivisions;
    Corner prev[steps+1]{};
    Salt last[steps+1]{},salt[steps+1]{};
    const float range=lengthSq(Vec2{x+.5f,z+.5f}-m.rooms[4].center);
    const bool well=themeFor(m.seed)==Theme::Salt && range>4.5f*4.5f && range<14.8f*14.8f;
    auto mat=[](Corner q) { return Mat(q.c,0,Surface::Asphalt); };
    for(int i=0;i<=steps;++i) {
        Corner row[steps+1];
        for(int j=0;j<=steps;++j) {
            row[j]=edges.sample(m,x,z,i,j);
            if(well)salt[j]=motherwellSalt(m,row[j]);
            if(i && j) {
                const auto& a=prev[j-1]; const auto& b=prev[j];
                const auto& c=row[j]; const auto& d=row[j-1];
                g.quad(a.v,b.v,c.v,d.v,mat(a),mat(b),mat(c),mat(d));
                if(well) {
                    saltLip(g,a.v,b.v,c.v,last[j-1],last[j],salt[j]);
                    saltLip(g,a.v,c.v,d.v,last[j-1],salt[j],salt[j-1]);
                }
            }
        }
        std::copy_n(row,steps+1,prev);
        if(well)std::copy_n(salt,steps+1,last);
    }
}

void fracture(Shop& a,const Frame& tile) {
    Frame f=tile.shift({a.n.range(-.2f,.2f),.005f,a.n.range(-.2f,.2f)}).yawed(a.n.u()*tau).pitch(-quarter);
    int branches=2+a.n.index(3);
    for(int i=0;i<branches;++i) {
        Frame b=f.roll(tau*float(i)/branches+a.n.range(-.58f,.58f));
        float length=a.n.range(.38f,1.5f);
        Vec2 current{};
        for(int j=0;j<5;++j) {
            Vec2 next{a.n.range(-.12f,.12f),length*.2f*float(j+1)};
            a.bar(b,current,next,.033f-.006f*j,stone(tar));
            if(j==2) a.bar(b,current,current+Vec2{.21f,.14f},.015f,stone(tar));
            current=next;
        }
    }
    for(int i=0;i<4;++i) {
        float width=a.n.range(.04f,.19f);
        shard(a,tile.shift({a.n.range(-.26f,.26f),0,a.n.range(-.25f,.25f)}),width,.038f,width*.85f,stone(slate));
    }
}

void grating(Shop& a,const Frame& f,float w,float h) {
    a.plaque(f,{0,0,.004f},w+.09f,h+.09f,alloy(steel));
    a.plaque(f,{0,0,.006f},w,h,tar);
    for(float t=-h*.5f+.05f;t<h*.5f;t+=.095f)
        a.plaque(f,{0,t,.009f},w,.032f,alloy(steelBlue));
    a.plaque(f,{w*.28f,0,.01f},.025f,h,alloy(steel));
    a.plaque(f,{-w*.28f,0,.01f},.025f,h,alloy(steel));
}

void pavement(Shop& a,const Frame& tile,int x,int z,Tile k) {
    Frame f=tile.pitch(-quarter);
    if(k==Tile::Concrete) {
        if(x%3==0) a.plaque(f,{-.493f,0,.003f},.018f,1.f,stone(steelBlue));
        if(z%2==0) a.plaque(f,{0,.494f,.003f},1.f,.017f,stone(steelBlue));
        if(x%3==0 && z%2==0 && a.n.rolls(.34f)) {
            a.plaque(f,{-.24f,.36f,.004f},.25f,.055f,stone(rust));
            a.plaque(f,{-.063f,.36f,.004f},.054f,.055f,stone(brass));
        }
    } else if(k==Tile::Metal) {
        if((x&1)==0) {
            a.plaque(f,{-.48f,0,.003f},.043f,1.f,tar);
            a.plaque(f,{-.445f,0,.004f},.017f,1.f,alloy(zinc));
        }
        if(z%3==0) {
            a.plaque(f,{0,-.471f,.003f},1.f,.065f,tar);
            a.plaque(f,{0,-.47f,.004f},.97f,.022f,alloy(steel));
        }
        if(a.n.rolls(.085f)) grating(a,f,.51f,.68f);
    }
    if(k!=Tile::Sand && a.n.rolls(.036f)) fracture(a,tile);
    if(a.n.rolls(k==Tile::Sand?.23f:.088f)) {
        auto g=tile.shift({a.n.u()-.5f,.001f,a.n.u()-.5f}).yawed(a.n.u()*tau);
        for(int j=0;j<5;++j) {
            float w=a.n.range(.024f,.091f);
            float wear=a.n.range(.68f,1.55f);
            shard(a,g.shift({a.n.range(-.2f,.2f),0,a.n.range(-.1f,.1f)}),w,w*.51f,w*.53f,
                  stone(tint(groundInk(k),wear)));
        }
        if(k==Tile::Sand && a.n.rolls(.42f)) agave(a,g,a.n.range(.12f,.26f),false);
    }
}


void pit(Shop& a,const Frame& tile,const Map& m,int x,int z) {
    a.plaque(tile.pitch(-quarter),{0,0,-3.17f},1,1,cavity);
    constexpr int neighbors[][2]={{0,1},{1,0},{0,-1},{-1,0}};
    for(int i=0;i<4;++i) {
        int dx=neighbors[i][0],dz=neighbors[i][1];
        Tile k=m.tile(x+dx,z+dz);
        if(k==Tile::Pit)continue;
        Frame f=tile.yawed(float(i)*quarter);
        a.bank(f,-1.66f,.495f,3.3f,0,stone(steelBlue));
        a.bank(f,-.24f,.49f,.44f,.16f,stone(slate));
        a.bank(f,-.069f,.448f,.165f,.12f,alloy(steel));
        if(k==Tile::Block) {
            // A surviving road spur must have a solid footing, including
            // under a parked wreck at the far end of a chasm.
            a.box(f,{0,-1.66f,.47f},{1,3.31f,.42f},stone(slate));
            a.box(f,{0,-1.49f,.241f},{.66f,2.89f,.24f},alloy(steelBlue));
            a.box(f,{0,-.22f,.16f},{1.02f,.39f,.49f},stone(concrete));
            a.box(f,{0,-.11f,-.09f},{.86f,.079f,.028f},alloy(brass));
            for(float s:{-1.f,1.f}) a.rod(f,{s*.34f,-.34f,.18f},{s*.18f,-2.71f,.12f},.047f,alloy(rust),5);
        }
        if(isFloor(k)) {
            a.box(f,{0,.047f,.5f},{.99f,.08f,.13f},alloy(rubber));
            bool lit=a.n.rolls(.24f);
            a.box(f,{0,.096f,.50f},{a.n.range(.41f,.85f),.02f,.052f},lit?glow(amber,1.4f):alloy(brass));
        }
        for(int j=0;j<3;++j) {
            Frame g=f.shift({a.n.range(-.45f,.45f),-.42f,.46f});
            a.rod(g,{0,0,0},{a.n.range(-.2f,.2f),-a.n.range(.35f,1.6f),-.15f},.025f,alloy(rust),4,false);
        }
        if(a.n.rolls(.36f)) {
            a.box(f,{0,-.79f,.385f},{.95f,.39f,.23f},alloy(rubber));
            a.box(f,{0,-.79f,.26f},{.71f,.084f,.041f},glow(scarlet,1.35f));
            a.lead(f,{-.37f,-.84f,.25f},{.37f,-1.2f,.26f},.56f,.017f,tar);
        }
    }
}

void shoulder(Shop& a,const Frame& f,const Map& m,const Terrain& t,int x,int z,float y) {
    float distance=t.d(x,z);
    if(distance>10) return;
    bool edge=false;
    constexpr int neighbors[][2]={{0,1},{1,0},{0,-1},{-1,0}};
    for(int i=0;i<4;++i) {
        if(!isFloor(m.tile(x+neighbors[i][0],z+neighbors[i][1]))) continue;
        edge=true;
        Frame curb=f.yawed(i*quarter);
        float h=a.n.range(.13f,.26f);
        a.box(curb,{0,h*.38f,.471f},{.992f,h,.17f},stone(a.n.rolls(.27f)?concrete:slate));
        if(a.n.rolls(.64f)) {
            C cap=a.n.rolls(.34f)?brass:steel;
            a.box(curb,{0,h*.85f,.504f},{a.n.range(.53f,.94f),.031f,.087f},alloy(cap));
        }
        if(a.n.rolls(.14f)) {
            a.box(curb,{0,.22f,.374f},{.49f,.37f,.24f},alloy(steelBlue));
            a.box(curb,{0,.27f,.504f},{.28f,.067f,.035f},glow(amber,2.25f));
        }
    }
    Frame g=f.shift({a.n.range(-.18f,.18f),y,a.n.range(-.2f,.2f)}).yawed(a.n.u()*tau);
    // Wind-scoured stretches alternate with banks of debris. Keep the curb
    // continuous even where the rubble thins to a few buried flakes.
    const float driftLine=grainAt(x*.137f,z*.137f,m.seed^0x8943u);
    if(edge && driftLine<.39f) {
        if(a.n.rolls(.47f))boulder(a,g,.31f,a.n.range(.14f,.36f),dirt);
        spillScrap(a,g,.51f,.39f,3);
    } else if(edge || (distance<4 && driftLine>.47f && a.n.rolls(.18f))) {
        float type=a.n.u();
        if(type<.62f) {
            float h=a.n.range(.21f,.53f);
            Frame slab=g.shift({0,h*.43f,0}).roll(a.n.range(-.45f,.38f)).pitch(a.n.range(-.35f,.29f));
            float w=a.n.range(.68f,1.73f),d=a.n.range(.48f,.86f);
            C chalk=tint(concrete,a.n.range(.43f,.86f));
            spall(a,slab,w,d,h,chalk,a.n.rolls(.39f));
            if(a.n.rolls(.24f)) {
                Frame second=slab.shift({.09f,h*.69f,.12f}).yawed(.41f).roll(.14f);
                spall(a,second,w*.74f,d*.91f,h*.47f,slate,true);
            }
        } else if(type<.82f) {
            float radius=a.n.range(.26f,.46f);
            boulder(a,g,radius,a.n.range(.22f,.54f),ink(0x654837));
        } else {
            spall(a,g.shift({0,.08f,0}),.86f,.73f,.24f,slate,false);
            sheet(a,g.shift({0,.21f,.03f}).roll(.36f).pitch(-.17f),1.16f,.85f,a.n.rolls(.56f)?steelBlue:oxblood);
        }
        spillScrap(a,g,.82f,.63f,edge?6:3);
        if(a.n.rolls(.22f)) {
            bool living=a.n.rolls(.38f);
            agave(a,g.shift({.27f,0,.14f}),a.n.range(.31f,.74f),living);
        }
    } else if(a.n.rolls(driftLine>.54f?.082f:.029f)) {
        float r=a.n.range(.39f,1.06f);
        if(a.n.rolls(.62f))spall(a,g.roll(.27f),1.79f*r,1.4f*r,.79f*r,steelBlue,true);
        else boulder(a,g,r,.74f*r,tint(dirt,a.n.range(.52f,.91f)));
        if(a.n.rolls(.26f)) cactus(a,g.shift({r*.52f,.04f,0}),a.n.range(1.05f,1.81f));
    } else if(a.n.rolls(.032f)) {
        bool living=a.n.rolls(.32f);
        agave(a,g,a.n.range(.34f,.88f),living);
    }
}

struct Builder {
    const Map& m;
    Terrain terrain;
    std::vector<Light>& lights;
    std::array<Geo,across*rows> geometry{};
    Builder(const Map& map,std::vector<Light>& spills):m(map),terrain(map),lights(spills) {}
    Shop at(Vec2 p,std::uint32_t seed) {
        int x=std::clamp(int(p.x+pad)/cellX,0,across-1);
        int z=std::clamp(int(p.z+pad)/cellZ,0,rows-1);
        return {geometry[z*across+x],lights,{Noise::hash(m.seed^seed)}};
    }
    void terrainPass() {
        RoadEdges edges;
        for(int z=-pad;z<MapSize+pad;++z) for(int x=-pad;x<MapSize+pad;++x) {
            if(terrain.d(x,z)>14.f) continue;
            Tile k=m.tile(x,z);
            Vec2 pos{x+.5f,z+.5f};
            Frame f{lifted(pos)};
            Shop a=at(pos,std::uint32_t(Terrain::index(x,z)));
            if(k==Tile::Pit) { pit(a,f,m,x,z); continue; }
            if(isFloor(k)) {
                roadSurface(a.geo,m,x,z,edges);
                pavement(a,f,x,z,k);
                continue;
            }
            Corner q[]={corner(m,terrain,x,z),corner(m,terrain,x,z+1),corner(m,terrain,x+1,z+1),corner(m,terrain,x+1,z)};
            Surface s=finish(k);
            a.geo.quad(q[0].v,q[1].v,q[2].v,q[3].v,Mat(q[0].c,0,s),Mat(q[1].c,0,s),Mat(q[2].c,0,s),Mat(q[3].c,0,s));
            if(k!=Tile::Block) shoulder(a,f,m,terrain,x,z,(q[0].v.y+q[2].v.y)*.5f);
        }
    }
    void markings();
    void buildings();
    void props();
    void release(std::vector<DistrictChunk>& target) {
        target.clear();
        target.reserve(geometry.size());
        for(auto& geo:geometry) {
            if(geo.vertices.empty()) continue;
            V lo=geo.vertices.front().pos, hi=lo;
            for(const auto& it:geo.vertices) {
                V p=it.pos;
                lo={std::min(p.x,lo.x),std::min(p.y,lo.y),std::min(p.z,lo.z)};
                hi={std::max(p.x,hi.x),std::max(p.y,hi.y),std::max(p.z,hi.z)};
            }
            // A high antenna above one corner or a long feed on just one
            // axis need not inflate every other corner of the sphere.
            const V center=lerp3(lo,hi,.5f);
            float radius2=0;
            for(const auto& v:geo.vertices)
                radius2=std::max(radius2,Vector3DistanceSqr(center,v.pos));
            target.push_back({center,std::sqrt(radius2)+.02f,std::move(geo)});
        }
    }
};


// Recessed service hardware. The local XY plane is the street and local +Z
// points up. The grille reveals pipe jackets beneath it and has broken bars,
// fasteners and individual crosspieces that can catch a passing blade flash.
void stud(Shop& a,const Frame& f,float x,float y,float z,float r=.022f) {
    // The shaft and back face of a countersunk screw sit inside the panel.
    // Only the shallow six-sided head and its slot need to be in the mesh.
    V center=f.at({x,y,z+.006f});
    V last=f.at({x+r,y,z+.001f});
    for(int i=1;i<=6;++i) {
        Vec2 d=dir(tau*float(i)/6.f)*r;
        V point=f.at({x+d.x,y+d.z,z+.001f});
        a.geo.tri(center,last,point,alloy(ink(0x808689)));
        last=point;
    }
    a.plaque(f,{x,y,z+.007f},r*1.18f,r*.32f,rubber);
}
void panel(Shop& a,const Frame& f,float w,float h,C c) {
    a.plaque(f,{0,0,0},w,h,alloy(cavity));
    a.plaque(f,{0,0,.003f},w-.031f,h-.031f,alloy(c));
    a.plaque(f,{0,h*.5f-.034f,.005f},w-.068f,.017f,alloy(tint(c,1.71f)));
    a.plaque(f,{w*.5f-.035f,0,.005f},.019f,h-.068f,alloy(tint(c,1.39f)));
    for(float s:{-1.f,1.f})for(float t:{-1.f,1.f})
        stud(a,f,(w*.5f-.073f)*s,(h*.5f-.073f)*t,.007f);
}
void socketCover(Shop& a,const Frame& f,float r,C c) {
    a.rod(f,{0,0,-.016f},{0,0,.011f},r,alloy(tar),20);
    a.rod(f,{0,0,.011f},{0,0,.027f},r*.904f,alloy(steel),20);
    a.arc(f.shift({0,0,.028f}),r*.681f,r*.075f,0,tau,alloy(rubber),20);
    for(int i=0;i<8;++i) {
        Frame g=f.roll(tau*i/8.f);
        stud(a,g,0,r*.807f,.028f,.016f);
        if(i%2==0) a.plaque(g,{0,r*.47f,.03f},r*.3f,.033f,alloy(steelBlue));
    }
    a.plaque(f,{0,0,.032f},r*.65f,r*.28f,alloy(rubber));
    a.plaque(f,{0,0,.033f},r*.5f,r*.09f,alloy(c));
}

void drain(Shop& a,const Frame& f,float w,float h,C lamp,bool active) {
    const float x=w*.5f,y=h*.5f;
    panel(a,f,w+.24f,h+.24f,ink(0x4a4f55));
    a.plaque(f,{0,0,.009f},w,h,Mat(cavity));
    int channels=std::max(2,int(w/.28f));
    for(int i=0;i<channels;++i) {
        float t=(float(i)+.5f)/channels-.5f;
        Frame pipe=f.shift({w*t,0,.013f});
        C coating=i%3?ink(0x232c34):ink(0x693723);
        a.plaque(pipe,{0,0,0},.149f,h,alloy(coating));
        a.plaque(pipe,{-.03f,0,.002f},.019f,h,alloy(tint(coating,1.59f)));
        for(float s:{-.34f,.3f})a.plaque(pipe,{0,h*s,.005f},.19f,.079f,alloy(steelBlue));
    }
    if(active) {
        a.plaque(f,{.07f,-.127f,.022f},.064f,h*.56f,glow(lamp,.52f));
        a.plaque(f,{-.042f,-.06f,.023f},.029f,h*.41f,glow(lamp,.23f));
    }
    int barsX=std::max(4,int(w/.14f)),barsY=std::max(5,int(h/.111f));
    for(int i=1;i<barsX;++i) {
        float x0=w*float(i)/barsX-x;
        a.box(f,{x0,0,.031f},{.021f,h,.019f},alloy(ink(0x383f46)));
    }
    for(int i=1;i<barsY;++i) {
        float y0=h*float(i)/barsY-y;
        float cut=(active && i==barsY/2)?w*.17f:0;
        a.box(f,{-cut*.5f,y0,.045f},{w-cut,.021f,.017f},alloy(tint(steel,.8f+.045f*(i%4))));
    }
    for(float s:{-1.f,1.f}) {
        a.box(f,{x*s,0,.041f},{.061f,h+.086f,.049f},alloy(steel));
        a.box(f,{0,y*s,.042f},{w,.049f,.051f},alloy(steel));
        for(int j=-1;j<=1;++j) stud(a,f,j*.32f*w,(y+.065f)*s,.012f,.016f);
    }
    if(h>.69f) a.box(f,{0,0,.057f},{w,.042f,.018f},alloy(steel));
}

// A clamped, cubic length of armoured cable. Several runs in one harness
// track the same route with small offsets, while torn ends spread apart.
void conduit(Shop& a,const Frame& f,Vec2 start,Vec2 c1,Vec2 c2,Vec2 end,float r,C c,int count=16) {
    auto previous=f.at({start.x,start.z,r+.004f});
    for(int i=1;i<=count;++i) {
        float t=float(i)/count,u=1.f-t;
        Vec2 p=start*(u*u*u)+c1*(3*t*u*u)+c2*(3*u*t*t)+end*(t*t*t);
        V current=f.at({p.x,p.z,r+.004f+.009f*std::sin(t*15.f)});
        a.geo.tube(previous,current,r,r,alloy(c),6,false);
        if(i%6==1) a.geo.tube(previous,lerp3(previous,current,.24f),r*1.28f,r*1.28f,alloy(steel),6,true);
        previous=current;
    }
}

void floorStation(Shop& a,const Frame& f,int room,float sign) {
    const auto accent=room==4?spentAmber:(sign<0?neon[room]:trim[room]);
    const bool foundry=room==1;
    float w=foundry?1.51f:1.3f;
    Frame body=f.roll(sign<0?0.f:2*quarter);
    drain(a,body,w,1.74f,accent,true);
    Frame bay=body.shift({-w*.5f-.46f,0,0});
    panel(a,bay,.671f,1.98f,steelBlue);
    socketCover(a,bay.shift({0,.38f,.017f}),.249f,rust);
    a.vents(bay.shift({0,-.43f,.018f}),.39f,.478f,6);
    // Break the regular pattern where a replacement panel meets old work.
    Frame cover=body.shift({0,-1.224f,.003f});
    panel(a,cover,w+.24f,.445f,ink(0x3c4750));
    a.plaque(cover,{.09f,0,.011f},w*.54f,.098f,alloy(tar));
    for(int i=0;i<3;++i) a.plaque(cover,{-.16f+.17f*i,0,.013f},.138f,.026f,glow(accent,i==2?.31f:1.26f));
    if(room!=2) {
        bool cut=room==3;
        for(int i=0;i<2;++i) {
            Frame duct=body.shift({0,-1.38f-i*.081f,.003f});
            conduit(a,duct,{-.69f,-.03f},{-1.1f,-.89f},{-2.91f,.14f-i*.12f},
                    {cut?-2.96f:-2.18f,-1.61f},i?.018f:.029f,i?ink(0x723e23):tar);
        }
        Frame socket=body.shift({cut?-2.96f:-2.18f,-3.13f,.006f}).roll(-.21f);
        panel(a,socket,.66f,.5f,steelBlue);
        a.vents(socket.shift({0,0,.014f}),.35f,.26f,4);
    }
    if(foundry) {
        Frame extra=body.shift({0,1.97f,0});
        drain(a,extra,w,1.71f,amber,false);
        socketCover(a,extra.shift({.38f,.26f,.061f}),.263f,brass);
    }
}

// Tire rubber burnished into the aggregate. Adjacent wheel marks have
// correlated curvature, broken tread ribs and an asymmetric final skid.
void skid(Shop& a,const Frame& f,float span,float curve,float gauge) {
    int sections=int(std::ceil(span/.167f));
    for(float sideSign:{-1.f,1.f}) {
        Vec2 old{gauge*sideSign,0};
        for(int i=1;i<=sections;++i) {
            float t=float(i)/sections;
            Vec2 p{gauge*sideSign+curve*t*t*(1.71f-.71f*t),t*span};
            if(a.n.rolls(.97f-.45f*t*t)) {
                C c=mixInk(ink(0x0e141b),ink(0x20272e),t);
                a.bar(f,old,p,.166f,stone(c));
                Frame tread=f.shift({0,0,.001f});
                a.bar(tread,old+Vec2{-.052f,0},p+Vec2{-.052f,0},.018f,stone(tint(c,1.48f)));
                a.bar(tread,old+Vec2{.044f,0},p+Vec2{.044f,0},.021f,stone(tint(c,1.58f)));
                if(i%3) a.bar(tread,p+Vec2{-.071f,0},p+Vec2{.061f,.05f},.026f,stone(tint(c,1.31f)));
            }
            old=p;
        }
    }
}
void joint(Shop& a,const Frame& f,float w) {
    a.plaque(f,{0,0,0},w,.039f,alloy(tar));
    a.plaque(f,{0,-.026f,.002f},w,.012f,alloy(steel));
    for(float s:{-1.f,1.f}) {
        a.plaque(f,{s*(.5f*w-.14f),0,.003f},.22f,.085f,alloy(steelBlue));
        stud(a,f,s*(.5f*w-.14f),0,.009f,.017f);
    }
}
void rails(Shop& a,const Frame& road,int room,int plan) {
    // The first lane is a wet tramway. The Cut exposes repair plates on the
    // other axis in place of a second pristine stretch of traffic paint.
    for(float s:{-1.f,1.f}) {
        Frame rack=road.shift({s*3.49f,0,.005f});
        if(plan==1) {
            // The old tram siding converges at the wheel stop. Keep the
            // central landing wet and clear of high-contrast rail hardware.
            Frame branch=rack.shift({0,-5.89f,.024f});
            for(float width:{.192f,.057f}) {
                a.line(branch,{{0,0},{-.92f*s,1.61f},{-1.31f*s,3.18f},{-1.31f*s,7.46f}},
                       width,width>.1f?alloy(tar):alloy(zinc));
                branch=branch.shift({0,0,.003f});
            }
            a.slash(branch.shift({-1.31f*s,7.49f,.009f}),.61f,.341f,5,spentAmber);
        } else if(plan==2) {
            for(int j=0;j<5;++j) {
                const auto slab=rack.shift({-.63f*s,-3.73f+1.78f*j,.009f});
                a.plaque(slab,{0,0,0},.746f,1.47f,alloy(ink(0x282e38)));
                a.plaque(slab,{s*.26f,0,.003f},.041f,1.23f,alloy(zinc));
                a.slash(slab.shift({-.071f*s,-.157f,.006f}).roll(quarter),.994f,.324f,6,ink(0x896038));
            }
        }
        for(int i=-3;i<=3;++i) {
            Frame segment=rack.shift({s*.144f,2.01f*i,0});
            a.plaque(segment,{0,0,0},.153f,1.995f,alloy(tar));
            a.plaque(segment,{0,0,.003f},.086f,1.991f,alloy(steelBlue));
            a.plaque(segment,{-.035f,0,.006f},.015f,1.941f,alloy(zinc));
            for(int k=-1;k<=1;++k) {
                Frame brace=segment.shift({0,k*.611f,.009f});
                a.plaque(brace,{0,0,0},.265f,.103f,alloy(steel));
                stud(a,brace,s*.09f,0,.002f,.019f);
            }
            if(i%2==0) {
                a.plaque(segment,{-.21f*s,.5f,.004f},.076f,.75f,alloy(tar));
                a.plaque(segment,{-.21f*s,.5f,.01f},.028f,.59f,glow(room?amber:cyan,.84f));
            }
        }
        for(float y:{-4.11f,4.22f}) {
            Frame g=road.shift({s*4.83f,y,.003f});
            panel(a,g,1.78f,.86f,ink(0x373d47));
            drain(a,g.shift({0,0,.008f}),1.32f,.42f,amber,false);
            for(int j=0;j<6;++j) {
                int dirSign=(j%2==0?1:-1);
                a.plaque(g,{j*.126f-.29f,.37f,.013f},.073f,.028f,alloy(dirSign>0?rust:steel));
            }
        }
        for(float y:{-5.83f,-2.37f,1.03f,4.66f}) {
            Frame repair=road.shift({2.19f*s,y,.004f});
            joint(a,repair,2.39f);
            if(y<4.f) joint(a,repair.shift({-1.23f*s,1.69f,.001f}).roll(quarter),3.39f);
            if(a.n.rolls(.44f)) a.plaque(repair,{s*.64f,-.16f,.003f},.41f,.048f,stone(ink(0x76522e)));
        }
        Frame bridge=road.shift({s*1.56f,-6.61f,.006f});
        drain(a,bridge,2.73f,.38f,amber,false);
        for(int j=0;j<3;++j) {
            Vec2 c{s*(5.44f+a.n.range(-.41f,.51f)),a.n.range(-4.9f,4.8f)};
            for(int i=0;i<13;++i) {
                Frame dot=road.shift({c.x+a.n.range(-.29f,.29f),c.z+a.n.range(-.15f,.15f),.011f});
                float r=a.n.range(.012f,.068f);
                a.plaque(dot.roll(a.n.u()*tau),{0,0,0},r,r*.68f,stone(i%4?tar:steel));
            }
        }
    }
    skid(a,road.shift({1.04f,-6.35f,.005f}).roll(-.05f),11.81f,-2.77f,.73f);
    socketCover(a,road.shift({-2.21f,2.87f,.015f}),.414f,rust);
    socketCover(a,road.shift({2.66f,-2.81f,.012f}),.337f,brass);
    if(room==3) {
        Frame split=road.shift({0,-.57f,.017f}).roll(-.181f);
        for(int i=-2;i<=2;++i) {
            Frame segment=split.shift({i*1.45f,0,0});
            drain(a,segment,1.185f,.55f,amber,i==-2 || i==2);
            if(i!=0) {
                panel(a,segment.shift({0,.671f,0}),1.43f,.54f,ink(0x37414c));
                a.slash(segment.shift({0,.64f,.012f}),.93f,.109f,7,ink(0x997043));
            }
        }
    }
}



// Containment has failed at the last court. Cable-like growths cling to the
// steel instead of standing upright in playable space. Only occasional exposed
// nodes fluoresce so the brighter, moving combat warnings remain unambiguous.
void rootRun(Shop& a,const Frame& f,float reach,float radius,float seed) {
    Vec2 p{};
    constexpr int pieces=14;
    for(int j=1;j<=pieces;++j) {
        float t=float(j)/pieces;
        Vec2 next{t*reach,.37f*std::sin(seed+t*7.f)*t+.14f*std::sin(t*15.f)};
        float r=radius*(1.f-.87f*t)*(1.f+.2f*std::sin(t*28.f));
        const V s{p.x,p.z,r*.16f},e{next.x,next.z,r*.12f};
        a.cone(f,s,e,r,r*.91f,alloy(ink(0x241823)),6);
        if(j%3==1 || j==2) {
            Frame g=f.shift({0,0,r*.95f});
            a.bar(g,p,next,.19f*r,glow(spentAmber,.31f));
        }
        if(j==4 || j==8) {
            float sign=j==4?-1.f:1.f;
            Vec2 branch=p+Vec2{.31f,sign*.23f};
            a.cone(f,s,{branch.x,branch.z,0},r*.71f,r*.36f,alloy(ink(0x37212d)),5);
            a.cone(f,{branch.x,branch.z,0},{branch.x+.44f,branch.z+sign*.16f,.018f},r*.35f,.006f,alloy(tar),5);
            a.geo.ellipsoid(f.at({branch.x,branch.z,.02f}),{r*.47f,r*.31f,r*.48f},glow(spentAmber,.27f),7,4);
        }
        p=next;
    }
}

void turbineCourt(Shop& a,const Frame& floor,bool infected,int plan) {
    C c=infected?spentAmber:amber;
    float outer=infected?7.88f:7.51f;
    for(int i=0;i<24;++i) {
        Frame sector=floor.roll(i*tau/24.f).shift({0,0,.021f});
        a.arc(sector,outer+.37f,.167f,.006f,.247f,alloy(steelBlue),4);
        a.arc(sector.shift({0,0,.004f}),outer+.423f,.018f,.007f,.241f,alloy(zinc),4);
        for(float rad:{outer-.39f,outer+.55f}) {
            Frame trimFrame=sector.shift({rad,0,.007f});
            a.plaque(trimFrame,{0,0,0},.184f,.118f,alloy(steelBlue));
            stud(a,trimFrame,0,0,.014f,.024f);
        }
        if((i+plan)%3==1) {
            Frame exposed=sector.shift({outer-.87f,0,.011f});
            panel(a,exposed,.91f,1.44f,steelBlue);
            a.vents(exposed.shift({0,0,.015f}),.61f,1.01f,9);
            a.plaque(exposed,{.367f,0,.017f},.042f,.79f,glow(c,.37f));
        }
        if(infected && (i+plan)%3!=1) {
            Frame begin=sector.roll(a.n.range(.059f,.184f)).shift({outer+.64f,0,.006f}).roll(quarter*2);
            int bundles=1+a.n.index(3);
            for(int j=0;j<bundles;++j) {
                float r=a.n.range(.036f,.088f);
                float reach=a.n.range(1.94f,5.83f),phase=a.n.u()*tau;
                rootRun(a,begin.roll(a.n.range(-.33f,.26f)),reach,r,phase);
            }
        }
    }
    // Expired cooling vanes. Recessed rather than walkable-height props.
    const float r=infected?2.29f:2.66f+.287f*plan;
    for(int i=0;i<16;++i) {
        Frame g=floor.roll(i*tau/16.f).shift({0,0,.008f});
        a.arc(g,r,.51f,.012f,.366f,alloy(ink(0x1a212c)),5);
        a.arc(g.shift({0,0,.003f}),r+.239f,.028f,.017f,.357f,alloy(steel),5);
        a.arc(g.shift({0,0,.003f}),r-.231f,.048f,.022f,.349f,alloy(steelBlue),5);
        if((i+plan)%4==0) {
            Frame hatch=g.roll(.197f).shift({r,0,.005f});
            panel(a,hatch,.43f,.69f,ink(0x38414b));
            a.plaque(hatch,{.012f,0,.012f},.076f,.23f,glow(c,.38f));
        } else {
            for(int j=0;j<6;++j) {
                Frame blade=g.roll(.039f+.061f*j).shift({r,0,.009f}).roll(plan==1?-.47f:.36f);
                a.plaque(blade,{0,0,0},.386f,.067f,alloy(ink(0x363d47)));
                if(!infected && i%3==0) a.plaque(blade,{0,.057f,.004f},.34f,.022f,glow(c,.27f));
            }
        }
        if(!infected && i%2==0) {
            Frame g2=g.shift({0,0,-.003f});
            joint(a,g2.shift({4.91f,0,0}),3.31f);
            socketCover(a,g2.shift({3.78f,0,.012f}),.214f,brass);
        }
    }
}

void splitJackal(Shop& a,const Frame& f) {
    // An out-of-register, abraded road stencil at the loading bay.
    Frame plate=f.shift({2.48f,-.61f,.006f}).roll(.28f);
    for(float s:{-1.f,1.f}) {
        a.line(plate,{{0,-1.44f},{s*.48f,-1.13f},{s*1.06f,-.43f},{s*1.32f,1.36f},
                       {s*.61f,.59f},{0,.51f}},.093f,stone(ink(0x5f3f46)));
        a.line(plate,{{s*.89f,-.09f},{s*.33f,-.42f},{s*.11f,-.97f}},.087f,stone(ink(0x78705b)));
    }
    for(int i=0;i<63;++i) {
        Frame flake=plate.shift({a.n.range(-1.31f,1.31f),a.n.range(-1.38f,1.31f),.002f});
        float h=a.n.range(.012f,.048f);
        a.plaque(flake,{0,0,0},a.n.range(.12f,.58f),h,stone(ink(0x292d36)));
    }
    for(float s:{-1.f,1.f}) {
        Frame edge=f.shift({-s*5.61f,s*1.02f,.01f});
        conduit(a,edge,{0,0},{s*3.19f,2.67f},{s*.89f,-2.61f},{s*2.11f,-.81f},.023f,tar,22);
        socketCover(a,edge.shift({s*2.11f,-.81f,.019f}),.251f,rust);
        for(int i=0;i<15;++i) {
            V p{a.n.range(-1.22f,1.22f),a.n.range(-1.21f,1.11f),.017f+.0003f*i};
            Frame paper=edge.shift(p).roll(a.n.u()*tau);
            a.plaque(paper,{0,0,0},.12f,.17f,Mat(ink(0x68665c),0,Surface::Cloth));
            a.plaque(paper,{0,.034f,.001f},.084f,.037f,ink(0x613437));
        }
    }
}

void landing(Shop& a,const Frame& f) {
    // A small field repair at the deployment point. Keep the centre exposed
    // for reflections and place high-frequency detail off either foot.
    for(float s:{-1.f,1.f}) {
        Frame g=f.shift({s*2.54f,-5.14f,.01f});
        panel(a,g,.69f,1.18f,ink(0x323d43));
        a.vents(g.shift({0,.23f,.014f}),.41f,.38f,6,true);
        a.plaque(g,{0,-.13f,.023f},.37f,.021f,glow(s<0?cyan:amber,.89f));
        a.plaque(g,{0,-.29f,.013f},.35f,.058f,alloy(rubber));
        Frame h=f.shift({s*1.09f,-5.56f,.007f});
        joint(a,h,1.99f);
        for(int i=0;i<11;++i) {
            Frame chip=h.shift({a.n.range(-.7f,.83f),a.n.range(-.14f,.13f),.003f});
            a.plaque(chip.roll(a.n.u()),{0,0,0},.034f,.014f,stone(steelBlue));
        }
    }
    conduit(a,f.shift({0,0,.006f}),{-2.48f,-5.48f},{-1.04f,-5.73f},{-2.95f,-6.38f},{-1.69f,-6.49f},.021f,tar,17);
    conduit(a,f.shift({0,0,.005f}),{-2.44f,-5.48f},{-1.01f,-5.71f},{-2.84f,-6.28f},{-1.61f,-6.52f},.011f,oxblood,17);
    socketCover(a,f.shift({1.17f,-4.76f,.018f}),.258f,brass);
    for(int j=0;j<7;++j) {
        V p=f.at({a.n.range(-2.17f,2.11f),a.n.range(-6.37f,-3.71f),-.004f});
        spillScrap(a,Frame{p},.34f,.26f,7);
    }
}


// Diegetic effect anchors share their transforms with the source geometry.
Frame streetVent(const Map& m,int room,float sign) {
    const Frame road=towardsCamera(m.rooms[room].center,.024f).pitch(-quarter);
    const Vec2 k=ventOffset[room]*sign;
    return road.shift({k.x,k.z,0});
}

// Scrubbed, discontinuous traffic paint, guided by the actual street graph.
void Builder::markings() {
    for(int ri=0;ri<RoomCount-1;++ri) {
        const auto& road=m.roads[ri];
        const float offset=railOffset(m,ri,2.62f,.27f);
        for(size_t j=1;j<road.size();++j) {
            Vec2 p=road[j-1],v=road[j]-p,along=normalized(v),right{-along.z,along.x};
            float len=length(v);
            for(int k=0;k+.5f<len;++k) {
                Vec2 mid=p+along*(k+.5f);
                if(dist(mid,m.rooms[ri].center)<6.5f || dist(mid,m.rooms[ri+1].center)<6.5f) continue;
                Shop a=at(mid,std::uint32_t(3571*ri+91*j+k));
                Frame f{lifted(mid,.011f),lifted(right),lifted(along),{0,1,0}};
                if(surface(m,mid)==Tile::Asphalt) {
                    if(k%4<2) {
                        a.plaque(f,{.062f,0,0},.072f,a.n.range(.72f,.96f),stone(ink(0x9e784a)));
                        a.plaque(f,{-.062f,0,0},.064f,a.n.range(.64f,.96f),stone(ink(0x836042)));
                    }
                    if(k%4==0) a.plaque(f,{0,-.37f,.003f},.091f,.15f,glow(gold,.47f));
                }
                for(float sign:{-1.f,1.f}) {
                    Vec2 flank=mid+right*(sign*offset);
                    if(!isFloor(surface(m,flank))) continue;
                    Frame g=f.shift({sign*offset,0,0});
                    if(a.n.rolls(.91f)) a.plaque(g,{0,0,0},.086f,a.n.range(.86f,.999f),stone(ink(0x928a76)));
                    if(k%8==0 && m.walkable(flank+right*(sign*.68f),.51f)) {
                        for(int i=0;i<3;++i) a.plaque(g,{sign*.24f,i*.21f-.21f,.0015f},.24f,.106f,stone(ink(0x9b6941)));
                        grating(a,g.shift({sign*.68f,0,.005f}),.37f,.7f);
                    }
                    if(k%9==2) {
                        for(int i=0;i<2;++i) {
                            Frame arrow=g.shift({-sign*.44f*offset,float(i)*.49f,.002f});
                            a.line(arrow,{{-.41f,-.29f},{0,.031f},{.41f,-.29f}},.12f,stone(ink(0x827d73)));
                        }
                    }
                }
            }
        }
    }
    for(int i=0;i<RoomCount;++i) {
        auto center=m.rooms[i].center;
        Shop a=at(center,30371U+std::uint32_t(i));
        const int plan=worksPlan(m,i);
        for(float sign:{-1.f,1.f}) floorStation(a,streetVent(m,i,sign),i,sign);
        Frame road=towardsCamera(center,.012f).pitch(-quarter);
        Mat cream=stone(ink(0x887f70)), ochre=stone(ink(0xaa7136));
        if(i==0 || i==3) {
            // Industrial apron with separate running rails and recessed tie points.
            if(i==3) {
                if(surface(m,center+Vec2{3,3})==Tile::Asphalt) road=road.roll(quarter*2);
                else road=road.roll(quarter);
            }
            for(float sign:{-1.f,1.f}) {
                for(int k=-7;k<=7;++k) {
                    Frame g=road.shift({sign*3.58f,float(k),0});
                    if(!isFloor(surface(m,{g.origin.x,g.origin.z}))) continue;
                    a.plaque(g,{0,0,0},.18f,.999f,alloy(tar));
                    a.plaque(g,{0,0,.003f},.096f,.996f,alloy(steel));
                    a.plaque(g,{-.039f,0,.005f},.023f,.94f,alloy(zinc));
                    if(k%3==0) {
                        a.plaque(g,{0,0,.007f},.27f,.26f,alloy(steelBlue));
                        a.plaque(g,{0,0,.01f},.15f,.046f,glow(i==0?cyan:amber,.92f));
                    }
                    if(k%4!=-1) a.plaque(g,{-.34f*sign,0,0},.068f,a.n.range(.69f,.98f),ochre);
                    if(k==5 || k==-6)
                        a.slash(g.shift({-1.5f*sign,0,.003f}),1.89f,.31f,7,ink(0x9d7040));
                }
            }
            rails(a,road,i,plan);
            if(i==0)landing(a,road);
            Frame gate=road.shift({-2.06f,-3.9f,.005f});
            a.number(gate,0,.88f,cream);
            a.number(gate.shift({.72f,0,0}),i+1,.88f,cream);
            a.plaque(gate,{1.48f,.41f,0},.08f,.95f,ochre);
            for(int j=0;j<3;++j) a.plaque(gate,{2.17f,.77f-j*.23f,0},1.08f-.22f*j,.098f,cream);
        } else if(i==1 || i==4) {
            turbineCourt(a,road.roll(.113f*plan),i==4,plan);
            float r=i==4?7.88f:7.51f;
            for(int j=0;j<24;++j) {
                Frame g=road.roll(float(j)*tau/24.f);
                a.arc(g,r,.46f,.001f,tau/24.f-.002f,alloy(tar),4);
                a.arc(g.shift({0,0,.003f}),r-.17f,.046f,.009f,tau/24.f-.018f,alloy(zinc),4);
                a.arc(g.shift({0,0,.003f}),r+.14f,.088f,.016f,tau/24.f-.032f,alloy(steel),4);
                if(j%3==0) {
                    g=g.shift({r,0,.009f});
                    a.plaque(g,{0,0,0},.68f,.42f,alloy(steelBlue));
                    a.plaque(g,{0,0,.004f},.15f,.26f,glow(i==1?amber:spentAmber,i==1?.71f:.42f));
                }
            }
            for(int j=0;j<12;++j) {
                Frame g=road.roll(j*tau/12.f);
                if(j%3) a.arc(g,3.37f,.06f,.053f,.43f,alloy(slate),5);
                else {
                    a.plaque(g,{3.32f,0,0},.12f,.73f,alloy(steelBlue));
                    a.plaque(g,{3.61f,0,0},.34f,.047f,alloy(brass));
                }
            }
        } else {
            splitJackal(a,road.roll(plan==1?quarter:plan==2?-.63f:0.f));
            Frame g=Frame{lifted(center,.015f)}.pitch(-quarter).roll(.219f*plan);
            for(int k=-4;k<=4;++k) for(float sign:{-1.f,1.f}) {
                a.plaque(g,{float(k)*.69f,sign*4.18f,0},.29f,a.n.range(1.13f,1.44f),cream);
                a.plaque(g,{sign*5.37f,float(k)*.67f,0},.41f,.071f,ochre);
            }
        }
    }
}


// The interrupted solar disk recurs on transit placards and at Motherwell.
void eclipse(Shop& a,const Frame& f,float r,C c,C accent) {
    for(int i=0;i<6;++i) {
        float start=i*tau/6.f+.09f;
        a.arc(f,r,.14f*r,start,.88f,glow(c,i==1?1.24f:3.41f),8);
        a.arc(f,r*.72f,.036f*r,start+.04f,.75f,glow(c,.84f),6);
    }
    Frame g=f.shift({0,0,.014f});
    a.line(g,{{-.57f*r,.25f*r},{0,-.34f*r},{.57f*r,.25f*r}},.14f*r,glow(accent,2.84f));
    a.bar(g,{0,-.24f*r},{0,-1.39f*r},.13f*r,glow(accent,2.84f));
}

// The market mascot is a folded-neon line drawing, no type atlas required.
void jackal(Shop& a,const Frame& f,float r,C c) {
    for(float sideSign:{-1.f,1.f}) {
        float s=r*sideSign;
        a.line(f,{{0,-.97f*r},{s*.34f,-.81f*r},{s*.71f,-.27f*r},{s*.92f,.94f*r},
                  {s*.4f,.48f*r},{0,.42f*r}},r*.088f,glow(c,3.61f));
        a.line(f,{{s*.87f,.59f*r},{s*.61f,.09f*r},{s*.53f,.17f*r}},r*.047f,glow(c,2.17f));
        a.line(f,{{s*.61f,-.08f*r},{s*.25f,-.3f*r},{s*.077f,-.67f*r}},r*.065f,glow(gold,2.84f));
        a.bar(f,{s*.84f,-.13f*r},{s*1.13f,-.09f*r},r*.031f,glow(c,1.58f));
        a.bar(f,{s*.81f,-.27f*r},{s*1.11f,-.34f*r},r*.031f,glow(c,1.58f));
    }
    a.bar(f,{-.11f*r,-.79f*r},{.11f*r,-.79f*r},r*.11f,glow(rose,2.8f));
}

void icon(Shop& a,const Frame& f,int district,float r,C c) {
    if(district==2) { jackal(a,f,r,c); return; }
    if(district==0 || district==4) { eclipse(a,f,r,c,district==0?frost:gold); return; }
    if(district==1) {
        for(int i=-1;i<=1;++i) {
            float x=i*r*.55f;
            a.line(f,{{x,-.47f*r},{x-.13f*r,-.13f*r},{x+.14f*r,.31f*r},{x,.83f*r}},
                   r*.118f,glow(c,3.5f));
        }
        a.line(f,{{-.91f*r,-.4f*r},{-.62f*r,-.84f*r},{.62f*r,-.84f*r},{.91f*r,-.4f*r}},r*.12f,glow(gold,2.91f));
    } else {
        for(int i=-1;i<=1;++i) {
            float t=.61f*r*i;
            a.line(f,{{t-.23f*r,.79f*r},{t+.28f*r,0},{t-.23f*r,-.79f*r}},.17f*r,glow(c,3.14f));
        }
    }
}

void serviceBox(Shop& a,const Frame& f,C c) {
    a.hull(f,{0,.4f,0},{.79f,.83f,.51f},.086f,alloy(steelBlue));
    a.box(f,{0,.4f,.265f},{.52f,.61f,.046f},alloy(slate));
    a.vents(f.shift({0,.28f,.294f}),.42f,.29f,5);
    a.plaque(f,{0,.57f,.294f},.36f,.13f,rubber);
    for(int i=0;i<3;++i) a.plaque(f,{i*.108f-.11f,.57f,.298f},.069f,.052f,glow(i==1?c:amber,i==1?2.f:.54f));
    a.rod(f,{.31f,.09f,.15f},{.31f,.68f,.15f},.052f,alloy(zinc),6);
    a.lead(f,{-.24f,.73f,.18f},{-.64f,.23f,.34f},.39f,.025f,rubber);
    a.lead(f,{.34f,.26f,.24f},{.75f,.03f,.12f},.09f,.018f,alloy(rust));
}

// Paint lost from the exposed fold of a panel. A flake has a dark undercoat
// with a much smaller bright burr. Local XY is the panel face.
void scuffedEdge(Shop& a,const Frame& f,float width,int count) {
    for(int j=0;j<count;++j) {
        float x=a.n.range(-.42f,.42f)*width;
        float span=width*a.n.range(.026f,.16f),h=a.n.range(.011f,.069f);
        V b=f.at({x,h,0}),p=f.at({x-span*.69f,0,0}),q=f.at({x+span*.31f,0,0});
        a.geo.tri(p,q,b,alloy(tar),alloy(rust),alloy(steelBlue));
        a.geo.tri(p,lerp3(p,b,.73f),f.at({x-span*.74f,.019f,0}),alloy(zinc));
    }
}

// Street-level services fit on the existing island under the tall beacon.
// The faded district colour survives even where the controls are dead.
void ticketIsland(Shop a,const Frame& base,int room,C color) {
    constexpr C casing[]={ink(0xb88a46),ink(0xae582e),ink(0xa33e50),ink(0x3c7882),slate};
    C paint=casing[room];
    Frame tray=base.shift({0,.42f,0});
    a.hull(tray,{0,.246f,0},{1.76f,.54f,.68f},.088f,alloy(paint));
    a.box(tray,{0,.513f,.047f},{1.81f,.059f,.77f},alloy(steel));
    Frame front=tray.shift({0,.069f,.346f});
    a.vents(front.shift({-.48f,.17f,0}),.432f,.234f,4);
    a.plaque(front,{.187f,.177f,0},.728f,.31f,alloy(rubber));
    for(int i=0;i<3;++i) {
        Frame drawer=front.shift({-.051f+i*.236f,.168f,.012f});
        a.plaque(drawer,{0,0,0},.203f,.263f,alloy(i==2?steelBlue:steel));
        a.plaque(drawer,{0,.057f,.006f},.109f,.036f,i==1?glow(color,.81f):alloy(tar));
    }
    scuffedEdge(a,front.shift({0,-.069f,.007f}),1.58f,13);
    // Broken pay pad, sloped glass, receipt hanging out of the dispenser.
    Frame padFace=tray.shift({.57f,.568f,.082f}).pitch(-1.18f);
    a.box(padFace,{0,0,0},{.422f,.472f,.105f},alloy(rubber));
    a.plaque(padFace,{0,.058f,.057f},.35f,.235f,glass(ink(0x13252c)));
    for(int j=0;j<3;++j)
        a.plaque(padFace,{-.054f+j*.026f,.112f-.052f*j,.061f},.19f-j*.039f,.025f,glow(color,.68f));
    a.box(padFace,{0,-.142f,.056f},{.28f,.072f,.043f},alloy(zinc));
    a.plaque(padFace,{0,-.139f,.086f},.156f,.03f,alloy(tar));
    a.plaque(padFace.shift({.012f,-.217f,.088f}).roll(-.096f),{0,0,0},.119f,.154f,bone);
    for(float s:{-.68f,.68f})
        a.box(tray,{s,.258f,.37f},{.072f,.46f,.077f},alloy(steelBlue));
}

V signal(Shop& a,const Frame& base,Vec2 p,int room,float sideSign) {
    C c=sideSign<0?neon[room]:trim[room], accent=sideSign<0?trim[room]:neon[room];
    a.hull(base,{0,.15f,0},{1.93f,.31f,.92f},.16f,stone(concrete));
    a.hull(base,{0,.34f,0},{1.82f,.15f,.83f},.13f,alloy(steelBlue));
    a.slash(base.shift({0,.17f,.466f}),1.24f,.13f,7,brass);
    Frame f=towardsCamera(p,.31f).yawed(sideSign*-.19f);
    Frame pole=f.shift({sideSign*.19f,.03f,-.14f}).roll(sideSign*a.n.range(.037f,.17f));
    float h=a.n.range(2.04f,2.34f);
    a.cone(pole,{0,0,0},{0,h+1.62f,0},.13f,.069f,alloy(steel),8);
    a.box(pole,{0,1.5f,.04f},{.32f,2.86f,.21f},alloy(steelBlue));
    a.box(pole,{.168f,1.5f,.043f},{.032f,2.78f,.14f},alloy(zinc));
    a.box(pole,{0,1.f,.17f},{.074f,1.36f,.044f},glow(c,1.32f));
    a.rod(pole,{-.17f,.56f,-.06f},{-.17f,h+1.9f,-.06f},.021f,alloy(zinc),4);
    a.lead(pole,{-.17f,h+1.36f,-.06f},{-.84f,h+.32f,.14f},.61f,.016f,tar);
    a.lead(pole,{.18f,h+.95f,0},{1.f,h+.28f,.02f},.66f,.021f,rubber);
    ticketIsland(a,base,room,c);
    Frame face=pole.shift({0,h,.21f}).pitch(-.22f);
    if(sideSign<0) {
        a.hull(face.pitch(quarter),{0,0,0},{1.39f,.24f,2.79f},.15f,alloy(steel));
        a.hull(face.shift({0,0,.15f}).pitch(quarter),{0,0,0},{1.26f,.084f,2.65f},.12f,glass(cavity));
        Frame g=face.shift({0,0,.209f});
        a.plaque(g,{-.566f,.16f,0},.032f,2.15f,glow(c,2.79f));
        a.plaque(g,{.554f,-.44f,0},.051f,1.38f,glow(c,1.53f));
        icon(a,g.shift({0,.64f,.002f}),room,.43f,c);
        a.number(g.shift({-.418f,-.78f,0}),0,.61f,glow(frost,2.21f));
        a.number(g.shift({.057f,-.78f,0}),room+1,.61f,glow(c,2.47f));
        for(int i=0;i<6;++i) a.plaque(g,{i*.144f-.37f,-1.074f,0},.078f,.11f,glow(accent,i>3?.55f:2.35f));
        a.box(face,{-.7f,-.16f,0},{.092f,1.79f,.27f},alloy(tar));
        a.box(face,{-.725f,-.18f,.156f},{.048f,1.37f,.055f},glow(accent,1.7f));
    } else {
        Frame sign=face.roll(-.06f);
        a.rod(sign,{0,.1f,-.17f},{0,.1f,.05f},.94f,alloy(steel),24);
        a.rod(sign,{0,.1f,.05f},{0,.1f,.074f},.881f,glass(cavity),24);
        a.arc(sign.shift({0,.1f,.084f}),.8f,.049f,.03f,5.8f,glow(c,2.63f),36);
        icon(a,sign.shift({0,.175f,.097f}),room,.519f,c);
        a.box(sign,{-.16f,-.93f,.04f},{1.53f,.32f,.154f},alloy(steelBlue));
        a.plaque(sign,{-.16f,-.93f,.126f},1.38f,.213f,glass(cavity));
        for(int i=0;i<8;++i) {
            Frame g=sign.shift({i*.163f-.75f,-.93f,.132f});
            if(i>4) a.line(g,{{-.06f,-.07f},{.052f,0},{-.06f,.07f}},.04f,glow(accent,2.24f));
            else a.plaque(g,{0,0,0},.094f,i%2?.108f:.047f,glow(c,.73f));
        }
        a.rod(sign,{.65f,-1.02f,0},{.65f,.77f,0},.034f,alloy(steel),5);
    }
    a.spill(f,{0,1.68f,.49f},c,6.55f,5.22f);
    a.spill(f,{-.19f,.52f,.55f},accent,2.08f,1.49f);
    return pole.at({0,h+.64f,0});
}

// Loose loops of copper cable settle into the shoulder. Their lower edges
// touch the pavement even where there is no sand.
void looseWinding(Shop& a,const Frame& f,float r,float span,Mat m) {
    V prev{r,0,.015f};
    for(int i=1;i<=12;++i) {
        float t=span*i/12.f;
        V next{r*std::cos(t),r*std::sin(t),.015f};
        a.rod(f,prev,next,.018f,m,5,false);
        prev=next;
    }
}

// A courier drone with two ducted rotors, a loose winding and an exposed
// battery. It has collapsed flat into the drift and can be stepped over.
void courier(Shop& a,const Frame& f) {
    C enamel=ink(0xd38c3b);
    for(float s:{-1.f,1.f}) {
        Frame ring=f.shift({s*.625f,s<0?.059f:-.139f,0}).roll(s*.24f);
        a.box(ring,{-s*.32f,0,.042f},{.48f,.143f,.118f},alloy(steelBlue));
        a.plaque(ring,{-s*.31f,.025f,.103f},.36f,.045f,alloy(zinc));
        float gap=s<0?.17f:1.64f;
        a.rod(ring,{0,0,-.037f},{0,0,.076f},.363f,alloy(tar),13);
        a.arc(ring.shift({0,0,.081f}),.327f,.063f,.16f,tau-gap,alloy(enamel),17);
        a.arc(ring.shift({0,0,.079f}),.277f,.023f,.09f,tau-.94f,alloy(zinc),16);
        for(int i=0;i<5;++i) {
            if(s>0 && i>=3)continue;
            Frame blade=ring.roll(i*tau/5.f);
            a.geo.quad(blade.at({-.022f,.051f,.088f}),blade.at({.044f,.051f,.084f}),
                       blade.at({.101f,.218f,.079f}),blade.at({-.026f,.243f,.079f}),alloy(steel));
        }
        a.rod(ring,{0,0,.043f},{0,0,.101f},.074f,alloy(rust),7);
    }
    Frame pod=f.roll(.068f);
    a.hull(pod.pitch(quarter),{0,.05f,0},{.55f,.15f,.807f},.095f,alloy(steelBlue));
    a.plaque(pod,{.035f,-.111f,.128f},.39f,.436f,alloy(enamel));
    a.slash(pod.shift({-.01f,.264f,.128f}),.378f,.123f,4,bone);
    a.vents(pod.shift({-.059f,.159f,.131f}),.225f,.102f,4,true);
    a.number(pod.shift({-.041f,-.27f,.134f}),7,.279f,alloy(cavity));
    scuffedEdge(a,pod.shift({.011f,-.319f,.132f}),.392f,5);
    a.plaque(pod,{-.21f,-.081f,.13f},.068f,.277f,glass(cavity));
    a.plaque(pod,{-.21f,-.129f,.133f},.032f,.095f,glow(cyan,.58f));
    for(int i=0;i<2;++i) {
        Frame coil=f.shift({.502f,-.619f-.016f*i,0}).roll(.27f);
        float r=.172f+i*.041f;
        looseWinding(a,coil,r,tau-.4f,alloy(i?rust:steel));
        a.rod(coil,{r,0,.015f},{.23f,.246f,.036f},.016f,alloy(rust),5,false);
    }
}

// Salvage is concentrated near the corresponding service island. Clamp the
// entire patch to the flat, unobstructed shoulder and leave arena centres clear.
void roadsideSalvage(Shop a,const Map& m,Vec2 origin,int room,float s) {
    Vec2 toCentre=m.rooms[room].center-origin;
    Vec2 along=normalized(toCentre),acrossRoad={-along.z,along.x};
    Vec2 p{};
    bool found=false;
    for(float turn:{-1.14f,.84f,.31f}) {
        p=origin+along*2.18f+acrossRoad*(s*turn);
        if(dist(p,m.rooms[room].center)<6.51f || dist(p,m.spawn)<2.f || !m.walkable(p,1.41f)) continue;
        found=true;break;
    }
    if(!found)return;
    Frame f=towardsCamera(p).pitch(-quarter).roll(s*.33f);
    if(room==0 && s<0) courier(a,f);
    else if(room==1) {
        // Copper induction coil pulled out of a failed cooling plant.
        Frame spool=f.shift({.18f,.041f,0});
        a.rod(spool,{0,0,-.04f},{0,0,.081f},.591f,alloy(tar),16);
        for(int j=0;j<5;++j)
            a.arc(spool.shift({0,0,.088f}),.308f+j*.052f,.036f,.068f*j,5.97f-.16f*j,
                  alloy(j%2?ink(0xb56535):rust),20);
        a.rod(spool,{0,0,.059f},{0,0,.103f},.217f,alloy(steel),8);
        a.rod(spool,{0,0,.104f},{0,0,.111f},.149f,rubber,8);
        for(int j=0;j<3;++j)
            a.plaque(spool.roll(tau*j/3.f),{0,.371f,.097f},.108f,.37f,alloy(zinc));
        looseWinding(a,f.shift({-.39f,-.58f,0}).roll(.13f),.36f,5.1f,alloy(rust));
    } else {
        // A torn laminate plate, one surviving indicator and dead backlight.
        Frame panel=f.shift({.14f,-.19f,.053f}).roll(-.216f);
        a.box(panel,{0,0,-.034f},{1.317f,.631f,.115f},alloy(steel));
        a.plaque(panel,{0,0,.027f},1.223f,.541f,glass(cavity));
        Frame mark=panel.shift({-.249f,0,.035f});
        if(room==2)a.line(mark,{{-.25f,.17f},{-.13f,-.081f},{0,-.19f},{.13f,-.081f},{.25f,.17f},
                               {.095f,.097f},{-.096f,.097f},{-.25f,.17f}},.04f,glow(rose,.43f));
        else for(int i=0;i<3;++i) {
            Frame arrow=mark.shift({.223f*i-.097f,0,0});
            a.line(arrow,{{-.067f,-.17f},{.069f,0},{-.067f,.17f}},.051f,
                   i?alloy(brass):glow(trim[room],.45f));
        }
        a.vents(panel.shift({.383f,.012f,.034f}),.303f,.33f,5);
        scuffedEdge(a,panel.shift({0,-.287f,.038f}),1.29f,13);
        a.line(panel.shift({0,0,.044f}),{{-.19f,.261f},{-.088f,.083f},{.059f,.032f},{.117f,-.248f}},.023f,alloy(zinc));
    }
    for(int i=0;i<15;++i) {
        float t=i*2.399f,r=a.n.range(.49f,1.18f);
        Frame bit=f.shift({std::cos(t)*r,std::sin(t)*r*.71f,.035f}).roll(a.n.u()*tau);
        C c=i%3==0?ink(0x946c43):i%3==1?steel:rust;
        a.box(bit,{0,0,-.034f},{a.n.range(.049f,.24f),.046f,.09f},alloy(c));
    }
}

// A compact, stranded interceptor. Stepped panels and a chamfered canopy
// distinguish the shell even where its rear section is buried in sand.
void wreck(Shop& a,const Frame& base,float w,float d,int room) {
    bool van=(room==2);
    Frame f=base.yawed(a.n.range(-.085f,.076f)).roll(a.n.range(-.043f,.092f)).pitch(.114f);
    f.x=mul(f.x,w/4);f.z=mul(f.z,d/2);
    bool warm=a.n.rolls(.45f);
    C enamel=room==0?ink(0xb57831):van?ink(0x963443):warm?ink(0x803c30):ink(0x416274);
    C lamp=room==1?gold:cyan;
    a.hull(f,{0,.255f,0},{3.82f,.39f,1.68f},.23f,alloy(rubber));
    a.hull(f,{0,.46f,0},{3.94f,.316f,1.83f},.25f,alloy(enamel));
    a.hull(f,{-.12f,.635f,0},{3.46f,.135f,1.62f},.23f,alloy(tint(enamel,1.16f)));
    // Burned cabin, buckled pillars and a torn-out roof. Leave the engine
    // block and exposed harness visible from the game's normal camera.
    a.hull(f,{-.28f,.706f,0},{1.94f,.084f,1.48f},.13f,alloy(cavity));
    for(float s:{-1.f,1.f}) {
        Frame seat=f.shift({-.31f,.732f,.33f*s}).yawed(.067f*s);
        a.box(seat,{0,.063f,0},{.41f,.11f,.43f},alloy(ink(0x422b29)));
        a.hull(seat.roll(.11f*s),{-.067f,.162f,0},{.13f,.29f,.37f},.041f,rubber);
        for(int k=0;k<4;++k)
            a.box(seat,{.011f+.06f*k,.128f,0},{.022f,.02f,.36f},alloy(steelBlue));
    }
    a.box(f,{.55f,.769f,0},{.39f,.14f,1.43f},alloy(steelBlue));
    a.vents(f.shift({.5f,.851f,0}).pitch(-quarter),.21f,.45f,6);
    a.lead(f,{-.97f,.97f,.48f},{.39f,.88f,-.63f},.11f,.017f,rust);
    a.lead(f,{-.42f,.89f,-.51f},{.28f,1.03f,.61f},.098f,.015f,tar);
    for(float s:{-1.f,1.f}) {
        auto bodyPoint=[&](float x,float y,float z){return f.at({x,y,z*s});};
        a.geo.tri(bodyPoint(-1.34f,.651f,.798f),bodyPoint(-.61f,.654f,.793f),bodyPoint(-.79f,.994f,.63f),glass(vitrified));
        a.geo.tri(bodyPoint(.31f,.669f,.799f),bodyPoint(.94f,.65f,.788f),bodyPoint(.35f,.881f,.69f),glass(vitrified));
        a.rod(f,{-.84f,.994f,.63f*s},{.29f,1.013f,.648f*s},.039f,alloy(enamel),5);
        a.rod(f,{-.84f,1.03f,.61f*s},{-.37f,.96f,.56f*s},.021f,alloy(rust),4);
        a.rod(f,{-1.34f,.653f,.793f*s},{-.78f,1.f,.64f*s},.042f,alloy(rubber),5);
        a.rod(f,{.93f,.65f,.783f*s},{.27f,1.f,.642f*s},.039f,alloy(zinc),5);
        a.rod(f,{-.427f,.66f,.811f*s},{-.39f,1.f,.64f*s},.052f,alloy(rubber),5);
        a.box(f,{0,.56f,.91f*s},{1.53f,.077f,.053f},alloy(zinc));
        a.box(f,{-.39f,.59f,.933f*s},{.24f,.038f,.044f},alloy(tar));
        for(float x:{-1.23f,1.24f}) {
            Frame wheel=f.shift({x,.245f,s*.86f}).yawed(s<0?2*quarter:0);
            bool bare=s>0 && x<0;
            if(!bare) a.rod(wheel,{0,0,-.15f},{0,0,.142f},.358f,rubber,14);
            a.rod(wheel,{0,0,bare?-.047f:.136f},{0,0,.158f},.221f,alloy(bare?rust:steel),14);
            a.rod(wheel,{0,0,.158f},{0,0,.174f},.173f,cavity,12);
            for(int i=0;i<6;++i) a.box(wheel.roll(i*tau/6.f),{0,.091f,.177f},{.031f,.15f,.026f},alloy(steel));
            a.rod(wheel,{0,0,.177f},{0,0,.207f},.065f,alloy(zinc),8);
            a.hull(f,{x,.605f,.799f*s},{.97f,.179f,.35f},.081f,alloy(enamel));
        }
        a.box(f,{1.897f,.478f,.556f*s},{.142f,.167f,.516f},glass(tar));
        a.box(f,{1.984f,.5f,.527f*s},{.038f,.066f,.411f},glow(lamp,s>0?2.81f:.19f));
        a.box(f,{-1.96f,.547f,.555f*s},{.068f,.082f,.471f},glow(scarlet,s<0?2.41f:.11f));
    }
    auto v=[&](float x,float y,float z){return f.at({x,y,z});};
    a.geo.quad(v(.94f,.65f,.789f),v(.94f,.65f,-.789f),v(.274f,.996f,-.641f),
               v(.394f,.896f,.201f),glass(ink(0x172731)));
    a.geo.tri(v(.94f,.65f,.789f),v(.274f,.996f,.641f),v(.46f,.911f,.46f),glass(ink(0x243441)));
    a.rod(f,{.29f,1.01f,-.65f},{.32f,.973f,.646f},.037f,alloy(enamel));
    a.rod(f,{.81f,.714f,-.48f},{.45f,.912f,-.21f},.01f,alloy(zinc),4);
    a.rod(f,{.45f,.912f,-.21f},{.41f,.94f,-.37f},.007f,alloy(zinc),4);
    a.rod(f,{.45f,.912f,-.21f},{.32f,.98f,.043f},.006f,alloy(zinc),4);
    if(van) {
        Frame pod=f.shift({-.55f,.68f,0});
        a.hull(pod,{0,.369f,0},{1.84f,.78f,1.54f},.16f,alloy(steelBlue));
        a.vents(pod.shift({0,.43f,.779f}),1.32f,.46f,5);
        for(float s:{-.59f,.59f}) a.box(pod,{s,.788f,0},{.102f,.067f,1.49f},alloy(rust));
        a.box(pod,{-.89f,.39f,0},{.106f,.66f,1.37f},alloy(tar));
        a.box(pod,{-.947f,.39f,0},{.018f,.66f,.038f},glow(rose,.51f));
        panel(a,pod.shift({0,.773f,0}).pitch(-quarter),.93f,1.32f,steel);
    } else {
        Frame rollbar=f.shift({-.54f,1.04f,0}).yawed(-.19f).pitch(.19f);
        a.box(rollbar,{0,0,0},{.176f,.075f,1.27f},alloy(rubber));
        a.box(rollbar,{0,.056f,.339f},{.11f,.041f,.313f},glow(amber,1.25f));
        a.box(rollbar,{0,.056f,-.27f},{.11f,.041f,.216f},glass(rust));
        a.rod(f,{-.97f,.67f,-.61f},{-1.24f,1.12f,.56f},.046f,alloy(steelBlue),6);
        a.rod(f,{-1.17f,.67f,.68f},{-.68f,1.01f,.51f},.027f,alloy(oxblood),6);
        sheet(a,f.shift({-1.53f,.739f,.12f}).yawed(.08f).roll(.19f),.62f,1.18f,steelBlue);
    }
    Frame motor=f.shift({1.29f,.708f,0}).pitch(-quarter);
    panel(a,motor,.82f,1.18f,ink(0x242632));
    a.fan(motor.shift({-.08f,.17f,.044f}),.252f);
    for(int i=0;i<5;++i) a.rod(motor,{-.26f,-.492f+.053f*i,.03f},{.26f,-.492f+.053f*i,.03f},.024f,alloy(i%2?steel:rust),5);
    Frame bonnet=f.shift({1.36f,.872f,-.57f}).pitch(-.91f).roll(.19f);
    a.box(bonnet,{0,0,0},{.69f,.049f,.474f},alloy(tint(enamel,.82f)));
    Frame door=f.shift({-.081f,.54f,.96f}).yawed(.56f).pitch(.23f).roll(-.11f);
    a.box(door,{-.085f,0,.049f},{1.16f,.46f,.092f},alloy(tint(enamel,.82f)));
    a.box(door,{-.08f,.21f,.102f},{1.17f,.051f,.066f},alloy(steel));
    if(room==0) {
        // The last cab to Silt Gate lost its roof. The fare light is still
        // attached to the roll bar, with the checker livery on the door and boot.
        Frame boot=f.shift({-1.867f,.643f,0}).pitch(-quarter);
        a.box(boot,{0,0,-.022f},{.208f,1.351f,.061f},alloy(steel));
        for(int i=0;i<10;++i) for(int j=0;j<2;++j) {
            Mat patch=alloy((i+j)%2?cavity:bone);
            a.plaque(door,{i*.102f-.531f,.009f-j*.091f,.103f},.102f,.092f,patch);
            a.plaque(boot,{j*.097f-.049f,i*.133f-.603f,.012f},.096f,.133f,patch);
        }
        Frame fare=f.shift({-.483f,1.131f,.092f}).yawed(-.17f).roll(.067f);
        a.hull(fare,{0,0,0},{.32f,.21f,.89f},.079f,alloy(steelBlue));
        Frame screen=fare.shift({0,.109f,0}).pitch(-quarter).roll(quarter);
        a.plaque(screen,{0,0,0},.697f,.221f,glass(ink(0xffb952),.83f));
        for(int i=-2;i<=2;++i)a.plaque(screen,{.113f*i,0,.004f},.052f,.106f,alloy(tar));
    } else {
        a.slash(door.shift({-.11f,0,.102f}),.72f,.134f,5,ink(0xbda572));
        Frame stripe=f.shift({-.314f,.695f,.836f}).pitch(-quarter);
        a.plaque(stripe,{0,0,0},.839f,.088f,alloy(bone));
    }
    Shop patina=a;
    scuffedEdge(patina,door.shift({-.083f,-.213f,.106f}),1.14f,17);
    scuffedEdge(patina,bonnet.shift({0,.027f,.212f}).pitch(-quarter),.661f,9);
    for(float s:{-1.f,1.f})for(float x:{-1.23f,1.24f}) {
        Frame arch=f.shift({x,.697f,.792f*s}).pitch(-quarter);
        scuffedEdge(patina,arch.shift({0,-.136f,0}),.791f,8);
        a.plaque(arch,{.093f,.074f,0},.61f,.036f,alloy(bone));
    }
    a.lead(f,{-.71f,.776f,.71f},{-.57f,.24f,1.25f},.24f,.024f,tar);
    a.box(f,{1.989f,.433f,0},{.04f,.138f,.66f},alloy(tar));
    a.box(f,{-1.981f,.516f,0},{.03f,.064f,.94f},glow(scarlet,1.14f));
    a.rod(f,{-1.39f,.63f,-.57f},{-1.71f,1.45f,-.53f},.011f,alloy(zinc),4);
    for(int i=0;i<27;++i) {
        float s=a.n.rolls(.5f)?1.f:-1.f;
        Frame scratch=f.shift({s*a.n.range(.99f,1.59f),.708f,s*a.n.range(.62f,.78f)}).yawed(.35f).pitch(-quarter);
        a.plaque(scratch,{0,0,0},a.n.range(.03f,.22f),.022f,alloy(tint(rust,.68f)));
    }
    Frame tyre=base.shift({-w*.23f,.11f,d*.59f}).pitch(-1.29f);
    a.rod(tyre,{0,0,-.076f},{0,0,.106f},.363f,rubber,14);
    a.rod(tyre,{0,0,.106f},{0,0,.122f},.229f,alloy(steel),14);
    a.rod(tyre,{0,0,.122f},{0,0,.126f},.176f,cavity,12);
    drift(a,base.shift({-w*.24f,0,.58f}).yawed(.21f),w*.99f,1.71f,.44f,dirt);
    spillScrap(a,base.shift({-.75f,.029f,.81f}),1.67f,.94f,36);
    for(int i=0;i<19;++i) {
        Frame shardFrame=base.shift({a.n.range(-.72f,1.61f),.068f,a.n.range(.78f,1.55f)}).yawed(a.n.u()*tau);
        C glaze=a.n.rolls(.5f)?steelBlue:petrol;
        float depth=a.n.range(.057f,.17f);
        shard(a,shardFrame,a.n.range(.035f,.121f),.016f,depth,glass(glaze));
    }
    a.spill(f,{1.97f,.46f,.47f},lamp,3.59f,3.16f);
    a.spill(f,{-1.97f,.51f,0},scarlet,3.7f,3.47f);
}


void rockGarden(Shop& a,const Frame& f,float w,float d,int room) {
    for(int i=0;i<4;++i) {
        float t=i/3.f;
        Frame g=f.shift({w*(t-.5f)*.74f,0,a.n.range(-.2f,.2f)*d}).yawed(a.n.u()*tau);
        float r=a.n.range(.39f,.62f)*d*.64f;
        if(i==0) boulder(a,g,r,r*a.n.range(.81f,1.21f),room==4?steelBlue:tint(dirt,.77f));
        else {
            Frame broken=g.shift({0,.26f,0}).roll(a.n.range(-.51f,.44f));
            spall(a,broken,r*1.94f,r*1.23f,r*.96f,room==1?ink(0x76402b):slate,i==2);
        }
        if(i%2==1) agave(a,g.shift({r*.68f,.04f,r*.4f}),a.n.range(.34f,.8f),i==3);
    }
    spall(a,f.shift({-.17f,.65f,.01f}).roll(-.18f).pitch(.29f),1.77f,1.13f,.36f,steel,true);
    sheet(a,f.shift({.24f,.75f,.17f}).roll(-.32f).pitch(.46f),1.69f,1.47f,ink(0x553535));
    spillScrap(a,f,w*.91f,d*.94f,47);
    Frame stanchion=f.shift({w*.27f,0,-.09f}).roll(-.37f);
    a.hull(stanchion,{0,.78f,0},{.45f,1.62f,.37f},.069f,alloy(rubber));
    a.box(stanchion,{0,1.44f,0},{.54f,.48f,.43f},alloy(steel));
    a.box(stanchion,{0,1.59f,0},{.59f,.064f,.49f},glow(trim[room],2.86f));
    a.box(stanchion,{0,1.42f,.22f},{.38f,.12f,.04f},glass(cavity));
    a.lead(stanchion,{.17f,1.27f,.27f},{.49f,.28f,.35f},.63f,.033f,rubber);
    a.spill(stanchion,{.01f,1.35f,.3f},trim[room],3.65f,2.31f);
    if(room==0) {
        Frame cable=f.shift({-.66f,.33f,.63f}).pitch(-quarter);
        a.arc(cable,.32f,.049f,.1f,tau-.51f,alloy(rust),18);
        a.arc(cable.shift({0,0,.05f}),.27f,.051f,.21f,tau-.72f,alloy(tar),18);
        a.lead(f,{.48f,1.06f,-.21f},{-.74f,.4f,.91f},.36f,.039f,tar,9);
        a.lead(f,{.53f,1.07f,-.19f},{-.72f,.39f,.94f},.29f,.027f,alloy(rust),9);
        cactus(a,f.shift({-w*.39f,.06f,-.34f}).yawed(.71f),1.01f);
    } else if(room==1) {
        for(int i=0;i<3;++i) {
            Frame pipe=f.shift({-.51f,.23f+i*.06f,-.67f+i*.27f}).roll(.21f);
            a.rod(pipe,{-1.06f,0,0},{.67f,0,0},.149f,alloy(i%2==0?rust:steelBlue),9);
            a.rod(pipe,{.61f,0,0},{.72f,0,0},.182f,alloy(steel),9);
            a.rod(pipe,{.72f,0,0},{.73f,0,0},.127f,glow(amber,.42f),9);
        }
    } else if(room!=4) cactus(a,f.shift({-w*.29f,.28f,.11f}).yawed(.78f),1.27f);
    drift(a,f.shift({0,0,.41f}).yawed(-.31f),w+1.32f,d*.9f,.18f,dirt);
}

void rubble(Shop& a,const Frame& f,float w,float d,int room) {
    float h=a.n.range(.47f,.74f);
    spall(a,f.shift({0,.107f,0}).roll(-.091f),w*.96f,d*.92f,.36f,slate,false);
    constexpr C colors[]={slate,rust,concrete,steelBlue,ink(0x865141)};
    for(int i=0;i<9;++i) {
        float x=a.n.range(-.34f,.34f)*w,z=a.n.range(-.32f,.32f)*d;
        Frame piece=f.shift({x,.25f,z}).yawed(a.n.u()*tau).pitch(a.n.range(-.43f,.57f));
        float width=a.n.range(.32f,.97f),depth=a.n.range(.33f,.76f);
        spall(a,piece,width,depth,a.n.range(.21f,h),tint(colors[i%5],.81f),i%4==0);
    }
    Frame girder=f.shift({0,h,.18f}).yawed(-.21f).roll(-.22f);
    a.box(girder,{0,0,0},{w*1.01f,.27f,.099f},alloy(oxblood));
    for(float s:{-1.f,1.f}) a.box(girder,{0,.145f*s,0},{w*1.01f,.06f,.27f},alloy(rust));
    a.slash(girder.shift({0,0,.056f}),w*.76f,.19f,6,brass);
    for(int i=0;i<5;++i) {
        Frame stake=f.shift({a.n.range(-.34f,.34f)*w,.17f,a.n.range(-.31f,.31f)*d}).roll(a.n.range(-.72f,.74f));
        a.rod(stake,{0,0,0},{0,a.n.range(.73f,1.61f),.053f},.027f,alloy(rust),5);
    }
    Frame lamp=f.shift({-.16f*w,.48f,-.37f*d}).roll(.39f);
    a.rod(lamp,{0,0,0},{0,1.58f,0},.091f,alloy(rubber));
    a.rod(lamp,{0,.36f,0},{0,1.38f,0},.096f,glow(neon[room],2.71f));
    a.spill(lamp,{0,.81f,.31f},neon[room],4.85f,2.96f);
    a.lead(f,{-.47f*w,.67f,.05f},{.37f*w,.29f,.41f},.24f,.042f,tar);
    agave(a,f.shift({.41f*w,.13f,.4f*d}),.73f,true);
    sheet(a,f.shift({0,.56f,.31f}).yawed(-.36f).pitch(.48f),w*.73f,1.091f,steelBlue);
    spillScrap(a,f,w*.83f,d,32);
}

// Frayed canvas over the vendor stands. Individual folds become gaps and
// ragged streamers at the free edge, with sun-bleached top facets.
void awning(Shop& a,const Frame& f,float w,float reach,C cloth) {
    constexpr int folds=19;
    V old[3]{};
    for(int i=0;i<=folds;++i) {
        float x=(float(i)/folds-.5f)*w;
        float dy=a.n.range(-.05f,.04f);
        float tear=a.n.rolls(.24f)?.53f:1.f;
        V p[]={f.at({x,0,0}),f.at({x,-.27f+dy,.63f*reach}),f.at({x,-.41f+dy-a.n.u()*.12f,tear*reach})};
        if(i && !a.n.rolls(.064f)) {
            Mat m{tint(cloth,a.n.range(.71f,1.32f)),0,Surface::Cloth};
            if(i==3 || i==4 || i==15)m={ink(0xa98760),0,Surface::Cloth};
            a.geo.quad(old[0],old[1],p[1],p[0],m);
            a.geo.quad(old[1],old[2],p[2],p[1],m);
            if(tear>.67f) a.geo.tri(old[2],p[2],add(p[2],{-.04f,-a.n.range(.06f,.21f),.01f}),m);
        }
        std::copy_n(p,3,old);
    }
}

// An open service wall faces the street on the camera side of each stall.
// Only the market stalls keep a pair of ribbed paper lanterns.
void shopfront(Shop a,const Frame& f,float w,float d,float h,int room,float s) {
    Frame wall=f.shift({s*(w*.5f-.017f),0,-.084f*d}).yawed(s*quarter);
    float width=d*.61f;
    C coat=room==2?ink(0xb54337):ink(0x376e72);
    a.box(wall,{0,1.43f,.022f},{width,1.99f,.136f},alloy(coat));
    a.plaque(wall,{0,1.68f,.097f},width-.115f,1.287f,glass(cavity));
    a.plaque(wall,{0,2.26f,.099f},width-.202f,.041f,glow(room==2?gold:frost,.73f));
    // Recessed display with small backlit bottles. One row has been looted.
    for(int j=0;j<3;++j) {
        float y=1.16f+.342f*j;
        a.box(wall,{0,y,.12f},{width-.123f,.051f,.112f},alloy(steel));
        for(int k=0;k<5;++k) {
            if((j==1 && k>1) || (j==2 && k==0))continue;
            float x=(k-2.f)*(width-.26f)*.197f;
            Frame shelf=wall.shift({x,y+.034f,.113f});
            C contents=room==2?(j==0?amber:rose):(j==1?gold:cyan);
            a.plaque(shelf,{0,.106f,0},.102f,.198f,glass(contents,k%4?.61f:.25f));
            a.plaque(shelf,{0,.212f,0},.061f,.041f,alloy(zinc));
            a.plaque(shelf,{0,.087f,.003f},.101f,.063f,alloy(bone));
        }
    }
    a.vents(wall.shift({-.17f*width,.739f,.103f}),.48f*width,.34f,5);
    a.slash(wall.shift({.224f*width,.793f,.103f}),width*.254f,.14f,4,brass);
    scuffedEdge(a,wall.shift({0,.439f,.104f}),width,9);
    Frame corner=wall.shift({-s*width*.411f,0,.125f});
    a.box(corner,{0,h-.18f,0},{.207f,.137f,.347f},alloy(steelBlue));
    if(room==2) {
        Frame string=corner.shift({0,h-.211f,.087f});
        a.rod(string,{0,0,0},{0,-1.48f,0},.022f,alloy(rubber),5);
        for(int i=0;i<2;++i){
            Frame lamp=string.shift({0,-.371f-.669f*i,0}).roll(i?.117f:-.023f);
            a.rod(lamp,{0,-.273f,0},{0,.272f,0},.10f,alloy(tar),8);
            for(int k=0;k<6;++k) {
                float v=-.234f+.078f*k,r=.13f+.046f*std::sin((k+.5f)*PI/6.f);
                a.rod(lamp,{0,v,0},{0,v+.071f,0},r,glass(i?amber:ink(0xff512b),i?.68f:.91f),9,false);
            }
        }
    } else {
        Frame tag=corner.shift({0,h-.754f,.055f}).yawed(-s*.49f);
        a.box(tag,{0,0,0},{.412f,1.13f,.078f},alloy(rubber));
        for(int j=0;j<3;++j)
            a.line(tag.shift({0,.322f-.316f*j,.046f}),{{-.13f,.087f},{0,-.071f},{.13f,.087f}},.047f,
                   glow(j==0?amber:cyan,j==2?.17f:1.1f));
    }
}

void kiosk(Shop& a,const Frame& f,float w,float d,int room,bool market,int plan) {
    C c=neon[room],accent=trim[room];
    // The awning can project beyond the blocked tiles only above a standing
    // character. Recess the counter so a passing character clears it as well.
    float height=market?3.01f:plan==1?2.57f:2.81f;
    float displaySide=f.z.z>.5f?1.f:-1.f;
    a.hull(f,{0,.19f,0},{w,.41f,d},.18f,stone(slate));
    a.hull(f,{0,.5f*height,-.117f},{w-.11f,height,d-.57f},.14f,alloy(market?oxblood:petrol));
    a.hull(f,{0,height,0},{w+.096f,.28f,d+.084f},.15f,alloy(steelBlue));
    a.hull(f,{0,height+.17f,0},{w-.29f,.11f,d-.24f},.15f,alloy(steel));
    Frame face=f.shift({0,0,d*.5f-.36f});
    a.box(face,{0,height*.55f,0},{w-.41f,height*.67f,.251f},alloy(tar));
    a.box(face,{0,.655f*height,.141f},{w-.67f,height*.39f,.076f},glass(cavity));
    for(int i=0;i<11;++i) {
        float t=(float(i)+.5f)/11.f;
        float x=(w-.72f)*(t-.5f),size=a.n.range(.12f,.52f);
        a.box(face,{x,.47f*height+.5f*size,.21f},{.095f,size,.11f},glass(i%3==0?c:steel,i%3==0?.49f:0.f));
    }
    a.box(face,{0,.46f*height,.255f},{w-.37f,.14f,.56f},alloy(zinc));
    a.box(face,{0,.45f*height,.541f},{w-.6f,.03f,.026f},glow(c,1.74f));
    a.vents(face.shift({0,.27f*height,.131f}),w*.45f,.44f,7);
    for(float s:{-1.f,1.f}) {
        float post=(w-.36f)*.5f*s;
        a.box(face,{post,.51f*height,.13f},{.17f,height*.88f,.27f},alloy(steel));
        a.box(face,{post,.68f*height,.27f},{.051f,height*.31f,.041f},glow(accent,1.51f));
        a.rod(face,{post,height*.46f,.45f},{post,height-.3f,.74f},.031f,alloy(rubber),5);
        if(s!=displaySide) {
            a.box(f,{s*w*.492f,height*.57f,-.06f},{.16f,height*.7f,d*.61f},alloy(steelBlue));
            a.vents(f.shift({s*(w*.492f+.082f),height*.62f,0}).yawed(s*quarter),d*.41f,.73f,9);
        }
    }
    a.box(face,{0,height-.14f,.19f},{w-.53f,.064f,.041f},glow(c,2.97f));
    if(plan==2) {
        for(float s:{-1.f,1.f})
            awning(a,face.shift({s*.239f*w,height+.083f,.077f}).roll(-s*.096f),
                   w*.473f,s<0?.87f:.647f,s<0?oxblood:ink(0x315b5b));
    } else awning(a,face.shift({0,height+.068f,.077f}),w-.14f,.9f,room==2?ink(0xa02943):oxblood);
    a.lead(face,{-.45f*w,height-.06f,.62f},{.48f*w,height-.16f,.68f},.31f,.02f,tar);
    for(int i=1;i<7;++i) {
        float t=i/7.f;
        a.rod(face,{w*(t-.5f),height-.24f-.97f*t*(1-t),.72f},
              {w*(t-.5f),height-.37f-.97f*t*(1-t),.72f},.037f,glow(i%2?amber:gold,1.91f),5);
    }
    shopfront(a,f,w,d,height,room,displaySide);
    Frame ac=f.shift({-w*.24f,height+.295f,-.12f*d});
    a.box(ac,{0,.16f,0},{.92f,.38f,.85f},alloy(concrete));
    a.fan(ac.shift({0,.356f,0}).pitch(-quarter),.34f);
    a.vents(ac.shift({0,.17f,.43f}),.74f,.25f,4);
    for(float s:{.28f,.4f}) {
        float x=s*w;
        a.rod(f,{x,height,-.23f*d},{x,height+1.09f+s,-.23f*d},.023f,alloy(rubber),5);
        a.lead(f,{x,height+.82f,-.23f*d},{-.22f*w,height+.35f,.22f},.47f,.022f,rubber);
    }
    if(market) {
        Frame panel=f.shift({0,height+1.43f,.18f}).yawed(f.z.z>0?.55f:-.55f).roll(plan==2?.149f:-.089f).pitch(-.16f);
        if(plan==1) {
            // A second-hand round sign, clamped onto the old market frame.
            a.rod(panel,{0,0,-.173f},{0,0,.142f},1.396f,alloy(steelBlue),18);
            a.disc(panel.shift({0,0,.151f}),1.281f,glass(cavity),18);
            a.arc(panel.shift({0,0,.161f}),1.229f,.059f,.461f,5.32f,glow(cyan,1.77f),26);
            for(float s:{-1.f,1.f}) {
                auto ear=panel.shift({1.541f*s,0,0});
                a.rod(ear,{-.41f*s,.417f,0},{0,.417f,0},.049f,alloy(steel),5);
                a.rod(ear,{0,.51f,0},{0,-.68f,0},.047f,alloy(brass),5);
                for(int j=0;j<3;++j) {
                    float y=.194f-.346f*j;
                    a.cone(ear,{0,y-.132f,0},{0,y+.133f,0},.149f,.208f,glass(j==1?rose:amber,.97f),8);
                }
            }
        } else {
            a.hull(panel.pitch(quarter),{0,0,0},{4.38f,.23f,2.68f},.34f,alloy(steelBlue));
            a.hull(panel.shift({0,0,.142f}).pitch(quarter),{0,0,0},{4.29f,.12f,2.53f},.32f,glass(cavity));
        }
        Frame b=panel.shift({0,0,.213f});
        jackal(a,b,1.075f,rose);
        if(plan!=1)for(float s:{-1.f,1.f}) {
            if(plan==2 && s<0) {
                a.line(b,{{-1.34f,.89f},{-1.91f,.127f},{-1.33f,-.82f}},.127f,glow(gold,1.63f));
                continue;
            }
            a.line(b,{{1.01f*s,1.117f},{1.79f*s,1.117f},{2.093f*s,.78f},{2.093f*s,-.78f},
                      {1.79f*s,-1.113f},{.55f*s,-1.113f}},.053f,glow(cyan,2.45f));
            for(int i=0;i<6;++i) a.plaque(b,{1.624f*s,.68f-i*.24f,.003f},i%2?.34f:.51f,.089f,glow(rose,1.81f));
        }
        a.lead(panel,{plan==1?-1.15f:-2.14f,.69f,0},{-1.73f,-1.69f,.42f},.59f,.029f,tar);
        a.spill(panel,{0,-.71f,.51f},rose,4.41f,3.68f);
    } else {
        Frame sign=face.shift({w*.21f,height+.59f,-.24f}).roll(.11f).pitch(-.16f);
        a.box(sign,{0,0,0},{1.48f,.74f,.21f},alloy(rubber));
        a.plaque(sign,{0,0,.114f},1.31f,.61f,glass(cavity));
        icon(a,sign.shift({-.32f,.039f,.12f}),room,.251f,c);
        a.number(sign.shift({.14f,-.19f,.12f}),room+1,.39f,glow(accent,1.74f));
        a.plaque(sign,{.54f,.01f,.12f},.039f,.47f,glow(c,1.5f));
    }
    a.spill(face,{0,height*.72f,.84f},c,5.15f,4.63f);
}

void kiln(Shop& a,const Frame& f,float r,int room,bool landmark,int plan) {
    C c=neon[room],accent=trim[room];
    float h=landmark?4.9f:a.n.range(2.14f,3.2f);
    a.hull(f,{0,.18f,0},{r*2.12f,.37f,r*2.12f},.31f,stone(slate));
    a.cone(f,{0,.34f,0},{0,h*.53f,0},r,r*.79f,alloy(steelBlue),16);
    a.cone(f,{0,h*.52f,0},{0,h,0},r*.81f,r*.71f,alloy(petrol),16);
    for(float t:{.13f,.47f,.55f,.79f,.96f}) {
        float rad=r*(1.08f-t*.293f);
        a.rod(f,{0,h*t-.091f,0},{0,h*t+.09f,0},rad,alloy(steel),16);
        if(t==.55f || t==.96f) a.rod(f,{0,h*t+.09f,0},{0,h*t+.142f,0},rad*.99f,glow(c,1.88f),16);
    }
    for(int i=0;i<12;++i) {
        Frame g=f.yawed(i*tau/12.f);
        a.rod(g,{0,.4f,r*.98f},{0,h*.9f,r*.72f},r*.046f,alloy(i%2?rubber:rust),5);
        Frame face=g.yawed(tau/24.f).shift({0,h*.675f,.781f*r}).pitch(-.044f);
        a.box(face,{0,0,0},{.27f*r,.171f*h,.07f},alloy(tar));
        a.plaque(face,{0,0,.039f},.147f*r,.134f*h,glow(c,i%4==1?.43f:2.92f));
        if(i%2==0) {
            a.rod(g,{0,.22f,r*1.08f},{0,h*.36f,r*1.08f},r*.09f,alloy(steel),6);
            a.rod(g,{0,h*.36f,r*1.08f},{0,h*.45f,r*.83f},r*.091f,alloy(steel),6);
        }
    }
    Frame mouth=f.shift({0,h+.017f,0}).pitch(-quarter);
    a.rod(mouth,{0,0,-.11f},{0,0,.12f},r*.61f,alloy(cavity),20);
    for(int j=0;j<3;++j) {
        a.arc(mouth.shift({0,0,.13f}),(.27f+.129f*j)*r,.049f*r,0,tau,glow(j==0?accent:c,2.1f),24);
    }
    if(plan==2) {
        for(int i=-2;i<=2;++i) {
            const float y=.189f*r*i;
            a.plaque(mouth,{0,y,.172f},(i%2?1.14f:.89f)*r,.092f*r,alloy(steel));
        }
    } else for(int j=0;j<9;++j) {
        Frame blade=mouth.roll(j*tau/9.f);
        a.bar(blade.shift({0,0,.163f}),{0,.07f*r},{(plan==1?-.18f:.18f)*r,.59f*r},r*.106f,alloy(steel));
    }
    if(landmark) {
        for(float s:{-1.f,1.f}) {
            Frame pipe=f.shift({.935f*r*s,0,-.736f*r}).roll(.034f*s);
            float height=h*(plan==1?1.149f:(s<0)==(plan==0)?1.23f:.82f);
            a.rod(pipe,{0,0,0},{0,height,0},.236f,alloy(steelBlue),9);
            for(int k=0;k<5;++k) {
                float y=height*(k+1)*.19f;
                a.rod(pipe,{0,y,0},{0,y+.125f,0},.278f,k==4?glow(c,2.27f):alloy(rust),9);
            }
        }
        if(plan==1) {
            // An elevated return header occupies the two rear flues only.
            const float z=-.736f*r;
            a.rod(f,{-.804f*r,1.13f*h,z},{.804f*r,1.13f*h,z},.178f,alloy(rust),8);
            for(int j=-2;j<=2;++j) {
                float x=j*.311f*r;
                a.rod(f,{x,1.13f*h,z},{x,1.13f*h+.308f,z},.094f,alloy(steel),6);
            }
        } else if(plan==2) {
            for(int j=0;j<8;++j) {
                Frame fin=f.yawed(j*tau/8.f);
                const float rise=j==3?.381f:j%2?.893f:.58f;
                a.cone(fin,{0,h-.471f,.831f*r},{0,h+rise,.997f*r},.153f,.064f,alloy(rust),5);
                a.rod(fin,{0,h+rise-.156f,.981f*r},{0,h+rise,.997f*r},.067f,glow(c,1.19f),5,false);
            }
        }
        Frame hood=f.shift({0,1.51f,r*.752f}).pitch(-.12f);
        a.rod(hood,{0,0,-.31f},{0,0,.37f},.91f,alloy(steel),16);
        a.rod(hood,{0,0,.37f},{0,0,.44f},.79f,alloy(tar),16);
        a.arc(hood.shift({0,0,.452f}),.686f,.059f,0,tau,glow(amber,3.27f),24);
        icon(a,hood.shift({0,0,.461f}),1,.49f,gold);
        a.lead(f,{-.93f*r,h*.819f,-.71f*r},{.93f*r,h*.73f,-.71f*r},1.85f,.043f,rubber);
        a.spill(hood,{0,0,.68f},amber,6.13f,5.39f);
    }
    a.spill(f,{r*.68f,h*.65f,r*.79f},c,landmark?6.75f:4.48f,4.35f);
}


// Pairs of coolant pipes disappear into a shallow inspection box. The
// shoulder is sometimes too narrow for it, so check both ends first.
void coolantFeed(Shop a,const Map& m,const Prop& p,int room) {
    Vec2 delta=m.rooms[room].center-p.center;
    Vec2 x{delta.x<0?-1.f:1.f,0},z{0,delta.z<0?-1.f:1.f};
    if(std::abs(delta.z)>std::abs(delta.x))std::swap(x,z);
    for(Vec2 v:{x,z,-z,-x}) {
        float extent=std::abs(dot(v,p.half));
        Vec2 end=p.center+v*(extent+1.76f);
        if(!m.walkable(end,.81f) || !m.walkable(p.center+v*(extent+.65f),.58f)
           || dist(end,m.rooms[room].center)<6.94f || dist(end,m.spawn)<2.f)continue;
        Frame f=Frame{lifted(p.center)}.yawed(-yaw(v)).pitch(-quarter).shift({extent,0,0});
        Frame lip=f.shift({1.76f,0,0});
        a.hull(lip.pitch(quarter),{0,.017f,0},{1.04f,.133f,1.05f},.134f,alloy(steelBlue));
        if(extent>1.f) {
            // The larger pump takes a closed pressure cap.
            a.rod(lip,{.065f,0,.075f},{.065f,0,.101f},.376f,alloy(tar),12);
            a.arc(lip.shift({.065f,0,.104f}),.274f,.059f,0,5.41f,alloy(rust),16);
            a.box(lip,{.065f,0,.113f},{.09f,.399f,.036f},alloy(zinc));
        } else {
            a.plaque(lip,{.043f,0,.086f},.672f,.889f,alloy(tar));
            a.vents(lip.shift({.076f,0,.09f}),.471f,.767f,6);
        }
        a.slash(lip.shift({-.404f,0,.087f}).roll(quarter),.689f,.112f,5,brass);
        scuffedEdge(a,lip.shift({.453f,0,.087f}).roll(quarter),.73f,7);
        for(float s:{-1.f,1.f}) {
            Frame pipe=f.shift({0,s*.199f,0});
            a.rod(pipe,{-.317f,0,.053f},{1.33f,0,.017f},.079f,alloy(s<0?rust:rubber),7,false);
            for(float t:{.047f,.224f,1.163f})
                a.rod(pipe,{t,0,.026f},{t+.081f,0,.026f},.105f,alloy(s<0?steel:rust),7);
        }
        a.box(f,{.74f,0,.046f},{.123f,.767f,.168f},alloy(zinc));
        return;
    }
}

// Self-supporting arc segments with small service seams. The tower pair can
// still be read in silhouette where most of the backplate is missing.
void reactor(Shop& a,const Frame& f,Vec2 p,bool ancient,int plan) {
    int room=ancient?4:0;
    float w=ancient?5.91f:3.97f,d=ancient?3.89f:2.91f;
    C c=ancient?scarlet:amber,aux=ancient?rose:cyan;
    a.hull(f,{0,.19f,0},{w,.43f,d},.38f,stone(slate));
    a.hull(f,{0,.47f,0},{w*.92f,.21f,d*.91f},.21f,alloy(steelBlue));
    // Keep the portal and shutter parallel to the camera. Step the two
    // feet in depth along the long axis of the rectangular footing.
    Frame visitor=towardsCamera(p);
    const float r=ancient?2.19f:1.43f;
    const float stagger=(f.z.z>.5f?1.f:-1.f)*(ancient?.56f:.317f);
    for(float s:{-1.f,1.f}) {
        float h=(ancient?5.66f:3.86f)*(plan==1?(s>0?1.087f:.687f):s>0?.81f:1.f);
        Frame leg=visitor.shift({r*1.053f*s,0,s*stagger}).roll(-.021f*s);
        leg.x=mul(leg.x,.793f);
        leg.z=mul(leg.z,.607f);
        a.hull(leg,{0,h*.5f,0},{.82f,h,1.41f},.16f,stone(steelBlue));
        a.hull(leg,{0,h*.59f,.09f},{.61f,h*.96f,1.44f},.11f,alloy(steel));
        a.box(leg,{0,h*.6f,.831f},{.46f,.78f*h,.057f},alloy(tar));
        a.box(leg,{s*.16f,h*.64f,.88f},{.062f,.59f*h,.044f},glow(aux,2.43f));
        for(int j=0;j<7;++j) {
            Frame light=leg.shift({-.056f*s,h*(.35f+.068f*j),.865f});
            a.plaque(light,{0,0,.003f},.178f,.1f,glow(c,j%3==0?1.87f:.29f));
        }
        a.hull(leg,{0,.83f,.11f},{.94f,1.64f,1.57f},.11f,stone(slate));
        a.slash(leg.shift({0,1.36f,.898f}),.66f,.123f,5,brass);
        a.vents(leg.shift({0,.81f,.898f}),.51f,.64f,8);
        a.rod(leg,{.09f,h*.88f,-.24f},{.13f,h+1.11f,-.24f},.051f,alloy(rubber),5);
        a.rod(leg,{.13f,h+1.09f,-.24f},{.13f,h+1.24f,-.24f},.063f,glow(c,3.42f),5);
        a.lead(leg,{0,h*.91f,.61f},{.365f*s,.84f,.72f},h*.34f,.036f,rubber);
        a.spill(leg,{0,1.71f,1.11f},aux,4.36f,3.41f);
        a.geo.tube(leg.at({0,r+1.01f,0}),visitor.at({s*r,r+1.01f,.23f}),.112f,.143f,alloy(rust),7);
    }
    const float turn=plan==1?-.318f:ancient?.09f:-.036f;
    Frame ring=visitor.shift({0,r+1.09f,.23f}).roll(turn).pitch(plan==2?-.211f:-.14f);
    for(int i=0;i<30;++i) {
        // The shutter runs in a separate slot below the two ends of the arch.
        if(!ancient && std::sin(i*tau/30.f+turn)<-.226f)continue;
        if(ancient && (i==5 || i==6 || i==13 || i==16))continue;
        if(plan==1 && i>=8 && i<=12)continue;
        Frame piece=ring.roll(i*tau/30.f);
        float width=.202f*r;
        a.box(piece,{r,0,0},{.196f*r,width,.41f},alloy(i%3?steelBlue:steel));
        a.box(piece,{r,0,.212f},{.124f*r,width*.92f,.03f},alloy(tar));
        a.box(piece,{r-.013f,0,.239f},{.079f*r,.91f*width,.031f},glow(c,i%7==1?.43f:3.54f));
        if(i%3==0) {
            a.box(piece,{1.109f*r,0,.14f},{.087f*r,.119f*r,.29f},alloy(steel));
            a.box(piece,{1.117f*r,0,.31f},{.021f*r,.095f*r,.059f},glow(gold,1.78f));
        }
        if(i%4!=1) a.arc(piece.shift({0,0,.27f}),r*.87f,.026f,-.1f,.201f,glow(c,1.52f),3);
        if(plan==2 && i>=2 && i<=13) {
            const float tip=r*(i%2?1.254f:1.417f);
            a.cone(piece,{1.03f*r,0,0},{tip,.127f,0},.097f,.036f,alloy(brass),5);
            a.rod(piece,{tip-.129f,.098f,0},{tip,.127f,0},.038f,glow(aux,1.23f),5,false);
        }
    }
    if(plan==1) {
        for(float offset:{-.079f,.079f})
            a.lead(ring,{.12f*r,r,offset},{-.94f*r,.337f*r,offset},.371f+offset,.024f,alloy(rust));
    }
    if(ancient) {
        // Invasive black vitreous root bundles breaking the cooling collar.
        for(int i=0;i<15;++i) {
            Frame root=ring.roll(float(i)*tau/15.f);
            V last{r*1.16f,0,0};
            float reach=a.n.range(.22f,.64f),wave=a.n.u()*tau;
            for(int j=0;j<6;++j) {
                float t=float(j+1)/6.f;
                V tip{r*(1.16f-reach*t),.23f*std::sin(t*8.f+wave),.51f*t};
                a.geo.tube(root.at(last),root.at(tip),.129f-.019f*j,.107f-.019f*j,alloy(tar),6,j==5);
                if(j==2) a.rod(root,last,tip,.104f,glow(rose,.66f),6);
                last=tip;
            }
        }
        a.arc(ring.shift({0,0,-.1f}),r*.48f,.106f,.54f,5.36f,glow(rose,1.94f),32);
        a.rod(ring,{0,0,-.36f},{0,0,.12f},.53f,alloy(tar),12);
        a.cone(ring,{0,0,.15f},{0,0,.61f},.32f,.049f,glow(rose,3.38f),9);
    } else {
        visitor.x=mul(visitor.x,.868f);
        visitor.z=mul(visitor.z,.771f);
        a.hull(visitor,{0,1.33f,.01f},{2.81f,2.07f,1.79f},.14f,alloy(petrol));
        a.vents(visitor.shift({0,1.21f,.918f}),2.36f,1.69f,17);
        a.box(visitor,{0,2.21f,.982f},{2.85f,.35f,.36f},alloy(tar));
        a.plaque(visitor,{0,2.17f,1.2f},2.49f,.054f,glow(cyan,2.61f));
        a.slash(visitor.shift({0,.82f,.965f}),2.31f,.14f,12,brass);
        eclipse(a,ring.shift({0,.19f,.29f}),.57f,cyan,frost);
        a.number(visitor.shift({-1.07f,1.09f,.971f}),0,.74f,glow(cyan,1.31f));
        a.number(visitor.shift({-.45f,1.09f,.971f}),room+1,.74f,glow(cyan,1.31f));
        a.lead(visitor,{-1.75f,3.39f,-.41f},{1.71f,2.8f,-.31f},.49f,.024f,tar);
    }
    a.spill(visitor,{0,2.33f,1.68f},c,7.41f,5.8f);
}

void overpass(Shop& a,const Frame& base,float span,float depth,float height,bool broken,int plan=0) {
    a.hull(base,{0,.22f,0},{span*.95f,.47f,depth},.17f,stone(slate));
    for(float s:{-1.f,1.f}) {
        Frame pier=base.shift({s*span*.27f,0,0});
        a.hull(pier,{0,.5f*height,0},{.91f,height,depth*.66f},.13f,stone(concrete));
        a.box(pier,{0,height*.52f,depth*.329f},{.69f,height*.79f,.11f},stone(slate));
        for(float s2:{-1.f,1.f}) {
            a.box(pier.roll(s2*.34f),{0,height*.71f,0},{.42f,height*.74f,depth*.44f},stone(slate));
            a.rod(pier,{.35f*s2,.23f,depth*.33f},{.35f*s2,height-.12f,depth*.33f},.04f,alloy(rust),5);
        }
        a.slash(pier.shift({0,1.06f,depth*.33f+.068f}),.67f,.187f,5,brass);
        a.hull(pier,{0,height-.36f,0},{1.74f,.46f,depth*.91f},.1f,stone(steelBlue));
    }
    Frame deck=base.shift({0,height,0}).roll(plan==1?.096f:broken?-.134f:-.023f);
    float width=span+1.31f;
    a.hull(deck,{0,0,0},{width,.45f,depth+.31f},.11f,stone(concrete));
    a.box(deck,{0,.226f,0},{width-.11f,.061f,depth+.07f},Mat(groundInk(Tile::Asphalt),0,Surface::Asphalt));
    for(float s:{-1.f,1.f}) {
        Frame sideWall=deck.shift({0,.15f,(depth*.5f+.12f)*s});
        a.box(sideWall,{0,0,0},{width,.41f,.16f},alloy(steelBlue));
        a.box(sideWall,{0,.21f,0},{width-.08f,.053f,.14f},alloy(zinc));
        a.box(sideWall,{0,-.36f,0},{width-.17f,.21f,.24f},stone(slate));
        a.box(sideWall,{0,-.26f,.131f*s},{width-.34f,.04f,.052f},glow(cyan,1.61f));
        for(int i=0;i<8;++i) {
            float x=(i-3.5f)*width/8.f;
            Frame g=sideWall.shift({x,.21f,0});
            a.rod(g,{0,0,0},{0,.39f,0},.023f,alloy(steel),4);
            if(i<6 || !broken)a.rod(g,{0,.39f,0},{width/8.f,.39f,0},.026f,alloy(steel),4);
            a.box(g,{0,-.17f,s*.09f},{.19f,.093f,.032f},i%2?glow(amber,1.57f):alloy(brass));
        }
    }
    for(float x=-width*.39f;x<width*.41f;x+=1.19f)
        a.box(deck,{x,.268f,0},{.82f,.014f,.096f},stone(brass));
    if(plan==1) {
        // A derailed carriage, still wedged between the two parapets.
        const Frame car=deck.shift({-.129f*span,.34f,0}).yawed(.068f).roll(-.038f);
        const float len=.638f*span;
        a.hull(car,{0,.486f,0},{len,1.034f,1.294f},.19f,alloy(petrol));
        a.hull(car,{0,1.047f,0},{len+.11f,.143f,1.361f},.162f,alloy(steel));
        a.vents(car.shift({-.173f*len,1.124f,0}).pitch(-quarter),.44f*len,.971f,9,true);
        for(int j=-2;j<=2;++j) {
            auto window=car.shift({j*.162f*len,.662f,.657f});
            a.plaque(window,{0,0,0},.139f*len,.487f,glass(j==1?amber:cavity,j==1?.749f:0.f));
            a.plaque(window,{0,-.32f,0},.155f*len,.08f,alloy(brass));
        }
    } else if(plan==2) {
        // A torn overhead busbar and three crooked hanging insulators.
        for(float x:{-.364f*span,.19f*span})
            a.rod(deck,{x,.196f,-.639f},{x,2.11f,-.639f},.076f,alloy(rust),6);
        a.rod(deck,{-.416f*span,1.749f,-.639f},{.26f*span,1.984f,-.639f},.084f,alloy(steel),6);
        for(int j=-1;j<=1;++j) {
            float x=j*.24f*span-.07f*span,y=1.87f+.08f*j;
            a.rod(deck,{x,y,-.639f},{x+.046f,y-.52f,-.639f},.037f,alloy(brass),5);
            a.rod(deck,{x+.046f,y-.456f,-.639f},{x+.046f,y-.629f,-.639f},.122f,glass(cyan,j==1?.073f:.889f),7);
        }
    }
    if(broken) for(int i=0;i<8;++i) {
        float z=a.n.range(-.44f,.44f)*depth;
        a.rod(deck,{width*.49f,-.11f,z},{width*.59f,a.n.range(-.81f,.32f),z+.16f},.026f,alloy(rust),4);
    }
    for(int i=0;i<3;++i) {
        float z=depth*.52f+.12f*i;
        a.lead(deck,{-span*.39f,-.28f,z},{span*.47f,-.33f,z},height*(.11f+.037f*i),.019f+.009f*i,tar,13);
    }
    Frame sign=deck.shift({-.41f,-.51f,depth*.5f+.34f}).roll(.23f).pitch(-.16f);
    a.box(sign,{0,0,0},{2.55f,.87f,.19f},alloy(petrol));
    a.plaque(sign,{0,0,.104f},2.38f,.72f,glass(tar));
    a.number(sign.shift({-.95f,-.23f,.11f}),0,.49f,glow(cyan,2.09f));
    a.number(sign.shift({-.57f,-.23f,.11f}),4,.49f,glow(cyan,2.09f));
    a.plaque(sign,{-.09f,0,.11f},.047f,.56f,glow(frost,1.36f));
    icon(a,sign.shift({.61f,0,.11f}),3,.31f,amber);
    a.spill(sign,{0,-.49f,.61f},cyan,5.76f,4.69f);
}


// Tie each sign to a surviving side-street feed. Walk outwards in screen space
// so the leads frame the fight instead of crossing the centre of the arena.
void feedLine(Shop& a,const Map& m,const Terrain& terrain,Vec2 pos,V top,float s,int room) {
    Frame sign=towardsCamera(pos);
    V landingPoint{};
    bool found=false;
    for(float offset:{-.31f,1.64f,-1.71f}) {
        for(float t=2.93f;t<7.03f;t+=.39f) {
            V p=sign.at({s*t,0,offset});
            int x=int(std::floor(p.x)),z=int(std::floor(p.z));
            if(terrain.d(x,z)<1.4f || terrain.d(x,z)>2.41f) continue;
            if(m.tile(x,z)!=Tile::Ruin)continue;
            landingPoint={p.x,terrain.height(x,z)-.22f,p.z};
            found=true;break;
        }
        if(found)break;
    }
    if(found) {
        Frame pole=towardsCamera({landingPoint.x,landingPoint.z},landingPoint.y).roll(.091f*s);
        float h=a.n.range(4.61f,5.7f);
        a.hull(pole,{0,.59f,0},{.51f,1.26f,.51f},.081f,stone(steelBlue));
        a.cone(pole,{0,.71f,0},{0,h+.19f,0},.111f,.057f,alloy(steelBlue),8);
        a.box(pole,{0,h,0},{1.47f,.092f,.15f},alloy(steel));
        for(int j=0;j<3;++j) {
            float x=(j-1)*.59f;
            a.rod(pole,{x,h,0},{x,h+.26f,0},.066f,alloy(cavity),6);
            for(float u:{.07f,.14f,.21f})
                a.rod(pole,{x,h+u,0},{x,h+u+.029f,0},.087f,alloy(steelBlue),6);
            V start=pole.at({x,h+.24f,0}),end=add(top,{.081f*j,-.087f*j,.039f});
            a.lead(Frame{},start,end,1.29f+.31f*j,j==0?.026f:.018f,tar,16);
            if(j==1) {
                for(int k=0;k<3;++k) {
                    float t=k*.09f+.21f;
                    V knot=lerp3(start,end,t);
                    knot.y-=4.f*t*(1.f-t)*1.6f;
                    auto strip=Frame{knot};
                    a.rod(strip,{0,0,0},{.017f,-.14f,0},.017f,rubber,4);
                    a.rod(strip,{.017f,-.14f,0},{.025f,-.23f,0},.032f,k==0?alloy(rust):glow(gold,.89f),6);
                }
            }
        }
    }
    Frame f=sign.shift({s*.73f,.084f,-.12f});
    spillScrap(a,f,.58f,.46f,19);
    Frame stand=f.shift({0,.31f,.18f}).yawed(s*.35f);
    a.hull(stand,{0,.04f,0},{.49f,.74f,.45f},.064f,alloy(steelBlue));
    a.vents(stand.shift({0,.12f,.233f}),.29f,.25f,4);
    a.lead(stand,{0,.32f,.16f},{-.64f*s,.81f,.26f},.54f,.019f,tar,8);
    a.lead(stand,{.04f,.37f,.17f},{-.55f*s,.79f,.24f},.56f,.013f,alloy(oxblood),8);
    a.rod(stand,{0,.44f,0},{0,1.13f,0},.021f,alloy(steel),5);
    a.box(stand,{0,.4f,0},{.42f,.067f,.39f},alloy(steel));
    a.plaque(stand,{0,-.11f,.228f},.16f,.049f,glow(trim[room],1.24f));
}

void crystalBed(Shop& a,const Frame& f) {
    for(int i=0;i<11;++i) {
        float h=a.n.range(.74f,2.21f),r=a.n.range(.072f,.181f);
        Frame shardFrame=f.shift({a.n.range(-.91f,.89f),0,a.n.range(-.51f,.49f)})
            .yawed(i*tau/11.f).roll(a.n.range(.13f,.51f));
        V p{0,.17f,0},joint{-.15f,h*.71f,.07f},tip{-.34f,h,.12f};
        a.cone(shardFrame,p,joint,r,r*.681f,alloy(ink(0x271c28)),5);
        a.cone(shardFrame,joint,tip,r*.681f,.001f,alloy(ink(0x48303e)),5);
        a.rod(shardFrame,{-.15f,h*.69f,.08f},{-.19f,h*.735f,.088f},r*.73f,glow(rose,.77f),6);
        a.rod(shardFrame,{-r*.91f,.48f,.071f},{-.15f-r*.5f,h*.68f,.08f},.011f,glow(rose,.52f),4,false);
    }
}


#include "landmarks.inl"

void Builder::props() {
    salvagers::Corners corners;
    for(size_t index=0;index<m.props.size();++index) {
        const auto& p=m.props[index];
        int room=p.room>=0?p.room:nearestRoom(m,p.center);
        Shop a=at(p.center,p.seed);
        Frame base=Frame{lifted(p.center)}.yawed(p.half.z>p.half.x?quarter:0);
        float w=2*std::max(p.half.x,p.half.z),d=2*std::min(p.half.x,p.half.z);
        Vec2 delta=p.center-m.rooms[room].center;
        bool anchor=index<RoomCount && p.room==int(index);
        const int corner=anchor?-1:corners.plan(m,p);
        if(!anchor && salvagers::camp(a,m,p,base,w,d,corner))continue;
        if(corner>=0) {
            salvagers::buggy(a,base,corner==2);
            continue;
        }
        const int plan=anchor?worksPlan(m,room):int(Noise::hash(p.seed)%3u);
        switch(p.kind) {
        case PropKind::Tower: reactor(a,base,p.center,room==4,plan); break;
        case PropKind::Overpass: overpass(a,base,w,d,2.99f,true,plan);break;
        case PropKind::Kiosk: kiosk(a,base,w,d,room,anchor,plan);break;
        case PropKind::Vehicle: wreck(a,base,w,d,room);break;
        case PropKind::Sign: {
            float s=delta.x<delta.z?-1.f:1.f;
            V connector=signal(a,base,p.center,room,s);
            feedLine(a,m,terrain,p.center,connector,s,room);
            roadsideSalvage(a,m,p.center,room,s);
            break;
        }
        case PropKind::Rubble: rubble(a,base,w,d,room);break;
        case PropKind::Rock:
            rockGarden(a,base,w,d,room);
            if(room==4)crystalBed(a,base);
            break;
        case PropKind::Pylon:
            kiln(a,base,std::min(w,d)*.411f,room,anchor,plan);
            if((room==1 && !anchor) || p.room<0)coolantFeed(a,m,p,room);
            break;
        }
    }
}


// Small roof installations share the space and triangle budget of the old
// air handlers. Use no extra lamps or random draws for these variations.
void roofPlant(Shop& a,const Frame& f,float w,float d,float top) {
    const unsigned kind=Noise::hash(a.n.state)&3U;
    const float unit=std::min(w,d);
    if(kind==0) {
        a.hull(f,{0,.5f*top,0},{w*.53f,top,d*.52f},.14f,alloy(steelBlue));
        a.vents(f.shift({0,top*.57f,.263f*d}),w*.36f,top*.47f,5);
        a.fan(f.shift({0,top,0}).pitch(-quarter),unit*.19f);
    } else if(kind==1) {
        // A tilted solar rack. One whole panel has been pried out and a
        // corner of the next is burnt away, exposing the support rails.
        float x=.296f*w,y=.239f*d;
        Frame rack=f.shift({.036f*w,.46f+y*.34f,.055f*d}).pitch(-quarter+.37f);
        for(float s:{-1.f,1.f}) {
            a.rod(f,{s*x*.66f,0,0},{s*x*.66f,.46f+y*.34f,.055f*d},.049f,alloy(rust),5);
            a.box(rack,{0,s*y*.69f,-.025f},{2.08f*x,.067f,.063f},alloy(zinc));
        }
        for(int i=-1;i<=1;++i) {
            Frame panel=rack.shift({.67f*x*i,0,.044f});
            if(i==1) {
                a.lead(panel,{-.32f*x,.69f*y,0},{.21f*x,-.69f*y,0},.15f,.018f,tar,5);
                continue;
            }
            a.box(panel,{0,0,0},{.644f*x,2*y,.079f},alloy(steel));
            for(int j=0;j<6;++j) {
                float v=y*(j-2.5f)*.319f;
                for(float s:{-1.f,1.f}) {
                    C tone=i==0 && j<2 && s>0?tar:ink(0x26395b);
                    a.plaque(panel,{.151f*x*s,v,.042f},.281f*x,.297f*y,glass(tone));
                }
            }
        }
    } else if(kind==2) {
        // A hand-strapped rain cistern on two saddles. Faded enamel breaks
        // up the blue-grey roofline without adding another glowing sign.
        float r=.158f*unit,l=.303f*w,h=r+.16f;
        Frame tank=f.shift({.041f*w,0,.06f*d});
        a.rod(tank,{-l,h,0},{l,h,0},r,alloy(ink(0x92503a)),12);
        for(float s:{-1.f,1.f}) {
            float x=s*.71f*l;
            a.box(tank,{x,.113f,0},{.187f,.245f,1.67f*r},alloy(steelBlue));
            a.rod(tank,{x-.061f,h,0},{x+.061f,h,0},1.037f*r,alloy(zinc),12,false);
        }
        a.rod(tank,{l,h,0},{l+.078f,h,0},r*.71f,alloy(steelBlue),10);
        a.rod(tank,{l+.073f,h,0},{l+.16f,h,0},r*.21f,alloy(brass),6);
        a.rod(tank,{0,h+.92f*r,0},{0,h+r+.082f,0},r*.37f,alloy(steel),8);
    } else {
        // A broken receiver with a torn petal and its feed still in place.
        float r=.241f*unit;
        float h=.32f+r*.78f;
        a.rod(f,{0,0,0},{0,h,0},.088f,alloy(rust),6);
        Frame dish=f.shift({0,h,0}).yawed(.47f).pitch(-.88f);
        auto petal=[&](float theta,float width,float z) {
            return dish.at({r*std::cos(theta)*width,r*std::sin(theta)*width,r*z});
        };
        for(int j=0;j<14;++j) {
            float b=tau*j/14.f,e=tau*(j+1)/14.f;
            float edge=j==3?.54f:1.f;
            V p=petal(b,.51f,.074f),q=petal(e,.51f,.074f);
            a.geo.tri(dish.origin,p,q,alloy(steel));
            a.geo.quad(p,petal(b,edge,.31f*edge),petal(e,1,.31f),q,alloy(j%4?zinc:steel));
            if(j%5==0)a.geo.tube(petal(b,.98f,.31f),dish.at({0,0,.69f*r}),.019f,.019f,alloy(steelBlue),4,false);
        }
        a.rod(dish,{0,0,.57f*r},{0,0,.79f*r},.142f*r,alloy(rust),7);
    }
}

// Desert-side industrial superstructure. Heavy fins, setback penthouses,
// running lights, conduit bundles and punched-out mechanical apertures give
// street-level blocks a different scale from the roadside player-height props.
void tenement(Shop& a,const Frame& f,float w,float d,float height,int room) {
    const C colors[]={steelBlue,slate,petrol,ink(0x40464d),ink(0x403c42)};
    C c=colors[a.n.index(5)],light=a.n.rolls(.62f)?neon[room]:trim[room];
    float service=height*.31f;
    a.hull(f,{0,height*.5f-.31f,0},{w,height+.51f,d},.23f,stone(c));
    a.hull(f,{0,service,0},{w+.19f,.21f,d+.16f},.17f,alloy(steelBlue));
    a.hull(f,{0,height,0},{w+.11f,.29f,d+.12f},.15f,alloy(steel));
    a.hull(f,{0,height+.144f,0},{w-.24f,.031f,d-.27f},.11f,alloy(steelBlue));
    for(int sideIndex=0;sideIndex<2;++sideIndex) {
        Frame wall=f.yawed(quarter*sideIndex);
        float width=sideIndex?d:w,depth=sideIndex?w:d;
        wall=wall.shift({0,0,depth*.5f});
        int bays=std::max(2,int(width/.92f));
        float step=(width-.36f)/bays;
        float start=service+.43f;
        for(int b=0;b<bays;++b) {
            float x=(float(b)+.5f)*step-(width-.36f)*.5f;
            Frame unit=wall.shift({x,0,0});
            if((b+sideIndex)%4==0) {
                a.box(unit,{0,.5f*height,.047f},{.71f*step,height+.03f,.26f},stone(tint(c,.81f)));
                for(int j=0;j<3;++j) {
                    float k=(j-1)*step*.182f;
                    a.box(unit,{k,.53f*height,.21f},{.057f,height*.89f,.064f},alloy(j==1?rust:steel));
                }
                a.box(unit,{0,height*.76f,.247f},{step*.71f,.17f,.12f},alloy(steelBlue));
                continue;
            }
            a.box(unit,{0,.51f*service,.07f},{step*.91f,service*.85f,.15f},stone(tint(c,1.18f)));
            a.vents(unit.shift({0,service*.76f,.151f}),step*.72f,.31f,4);
            for(float y=start;y<height-.45f;y+=1.17f) {
                a.plaque(unit,{0,y,.012f},step*.96f,.85f,alloy(tar));
                for(int j=0;j<3;++j) {
                    float k=(j-1)*step*.297f;
                    C hue=a.n.rolls(.76f)?light:amber;
                    Mat m=a.n.rolls(.122f)?glass(hue,a.n.range(.24f,1.61f)):glass(a.n.rolls(.36f)?steelBlue:vitrified);
                    a.plaque(unit,{k,y,.018f},step*.255f,.69f,m);
                }
                // A run of adjacent windows shares a single continuous sill.
                // Stop at the next service column, keeping the exposed ends.
                if(b==0 || (b+sideIndex)%4==1) {
                    const int run=std::min(bays-b,4-(b+sideIndex)%4);
                    a.box(unit,{.5f*(run-1)*step,y-.44f,.062f},{step*run,.09f,.147f},alloy(steelBlue));
                }
                if(a.n.rolls(.14f)) a.plaque(unit,{0,y+.27f,.028f},step*.87f,.044f,glow(amber,.83f));
            }
        }
        Frame anchor=wall.shift({-width*.33f,height*.53f,.19f});
        if(height>3.f && sideIndex==0 && a.n.rolls(.57f)) {
            float h=std::min(3.2f,height*.58f);
            a.box(anchor,{0,0,.023f},{.89f,h,.27f},alloy(steelBlue));
            a.plaque(anchor,{0,0,.163f},.77f,h-.19f,glass(cavity));
            a.plaque(anchor,{-.34f,0,.17f},.036f,h-.24f,glow(light,1.48f));
            icon(a,anchor.shift({.016f,h*.24f,.17f}),room,.256f,light);
            a.number(anchor.shift({-.114f,-h*.24f,.17f}),1+room,.46f,glow(light,1.42f));
            a.lead(anchor,{-.31f,h*.48f,.11f},{-.97f,-.27f*h,-.06f},.67f,.022f,rubber);
        }
        a.rod(wall,{width*.39f,0,.11f},{width*.39f,height+.47f,.11f},.074f,alloy(rust),6);
        a.box(wall,{.013f,height*.98f,.143f},{width*.47f,.049f,.08f},glow(light,.71f));
    }
    float top=a.n.range(.37f,.94f);
    Frame upper=f.shift({-.19f*w,height+.15f,-.14f*d});
    roofPlant(a,upper,w,d,top);
    for(int i=0;i<3;++i) {
        float x=a.n.range(.15f,.39f)*w,z=a.n.range(-.44f,.38f)*d;
        float length=a.n.range(.56f,2.26f);
        a.rod(f,{x,height,z},{x,height+length,z},.027f,alloy(steelBlue),4);
        if(i==0) a.rod(f,{x,height+length,z},{x,height+length+.093f,z},.047f,glow(scarlet,1.16f),5);
        if(i==2) a.lead(f,{x,height+length*.77f,z},{-.41f*w,height-.48f,.49f*d},.7f,.018f,tar);
    }
    if(a.n.rolls(.32f)) a.spill(f,{0,.6f*height,d*.62f},light,4.32f,2.46f);
}

void Builder::buildings() {
    // Sparse, jittered blocks on unplayable land. A layout-independent upper
    // bound avoids filling the map's unused half with off-camera geometry.
    std::vector<V> poles;
    for(int z=-5;z<MapSize+6;z+=5) for(int x=-5;x<MapSize+6;x+=5) {
        Vec2 p{x+.5f,z+.5f};
        Shop a=at(p,428173U+std::uint32_t(Terrain::index(x,z)));
        const float clearance=terrain.d(x,z);
        if(clearance<2.37f || clearance>9.95f || a.n.rolls(.17f)) continue;
        float w=std::min(clearance*1.21f,a.n.range(2.75f,4.28f));
        float d=std::min(clearance*1.13f,a.n.range(2.19f,4.18f));
        float h=headroom(m,p,std::max(w,d)*.61f);
        float ground=terrain.height(x,z);
        Frame f{lifted(p,ground*.61f-.13f)};
        int room=nearestRoom(m,p);
        if(h-ground>1.84f) {
            float rising=std::min(h-ground,a.n.range(3.91f,9.73f));
            if(a.n.rolls(.13f) && w>3.2f && rising>3.6f)
                overpass(a,f,w,d*.71f,std::min(4.1f,rising),true);
            else tenement(a,f,w,d,rising,room);
            poles.push_back(f.at({w*.38f,rising*.84f,d*.52f}));
        } else if(clearance<5.31f) {
            // A sheared slab, close to the camera, with only its lower deck left.
            Frame g=f.yawed(a.n.range(-.31f,.42f)).roll(a.n.range(-.17f,.19f));
            a.hull(g,{0,.078f,0},{w,.93f,d*.79f},.19f,stone(steelBlue));
            a.box(g,{0,.58f,0},{w*.91f,.15f,d*.74f},stone(slate));
            a.box(g,{0,.668f,.29f*d},{.82f*w,.037f,.083f},alloy(brass));
            for(int i=0;i<5;++i) {
                float offset=a.n.range(-.41f,.42f)*w;
                a.rod(g,{offset,.56f,-.32f*d},{offset+.13f,a.n.range(.89f,1.32f),-.27f*d},.025f,alloy(rust),5);
            }
            a.vents(g.shift({w*.19f,.677f,-d*.071f}).pitch(-quarter),.68f,.97f,8);
            if(a.n.rolls(.33f)) serviceBox(a,g.shift({-w*.29f,.61f,.03f}),neon[room]);
        }
    }
    for(size_t i=1;i<poles.size();++i) {
        V p=poles[i-1],q=poles[i];
        if(Vector3Distance(p,q)>10.55f)continue;
        bool open=true;
        for(int j=1;j<9;++j) {
            V s=lerp3(p,q,j*.1f);
            if(isFloor(surface(m,{s.x,s.z}))) { open=false; break; }
        }
        if(!open) continue;
        Shop a=at({p.x,p.z},6037U+std::uint32_t(i));
        a.lead(Frame{},p,q,.91f,.028f,tar,11);
        a.lead(Frame{},add(p,{.13f,.19f,0}),add(q,{0,-.14f,.19f}),1.27f,.018f,rubber,12);
    }
}

#include "landscapes.inl"
} // namespace

void buildDistrict(const Map& map,std::vector<DistrictChunk>& chunks,std::vector<Light>& lights) {
    lights.clear();
    Builder world(map,lights);
    if (const Theme theme=themeFor(map.seed); theme!=Theme::Salt) {
        landscape::build(world,theme);
    } else {
        world.terrainPass();
        world.markings();
        world.props();
        world.buildings();
    }
    utilities::connect(world,themeFor(map.seed));
    world.release(chunks);
}
float roadVertexHeight(const Map& map,Vec2 p) { return roadPoint(map,p).v.y; }

std::vector<Vector3> districtVents(const Map& map) {
    std::vector<Vector3> result;
    result.reserve(RoomCount*2+map.props.size());
    for(int room=0;room<RoomCount;++room) for(float s:{-1.f,1.f})
        result.push_back(streetVent(map,room,s).at({0,0,.061f}));
    // The other districts use the ten deck vents. Their tall
    // structures do not have the Kilns' stack openings.
    if(themeFor(map.seed)!=Theme::Salt)return result;
    for(size_t index=0;index<map.props.size();++index) {
        const auto& p=map.props[index];
        if(p.kind!=PropKind::Pylon)continue;
        Noise n{Noise::hash(map.seed^p.seed)};
        const bool anchor=index<RoomCount && p.room==int(index);
        result.push_back(lifted(p.center,(anchor?4.9f:n.range(2.14f,3.2f))+.21f));
    }
    return result;
}

void drawDistrictAir(Geo& additive,const std::vector<Vector3>& vents,V cameraTarget,V viewAxis,float seconds) {
    const V right=Vector3Normalize(Vector3CrossProduct({0,1,0},viewAxis));
    const V up=Vector3Normalize(Vector3CrossProduct(viewAxis,right));
    for(const V source:vents) {
        const float d2=Vector3DistanceSqr(source,cameraTarget);
        if(d2>22.f*22.f)continue;
        const float proximity=std::clamp((484.f-d2)/195.f,0.f,1.f);
        bool hot=source.y>1.5f;
        C tintColor=hot?ink(0xffb27a):ink(0xbad9ef);
        float phase=source.x*.39f-source.z*.61f;
        // Advect independent puffs. Every puff fades to zero at both ends of
        // its lifetime, including during a time jump or network correction.
        for(int i=0;i<9;++i) {
            float t=seconds*(hot?.39f:.48f)+phase+i*(1.f/9.f);
            float u=t-std::floor(t);
            float birth=seconds-u/(hot?.39f:.48f);
            float pulse=.15f+.85f*std::max(0.f,std::sin(birth*1.39f+phase));
            float curl=seconds*1.59f+phase+i*2.39f;
            V p=add(source,{.62f*u*u+.19f*u*std::sin(curl),u*(hot?2.89f:1.81f),
                              -.29f*u*u+.19f*u*std::cos(curl)});
            float r=(hot?.18f:.107f)+.68f*u;
            V x=mul(right,r*(1.01f+.24f*std::sin(curl)));
            V y=mul(up,r*(.84f+.18f*std::cos(curl)));
            float strength=proximity*pulse*(hot?.156f:.099f)*std::sin(quarter*2*u);
            Mat core{tintColor,strength,Surface::Unlit},faded{tintColor,0,Surface::Unlit};
            core.color.a=131; faded.color.a=0;
            V prev=add(p,x);
            for(int j=1;j<=11;++j) {
                float angle=j*tau/11;
                V offset=add(mul(x,std::cos(angle)),mul(y,std::sin(angle)));
                V next=add(p,mul(offset,1.f+.14f*std::sin(3*angle+curl)*std::sin(angle)));
                additive.tri(p,prev,next,core,faded,faded);
                prev=next;
            }
        }
    }
}
} // namespace ml
