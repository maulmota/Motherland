#include "monsters.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace ml;

namespace {
int samples=0;
Enemy actor{};
[[noreturn]] void fail(const char* check,int line) {
    std::fprintf(stderr,"Guardian test %d failed: %s (form %d, action %d, pattern %d, stage %d, phase %.4f, stride %.4f)\n",
                 line,check,int(actor.bossForm),int(actor.action),actor.pattern,actor.stage,actor.phase,actor.stride);
    std::exit(1);
}
#define CHECK(expr) do { if(!(expr)) fail(#expr,__LINE__); } while(false)

bool close(Vector3 a,Vector3 b) { return Vector3LengthSqr(a-b)<1.e-7f; }
bool finite(Vector3 a) { return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z); }

struct Span {
    float bottom=10,top=-10,hot=0;
};
Span draw(Geo& g,float time=2.31f,Theme theme=Theme::Salt) {
    g.clear();
    drawMonster(g,actor,time,theme);
    ++samples;
    const bool dead=actor.action==EnemyAction::Dead;
    const bool brood=actor.kind==EnemyKind::Hound;
    const bool arriving=actor.action==EnemyAction::Idle&&actor.pattern>=0&&actor.duration>0&&actor.phase<1;
    const bool hovering=actor.bossForm==BossForm::Obelisk;
    if(dead&&actor.phase>=1.f)CHECK(g.vertices.empty());
    if(g.vertices.empty()) {
        CHECK((dead&&actor.phase>.49f)||(arriving&&actor.phase<.55f));
        return {};
    }
    CHECK(g.vertices.size()%3==0&&g.vertices.size()<=(brood?960:8000)*3);
    const auto bore=monsterMuzzle(actor,time);
    CHECK(finite(bore));
    bool socket=false;
    Span span;
    for(const auto& v:g.vertices) {
        CHECK(finite(v.pos)&&finite(v.normal));
        CHECK(std::abs(Vector3LengthSqr(v.normal)-1)<.005f);
        CHECK(v.color.a==255&&v.emission>=0&&v.emission<15);
        span.bottom=std::min(span.bottom,v.pos.y);
        span.top=std::max(span.top,v.pos.y);
        span.hot=std::max(span.hot,v.emission);
        const float x=v.pos.x-actor.pos.x,z=v.pos.z-actor.pos.z;
        CHECK(x*x+z*z<(dead?5.9f*5.9f:4.3f*4.3f));
        if(v.emission>1.8f&&close(v.pos,bore))socket=true;
    }
    CHECK(span.bottom>=-.0001f&&span.top<=5.9f);
    if(dead) {
        if(actor.phase>=.5f)CHECK(span.bottom<.052f&&span.hot==0);
    } else if(!arriving) {
        CHECK(span.top<=monsterHeight(actor)+.01f&&span.hot>1.8f);
        CHECK(span.bottom<=(hovering?1.4f:.052f));
        // Require a vertex at the actual optical centre. Proximity to a
        // neighbouring luminous trim piece can hide a detached socket.
        if(!brood)CHECK(socket);
    }
    return span;
}

void same(const Geo& a,const Geo& b) {
    CHECK(a.vertices.size()==b.vertices.size());
    for(size_t i=0;i<a.vertices.size();++i) {
        const auto& v=a.vertices[i];
        const auto& w=b.vertices[i];
        CHECK(close(v.pos,w.pos));
        CHECK(std::abs(v.emission-w.emission)<.001f);
        CHECK(v.surface==w.surface&&v.color.r==w.color.r&&v.color.g==w.color.g&&v.color.b==w.color.b);
    }
}

bool displaced(const Geo& a,const Geo& b,float distance) {
    if(a.vertices.size()!=b.vertices.size())return true;
    for(size_t i=0;i<a.vertices.size();++i)
        if(Vector3LengthSqr(a.vertices[i].pos-b.vertices[i].pos)>distance*distance)return true;
    return false;
}

void handoff(Geo& a,Geo& b,EnemyAction from,EnemyAction to) {
    actor.action=from; actor.phase=1.f; draw(a);
    actor.action=to; actor.phase=0; draw(b);
    same(a,b);
}

void phases(Geo& a,Geo& b) {
    actor.duration=.74f;
    actor.action=EnemyAction::Idle;
    actor.phase=0;
    draw(a);
    CHECK(a.vertices.empty());
    for(float t:{.16f,.29f,.416f,.522f,.62f,.88f}) {
        actor.phase=t;
        draw(a);
    }
    actor.phase=1;
    draw(a);
    actor.duration=0;
    draw(b);
    same(a,b);

    for(int stage=0;stage<3;++stage) {
        actor.stage=stage;
        for(int pattern=0;pattern<4;++pattern) {
            actor.pattern=pattern;
            handoff(a,b,EnemyAction::Idle,EnemyAction::Windup);
            handoff(a,b,EnemyAction::Windup,EnemyAction::Strike);
            handoff(a,b,EnemyAction::Strike,EnemyAction::Recover);
            handoff(a,b,EnemyAction::Recover,EnemyAction::Idle);

            // Make sure the entire attack is not just a change in heat.
            actor.action=EnemyAction::Windup;
            actor.phase=.68f;
            draw(a);
            actor.action=EnemyAction::Strike;
            actor.phase=0;
            draw(b);
            CHECK(displaced(a,b,.18f));
            actor.hurt=.13f;
            draw(a);
            CHECK(displaced(a,b,.065f));
            actor.hurt=0;
            for(auto action:{EnemyAction::Windup,EnemyAction::Strike,EnemyAction::Recover}) {
                actor.action=action;
                for(int j=0;j<8;++j) {
                    actor.phase=j/7.f;
                    actor.hurt=(j%2)*.13f;
                    draw(a,j*.412f+.372f*stage,Theme(pattern));
                }
                actor.hurt=0;
            }
        }
        if(stage==2)break;
        actor.action=EnemyAction::Idle;
        draw(a);
        actor.stage++;
        actor.action=EnemyAction::Stagger;
        actor.phase=0;
        draw(b);
        same(a,b);
        actor.phase=.5f;
        draw(b);
        CHECK(displaced(a,b,.14f));
        actor.phase=1;
        draw(b);
        CHECK(displaced(a,b,.19f));
        actor.action=EnemyAction::Idle;
        draw(a);
        same(a,b);
    }
    actor.action=EnemyAction::Dead;
    actor.target=actor.pos+Vec2{2,3};
    for(int j=0;j<=20;++j) {
        actor.phase=j*.05f;
        draw(a);
    }
}

std::vector<Vector3> footprints(const Geo& g) {
    std::vector<Vector3> result;
    for(const auto& v:g.vertices) {
        if(v.pos.y>.014f)continue;
        if(std::none_of(result.begin(),result.end(),[&](Vector3 p){return close(p,v.pos);}))
            result.push_back(v.pos);
    }
    return result;
}

void locomotion(Geo& a,Geo& b) {
    actor.action=EnemyAction::Idle;
    actor.phase=actor.stride=0;
    actor.pos=actor.vel={};
    actor.stage=0;
    actor.yaw=0;
    actor.pattern=0;
    draw(a);
    if(actor.bossForm==BossForm::Widow)CHECK(footprints(a).size()==8);
    actor.action=EnemyAction::Chase;
    actor.vel={1,0};
    draw(a);
    actor.stride=25.6f;
    draw(b);
    same(a,b);
    for(int j=0;j<20;++j) {
        actor.stride=.203f*j;
        actor.pos={};
        auto span=draw(a);
        if(actor.bossForm==BossForm::Harvester) {
            // Both axles must touch the floor on both sides throughout a turn.
            unsigned quadrant=0;
            for(const auto& v:a.vertices)if(v.pos.y<.052f&&std::abs(v.pos.z)>.78f)
                quadrant |= 1u<<((v.pos.x>0?1:0)+(v.pos.z>0?2:0));
            CHECK(quadrant==15);
        } else if(actor.bossForm==BossForm::Widow) {
            const auto before=footprints(a);
            actor.stride+=.01f;
            actor.pos.x=.01f;
            draw(b);
            const auto after=footprints(b);
            int fixed=0;
            for(auto foot:before)
                if(std::any_of(after.begin(),after.end(),[&](Vector3 p){return close(p,foot);}))++fixed;
            CHECK(fixed>=4);
        } else CHECK(span.bottom>.25f);
    }
    actor.pos=actor.vel={};
    actor.action=EnemyAction::Strike;
    actor.phase=0;
    if(actor.bossForm==BossForm::Obelisk)CHECK(draw(a).bottom<.04f);
    actor.pattern=1;
    draw(a);
    const auto bore=monsterMuzzle(actor,2.31f);
    actor.pos={62,53}; actor.yaw=1.57079633f;
    draw(b,2.31f,Theme::Graveyard);
    auto rotate=[](Vector3 v){return Vector3{62-v.z,v.y,53+v.x};};
    CHECK(close(rotate(bore),monsterMuzzle(actor,2.31f)));
    CHECK(a.vertices.size()==b.vertices.size());
    for(size_t i=0;i<a.vertices.size();++i)CHECK(close(rotate(a.vertices[i].pos),b.vertices[i].pos));
}

void extraBeats(Geo& a,Geo& b) {
    actor.action=EnemyAction::Strike;
    actor.pos=actor.vel={};
    actor.pattern=3;
    actor.stage=2;
    actor.yaw=0;
    actor.phase=0;
    draw(a);
    if(actor.bossForm==BossForm::Harvester) {
        // The paired plow tips touch down only as the axle stops.
        auto teeth=[](const Geo& g) {
            unsigned result=0;
            for(const auto& v:g.vertices)
                if(std::abs(v.pos.x)<.21f&&std::abs(std::abs(v.pos.z)-1.7f)<.05f&&v.pos.y<.1f)
                    result|=v.pos.z>0?1u:2u;
            return result;
        };
        CHECK(teeth(a)==0);
        CHECK(std::any_of(a.vertices.begin(),a.vertices.end(),[](const Vertex& v) {
            return std::abs(v.pos.x-2.35f)<.13f&&std::abs(v.pos.z)<.31f&&v.pos.y<.1f;
        }));
        actor.phase=1;
        draw(b);
        CHECK(teeth(b)==3);
    } else if(actor.bossForm==BossForm::Widow) {
        // Ignore the walking feet. The central needle retracts between
        // stings while the legs maintain their planted contacts.
        for(int j=0;actor.kind==EnemyKind::Boss&&j<=4;++j) {
            actor.phase=j*.25f;
            draw(b);
            float tip=10;
            for(const auto& v:b.vertices)
                if(v.pos.x<-.7f&&std::abs(v.pos.z)<.1f)tip=std::min(tip,v.pos.y);
            CHECK(j%2?tip>.23f:tip<.1f);
        }
        actor.action=EnemyAction::Windup;
        actor.pattern=0;
        actor.phase=.76f;
        actor.vel={2,.7f};
        actor.stride=0;
        draw(a);
        actor.stride=.304f;
        draw(b);
        CHECK(displaced(a,b,.16f));
        CHECK(footprints(b).size()>=3);
    } else {
        const auto peak=draw(a).hot;
        actor.phase=.25f;
        const auto valley=draw(a).hot;
        actor.phase=.5f;
        CHECK(draw(a).hot>valley&&peak>valley);
        actor.pattern=2;
        for(int j=0;j<=2;++j) {
            actor.phase=j*.5f;
            const auto span=draw(b);
            CHECK(j==1?span.bottom>.25f:span.bottom<.04f);
        }
    }
}
} // namespace

int main() {
    Geo a,b;
    a.reserve(24000); b.reserve(24000);
    for(auto form:{BossForm::Harvester,BossForm::Widow,BossForm::Obelisk}) {
        actor={};
        actor.kind=EnemyKind::Boss; actor.bossForm=form;
        actor.id=1305; actor.radius=1.72f; actor.hp=actor.maxHp=600;
        CHECK(monsterHeight(actor)>2&&monsterHeight(actor)<=monsterHeight(EnemyKind::Boss));
        phases(a,b);
        locomotion(a,b);
        extraBeats(a,b);
    }
    actor={};
    actor.kind=EnemyKind::Hound; actor.bossForm=BossForm::Widow;
    actor.radius=.39f; actor.id=475; actor.hp=actor.maxHp=22;
    locomotion(a,b);
    extraBeats(a,b);
    for(int j=0;j<=16;++j) {
        actor.duration=.61f;
        actor.phase=j/16.f;
        actor.action=EnemyAction::Idle;
        draw(a);
        actor.action=EnemyAction::Dead;
        draw(b);
    }
    std::printf("Three roaming bosses and spiderlings verified across %d poses.\n",samples);
}
