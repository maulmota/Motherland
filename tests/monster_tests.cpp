#include "crowd.inl"
#include <cstring>
#include "pilot.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <vector>

using namespace ml;
namespace {
Enemy actor{};
int samples{};
[[noreturn]] void fail(const char* expr,int line) {
    std::fprintf(stderr,"Monster check %d failed: %s (kind %d, action %d, pattern %d, stage %d, phase %.5f, stride %.5f)\n",
        line,expr,int(actor.kind),int(actor.action),actor.pattern,actor.stage,actor.phase,actor.stride);
    std::exit(1);
}
#define CHECK(condition) do { if(!(condition)) fail(#condition,__LINE__); } while(false)
float d2(Vector3 a,Vector3 b) {
    const auto d=a-b;
    return d.x*d.x+d.y*d.y+d.z*d.z;
}
bool finite(Vector3 a) { return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z); }
struct Reach {
    size_t tris=0;
    float lo=50.f,hi=-50.f,radius=0.f;
};
constexpr std::array<unsigned,enemyKindCount> triangleLimits{
    1500,1800,2300,3150,15000,1900,2300,1900,3100,2300,2300,900,1500,750,1150};
static_assert(triangleLimits.back()>0);
bool drone() { return actor.kind==EnemyKind::Drone; }
bool hoveringBoss() { return actor.kind==EnemyKind::Boss&&actor.bossForm==BossForm::Obelisk; }
bool regionalBoss(const Enemy& e) {
    return e.kind==EnemyKind::Boss&&(e.bossForm==BossForm::Whiteout||e.bossForm==BossForm::Maelstrom);
}
void contact(float low) {
    if(hoveringBoss()) {
        CHECK(low>=-.001f&&low<1.41f);
        if(actor.action==EnemyAction::Dead&&actor.phase>.51f)CHECK(low<=.052f);
    } else if(drone()) {
        CHECK(low>=-.001f&&low<1.35f);
        const bool surfacing=actor.action==EnemyAction::Idle&&actor.pattern>=0&&actor.duration>0;
        if(!surfacing&&actor.action!=EnemyAction::Dead)CHECK(low>.21f);
        if(actor.action==EnemyAction::Dead&&actor.phase>.57f)CHECK(low<=.052f);
    } else CHECK(low>=-.001f&&low<=.052f);
}
void inspect(Geo& geo,Reach& span,float clock,Theme theme=Theme::Salt) {
    geo.clear();
    drawMonster(geo,actor,clock,theme);
    ++samples;
    const bool dying=actor.action==EnemyAction::Dead;
    const bool regional=actor.kind>=EnemyKind::Skater||regionalBoss(actor);
    if(dying&&actor.phase>=1) CHECK(geo.vertices.empty());
    if(dying&&geo.vertices.empty()) {
        CHECK(actor.phase>.5f);
        return;
    }
    CHECK(!geo.vertices.empty()&&geo.vertices.size()%3==0);
    CHECK(geo.vertices.size()/3<=triangleLimits[unsigned(actor.kind)]);
    span.tris=std::max(span.tris,geo.vertices.size()/3);
    bool glow=false,litSocket=false;
    const auto socket=monsterMuzzle(actor,clock);
    float low=100,high=-100;
    for(const auto& v:geo.vertices) {
        CHECK(finite(v.pos)&&finite(v.normal));
        CHECK(std::abs(Vector3LengthSqr(v.normal)-1.f)<.005f);
        CHECK(v.color.a==255);
        CHECK(v.emission>=0&&v.emission<15);
        glow|=v.emission>1.8f;
        litSocket|=v.emission>1.8f&&d2(v.pos,socket)<1.e-7f;
        low=std::min(v.pos.y,low);
        high=std::max(v.pos.y,high);
        const float dx=v.pos.x-actor.pos.x,dz=v.pos.z-actor.pos.z;
        const float radius=std::sqrt(dx*dx+dz*dz);
        CHECK(radius<(dying?5.9f:4.3f));
        if(!dying) span.radius=std::max(span.radius,radius);
    }
    span.lo=std::min(span.lo,low);
    span.hi=std::max(span.hi,high);
    if(!dying||actor.phase<.13f) CHECK(glow);
    contact(low);
    if(actor.action==EnemyAction::Idle) CHECK(high<=monsterHeight(actor)+.05f);
    CHECK(high>=(dying?0.f:.59f)&&high<7.f);
    CHECK(finite(socket));
    if(regional&&!dying) {
        CHECK(litSocket&&high<=monsterHeight(actor)+.01f);
        if(regionalBoss(actor))CHECK(geo.vertices.size()<=8000*3);
        else CHECK(span.radius<2.3f);
    }
    CHECK(monsterHeight(actor)>0&&monsterHeight(actor)<=monsterHeight(actor.kind));
}

bool matching(Color a,Color b) {
    return a.r==b.r&&a.g==b.g&&a.b==b.b&&a.a==b.a;
}

void samePose(const Geo& a,const Geo& b) {
    CHECK(a.vertices.size()==b.vertices.size());
    for(size_t i=0;i<a.vertices.size();++i) {
        CHECK(d2(a.vertices[i].pos,b.vertices[i].pos)<1e-8f);
        CHECK(matching(a.vertices[i].color,b.vertices[i].color));
        CHECK(a.vertices[i].surface==b.vertices[i].surface);
        CHECK(std::abs(a.vertices[i].emission-b.vertices[i].emission)<.0005f);
    }
}

void handoff(EnemyAction a,EnemyAction b,Theme theme=Theme::Salt) {
    Geo one,two;
    actor.vel={};
    actor.action=a; actor.phase=1.f; drawMonster(one,actor,1.7f,theme);
    actor.action=b; actor.phase=0.f; drawMonster(two,actor,1.7f,theme);
    samePose(one,two);
}
void checkRotation(Theme theme=Theme::Salt) {
    Geo zero,rotated;
    actor.action=EnemyAction::Strike; actor.phase=.05f; actor.hurt=0;
    actor.pos={}; actor.yaw=0;
    if(regionalBoss(actor))actor.target={8,0};
    drawMonster(zero,actor,1.02f,theme);
    auto source=monsterMuzzle(actor,1.02f);
    actor.pos={63,38}; actor.yaw=1.57079633f;
    if(regionalBoss(actor))actor.target={63,46};
    drawMonster(rotated,actor,1.02f,theme);
    auto turn=[](Vector3 v) { return Vector3{63-v.z,v.y,38+v.x}; };
    CHECK(d2(turn(source),monsterMuzzle(actor,1.02f))<1e-8f);
    CHECK(zero.vertices.size()==rotated.vertices.size());
    for(size_t i=0;i<zero.vertices.size();++i)
        CHECK(d2(turn(zero.vertices[i].pos),rotated.vertices[i].pos)<1e-8f);
    // A projectile's origin must be inside a lit bore. For a slam, at
    // least one tip or cutting edge must reach the advertised impact.
    const bool ranged=actor.kind==EnemyKind::Spitter||actor.kind==EnemyKind::Gunner||
                      drone()||actor.kind==EnemyKind::Hexer||(actor.kind==EnemyKind::Boss&&actor.pattern==1);
    if(ranged) {
        float nearest=1000.f;
        for(const auto& v:zero.vertices) if(v.emission>1.f)
            nearest=std::min(nearest,d2(v.pos,source));
        CHECK(nearest<.196f*.196f);
        if(drone()||actor.kind==EnemyKind::Gunner||actor.kind==EnemyKind::Hexer) {
            CHECK(nearest<1e-7f);
            CHECK(std::abs(source.z)<.055f&&source.y>1.11f&&source.y<1.83f);
        }
    }
    if(actor.kind==EnemyKind::Brute||(actor.kind==EnemyKind::Boss&&actor.pattern==0&&!regionalBoss(actor))) {
        float nearest=1000.f;
        float center=actor.kind==EnemyKind::Brute?1.65f:2.40f;
        for(const auto& v:zero.vertices) if(v.pos.y<.095f)
            nearest=std::min(nearest,d2(v.pos,{center,0,0}));
        CHECK(nearest<.36f*.36f);
    }
    if(actor.kind==EnemyKind::Breaker||actor.kind==EnemyKind::Raider) {
        const bool slam=actor.kind==EnemyKind::Breaker;
        const auto expected=slam?Vector3{1.20f,0,0}:Vector3{1.f,.75f,0};
        float nearest=1000.f;
        for(const auto& v:zero.vertices) if(v.emission>1.f)
            nearest=std::min(nearest,d2(v.pos,source));
        CHECK(nearest<.03f*.03f);
        CHECK(d2(source,expected)<(slam?.04f*.04f:.28f*.28f));
    }
    if(actor.kind==EnemyKind::Hound) {
        float nearest=1000.f;
        for(const auto& v:zero.vertices) if(v.emission>1.f)
            nearest=std::min(nearest,d2(v.pos,{1.22f,.76f,0}));
        CHECK(nearest<.32f*.32f);
    }
}

// A planted foot should cancel world travel for the whole support interval,
// even when an artillery tripod backs away or circles its target.
void checkSupport(EnemyAction action=EnemyAction::Chase) {
    const auto saved=actor;
    actor.id=0;
    actor.action=action;
    if(action==EnemyAction::Windup)actor.phase=.79f;
    if(action==EnemyAction::Strike)actor.phase=.36f;
    actor.yaw=.734f;
    for(int direction=0;direction<4;++direction) {
        const auto heading=dir(actor.yaw+direction*1.570796327f);
        actor.vel=heading*3.f;
        actor.pos={23,29};
        actor.stride=.052f;
        Geo start,end;
        drawMonster(start,actor,2.2f);
        actor.stride+=.05f;
        actor.pos+=actor.vel*TickDt;
        drawMonster(end,actor,2.2f+TickDt);
        bool supported=false;
        for(const auto& a:start.vertices) {
            if(a.pos.y>.05f) continue;
            for(const auto& b:end.vertices) {
                if(b.pos.y<.05f && d2(a.pos,b.pos)<.000001f) {
                    supported=true;
                    break;
                }
            }
            if(supported) break;
        }
        CHECK(supported);
    }
    actor=saved;
}
void checkStride() {
    Geo pre,post;
    actor.action=EnemyAction::Chase;
    actor.vel={2.f,1.f};
    actor.stride=25.6f; drawMonster(pre,actor,2.f);
    actor.stride=0; drawMonster(post,actor,2.f);
    samePose(pre,post);
}
// Frontmost material coverage at a distant gameplay zoom. Counting vertices
// would let bright details hidden under an opaque plate pass as visible.
void checkVisibility() {
    constexpr Color signals[]{{},{92,229,252,255},{179,239,90,255},{202,128,255,255},{255,101,83,255}};
    int viewsWithSkin=0;
    constexpr int width=384;
    struct Pixel { float z=-100; const Vertex* front=nullptr; float y=0; };
    std::vector<Pixel> screen(width*width);
    const auto view=Vector3Normalize({.707107f,1.07f,.707107f});
    const auto right=Vector3Normalize(Vector3CrossProduct({0,1,0},view));
    const auto up=Vector3CrossProduct(view,right);
    auto project=[&](Vector3 p) {
        return Vector3{192+40*Vector3DotProduct(p,right),112+40*Vector3DotProduct(p,up),Vector3DotProduct(p,view)};
    };
    Geo geo;
    Enemy e=actor;
    const bool hound=e.kind==EnemyKind::Hound,boss=e.kind==EnemyKind::Boss;
    const int views=boss?24:8;
    for(int viewIndex=0;viewIndex<views;++viewIndex) {
        e.yaw=(viewIndex%8)*(PI/4);
        e.stage=viewIndex/8;
        geo.clear();
        drawMonster(geo,e,1.375f);
        std::fill(screen.begin(),screen.end(),Pixel{});
        for(size_t i=0;i<geo.vertices.size();i+=3) {
            auto* v=&geo.vertices[i];
            const auto a=project(v[0].pos),b=project(v[1].pos),c=project(v[2].pos);
            const auto u=b-a,w=c-a;
            const float det=u.x*w.y-u.y*w.x;
            if(std::abs(det)<1.e-5f) continue;
            const int x0=int(std::min({a.x,b.x,c.x})),x1=int(std::max({a.x,b.x,c.x}));
            const int y0=int(std::min({a.y,b.y,c.y})),y1=int(std::max({a.y,b.y,c.y}));
            CHECK(x0>=0&&x1<width&&y0>=0&&y1<width);
            for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
                const float dx=x+.5f-a.x,dy=y+.5f-a.y;
                const float s=(dx*w.y-dy*w.x)/det,t=(dy*u.x-dx*u.y)/det;
                if(s<0||t<0||s+t>1) continue;
                const float depth=a.z+u.z*s+w.z*t;
                auto& px=screen[y*width+x];
                if(depth>px.z) px={depth,v,v[0].pos.y*(1-s-t)+v[1].pos.y*s+v[2].pos.y*t};
            }
        }
        int crewLights=0,total=0,pale=0,flesh=0,lit=0,cloth=0,metal=0,signal=0;
        for(const auto& px:screen) if(px.front) {
            const auto& v=*px.front;
            const auto c=v.color;
            ++total;
            pale+=v.surface==float(Surface::Default)&&c.r>=175&&c.g>=134&&c.b>=100&&v.emission<.12f;
            flesh+=v.surface==float(Surface::Skin)&&c.r>=96&&c.g>=45&&c.r>c.g&&c.r>c.b;
            lit+=v.emission>.9f;
            if(px.y>1.51f&&v.emission>1.4f&&matching(c,Color{255,212,66,255}))++crewLights;
            if(e.kind==EnemyKind::Elite&&e.affix!=Affix::None)
                signal+=px.y>2.95f&&v.emission>1.f&&matching(c,signals[unsigned(e.affix)]);
            cloth+=v.surface==unsigned(Surface::Cloth);
            metal+=v.surface==unsigned(Surface::Metal);
        }
        // Allow broad variation in livery. Hounds and the boss need the
        // clearest anatomy; only the elite carries two luminous blades.
        CHECK(total>0);
        if(e.kind==EnemyKind::Elite&&e.affix!=Affix::None)CHECK(signal>40);
        viewsWithSkin+=flesh>4;
        if(e.kind>=EnemyKind::Skater||regionalBoss(e)) {
            // The vertical collector, tooth disc and mortar must all have
            // a readable signal from behind as well as at the attack end.
            CHECK(metal*100>=total*14);
            CHECK(lit>3&&lit*100<=total*21);
            if(e.kind==EnemyKind::Leech)CHECK(flesh*100>=total*5);
            continue;
        }
        if(e.kind>=EnemyKind::Raider) {
            if(e.kind!=EnemyKind::Breaker&&e.kind!=EnemyKind::Drone) {
                CHECK(cloth*100>=total*7);
                CHECK(crewLights>=8);
            }
            if(e.kind==EnemyKind::Drone) CHECK(flesh==0);
            CHECK(metal*100>=total*14);
            CHECK(lit>1&&lit*100<=total*16);
            continue;
        }
        CHECK(pale*100>=total*(hound||boss?7:3));
        CHECK(flesh*100>=total*(hound||boss?18:8));
        CHECK(lit*100<=total*(hound?4:e.kind==EnemyKind::Elite?20:10));
    }
    if(e.kind==EnemyKind::Raider||e.kind==EnemyKind::Gunner||
       e.kind==EnemyKind::Warden||e.kind==EnemyKind::Hexer) CHECK(viewsWithSkin>=2);
}
// Check the moving anatomy in local coordinates. These measurements
// allow retessellation and keep the test independent of the shader.
void checkAnatomy(const Geo& idle) {
    int curved=0;
    for(size_t i=0;i<idle.vertices.size();i+=3) {
        const auto* v=&idle.vertices[i];
        if(v->surface==float(Surface::Skin)&&
           std::max(d2(v[0].normal,v[1].normal),d2(v[1].normal,v[2].normal))>.012f) ++curved;
    }
    if(actor.kind>=EnemyKind::Skater) {
        if(actor.kind==EnemyKind::Leech) CHECK(curved>=100);
        else CHECK(curved>=20);
        return;
    }
    if(actor.kind>=EnemyKind::Raider) {
        if(actor.kind==EnemyKind::Drone) CHECK(!curved);
        else CHECK(curved>=25);
        return;
    }
    CHECK(curved>=30);
    Enemy e=actor;
    Geo pose;
    if(e.kind==EnemyKind::Elite) {
        auto spread=[](const Geo& g) {
            float radius=0;
            // Above and behind the wrists, where the mantles open.
            for(const auto& v:g.vertices) if(v.pos.x<.65f&&v.pos.y>1.9f)
                radius=std::max(radius,std::abs(v.pos.z));
            return radius;
        };
        e.pattern=0; e.action=EnemyAction::Strike; e.phase=0;
        drawMonster(pose,e,1.375f);
        CHECK(spread(idle)>1.79f);
        CHECK(spread(idle)>spread(pose)+.49f);
    }
    if(e.kind!=EnemyKind::Boss) return;
    CHECK(curved>800);
    e.pattern=1;
    for(int stage=0;stage<3;++stage) {
        e.stage=stage;
        float narrow=9,wide=0;
        for(int i=0;i<=20;++i) {
            pose.clear();
            float clock=i*.099f;
            drawMonster(pose,e,clock);
            float left=9,right=-9;
            for(const auto& v:pose.vertices) {
                const auto p=v.pos;
                if(p.x>=-1.05f||std::abs(p.z)>.49f||p.y<2.31f||p.y>4.12f||v.emission<1.5f) continue;
                left=std::min(left,p.z); right=std::max(right,p.z);
            }
            // Track the width of the rear slit, independent of the
            // head's translation, breathing and tentacle movement.
            CHECK(right-left>.16f&&right-left<.42f);
            narrow=std::min(narrow,right-left);
            wide=std::max(wide,right-left);
        }
        CHECK(wide-narrow>.059f);
        e.action=EnemyAction::Strike; e.phase=0;
        pose.clear();
        drawMonster(pose,e,1.375f);
        auto bore=monsterMuzzle(e,1.375f);
        float minimum=9;
        int charged=0;
        for(const auto& v:pose.vertices) {
            float offset=d2(v.pos,bore);
            minimum=std::min(minimum,offset);
            if(offset<.19f&&v.emission>2&&v.color.g>v.color.r) ++charged;
        }
        CHECK(minimum<1.e-7f);
        CHECK(charged>=24);
        e.action=EnemyAction::Idle;
    }
}
void checkFinish() {
    const auto saved=actor;
    actor.action=EnemyAction::Idle;
    actor.pos={}; actor.yaw=0; actor.hurt=0;
    actor.id=7;
    checkVisibility();
    Geo baseline,sample;
    drawMonster(baseline,actor,1.375f);
    drawMonster(sample,actor,1.375f);
    samePose(baseline,sample);
    checkAnatomy(baseline);
    sample.clear();
    actor.hurt=.13f;
    drawMonster(sample,actor,1.375f);
    CHECK(baseline.vertices.size()==sample.vertices.size());
    bool metal=false,skin=false;
    for(size_t i=0;i<sample.vertices.size();++i) {
        const auto& v=sample.vertices[i];
        const auto& old=baseline.vertices[i];
        metal|=v.surface==float(Surface::Metal);
        skin|=v.surface==float(Surface::Skin);
        // Hit particles do most of the work. Preserve the armour underneath.
        CHECK(v.emission-old.emission>=0 && v.emission-old.emission<.09f);
        CHECK(int(v.color.r)-old.color.r<=61);
        CHECK(int(v.color.g)-old.color.g<=61);
        CHECK(int(v.color.b)-old.color.b<=61);
    }
    const bool artificial=drone();
    CHECK(metal&&skin==!artificial);
    bool varied=false;
    actor.hurt=0;
    for(std::uint32_t id=8;id<16;++id) {
        actor.id=id;
        sample.clear();
        drawMonster(sample,actor,1.375f);
        varied|=sample.vertices.size()!=baseline.vertices.size();
        for(size_t i=0;i<std::min(sample.vertices.size(),baseline.vertices.size());++i)
            varied|=!matching(sample.vertices[i].color,baseline.vertices[i].color);
        checkStride();
        actor.action=EnemyAction::Idle;
        actor.vel={};
    }
    if(actor.kind!=EnemyKind::Boss) CHECK(varied);
    actor=saved;
}

// Sample the same emergence and breakup from independent network snapshots.
// A complete 50 ms interval at 20 Hz must still contain a readable body.
void checkLifecycle(Theme theme=Theme::Salt) {
    const Enemy saved=actor;
    actor.action=EnemyAction::Idle;
    actor.phase=0; actor.hurt=0; actor.pattern=0; actor.vel={};
    actor.pos={45,36}; actor.yaw=0;
    actor.duration=0;
    Geo ready,frame;
    drawMonster(ready,actor,2.f,theme);
    const size_t limit=actor.kind==EnemyKind::Hound&&actor.radius==.39f?960:triangleLimits[unsigned(actor.kind)];
    const auto pose=[&](float phase) {
        actor.phase=phase;
        frame.clear();
        drawMonster(frame,actor,2.f,theme);
        CHECK(frame.vertices.size()<=3*limit);
        float high=0,low=100;
        for(const auto& v:frame.vertices) {
            CHECK(finite(v.pos)&&finite(v.normal));
            CHECK(std::abs(Vector3LengthSqr(v.normal)-1.f)<.005f);
            low=std::min(low,v.pos.y); high=std::max(high,v.pos.y);
        }
        if(!frame.vertices.empty()) contact(low);
        return high;
    };
    actor.pattern=-1;
    actor.duration=.36f;
    const float standing=pose(0.f);
    CHECK(standing>.5f);
    samePose(frame,ready); // Opening formation, and untimed art inspection.
    actor.pattern=0;
    CHECK(pose(0)==0);
    const float reaching=pose(.36f);
    CHECK(reaching>0&&reaching<standing);
    CHECK(pose(.75f)>standing*.68f);
    pose(1);
    samePose(frame,ready);
    if(actor.kind==EnemyKind::Hound) {
        actor.duration=.87f; // Even the last rank surfaces before a fast cast.
        CHECK(pose(.28f/actor.duration)>standing*.71f);
        CHECK(frame.vertices.size()>ready.vertices.size()*.92f);
    }

    actor.action=EnemyAction::Dead;
    actor.duration=.38f;
    actor.target=actor.pos;
    CHECK(pose(0)>.98f*standing);
    CHECK(frame.vertices.size()==ready.vertices.size());
    float rim=0;
    for(size_t i=0;i<frame.vertices.size();++i)
        rim=std::max(rim,frame.vertices[i].emission-ready.vertices[i].emission);
    CHECK(rim>.3f);
    const auto center=[&](float seconds,float side) {
        actor.target=actor.pos+Vec2{0,side*3.f};
        const float y=pose(seconds/actor.duration);
        CHECK(y>standing*(seconds<.1f?.87f:.48f));
        float sum=0;
        for(const auto& v:frame.vertices) sum+=v.pos.z-actor.pos.z;
        return sum/frame.vertices.size();
    };
    const float early=center(.05f,-1)-center(.05f,1);
    const float later=center(.18f,-1)-center(.18f,1);
    CHECK(early>.075f&&later>early+.17f);
    Geo copy;
    drawMonster(copy,actor,2.f,theme);
    samePose(frame,copy);
    CHECK(pose(.67f)<standing*.53f);
    CHECK(frame.vertices.size()<ready.vertices.size());
    pose(1);
    CHECK(frame.vertices.empty());
    actor=saved;
}

// Exercise the actual mesh at each action boundary. A new crown can
// cross the iris, clip the floor or exceed the budget after a stage change.
void checkCrowns() {
    const Enemy saved=actor;
    actor={}; actor.kind=EnemyKind::Boss; actor.id=1305;
    actor.hp=actor.maxHp=600;
    Geo geo,original;
    geo.reserve(45000);
    drawMonster(original,actor,1.375f);
    drawMonster(geo,actor,1.375f,Theme::Salt);
    samePose(original,geo);
    for(Theme theme:{Theme::Brine,Theme::Glass,Theme::Graveyard}) {
        Reach span{};
        for(int stage=0;stage<3;++stage) {
            actor.stage=stage;
            for(int attack=0;attack<4;++attack) {
                actor.pattern=attack;
                actor.duration=0;
                for(auto action:{EnemyAction::Idle,EnemyAction::Windup,EnemyAction::Strike,
                                 EnemyAction::Recover,EnemyAction::Stagger,EnemyAction::Dead}) {
                    actor.action=action;
                    for(int t=0;t<=6;++t) {
                        actor.phase=t/6.f;
                        actor.yaw=.72f*t;
                        inspect(geo,span,.21f*t+.33f*stage,theme);
                    }
                }
                handoff(EnemyAction::Windup,EnemyAction::Strike,theme);
                handoff(EnemyAction::Strike,EnemyAction::Recover,theme);
                handoff(EnemyAction::Recover,EnemyAction::Idle,theme);
                checkRotation(theme);
            }
        }
        checkLifecycle(theme);
        actor.action=EnemyAction::Idle; actor.phase=0; actor.pos={}; actor.yaw=0;
        geo.clear();
        drawMonster(geo,actor,1.375f,theme);
        // Find the tank gauges, heliostat facets or furnace grating
        // above the shoulders, independent of lower-body paint.
        const Color glow=theme==Theme::Brine?Color{36,238,214,255}:
                         theme==Theme::Glass?Color{189,114,255,255}:Color{255,107,19,255};
        int channels=0;
        for(const auto& v:geo.vertices) {
            if(v.pos.y>3.5f&&matching(v.color,glow)&&v.emission>1.f)++channels;
        }
        CHECK(channels>30);
        std::printf("%s crown up to %zu tris, y %.3f m, radius %.3f m\n",
                    themeName(theme),span.tris,span.hi,span.radius);
    }
    actor=saved;
}

// Commands may complete in any order. A sliced mesh, including its boss
// range, must still match a serial build byte for byte after each reuse.
void checkCrowd() {
    std::array<crowd::Batch,4> batch;
    std::array<Enemy,MaxEnemies> actors{};
    Geo reference;
    for(int frame=0;frame<9;++frame) {
        const int jobs=2+frame%3;
        const int n=frame==8?MaxEnemies:22+frame*7;
        const int boss=(frame%jobs)*n/jobs;
        const float time=.13f*frame;
        const auto theme=themeFor(24017u+frame);
        for(int i=0;i<n;++i) {
            auto& e=actors[i];
            e={};
            e.kind=EnemyKind((i+frame)%enemyKindCount);
            if(e.kind==EnemyKind::Boss)e.kind=EnemyKind::Raider;
            if(i==boss){e.kind=EnemyKind::Boss;e.bossForm=BossForm(frame%bossFormCount);}
            e.action=i==boss?EnemyAction::Windup:EnemyAction((i+frame)%7);
            e.id=113u+unsigned(i);
            e.pos={.6f*i,.25f*frame};
            e.yaw=.31f*i;
            e.stride=.13f*i;
            e.phase=.1f*frame;
            e.hp=e.maxHp=100.f;
        }
        const std::span<const Enemy> list(actors.data(),n);
        reference.clear();
        const auto selected=actors[n-1].id;
        const float density=frame*.125f;
        const auto crown=crowd::append(reference,list,time,theme,density,selected);
        CHECK(crown.count>0);
        for(int j=0;j<jobs;++j) {
            const int begin=j*n/jobs,end=(j+1)*n/jobs;
            batch[j].start(list.subspan(begin,end-begin),time,theme,density,selected);
        }
        actors.fill({}); // A worker may only read its own input snapshot.
        int offset=0,found=0;
        for(int j=0;j<jobs;++j) {
            batch[j].wait();
            const auto& part=batch[j];
            const auto& v=part.mesh.vertices;
            CHECK(!v.empty()&&offset+v.size()<=reference.vertices.size());
            CHECK(std::memcmp(v.data(),reference.vertices.data()+offset,v.size()*sizeof(Vertex))==0);
            if(part.boss.count) {
                CHECK(crown.first==offset+part.boss.first&&crown.count==part.boss.count);
                ++found;
            }
            offset+=int(v.size());
        }
        CHECK(found==1&&offset==int(reference.vertices.size()));
    }
    // Five metres from centre to each vertical edge. Keep actors whose
    // projected shadows, mirrors, or overhead strikes can enter the view.
    Camera3D cam{};
    cam.fovy=10.f;
    const crowd::View view(cam,1,{1,0,0},{0,.8f,-.6f},{.8f,.6f,0});
    Enemy e{}; e.kind=EnemyKind::Warden;
    e.pos={9.f,0.f};
    CHECK(view.visible(e));
    for(float sign:{-1.f,1.f}) {
        e.pos={0.f,sign*12.f};
        CHECK(view.visible(e));
        e.pos={sign*15.f,0.f};
        CHECK(!view.visible(e));
    }
    e.kind=EnemyKind::Boss;
    CHECK(view.visible(e));
}

// Check the readable front profile at rest and during pursuit. The eye line
// and jaw must survive the crowd tint. Long shoulder streamers belong to
// the hero, so no raider should carry a scarf or a pale band across the brow.
void checkRaiderProfiles() {
    const Enemy saved=actor;
    actor={}; actor.kind=EnemyKind::Raider; actor.pattern=-1;
    actor.hp=actor.maxHp=70;
    Geo g;
    for(unsigned id=1;id<=64;++id) {
        actor.id=id;
        actor.stride=.123f*id;
        for(bool running:{false,true}) {
            actor.action=running?EnemyAction::Chase:EnemyAction::Idle;
            actor.vel=dir(0)*(running?3.f:0.f);
            g.clear();
            drawMonster(g,actor,2.52f,Theme::Salt,running?1.f:0.f);
            CHECK(g.vertices.size()<=3*triangleLimits[unsigned(actor.kind)]);
            bool skin=false,jaw=false,eyes=false;
            for(const auto& v:g.vertices) {
                const auto p=v.pos;
                if(p.y<1.48f)continue;
                if(Surface(v.surface)==Surface::Cloth) {
                    CHECK(p.x>-.47f);
                    CHECK(p.y<1.69f || v.color.g<166 || v.color.b<123);
                }
                skin|=Surface(v.surface)==Surface::Skin && p.y>1.62f;
                jaw|=Surface(v.surface)==Surface::Metal && std::abs(p.z)<.12f &&
                     p.x>.43f && v.color.r<80 && v.color.g<90;
                eyes|=v.emission>1.95f && p.x>.33f && p.y>1.55f;
            }
            CHECK(skin && jaw && eyes);
        }
    }
    actor=saved;
}

// Fill the complete authority roster with humanoids. Check each submesh as
// well as the combined pass so a cheap outfit cannot hide a runaway variant.
void checkCrew() {
    const Enemy saved=actor;
    constexpr EnemyKind kinds[]{EnemyKind::Raider,EnemyKind::Gunner,EnemyKind::Warden,EnemyKind::Hexer};
    std::array<size_t,4> initial{};
    std::array<bool,4> varied{};
    Geo crowd;
    crowd.reserve(MaxEnemies*3u*2050u);
    for(int i=0;i<MaxEnemies;++i) {
        const int role=i%4;
        actor={}; actor.kind=kinds[role]; actor.id=161u+unsigned(i);
        actor.hp=actor.maxHp=58; actor.pos={4.f*float(i%16),4.f*float(i/16)};
        actor.yaw=.65f*i; actor.action=EnemyAction::Chase;
        actor.vel=dir(actor.yaw)*3.f; actor.stride=.15f*i;
        const auto start=crowd.vertices.size();
        drawMonster(crowd,actor,2.851f);
        const auto count=crowd.vertices.size()-start;
        CHECK(count>0&&count<=3*triangleLimits[unsigned(actor.kind)]);
        if(i<4) initial[role]=count;
        else if(initial[role]!=count)varied[role]=true;
        float low=10;
        for(size_t j=start;j<crowd.vertices.size();++j) {
            const auto& v=crowd.vertices[j];
            CHECK(finite(v.pos)&&finite(v.normal));
            low=std::min(low,v.pos.y);
        }
        contact(low);
    }
    for(bool variant:varied)CHECK(variant);
    CHECK(crowd.vertices.size()<=MaxEnemies*3u*2050u);
    std::printf("%d bandits in one pass, %zu tris\n",MaxEnemies,crowd.vertices.size()/3);
    actor=saved;
}

// All four units must survive yaw, collapse and both styles of charge.
// Compare their geometry with the plain halo so paint alone cannot pass.
void checkAffixes() {
    const auto saved=actor;
    actor={}; actor.kind=EnemyKind::Elite; actor.id=162; actor.hp=actor.maxHp=130;
    Reach span;
    Geo plain,rig;
    drawMonster(plain,actor,1.375f);
    for(Affix affix:{Affix::Snare,Affix::Siphon,Affix::Static,Affix::Rupture}) {
        actor.affix=affix;
        actor.action=EnemyAction::Idle;actor.phase=0;actor.pos={};actor.yaw=0;
        rig.clear();
        drawMonster(rig,actor,1.375f);
        CHECK(rig.vertices.size()>plain.vertices.size()+180);
        checkVisibility();
        for(int pattern=0;pattern<2;++pattern) {
            actor.pattern=pattern;
            for(auto action:{EnemyAction::Idle,EnemyAction::Windup,EnemyAction::Strike,
                             EnemyAction::Recover,EnemyAction::Stagger,EnemyAction::Dead}) {
                actor.action=action;
                for(int i=0;i<=8;++i) {
                    actor.phase=i/8.f;
                    actor.yaw=.55f*i;
                    inspect(rig,span,.23f*i+.12f*pattern);
                }
            }
            handoff(EnemyAction::Windup,EnemyAction::Strike);
            handoff(EnemyAction::Strike,EnemyAction::Recover);
            handoff(EnemyAction::Recover,EnemyAction::Idle);
            checkRotation();
        }
        checkLifecycle();
    }
    std::printf("Equipped elite up to %zu tris, height %.3f m\n",span.tris,span.hi);
    actor=saved;
}

// Sample both sides of the live frame. A weapon that looks correct only
// at release can still visibly leave its effect floating during recoil.
void checkOutlawMotion() {
    const Enemy saved=actor;
    actor.pos={}; actor.yaw=0; actor.hurt=0; actor.vel={}; actor.duration=0;
    Geo g;
    auto socket=[&](EnemyAction action,float t) {
        actor.action=action; actor.phase=t;
        const auto point=monsterMuzzle(actor,2.35f);
        g.clear();
        drawMonster(g,actor,2.35f);
        float separation=1000;
        for(const auto& v:g.vertices)
            if(v.emission>.9f)separation=std::min(separation,d2(v.pos,point));
        CHECK(separation<.026f*.026f);
        return point;
    };
    for(auto phase:{EnemyAction::Windup,EnemyAction::Strike,EnemyAction::Recover}) {
        for(int i=0;i<=28;++i) {
            const auto point=socket(phase,i/28.f);
            if(actor.kind==EnemyKind::Breaker&&phase==EnemyAction::Recover)
                CHECK(point.y>=0&&point.y<.44f); // Reel low without swinging overhead again.
        }
    }
    const auto wind=socket(EnemyAction::Windup,.68f);
    const auto impact=socket(EnemyAction::Strike,0);
    const auto kick=socket(EnemyAction::Strike,.26f);
    const auto finish=socket(EnemyAction::Strike,1);
    switch(actor.kind) {
    case EnemyKind::Raider:
        CHECK(wind.z>.46f&&finish.z<-.37f);
        CHECK(wind.y>impact.y+.61f);
        break;
    case EnemyKind::Warden:
        CHECK(impact.x>wind.x+.85f&&finish.x<impact.x-.17f);
        CHECK(d2(impact,{1.55f,1.13f,0})<.1f*.1f);
        // The shield must visually expose the chest when ordinary blows
        // get through. The impact socket follows the plate off-centre.
        CHECK(socket(EnemyAction::Recover,.53f).z<-.59f);
        CHECK(socket(EnemyAction::Stagger,.32f).z<-.59f);
        break;
    case EnemyKind::Hexer:
        CHECK(wind.y>impact.y+.069f);
        CHECK(impact.x>kick.x+.18f&&kick.y>impact.y+.121f);
        CHECK(d2(impact,finish)<1e-6f);
        break;
    case EnemyKind::Gunner:
        CHECK(impact.x>kick.x+.13f&&kick.y>impact.y+.045f);
        CHECK(d2(impact,finish)<1e-6f);
        break;
    case EnemyKind::Drone: {
        CHECK(wind.y>impact.y+.09f&&impact.x>kick.x+.071f);
        // A flying machine descends over multiple frames. A grounded
        // fragment correction must never teleport it from flight to floor.
        actor.action=EnemyAction::Dead;
        float previous=0;
        for(int i=0;i<=21;++i) {
            actor.phase=i/32.f;
            g.clear(); drawMonster(g,actor,2.35f);
            float low=100;
            for(auto& v:g.vertices)low=std::min(low,v.pos.y);
            if(i==0)CHECK(low>.42f);
            if(i)CHECK(previous-low<.169f);
            previous=low;
        }
        CHECK(previous<.05f);
        break;
    }
    case EnemyKind::Breaker:
        CHECK(wind.y>2.49f&&wind.x<-.58f&&impact.y<.013f);
        CHECK(kick.y>impact.y+.083f);
        break;
    default: CHECK(false);
    }
    actor=saved;
}

void checkRegionalMotion() {
    const Enemy saved=actor;
    actor.pos=actor.vel={}; actor.yaw=0; actor.hurt=actor.duration=0;
    auto sample=[](EnemyAction action,float phase) {
        actor.action=action; actor.phase=phase;
        return monsterMuzzle(actor,2.35f);
    };
    const auto wind=sample(EnemyAction::Windup,.68f);
    const auto hit=sample(EnemyAction::Strike,0);
    const auto follow=sample(EnemyAction::Strike,1);
    const auto launch=sample(EnemyAction::Windup,.18f);
    const auto kick=sample(EnemyAction::Windup,.24f);
    switch(actor.kind) {
        case EnemyKind::Skater:
            CHECK(std::abs(wind.z)>1.f&&wind.z*follow.z<0);
            CHECK(std::abs(hit.x-.95f)<.065f&&std::abs(hit.z)<.035f);
            CHECK(hit.y>.55f&&hit.y<.98f);
            break;
        case EnemyKind::Howitzer: {
            CHECK(launch.y-kick.y>.28f&&kick.x<launch.x-.1f);
            const float second=.18f+.55f/1.35f;
            const auto secondLaunch=sample(EnemyAction::Windup,second);
            CHECK(secondLaunch.y-sample(EnemyAction::Windup,second+.059f).y>.28f);
            break;
        }
        case EnemyKind::Leech:
            CHECK(wind.y>hit.y+.18f&&wind.x<hit.x-.37f);
            CHECK(std::abs(hit.x-1.05f)<.02f&&std::abs(hit.z)<.02f);
            CHECK(follow.x<hit.x-.091f);
            checkSupport(EnemyAction::Windup);
            checkSupport(EnemyAction::Strike);
            break;
        case EnemyKind::Conduit:
            CHECK(launch.y>kick.y+.087f);
            CHECK(wind.y-hit.y>.67f&&hit.x>wind.x+.353f);
            break;
        default: CHECK(false);
    }
    actor=saved;
}

void checkRegionalCrowd() {
    const auto saved=actor;
    Geo crowd;
    crowd.reserve(maxLiveWave*3u*1100u);
    for(auto theme:{Theme::Frost,Theme::Rain}) {
        const bool snow=theme==Theme::Frost;
        crowd.clear();
        for(int i=0;i<maxLiveWave;++i) {
            actor={}; actor.id=143u+i; actor.hp=actor.maxHp=56;
            actor.kind=snow?(i%2?EnemyKind::Skater:EnemyKind::Howitzer):
                            (i%2?EnemyKind::Leech:EnemyKind::Conduit);
            actor.pos={3.f*(i%12),3.f*(i/12)};
            actor.action=i%3?EnemyAction::Chase:EnemyAction::Windup;
            actor.phase=(i%11)*.1f; actor.yaw=.47f*i; actor.stride=.173f*i;
            actor.vel=dir(actor.yaw)*3.5f;
            const auto start=crowd.vertices.size();
            drawMonster(crowd,actor,3.17f,theme,1.f);
            CHECK(crowd.vertices.size()>start);
            CHECK(crowd.vertices.size()-start<=3*triangleLimits[unsigned(actor.kind)]);
            float floor=10;
            for(size_t j=start;j<crowd.vertices.size();++j) {
                const auto& v=crowd.vertices[j];
                CHECK(finite(v.pos)&&finite(v.normal));
                floor=std::min(floor,v.pos.y);
            }
            contact(floor);
        }
        CHECK(crowd.vertices.size()<=maxLiveWave*3u*1100u);
        std::printf("%d %s enemies in one pass, %zu tris\n",
                    maxLiveWave,themeName(theme),crowd.vertices.size()/3);
    }
    actor=saved;
}

void checkRegionalBosses() {
    const auto saved=actor;
    Geo geo,previous;
    for(auto theme:{Theme::Frost,Theme::Rain}) {
        const bool snow=theme==Theme::Frost;
        const auto seed=snow?24021u:24022u;
        CHECK(themeFor(seed)==theme);
        actor={}; actor.kind=EnemyKind::Boss; actor.bossForm=districtBoss(seed,1);
        CHECK(actor.bossForm==(snow?BossForm::Whiteout:BossForm::Maelstrom));
        actor.id=1305; actor.radius=1.72f; actor.hp=actor.maxHp=600;
        checkVisibility();
        checkLifecycle(theme);
        checkStride();
        if(!snow)checkSupport();
        else {
            // The return run moves over the wheels. The bottom cleats
            // on both sides must stay put as the drill advances.
            actor.action=EnemyAction::Chase;
            actor.vel={2,0}; actor.pos={}; actor.yaw=0; actor.stride=.13f;
            previous.clear(); drawMonster(previous,actor,1.7f,theme);
            actor.stride+=.03f; actor.pos.x+=.03f;
            geo.clear(); drawMonster(geo,actor,1.715f,theme);
            CHECK(previous.vertices.size()==geo.vertices.size());
            unsigned planted=0;
            for(size_t i=0;i<geo.vertices.size();++i) {
                const auto at=geo.vertices[i].pos;
                if(at.y<.043f&&std::abs(at.z)>.84f&&d2(at,previous.vertices[i].pos)<1.e-7f)
                    planted|=at.z>0?1u:2u;
            }
            CHECK(planted==3);
        }
        Reach reach{};
        size_t last=0;
        for(int stage=0;stage<3;++stage) {
            actor.stage=stage;
            for(int pattern=0;pattern<4;++pattern) {
                actor.pattern=pattern;
                for(int action=0;action<=int(EnemyAction::Dead);++action) {
                    actor.action=EnemyAction(action);
                    for(int j=0;j<=8;++j) {
                        actor.phase=j/8.f;
                        actor.pos={24.5f,73.125f}; actor.yaw=.47f*j+.73f*stage;
                        actor.target=actor.pos+dir(actor.yaw)*(2.f+j);
                        actor.vel=dir(actor.yaw+1.26f)*2.6f; actor.stride=.727f*j;
                        actor.hurt=j%3?0.f:.13f;
                        inspect(geo,reach,.253f*j+.113f*stage,theme);
                    }
                }
                handoff(EnemyAction::Idle,EnemyAction::Windup,theme);
                handoff(EnemyAction::Windup,EnemyAction::Strike,theme);
                handoff(EnemyAction::Strike,EnemyAction::Recover,theme);
                handoff(EnemyAction::Recover,EnemyAction::Idle,theme);
                checkRotation(theme);
            }
            actor.pos=actor.vel={}; actor.yaw=actor.phase=actor.hurt=0;
            actor.action=EnemyAction::Idle;
            previous.clear();
            drawMonster(previous,actor,1.37f,theme);
            CHECK(previous.vertices.size()>last);
            last=previous.vertices.size();
            if(stage<2) {
                ++actor.stage;
                actor.action=EnemyAction::Stagger;
                geo.clear(); drawMonster(geo,actor,1.37f,theme);
                samePose(previous,geo);
            }
        }
        // Check the paired actuators independently of the centre lamp.
        actor.stage=2; actor.target={8,0};
        auto strike=[&](int pattern,float t) {
            actor.pattern=pattern; actor.phase=t; actor.action=EnemyAction::Strike;
            inspect(geo,reach,2.14f,theme);
            return monsterMuzzle(actor,2.14f);
        };
        auto lit=[&](Vector3 at) {
            return std::any_of(geo.vertices.begin(),geo.vertices.end(),[at](const Vertex& v) {
                return v.emission>1.8f&&d2(v.pos,at)<1.e-6f;
            });
        };
        if(snow) {
            CHECK(std::abs(strike(0,0).x-3.f)<.01f);
            CHECK(strike(2,0).y<.053f);
            strike(3,0);
            for(float sign:{-1.f,1.f}) CHECK(lit({1.817f,.909f,sign*2.95f}));
            // The delayed bridge collapse drives both side hammers down.
            strike(3,.70f/.80f);
            for(float sign:{-1.f,1.f}) CHECK(std::any_of(geo.vertices.begin(),geo.vertices.end(),
                [sign](const Vertex& v){return v.pos.y<.121f&&sign*v.pos.z>2.91f;}));
        } else {
            strike(0,0);
            for(float sign:{-1.f,1.f}) CHECK(lit({2.547f,.441f,sign*.686f}));
            strike(0,.60f/.75f);
            for(float sign:{-1.f,1.f}) CHECK(lit({.715f,1.062f,sign*2.471f}));
            // Follow the two long gates above the rotating blades. The
            // first beam goes across the mark, then along the attack axis.
            auto gateSpan=[&](float phase) {
                strike(1,phase);
                Vec2 span{};
                for(const auto& v:geo.vertices) {
                    if(v.pos.y<3.74f||v.emission<1.9f||v.color.g<=v.color.r)continue;
                    span.x=std::max(span.x,std::abs(v.pos.x));
                    span.z=std::max(span.z,std::abs(v.pos.z));
                }
                return span;
            };
            const auto first=gateSpan(0),next=gateSpan(.65f/.80f);
            CHECK(first.z>2.f&&first.x<first.z-.42f);
            CHECK(next.x>2.f&&next.z<next.x-.42f);
            strike(3,0);
            for(float sign:{-1.f,1.f}) CHECK(lit({0,1.583f,sign*1.5f}));
            const auto quiet=strike(2,.5f);
            CHECK(strike(2,.55f/.65f).x>quiet.x+.17f);
        }
        std::printf("%s up to %zu tris, y %.3f m, radius %.3f m\n",
                    bossName(theme,actor.bossForm),reach.tris,reach.hi,reach.radius);
    }
    actor=saved;
}

unsigned liveRun(unsigned players,std::uint32_t seed) {
    auto map=generateMap(seed);
    Sim sim(map);
    sim.setRoster(std::uint8_t((1u<<players)-1u));
    const State& state=sim.state;
    Geo geo;
    geo.reserve(160000);
    std::array<Input,MaxPlayers> inputs{};
    std::size_t peakTris=0;
    float minFloor=99.f,maxFloor=0.f;
    int poses=0,peakCount=0,deaths=0,entries=0;
    unsigned phases=0,seen=0;
    for(int frame=0;frame<12000&&state.phase!=RunPhase::Victory&&state.phase!=RunPhase::Defeat;++frame) {
        for(unsigned k=0;k<players;++k) inputs[k]=autopilot(state,map,int(k));
        sim.step(inputs);
        geo.clear();
        int active=0;
        for(int i=0;i<state.enemyCount;++i) {
            actor=state.enemies[i];
            seen|=1u<<unsigned(actor.kind);
            const auto start=geo.vertices.size();
            drawMonster(geo,actor,state.tick*TickDt,themeFor(state.seed));
            const bool dying=actor.action==EnemyAction::Dead;
            const bool arriving=actor.action==EnemyAction::Idle&&actor.duration>0&&actor.pattern>=0;
            deaths+=dying;
            entries+=arriving;
            if(start==geo.vertices.size()) {
                CHECK((dying&&actor.phase>.5f)||(arriving&&actor.phase<.42f));
                continue;
            }
            if(actor.kind==EnemyKind::Boss) {
                CHECK(actor.stage>=0&&actor.stage<3);
                phases|=1u<<actor.stage;
            }
            if(!dying) { ++active; ++poses; }
            const size_t limit=actor.kind==EnemyKind::Hound&&actor.radius==.39f?960:triangleLimits[unsigned(actor.kind)];
            if(geo.vertices.size()-start>3*limit) std::fprintf(stderr,"Mesh has %zu triangles at %u\n",(geo.vertices.size()-start)/3,state.tick);
            CHECK(geo.vertices.size()-start<=3*limit);
            float minimum=100;
            for(size_t j=start;j<geo.vertices.size();++j) {
                const auto& v=geo.vertices[j];
                CHECK(finite(v.pos));
                minimum=std::min(minimum,v.pos.y);
            }
            contact(minimum);
            if(drone()||hoveringBoss())continue;
            minFloor=std::min(minFloor,minimum);
            maxFloor=std::max(maxFloor,minimum);
        }
        peakTris=std::max(peakTris,geo.vertices.size()/3);
        peakCount=std::max(peakCount,active);
    }
    CHECK(state.phase==RunPhase::Victory);
    CHECK(phases==7u);
    CHECK(entries>100&&deaths>100);
    std::printf("%d spawn and %d death samples\n",entries,deaths);
    std::printf("Seed %u, %u player%s, %u ticks, %d poses, peak %d enemies and %zu tris, floor %.4f..%.4f m\n",
                seed,players,players==1?"":"s",state.tick,poses,peakCount,peakTris,minFloor,maxFloor);
    return seen;
}
}
int main(int argc,char** argv) {
    constexpr std::array<const char*,enemyKindCount> names{"hound","spitter","brute","elite","boss",
        "raider","gunner","drone","breaker","warden","hexer","skater","howitzer","leech","conduit"};
    static_assert(names.back()!=nullptr);
    Geo geo; geo.reserve(45000);
    for(int k=0;k<int(names.size());++k) {
        Reach span{};
        actor={}; actor.kind=EnemyKind(k); actor.id=1001u+unsigned(k*76);
        actor.hp=actor.maxHp=100;
        size_t priorStage=0;
        for(int stage=0;stage<(k==4?3:1);++stage) {
            actor.stage=stage;
            for(int attack=0;attack<(k==4?4:k==3?2:1);++attack) {
                actor.pattern=attack;
                for(int a=0;a<=int(EnemyAction::Dead);++a) {
                    actor.action=EnemyAction(a);
                    for(int t=0;t<=20;++t) {
                        actor.phase=t/20.f;
                        actor.pos={28.56f,82.6f};
                        actor.yaw=.314f*t+stage*.81f;
                        actor.stride=t*1.0883f;
                        actor.hurt=t%13?.0f:.13f;
                        actor.vel={3.7f*std::cos(actor.yaw*3),3.7f*std::sin(actor.yaw*3)};
                        inspect(geo,span,.08f*t+.57f*attack);
                    }
                }
                handoff(EnemyAction::Windup,EnemyAction::Strike);
                handoff(EnemyAction::Strike,EnemyAction::Recover);
                handoff(EnemyAction::Recover,EnemyAction::Idle);
                checkRotation();
                checkStride();
                if(!drone())checkSupport();
            }
            CHECK(span.tris>priorStage);
            priorStage=span.tris;
        }
        checkFinish();
        checkLifecycle();
        if(actor.kind>=EnemyKind::Raider&&actor.kind<=EnemyKind::Hexer) checkOutlawMotion();
        if(actor.kind>=EnemyKind::Skater)checkRegionalMotion();
        std::printf("%s up to %zu tris, extent y %.3f..%.3f m, radius %.3f m\n",names[k],span.tris,span.lo,span.hi,span.radius);
    }
    checkCrowns();
    checkRegionalBosses();
    checkRegionalCrowd();
    checkAffixes();
    checkRaiderProfiles();
    checkCrew();
    checkCrowd();
    actor={}; actor.kind=EnemyKind::Hound; actor.id=11;
    actor.radius=.39f; actor.hp=actor.maxHp=22.f;
    Reach pack{};
    for(int action=0;action<6;++action) {
        actor.action=EnemyAction(action);
        for(int i=0;i<=20;++i) {
            actor.stride=25.6f*i/20.f;
            actor.vel={-4.36f,3.27f};
            actor.phase=i/20.f;
            inspect(geo,pack,i/60.f);
        }
    }
    CHECK(pack.tris<=960);
    CHECK(pack.hi<1.27f);
    checkRotation();
    checkStride();
    checkSupport();
    checkFinish();
    checkLifecycle();
    CHECK(std::abs(monsterHeight(actor)/monsterHeight(EnemyKind::Hound)-.8125f)<.0001f);
    std::printf("swarm up to %zu tris, extent y %.3f..%.3f m, radius %.3f m\n",pack.tris,pack.lo,pack.hi,pack.radius);
    // The Widow and its brood advance on planted legs during Windup.
    actor.bossForm=BossForm::Widow;
    actor.pattern=0;
    Reach brood{};
    for(auto action:{EnemyAction::Idle,EnemyAction::Chase,EnemyAction::Windup,
                     EnemyAction::Strike,EnemyAction::Recover,EnemyAction::Dead}) {
        actor.action=action;
        for(int i=0;i<=12;++i) {
            actor.phase=i/12.f;
            actor.stride=i*1.411f;
            inspect(geo,brood,i/60.f);
        }
    }
    CHECK(brood.tris<pack.tris&&brood.hi<1.27f);
    checkSupport();
    checkSupport(EnemyAction::Windup);
    checkStride();
    checkLifecycle();
    actor.kind=EnemyKind::Boss;
    actor.radius=1.72f;
    checkSupport(EnemyAction::Windup);
    if(argc>1) {
        CHECK(argc==2&&std::string_view(argv[1])=="--runs");
        // Include the regional packs on Rime Array and Floodline.
        for(unsigned players:{1u,4u}) {
            unsigned seen=0;
            for(std::uint32_t seed=24017;seed<24017+themeCount;++seed)seen|=liveRun(players,seed);
            CHECK(seen==(1u<<names.size())-1u);
        }
    }
    std::printf("Monster tests passed for %d poses.\n",samples);
}
