#include "aftermath.hpp"
#include "district.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

namespace ml {
namespace {
using V = Vector3;
using U = std::uint32_t;
constexpr V Up{0,1,0};
constexpr float Tau=2*PI;
constexpr int ScarLimit=32, PartLimit=84;

float sat(float v) { return std::clamp(v,0.f,1.f); }
float smooth(float v) { const float x=sat(v); return x*x*(3-2*x); }
float square(float x) { return x*x; }
Vec2 side(Vec2 v) { return {-v.z,v.x}; }
V lift(Vec2 v,float y) { return {v.x,y,v.z}; }
bool finite(Vec2 v) { return std::isfinite(v.x)&&std::isfinite(v.z); }
Color tint(Color c,float alpha) {
    c.a=static_cast<unsigned char>(255*sat(alpha)+.5f);
    return c;
}
U mixBits(U v) {
    v^=v>>16; v*=0x7feb352du; v^=v>>15;
    v*=0x846ca68bu; return v^(v>>16);
}
struct Random {
    U state;
    U bits() { return mixBits(state+=0x9e3779b9u); }
    float unit() { return float(bits()>>8)/16777216.f; }
    float range(float a,float b) { return a+(b-a)*unit(); }
    float sign() { return (bits()&1u) ? 1.f : -1.f; }
};

constexpr Color Ash{11,9,15,255}, Ink{15,10,20,255}, Wine{75,12,19,255};
constexpr Color Oxide{86,26,16,255}, Tallow{255,134,43,255};
Color plasma(Element e) {
    if(e==Element::Arc) return {90,201,255,255};
    if(e==Element::Corruption) return {202,62,217,255};
    return {255,91,18,255};
}
Color shell(EnemyKind kind) {
    switch(kind) {
        case EnemyKind::Hound: return {134,121,107,255};
        case EnemyKind::Spitter: return {129,122,43,255};
        case EnemyKind::Brute: return {68,96,102,255};
        case EnemyKind::Elite: return {167,94,41,255};
        default: return {99,66,87,255};
    }
}

// Sample the very same triangles as the road pass. Compute a sediment vertex
// only on first contact. Cache lifetime is one district, independent of FPS.
struct Pavement {
    static constexpr int S=RoadSubdivisions, Width=MapSize*S+1;
    std::array<float,Width*Width> heights{};
    Pavement() { heights.fill(-1.f); }
    float node(const Map& map,int x,int z) {
        float& h=heights[z*Width+x];
        if(h<0) h=roadVertexHeight(map,{float(x)/S,float(z)/S});
        return h;
    }
    float at(const Map& map,Vec2 point) {
        const float u=std::clamp(point.x*S,0.f,float(Width-1));
        const float v=std::clamp(point.z*S,0.f,float(Width-1));
        const int x=std::min(int(u),Width-2), z=std::min(int(v),Width-2);
        const float dx=u-x,dz=v-z;
        const float a=node(map,x,z), b=node(map,x+1,z+1);
        if(dx>=dz) return (1-dx)*a+(dx-dz)*node(map,x+1,z)+dz*b;
        return (1-dz)*a+(dz-dx)*node(map,x,z+1)+dx*b;
    }
    V point(const Map& map,Vec2 p,float bias) { return lift(p,at(map,p)+bias); }
};

struct Coal {
    V position{};
    float size{},delay{},duration{},phase{};
};

struct Scar {
    Geo ink,hot;
    std::array<Coal,7> coals{};
    Vec2 center{};
    Element element{};
    float age{},life{},heat{};
    int count{};
    bool minor{};

    bool alive() const { return age<life; }
    void begin(Vec2 p,Element e,float duration,float glow,bool small) {
        center=p; element=e;
        age=0; life=duration; heat=glow; count=0; minor=small;
        ink.clear(); hot.clear();
    }
};

// Bake the raised ink once. The pass has no depth writes, so a soft edge
// can blend over an earlier mark without z-fighting or painting on actors.
struct Painter {
    Scar& scar;
    Pavement& road;
    const Map& map;
    Random& rng;
    V floor(Vec2 p,float offset=.017f) { return road.point(map,p,offset); }

    Vec2 stopAtEdge(Vec2 start,Vec2 end,float margin=.027f) const {
        if(map.clearSegment(start,end,margin)) return end;
        Vec2 lo=start,hi=end;
        for(int i=0;i<7;++i) {
            const Vec2 mid=(lo+hi)*.5f;
            if(map.clearSegment(start,mid,margin)) lo=mid;
            else hi=mid;
        }
        return lo;
    }

    void coal(Vec2 p,float size) {
        if(scar.count>=int(scar.coals.size()) || !map.walkable(p,size*5.f)) return;
        auto& ember=scar.coals[scar.count++];
        ember.position=floor(p,.036f);
        ember.size=size;
        ember.delay=rng.range(.06f,.46f);
        ember.duration=scar.heat*rng.range(.53f,1.34f);
        ember.phase=rng.range(0,Tau);
    }

    void wash(Vec2 axis,float longRadius,float shortRadius,Color stain,float density) {
        // Uneven lobes and varying porosity keep spilled fluid directional.
        // Azimuths are monotone. The vertices move only during construction.
        constexpr int Sectors=18;
        std::array<Vec2,Sectors> spoke{};
        std::array<float,Sectors> pore{};
        const Vec2 pivot=scar.center;
        const float wobble=rng.range(0,Tau);
        for(int i=0;i<Sectors;++i) {
            const float a=Tau*(i+rng.range(-.29f,.29f))/Sectors;
            const float ripples=1.f+.14f*std::sin(3*a+wobble)+.08f*std::sin(5*a-.8f*wobble);
            const Vec2 d=axis*(longRadius*std::cos(a))+side(axis)*(shortRadius*std::sin(a));
            const Vec2 v=d*(ripples*rng.range(.77f,1.19f));
            spoke[i]=stopAtEdge(pivot,pivot+v)-pivot;
            pore[i]=rng.range(.66f,1.f);
        }
        const int rings=std::clamp(int(longRadius*3.5f)+1,2,6);
        std::array<V,Sectors> last{};
        std::array<Mat,Sectors> lastMat{};
        const V center=floor(pivot);
        const Mat peak(tint(stain,density),.10f);
        for(int ring=1;ring<=rings;++ring) {
            std::array<V,Sectors> here{};
            std::array<Mat,Sectors> color{};
            const float t=float(ring)/rings;
            for(int i=0;i<Sectors;++i) {
                here[i]=floor(pivot+spoke[i]*t);
                const float edge=1-smooth((t-.35f)*1.54f);
                color[i]=Mat(tint(ring==rings ? Ash : stain,density*edge*pore[i]),.10f);
            }
            for(int i=0;i<Sectors;++i) {
                const int j=(i+1)%Sectors;
                if(!map.clearSegment(pivot+spoke[i]*t,pivot+spoke[j]*t,.006f)) continue;
                if(ring==1) scar.ink.tri(center,here[j],here[i],peak,color[j],color[i]);
                else scar.ink.quad(last[i],last[j],here[j],here[i],lastMat[i],lastMat[j],color[j],color[i]);
            }
            last=here;
            lastMat=color;
        }
    }

    // Small asymmetric beads and drag tails. Most are matte. A few catch a
    // cold broken meniscus highlight, much dimmer than a loot or hazard cue.
    void bead(Vec2 o,Vec2 axis,float extent,float width,Color hue,float strength,bool wet) {
        if(!map.clearSegment(scar.center,o,.025f) || !map.walkable(o,extent+.01f)) return;
        const Vec2 l=axis*extent, b=side(axis)*width;
        const V c=floor(o,.022f);
        const Mat middle(tint(hue,strength),.10f);
        const Mat rim(tint(hue,strength*.67f),.08f);
        const Mat tip(tint(hue,0),.08f);
        const V a=floor(o-l,.021f),u=floor(o-l*.19f+b,.021f);
        const V v=floor(o+l*.64f+b*.77f,.021f),w=floor(o+l,.021f);
        const V x=floor(o+l*.58f-b*.84f,.021f),z=floor(o-l*.3f-b*.65f,.021f);
        scar.ink.tri(c,a,u,middle,tip,rim);
        scar.ink.tri(c,u,v,middle,rim,rim);
        scar.ink.tri(c,v,w,middle,rim,rim);
        scar.ink.tri(c,w,x,middle,rim,rim);
        scar.ink.tri(c,x,z,middle,rim,rim);
        scar.ink.tri(c,z,a,middle,rim,tip);
        if(wet) {
            const Mat sheen(tint({104,116,133,255},strength*.29f),.24f);
            scar.ink.tri(u,v,c+(v-c)*.63f,sheen,sheen,tip);
        }
    }

    void spray(Vec2 axis,float scale,bool small) {
        const Color fluid=scar.element==Element::Corruption ? Color{63,11,44,255} : Wine;
        wash(axis,.68f*scale,.43f*scale,Ink,small ? .48f : .68f);
        const float angle=yaw(axis);
        const int n=small ? 5 : 15;
        for(int i=0;i<n;++i) {
            const float w=rng.range(.13f,.89f);
            const float run=.065f+1.54f*square(w);
            const Vec2 direction=dir(angle+rng.range(-1.f,1.f)*(.89f-.28f*w));
            const float extent=rng.range(.037f,.216f)*scale;
            const float width=extent*rng.range(.12f,.48f);
            const Color paint=(i%3==0) ? Ink : fluid;
            bead(scar.center+direction*(run*scale),direction,extent,width,paint,rng.range(.52f,.88f),i%4==0);
        }
        if(!small) {
            const Vec2 along=dir(angle+rng.range(-.5f,.5f));
            bead(scar.center+along*(.18f*scale),along,.385f*scale,.19f*scale,fluid,.68f,true);
        }
    }

    void split(Vec2 start,float bearing,float reach,int steps,float gauge,bool fork) {
        Vec2 a=start;
        const Color hot=plasma(scar.element);
        const bool arc=scar.element==Element::Arc;
        const bool root=scar.element==Element::Corruption;
        float bend=rng.range(0,Tau);
        for(int i=0;i<steps;++i) {
            const float t=float(i)/steps;
            const float swerve=root ? .82f*std::sin(t*4.f+bend) : rng.range(-1.f,1.f)*(arc?.82f:.50f);
            Vec2 aim=dir(bearing+swerve);
            const Vec2 b=stopAtEdge(a,a+aim*(reach*rng.range(.72f,1.23f)/steps),gauge+.016f);
            if(lengthSq(b-a)<.00045f) break;
            const Vec2 n=side(aim)*(gauge*(1-.71f*t));
            const Mat coalInk(tint(root ? Ink : Ash,.83f),.09f);
            const Mat burn(tint(root ? Wine : Oxide,.54f),.11f);
            scar.ink.quad(floor(a-n),floor(a+n),floor(b+n*.73f),floor(b-n*.73f),
                          coalInk,burn,burn,coalInk);
            const Mat glow(tint(hot,rng.range(.22f,.88f)),rng.range(.21f,.95f));
            const Mat cold(tint(hot,.025f),.10f);
            if(rng.unit()<.73f) {
                const Vec2 shift=n*.21f;
                const Vec2 tip=a+(b-a)*rng.range(.53f,1.f);
                scar.hot.tri(floor(a-shift,.026f),floor(a+shift,.026f),floor(tip,.026f),glow,glow,cold);
            }
            if(fork && i==steps/2) split(b,bearing+rng.sign()*.97f,reach*.45f,3,gauge*.57f,false);
            a=b;
        }
        if(fork) coal(a,rng.range(.013f,.037f));
    }

    void discharge(Vec2 axis,float radius) {
        const bool fire=scar.element==Element::Fire;
        const bool root=scar.element==Element::Corruption;
        wash(axis,radius*1.05f,radius*.79f,root ? Color{45,10,35,255} : Ash,fire?.71f:.59f);
        const int lines=fire ? 5 : root ? 6 : 4;
        const float start=yaw(axis)+rng.range(-1.f,1.f);
        for(int i=0;i<lines;++i) {
            const float bearing=start+Tau*(i+rng.range(-.21f,.21f))/lines;
            const float reach=radius*rng.range(.63f,1.46f);
            split(scar.center,bearing,reach,fire ? 6 : 8,fire ? .064f : root ? .057f : .039f,true);
            if(fire || root) {
                const Vec2 d=dir(bearing);
                const Vec2 p=scar.center+d*(radius*rng.range(.53f,1.04f));
                bead(p,d,.22f,.07f,root ? Wine : Ash,.67f,root);
            }
        }
    }
};

void stamp(Geo& dest,const Geo& source,float density) {
    if(density<.004f || source.vertices.empty()) return;
    const auto first=dest.vertices.size();
    dest.vertices.insert(dest.vertices.end(),source.vertices.begin(),source.vertices.end());
    if(density<.999f) {
        for(auto i=first;i<dest.vertices.size();++i) {
            auto& a=dest.vertices[i].color.a;
            a=static_cast<unsigned char>(a*density+.5f);
        }
    }
}

// A cooling wisp leaks from a few of the burnt seams. A transparent edge
// on either side of a bent spine keeps it soft without a full-screen pass.
void smokeThread(Geo& alpha,const Coal& e,float t) {
    const float strength=smooth((t-.43f)*1.31f)*smooth((std::min(e.duration,5.65f)-t)*.48f);
    if(strength<.015f) return;
    const V o=e.position;
    const V wind{.23f,0,-.076f};
    const V across=lift(dir(e.phase+.9f),0);
    const Color tintSmoke{135,138,151,255};
    const Mat edge(tint(tintSmoke,0),.10f);
    V a=o, edgeA=o, edgeB=o;
    Mat last=edge;
    for(int i=1;i<=7;++i) {
        const float h=i/7.f;
        const float sway=std::sin(e.phase+5.1f*h-2.8f*t);
        const float swirl=std::cos(7.4f*h-1.6f*t);
        const V b=o+Up*(h*.92f)+wind*(h*h)+across*(.103f*h*sway);
        const V width=across*((.026f+.16f*h)*(1+.23f*swirl));
        const Mat body(tint(tintSmoke,strength*.115f*std::sin(PI*h)*(.78f+.22f*swirl)),.11f);
        alpha.quad(a,b,b-width,edgeA,last,body,edge,edge);
        alpha.quad(edgeB,b+width,b,a,edge,edge,body,last);
        a=b; edgeA=b-width; edgeB=b+width; last=body;
    }
}

void drawScar(const Scar& scar,Geo& additive,Geo& alpha,float seconds) {
    const float fade=smooth((scar.life-scar.age)*.20f);
    stamp(alpha,scar.ink,fade*smooth((scar.age+.05f)*4.7f));
    if(scar.age>scar.heat*1.5f) return;
    const float heat=square(sat(1-scar.age/scar.heat));
    stamp(additive,scar.hot,heat*.78f);
    for(int i=0;i<scar.count;++i) {
        const Coal& ember=scar.coals[i];
        const float age=scar.age-ember.delay;
        if(age<=0 || age>=ember.duration) continue;
        const float flutter=.77f+.13f*std::sin(seconds*14+ember.phase)+.10f*std::sin(seconds*21+ember.phase);
        const float f=smooth(age*8)*square(1-age/ember.duration)*flutter;
        const Color color=plasma(scar.element);
        const V p=ember.position;
        const Vec2 lean=dir(ember.phase);
        const V x=lift(lean*(ember.size*1.52f),0), z=lift(side(lean)*(ember.size*.83f),0);
        const Mat core(tint(color,f),1.43f), cold(tint(color,0.f),.08f);
        const Mat chip(tint(color,f*.47f),.41f);
        additive.quad(p-x,p+z*.77f,p+x*1.24f-z*.11f,p-z*.63f,chip,core,chip,core);
        additive.tri(p+x*.71f-z*.4f,p+x*1.31f-z*.65f,p+x*1.77f-z*.25f,chip,core,cold);
        // The small halo stays below bloom threshold. Only the clinker core
        // is hot enough to light the neighbouring pixels.
        const Mat aura(tint(color,f*.14f),.28f);
        additive.tri(p,p+x*3,p+z*4,aura,cold,cold);
        additive.tri(p,p+z*4,p-x*3,aura,cold,cold);
        additive.tri(p,p-x*3,p-z*4,aura,cold,cold);
        additive.tri(p,p-z*4,p+x*3,aura,cold,cold);
        if(i%2 || scar.element!=Element::Fire) continue;
        if(i==0 && scar.count>=4) smokeThread(alpha,ember,age);
        const float u=std::fmod(age*.87f+.37f*ember.phase,1.f);
        const V c=p+V{.17f*u+.041f*std::sin(u*7),.6f*u,.067f*std::cos(ember.phase+u*5)};
        const float strength=std::sin(PI*u)*f;
        const Mat spark(tint(Tallow,strength),1.7f);
        additive.tri(c-x*.27f,c+x*.27f,c+Up*.071f,spark,spark,cold);
    }
}

// A fragment has an airborne pose and a supported rest pose. A larger piece
// can carry a severed cable. The tip lies on the road after the last bounce.
struct Part {
    Vec2 p{},velocity{};
    float y{},vy{},size{},heading{},turn{},pitch{},spin{},floorY{};
    float age{},life{},strikeAge{};
    V strike{},up{Up};
    std::array<V,7> wire{},wireSpeed{};
    float tailTime{};
    int rebounds{},segments{};
    U key{};
    Color paint{};
    Element element{};
    bool asleep{},harness{};

    bool alive() const { return age<life; }


    float linkLength() const { return .49f*size+.037f; }

    void attach(const Map& map,Pavement& road) {
        if(!harness) return;
        wire[0]=lift(p,y);
        const float link=linkLength();
        const float aim=yaw(-velocity);
        const float curl=key&128u ? .61f : -.61f;
        Vec2 at=p;
        for(int i=1;i<int(wire.size());++i) {
            const Vec2 axis=dir(aim+curl*std::sin(.89f*i));
            at=map.move(at,axis*(.81f*link),.024f);
            const float low=road.at(map,at)+.019f;
            wire[i]=lift(at,std::max(low,y-link*.56f*i));
            wireSpeed[i]=lift(velocity*.56f,vy*.54f);
            segments=i;
        }
    }

    // Distance constraints keep insulation attached through the tumble.
    // After the plate stops the free end still carries momentum for a short
    // time. Clamp each link against the pavement and both sides of a corner.
    void trail(const Map& map,Pavement& road,float dt) {
        if(!segments || dt<1.e-6f) return;
        const float link=linkLength();
        auto next=wire;
        next[0]=lift(p,y);
        for(int i=1;i<=segments;++i)
            next[i]+=wireSpeed[i]*dt-Up*(18.4f*dt*dt);
        for(int pass=0;pass<4;++pass) {
            for(int i=1;i<=segments;++i) {
                const V d=next[i]-next[i-1];
                const float n=Vector3Length(d);
                if(n<.00001f) continue;
                const V correction=d*((n-link)/n);
                if(i>1) next[i-1]+=correction*.5f;
                next[i]-=correction*(i>1?.5f:1.f);
            }
        }
        wire[0]=next[0];
        Vec2 last=p;
        if(asleep) tailTime=std::max(0.f,tailTime-dt);
        for(int i=1;i<=segments;++i) {
            const Vec2 old{wire[i].x,wire[i].z};
            Vec2 pos=map.move(old,Vec2{next[i].x,next[i].z}-old,.024f);
            if(!map.clearSegment(last,pos,.021f)) pos=map.move(last,pos-last,.024f);
            const float above=road.at(map,pos)+.019f;
            const bool grounded=next[i].y<=above || (asleep && tailTime<=0);
            next[i]=lift(pos,grounded ? above : next[i].y);
            V speed=(next[i]-wire[i])*(1.f/dt);
            if(grounded) speed.y=0;
            const float mag2=Vector3LengthSqr(speed);
            if(mag2>81.f) speed*=9/std::sqrt(mag2);
            wireSpeed[i]=speed*(1.f-(grounded ? 37.f : 1.3f)*dt);
            wire[i]=next[i];
            last=pos;
        }
    }

    void settle(const Map& map,Pavement& road) {
        velocity={}; vy=0; pitch=0; spin=0; turn=0;
        asleep=true;
        const float r=std::max(.04f,size*.81f);
        const Vec2 x{r,0},z{0,r};
        const float dx=road.at(map,p-x)-road.at(map,p+x);
        const float dz=road.at(map,p-z)-road.at(map,p+z);
        up=Vector3Normalize({dx,2*r,dz});
        const bool actuator=!harness && key%4u==0;
        y=floorY+size*(actuator?.21f:.145f)+.005f;
        tailTime=harness ? .62f : 0.f;
    }

    void integrate(const Map& map,Pavement& road,float dt) {
        // Resolve horizontal movement with the same swept disc as an actor.
        // The difference between the intended and permitted step gives the
        // wall normal component to reflect, including round corner contacts.
        const float radius=1.16f*size;
        const Vec2 step=velocity*dt;
        const Vec2 next=map.move(p,step,radius);
        const Vec2 stopped=(p+step)-next;
        if(lengthSq(stopped)>1e-8f) {
            const Vec2 n=normalized(stopped);
            const float inward=dot(velocity,n);
            if(inward>0) velocity=(velocity-n*(1.41f*inward))*.76f;
            turn*=-.71f;
        }
        p=next;
        velocity*=1.f-.45f*dt;
        floorY=road.at(map,p);
        constexpr float gravity=17.2f;
        y+=(vy-.5f*gravity*dt)*dt;
        vy-=gravity*dt;
        heading+=turn*dt;
        pitch+=spin*dt;
        if(rebounds) pitch*=1-7*dt;
        const float contact=floorY+.006f+size*(.15f+.98f*std::abs(std::sin(pitch)));
        if(y>contact || vy>0) return;
        y=contact;
        if(vy< -2.1f) { strike=lift(p,floorY+.026f); strikeAge=age; }
        const bool soft=map.tile(int(p.x),int(p.z))==Tile::Sand;
        vy*=(soft ? -.23f : -.38f);
        velocity*=soft ? .47f : .68f;
        turn*=.57f; spin*=-.39f;
        pitch=std::remainder(pitch,PI)*.45f;
        if(++rebounds>=3 || vy<.76f) settle(map,road);
    }

    void update(const Map& map,Pavement& road,float dt) {
        if(!alive()) return;
        age+=dt;
        if(!alive()) return;
        while(dt>1e-6f && (!asleep || tailTime>0)) {
            const float step=std::min(1.f/120.f,dt);
            if(!asleep) integrate(map,road,step);
            if(segments) trail(map,road,step);
            dt-=step;
        }
    }

    void scatter(Vec2 origin,float strength) {
        if(!asleep) return;
        Vec2 away=normalized(p-origin);
        if(away==Vec2{}) away=dir(heading);
        velocity=away*(strength*3.2f);
        vy=1.8f*strength;
        turn=5*strength; spin=-8*strength;
        rebounds=0; asleep=false; up=Up;
    }

    void draw(Geo& solid,Geo& additive,Geo& alpha) const {
        const float fade=smooth((life-age)*.37f);
        if(fade<.012f) return;
        const float r=size*std::sqrt(fade);
        const V center=lift(p,asleep ? floorY+(y-floorY)*std::sqrt(fade) : y);
        const V a=lift(dir(heading),0);
        const V lateral=Vector3Normalize(Vector3CrossProduct(a,up));
        const V forward=Vector3CrossProduct(up,lateral);
        const V x=(forward*std::cos(pitch)+up*std::sin(pitch))*r;
        const V h=(up*std::cos(pitch)-forward*std::sin(pitch))*r;
        const V z=lateral*r;
        const float hot=square(sat(1-age/4.2f));
        const float air=std::max(0.f,y-floorY-.015f);
        const V foot=lift(p,floorY+.018f);
        const Mat near(tint(Ash,fade*.62f/(1+air*3)),.08f), far(tint(Ash,0),.08f);
        const V sx=forward*r*1.13f,sz=z*.91f;
        alpha.tri(foot,foot+sx,foot+sz,near,far,far);
        alpha.tri(foot,foot+sz,foot-sx,near,far,far);
        alpha.tri(foot,foot-sx,foot-sz,near,far,far);
        alpha.tri(foot,foot-sz,foot+sx,near,far,far);

        const Mat alloy({49,53,59,255},.018f,Surface::Metal);
        const Mat rim({108,111,110,255},.025f,Surface::Metal);
        const Mat enamel(paint,.008f,Surface::Metal);
        const Mat cable({22,18,23,255},.008f,Surface::Cloth);
        const Mat copper({141,66,32,255},.02f+hot*.4f,Surface::Metal);
        if(!harness && key%4u==0) {
            // A broken actuator from inside the plate. The copper winding
            // peeks out between the crushed sleeve and the insulated stem.
            const V a0=center-x*.90f, a1=center-x*.41f;
            const V a2=center-x*.12f, a3=center+x*.58f, a4=center+x*.92f;
            solid.tube(a0,a1,r*.091f,r*.148f,cable,5,false);
            solid.tube(a1,a2,r*.175f,r*.170f,copper,6,false);
            solid.tube(a2,a3,r*.219f,r*.182f,enamel,6,true);
            solid.tube(a3,a4,r*.075f,r*.061f,rim,5,false);
        } else {
            // Torn pressed plate with a raised rib, raw cut edge and exposed backing.
            const float cut=(key&8u) ? .66f : .41f;
            const V back=center-x*.91f-z*.31f;
            const V left=center-x*.47f+z*cut;
            const V tip=center+x*.97f+z*.21f;
            const V notch=center+x*.43f-z*.45f;
            const V crown=center+h*.31f-x*.14f;
            const V base=h*(-.14f);
            solid.tri(back,left,crown,enamel);
            solid.tri(left,tip,crown,enamel);
            solid.tri(tip,notch,crown,(key&1u) ? enamel : alloy);
            solid.tri(notch,back,crown,alloy);
            solid.quad(back,left,left+base,back+base,alloy);
            solid.quad(left,tip,tip+base,left+base,rim);
            solid.quad(tip,notch,notch+base,tip+base,alloy);
            solid.quad(notch,back,back+base,notch+base,copper);
            solid.quad(back+base,notch+base,tip+base,left+base,cable);
            const Mat fuse(plasma(element),hot*.95f+.015f,Surface::Metal);
            if((key&2u) && hot>.006f)
                solid.tri(crown+h*.018f,crown+z*.12f+h*.009f,tip+h*.017f,fuse);

        }
        if(segments) {
            for(int i=1;i<=segments;++i) {
                const bool exposed=i==segments;
                const float thickness=(exposed ? .010f : .017f)*fade;
                const V sink=Up*(.018f*(1-fade));
                solid.tube(wire[i-1]-sink,wire[i]-sink,thickness,thickness*(exposed?.48f:1.f),exposed ? copper : cable,4,false);
            }
        }
        // Brief secondary ricochet on landing, after the main contact FX.
        const float t=(age-strikeAge)/.16f;
        if(strikeAge>0 && t<1) {
            const V aim=lift(dir(.001f*(key%6000u)),0);
            const V q=strike+aim*(t*.26f)+Up*(.37f*t*(1-t));
            const Mat head(tint(Tallow,(1-t)*.90f),1.73f);
            additive.tri(q+Up*.018f,q-Up*.017f,q-aim*.11f,head,head,Mat(tint(Tallow,0),.23f));
        }
    }
};

struct Wound {
    U id{};
    Vec2 direction{};
    float age{};
};

const Enemy* enemy(const State& s,U id) {
    if(id==0) return nullptr;
    for(int i=0;i<std::clamp(s.enemyCount,0,MaxEnemies);++i)
        if(s.enemies[i].id==id) return &s.enemies[i];
    return nullptr;
}
bool repeatedHit(const State& s,const Event& e,int total) {
    // A lethal cut reports both Hit and Kill. A cast also reports a Blast.
    // Prefer one physical deposit, regardless of their order in a snapshot.
    for(int i=0;i<total;++i) {
        const Event& other=s.events[i];
        if(e.kind==EventKind::Hit && other.kind==EventKind::Kill &&
           other.id==e.id && lengthSq(other.to-e.to)<.04f) return true;
        if(e.kind==EventKind::Blast && other.kind==EventKind::Cast &&
           e.slot==other.slot && e.element==other.element && lengthSq(other.to-e.to)<.04f) return true;
    }
    return false;
}
} // namespace

struct Aftermath::Impl {
    Pavement road;
    std::array<Scar,ScarLimit> scars{};
    std::array<Part,PartLimit> parts{};
    std::array<Wound,MaxEnemies> wounds{};
    U seed{},districtSeed{},lastTick{},eventTick{};
    bool valid{},sent{};
    int nextPart{};

    void throwPiece(const Map& map,const Event& e,Vec2 axis,float scale,Color paint,
                    bool harness,bool groundBurst,Random& rng) {
        float size=rng.range(.077f,.169f)*scale;
        if(harness) size=std::max(size,.135f*scale);
        while(size>.042f && !map.walkable(e.to,1.16f*size)) size*=.71f;
        if(size<=.042f) return;
        Part& part=parts[nextPart];
        nextPart=(nextPart+1)%PartLimit;
        part={};
        part.p=e.to; part.size=size;
        part.floorY=road.at(map,e.to);
        part.y=part.floorY+(groundBurst?.16f:rng.range(.53f,.95f)*scale);
        const Vec2 aim=dir(yaw(axis)+rng.range(-1.08f,1.08f));
        part.velocity=aim*(rng.range(1.4f,4.7f)/std::sqrt(scale));
        part.vy=rng.range(1.65f,4.21f);
        part.heading=yaw(aim);
        part.turn=rng.sign()*rng.range(4.f,12.f);
        part.pitch=rng.range(-.8f,.8f);
        part.spin=rng.sign()*rng.range(6.f,15.f);
        part.life=rng.range(20.5f,28.7f);
        part.key=rng.bits(); part.harness=harness;
        part.paint=paint; part.element=e.element;
        part.attach(map,road);
    }

    Scar* acquire(Vec2 p,bool small,bool burst) {
        Scar* empty=nullptr;
        Scar* oldest=nullptr;
        float priority=-1;
        for(Scar& s:scars) {
            if(!s.alive()) { empty=&s; continue; }
            const float d2=lengthSq(p-s.center);
            if(small && d2<.64f && s.age<1.45f) return nullptr;
            if(burst && d2<.12f && s.age<.1f && !s.minor) return nullptr;
            const float score=s.age/s.life+(s.minor?.35f:0.f);
            if(score>priority && (!small || s.minor)) { priority=score; oldest=&s; }
        }
        return empty ? empty : oldest;
    }

    void trigger(const State& s,const Map& map,const Event& e,int total) {
        const bool kill=e.kind==EventKind::Kill;
        const bool hit=e.kind==EventKind::Hit;
        const bool hurt=e.kind==EventKind::Hurt;
        const bool cast=e.kind==EventKind::Cast || e.kind==EventKind::Quake;
        const bool burst=e.kind==EventKind::Blast;
        if(!(kill || hit || hurt || cast || burst)) return;
        if(!finite(e.to) || !finite(e.from) || !std::isfinite(e.value) || !map.walkable(e.to,.075f)) return;
        if(burst && e.value<1.6f) return;
        const bool small=hit || hurt;
        const U key=mixBits(s.seed^s.tick*379u^e.id*39073u^U(e.kind)*1709u^
                            U(e.to.x*32)*1021u^U(e.to.z*32)*4099u);
        Random rng{key};
        Vec2 axis=normalized(e.to-e.from);
        auto& wound=wounds[e.id%MaxEnemies];
        if(hit && e.id && axis!=Vec2{}) wound={e.id,axis,0};
        if(kill && e.id && wound.id==e.id && wound.age<4 && (axis==Vec2{} || e.value<12))
            axis=wound.direction;
        if(axis==Vec2{} && e.slot>=0 && e.slot<MaxPlayers && s.players[e.slot].active)
            axis=normalized(e.to-s.players[e.slot].pos);
        if(axis==Vec2{} || !finite(axis)) axis=dir(rng.range(0,Tau));
        if((hit && e.value<43) || (hurt && e.value<17)) return;
        if((hit || burst) && repeatedHit(s,e,total)) return;
        Scar* scar=acquire(e.to,small,burst);
        if(!scar) return;
        const float duration=rng.range(21.f,29.6f);
        const float heat=(e.element==Element::Fire ? 5.88f : e.element==Element::Arc ? 2.47f : 3.93f);
        scar->begin(e.to,e.element,duration,heat*(small?.52f:1.f),small);
        Painter painter{*scar,road,map,rng};
        if(cast || burst) {
            const float radius=std::clamp(.34f*e.value,.53f,1.93f);
            painter.discharge(axis,radius);
            // Nearby wreckage skips away from the pressure front, but a
            // barrier still shields scraps on the other side of the street.
            const float reach=radius*1.59f;
            for(auto& part:parts) {
                if(!part.alive() || !part.asleep || part.life-part.age<2) continue;
                const float d=dist(e.to,part.p);
                if(d<reach && map.clearSegment(e.to,part.p,.025f))
                    part.scatter(e.to,.37f+.65f*(1-d/reach));
            }
            for(int i=0;i<(cast?3:1);++i) {
                const Vec2 aim=dir(yaw(axis)+i*2.14f);
                throwPiece(map,e,aim,.77f,{58,54,54,255},false,true,rng);
            }
            return;
        }
        const Enemy* target=enemy(s,e.id);
        const bool boss=target && target->kind==EnemyKind::Boss;
        const float size=small ? .50f : boss ? 1.73f :
                         target ? std::clamp(.62f+target->radius*.57f,.81f,1.36f) : 1.f;
        painter.spray(axis,size,small);
        if(!small) {
            const float reach=rng.range(.28f,.61f)*size;
            painter.split(e.to,yaw(axis)+rng.range(-.6f,.6f),reach,4,.035f,true);
            painter.coal(e.to,.027f*size);
        }
        const int pieces=small ? 1 : boss ? 8 : size>1.05f ? 5 : 3;
        const Color armor=target ? shell(target->kind) : Color{105,81,72,255};
        for(int i=0;i<pieces;++i) {
            const Color paint=i%3==0 ? armor : (i%3==1 ? Color{49,54,63,255} : Color{85,43,41,255});
            throwPiece(map,e,axis,size,paint,i==0 && !small,false,rng);
        }
    }

    void update(const State& s,const Map& map,float dt) {
        seed=s.seed; districtSeed=map.seed; lastTick=s.tick; valid=true;
        for(Scar& scar:scars) if(scar.alive()) scar.age+=dt;
        for(Wound& wound:wounds) if(wound.id) wound.age+=dt;
        for(auto& p:parts) p.update(map,road,dt);
        const int total=std::clamp(s.eventCount,0,MaxEvents);
        if(!total || (sent && eventTick==s.tick)) return;
        for(int i=0;i<total;++i) trigger(s,map,s.events[i],total);
        sent=true; eventTick=s.tick;
    }

    void draw(Geo& opaque,Geo& additive,Geo& alpha,Vector3 target,float time) const {
        const Vec2 focus{target.x,target.z};
        for(const Scar& scar:scars)
            if(scar.alive() && lengthSq(scar.center-focus)<square(25))
                drawScar(scar,additive,alpha,time);
        for(const Part& p:parts)
            if(p.alive() && lengthSq(p.p-focus)<square(23))
                p.draw(opaque,additive,alpha);
    }
};

Aftermath::Aftermath():impl(std::make_unique<Impl>()) {}
Aftermath::~Aftermath()=default;
Aftermath::Aftermath(Aftermath&&) noexcept=default;
Aftermath& Aftermath::operator=(Aftermath&&) noexcept=default;
void Aftermath::reset() { impl=std::make_unique<Impl>(); }
void Aftermath::update(const State& s,const Map& map,float dt) {
    if(!impl || (impl->valid && (s.seed!=impl->seed || map.seed!=impl->districtSeed || s.tick<impl->lastTick))) reset();
    impl->update(s,map,std::isfinite(dt) ? std::clamp(dt,0.f,32.f) : 0.f);
}
void Aftermath::draw(Geo& opaque,Geo& additive,Geo& alpha,Vector3 cameraTarget,float seconds) const {
    if(impl) impl->draw(opaque,additive,alpha,cameraTarget,std::isfinite(seconds) ? seconds : 0.f);
}

} // namespace ml
