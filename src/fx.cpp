#include "fx.hpp"
#include "hero.hpp"
#include "monsters.hpp"
#include "blacksite.inl"
#include "relays.inl"
#include "team_art.inl"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ml {
namespace fx_detail {

using U = std::uint32_t;
constexpr float Tau = 6.28318530718f;
constexpr float Pi = 3.14159265359f;
// Raised sand can reach 0.117 m. Warning geometry has to clear the ripple
// crests even between a large disc's widely spaced perimeter vertices.
constexpr float Ground = .123f;
constexpr float DebrisFloor = .041f;

float sat(float x) { return std::clamp(x, 0.f, 1.f); }
float sq(float x) { return x*x; }
float smooth(float x) { x = sat(x); return x*x*(3.f-2.f*x); }
float lerp(float a, float b, float x) { return a+(b-a)*x; }
float out(float x) { return 1.f-sq(1.f-sat(x)); }

// Local, repeatable noise. Rendering never consumes the run's RNG or advances
// particle state. A paused frame is identical however often it is redrawn.
U hash32(U x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    return x ^ (x >> 16);
}
float noise(U seed) { return static_cast<float>(hash32(seed) >> 8)*(1.f/16777216.f); }
struct Random {
    U seed;
    float sample() { return noise(seed += 0x9e3779b9U); }
    float range(float a, float b) { return lerp(a,b,sample()); }
    float sign() { return (sample() < .5f) ? -1.f : 1.f; }
    float cycle(float seconds, float minimum, float maximum) {
        const float rate=range(minimum,maximum);
        return std::fmod(seconds*rate+sample(),1.f);
    }
};

constexpr Color pigment(U hex) {
    return {static_cast<unsigned char>(hex>>16), static_cast<unsigned char>(hex>>8),
            static_cast<unsigned char>(hex), 255};
}
Color fade(Color rgb, float alpha) {
    rgb.a = static_cast<unsigned char>(255.f*sat(alpha)+.5f);
    return rgb;
}
Color mix(Color a, Color b, float t) {
    t = sat(t);
    auto channel = [t](unsigned char x, unsigned char y) {
        return static_cast<unsigned char>(lerp(float(x),float(y),t)+.5f);
    };
    return {channel(a.r,b.r), channel(a.g,b.g), channel(a.b,b.b), channel(a.a,b.a)};
}
struct Palette {
    Color core;  // white-hot inner line
    Color rim;   // saturated fringe
    Color wake;  // broad low-energy afterimage
    Color mote;  // contrasting flecks
};
constexpr Palette Arc{
    pigment(0xe4ffff), pigment(0x1ad6ff), pigment(0x393fff), pigment(0x8e8dff)
};
constexpr Palette Ember{
    pigment(0xfff2ae), pigment(0xff7415), pigment(0xff3008), pigment(0xffb126)
};
constexpr Palette Blight{
    pigment(0xfad8ff), pigment(0xb74aff), pigment(0x6a14ff), pigment(0x46ffc3)
};
constexpr Palette Wound{
    pigment(0xffedb6), pigment(0xff5355), pigment(0xe01238), pigment(0xff9c55)
};
constexpr Palette Rupture{
    pigment(0xfff2c6), pigment(0xff2977), pigment(0xe9163e), pigment(0xff7056)
};
constexpr Palette Lane{
    pigment(0xffc163), pigment(0xff4713), pigment(0xdc2003), pigment(0xff810f)
};
constexpr float ArcCore=.62f;
constexpr Palette Bile{
    pigment(0xfaffcd), pigment(0xdfff38), pigment(0x91c80f), pigment(0xff7856)
};
constexpr Palette Mend{
    pigment(0xebfff3), pigment(0x57ffb5), pigment(0x0bceaf), pigment(0x96ff6c)
};

// Deliberately local vector operations. The rest of the game has no dependency
// on the renderer utility types used by this presentation pass.
struct P {
    float x{}, y{}, z{};
    constexpr P() = default;
    constexpr P(float ax, float ay, float az): x(ax), y(ay), z(az) {}
    constexpr P(Vector3 a): x(a.x), y(a.y), z(a.z) {}
    constexpr operator Vector3() const { return {x,y,z}; }
    constexpr P operator-() const { return {-x,-y,-z}; }
    constexpr P operator+(P b) const { return {x+b.x,y+b.y,z+b.z}; }
    constexpr P operator-(P b) const { return {x-b.x,y-b.y,z-b.z}; }
    constexpr P operator*(float s) const { return {x*s,y*s,z*s}; }
    constexpr P& operator+=(P b) { return *this = *this+b; }
    constexpr P& operator*=(float s) { return *this = *this*s; }
};
constexpr P Up{0,1,0};
constexpr P East{1,0,0};
constexpr P North{0,0,1};
P lift(Vec2 p, float y = Ground) { return {p.x,y,p.z}; }
P radial(float yaw) { return {std::cos(yaw),0,std::sin(yaw)}; }
P cross3(P a, P b) { return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
float dot3(P a, P b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
float len2(P p) { return dot3(p,p); }
float mag(P p) { return std::sqrt(len2(p)); }
P unit(P p, P fallback = East) {
    const float d = len2(p);
    return d > 1e-9f ? p*(1.f/std::sqrt(d)) : fallback;
}
P between(P a, P b, float t) { return a+(b-a)*t; }

// A bounded pool. Spawn bursts cannot allocate or grow the working set.
// Expired particles are compacted in-place once per update. On saturation
// overwrite the oldest slots in round-robin order, retaining new feedback.
template<class T, int N>
struct Pool {
    std::array<T,N> records{};
    int count{}, cursor{};
    T& add() {
        if (count < N) return records[count++];
        const int at = cursor++ % N;
        cursor = (cursor >= N ? 0 : cursor);
        return records[at];
    }
    template<class F> void step(F&& update) {
        int outCount = 0;
        for (int i = 0; i < count; ++i) {
            if (!update(records[i])) continue;
            if (outCount != i) records[outCount] = records[i];
            ++outCount;
        }
        count = outCount;
    }
    const T* begin() const { return records.data(); }
    const T* end() const { return begin()+count; }
};
Palette energy(Element element) {
    if (element == Element::Fire) return Ember;
    if (element == Element::Corruption) return Blight;
    return Arc;
}

Mat plasma(Color rgb, float luminance, float opacity = 1.f) {
    return {fade(rgb,opacity),std::max(.08f,luminance),Surface::Unlit};
}

struct Canvas {
    Geo& opaque;
    Geo& glow;
    Geo* smoke;
    std::vector<Light>& lights;
    const P view, right, up;
    float now;
    bool reduced{};

    Canvas(Geo& a, Geo& b, std::vector<Light>& l, Vector3 viewDir, float seconds, Geo* s)
        : opaque(a), glow(b), smoke(s), lights(l), view(unit(viewDir,{-0.57735f,-0.57735f,-0.57735f})),
          right(unit(cross3(view,Up))), up(unit(cross3(right,view),North)), now(seconds) {}

    // Follow the projected torso even as the observer dashes into a rupture.
    // Keep incoming damage cues independent of the mask.
    P hip{}, spine{};
    float protection{}, invSpine{};
    void protect(const HeroSkeleton& rig, float strength) {
        hip=between(rig.hip[0],rig.hip[1],.5f);
        spine=P(rig.head)-hip;
        spine=spine-view*dot3(spine,view);
        invSpine=1.f/std::max(.0001f,len2(spine));
        protection=strength;
    }
    float clearance(P point,float inner,float outer) const {
        const P d=point-hip;
        const P nearest=d-spine*sat(dot3(d,spine)*invSpine);
        const float r2=len2(nearest)-sq(dot3(d,view));
        return smooth((r2-sq(inner))/(sq(outer)-sq(inner)));
    }
    float overlap(P point) const {
        return protection<=0.f ? 0.f : protection*(1.f-clearance(point,.47f,1.36f));
    }

    void light(P p, Color c, float r, float intensity) {
        if (intensity <= .015f || r <= 0.f) return;
        p.y = std::max(p.y,.32f);
        lights.push_back({p,c,r,intensity});
    }

    // Camera-facing strips preserve readable line weights with an oblique camera.
    void strip(P a, P b, float w0, float w1, Mat start, Mat end) {
        if (len2(b-a) < 1e-8f) return;
        const P across = unit(cross3(b-a,view),right);
        glow.quad(a-across*w0, a+across*w0, b+across*w1, b-across*w1,
                  start,start,end,end);
    }
    void line(P a, P b, float halfWidth, Mat m) {
        strip(a,b,halfWidth,halfWidth,m,m);
    }
    // Feathered streak. The bright spine and outer edge are independent.
    void streak(P a, P b, float w, Mat ma, Mat mb, float taper = .05f) {
        if (len2(b-a) < 1e-8f) return;
        const P d = unit(cross3(b-a,view),right)*w;
        Mat da=ma, db=mb;
        da.color.a = db.color.a = 0;
        glow.quad(a, a+d, b+d*taper, b, ma,da,db,mb);
        glow.quad(a, b, b-d*taper, a-d, ma,mb,db,da);
    }
    // Soft pinpoints with a radially varying falloff. Never a camera-wide flash.
    void halo(P center, float radius, Mat m, float aspect = 1.f, int sides = 9) {
        if (radius < .001f || !m.color.a) return;
        Mat edge=m;
        edge.color.a=0;
        P prev=center+right*radius;
        for (int i=1; i<=sides; ++i) {
            const float a=Tau*float(i)/float(sides);
            const P next=center+right*(std::cos(a)*radius)+up*(std::sin(a)*radius*aspect);
            glow.tri(center,prev,next,m,edge,edge);
            prev=next;
        }
    }
    // Irregular gas parcels overlap in depth to build a turbulent flame front.
    // Cold outer edges are transparent, so an entire clump can disperse cleanly.
    void billow(P p, float x, float y, float lean, float heat, float alpha, U key) {
        if (alpha<.006f || x<.007f || y<.007f) return;
        constexpr int n=9;
        const Color coal=pigment(0xdc1b04);
        const Mat hot=plasma(mix(pigment(0xf2430e),pigment(0xffde75),heat),
                             .78f+heat*1.52f,alpha);
        const Mat edge=plasma(coal,.52f,0.f);
        const float spin=noise(key)*Tau;
        auto node=[&](int i) {
            const float a=spin+Tau*float(i)/float(n);
            const float shape=.7f+.55f*noise(key+53U*U(i));
            const float h=std::sin(a)*shape;
            return p+right*(x*(std::cos(a)*shape+lean*h))+up*(y*h);
        };
        const P begin=node(0);
        P prev=begin;
        for (int i=1;i<=n;++i) {
            const P next=i==n ? begin : node(i);
            glow.tri(p,prev,next,hot,edge,edge);
            prev=next;
        }
    }
    // Composite dust, soot and ash before adding the bright edge light.
    enum Dust { Soot, Ash, Sand };
    void soot(P p, float x, float y, float tilt, float alpha, U key, Dust kind=Soot) {
        if (!smoke || alpha<.011f || x<.007f || y<.007f) return;
        const Mat core=plasma(pigment(kind==Sand?0xb28460:kind==Ash?0x191523:0x231619),1.f,alpha);
        const Mat mid=plasma(pigment(kind==Sand?0x846553:kind==Ash?0x292239:0x532b25),1.f,alpha*.49f);
        const Mat mist=plasma(pigment(kind==Sand?0x695452:kind==Ash?0x423250:0x743d24),1.f,0.f);
        constexpr int n=9;
        auto diff=[&](int index) {
            const float a=Tau*float(index)/float(n)+noise(key)*Tau;
            const float w=.74f+.51f*noise(key+U(index)*183U);
            return right*(x*(std::cos(a)+tilt*std::sin(a))*w)+up*(y*std::sin(a)*w);
        };
        const P start=diff(0);
        P prev=start;
        for (int i=1;i<=n;++i) {
            const P next=i==n?start:diff(i);
            const P lo=p+prev*.51f,hi=p+next*.51f;
            smoke->tri(p,lo,hi,core,mid,mid);
            smoke->quad(lo,p+prev,p+next,hi,mid,mist,mist,mid);
            prev=next;
        }
    }
    void star(P center, float r, Palette col, float intensity, float angle = 0.f) {
        if (intensity < .01f || r < .005f) return;
        halo(center, .72f*r, plasma(col.rim,.65f,intensity));
        halo(center, .21f*r, plasma(col.core,5.f,intensity));
        P east = right*std::cos(angle)+up*std::sin(angle);
        P north = up*std::cos(angle)-right*std::sin(angle);
        for (int i=0;i<4;++i) {
            const P d = (i%2 ? north*.53f : east)*(i>=2 ? -r : r);
            streak(center,center+d,.04f*r,plasma(col.core,5.f,intensity),
                   plasma(col.rim,1.f,0.f));
        }
    }

    // Horizontal, in metres. This follows the combat footprint even when
    // projected as a narrow ellipse by the isometric view.
    void arc(P center, float radius, float halfWidth, float angle, float span,
             Mat m, int n, bool fadeEnds = false) {
        if (radius < .004f || halfWidth < .0005f || !m.color.a || std::abs(span)<.0001f) return;
        const float inner=std::max(0.f,radius-halfWidth);
        P prev=radial(angle);
        Mat from=m;
        if (fadeEnds) from.color.a=0;
        for (int i=1; i<=n; ++i) {
            const float f=float(i)/float(n);
            const P next=radial(angle+span*f);
            Mat to=m;
            if (fadeEnds) to.color.a=static_cast<unsigned char>(m.color.a*sat(5.f*std::min(f,1.f-f)));
            glow.quad(center+prev*inner,center+prev*(radius+halfWidth),
                      center+next*(radius+halfWidth),center+next*inner,from,from,to,to);
            prev=next;
            from=to;
        }
    }
    void ring(P center, float radius, float halfWidth, Mat m, int n = 48) {
        arc(center,radius,halfWidth,0.f,Tau,m,n);
    }
    // An impulsive pressure front leaves a broken, ragged trace on the road.
    // Only danger markings and deliberate targeting cues use clean circles.
    void fracture(P center, float r, float width, float start, float sweep,
                  Palette col, float power, U key, int steps) {
        if (r<.025f || power<.01f || width<.001f) return;
        Random rnd{key};
        const float curl=rnd.range(-.08f,.08f);
        P prev=center+radial(start)*r;
        float prevWidth=0.f;
        Mat previous=plasma(col.wake,.43f,0.f);
        for (int i=1;i<=steps;++i) {
            const float u=float(i)/float(steps);
            const float envelope=sat(6.f*std::min(u,1.f-u));
            const float angle=start+sweep*u;
            const P d=radial(angle);
            const float reach=r*(1.f+curl*u)+std::min(r,.97f)*rnd.range(-.075f,.069f);
            const P next=center+d*reach+Up*rnd.range(.01f,.075f);
            const float w=width*rnd.range(.39f,1.5f)*envelope;
            const float opacity=power*envelope*rnd.range(.34f,1.f);
            const Mat m=plasma(i%4==1 ? col.mote : col.rim,2.27f,opacity);
            strip(prev,next,prevWidth,w,previous,m);
            if (i%3==1) {
                const float distance=rnd.range(.12f,.47f);
                const P splinter=next+d*distance+Up*rnd.range(.02f,.23f);
                streak(next,splinter,w*.87f,m,plasma(col.wake,.37f,0.f));
            }
            prev=next;
            prevWidth=w;
            previous=m;
        }
    }
    void disc(P center, float radius, Mat core, Mat edge, int n = 32) {
        if (radius<.001f) return;
        P prev=center+East*radius;
        for (int i=1; i<=n; ++i) {
            const P next=center+radial(Tau*float(i)/float(n))*radius;
            glow.tri(center,prev,next,core,edge,edge);
            prev=next;
        }
    }

    // Leader + independent forks. The low and high frequency bends share fixed
    // endpoints, so a strike remains attached to both actors as it flickers.
    void bolt(P a, P b, Palette col, float scale, float intensity, U key, int forks=0) {
        const float d=mag(b-a);
        if (d<.02f || intensity<.01f) return;
        const P axis=unit(b-a);
        const P across=unit(cross3(axis,view),right);
        const P depth=unit(cross3(axis,across),Up);
        const int steps=std::clamp(int(5.f+d*3.45f),5,30);
        Random rnd{key};
        const float bend=std::min(d*.136f,.61f)*rnd.sign();
        const float offset=rnd.sample()*Tau;
        float prevWidth=scale*.013f;
        P prev=a;
        for (int i=1;i<=steps;++i) {
            const float f=float(i)/float(steps);
            const float amp=sat(std::min(f,1.f-f)*4.6f)*bend;
            const float lo=std::sin(f*Tau*1.5f+offset)*.52f+std::sin(f*Tau*3.15f)*.26f;
            const float kink=lo+rnd.range(-.4f,.4f);
            const P next=between(a,b,f)+across*(amp*kink)+depth*(amp*rnd.range(-.56f,.56f));
            const float width=scale*rnd.range(.008f,.018f)*(1.05f-.43f*f);
            const float power=intensity*(1.f-.29f*f);
            const Mat hot=plasma(col.core,6.1f,power);
            const Mat corona=plasma(col.rim,1.89f,power*.62f);
            streak(prev,next,prevWidth*4.8f,corona,corona,width/prevWidth);
            strip(prev,next,prevWidth,width,hot,hot);
            prevWidth=width;
            if (forks && i==steps/3 && d>.65f) {
                const float length=std::min(1.45f,d*.36f);
                bolt(next,next+axis*(length*.6f)+across*(length*.82f*rnd.sign())+
                     depth*(length*.4f),col,scale*.58f,intensity*.72f,hash32(key),0);
            }
            if (forks>1 && i==steps*2/3 && d>1.5f) {
                const float length=std::min(1.8f,d*.3f);
                bolt(next,next+(axis*.5f+depth*.49f-across*.72f)*length,col,
                     scale*.47f,intensity*.65f,hash32(key+199U),0);
            }
            prev=next;
        }
    }
    // Ground propagation is a branching planar path. A 3D lightning leader
    // between two points on the road would disappear below it at each bend.
    void groundArc(P root, P end, float power, U key, bool fork=true, Palette col=Arc) {
        if (power<.02f) return;
        P v=end-root;
        v.y=0.f;
        const float length=mag(v);
        if (length<.08f) return;
        const P side=unit(cross3(v,Up));
        Random rnd{key};
        const int count=std::clamp(int(length*4.6f),5,23);
        P a=root;
        const float bend=rnd.range(-.16f,.16f)*length;
        const float forkSign=rnd.sign();
        for (int i=1;i<=count;++i) {
            const float f=float(i)/float(count);
            const float spread=std::sin(Pi*f);
            const float width=(fork?.02f:.012f)*(1.f-f*.73f)*rnd.range(.72f,1.28f);
            P b=root+v*f+side*((bend+rnd.range(-.23f,.23f))*spread);
            b.y=Ground+rnd.range(.014f,.092f)*spread;
            const float opacity=power*(1.f-.54f*sq(f));
            const Mat aura=plasma(col.rim,1.76f,opacity*.73f);
            streak(a,b,width*5.4f,aura,aura,.81f);
            line(a,b,width,plasma(mix(col.core,col.rim,f*.87f),4.61f,opacity));
            if (fork && length>1.1f && (i==count/3 || i==count*2/3)) {
                const float direction=i==count/3?forkSign:-forkSign;
                const P branch=b+v*.176f+side*(direction*length*rnd.range(.13f,.33f));
                groundArc(b,branch,power*.69f,hash32(key+U(i)),false,col);
            }
            a=b;
        }
    }
};

// Three independent clocks matter. The authoritative simulation determines
// contact and hazard timing; poses anchor the sword; tiny fragments continue
// between network snapshots on the local presentation clock.
enum class FleckKind : std::uint8_t { Spark, Cinder, Shard, Spore, Capacitor };
struct Fleck {
    P p, velocity;
    Color hot{}, cold{};
    float size{}, life{}, age{}, twist{}, spin{};
    FleckKind kind{};
    bool bounced{};

    bool step(float dt) {
        age+=dt;
        if (age>=life) return false;
        if (dt==0.f) return true; // A held frame must not resolve a floor contact.
        twist+=dt*spin;
        const bool rising=kind==FleckKind::Cinder;
        const bool heavy=kind==FleckKind::Shard || kind==FleckKind::Capacitor;
        const float drag=rising ? 1.95f : (heavy ? .65f : 2.6f);
        const float gravity=rising ? 1.95f : (heavy ? -22.f : -10.4f);
        velocity*=1.f/(1.f+drag*dt);
        velocity.y+=gravity*dt;
        if (kind==FleckKind::Spore) {
            velocity+=radial(twist)*(dt*7.f);
        } else if (rising) {
            velocity.x+=std::sin(twist)*dt;
        }
        p+=velocity*dt;
        if (p.y<DebrisFloor) {
            if (bounced || velocity.y>-.22f) return false;
            p.y=DebrisFloor;
            velocity.y*=-.37f;
            velocity*=.72f;
            bounced=true;
        }
        return true;
    }

    void draw(Canvas& c) const {
        const float t=age/life;
        const float cover=c.overlap(p);
        const float brightness=(1.f-sq(t))*(bounced ? .7f : 1.f)*(1.f-.87f*cover);
        const float r=size*(1.f-.66f*t)*(1.f-.67f*cover);
        const Color col=mix(hot,cold,t);
        if (kind==FleckKind::Capacitor) {
            const P axis=radial(twist)*std::cos(twist*.63f)+Up*std::sin(twist*.63f);
            const P end=p+axis*r;
            c.opaque.tube(p-axis*r,end,r*.43f,r*.38f,
                          Mat(pigment(0xc88b3a),.23f*brightness,Surface::Metal),6);
            c.line(end,p+axis*(r*.42f),r*.36f,plasma(col,3.6f,brightness));
            c.halo(end,r*2.5f,plasma(cold,.94f,brightness));
            c.streak(end,end-velocity*.056f,.017f,plasma(hot,3.f,brightness),plasma(cold,.3f,0));
        } else if (kind==FleckKind::Shard) {
            // Tumbling faceted chips catch the same light as the actors.
            const P e=radial(twist);
            const P normal=cross3(e,Up);
            const P axis=e*std::cos(twist*.71f)+Up*std::sin(twist*.71f);
            const P tip=p+axis*r;
            const P a=p-axis*(r*.65f)+normal*(r*.32f);
            const P b=p-axis*(r*.66f)-normal*(r*.28f);
            const P d=p+cross3(axis,normal)*(r*.48f);
            const Mat dark(pigment(0x322537),.045f,Surface::Metal);
            const Mat lit(mix(pigment(0x271929),cold,.48f),.24f*brightness,Surface::Metal);
            c.opaque.tri(a,b,tip,lit);
            c.opaque.tri(b,d,tip,dark);
            c.opaque.tri(d,a,tip,lit);
            c.opaque.tri(a,d,b,dark);
            c.line(a,tip,r*.08f,plasma(col,2.3f,brightness));
        } else if (kind==FleckKind::Spark) {
            // Long exposure along a short slice of the ballistic arc. A
            // ricochet starts a new glint instead of extending below the floor.
            const float shutter=(.015f+size*1.48f)*(.41f+.59f*sat(age*9.f))*(1.f-.74f*cover);
            P tail=p-velocity*shutter-Up*(5.2f*shutter*shutter);
            tail.y=std::max(DebrisFloor,tail.y);
            c.streak(p,tail,r*1.13f,plasma(col,5.6f,brightness),plasma(cold,.72f,0.f));
            if (r>.019f && brightness>.36f) {
                c.strip(p,between(p,tail,.51f),r*.49f,0.f,
                        plasma(hot,4.7f,brightness),plasma(col,1.31f,.31f));
            }
        } else {
            const P a=c.right*(std::cos(twist)*r)+c.up*(std::sin(twist)*r);
            const P b=cross3(a,c.view)*(kind==FleckKind::Cinder ? 1.8f : .72f);
            const Mat core=plasma(col,3.6f,brightness);
            const Mat edge=plasma(cold,1.f,brightness*.2f);
            c.glow.quad(p+a,p+b,p-a,p-b,core,edge,core,edge);
            if (kind==FleckKind::Spore)
                c.strip(p,p-velocity*.045f,r*.6f,0.f,core,edge);
        }
    }
};
using Fragments = Pool<Fleck,1100>;

void fleck(Fragments& particles, FleckKind kind, P pos, P velocity, Color a, Color b,
           float size, float life, Random& rnd, float age=0.f) {
    if (age>=life) return;
    Fleck& v=particles.add();
    v={pos,velocity,a,b,size,life,0.f,rnd.range(0.f,Tau),rnd.range(-15.f,15.f),kind,false};
    if (age>0.f && !v.step(age)) v.age=life;
}

void shatter(Fragments& particles, P pos, P aim, Palette col, int count, float scale,
             U seed, int debris=0) {
    Random rnd{seed};
    for (int i=0;i<count;++i) {
        const bool chip=i<debris;
        const P push=aim*rnd.range(.24f,1.25f);
        const P spread=radial(rnd.sample()*Tau);
        const P dir3=unit(push+spread+Up*rnd.range(-.55f,1.48f));
        const float speed=scale*(chip ? rnd.range(2.6f,8.f) : rnd.range(5.4f,28.f));
        const P velocity=dir3*speed+Up*(chip?2.1f:.4f);
        const float size=chip ? rnd.range(.053f,.2f) : rnd.range(.008f,.024f);
        const float life=chip ? rnd.range(.28f,.74f) : rnd.range(.115f,.49f);
        const Color hot=i%3 ? col.core : col.mote;
        fleck(particles,chip?FleckKind::Shard:FleckKind::Spark,pos,velocity,hot,
              i%2 ? col.rim : col.wake,size*scale,life,rnd);
    }
}

// A stroke is a time-ordered stack of edges emitted by the SAME skeletal solve
// used for the visible blade. It is never approximated by a circle about the player.
// Uniform action-phase tessellation is independent of display/packet cadence.
struct Knot {
    P guard, edge, tooth;
    float t{}, age{}, life{}, width{};
    U serial{};
    int index{};
    Element element{};
    bool dash{}, temporary{}, leech{};
};
struct Trail {
    Pool<Knot,144> knots;
    Player last{};
    U serial{};
    int lastIndex{-1};
    BladePose live{};

    // Place a direct-hit flash on the nearest point of the actual cutting
    // edge swept this tick. For a late snapshot with no plausible contact,
    // keep the authoritative target position instead of guessing a hit.
    P contact(P center, float radius, float height, P& impulse) const {
        if (last.action!=Action::Attack || last.diver==Diver::Sable || last.diver==Diver::Mote ||
            (last.diver==Diver::Rook && last.combo==1)) return center;
        P point=center;
        float closest=sq(radius+.24f);
        for (int i=knots.count-1;i>=0;--i) {
            const Knot& k=knots.records[i];
            if (k.serial!=serial || k.dash || k.age>TickDt*1.42f) break;
            // Rook only strikes with the head. Exclude the haft from the contact search.
            const P start=last.diver==Diver::Rook ? k.edge-k.tooth*.32f : k.guard;
            const P blade=k.edge-start;
            const P offset=center-start;
            const float t=sat((blade.x*offset.x+blade.z*offset.z)/
                              std::max(.0001f,sq(blade.x)+sq(blade.z)));
            const P q=start+blade*t;
            const P shift{q.x-center.x,0.f,q.z-center.z};
            const float d=len2(shift);
            if (d>=closest) continue;
            closest=d;
            point=center+shift*std::min(1.f,radius*.79f/std::sqrt(std::max(.0001f,d)));
            point.y=std::clamp(q.y,.23f,std::max(.25f,height*.91f));
            if (i && knots.records[i-1].serial==serial) {
                const P travel=k.edge-knots.records[i-1].edge;
                const P outward=unit({blade.x,0.f,blade.z});
                impulse=unit(unit(travel,k.tooth)*.76f+outward*.53f,outward);
            }
        }
        return point;
    }

    void sample(const Player& hero, float seconds, float dt, int slot, Fragments& particles) {
        knots.step([dt](Knot& k) { k.age+=dt; return k.age<k.life; });
        if (!hero.active || hero.action==Action::Down) {
            knots.count=0;
            last=hero;
            return;
        }
        const bool replaced=last.diver!=hero.diver;
        if (replaced) knots.count=0;
        live=heroBlade(hero,seconds);
        if (hero.diver==Diver::Mote) {
            last=hero;
            return;
        }
        const bool dash=hero.action==Action::Dash;
        const bool hammer=hero.diver==Diver::Rook;
        const bool leech=hero.diver==Diver::Vesper && hero.alternate && hero.action==Action::Attack;
        const bool slam=hammer && (hero.action==Action::Cast || hero.combo==1);
        if (!dash && (hero.diver==Diver::Sable ||
                      (hero.action!=Action::Attack && !(hammer && hero.action==Action::Cast)))) {
            last=hero;
            return;
        }
        const bool sweep=hero.combo==2;
        const float start=dash ? 0.f : hammer ? (slam ? .215f : .243f) : (sweep ? .192f : .162f);
        const float stop=dash ? 1.f : hammer ? (slam ? .474f : .644f) : (sweep ? .728f : .587f);
        const float duration=hero.duration>.01f ? hero.duration : dash ? diverDashTime(hero.diver) :
                             hero.action==Action::Cast ? diverCastTime(hero.diver) :
                             diverAttackTime(hero.diver,hero.combo);
        const float life=dash ? .147f : ((hammer ? .217f : sweep ? .254f : .179f)+
                         (hero.element==Element::Fire ? .028f : 0.f));
        const int segments=dash ? 17 : hammer ? (slam ? 32 : 46) : (sweep ? 74 : 48);
        const bool fresh=replaced || !last.active || last.action!=hero.action ||
                         last.combo!=hero.combo || last.element!=hero.element ||
                         (hero.diver==Diver::Vesper && !dash && last.alternate!=hero.alternate) ||
                         hero.phase+.0001f<last.phase || lengthSq(hero.pos-last.pos)>16.f;
        if (fresh) {
            serial+=1U;
            lastIndex=-1;
        }
        const float head=sat((hero.phase-start)/(stop-start))*float(segments);
        if (hero.phase<start || (lastIndex>=segments && !fresh)) {
            last=hero;
            return;
        }
        if (knots.count && knots.records[knots.count-1].temporary &&
            knots.records[knots.count-1].serial==serial) --knots.count;
        const int next=int(head);
        auto emit=[&](float sample, bool terminal) {
            const float t=sample/float(segments);
            const float phase=lerp(start,stop,t);
            const float age=std::max(0.f,(hero.phase-phase)*duration);
            if (age>=life || knots.count>=int(knots.records.size())) return;
            Player p=hero;
            if (!fresh && hero.phase>last.phase) {
                const float u=sat((phase-last.phase)/(hero.phase-last.phase));
                p.pos=last.pos+(hero.pos-last.pos)*u;
                p.yaw=last.yaw+std::remainder(hero.yaw-last.yaw,Tau)*u;
            } else if (fresh && dash) {
                p.pos-=p.vel*age;
            }
            const U key=hash32(U(slot+1)*191U+serial*379U+U(sample)*479U);
            Random rnd{key};
            P a,b,normal;
            float strength=1.f;
            if (dash) {
                const float wave=std::sin(Pi*t);
                a=lift(p.pos,.12f);
                b=lift(p.pos,1.43f-wave*.39f);
                normal=unit(cross3(lift(p.vel,0.f),Up),radial(p.yaw+Pi*.5f));
            } else {
                const BladePose pose=heroBlade(p,seconds-age,phase);
                a=pose.base;
                b=pose.tip;
                normal=pose.edge;
                strength=std::max(.13f,pose.power);
            }
            const bool previous=knots.count>0 && knots.records[knots.count-1].serial==serial;
            const P motion=previous?unit(b-knots.records[knots.count-1].edge,normal):normal;
            knots.add()={a,b,normal,t,age,life,strength,serial,int(sample),hero.element,dash,terminal,leech};
            if (terminal) return;
            const Palette col=energy(hero.element);
            if (!dash && previous && noise(key+131U)<.32f) {
                // Blade-shed material inherits tangential travel, not the
                // radial direction of a conventional point explosion.
                const float speed=rnd.range(13.1f,23.7f);
                const float lifespan=rnd.range(.16f,.28f);
                const float height=rnd.range(-1.83f,3.37f);
                const P v=motion*speed+Up*height+unit(b-a)*rnd.range(-1.39f,4.89f);
                const P sparkOrigin=between(a,b,rnd.range(.72f,.995f));
                const float size=rnd.range(.013f,.031f);
                fleck(particles,FleckKind::Spark,sparkOrigin,v,col.core,
                      hero.element==Element::Corruption?col.mote:col.rim,size,lifespan,rnd,age);
            }
            const int cadence=(hero.element==Element::Fire || dash) ? 1 : 2;
            if (int(sample)%cadence==0) {
                const P pos=between(a,b,rnd.range(.59f,1.04f));
                const P radialDir=radial(Tau*rnd.sample());
                const P random=radialDir*rnd.range(.6f,3.3f);
                const P inherited=normal*rnd.range(.63f,4.9f);
                const P vel=inherited+random+Up*rnd.range(.32f,3.7f);
                const FleckKind kind=hero.element==Element::Arc ? FleckKind::Spark :
                        (hero.element==Element::Fire ? FleckKind::Cinder : FleckKind::Spore);
                const float lifetime=rnd.range(.12f,.45f);
                const float size=rnd.range(.011f,.033f);
                fleck(particles,kind,pos,vel,col.core,col.rim,size,lifetime,rnd,age);
            }
        };
        for (int i=lastIndex+1;i<=next;++i) emit(float(i),false);
        lastIndex=next;
        if (head>float(next)+.0001f) emit(head,true);
        last=hero;
    }
};
struct Edge {
    P heel, tip, spine;
    float tail{}, power{}, thickness{}, angle{}, turbulence{}, lead{}, drift{};
    Edge(const Knot& k, float startT, float endT) {
        const float age=sat(k.age/k.life);
        const float span=std::max(.031f,endT-startT);
        drift=sat((endT-k.t)/span);
        const float bias=smooth(k.t*10.f)*smooth((1.f-k.t)*12.f);
        const float hot=std::sqrt(sat(k.width));
        // Only the leading quarter is incandescent. The rest breaks up into
        // ionized gas and torn color, tapering with distance from the edge.
        lead=1.f-smooth((drift-.067f)/.176f);
        tail=(1.f-sq(age))*bias*(1.f-smooth((drift-.16f)/.84f));
        power=tail*(.13f+.87f*hot);
        angle=k.t*31.f+k.age*19.f;
        turbulence=.43f*std::sin(angle*1.46f)+.35f*std::cos(angle*2.37f)+
                   .79f*(noise(k.serial*519U+U(k.index)*147U)-.5f);
        thickness=std::sqrt(tail)*(.47f+.53f*hot)*(.85f+.19f*turbulence);
        tip=k.edge;
        heel=k.guard;
        spine=unit(tip-heel);
        if (k.element==Element::Fire) {
            tip+=Up*(.29f*age*age);
        } else if (k.element==Element::Corruption) {
            tip+=k.tooth*(std::sin(angle*.89f)*.14f*age);
        }
    }
};


void drawDash(Canvas& c, const Knot& a, const Knot& b, Palette col) {
    const auto strength=[](const Knot& k) {
        return (1.f-smooth(k.age/k.life))*std::sin(Pi*sat(k.t));
    };
    const float sa=strength(a), sb=strength(b);
    if (sa+sb<.016f) return;
    for (int side=-1;side<=1;side+=2) {
        const auto path=[side](const Knot& k) {
            const float drift=std::sin(k.t*Pi);
            return k.tooth*(float(side)*(.15f+drift*.28f));
        };
        const P fa=a.guard+path(a), fb=b.guard+path(b);
        const P ta=a.edge+path(a)*.53f, tb=b.edge+path(b)*.53f;
        c.glow.quad(fa,fb,tb,ta,plasma(col.rim,.36f,sa),plasma(col.rim,.36f,sb),
                    plasma(col.wake,.42f,sb),plasma(col.wake,.42f,sa));
        c.strip(fa,fb,.035f*sa,.035f*sb,plasma(col.core,3.8f,sa),plasma(col.core,3.8f,sb));
        c.strip(ta,tb,.018f*sa,.018f*sb,plasma(col.rim,2.8f,sa),plasma(col.rim,2.8f,sb));
        c.strip(between(fa,ta,.42f),between(fb,tb,.44f),.01f,.01f,
                plasma(col.rim,1.45f,sa),plasma(col.rim,1.45f,sb));
    }
}

void bladeFlame(Canvas& c, const Edge& a, const Edge& b, U key, float age) {
    Random rnd{key};
    const P start=a.tip-a.spine*rnd.range(.02f,.34f);
    const P side=unit(b.tip-a.tip);
    const float lift=(.21f+age*3.2f)*rnd.range(.48f,1.49f);
    const P curl=side*(rnd.range(.17f,.53f)+age*1.71f);
    const float w=a.thickness*rnd.range(.124f,.33f);
    const P knee=start+Up*(lift*.49f)-curl*.57f+a.spine*(age+.07f);
    const P end=start+Up*lift-curl+a.spine*(.05f+age*1.43f);
    c.billow(start,w*1.58f,w,.45f,.66f,a.power*.95f,key);
    c.billow(knee,w*1.15f,w*1.82f,-.67f,.38f,a.power*.83f,key+53U);
    c.billow(end,w*.74f,w*1.25f,.96f,.08f,a.power*.69f,key+119U);
    c.streak(start,end,w*.49f,plasma(Ember.rim,1.42f,a.power),plasma(Ember.wake,.51f,0.f));
    if (rnd.sample()>.55f) {
        const P ember=end+Up*(age*3.1f+noise(key)*.35f);
        c.streak(ember,ember+curl*.48f-Up*.16f,.039f,
                 plasma(Ember.core,4.7f,a.power),plasma(Ember.wake,.79f,0.f));
    }
    if (age>.042f && noise(key+997U)>.53f)
        c.soot(end+Up*.16f,w*1.41f,w*2.11f,.61f,a.power*.36f,key+61U);
}

// The recurved port on Leech leaves a short thread inside the sweep.
// Keep its ends on the blade side of the guard, even on a miss.
void drawLeech(Canvas& c, const Edge& a, const Edge& b, const Knot& k, Palette col) {
    if (k.index%10!=4) return;
    const float pull=smooth(a.drift/.22f);
    const float power=a.power*pull;
    if (power<.03f) return;
    const P curl=unit(b.tip-a.tip,k.tooth)*(.52f+.26f*pull);
    const P inward=a.spine*(.61f+.69f*pull);
    const P root=a.tip-a.spine*.22f;

    // Sections walk backwards along the stroke and then curl into the
    // next notch. Widen only at the barb and feather the rim on both sides.
    struct Section { float back, drop, width; };
    constexpr std::array<Section,8> profile{{{0,0,0},{.50f,.09f,.29f},{.81f,.24f,.43f},
        {.96f,.43f,.58f},{.92f,.66f,.72f},{.82f,.76f,1.22f},{.61f,.88f,.87f},{.17f,1,0}}};
    const auto at=[&](Section s) { return root-curl*s.back-inward*s.drop; };
    const Mat rim=plasma(col.rim,1.67f,power*.29f);
    const Mat hot=plasma(mix(col.rim,col.core,.79f),2.49f,power);
    P mid=root, offset{};
    const Mat warm=plasma(col.rim,1.65f,power);
    Mat core=warm;
    for (std::size_t i=1;i<profile.size();++i) {
        const P next=at(profile[i]);
        const P end=i+1<profile.size() ? at(profile[i+1]) : next;
        const P w=unit(cross3(end-mid,c.view),c.right)*(.088f*a.thickness*profile[i].width);
        const Mat tip=i<3 ? warm : hot;
        c.glow.quad(mid,mid+offset,next+w,next,core,rim,rim,tip);
        c.glow.quad(mid,next,next-w,mid-offset,core,tip,rim,rim);
        mid=next;
        offset=w;
        core=tip;
    }
}

void drawBlade(Canvas& c, const Knot& a, const Knot& b, Palette col,
               float startT, float endT) {
    const Edge sa(a,startT,endT),sb(b,startT,endT);
    if (sa.power+sb.power<.005f) return;
    // A bright core feeding a broad, translucent, torn sheet. Width is in
    // world metres and stays readable when a boon extends the sword.
    const auto base=[&](const Edge& v) {
        return v.tip-v.spine*(v.thickness*((a.leech ? .65f : 1.01f)+.16f*v.turbulence));
    };
    const auto ridge=[](const Edge& v) {
        return v.tip-v.spine*(v.thickness*(.41f+.13f*v.turbulence));
    };
    const auto hem=[](const Edge& v) {
        return v.tip+v.spine*(v.thickness*(.19f+.086f*v.turbulence));
    };
    const Mat clear=plasma(col.wake,.12f,0.f);
    const auto inside=[&](const Edge& v) {
        return plasma(mix(col.wake,col.rim,.16f+.42f*v.lead),
                      .81f+.52f*v.lead+.26f*v.turbulence,v.power);
    };
    const auto outside=[&](const Edge& v) {
        return plasma(mix(col.rim,col.core,v.lead*.39f),
                      1.09f+1.91f*v.lead+.38f*v.turbulence,v.power);
    };
    const Mat ma=inside(sa),mb=inside(sb),ra=outside(sa),rb=outside(sb);
    c.glow.quad(base(sa),base(sb),ridge(sb),ridge(sa),clear,clear,mb,ma);
    c.glow.quad(ridge(sa),ridge(sb),sb.tip,sa.tip,ma,mb,rb,ra);
    c.glow.quad(sa.tip,sb.tip,hem(sb),hem(sa),ra,rb,clear,clear);
    const U key=hash32(a.serial*5743U+U(a.index)*269U);
    const auto core=[&](const Edge& v) {
        return plasma(mix(col.rim,col.core,v.lead),1.5f+5.86f*v.lead,
                      v.power*(.21f+.79f*v.lead));
    };
    c.strip(sa.tip,sb.tip,.048f*sa.thickness,.048f*sb.thickness,core(sa),core(sb));
    // Leech trades the loose shear filaments for short, recurved barbs.
    if (a.leech) {
        drawLeech(c,sa,sb,a,col);
    } else if (noise(key+61U)>.23f) {
        const P tangent=unit(sb.tip-sa.tip);
        const float reach=.13f+.64f*noise(key+31U);
        const P far=ridge(sa)-tangent*(reach*.99f)-
                    sa.spine*(reach*(.19f+.74f*noise(key+67U)));
        const Mat fire=plasma(col.rim,1.46f,sa.power*.91f);
        c.streak(between(sb.tip,ridge(sb),noise(key+91U)),far,.041f*sa.thickness,fire,clear);
        if (noise(key+87U)>.53f) {
            const P origin=between(sa.tip,hem(sa),noise(key));
            c.streak(origin,origin-tangent*(reach*1.37f)+sa.spine*(.19f*sa.thickness),
                     .019f*sa.thickness,plasma(col.mote,1.63f,sa.power),clear);
        }
    }

    if (a.element==Element::Arc) {
        // Electrical flashover runs just outside the physical blade edge.
        const auto corona=[](const Edge& e, const Knot& k) {
            const float lift=noise(k.serial*99U+U(k.index)*179U)-.5f;
            return e.tip+(e.spine*(.24f+lift*.24f)+k.tooth*(lift*.22f))*e.thickness;
        };
        const P u=corona(sa,a),v=corona(sb,b);
        if (noise(key+631U)>.15f) {
            c.strip(u,v,.013f,.01f,plasma(mix(col.rim,col.core,sa.lead),2.38f,sa.power),
                    plasma(col.rim,2.02f,sb.power));
        }
        if (noise(key+7U)<.132f) {
            const P terminal=between(sa.tip,sa.heel,.51f)+Up*(.45f*noise(key));
            c.bolt(u,terminal,col,.76f,sa.power,key,1);
        }
    } else if (a.element==Element::Fire) {
        if (noise(key+7U)<.76f) bladeFlame(c,sa,sb,key,a.age);
    } else {
        // A second parasite filament cuts a helix through the violet wake.
        const auto tendril=[](const Edge& e,const Knot& k) {
            return e.tip+(e.spine*(std::cos(e.angle)*.28f-.18f)+
                   k.tooth*(std::sin(e.angle)*.29f))*e.thickness;
        };
        const P u=tendril(sa,a),v=tendril(sb,b);
        c.strip(u,v,.024f*sa.thickness,.024f*sb.thickness,
                plasma(col.mote,2.65f,sa.power),plasma(col.mote,2.65f,sb.power));
        if (noise(key+7U)<.3f) {
            const P impulse=(sa.spine*.53f-Up*.47f)*((.31f+noise(key))*sa.thickness);
            const P hook=(sa.tip-sb.tip)*(.69f+noise(key+13U)*1.61f);
            P prev=u;
            for (int i=1;i<=5;++i) {
                const float t=float(i)/5.f;
                const P point=u+impulse*std::sin(t*Pi*.7f)+hook*t*t+
                              a.tooth*(t*.16f*std::sin(sa.angle+t*4.f));
                c.strip(prev,point,(1.2f-t)*.061f,(1.f-t)*.061f,
                        plasma(col.rim,1.83f,sa.power),plasma(col.mote,1.42f,sa.power));
                prev=point;
            }
            c.halo(prev,.061f,plasma(col.mote,1.71f,sa.power),.79f,6);
        }
    }
}

// A broken collar in the plane of the emitter. The interruptions and hot
// leading edges remain readable at grazing angles to the camera.
void collar(Canvas& c, P center, P u, P v, float r, float angle, float width, Palette col, float gain) {
    if (gain<.02f || r<.02f) return;
    for (int i=0;i<3;++i) {
        const float start=angle+Tau*float(i)/3.f;
        const auto rim=[&](float f) {
            const float a=start+1.68f*f;
            return center+u*(r*std::cos(a))+v*(r*std::sin(a));
        };
        P prev=rim(0.f);
        Mat before=plasma(col.rim,1.53f,.21f*gain);
        for (int j=1;j<=6;++j) {
            const float t=float(j)/6.f;
            const P next=rim(t);
            const Mat after=plasma(mix(col.rim,col.core,sq(t)),1.92f,(.21f+.79f*t)*gain);
            c.strip(prev,next,width*(.11f+t),width*(.27f+t),before,after);
            prev=next;
            before=after;
        }
    }
}

void drawHammer(Canvas& c, const Knot& a, const Knot& b, Palette col, float startT, float endT) {
    const Edge p(a,startT,endT), q(b,startT,endT);
    if (p.power+q.power<.008f) return;
    // Travel of the entire piston face. Its normal turns down as the overhand
    // strike lands, so projecting onto a fixed horizontal plane would collapse
    // the wake just when the head is moving fastest.
    struct Stamp {
        P center,x,y;
        Stamp(const Knot& k, const Edge& e) {
            const P shaft=e.tip-k.guard;
            const P side=unit(cross3(k.tooth,shaft),North);
            const float radius=.31f*(.58f+.53f*e.thickness+.44f*e.drift);
            center=e.tip;
            x=cross3(side,k.tooth)*radius;
            y=side*radius;
        }
    };
    const Stamp s(a,p), t(b,q);
    const Mat inner=plasma(col.rim,.72f,p.power), outer=plasma(col.rim,.72f,q.power);
    const Mat clear=plasma(col.wake,.17f,0);
    const U key=U(a.index)*229U+a.serial*593U;
    for (float sign:{-1.f,1.f}) {
        const P u=s.center+s.x*sign, v=t.center+t.x*sign;
        const P w=s.center+s.y*sign, z=t.center+t.y*sign;
        c.glow.quad(s.center,t.center,v,u,inner,outer,clear,clear);
        c.glow.quad(s.center,t.center,z,w,inner,outer,clear,clear);
        c.strip(u,v,.032f*p.thickness,.032f*q.thickness,
                plasma(col.core,3.2f,p.power),plasma(col.core,3.2f,q.power));
        c.strip(w,z,.016f*p.thickness,.016f*q.thickness,
                plasma(col.rim,2.12f,p.power),plasma(col.rim,2.12f,q.power));
        if (a.index%5==1)
            c.streak(u,w,.046f*p.thickness,plasma(col.mote,2.7f,p.power),clear);
    }
    c.streak(s.center,t.center,.13f,plasma(col.rim,1.29f,p.power),plasma(col.rim,1.29f,q.power),1.f);
    if (a.element==Element::Arc && a.index%5==3) {
        c.bolt(s.center-s.x,s.center+s.y*1.45f,col,.54f,p.power,key);
    } else if (a.element==Element::Fire && a.index%2==1) {
        bladeFlame(c,p,q,key,a.age);
    } else if (a.element==Element::Corruption) {
        const auto coil=[](const Stamp& r,const Edge& e) {
            return r.center+r.x*std::cos(e.angle)+r.y*std::sin(e.angle);
        };
        c.strip(coil(s,p),coil(t,q),.037f*p.thickness,.037f*q.thickness,
                plasma(col.mote,2.26f,p.power),plasma(col.mote,2.26f,q.power));
    }
}

void drawEmitter(Canvas& c, const BladePose& pose, const Player& p, Palette col, float pulse) {
    const P tip=pose.tip;
    const bool rail=p.diver==Diver::Sable, cast=p.action==Action::Cast;
    const float release=cast ? diverCastPhase(p.diver) : diverAttackPhase(p.diver,p.combo);
    const float charge=float(p.charge)/3.f;
    const float hold=(cast || (rail && p.action==Action::Attack)) && p.phase<release ?
                     smooth(p.phase/release)*(cast ? 1.f : p.combo==2 ? .65f : .37f) : 0.f;
    const float power=std::max(hold,pose.power);
    c.light(tip,col.rim,1.85f+power*1.75f,.13f+.04f*pulse+.067f*charge+.67f*power);
    c.halo(tip,.11f+.11f*power,plasma(col.rim,1.43f,.52f+.31f*power));
    if (!rail && power>.1f)
        c.star(tip,.32f+power*.27f,col,.66f*power,.42f);
    if (hold<.025f) return;
    const P axis=rail ? unit(tip-P(pose.base)) : P(pose.edge);
    const P u=rail ? P(pose.edge) : unit(cross3(axis,tip-P(pose.base)),East);
    const P v=unit(cross3(axis,u),North);
    const float spin=c.now*10.f;
    const float r=(rail?.13f:.33f)+(1.f-hold)*.38f;
    collar(c,tip,u,v,r,spin,.023f,col,hold);
    if (cast) {
        const P hub=tip+axis*((1.f-hold)*.74f);
        for (int i=0;i<6;++i) {
            const float a=spin+Tau*float(i)/6.f;
            const P arm=u*std::cos(a)+v*std::sin(a);
            c.streak(tip+arm*(r*.28f),hub+arm*(r*2.51f),.039f,
                     plasma(col.core,2.7f,hold),plasma(col.rim,.7f,0));
        }
        c.halo(tip,r*1.73f,plasma(col.rim,1.26f,hold));
    }
}

#include "mote_fx.inl"

void drawTrail(Canvas& c, const Trail& trail, const Player& p) {
    if (!p.active) return;
    if (p.diver==Diver::Mote) {
        mote::staff(c,trail.live,p);
        return;
    }
    const Palette col=energy(p.element);
    for (const Knot* begin=trail.knots.begin();begin<trail.knots.end();) {
        const Knot* end=begin+1;
        while (end<trail.knots.end() && end->serial==begin->serial) ++end;
        for (const Knot* knot=begin+1;knot<end;++knot) {
            const Knot& k=*knot;
            const Knot& prev=*(knot-1);
            if (prev.t>=k.t) continue;
            if (k.dash) drawDash(c,prev,k,energy(k.element));
            else if (p.diver==Diver::Rook) drawHammer(c,prev,k,energy(k.element),begin->t,(end-1)->t);
            else drawBlade(c,prev,k,energy(k.element),begin->t,(end-1)->t);
        }
        begin=end;
    }
    if (p.action==Action::Down) return;
    const P tip=trail.live.tip, base=trail.live.base;
    const float alpha=std::max(0.f,trail.live.power);
    const float pulse=.5f+.5f*std::sin(c.now*8.4f);
    if (p.diver!=Diver::Vesper) {
        drawEmitter(c,trail.live,p,col,pulse);
        return;
    }
    const float cast=p.action==Action::Cast ? smooth(p.phase/.39f)*sat((.6f-p.phase)/.15f) : 0.f;
    const float power=std::max(alpha,cast);
    const P point=between(base,tip,.94f);
    c.light(point,col.rim,2.26f+power*1.47f,.13f+.04f*pulse+power*.71f);
    // The newest metre already has the edge light. Re-illuminate the older
    // part of the cut as it passes over asphalt, away from the actor.
    if (trail.knots.count>=9) {
        const Knot& k=trail.knots.records[trail.knots.count/2];
        const float f=(1.f-smooth(k.age/k.life))*k.width;
        if (!k.dash && len2(k.edge-tip)>2.25f)
            c.light(between(k.edge,k.guard,.14f),energy(k.element).rim,3.86f,1.34f*f);
    }
    c.halo(tip,.105f+power*.18f,plasma(col.rim,1.1f,.53f+power*.47f));
    if (power>.04f) {
        c.strip(base,tip,.075f,.024f,plasma(col.rim,.65f,power),plasma(col.core,1.75f,power));
        c.star(tip,.26f+power*.22f,col,power*.79f,.28f);
    }
    if (cast>.025f) {
        const U key=U(c.now*17.f);
        const P center=lift(p.pos,.95f);
        for (int i=0;i<5;++i) {
            const P far=tip+radial(Tau*float(i)/5.f+c.now*6.f)*(1.26f-cast*.48f)+
                        Up*(noise(U(i)*113U)-.5f);
            c.streak(tip,far,.042f,plasma(col.core,3.9f,cast),plasma(col.rim,.45f,0.f));
        }
        if (p.element==Element::Arc) c.bolt(center,tip,col,.81f,cast,key,1);
        c.halo(tip,.6f,plasma(col.rim,1.3f,cast));
    }
}

#include "reaction_fx.inl"

// Plan both warning passes from the same snapshot. Sparsely spaced attacks,
// other hazard kinds and friendly mines never participate. The only shapes
// shared outright are identical circles. Distinct countdowns always survive.
struct SlamLayer {
    int neighbours{};
    const Hazard* earlier{};
    const Hazard* simultaneous{};
    bool sameEdge{},duplicate{};
    bool dense() const { return neighbours>=2 && earlier; }
    bool covered(const Hazard& h) const {
        return dense() && earlier->radius>=h.radius &&
               lengthSq(earlier->pos-h.pos)<=sq(earlier->radius-h.radius);
    }
    float gain() const {
        return dense() ? 1.f/(1.f+float(neighbours)) : 1.f;
    }
};

struct SlamLayers {
    std::array<SlamLayer,MaxHazards> layers{};
    std::array<int,MaxHazards> order{};
    int count{};

    explicit SlamLayers(const State& s) {
        const int n=std::clamp(s.hazardCount,0,MaxHazards);
        std::array<float,MaxHazards> eta{};
        for (int i=0;i<n;++i) {
            const auto& h=s.hazards[i];
            if (h.kind!=HazardKind::Slam || !h.hostile || !std::isfinite(h.radius) || h.radius<=0.f) continue;
            order[count++]=i;
            eta[i]=std::isfinite(h.duration) && std::isfinite(h.phase) ?
                   std::max(0.f,h.duration)*(1.f-sat(h.phase)) : 0.f;
        }
        if (count<2) return;
        // Compare real time to impact, not fraction of an attack animation.
        // Paint the earliest clock last so a later tint cannot obscure it.
        std::sort(order.begin(),order.begin()+count,[&](int i,int j) {
            if (eta[i]!=eta[j]) return eta[i]>eta[j];
            const auto a=s.hazards[i].id,b=s.hazards[j].id;
            return a!=b ? a>b : i>j;
        });
        for (int k=0;k<count-1;++k) {
            const int i=order[k];
            const auto& h=s.hazards[i];
            auto& layer=layers[i];
            for (int m=k+1;m<count;++m) {
                const int j=order[m];
                const auto& first=s.hazards[j];
                const float d2=lengthSq(h.pos-first.pos);
                const float small=std::min(first.radius,h.radius);
                if (d2>sq(.78f*small)) continue;
                ++layer.neighbours;
                ++layers[j].neighbours;
                // A much smaller attack must not reduce the fill of a large
                // tell. In a mixed stack keep the two scales independent.
                if (small<.78f*std::max(h.radius,first.radius)) continue;
                layer.earlier=&first;
                if (h.radius!=first.radius || h.element!=first.element) continue;
                if (h.pos==first.pos) {
                    layer.sameEdge=true;
                    if (h.duration==first.duration && h.phase==first.phase) layer.duplicate=true;
                }
                // Interior line simplification requires near-identical timing,
                // the same attack duration and the same radius. Never infer an
                // actor from Hazard::id, which identifies only the footprint.
                if (h.duration>0.f && h.duration==first.duration && eta[i]-eta[j]<=3.f*TickDt &&
                    d2<=sq(.52f*small)) layer.simultaneous=&first;
            }
        }
    }
};

// A narrow post-additive rim preserves its hue over friendly violet light.
// Both rails live inside the dangerous footprint. The controller never
// extrapolates past a hazard's last published radius, phase or endpoint.
struct WarningEdge {
    Geo& mesh;
    Mat hot, pale;
    float width;
    bool keyed;
    static float thickness(float r) { return std::min(.113f,.101f*r); }
    WarningEdge(Geo& out, float r, float urgency, bool keyline):mesh(out),
        hot(plasma(Lane.rim,1.35f+.48f*urgency,.976f)),
        pale(plasma(pigment(0xffd296),1.24f+.52f*urgency,.84f+.13f*urgency)),
        width(thickness(r)), keyed(keyline) {}

    void span(P a, P b, P outwardA, P outwardB) const {
        const P i=outwardA*width,j=outwardB*width;
        const float split=keyed ? .51f : .66f;
        const P p=a-i*split,q=b-j*split;
        mesh.quad(a,b,q,p,hot);
        if (keyed) {
            const P x=a-i*.76f,y=b-j*.76f;
            mesh.quad(p,q,y,x,pale);
            mesh.quad(x,y,b-j,a-i,plasma(pigment(0x32101c),.53f,.992f));
        } else mesh.quad(p,q,b-j,a-i,pale);
    }
    void arc(P p, float radius, float start=0.f, float sweep=Tau, float sign=1.f,
             const Hazard* overlap=nullptr) const {
        if (radius<=.001f) return;
        const int n=32+int(std::min(radius,12.f)*8.f);
        const int count=sweep==Tau ? n : (n+1)/2;
        P a=radial(start);
        // Only simplify a span fully inside another near-synchronous
        // impact. Keep the exact edge in orange. Drop its two inside rails
        // where no safe ground lies between them and the neighbouring hit.
        const float inset=overlap ? sq(std::max(0.f,overlap->radius-width)) : 0.f;
        const auto interior=[&](P d) {
            return overlap && len2(p+d*radius-lift(overlap->pos))<inset;
        };
        bool covered=interior(a);
        for (int i=1;i<=count;++i) {
            const P b=radial(start+sweep*float(i)/float(count));
            const bool next=interior(b);
            if (covered && next) {
                const float r=radius-width*.51f;
                mesh.quad(p+a*radius,p+b*radius,p+b*r,p+a*r,plasma(Lane.rim,1.34f,.62f));
            } else span(p+a*radius,p+b*radius,a*sign,b*sign);
            covered=next;
            a=b;
        }
    }
    void lane(P p, P q, float radius) const {
        const P v=q-p;
        if (len2(v)<.0001f) { arc(p,radius); return; }
        const P side=unit(cross3(v,Up));
        const float angle=std::atan2(v.z,v.x);
        arc(p,radius,angle+Pi*.5f,Pi);
        arc(q,radius,angle-Pi*.5f,Pi);
        for (P n : {side,-side}) span(p+n*radius,q+n*radius,n,n);
    }
};

// The timer begins clear of the fixed rails, even in its first frame.
// The outside rail alone represents the hit radius.
float slamCountdown(float radius,float phase) {
    const float inset=WarningEdge::thickness(radius)+std::min(.076f,.06f*radius);
    return (radius-inset)*(1.f-phase);
}

// Saturated additive light can erase the timer. Put a fine dark keyline
// under the warm thread in the depth-tested alpha pass after the flames.
void slamClock(Geo& out, const Hazard& h,const SlamLayer& layer) {
    if (layer.duplicate) return;
    const P p=lift(h.pos);
    const float r=h.radius, phase=sat(h.phase);
    const float inside=r-WarningEdge::thickness(r);
    const float remaining=slamCountdown(r,phase);
    const float timer=std::min(.016f,.25f*remaining);
    const float w=std::min({timer+.025f,remaining,inside-remaining});
    const bool paint=!layer.covered(h);
    const bool quiet=layer.dense() && layer.simultaneous;
    const float gain=layer.gain();
    const Mat center=plasma(pigment(0xc71c28),.51f,gain*(.15f+.04f*phase));
    const Mat edge=plasma(pigment(0xe32921),.65f,.27f+.07f*phase);
    const Mat shadow=plasma(pigment(0x390d16),.58f,quiet?.61f:.992f);
    const Mat hand=plasma(pigment(0xffb456),1.33f,quiet?.73f:.94f);
    // Reduce red only where another footprint backs it. A protruding
    // crescent still receives full-strength paint at its exposed edge.
    const auto tint=[&](P d) {
        if (!layer.dense() || !paint) return edge;
        const float distance=mag(p+d*inside-lift(layer.earlier->pos));
        const float exposed=smooth((distance-layer.earlier->radius+.055f)/.11f);
        return plasma(edge.color,edge.emission,(.27f+.07f*phase)*lerp(gain,1.f,exposed));
    };
    const int n=32+int(std::min(r,12.f)*8.f);
    P a=East;
    Mat before=tint(a);
    for (int i=1;i<=n;++i) {
        const P b=radial(Tau*float(i)/float(n));
        if (paint) {
            const Mat after=tint(b);
            out.tri(p,p+a*inside,p+b*inside,center,before,after);
            before=after;
        }
        if (remaining>.005f) {
            const auto band=[&](float d,Mat m) {
                out.quad(p+a*(remaining-d),p+b*(remaining-d),
                         p+b*(remaining+d),p+a*(remaining+d),m);
            };
            band(w,shadow);
            band(timer,hand);
        }
        a=b;
    }
}

// Orange means incoming damage. Chartreuse marks caustic projectiles.
// A second ring collapsing onto the center is the time remaining before impact.
void slam(Canvas& c, const Hazard& h,const SlamLayer& layer) {
    if (layer.duplicate) return;
    const P p=lift(h.pos);
    const float r=h.radius;
    const float f=sat(h.phase);
    const float closing=smooth((f-.68f)/.32f);
    const int n=r<1.5f ? 28 : 48;
    const float gain=layer.gain();
    if (!layer.covered(h))
        c.disc(p,r,plasma(Lane.wake,.22f,gain*(.22f+f*.38f)),
               plasma(Lane.rim,.36f,gain*(.55f+closing*.32f)),n);
    if (!layer.sameEdge)
        c.ring(p,r-.029f,.031f+closing*.012f,plasma(Lane.rim,.71f+1.1f*f,gain),n);
    if (!(layer.dense() && layer.simultaneous))
        c.ring(p,slamCountdown(r,f),.018f,plasma(Lane.mote,1.34f,.78f),n);
    // Leave arrows and a pool of reflected light on the most urgent
    // footprint. Other timers remain in the post-additive clock pass.
    if (layer.dense() || layer.sameEdge) return;
    for (int i=0;i<6;++i) {
        const float angle=Tau*(float(i)/6.f)+.29f;
        const P d=radial(angle), side=cross3(d,Up);
        const P from=p+d*(r-.075f);
        const float reach=std::min(.43f,r*.22f);
        c.glow.tri(from-side*.083f,from+side*.083f,from-d*reach,
                   plasma(Lane.mote,1.8f),plasma(Lane.mote,1.8f),plasma(Lane.core,1.2f,.12f));
    }
    if (f>.68f)
        c.light(p+Up*.29f,Lane.rim,r*1.45f,.6f*closing);
}

void beam(Canvas& c, const Hazard& h) {
    const P p=lift(h.pos),q=lift(h.to);
    const P v=unit(q-p);
    const P d=cross3(v,Up);
    const float r=h.radius;
    const float angle=std::atan2(v.z,v.x);
    const float f=sat(h.phase);
    const float last=smooth((f-.67f)/.33f);
    // Hold the lane in vermilion through the final flash. A white/pink edge
    // would merge into the violet sword and friendly vortex at the deadline.
    const Mat rim=plasma(Lane.rim,.89f+f*.65f);
    const Mat fill=plasma(Lane.wake,.19f+last*.12f);
    c.glow.quad(p+d*r,q+d*r,q-d*r,p-d*r,fill);
    c.arc(p,r,.034f,angle+Pi*.5f,Pi,rim,22);
    c.arc(q,r,.034f,angle-Pi*.5f,Pi,rim,22);
    for (int side : {-1,1}) {
        const P w=d*(float(side)*r);
        c.line(p+w,q+w,.041f,rim);
        const P squeeze=w*(1.f-f);
        c.line(p+squeeze,q+squeeze,.015f,plasma(Lane.mote,1.59f));
    }
    const int count=std::clamp(int(mag(q-p)*.97f),2,14);
    for (int i=0;i<count;++i) {
        const float t=(float(i)+std::fmod(f*4.f,1.f))/float(count);
        const P tip=between(p,q,t);
        const float s=.25f+last*.15f;
        const Mat ink=plasma(Lane.core,1.81f,sat(std::min(t,1.f-t)*7.f));
        c.line(tip,tip-(v+d)*s,.036f,ink);
        c.line(tip,tip-(v-d)*s,.036f,ink);
    }
    c.light(between(p,q,f)+Up*.6f,Lane.rim,2.f,.54f+last);
}

void projectile(Canvas& c, const Hazard& h) {
    const Palette col=h.hostile ? hostileBolt(h.element) : energy(h.element);
    const P p=lift(h.pos,.77f);
    const P v=unit(lift(h.vel,0.f),unit(lift(h.to-h.pos,0.f)));
    const P d=cross3(v,Up);
    const float r=std::clamp(h.radius,.13f,.58f);
    const float pulse=c.now*18.f+float(h.id%121U);
    const float length=std::clamp(ml::length(h.vel)*.097f,.72f,2.32f);
    const P tail=p-v*length;
    const Mat core=plasma(col.core,6.42f),rim=plasma(col.rim,2.62f);
    c.opaque.ellipsoid(p,{.63f*r,.63f*r,.63f*r},rim,7,4);
    c.halo(p,r*1.48f,plasma(col.rim,1.37f));
    c.streak(p+v*(r*.49f),tail,r*.7f,core,plasma(col.wake,1.f,0.f));
    for (int side : {-1,1}) {
        const P offset=(d*std::cos(pulse)+Up*std::sin(pulse))*(r*.7f*float(side));
        const P knee=p-v*(length*.37f)+offset;
        c.strip(p,knee,r*.2f,r*.1f,rim,rim);
        c.strip(knee,tail,r*.1f,.001f,rim,plasma(col.rim,1.f,0.f));
    }
    c.ring(lift(h.pos),h.radius,.017f,plasma(h.hostile ? Lane.rim : col.rim,1.18f),16);
    c.light(p,col.rim,1.85f,.93f);
}

void wave(Canvas& c, const Hazard& h) {
    const Palette col=h.hostile ? Lane : energy(h.element);
    const P p=lift(h.pos);
    const float r=h.radius*sat(h.phase);
    const int n=r>5.f ? 72 : 42;
    c.ring(p,r,.42f,plasma(col.wake,.64f),n);
    c.ring(p,r+.39f,.031f,plasma(col.rim,2.64f),n);
    c.ring(p,r-.39f,.025f,plasma(col.core,1.9f),n);
    Random rnd{h.id};
    for (int i=0;i<n;++i) {
        const float a=Tau*float(i)/float(n);
        const P d=radial(a);
        const P start=p+d*(r+rnd.range(-.21f,.36f));
        const P end=start-d*.34f+Up*rnd.range(.11f,.63f);
        c.streak(start,end,rnd.range(.04f,.17f),plasma(col.rim,1.87f),plasma(col.rim,.55f,0.f));
        if (i%(n/4)==0) c.light(start+Up*.2f,col.rim,2.f,.67f);
    }
}

// A cast and its persistent field share ignition points, independently of
// event delivery cadence and entity IDs. Six or seven vents leave dark gaps.
struct Furnace {
    P center;
    float radius;
    U seed;
    int count;
    Furnace(P p, float r):center(p),radius(r) {
        seed=hash32(U(int(p.x*8.f))*269U+U(int(p.z*8.f))*733U);
        count=5+int(seed%4U);
    }
    P axis(int i) const {
        const float u=(float(i)+noise(seed+U(i)*173U)*.64f)/float(count);
        return radial((u+noise(seed))*Tau);
    }
    P vent(int i) const {
        const float offset=.52f+.37f*noise(seed+U(i)*117U);
        return center+axis(i)*(offset*radius);
    }
};

// A rolling sheet of partly ignited gas. Hot material tears off the thin
// side of the curl and cools separately. All points follow the same cycle
// so a barb can break free without jumping as the fire moves.
void flameJet(Canvas& c, P root, P tip, float w, float time, float f, U key) {
    if (f<.009f) return;
    const float sign=(key&1U) ? 1.f : -1.f;
    const P width=c.right*(w*sign);
    const float phase=Tau*noise(key)+time*7.32f;
    const float eddy=std::sin(phase);
    const float heat=.39f+.61f*f;
    const P plume=tip+Up*(.12f+.21f*heat)+width*(eddy*.57f);
    c.billow(root+Up*.082f,w*1.48f,w*.88f,eddy*.46f,.79f,.69f*f,key);
    const Mat clear=plasma(Ember.wake,.56f,0.f);
    Mat previous=clear;
    P a{},b{},m{},fork{};
    constexpr int segments=7;
    for (int i=0;i<=segments;++i) {
        const float t=float(i)/float(segments);
        const float roll=std::sin(phase-8.6f*t);
        const float ripple=std::sin(phase*2.13f-16.41f*t);
        const float bend=roll*(.12f+.38f*t)+.22f*eddy+.19f*ripple;
        const float r=(.53f+.67f*noise(key+U(i)*127U))*(1.f-.98f*t*t);
        const float hot=1.f-smooth(t*1.53f);
        const P p=between(root,plume,t)+width*(bend*t);
        const P left=p-width*(r*(1.f+.17f*roll))+Up*(r*w*.31f*ripple);
        const P right=p+width*(r*(.57f-.21f*roll))-Up*(r*w*.26f*roll);
        const P spine=p+width*(.27f*r*roll);
        const Color color=mix(pigment(0xff3106),pigment(0xffc850),hot);
        const Mat lit=i ? plasma(color,.84f+1.03f*hot,f*(1.f-t*t)) : clear;
        if (i) {
            c.glow.quad(a,m,spine,left,clear,previous,lit,clear);
            c.glow.quad(m,b,right,spine,previous,clear,clear,lit);
        }
        if (i==2) fork=between(spine,left,.34f);
        if (i==3) {
            const P knee=between(m,spine,.71f)-width*(.66f+.22f*eddy);
            const P tail=between(knee,plume,.69f)-width*(.5f-.37f*roll);
            c.streak(fork,knee,w*.31f,plasma(Ember.rim,1.81f,f),plasma(Ember.rim,1.01f,f),.57f);
            c.streak(knee,tail,w*.18f,plasma(Ember.mote,1.08f,f),clear);
            if (key&2U) c.billow(knee,w*.86f,w*.98f,.56f*roll,.23f,.39f*f,key+53U);
        }
        if (i>0 && i<=4) {
            const float q=1.f-.22f*float(i);
            const float narrow=.083f+.022f*eddy;
            c.strip(m,spine,i==1?.002f:w*(q+.22f)*narrow,w*q*narrow,
                    plasma(mix(Ember.rim,Ember.core,q),2.94f,i==1?0.f:f*q),
                    plasma(mix(Ember.rim,Ember.core,q*.79f),2.17f,f*q));
        }
        a=left; b=right; m=spine; previous=lit;
    }
    // Windborne carbon flakes have opaque silhouettes against the hot gas.
    const P ash=plume+Up*(.12f+time*.55f)-width*(.67f+.43f*eddy);
    const float r=w*.081f*f;
    const P vx=c.right*r,vy=c.up*(r*(1.18f+.71f*eddy));
    const Mat soot(pigment(0x1e1110),.02f,Surface::Metal);
    const Mat coal(Ember.wake,.84f*f,Surface::Metal);
    c.opaque.tri(ash-vx,ash+vy,ash+vx,soot,soot,coal);
    c.strip(ash+width*.91f,ash+width*1.08f-Up*.17f,.013f,.002f,
            plasma(Ember.mote,3.18f,f),plasma(Ember.wake,.69f,0.f));
}

void firePool(Canvas& c, const Hazard& h, bool reduced) {
    // A fire jet can project across the face even when it is a metre
    // behind the boots. Sample the vent and each plume in camera space
    // before tessellating them. Never dim a hostile footprint.
    const auto space=[&](P p) {
        return !h.hostile && c.invSpine>0.f ? c.clearance(p,1.2f,1.96f) : 1.f;
    };
    const float heat=(.32f+.68f*sat((1.f-h.phase)*7.f))*
                     (h.hostile ? 1.f : 1.f-.65f*smooth(h.phase*h.duration/.4f));
    const Furnace fire(lift(h.pos),h.radius);
    for (int i=0;i<fire.count;++i) {
        const P center=fire.vent(i),d=fire.axis(i),side=cross3(d,Up);
        const U key=hash32(fire.seed+U(i)*307U);
        const float arc=std::atan2(d.z,d.x);
        const float beat=.5f+.5f*std::sin(c.now*7.41f+float(i)*37.f);
        const float life=heat*(.08f+.92f*space(center+Up*.61f));
        c.light(center+Up*.61f,Ember.rim,2.73f,(.96f+beat*.49f)*life);
        c.disc(center,.77f+.39f*beat,plasma(Ember.wake,.7f,life*.65f),
               plasma(Ember.rim,.16f,0.f),17);
        Random rnd{key};
        // Fractured line of embers suggests the affected area without a
        // translucent disk or the clean border reserved for enemy telegraphs.
        for (int j=0;j<(reduced?3:6);++j) {
            const float angle=arc+rnd.range(-.42f,.42f);
            const P a=fire.center+radial(angle)*fire.radius;
            const float width=rnd.range(.011f,.031f);
            const float radius=fire.radius*rnd.range(.943f,1.f);
            c.arc(fire.center,radius,width,angle,
                  rnd.range(.042f,.21f),plasma(Ember.rim,1.27f,(.57f+.29f*beat)*life),6,true);
            const float fraction=rnd.range(.29f,.77f);
            const P end=between(a,center,fraction);
            const P offset=side*rnd.range(-.25f,.25f);
            const P mid=between(a,end,.57f)+offset;
            c.strip(a,mid,width*.19f,width,plasma(Ember.wake,.91f,life*.26f),
                    plasma(Ember.rim,1.47f,life*.83f));
            c.strip(mid,end,width,.006f,plasma(Ember.mote,.83f,life*.69f),plasma(Ember.wake,.62f,0.f));
        }
        const int vents=reduced ? 2 : 5+int(key%4U);
        for (int j=0;j<vents;++j) {
            const U id=hash32(key+U(j)*973U);
            const float time=rnd.cycle(c.now,.93f,2.16f);
            const P lean=side*rnd.range(-.72f,.69f);
            const P root=center+lean+d*rnd.range(-.41f,.23f);
            const float y=(.28f+1.51f*time)*rnd.range(.61f,1.39f);
            const float roll=std::sin(time*5.7f+arc+float(j)*.7f);
            const P drift=East*(.37f*time)+side*(.2f*roll);
            const P tip=root+Up*(y*.87f)+drift-d*(.09f*time);
            const float f=std::sin(Pi*time)*heat*space(between(root,tip,.44f));
            const float w=rnd.range(.21f,.45f)*(.43f+.57f*f);
            flameJet(c,root,tip,w,time,f,id);
            if (j%2==0) {
                const P soot=tip+drift*.62f+Up*(.13f+time);
                c.soot(soot,w*2.29f,w*2.57f,.47f*roll,f*.76f,id+215U);
                if (j==0) c.soot(soot+drift+Up*.41f,w*2.43f,w*2.1f,.25f,
                                  f*.51f,id+381U,Canvas::Ash);
            }
        }
    }
}


// A tendon is a connected, variable-width dark ribbon with asymmetric
// bioluminescent lips. Use a central derivative so adjacent sections meet,
// including at the tight hooks around the eye.
template<std::size_t N>
void tendon(Canvas& c, const std::array<P,N>& points, float base, float opacity, U key) {
    if (opacity<.01f) return;
    const float clock=c.now*1.27f+noise(key)*3.f;
    const bool vein=(key%4U)==0;
    P across=c.right,upper{},lower{};
    float prevWidth=0.f;
    const Mat dark=plasma(pigment(0x0b0416),1.f,.96f*opacity);
    const Mat bruise=plasma(pigment(0x23082b),1.f,.87f*opacity);
    for (std::size_t i=0;i<N;++i) {
        const float t=float(i)/float(N-1);
        const P q=points[i];
        const P tangent=unit(points[std::min(N-1,i+1)]-points[i?i-1:i]);
        P axis=unit(cross3(tangent,c.view),across);
        if (i && dot3(axis,across)<0.f) axis=-axis;
        const float noiseAt=noise(key+U(i)*347U);
        const float bead=std::abs(std::remainder(clock+1.16f*t,1.f));
        const float pulse=sq(sat(1.f-7.9f*bead));
        const float swell=.91f+.26f*std::sin(t*18.f+clock)+.23f*noiseAt+.36f*pulse;
        const float w=base*(1.f-.97f*sq(t))*swell;
        const P hi=q+axis*w,lo=q-axis*(w*.81f);
        if (i) {
            if (c.smoke)
                c.smoke->quad(upper,lower,lo,hi,bruise,dark,dark,bruise);
            const Color edge=vein ? mix(Blight.rim,Blight.mote,pulse) :
                                    mix(Blight.wake,Blight.core,.12f+.36f*pulse);
            const Mat lit=plasma(edge,1.29f+pulse*2.15f,opacity*(.58f+.24f*noiseAt));
            c.strip(upper,hi,prevWidth*.18f,w*.18f,lit,lit);
            c.streak(upper,hi,prevWidth*.74f,plasma(Blight.wake,.67f,opacity*.45f),
                     plasma(Blight.rim,.68f,opacity*.41f),.78f);
            if (noiseAt>.37f) {
                const Mat lip=plasma(Blight.rim,1.47f,opacity*(.42f+.37f*pulse));
                c.strip(lower,lo,prevWidth*.069f,w*.069f,lip,lip);
            }
            if (noiseAt>.81f && i+2<N) {
                const P bend=lo-axis*w*2.2f+tangent*base*1.32f;
                const P tip=bend+tangent*base*1.77f+axis*base*.6f;
                const Mat spur=plasma(Blight.rim,1.54f,.74f*opacity);
                c.strip(lo,bend,w*.29f,w*.13f,lit,spur);
                c.strip(bend,tip,w*.13f,.001f,spur,plasma(Blight.core,.79f,.21f*opacity));
            }
            if (pulse>.74f && vein && w>.06f)
                c.halo(hi,w*.91f,plasma(Blight.mote,2.15f,opacity*pulse),.72f,6);
        }
        across=axis;
        upper=hi;
        lower=lo;
        prevWidth=w;
    }
}

void corruption(Canvas& c, const Hazard& h) {
    const P p=lift(h.pos);
    const float r=h.radius;
    const float life=.27f+.73f*sat((1.f-h.phase)*6.f);
    const float drift=c.now*.93f+float(h.id%137U);
    constexpr int arms=7;
    for (int i=0;i<arms;++i) {
        const U key=hash32(h.id*427U+U(i)*307U);
        const float twist=noise(key)*Tau;
        const float pulse=drift+twist;
        const float offset=Tau*float(i)/float(arms)+twist*.073f+drift*.64f;
        const float extent=.68f+noise(key+91U)*.31f;
        std::array<P,32> path{};
        for (std::size_t j=0;j<path.size();++j) {
            const float t=float(j)/float(path.size()-1);
            const float wave=std::sin(t*11.f+pulse*2.8f);
            const float angle=offset+(1.f-t)*(1.98f+.78f*std::cos(twist))+
                              wave*.101f+std::sin(t*6.5f+pulse)*.17f;
            const float radius=r*extent*(.033f+t*.96f);
            const float height=.08f+.74f*sq(1.f-t)+sq(.5f+.5f*wave)*.36f;
            path[j]=p+radial(angle)*radius+Up*height;
        }
        tendon(c,path,.092f+noise(key+339U)*.087f,life,key);
        const float angle=offset+.1f*std::sin(pulse);
        c.arc(p,r,.012f,angle,.26f+noise(key+877U)*.18f,
              plasma(Blight.rim,1.12f,life*.72f),9,true);
        const P end=path.back();
        c.soot(end,.55f,.46f,std::sin(pulse)*.4f,life*.46f,key,Canvas::Ash);
        if (i%3==1) c.light(path[19],Blight.rim,2.7f,life*.64f);
    }
    Random rnd{h.id};
    for (int i=0;i<86;++i) {
        const float angle=rnd.sample()*Tau+drift;
        const float t=rnd.cycle(c.now,.67f,1.72f);
        const float radius=r*(1.f-t*.87f)*rnd.range(.48f,1.f);
        const P pos=p+radial(angle)*radius+Up*(t*rnd.range(.32f,1.42f));
        const P tail=pos+cross3(radial(angle),Up)*.23f;
        c.strip(pos,tail,.025f,0.f,plasma(i%4?Blight.rim:Blight.mote,1.74f,life*std::sin(t*Pi)),
                plasma(Blight.rim,.31f,0.f));
    }
    const P eye=p+Up*.83f;
    const float pulse=.5f+.5f*std::sin(c.now*8.1f);
    c.soot(eye,1.06f,.98f,.16f,life*.84f,h.id,Canvas::Ash);
    c.soot(eye,.64f,.58f,-.11f,life*.94f,h.id+47U,Canvas::Ash);
    c.halo(eye,.73f+.24f*pulse,plasma(Blight.wake,.56f,.43f*life),.85f,13);
    c.star(eye,.42f+.23f*pulse,Blight,.59f*life,.49f);
    c.light(eye,Blight.rim,r*1.1f,life*(.91f+.26f*std::sin(c.now*9.f)));
}

// Sable leaves a friendly trap where the slide started. Its six low ceramic
// contacts are reconstructed from the snapshot, including for late joiners.
void tripwire(Canvas& c, const Hazard& h) {
    const P hub=lift(h.pos)+Up*.045f;
    const float start=noise(h.id)*Tau;
    const float time=sat(h.phase)*h.duration;
    const float pulse=1.f-smooth(std::fmod(time,.30f)/.19f);
    const float life=1.f-smooth((h.phase-.85f)/.15f);
    const Mat ceramic(pigment(0x37415a),.07f,Surface::Metal);
    const Mat wire=plasma(Arc.rim,1.8f,(.46f+.48f*pulse)*life);
    for (int i=0;i<6;++i) {
        const float angle=start+Tau*float(i)/6.f;
        const P d=radial(angle), side=cross3(d,Up);
        const P point=hub+d*(h.radius*.90f);
        c.opaque.obox(point,d*.087f,Up*.046f,side*.059f,ceramic);
        c.halo(point+Up*.051f,.133f,plasma(Arc.core,2.14f,life));
        c.line(point,hub+radial(angle+Tau/3.f)*(h.radius*.90f),.011f,wire);
        if (i%2==0) c.bolt(point+Up*.06f,hub+Up*.21f,Arc,.52f,.58f*pulse*life,
                           h.id+U(i)*53U+U(time*23.f));
    }
    c.light(hub+Up*.36f,Arc.rim,h.radius*1.28f,(.37f+.67f*pulse)*life);
}

void pool(Canvas& c, const Hazard& h) {
    if (!h.hostile) {
        if (h.kind==HazardKind::Pool && h.element==Element::Arc) tripwire(c,h);
        else corruption(c,h);
        return;
    }
    const P p=lift(h.pos);
    const float r=h.radius;
    const float life=.47f+.53f*sat((1.f-h.phase)*6.f);
    const float drift=c.now*.98f+float(h.id%137U);
    c.disc(p,r,plasma(Lane.wake,.132f,life),plasma(Lane.rim,.235f,life),56);
    c.ring(p,r,.044f,plasma(Lane.rim,1.11f,life),64);
    for (int i=0;i<4;++i) {
        const float offset=Tau*float(i)/4.f+drift;
        const P d=radial(offset-drift*.72f);
        const P anchor=p+d*(.86f*r);
        const P side=cross3(d,Up);
        c.glow.tri(anchor+side*.11f,anchor-side*.11f,anchor-d*.32f,plasma(Lane.core,1.44f,life));
        c.arc(p,r*.64f,.033f,offset,.89f,plasma(Lane.rim,1.73f,life*.61f),11,true);
    }
    Random rnd{h.id};
    for (int i=0;i<13;++i) {
        const float angle=rnd.sample()*Tau+drift;
        const float t=rnd.cycle(c.now,.67f,1.72f);
        const float radius=r*(1.f-t*.47f)*rnd.range(.48f,1.f);
        const P pos=p+radial(angle)*radius+Up*(t*rnd.range(.32f,1.42f));
        c.strip(pos,pos-Up*.23f,.032f,0.f,plasma(Lane.mote,1.92f,life*std::sin(t*Pi)),
                plasma(Lane.rim,.31f,0.f));
    }
    c.light(p+Up*.74f,Lane.rim,r*1.1f,life*(1.14f+.24f*std::sin(c.now*9.f)));
}


void drawHazard(Canvas& c, const Hazard& h, bool crowded, bool reduced,const SlamLayer& layer) {
    if (!std::isfinite(h.radius) || h.radius<=0.f) return;
    switch (h.kind) {
        case HazardKind::Slam:
            if (h.hostile) slam(c,h,layer);
            else mine(c,h,crowded);
            break;
        case HazardKind::Beam: beam(c,h); break;
        case HazardKind::Bolt: projectile(c,h); break;
        case HazardKind::Shockwave: wave(c,h); break;
        case HazardKind::Fire: firePool(c,h,reduced && !h.hostile); break;
        case HazardKind::Pool:
        case HazardKind::Corruption: pool(c,h); break;
    }
}
bool hasMuzzle(const Enemy& e) {
    return e.kind==EnemyKind::Spitter || e.kind==EnemyKind::Gunner ||
           e.kind==EnemyKind::Drone || lobber(e.kind) ||
           (e.kind==EnemyKind::Boss && (e.pattern==1 || e.bossForm!=BossForm::Guardian));
}

bool meleeSocket(EnemyKind kind) {
    return kind==EnemyKind::Raider || kind==EnemyKind::Breaker || kind==EnemyKind::Warden ||
           kind==EnemyKind::Skater || kind==EnemyKind::Leech;
}

void drawEnemyVfx(Canvas& c, const Enemy& e, Tyrant tyrant) {
    if (e.action==EnemyAction::Dead) return;
    if (e.kind==EnemyKind::Elite) eliteAura(c,e);
    if (lobber(e.kind) && e.action==EnemyAction::Windup) {
        empThrow(c,e);
    } else if (e.kind==EnemyKind::Boss && e.bossForm!=BossForm::Guardian &&
               (e.pattern!=1 || e.bossForm==BossForm::Whiteout || e.bossForm==BossForm::Maelstrom) &&
               e.action==EnemyAction::Windup) {
        huntCharge(c,e);
    } else if (hasMuzzle(e) && e.action==EnemyAction::Windup) {
        const P muzzle=monsterMuzzle(e,c.now,tyrant);
        const P origin=lift(e.pos), target=lift(e.target);
        const P aim=target-origin;
        const bool boss=e.kind==EnemyKind::Boss;
        const bool gunner=e.kind==EnemyKind::Gunner, drone=e.kind==EnemyKind::Drone;
        const Palette col=gunner || drone ? Lane : boss ? huntInk(e.bossForm) : Bile;
        const float f=sat(e.phase);
        if (drone) {
            // The live Beam already supplies the exact, wall-clipped lane.
            // Fold three charge vanes into the emitter along the firing axis.
            const P side=cross3(radial(e.yaw),Up);
            for (int i=0;i<3;++i) {
                const float a=Tau*float(i)/3.f+f*3.52f;
                const P vane=side*std::cos(a)+Up*std::sin(a);
                c.streak(muzzle,muzzle+vane*(.67f-.46f*f),.06f,
                         plasma(col.core,2.67f,.32f+.68f*f),plasma(col.rim,.36f,0));
            }
        } else {
            // Mirror release() and releaseHunt(). Hits end on collision or
            // expiry. The legacy Spitter and Guardian travel past Hazard::to.
            const float travel=gunner ? 14.f : !boss ? 9.8f*2.35f :
                               e.bossForm==BossForm::Guardian ? 8.7f*2.35f : 17.f;
            const float offset=e.radius*.5f;
            const float focus=std::clamp(mag(aim)-offset,.74f,travel-.36f);
            const int halfFan=boss ? 2+std::clamp(e.stage,0,2) : gunner ? 1 : 0;
            const Mat root=plasma(Lane.rim,.84f,.39f+f*.48f);
            const Mat hot=plasma(Lane.rim,1.29f,.74f+f*.26f);
            const Mat dim=plasma(Lane.rim,.83f,.23f+.28f*f);
            for (int i=-halfFan;i<=halfFan;++i) {
                const P direction=radial(e.yaw+float(i)*(Pi/15.f));
                const P start=origin+direction*offset;
                const P mark=start+direction*focus;
                const P end=start+direction*travel;
                // One tether avoids stacking nine white lines at the bore.
                if (!i) c.streak(muzzle,start,.047f,plasma(col.rim,1.81f,.39f+.47f*f),root,.42f);
                const P side=cross3(direction,Up);
                const P a=side*.019f,b=side*.028f,d=side*.012f;
                c.glow.quad(start-a,start+a,mark+b,mark-b,root,root,hot,hot);
                // A soft extension is a direction guide, never a locked
                // lane like a Beam. Leave the target distance brightest.
                const P tail=between(mark,end,.35f);
                c.glow.quad(mark-b,mark+b,tail+a,tail-a,hot,hot,dim,dim);
                const Mat clear=plasma(Lane.rim,.58f,0);
                c.glow.quad(tail-a,tail+a,end+d,end-d,dim,dim,clear,clear);
                const P dot=between(start,mark,.16f+f*.84f);
                c.line(dot,dot-direction*std::min(.36f,focus*.16f),.029f,plasma(col.core,1.69f,f));
            }
        }
        c.star(muzzle,(boss?.82f:.44f)*(.44f+f*.56f),col,f,.21f);
        c.light(muzzle,col.rim,boss ? 3.9f : 1.86f,1.08f*f);
    } else if (meleeSocket(e.kind) && e.action==EnemyAction::Windup) {
        // The blade heel, shield and lowest drum tooth brighten during the rush.
        // Their live slam discs remain the only measure of damaging area.
        const float f=smooth((e.phase-.5f)*2.f);
        const P contact=monsterMuzzle(e,c.now,tyrant);
        const float size=e.kind==EnemyKind::Breaker ? .38f : e.kind==EnemyKind::Warden ? .34f : .25f;
        if (e.kind==EnemyKind::Warden)
            c.streak(contact,contact+Up*.63f,.091f,plasma(Lane.core,2.33f,f),plasma(Lane.rim,.83f,0));
        if (e.kind==EnemyKind::Skater || e.kind==EnemyKind::Leech) {
            const P axis=radial(e.yaw), side=cross3(axis,Up);
            const Palette ink=e.kind==EnemyKind::Skater ? RimeShell : SurgeShell;
            for (float sign:{-1.f,1.f}) {
                const P claw=side*(sign*.18f);
                c.streak(contact+claw,contact+claw*1.7f-axis*(.4f+.33f*f),.039f,
                         plasma(ink.core,2.44f,f),plasma(ink.rim,1.f,0));
            }
        }
        c.halo(contact,size,plasma(Lane.rim,2.32f,f));
        c.halo(contact,size*.31f,plasma(Lane.core,3.13f,f));
    }
    if (e.burning<=0.f && e.corrupted<=0.f) return;
    const float height=monsterHeight(e,tyrant);
    const float radius=std::max(.31f,e.radius);
    const P center=lift(e.pos);
    Random rnd{e.id+555U};
    if (e.burning>0.f) {
        const float intensity=sat(e.burning*5.f);
        const int n=e.kind==EnemyKind::Boss ? 15 : 6;
        for (int i=0;i<n;++i) {
            const float t=rnd.cycle(c.now,1.9f,3.2f);
            const P normal=radial(rnd.sample()*Tau);
            const P a=center+normal*(radius*.88f)+Up*((.27f+t*.46f)*height);
            const P b=a+Up*(.41f*t+.14f)+normal*(.18f*t);
            const float f=std::sin(Pi*t)*intensity;
            c.streak(a,b,.14f,plasma(Ember.rim,2.1f,f),plasma(Ember.wake,.81f,0.f));
            c.line(b,b+Up*.058f,.012f,plasma(Ember.mote,3.f,f));
        }
        c.light(center+Up*(height*.5f),Ember.rim,radius*1.74f+.68f,intensity*.52f);
    }
    if (e.corrupted>0.f) {
        const float f=sat(e.corrupted*5.f);
        P prev{};
        for (int i=0;i<=24;++i) {
            const float t=float(i)/24.f;
            const float angle=t*Tau*1.34f+c.now*2.69f+float(e.id%71U);
            const P q=center+radial(angle)*(radius*1.08f)+Up*((.19f+t*.67f)*height);
            if (i) {
                const Mat col=plasma(i%5 ? Blight.rim : Blight.mote,2.03f,f*std::sin(Pi*t));
                c.strip(prev,q,.014f,.021f,col,col);
            }
            prev=q;
        }
    }
}

constexpr Palette Signal{pigment(0xfff9de),pigment(0xffc565),pigment(0xfa6921),pigment(0xff9834)};

void drawPickup(Canvas& c, const Pickup& pickup, float healGain, float healScale) {
    const bool heal=pickup.kind==PickupKind::Heal;
    if (heal && healScale<.01f) return;
    const bool cache=pickup.kind==PickupKind::Cache;
    const float gain=heal ? healGain*healScale : 1.f;
    const Palette col=cache ? Signal : (heal ? Mend : Arc);
    const float offset=float(pickup.id%43U);
    const float spin=c.now*1.5f+offset;
    const float pulse=.5f+.5f*std::sin(3.44f*c.now+offset);
    const P p=lift(pickup.pos);
    const P core=p+Up*(cache ? .72f+.087f*pulse : .39f+.098f*pulse);
    const float r=cache ? .77f : .35f*(heal?healScale:1.f);
    const Mat rim=plasma(col.rim,1.89f*gain);
    const Mat dark(pigment(0x263248),.08f,Surface::Metal);
    const Mat brass(pigment(0xb58650),.12f,Surface::Metal);
    if (cache) {
        // Ribbed field case with two locking straps and a floating locator.
        c.opaque.box(p+Up*.255f,{.98f,.48f,.72f},dark,.08f);
        c.opaque.box(p+Up*.414f,{1.04f,.058f,.76f},rim,.08f);
        for (int sign : {-1,1}) {
            const P rail=p+radial(.08f)*(.29f*float(sign));
            c.opaque.box(rail+Up*.279f,{.105f,.56f,.806f},brass,.08f);
            c.opaque.box(rail+Up*.529f,{.063f,.07f,.482f},dark,.08f);
        }
        c.opaque.box(p+Up*.511f,{.23f,.031f,.244f},rim,.08f);
        const P q=core+Up*.16f;
        const P x=radial(spin)*.127f,z=cross3(x,Up);
        c.opaque.obox(q,(x+Up*.124f)*.69f,(Up*.124f-x)*.69f,z*.43f,rim);
        c.halo(q,.32f,plasma(col.rim,.74f));
    } else if (heal) {
        const P x=c.right*(.162f*healScale),y=c.up*(.162f*healScale);
        const P z=-c.view*(.051f*healScale);
        c.opaque.obox(core,x*1.24f,y*1.24f,z,dark);
        c.opaque.obox(core+z,x,y*.29f,z*.58f,rim);
        c.opaque.obox(core+z,x*.29f,y,z*.5f,rim);
    } else {
        // A forked shard suspended between counter-spinning terminals.
        const P x=radial(spin)*.126f;
        const P z=cross3(x,Up);
        const P y=Up*.226f;
        const Mat chip=plasma(Arc.core,3.06f);
        for (P side : {x,-x}) {
            c.opaque.tri(core+side,core+z,core+y,rim,chip,rim);
            c.opaque.tri(core+side,core-z,core+y,rim,chip,rim);
            c.opaque.tri(core+side,core+z,core-y,rim,chip,dark);
            c.opaque.tri(core+side,core-z,core-y,rim,chip,dark);
        }
    }
    for (int i=0;i<3;++i) {
        c.arc(p,r,.018f,spin*.58f+float(i)*Tau/3.f,1.4f,
              plasma(col.rim,1.27f,gain*(.77f+.23f*pulse)),9,true);
    }
    c.disc(p,r,plasma(col.rim,.31f,gain),plasma(col.wake,.14f,0.f),18);
    c.halo(core,.37f,plasma(col.rim,.37f,gain*(.7f+.29f*pulse)));
    c.light(core,col.rim,cache ? 2.6f : 1.67f,gain*(.53f+.22f*pulse));
}

void drawDown(Canvas& c, const Player& p) {
    const P q=lift(p.pos);
    const float pulse=.5f+.5f*std::sin(c.now*5.11f);
    const float progress=sat(p.revive);
    // The four outer marks indicate the real assistance radius. Keep them
    // distinct from the continuous red rings that mean incoming damage.
    for (int i=0;i<4;++i) {
        c.arc(q,2.5f,.019f,Pi*.5f*float(i)+.31f,.95f,
              plasma(Mend.rim,.93f,.42f+.27f*pulse),12,true);
    }
    c.ring(q,1.07f,.019f,plasma(Signal.rim,1.04f,.54f+.31f*pulse));
    c.arc(q,1.07f,.049f,-Pi*.5f,progress*Tau,plasma(Mend.rim,2.56f),48);
    const P beacon=q+Up*(1.11f+.12f*pulse);
    const Mat mark=plasma(progress>.001f?Mend.rim:Signal.rim,2.65f);
    c.line(beacon-c.right*.19f,beacon+c.right*.19f,.052f,mark);
    c.line(beacon-c.up*.19f,beacon+c.up*.19f,.052f,mark);
    c.light(q+Up*.62f,mark.color,2.66f,.74f);
}

void drawWaypoint(Canvas& c, Vec2 position) {
    const P p=lift(position);
    for (int i=0;i<4;++i) {
        const float a=Pi*.5f*float(i)-.46f*c.now;
        c.arc(p,.79f,.02f,a,1.14f,plasma(Signal.rim,1.74f),11,true);
    }
    for (int i=0;i<3;++i) {
        const float t=float(i)/3.f;
        const float phase=std::fmod(t+c.now*.85f,1.f);
        const Mat col=plasma(Signal.core,1.84f,.23f+.72f*std::sin(Pi*phase));
        const P tip=p+Up*(.19f+(1.f-phase)*.76f);
        for (int side : {-1,1}) {
            const P end=tip+c.up*.11f+c.right*(.23f*float(side));
            c.strip(tip,end,.037f,.018f,col,col);
        }
    }
    c.light(p+Up*.43f,Signal.rim,2.52f,.53f);
}
// Transients store the endpoints at the tick of contact. They survive removals
// and swaps in the simulation arrays without tracking dangling entity indices.
struct Burst {
    EventKind kind{};
    Element element{};
    P from, to;
    float age{}, life{}, value{}, scale{1.f};
    U key{};
    bool hostile{};
    float fireRadius{}, blightRadius{};
    bool evade{};
    float emphasis{1.f};
    int attacker{-1};
    P right{}; // Carbine muzzle cross-axis at release
    bool wing{}; // Scatter pellets share the centre rail's flash and ejected cell.
    EnemyKind shooter{}; // Frozen with EnemyAttack, independent of later array compaction.
    BossForm form{};
    bool magic{};
    float phase() const { return sat(age/life); }
};

// The Choir has one crown. Keep its final discharge out of the burst pool
// so a simultaneous pack kill cannot evict it as the room clears.
struct ChoirFall {
    static constexpr float Duration=1.23f;
    float age{Duration};
    U key{};
    Palette col{};
    P ground,contact,forward,away,shrine;

    bool active() const { return age<Duration; }
    void begin(const Enemy& boss, const Burst& b, float seconds, Tyrant tyrant) {
        key=b.key;
        age=0.f;
        col=b.magic ? mote::ink(b.element) : energy(b.element);
        contact=b.to;
        ground=lift(boss.pos);
        forward=radial(boss.yaw);
        away=unit(ground-lift(boss.target),-forward);
        // Only the Guardian has a separate shrine behind its nozzle.
        // Sample the other rigs at the moving bore or eye before removal.
        shrine=monsterMuzzle(boss,seconds,tyrant);
        if (boss.bossForm==BossForm::Guardian && tyrant==Tyrant::None)
            shrine=shrine-forward*1.806f+Up*(.911f+.09f*float(boss.stage));
    }

    // Each fragment has a salt face, an almost black back and one hot bevel.
    // Its base breaks free and the facet tumbles over as it loses momentum.
    void facet(Canvas& c, P foot, P d, float h, float w, float t, Color tint) const {
        const P side=cross3(d,Up)*w;
        const float fold=smooth((t-.31f)/.69f);
        const P tip=foot+(Up*(1.f-fold)+d*(.19f+fold))*h;
        const P a=foot-side, b=foot+side, heel=foot-d*(.59f*w);
        const P edge=between(foot,tip,.43f)+side*.73f+d*w*.34f;
        const float glow=1.f-smooth((t-.09f)/.79f);
        const Mat dark(pigment(0x201932),.035f,Surface::Glass);
        const Mat lit(mix(pigment(0x463749),tint,.59f),.59f*glow,Surface::Glass);
        const Mat salt(mix(pigment(0xffdeb1),tint,.28f),.79f*glow,Surface::Glass);
        c.opaque.tri(a,heel,tip,dark,lit,lit);
        c.opaque.tri(heel,b,tip,dark,dark,salt);
        c.opaque.tri(a,b,edge,dark,dark,lit);
        c.opaque.tri(a,edge,tip,dark,lit,salt);
        c.opaque.tri(b,tip,edge,lit,salt,lit);
        c.strip(tip,edge,w*.097f,w*.037f,plasma(col.core,3.2f,glow),plasma(tint,1.73f,glow));
    }

    void draw(Canvas& c, const Player& observer) const {
        // Let the shoulder check read in silhouette for the first 80 ms.
        const float hit=sq(1.f-sat(age/.15f));
        c.star(contact,1.12f,col,hit,.37f);
        c.light(contact,col.rim,4.f,3.19f*hit);
        if (age<.08f) return;
        // Leave a gap wherever the projected fan crosses the local diver.
        const P hero=lift(observer.pos,1.f);
        auto clearance=[&](P a,P b) {
            if (!observer.active) return 1.f;
            const P ab=b-a-c.view*dot3(b-a,c.view);
            const P q=hero-a-ab*sat(dot3(hero-a,ab)/std::max(.0001f,len2(ab)));
            return smooth((mag(q-c.view*dot3(c.view,q))-.54f)/.97f);
        };
        const P side=cross3(forward,Up);
        const P tilt=unit(Up-forward*.483f);
        const float fold=smooth((age-.08f)/.23f);
        const P pivot=shrine+away*(.52f+1.43f*fold);
        const float baseYaw=std::atan2(forward.z,forward.x);
        constexpr int poles=7;
        constexpr float sector=Tau/float(poles);
        for (int i=0;i<poles;++i) {
            const U seed=key+U(i)*1129U;
            const float s=age-.08f-.021f*float((i*3)%poles);
            if (s<=0.f) continue;
            const float yaw=baseYaw+sector*(float(i)+.39f+.22f*noise(seed));
            const P direction=radial(yaw);
            const float reach=2.f+.78f*noise(seed+1U);
            const P socket=ground+direction*reach;
            // Alternating cathodes fail in the crown's tilted plane. The
            // conductors buckle with the upper body, then ground themselves.
            if (s<.255f) {
                const float angle=(3.f-float(i))*.4935f;
                const P tooth=tilt*std::cos(angle)+side*std::sin(angle);
                P origin=pivot+tooth*1.43f;
                origin.y=lerp(origin.y,.32f,fold);
                const float power=smooth(s/.024f)*(1.f-smooth((s-.056f)/.181f));
                const float strength=power*(.12f+.88f*clearance(origin,socket));
                const U snap=seed+U(s*25.f)*37U;
                c.bolt(origin,socket,col,1.32f,strength,snap,1);
                c.streak(origin,origin-tooth*.61f,.054f,plasma(Rupture.core,4.3f,strength),
                         plasma(Rupture.rim,2.1f,0.f));
                c.halo(socket,.76f,plasma(col.rim,2.36f,power),.49f);
                c.light(socket+Up*.32f,col.rim,2.83f,1.96f*power);
            }
            // A slower fall of backlit salt and crown filings catches the
            // last light over the collapsed body as the outer wave recedes.
            for (int j=0;j<12;++j) {
                Random rnd{seed+U(j)*5347U};
                const float u=(age-rnd.range(.24f,.44f))/rnd.range(.47f,.785f);
                if (u<=0.f || u>=1.f) continue;
                const float arc=4.f*u*(1.f-u);
                const P d=radial(yaw+rnd.range(-.45f,.45f));
                const float drift=rnd.range(1.9f,5.7f);
                const float peak=rnd.range(.6f,2.83f);
                const P head=ground+d*(.69f+out(u)*drift)+Up*(arc*peak);
                const P tail=head-(d*(2.f*drift*(1.f-u))+Up*(4.f*peak*(1.f-2.f*u)))*.037f;
                const float bright=(1.f-smooth((u-.44f)/.56f))*clearance(head,tail);
                const Color hot=j%3==0 ? Signal.rim : (j%3==1 ? mix(col.mote,col.core,.5f) : col.core);
                c.streak(head,tail,rnd.range(.012f,.032f),plasma(hot,4.46f,bright),
                         plasma(col.rim,.91f,0.f));
                if (j%4==0) c.streak(head,tail+(tail-head)*.73f,.047f,plasma(hot,.83f,bright),
                                     plasma(col.rim,.35f,0.f));
            }
            // The road flashes outward in broken fronts. Each front chases
            // its own contact, leaving a gap between neighbouring sectors.
            const float t=sat((s-.068f)/.51f);
            if (t<=0.f) continue;
            const float reachOut=3.1f+1.46f*noise(seed+6U);
            const float radius=reach+reachOut*out(t);
            const P front=ground+direction*radius;
            const float blast=std::sin(Pi*t)*clearance(socket,front);
            if (blast>.009f) {
                c.groundArc(socket,front,blast*.84f,seed+173U,true,col);
                c.fracture(ground,radius,.044f,yaw-sector*.39f,sector*.77f,col,
                           blast,seed,13);
                c.light(front+Up*.34f,col.rim,3.86f,2.11f*blast);
                c.halo(front+Up*.13f,1.31f,plasma(col.rim,.62f,blast),.41f);
                c.soot(front+Up*(.11f+.62f*t),1.15f+t,.39f+.71f*t,
                       dot3(direction,c.right)*.42f,.62f*blast,seed,Canvas::Sand);
            }
            // Uneven salt spires launch in groups at successive radii.
            for (int j=0;j<13;++j) {
                Random rnd{seed+U(j)*967U};
                const float birth=rnd.range(.041f,.315f);
                const float u=(s-.068f-birth)/rnd.range(.32f,.64f);
                if (u<=0.f || u>=1.f) continue;
                const float angle=yaw+rnd.range(-.44f,.44f)*sector;
                const P d=radial(angle);
                const float r=reach+reachOut*out(birth/.51f)+rnd.range(-.35f,.27f);
                const float height=rnd.range(.38f,1.62f)*(j%3==0?1.f:.52f);
                const float width=rnd.range(.07f,.21f);
                const float extent=clearance(ground+d*r,ground+d*(r+1.53f)+Up*height);
                if (extent<.04f) continue;
                const float arc=4.f*u*(1.f-u);
                const float liftOff=height*arc*extent;
                const float scale=extent*smooth(u/.108f)*(1.f-smooth((u-.60f)/.4f));
                const P foot=ground+d*(r+out(u)*1.34f)+Up*(.41f*liftOff);
                const Color tint=j%5==0 ? col.mote : col.rim;
                const P slant=radial(angle+rnd.range(-1.1f,1.1f)+u*rnd.range(-2.8f,2.8f));
                facet(c,foot,slant,height*scale,width*scale,u,tint);
                const P head=foot+Up*liftOff+d*(.23f+u*.77f);
                c.streak(head,head-(Up*(1.f-2.f*u)+d*.71f)*height*.69f,.026f*scale,
                         plasma(col.core,4.6f,scale),plasma(tint,1.41f,0.f));
                if (j%3==0) c.soot(foot,.34f+.61f*u,.26f+liftOff*.27f,
                                    dot3(d,c.right)*.39f,.49f*scale,rnd.seed,Canvas::Ash);
            }
        }
    }
};

void impact(Canvas& c, const Burst& b) {
    const bool death=b.kind==EventKind::Kill;
    const bool hurt=b.kind==EventKind::Hurt || b.kind==EventKind::Down;
    const Palette col=hurt ? Wound : b.magic ? mote::ink(b.element) : energy(b.element);
    const float t=b.phase(), shock=out(t);
    const float scale=b.scale;
    const P origin=b.to;
    const P ground={origin.x,Ground,origin.z};
    const float power=b.emphasis;
    const float flash=power*sq(1.f-sat(b.age/((death?.177f:.139f)*(.65f+.35f*power))));
    const float afterglow=power*sq(1.f-t);
    const float angle=(noise(b.key)-.5f)*1.62f;
    if (power>.87f)
        c.star(origin,scale*(death?1.28f:.98f),col,flash,angle);
    else {
        c.halo(origin,scale*.73f,plasma(col.rim,1.41f,flash));
        c.halo(origin,scale*.19f,plasma(col.core,4.9f,flash));
    }
    c.light(origin,col.rim,(death?4.46f:3.39f)*scale,(2.83f*flash+afterglow)*scale);
    if (flash>.012f && power>.63f) {
        const P axis=c.right*std::cos(angle)+c.up*std::sin(angle);
        for (int sign : {-1,1}) {
            const P edge=origin+axis*(scale*power*float(sign)*(death?2.37f:1.71f));
            c.streak(origin,edge,.061f*scale,plasma(col.core,5.74f,flash),
                     plasma(col.rim,1.32f,0.f));
        }
    }
    // A short cone of superheated filings. Unlike a screen-space flash they
    // launch along the strike, bend under gravity and reflect on the street.
    if (b.age<.34f) {
        const P direction=unit(origin-b.from,Up);
        const float fan=std::atan2(direction.z,direction.x);
        Random sparks{b.key+13U};
        const int count=2+int((death ? 17.f : 9.f)*power);
        for (int i=0;i<count;++i) {
            const float seconds=std::max(0.f,b.age-sparks.range(.002f,.049f));
            const float time=seconds/sparks.range(.16f,.32f);
            const float side=sparks.sign();
            const float spread=fan+side*sparks.range(.11f,1.04f+.63f*power);
            const float speed=sparks.range(11.5f,24.2f)*std::min(1.36f,scale);
            const P v=radial(spread)*speed+Up*sparks.range(-2.9f,10.4f);
            const float width=sparks.range(.007f,.013f);
            const float shutter=std::min(seconds,sparks.range(.022f,.067f)+.14f*seconds);
            if (time<=0.f || time>=1.f) continue;
            auto travel=[&](float q) {
                return origin+v*(q/(1.f+2.36f*q))-Up*(8.8f*q*q);
            };
            const P head=travel(seconds);
            if (head.y<Ground) continue;
            const float exposure=shutter*(1.f-.78f*c.overlap(head));
            const P middle=travel(seconds-exposure*.47f),tail=travel(seconds-exposure);
            const float f=(1.f-smooth(time))*(.36f+.44f*power);
            const Mat hot=plasma(col.core,5.93f,f);
            const Mat mid=plasma(i%3 ? col.rim : col.mote,1.95f,f);
            c.strip(head,middle,width,width*.68f,hot,mid);
            c.strip(middle,tail,width*.68f,.001f,mid,plasma(col.wake,.69f,0.f));
        }
    }
    // A split pressure wave and aftershock skim the road, leaving the target clear.
    const float r=scale*((death?.22f:.12f)+(death?1.27f:.75f)*shock);
    for (int i=0;i<(power>.6f ? 3 : 1);++i) {
        const U key=b.key+U(i)*317U;
        const float a=angle+Tau*(float(i)+noise(key)*.42f)/3.f;
        c.fracture(ground,r,.029f*scale*(1.f-t),a,.34f+noise(key+3U)*1.02f,
                   col,.62f*afterglow,key,7);
    }
    if (!death) return;
    Random rnd{b.key};
    for (int i=0;i<4;++i) {
        const P d=radial(noise(b.key+U(i)*71U)*Tau);
        const P center=origin+d*(scale*shock*.67f)+Up*(t*scale*.91f);
        c.soot(center,(.33f+.69f*t)*scale,(.41f+t)*scale,.32f,
               .39f*std::sin(t*Pi),b.key+U(i)*29U,Canvas::Ash);
    }
    for (int i=0;i<2+int(power*7.f);++i) {
        const P d=radial(rnd.sample()*Tau);
        const float distance=rnd.range(.52f,1.14f);
        const P end=ground+d*(r*distance)+Up*(.12f+std::sin(t*Pi)*scale*rnd.range(.16f,.87f));
        const P start=end-(d*rnd.range(.14f,.49f)+Up*.15f)*scale;
        c.streak(end,start,.032f*scale,plasma(col.mote,1.9f,afterglow),
                 plasma(col.wake,.42f,0.f));
    }
}

void castArc(Canvas& c, const Burst& b) {
    const float t=b.phase();
    const float primary=ArcCore*(1.f-smooth(t*1.64f));
    const float second=std::sin(Pi*sat((t-.24f)*1.72f));
    const P root=b.to+Up*.21f;
    const P crown=root+Up*6.47f+c.right*.68f;
    const U key=b.key+U(t*6.f)*137U;
    c.bolt(crown,root,Arc,2.37f,primary,key,2);
    c.bolt(crown-c.right*1.4f,root,Arc,1.29f,second*.76f,key+73U,1);
    c.bolt(b.from,root+Up*.42f,Arc,1.41f,primary,b.key+751U,1);
    c.streak(root,crown,.26f,plasma(Arc.rim,1.19f,primary),
             plasma(Arc.wake,.92f,0.f),.4f);
    c.star(root+Up*.61f,1.63f,Arc,primary,.1f);
    Random rnd{b.key};
    for (int i=0;i<6;++i) {
        const P d=radial(Tau*(float(i)+rnd.sample()*.88f)/6.f);
        const float radius=b.value*(.53f+.47f*rnd.sample());
        // The leader hits on the release tick. Pairs of ground branches
        // fan out over the next two steps without delaying contact flashes.
        if(b.age+.0001f<float(i%3)*TickDt)continue;
        const P tip=b.to+d*radius;
        const P fork=between(root,tip,out(t*.89f)) + Up*(.81f*(1.f-t));
        c.groundArc(b.to+d*.18f,tip,(1.f-smooth(t))*.76f,b.key+U(i)*919U);
        c.bolt(fork,tip,Arc,.76f,(1.f-t)*.79f,key+U(i)*919U,1);
        if (i%2) c.light(tip+Up*.38f,Arc.rim,2.1f,.84f*(1.f-t));
    }
    c.light(root+Up*.69f,Arc.rim,b.value*1.23f,3.1f*primary+.91f*second);
}

void castFire(Canvas& c, const Burst& b) {
    const float t=b.phase();
    const float f=1.f-smooth(t);
    const Furnace fire(b.to,b.value);
    // Keep the strike intact, then move the rising gas out to the vents
    // about four ticks sooner. The flame tongue heights keep their cadence.
    const float open=smooth((b.age-.034f)/.078f);
    const P source=b.to+Up*.26f;
    c.streak(source,b.from,.24f,plasma(Ember.core,3.f,sq(f)),plasma(Ember.wake,.56f,0.f));
    for (int i=0;i<fire.count;++i) {
        const U key=hash32(b.key+U(i)*713U);
        const P d=fire.axis(i),side=cross3(d,Up);
        const float time=sat((t-noise(key)*.13f)*1.16f);
        const float push=out((time+.14f*open)*1.65f);
        const float power=f*smooth(time*6.74f);
        const P base=between(b.to,fire.vent(i),push);
        const float h=(.57f+3.93f*std::sin(Pi*time))*(.56f+noise(key+19U)*.52f);
        const P knee=base+Up*(h*.38f)+d*(1.f-time)*.57f;
        const P tip=base+Up*h+side*(h*.19f)-d*(time*.83f);
        const float width=(.46f+.34f*noise(key+61U))*(.31f+.69f*f);
        c.streak(base,knee,width*.51f,plasma(Ember.core,2.74f,power),
                 plasma(Ember.rim,1.44f,power),.65f);
        c.streak(knee,tip,width*.37f,plasma(Ember.rim,1.45f,power),plasma(Ember.wake,.53f,0.f));
        for (int j=0;j<18;++j) {
            const float u=float(j)/17.f;
            const U seed=key+U(j)*873U;
            const float phase=noise(seed)*Tau+time*9.4f;
            const P q=between(between(base,knee,u),between(knee,tip,u),u)+
                      side*(std::sin(phase)*width*.83f)+d*(std::cos(phase)*width*.78f);
            const P delta=q-source;
            const float distance=mag(delta-c.view*dot3(delta,c.view));
            const float overlap=open*(1.f-smooth((distance-.29f)/1.29f));
            const float w=(.57f+noise(seed+17U)*.93f)*width*(1.f-u*.39f)*(1.f-.19f*overlap);
            c.billow(q,w,w*1.46f,std::sin(phase)*.58f,.86f-u*.81f,
                     .91f*power*(1.f-.62f*overlap),seed);
            if (j%4==3) {
                c.soot(q+Up*(.34f+.56f*time)+d*.31f,w*1.63f,w*1.84f,.31f,
                       .56f*std::sin(Pi*time),seed+15U);
            }
        }
        c.light(knee,Ember.rim,3.83f,1.39f*power);
    }
}


void castBlight(Canvas& c, const Burst& b) {
    const float t=b.phase();
    const float f=1.f-smooth(t);
    const P eye=b.to+Up*(1.62f-.91f*t);
    c.halo(eye,.72f,plasma(Blight.rim,.73f,f));
    const P toEye=eye-b.from;
    const P side=unit(cross3(toEye,Up));
    P prev=b.from;
    for (int i=1;i<=16;++i) {
        const float u=float(i)/16.f;
        const P q=b.from+toEye*u+side*(std::sin(u*Tau+t*9.f)*.21f)+Up*(std::sin(Pi*u)*.53f);
        c.line(prev,q,.034f*sq(f),plasma(Blight.mote,2.13f,f));
        prev=q;
    }
    for (int i=0;i<6;++i) {
        const U key=hash32(b.key+U(i)*73U);
        const float phase=noise(key)*Tau;
        const float spin=Tau*float(i)/6.f+t*1.43f;
        std::array<P,24> path{};
        for (std::size_t j=0;j<path.size();++j) {
            const float u=float(j)/float(path.size()-1);
            const float angle=spin+(1.f-u)*(1.14f+t*2.19f)+std::sin(u*14.f+phase)*.09f;
            const float height=std::sin(Pi*u)*(.29f+1.56f*std::sin(Pi*t));
            path[j]=between(eye,b.to,u)+radial(angle)*(b.value*u)+Up*height;
        }
        tendon(c,path,.17f+.075f*std::sin(phase),f,key);
        c.soot(path[12],.71f,.88f,.39f,f*.45f,key,Canvas::Ash);
    }
    c.light(eye,Blight.rim,5.81f,f*2.37f);
}


// A clean three-circuit combo sends three ordered, concentric Blast events.
// Only coalesce a complete sequence. Truncated network history still produces
// ordinary bursts, never a synthetic reward.
bool weaveAt(const State& frame, int at) {
    if (at+2>=frame.eventCount) return false;
    const Event& first=frame.events[at];
    if (first.slot<0 || first.slot>=MaxPlayers || first.kind!=EventKind::Blast) return false;
    for (int i=0;i<3;++i) {
        const Event& event=frame.events[at+i];
        if (event.kind!=EventKind::Blast || event.slot!=first.slot || event.element!=Element(i) ||
            event.from!=first.from || event.to!=first.from || event.value<=0) return false;
        if (i && event.value>=frame.events[at+i-1].value) return false;
    }
    return true;
}

void weave(Canvas& c, const Burst& b) {
    const P center=b.to;
    const float t=b.phase();
    const float f=1.f-smooth(t);
    const float phase=Tau*noise(b.key);
    const float surge=out(t*2.65f);
    const float sweep=out(t*2.27f);
    const float drain=out(t*1.89f);
    const float reach=b.value*(.1f+.9f*surge);
    // The outer wave discharges into ragged cracks. Inside it, hot pockets
    // roll in the opposite direction as the smaller violet front draws in.
    for (int i=0;i<6;++i) {
        const U key=hash32(b.key+U(i)*527U);
        const float orientation=phase+(float(i)+.24f*noise(key))*Tau/6.f;
        const float arc=orientation+sweep*.44f;
        const float fire=orientation-sweep*.68f;
        const float radius=b.fireRadius*(.11f+.89f*sweep);
        c.fracture(center,reach,.041f*f,arc,.42f+.47f*noise(key+17U),Arc,f,key,16);
        c.fracture(center,radius,.066f*f,fire,.27f+.34f*noise(key+29U),Ember,f,key+31U,13);
        const P outer=center+radial(orientation)*reach;
        c.groundArc(between(center,outer,.19f+.51f*t),outer,f,key);
        const P core=center+radial(fire+.19f)*radius;
        const float height=(.21f+1.28f*std::sin(Pi*t))*(.71f+.42f*noise(key+11U));
        for (int j=0;j<5;++j) {
            const float u=float(j)*.25f;
            const P q=core+Up*(u*height)+radial(fire+Pi*.5f)*(.42f*std::sin(u*4.f+arc));
            const float size=(.24f+.22f*noise(key+U(j)*137U))*(1.f-u*.29f);
            c.billow(q,size,size*1.31f,.18f,.89f-.74f*u,f,key+U(j));
        }
        if (i%2==0) c.light(core+Up*.38f,Ember.rim,3.18f,1.43f*f);
        else c.light(outer+Up*.44f,Arc.rim,3.61f,1.6f*f);
    }
    for (int i=0;i<4;++i) {
        const U key=hash32(b.key+U(i)*109U);
        std::array<P,23> path{};
        for (std::size_t j=0;j<path.size();++j) {
            const float u=float(j)/float(path.size()-1);
            const float angle=phase+Pi*.5f*float(i)+u*1.53f+drain*1.34f;
            const float r=b.blightRadius*(.11f+.89f*drain)*(1.f-.44f*t*(1.f-u));
            const float lift=(.17f+.96f*u*std::sin(Pi*t))*(.74f+.26f*std::cos(angle*7.f));
            path[j]=center+radial(angle)*r+Up*lift;
        }
        tendon(c,path,.117f,f,key);
    }
    c.light(center+Up*.72f,Blight.rim,b.blightRadius*1.13f,1.84f*f);
}

void blast(Canvas& c, const Burst& b) {
    if (b.fireRadius>0.f) {
        weave(c,b);
        return;
    }
    const float t=b.phase(),f=(1.f-smooth(t))*b.scale;
    const float r=b.value*out(sat(t*1.64f));
    const bool lane=b.hostile && len2(b.to-b.from)>.56f;
    const Palette col=lane ? Lane : b.hostile ? (b.element==Element::Corruption ? Rupture : Wound) :
                      b.magic ? mote::ink(b.element) : energy(b.element);
    const P p=b.to;
    const int n=b.value<1.6f ? 28 : 54;
    if (b.evade) {
        // Sweep a short shield highlight through the incoming direction.
        const P incoming=unit(b.from-p,East);
        const float angle=std::atan2(incoming.z,incoming.x);
        const float radius=b.value*(.48f+.46f*out(t));
        c.arc(p+Up*.42f,radius,.044f,angle-1.17f,2.34f,plasma(col.core,2.48f,f),24,true);
        const P contact=p+incoming*radius+Up*.63f;
        c.star(contact,.93f,col,f,.31f);
        c.light(contact,col.rim,3.31f,f*1.91f);
    }
    // The simulation has resolved the hit. Retire the painted lane and
    // perimeter quickly, leaving only the ejecta to describe its direction.
    const float spent=1.f-smooth(b.age/(lane?.095f:.155f));
    if (lane && spent>.005f) {
        const P d=unit(cross3(b.to-b.from,Up));
        for (int sign : {-1,1}) {
            const P offset=d*(b.value*float(sign));
            c.streak(b.from+offset,b.to+offset,.13f*spent,plasma(col.core,2.22f,spent),
                     plasma(col.rim,2.14f,spent),.76f);
        }
        c.glow.quad(b.from+d*r,b.from-d*r,b.to-d*r,b.to+d*r,plasma(col.rim,.19f,spent));
    }
    if (b.hostile && spent>.005f) {
        c.disc(p,r,plasma(col.wake,.21f,0.f),plasma(col.rim,.35f,spent),n);
        c.ring(p,r,.031f*spent+.009f,plasma(col.core,1.93f,spent),n);
    }
    Random rnd{b.key};
    for (int i=0;i<(b.value<1.6f?7:19);++i) {
        const P d=radial(rnd.sample()*Tau);
        const P q=p+d*(r*rnd.range(.79f,1.f));
        const float reach=rnd.range(.08f,.48f);
        const P edge=q-d*reach+Up*(.16f+f*rnd.range(.14f,.79f));
        c.streak(q,edge,.047f*f,plasma(col.rim,1.52f,f),plasma(col.wake,.41f,0.f));
        const float radius=r*rnd.range(.68f,.99f);
        c.arc(p,radius,.034f*f,std::atan2(d.z,d.x),rnd.range(.09f,.41f),
              plasma(col.rim,1.16f,f),7,true);
    }
    c.light(p+Up*.64f,col.rim,std::max(1.58f,b.value*1.05f),1.56f*f);
}

void siphon(Canvas& c, const Burst& b) {
    const float t=b.phase();
    const P side=unit(cross3(b.to-b.from,Up));
    auto point=[&](float f) {
        return between(b.to,b.from,f)+Up*(std::sin(Pi*f)*.74f)+
               side*(std::sin(Tau*f+noise(b.key)*Tau)*.46f*std::sin(Pi*f));
    };
    const float active=std::sin(Pi*t);
    const float head=out(t);
    P prev=point(head);
    c.halo(prev,.16f,plasma(Blight.mote,1.8f,active));
    for (int i=1;i<=9;++i) {
        const float t2=float(i)/9.f;
        const P next=point(std::max(0.f,head-.5f*t2));
        c.strip(prev,next,.037f*(1.f-t2),.028f*(1.f-t2),
                plasma(Blight.mote,2.41f,active),plasma(Blight.rim,1.45f,active));
        prev=next;
    }
}
Palette reward(const Burst& b) {
    switch (b.kind) {
        case EventKind::Pickup: return b.value<.5f ? Mend : (b.value<1.5f ? Arc : Signal);
        case EventKind::Boon:
        case EventKind::Victory:
        case EventKind::Clear: return Signal;
        case EventKind::Revive: return Mend;
        case EventKind::Defeat: return Wound;
        default: return energy(b.element);
    }
}

// Recover the warning directly from the enemy snapshot, including late joins.
// The capped rise times follow the Arrival pose in monsters.cpp. The extra
// Idle time before a delayed chase should leave a quiet, grounded animal.
void emergence(Canvas& c, const Enemy& e) {
    const bool boss=e.kind==EnemyKind::Boss;
    const float span=boss?.74f:(e.kind==EnemyKind::Hound?.39f:.46f);
    const float t=sat(e.phase*e.duration/std::min(e.duration,span));
    if (t>=.99f) return;
    const float scale=std::max(.58f,e.radius*1.31f);
    const bool small=e.radius<.46f;
    const U seed=hash32(e.id*1177U);
    const int count=boss?8:(small?2:3)+int(seed%3U);
    const P center=lift(e.pos);
    const float spread=.56f+.44f*out(t*4.2f);
    const float fissure=1.f-smooth((t-.17f)/.48f);
    const float drift=out(t*1.28f);
    const float dust=(.51f+.49f*smooth(t*3.6f))*(1.f-smooth((t-.33f)/.66f));
    c.soot(center+Up*.10f,scale*.76f,scale*.48f,.19f,.84f*fissure,seed,Canvas::Ash);
    for (int i=0;i<count;++i) {
        const U key=hash32(seed+U(i)*117U);
        const float yaw=e.yaw+Tau*(float(i)+.72f*noise(key))/float(count);
        const P axis=radial(yaw),side=cross3(axis,Up);
        const float reach=scale*(.65f+noise(key+11U)*1.14f);
        // Expose a short, irregular seam before the shoulders break through.
        // A dark lip anchors it to brightly lit patches of road as well.
        if (fissure>.01f) {
            P a=center;
            float width=(.021f+.025f*noise(key+7U))*std::sqrt(scale);
            for (int j=1;j<=5;++j) {
                const float u=float(j)*.2f;
                const float bend=(noise(key+U(j)*93U)-.5f)*.29f;
                const P b=center+(axis*u+side*bend)*(spread*reach);
                const float w=width*(.67f+.24f*noise(key+U(j)));
                if (c.smoke) {
                    const P n=unit(cross3(b-a,Up))*width*2.75f;
                    c.smoke->quad(a+n,b+n,b-n,a-n,plasma(pigment(0x170f12),1.f,.83f*fissure));
                }
                const Mat hot=plasma(pigment(0xf29441),1.33f,fissure*(1.f-.52f*u));
                const Mat cool=plasma(pigment(0xc9561d),1.21f,fissure*(1.f-.73f*u));
                c.strip(a,b,width,w,hot,cool);
                if (j==2 && noise(key+235U)>.49f) {
                    const P end=b+(side*.31f+axis*.24f)*(spread*reach);
                    c.strip(b,end,w*.92f,.001f,cool,plasma(pigment(0xb4380c),.76f,0.f));
                }
                a=b;
                width=w;
            }
        }
        const float roll=std::sin(t*Pi+noise(key+159U)*.64f);
        const float radius=scale*(.34f+.49f*drift);
        const P foot=center+axis*(reach*(.18f+.65f*drift));
        const P plume=foot+Up*(scale*(.08f+.39f*roll))+East*(.27f*t);
        c.soot(plume,radius,radius*(.46f+.26f*t),.29f,dust*.63f,key,Canvas::Sand);
        // Chips lift from the crack and fall back to the road. Impact times
        // differ slightly around one opening, so a pack does not move as one.
        const float u=sat((t-noise(key+39U)*.19f)*1.62f);
        if (u>0.f && u<1.f) {
            const float height=4.f*u*(1.f-u)*(.34f+.63f*noise(key+21U));
            const P chip=center+axis*(reach*(.18f+.93f*u))+Up*(scale*height);
            const float size=scale*(.034f+.072f*noise(key+71U))*(1.f-u*u);
            const P a=chip+side*size, b=chip-side*size;
            const P tip=chip+(Up*std::cos(u*9.f)+axis*std::sin(u*9.f))*size*1.9f;
            c.opaque.tri(a,b,tip,Mat(pigment(0x8e6856),.13f,Surface::Metal));
            c.strip(a,tip,.012f,.002f,plasma(pigment(0xffb85f),1.52f,dust),
                    plasma(pigment(0xff7832),.67f,0.f));
        }
        if (boss && i%2==0 && fissure>.01f) {
            const P edge=center+axis*reach;
            c.bolt(center+Up*(.43f+t*2.1f),edge,Rupture,1.12f,fissure,key,1);
        }
    }
    if (boss) c.light(center+Up*1.18f,Rupture.rim,4.87f,1.61f*dust);
}

void pulse(Canvas& c, const Burst& b) {
    const Palette col=reward(b);
    const bool dash=b.kind==EventKind::Dash;
    const bool big=b.kind==EventKind::Victory || b.kind==EventKind::Clear;
    const P p=dash ? b.from : b.to;
    const float t=b.phase(), f=1.f-smooth(t);
    const float r=b.scale*(.17f+out(t));
    c.ring(p,r,.023f,plasma(col.rim,1.6f,f),big?56:24);
    if (big) c.ring(p,r*.94f,.014f,plasma(col.core,1.82f,f),56);
    Random rnd{b.key};
    for (int i=0;i<(big?25:8);++i) {
        const P d=radial(Tau*rnd.sample());
        const float h=rnd.range(.52f,1.52f)*std::min(b.scale,2.f);
        const P low=p+d*(r*.86f)+Up*((dash ? 0.f : t)*h);
        const P high=low+Up*(h*.72f);
        c.streak(low,high,.041f*f,plasma(col.rim,1.61f,f),plasma(col.wake,.46f,0.f));
    }
    c.light(p+Up*.47f,col.rim,1.81f*b.scale,.87f*f);
}

// The event fixes both endpoints for the lifetime of the discharge. Recoil,
// dodging and enemy removal on following snapshots cannot drag the beam.
void railShot(Canvas& c, const Burst& b) {
    const auto col=energy(b.element);
    const float t=b.phase(), size=b.scale;
    const bool heavy=b.value>=1.f, power=b.value>=2.f;
    // When the rail vents, the bright bore collapses from the muzzle
    // outwards. The pressure pulse and embers finish along the world-space
    // path after the operator has already turned toward the next target.
    const float vent=smooth((b.age-.066f)/(power?.056f:.023f));
    const float heat=(1.f-smooth(t*1.84f))*(1.f-vent);
    const float glow=1.f-smooth(t);
    // The gun can snap to another target on the next tick. Burn off the
    // flash in real time even when a powered afterimage lasts much longer.
    const float flash=1.f-smooth(b.age/.059f);
    const P f=unit(b.to-b.from);
    const P u=unit(cross3(b.right,f),Up), r=unit(cross3(f,u),b.right);
    const float distance=mag(b.to-b.from);
    const float muzzle=std::min(distance,.94f*size);
    const float travel=out(t*1.52f);
    const float tail=vent*std::min(.84f,std::max(0.f,travel-.17f));
    const float filament=glow*(1.f-vent*.97f);
    const P start=between(b.from,b.to,tail);
    const float span=distance*(1.f-tail);
    const Mat clear=plasma(col.wake,.31f,0);
    if (!b.wing) {
        c.light(b.from,col.rim,2.83f+size,1.86f*size*flash);
        c.star(b.from,.88f*size,col,flash,.11f);
        c.soot(b.from+Up*(t*.57f),size*(.19f+t*.4f),size*(.18f+t*.68f),.43f,
               (1.f-heat)*glow*.42f,b.key,Canvas::Ash);
    }
    if (distance<.025f) return;

    // Twin accelerator prongs feed a white filament. As the filament cools
    // only the coloured envelope and a moving compression pulse survive.
    if (!b.wing) for (float sign : {-1.f,1.f}) {
        const P prong=b.from+b.right*(.108f*sign);
        c.streak(prong,b.from+f*muzzle,.096f*size,plasma(col.core,4.2f,flash),clear);
        c.streak(prong,prong+r*(sign*.49f*size)+f*(muzzle*.24f),.068f*size,
                 plasma(col.rim,2.82f,flash),clear);
    }
    const float width=size*(.47f+.53f*heat);
    const Mat hot=plasma(col.core,4.95f,heat);
    const Mat rim=plasma(col.rim,2.22f,filament);
    const Mat wake=plasma(col.wake,.67f,filament);
    const P head=start+f*std::min(.72f*size,span*.22f);
    const P taper=b.to-f*std::min(.63f*size,span*.22f);
    c.streak(head,start,.28f*size,wake,plasma(col.wake,.67f,flash),.073f+.86f*flash);
    c.streak(head,taper,.28f*size,wake,wake,.86f);
    c.streak(taper,b.to,.241f*size,wake,clear);
    c.streak(head,start,.097f*width,rim,plasma(col.rim,2.22f,flash),.08f+.74f*flash);
    c.streak(head,taper,.097f*width,rim,rim,.71f);
    c.streak(taper,b.to,.069f*width,rim,clear);
    c.strip(start,head,.029f*width*flash,.029f*width,plasma(col.core,4.95f,flash),hot);
    c.strip(head,taper,.029f*width,.018f*width,hot,hot);
    c.strip(taper,b.to,.018f*width,0.f,hot,rim);
    const P pulse=between(b.from,b.to,travel);
    c.streak(pulse,between(b.from,b.to,sat(travel-.26f)),.15f*width,
             plasma(col.core,3.2f,glow),clear);
    c.halo(pulse,.213f*width,plasma(col.core,2.17f,glow),.86f,14);
    const int lights=b.wing ? 1 : std::clamp(int(distance/3.2f)+1,1,5);
    for (int i=0;i<lights;++i) {
        const float s=(float(i)+.5f)/float(lights);
        const float pressure=1.f-smooth(std::abs(s-travel)*4.f);
        c.light(between(b.from,b.to,s),col.rim,2.25f+.86f*size,
                size*(.61f+.82f*pressure)*glow*(.14f+.86f*smooth((s-tail+.14f)*7.f)));
    }
    if (heavy && distance>.53f) {
        // A capped row of moving split pressure rings for a penetrating shot.
        // Each spent capacitor adds a ring and widens the overdrive bore.
        const int count=power ? int(b.value)+2 : 2;
        for (int i=0;i<count;++i) {
            const float at=(float(i)+.22f+travel*.65f)/float(count);
            const float peak=1.f-smooth(3.6f*std::abs(at-travel));
            const float radius=(.11f+.23f*out(t*2.3f)+.14f*peak)*size;
            collar(c,between(b.from,b.to,at),u,r,radius,at*10.f+t*8.f,
                   (.009f+.012f*peak)*size,col,glow*(.72f+peak*.28f)*smooth((at-tail+.12f)*8.f));
        }
    }

    if (b.element==Element::Arc) {
        const U branch=b.key+U(b.age*27.f)*199U;
        c.bolt(start,b.to,col,size*.69f,filament*.81f,branch,power ? 2 : 0);
        if (power && heat>.07f)
            c.bolt(start,pulse,col,size*.54f,heat,branch+371U,1);
    } else if (b.element==Element::Fire) {
        const int n=std::clamp(int(distance*1.62f),3,22);
        for (int i=0;i<n;++i) {
            const U seed=b.key+U(i)*163U;
            const float along=(float(i)+noise(seed))/float(n);
            if(along+.13f<tail)continue;
            const float spread=(noise(seed+1U)-.5f)*(.16f+t);
            const P p=between(b.from,b.to,along)+r*spread+Up*(t*t*(.42f+noise(seed+7U)));
            const float w=size*(.07f+.19f*noise(seed+2U));
            const P curl=p+Up*(w*(1.37f+t))-f*(w*.65f)+r*spread;
            c.billow(p,w,w*(1.f+t*2.1f),spread*2.f,.17f+.68f*heat,glow*.85f,seed);
            c.billow(curl,w*.48f,w*1.19f,spread*4.f,.26f,glow*.62f,seed+3U);
            c.streak(p,curl+Up*w,.061f*size,plasma(col.mote,3.3f,glow),clear);
            if (i%3==1) c.soot(p+Up*w,w*2.f,w*2.7f,.43f,.39f*glow,seed);
        }
    } else {
        // Counter-wound violet filaments expose mint-coloured nodes as the
        // core disintegrates. The pitch is in metres, independent of range.
        const int n=std::clamp(int(distance*5.f),7,72);
        const float turns=std::min(4.6f,distance*.38f);
        for (float sign : {-1.f,1.f}) {
            P a=start;
            for (int i=1;i<=n;++i) {
                const float s=float(i)/float(n);
                const float angle=s*Tau*turns-t*6.f;
                const float envelope=sat(std::min(s,1.f-s)*6.f);
                const P next=between(start,b.to,s)+(r*std::cos(angle)+u*std::sin(angle))*
                              (sign*(.11f+t*.26f)*size*envelope);
                const Mat strand=plasma(sign>0.f ? col.rim : col.mote,1.95f,filament*.8f);
                c.line(a,next,.016f*size,strand);
                if (i%9==3) c.halo(next,.069f*size,plasma(col.mote,2.13f,filament),.69f,10);
                a=next;
            }
        }
    }
}

// A section of road tips towards the impact and then drops back through
// the street. Its leading lip and split sides catch the travelling pulse.
void streetSlab(Canvas& c, P root, P dir, float size, float lift, Palette col, U seed) {
    const P across=cross3(dir,Up)*size;
    const P rise=Up*lift;
    const P rear=root+rise*.29f, lip=root+rise-dir*(size*(1.1f+.83f*noise(seed)));
    const P a=rear-across*(.31f+noise(seed+37U)), b=rear+across*(.27f+noise(seed+61U));
    const P d=lip-across*.61f-rise*(noise(seed+13U)*.32f), e=lip+across*.84f;
    const P chip=lip-dir*(size*.51f)+across*(noise(seed+17U)-.5f)+rise*.11f;
    const P base=chip-Up*(lift+.13f);
    const P left=d-Up*(lift+.13f), right=e-Up*(lift+.13f);
    const Mat top(pigment(0x504250),.017f,Surface::Asphalt);
    const Mat cut(mix(pigment(0x201622),col.wake,.35f),.12f,Surface::Concrete);
    const Mat seam(mix(pigment(0x281d2e),col.rim,.29f),.23f,Surface::Concrete);
    c.opaque.tri(a,d,chip,top);
    c.opaque.tri(a,chip,b,top);
    c.opaque.tri(b,chip,e,top);
    c.opaque.quad(d,left,base,chip,cut);
    c.opaque.quad(chip,base,right,e,seam);
    c.opaque.tri(a,left,d,cut);
    c.opaque.tri(b,e,right,cut);
    const Mat hot=plasma(col.rim,2.73f,sat(lift*4.f));
    const Mat clear=plasma(col.wake,.17f,0);
    c.line(d,chip,size*.059f,hot);
    c.strip(chip,e,size*.052f,.001f,hot,clear);
    c.streak(chip,between(chip,a,.78f),size*.089f,hot,clear);
}

void quake(Canvas& c, const Burst& b) {
    const float t=b.phase(), size=b.scale;
    const float flash=1.f-smooth(t*4.9f), gain=1.f-smooth((t-.12f)/.85f);
    const Palette col=energy(b.element);
    const P center=b.to;
    const float front=b.value*(.12f+.88f*out(t*2.19f));
    const float shock=1.f-smooth((t-.19f)/.44f);
    c.star(center+Up*.17f,1.65f*size,col,flash,.23f);
    c.disc(center,std::min(front,1.45f*size),plasma(col.rim,1.83f,shock),
           plasma(col.wake,.31f,0));
    c.light(center+Up*.51f,col.rim,2.13f+.68f*b.value,size*(1.67f*shock+.57f*gain));
    const int sectors=size>1.f ? 13 : 9;
    const float offset=noise(b.key)*Tau;
    const U tick=U(b.age*23.f);
    for (int i=0;i<sectors;++i) {
        const U key=b.key+U(i)*443U;
        const float angle=offset+Tau*(float(i)+noise(key+1U)*.44f)/float(sectors);
        const P dir=radial(angle);
        const float reach=std::min(front,b.value*(.69f+.31f*noise(key)));
        const float factor=gain*(.59f+.41f*noise(key+7U));
        if (i%2==0)
            c.fracture(center,front*(.83f+.14f*noise(key)),.052f*size,angle,.82f,
                       col,shock,key+51U,11);
        c.groundArc(center+dir*.13f,center+dir*reach,factor,key,i%3==0,col);
        const P lip=center+dir*reach;
        if (i%4==0) c.light(lip+Up*.18f,col.rim,1.91f*size,shock*size*.85f);
        // Each slab is born as the wave crosses its own radius. A parabolic
        // flight and a short taper hide the seam when it returns to grade.
        for (int j=0;j<2;++j) {
            const U seed=key+53U*U(j);
            const float s=.14f+.34f*float(j)+noise(seed+3U)*.32f;
            const float arrival=(1.f-std::sqrt(1.f-sat((s-.12f)/.88f)))/2.19f;
            const float f=(t-arrival)/(.37f+.22f*noise(seed+2U));
            if (f<=0.f || f>=1.f) continue;
            const float arc=4.f*f*(1.f-f);
            const float h=arc*size*(.14f+.31f*noise(seed+5U));
            const P aim=radial(angle+noise(seed+8U)*.48f);
            const P root=center+aim*(b.value*s+.18f*f);
            const float width=size*(.11f+.13f*noise(seed+4U))*sat(arc*3.5f);
            const float clearance=1.f-.82f*c.overlap(root+Up*h);
            streetSlab(c,root,aim,width*clearance,h*clearance,col,seed);
            if (j==1) c.soot(root+Up*h,width*2.56f,width*1.81f,.37f,.47f*arc,seed,Canvas::Sand);
        }
        if (b.element==Element::Arc) {
            if (i%3==1) c.bolt(lip,center+dir*(reach*.37f)+Up*(size*.79f),col,
                                .76f,shock*.88f,key+tick*37U,1);
        } else if (b.element==Element::Fire) {
            const float w=size*(.14f+.21f*noise(key+67U));
            c.billow(lip+Up*(w+t),w,w*2.11f,.54f*std::sin(angle),shock,.85f*gain,key);
            c.soot(lip+Up*(w+t*1.34f),w*1.64f,w*2.63f,.36f,.42f*gain,key+7U);
        } else {
            // Corruption hooks the outer fragments and pulls back inward.
            const P side=cross3(dir,Up);
            const P end=between(lip,center,.14f+.86f*smooth(t));
            const float reachUp=size*(.27f+.55f*noise(key+191U))*shock;
            const P peak=lip+Up*reachUp+side*(.41f*shock);
            P prev=lip;
            for (int k=1;k<=8;++k) {
                const float u=float(k)*.125f;
                const P next=between(between(lip,peak,u),between(peak,end,u),u);
                const Mat m=plasma(mix(col.rim,col.mote,sq(u)),2.f,gain);
                c.strip(prev,next,.017f*size,.017f*size,m,m);
                prev=next;
            }
            c.halo(end,.082f*size,plasma(col.mote,1.89f,gain),.6f);
        }
    }
}

#include "ultimate_fx.inl"

void enemyRelease(Canvas& c, const Burst& b) {
    const bool drone=b.shooter==EnemyKind::Drone, gunner=b.shooter==EnemyKind::Gunner;
    const Palette col=drone || gunner ? Lane : lobber(b.shooter) ? shellInk(b.shooter) :
                      b.form==BossForm::Whiteout || b.form==BossForm::Maelstrom ? huntInk(b.form) :
                      b.shooter==EnemyKind::Boss ? hostileBolt(b.element) : Bile;
    const float heat=1.f-b.phase();
    if (meleeSocket(b.shooter)) {
        c.halo(b.from,.48f*b.scale,plasma(Lane.mote,2.13f,heat),.68f);
        c.light(b.from,Lane.rim,1.91f,b.scale*heat);
        return;
    }
    c.star(b.from,.8f*b.scale,col,heat,.37f);
    c.light(b.from,col.rim,2.4f,b.scale*heat);
    if (drone && len2(b.to-b.from)>.01f) {
        const float burn=1.f-smooth(b.age/.091f);
        c.streak(b.from,b.to,.153f,plasma(col.rim,2.28f,burn),plasma(col.mote,1.74f,burn),.47f);
        c.line(b.from,b.to,.022f,plasma(col.core,4.53f,burn));
        c.halo(b.to,.44f,plasma(col.rim,1.82f,heat),.68f);
        c.light(b.to,col.rim,2.12f,1.27f*burn);
    } else if (gunner) {
        const float yaw=std::atan2(b.to.z-b.from.z,b.to.x-b.from.x);
        for (int i=-1;i<=1;++i) {
            const P d=radial(yaw+float(i)*(Pi/15.f));
            c.streak(b.from,b.from+d*((i?.72f:1.04f)*heat),.079f*heat,
                     plasma(col.core,3.67f,heat),plasma(col.rim,1.f,0));
        }
    }
}

void drawBurst(Canvas& c, const Burst& b) {
    const float t=b.phase();
    switch (b.kind) {
        case EventKind::Hit:
        case EventKind::Kill:
        case EventKind::Hurt:
        case EventKind::Down: impact(c,b); break;
        case EventKind::Quake: quake(c,b); break;
        case EventKind::Rail: railShot(c,b); break;
        case EventKind::Cast:
            if (b.element==Element::Arc) castArc(c,b);
            else if (b.element==Element::Fire) castFire(c,b);
            else castBlight(c,b);
            break;
        case EventKind::Chain: {
            const bool crowd=b.emphasis<.74f;
            if (crowd && b.age+.0001f<float(b.key%3U)*TickDt) break;
            const U entropy=b.key+U(t*4.f)*557U;
            const P mid=between(b.from,b.to,.53f);
            c.bolt(b.from,b.to,Arc,.63f+.79f*b.emphasis,(1.f-smooth(t))*b.emphasis*(crowd?.83f:1.f),
                   entropy,b.emphasis>.75f ? 2 : 1);
            c.light(mid,Arc.rim,2.32f,1.02f*b.emphasis*(1.f-t));
            break;
        }
        case EventKind::Corrupt: siphon(c,b); break;
        case EventKind::Blast: blast(c,b); break;
        case EventKind::Spawn: break; // Arrival tracks the body, including late snapshots.
        case EventKind::EnemyAttack: enemyRelease(c,b); break;
        case EventKind::Ignite:
        case EventKind::Swing: break; // Handled by samples and physical particles.
        default: pulse(c,b); break;
    }
}

const Enemy* findEnemy(const State& s, U id) {
    for (int i=0;i<s.enemyCount;++i) if (s.enemies[i].id==id) return &s.enemies[i];
    return nullptr;
}
#include "overdrive_fx.inl"
} // namespace fx_detail

using namespace fx_detail;

int drawDangerRims(Geo& rims, const State& state) {
    const int count=std::clamp(state.hazardCount,0,MaxHazards);
    // Lay in every timed footprint before the risk boundaries. Overlaps
    // must never tint a neighbouring shot, lane or shockwave edge.
    const SlamLayers slams(state);
    for (int k=0;k<slams.count;++k) {
        const int i=slams.order[k];
        slamClock(rims,state.hazards[i],slams.layers[i]);
    }
    const auto drawEdge=[&](int i) {
        const auto& h=state.hazards[i];
        if (!h.hostile || !std::isfinite(h.radius) || h.radius<=0.f) return;
        const float phase=sat(h.phase);
        const P p=lift(h.pos);
        const WarningEdge edge(rims,h.radius,smooth((phase-.59f)/.41f),
                               h.kind==HazardKind::Slam || h.kind==HazardKind::Shockwave);
        switch (h.kind) {
            case HazardKind::Slam: {
                const auto& layer=slams.layers[i];
                if (!layer.sameEdge)
                    edge.arc(p,h.radius,0.f,Tau,1.f,layer.dense() ? layer.simultaneous : nullptr);
                break;
            }
            case HazardKind::Pool:
            case HazardKind::Bolt: edge.arc(p,h.radius); break;
            case HazardKind::Beam: edge.lane(p,lift(h.to),h.radius); break;
            case HazardKind::Shockwave: {
                const float radius=h.radius*phase;
                edge.arc(p,radius+.42f);
                edge.arc(p,radius-.42f,0.f,Tau,-1.f);
                break;
            }
            default: break;
        }
    };
    const auto imminent=[](const Hazard& h) {
        return h.kind==HazardKind::Shockwave || h.kind==HazardKind::Pool ||
            ((h.kind==HazardKind::Slam || h.kind==HazardKind::Beam) &&
             h.duration*(1.f-sat(h.phase))<=.65f);
    };
    for(int i=0;i<count;++i)if(!imminent(state.hazards[i]))drawEdge(i);
    const int first=int(rims.vertices.size());
    for(int i=0;i<count;++i)if(imminent(state.hazards[i]))drawEdge(i);
    return first;
}

struct Fx::Impl {
    State frame{};
    std::array<Trail,MaxPlayers> trails{};
    Pool<Burst,96> bursts;
    // A whole pack may die after the local weapon connects. Reserve the
    // first direct contact of a dense volley independently of falling bodies.
    Pool<Burst,3> leadHits;
    bool leadTaken{};
    overdrive_fx::Releases overdrive;
    TeamArtRig teamArt;
    Pool<Burst,MaxPlayers*3> releases; // Preserve the weapon through a screenful of kills.
    mote::Spells spells;
    Pool<Salvage,Salvage::capacity> deliveries;
    std::array<UltimateFx,MaxPlayers> ultimates{};
    std::array<ReactionFx,MaxPlayers> passives{};
    Pool<ReactionFx,16> reactions;
    // A cooldown reset can chain eight 160 ms slides in one fence lifetime.
    // Neither a cleave nor a raid announcement can evict a live line.
    Pool<drive::Fence,MaxPlayers*8> fences;
    Pool<ReactionFx,MaxPlayers*4> driveHits;
    // Each diver can have one counter in flight, independently of a
    // simultaneous passive, stolen drive or chain of ordinary procs.
    std::array<ReactionFx,MaxPlayers> counters{};
    ReactionFx transfer,overload; // One raid and one district clock for the whole crew.
    // Both cuts can arrive in the same batch, even from the same seat.
    // The ID selects a tower, never a player or an enemy.
    std::array<ReactionFx,2> relayCuts{};
    ChoirFall choir;
    Fragments particles;
    float time{}, impulse{}, pickupPressure{}, victoryAge{};
    int local{};
    U eventTick{};
    bool valid{}, sent{}, carryingDrive{};

    // An event can be visible to several players. Attenuation keeps a remote
    // partner's chain kills from repeatedly kicking the local player's camera.
    float proximity(Vec2 position) const {
        const Player& p=frame.players[local];
        if (!p.active) return 1.f;
        return 1.f-smooth((dist(position,p.pos)-2.f)/10.f);
    }

    // Returns the number of extra events consumed by a compound release.
    int trigger(const Event& event, int ordinal, bool woven, float crowd) {
        const int slot=event.slot;
        const bool owned=slot>=0 && slot<MaxPlayers;
        const bool localSource=owned && slot==local;
        const float near=proximity(event.to);
        const float shake=localSource ? .66f+.34f*near : .44f*near;
        const P aim=unit(lift(event.to-event.from,0.f),Up);
        const bool magic=owned && frame.players[slot].diver==Diver::Mote;
        const Palette col=magic ? mote::ink(event.element) : energy(event.element);
        const U key=hash32(frame.seed+frame.tick*167U+U(ordinal)*1057U+event.id*359U);
        Random rnd{key};
        Burst b{};
        b.key=key;
        b.kind=event.kind;
        b.element=event.element;
        b.value=event.value;
        b.from=lift(event.from);
        b.to=lift(event.to);
        b.hostile=!owned;
        b.magic=magic;
        float motor=0.f;
        bool lead=false;
        // Only these effects need a body sample. A signature index, piston
        // tier or pickup number can coincide with the ID of a living boss.
        const bool entity=event.kind==EventKind::EnemyAttack || event.kind==EventKind::Hit ||
                          event.kind==EventKind::Kill || event.kind==EventKind::Chain ||
                          event.kind==EventKind::Ignite || event.kind==EventKind::Corrupt ||
                          ((event.kind==EventKind::Rail || event.kind==EventKind::Spell) && event.id!=0);
        const Enemy* target=entity ? findEnemy(frame,event.id) : nullptr;
        const float contact=target ? std::clamp(monsterHeight(*target,frame.tyrant)*.57f,.45f,2.1f) : .89f;
        const bool boss=target && target->kind==EnemyKind::Boss;
        if (!boss && crowd<1.f)
            b.emphasis=std::clamp(crowd*(.71f+.56f*noise(key+121U)),.27f,1.f);

        switch (event.kind) {
            case EventKind::Swing:
                // A wind-up has no hit feedback. The trail carries the swing.
                return 0;
            case EventKind::Trigger: {
                // Never round a malformed wire value into another combat cue.
                if (!owned || !(event.value>=0.f && event.value<float(Reaction::Count)) ||
                    std::trunc(event.value)!=event.value ||
                    !std::isfinite(lengthSq(event.from)+lengthSq(event.to))) return 0;
                const Reaction kind=Reaction(U(event.value));
                // Team art owns Link and Drone. Neither cue may occupy a
                // legacy reaction slot or dim an unrelated release.
                if (kind==Reaction::Link || kind==Reaction::Drone) return 0;
                if (kind>=Reaction::Scissor && kind<=Reaction::Market) {
                    overdrive.begin(frame,event,kind,key,time);
                    return 0;
                }
                if (kind==Reaction::Wire) {
                    fences.add()={b.from,b.to,slot};
                    return 0;
                }
                const bool cut=kind==Reaction::Sever || kind==Reaction::Blackout;
                if (cut && (!event.id || event.id>relayCuts.size() || relayCuts[event.id-1].active() ||
                            lengthSq(event.to-event.from)>sq(float(MapSize)))) return 0;
                const bool raid=kind==Reaction::RaidStart || kind==Reaction::DriveWon;
                if (raid && event.id>=unsigned(driveCount)) return 0;
                if (kind==Reaction::Overload && (!event.id || event.id>maxHeat)) return 0;
                const bool aimed=kind==Reaction::Unhook || kind==Reaction::Sidestep ||
                                 kind==Reaction::LockOn || kind==Reaction::Execute || kind==Reaction::Block ||
                                 kind==Reaction::Graft || kind==Reaction::Lens || kind==Reaction::Hunter;
                const Enemy* actor=aimed && event.id ? findEnemy(frame,event.id) : nullptr;
                ReactionFx release{kind};
                release.begin(event,frame.players[slot],trails[slot].live,actor,key,time);
                if (raid) {
                    transfer=release; // id is hardware, including Wire (zero)
                    const auto& p=frame.players[slot];
                    carryingDrive=kind==Reaction::DriveWon && p.active && p.action!=Action::Down &&
                                  lengthSq(p.pos-event.to)<sq(1.5f);
                }
                else if (kind==Reaction::Overload) overload=release;
                else if (kind>=Reaction::Unhook && kind<=Reaction::Sidestep) counters[slot]=release;
                else if (cut) relayCuts[event.id-1]=release;
                else if (kind>=Reaction::Mortar && kind<=Reaction::Vortex) driveHits.add()=release;
                else if (release.passive()) passives[slot]=release;
                else {
                    // The same proc can be reported by several contacts in a cleave.
                    for (const auto& other:reactions)
                        if (other.kind==kind && other.owner==slot && other.age<.065f &&
                            len2(other.center-release.center)<sq(.3f)) return 0;
                    reactions.add()=release;
                }
                return 0;
            }
            case EventKind::Salvage:
                if (mote::plausible(event) && event.value>=0.f && event.value<float(itemCount) &&
                    std::trunc(event.value)==event.value && validItem(ItemId(int(event.value)))) {
                    int roll=0;
                    for (int i=ordinal-1;i>=0 && roll<Salvage::maxRolls-1;--i) {
                        const auto& prev=frame.events[i];
                        if (prev.kind!=event.kind || prev.id!=event.id || prev.slot!=slot) break;
                        ++roll;
                    }
                    deliveries.add().begin(event,frame.players[slot],key,roll);
                }
                return 0;
            case EventKind::Spell:
                if (!mote::plausible(event) || !(event.value>=0.f && event.value<=float(mote::Cue::Freeze)) ||
                    std::trunc(event.value)!=event.value) return 0;
                if (event.value==float(mote::Cue::Pulse)) {
                    ultimates[slot].pulse(event,frame.players[slot],trails[slot].live,key);
                    return 0;
                }
                motor=spells.begin(event,frame.players[slot],target,contact,key,time);
                break;
            case EventKind::Ultimate: {
                if (!mote::plausible(event) || event.id>U(Signature::Nova) || !std::isfinite(event.value) ||
                    event.value<=0.f || event.value>float(MapSize)) return 0;

                const float force=event.id==U(Signature::FaultLine) ? 1.f : .87f;
                const float gain=localSource ? 1.f : .44f*std::max(near,proximity(event.from));
                impulse=std::max(impulse,force*gain);
                return ultimates[slot].begin(frame,ordinal,trails[slot].live,key);
            }
            case EventKind::Rail: {
                if (owned) b.attacker=slot;
                b.value=std::clamp(event.value,0.f,5.f);
                const bool power=b.value>=2.f;
                b.scale=power ? 1.27f+.16f*(b.value-2.f) : b.value>=1.f ? 1.03f : .76f;
                b.life=.103f+.13f*b.scale;
                b.from+=Up;
                b.right=unit(cross3(aim,Up));
                if (owned && frame.players[slot].active && frame.players[slot].diver==Diver::Sable &&
                    frame.players[slot].action!=Action::Down) {
                    // scatter() records left, right, then centre. In a short
                    // batch the last available pellet still carries the vent.
                    if (!power && frame.players[slot].alternate && ordinal+1<frame.eventCount) {
                        const auto& next=frame.events[ordinal+1];
                        b.wing=next.kind==EventKind::Rail && next.slot==slot && next.from==event.from &&
                               next.element==event.element && next.value==event.value;
                        if (b.wing) b.scale*=.75f;
                    }
                    const BladePose& gun=trails[slot].live;
                    b.from=gun.tip;
                    const P f=unit(b.from-P(gun.base)), u=gun.edge;
                    b.right=unit(cross3(f,u),b.right);
                    const P port=P(gun.base)+b.right*.106f+u*.023f+f*.103f;
                    const float speed=rnd.range(2.9f,4.9f);
                    const P velocity=b.right*speed+Up*rnd.range(2.61f,3.83f)-f*.86f;
                    if (!b.wing) fleck(particles,FleckKind::Capacitor,port,velocity,col.core,col.rim,
                                       power?.095f:.065f,.72f,rnd);
                }
                b.to.y=target && b.value==0.f ? contact : lerp(b.from.y,.96f,.58f);
                // A close target or obstruction can be inside the weapon's
                // length. Let the impact speak without projecting backwards.
                if (aim.y!=0.f || dot3(b.to-b.from,aim)<=0.f) b.to=b.from;
                if (!b.wing) shatter(particles,b.from,aim,col,power?19:7,.41f*b.scale,key);
                motor=power ? .53f : b.value>=1.f ? .21f : .125f;
                break;
            }
            case EventKind::Quake: {
                if (owned) b.attacker=slot;
                b.scale=event.id ? 1.16f+.14f*float(std::min(event.id,4U)-1U) : 1.f;
                b.life=.46f+.17f*b.scale;
                shatter(particles,b.to+Up*.08f,Up,col,event.id?58:33,b.scale,key,event.id?18:11);
                motor=event.id ? .69f+.18f*(b.scale-1.f) : .42f;
                break;
            }
            case EventKind::Dash:
                if (magic) {
                    if (!mote::plausible(event)) return 0;
                    motor=spells.begin(event,frame.players[slot],nullptr,0.f,key,time);
                    break;
                }
                if (owned) b.attacker=slot;
                b.life=.23f;
                b.scale=.88f;
                shatter(particles,b.from+Up*.21f,-aim,col,10,.73f,key);
                motor=.09f;
                break;
            case EventKind::Cast:
                if (magic) {
                    if (!mote::plausible(event)) return 0;
                    motor=spells.begin(event,frame.players[slot],nullptr,0.f,key,time);
                    break;
                }
                if (owned && frame.players[slot].diver!=Diver::Vesper) return 0;
                if (owned) b.attacker=slot;
                b.life=event.element==Element::Arc ? .33f : .53f;
                if (owned) b.from=trails[slot].live.tip;
                else b.from+=Up;
                shatter(particles,b.to+Up*.21f,Up,col,56,1.24f,key,7);
                motor=.54f;
                break;
            case EventKind::Hit:
            case EventKind::Kill: {
                if (owned) b.attacker=slot;
                const bool kill=event.kind==EventKind::Kill;
                if (kill) spells.thaw(event.id);
                if (!kill) {
                    // One full impact instead of two coincident white flashes.
                    for (int i=ordinal+1;i<frame.eventCount;++i) {
                        const Event& candidate=frame.events[i];
                        if (candidate.kind==EventKind::Kill && candidate.id==event.id) return 0;
                    }
                }
                b.to.y=contact;
                b.from.y=.89f;
                P direction=aim;
                if (owned && target && lengthSq(event.from-frame.players[slot].pos)<.25f) {
                    b.to=trails[slot].contact(b.to,target->radius,monsterHeight(*target,frame.tyrant),direction);
                }
                b.from=b.to-direction;
                if (boss && kill) {
                    choir.begin(*target,b,time,frame.tyrant);
                    shatter(particles,b.to,direction,col,24,1.1f,key,6);
                    motor=1.f;
                    break;
                }
                lead=localSource && !leadTaken && frame.enemyCount>=64 &&
                    frame.players[slot].active && lengthSq(event.from-frame.players[slot].pos)<sq(.75f);
                b.life=kill ? .47f : .286f;
                b.scale=std::clamp(.59f+event.value*.006f,.66f,1.07f);
                if (kill) b.scale*=1.22f;
                b.scale*=.74f+.26f*b.emphasis;
                const int chips=kill ? 7 : 1;
                const int sparks=int((kill ? 27.f : 17.f)*b.emphasis);
                shatter(particles,b.to,direction,col,chips+sparks,b.scale,key,chips);
                motor=kill ? .32f : b.scale*.22f;
                break;
            }
            case EventKind::Hurt:
            case EventKind::Down:
                if (event.kind==EventKind::Hurt && ordinal+1<frame.eventCount &&
                    frame.events[ordinal+1].kind==EventKind::Down &&
                    frame.events[ordinal+1].slot==slot) return 0;
                b.life=.26f;
                b.emphasis=1.f;
                b.scale=event.kind==EventKind::Down ? 1.49f : .91f;
                b.to.y=.94f;
                shatter(particles,b.to,aim,Wound,16,b.scale,key,2);
                motor=localSource ? .63f*b.scale : .2f;
                break;
            case EventKind::Chain:
                if (owned) {
                    b.attacker=slot;
                    for (int i=0;i<fences.count;++i) fences.records[i].trip(event);
                }
                b.life=.19f;
                b.from.y=.91f;
                b.to.y=contact;
                break;
            case EventKind::Ignite:
                for (int i=0;i<10;++i) {
                    const P d=radial(Tau*rnd.sample());
                    const P v=d*2.74f+Up*rnd.range(.74f,3.4f);
                    const float size=rnd.range(.011f,.044f);
                    const float life=rnd.range(.21f,.57f);
                    fleck(particles,FleckKind::Cinder,b.to+Up*contact,v,
                          Ember.core,Ember.wake,size,life,rnd);
                }
                return 0;
            case EventKind::Corrupt:
                if (owned) b.attacker=slot;
                b.life=.42f;
                b.to.y=contact;
                if (owned) b.from=lift(frame.players[slot].pos,.93f);
                break;
            case EventKind::Blast: {
                if (owned) b.attacker=slot;
                if (woven) {
                    b.life=.59f;
                    b.fireRadius=frame.events[ordinal+1].value;
                    b.blightRadius=frame.events[ordinal+2].value;
                    for (int i=0;i<3;++i)
                        shatter(particles,b.to+Up*.39f,Up,energy(Element(i)),13,1.24f,key+U(i)*47U);
                    motor=.72f;
                    break;
                }
                b.evade=owned && frame.players[slot].action==Action::Dash && event.value<2.f;
                if (owned && event.element==Element::Arc && ordinal>0) {
                    const auto& previous=frame.events[ordinal-1];
                    if (previous.kind==EventKind::Cast && previous.slot==slot &&
                        previous.element==event.element && previous.to==event.to)
                        b.scale=ArcCore;
                }
                b.life=event.value>2.f ? .39f : .245f;
                const bool heavy=event.value>2.68f;
                if (b.hostile) {
                    shatter(particles,b.to+Up*.24f,Up,event.element==Element::Corruption?Rupture:Wound,
                            heavy?27:9,heavy?1.03f:.58f,key,heavy?6:2);
                }
                motor=heavy ? .39f : .12f;
                break;
            }
            case EventKind::EnemyAttack: {
                if (!target || (!hasMuzzle(*target) && !meleeSocket(target->kind))) return 0;
                b.shooter=target->kind;
                if (boss) b.form=target->bossForm;
                const bool drone=b.shooter==EnemyKind::Drone, gunner=b.shooter==EnemyKind::Gunner;
                b.life=drone ? .121f : gunner ? .104f : .155f;
                if (lobber(b.shooter)) {
                    // Flight has finished. Discharge on the marked floor.
                    b.from=lift(event.to,.36f);
                    b.scale=.86f;
                    shatter(particles,b.from,Up,shellInk(b.shooter),8,.49f,key);
                    break;
                }
                b.from=monsterMuzzle(*target,time,frame.tyrant);
                if (meleeSocket(b.shooter)) {
                    const bool heavy=b.shooter==EnemyKind::Breaker || b.shooter==EnemyKind::Warden;
                    b.life=.107f;
                    b.scale=heavy ? 1.14f : .64f;
                    const P drift=heavy ? Up : -cross3(radial(target->yaw),Up);
                    P source=b.from;
                    source.y=std::max(DebrisFloor,source.y);
                    shatter(particles,source,drift,Lane,heavy?12:5,.52f*b.scale,key,heavy?3:0);
                    break;
                }
                b.scale=boss ? 1.61f : drone ? 1.18f : .79f;
                if (gunner) b.to=b.from+radial(target->yaw);
                if (drone) {
                    b.to.y=.64f;
                    if (aim.y!=0.f || dot3(b.to-b.from,aim)<=0.f) b.to=b.from;
                }
                const Palette ink=boss ? huntInk(target->bossForm) : drone || gunner ? Lane : Bile;
                shatter(particles,b.from,aim,ink,boss?18:7,.62f*b.scale,key);
                break;
            }
            case EventKind::Spawn: return 0;
            case EventKind::Pickup:
            case EventKind::Boon:
            case EventKind::Revive:
                b.life=.49f;
                b.scale=event.kind==EventKind::Pickup ? .7f : 1.37f;
                shatter(particles,b.to+Up*.56f,Up,reward(b),11,b.scale*.62f,key);
                break;
            case EventKind::Clear:
            case EventKind::Victory:
            case EventKind::Defeat:
                if (event.kind==EventKind::Clear && frame.phase==RunPhase::Victory) return 0;
                if (event.kind==EventKind::Victory && choir.active()) return 0;
                b.life=1.09f;
                b.scale=event.kind==EventKind::Victory ? 5.2f : 3.7f;
                break;
        }
        if (motor>0.f) impulse=std::max(impulse,sat(motor*shake));
        if (b.kind==EventKind::Quake || b.kind==EventKind::Rail) releases.add()=b;
        else if (lead) {
            b.emphasis=std::max(.84f,b.emphasis);
            leadHits.add()=b;
            leadTaken=true;
        } else if (b.life>0.f) bursts.add()=b;
        return woven ? 2 : 0;
    }

    void update(const State& s, float dt, int localPlayer) {
        // Mirror the viewport clock. An unchanged tick can mean a fractional
        // presentation frame, a waiting host, or the end of the run.
        if (!valid) time=float(s.tick)*TickDt;
        time+=dt;
        // A stolen chip can take half a second to arrive. Keep it above the
        // departing operator. Freeze at the last good position if the seat
        // goes away, changes hands or jumps. Combat contacts never follow.
        if (carryingDrive && transfer.active()) {
            const auto& before=frame.players[transfer.owner];
            const auto& now=s.players[transfer.owner];
            carryingDrive=now.active && now.action!=Action::Down && now.diver==before.diver &&
                          lengthSq(now.pos-before.pos)<sq(diverDashDistance(now.diver)+1.f);
            if (carryingDrive) transfer.center=lift(now.pos);
        }
        frame=s;
        valid=true;
        local=std::clamp(localPlayer,0,MaxPlayers-1);
        frame.enemyCount=std::clamp(frame.enemyCount,0,MaxEnemies);
        frame.hazardCount=std::clamp(frame.hazardCount,0,MaxHazards);
        frame.pickupCount=std::clamp(frame.pickupCount,0,MaxPickups);
        frame.eventCount=std::clamp(frame.eventCount,0,MaxEvents);
        // Keep the green cross legible but quiet under a crowd. A wounded
        // observer should still see urgently needed healing at full strength.
        const auto& observer=frame.players[local];
        victoryAge=frame.phase==RunPhase::Victory ? std::min(.21f,victoryAge+dt) : 0.f;
        int close=0;
        if (observer.active && combatActive(frame)) {
            for (int i=0;i<frame.enemyCount;++i) {
                const auto& e=frame.enemies[i];
                if (e.action!=EnemyAction::Dead && lengthSq(e.pos-observer.pos)<sq(9.f))
                    ++close;
            }
        }
        const float pressure=smooth((float(close)-1.f)/5.f);
        pickupPressure+=(pressure-pickupPressure)*(1.f-std::exp(-dt*(pressure>pickupPressure?21.f:4.f)));
        impulse*=std::exp(-dt*17.5f);
        if (impulse<.0001f) impulse=0.f;
        const auto advance=[dt](Burst& b) { b.age+=dt; return b.age<b.life; };
        bursts.step(advance);
        leadHits.step(advance);
        leadTaken=false;
        overdrive.advance(dt);
        teamArt.advance(dt);
        releases.step(advance);
        spells.advance(frame,dt);
        deliveries.step([&](Salvage& item) { return item.advance(frame,dt); });
        const auto advanceReaction=[dt](auto& r) { r.age+=dt; return r.active(); };
        reactions.step(advanceReaction);
        fences.step(advanceReaction);
        driveHits.step(advanceReaction);
        if (transfer.active()) transfer.age+=dt;
        if (overload.active()) overload.age+=dt;
        for (auto& r:relayCuts) if (r.active()) r.age+=dt;
        for (auto& r:counters) if (r.active()) {
            r.age+=dt;
            // Only the clip on Sable's retained sight moves. A late cue
            // still opens at the reported point if the mark has gone away.
            if (r.kind!=Reaction::Sidestep || !r.id || !r.active() || dt<=0.f) continue;
            const auto& p=frame.players[r.owner];
            if (!p.active || p.diver!=Diver::Sable || p.focus!=r.id) continue;
            const auto* mark=findEnemy(frame,r.id);
            if (mark && mark->hp>0.f && mark->action!=EnemyAction::Dead &&
                len2(lift(mark->pos)-r.center)<sq(1.5f)) r.center=lift(mark->pos);
        }
        for (auto& r:passives) if (r.active()) r.age+=dt;
        for (auto& u:ultimates) if (u.active()) u.age+=dt;
        if (choir.active()) choir.age+=dt;
        particles.step([dt](Fleck& p) { return p.step(dt); });
        for (int i=0;i<MaxPlayers;++i)
            trails[i].sample(frame.players[i],time,dt,i,particles);
        if (frame.eventCount && (!sent || eventTick!=frame.tick)) {
            // A volley can hit a dozen actors at once. Give the discharge a
            // single bright centre and let each struck target carry a smaller
            // share of the flash, independent of other players' attacks.
            std::array<int,MaxPlayers> hits{},kills{};
            std::array<float,MaxPlayers> crowd{};
            for (int i=0;i<frame.eventCount;++i) {
                const Event& e=frame.events[i];
                if (e.slot<0 || e.slot>=MaxPlayers) continue;
                if (e.kind==EventKind::Hit) ++hits[e.slot];
                if (e.kind==EventKind::Kill) ++kills[e.slot];
            }
            for (int i=0;i<MaxPlayers;++i)
                crowd[i]=std::sqrt(2.f/float(std::max({2,hits[i],kills[i]})));
            for (int i=0;i<frame.eventCount;++i) {
                const bool woven=weaveAt(frame,i);
                const auto& e=frame.events[i];
                teamArt.receive(e,time);
                i+=trigger(e,i,woven,e.slot>=0 && e.slot<MaxPlayers ? crowd[e.slot] : 1.f);
            }
            eventTick=frame.tick;
            sent=true;
        }
    }

    void draw(Canvas& c,bool high) const {
        if (!valid) return;
        const auto& observer=frame.players[local];
        const bool reduced=!high || frame.enemyCount>=64 || frame.hazardCount>24;
        c.reduced=reduced;
        const SlamLayers slams(frame);
        for (int i=0;i<frame.hazardCount;++i) {
            const Hazard& h=frame.hazards[i];
            if (h.kind==HazardKind::Fire && !h.hostile && observer.active && c.invSpine==0.f)
                c.protect(heroSkeleton(observer,time),0.f);
            drawHazard(c,h,frame.hazardCount>24,reduced,slams.layers[i]);
        }
        for (int i=0;i<frame.enemyCount;++i) {
            const auto& e=frame.enemies[i];
            if (e.action==EnemyAction::Idle && e.pattern>=0 && e.duration>0.f) emergence(c,e);
            drawEnemyVfx(c,e,frame.tyrant);
            if(frame.call.marks(e.id) && e.hp>0) {
                // A broken line of pings over the operator remains distinct
                // from the solid orange rings marking damaging ground.
                const auto col=pigment(0xffb423);
                const P head=lift(e.pos,1.92f);
                const float u=std::fmod(float(BanditCall::duration-frame.call.ticks)/54.f,1.f);
                for(int k=0;k<2;++k) {
                    const float t=std::fmod(u+.5f*k,1.f);
                    c.ring(head+Up*(t*.66f),.24f+t*.49f,.026f,plasma(col,1.75f,.83f*(1-t)),24);
                }
            }
        }
        const float healthy=smooth((observer.hp/std::max(1.f,observer.maxHp)-.32f)/.38f);
        for (int i=0;i<frame.pickupCount;++i) {
            const Pickup& pickup=frame.pickups[i];
            // Cache locations from distant districts remain in the snapshot.
            if (observer.active && lengthSq(observer.pos-pickup.pos)>sq(42.f)) continue;
            drawPickup(c,pickup,1.f-.69f*healthy*pickupPressure,1.f-smooth(victoryAge/.21f));
        }
        if (frame.phase==RunPhase::Travel) drawWaypoint(c,frame.objective);
        // Preserve the far ends of cuts and forks. Only an ally's light projected
        // across the local melee area competes with the player and danger rims.
        float neighbours=0.f;
        if (observer.active) for (int i=0;i<MaxPlayers;++i) {
            const auto& ally=frame.players[i];
            if (i==local || !ally.active || ally.action==Action::Down) continue;
            neighbours+=1.f-smooth((dist(ally.pos,observer.pos)-3.f)/5.f);
        }
        const float dim=.27f*std::min(neighbours,1.f)+.17f*std::max(neighbours-1.f,0.f);
        const P focus=lift(observer.pos,.89f);
        const auto gain=[&](P p) {
            const P d=p-focus;
            const float r2=len2(d)-sq(dot3(d,c.view));
            return 1.f-dim*(1.f-smooth((r2-sq(2.f))/(sq(6.f)-sq(2.f))));
        };
        if (observer.active && observer.diver==Diver::Rook && observer.action!=Action::Down) {
            float cover=0.f;
            for (const Burst& b:releases) if (b.kind==EventKind::Quake && b.attacker==local)
                cover=std::max(cover,(b.scale>1.f ? 1.f : .71f)*(1.f-smooth((b.age-.25f)/.24f)));
            if (cover>0.f) c.protect(heroSkeleton(observer,time),cover);
        }
        // Multiple fresh storms or rail volleys can add up to white even
        // outside the close melee mask. Budget just the coincident peaks.
        float volley=0.f;
        if (observer.active) for (const auto& u:ultimates) if (u.active()) {
            const P span=u.target-u.origin;
            const P nearPoint=u.origin+span*sat(dot3(focus-u.origin,span)/std::max(.001f,len2(span)));
            const float here=1.f-smooth((mag(focus-nearPoint)-6.f)/10.f);
            volley+=here*(1.f-smooth((u.age-.22f)/.36f));
        }
        const float excess=std::max(0.f,volley-1.f);
        enum class Layer { Attack, Hardware, Signature, AreaBurst };
        const auto attack=[&](int owner,auto drawEffect,Layer layer=Layer::Attack) {
            const auto vertex=c.glow.vertices.size(), light=c.lights.size();
            const auto mist=c.smoke ? c.smoke->vertices.size() : 0;
            drawEffect();
            const bool ultimate=layer==Layer::Signature;
            const bool own=owner==local, areaBurst=layer==Layer::AreaBurst && observer.active;
            const bool bot=!own && unsigned(owner)<MaxPlayers && (frame.bots&(1u<<owner));
            const bool mask=areaBurst || ((layer!=Layer::Attack || own) && c.protection>0.f);
            const float share=(bot?.4f:1.f)/(1.f+(ultimate?(own?.18f:2.13f)*excess:0.f));
            const auto cover=[&](P point) {
                return areaBurst ? 1.f-c.clearance(point,.94f,1.74f) : c.overlap(point);
            };
            if (owner<0 || (!mask && (own || dim<=0.f) && share==1.f)) return;
            for (auto i=vertex;i<c.glow.vertices.size();++i) {
                auto& v=c.glow.vertices[i];
                if (mask) {
                    // Unlit surfaces have an emission floor. Fade the
                    // filament itself completely where it crosses a suit.
                    const float amount=cover(v.pos);
                    if (layer==Layer::Hardware || areaBurst)
                        v.color.a=static_cast<unsigned char>(v.color.a*(1.f-amount)+.5f);
                    else v.emission*=1.f-.94f*amount;
                }
                if (!own) v.emission*=gain(v.pos);
                v.emission*=share;
            }
            for (auto i=light;i<c.lights.size();++i) {
                auto& l=c.lights[i];
                if (mask) l.intensity*=1.f-(areaBurst?.91f:.63f)*cover(l.pos);
                if (!own) l.intensity*=gain(l.pos);
                l.intensity*=share;
            }
            if ((ultimate || areaBurst || bot) && c.smoke) for (auto i=mist;i<c.smoke->vertices.size();++i) {
                auto& v=c.smoke->vertices[i];
                const float keep=(1.f-.93f*cover(v.pos))*(own?1.f:gain(v.pos))*share;
                v.color.a=static_cast<unsigned char>(float(v.color.a)*keep+.5f);
            }
        };
        for (int i=0;i<MaxPlayers;++i) {
            const Player& p=frame.players[i];
            const auto& release=passives[i];
            if (release.active()) attack(i,[&] { release.draw(c,1.f); });
            if (counters[i].active()) attack(i,[&] { counters[i].draw(c,i==local?1.f:.65f); });
            if (!p.active) continue;
            const bool attacking=trails[i].knots.count || p.action==Action::Cast || p.action==Action::Attack;
            attack(attacking?i:-1,[&] { drawTrail(c,trails[i],p); });
            if (p.action==Action::Down) drawDown(c,p);
            else {
                // Only the local gunner needs to track the next priority hit.
                const Enemy* mark=i==local && p.diver==Diver::Sable && p.focus ?
                                  findEnemy(frame,p.focus) : nullptr;
                playerStatus(c,p,trails[i].live,mark,i==local);
            }
        }
        const float share=std::sqrt(4.f/float(std::max(4,reactions.count)));
        for (const auto& r:reactions) {
            attack(r.hostile() ? -1 : r.owner,[&] { r.draw(c,share); });
        }
        const float driveShare=std::sqrt(4.f/float(std::max(4,driveHits.count+reactions.count)));
        for (const auto& r:driveHits) attack(r.owner,[&] { r.draw(c,driveShare); });
        if (transfer.active()) attack(transfer.owner,[&] { transfer.draw(c,1.f); });
        if (overload.active()) overload.draw(c,1.f);
        for (const Burst& b:releases) attack(b.attacker,[&] { drawBurst(c,b); });
        for (const auto& r:spells.primary) attack(r.owner,[&] { r.draw(c,1.f); });
        if ((spells.area.count || spells.contacts.count) && observer.active && c.invSpine==0.f)
            c.protect(heroSkeleton(observer,time),0.f);
        for (const auto& r:spells.area)
            attack(r.owner,[&] { r.draw(c,1.f); },r.cue==mote::Cue::Cast ? Layer::AreaBurst : Layer::Attack);
        const float spellShare=std::sqrt(3.f/float(std::max(3,spells.contacts.count)));
        for (const auto& r:spells.contacts)
            attack(r.owner,[&] { r.draw(c,spellShare); },r.cue==mote::Cue::Fork ? Layer::Attack : Layer::AreaBurst);
        for (const auto& r:spells.ice) attack(r.owner,[&] { r.draw(c,1.f); });
        const float lootShare=std::sqrt(5.f/float(std::max(5,deliveries.count)));
        for (const auto& d:deliveries)
            attack(d.owner,[&] { d.draw(c,lootShare,deliveries.count); });
        for (const Burst& b:bursts) {
            // Both wide, friendly area releases can cover the local suit.
            // Exclude the hostile telegraphs, single-target siphon and Arc.
            const bool area=!b.hostile && (b.element==Element::Fire || b.element==Element::Corruption) &&
                            (b.kind==EventKind::Cast || b.kind==EventKind::Blast);
            if (area && observer.active && c.invSpine==0.f) c.protect(heroSkeleton(observer,time),0.f);
            attack(b.attacker,[&] { drawBurst(c,b); },area?Layer::AreaBurst:Layer::Attack);
        }
        for (const Burst& b:leadHits) attack(b.attacker,[&] { drawBurst(c,b); });
        if (choir.active()) choir.draw(c,observer);
        for (const Fleck& v:particles) v.draw(c);
        // A partner's line or signature can cross our suit. Keep the
        // projected torso mask off the danger rims and ordinary hits.
        if (overdrive.active(frame)) {
            if (observer.active && observer.action!=Action::Down && c.protection<1.f)
                c.protect(heroSkeleton(observer,time),1.f);
            overdrive.draw(c,frame,local,high,[&](int owner,auto paint) {
                attack(owner,paint,Layer::Hardware);
            });
        }
        if (fences.count || relayCuts[0].active() || relayCuts[1].active()) {
            if (observer.active && observer.action!=Action::Down && c.protection<1.f)
                c.protect(heroSkeleton(observer,time),1.f);
            const float wireShare=std::max(.55f,std::sqrt(4.f/float(std::max(4,fences.count))));
            for (const auto& r:fences) attack(r.owner,[&] { r.draw(c,wireShare); },Layer::Hardware);
            const float load=relayCuts[0].strength()+relayCuts[1].strength();
            const float cutShare=std::max(.63f,driveShare)/std::sqrt(std::max(1.f,load));
            for (const auto& r:relayCuts) if (r.active())
                attack(r.owner,[&] { r.draw(c,cutShare); },Layer::Hardware);
        }
        for (int i=0;i<MaxPlayers;++i) if (ultimates[i].active()) {
            if (observer.active && observer.action!=Action::Down && c.protection<1.f)
                c.protect(heroSkeleton(observer,time),1.f);
            attack(i,[&] { ultimates[i].draw(c); },Layer::Signature);
        }
        teamArt.draw(c.opaque,c.glow,c.lights,frame,time,local,high,c.view);
    }
};

Fx::Fx():impl(std::make_unique<Impl>()) {}
Fx::~Fx()=default;
Fx::Fx(Fx&&) noexcept=default;
Fx& Fx::operator=(Fx&&) noexcept=default;

void Fx::reset() { impl=std::make_unique<Impl>(); }
void Fx::update(const State& s, float dt, int localPlayer) {
    if (!impl || (impl->valid && (s.seed!=impl->frame.seed || s.tick<impl->frame.tick)))
        reset();
    impl->update(s,std::isfinite(dt) ? std::clamp(dt,0.f,2.f) : 0.f,localPlayer);
}
void Fx::draw(Geo& opaque, Geo& additive, std::vector<Light>& lights, Vector3 viewDir, Geo* smoke, bool high) const {
    if (!impl) return;
    Canvas c(opaque,additive,lights,viewDir,impl->time,smoke);
    impl->draw(c,high);
}
float Fx::kick() const { return impl ? impl->impulse : 0.f; }

} // namespace ml
