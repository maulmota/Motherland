#include "fx.hpp"
#include "hero.hpp"
#include "monsters.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

namespace {
using namespace ml;

[[noreturn]] void failed(const char* expression, int line) {
    std::fprintf(stderr,"fx_tests.cpp line %d failed: %s\n",line,expression);
    std::exit(1);
}
#define REQUIRE(e) do { if (!(e)) failed(#e,__LINE__); } while(false)

bool finite(Vector3 p) { return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z); }
bool same(Vector3 a,Vector3 b) { return Vector3DistanceSqr(a,b)<1e-9f; }
bool same(Color a,Color b) { return a.r==b.r&&a.g==b.g&&a.b==b.b&&a.a==b.a; }

struct Image {
    Geo opaque,glow,smoke;
    std::vector<Light> lights;
    void draw(const Fx& fx,Vector3 direction={-1,-1.28f,-1}) {
        opaque.clear(); glow.clear(); smoke.clear(); lights.clear();
        fx.draw(opaque,glow,lights,direction,&smoke);
        REQUIRE(fx.kick()>=0.f && fx.kick()<=1.f);
        for (const Geo* g: {&opaque,&glow,&smoke}) {
            REQUIRE(g->vertices.size()%3==0);
            for (const Vertex& v:g->vertices) {
                REQUIRE(finite(v.pos) && finite(v.normal));
                REQUIRE(std::abs(Vector3LengthSqr(v.normal)-1.f)<.0004f);
                REQUIRE(v.emission>=0.f && std::isfinite(v.emission));
                if (g!=&opaque) {
                    REQUIRE(v.surface==float(Surface::Unlit));
                    REQUIRE(v.emission>0.f);
                }
            }
        }
        for (const Light& l:lights) {
            REQUIRE(finite(l.pos) && std::isfinite(l.radius) && std::isfinite(l.intensity));
            REQUIRE(l.radius>0.f && l.intensity>0.f);
        }
    }
    std::size_t triangles() const {
        return (opaque.vertices.size()+glow.vertices.size()+smoke.vertices.size())/3;
    }
    bool contains(Vector3 target, float tolerance=.001f) const {
        for (const Vertex& v:glow.vertices) {
            if (Vector3DistanceSqr(v.pos,target)<tolerance*tolerance) return true;
        }
        return false;
    }
    void compare(const Image& other) const {
        const auto equal=[](const Geo& a,const Geo& b) {
            REQUIRE(a.vertices.size()==b.vertices.size());
            for (std::size_t i=0;i<a.vertices.size();++i) {
                const Vertex& x=a.vertices[i]; const Vertex& y=b.vertices[i];
                REQUIRE(same(x.pos,y.pos)&&same(x.normal,y.normal)&&same(x.color,y.color));
                REQUIRE(x.emission==y.emission&&x.surface==y.surface);
            }
        };
        equal(opaque,other.opaque); equal(glow,other.glow); equal(smoke,other.smoke);
        compareLights(other);
    }
    void compareLights(const Image& other) const {
        REQUIRE(lights.size()==other.lights.size());
        for (std::size_t i=0;i<lights.size();++i) {
            auto& a=lights[i];auto& b=other.lights[i];
            REQUIRE(same(a.pos,b.pos)&&same(a.color,b.color));
            REQUIRE(a.radius==b.radius&&a.intensity==b.intensity);
        }
    }
};

void trails() {
    // Late join, 20 Hz snapshots and 60 Hz local simulation must all include
    // both the CURRENT cutting edge and the subframe swept volume.
    std::size_t peak{};
    for (int element=0;element<3;++element) for (int combo=0;combo<3;++combo) {
        for (bool alternate:{false,true}) for (int stride: {1,3,60}) {
            Fx fx;
            State s{};
            auto& p=s.players[0];
            p.active=true; p.alternate=alternate; p.pos={47,51}; p.yaw=.813f;
            p.combo=combo; p.action=Action::Attack; p.element=Element(element);
            p.duration=combo==0?.4f:combo==1?.42f:.56f;
            if (stride==3) p.reach+=.9f;
            Image image;
            const int end=combo==2?19:12;
            for (int i=0;i<end;i+=stride) {
                s.tick=unsigned(i);
                p.phase=float(i)*TickDt/p.duration;
                fx.update(s,i==0?0.f:float(stride)*TickDt);
            }
            s.tick=unsigned(end);
            p.phase=float(end)*TickDt/p.duration;
            fx.update(s,float((end-1)%stride+1)*TickDt);
            image.draw(fx);
            REQUIRE(image.triangles()>410 && image.triangles()<4100);
            REQUIRE(!image.lights.empty());
            REQUIRE(fx.kick()==0.f);
            peak=std::max(peak,image.triangles());
            const auto live=heroBlade(p,float(s.tick)*TickDt);
            REQUIRE(image.contains(live.tip));
            const float earlier=combo==2?.46f:.37f;
            const auto old=heroBlade(p,earlier*p.duration,earlier);
            REQUIRE(image.contains(old.tip,.26f));
            Image second;
            second.draw(fx);
            image.compare(second);
            p.action=Action::Idle;
            s.tick+=120;
            fx.update(s,2.f);
            image.draw(fx);
            REQUIRE(image.triangles()<24);
        }
    }
    std::printf("18 cuts across three snapshot cadences, peak %zu triangles\n",peak);
}

// A primary-only cue on a whiff. The same pose must still identify the
// caster, measure the same reach and produce the same light on the floor.
void leechEdge() {
    for (auto diver:{Diver::Vesper,Diver::Sable,Diver::Rook}) {
        for (auto action:{Action::Attack,Action::Dash,Action::Cast}) {
            for (auto element:{Element::Arc,Element::Fire,Element::Corruption}) {
                State s{};
                auto& p=s.players[0];
                p.active=true; p.diver=diver; p.pos={47,49}; p.yaw=.41f;
                p.action=action; p.phase=.5f; p.duration=.4f; p.element=element;
                s.tick=12;
                const auto draw=[&](bool alternate) {
                    Fx fx;
                    p.alternate=alternate;
                    p.tune=alternate ? 3 : 0; // Keep mobility and ultimate stock.
                    fx.update(s,0.f);
                    REQUIRE(fx.kick()==0.f);
                    Image image;
                    image.draw(fx);
                    return image;
                };
                const Image stock=draw(false), leech=draw(true);
                if (diver!=Diver::Vesper || action!=Action::Attack) {
                    stock.compare(leech);
                    continue;
                }

                stock.compareLights(leech);
                REQUIRE(leech.triangles()<stock.triangles());
                // The second barb doubles back to about 1.5 m inside
                // the swept edge. Allow for the fire lift and violet sway.
                const float phase=.162f+(.587f-.162f)*14.f/48.f;
                const auto cut=heroBlade(p,phase*p.duration,phase);
                const auto axis=Vector3Normalize(Vector3Subtract(cut.tip,cut.base));
                const auto barb=Vector3Subtract(cut.tip,Vector3Scale(axis,1.52f));
                REQUIRE(leech.contains(barb,.19f));
                REQUIRE(!stock.contains(barb,.19f));
            }
        }
    }
}

float floorRadius(Vector3 p,Vec2 origin) {
    return std::hypot(p.x-origin.x,p.z-origin.z);
}

void railFire() {
    std::size_t peak{};
    for (Element circuit:{Element::Arc,Element::Fire,Element::Corruption}) {
        std::size_t previous{};
        for (int tier=0;tier<=5;++tier) {
            State s{};
            s.tick=113;
            auto& p=s.players[2];
            p.active=true; p.diver=Diver::Sable; p.element=circuit;
            p.pos={47,51}; p.yaw=-.43f; p.reach=diverReach(p.diver);
            p.action=tier>=2 ? Action::Cast : Action::Attack;
            p.combo=tier==1 ? 2 : 0;
            p.phase=tier>=2 ? diverCastPhase(p.diver) : tier==1 ? .30f : .20f;
            Fx fx;
            Image image, repeat;
            fx.update(s,0,2);
            image.draw(fx);
            // No release event means no beam, casing or sword trail.
            REQUIRE(image.triangles()<24 && image.opaque.vertices.empty());
            const auto gun=heroBlade(p,float(s.tick)*TickDt);
            const auto end=p.pos+dir(p.yaw)*9.81f;
            s.events[s.eventCount++]={EventKind::Rail,circuit,p.pos,end,float(tier),2,0};
            fx.update(s,0,2);
            image.draw(fx);
            REQUIRE(image.contains(gun.tip));
            const Vector3 terminal{end.x,gun.tip.y+(.96f-gun.tip.y)*.58f,end.z};
            REQUIRE(image.contains(terminal));
            REQUIRE(image.lights.size()>=4 && fx.kick()>0.f);
            REQUIRE(std::any_of(image.lights.begin(),image.lights.end(),[&](const Light& l) {
                return floorRadius(l.pos,end)<2.f && l.intensity>.1f;
            }));
            const Vector3 forward=Vector3Normalize(gun.tip-gun.base);
            const Vector3 port=gun.base+Vector3CrossProduct(forward,gun.edge)*.106f+
                               gun.edge*.023f+forward*.103f;
            REQUIRE(std::any_of(image.opaque.vertices.begin(),image.opaque.vertices.end(),
                [&](const Vertex& v) { return Vector3DistanceSqr(port,v.pos)<.12f*.12f; }));
            REQUIRE(image.triangles()>previous);
            previous=image.triangles();
            peak=std::max(peak,previous);
            fx.update(s,0,2);
            repeat.draw(fx);
            image.compare(repeat);
            fx.reset(); fx.update(s,0,2); repeat.draw(fx); image.compare(repeat);

            // A piercing trace stays fixed after recoil and strafing.
            p.pos.z+=1.6f; p.yaw+=.4f;
            s.eventCount=0; ++s.tick; fx.update(s,.061f,2); repeat.draw(fx);
            REQUIRE(repeat.contains(gun.tip) && repeat.contains(terminal));
            REQUIRE(std::none_of(repeat.lights.begin(),repeat.lights.end(),
                [&](const Light& l) { return same(l.pos,gun.tip); }));
            // The core strip moves away from the release socket. The sparks
            // on an ejected casing can still travel across the old muzzle.
            auto bore=[&](const Image& shot){
                return std::any_of(shot.glow.vertices.begin(),shot.glow.vertices.end(),
                    [&](const Vertex& v) { return v.emission==4.95f && v.color.a>94 &&
                                                 Vector3DistanceSqr(v.pos,gun.tip)<1.6f*1.6f; });
            };
            REQUIRE(bore(image));
            s.tick+=5;fx.update(s,.081f,2);repeat.draw(fx);
            REQUIRE(!bore(repeat));
            p.active=false; s.tick+=120; fx.update(s,2.f,2); repeat.draw(fx);
            REQUIRE(!repeat.triangles() && repeat.lights.empty());
        }
    }
    // A wall at the firing actor must not kick a full beam back across them.
    State s{};
    auto& p=s.players[0]; p.active=true; p.diver=Diver::Sable;
    p.action=Action::Attack; p.phase=.25f; p.pos={17,42};
    s.events[s.eventCount++]={EventKind::Rail,Element::Arc,p.pos,p.pos,5.f,0,0};
    Fx fx; fx.update(s,0);
    Image blocked; blocked.draw(fx);
    REQUIRE(blocked.lights.size()==2 && fx.kick()>0.f);
    REQUIRE(blocked.triangles()<300);
    REQUIRE(peak<2400);
    std::printf("All rail tiers, casing port, muzzle, replay and blocked shot verified, peak %zu triangles\n",peak);
}

void scatterFire() {
    State s{};
    auto& p=s.players[0];
    p.active=true; p.diver=Diver::Sable; p.alternate=true;
    p.action=Action::Attack; p.phase=.25f; p.pos={17,42}; p.yaw=.5f;
    p.reach=diverReach(p.diver);
    for (int count:{1,2,3}) {
        s.eventCount=0;
        for (int i=0;i<count;++i) {
            const auto end=p.pos+dir(p.yaw+(i==0?-.21f:i==1?.21f:0.f))*7.f;
            s.events[s.eventCount++]={EventKind::Rail,Element::Arc,p.pos,end,1.f,0,0};
        }
        Fx fx;
        Image image;
        fx.update(s,0.f); image.draw(fx);
        const Vector3 muzzle=heroBlade(p,0.f).tip;
        // Ignore the carbine's much dimmer, continuous charge light.
        REQUIRE(std::count_if(image.lights.begin(),image.lights.end(),
            [&](const Light& l){return l.intensity>1.f && same(l.pos,muzzle);})==1);
        for (int i=0;i<count;++i) {
            const auto end=s.events[i].to;
            REQUIRE(image.contains({end.x,muzzle.y+(.96f-muzzle.y)*.58f,end.z}));
        }
        // After the beams fade only the cell remains, regardless of how
        // many pellets arrived in the snapshot.
        s.eventCount=0; fx.update(s,.34f); image.draw(fx);
        REQUIRE(image.opaque.vertices.size()==6*4*3);
    }
}

void pistonHammer() {
    std::size_t peak{};
    for (Element circuit:{Element::Arc,Element::Fire,Element::Corruption}) {
        for (int tier=-1;tier<=4;++tier) {
            const bool power=tier>0, slam=tier>=0;
            State s{};
            auto& p=s.players[1];
            p.active=true; p.diver=Diver::Rook; p.element=circuit;
            p.pos={43,54}; p.yaw=.418f; p.reach=diverReach(p.diver);
            p.action=power ? Action::Cast : Action::Attack;
            p.combo=tier==0 ? 1 : 0;
            p.duration=power ? diverCastTime(p.diver) : diverAttackTime(p.diver,p.combo);
            p.phase=power ? diverCastPhase(p.diver) : slam ? .47f : .536f;
            s.tick=110;
            const auto end=p.pos+dir(p.yaw)*2.05f;
            const float radius=power ? 3.55f+float(tier-1)*.65f : 2.8f;
            const auto blade=heroBlade(p,float(s.tick)*TickDt);
            Fx fx;
            Image image,repeat;
            fx.update(s,0,1); image.draw(fx);
            REQUIRE(image.contains(blade.tip));
            const float sample=slam?.367f:.41f;
            const auto old=heroBlade(p,float(s.tick)*TickDt-(p.phase-sample)*p.duration,sample);
            REQUIRE(image.contains(old.tip,.22f));
            REQUIRE(image.triangles()>320 && fx.kick()==0.f);
            if (!slam) continue;
            s.events[s.eventCount++]={EventKind::Quake,circuit,p.pos,end,radius,1,unsigned(tier)};
            fx.update(s,0,1); image.draw(fx);
            REQUIRE(fx.kick()>.4f && image.contains({end.x,.123f,end.z}));
            fx.reset(); fx.update(s,0,1); repeat.draw(fx); image.compare(repeat);
            s.eventCount=0;
            p.active=false; // The host may remove the owner before the debris returns.
            ++s.tick; fx.update(s,.204f,1); image.draw(fx);
            REQUIRE(!image.smoke.vertices.empty());
            REQUIRE(std::any_of(image.opaque.vertices.begin(),image.opaque.vertices.end(),
                [](const Vertex& v){return v.surface==int(Surface::Asphalt) && v.pos.y>.27f;}));
            REQUIRE(std::any_of(image.glow.vertices.begin(),image.glow.vertices.end(),
                [&](const Vertex& v){return v.pos.y<.23f && floorRadius(v.pos,end)>radius*.64f;}));
            peak=std::max(peak,image.triangles());
            s.tick+=120; fx.update(s,2.f,1); image.draw(fx);
            REQUIRE(!image.triangles() && image.lights.empty());
        }
    }
    REQUIRE(peak<6000);
    std::printf("Piston face, elemental slams, raised street and pressure verified, peak %zu triangles\n",peak);
}

void ruptureContrast() {
    State s{};
    auto& p=s.players[0];
    p.active=true; p.diver=Diver::Rook; p.pos={31.f,45.f}; p.yaw=-.91f;
    p.action=Action::Dash; p.phase=.14f; p.vel=dir(p.yaw)*13.f;
    p.duration=diverDashTime(p.diver);
    const Vec2 center=p.pos+Vec2{.86f,.82f};
    s.events[s.eventCount++]={EventKind::Quake,Element::Arc,p.pos,center,5.5f,0,4};
    Fx local,baseline;
    local.update(s,0,0);
    baseline.update(s,0,1); // An empty observer seat has no suit to protect.
    s.eventCount=0;
    ++s.tick;
    local.update(s,.17f,0);
    baseline.update(s,.17f,1);
    const auto rig=heroSkeleton(p,.17f);
    const Vector3 view=Vector3Normalize({-1,-1.07f,-1});
    const Vector3 chest=(rig.shoulder[0]+rig.shoulder[1])*.5f;
    Image a,b;
    a.draw(local,view); b.draw(baseline,view);
    const auto emission=[&](const Image& image,bool nearSuit) {
        float total=0.f;
        for (const Vertex& v:image.glow.vertices) {
            const auto d=v.pos-chest;
            const float offset=Vector3LengthSqr(d-view*Vector3DotProduct(view,d));
            if (nearSuit ? offset<.53f*.53f : offset>3.f*3.f)
                total+=v.emission*float(v.color.a)/255.f;
        }
        return total;
    };
    REQUIRE(emission(b,true)>10.f);
    REQUIRE(emission(a,true)<.33f*emission(b,true));
    REQUIRE(emission(b,false)>100.f);
    REQUIRE(emission(a,false)>.99f*emission(b,false));
    std::printf("Quake contrast follows the torso while preserving the outer wave\n");
}

void weaponParty() {
    State s{};
    constexpr Vec2 center{31.f,44.f};
    for (int i=0;i<MaxPlayers;++i) {
        const bool gun=i%2==0;
        auto& p=s.players[i];
        p.active=true; p.diver=gun ? Diver::Sable : Diver::Rook;
        p.yaw=1.5708f*float(i); p.pos=center+dir(p.yaw)*.74f;
        p.action=Action::Cast; p.element=Element(i%3);
        p.phase=diverCastPhase(p.diver); p.reach=diverReach(p.diver);
        s.events[s.eventCount++]={gun ? EventKind::Rail : EventKind::Quake,p.element,
                                  p.pos,p.pos+dir(p.yaw)*(gun?12.f:2.05f),gun?5.f:5.5f,i,gun?0U:4U};
    }
    // A whole pack can die on the same tick. Every actual release still reads.
    while (s.eventCount<MaxEvents) {
        const auto id=unsigned(s.eventCount);
        s.events[s.eventCount++]={EventKind::Kill,Element::Arc,center,center,12.f,1,id};
    }
    Fx fx;
    Image image;
    fx.update(s,0,3); image.draw(fx);
    for (int i=0;i<MaxPlayers;++i) {
        const auto end=s.events[i].to;
        REQUIRE(std::any_of(image.lights.begin(),image.lights.end(),
            [&](const Light& light){return floorRadius(light.pos,end)<1.5f;}));
    }
    REQUIRE(image.triangles()<60000);
    s={}; s.tick=131; fx.update(s,2.f); image.draw(fx);
    REQUIRE(!image.triangles() && image.lights.empty());
    std::printf("Mixed-party discharges survived simultaneous burst overflow\n");
}

void hazards() {
    Fx fx;
    State s{};
    Image image;
    s.hazardCount=1;
    Hazard& h=s.hazards[0];
    h.id=84; h.pos={22,31}; h.radius=3.2f; h.to={28,31}; h.vel={8.7f,0};
    for (HazardKind kind:{HazardKind::Slam,HazardKind::Beam,HazardKind::Bolt,HazardKind::Shockwave,
                          HazardKind::Fire,HazardKind::Corruption,HazardKind::Pool}) {
        h.kind=kind;
        h.hostile=kind!=HazardKind::Fire && kind!=HazardKind::Corruption;
        for (float phase:{0.f,.38f,.93f,1.f}) {
            h.phase=phase;
            ++s.tick;
            fx.update(s,TickDt);
            image.draw(fx);
            REQUIRE(image.triangles()>12);
            if (kind==HazardKind::Fire) {
                REQUIRE(image.lights.size()>=5 && image.lights.size()<=8);
                REQUIRE(image.triangles()<6000);
                REQUIRE(!image.opaque.vertices.empty());
                REQUIRE(std::any_of(image.glow.vertices.begin(),image.glow.vertices.end(),
                    [](const Vertex& v) {return v.pos.y>.51f && v.color.a>0 && v.color.a<180;}));
            }
            if (kind==HazardKind::Fire || kind==HazardKind::Corruption) {
                REQUIRE(image.smoke.vertices.size()>100);
                Geo opaque,glow;
                std::vector<Light> lights;
                fx.draw(opaque,glow,lights,{-1,-1.28f,-1});
                REQUIRE(glow.vertices.size()==image.glow.vertices.size());
            }
            if (kind==HazardKind::Slam) {
                float furthest=0.f;
                for (const Vertex& v:image.glow.vertices)
                    furthest=std::max(furthest,floorRadius(v.pos,h.pos));
                REQUIRE(std::abs(furthest-h.radius)<.045f);
            }
            if (kind==HazardKind::Beam) {
                REQUIRE(image.contains({h.pos.x-h.radius,.123f,h.pos.z},.045f));
                REQUIRE(image.contains({h.to.x+h.radius,.123f,h.to.z},.045f));
            }
            if (kind==HazardKind::Shockwave && phase>.37f) {
                const float edge=phase*h.radius;
                REQUIRE(image.contains({h.pos.x+edge+.42f,.123f,h.pos.z},.005f));
                REQUIRE(image.contains({h.pos.x+edge-.42f,.123f,h.pos.z},.005f));
            }
            if (kind==HazardKind::Bolt)
                REQUIRE(std::any_of(image.lights.begin(),image.lights.end(),[&](const Light& l) {
                    return floorRadius(l.pos,h.pos)<.001f;
                }));
            // Degenerate, top-down and collinear view directions should remain finite.
            image.draw(fx,{0,0,0});
            image.draw(fx,{0,-1,0});
            image.draw(fx,{1,0,0});
        }
    }
    s.hazardCount=0;
    s.enemyCount=1;
    Enemy& boss=s.enemies[0];
    boss.kind=EnemyKind::Boss; boss.action=EnemyAction::Windup; boss.pos={31,29};
    boss.pattern=1; boss.target={37,29}; boss.phase=.72f;
    std::size_t last{};
    for (int stage=0;stage<3;++stage) {
        boss.stage=stage; ++s.tick; fx.update(s,TickDt); image.draw(fx);
        REQUIRE(image.triangles()>last); last=image.triangles();
        REQUIRE(image.contains(monsterMuzzle(boss,float(s.tick)*TickDt),.01f));
    }
    std::puts("Hazard radii, beam caps, shock annulus, muzzle and boss fan verified");
}

void outlawWeapons() {
    Image view,repeat;
    for (EnemyKind kind:{EnemyKind::Raider,EnemyKind::Gunner,EnemyKind::Drone,EnemyKind::Breaker}) {
        State s{};
        s.tick=227; s.seed=24017; s.enemyCount=2;
        auto& e=s.enemies[1];
        e.kind=kind; e.id=536800533u; e.action=EnemyAction::Windup;
        e.pos={11,29}; e.yaw=.71f; e.phase=.83f; e.duration=.85f;
        e.target=e.pos+dir(e.yaw)*8.5f; e.hp=e.maxHp=57.f; e.radius=.53f;
        const bool gunner=kind==EnemyKind::Gunner, drone=kind==EnemyKind::Drone;
        Fx fx;
        fx.update(s,0.f); view.draw(fx);
        const auto socket=monsterMuzzle(e,float(s.tick)*TickDt);
        REQUIRE(view.contains(socket));
        if (gunner || drone) {
            REQUIRE(view.lights.size()==1 && same(view.lights[0].pos,socket));
            if (gunner) for (int i=-1;i<=1;++i) {
                const Vec2 end=e.pos+dir(e.yaw+float(i)*PI/15.f)*8.5f;
                REQUIRE(view.contains({end.x,.123f,end.z},.031f));
            }
            // Only the hazard may paint the drone's incoming beam.
            if (drone) for (const Vertex& v:view.glow.vertices)
                REQUIRE(Vector3Distance(v.pos,socket)<.82f);
        } else REQUIRE(view.lights.empty() && view.triangles()<=18);
        ++s.tick;
        e.action=EnemyAction::Strike; e.phase=0;
        const Vector3 muzzle=monsterMuzzle(e,float(s.tick)*TickDt);
        s.events[s.eventCount++]={EventKind::EnemyAttack,drone?Element::Arc:Element::Fire,
                                  e.pos,e.target,0.f,-1,e.id};
        fx.update(s,TickDt); view.draw(fx);
        REQUIRE(view.contains(muzzle));
        REQUIRE(fx.kick()==0.f && !view.lights.empty());
        REQUIRE(same(view.lights[0].pos,{muzzle.x,std::max(.32f,muzzle.y),muzzle.z}));
        REQUIRE(view.lights[0].color.r>view.lights[0].color.g);
        if (drone) REQUIRE(view.contains({e.target.x,.64f,e.target.z}));
        fx.update(s,0.f); repeat.draw(fx); view.compare(repeat);
        s.enemyCount=0; s.eventCount=0;
        ++s.tick; fx.update(s,.051f); view.draw(fx);
        REQUIRE(view.contains(muzzle)); // No array index retained after release.
        fx.update(s,1.f); view.draw(fx);
        REQUIRE(!view.triangles() && view.lights.empty());
    }
    State s{};
    s.hazardCount=1;
    s.hazards[0]={44,HazardKind::Pool,Element::Arc,{45,35},{45,35},{},2.1f,.36f,1.65f,false};
    Fx trap;
    trap.update(s,0.f); view.draw(trap);
    REQUIRE(view.lights.size()==1 && view.lights.front().color.b>view.lights.front().color.r);
    REQUIRE(!view.opaque.vertices.empty() && view.triangles()<600);
    Geo rims;
    drawDangerRims(rims,s);
    REQUIRE(rims.vertices.empty());
    std::puts("Gunner fan, drone beam, blade, drum and friendly tripwires verified");
}

void imminentRims() {
    Geo g;
    State s{};
    s.hazardCount=1;
    auto& h=s.hazards[0];h.hostile=true;h.kind=HazardKind::Slam;h.radius=2.7f;h.duration=1.f;
    int start=drawDangerRims(g,s);
    REQUIRE(start==int(g.vertices.size())); // paint stays on the ground
    g.clear();h.phase=.4f;start=drawDangerRims(g,s);
    REQUIRE(start>0 && start<int(g.vertices.size()));
    for(int i=start;i<int(g.vertices.size());++i){
        const auto& v=g.vertices[i];
        REQUIRE(std::hypot(v.pos.x,v.pos.z)>h.radius-.12f);
    }
    g.clear();h.hostile=false;start=drawDangerRims(g,s);
    REQUIRE(!start && g.vertices.empty());
    g.clear();h.hostile=true;h.kind=HazardKind::Shockwave;
    start=drawDangerRims(g,s);
    REQUIRE(!start && !g.vertices.empty());
}

void warningRims() {
    State s{};
    s.hazardCount=1;
    auto& h=s.hazards[0];
    h.pos={24,17}; h.to={28,20}; h.radius=2.45f;
    Geo rims;
    for (HazardKind k:{HazardKind::Beam,HazardKind::Slam,HazardKind::Bolt,HazardKind::Shockwave,
                       HazardKind::Pool,HazardKind::Corruption,HazardKind::Fire}) {
        h.kind=k;
        h.hostile=true;
        h.radius=k==HazardKind::Shockwave ? 12.2f : k==HazardKind::Bolt ? .23f : 2.45f;
        float start=0.f;
        for (float phase:{0.f,.028f,.09f,.6f,.96f,1.f}) {
            h.phase=phase;
            rims.clear();
            drawDangerRims(rims,s);
            if (k==HazardKind::Corruption || k==HazardKind::Fire) {
                REQUIRE(rims.vertices.empty());
                continue;
            }
            bool pale=false,orange=false,outer=false,inner=false,key=false;
            bool fill=false,thread=false,contrast=false;
            float lo=h.radius,hi=0.f;
            const float r=k==HazardKind::Shockwave ? h.radius*phase+.42f : h.radius;
            for (const auto& v:rims.vertices) {
                REQUIRE(finite(v.pos) && finite(v.normal));
                REQUIRE(v.surface==float(Surface::Unlit) && v.emission>0.f);
                Vec2 nearest=h.pos;
                if (k==HazardKind::Beam) {
                    const Vec2 offset{v.pos.x-h.pos.x,v.pos.z-h.pos.z};
                    const float t=std::clamp((offset.x*4.f+offset.z*3.f)/25.f,0.f,1.f);
                    nearest+=Vec2{4.f,3.f}*t;
                }
                const float d=floorRadius(v.pos,nearest);
                if (k==HazardKind::Slam && v.color.a<100) {
                    REQUIRE(d<r && v.color.a>0 && v.color.r>v.color.g);
                    fill|=d<.001f;
                    continue;
                }
                const bool dark=v.color.r<80 && v.color.a>240;
                if (k==HazardKind::Slam && d<r-.115f) {
                    // The clock starts inside the fixed edge and shrinks to zero.
                    lo=std::min(lo,d); hi=std::max(hi,d);
                    contrast|=dark;
                    thread|=v.color.g>=160 && v.color.a>=210;
                    continue;
                }
                if (dark) {
                    REQUIRE(k==HazardKind::Slam || k==HazardKind::Shockwave);
                    key=true;
                } else {
                    REQUIRE(v.emission>1.f && v.color.a>=210);
                    REQUIRE(v.color.r>v.color.g && v.color.g>v.color.b);
                    pale|=v.color.g>=180; orange|=v.color.g<112;
                }
                outer|=std::abs(d-r)<.001f;
                const bool inOuter=d<=r+.001f && d>=r-.115f;
                const bool inInner=k==HazardKind::Shockwave && d>=r-.841f && d<=r-.725f;
                REQUIRE(inOuter || inInner);
                inner|=std::abs(d-(r-.84f))<.001f;
            }
            REQUIRE(outer && pale && orange);
            REQUIRE(key==(k==HazardKind::Slam || k==HazardKind::Shockwave));
            REQUIRE(fill==(k==HazardKind::Slam));
            if (k==HazardKind::Slam && phase<1.f) {
                REQUIRE(thread && contrast);
                const float radius=.5f*(lo+hi);
                if (phase==0.f) start=radius;
                REQUIRE(std::abs(radius-start*(1.f-phase))<.001f);
            } else REQUIRE(!thread && !contrast);
            if (k==HazardKind::Shockwave && r>.84f) REQUIRE(inner);
        }
        h.hostile=false;
        rims.clear(); drawDangerRims(rims,s);
        REQUIRE(rims.vertices.empty());
    }
    h.kind=HazardKind::Beam; h.hostile=true; h.to=h.pos;
    drawDangerRims(rims,s);
    REQUIRE(!rims.vertices.empty());
    s.hazardCount=0;
    rims.clear(); drawDangerRims(rims,s);
    REQUIRE(rims.vertices.empty());
    std::puts("Hostile rims, slam clocks, faint fills, lane caps and both annulus edges verified");
}

void stackedWarnings() {
    State s{}; s.tick=90; s.seed=24017;
    const Vec2 center{22,31};
    const Hazard slam{1,HazardKind::Slam,Element::Corruption,center,center,{},2.f,.81f,.46f,true};
    s.hazards.fill(slam); s.hazardCount=1;
    for (int i=0;i<MaxHazards;++i) s.hazards[i].id=unsigned(i+1);
    Image solo,stack,base,glow;
    const int cut=drawDangerRims(solo.glow,s);
    Fx fx; fx.update(s,0.f); base.draw(fx);
    // An exact stack should present the same single footprint, whether
    // the rest of a full packet is reordered or the IDs have gaps.
    s.hazardCount=MaxHazards;
    REQUIRE(drawDangerRims(stack.glow,s)==cut);
    solo.compare(stack);
    fx.update(s,0.f); glow.draw(fx); base.compare(glow);

    // Ten repeated centres with distinct deadlines retain ten timer hands.
    // The short attack with the *least* elapsed phase still lands first.
    s.hazardCount=10;
    for (int i=0;i<10;++i) {
        auto& h=s.hazards[i]; h.duration=1.05f; h.phase=.14f+.074f*float(i);
    }
    s.hazards[4].duration=.12f; s.hazards[4].phase=.05f;
    stack.glow.clear();
    const int first=drawDangerRims(stack.glow,s);
    REQUIRE(int(stack.glow.vertices.size())-first==int(solo.glow.vertices.size())-cut);
    const auto& v=stack.glow.vertices;
    REQUIRE(first>0 && first<int(v.size()));
    const auto timer=[](const Hazard& h){return (h.radius-.113f-.076f)*(1.f-h.phase);};
    for (int i=0;i<10;++i) {
        const auto r=timer(s.hazards[i]);
        REQUIRE(std::any_of(v.begin(),v.begin()+first,[&](const Vertex& p){
            return p.color.r==255 && p.color.g==180 && p.color.a>210 &&
                   std::abs(floorRadius(p.pos,center)-r)<.017f;
        }));
    }
    REQUIRE(std::abs(floorRadius(v[first-1].pos,center)-timer(s.hazards[4]))<.017f);
    std::swap(s.hazards[4],s.hazards[9]);
    Image shuffled;
    REQUIRE(drawDangerRims(shuffled.glow,s)==first); stack.compare(shuffled);

    // Slightly displaced fangs expose small crescents. Check all their
    // original perimeter samples, even on the quieter, overlapping spans.
    for (int i=0;i<10;++i) {
        s.hazards[i]=slam; s.hazards[i].id=unsigned(i+1);
        if (i) s.hazards[i].pos+=dir(float(i)*2.4f)*.42f;
    }
    stack.glow.clear();
    const int urgent=drawDangerRims(stack.glow,s);
    REQUIRE(urgent>0 && int(v.size())-urgent<10*(int(solo.glow.vertices.size())-cut));
    for (int i=0;i<10;++i) for (int j=0;j<48;++j) {
        const Vec2 xy=s.hazards[i].pos+dir(2.f*PI*float(j)/48.f)*slam.radius;
        REQUIRE(std::any_of(v.begin()+urgent,v.end(),[&](const Vertex& p) {
            return p.color.g==71 && p.color.a>=150 && floorRadius(p.pos,xy)<.001f;
        }));
    }
    fx.update(s,0.f); glow.draw(fx);
    const auto energy=[](const Image& view) {
        float sum=0;
        for (const auto& p:view.glow.vertices) sum+=p.emission*float(p.color.a);
        return sum;
    };
    const float ratio=energy(glow)/(10.f*energy(base));
    REQUIRE(ratio<.31f && glow.lights.size()==base.lights.size());

    // A separately timed strike and an oversized boss stamp both keep
    // all three rails. Neither is eligible for the quieter inside spans.
    const auto edges=int(v.size())-urgent;
    s.hazards[10]=slam; s.hazards[10].pos.x+=.23f; s.hazards[10].phase=.29f;
    s.hazards[11]=slam; s.hazards[11].radius=4.75f; s.hazards[11].duration=1.2f;
    s.hazardCount=12;
    stack.glow.clear();
    const int withBoss=drawDangerRims(stack.glow,s);
    REQUIRE(int(v.size())-withBoss==edges+(48+70)*18);
    std::printf("Ten overlapping slams retain every perimeter with %.1f%% of additive vertex energy, ten timers and boss rails intact\n",ratio*100.f);
}

void fireRelease() {
    State s{};
    s.seed=24017;
    const Vec2 source{20,21},target{24,20};
    s.hazardCount=1;
    auto& h=s.hazards[0];
    h.pos=target; h.radius=3.9f; h.kind=HazardKind::Fire; h.hostile=false;
    Image field,cast;
    Fx fx;
    fx.update(s,0.f); field.draw(fx);
    fx.reset();
    s.hazardCount=0;
    s.eventCount=1;
    s.events[0]={EventKind::Cast,Element::Fire,source,target,h.radius,0};
    fx.update(s,0.f);
    REQUIRE(fx.kick()>.5f);
    // On tick eight the hot plume bases have travelled at least 80%
    // of the way towards the vents. The lingering jets are separate.
    s.tick=8; s.eventCount=0;
    fx.update(s,8.f*TickDt); cast.draw(fx);
    REQUIRE(cast.lights.size()==field.lights.size());
    for (std::size_t i=0;i<field.lights.size();++i) {
        const auto& light=cast.lights[i];
        REQUIRE(floorRadius(light.pos,target)>.8f*floorRadius(field.lights[i].pos,target));
        REQUIRE(light.intensity>.45f);
    }
    REQUIRE(!cast.smoke.vertices.empty());
    std::puts("Fire shock, early vent separation and sustained plume verified");
}

void events() {
    Fx fx;
    Image a,b;
    a.draw(fx);
    REQUIRE(!a.triangles() && a.lights.empty());
    State s{}; s.tick=214; s.seed=1781;
    auto& p=s.players[0];
    p.pos={37,28}; p.active=true;
    auto& e=s.enemies[0]; e.id=56; e.pos={39,28}; e.kind=EnemyKind::Brute;
    s.enemyCount=1; s.eventCount=1;
    s.events[0]={EventKind::Kill,Element::Fire,p.pos,e.pos,43.f,0,e.id};
    fx.update(s,TickDt); a.draw(fx); const float local=fx.kick();
    REQUIRE(local>.2f && a.triangles()>100 && !a.opaque.vertices.empty());
    // Duplicate delivery or a second draw in the same tick must not emit again.
    fx.update(s,0.f); b.draw(fx); a.compare(b);
    REQUIRE(fx.kick()==local);
    s.eventCount=0;
    ++s.tick; fx.update(s,TickDt);
    REQUIRE(fx.kick()>0.f && fx.kick()<local);
    p.active=false; s.tick+=120; fx.update(s,2.f);
    a.draw(fx);
    REQUIRE(!a.triangles() && a.lights.empty() && fx.kick()==0.f);
    p.active=true; s.eventCount=1; s.events[0].slot=1;
    s.events[0].to={88,54}; ++s.tick;
    fx.update(s,TickDt);
    REQUIRE(fx.kick()==0.f);
    p.active=false; s.eventCount=0;
    --s.tick; fx.update(s,0.f);
    a.draw(fx); REQUIRE(!a.triangles());
    s.eventCount=1; ++s.tick; fx.update(s,TickDt);
    s.eventCount=0; ++s.seed; ++s.tick; fx.update(s,TickDt);
    a.draw(fx); REQUIRE(!a.triangles());
    fx.reset();
    ++s.tick; fx.update(s,std::numeric_limits<float>::quiet_NaN(),-1);
    a.draw(fx); REQUIRE(!a.triangles());
    std::puts("Event delivery, camera attenuation, time decay, rewind and run reset verified");
}

void contactAndWeave() {
    Fx fx;
    State s{};
    s.tick=9; s.seed=90;
    auto& p=s.players[0];
    p.active=true; p.pos={57.f,51.f}; p.action=Action::Attack;
    p.duration=.4f; p.phase=float(s.tick)*TickDt/p.duration; p.yaw=-.72f;
    const auto pose=heroBlade(p,float(s.tick)*TickDt);
    const auto point=Vector3Lerp(pose.base,pose.tip,.68f);
    s.enemyCount=1;
    auto& e=s.enemies[0];
    e.kind=EnemyKind::Brute;
    e.pos={point.x,point.z}; e.id=190; e.radius=.83f;
    s.eventCount=1;
    s.events[0]={EventKind::Hit,Element::Arc,p.pos,e.pos,29.f,0,e.id};
    fx.update(s,TickDt);
    Image image;
    image.draw(fx);
    REQUIRE(std::any_of(image.lights.begin(),image.lights.end(),[&](const Light& l) {
        return Vector3DistanceSqr(l.pos,point)<.0025f && l.intensity>1.f;
    }));
    fx.reset();
    p.action=Action::Idle;
    s.eventCount=3;
    for (int i=0;i<3;++i)
        s.events[i]={EventKind::Blast,Element(i),p.pos,p.pos,5.6f*(1.f-.2f*float(i)),0};
    ++s.tick; fx.update(s,TickDt);
    REQUIRE(fx.kick()>.65f);
    s.eventCount=0;
    s.tick+=7;
    fx.update(s,TickDt*7.f);
    image.draw(fx);
    REQUIRE(!image.smoke.vertices.empty());
    REQUIRE(std::any_of(image.lights.begin(),image.lights.end(),[](const Light& l) {
        return l.color.r>l.color.b && l.color.g>l.color.b;
    }));
    REQUIRE(std::any_of(image.lights.begin(),image.lights.end(),[](const Light& l) {
        return l.color.b>l.color.r && l.color.r>l.color.g;
    }));
    // Never infer this reward from partial delivery or overlapping co-op powers.
    fx.reset();
    s.eventCount=2;
    ++s.tick; fx.update(s,TickDt);
    REQUIRE(fx.kick()<.5f);
    fx.reset();
    s.eventCount=3;
    s.events[1].slot=1;
    ++s.tick; fx.update(s,TickDt);
    REQUIRE(fx.kick()<.5f);
    std::puts("Direct blade contact and complete three-circuit reward verified");
}

void swarmArrival() {
    State s{};
    s.seed=24017;
    s.enemyCount=s.eventCount=26;
    for (int i=0;i<s.enemyCount;++i) {
        auto& e=s.enemies[i];
        e.id=unsigned(i+1);
        e.kind=EnemyKind::Hound;
        e.radius=.39f;
        e.duration=.57f;
        e.pos={22.f+float(i%6),29.f+float(i/6)};
        s.events[i]={EventKind::Spawn,Element::Corruption,e.pos,e.pos,0.f,-1,e.id};
    }
    Fx fx;
    fx.update(s,TickDt);
    Image image;
    image.draw(fx);
    // The pack gets small ground cracks before the bodies rise. The warning
    // cannot depend on receiving the individual spawn events.
    REQUIRE(!image.smoke.vertices.empty());
    REQUIRE(!image.glow.vertices.empty() && image.glow.vertices.size()<26*50*3);
    for (const auto& v:image.glow.vertices)
        REQUIRE(v.color.r>v.color.g && v.color.g>v.color.b && v.pos.y<.19f);
    REQUIRE(image.lights.empty());
    s.eventCount=0;
    Fx late;
    late.update(s,0.f);
    Image snapshot;
    snapshot.draw(late);
    image.compare(snapshot);
    for (auto& e:s.enemies) e.pattern=-1;
    ++s.tick; fx.update(s,TickDt); image.draw(fx);
    REQUIRE(image.triangles()==0);
    for (auto& e:s.enemies) {e.pattern=0;e.phase=.25f;}
    s.tick+=8;
    fx.update(s,8.f*TickDt);
    image.draw(fx);
    REQUIRE(!image.opaque.vertices.empty() && !image.smoke.vertices.empty());
    for (auto& e:s.enemies) e.phase=.78f;
    s.tick+=18;
    fx.update(s,18.f*TickDt);
    image.draw(fx);
    REQUIRE(image.triangles()==0);
    // Every paired hit + kill should give one impact. The volley gets one
    // visual centre, and a second player's solo strike keeps its full weight.
    for (int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        const int slot=i==s.enemyCount-1 ? 1 : 0;
        for (EventKind kind:{EventKind::Hit,EventKind::Kill})
            s.events[s.eventCount++]={kind,Element::Arc,{21.f,29.f},e.pos,34.f,slot,e.id};
    }
    ++s.tick;
    fx.update(s,TickDt); image.draw(fx);
    REQUIRE(image.lights.size()==std::size_t(s.enemyCount));
    const float solo=image.lights.back().intensity;
    REQUIRE(solo>2.f);
    for (int i=0;i<s.enemyCount-1;++i) {
        const auto& light=image.lights[i];
        REQUIRE(light.intensity<solo*.55f);
        REQUIRE(floorRadius(light.pos,s.enemies[i].pos)<.001f);
    }
    std::puts("Swarm arrival, paired hit delivery and per-player flash attenuation verified");
}

void partyVisibility() {
    State s{};
    const Vec2 center{27,32};
    for (auto& p:s.players) p.pos=center;
    s.hazardCount=1;
    auto& h=s.hazards[0];
    h.kind=HazardKind::Slam; h.hostile=true; h.radius=2.4f; h.phase=.82f; h.pos=center;
    s.eventCount=1;
    s.events[0]={EventKind::Cast,Element::Arc,center,center,5.2f,0,0};
    const auto view=[&](int slot) {
        Fx fx;
        fx.update(s,TickDt,slot);
        Image frame;
        frame.draw(fx);
        return frame;
    };
    const auto discharge=[](const Image& image) {
        for (const auto& l:image.lights) if (l.radius>6.f) return l.intensity;
        return 0.f;
    };
    // Exactly the same spell and warning from the caster and an ally's eyes.
    float prior=1.f;
    for (int count=1;count<=MaxPlayers;++count) {
        s.players[count-1].active=true;
        const Image caster=view(0);
        REQUIRE(std::abs(discharge(caster)-3.1f*.62f)<.001f);
        if (count==1) continue;
        const Image ally=view(1);
        const float gain=discharge(ally)/discharge(caster);
        REQUIRE(gain<prior && gain>.36f);
        prior=gain;
        REQUIRE(caster.glow.vertices.size()==ally.glow.vertices.size());
        int dimmed=0;
        for (std::size_t i=0;i<caster.glow.vertices.size();++i) {
            const auto& a=caster.glow.vertices[i];
            const auto& b=ally.glow.vertices[i];
            REQUIRE(same(a.pos,b.pos) && same(a.color,b.color));
            REQUIRE(b.emission<=a.emission && b.emission>=a.emission*(gain-.001f));
            if (b.emission<a.emission) ++dimmed;
        }
        REQUIRE(dimmed>100);
    }
    REQUIRE(prior<.42f);
    // Far flashes and hostile feedback retain their full intensity. Hurt.slot
    // names a victim, never the owner of an attack.
    s.events[0]={EventKind::Hit,Element::Fire,center,{40,32},52.f,0,0};
    view(0).compare(view(1));
    s.events[0]={EventKind::Hurt,Element::Fire,center,center,10.f,0,0};
    view(0).compare(view(1));
    s.events[0]={EventKind::Blast,Element::Fire,center,center,3.2f,-1,0};
    view(0).compare(view(1));
    s.events[0].slot=0;
    const Image local=view(0),remote=view(1);
    REQUIRE(remote.lights.back().intensity<local.lights.back().intensity*.5f);
    // Drive releases are friendly despite following the curses on the wire.
    // Close teammates share the light budget without hiding the danger rim.
    for (auto kind:{Reaction::Wire,Reaction::Mortar,Reaction::Graft,Reaction::Lens,
                    Reaction::Hunter,Reaction::Vortex,Reaction::RaidStart,Reaction::DriveWon,
                    Reaction::Sever,Reaction::Blackout}) {
        s.events[0]={EventKind::Trigger,Element::Arc,center,center+Vec2{1,0},float(kind),0,
                     kind>=Reaction::Sever?1u:0u};
        const auto own=view(0),ally=view(1);
        REQUIRE(own.lights.size()==ally.lights.size());
        REQUIRE(ally.lights.back().intensity<own.lights.back().intensity*.5f);
        REQUIRE(ally.lights.back().intensity>0.f);
    }
    std::puts("Crowded party light, solo Arc, distant hits and hostile warnings verified");
}

void combatReadability() {
    Fx fx;
    Image image;
    State s{};
    auto& p=s.players[0];
    p.active=true; p.pos={12,29};
    const Vec2 target{16,29};
    s.eventCount=2;
    s.events[0]={EventKind::Cast,Element::Arc,p.pos,target,5.2f,0,0};
    s.events[1]={EventKind::Blast,Element::Arc,p.pos,target,5.2f,0,0};
    for (int step=0;step<3;++step) {
        ++s.tick; fx.update(s,TickDt); image.draw(fx);
        s.eventCount=0;
        int branches=0;
        bool leader=false;
        for (const Light& l:image.lights) {
            if (std::abs(l.radius-2.1f)<.001f) ++branches;
            if (l.radius>6.f && floorRadius(l.pos,target)<.001f) {
                leader=true;
                if (step==0) REQUIRE(std::abs(l.intensity-3.1f*.62f)<.001f);
            }
        }
        REQUIRE(leader && branches==step+1);
    }
    fx.reset();
    s={};
    auto& h=s.hazards[0];
    h.kind=HazardKind::Beam; h.pos={15,17}; h.to={23,17};
    h.phase=.97f; h.radius=1.16f; s.hazardCount=1;
    fx.update(s,TickDt); image.draw(fx);
    for (const auto& v:image.glow.vertices)
        REQUIRE(v.color.r>v.color.g && v.color.g>v.color.b);
    REQUIRE(image.contains({h.pos.x-h.radius,.123f,h.pos.z},.045f));
    s.hazardCount=0;
    s.eventCount=1;
    s.events[0]={EventKind::Blast,Element::Fire,h.pos,h.to,h.radius,-1,17};
    ++s.tick; fx.update(s,TickDt); image.draw(fx);
    REQUIRE(image.contains({h.pos.x,.123f,h.pos.z+h.radius}));
    s.eventCount=0; s.tick+=7;
    fx.update(s,7.f*TickDt); image.draw(fx);
    for (const auto& v:image.glow.vertices) REQUIRE(floorRadius(v.pos,h.pos)>1.5f);

    fx.reset();
    s={};
    p.active=true; p.pos=target;
    s.pickupCount=1;
    s.pickups[0]={18,PickupKind::Heal,target};
    s.enemyCount=7;
    for (auto& e:s.enemies) {e.pos=target;e.action=EnemyAction::Chase;}
    auto pickupLight=[&]{
        ++s.tick; fx.update(s,TickDt); image.draw(fx);
        for (const auto& l:image.lights) if (std::abs(l.radius-1.67f)<.001f) return l.intensity;
        return 0.f;
    };
    for (int i=0;i<12;++i) pickupLight();
    const float quiet=pickupLight();
    REQUIRE(quiet>.1f && quiet<.28f);
    p.hp=27;
    REQUIRE(pickupLight()>.5f);
    s.phase=RunPhase::Victory;
    REQUIRE(pickupLight()>.4f);
    fx.update(s,.24f); image.draw(fx);
    REQUIRE(std::none_of(image.lights.begin(),image.lights.end(),
                         [](const Light& l) {return std::abs(l.radius-1.67f)<.001f;}));
    std::puts("Arc release and delayed forks, lane expiry and urgent healing contrast verified");
}

void presentationClock() {
    State s{};
    s.tick=0;
    auto& p=s.players[0];
    p.pos={22.f,27.f}; p.yaw=-.37f; p.active=true;
    float seconds=0.f;
    Image image;
    Fx fx;
    fx.update(s,0.f);
    // A waiting host can stay on tick zero. The viewport and blade must
    // still agree on their breathing pose at every fractional frame.
    for (int i=0;i<175;++i) {
        const float dt=TickDt*.25f;
        if (i==90) { p.action=Action::Attack; p.duration=.4f; }
        if (i>=90) {
            if (i%4==2) ++s.tick;
            p.phase+=dt/p.duration;
        }
        seconds+=dt;
        fx.update(s,dt);
        image.draw(fx);
        REQUIRE(image.contains(heroBlade(p,seconds).tip,.00008f));
    }
    std::puts("Frozen lobby and 240 Hz presentation agree with the rendered weapon");
}

void choirFall() {
    std::size_t peak=0;
    for (int circuit=0;circuit<3;++circuit) for (int stride:{1,3}) {
        State s{};
        s.tick=3919; s.seed=24017; s.enemyCount=1;
        auto& e=s.enemies[0];
        e.kind=EnemyKind::Boss; e.id=214; e.pos={24,32}; e.target={22,30};
        e.yaw=-2.36f; e.duration=.38f; e.stage=2; e.action=EnemyAction::Dead;
        s.events[0]={EventKind::Hit,Element(circuit),e.target,e.pos,78.f,0,e.id};
        s.events[1]={EventKind::Kill,Element(circuit),e.target,e.pos,78.f,0,e.id};
        s.eventCount=2;
        Fx fx;
        fx.update(s,0.f);
        Image image,twice;
        image.draw(fx);
        REQUIRE(image.lights.size()==1 && fx.kick()>.9f);
        const auto color=image.lights[0].color;
        if (circuit==0) REQUIRE(color.b>color.g && color.g>color.r);
        if (circuit==1) REQUIRE(color.r>color.g && color.g>color.b);
        if (circuit==2) REQUIRE(color.b>color.r && color.r>color.g);
        fx.update(s,0.f);
        twice.draw(fx);
        image.compare(twice);
        // Remove the enemy immediately. All anchors must be independent
        // of recycled enemy indices, including when the terminal tick holds.
        s.enemyCount=0;
        for (int i=stride;i<=78;i+=stride) {
            s.eventCount=0;
            s.tick=3919U+unsigned(std::min(i,31));
            if (i>=31 && s.phase==RunPhase::Combat) {
                s.phase=RunPhase::Victory;
                s.eventCount=2;
                s.events[0]={EventKind::Clear};
                s.events[1]={EventKind::Victory};
            }
            fx.update(s,TickDt*float(stride));
            image.draw(fx);
            peak=std::max(peak,image.triangles());
            if (i<5) REQUIRE(image.lights.size()==1);
            if (i==9) {
                REQUIRE(image.lights.size()>=3);
                REQUIRE(std::any_of(image.glow.vertices.begin(),image.glow.vertices.end(),
                                    [](const Vertex& v){return v.pos.y>3.4f;}));
            }
            if (i==30 || i==36) {
                REQUIRE(!image.smoke.vertices.empty());
                REQUIRE(std::any_of(image.opaque.vertices.begin(),image.opaque.vertices.end(),
                    [&](const Vertex& v) {
                        return v.surface==float(Surface::Glass) && floorRadius(v.pos,e.pos)>4.f;
                    }));
                twice.draw(fx);
                image.compare(twice);
            }
            if (i==60) REQUIRE(image.triangles()>0);
            if (i>=74) REQUIRE(!image.triangles() && image.lights.empty());
        }
    }
    REQUIRE(peak<5000);
    std::printf("Choir recoil, discharge, salt wave and retirement verified, peak %zu triangles\n",peak);
}

// Mirror the release batch in skills.inl. Side lanes can start away from
// the actual weapon and any individual endpoint can stop short of a wall.
void announce(State& s,int slot,unsigned id,bool rays=true) {
    auto& p=s.players[slot];
    p.diver=Diver(id/2); p.alternate=bool(id%2);
    p.reach=diverReach(p.diver);
    constexpr float range[]={8.5f,7.2f,8.f,7.f,16.f,9.f,moteBeamReach,moteNovaRadius};
    const auto axis=dir(p.yaw);
    const Vec2 side{-axis.z,axis.x};
    const auto target=p.pos+axis*(id==1?2.6f:(id==2 || id==4 || id==6?range[id]:0.f));
    s.events[s.eventCount++]={EventKind::Ultimate,p.element,p.pos,target,range[id],slot,id};
    if (!rays || id<4 || id>=6) return;
    const int lanes=id==4?3:12;
    for (int i=1;i<=lanes;++i) {
        const int lane=i%lanes;
        const auto from=id==5 ? p.pos : p.pos+side*(lane==1?-1.65f:lane==2?1.65f:0.f);
        const auto d=id==4 ? axis : dir(p.yaw+float(lane)*PI/6.f);
        const auto end=from+d*(lane==1 ? 4.25f : range[id]);
        s.events[s.eventCount++]={EventKind::Rail,p.element,from,end,id==4?5.f:3.f,slot,0};
    }
}

bool litAt(const Image& img,Vec2 pos,float tolerance=.06f);

void moteSpells() {
    std::size_t peak=0;
    for (const auto school:{Element::Arc,Element::Fire,Element::Corruption}) {
        State s{};
        s.tick=60; s.seed=24017;
        auto& p=s.players[2];
        p.active=true; p.pos={32,27}; p.yaw=.36f; p.element=school; p.diver=Diver::Mote;
        p.reach=diverReach(p.diver); p.action=Action::Attack;
        p.combo=2; p.charge=3; p.alternate=true;
        const float phase=diverAttackPhase(p.diver,p.combo);
        p.phase=phase+.14f; p.duration=diverAttackTime(p.diver,p.combo);
        const auto tip=heroBlade(p,1.f,phase).tip;
        const auto live=heroBlade(p,1.f).tip;
        const auto palette=[&](const Light& l){
            const auto c=l.color;
            if (school==Element::Arc) return c.b>c.r && c.g>c.r;
            if (school==Element::Fire) return c.b>c.r && c.r>c.g;
            return c.r>c.g && c.g>c.b;
        };
        Fx fx;
        Image image,again;
        fx.update(s,0.f,2); image.draw(fx);
        REQUIRE(image.lights.size()==1 && same(image.lights.front().pos,live));
        REQUIRE(palette(image.lights.front()) && image.triangles()<210);
        const auto point=p.pos+dir(p.yaw)*6.f;
        for (int i:{0,-1,1}) {
            const auto end=p.pos+dir(moteHeading(p.yaw,i))*6.f;
            s.events[s.eventCount++]={EventKind::Spell,school,p.pos,end,1.f,2,unsigned(41+i)};
        }
        s.events[s.eventCount++]={EventKind::Spell,school,point,point+Vec2{0,3},2.f,2,55};
        fx.update(s,0.f,2); image.draw(fx);
        REQUIRE(image.contains(tip) && image.contains(live) && fx.kick()>.1f);
        for (int i=0;i<s.eventCount;++i) {
            const auto end=s.events[i].to;
            REQUIRE(image.contains({end.x,.89f,end.z}));
        }
        REQUIRE(std::all_of(image.lights.begin(),image.lights.end(),palette));
        fx.update(s,0.f,2); again.draw(fx); image.compare(again);
        p.active=false; p.pos.x+=25.f; s.eventCount=0;
        fx.update(s,.05f,2); image.draw(fx);
        REQUIRE(image.contains(tip));
        fx.update(s,.5f,2); image.draw(fx);
        REQUIRE(image.triangles()==0 && image.lights.empty());

        ++s.tick;
        s.events[s.eventCount++]={EventKind::Trigger,school,point-Vec2{2.f,0.f},point,float(Reaction::Echo),2,41};
        fx.update(s,0.f,2);
        s.eventCount=0; fx.update(s,.09f,2); image.draw(fx);
        REQUIRE(!image.glow.vertices.empty());
        REQUIRE(std::any_of(image.glow.vertices.begin(),image.glow.vertices.end(),[&](const Vertex& v) {
            return palette(Light{v.pos,v.color});
        }));
        fx.reset();
        s.tick++; p.active=true; p.pos={32,27}; p.alternate=false;
        p.action=Action::Cast; p.charge=0; p.phase=diverCastPhase(p.diver);
        p.duration=diverCastTime(p.diver);
        const float radius=moteCastRadius(3);
        s.events[s.eventCount++]={EventKind::Cast,school,p.pos,point,radius,2};
        fx.update(s,0.f,2); image.draw(fx);
        REQUIRE(image.contains(heroBlade(p,float(s.tick)*TickDt).tip));
        REQUIRE(std::all_of(image.lights.begin(),image.lights.end(),palette));
        REQUIRE(std::any_of(image.glow.vertices.begin(),image.glow.vertices.end(),[&](const Vertex& v){
            return std::abs(v.pos.y-.123f)<.006f && std::abs(floorRadius(v.pos,point)-radius)<.01f;
        }));
        s.eventCount=0; fx.update(s,.13f,2); image.draw(fx);
        peak=std::max(peak,image.triangles());
        REQUIRE(image.triangles()>180);
        Geo low,halo; std::vector<Light> lights;
        fx.draw(low,halo,lights,{-1,-1.28f,-1},nullptr,false);
        REQUIRE(halo.vertices.size()<image.glow.vertices.size() && !halo.vertices.empty());

        // A blink announces the clipped endpoint at takeoff, but arrival
        // feedback is gated on the authored movement phase.
        fx.reset(); p.action=Action::Dash; p.phase=0.f;
        const Vec2 end=p.pos+Vec2{3.f,0.f};
        s.events[s.eventCount++]={EventKind::Dash,school,p.pos,end,4.5f,2};
        fx.update(s,0.f,2); image.draw(fx);
        REQUIRE(!litAt(image,end));
        s.eventCount=0; p.pos=end; p.phase=moteBlinkPhase;
        fx.update(s,moteBlinkPhase*diverDashTime(p.diver),2); image.draw(fx);
        REQUIRE(litAt(image,end));
        REQUIRE(std::all_of(image.lights.begin(),image.lights.end(),palette));

        for (unsigned id:{6u,7u}) {
            fx.reset(); s.eventCount=0; p.pos={32,27}; p.yaw=0;
            announce(s,2,id);
            p.action=Action::Cast; p.phase=diverCastPhase(p.diver); p.castingUltimate=true;
            const auto start=s.events[0];
            s.events[s.eventCount++]={EventKind::Spell,school,p.pos,start.to,4.f,2};
            fx.update(s,0.f,2); image.draw(fx);
            REQUIRE(fx.kick()>.8f && image.triangles()>200);
            REQUIRE(std::all_of(image.lights.begin(),image.lights.end(),palette));
            if (id==6) REQUIRE(image.contains({start.to.x,1.06f,start.to.z}));
            peak=std::max(peak,image.triangles());
            s.eventCount=0; ++s.tick; p.yaw=PI*.5f; p.phase+=.12f;
            const auto update=p.pos+Vec2{0,id==6?4.75f:0.f};
            s.events[s.eventCount++]={EventKind::Spell,school,p.pos,update,4.f,2};
            fx.update(s,.086f,2); image.draw(fx);
            if (id==6) {
                REQUIRE(image.contains({update.x,1.06f,update.z}));
                REQUIRE(!image.contains({start.to.x,1.06f,start.to.z}));
            }
            s.eventCount=0; p.active=false;
            fx.update(s,.49f,2); image.draw(fx);
            REQUIRE(!image.triangles() && image.lights.empty());
            p.active=true;
        }
    }
    REQUIRE(peak<2300);
    std::printf("Three Mote schools, staff contact, split, Starfall, blink and steered channels, peak %zu triangles\n",peak);
}

void moteFreeze() {
    State s{}; s.seed=24017; s.tick=100;
    auto& e=s.enemies[0];
    s.enemyCount=1; e.id=79; e.hp=50.f; e.radius=.6f; e.pos={20,26}; e.action=EnemyAction::Stagger;
    s.events[s.eventCount++]={EventKind::Spell,Element::Arc,e.pos,e.pos,6.f,0,e.id};
    Fx fx; Image img;
    fx.update(s,0.f); img.draw(fx);
    REQUIRE(!img.opaque.vertices.empty());
    s.eventCount=0; ++s.tick;
    s.enemies[1]=e; s.enemies[1].pos.x+=3.f; ++s.enemyCount;
    e.id=80;
    fx.update(s,.11f); img.draw(fx);
    REQUIRE(!img.opaque.vertices.empty());
    REQUIRE(std::all_of(img.opaque.vertices.begin(),img.opaque.vertices.end(),
        [&](const Vertex& v){return floorRadius(v.pos,s.enemies[1].pos)<1.2f;}));
    const Vec2 point=s.enemies[1].pos;
    s.events[s.eventCount++]={EventKind::Spell,Element::Arc,point,point,3.f,0,79};
    fx.update(s,0.f); img.draw(fx);
    REQUIRE(img.opaque.vertices.empty() && !img.glow.vertices.empty());
    s.eventCount=0; fx.update(s,.48f); img.draw(fx);
    REQUIRE(!img.triangles());
    std::puts("Frost shell follows the enemy ID through compaction and retires on shatter");
}

void salvageFlight() {
    for (const auto id:{ItemId::Foil,ItemId::Bell,ItemId::Kestrel}) {
        Fx fx; Image img,again; State s{};
        s.seed=24017; s.tick=50;
        auto& p=s.players[1];
        p.active=true; p.pos={35,28};
        const Vec2 corpse{31,28};
        s.events[s.eventCount++]={EventKind::Salvage,Element::Arc,corpse,p.pos,float(id),1,66};
        fx.update(s,0.f,1); img.draw(fx);
        REQUIRE(fx.kick()==0.f && litAt(img,corpse));
        const auto col=img.lights.back().color;
        switch(itemSpec(id).rarity) {
            case Rarity::Common: REQUIRE(col.b>col.g && col.g>col.r); break;
            case Rarity::Rare: REQUIRE(col.b>col.r && col.r>col.g); break;
            case Rarity::Relic: REQUIRE(col.r>col.g && col.g>col.b); break;
        }
        fx.update(s,0.f,1); again.draw(fx); img.compare(again);
        s.eventCount=0; p.pos.z+=1.5f;
        fx.update(s,.25f,1); img.draw(fx);
        REQUIRE(img.lights.back().pos.y>1.55f);
        const auto receipt=p.pos;
        if (itemSpec(id).rarity==Rarity::Rare) { p.diver=Diver::Sable; p.pos.x+=2.f; }
        fx.update(s,.29f,1); img.draw(fx);
        REQUIRE(img.contains({receipt.x,1.04f,receipt.z}));
        p.active=false; fx.update(s,.2f,1); img.draw(fx);
        REQUIRE(!img.triangles() && img.lights.empty());
    }
    Fx fx; State s{}; Image img;
    for (auto k:{EventKind::Spell,EventKind::Salvage})
        for (float x:{-1.f,1.1f,float(itemCount),std::numeric_limits<float>::quiet_NaN()})
            s.events[s.eventCount++]={k,Element::Arc,{32,27},{36,27},x,0,1};
    fx.update(s,0.f); img.draw(fx);
    REQUIRE(!img.triangles() && img.lights.empty() && fx.kick()==0.f);
    ++s.tick; s.eventCount=0;
    constexpr int rolls=bossLoot(lastDifficulty,~0u);
    static_assert(maxGuardians*MaxPlayers*rolls<=MaxEvents);
    for (int g=0;g<maxGuardians;++g)
        for (int seat=0;seat<MaxPlayers;++seat)
            for (int j=0;j<rolls;++j)
                s.events[s.eventCount++]={EventKind::Salvage,Element::Arc,{32.f+g,27},{30.f+seat,33},
                                          float(j),seat,unsigned(g+1)};
    fx.update(s,0.f); img.draw(fx);
    const auto launched=img.triangles();
    s.eventCount=0; fx.update(s,.34f); img.draw(fx);
    REQUIRE(launched>0 && img.triangles()>launched*rolls && img.triangles()<2000 && img.lights.empty());
    fx.update(s,1.f); img.draw(fx);
    REQUIRE(!img.triangles() && img.lights.empty());
    std::puts("Three salvage grades track the original recipient, reject invalid cues and scale to five guardians");
}

void signatures() {
    std::size_t peak=0,lights=0;
    for (unsigned id=0;id<6;++id) for (int stride:{1,3}) {
        State s{};
        s.seed=24017; s.tick=206;
        auto& p=s.players[1];
        p.pos={27,42}; p.yaw=-.87f;
        p.active=true; p.element=Element(id%3);
        announce(s,1,id);
        p.action=Action::Cast; p.phase=diverCastPhase(p.diver); p.duration=diverCastTime(p.diver);
        const Vector3 tip=heroBlade(p,float(s.tick)*TickDt).tip;
        const Vec2 o=p.pos;
        const auto d=dir(p.yaw);
        const Vec2 target=s.events[0].to;
        const int batch=s.eventCount;
        Image frame,again;
        Fx fx;
        fx.update(s,0.f,1); frame.draw(fx);
        REQUIRE(fx.kick()>.8f && frame.triangles()>150 && frame.contains(tip));
        fx.update(s,0.f,1); again.draw(fx); frame.compare(again);
        fx.reset(); fx.update(s,0.f,1); again.draw(fx); frame.compare(again);
        for (int i=1;i<batch;++i) {
            const auto end=s.events[i].to;
            REQUIRE(frame.contains({end.x,1.03f,end.z}));
        }
        // Remove the actor immediately and hold the tick. Timing, clipped
        // endpoints and the original muzzle still belong to the release.
        p.active=false; p.yaw+=PI; p.pos.x+=17.f; s.eventCount=0;
        bool solid=false,smoke=false,high=false;
        for (int n=stride;n<=69;n+=stride) {
            fx.update(s,TickDt*float(stride),1); frame.draw(fx);
            peak=std::max(peak,frame.triangles());
            lights=std::max(lights,frame.lights.size());
            solid|=!frame.opaque.vertices.empty();
            smoke|=!frame.smoke.vertices.empty();
            float highest=0.f,extent=0.f;
            for (const auto& v:frame.glow.vertices) {
                if (v.color.a<12) continue;
                highest=std::max(highest,v.pos.y);
                extent=std::max(extent,floorRadius(v.pos,target));
            }
            high|=highest>2.f;
            if (n==3) {
                if (id==0) REQUIRE(highest>4.f);
                if (id>=4) {
                    REQUIRE(frame.contains(tip));
                    for (int i=1;i<batch;++i) {
                        const auto end=s.events[i].to;
                        REQUIRE(frame.contains({end.x,1.03f,end.z}));
                    }
                }
            }
            if (n==12) {
                again.draw(fx); frame.compare(again);
                again.draw(fx,{0,-1,0}); again.draw(fx,{0,0,0});
                Geo opaque,glow;
                std::vector<Light> lamps;
                fx.draw(opaque,glow,lamps,{-1,-1.28f,-1});
                REQUIRE(glow.vertices.size()==frame.glow.vertices.size());
                if (id==1) {
                    REQUIRE(extent>5.f);
                    REQUIRE(std::any_of(frame.opaque.vertices.begin(),frame.opaque.vertices.end(),
                        [](const Vertex& v){return v.surface==int(Surface::Glass);}));
                }
                if (id==2) REQUIRE(std::any_of(frame.opaque.vertices.begin(),frame.opaque.vertices.end(),
                    [](const Vertex& v){return v.surface==int(Surface::Asphalt) && v.pos.y>.45f;}));
                if (id==3) REQUIRE(extent>4.f);
            }
            if (id==1 && n==45) REQUIRE(extent<3.f && highest>1.f);
            if (id==2 && (n==3 || n==9 || n==15)) {
                const auto impact=o+d*(n==3?2.f:n==9?5.f:8.f);
                REQUIRE(std::any_of(frame.lights.begin(),frame.lights.end(),
                    [&](const Light& l){return floorRadius(l.pos,impact)<.01f && l.intensity>2.f;}));
            }
            if (n<=27) REQUIRE(frame.triangles()>0);
        }
        REQUIRE(solid && high);
        if (id!=5) REQUIRE(smoke);
        REQUIRE(!frame.triangles() && frame.lights.empty() && fx.kick()==0.f);
    }
    REQUIRE(peak<5200 && lights<=5);
    std::printf("Six signatures at 20 and 60 Hz, peak %zu triangles and %zu candidate lights\n",peak,lights);
}

void signatureBounds() {
    Image frame;
    Fx fx;
    State s{};
    constexpr Vec2 p{20,32};
    for (int owner:{-1,MaxPlayers})
        s.events[s.eventCount++]={EventKind::Ultimate,Element::Arc,p,p,8.f,owner,0};
    s.events[s.eventCount++]={EventKind::Ultimate,Element::Fire,p,p,8.f,1,8};
    for (float r:{0.f,-1.f,std::numeric_limits<float>::infinity()})
        s.events[s.eventCount++]={EventKind::Ultimate,Element::Arc,p,p,r,0,4};
    fx.update(s,0); frame.draw(fx);
    REQUIRE(!frame.triangles() && frame.lights.empty() && fx.kick()==0.f);
    s={}; s.tick=1;
    s.players[0].pos=p;
    announce(s,0,4);
    // A side lane was omitted, the central shot hit a very close wall
    // and the next slot got its own regular rail in the same snapshot.
    s.events[2]=s.events[3]; s.events[2].to=p;
    s.events[0].to=p; s.events[0].value=.04f;
    s.events[3]={EventKind::Rail,Element::Arc,p,p+Vec2{-8.f,0},5.f,1,0};
    fx.update(s,0); frame.draw(fx);
    REQUIRE(frame.contains({p.x+4.25f,1.03f,p.z-1.65f}));
    REQUIRE(!frame.contains({p.x+16.f,1.03f,p.z+1.65f}));
    REQUIRE(frame.contains({p.x-8.f,1.123f+(.96f-1.123f)*.58f,p.z}));
    REQUIRE(std::none_of(frame.glow.vertices.begin(),frame.glow.vertices.end(),
        [&](const Vertex& v){return v.pos.x>p.x+5.f;}));
    s={}; fx.update(s,0); frame.draw(fx);
    REQUIRE(!frame.triangles() && frame.lights.empty()); // rewind
    // Just after the third possible blow all landed impacts still emit
    // light, and the hammer flash has retired. At exactly one blast radius
    // from the wall the current impact must also be the last.
    struct Lane { float length; int count; };
    for (const auto lane:std::array{Lane{1.5f,1},Lane{3.5f,1},Lane{4.25f,1},Lane{6.5f,2},
                                   Lane{7.25f,2},Lane{8.f,3}}) {
        s.tick=40;
        s.events[s.eventCount++]={EventKind::Ultimate,Element::Arc,p,p+Vec2{lane.length,0},lane.length,0,2};
        fx.reset(); fx.update(s,0); s.eventCount=0; fx.update(s,.21f); frame.draw(fx);
        REQUIRE(int(frame.lights.size())==lane.count);
        for (int i=0;i<lane.count;++i) {
            const auto centre=p+Vec2{std::min(lane.length,2.f+3.f*float(i)),0};
            REQUIRE(floorRadius(frame.lights[i].pos,centre)<.01f);
        }
    }
    // A kit index is never an enemy ID. No matching attack or status
    // event is needed for an announcement to produce its own effect.
    for (unsigned id=0;id<8;++id) {
        s={}; s.tick=101; s.players[0].pos=p;
        announce(s,0,id,false);
        fx.reset(); fx.update(s,0); frame.draw(fx);
        REQUIRE(frame.triangles()>75 && fx.kick()>.7f);
        s.enemyCount=1;
        auto& e=s.enemies[0]; e.id=id; e.kind=EnemyKind::Boss; e.action=EnemyAction::Chase;
        Image other;
        fx.reset(); fx.update(s,0); other.draw(fx); frame.compare(other);
    }
    std::puts("Signature bounds, truncated Skywire and one, two or three Fault Line impacts verified");
}

void signatureContrast() {
    auto shot=[](int count,int observer,float offset) {
        State s{};
        for (int slot=0;slot<count;++slot) {
            auto& p=s.players[slot];
            p.active=true; p.pos={21,27};
            announce(s,slot,4);
        }
        if (offset>0.f) {
            auto& p=s.players[1];
            p.active=true; p.pos={21+offset,27};
        }
        Fx fx;
        fx.update(s,0,observer);
        s.eventCount=0; fx.update(s,2.f*TickDt,observer);
        Image image;
        image.draw(fx,{0,-1,0});
        float centre=0.f,far=0.f;
        for (const auto& v:image.glow.vertices) {
            const float light=v.emission*float(v.color.a)/255.f;
            if (floorRadius(v.pos,{27,27})<.44f) centre+=light;
            if (v.pos.x>32) far+=light;
        }
        return std::array{centre,far};
    };
    const auto solo=shot(1,0,0);
    const auto four=shot(4,0,0);
    REQUIRE(solo[1]>100 && four[1]>.70f*solo[1] && four[1]<1.4f*solo[1]);
    // The viewer stands six metres down another player's shot. The
    // filament should soften across the suit, then recover beyond it.
    const auto masked=shot(1,1,6);
    const auto bare=shot(1,2,6);
    REQUIRE(bare[0]>1 && masked[0]<.26f*bare[0]);
    REQUIRE(masked[1]>.95f*bare[1]);
    std::puts("Overlapping Skywires share the flash and preserve the local suit");
}

void ultimateParty() {
    // Drive the actual release code, including the contiguous side rays,
    // multi-tick quakes, snapshot hazards, elemental procs and a mass kill.
    Map map{};
    map.tiles.fill(Tile::Asphalt);
    map.spawn={40,40}; map.seed=24017;
    for (int i=0;i<RoomCount;++i) map.rooms[i]={{40.f+float(i)*12.f,40},10};
    std::size_t peak=0;
    Image view;
    for (unsigned id=0;id<8;++id) {
        Party party{};
        party.fill(Diver(id/2));
        Sim sim(map,party[0],bool(id%2));
        sim.setRoster(15,0,party,id%2?15:0);
        State& s=sim.state;
        s.enemyCount=s.remaining=MaxEnemies; s.pickupCount=s.hazardCount=0;
        for (int i=0;i<s.enemyCount;++i) {
            auto& e=s.enemies[i];
            e={}; e.id=unsigned(i+52); e.kind=EnemyKind::Hound;
            e.duration=760.f; e.pattern=-1; e.hp=e.maxHp=21.f; e.radius=.39f;
            e.pos=map.spawn+Vec2{float(i/8)*.68f+1.95f,float(i%8-4)*.69f};
        }
        s.enemies[0].pos={65,42}; // Keep the field alive after the pack falls.
        std::array<Input,MaxPlayers> inputs{};
        for (int i=0;i<MaxPlayers;++i) {
            auto& p=s.players[i];
            p.ultimate=100.f; p.element=Element(i%3); p.pos=map.spawn+Vec2{0.f,float(i)*.65f};
            inputs[i].ultimate=true; inputs[i].aim=-.17f;
        }
        Fx fx;
        int casts=0,paths=0;
        for (int j=0;j<64;++j) {
            sim.step(inputs);
            for (auto& v:inputs) v.ultimate=false;
            fx.update(s,TickDt);
            for (int i=0;i<s.eventCount;++i) {
                const auto& event=s.events[i];
                if (event.kind==EventKind::Ultimate) {
                    REQUIRE(event.id==id);
                    ++casts;
                }
                if (event.kind==EventKind::Rail || event.kind==EventKind::Quake) ++paths;
                if (event.kind==EventKind::Spell && event.value==4.f) ++paths;
            }
            if (!casts) continue;
            view.draw(fx);
            peak=std::max(peak,view.triangles());
            if (id>=4 && id<6) for (int i=0;i<s.eventCount;++i) {
                const auto& e=s.events[i];
                if (e.kind==EventKind::Rail) REQUIRE(view.contains({e.to.x,1.03f,e.to.z}));
            }
        }
        REQUIRE(casts==MaxPlayers);
        REQUIRE(paths==MaxPlayers*(id>=6?5:id==5?12:id==4 || id==2?3:0));
        REQUIRE(s.kills>0);
        s.eventCount=s.enemyCount=s.hazardCount=s.pickupCount=0;
        s.players={}; fx.update(s,2.f); view.draw(fx);
        REQUIRE(!view.triangles() && view.lights.empty());
    }
    REQUIRE(peak<60000);
    std::printf("Four simultaneous ultimates against %d enemies, peak %zu triangles\n",MaxEnemies,peak);
}

// Entry points can arrive without any adjacent hit, cast or hazard event.
// Remove the owner and recycle the target on the next frame to catch stale
// indices. The isolated effect should still play at the original centre.
void reactions() {
    std::size_t peak{};
    Image shot,twice;
    for (int code=0;code<=int(Reaction::Backfire);++code) for (int stride:{1,3}) {
        const auto kind=Reaction(code);
        State s{}; s.tick=203; s.seed=24017;
        auto& p=s.players[2]; p.active=true; p.pos={23,41}; p.yaw=.36f;
        p.diver=kind==Reaction::LockOn?Diver::Sable:kind==Reaction::Bastion?Diver::Rook:Diver::Vesper;
        auto& e=s.enemies[0]; s.enemyCount=1; e.hp=100.f; e.radius=.65f;
        e.kind=kind==Reaction::Block?EnemyKind::Warden:EnemyKind::Raider;
        e.id=300003u; e.pos=p.pos+dir(p.yaw)*7.f; e.yaw=p.yaw+PI;
        const bool aimed=kind==Reaction::LockOn || kind==Reaction::Execute ||
                         kind==Reaction::Block || kind==Reaction::Echo;
        const Vec2 at=aimed ? e.pos : p.pos;
        s.events[s.eventCount++]={EventKind::Trigger,Element(code%3),p.pos,at,float(code),2,aimed?e.id:0};
        Fx fx;
        fx.update(s,0.f,2); shot.draw(fx);
        REQUIRE(fx.kick()==0.f);
        fx.update(s,0.f,2); twice.draw(fx); shot.compare(twice);
        s.eventCount=0; p={}; e={}; e.pos={81,82}; e.id=6;
        for (int k=0;k<=48;k+=stride) {
            if (k) s.tick+=unsigned(stride);
            fx.update(s,k?float(stride)*TickDt:0.f,2); shot.draw(fx);
            peak=std::max(peak,shot.triangles());
            if (k<=6) REQUIRE(shot.triangles()>0);
            if (k==0) {
                twice.draw(fx,{0,-1,0}); twice.draw(fx,{0,0,0});
            }
            if (k==12) {
                float extent=0.f;
                for (const auto& v:shot.glow.vertices) extent=std::max(extent,floorRadius(v.pos,at));
                if (kind==Reaction::Cadence) REQUIRE(extent>=4.79f && extent<4.88f);
                if (kind==Reaction::Bastion) REQUIRE(extent>4.27f && extent<4.88f);
                if (kind==Reaction::GravityWell) REQUIRE(extent>5.97f && extent<6.08f);
                if (kind==Reaction::Detonator) REQUIRE(extent>3.19f && extent<4.18f);
                if (aimed) REQUIRE(extent>0.f && extent<2.9f);
            }
        }
        REQUIRE(!shot.triangles() && shot.lights.empty());
    }
    State bad{};
    for (float value:{-1.f,.25f,float(Reaction::Count),256.f,std::numeric_limits<float>::quiet_NaN(),
                      std::numeric_limits<float>::infinity()})
        bad.events[bad.eventCount++]={EventKind::Trigger,Element::Arc,{3,3},{4,4},value,0};
    for (int slot:{-1,MaxPlayers})
        bad.events[bad.eventCount++]={EventKind::Trigger,Element::Arc,{3,3},{4,4},0.f,slot};
    Fx fx;
    fx.update(bad,0.f); shot.draw(fx);
    REQUIRE(!shot.triangles() && shot.lights.empty());
    REQUIRE(peak<900);
    std::printf("All 18 reactions at 20/60 Hz, invalid values and target recycling, peak %zu triangles\n",peak);
}

// Unhook replaces the second clang, Brace can outlive its owner, and the
// Sidestep target is the retained mark, not the victim of the side round.
void counterReactions() {
    const Vec2 from{25,40};
    const Vector3 view=Vector3Normalize({-1,-1.28f,-1});
    std::size_t peak=0;
    for (auto kind:{Reaction::Unhook,Reaction::Brace,Reaction::Sidestep,Reaction::Overload}) {
        for (int stride:{1,3}) {
            State s{}; s.seed=24017; s.tick=203;
            auto& e=s.enemies[s.enemyCount++];
            e.id=kind==Reaction::Overload ? 3u : 300003u;
            e.kind=kind==Reaction::Unhook ? EnemyKind::Warden : EnemyKind::Elite;
            e.action=EnemyAction::Recover; e.hp=102; e.yaw=PI; e.radius=1.08f;
            const float distance=kind==Reaction::Brace ? 1.05f : kind==Reaction::Unhook ? 3.f :
                                 kind==Reaction::Sidestep ? 7.f : 0.f;
            const Vec2 to=from+Vec2{distance,0};
            // A later snapshot can already have moved the body. Trace tier
            // and slam owner must never be used as the release position.
            e.pos=kind==Reaction::Unhook ? to+Vec2{.51f,0} : Vec2{78,31};
            s.events[s.eventCount++]={EventKind::Trigger,Element::Fire,from,to,float(kind),2,e.id};
            Fx fx;
            Image shot,again;
            fx.update(s,0.f,2); shot.draw(fx);
            fx.update(s,0.f,2); again.draw(fx); shot.compare(again);
            fx.reset(); fx.update(s,0.f,2); again.draw(fx); shot.compare(again);
            Enemy guard=e; guard.pos=to;
            const auto socket=monsterMuzzle(guard,float(s.tick)*TickDt);
            const Vector3 sight{to.x,monsterHeight(e)*.57f,to.z};
            s.eventCount=0;
            e.id=12; e.pos={81,82}; e.kind=EnemyKind::Boss;
            for (int k=0;k<=42;k+=stride) {
                if (k) { s.tick+=unsigned(stride); fx.update(s,stride*TickDt,2); }
                shot.draw(fx);
                peak=std::max(peak,shot.triangles());
                REQUIRE(shot.opaque.vertices.empty() && shot.smoke.vertices.empty() && fx.kick()==0.f);
                if (k==0) { again.draw(fx,{0,-1,0}); again.draw(fx,{0,0,0}); }
                if (k>12) continue;
                REQUIRE(shot.triangles()>0);
                if (kind==Reaction::Unhook || kind==Reaction::Brace) {
                    REQUIRE(shot.lights.size()==1);
                    const auto light=shot.lights.front().pos;
                    if (kind==Reaction::Unhook) REQUIRE(same(light,socket));
                    else REQUIRE(floorRadius(light,to)<.01f);
                    float span=0;
                    for (const auto& v:shot.glow.vertices) if (v.color.a>64)
                        span=std::max(span,std::abs(v.pos.z-light.z));
                    // The broken shield separates. The piston jaws close.
                    if (k==0) REQUIRE(kind==Reaction::Unhook ? span<.95f : span>2.f);
                    if (k==12) REQUIRE(kind==Reaction::Unhook ? span>1.3f : span<1.6f);
                } else {
                    REQUIRE(shot.lights.empty());
                    for (const auto& v:shot.glow.vertices) {
                        if (kind==Reaction::Overload) {
                            REQUIRE(v.pos.y>2.3f && floorRadius(v.pos,to)<.85f);
                        } else {
                            // Neither a second rail nor another hit in the
                            // open middle of the existing Lock-On sight.
                            const auto delta=v.pos-sight;
                            const float d=Vector3Length(delta-view*Vector3DotProduct(delta,view));
                            REQUIRE(d>1.12f && d<3.3f);
                        }
                    }
                }
            }
            REQUIRE(!shot.triangles() && shot.lights.empty());
        }
    }
    REQUIRE(peak<120);
    std::printf("Counter contacts and district trace at 20/60 Hz, peak %zu triangles, no impulse\n",peak);
}

void retainedSight() {
    // A moving mark changes array index as an earlier corpse disappears.
    // Compare with a stationary mark already at the same final position.
    const auto shot=[](Vec2 start,unsigned id) {
        State s{}; s.seed=24017; s.tick=87;
        auto& p=s.players[1];
        p.active=true; p.diver=Diver::Sable; p.focus=212; p.trait=50; p.pos={74,29};
        s.enemyCount=2;
        auto& mark=s.enemies[1]; mark.id=p.focus; mark.kind=EnemyKind::Elite;
        mark.hp=75; mark.pos=start; mark.radius=1.08f;
        s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,p.pos,mark.pos,float(Reaction::Sidestep),1,mark.id};
        Fx fx; fx.update(s,0.f,1);
        s.eventCount=0; s.tick+=6; s.enemyCount=id?1:0;
        s.enemies[0]=mark; s.enemies[0].id=id; s.enemies[0].pos={69.5f,33.5f};
        fx.update(s,6*TickDt,1);
        Image img; img.draw(fx);
        return img;
    };
    const auto moving=shot({69,34},212);
    moving.compare(shot({69.5f,33.5f},212));
    const auto lost=shot({69,34},213);
    REQUIRE(lost.triangles()>0 && lost.triangles()<moving.triangles());
    lost.compare(shot({69,34},0)); // Recycled index and absent mark look identical.
    std::puts("Held sight follows only the retained ID");
}

void traceTiers() {
    // A tier is a bounded integer in id, distinct from an enemy index.
    Image frame;
    for (unsigned level=0;level<=maxHeat+1;++level) {
        State s{}; s.tick=11;
        s.events[s.eventCount++]={EventKind::Trigger,Element::Fire,{30,30},{30,30},float(Reaction::Overload),2,level};
        Fx fx; fx.update(s,0.f); frame.draw(fx);
        REQUIRE(frame.triangles()<=20 && frame.lights.empty());
        if (level && level<=maxHeat) {
            REQUIRE(frame.triangles()>0);
            const auto bright=std::count_if(frame.glow.vertices.begin(),frame.glow.vertices.end(),
                [](const Vertex& v){return v.color.a>100;});
            REQUIRE(bright==6*(int(level)+2)); // Lit teeth and the two strokes of the rising notch.
        } else REQUIRE(!frame.triangles());
    }
    std::puts("All trace tiers and invalid IDs verified");
}

void counterCrowd() {
    State s{}; s.seed=24017; s.tick=137;
    const Vec2 p{36,40};
    const auto push=[&](Reaction r,int slot,Vec2 to,unsigned id=0u) {
        s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,p,to,float(r),slot,id};
    };
    push(Reaction::Unhook,0,p+Vec2{2,0},101);
    push(Reaction::Brace,1,p,102); // Coincident press and mark.
    push(Reaction::Sidestep,2,p+Vec2{-5,0},103);
    push(Reaction::Unhook,3,p+Vec2{0,2},104);
    push(Reaction::Overload,0,p,1);
    const int counters=s.eventCount;
    Fx isolated; isolated.update(s,0.f);
    auto& slam=s.hazards[s.hazardCount++];
    slam.kind=HazardKind::Slam; slam.pos=p; slam.radius=2.45f; slam.duration=1; slam.phase=.83f;
    auto& beam=s.hazards[s.hazardCount++];
    beam.kind=HazardKind::Beam; beam.pos=p-Vec2{4,1}; beam.to=p+Vec2{5,1};
    beam.radius=.52f; beam.duration=1; beam.phase=.74f;
    push(Reaction::Cadence,0,p);
    push(Reaction::Bastion,1,p);
    push(Reaction::Wire,0,p+Vec2{3,1});
    push(Reaction::Mortar,3,p);
    while (s.eventCount<MaxEvents) {
        const int i=s.eventCount;
        push(Reaction::Echo,i%MaxPlayers,p+Vec2{float(i%17),float(i%11)});
    }
    Image before,after,solo,full,control;
    const int split=drawDangerRims(before.glow,s);
    REQUIRE(split>0 && std::size_t(split)<before.glow.vertices.size());
    Fx with,without;
    with.update(s,0.f);
    for (int i=0;i<counters;++i) s.events[i].value=-1.f;
    without.update(s,0.f);
    REQUIRE(drawDangerRims(after.glow,s)==split); before.compare(after);
    s.eventCount=0;
    State empty{}; empty.seed=s.seed;
    std::size_t peak=0;
    for (int i=0;i<42;++i) {
        solo.draw(isolated); full.draw(with); control.draw(without);
        REQUIRE(full.triangles()==control.triangles()+solo.triangles());
        REQUIRE(full.lights.size()==control.lights.size()+solo.lights.size());
        REQUIRE(with.kick()==0.f && solo.triangles()<400 && solo.lights.size()<=3);
        if (i<9) REQUIRE(solo.triangles()>150 && solo.lights.size()==3);
        peak=std::max(peak,solo.triangles());
        empty.tick=++s.tick;
        isolated.update(empty,TickDt); with.update(s,TickDt); without.update(s,TickDt);
    }
    REQUIRE(!solo.triangles()); full.compare(control);
    std::printf("Four counters and trace survived %d events with danger rims intact, peak +%zu triangles\n",
                MaxEvents,peak);
}

// Stolen hardware uses event-time coordinates, even after an owner leaves or a
// target ID is recycled. These scenes contain no adjacent Hit or Dash to lean on.
bool litAt(const Image& img,Vec2 pos,float tolerance) {
    return std::any_of(img.glow.vertices.begin(),img.glow.vertices.end(),[&](const Vertex& v) {
        return v.color.a>56 && floorRadius(v.pos,pos)<tolerance;
    });
}

void relayContacts() {
    static_assert(unsigned(Reaction::Sever)==30 && unsigned(Reaction::Blackout)==31);
    const Vec2 boss{52,41};
    std::size_t peak=0;
    for (auto kind:{Reaction::Sever,Reaction::Blackout}) for (unsigned id:{1u,2u}) {
        const bool final=kind==Reaction::Blackout;
        const Vec2 source=boss+Vec2{id==1?-4.75f:4.75f,0};
        for (int stride:{1,3}) {
            State s{}; s.tick=171; s.seed=24017;
            // An unrelated body can own the same numerical ID. Neither
            // a late actor snapshot nor a disconnect can move the cut.
            auto& e=s.enemies[s.enemyCount++]; e.id=id; e.pos={87,91};
            e.kind=EnemyKind::Raider; e.action=EnemyAction::Recover; e.hp=44;
            s.events[s.eventCount++]={EventKind::Trigger,Element::Corruption,source,boss,float(kind),3,id};
            Fx fx; Image shot,again;
            fx.update(s,0.f,3); shot.draw(fx);
            fx.update(s,0.f,3); again.draw(fx); shot.compare(again);
            fx.reset(); fx.update(s,0.f,3); again.draw(fx); shot.compare(again);
            s.eventCount=0; s.enemyCount=0; s.grid.relays=3;
            float previous=0.f,contact=0.f;
            for (int k=0;k<=42;k+=stride) {
                if (k) { s.tick+=unsigned(stride); fx.update(s,float(stride)*TickDt,3); }
                shot.draw(fx);
                peak=std::max(peak,shot.triangles());
                REQUIRE(shot.opaque.vertices.empty() && shot.smoke.vertices.empty() && fx.kick()==0.f);
                REQUIRE(shot.lights.size()<=1);
                if (k>=(final?38:26)) REQUIRE(!shot.triangles() && shot.lights.empty());
                if (k==0 || k==12) {
                    again.draw(fx,{0,-1,0}); again.draw(fx,{0,0,0});
                    again.draw(fx,{-1,0,0});
                }
                if (k<=18) {
                    REQUIRE(shot.triangles()>0 && shot.lights.size()==1);
                    const auto lamp=shot.lights.front();
                    REQUIRE(lamp.radius<3.4f && lamp.intensity<1.5f);
                    const float distance=floorRadius(lamp.pos,source);
                    REQUIRE(std::abs(lamp.pos.z-source.z)<.001f);
                    if (!k) REQUIRE(distance<.001f && litAt(shot,source) && litAt(shot,boss));
                    if (k && k<=10) REQUIRE(distance>previous);
                    if (k>=10) REQUIRE(floorRadius(lamp.pos,boss)<.001f);
                    previous=distance;
                }
                float span=0.f;
                bool farSide=false;
                for (const auto& v:shot.glow.vertices) {
                    REQUIRE(v.pos.y>.18f && v.pos.y<6.2f && floorRadius(v.pos,boss)<6.5f);
                    if (v.color.a<60) continue;
                    span=std::max(span,floorRadius(v.pos,boss));
                    farSide|=dot(Vec2{v.pos.x,v.pos.z}-boss,source-boss)<-4.75f;
                }
                if (k==12) {
                    REQUIRE(farSide==final && span>1.8f && span<3.6f);
                    contact=span;
                }
                if (k==18) REQUIRE(span>contact+.38f);
            }
        }
    }
    REQUIRE(peak<360);
    std::printf("Sever and Blackout on both relay IDs at 20/60 Hz, peak %zu triangles\n",peak);
}

void relayDelivery() {
    const Vec2 boss{40,45},left{36,45},right{44,45};
    const Event first{EventKind::Trigger,Element::Fire,left,boss,float(Reaction::Sever),0,1};
    const Event last{EventKind::Trigger,Element::Arc,right,boss,float(Reaction::Blackout),1,2};
    State s{}; s.tick=77; s.seed=24017;
    s.room=RoomCount-1; s.depth=4; s.grid.taken=8; s.grid.relays=3; s.remaining=1;
    const auto draw=[](const State& frame) {
        Fx fx; fx.update(frame,0.f); Image img; img.draw(fx); return img;
    };
    // A late guest sees the settled hardware. Snapshot bits never invent
    // a missed cut. The final trigger still works by itself after loss.
    REQUIRE(!draw(s).triangles());
    for (auto e:{first,last}) {
        const float invalid=std::numeric_limits<float>::quiet_NaN();
        for (auto id:{0u,3u,256u,~0u}) {
            auto bad=e; bad.id=id; s.events[s.eventCount++]=bad;
        }
        for (int slot:{-1,MaxPlayers}) {
            auto bad=e; bad.slot=slot; s.events[s.eventCount++]=bad;
        }
        auto bad=e; bad.from.x=invalid; s.events[s.eventCount++]=bad;
        bad=e; bad.to.z=invalid; s.events[s.eventCount++]=bad;
        bad=e; bad.to.z=10000.f; s.events[s.eventCount++]=bad;
        bad=e; bad.value+=.5f; s.events[s.eventCount++]=bad;
    }
    const auto invalid=draw(s); REQUIRE(!invalid.triangles() && invalid.lights.empty());
    s.eventCount=1; s.events[0]=last;
    const auto lone=draw(s);
    REQUIRE(lone.lights.size()==1 && litAt(lone,right) && !litAt(lone,left));
    s.events[1]=first; s.eventCount=2;
    const auto both=draw(s);
    REQUIRE(both.lights.size()==2 && litAt(both,left) && litAt(both,right));
    REQUIRE(both.lights[1].intensity<lone.lights[0].intensity*.8f);
    std::swap(s.events[0],s.events[1]);
    s.events[1].slot=0; s.events[s.eventCount++]=first;
    both.compare(draw(s)); // Reverse delivery, duplicate and identical seat.
    s.events[0].from=boss; s.eventCount=1;
    const auto close=draw(s); REQUIRE(close.triangles()>0 && close.lights.size()==1);
    Fx fx;
    fx.update(s,0.f); s.eventCount=0; --s.tick; fx.update(s,0.f);
    Image rewound; rewound.draw(fx); REQUIRE(!rewound.triangles() && rewound.lights.empty());
    std::puts("Both relay cuts survive coalescing, loss, duplicate and invalid triggers");
}

void relayCrowd() {
    State s{}; s.tick=12; s.seed=24017;
    const Vec2 p{31,42};
    for (auto& diver:s.players) { diver.active=true; diver.pos=p; }
    s.hazards[s.hazardCount++]={41,HazardKind::Slam,Element::Fire,p,p,{},2.45f,.8f,1.f,true};
    s.hazards[s.hazardCount++]={42,HazardKind::Beam,Element::Arc,p-Vec2{6,0},p+Vec2{6,0},{},.65f,.7f,1.f,true};
    s.events[s.eventCount++]={EventKind::Trigger,Element::Fire,p-Vec2{4,0},p,float(Reaction::Sever),1,2};
    s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,p+Vec2{4,0},p,float(Reaction::Blackout),0,1};
    s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,p-Vec2{2,0},p+Vec2{2,0},float(Reaction::Wire),2};
    while (s.eventCount<MaxEvents) {
        const int i=s.eventCount;
        const auto kind=i%2 ? Reaction::Mortar : Reaction::Echo;
        s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,p,p+Vec2{float(i%7),float(i%13)},float(kind),i%4};
    }
    Fx with,control;
    Image before,after,a,b;
    const int split=drawDangerRims(before.glow,s);
    with.update(s,0.f);
    s.events[0].value=s.events[1].value=-1.f; control.update(s,0.f);
    REQUIRE(drawDangerRims(after.glow,s)==split && split>0); before.compare(after);
    s.eventCount=0;
    std::size_t peak=0;
    for (int k=0;k<=40;++k) {
        a.draw(with); b.draw(control);
        REQUIRE(a.triangles()>=b.triangles() && with.kick()==control.kick());
        peak=std::max(peak,a.triangles()-b.triangles());
        if (k<=15) REQUIRE(a.lights.size()==b.lights.size()+2 && a.triangles()>b.triangles());
        if (!k) REQUIRE(litAt(a,p-Vec2{4,0}) && litAt(a,p+Vec2{4,0}));
        if (k>=38) a.compare(b);
        ++s.tick; with.update(s,TickDt); control.update(s,TickDt);
    }
    REQUIRE(peak<530);
    std::printf("Two relay cuts under %d events, slam and beam intact, peak +%zu triangles\n",MaxEvents,peak);
}

void hardwareCover() {
    const Vec2 p{45,40};
    for (auto kind:{Reaction::Wire,Reaction::Sever,Reaction::Blackout}) for (int owner:{0,1}) {
        const Vec2 reach=kind==Reaction::Wire ? Vec2{2,0} : Vec2{8,0};
        State s{}; s.players[0].active=true; s.players[0].pos=p;
        s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,p-reach,p+reach,float(kind),owner,
                                  kind==Reaction::Wire?0u:1u};
        Fx fx; fx.update(s,0.f);
        // From directly above, a long conductor crosses the torso at the
        // midpoint. Hide just that section, preserving both live ends.
        Image frame; frame.draw(fx,{0,-1,0});
        int masked=0;
        for (const auto& v:frame.glow.vertices) if (floorRadius(v.pos,p)<.14f) {
            REQUIRE(!v.color.a);
            ++masked;
        }
        REQUIRE(masked>0 && litAt(frame,p-reach) && litAt(frame,p+reach));
    }
    std::puts("Local and teammate conductors leave the diver clear");
}

void wireWindow() {
    const Vec2 a{42,32},b{45.5f,30.5f};
    for (int hz:{20,50,60,240}) {
        State s{}; s.seed=24017; s.tick=97;
        s.events[s.eventCount++]={EventKind::Trigger,Element::Fire,a,b,float(Reaction::Wire),3};
        Fx fx; Image shot,again;
        fx.update(s,0.f,3); shot.draw(fx);
        fx.update(s,0.f,3); again.draw(fx); shot.compare(again);
        s.eventCount=0;
        const int steps=hz*6/5;
        for (int i=0;i<steps;++i) {
            REQUIRE(shot.triangles()>0 && shot.triangles()<120 && shot.lights.size()==1);
            REQUIRE(litAt(shot,a) && litAt(shot,b) && litAt(shot,(a+b)*.5f,.14f));
            REQUIRE(fx.kick()==0.f);
            float first=0.f,last=0.f;
            for (const auto& v:shot.glow.vertices) {
                const Vec2 p{v.pos.x,v.pos.z};
                const float u=std::clamp(dot(p-a,b-a)/lengthSq(b-a),0.f,1.f);
                REQUIRE(dist(p,a+(b-a)*u)<.21f && v.pos.y<1.09f);
                if (v.color.r>220 && v.color.g>220 && v.color.b<235 && v.color.a>64) {
                    if (dist(p,a)<.18f) first=std::max(first,v.pos.y);
                    if (dist(p,b)<.18f) last=std::max(last,v.pos.y);
                }
                // The entire idle filament between the two porcelain posts
                // stays taut, including on the very last fractional frame.
                if (u>.07f && u<.93f && v.color.a>56) {
                    REQUIRE(dist(p,a+(b-a)*u)<.031f && std::abs(v.pos.y-.903f)<.031f);
                }
            }
            REQUIRE(first>1.f && last>1.f);
            // Include fractional frames on unchanged ticks.
            s.tick=97+unsigned((i+1)*60/hz);
            fx.update(s,1.f/hz,3); shot.draw(fx);
        }
        REQUIRE(!shot.triangles() && shot.lights.empty());
    }
    std::puts("Clipped fence endpoints through exactly 1.2 seconds at 20/50/60/240 Hz verified");
}

void wireTrips() {
    // A chain already has its own bolt. Inspect the line away from that
    // bolt in a side view, including a trip on the placement tick.
    const Vec2 a{41,37},b{45,37};
    const auto bend=[&](Event chain,int delay,int after) {
        State s{}; s.seed=24017; s.tick=900;
        s.events[s.eventCount++]={EventKind::Trigger,Element::Fire,a,b,float(Reaction::Wire),1};
        Fx fx;
        if (delay) {
            fx.update(s,0.f); s.eventCount=0; s.tick+=unsigned(delay);
        }
        s.events[s.eventCount++]=chain;
        fx.update(s,float(delay)*TickDt);
        s.eventCount=0; s.tick+=unsigned(after);
        fx.update(s,float(after)*TickDt);
        Image img; img.draw(fx,{0,0,-1});
        float offset=0.f;
        for (const auto& v:img.glow.vertices) {
            if (v.pos.x<a.x+.45f || v.pos.x>b.x-.45f || v.color.a<32 ||
                std::abs(v.pos.z-a.z)>.001f) continue;
            offset=std::max(offset,std::abs(v.pos.y-.903f));
        }
        return offset;
    };
    const Event trip{EventKind::Chain,Element::Arc,{43,37.0078125f},{43,37.72f},24.f,1,811};
    for (int delay:{0,31}) {
        const float initial=bend(trip,delay,0), halfway=bend(trip,delay,6);
        REQUIRE(initial>.12f && halfway>.055f && halfway<initial);
        REQUIRE(bend(trip,delay,12)<.031f);
    }
    for (int k=0;k<4;++k) {
        Event other=trip;
        if (k==0) other.slot=2;
        if (k==1) other.value=38.f;
        if (k==2) other.from.z+=.32f;
        if (k==3) other.element=Element::Fire;
        REQUIRE(bend(other,3,0)<.031f);
    }
    REQUIRE(bend(trip,71,1)==0.f); // A trip never extends the original window.
    std::puts("Arc line kinks only on a matching trip and settles without extending its lifetime");
}

void driveReactions() {
    const Vec2 a{28,34}, b{31,37};
    const std::array<Reaction,driveCount> kinds{{Reaction::Wire,Reaction::Mortar,Reaction::Graft,
                                                Reaction::Lens,Reaction::Hunter,Reaction::Vortex}};
    std::array<Color,driveCount> colours{};
    Image shot,again;
    std::size_t peak=0;
    for (int i=0;i<driveCount;++i) {
        const auto kind=kinds[i];
        for (int stride:{1,3}) {
            State s{}; s.seed=24017; s.tick=93; s.enemyCount=1;
            auto& e=s.enemies[0]; e.id=84976; e.kind=EnemyKind::Raider; e.hp=90.f;
            e.pos=kind==Reaction::Graft?a:b;
            auto& p=s.players[2]; p.active=true; p.pos={75,67};
            s.events[s.eventCount++]={EventKind::Trigger,stride==1?Element::Arc:Element::Fire,
                                       a,b,float(kind),2,kind==Reaction::Wire?0:e.id};
            Fx fx; fx.update(s,0.f,2); shot.draw(fx);
            fx.update(s,0.f,2); again.draw(fx); shot.compare(again);
            s.eventCount=0; p={}; e.pos={81,82}; e.kind=EnemyKind::Boss;
            for (int k=0;k<=78;k+=stride) {
                if (k) s.tick+=unsigned(stride);
                fx.update(s,k?stride*TickDt:0.f,2); shot.draw(fx);
                peak=std::max(peak,shot.triangles());
                REQUIRE(shot.opaque.vertices.empty() && shot.smoke.vertices.empty() && fx.kick()==0.f);
                REQUIRE(shot.lights.size()<=1);
                if (k<=6) REQUIRE(shot.triangles()>0 && shot.lights.size()==1);
                if (k==0) {
                    const auto& lamp=shot.lights.front();
                    if (stride==1) colours[i]=lamp.color;
                    else REQUIRE(same(colours[i],lamp.color));
                    if (kind==Reaction::Lens) {
                        REQUIRE(shot.contains({a.x,.77f,a.z}));
                        REQUIRE(shot.contains({b.x,monsterHeight(EnemyKind::Raider)*.57f,b.z},.05f));
                    }
                    if (kind==Reaction::Graft) REQUIRE(floorRadius(lamp.pos,a)<.01f);
                    if (kind==Reaction::Hunter) REQUIRE(floorRadius(lamp.pos,a)<.01f);
                    again.draw(fx,{0,-1,0}); again.draw(fx,{0,0,0});
                }
                if (k==12) {
                    REQUIRE(shot.lights.size()==1);
                    const auto& lamp=shot.lights[0];
                    if (kind==Reaction::Hunter) REQUIRE(floorRadius(lamp.pos,b)<.02f);
                    if (kind==Reaction::Graft) REQUIRE(floorRadius(lamp.pos,b)<dist(a,b)*.5f);
                }
                if (k<=12 && (kind==Reaction::Mortar || kind==Reaction::Vortex || kind==Reaction::Graft)) {
                    const float r=kind==Reaction::Mortar?2.5f:kind==Reaction::Vortex?4.5f:5.f;
                    float extent=0;
                    for (const auto& v:shot.glow.vertices) extent=std::max(extent,floorRadius(v.pos,b));
                    REQUIRE(extent>=r-.04f && extent<r+.05f);
                }
            }
            REQUIRE(!shot.triangles() && shot.lights.empty());
        }
        for (int j=0;j<i;++j) REQUIRE(!same(colours[i],colours[j]));
        // A real drive ID can coincide with an enemy ID. Both directions
        // should carry the matching ink all the way to the published receiver.
        for (auto transfer:{Reaction::RaidStart,Reaction::DriveWon}) {
            const bool won=transfer==Reaction::DriveWon;
            State s{}; s.seed=24017; s.tick=86;
            s.enemyCount=1; s.enemies[0].id=unsigned(i); s.enemies[0].kind=EnemyKind::Boss;
            s.enemies[0].pos={78,82};
            const Vec2 start=won?b:a, end=won?a:b;
            s.events[s.eventCount++]={EventKind::Trigger,Element::Corruption,start,end,float(transfer),1,unsigned(i)};
            Fx fx; fx.update(s,0.f); shot.draw(fx);
            REQUIRE(shot.lights.size()==1 && same(shot.lights[0].color,colours[i]));
            REQUIRE(floorRadius(shot.lights[0].pos,start)<.01f);
            fx.update(s,0.f); again.draw(fx); shot.compare(again);
            s.eventCount=0;
            float distance=dist(start,end);
            for (int j=1;j<=20;++j) {
                s.tick+=3; fx.update(s,3.f*TickDt); shot.draw(fx);
                REQUIRE(fx.kick()==0.f && shot.lights.size()<=1);
                peak=std::max(peak,shot.triangles());
                if (!shot.lights.empty()) {
                    const auto& lamp=shot.lights[0];
                    REQUIRE(same(lamp.color,colours[i]) && floorRadius(lamp.pos,end)<=distance+.001f);
                    distance=floorRadius(lamp.pos,end);
                }
            }
            REQUIRE(distance<.01f && !shot.triangles() && shot.lights.empty());
        }
    }
    REQUIRE(peak<300);
    State s{}; s.tick=35;
    for (unsigned id:{unsigned(Drive::None),256u,~0u}) for (auto r:{Reaction::RaidStart,Reaction::DriveWon})
        s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,a,b,float(r),0,id};
    s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,a,b,float(Reaction::Wire)+.5f,0};
    s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,a,b,float(Reaction::Lens),-1};
    const auto invalid=std::numeric_limits<float>::quiet_NaN();
    s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,a,{invalid,0},float(Reaction::Mortar),0};
    Fx fx; fx.update(s,0.f); shot.draw(fx); REQUIRE(!shot.triangles() && shot.lights.empty());
    ++s.tick; s.eventCount=1;
    s.events[0]={EventKind::Trigger,Element::Arc,a,b,float(Reaction::Lens),0,0};
    fx.update(s,0.f); shot.draw(fx);
    REQUIRE(litAt(shot,a) && !litAt(shot,b,.15f));
    // A blocked return may have no horizontal travel at all.
    s.events[0].to=a; s.tick=0; fx.update(s,0.f); shot.draw(fx);
    REQUIRE(litAt(shot,a) && shot.lights.size()==1);
    std::printf("Six drives, both raid directions and untargeted deflections verified, peak %zu triangles\n",peak);
}

void driveCrowd() {
    State s{}; s.tick=25; s.seed=24017;
    const Vec2 center{34,39};
    auto& h=s.hazards[s.hazardCount++];
    h.kind=HazardKind::Slam; h.radius=2.5f; h.phase=.91f; h.pos=center; h.duration=1.f;
    Image before,after,shot;
    const int split=drawDangerRims(before.glow,s);
    for (int i=0;i<MaxPlayers*8;++i) {
        const Vec2 p=center+Vec2{float(i%8),float(i/8)};
        s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,p,p+Vec2{.55f,.42f},float(Reaction::Wire),i%MaxPlayers};
    }
    s.events[s.eventCount++]={EventKind::Trigger,Element::Fire,center,center,float(Reaction::DriveWon),2,0};
    while (s.eventCount<MaxEvents) {
        const int i=s.eventCount;
        s.events[s.eventCount++]={EventKind::Trigger,Element::Fire,center,center,float(Reaction::Mortar),i%MaxPlayers};
    }
    Fx fx; fx.update(s,0.f); shot.draw(fx);
    REQUIRE(drawDangerRims(after.glow,s)==split); before.compare(after);
    std::size_t peak=0;
    s.eventCount=0;
    // Ejecta and the travelling chip add geometry after their first frame.
    for (int tick=0;tick<36;++tick) {
        REQUIRE(shot.opaque.vertices.empty() && shot.smoke.vertices.empty());
        REQUIRE(shot.lights.size()<=MaxPlayers*12+2 && shot.triangles()<7500 && fx.kick()==0.f);
        peak=std::max(peak,shot.triangles());
        if (tick==35) s.hazardCount=0;
        ++s.tick; fx.update(s,TickDt); shot.draw(fx);
    }
    REQUIRE(shot.lights.size()==MaxPlayers*8+1);
    s.tick+=35; fx.update(s,35.f*TickDt); shot.draw(fx);
    REQUIRE(shot.lights.size()==MaxPlayers*8);
    for (int i=0;i<MaxPlayers*8;++i) REQUIRE(litAt(shot,s.events[i].from) && litAt(shot,s.events[i].to));
    ++s.tick; fx.update(s,TickDt); shot.draw(fx); REQUIRE(!shot.triangles() && shot.lights.empty());
    std::printf("Full event batch preserved 32 fences, raid handoff and hostile slam, %zu triangles\n",peak);
}

void movingRecipient() {
    State s{}; s.tick=104; s.seed=24017;
    auto& p=s.players[1]; p.active=true; p.pos={36,41};
    const Vec2 pad{30,40};
    s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,pad,p.pos,float(Reaction::DriveWon),1,unsigned(Drive::Graft)};
    Fx fx; Image shot;
    fx.update(s,0.f); shot.draw(fx);
    REQUIRE(shot.lights.size()==2);
    const Color prize=shot.lights.back().color;
    const auto chip=[&] {
        ++s.tick; fx.update(s,TickDt); shot.draw(fx);
        for (const auto& l:shot.lights) if (same(l.color,prize)) return l.pos;
        failed("missing reward chip",__LINE__);
    };
    s.eventCount=0;
    for (int i=0;i<39;++i) {
        p.pos.x+=.12f;
        const auto here=chip();
        if (i>=35) REQUIRE(floorRadius(here,p.pos)<.01f);
    }
    const auto last=p.pos;
    p.active=false; REQUIRE(floorRadius(chip(),last)<.01f);
    p.active=true; p.pos.x+=1.5f;
    REQUIRE(floorRadius(chip(),last)<.01f);
    std::puts("Moving operator receives the chip, replacement seat cannot redirect it");
}

void snapshotStatus() {
    State s{}; s.seed=24017; s.tick=41; s.enemyCount=2;
    auto& p=s.players[1]; p.active=true; p.pos={33,35}; p.diver=Diver::Sable;
    auto& e=s.enemies[1]; e.pos={40,35}; e.kind=EnemyKind::Elite; e.id=7101234;
    e.radius=1.08f; e.hp=e.maxHp=100.f;
    Fx fx; Image empty,live,again;
    const auto update=[&](Image& img) { fx.update(s,0.f,1); img.draw(fx); };
    update(empty);
    p.shield=1.f; update(live);
    REQUIRE(live.triangles()>empty.triangles()+30 && live.triangles()<120);
    live.compareLights(empty);
    p.shield=0; update(again); again.compare(empty);
    p.focus=e.id;
    std::size_t prev=empty.triangles();
    for (int i=1;i<=3;++i) {
        p.trait=float(i*25); update(live);
        REQUIRE(live.triangles()>prev); prev=live.triangles();
    }
    std::swap(s.enemies[0],s.enemies[1]); update(again); again.compare(live);
    s.enemies[0].action=EnemyAction::Dead; update(again); again.compare(empty);
    s.enemies[0].action=EnemyAction::Idle; s.enemies[0].id=9; update(again); again.compare(empty);
    p.focus=0; p.trait=0;
    constexpr Color inks[]={{92,229,252,255},{179,239,90,255},{202,128,255,255},{255,101,83,255}};
    for (int i=0;i<4;++i) {
        auto& elite=s.enemies[0]; elite.affix=Affix(i+1); p.afflictions[i]=1.f;
        update(live);
        bool onPlayer=false,onEnemy=false;
        for (const auto& v:live.glow.vertices) {
            const Color a=v.color,b=inks[i];
            if (!a.a || a.r!=b.r || a.g!=b.g || a.b!=b.b) continue;
            onPlayer|=floorRadius(v.pos,p.pos)<1.3f;
            onEnemy|=floorRadius(v.pos,elite.pos)<1.7f;
        }
        REQUIRE(onPlayer && onEnemy);
        p.afflictions[i]=0.f; elite.affix=Affix::None;
        update(again); again.compare(empty);
    }
    p.diver=Diver::Vesper; update(empty);
    p.trait=75.f; update(live);
    REQUIRE(live.triangles()>empty.triangles()); live.compareLights(empty);
    std::puts("Barrier, blade charge, target ID and four matching curse signatures verified");
}

void newThreats() {
    State s{}; s.tick=60; s.seed=24017;
    auto& h=s.hazards[0]; s.hazardCount=1;
    h={214,HazardKind::Slam,Element::Arc,{22,31},{22,31},{},2.8f,.5f,.65f,false};
    Fx fx; Image img;
    fx.update(s,0); img.draw(fx);
    REQUIRE(!img.opaque.vertices.empty() && img.lights.size()==1);
    REQUIRE(img.lights[0].color.b>img.lights[0].color.r);
    float edge=0;
    for (const auto& v:img.glow.vertices) {
        edge=std::max(edge,floorRadius(v.pos,h.pos));
        REQUIRE(v.color.r<=v.color.b);
    }
    REQUIRE(std::abs(edge-h.radius)<.001f);
    Geo mixed,alone;
    drawDangerRims(mixed,s); REQUIRE(mixed.vertices.empty());
    h.hostile=true; drawDangerRims(alone,s);
    s.hazards[1]=h; s.hazards[1].hostile=false; ++s.hazardCount;
    drawDangerRims(mixed,s);
    REQUIRE(!alone.vertices.empty() && alone.vertices.size()==mixed.vertices.size());
    for (std::size_t i=0;i<alone.vertices.size();++i) {
        const auto& a=alone.vertices[i]; const auto& b=mixed.vertices[i];
        REQUIRE(same(a.pos,b.pos) && same(a.color,b.color) && a.emission==b.emission);
    }
    s.hazardCount=0; s.enemyCount=1;
    auto& e=s.enemies[0]; e.id=80; e.pos={22,31}; e.target={29,31}; e.phase=.59f;
    e.kind=EnemyKind::Hexer; e.action=EnemyAction::Windup; e.duration=1.06f;
    fx.update(s,0); img.draw(fx);
    REQUIRE(img.lights.size()==1);
    const auto hand=monsterMuzzle(e,1.f),grenade=img.lights.front().pos;
    REQUIRE(grenade.x>hand.x+1.f && grenade.x<e.target.x-1.f && grenade.y>hand.y);
    REQUIRE(std::all_of(img.glow.vertices.begin(),img.glow.vertices.end(),
        [](const Vertex& v) { return v.pos.y>.6f; }));
    e.phase=1.f; fx.update(s,0); img.draw(fx);
    REQUIRE(floorRadius(img.lights[0].pos,e.target)<.01f);
    for (auto k:{EnemyKind::Howitzer,EnemyKind::Conduit}) {
        e.kind=k; e.phase=.59f; fx.update(s,0); img.draw(fx);
        REQUIRE(img.lights.size()==1);
        REQUIRE(img.lights.front().pos.x>e.pos.x+1.f && img.lights.front().pos.x<e.target.x-1.f);
        REQUIRE(img.lights.front().pos.y>1.f);
        e.phase=1.f; fx.update(s,0); img.draw(fx);
        REQUIRE(floorRadius(img.lights.front().pos,e.target)<.01f);
    }
    for (auto k:{EnemyKind::Warden,EnemyKind::Skater,EnemyKind::Leech}) {
        e.kind=k; e.phase=.94f; fx.update(s,0); img.draw(fx);
        REQUIRE(img.contains(monsterMuzzle(e,1.f)));
    }
    for (auto form:{BossForm::Harvester,BossForm::Widow,BossForm::Obelisk,BossForm::Whiteout,BossForm::Maelstrom}) {
        e.kind=EnemyKind::Boss; e.bossForm=form; e.radius=1.72f; e.stage=2;
        for (int k=0;k<4;++k) {
            e.pattern=k; fx.update(s,0); img.draw(fx);
            const auto socket=monsterMuzzle(e,1.f);
            REQUIRE(img.contains(socket));
            // Keep the projected lamp above raised sand when Whiteout's
            // press touches the floor. Its halo still sits on the socket.
            auto lamp=socket;
            if (form==BossForm::Whiteout && k==2) lamp.y=std::max(.32f,lamp.y);
            REQUIRE(img.lights.size()==1 && same(img.lights[0].pos,lamp));
            if (k==1 && form!=BossForm::Whiteout && form!=BossForm::Maelstrom) for (int j=-4;j<=4;++j) {
                const Vec2 end=e.pos+dir(float(j)*PI/15.f)*7.f;
                REQUIRE(img.contains({end.x,.123f,end.z},.032f));
            } else for (const auto& v:img.glow.vertices) REQUIRE(Vector3Distance(v.pos,socket)<2.8f);
        }
    }
    std::puts("Blue mine, unchanged danger pass, three floor arcs, melee sockets and five roaming bosses verified");
}


// At close range the intended target lies well short of projectile expiry.
// Every ray starts at its own simulation spawn, with an alpha-zero far end.
// A tether at the middle joins the floor to the moving bore.
void projectileGuides() {
    Image image;
    for (auto kind:{EnemyKind::Spitter,EnemyKind::Gunner,EnemyKind::Boss}) {
        for (int rig=0;rig<(kind==EnemyKind::Boss ? 4 : 1);++rig) {
            State s{}; s.tick=241; s.enemyCount=1;
            auto& e=s.enemies[0]; e.id=3701; e.kind=kind; e.bossForm=BossForm(rig);
            e.action=EnemyAction::Windup; e.pattern=1; e.stage=2; e.phase=.82f;
            e.radius=kind==EnemyKind::Boss ? 1.72f : .53f;
            e.pos={45,51}; e.yaw=.48f; e.target=e.pos+dir(e.yaw)*3.1f;
            const int half=kind==EnemyKind::Boss ? 4 : kind==EnemyKind::Gunner ? 1 : 0;
            const float range=kind==EnemyKind::Spitter ? 9.8f*2.35f :
                              kind==EnemyKind::Gunner ? 14.f : rig ? 17.f : 8.7f*2.35f;
            Fx fx;
            fx.update(s,0.f); image.draw(fx);
            const auto mid=e.pos+dir(e.yaw)*(e.radius*.5f);
            REQUIRE(image.contains({mid.x,.123f,mid.z}));
            REQUIRE(image.contains(monsterMuzzle(e,float(s.tick)*TickDt)));
            for (int j=-half;j<=half;++j) {
                const Vec2 d=dir(e.yaw+float(j)*PI/15.f);
                const Vec2 start=e.pos+d*(e.radius*.5f), end=start+d*range;
                REQUIRE(image.contains({start.x,.123f,start.z},.021f));
                REQUIRE(std::any_of(image.glow.vertices.begin(),image.glow.vertices.end(),
                    [&](const Vertex& v){ return floorRadius(v.pos,end)<.014f &&
                        std::abs(v.pos.y-.123f)<.001f && v.color.a==0; }));
            }
            REQUIRE(!image.contains({e.pos.x,.123f,e.pos.z},.07f));
        }
    }
    std::puts("Floor guides match bolt offsets, fan angles and expiry beyond the target");
}

// The Guardian has a separate shrine behind its nozzle. The other five
// forms short from their actual sockets. Sample the first isolated fork after
// the victim has been removed, before any other bank fires.
void roamingDischarge() {
    for (auto form:{BossForm::Harvester,BossForm::Widow,BossForm::Obelisk,BossForm::Whiteout,BossForm::Maelstrom}) {
        State s{}; s.tick=60; s.enemyCount=1;
        auto& e=s.enemies[0]; e.kind=EnemyKind::Boss; e.bossForm=form; e.id=5372;
        e.pos={37,39}; e.target={31,39}; e.action=EnemyAction::Dead; e.stage=2;
        const auto muzzle=monsterMuzzle(e,1.f);
        s.events[s.eventCount++]={EventKind::Kill,Element::Arc,e.target,e.pos,75.f,0,e.id};
        Fx fx;
        fx.update(s,0.f);
        s.eventCount=s.enemyCount=0; e={}; fx.update(s,.10f);
        Image img; img.draw(fx);
        // With the rig looking along +X the first tooth is 1.42 m to
        // starboard. The old shrine correction displaced X by another 1.8 m.
        REQUIRE(std::any_of(img.glow.vertices.begin(),img.glow.vertices.end(),[&](const Vertex& v) {
            return std::abs(v.pos.x-muzzle.x-.5f)<.12f && std::abs(v.pos.z-muzzle.z-1.42f)<.10f &&
                   std::abs(v.pos.y-muzzle.y)<.25f;
        }));
    }
    std::puts("Roaming boss discharges use the frozen rig socket");
}


void reactionCrowd() {
    State s{}; s.seed=24017;
    s.enemyCount=MaxEnemies; s.eventCount=MaxEvents; s.hazardCount=MaxHazards;
    for (int i=0;i<MaxPlayers;++i) {
        auto& p=s.players[i]; p.active=true; p.pos={39.f+float(i),38};
        p.shield=18; p.afflictions.fill(2.f); p.diver=Diver(i%3);
    }
    for (int i=0;i<MaxEnemies;++i) {
        auto& e=s.enemies[i]; e.id=unsigned(i+1); e.hp=100;
        e.kind=EnemyKind::Elite; e.affix=Affix(i%4+1); e.radius=1.08f;
        e.pos={44.f+float(i%16),42.f+float(i/16)};
    }
    for (int i=0;i<MaxHazards;++i) {
        auto& h=s.hazards[i]; h.id=unsigned(501+i); h.kind=HazardKind::Slam;
        h.radius=2.8f; h.phase=.86f; h.hostile=i%4==0; h.pos=s.enemies[i].pos;
    }
    Fx fx; Image img; std::size_t peak=0;
    for (int tick=0;tick<16;++tick) {
        ++s.tick;
        for (int i=0;i<MaxEvents;++i) {
            const int slot=i%MaxPlayers;
            const auto& e=s.enemies[i%MaxEnemies];
            const auto kind=i<MaxPlayers?Reaction(slot%3):Reaction(3+(i+tick)%15);
            s.events[i]={EventKind::Trigger,Element(i%3),s.players[slot].pos,e.pos,float(kind),slot,e.id};
        }
        fx.update(s,TickDt); img.draw(fx);
        peak=std::max(peak,img.triangles());
        REQUIRE(img.lights.size()<=MaxHazards/4+MaxPlayers*5+16);
    }
    REQUIRE(peak>10000 && peak<40000);
    s.players={}; s.enemyCount=s.hazardCount=s.eventCount=0;
    ++s.tick; fx.update(s,2.f); img.draw(fx);
    REQUIRE(!img.triangles() && img.lights.empty());
    std::printf("%d elites, %d hazards, %d reactions per tick, peak %zu effect triangles\n",
                MaxEnemies,MaxHazards,MaxEvents,peak);
}


void mixedScene() {
    Fx fx;
    Image image;
    State s{}; s.seed=241;
    const Vec2 center{55,57};
    for (int i=0;i<MaxPlayers;++i) {
        auto& p=s.players[i]; p.active=true; p.pos=center+dir(float(i)*1.32f)*3.f;
        p.action=i==3?Action::Down:i==2?Action::Dash:Action::Attack;
        p.combo=i%3; p.duration=i==2?.2f:.4f; p.element=Element(i%3);
        p.revive=.57f;
    }
    s.enemyCount=21;
    for (int i=0;i<s.enemyCount;++i) {
        auto& e=s.enemies[i]; e.id=unsigned(i)+1; e.kind=EnemyKind(i%(int(EnemyKind::Breaker)+1));
        e.pos=center+dir(float(i)*.34f)*5.f; e.target=center; e.radius=.75f;
        e.action=EnemyAction::Windup; e.phase=.78f; e.pattern=1;
        e.burning=i%2 ? .82f : 0.f; e.corrupted=i%3 ? 1.72f : 0.f;
    }
    s.hazardCount=14; s.pickupCount=6;
    for (int i=0;i<s.hazardCount;++i) {
        auto& h=s.hazards[i]; h.id=unsigned(i)+23; h.pos=center+dir(float(i))*2.f;
        h.to=center+dir(float(i))*6.f; h.vel=dir(float(i))*8.7f;
        h.radius=1.43f; h.duration=1.f; h.kind=HazardKind(i%7);
        h.hostile=h.kind!=HazardKind::Corruption && h.kind!=HazardKind::Fire;
    }
    for (int i=0;i<s.pickupCount;++i)
        s.pickups[i]={unsigned(i)+82,PickupKind(i%3),center+dir(float(i))*4.f};
    std::size_t peak{};
    for (int tick=0;tick<60;++tick) {
        ++s.tick;
        const float f=float(tick)/60.f;
        for (auto& p:s.players) p.phase=f;
        for (int i=0;i<s.hazardCount;++i) s.hazards[i].phase=f;
        s.eventCount=0;
        if (tick==4 || tick==19 || tick==34) {
            const Element el=Element((tick-4)/15);
            for (int i=0;i<=int(EventKind::Defeat);++i) {
                const Enemy& e=s.enemies[i%s.enemyCount];
                const auto kind=EventKind(i);
                const float value=(kind==EventKind::Cast || kind==EventKind::Blast)?4.7f:31.f;
                s.events[s.eventCount++]={kind,el,center,e.pos,value,0,e.id};
            }
        }
        fx.update(s,TickDt); image.draw(fx);
        peak=std::max(peak,image.triangles());
    }
    REQUIRE(peak>4000 && peak<60000);
    // Trigger a sustained burst flood. Fixed storage must stop growing, and
    // every transient must retire after effects stop.
    s={}; s.tick=70; s.seed=241;
    s.eventCount=MaxEvents;
    for (int i=0;i<MaxEvents;++i)
        s.events[i]={EventKind::Kill,Element(i%3),center,center+dir(float(i)),31.f,0,unsigned(i+1)};
    for (int i=0;i<8;++i) {
        ++s.tick; fx.update(s,TickDt); image.draw(fx);
        REQUIRE(image.triangles()<60000);
    }
    s.eventCount=0; s.tick+=120;
    fx.update(s,2.f); image.draw(fx);
    REQUIRE(!image.triangles() && !image.lights.size());
    s.phase=RunPhase::Travel; s.objective=center;
    fx.update(s,0.f); image.draw(fx);
    REQUIRE(image.triangles()>10 && !image.lights.empty());
    std::printf("Four-player stress scene peaked at %zu triangles, flood retired cleanly\n",peak);
}
} // namespace

int main() {
    trails();
    leechEdge();
    railFire();
    scatterFire();
    pistonHammer();
    weaponParty();
    ruptureContrast();
    hazards();
    outlawWeapons();
    warningRims();imminentRims();stackedWarnings();
    fireRelease();
    events();
    contactAndWeave();
    swarmArrival();
    partyVisibility();
    combatReadability();
    presentationClock();
    choirFall();
    moteSpells();
    moteFreeze();
    salvageFlight();
    signatures();
    signatureBounds();
    signatureContrast();
    ultimateParty();
    reactions();
    counterReactions();
    retainedSight();
    traceTiers();
    counterCrowd();
    relayContacts();
    relayDelivery();
    relayCrowd();
    hardwareCover();
    wireWindow();
    wireTrips();
    driveReactions();
    driveCrowd();
    movingRecipient();
    snapshotStatus();
    newThreats();
    projectileGuides();
    roamingDischarge();
    reactionCrowd();
    mixedScene();
    return 0;
}
