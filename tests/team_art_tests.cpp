#include "team_art.inl"
#include "fx.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using namespace ml;
[[noreturn]] void fail(const char* expr,int line) {
    std::fprintf(stderr,"team_art_tests.cpp(%d) %s\n",line,expr);
    std::exit(1);
}
#define CHECK(x) do {if(!(x))fail(#x,__LINE__);}while(false)
constexpr Vector3 view{-.483f,-.731f,-.483f};
constexpr float t0=1.25f;

struct Shot {
    Geo body,glow;
    std::vector<Light> lights;
    bool empty()const{return body.vertices.empty()&&glow.vertices.empty()&&lights.empty();}
    bool point(Vector3 p)const {
        for(auto& v:glow.vertices)if(Vector3DistanceSqr(v.pos,p)<.000001f)return true;
        return false;
    }
    void validate()const {
        for(auto* g:{&body,&glow}) {
            CHECK(g->vertices.size()%3==0);
            for(auto& v:g->vertices) {
                CHECK(std::isfinite(Vector3LengthSqr(v.pos)));
                CHECK(std::abs(Vector3LengthSqr(v.normal)-1)<.005f);
                CHECK(v.emission>=0&&v.emission<10.f);
                if(g==&body)CHECK(v.color.a==255);
            }
        }
        for(const auto& lamp:lights)CHECK(lamp.intensity>=0&&lamp.radius<4.f);
    }
    bool same(const Shot& other)const {
        auto equal=[](const Geo& a,const Geo& b){
            if(a.vertices.size()!=b.vertices.size())return false;
            for(size_t i=0;i<a.vertices.size();++i){
                const auto& u=a.vertices[i];const auto& v=b.vertices[i];
                if(Vector3DistanceSqr(u.pos,v.pos)>1.e-9f||u.emission!=v.emission||
                   u.color.r!=v.color.r||u.color.g!=v.color.g||u.color.b!=v.color.b||u.color.a!=v.color.a)return false;
            }
            return true;
        };
        return lights.size()==other.lights.size()&&equal(body,other.body)&&equal(glow,other.glow);
    }
};
State crew() {
    State s{};
    s.tick=75;s.seed=24017;s.remaining=1;
    for(int i=0;i<2;++i) {
        auto& p=s.players[i];p.active=true;
        p.pos={15.f+8*i,22.f};
        p.diver=i?Diver::Sable:Diver::Vesper;
    }
    return s;
}
Event pulse(Reaction r,int slot=1){
    return {EventKind::Trigger,Element::Arc,{15.f,22.f},{23.f,22.f},float(r),slot,
            r==Reaction::Drone?7901u:0u};
}
Shot sample(const TeamArtRig& rig,const State& s,float seconds=t0,bool high=true){
    Shot q;
    rig.draw(q.body,q.glow,q.lights,s,seconds,0,high,view);
    q.validate();
    return q;
}
Shot fxImage(const Fx& fx) {
    Shot q;
    fx.draw(q.body,q.glow,q.lights,view);
    q.validate();
    return q;
}

void scout() {
    TeamArtRig rig;
    State s=crew();
    CHECK(sample(rig,s).empty());
    auto& p=s.players[0];
    p.action=Action::Down;p.hp=0;p.yaw=1.83f;
    const auto before=sample(rig,s);
    CHECK(before.body.vertices.size()>500 && before.body.vertices.size()<2400);
    for(auto& v:before.body.vertices){
        CHECK(v.pos.y>1.87f&&v.pos.y<3.02f);
        CHECK(std::hypot(v.pos.x-p.pos.x,v.pos.z-p.pos.z)<.85f);
    }
    CHECK(before.same(sample(rig,s)));
    CHECK(!before.same(sample(rig,s,t0+.071f)));
    CHECK(sample(rig,s,t0,false).body.vertices.size()<before.body.vertices.size());
    s.bots=1;CHECK(sample(rig,s).empty());
    s.bots=2;CHECK(!sample(rig,s).empty());
    s.players[1].hp=0;CHECK(sample(rig,s).empty());
    s.players[1].hp=77;s.remaining=0;CHECK(sample(rig,s).empty());
    s.remaining=1;s.phase=RunPhase::Travel;CHECK(sample(rig,s).empty());
    s.phase=RunPhase::Combat;s.bots=0;
    rig.receive(pulse(Reaction::Drone,0),t0);
    const Vector3 contact{23,.139f,22};
    auto discharge=sample(rig,s);
    CHECK(discharge.point(contact));
    CHECK(!before.point(contact));
    CHECK(discharge.same(sample(rig,s)));
    rig.advance(.063f);
    CHECK(sample(rig,s,t0+.063f,false).point(contact));
    rig.advance(.104f);
    CHECK(!sample(rig,s,t0+.167f).point(contact));
    CHECK(p.yaw==1.83f);
    rig.receive(pulse(Reaction::Drone,0),t0);
    s.bots=1;CHECK(sample(rig,s).empty());
    s.bots=0;p.action=Action::Idle;p.hp=20;
    CHECK(sample(rig,s).empty());
    s.bots=8;
    for(int i=1;i<MaxPlayers;++i) {
        auto& down=s.players[i];down.active=true;down.hp=0;down.action=Action::Down;
        down.pos={19.f+i,15.f};
    }
    CHECK(sample(rig,s).body.vertices.size()==2*before.body.vertices.size());
}

void primed() {
    TeamArtRig rig;
    auto s=crew();
    auto& p=s.players[0];auto& ally=s.players[1];
    for(auto diver:{Diver::Vesper,Diver::Rook,Diver::Sable}) {
        p.diver=diver;p.yaw=.96f;p.action=Action::Cast;p.phase=.53f;
        p.linkTicks=linkWindowTicks;ally.linkTicks=42;
        const auto a=sample(rig,s);
        CHECK(a.body.vertices.empty());
        for(const auto* op:{&p,&ally})CHECK(a.point(heroBlade(*op,t0).tip));
        CHECK(a.glow.vertices.size()<480);
        const auto low=sample(rig,s,t0,false);
        CHECK(low.point(heroBlade(p,t0).tip)&&low.glow.vertices.size()<a.glow.vertices.size());
        --p.linkTicks;
        CHECK(!sample(rig,s).same(a));
        p.linkTicks=1;ally.linkTicks=0;
        const auto last=sample(rig,s);
        CHECK(last.point(heroBlade(p,t0).tip));
        CHECK(!last.point(heroBlade(ally,t0).tip));
        p.linkTicks=0;CHECK(sample(rig,s).empty());
    }
}

void corridor() {
    auto s=crew();
    TeamArtRig rig;
    auto event=pulse(Reaction::Link);
    rig.receive(event,t0);
    const auto a=sample(rig,s);
    CHECK(a.body.vertices.empty());
    CHECK(a.point({15,.139f,22})&&a.point({23,.139f,22}));
    bool left=false,right=false;
    float aMax=0,bMax=0;
    for(auto& v:a.glow.vertices) {
        const auto p=v.pos;
        const float z=p.z-22;
        if(p.x>17.6f&&p.x<20.4f){
            CHECK(std::abs(z)<=1.251f);
            left|=z< -1.249f;
            right|=z>1.249f;
        }
        if(p.x<15)aMax=std::max(aMax,std::hypot(p.x-15,z));
        if(p.x>23)bMax=std::max(bMax,std::hypot(p.x-23,z));
    }
    CHECK(left&&right);
    CHECK(aMax>=2.399f&&aMax<2.49f&&bMax>=2.399f&&bMax<2.49f);
    CHECK(a.glow.vertices.size()<1800);
    CHECK(sample(rig,s,t0,false).glow.vertices.size()<a.glow.vertices.size());
    s.players[0].pos={32,8};s.players[1].pos={40,53};
    rig.advance(0);
    CHECK(a.same(sample(rig,s)));
    rig.advance(.132f);
    CHECK(!a.same(sample(rig,s)));
    rig.advance(.358f);CHECK(sample(rig,s).empty());
    event.to=event.from;rig.receive(event,t0);
    CHECK(sample(rig,s).lights.size()==1);
    event.to.x+=.3f;
    rig.receive(event,t0);
    CHECK(!sample(rig,s).empty());
    for(int i=0;i<MaxEvents;++i){
        const int slot=i%MaxPlayers;
        rig.receive({EventKind::Trigger,Element::Arc,{5.f,4.f},{97.f,89.f},float(Reaction::Link),slot,0},t0);
    }
    const auto busy=sample(rig,s);
    CHECK(busy.lights.size()<=MaxPlayers*2);
    CHECK(busy.glow.vertices.size()<MaxPlayers*2400);
    rig.advance(1.f);
    CHECK(sample(rig,s).empty());
    auto invalid=pulse(Reaction::Link,-1);
    rig.receive(invalid,t0);
    invalid.slot=0;invalid.value+=.4f;rig.receive(invalid,t0);
    invalid=pulse(Reaction::Link);invalid.from.x=std::numeric_limits<float>::infinity();
    rig.receive(invalid,t0);
    invalid=pulse(Reaction::Drone,0);invalid.to={88,91};
    s.players[0].pos={15,22};s.players[0].action=Action::Down;s.players[0].hp=0;
    rig.receive(invalid,t0);
    CHECK(sample(rig,s).same(sample(TeamArtRig{},s)));
}

void retainedEvents() {
    // Fx::update consumes the presentation event before session clears it.
    // A fractional frame or duplicate packet must not restart the lifetime.
    for(auto reaction:{Reaction::Drone,Reaction::Link}){
        Fx fx;
        auto s=crew();
        const bool drone=reaction==Reaction::Drone;
        if(drone){s.players[0].action=Action::Down;s.players[0].hp=0;}
        s.eventCount=1;s.events[0]=pulse(reaction,drone?0:1);
        fx.update(s,0);
        fx.update(s,.057f);
        s.eventCount=0;s.events[0]={};
        s.players[1].pos={13,33};
        fx.update(s,0);
        const auto active=fxImage(fx);
        const Vector3 target{23,.139f,22};
        CHECK(active.point(target));
        CHECK(active.same(fxImage(fx)));
        fx.update(s,drone?.11f:.44f);
        CHECK(!fxImage(fx).point(target));
        s.eventCount=1;s.events[0]=pulse(reaction,drone?0:1);++s.tick;fx.update(s,0);
        CHECK(fxImage(fx).point(target));
        fx.reset();
        CHECK(fxImage(fx).empty());
    }
}
} // namespace

int main(){
    scout();
    primed();
    corridor();
    retainedEvents();
    std::puts("Team art passed drone, weapon, footprint, lifetime, duplicate and reset checks.");
}
