#include "crowd.inl"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace ml;
using enum EnemyAction;
constexpr float seconds=2.61f;
Enemy e{};
Tyrant kind{};
int samples{};
[[noreturn]] void fail(const char* expr,int line) {
    std::fprintf(stderr,"tyrant_art_tests.cpp(%d) %s, %s stage %d pattern %d action %d t %.4f\n",
                 line,expr,tyrantName(kind),e.stage,e.pattern,int(e.action),e.phase);
    std::exit(1);
}
#define CHECK(x) do { if(!(x)) fail(#x,__LINE__); } while(false)
void reset() {
    e={};
    e.id=7100;
    e.kind=EnemyKind::Boss;
    e.bossForm=BossForm::Guardian;
    e.pos={4.f,-7.f};
    e.target={8.f,-7.f};
    e.radius=1.72f;
    e.hp=e.maxHp=2400.f;
}
bool near(Vector3 a,Vector3 b,float epsilon=.00045f) {
    return Vector3LengthSqr(a-b)<=epsilon*epsilon;
}
bool finite(Vector3 v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
bool same(const Geo& a,const Geo& b) {
    if(a.vertices.size()!=b.vertices.size())return false;
    for(size_t i=0;i<a.vertices.size();++i) {
        const auto& u=a.vertices[i];
        const auto& v=b.vertices[i];
        if(!near(u.pos,v.pos)||!near(u.normal,v.normal,.003f)||
           std::abs(u.emission-v.emission)>.0002f || u.color.r!=v.color.r||u.color.g!=v.color.g||u.color.b!=v.color.b ||
           u.surface!=v.surface)return false;
    }
    return true;
}
struct Bounds {
    float bottom=99,top=-99,power{},radius{};
};
Bounds sample(Geo& g,float clock=seconds) {
    g.clear();
    drawMonster(g,e,clock,Theme::Glass,.64f,kind);
    ++samples;
    const bool dying=e.action==Dead;
    const bool arriving=e.action==Idle&&e.duration>0&&e.pattern>=0&&e.phase<1.f;
    const auto socket=monsterMuzzle(e,clock,kind);
    CHECK(finite(socket));
    CHECK(g.vertices.size()%3==0&&g.vertices.size()<=8000u*3u);
    if(dying&&e.phase>=1)CHECK(g.vertices.empty());
    if(g.vertices.empty()) {
        CHECK((dying&&e.phase>=.5f) || (arriving&&e.phase<.59f));
        return {};
    }
    Bounds b{};
    bool found=false;
    for(const auto& v:g.vertices){
        CHECK(finite(v.pos)&&finite(v.normal));
        CHECK(std::abs(Vector3LengthSqr(v.normal)-1.f)<.005f);
        CHECK(v.color.a==255&&v.emission>=0&&v.emission<15);
        b.bottom=std::min(b.bottom,v.pos.y);
        b.top=std::max(b.top,v.pos.y);
        b.power=std::max(b.power,v.emission);
        const float x=v.pos.x-e.pos.x,z=v.pos.z-e.pos.z;
        b.radius=std::max(b.radius,std::sqrt(x*x+z*z));
        if(v.emission>1.8f && near(v.pos,socket))found=true;
    }
    CHECK(b.bottom>=-.0001f);
    CHECK(b.radius<(dying?6.1f:4.3f));
    if(dying && e.phase>=.5f)CHECK(b.bottom<.052f&&b.power==0.f);
    if(!dying&&!arriving) {
        CHECK(b.top<=monsterHeight(e,kind)+.01f);
        CHECK(b.bottom<.052f);
        CHECK(found);
    }
    return b;
}

void handoff(Geo& a,Geo& b,EnemyAction from,EnemyAction to,float begin,float end) {
    e.action=from;e.phase=1.f;e.duration=begin;
    sample(a);
    e.action=to;e.phase=0.f;e.duration=end;
    sample(b);
    CHECK(same(a,b));
}
void motion() {
    Geo a,b,c;
    reset();
    CHECK(monsterHeight(e,kind)>3.f&&monsterHeight(e,kind)<=monsterHeight(EnemyKind::Boss));
    const auto standing=sample(a);
    CHECK(standing.top>2.9f&&standing.power>1.8f);
    sample(b);
    CHECK(same(a,b));
    sample(c,seconds+.19f);
    CHECK(!same(a,c));
    const auto tip=monsterMuzzle(e,seconds,kind);
    e.yaw=1.570796327f;
    sample(b);
    const auto turn=[&](Vector3 v){return Vector3{e.pos.x-(v.z-e.pos.z),v.y,e.pos.z+(v.x-e.pos.x)};};
    CHECK(near(turn(tip),monsterMuzzle(e,seconds,kind)));
    CHECK(a.vertices.size()==b.vertices.size());
    for(size_t i=0;i<a.vertices.size();++i)CHECK(near(turn(a.vertices[i].pos),b.vertices[i].pos));
    e.yaw=.81f;
    e.action=Chase;e.vel={2.2f,-1.8f};
    e.stride=0;sample(a);
    e.stride=25.6f;sample(b);
    CHECK(same(a,b));
    for(int i=0;i<32;++i) {
        e.stride=.1f*i;
        sample(c);
    }
    CHECK(!same(a,c));
    reset();
    for(int stage=0;stage<3;++stage){
        e.stage=stage;
        e.pattern=0;e.phase=0;e.duration=0;e.action=Idle;
        sample(a);
        if(stage>0)CHECK(!same(a,b));
        b=a;
        e.yaw=.437f;
        for(int pattern:{0,2,3}) {
            if(pattern==2&&(kind==Tyrant::Engine||kind==Tyrant::Prophet))continue;
            e.pattern=pattern;
            for(auto action:{Idle,Windup,Strike,Recover,Stagger,Dead}) {
                e.action=action;
                e.duration=action==Idle?.74f:action==Strike?(.15f+.30f*stage):action==Recover?.85f:1.35f;
                for(int i=0;i<=12;++i){
                    e.phase=i/12.f;
                    sample(c);
                }
            }
            handoff(a,c,Windup,Strike,1.35f,1.35f);
            handoff(a,c,Strike,Recover,1.35f,.78f);
            handoff(a,c,Recover,Chase,.78f,0);
        }
        e.yaw=0;
    }
}

void tells() {
    reset();
    Geo a,b;
    e.action=Windup;e.stage=2;e.phase=.71f;
    if(kind==Tyrant::Engine) {
        for(int pattern:{0,3}) {
            e.pattern=pattern;
            const float sign=pattern? -1.f:1.f;
            const auto raised=sample(a);
            int locks=0;
            for(const auto& v:a.vertices) {
                if(v.color.g<246||v.color.r>102||v.emission<2.2f)continue;
                CHECK((v.pos.z-e.pos.z)*sign>1.1f);
                if(std::abs(v.pos.x-e.pos.x-.55f)<.33f&&v.pos.y>1.7f)++locks;
            }
            CHECK(locks>12);
            e.action=Recover;e.phase=.42f;e.duration=1.75f;
            const auto collapsed=sample(b);
            CHECK(raised.top-collapsed.top>.46f);
            for(int i=0;i<=105;++i) {
                e.phase=i/105.f;
                sample(b);
                for(const auto& v:b.vertices)
                    CHECK(v.color.g<246||v.color.r>102||v.emission<2.2f);
            }
            e.phase=.42f;
            e.duration=.85f;
            CHECK(sample(a).top-collapsed.top>.45f);
            e.action=Windup;e.phase=.71f;
        }
    } else if(kind==Tyrant::Prophet) {
        e.pattern=3;
        const auto call=sample(a);
        e.action=Strike;e.phase=0.f;e.duration=.15f;
        const auto feed=sample(b);
        CHECK(call.radius>feed.radius+.33f);
        e.action=Recover;e.duration=1.75f;
        sample(a);
        CHECK(!same(a,b));
        for(int i=0;i<=105;++i) {
            e.phase=i/105.f;
            sample(b,seconds+e.phase*e.duration);
        }
    } else if(kind==Tyrant::Queen) {
        for(int pattern:{0,3}) {
            e.pattern=pattern;
            e.action=Strike;e.duration=1.65f;
            const float sign=pattern?-1.f:1.f;
            float prior=2.f;
            for(int i=0;i<=5;++i){
                e.phase=.30f*i/e.duration;
                const float z=(monsterMuzzle(e,seconds,kind).z-e.pos.z)*sign;
                CHECK(i?z<prior-.18f:z>.9f);
                prior=z;
            }
            CHECK(prior<-.9f);
        }
        e.action=Windup;e.phase=.66f;e.pattern=2;
        CHECK(std::abs(monsterMuzzle(e,seconds,kind).z-e.pos.z)<.01f);
    } else if(kind==Tyrant::Mimic) {
        e.pattern=0;const auto cut=monsterMuzzle(e,seconds,kind);
        e.pattern=2;const auto hammer=monsterMuzzle(e,seconds,kind);
        e.pattern=3;const auto rail=monsterMuzzle(e,seconds,kind);
        CHECK(cut.z>e.pos.z+1.7f);
        CHECK(hammer.y>3.2f && hammer.y>cut.y+.55f);
        CHECK(rail.x>e.pos.x+2.3f && rail.y<hammer.y-.45f);
        e.phase=0;e.pattern=0;sample(a);
        for(int pattern:{2,3}){
            e.pattern=pattern;sample(b);
            CHECK(same(a,b));
        }
        for(int pattern:{0,2,3}) {
            e.pattern=pattern;e.duration=1.15f;
            for(int i=0;i<=69;++i) {
                e.phase=i/69.f;
                sample(a,seconds+i*TickDt);
            }
        }
    }
}

void dispatch() {
    reset();
    Geo a,b;
    for(auto other:{BossForm::Harvester,BossForm::Widow,BossForm::Obelisk,BossForm::Guardian}) {
        e.bossForm=other;
        if(other==BossForm::Guardian)e.kind=EnemyKind::Hound;
        a.clear(); b.clear();
        drawMonster(a,e,seconds);
        drawMonster(b,e,seconds,Theme::Salt,0,kind);
        CHECK(same(a,b));
        CHECK(monsterHeight(e)==monsterHeight(e,kind));
        CHECK(near(monsterMuzzle(e,seconds),monsterMuzzle(e,seconds,kind)));
    }
    reset();
    std::array<Enemy,3> slice{e,e,e};
    slice[0].kind=EnemyKind::Hound;
    slice[2].kind=EnemyKind::Spitter;
    crowd::Batch worker;
    for(auto form:{kind,Tyrant::None,kind}) {
        worker.start(slice,seconds,Theme::Salt,.61f,0,form);
        a.clear();
        const auto boss=crowd::append(a,slice,seconds,Theme::Salt,.61f,0,form);
        worker.wait();
        CHECK(same(a,worker.mesh));
        CHECK(boss.first==worker.boss.first&&boss.count==worker.boss.count);
        b.clear();
        drawMonster(b,e,seconds,Theme::Salt,.61f,form);
        CHECK(int(b.vertices.size())==boss.count);
    }
}
} // namespace

int main(){
    for(auto target:{Tyrant::Engine,Tyrant::Prophet,Tyrant::Queen,Tyrant::Mimic}){
        kind=target;
        motion();
        tells();
        dispatch();
    }
    std::printf("Tyrant rigs passed %d pose samples plus threaded and legacy dispatch.\n",samples);
}
