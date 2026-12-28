#include "monsters.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ml {
namespace {

// All rigs share a right-handed creature frame: nose +X, crown +Y, right +Z.
// Only the final vertex transform knows about yaw or the arena.
constexpr float tau = 6.28318530718f;
struct P {
    float x{}, y{}, z{};
    constexpr P operator+(P b) const { return {x+b.x,y+b.y,z+b.z}; }
    constexpr P operator-(P b) const { return {x-b.x,y-b.y,z-b.z}; }
    constexpr P operator*(float f) const { return {x*f,y*f,z*f}; }
};
constexpr P X{1,0,0}, Y{0,1,0}, Z{0,0,1};
constexpr float dp(P a,P b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
constexpr P cross3(P a,P b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
inline float magnitude(P p) { return std::sqrt(dp(p,p)); }
inline P unit(P v) { return v*(1.f/std::sqrt(std::max(1e-12f,dp(v,v)))); }
constexpr P mix(P a,P b,float k) { return a+(b-a)*k; }
constexpr float sat(float v) { return std::clamp(v,0.f,1.f); }
constexpr float ramp(float a,float b,float t) { float f=sat((t-a)/(b-a)); return f*f*(3.f-2.f*f); }
inline P turn(float r) { return {std::cos(r),0,std::sin(r)}; }

// Bend a two-bone chain towards the joint guide. At full extension we let
// the piston telescope rather than pull a planted foot through the ground.
P joint(P hip,P toe,P guide,float thigh,float shin) {
    P axis=toe-hip;
    float d=std::max(.001f,magnitude(axis));
    axis=axis*(1.f/d);
    float along=std::clamp(.5f*(d+(thigh*thigh-shin*shin)/d),0.f,d);
    return hip+axis*along+unit(guide-axis*dp(axis,guide))*std::sqrt(std::max(0.f,thigh*thigh-along*along));
}

// Stance moves back at constant world speed. Swing returns over a smooth arch.
// Distance is the stride across the support phase, not the whole gait cycle.
P step(float cycles,float distance,float lift,float support=.58f) {
    const float t=cycles-std::floor(cycles);
    if (t<support) return X*((.5f-t/support)*distance);
    const float p=(t-support)/(1.f-support), arc=p*(1.f-p)*4.f;
    // Match the body-relative velocity on both sides of toe-off and
    // landing. This keeps world speed at zero at both contact boundaries.
    const float carry=(1.f-support)/support*p*(1.f-p)*(1.f-2.f*p);
    return X*((ramp(0,1,p)-.5f-carry)*distance)+Y*(arc*arc*lift);
}


// Body colour, emitted radiance and surface travel with the sculpt. The
// bright cutting edges and ceramic shells read independently of arena lights.
struct Ink {
    unsigned rgb;
    float heat=0.f;
    Surface surface=Surface::Default;
};
constexpr Ink chassis{0x212329,0,Surface::Metal}, sinew{0x76383d,.046f,Surface::Skin}, tyre{0x110e14};
constexpr Ink steel{0x4e565d,.043f,Surface::Metal}, chrome{0x7d827c,.054f,Surface::Metal}, cord{0x95413d,.038f,Surface::Skin};
constexpr Ink bronze{0x714025,0,Surface::Metal}, plate{0x74644b,0,Surface::Metal}, bone{0xa98d64}, scarlet{0x671f1d,0,Surface::Metal};
constexpr Ink wine{0x6a3438,.043f,Surface::Skin}, oxide{0x492721,0,Surface::Metal}, ochre{0x8b4526,0,Surface::Metal}, ivory{0x9d8d71};
constexpr Ink pitch{0x080a0f,0,Surface::Skin}, raw{0x8a4a45,.054f,Surface::Skin}, tooth{0xdfc099,.083f};
// Keep the large areas of exposed bone matte. Only the eyes, strike and
// weapon cues need to survive the bloom threshold at normal exposure.
constexpr Ink chitin{0xd6ba9d,.069f}, dentin{0xb89171,.056f}, gum{0xad5d52,.048f,Surface::Skin};
constexpr Ink worn{0x948d7b,.073f,Surface::Metal}, rimSteel{0x677476,.069f,Surface::Metal};
constexpr Ink scaleMail{0x38353b,.018f,Surface::Metal}, brittle{0x876e55,.055f,Surface::Metal};
// Thin wet edges catch a sharp highlight against matte bone and the
// quieter material on the broad muscle bellies.
constexpr Ink fascia{0xa95950,.043f,Surface::Skin}, tendon{0xbb7860,.054f,Surface::Skin};
constexpr Ink lacquer{0x462738,.027f,Surface::Metal}, seam{0x32151e,.016f,Surface::Skin};
constexpr Ink oil{0x24303b,.016f,Surface::Metal}, scab{0x682629,.027f,Surface::Metal};
constexpr Ink danger{0xff220b,2.18f}, acid{0xa4de30,2.05f}, flare{0xff1746,1.92f};
constexpr Ink crown{0xff8c29,1.35f}, pearl{0xffc789,2.04f}, ember{0xf53313,1.16f};

struct Section {
    std::array<Vector3,12> p;
    int count;
    Vector3 center;
};

// Radial normals follow an animated cross section. Compute once per ring,
// so a tendon can bend without a facet flashing at each triangulated seam.
struct Round {
    std::array<Vector3,12> n{};
    void sample(const Section& s) {
        for(int i=0;i<s.count;++i) n[i]=Vector3Normalize(s.p[i]-s.center);
    }
};
bool curved(Ink ink) {
    return (ink.surface==Surface::Skin&&ink.rgb!=pitch.rgb)
        || ink.rgb==chitin.rgb||ink.rgb==dentin.rgb||ink.rgb==lacquer.rgb;
}
struct Circle {
    float u=0,v=0;
};
const auto& circle(int n) {
    // Profiles are generated once for each side count, never per monster.
    static const auto profiles=[] {
        std::array<std::array<Circle,12>,13> a{};
        for (int s=3;s<=12;++s)
            for (int i=0;i<s;++i) {
                const float r=tau*i/s;
                a[s][i]={std::cos(r),std::sin(r)};
            }
        return a;
    }();
    return profiles[n];
}


// The first formation is already waiting at the gate (pattern -1). Later
// groups share a crack in the pavement with the spawn FX. Delayed chasers
// must finish surfacing before a player can wipe the front rank with Arc.
struct Arrival {
    float rise=1,reach=0,land=0,bank=0;
    P offset{};
    Arrival(const Enemy& e,float side,Tyrant tyrant) {
        if(e.action!=EnemyAction::Idle||e.pattern<0||e.duration<=0.f) return;
        const float span=e.kind==EnemyKind::Boss?.74f:e.kind==EnemyKind::Hound?.39f:.46f;
        const float t=sat(e.phase*e.duration/std::min(e.duration,span));
        const float lag=.107f*float((e.id*2654435761u)>>24)/255.f;
        rise=ramp(.005f+lag,.55f+lag,t);
        reach=ramp(0,.29f+lag,t)*(1-ramp(.29f+lag,.55f+lag,t));
        land=ramp(.409f+lag,.62f+lag,t)*(1-ramp(.62f+lag,.99f,t));
        offset={-.247f*reach,-monsterHeight(e,tyrant)*(1-rise),0};
        bank=.226f*side*reach;
    }
    P place(P p) const {
        p.y+=.27f*reach*p.x+bank*p.z;
        return p+offset;
    }
};

// One fracture time per manufactured part, never per triangle. Rigid plates
// continue moving along the killing blow while the soft core folds beneath
// them. Everything is reconstructed from a snapshot, including on late joins.
struct Collapse {
    float t{},height{},pulse{},fold{},kick{},slide{},drop{},shade=1.f;
    P direction{},debris{};
    uint32_t seed{};
    void begin(const Enemy& e,P facing,Tyrant tyrant) {
        t=sat(e.phase);
        height=monsterHeight(e,tyrant);
        seed=e.id;
        const P away{e.pos.x-e.target.x,0,e.pos.z-e.target.z};
        direction=dp(away,away)>.0001f?unit(away):facing*(-1);
        // Hold the silhouette across the first 80 ms so even a 20 Hz
        // connection receives at least one clear contact pose.
        pulse=1-ramp(.12f,.325f,t);
        fold=ramp(.19f,.804f,t);
        kick=(.16f+.063f*height)*ramp(.0f,.23f,t)*(1-.54f*fold);
        slide=(.31f+.072f*height)*ramp(.215f,.76f,t);
        // Let a shot-down sentry lose altitude before the loose pieces
        // separate. Otherwise the grounded-fragment clamp would close the
        // entire hover gap on the first frame after half of the death pose.
        if(e.kind==EnemyKind::Drone)drop=.285f*ramp(.299f,.595f,t);
        shade=1-.76f*ramp(.29f,.86f,t);
        nextPart();
    }
    void nextPart() {
        if(t<=.21f) return;
        seed=seed*1664525u+1013904223u;
        const float lag=float(seed>>24)/255.f;
        const float speed=float((seed>>16)&255u)/255.f;
        const float side=float((seed>>8)&255u)/127.5f-1.f;
        const float start=.21f+.251f*lag;
        const float u=sat((t-start)/(.54f-.085f*lag+.059f*speed));
        const float arc=u*(2-u);
        debris=direction*((.063f+.389f*speed)*arc)+P{-direction.z,0,direction.x}*(.386f*side*arc);
        debris.y=-height*(.082f+.36f*u)*u;
    }
    Vector3 move(Vector3 v) const {
        const float weight=sat(v.y*(1.91f/height));
        const float thrust=slide+kick*weight+fold*.263f*v.y;
        return {v.x+direction.x*thrust+debris.x,v.y*(1-.733f*fold)+debris.y-drop,
                v.z+direction.z*thrust+debris.z};
    }
};

// The same nominal road plane clips both the buried legs of a spawn and
// fragments that have landed. This also prevents a mirrored second body.
void atGround(Geo& g,Vector3 a,Vector3 b,Vector3 c,Mat ink) {
    const auto edge=[](Vector3 hi,Vector3 lo) {
        auto p=hi+(lo-hi)*(hi.y/(hi.y-lo.y));
        p.y=0;
        return p;
    };
    if(a.y>=0&&b.y>=0&&c.y>=0) { g.tri(a,b,c,ink); return; }
    if(a.y<0&&b.y<0&&c.y<0) return;
    // Rotate to put the only point above (or below) the surface first.
    if((a.y<0)==(b.y<0)) { auto tmp=a; a=c; c=b; b=tmp; }
    else if((a.y<0)==(c.y<0)) { auto tmp=a; a=b; b=c; c=tmp; }
    if(a.y>=0) g.tri(a,edge(a,b),edge(a,c),ink);
    else {
        const auto ab=edge(b,a),ac=edge(c,a);
        g.tri(ab,b,c,ink);
        g.tri(ab,c,ac,ink);
    }
}

// Closed, tapered profiles give the shells their hammered facets. A single
// section can be shared across adjacent pieces of a tentacle or muzzle.
struct Sculpt {
    Geo& g;
    P origin,fwd,side;
    float flash,scale=1.f;
    uint32_t wearSeed=0;
    Collapse fall{};
    const Arrival* arrival=nullptr;
    float ignition=1.f,quiet=0.f;
    bool dying=false;
    Vector3 world(P p) const {
        p=p*scale;
        if(arrival) p=arrival->place(p);
        return {origin.x+fwd.x*p.x+side.x*p.z,origin.y+p.y,origin.z+fwd.z*p.x+side.z*p.z};
    }

    void face(Vector3 a,Vector3 b,Vector3 c,Ink ink);
    Vector3 normal(P n) const {
        const auto d=unit(n);
        return {fwd.x*d.x+side.x*d.z,d.y,fwd.z*d.x+side.z*d.z};
    }
    Section section(P center,P u,P v,int count) const {
        Section out{};
        out.count=count;
        out.center=world(center);
        const auto& profile=circle(count);
        for(int i=0;i<count;++i) {
            out.p[i]=world(center+u*profile[i].u+v*profile[i].v);
        }
        return out;
    }
    void soft(Vector3 a,Vector3 b,Vector3 c,Ink ink,Vector3 na,Vector3 nb,Vector3 nc) {
        const size_t before=g.vertices.size();
        face(a,b,c,ink);
        // Ground clipping can change the number and order of vertices.
        if(g.vertices.size()==before+3&&a.y>0&&b.y>0&&c.y>0&&(!dying||fall.t<.24f)) {
            auto* v=g.vertices.data()+before;
            v[0].normal=na; v[1].normal=nb; v[2].normal=nc;
        }
    }
    void strip(const Section& a,const Section& b,const Round& na,const Round& nb,int j,int i,Ink ink) {
        soft(a.p[j],a.p[i],b.p[i],ink,na.n[j],na.n[i],nb.n[i]);
        soft(b.p[i],b.p[j],a.p[j],ink,nb.n[i],nb.n[j],na.n[j]);
    }
    void link(const Section& a,const Section& b,Ink ink) {
        if(a.count>=5&&curved(ink)) {
            Round na,nb;
            na.sample(a); nb.sample(b);
            for(int i=0,j=a.count-1;i<a.count;j=i++) strip(a,b,na,nb,j,i,ink);
        } else for (int i=0,j=a.count-1;i<a.count;j=i++) {
            face(a.p[j],a.p[i],b.p[i],ink);
            face(b.p[i],b.p[j],a.p[j],ink);
        }
    }
    // Chip the leading lip of broad metal plates. These barycentric marks
    // stay on the same panel as a joint turns, even in a moving spotlight.
    void abrade(const Section& a,const Section& b,Ink ink) {
        if(ink.surface!=Surface::Metal) return;
        for(int patch=0;patch<2;++patch) {
            wearSeed=1664525u*wearSeed+1013904223u;
            const unsigned i=(wearSeed>>20)%unsigned(a.count);
            const unsigned next=(i+1)%unsigned(a.count);
            const Vector3 p=a.p[i],x=a.p[next]-p,y=b.p[next]-p;
            const auto n=Vector3Normalize(Vector3CrossProduct(x,y));
            auto mark=[&](float u,float v) { return p+x*u+y*v+n*.00117f; };
            const float along=.077f+.38f*((wearSeed>>8)&255u)/255.f;
            const float depth=.112f+.36f*(wearSeed&255u)/255.f;
            const auto left=mark(along,.017f),right=mark(along+.275f,.016f);
            const auto peel=mark(along+.104f,depth*.57f);
            const auto bite=mark(along-.026f,depth);
            face(left,right,peel,patch?bronze:chassis);
            face(left,peel,bite,patch?brittle:rimSteel);
            face(right,mark(along+.343f,.022f),peel,patch?worn:steel);
        }
    }
    void tip(const Section& a,P point,Ink ink,bool reverse=false) {
        const auto o=world(point);
        if(a.count>=5&&curved(ink)) {
            Round na; na.sample(a);
            const auto tipNormal=Vector3Normalize(o-a.center);
            for(int i=0,j=a.count-1;i<a.count;j=i++) {
                const int u=reverse?i:j,v=reverse?j:i;
                soft(a.p[u],a.p[v],o,ink,na.n[u],na.n[v],tipNormal);
            }
        } else for(int i=0,j=a.count-1;i<a.count;j=i++)
            if (reverse) face(a.p[i],a.p[j],o,ink); else face(a.p[j],a.p[i],o,ink);
    }
    void cap(const Section& a,Ink ink,bool reverse=false) {
        for (int i=2;i<a.count;++i)
            if (reverse) face(a.p[i],a.p[i-1],a.p[0],ink); else face(a.p[0],a.p[i-1],a.p[i],ink);
    }
    // Basis around direction. Keep the long axis of a profile pinned to
    // a joint guide rather than rolling with the nearest Cartesian axis.
    static void frame(P d,P guide,P& u,P& v) {
        d=unit(d);
        if(std::abs(dp(d,guide))>.996f)
            guide=std::abs(d.z)<.9f ? Z : X;
        v=unit(cross3(d,guide));
        u=cross3(v,d);
    }
    void pod(P a,P b,float h,float w,Ink ink,int n=6,P guide=Y) {
        if(dying) fall.nextPart();
        P u,v;
        frame(b-a,guide,u,v);
        auto start=section(mix(a,b,.27f),u*h,v*w,n);
        auto end=section(mix(a,b,.74f),u*(h*.8f),v*(w*.8f),n);
        tip(start,a,ink,true); link(start,end,ink); tip(end,b,ink);
        if(h+w>.214f) abrade(start,end,ink);
    }
    void rod(P a,P b,float r,float r2,Ink ink,int n=5) {
        if(dying) fall.nextPart();
        P u,v;
        frame(b-a,Y,u,v);
        auto start=section(a,u*r,v*r,n);
        cap(start,ink,true);
        if (r2<=0) { tip(start,b,ink); return; }
        auto end=section(b,u*r2,v*r2,n);
        link(start,end,ink); cap(end,ink);
        if(r+r2>.27f) abrade(start,end,ink);
    }
    void line(P a,P b,float r,Ink ink) { rod(a,b,r,r,ink,4); }
    void hose(P a,P b,P c,P d,float radius,Ink ink,int n=5) {
        if(dying) fall.nextPart();
        Section last{};
        P guide=Y;
        for(int i=0;i<=n;++i) {
            const float t=float(i)/n;
            const auto first=mix(mix(a,b,t),mix(b,c,t),t);
            const auto second=mix(mix(b,c,t),mix(c,d,t),t);
            const auto center=mix(first,second,t);
            P u,v;
            frame(second-first,guide,u,v);
            guide=u;
            auto next=section(center,u*radius,v*radius,4);
            if(i) link(last,next,ink);
            last=next;
        }
    }
    void barb(P base,P end,float h,float w,Ink ink,P guide=Y) {
        if(dying) fall.nextPart();
        P u,v;
        frame(end-base,guide,u,v);
        auto sec=section(base,u*h,v*w,4);
        cap(sec,ink,true); tip(sec,end,ink);
    }
    // A knife with a bevel meeting a luminous edge. The narrow ridge
    // catches light above and below even in an isometric side view.
    void wedge(P a,P b,P c,P rear,float thickness,Ink metal,Ink edge) {
        if(dying) fall.nextPart();
        const P n=unit(cross3(b-a,c-a))*thickness;
        const P m=mix(mix(a,c,.5f),mix(b,rear,.5f),.5f);
        const Vector3 front=world(m+n), back=world(m-n);
        const std::array<Vector3,4> rim{world(a),world(b),world(c),world(rear)};
        for (int i=0,j=3;i<4;j=i++) {
            Ink surface=(i==1||i==2)?edge:metal;
            face(rim[j],rim[i],front,surface);
            face(rim[i],rim[j],back,surface);
        }
    }
};


void Sculpt::face(Vector3 a,Vector3 b,Vector3 c,Ink ink) {
    auto channel=[&](int shift) {
        int v=(ink.rgb>>shift)&255;
        return static_cast<unsigned char>(v+(255-v)*flash);
    };
    Color tint{channel(16),channel(8),channel(0),255};
    float heat=ink.heat*ignition+flash*.35f;
    // Suppress competing rust light on pursuing basic enemies. Keep gold
    // visor markings, weapon charge, impact flashes and operator cues intact.
    if(quiet>0.f && tint.r>tint.g*1.55f && tint.r>tint.b*1.32f) {
        const float gap=float(tint.r-tint.b);
        tint.r=static_cast<unsigned char>(tint.r-.27f*gap*quiet);
        tint.b=static_cast<unsigned char>(tint.b+.18f*gap*quiet);
        heat*=1.f-.51f*quiet;
    }
    if(dying) {
        a=fall.move(a); b=fall.move(b); c=fall.move(c);
        if(a.y<0&&b.y<0&&c.y<0) return;
        // The reflected blow outlines the body without turning the whole
        // model white. The camera axis matches the gameplay orbit.
        float rim=0;
        if(fall.pulse>0) {
            const auto n=Vector3Normalize(Vector3CrossProduct(b-a,c-a));
            const float edge=1-std::abs(Vector3DotProduct(n,{.483f,.731f,.483f}));
            rim=fall.pulse*edge*edge;
        }
        auto fade=[&](int v,int warm) {
            return static_cast<unsigned char>(std::clamp(v*fall.shade+(warm-v)*rim*.63f,0.f,255.f));
        };
        tint={fade(tint.r,255),fade(tint.g,149),fade(tint.b,101),255};
        heat=heat*(1-ramp(.145f,.48f,fall.t))+.84f*rim;
    }
    const Mat mat{tint,heat,ink.surface};
    if(dying||arrival) atGround(g,a,b,c,mat);
    else g.tri(a,b,c,mat);
}

constexpr float packScale=.39f/.48f;
constexpr int packSteps=17;
bool swarmHound(const Enemy& e) {
    return e.kind==EnemyKind::Hound && e.radius>0 && e.radius<=.42f;
}

bool widowBrood(const Enemy& e) {
    return swarmHound(e)&&e.bossForm==BossForm::Widow;
}

// Stable paint batches and salvage damage follow the entity ID on every
// client. Change the shell, not the warning colour or point of impact.
struct Salvage {
    Ink shell,trim,hide;
    float handed,crest;
    int cuts,cadence;
    explicit Salvage(uint32_t id) {
        constexpr Ink shells[]{brittle,{0x404d4a,0,Surface::Metal},{0x57382b,0,Surface::Metal},{0x42454a,0,Surface::Metal},{0x51463f,0,Surface::Metal}};
        constexpr Ink finishes[]{scarlet,{0x642a1b,0,Surface::Metal},{0x522021,0,Surface::Metal},ochre,bronze};
        constexpr Ink hides[]{sinew,{0x764149,.048f,Surface::Skin},{0x6c3741,.052f,Surface::Skin},{0x81463e,.041f,Surface::Skin}};
        uint32_t stamp=id*747796405u+2891336453u;
        stamp^=stamp>>16;
        shell=shells[(stamp>>3)%5];
        trim=finishes[(stamp>>8)%5];
        hide=hides[(stamp>>15)%4];
        handed=(stamp&1u)?1.f:-1.f;
        crest=.83f+float((stamp>>19)&31u)*(.34f/31.f);
        cuts=int((stamp>>12)%3);
        cadence=int((stamp>>24)%3)-1;
    }
};

struct Pose {
    Salvage parts;
    Arrival entry;
    P origin,fwd,side,travel;
    float cycles,move,breath,clock,coil,hit,charge,flinch,opening,strideSpan;
    int stage,pattern;
    Pose(const Enemy& e,float seconds,Tyrant tyrant):parts(e.id),entry(e,parts.handed,tyrant) {
        origin={e.pos.x,0,e.pos.z};
        fwd=turn(e.yaw); side={-fwd.z,0,fwd.x};
        const float offset=float((e.id*2654435761u)>>16)/65536.f;
        clock=seconds+offset*5.f;
        breath=std::sin(clock*3.3f);
        // The distance counter wraps at 25.6 m. Each stride length is a
        // divisor to preserve planted-foot contact across that wrap.
        int steps=16;
        switch(e.kind) {
        case EnemyKind::Hound: steps=swarmHound(e)?packSteps:14; break;
        case EnemyKind::Spitter: steps=19; break;
        case EnemyKind::Brute: steps=13; break;
        case EnemyKind::Elite: steps=10; break;
        case EnemyKind::Boss: steps=8; break;
        case EnemyKind::Warden:
        case EnemyKind::Raider: steps=14; break;
        case EnemyKind::Hexer:
        case EnemyKind::Gunner: steps=16; break;
        case EnemyKind::Drone: steps=12; break;
        case EnemyKind::Breaker: steps=10; break;
        case EnemyKind::Skater: steps=10; break;
        case EnemyKind::Howitzer: steps=15; break;
        case EnemyKind::Leech: steps=24; break;
        case EnemyKind::Conduit: steps=13; break;
        }
        if(e.kind!=EnemyKind::Boss) steps+=parts.cadence;
        strideSpan=25.6f/(steps*(swarmHound(e)?packScale:1.f));
        cycles=e.stride*(steps/25.6f)+offset;
        stage=std::clamp(e.stage,0,2); pattern=e.pattern;
        const float t=sat(e.phase);
        const bool winding=e.action==EnemyAction::Windup;
        const bool striking=e.action==EnemyAction::Strike;
        const bool recovering=e.action==EnemyAction::Recover;
        flinch=e.action==EnemyAction::Stagger?std::sin(t*tau*.5f):0.f;
        flinch=std::max(flinch,sat(e.hurt/.13f)*.58f);
        if(e.action==EnemyAction::Dead) flinch=.66f*ramp(0,.158f,t)*(1-ramp(.19f,.51f,t));
        const float speed=length(e.vel);
        move=e.action==EnemyAction::Chase?ramp(.02f,.46f,speed):0.f;
        // Running attacks move before Strike. Track the real travel so
        // a blocked dash plants sooner. Starts match enemy_specs and hunts.
        const bool widowRush=e.kind==EnemyKind::Boss&&e.bossForm==BossForm::Widow&&e.pattern==0;
        if(winding&&(e.kind==EnemyKind::Raider||e.kind==EnemyKind::Breaker||
                    e.kind==EnemyKind::Leech||widowRush||widowBrood(e))) {
            const float start=widowRush?.55f:widowBrood(e)?.62f:e.kind==EnemyKind::Leech?.67f:
                              e.kind==EnemyKind::Raider?.60f:.50f;
            move=ramp(.02f,.94f,speed)*ramp(start,start+.073f,t)*(1-ramp(.899f,1,t));
        }
        // The Leech scuttles back along its approach immediately after the
        // bite. Its hooks reverse with travel as the tongue pulls free.
        if(striking&&e.kind==EnemyKind::Leech)
            move=ramp(.02f,.94f,speed)*ramp(0,.116f,t)*(1-ramp(.891f,1,t));
        const P velocity{e.vel.x,0,e.vel.z};
        const float inverse=1.f/std::max(.001f,speed);
        travel={dp(velocity,fwd)*inverse,0,dp(velocity,side)*inverse};
        opening=float(stage);
        // A boss health threshold starts the simulation's metamorphosis
        // stagger. Unfurl the new pair of limbs across those frames.
        if(e.kind==EnemyKind::Boss && e.action==EnemyAction::Stagger && stage>0)
            opening-=1-ramp(0.f,.93f,t);
        float snap=e.kind==EnemyKind::Hound?.70f:.77f;
        if(e.kind==EnemyKind::Spitter || (e.kind==EnemyKind::Boss && e.pattern==1)) snap=.9f;
        coil=winding?ramp(0,.65f,t)*(1-ramp(snap,1,t)):0.f;
        hit=winding?ramp(snap,1,t):striking?1-.18f*ramp(.28f,1,t):recovering?.82f*(1-ramp(0,.88f,t)):0.f;
        charge=winding?ramp(0,.98f,t):striking?1-.75f*t:recovering?.25f*(1-ramp(0,.52f,t)):0.f;
    }
    Vector3 world(P p) const {
        if(entry.rise<1.f) p=entry.place(p);
        const auto v=origin+fwd*p.x+Y*p.y+side*p.z;
        return {v.x,v.y,v.z};
    }
    P foot(float phase,float lift,float support=.58f) const {
        // Facing the player while orbiting or retreating requires the
        // stroke to track travel in body coordinates, especially on the tripod.
        const auto s=step(phase,strideSpan*support,lift,support);
        return (travel*s.x+Y*s.y)*move;
    }
    Ink hot(Ink c,float amount=1.f) const { c.heat+=charge*amount*3.5f; return c; }
};

// The feral wire-jackal. The back feet and opposite front feet share a
// support phase. A hock, short pastern and split claws keep the stance low.
void hound(Sculpt& m,const Pose& p,bool swarm) {
    // Long calcified muzzle over a distended second mandible. The frontal
    // silhouette should still read as a bite with all the emitters off.
    const Ink warning=swarm?Ink{0xff4815,2.21f}:danger;
    const auto bright=p.hot(warning,1.08f);
    const float leap=p.entry.reach,land=p.entry.land;
    const float lean=.35f*p.hit-.21f*p.coil-.18f*p.flinch+.146f*leap+.082f*land;
    const float rock=.049f*std::sin(p.cycles*tau*2)*p.move+.024f*p.breath-.119f*land;
    const float list=.034f*std::cos(p.cycles*tau)*p.move+.083f*p.parts.handed*leap;
    const P rump{-.372f+lean*.38f,.597f+rock-.05f*p.coil,-list};
    const P chest{.231f+lean,.814f+rock-.205f*p.coil+.081f*p.hit+.102f*leap,list};
    const P skull=chest+P{.339f+.146f*p.hit,-.046f+.099f*p.coil-.144f*p.hit+.167f*p.flinch,-list*.54f};
    const P nose=skull+P{.45f,-.151f+.128f*p.coil,0};
    const P jaw=nose+P{-.023f,-.137f-.179f*p.coil-.051f*p.hit-.131f*leap,0};

    // Waist under tension, muscular front, skin pulled over the pelvis.
    const auto waist=mix(rump,chest,.421f)+Y*.016f;
    const auto back=chest-X*.178f;
    auto haunch=m.section(rump,Y*.234f,Z*.254f,7);
    auto abdomen=m.section(waist,Y*.18f,Z*.17f,7);
    auto shoulder=m.section(back,Y*.29f,Z*.286f,7);
    auto neck=m.section(chest+X*.086f-Y*.015f,Y*.317f,Z*.319f,7);
    auto nape=m.section(skull-X*.046f,Y*.181f,Z*.196f,7);
    m.tip(haunch,rump-X*.296f,wine,true);
    m.link(haunch,abdomen,p.parts.hide);
    m.link(abdomen,shoulder,sinew);
    m.link(shoulder,neck,raw);
    m.link(neck,nape,p.parts.hide);
    m.tip(nape,skull+X*.14f,tyre);
    m.pod(rump+Y*.135f,chest+Y*.283f,.082f,.088f,chassis,5);
    m.barb(rump+Y*.246f,back+Y*.316f,.047f,.046f,swarm?Ink{0xec6b24,.51f}:cord);
    // Broken spinal crest. Different quills survived on each individual.
    for(int i=0;i<(swarm?4:6);++i) {
        float t=float(i)/(swarm?4:6);
        auto base=mix(chest+P{.116f,.244f,0},rump+Y*.148f,t);
        float length=(.278f-.165f*t)*p.parts.crest*(i==p.parts.cuts?.567f:1.f);
        auto tip=base+P{-.118f-length*.639f,length,(i%2?.083f:-.048f)};
        m.barb(base,tip,.094f,.071f,i%2?chassis:p.parts.shell);
        if(i==0||(!swarm&&i==2)) m.barb(mix(base,tip,.252f)+Z*.054f,tip,.034f,.03f,i==0?worn:rimSteel);
        if(!swarm&&i%2==0) m.barb(base+Z*.051f,tip+Z*.094f-Y*.117f,.053f,.043f,brittle);
    }
    // A continuous maxilla folds down over the snout. Its whole upper
    // plane faces the player camera; the eyes sit in dark hollows beside it.
    m.pod(skull-X*.11f,nose+Y*.012f,.18f,.188f,tyre,6);
    const auto brow=m.section(skull+P{.013f,.105f,0},Y*.132f,Z*.202f,7);
    const auto bridge=m.section(mix(skull,nose,.563f)+Y*.121f,Y*.093f,Z*.127f,7);
    const auto snout=m.section(nose+P{-.058f,.069f,0},Y*.076f,Z*.11f,7);
    m.tip(brow,skull+P{-.172f,.117f,0},dentin,true);
    m.link(brow,bridge,chitin);
    m.link(bridge,snout,dentin);
    m.tip(snout,nose+P{.025f,.032f,0},bone);
    m.barb(skull+P{.015f,.238f,0},mix(skull,nose,.634f)+Y*.209f,.018f,.027f,raw);
    m.pod(nose-X*.125f,nose+X*.059f,.092f,.109f,pitch,5);
    m.pod(skull-Y*.085f,jaw,.078f,.139f,gum,5);
    m.rod(skull-Y*.06f,mix(jaw,skull,.221f),.086f,.042f,raw,5);
    m.line(skull+P{.134f,-.085f,0},jaw+P{-.053f,.049f,0},.024f,p.hot(ember,.64f));
    for(float s:{-1.f,1.f}) {
        const auto z=Z*s;
        const bool repaired=s==p.parts.handed;
        const P temple=skull+z*.146f;
        const float ear=(repaired&&p.parts.cuts==2?.61f:1.f)*p.parts.crest;
        auto point=temple+P{-.197f*ear,.129f+.225f*ear,.177f*s};
        m.barb(temple+Y*.048f,point,.094f,.068f,repaired?p.parts.trim:rimSteel);
        // A narrow light source behind the orbital ledge. It should flare
        // only along the eye and over the meat of the exposed throat.
        auto eye=temple+P{.113f,.118f,.031f*s};
        m.pod(temple+Y*.177f-X*.081f,eye+P{.174f,-.074f,-.023f*s},.082f,.064f,pitch,5);
        m.barb(eye+P{-.023f,.028f,.048f*s},eye+P{.167f,-.056f,-.005f*s},.054f,.042f,bright);
        m.rod(eye+z*.031f,eye+z*.065f,.044f,.039f,bright,4);
        const auto hinge=temple-X*.026f-Y*.079f;
        m.rod(hinge,jaw+z*.097f,.072f,.044f,dentin,4);
        m.barb(temple,nose+z*.083f,.091f,.066f,pitch);
        // One large canine and a chipped, uneven second row.
        m.barb(nose+z*.084f-X*.076f,nose+P{.022f,-.239f,.138f*s},.049f,.044f,tooth);
        m.barb(jaw+z*.084f-X*.051f,jaw+P{.101f,.119f,.116f*s},.037f,.044f,dentin);
        for(int i=0;i<(swarm?1:3);++i) {
            auto fang=nose+z*(.087f+.009f*i)-X*(.139f+.053f*i)+Y*(.023f*i);
            m.barb(fang,fang+P{.038f,-.089f-.017f*(i%2),.037f*s},.024f,.023f,tooth);
        }
        if(!swarm) {
            const auto flesh=mix(skull,jaw,.341f)+z*.119f;
            const auto hook=flesh+P{.073f,-.151f,.109f*s};
            m.rod(flesh,hook,.041f,.021f,raw,4);
            m.barb(hook,hook+P{.103f,-.116f,.032f*s},.034f,.027f,brittle);
        }
        // The erupted ribs ride the breathing chest. Their plates are
        // separated by a dark groove of raw intercostal muscle.
        auto scapula=chest+z*.215f+Y*.077f;
        auto socket=scapula+z*.083f;
        m.hose(rump+z*.182f,waist+z*.22f-Y*.099f,back+z*.254f+Y*.109f,scapula,.038f,cord,swarm?2:3);
        if(!swarm) m.hose(rump+Y*.104f+z*.181f,waist+z*.249f+Y*.082f,back+z*.225f-Y*.146f,socket,.026f,tyre,3);
        if(!swarm||repaired) m.hose(socket-Y*.105f,scapula+X*.069f+z*.172f-Y*.21f,hinge+z*.143f-Y*.149f,hinge,.024f,repaired?cord:chassis,3);
        for(int i=0;i<(swarm?2:3);++i) {
            auto top=chest+P{.052f-.139f*i,.298f-.018f*i,.087f*s};
            auto joint=chest+P{.024f-.135f*i,.164f-.016f*i,(.293f-.018f*i)*s};
            auto tip=chest+P{.124f-.118f*i,-.103f-.035f*i,(.339f-.013f*i)*s};
            auto width=X*(.057f-.005f*i);
            const bool intact=!repaired||i!=p.parts.cuts;
            m.wedge(top-width,top+width,joint+width,joint-width,.051f,
                    intact?dentin:p.parts.shell,intact?chitin:brittle);
            m.barb(joint,tip,.058f,.046f,intact?dentin:scaleMail,X);
        }
        if(repaired) m.barb(socket,socket+P{-.227f,.261f,.154f*s},.064f,.067f,brittle);
        // The forelegs are the anchor, the rear legs have long folded hocks.
        for (bool front:{false,true}) {
            const P root=(front?chest:rump)+z*(front?.222f:.201f);
            const float sign=front?1.f:-1.f;
            const float cycle=p.cycles+(s*sign<0?.5f:0);
            const P paw=P{sign*.427f+(front?.322f*p.hit:-.151f*p.hit),.078f,s*(.283f+.079f*p.coil)}
                      +p.foot(cycle,.241f,.48f)
                      +P{front?.307f*leap:-.098f*leap,front?.205f*leap:0.f,.051f*s*land};
            const P ankle=paw+P{front?-.062f:-.147f,.14f,0};
            const P knee=joint(root,ankle,P{-sign,0,.24f*s},front?.419f:.366f,.391f);
            m.pod(root+Y*.143f,knee-Y*.064f,front?.151f:.178f,.138f,front?raw:p.parts.hide,swarm?4:5,X);
            if(!swarm||front) m.pod(root+Y*.076f+z*.066f,mix(root,knee,.811f)+z*.079f,.078f,.094f,front?chassis:p.parts.shell,4,X);
            m.rod(knee,ankle,.078f,.042f,front?scaleMail:chassis,swarm?4:5);
            if(!swarm) m.line(knee+z*.071f,ankle+z*.037f,.022f,cord);
            if(front) m.barb(knee+z*.034f,knee+P{-.148f,.119f,.106f*s},.073f,.057f,p.parts.shell);
            m.rod(ankle,paw,.061f,.072f,pitch,swarm?3:4);
            m.pod(paw-X*.084f,paw+X*.152f,.071f,.089f,tyre,4);
            if(swarm&&!front) m.barb(paw+X*.051f,paw+P{.184f,-.065f,0},.042f,.063f,brittle);
            else for(float claw:{-.039f,.039f})
                m.barb(paw+X*.051f+Z*claw,paw+P{front?.221f:.184f,-.065f,claw*1.47f},.042f,.037f,brittle);
        }
    }

    // A severed restraint cable is still embedded in the haunch.
    P a=rump-X*.107f;
    const int links=swarm?3:6;
    for(int i=1;i<=links;++i) {
        const float f=float(i)/links;
        P b=rump+P{-.135f-f*.683f,.026f*f+std::sin(f*4.5f)*.221f+p.coil*f*.175f,
                    f*.335f*std::sin(p.clock*5-f*3)};
        m.rod(a,b,.102f-.071f*f,.09f-.066f*f,i==links-1?p.parts.trim:i%2?tyre:p.parts.hide,4);
        if(i%2==0) m.barb(a,a+P{-.118f,.137f-f*.071f,.061f},.037f,.039f,steel);
        a=b;
    }
    m.barb(a,a+P{-.198f,.163f*p.parts.crest,.113f*p.parts.handed},.055f,.047f,scaleMail);
}

// Bellows along the central spinal column pull the nozzle back to charge.
// The emitter and the rendered muzzle are sampled from this exact point.
P spitterMouth(const Pose& p) {
    return {.86f-.31f*p.coil+.16f*p.hit-.23f*p.flinch,
            1.36f+.052f*p.breath+.24f*p.coil-.09f*p.hit+.18f*p.flinch+.361f*p.entry.reach-.156f*p.entry.land,
            .114f+.057f*std::sin(p.clock*2.2f)};
}

void spitter(Sculpt& m,const Pose& p) {
    const float walk=std::sin(p.cycles*3*tau)*p.move;
    const P hub{-.08f,.605f+.027f*walk-.13f*p.coil-.098f*p.entry.land,0};
    const P mouth=spitterMouth(p);
    const P head=mouth+P{-.67f,.078f,-.047f};
    const Ink bile=p.hot(acid,1.18f);
    const Ink gland=p.hot({0x839641,.16f,Surface::Skin},.32f);
    const Ink leak=p.hot({0xb3ce2e,.54f,Surface::Skin},.62f);
    // Tripod outriggers, folded above an inverted stinger-like foot.
    for(int i=0;i<3;++i) {
        const auto dir=turn(tau*(i/3.f+.5f));
        const auto side=cross3(dir,Y);
        const auto foot=dir*(.733f+.105f*p.coil-.216f*p.entry.reach+.097f*p.entry.land)
                       +p.foot(p.cycles+i/3.f,.235f,.68f)+Y*.018f;
        const auto root=hub+dir*.225f;
        const auto knee=joint(root,foot,dir+Y*.5f,.458f,.831f);
        m.rod(root,knee,.118f,.083f,cord);
        m.pod(root+Y*.055f,knee+Y*.095f,.116f,.138f,steel,5);
        m.rod(knee,foot,.121f,.015f,chassis,6);
        m.pod(knee+Y*.065f+dir*.051f,mix(knee,foot,.78f)+dir*.061f,.122f,.109f,i==p.parts.cuts?p.parts.trim:p.parts.shell,5,side);
        m.barb(knee+dir*.161f,mix(knee,foot,.31f)+dir*.155f,.033f,.021f,raw);
        m.barb(knee,knee+dir*.251f+Y*.266f,.105f,.10f,brittle);
        m.hose(root-side*.071f,root+dir*.208f-Y*.234f,knee-Y*.062f,mix(knee,foot,.426f),.031f,p.parts.hide,3);
        m.barb(mix(knee,foot,.394f),mix(knee,foot,.21f)+side*.139f-dir*.213f,.063f,.074f,scaleMail);
        m.barb(mix(foot,knee,.135f),foot+dir*.152f,.054f,.06f,chrome);
    }
    m.rod(hub-Y*.278f,hub,.108f,.387f,tyre,7);
    m.rod(hub,hub+Y*.174f,.395f,.242f,oxide,7);
    m.rod(hub-Y*.063f,hub,.391f,.398f,p.parts.hide,7);

    // An S-shaped organ snakes behind the glass pressure chamber.
    P prev=hub;
    for (int i=1;i<=7;++i) {
        const float t=i/7.f;
        const auto at=mix(hub,head,t)+P{-.494f*std::sin(t*tau*.50f),.036f*std::sin(t*tau),-.14f*std::sin(t*tau)};
        m.rod(prev,at,.176f,.143f,i%2?chassis:p.parts.hide,6);
        prev=at;
    }
    const auto cell=mix(hub,head,.57f)+P{-.427f,.01f,0};
    const float swell=.025f*p.breath+.082f*p.coil-.031f*p.hit;
    m.pod(cell-Y*.367f,cell+Y*.393f,.339f+swell,.354f+swell,gland,8,X);
    for(int i=0;i<6;++i) {
        const auto d=turn(tau*i/6);
        const auto a=cell-Y*.222f+d*.189f,b=cell+Y*.20f+d*.213f;
        const auto r=cell+d*(.364f+swell);
        m.line(a,r,.04f,chassis);
        m.line(r,b,.042f,steel);
    }
    m.rod(cell-Y*.281f,cell-Y*.189f,.211f,.254f,steel,7);
    m.rod(cell+Y*.193f,cell+Y*.265f,.247f,.211f,bronze,7);
    // A bladder inflates against a calcified hood. The crossbars of the
    // brass sight compress the soft dorsal seam as the nozzle recoils.
    m.pod(head-X*.45f,head+X*.322f,.32f,.322f,sinew,7);
    m.pod(head-X*.483f+Y*.15f,head+X*.366f+Y*.086f,.263f,.362f,raw,7);
    auto sight=head+P{-.254f,.36f,0};
    auto upper=head+P{.147f,.305f,0};
    m.pod(sight-X*.108f,upper+X*.103f,.084f,.123f,bronze,6);
    m.line(sight+Y*.064f,upper+Y*.074f,.048f,tyre);
    m.barb(sight+Y*.077f,upper+Y*.105f,.047f,.044f,leak);
    for(int i=0;i<4;++i) {
        P root=upper-X*(i*.149f);
        m.barb(root,root+P{-.229f,.245f-.025f*i,.077f*(i%2?1:-1)},.064f,.091f,i%2?chassis:p.parts.shell);
    }
    for(int i=0;i<3;++i) {
        const auto center=mix(sight,upper,.137f+.216f*i);
        for(float sign:{-1.f,1.f})
            m.line(center+Y*.028f+Z*(sign*.108f),center+P{.113f,-.097f,sign*.262f},.026f,steel);
    }
    for (float s:{-1.f,1.f}) {
        auto out=Z*s;
        const P cheek=head+out*.27f;
        const auto lobe=cheek+out*(.014f+.42f*swell);
        m.pod(lobe-X*.434f+Y*.228f,lobe+X*.393f-Y*.039f,.217f+swell*.46f,.154f,
              s==p.parts.handed?chitin:dentin,7);
        m.barb(lobe+Y*.196f-X*.209f,cheek+P{.241f,.158f,.017f*s},.049f,.087f,p.parts.shell);
        m.barb(cheek+Y*.162f,cheek+P{-.432f*p.parts.crest,.522f,.303f*s},.133f,.085f,chrome);
        auto brow=cheek+out*.103f+X*.231f+Y*.069f;
        m.barb(brow,cheek+out*.079f+Y*.132f,.033f,.041f,bile);
        m.rod(brow-Y*.077f,brow-Y*.077f+out*.046f,.036f,.026f,leak,5);
        m.hose(brow-Y*.061f,cheek+out*.301f-Y*.317f,cell+out*.621f-Y*.226f,cell+out*.25f,
               .052f,tyre,5);
        m.hose(cheek-Y*.091f,cheek+out*.287f-Y*.427f,cell+out*.553f-Y*.172f,cell+out*.22f,
               .022f,cord,4);
        const P stem=cheek+P{-.256f,.183f,.02f*s};
        const float aerial=(s==p.parts.handed?.77f:1.f)*p.parts.crest;
        const P filament=stem+P{-.253f,.441f*aerial+.081f*std::sin(p.clock*3+s),.122f*s};
        m.barb(stem,filament,.093f,.053f,steel);
        m.barb(stem,filament-X*.193f-Y*.126f,.062f,.117f,p.parts.trim);
        auto talon=cheek+P{.205f,-.287f,.075f*s};
        m.rod(cheek,talon,.086f,.075f,steel);
        auto claw=mouth+P{-.039f,-.214f,.253f*s};
        m.rod(talon,claw,.081f,.044f,p.parts.hide,5);
        m.barb(claw,claw+P{.139f,.127f,-.082f*s},.047f,.045f,tooth);
    }
    // A revolving muzzle shroud opens on charge to reveal the poison bore.
    m.rod(head,mouth-X*.125f,.243f,.153f,tyre,8);
    m.rod(mouth-X*.287f,mouth-X*.047f,.199f,.184f,gland,8);
    m.rod(mouth-X*.087f,mouth,.245f,.227f,steel,8);
    m.rod(mouth,mouth+X*.006f,.161f,.153f,bile,8);
    m.rod(mouth+X*.006f,mouth+X*.013f,.093f,.089f,tyre,7);
    for(int i=0;i<6;++i) {
        const float a=tau*i/6+p.clock*.93f+p.charge*1.4f;
        const auto lateral=Y*std::cos(a)+Z*std::sin(a);
        const P clamp=mouth-X*.123f+lateral*(.188f+.071f*p.charge);
        m.pod(clamp-X*.28f,clamp+X*.174f,.083f,.093f,i%2?p.parts.trim:chassis,4,lateral);
        m.barb(clamp+X*.101f,clamp+X*(.238f+.042f*(i%3))-lateral*.077f,.045f,.064f,tooth,lateral);
    }
}


// Shared biped support. Heavy greaves end in tank treads while the hunter
// balances on long split talons. Both put the heel down before loading it.
void legs(Sculpt& m,const Pose& p,P pelvis,bool hunter) {
    const auto accent=p.hot(hunter?Ink{0xa52745,.118f}:Ink{0xb1321b,.117f},.37f);
    const float girth=hunter?.80f:1.f;
    for (float s:{-1.f,1.f}) {
        P out=Z*s;
        float cycle=p.cycles+(s<0?.5f:0.f);
        P hip=pelvis+out*(.226f*girth);
        float drive=hunter && p.pattern==0?p.hit:0.f;
        P heel=P{.16f*s+.10f*p.coil*s+(hunter?.5f:.26f)*p.hit*s,.148f,s*(hunter?.324f:.367f)}
               +p.foot(cycle,hunter?.338f:.234f)+out*(.157f*p.coil+.079f*p.hit);
        heel=heel+P{-.314f*drive,.17f*drive*std::max(0.f,-s),0};
        P ankle=heel+P{-.026f,.10f,0};
        auto knee=joint(hip,ankle,X+out*.6f,hunter?.622f:.514f,hunter?.636f:.492f);
        m.pod(hip+Y*.146f,knee-Y*.08f,.202f*girth,.194f*girth,sinew,6,out);
        m.pod(hip+out*.121f,knee+out*.152f,.103f*girth,.143f,steel,5,out);
        m.rod(knee,ankle,.153f*girth,.096f*girth,tyre);
        m.line(knee-X*.137f,ankle-X*.103f,.065f*girth,bronze);
        m.pod(knee+P{.038f,.129f,0},ankle+X*.022f,.203f*girth,.191f*girth,hunter?plate:steel,6,X);
        m.rod(knee+out*.112f,knee+out*.183f,.128f*girth,.108f*girth,chassis);
        m.rod(knee+out*.172f,knee+out*.193f,.057f,.052f,bronze,4);
        m.line(knee+P{.195f*girth,.035f,0},mix(knee,ankle,.5f)+X*(.213f*girth),.022f,accent);
        m.pod(ankle+Y*.105f,heel-Y*.136f,.132f,.142f,tyre,5,X);
        if (hunter) {
            for(float c:{-1.f,1.f}) {
                m.barb(heel+Z*(.073f*c),heel+P{.385f,-.135f,c*.13f},.108f,.081f,ivory);
            }
            m.barb(ankle,heel+P{-.276f,-.139f,0},.09f,.084f,steel);
        } else {
            m.pod(heel-X*.195f,heel+X*.398f,.136f,.203f,chassis,6);
            m.pod(heel-X*.032f+Y*.03f,heel+X*.381f,.125f,.193f,plate,5);
            m.pod(heel-X*.19f-Y*.078f,heel+X*.383f-Y*.069f,.056f,.217f,tyre,4);
        }
    }
}

// The cleaver is a railroad shear with a powered bevel and cooling slots.
// d runs along its spine, e towards the blade. Downstroke ends with the
// hot edge at x=1.65, the authoritative centre of the brute's melee disc.
void shear(Sculpt& m,const Pose& p,P grip,P d,P e) {
    auto q=[&](float x,float y,float z=0.f) { return grip+d*x+e*y+Z*z; };
    const Ink fire=p.hot(danger);
    m.rod(q(-.31f,0),q(.38f,0),.062f,.075f,bronze,6);
    m.rod(q(-.335f,0),q(-.21f,0),.096f,.083f,steel,5);
    m.rod(q(.146f,-.173f),q(.146f,.226f),.06f,.09f,chassis);
    // Successive bevel rings along a blade with a broken nose.
    constexpr float xs[]={.165f,.33f,1.011f,1.313f};
    constexpr float w[]={.12f,.205f,.274f,.101f};
    constexpr float spine[]={-.08f,-.21f,-.21f,-.19f};
    Section prev{};
    for(int i=0;i<4;++i) {
        Section s{};
        s.count=6;
        s.p[0]=m.world(q(xs[i],spine[i],-.08f));
        s.p[1]=m.world(q(xs[i],spine[i], .08f));
        s.p[2]=m.world(q(xs[i],w[i]-.118f, .093f));
        s.p[3]=m.world(q(xs[i],w[i]-.041f, .032f));
        s.p[4]=m.world(q(xs[i],w[i],0));
        s.p[5]=m.world(q(xs[i],w[i]-.116f,-.093f));
        if(i==0) m.cap(s,chassis,true);
        else {
            constexpr Ink body[]={steel,chassis,chrome,scarlet,scarlet,chassis};
            for (int k=0;k<6;++k) {
                int j=(k+1)%6;
                Ink tint=(k==3||k==4)?fire:body[k];
                m.face(prev.p[k],prev.p[j],s.p[j],tint);
                m.face(s.p[j],s.p[k],prev.p[k],tint);
            }
        }
        prev=s;
    }
    m.cap(prev,steel);
    m.line(q(.312f,-.21f),q(1.27f,-.201f),.039f,bronze);
    for(int i=0;i<6;++i) {
        const auto point=q(.367f+i*.151f,-.21f);
        m.barb(point,point+e*(-.071f-.034f*(i%3))-d*.076f,.051f,.067f,
               i%2?rimSteel:p.parts.trim,Z);
    }
    for(float sign:{-1.f,1.f}) {
        for (int i=0;i<4;++i) {
            float x=.473f+i*.162f;
            m.line(q(x,-.147f,.09f*sign),q(x-.071f,.017f,.098f*sign),.025f,i==0?ember:Ink{0xe04921,.42f});
        }
        m.rod(q(.311f,-.03f,.079f*sign),q(.311f,-.03f,.122f*sign),.078f,.073f,bronze,6);
    }
}

void brute(Sculpt& m,const Pose& p) {
    float walk=std::sin(p.cycles*tau)*p.move;
    float bob=.049f*std::cos(p.cycles*2*tau)*p.move+.026f*p.breath-.139f*p.entry.land;
    const auto heat=p.hot(danger,1.3f);
    const P hip{-.099f-.103f*p.coil+.18f*p.hit,1.062f+bob-.161f*p.hit-.079f*p.coil,.07f*walk};
    const P rib=hip+P{.147f-.207f*p.coil+.213f*p.hit-.208f*p.flinch,.619f+.151f*p.coil-.135f*p.hit,-.034f*walk};
    legs(m,p,hip,false);
    m.pod(hip-Y*.234f,hip+Y*.29f,.373f,.375f,chassis,6,X);
    m.pod(hip-Y*.076f,rib+Y*.31f,.407f,.541f,p.parts.hide,7,X);
    m.rod(hip-Y*.052f,hip+Y*.085f,.39f,.369f,bronze,8);
    m.pod(hip+X*.296f+Y*.049f,hip+P{.417f,-.473f,.112f},.076f,.267f,tyre,5,X);
    m.pod(rib-X*.449f-Y*.029f,rib+X*.42f,.418f,.612f,wine,7);
    m.pod(rib-X*.421f+Y*.169f,rib+X*.255f+Y*.218f,.315f,.532f,raw,7);
    // Furnace vents and asymmetrical exhaust stacks.
    for(float s:{-1.f,1.f}) {
        const auto z=Z*s;
        const auto boiler=rib-X*.37f+z*.278f;
        m.rod(boiler-Y*.26f,boiler+Y*.347f,.204f,.19f,steel,7);
        m.rod(boiler+Y*.226f,boiler+Y*.326f,.211f,.199f,scarlet,7);
        auto cap=boiler+P{-.223f-.094f*s,.649f+s*.148f*p.parts.handed*p.parts.crest,
                            s*(.126f+.052f*p.parts.crest)};
        m.rod(boiler+Y*.313f,cap,.146f,.129f,tyre,6);
        m.rod(cap-Y*.091f,cap,.178f,.167f,bronze,6);
        m.rod(cap,cap+Y*.015f,.121f,.106f,heat,7);
        m.rod(cap+Y*.012f,cap+Y*.036f,.084f,.071f,pitch,6);
        for(float edge:{-1.f,1.f}) {
            P chip=cap+z*(.109f*edge);
            m.barb(chip,chip-X*(.087f+.038f*edge)+Y*(.048f+.027f*s),.046f,.038f,rimSteel);
        }
        auto scapula=rib+z*.518f+Y*.123f;
        auto breast=rib+X*.267f+z*.244f;
        m.pod(breast-Y*.283f,breast+Y*.314f,.139f,.25f,s<0?p.parts.trim:p.parts.shell,6,X);
        m.line(breast+X*.128f+Y*.101f,breast+X*.116f-Y*.087f-z*.143f,.036f,heat);
        // Cables from the tank to the gauntlet.
        float shoulderTwist=s*(.12f*walk-.172f*p.coil+.154f*p.hit-.268f*p.entry.reach);
        scapula=scapula+X*shoulderTwist;
        P grip;
        if(s>0) {
            float a=-.69f+2.48f*p.coil+.35f*p.hit;
            grip=P{.444f+.192f*walk-.48f*p.coil+.34f*p.hit,1.188f+bob+1.21f*p.coil-.562f*p.hit,.786f-.053f*p.coil-.563f*p.hit};
            grip.y=std::max(grip.y+.34f*p.entry.reach-.108f*p.entry.land,.625f);
            shear(m,p,grip,{std::cos(a),std::sin(a),0},{std::sin(a),-std::cos(a),0});
        } else {
            grip=hip+P{.625f-.224f*walk+.3f*p.coil-.527f*p.hit+.181f*p.entry.reach,
                       -.116f+.306f*p.coil+.169f*p.hit-.47f*p.entry.land,-.735f-.19f*p.hit};
        }
        const auto elbow=joint(scapula,grip,P{-.82f,.117f,s*.48f},.587f,.61f);
        m.pod(scapula,elbow,.231f,.223f,sinew,6,z);
        m.rod(elbow,grip,.181f,.131f,tyre,5);
        m.pod(elbow+z*.047f,grip+z*.034f,.203f,.243f,s>0?steel:scarlet,6,z);
        m.line(elbow+z*.228f,grip+z*.119f,.031f,cord);
        m.rod(grip-Y*.143f,grip+Y*.14f,.162f,.159f,chassis,6);
        for(int i=-1;i<=1;++i) {
            const auto finger=grip+z*.141f+X*(i*.096f);
            m.rod(finger+Y*.087f,finger-Y*.093f,.052f,.045f,i==0?ochre:steel,4);
        }
        // The arm opposite the shear has grown through its corroded
        // pauldron. Shorter overlapping scales wrap the exposed deltoid.
        m.pod(scapula-X*.432f,scapula+X*.392f,.294f,.315f,s>0?p.parts.trim:gum,7);
        if(s<0) {
            for(int k=0;k<3;++k) {
                auto root=scapula+P{.193f-.195f*k,.263f,.102f};
                auto exposed=root+P{-.041f,.078f,-.284f};
                auto point=exposed+P{.038f,-.314f-.038f*k,-.202f};
                auto half=X*(.126f-.016f*k);
                m.wedge(root-half,root+half,exposed+half,exposed-half,.072f,chitin,dentin);
                m.barb(exposed,point,.126f,.083f,k==2?dentin:chitin,X);
            }
        }
        for (int i=0;i<(s==p.parts.handed?2+p.parts.cuts:1);++i) {
            const auto spike=scapula+P{.172f-.163f*i,.178f,.121f*s};
            m.barb(spike,spike+P{-.16f,(.213f+i*.05f)*p.parts.crest,.165f*s},.113f,.126f,s<0?dentin:steel);
        }
        auto cable=mix(boiler,elbow,.51f)-X*.158f+Y*.112f+z*.23f;
        m.hose(boiler+Y*.106f,cable+Y*.312f,cable+z*.151f-Y*.299f,elbow,.052f,cord,4);
        m.hose(boiler+Y*.058f,cable-X*.106f,cable+z*.193f-Y*.421f,elbow-z*.041f,.034f,pitch,4);
        m.hose(boiler+Y*.152f,cable+Y*.409f-X*.109f,elbow-X*.37f,scapula-X*.148f,.041f,bronze,4);
        // Salvaged rack leaves separate plate lips and irregular welds.
        for(int i=0;i<3;++i) {
            auto plateRoot=scapula+z*(.241f-.017f*i)+P{.127f-.114f*i,.073f,0};
            auto spur=plateRoot+P{-.127f,.112f+.037f*i,s*(.049f+.026f*i)};
            m.wedge(plateRoot-Y*.163f,plateRoot+X*.094f,spur,plateRoot-X*.081f,.033f,
                    i==0?rimSteel:chassis,i%2?p.parts.trim:brittle);
        }
    }
    const P face=rib+P{.32f+.084f*p.hit,.33f+.034f*p.breath-.095f*p.hit,0};
    m.pod(face-X*.298f,face+X*.216f,.274f,.246f,tyre,7);
    m.pod(face-X*.22f+Y*.109f,face+X*.192f+Y*.019f,.207f,.211f,steel,7);
    m.pod(face+X*.201f+Y*.047f,face+P{.259f,-.24f,0},.102f,.189f,dentin,5,X);
    m.barb(face+P{.171f,.053f,-.196f},face+P{.226f,.039f,.212f},.053f,.049f,heat);
    for(float side:{-1.f,1.f}) {
        auto fang=face+P{.198f,-.072f,side*.091f};
        auto lower=face+P{.245f,-.267f,side*.164f};
        m.barb(fang,lower,.058f,.061f,worn);
        m.hose(fang,lower+P{.084f,-.116f,.107f*side},rib+P{.457f,-.273f,.381f*side},
               rib+P{.314f,.134f,.389f*side},.036f,tyre,4);
    }
    m.line(face+P{.249f,.046f,0},face+P{.319f,-.13f,0},.036f,heat);
    // One respirator feed leads back to the small exhaust stack.
    auto pipe=face+P{.216f,-.116f,-.115f};
    auto collar=face+P{.147f,-.205f,-.304f};
    m.rod(pipe,collar,.072f,.083f,tyre,6);
    m.line(collar,rib+P{.124f,.104f,-.482f},.064f,bronze);
    m.line(rib+P{.124f,.104f,-.482f},rib+P{-.341f,.317f,-.29f},.064f,tyre);
}


// Build a bent annular rail with a flat front. The rails are incomplete on
// purpose: the hunter and the Motherwell share this broken-halo insignia.
void rail(Sculpt& m,P center,P up,P right,float radius,float depth,float start,float arc,int n,Ink ink) {
    const P axis=unit(cross3(right,up));
    Section last{};
    for(int i=0;i<=n;++i) {
        const float a=start+arc*float(i)/n;
        const P radial=up*std::cos(a)+right*std::sin(a);
        auto s=m.section(center+radial*radius,radial*depth,axis*(depth*.78f),4);
        if(i) m.link(last,s,ink); else m.cap(s,ink,true);
        last=s;
    }
    m.cap(last,ink);
}

// A crescent blade uses a common spine and two long sweeps of colour.
// The cutting edge is geometry, visible from a grazing camera angle.
void hook(Sculpt& m,const Pose& p,P wrist,P d,P outside) {
    auto normal=unit(cross3(d,outside));
    const Ink edge=p.hot(flare);
    m.rod(wrist-d*.298f,wrist+d*.32f,.061f,.054f,bronze,6);
    m.rod(wrist-d*.31f,wrist-d*.247f,.109f,.081f,crown,5);
    auto guard=wrist+d*.17f;
    m.pod(guard-outside*.251f,guard+outside*.237f,.078f,.07f,steel,5,normal);
    P last=wrist+d*.212f;
    for (int i=1;i<=7;++i) {
        const float u=i/7.f;
        const auto point=wrist+d*(.209f+.99f*std::sin(u*1.86f))+outside*(.38f*u-.76f*u*u);
        const auto half=outside*((.1f+.088f*std::sin(u*3.7f))*(1-.93f*u*u));
        const auto ridge=normal*(.058f*(1.f-u*.91f));
        const auto here=m.section(point,half,ridge,4);
        const float v=(i-1)/7.f;
        const auto prev=m.section(last,outside*((.10f+.088f*std::sin(v*3.7f))*(1-.93f*v*v)),normal*(.058f*(1-v*.91f)),4);
        if(i==1) m.cap(prev,steel,true);
        for(int j=0;j<4;++j) {
            int k=(j+1)%4;
            Ink surface=(j==1||j==2)?edge:ivory;
            m.face(prev.p[j],prev.p[k],here.p[k],surface);
            m.face(here.p[k],here.p[j],prev.p[j],surface);
        }
        if(i==7) m.cap(here,edge);
        last=point;
    }
}

// The hunter's shoulder carriage extends like a mantis arm. A pale
// blade over two darker vanes makes a broken crescent even from above.
// Tuck the whole span on a dash, and draw the flexor against the joint.
void mantle(Sculpt& m,const Pose& p,P socket,float side,float rush,float smash) {
    float fan=p.coil+.21f*smash+.68f*p.entry.reach-.24f*p.entry.land;
    float span=1+.13f*fan-.49f*rush;
    for(int rank=0;rank<3;++rank) {
        bool primary=rank==0;
        float sway=.069f*std::sin(p.clock*2.67f+side+rank);
        P root=socket+P{-.043f*rank,.12f-.094f*rank,.049f*side*rank};
        P pivot=root+P{-.493f-.228f*rank-.55f*rush,.37f-.167f*rank+.21f*fan,
                       side*(2.18f-.359f*rank)*span};
        P point=root+P{-.061f-.706f*rank-1.21f*rush,1.052f-.471f*rank+.292f*fan+sway-.49f*rush,
                       side*(1.016f+.087f*rank-.059f*side)*span};
        int cuts=primary?7:5;
        P bladeNormal=unit(cross3(point-root,pivot-root));
        Section last{};
        for(int i=0;i<=cuts;++i) {
            float t=float(i)/(cuts+1);
            P a=mix(root,pivot,t),b=mix(pivot,point,t);
            P c=mix(a,b,t),d=unit(b-a);
            float swell=(.153f-.017f*rank)*(.61f+.95f*std::sin(t*3.21f))*(1-.61f*t*t);
            P edge=unit(cross3(bladeNormal,d))*swell;
            P ridge=bladeNormal*(swell*.382f);
            auto next=m.section(c,edge,ridge,6);
            next.p[1]=m.world(c+edge*.704f+ridge*.542f);
            next.p[5]=m.world(c+edge*.704f-ridge*.542f);
            if(i) {
                for(int j=0;j<6;++j) {
                    int k=(j+1)%6;
                    bool rim=j==0||j==5, vane=j==1||j==4;
                    Ink finish=rim?(primary?p.hot(flare):rank==1?brittle:rimSteel):
                               vane?(primary?chitin:rank==1?lacquer:worn):oil;
                    // Two bevels have chipped through the ceramic.
                    if(primary&&vane&&i==(side>0?5:3)) finish=dentin;
                    m.face(last.p[j],last.p[k],next.p[k],finish);
                    m.face(next.p[k],next.p[j],last.p[j],finish);
                }
            } else m.cap(next,bronze,true);
            last=next;
        }
        m.tip(last,point,primary?p.hot(flare):dentin);
        if(rank<2) {
            P anchor=mix(mix(root,pivot,.58f),mix(pivot,point,.58f),.58f);
            P flex=mix(root,anchor,.41f)-Y*(.21f-.13f*fan+.2f*rush);
            m.hose(root,flex,flex+(anchor-root)*.24f,anchor,.06f-.017f*rank,primary?raw:sinew,5);
            m.line(root,root+unit(pivot-root)*.313f,.084f,plate);
        }
    }
}

// The hunter's halo carries its debuff source. Each unit has a distinct
// outline above the shoulders and follows the same hinge as the halo.
Ink haloLight(Affix affix) {
    switch(affix) {
        case Affix::Snare: return {0x5ce5fc,1.87f};
        case Affix::Siphon: return {0xb3ef5a,1.64f};
        case Affix::Static: return {0xca80ff,2.16f};
        case Affix::Rupture: return {0xff6553,2.03f};
        default: return crown;
    }
}

void haloRig(Sculpt& m,const Pose& p,P ring,P up,Affix affix,Ink light) {
    const P ahead=unit(cross3(up,Z));
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        const auto base=ring+up*.448f+side*.348f;
        const float open=.145f*p.charge;
        const auto tip=ring+up*.96f+side*(.657f+open);
        m.rod(base,base+up*.164f+side*.082f,.108f,.093f,bronze,5);
        if(affix==Affix::Snare) {
            // Forked clamp. Both jaws fold inward when the wires pull taut.
            const auto jointPos=base+up*.205f+side*.305f;
            const auto hinge=jointPos+up*.314f-side*(.032f+open);
            const auto fang=hinge+up*.149f-side*.327f;
            m.line(base,jointPos,.09f,steel);
            m.line(jointPos,hinge,.082f,worn);
            m.barb(hinge,fang,.114f,.105f,chitin,ahead);
            m.line(jointPos+ahead*.061f,hinge+ahead*.057f,.051f,light);
            m.line(hinge-ahead*.081f,fang,.049f,light);
            m.line(jointPos-ahead*.053f,hinge-ahead*.081f,.042f,light);
            m.line(base,hinge,.031f,light);
        } else if(affix==Affix::Siphon) {
            // Paired glass bulbs, swollen at the pump end, clear in profile.
            const auto valve=ring+up*.742f+side*.484f;
            const auto apex=valve+up*(.239f+.091f*p.charge);
            m.pod(base-up*.034f,apex,.176f,.182f,light,7,ahead);
            m.rod(valve-up*.119f,valve-up*.036f,.189f,.192f,steel,7);
            m.rod(apex-up*.068f,apex+up*.043f,.117f,.097f,chassis);
            m.hose(apex,apex+up*.252f+side*.278f,base+side*.746f,
                   base+side*.135f-up*.296f,.049f,light,5);
        } else if(affix==Affix::Static) {
            // Sawtooth lightning rods spread into a broad zigzag.
            const auto outer=base+side*(.53f+open)+up*.194f;
            const auto prong=outer-side*.39f+up*.077f;
            const auto spike=prong+up*.369f+side*.479f;
            m.line(base,outer,.079f,steel);
            m.line(outer,prong,.071f,light);
            m.line(prong,spike,.051f,light);
            m.barb(base+up*.105f,tip,.119f,.128f,chrome);
            m.line(base+ahead*.076f,outer+ahead*.031f,.042f,light);
        } else {
            // Broken cutters split around a vermilion fracture.
            for(int i=0;i<3;++i) {
                const auto root=base-side*(.183f*i);
                const auto prong=root+side*(.519f-.25f*i+open)+up*(.416f+.127f*i);
                m.barb(root,prong,.145f,.155f,scab,ahead);
                m.barb(root+ahead*.082f,prong,.064f,.105f,light,ahead);
                m.barb(root-ahead*.094f,prong,.064f,.092f,light,ahead);
            }
        }
    }
}

void elite(Sculpt& m,const Pose& p,Affix affix) {
    const bool slam=p.pattern==1;
    const float rush=slam?0.f:p.hit,smash=slam?p.hit:0.f;
    const float walk=std::sin(p.cycles*tau)*p.move, breath=p.breath*.038f;
    const auto pink=p.hot(flare), gold=p.hot(haloLight(affix),.75f);
    P hip{-.113f-.173f*p.coil+.169f*rush,1.216f+.066f*walk*walk-.185f*p.coil-.269f*smash-.15f*rush,.062f*walk};
    hip.y-=.169f*p.entry.land;
    P rib=hip+P{.12f+.294f*rush+.163f*smash-.162f*p.flinch,.813f+breath+.128f*p.coil-.191f*rush-.371f*smash,0};
    P mask=rib+P{.228f+.159f*rush,.392f-.142f*p.hit,0};
    legs(m,p,hip,true);
    m.pod(hip-Y*.213f,hip+Y*.281f,.257f,.263f,steel,6,X);
    m.pod(hip,rib+Y*.141f,.22f,.249f,tyre,7,X);
    for(int i=0;i<3;++i) {
        const auto q=mix(hip,rib,.24f+.143f*i);
        m.pod(q-Z*(.254f+.044f*i),q+Z*(.254f+.044f*i),.081f,.246f,wine,6);
        m.line(q+X*.21f-Y*.022f-Z*.106f,q+X*.218f+Z*.102f,.029f,i==2?pink:cord);
    }
    m.pod(rib-Z*.594f,rib+Z*.594f,.302f,.34f,sinew,8);
    const auto ring=rib+P{-.299f,.326f,.016f};
    auto up=unit(P{-.253f-.239f*rush,1,0});
    rail(m,ring,up,Z,.577f,.043f,-2.46f,4.92f,22,bronze);
    rail(m,ring+X*.041f,up,Z,.582f,.021f,-2.06f,4.12f,20,gold);
    if(affix!=Affix::None) haloRig(m,p,ring,up,affix,gold);
    for(float s:{-1.f,1.f}) {
        auto z=Z*s;
        const auto shoulder=rib+z*.435f+Y*.086f+X*(walk*.127f*s);
        const auto back=shoulder-X*.296f;
        mantle(m,p,back,s,rush,smash);
        m.pod(shoulder-X*.322f,shoulder+X*.267f,.181f,.206f,p.parts.shell,6);
        auto twitch=.116f*std::sin(p.clock*5+s);
        P base=back+z*.096f;
        P lash=hip+P{-1.147f-p.move*.287f,.066f+twitch+s*.117f+1.12f*rush,.61f*s};
        auto bend=back+P{-.817f,-.211f,s*.397f};
        m.hose(base,bend,mix(bend,lash,.596f)-Y*.221f,lash,.043f,p.parts.hide,6);
        m.hose(base-Y*.143f,bend-X*.124f,lash-Y*.127f,hip+P{-.11f,.123f,s*.13f},.031f,bronze,6);
        m.barb(lash,lash+P{-.253f,-.299f+twitch,.183f*s},.054f,.049f,rimSteel);
        // Paired clavicles clasp the bare sternum beneath the bird skull.
        m.pod(rib+X*.246f+z*.051f-Y*.183f,shoulder+P{.156f,.119f,0},.137f,.112f,dentin,5);
        m.line(shoulder-X*.077f+z*.159f,shoulder+X*.103f+z*.153f,.053f,raw);
        const auto wrist=hip+P{.328f-.319f*walk*s+.166f*s+.784f*rush+.107f*smash-.507f*p.coil,
                                .142f+.204f*walk*s+.47f*rush-.285f*smash+(slam?1.391f:.405f)*p.coil,
                                s*(.797f+.246f*p.coil-.335f*rush-.08f*smash+.43f*p.entry.reach)};
        auto elbow=joint(shoulder,wrist,z-X*.673f,.563f,.627f);
        m.rod(shoulder,elbow,.127f,.108f,sinew,6);
        m.line(shoulder+z*.117f,elbow+z*.135f,.037f,bronze);
        m.rod(elbow-z*.073f,elbow+z*.152f,.09f,.117f,steel,6);
        m.rod(elbow+z*.133f,elbow+z*.169f,.069f,.058f,bronze);
        m.pod(elbow+z*.022f,wrist,.152f,.149f,chassis,6,z);
        m.barb(elbow,elbow-X*.476f+Y*.135f+z*.202f,.134f,.113f,plate);
        m.line(elbow+z*.147f,wrist+z*.094f,.037f,pink);
        m.pod(wrist-Y*.146f,wrist+Y*.141f,.118f,.117f,steel,5,X);
        for(int i=0;i<3;++i) {
            const auto center=mix(elbow,wrist,.339f+.136f*i)+z*.116f;
            m.barb(center+Y*.082f,center-X*.116f-Y*.111f+z*.065f,.046f,.062f,i==1?dentin:plate);
        }
        const auto d=unit(P{.83f-.659f*p.coil+.242f*rush-.413f*smash,
                            (-.061f+.162f*s)*(1-smash)+.243f*rush+(slam?1.054f:.43f)*p.coil-.36f*smash,
                            s*(.312f+.384f*p.coil-.369f*rush)});
        auto outside=unit(z-d*dp(d,z));
        hook(m,p,wrist,d,outside);
    }
    // Tapered mask over an uninterrupted, three-eyed rose slit.
    m.pod(rib+Y*.114f,mask,.202f,.176f,wine,6,Z);
    m.pod(mask-X*.231f,mask+X*.245f,.249f,.202f,tyre,7);
    m.pod(mask-X*.249f+Y*.142f,mask+X*.242f+Y*.062f,.177f,.24f,chitin,7);
    m.pod(mask+X*.179f+Y*.07f,mask+P{.323f,-.278f,0},.094f,.151f,dentin,5,X);
    m.barb(mask+P{.307f,-.183f,0},mask+P{.281f,-.424f,0},.079f,.084f,chitin,X);
    for(float s:{-1.f,1.f}) {
        const auto base=mask+P{.172f,.072f,s*.161f};
        m.line(base,mask+P{.263f,.017f,s*.019f},.049f,pink);
        m.barb(base,mask+P{-.32f,.529f*p.parts.crest,s*.277f},.088f,.079f,dentin);
        m.line(base,mask+P{-.192f,.423f,s*.276f},.027f,gold);
    }
    m.line(mask+P{.248f,.145f,0},mask+P{.305f,-.185f,0},.023f,pearl);
}

// The cistern matriarch. Its three health stages peel away the containment
// shell. Volleys use the iris in the sternum, slams use both forelimbs.
struct Matriarch {
    float slam,volley,wave,summon,raise,open,pulse,gape;
    P hub,thorax,head,mouth,nozzle;
    Ink eye,signal;
    explicit Matriarch(const Pose& p) {
        slam=p.pattern==0?p.hit:0.f;
        volley=p.pattern==1?p.hit:0.f;
        wave=p.pattern==2?p.hit:0.f;
        summon=p.pattern==3?p.hit:0.f;
        raise=p.pattern==0?p.coil:0.f;
        open=p.opening*.5f;
        // A double contraction drives the neck and the return valves. The
        // jaw follows on a slower cycle and opens further under pressure.
        float beat=5.37f*p.clock+1.03f*open;
        pulse=std::pow(sat(.56f+.45f*std::sin(beat)+.24f*std::sin(beat*2+.71f)),3.f);
        gape=sat(.39f+.31f*std::sin(2.94f*p.clock-.28f)+.19f*pulse+.49f*p.charge+.117f*open);
        float breath=p.breath*.067f;
        float walk=.063f*std::sin(p.cycles*2*tau)*p.move;
        hub={-.21f-.19f*raise+.22f*slam,1.227f+walk+.51f*raise-.291f*slam-.369f*wave+breath*.5f,0};
        hub.y-=.255f*p.entry.land;
        thorax=hub+P{.26f+.421f*slam+.28f*volley-.22f*p.flinch,
                     1.329f+breath+.187f*raise-.25f*slam+.351f*summon+.326f*p.entry.reach,0};
        head=thorax+P{.24f+.189f*slam+.052f*pulse,1.017f+.18f*open-.18f*slam,
                      .064f*std::sin(p.clock*1.63f)+.037f*open};
        mouth=thorax+P{1.173f+.145f*volley-.156f*raise,.126f-.136f*slam,0};
        nozzle=mouth+unit(P{1.f,.361f,0})*.156f;
        signal=p.hot(p.stage==2?danger:flare,1.07f);
        eye=p.hot(p.pattern==1&&p.charge>.005f?acid:p.stage==2?pearl:crown,1.32f);
    }
};

// A cubic path swept through parallel-transported rings. Each chain has
// its own phase. Oscillation tends to zero at both attachment and tip.
void tendril(Sculpt& m,P a,P b,P c,P d,float r,float phase,Ink heat,bool barbed) {
    constexpr int segments=15;
    auto path=[&](float t) {
        float u=1.f-t;
        P sway{.23f*std::cos(phase-t*7),.174f*std::sin(phase*.93f-t*9),.302f*std::cos(phase*1.24f-t*8)};
        return a*(u*u*u)+b*(3*t*u*u)+c*(3*t*t*u)+d*(t*t*t)+sway*(4*u*t*r*3.f);
    };
    P guide=Y, prev=a, lastDir=unit(b-a);
    Section last{};
    Round previous{};
    for(int i=0;i<=segments;++i) {
        const float t=float(i)/segments;
        const auto pos=path(t);
        auto direction=unit(path(t+.012f)-path(t-.012f));
        P u,v;
        Sculpt::frame(direction,guide,u,v);
        guide=u;
        float twist=2.11f*t+.169f*std::sin(phase+t*4);
        P dorsal=u*std::cos(twist)+v*std::sin(twist);
        P lateral=cross3(direction,dorsal);
        // A pressure wave migrates from the attachment to the tip. The
        // tissue bulges across, then lengthens as the contraction passes.
        const float pressure=sat(std::sin(phase*1.54f-10.f*t));
        const float width=r*(1.12f-.887f*t)*(1.f+.157f*pressure*pressure+.053f*std::sin(phase*.51f+t*17.f));
        auto now=m.section(pos,dorsal*width,lateral*(width*(.92f-.071f*pressure)),6);
        Round current; current.sample(now);
        if(!i) m.cap(now,chassis,true);
        else {
            // A long bruise follows the curve of the exposed dorsal muscle.
            // Leave a strip of its black restraint visible beside the seam.
            for(int j=0;j<6;++j) {
                const int k=(j+1)%6;
                Ink skin=j==2?fascia:j==3?wine:j==0?raw:j==5?lacquer:sinew;
                m.strip(last,now,previous,current,j,k,skin);
            }
            if(i%2==0) {
                const auto bulb=pos-dorsal*(width*1.092f)+lateral*(i%4?.24f:-.19f)*width;
                const auto lip=m.section(bulb,lateral*(width*.513f),direction*(width*.621f),5);
                const auto throat=m.section(bulb+dorsal*width*.034f,lateral*(width*.313f),direction*(width*.402f),5);
                m.tip(lip,bulb+dorsal*(width*.659f),wine,true);
                m.link(lip,throat,i%6?gum:dentin);
                m.tip(throat,bulb+dorsal*width*.173f,pitch);
            }
            if(barbed && i>2 && i%3==0) {
                P spike=pos+lateral*width;
                auto end=pos+lateral*(2.41f*width)+direction*.183f;
                m.barb(spike,end,width*.63f,width*.57f,i%2?dentin:brittle);
                m.barb(spike-direction*.071f,end-direction*.169f,width*.351f,width*.294f,plate);
            }
            if(i==3||i==7||i==11) {
                const P root=pos+dorsal*width*.885f;
                m.barb(root,root+direction*(.24f+width*.64f)+dorsal*width*.49f,width*.689f,width*.563f,i==7?dentin:scaleMail);
            }
        }
        previous=current;
        last=now;
        lastDir=direction;
        prev=pos;
    }
    m.tip(last,prev+lastDir*(barbed?.352f:.157f),barbed?rimSteel:heat);
    if(barbed) {
        m.barb(prev,prev+lastDir*.273f+guide*.166f,r*.239f,r*.178f,tooth);
        m.barb(prev-lastDir*.073f,prev+lastDir*.141f-guide*.125f,r*.235f,r*.171f,bronze);
    }
}

#include "outlaws.inl"
#include "humanoids.inl"
#include "crowns.inl"

void lowerBody(Sculpt& m,const Pose& p,const Matriarch& b,const crowns::Armor& armor) {
    m.rod(b.hub-Y*.806f,b.hub,.381f,.975f,tyre,10);
    m.rod(b.hub-Y*.235f,b.hub-Y*.132f,.883f,.939f,b.signal,10);
    m.rod(b.hub-Y*.163f,b.hub+Y*.273f,.999f,.726f,oxide,10);
    m.pod(b.hub-Y*.287f,b.thorax+Y*.291f,.729f,.742f,sinew,9,X);
    for(int i=0;i<6;++i) {
        const auto d=turn((i+.5f)*tau/6);
        const auto side=cross3(d,Y);
        const float stride=p.cycles+(i%2?.5f:0.f);
        const auto hip=b.hub+d*.71f;
        auto foot=d*(1.981f+.283f*b.wave+.126f*p.coil)+Y*.017f
                  +p.foot(stride,.471f,.6f);
        P knee=joint(hip,foot,d+Y*.27f,1.124f,1.868f);
        m.rod(hip,knee,.258f,.233f,steel,7);
        m.pod(hip+Y*.18f,knee+Y*.094f,.247f,.317f,wine,7);
        m.rod(hip+side*.246f,knee+side*.166f,.084f,.076f,bronze);
        m.rod(knee-side*.296f,knee+side*.296f,.256f,.223f,tyre,7);
        m.rod(knee+side*.275f,knee+side*.332f,.124f,.119f,oxide,7);
        // A telescoping shin encased by one swept porcelain plate.
        m.rod(knee,foot,.216f,.025f,sinew,7);
        m.rod(mix(knee,foot,.24f),mix(knee,foot,.741f),.235f,.121f,steel,6);
        m.pod(knee+Y*.196f+d*.116f,mix(knee,foot,.796f)+d*.123f,.199f,.273f,i%2?armor.shell:armor.trim,6,side);
        m.line(knee+d*.287f,mix(knee,foot,.566f)+d*.287f,.042f,cord);
        m.barb(knee,knee+d*.377f+Y*(.315f+.291f*b.open),.135f,.246f,ivory);
        for(float sign:{-1.f,1.f})
            m.barb(mix(knee,foot,.82f),foot+d*.214f+side*(sign*.134f),.11f,.093f,chrome);
        const auto rib=b.thorax+d*.726f;
        const auto belly=b.hub+d*.616f;
        m.line(belly,rib,.107f,cord);
        m.rod(belly+side*.158f,rib+side*.16f,.084f,.11f,bronze,5);
        for(int j=0;j<3;++j) {
            P a=mix(belly,rib,.104f+j*.204f)+d*(.092f+.067f*j);
            m.pod(a-side*.31f,a+side*.31f,.094f,.136f,j==2?bone:steel,6,d);
        }
    }
}

void fist(Sculpt& m,const Pose& p,const Matriarch& b,float sign,Theme theme,const crowns::Armor& armor) {
    const auto side=Z*sign;
    auto shoulder=b.thorax+side*.916f+Y*(.339f+sign*.056f*std::sin(p.clock*2.34f));
    shoulder=shoulder+X*(sign*.114f-.076f*b.raise+.098f*b.slam);
    float swat=std::sin(p.cycles*tau)*p.move*sign;
    auto rest=P{1.114f+.204f*swat,1.411f+.119f*std::sin(p.clock*2+sign),1.714f*sign};
    auto palm=mix(rest,P{.61f,4.051f,sign*1.687f},b.raise);
    palm=mix(palm,P{2.176f,.907f,sign*.493f},b.slam);
    palm=mix(palm,P{.56f,.93f,sign*2.09f},b.wave);
    palm=mix(palm,P{.61f,3.071f,sign*2.317f},b.summon);
    palm=palm+side*(.296f*b.volley+.088f*p.flinch+.277f*p.entry.reach)
             +Y*((1.169f+.539f*sign)*p.entry.reach-.261f*p.entry.land);
    const auto elbow=joint(shoulder,palm,side-X*.611f+Y*.26f,1.274f,1.241f);
    // Flexion thickens the short head, pulls a pale tendon tight over
    // the outside and bends the split tendon on the inside of the arm.
    const float load=sat((2.559f-magnitude(palm-shoulder))*.859f);
    const float breathe=.043f*b.pulse+.067f*load;
    const P deltoid=shoulder+X*.12f+Y*.292f;
    const P tendonRoot=shoulder+P{.234f,.367f,.197f*sign};
    const P muscle=mix(shoulder,elbow,.537f)+X*(.264f+breathe);
    const P insertion=elbow+X*.177f+side*.063f;
    m.rod(shoulder,elbow,.368f,.265f,sinew,8);
    m.pod(shoulder+side*.11f,elbow+side*.17f,.331f+breathe,.284f,wine,7,side);
    m.pod(shoulder-X*.669f,shoulder+X*.563f,.548f,.57f,sinew,8);
    m.pod(shoulder-X*.627f+Y*.193f,shoulder+X*.469f+Y*.119f,.491f+breathe,.49f,raw,8);
    m.pod(shoulder+X*.187f,insertion,.18f+breathe,.212f+.139f*load,fascia,7,side);
    m.hose(tendonRoot,deltoid+X*.553f+side*.176f,muscle+X*.262f,insertion,.062f-.021f*load,tendon,6);
    m.hose(shoulder+Y*.07f,muscle+X*.441f-Y*.397f,muscle+X*.219f-Y*(.197f+load*.236f),
           insertion,.048f+.023f*b.pulse,lacquer,5);
    m.hose(tendonRoot+Y*.089f,deltoid+X*.539f+side*.292f,muscle+X*.276f+side*.086f,
           insertion+side*.068f,.024f,cord,5);
    // The scar is tied to the deformed shoulder. Two staples pull
    // against the split, sitting proud of the softer membrane.
    const P wound=shoulder+P{.262f,.423f+breathe,.224f*sign};
    const P scarEnd=shoulder+P{.393f,-.121f,.012f*sign};
    m.hose(wound,wound+X*.148f-side*.219f,scarEnd+Y*.146f+X*.087f,scarEnd,.042f,seam,5);
    for(int i=0;i<2;++i) {
        auto center=mix(wound,scarEnd,.211f+.261f*i)+X*.084f-side*.081f;
        m.line(center-side*.083f-Y*.041f,center+side*.084f+Y*.054f,.018f,worn);
    }
    for(int k=0;k<3;++k) {
        auto top=shoulder+P{.141f-.161f*k,.608f-.038f*k,.09f*sign};
        auto outer=shoulder+P{.073f-.207f*k,.17f,.569f*sign};
        auto spur=outer+P{-.215f,.232f,.133f*sign};
        m.wedge(top,outer,spur,top-X*.254f,.087f,k==0?bone:oxide,k==1?rimSteel:dentin);
    }
    m.hose(shoulder-Y*.125f,shoulder+side*.467f-Y*.738f,elbow-X*.211f-Y*.64f,elbow+side*.119f,.091f,pitch,6);
    m.hose(shoulder-Y*.24f,shoulder+side*.518f-Y*.763f,elbow-X*.207f-Y*.512f,elbow+side*.119f,.045f,cord,6);
    m.rod(elbow-side*.269f,elbow+side*.287f,.241f,.297f,steel,8);
    m.rod(elbow+side*.257f,elbow+side*.326f,.213f,.204f,tyre,8);
    m.rod(elbow+side*.317f,elbow+side*.343f,.132f,.108f,cord,8);
    m.rod(elbow,palm,.263f,.25f,tyre,7);
    m.pod(elbow+side*.146f,palm+side*.105f,.323f,.339f,armor.sleeve,7,side);
    // A cracked sleeve slides on the wet forearm. The two lips have
    // different lengths and leave a strip of exposed muscle between.
    P outer=mix(elbow,palm,.341f)+X*.271f;
    P wrist=mix(elbow,palm,.828f)+X*.247f;
    m.pod(elbow+X*.14f,palm+X*.193f,.187f,.149f,raw,6,side);
    m.wedge(elbow+X*.129f-side*.131f,outer+side*.036f+X*.096f,wrist+side*.078f,
            outer-side*.174f,.086f,lacquer,steel);
    m.wedge(elbow+side*.147f+X*.239f,outer+side*.409f,wrist+side*.242f,
            outer+side*.124f+X*.103f,.074f,scaleMail,oil);
    m.line(outer+side*.124f+X*.103f,wrist+side*.242f,.021f,rimSteel);
    m.hose(elbow+side*.211f,elbow+side*.546f-X*.097f,palm+side*.496f+X*.117f,palm+side*.227f,.051f,cord);
    for(int i=0;i<3;++i) {
        auto plateRoot=mix(elbow,palm,.259f+.171f*i)+side*.281f;
        auto spine=mix(elbow,palm,.027f+.091f*i)+side*(.651f-i*.051f);
        m.wedge(plateRoot-X*.18f,spine,plateRoot+X*.183f,plateRoot-side*.081f,.107f,
                i%2?oxide:scaleMail,i==0?rimSteel:chassis);
    }
    m.line(elbow+side*.332f,mix(elbow,palm,.501f)+side*.353f,.031f,raw);
    m.line(elbow-X*.217f,palm-X*.211f,.059f,bronze);
    m.line(elbow+X*.243f,palm+X*.203f,.068f,cord);
    for(int i=0;i<3;++i) {
        auto spine=shoulder+side*(.095f+.132f*i)+Y*.37f+X*(.214f-.194f*i);
        m.barb(spine,spine+P{-.27f,.383f+.127f*i+.313f*b.open,sign*.191f},.171f,.147f,ivory);
    }
    // Knuckles rotate back over the wrist on the windup, then curl down
    // over a planted wrist. The central tips reach x=2.4 at impact.
    float angle=-1.431f+.211f*std::sin(p.clock*2+sign)*(1-b.slam-b.wave)+2.447f*b.raise+2.31f*b.summon;
    P axis{std::cos(angle),std::sin(angle),0}, front{-axis.y,axis.x,0};
    m.rod(palm-axis*.314f,palm+axis*.231f,.359f,.34f,chassis,8);
    m.rod(palm-axis*.119f,palm-axis*.076f,.369f,.367f,b.signal,8);
    m.rod(palm-axis*.116f,palm-axis*.022f,.363f,.35f,armor.trim,8);
    crowns::gauntlet(m,p,b,theme,elbow,palm,side);
    for(int i=-1;i<=1;++i) {
        auto start=palm+axis*.101f+side*(i*.257f);
        auto knuckle=start+front*.217f+axis*.422f+side*(i*.042f);
        auto tip=start+axis*(.792f-.014f*std::abs(i))+front*.115f;
        m.pod(start-axis*.097f,knuckle+axis*.11f,.116f,.152f,raw,6,side);
        m.barb(knuckle,tip,.12f,.134f,dentin,side);
        m.line(start+front*.099f,knuckle+front*.099f,.043f,i==0?gum:brittle);
    }
    auto thumb=palm-side*.326f-front*.129f;
    m.barb(thumb,thumb+axis*.514f+front*.149f,.16f,.12f,bronze);
}

void iris(Sculpt& m,const Pose& p,const Matriarch& b) {
    const auto up=unit(P{-.361f,1,0}), axis=cross3(up,Z);
    const auto origin=b.mouth;
    m.pod(b.thorax-X*.89f,b.thorax+X*.817f,.91f,1.081f,wine,10);
    m.pod(b.thorax-X*.263f,origin-axis*.17f,.813f,.946f,raw,10);
    m.rod(origin-axis*.644f,origin-axis*.19f,.861f,.791f,sinew,12);
    // The steel collar has split under the growth. The lens eases out
    // as the socket dilates, snapping shut on the projectile's departure.
    rail(m,origin-axis*.235f,up,Z,.723f,.103f,-.63f,2.21f,9,oil);
    rail(m,origin-axis*.235f,up,Z,.747f,.095f,1.97f,3.48f,14,steel);
    float dilation=.062f*p.charge+.028f*b.open+.018f*b.pulse;
    float size=.322f+dilation;
    float pupil=.039f+.053f*(1-p.charge)+.031f*b.gape;
    P gaze=origin+Z*(.037f*std::sin(p.clock*2.09f)*(1-p.charge));
    const Ink irisShade{b.eye.rgb,b.eye.heat*.51f}, irisLight{b.eye.rgb,b.eye.heat*.87f};
    struct Point { Vector3 v,n; };
    using Fold=std::array<Point,8>;
    Fold last{},first{};
    constexpr int count=24;
    for(int i=0;i<=count;++i) {
        float a=tau*i/count,x=std::sin(a),y=std::cos(a);
        P radial=up*y+Z*x,tangent=Z*y-up*x;
        float nick=.048f*std::sin(5*a+.43f)+.023f*std::cos(7*a);
        float tug=.037f*std::sin(3*a+4.6f*p.clock)+.036f*b.pulse;
        P collar=origin+radial*(.679f+nick+.51f*dilation)+axis*(tug-.073f);
        P inner=origin+radial*(size+.127f+nick*.56f)+axis*(.032f+tug);
        P cornea=gaze+radial*size+axis*.056f;
        P slit=gaze+up*(size*y*.787f)+Z*(x*pupil*(1-.44f*y*y))+axis*.143f;
        auto surface=[&](P v,P n) { return Point{m.world(v),m.normal(n)}; };
        Fold here{
            surface(origin+radial*(.817f+.36f*nick)-axis*.292f,radial),
            surface(collar+radial*.074f,radial*.68f+axis),
            surface(collar+axis*.109f,axis),
            surface(inner,axis-radial*.44f),
            surface(cornea-axis*.055f,axis-radial*.76f),
            surface(cornea,axis+radial*.73f),
            surface(mix(cornea,slit,.66f)+axis*.019f,axis+radial*.29f),
            surface(slit,axis)
        };
        if(!i) first=here;
        else {
            if(i==count) here=first;
            Ink surfaceInk[]={wine,i==4||i==9||i==19?seam:raw,i%3?fascia:gum,
                              i%4?lacquer:scab,pitch,i%4==0?irisLight:irisShade,b.eye};
            for(int j=0;j<7;++j) {
                auto q=last[j],r=here[j],s=here[j+1],t=last[j+1];
                m.soft(q.v,r.v,s.v,surfaceInk[j],q.n,r.n,s.n);
                m.soft(q.v,s.v,t.v,surfaceInk[j],q.n,s.n,t.n);
            }
            m.face(last[7].v,here[7].v,m.world(b.nozzle),tyre);
        }
        if(i==count) break;
        // Split canines pivot open from the soft collar. Short roots
        // either side of the tears leave gaps in the calcified rim.
        if(i%2==0&&i!=4&&i!=18) {
            float crooked=.068f*std::cos(i*1.736f);
            float length=(i==2||i==14||i==22?.438f:.343f)+crooked-.11f*dilation;
            P root=collar+axis*.049f;
            P middle=root+axis*(.211f+tug)-radial*.139f+tangent*crooked;
            P tip=root-radial*length+tangent*(.026f+crooked)+axis*(.179f-.021f*y+.087f*b.gape);
            auto socket=m.section(root,tangent*(-.104f),radial*.116f,5);
            auto bend=m.section(middle,tangent*(-.067f),(axis+radial)*.047f,5);
            m.link(socket,bend,dentin);
            m.tip(bend,tip,i%6?chitin:tooth);
        }
        if(i==4||i==10||i==18||i==21)
            m.hose(collar+tangent*.177f,collar+axis*.217f-tangent*.101f,
                   inner+axis*.117f-tangent*.187f,inner,.023f,tendon,5);
        last=here;
    }
    // A pair of small catchlights breaks up the oily iris. Both ride
    // with the lens, leaving the central bore anchored at the muzzle.
    const P spot=gaze+axis*.143f+up*.116f-Z*.103f;
    m.rod(spot-axis*.042f,spot,.039f,.029f,pearl,6);
    m.rod(spot-Z*.065f-axis*.051f,spot-Z*.065f,.017f,.012f,tooth,5);
    for (float s:{-1.f,1.f}) {
        const auto side=Z*s;
        for (int i=0;i<3;++i) {
            auto a=b.thorax+P{-.51f,.253f-.303f*i,s*(.657f+.093f*b.open)};
            auto rib=b.thorax+P{.259f,.351f-.27f*i,s*(1.076f+.157f*b.open)};
            auto end=b.mouth+P{-.196f,-.089f-.314f*i,s*(.81f-.071f*i)};
            m.pod(a,rib+X*.106f,.14f,.184f,dentin,6);
            m.pod(rib-X*.186f,end,.137f,.193f,i==2?dentin:chitin,6);
            m.line(rib+side*.097f,end+side*.052f,.033f,cord);
        }
    }
}


// A recycled intake has grown a second throat. The torn outer membrane,
// wet rim, tooth roots and black recess follow one continuous lip contour.
void throat(Sculpt& m,const Pose& p,const Matriarch& b,P lip,P outward,P up) {
    const auto right=unit(cross3(up,outward));
    struct Point { Vector3 v,n; };
    constexpr int count=24;
    using Fold=std::array<Point,6>;
    Fold previous{},first{};
    const float spread=.29f+.166f*b.gape+.037f*b.open;
    for(int i=0;i<=count;++i) {
        const float a=tau*i/count;
        const float y=std::cos(a),x=std::sin(a);
        const P radial=up*y+right*x;
        const P tangent=up*(-x)+right*y;
        const float notch=.048f*std::sin(7*a+1.1f)+.034f*std::cos(11*a);
        const float swell=.051f*std::sin(3*a-.42f+p.clock*4.27f)+.046f*b.pulse;
        const float split=i==4||i==15?-.102f:0;
        auto at=[&](float h,float w,float depth) {
            return lip+up*(h*y)+right*(w*x+.044f*y*y-.018f)+outward*depth;
        };
        auto surface=[&](P v,P n) { return Point{m.world(v),m.normal(n)}; };
        const P root=at(.581f+notch,spread+.061f+notch,.101f+swell+split);
        const P inner=at(.531f+notch,spread+notch,-.003f+swell+split);
        Fold here{
            surface(at(.738f,.67f,-.604f),radial),
            surface(at(.827f+swell,.737f+notch,-.253f+notch),radial+outward*.41f),
            surface(at(.737f+.45f*swell,spread+.158f+notch,.008f+split),outward+radial*.59f),
            surface(root,outward-radial*.41f),
            surface(inner,outward*.21f-radial),
            surface(at(.43f,spread*.69f,-.219f),outward*.78f-radial)
        };
        if(!i) first=here;
        else {
            if(i==count) here=first;
            const Ink tissues[]={wine,i%5==0?cord:raw,split<0?seam:fascia,
                                 i%3?scab:lacquer,seam};
            for(int j=0;j<5;++j) {
                const auto& q=previous[j]; const auto& r=here[j];
                const auto& s=here[j+1]; const auto& t=previous[j+1];
                m.soft(q.v,r.v,s.v,tissues[j],q.n,r.n,s.n);
                m.soft(q.v,s.v,t.v,tissues[j],q.n,s.n,t.n);
            }
            m.face(previous[5].v,here[5].v,m.world(lip-outward*.301f),pitch);
        }
        if(i==count) break;
        // Omit teeth above the split, crowd them on one side of it and
        // curve their points backwards into the dark of the throat.
        if(i!=4&&i!=5&&i!=15&&i!=22) {
            const float length=(i%6==2?.237f:.149f)+.059f*std::sin(i*1.93f);
            const P inward=unit(right*(-x)+up*(-.62f*y));
            const auto base=root+outward*.007f;
            const auto gumline=base+inward*(length*.47f)+outward*.032f+tangent*.018f;
            const auto end=base+inward*length-outward*(.057f+.024f*std::cos(i*1.83f));
            auto socket=m.section(base,outward*.051f,tangent*(-.086f),4);
            auto shank=m.section(gumline,outward*.042f,tangent*(-.054f),4);
            m.link(socket,shank,i%4?dentin:brittle);
            m.tip(shank,end,i%4?tooth:bone);
            if(i%3) m.barb(inner+tangent*.067f,inner+tangent*.031f+inward*(length*.653f),.044f,.039f,bone,tangent);
        }
        if(i%4==1) {
            auto base=at(.761f,.642f,-.331f);
            m.hose(base,base+outward*.173f,root+radial*.188f+tangent*.129f,root,.021f,
                   i==5||i==17?lacquer:tendon,4);
        }
        previous=here;
    }
    // The rear light is recessed far enough for the moving gums to eclipse
    // it. It inherits the phase colour without creating a new point light.
    const P heart=lip-outward*.171f+right*(.049f*std::sin(p.clock*2.29f));
    const float width=.113f+.064f*b.pulse;
    m.pod(heart-up*.483f,heart+up*.443f,.079f,width,b.signal,8,outward);
    m.pod(heart-up*.308f+outward*.064f,heart+up*.367f+outward*.069f,.044f,width*.49f,pitch,6,outward);
    for(int k=0;k<3;++k) {
        const float side=k==1?1.f:-1.f;
        const auto from=lip+up*(.411f-.071f*k)+right*(spread*side*.853f);
        const auto to=lip+up*(.249f-.114f*k)+right*(spread*side*.542f)-outward*.098f;
        m.rod(from,to,.031f,.011f,tendon,4);
    }
}

void choirHalo(Sculpt& m,const Pose& p,const Matriarch& b,P shrine,P up) {
    // Broken, counter-rotating cathodes in the icon behind the fusion mask.
    const float turn=p.clock*.204f+.084f*p.charge;
    rail(m,shrine,up,Z,1.156f,.112f,-2.12f,4.24f,32,bronze);
    rail(m,shrine-X*.047f,up,Z,1.293f,.066f,-2.21f,4.42f,34,chassis);
    for(int i=0;i<4;++i) {
        float angle=i*tau*.25f+turn;
        rail(m,shrine+X*.085f,up,Z,1.184f,.042f,angle,1.173f,9,b.signal);
        rail(m,shrine+X*.106f,up,Z,.932f,.024f,-angle,.737f,7,b.eye);
    }
    for(int i=-5;i<=5;++i) {
        const float a=i*.329f;
        P radial=up*std::cos(a)+Z*std::sin(a);
        P tangent=unit(cross3(X,radial));
        const auto base=shrine+radial*1.232f;
        const float size=(i==0?.532f:i%2==0?.381f:.211f)+b.open*.182f;
        m.barb(base,base+radial*size,.116f,.082f,ivory,tangent);
        m.rod(base-X*.069f,base+X*.107f,.068f,.049f,steel,5);
        m.rod(base+X*.106f,base+X*.131f,.046f,.039f,bronze,5);
    }
}

void crownAndMask(Sculpt& m,const Pose& p,const Matriarch& b,Theme theme,const crowns::Armor& armor) {
    const auto mask=b.head;
    const auto shrine=mask-X*.726f+Y*.073f;
    const auto up=unit(P{-.483f,1,0});
    m.pod(b.thorax,mask+Y*.268f,.419f,.467f,sinew,8,X);
    m.pod(mask-X*.58f,mask+X*.62f,.474f,.431f,wine,9);
    m.pod(mask-X*.425f+Y*.188f,mask+X*.551f+Y*.109f,.34f,.467f,chitin,8);
    if (theme==Theme::Salt) for(int j=-2;j<=2;++j) {
        const auto base=mask+Y*(.391f-.037f*std::abs(j))+Z*(j*.136f);
        float length=.375f-.111f*std::abs(j)+.068f*std::sin(j*7.264f);
        m.barb(base,base+P{-.587f,length,j*.078f},.079f,.068f,j%2?brittle:oil);
    }
    m.pod(mask+P{.464f,.215f,0},mask+P{.68f,-.391f,0},.171f,.229f,dentin,6,X);
    m.line(mask+P{.462f,.279f,0},mask+P{.697f,-.114f,0},.043f,b.signal);
    if(theme!=Theme::Salt) crowns::brow(m,b,theme);
    switch(theme) {
        case Theme::Brine: crowns::drownedBell(m,p,b); break;
        case Theme::Glass: crowns::mirrorSaint(m,p,b); break;
        case Theme::Graveyard: crowns::shipbreaker(m,p,b); break;
        default: choirHalo(m,p,b,shrine,up); break;
    }
    for (float s:{-1.f,1.f}) {
        const P z=Z*s;
        const auto temple=mask+z*.351f;
        m.pod(temple+P{.074f,.12f,0},temple+P{.389f,-.267f,0},.198f,.13f,raw,6);
        // A buried pair of eyes underneath a heavy, uneven brow. One
        // side has a nest of smaller lenses, the other has torn sutures.
        P socket=mask+P{.291f,.146f,s*.464f};
        P tear=mask+P{.643f,.064f,s*.113f};
        P forward=unit(X+Y*.46f+z*.561f);
        P eye=mix(socket,tear,.542f)+forward*.047f;
        P axis=unit(tear-socket);
        m.pod(socket-axis*.083f,tear+axis*.055f,.172f,.136f,pitch,7,forward);
        m.pod(socket+Y*.102f-axis*.123f,tear+Y*.116f,.129f,.12f,s<0?lacquer:dentin,7,forward);
        m.pod(socket+Y*.183f-axis*(.103f-.069f*s),tear+Y*.156f,.159f,.119f,s<0?dentin:chitin,6,forward);
        m.pod(eye-axis*.201f+forward*.082f,eye+axis*.159f+forward*.084f,.071f,.061f,b.signal,7,forward);
        m.pod(eye+forward*.154f-Y*.069f,eye+forward*.142f+Y*.071f,.027f,.019f,tyre,5,forward);
        if(s>0) {
            for(int i=0;i<2;++i) {
                P bud=socket+P{.157f-.071f*i,-.109f-.011f*i,.022f+.028f*i};
                m.rod(bud-forward*.069f,bud,.053f,.031f,b.eye,5);
            }
        } else {
            P gash=socket+forward*.139f+Y*.223f;
            m.hose(gash,gash+X*.084f-Y*.043f,gash+X*.114f-Y*.149f,eye+Y*.077f,.025f,scab,4);
            m.line(gash+X*.017f-Y*.113f,gash+X*.129f-Y*.029f,.013f,steel);
        }
        const P horn=temple-X*.221f+Y*.109f;
        const P knuckle=horn+P{-.272f,.248f,s*(.298f+.139f*b.open)};
        const P tine=knuckle+P{.032f,.312f+.083f*b.open,s*.113f};
        const P tip=tine+P{.366f-.117f*s,.287f+.111f*b.open-.118f*s,-s*.178f};
        m.rod(horn,knuckle,.183f,.142f,oil,6);
        auto ring=m.section(knuckle,X*.159f,z*.157f,6);
        auto ridge=m.section(tine,X*.134f-Y*.041f,z*.119f,6);
        auto distal=m.section(mix(tine,tip,.51f)+Y*.064f,X*.073f-Y*.066f,z*.077f,6);
        m.link(ring,ridge,dentin);
        m.link(ridge,distal,chitin);
        m.tip(distal,tip,tooth);
        m.hose(knuckle+z*.119f,tine+z*.151f,tine+Y*.124f,tip-X*.087f,.024f,raw,4);
        const P relay=shrine+z*.944f+up*.627f;
        m.hose(relay,relay+z*.274f-Y*.709f,horn-X*.242f-Y*.443f,horn,.047f,tyre,6);
        m.barb(temple+X*.234f,temple+P{.304f,-.49f,.09f*s},.103f,.117f,bone);
        auto throat=temple+P{.251f,-.132f,.081f*s};
        auto bracket=b.mouth+P{-.446f,.351f,.741f*s};
        m.hose(throat,throat+P{.411f,-.492f,.039f*s},bracket+P{.339f,-.121f,-.08f*s},bracket,.046f,pitch,6);
        m.hose(throat,throat+P{.369f,-.361f,.104f*s},bracket+P{.262f,-.23f,-.021f*s},bracket,.033f,cord,5);
        // Massive exposed shield segments split wider in each new stage.
        for(int j=0;j<3;++j) {
            auto root=b.thorax+P{-.36f,.429f-.289f*j,.769f*s};
            auto end=root+P{-1.312f,.511f-.323f*j+b.open*.488f,(.624f+.348f*b.open)*s};
            auto edge=mix(root,end,.552f)+Y*.112f;
            m.wedge(root,edge+Y*.292f,end,edge-Y*.242f,.163f,j==1?chassis:armor.shell,steel);
            m.line(root+Y*.116f,edge+Y*.289f,.05f,j==0?b.signal:cord);
        }
    }
    // The return manifold has been colonised from inside. Two soft jaws
    // replaced its protective grille. Severed pipes loop over the shoulder,
    // with a narrow pulsing crack visible to someone flanking the boss.
    const auto back=b.thorax+P{-.857f,.198f,-.047f};
    const auto down=unit(P{-.846f,.54f,.044f});
    const auto crownAxis=unit(cross3(down,Z));
    const auto lip=back+down*(.663f+.027f*p.breath+.095f*b.pulse);
    throat(m,p,b,lip,down,crownAxis);
    for(float s:{-1.f,1.f}) {
        const auto z=Z*s;
        for(int i=0;i<4;++i) {
            auto base=back+z*(.297f+.067f*i)+Y*(.399f-.119f*i);
            auto clavicle=b.thorax+P{-.211f,.659f-.138f*i,s*(.816f+.085f*i)};
            auto upper=base+P{-.558f-.094f*i,.612f-.126f*i+.097f*std::sin(p.clock*2+i+s),s*.402f};
            auto outer=clavicle+P{-.372f-.064f*i,.351f-.173f*i,.52f*s};
            m.hose(base,upper,outer,clavicle,i%2?.076f:.048f,i==2?raw:i%2?pitch:steel,7);
            if(i==1) m.hose(base+Y*.103f,upper+Y*.107f,outer+z*.095f,clavicle+Y*.132f,.03f,cord,7);
        }
        // The ribs continue over the back to frame the second mouth. A
        // clubbed root gives way to an uneven, tapered and splintered lip.
        // Their tips open with the soft jaw as pressure builds for a shot.
        for(int i=0;i<3;++i) {
            const float lift=.075f*std::sin(2.9f*p.clock+s+i)+.12f*p.charge;
            const P root=b.thorax+P{-.404f,.798f-.271f*i,(.733f+.094f*i)*s};
            const P bend=back+P{-.196f,.736f-.263f*i,(.716f+.119f*i)*s};
            const P tip=lip+P{-.072f,.673f-.284f*i+lift,(.483f+.092f*i+lift*.44f+.101f*b.gape)*s};
            const auto a=m.section(root,Y*.135f,z*.151f,6);
            const auto ridge=m.section(bend,Y*.127f,z*.149f-X*.049f,6);
            const auto end=m.section(mix(bend,tip,.661f)+Y*.07f,Y*.098f,z*.074f-X*.079f,6);
            m.tip(a,root+X*.193f,dentin,true);
            m.link(a,ridge,i==2?bone:dentin);
            m.link(ridge,end,i==1?chitin:dentin);
            m.tip(end,tip,chitin);
        }
        auto inlet=back+z*.319f+Y*.268f;
        const auto lateral=back-X*.143f+z*.735f+Y*.268f;
        auto prong=back+P{-.639f,.909f,s*.93f};
        m.rod(inlet,lateral,.216f,.145f,p.parts.hide,6);
        m.barb(lateral,prong,.173f,.127f,brittle);
        m.barb(lateral+Y*.111f,prong+P{-.134f,.137f,.086f*s},.068f,.043f,steel);
        m.hose(back-z*.091f,back-X*.846f-Y*.212f,back-X*.473f-Y*.929f+z*.566f,
               b.hub+P{-.692f,.297f,s*.307f},.096f,tyre);
        m.hose(back+z*.15f,back-X*.884f-Y*.117f+z*.395f,back-X*.73f-Y*.762f+z*.419f,
               b.hub+P{-.498f,.297f,s*.172f},.051f,s>0?cord:bronze);
    }
}

void boss(Sculpt& m,const Pose& p,Theme theme) {
    const Matriarch b(p);
    const auto armor=crowns::armorFor(theme);
    lowerBody(m,p,b,armor);
    iris(m,p,b);
    crownAndMask(m,p,b,theme,armor);
    for(float s:{-1.f,1.f}) {
        fist(m,p,b,s,theme,armor);
        const auto z=Z*s;
        float phase=2.185f*p.clock+s*2.318f;
        auto anchored=b.thorax-X*.51f+z*.603f;
        // The rear tethers coil above the arena floor. The upper pair ends
        // in harpoons; the soft pair reaches down around the support feet.
        tendril(m,anchored,anchored+P{-1.273f,.913f,s*.518f},
                {-3.343f,1.267f+.385f*std::sin(phase),s*1.079f},
                {-2.636f+.27f*std::sin(phase),.54f+.188f*std::cos(phase),s*(.646f+.38f*std::cos(phase))},
                .216f,phase,b.signal,false);
        float curl=std::sin(phase*.67f+1.7f*s);
        tendril(m,anchored+Y*.3f,anchored+P{-.733f,1.876f+.347f*s,s*1.09f},
                {-1.193f+.314f*curl,3.95f+.627f*b.summon+.342f*s,s*(3.96f+.283f*curl)},
                {-.204f+.516f*std::sin(phase),2.681f+.66f*std::cos(phase)+1.611f*b.summon+.179f*s,
                 s*(2.592f+.396f*std::cos(phase)-.118f*s)},
                .249f,phase+1.713f,b.signal,true);
        // Open nerve tethers hang directly below the iris.
        auto root=b.mouth-X*.44f-Y*.457f+z*.372f;
        tendril(m,root,root+P{.201f,-.536f,s*.277f},root+P{.252f,-1.113f,-.368f*s},
                root+P{.191f+.151f*std::sin(phase),-.885f,-.304f*s},.094f,phase+2.31f,b.eye,false);
        float f=sat(p.opening);
        if(f>.013f) {
            const auto start=anchored-Y*.397f;
            tendril(m,start,mix(start,anchored+P{-.932f,.731f,1.33f*s},f),
                    mix(start,{-2.364f,.933f,2.62f*s},f),
                    mix(start,{-1.531f+.426f*std::cos(phase),.571f+.166f*std::sin(phase),s*(2.735f+.296f*std::cos(phase))},f),
                    .165f*f,phase+3.11f,b.eye,true);
        }
        f=sat(p.opening-1.f);
        if(f>.013f) {
            const auto start=anchored+Y*.117f;
            tendril(m,start,mix(start,anchored+P{-1.733f,.566f,.609f*s},f),
                    mix(start,{-2.94f,4.452f,s*1.131f},f),
                    mix(start,{-1.777f+.417f*std::sin(phase),4.093f+.383f*std::cos(phase),s*1.813f},f),
                    .194f*f,phase+1.34f,b.signal,true);
        }
    }
}

#include "storm_pack.inl"
#include "guardians.inl"
#include "tyrant_art.inl"

} // namespace

Color tyrantAura(Tyrant tyrant) {
    switch(tyrant) {
        case Tyrant::Engine: return {255,143,37,255};
        case Tyrant::Prophet: return {255,16,72,255};
        case Tyrant::Queen: return {49,185,255,255};
        case Tyrant::Mimic: return {172,61,255,255};
        default: return {255,39,26,255};
    }
}

void drawMonster(Geo& geometry,const Enemy& enemy,float timeSeconds,Theme theme,float crowdPressure,Tyrant tyrant) {
    const bool dying=enemy.action==EnemyAction::Dead;
    if(dying&&enemy.phase>=1.f) return;
    const Pose p(enemy,timeSeconds,tyrant);
    const auto start=geometry.vertices.size();
    Sculpt m{geometry,p.origin,p.fwd,p.side,.235f*ramp(.027f,.123f,enemy.hurt)};
    m.wearSeed=enemy.id;
    const bool regionalPack=enemy.kind==EnemyKind::Skater||enemy.kind==EnemyKind::Leech;
    if((enemy.kind==EnemyKind::Hound && !widowBrood(enemy)) ||
        enemy.kind==EnemyKind::Raider || enemy.kind==EnemyKind::Gunner || regionalPack) {
        const float progress=std::clamp(enemy.phase,0.f,1.f);
        const bool waiting=regionalPack&&(enemy.action==EnemyAction::Idle||enemy.action==EnemyAction::Stagger);
        const float ease=enemy.action==EnemyAction::Chase||waiting?1.f:
            enemy.action==EnemyAction::Recover?progress:
            enemy.action==EnemyAction::Windup?std::max(0.f,1.f-progress*6.f):0.f;
        m.quiet=ease*std::clamp(crowdPressure,0.f,1.f)*(1.f-m.flash*3.5f);
    }
    if(dying) {
        m.dying=true;
        m.fall.begin(enemy,p.fwd,tyrant);
        m.flash=std::max(m.flash,.123f*m.fall.pulse);
    } else if(p.entry.rise<1.f) {
        m.arrival=&p.entry;
        m.ignition=ramp(.09f,.816f,p.entry.rise);
    }
    switch(enemy.kind) {
        case EnemyKind::Hound: {
            const bool swarm=swarmHound(enemy);
            if (swarm) m.scale=packScale;
            if(widowBrood(enemy)) guardians::brood(m,p);
            else hound(m,p,swarm);
            break;
        }
        case EnemyKind::Spitter: spitter(m,p); break;
        case EnemyKind::Brute: brute(m,p); break;
        case EnemyKind::Elite: elite(m,p,enemy.affix); break;
        case EnemyKind::Boss:
            if(enemy.bossForm!=BossForm::Guardian) guardians::draw(m,p,enemy);
            else if(tyrant!=Tyrant::None) tyrantArt::draw(m,p,enemy,tyrant);
            else boss(m,p,theme);
            break;
        case EnemyKind::Warden: warden(m,p,enemy); break;
        case EnemyKind::Hexer: hexer(m,p,enemy); break;
        case EnemyKind::Raider: raider(m,p,enemy); break;
        case EnemyKind::Gunner: gunner(m,p,enemy); break;
        case EnemyKind::Drone: drone(m,p,enemy); break;
        case EnemyKind::Breaker: breaker(m,p,enemy); break;
        case EnemyKind::Skater: storm::skater(m,p,enemy); break;
        case EnemyKind::Howitzer: storm::howitzer(m,p,enemy); break;
        case EnemyKind::Leech: storm::leech(m,p,enemy); break;
        case EnemyKind::Conduit: storm::conduit(m,p,enemy); break;
    }
    // A late crown plate can outlive the support that was holding it up.
    // Keep the surviving pieces together on the ground as they cool.
    if(dying&&enemy.phase>(enemy.kind==EnemyKind::Drone?.58f:.5f)&&geometry.vertices.size()>start) {
        auto* const body=geometry.vertices.data()+start;
        const size_t count=geometry.vertices.size()-start;
        float floor=body[0].pos.y;
        for(size_t i=1;i<count&&floor>.012f;++i) floor=std::min(floor,body[i].pos.y);
        if(floor>.012f) for(size_t i=0;i<count;++i) body[i].pos.y-=floor-.01f;
    }
}

Vector3 monsterMuzzle(const Enemy& enemy,float timeSeconds,Tyrant tyrant) {
    const Pose p(enemy,timeSeconds,tyrant);
    if (enemy.kind==EnemyKind::Spitter) return p.world(spitterMouth(p));
    if (enemy.kind==EnemyKind::Boss&&enemy.bossForm==BossForm::Guardian&&tyrant!=Tyrant::None)
        return p.world(tyrantArt::muzzle(p,enemy,tyrant));
    if (enemy.kind==EnemyKind::Boss)
        return p.world(enemy.bossForm==BossForm::Guardian?Matriarch(p).nozzle:guardians::muzzle(p,enemy));
    if (enemy.kind==EnemyKind::Warden) return p.world(RiotShield(Bandit(p,enemy)).contact);
    if (enemy.kind==EnemyKind::Hexer) return p.world(PulseLauncher(Bandit(p,enemy)).nozzle);
    if (enemy.kind==EnemyKind::Gunner) return p.world(HandCannon(Bandit(p,enemy)).nozzle);
    if (enemy.kind==EnemyKind::Drone) return p.world(Sentry(p,enemy).nozzle);
    if (enemy.kind==EnemyKind::Raider) return p.world(OilKnife(p,Bandit(p,enemy)).at(.193f,.077f));
    if (enemy.kind==EnemyKind::Breaker) return p.world(Wrecker(p,enemy).drum-Y*.419f);
    if (enemy.kind==EnemyKind::Skater) return p.world(storm::Skater(p,enemy).tip);
    if (enemy.kind==EnemyKind::Howitzer) return p.world(storm::Howitzer(p,enemy).bore);
    if (enemy.kind==EnemyKind::Leech) return p.world(storm::Leech(p,enemy).tongue);
    if (enemy.kind==EnemyKind::Conduit) return p.world(storm::Conduit(p,enemy).terminal);
    return p.world(Y*(monsterHeight(enemy)*.52f));
}

float monsterHeight(const Enemy& enemy,Tyrant tyrant) {
    if(enemy.kind==EnemyKind::Boss) {
        if(enemy.bossForm!=BossForm::Guardian) return guardians::height(enemy.bossForm);
        if(tyrant!=Tyrant::None) return tyrantArt::height(tyrant);
    }
    return monsterHeight(enemy.kind)*(swarmHound(enemy)?packScale:1.f);
}

float monsterHeight(EnemyKind kind) {
    switch (kind) {
        case EnemyKind::Hound: return 1.56f;
        case EnemyKind::Spitter: return 2.47f;
        case EnemyKind::Brute: return 2.84f;
        case EnemyKind::Elite: return 3.59f;
        case EnemyKind::Boss: return 5.86f;
        case EnemyKind::Raider: return 2.18f;
        case EnemyKind::Gunner: return 2.26f;
        case EnemyKind::Drone: return 1.91f;
        case EnemyKind::Breaker: return 2.82f;
        case EnemyKind::Warden: return 2.32f;
        case EnemyKind::Hexer: return 2.35f;
        case EnemyKind::Skater: return 1.94f;
        case EnemyKind::Howitzer: return 2.68f;
        case EnemyKind::Leech: return 1.23f;
        case EnemyKind::Conduit: return 2.94f;
    }
    return 2.f;
}
} // namespace ml
