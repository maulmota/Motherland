#include "fx.hpp"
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
using R=Reaction;

[[noreturn]] void fail(const char* test,int line) {
    std::fprintf(stderr,"overdrive_fx_tests.cpp:%d failed: %s\n",line,test);
    std::exit(1);
}
#define CHECK(test) do { if (!(test)) fail(#test,__LINE__); } while(false)

bool finite(Vector3 v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
bool same(Color a,Color b) { return a.r==b.r&&a.g==b.g&&a.b==b.b&&a.a==b.a; }
Vec2 foot(Vector3 p) { return {p.x,p.z}; }

void compare(const Geo& a,const Geo& b) {
    CHECK(a.vertices.size()==b.vertices.size());
    for (std::size_t i=0;i<a.vertices.size();++i) {
        const auto& v=a.vertices[i];
        const auto& w=b.vertices[i];
        CHECK(Vector3DistanceSqr(v.pos,w.pos)<1.e-9f && Vector3DistanceSqr(v.normal,w.normal)<1.e-9f);
        CHECK(v.emission==w.emission && same(v.color,w.color) && v.surface==w.surface);
    }
}
struct Frame {
    Geo opaque,add,mist;
    std::vector<Light> lights;
    std::size_t triangles() const { return (opaque.vertices.size()+add.vertices.size()+mist.vertices.size())/3; }
    void draw(const Fx& fx,bool high=true,Vector3 view={-1.f,-1.51f,-1.f}) {
        opaque.clear(); add.clear(); mist.clear(); lights.clear();
        fx.draw(opaque,add,lights,view,&mist,high);
        for (const Geo* g:{&opaque,&add,&mist}) {
            CHECK(g->vertices.size()%3==0);
            for (const auto& v:g->vertices) {
                CHECK(finite(v.pos) && finite(v.normal) && std::abs(Vector3LengthSqr(v.normal)-1.f)<.0005f);
                CHECK(std::isfinite(v.emission) && v.emission>=0.f);
                if (g!=&opaque) CHECK(v.surface==std::uint8_t(Surface::Unlit) && v.emission>0.f);
            }
        }
        for (const auto& l:lights) {
            CHECK(finite(l.pos) && std::isfinite(l.radius+l.intensity) && l.intensity>0.f && l.radius>0.f);
        }
    }
    void equals(const Frame& f) const {
        compare(opaque,f.opaque); compare(add,f.add); compare(mist,f.mist);
        CHECK(lights.size()==f.lights.size());
        for (std::size_t i=0;i<lights.size();++i) {
            const auto& x=lights[i]; const auto& y=f.lights[i];
            CHECK(Vector3DistanceSqr(x.pos,y.pos)<1.e-9f && same(x.color,y.color));
            CHECK(x.intensity==y.intensity && x.radius==y.radius);
        }
    }
    float extent(Vec2 at) const {
        float r=0;
        for (const auto& v:add.vertices) r=std::max(r,dist(foot(v.pos),at));
        return r;
    }
    float energy() const {
        float sum=0;
        for (const auto& v:add.vertices) sum+=v.emission*float(v.color.a)/255.f;
        return sum;
    }
};
constexpr Vec2 A{34,37},B{38,37};
Event cue(R kind,Vec2 from=A,Vec2 to=B,int slot=2,unsigned id=17) {
    return {EventKind::Trigger,Element::Corruption,from,to,float(kind),slot,id};
}
Frame sample(const State& s,bool high=true,int local=2) {
    Frame frame; Fx fx; fx.update(s,0.f,local); frame.draw(fx,high);
    return frame;
}

// A guest can receive the release after removal, then see the same ID on
// another body. The event alone must suffice at both presentation rates.
void releases() {
    std::size_t peak=0,reduced=0;
    for (int code=int(R::Scissor);code<=int(R::Market);++code) for (int step:{1,3}) {
        const R kind=R(code);
        const bool center=kind==R::Foundry || kind==R::Fireburst || kind==R::GravityRift || kind==R::Market;
        State s{}; s.tick=41; s.seed=24017;
        s.events[s.eventCount++]=cue(kind,center?B:A,B,2,kind==R::Market?2u:17u);
        auto& e=s.enemies[s.enemyCount++]; e.kind=EnemyKind::Raider; e.id=17; e.pos=B; e.hp=100;
        Fx fx; Frame full,low,repeat;
        fx.update(s,0.f,2); full.draw(fx);
        CHECK(full.energy()>0.f && full.opaque.vertices.empty() && full.mist.vertices.empty());
        if (kind>=R::StreetStart && kind!=R::Tyrant) CHECK(full.lights.empty());
        else CHECK(full.lights.size()==1);
        if (kind>=R::StreetStart && kind<=R::StreetLost) CHECK(full.extent(A)<1.71f);
        fx.update(s,0.f,2); repeat.draw(fx); full.equals(repeat);
        repeat.draw(fx,false,{0,-1,0}); repeat.draw(fx,true,{});
        s.eventCount=0; e.kind=EnemyKind::Boss; e.pos={94,91};
        fx.update(s,0.f,2); repeat.draw(fx); full.equals(repeat);
        s.enemyCount=0;
        for (int tick=0;tick<=39;tick+=step) {
            if (tick) {s.tick+=unsigned(step); fx.update(s,TickDt*float(step),2);}
            full.draw(fx); low.draw(fx,false); repeat.draw(fx); full.equals(repeat);
            CHECK(fx.kick()==0.f && full.extent(A)<10.f && low.extent(A)<10.f);
            CHECK(full.lights.size()<=1 && low.lights.size()==full.lights.size());
            if (tick<=6) CHECK(full.energy()>0.f && low.energy()>0.f);
            if (tick==0 && kind<=R::Assist) CHECK(full.triangles()>low.triangles());
            peak=std::max(peak,full.triangles()); reduced=std::max(reduced,low.triangles());
        }
        CHECK(!full.triangles() && full.lights.empty() && !low.triangles() && low.lights.empty());
    }
    CHECK(peak<500 && reduced<240);
    std::printf("Overdrive event-only playback at 60/20 Hz, high %zu and low %zu peak triangles\n",peak,reduced);
}

void markers() {
    for (const auto mod:{Mutation::Scissor,Mutation::Foundry,Mutation::Recall}) for (bool high:{false,true}) {
        State s{}; s.seed=24017; s.tick=27;
        auto& p=s.players[2]; p.active=true; p.pos=B; p.mutation=mod; p.yaw=.73f;
        p.diver=mod==Mutation::Scissor?Diver::Vesper:mod==Mutation::Recall?Diver::Sable:Diver::Rook;
        const auto base=sample(s,high);
        p.pin=A; p.pinTicks=18;
        const auto pinned=sample(s,high);
        CHECK(pinned.triangles()>base.triangles()+7 && pinned.triangles()<base.triangles()+110);
        CHECK(pinned.lights.size()==base.lights.size());
        CHECK(std::any_of(pinned.add.vertices.begin(),pinned.add.vertices.end(),[](const Vertex& v) {
            return v.color.a>0 && dist(foot(v.pos),A)<1.f;
        }));
        Fx fx; fx.update(s,0.f,2);
        p.pinTicks=0; fx.update(s,0.f,2);
        Frame empty; empty.draw(fx,high); base.equals(empty);
        p.pinTicks=18; p.pin={std::numeric_limits<float>::quiet_NaN(),0}; base.equals(sample(s,high));
        p.pin=A; p.mutation=Mutation::Guillotine; base.equals(sample(s,high));
        p.mutation=mod; p.action=Action::Down;
        const auto down=sample(s,high); p.pinTicks=0; down.equals(sample(s,high));
        p.action=Action::Idle; p.active=false; p.pinTicks=18;
        CHECK(sample(s,high).triangles()==0);
    }
    std::puts("Snapshot-only pins retire on cancellation, Down and departure");
}

void fusion() {
    for (auto diver:{Diver::Vesper,Diver::Rook,Diver::Sable}) for (bool high:{true,false}) {
        State s{}; s.tick=55; s.seed=24017;
        auto& p=s.players[2]; p.active=true; p.pos=B; p.diver=diver;
        const auto pin=diverMod(diver,diver==Diver::Rook);
        const auto other=diverMod(diver,diver!=Diver::Rook);
        p.mutation=other; p.pin=A; p.pinTicks=14;
        const auto bare=sample(s,high);
        p.fused=true;
        const auto fused=sample(s,high);
        CHECK(fused.triangles()>bare.triangles());
        p.mutation=pin; const auto primary=sample(s,high);
        CHECK(primary.triangles()==fused.triangles());
        p.pinTicks=0; const auto clear=sample(s,high);
        CHECK(clear.triangles()==bare.triangles());
        p={};
        const R first=diver==Diver::Vesper?R::Scissor:diver==Diver::Rook?R::Scrap:R::Recall;
        const R second=diver==Diver::Vesper?R::Guillotine:diver==Diver::Rook?R::Foundry:R::Ricochet;
        for (bool reverse:{false,true}) {
            s.events[0]=cue(reverse?second:first);
            s.events[1]=cue(reverse?first:second);
            s.eventCount=2; const auto pair=sample(s,high);
            s.eventCount=1; const auto single=sample(s,high);
            CHECK(pair.triangles()>single.triangles() && pair.lights.size()==2);
        }
    }
    State s{}; s.tick=52; s.seed=24017; s.eventCount=1;
    for (unsigned deal=1;deal<=8;++deal) {
        s.events[0]=cue(R::Market,A,A,1,deal);
        const auto frame=sample(s); CHECK(frame.energy()>0.f && frame.lights.empty());
    }
    std::puts("Both Twin Core release orders, the correct pin on either primary and every market code verified");
}

void direction() {
    for (const bool high:{true,false}) {
        State s{}; s.seed=24017; s.tick=47;
        s.events[s.eventCount++]=cue(R::Recall);
        Fx fx; fx.update(s,0.f,2);
        Frame frame; frame.draw(fx,high);
        CHECK(dist(foot(frame.lights.front().pos),A)<.001f);
        s.eventCount=0;
        float x=A.x;
        for (int i=1;i<=15;++i) {
            ++s.tick; fx.update(s,TickDt,2); frame.draw(fx,high);
            CHECK(frame.lights.size()==1);
            const auto pos=foot(frame.lights[0].pos);
            CHECK(pos.x>=x && pos.x<=B.x+.001f && pos.z==B.z); x=pos.x;
            for (const auto& v:frame.add.vertices) CHECK(v.pos.x<=B.x+.24f);
        }
        CHECK(x>B.x-.01f);
        s.events[0]=cue(R::Scissor); s.eventCount=1;
        CHECK(dist(foot(sample(s,high).lights.front().pos),(A+B)*.5f)<.001f);
        s.events[0]=cue(R::Scrap);
        Fx launch; launch.update(s,0.f,2); frame.draw(launch,high);
        CHECK(dist(foot(frame.lights.front().pos),A)<.001f);
        s.eventCount=0;
        for (int i=1;i<=13;++i) {
            launch.update(s,TickDt,2); frame.draw(launch,high);
            const float f=float(i)/13.f;
            CHECK(dist(foot(frame.lights.front().pos),A+(B-A)*(f*(2.f-f)))<.001f);
        }
        s.eventCount=1;
        s.events[0]=cue(R::Guillotine); CHECK(sample(s,high).extent(B)<2.f);
        s.events[0]=cue(R::GravityRift,B,B);
        Fx rift; rift.update(s,0.f,2); frame.draw(rift,high);
        CHECK(frame.extent(B)>5.35f && frame.extent(B)<5.48f);
        s.eventCount=0; rift.update(s,.3f,2); frame.draw(rift,high);
        CHECK(frame.extent(B)<3.f);
        s.events[0]=cue(R::Fireburst,B,B); s.eventCount=1;
        Fx fire; fire.update(s,0.f,2); frame.draw(fire,high); CHECK(frame.extent(B)<1.5f);
        s.eventCount=0; fire.update(s,.15f,2); frame.draw(fire,high);
        CHECK(frame.extent(B)>=3.16f && frame.extent(B)<3.56f);
    }
    std::puts("Clipped return, centred pinch, landing, isolated duel and opposite reactor fronts verified");
}

void robustness() {
    State bad{};
    for (float value:{-1.f,float(R::Count),float(R::Market)+.25f,float(R::Scissor)+.3f,256.f,
                     std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}) {
        auto e=cue(R::Scissor); e.value=value; bad.events[bad.eventCount++]=e;
    }
    for (int slot:{-1,MaxPlayers}) bad.events[bad.eventCount++]=cue(R::Recall,A,B,slot);
    for (float x:{std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN(),1.e9f}) {
        bad.events[bad.eventCount++]=cue(R::Foundry,{x,0},B);
        bad.events[bad.eventCount++]=cue(R::Guillotine,A,{0,x});
    }
    for (unsigned id:{0u,9u}) bad.events[bad.eventCount++]=cue(R::Market,A,A,2,id);
    for (auto kind:{R::Link,R::Drone}) bad.events[bad.eventCount++]=cue(kind,A,B,-1);
    auto wrong=cue(R::SparkRun); wrong.element=Element(99);
    bad.events[bad.eventCount++]=wrong;
    const auto empty=sample(bad); CHECK(empty.triangles()==0 && empty.lights.empty());
    for (auto kind:{R::SparkRun,R::Scissor,R::Recall,R::Ricochet,R::Assist}) {
        State s{}; s.tick=35; s.events[s.eventCount++]=cue(kind,B,B);
        Fx fx; fx.update(s,0.f);
        Frame once; once.draw(fx);
        s.events[s.eventCount++]=s.events[0]; const auto duplicate=sample(s,true,0); once.equals(duplicate);
        s.eventCount=0; --s.tick; fx.update(s,0.f);
        Frame after; after.draw(fx); after.equals(empty);
    }
    std::puts("Invalid triggers, coincident points, duplicate delivery and replay reset verified");
}

void tyrants() {
    State s{}; s.seed=24017; s.tick=810; s.tyrant=Tyrant::Prophet;
    auto& boss=s.enemies[s.enemyCount++]; boss.id=71; boss.kind=EnemyKind::Boss; boss.pos=B;
    boss.hp=100; boss.pattern=3; boss.action=EnemyAction::Strike;
    for (int i=0;i<4;++i)
        s.events[s.eventCount++]=cue(R::Tyrant,B+dir(float(i)*PI*.5f)*4.f,B,0,boss.id);
    const auto offerings=sample(s);
    CHECK(offerings.triangles()>100 && offerings.lights.empty());
    s.eventCount=1; const auto one=sample(s);
    CHECK(offerings.triangles()>one.triangles()*3);
    s.tyrant=Tyrant::Engine; boss.action=EnemyAction::Recover; boss.duration=1.75f;
    const Vec2 joint=B+Vec2{.55f,1.62f};
    s.events[0]=cue(R::Tyrant,A,joint,0,boss.id);
    const auto broken=sample(s);
    CHECK(broken.lights.size()==1 && dist(foot(broken.lights[0].pos),joint)<.001f);
    CHECK(broken.lights[0].color.g>broken.lights[0].color.r);
    for (auto form:{Tyrant::Engine,Tyrant::Prophet,Tyrant::Queen,Tyrant::Mimic}) {
        s.tyrant=form; boss.action=EnemyAction::Windup; boss.phase=.44f; boss.pattern=0;
        s.events[0]=cue(R::Tyrant,B,A,0,boss.id);
        const auto crown=sample(s);
        CHECK(crown.lights.size()==1 && same(crown.lights[0].color,tyrantAura(form)));
        CHECK(dist(foot(crown.lights[0].pos),B)<.001f);
        boss.pattern=1; s.eventCount=0;
        const auto attack=sample(s);
        CHECK(attack.lights.size()==1);
        CHECK(Vector3DistanceSqr(attack.lights[0].pos,monsterMuzzle(boss,float(s.tick)*TickDt,form))<.0001f);
        s.eventCount=1;
    }
    std::puts("Four distinct crown colours and live bores, simultaneous offerings and broken joint verified");
}

void crew() {
    State s{}; s.tick=15; s.seed=24017;
    auto& p=s.players[2]; p.active=true; p.pos=A;
    auto& partner=s.players[1]; partner.active=true; partner.pos=A+Vec2{0,1};
    const auto base=sample(s);
    s.events[s.eventCount++]=cue(R::Recall,A-Vec2{3,0},A+Vec2{3,0},2);
    const auto mine=sample(s);
    s.events[0].slot=1;
    const auto theirs=sample(s);
    CHECK(mine.triangles()==theirs.triangles() && theirs.triangles()>base.triangles());
    CHECK(theirs.energy()>base.energy() && theirs.energy()-base.energy()<.69f*(mine.energy()-base.energy()));
    CHECK(theirs.lights.back().intensity<mine.lights.back().intensity);
    // No avatar in this replay. Both sides of the same trail are still
    // there, but the middle is no longer cut out for our projected suit.
    s.players={};
    const auto open=sample(s);
    CHECK(open.energy()>theirs.energy()-base.energy());
    std::puts("Camera-local priority and torso protection verified");
}


// Only the most recent reactor link gets a practical light. Dim tails keep
// the previous route visible without bringing an earlier beat back to life.
void hierarchy() {
    State s{}; s.seed=24017; s.tick=200;
    Fx fx; Frame frame;
    constexpr int beat[]{0,4,9,15,19,23};
    constexpr R kinds[]{R::SparkRun,R::SparkRun,R::Fireburst,R::GravityRift,R::SparkRun,R::SparkRun};
    Vec2 origin=A;
    for (int i=0;i<6;++i) {
        const int step=i?beat[i]-beat[i-1]:0;
        s.tick+=unsigned(step);
        const Vec2 target=kinds[i]==R::SparkRun?origin+Vec2{1.f,1.f}:origin;
        s.events[0]=cue(kinds[i],origin,target);
        s.events[0].element=Element::Fire;
        s.eventCount=1;
        fx.update(s,step*TickDt,2); frame.draw(fx);
        CHECK(frame.lights.size()==1 && fx.kick()==0.f);
        const auto& lamp=frame.lights.front(); CHECK(dist(foot(lamp.pos),target)<.001f);
        if (kinds[i]==R::SparkRun) CHECK(lamp.color.g>lamp.color.r && lamp.color.b>lamp.color.r);
        if (kinds[i]==R::Fireburst) CHECK(lamp.color.r>lamp.color.g && lamp.color.g>lamp.color.b);
        if (kinds[i]==R::GravityRift) CHECK(lamp.color.b>lamp.color.r && lamp.color.r>lamp.color.g);
        origin=target;
    }
    s.eventCount=0; ++s.tick; fx.update(s,.21f,2); frame.draw(fx);
    CHECK(frame.lights.empty());
    s.events[0]=cue(R::Recall); s.eventCount=1;
    const auto local=sample(s);
    s.events[0].slot=1; const auto human=sample(s);
    s.bots=2; const auto bot=sample(s);
    CHECK(bot.triangles()==local.triangles() && human.triangles()==local.triangles());
    CHECK(bot.energy()<human.energy() && human.energy()<local.energy());
    CHECK(std::abs(bot.energy()-.4f*local.energy())<.001f*local.energy());
    s.events[0]=cue(R::Tyrant,A,B,1);
    const auto shared=sample(s); s.bots=0; s.events[0].slot=2;
    shared.equals(sample(s));
    std::puts("One light per reactor sequence, reduced companion gain and shared threats verified");
}

// TeamArtRig shares the viewport clock. Re-presenting the same event batch
// must neither restart a shot nor leave a duplicate in the reaction pool.
void teamRouting() {
    for (auto kind:{R::Link,R::Drone}) for (bool high:{true,false}) {
        State s{}; s.seed=24017; s.tick=47; s.remaining=1;
        auto& p=s.players[2]; p.active=true; p.pos=A;
        if (kind==R::Drone) { p.hp=0.f; p.action=Action::Down; }
        s.players[0].active=true; s.players[0].pos=B;
        Fx fx,control;
        Frame a,b;
        control.update(s,0.f,2); b.draw(control,high);
        s.events[s.eventCount++]=cue(kind);
        fx.update(s,0.f,2); a.draw(fx,high);
        CHECK(a.triangles()>b.triangles() && fx.kick()==0.f);
        fx.update(s,.56f,2); a.draw(fx,high);
        s.eventCount=0; control.update(s,.56f,2); b.draw(control,high);
        a.equals(b);
    }
    std::puts("Link and Drone reach the team rig once per tick and expire on its clock");
}

// Isolate a burst from the always-on rig by subtracting the same scene
// without the event. A friendly core should recede only at the observer.
void burstClearance() {
    for(bool high:{true,false})for(auto element:{Element::Fire,Element::Corruption}) {
        auto strength=[&](Vec2 at,int owner) {
            State s{}; s.seed=24017; s.tick=240;
            auto& p=s.players[2]; p.active=true; p.pos=at; p.element=element;
            const float base=sample(s,high).energy();
            s.events[0]={EventKind::Blast,element,A,A,2.6f,owner,0};
            s.eventCount=1;
            return sample(s,high).energy()-base;
        };
        const Vec2 away{61,71};
        const float far=strength(away,2);
        CHECK(far>1.f && strength(A,2)<far*.55f);
        const float danger=strength(A,-1);
        CHECK(danger>1.f && std::abs(strength(away,-1)-danger)<danger*.005f);
    }
}

void fireClearance() {
    State s{}; s.seed=24017; s.tick=240;
    auto& p=s.players[2]; p.active=true; p.pos=A; p.element=Element::Corruption;
    auto& h=s.hazards[s.hazardCount++]; h.kind=HazardKind::Fire; h.hostile=false; h.pos=A;
    h.element=Element::Fire; h.radius=1.5f; h.duration=2.f; h.phase=.26f;
    const auto near=sample(s);
    p.pos={61,71};
    const auto far=sample(s);
    CHECK(near.energy()<.38f*far.energy() && near.triangles()<far.triangles());
    CHECK(sample(s,false).triangles()<far.triangles()*.69f);
    h.phase=0.f; const auto fresh=sample(s);
    CHECK(fresh.energy()>far.energy()*2.f);
    // A hostile cue is independent of the friendly fire mask. Its vertices
    // are emitted first, untouched by a field drawn after it.
    auto& beam=s.hazards[s.hazardCount++];
    beam.kind=HazardKind::Beam; beam.hostile=true; beam.pos=A-Vec2{3,0};
    beam.to=A+Vec2{3,0}; beam.radius=1.14f; beam.duration=1.f; beam.phase=.84f;
    std::swap(h,beam); p.pos=A;
    const auto both=sample(s);
    s.hazardCount=1;
    const auto danger=sample(s);
    s.hazardCount=0; const auto hero=sample(s);
    Geo a,b;
    const auto count=danger.add.vertices.size()-hero.add.vertices.size();
    CHECK(count>30 && both.add.vertices.size()>danger.add.vertices.size());
    a.vertices.assign(both.add.vertices.begin(),both.add.vertices.begin()+count);
    b.vertices.assign(danger.add.vertices.begin(),danger.add.vertices.begin()+count);
    compare(a,b);
    std::puts("Fire clears the local torso and fades by 400 ms, beam geometry preserved");
}

void flood() {
    State s{}; s.tick=650; s.seed=24017; s.enemyCount=s.remaining=116; s.bots=11;
    for (int i=0;i<s.enemyCount;++i) {
        auto& e=s.enemies[i]; e.id=unsigned(i+1); e.hp=100; e.radius=.39f;
        e.pos={41.f+float(i%12)*.87f,39.f+float(i/12)*.81f}; e.action=EnemyAction::Chase;
    }
    for (int i=0;i<MaxPlayers;++i) {
        auto& p=s.players[i]; p.active=true; p.pos={35.f+float(i),32};
        p.diver=i==2?Diver::Sable:i==1?Diver::Rook:Diver::Vesper;
        p.mutation=i==2?Mutation::Recall:i==1?Mutation::Foundry:Mutation::Scissor;
        p.fused=true; p.pin=p.pos+Vec2{3,2}; p.pinTicks=14;
    }
    auto& slam=s.hazards[s.hazardCount++]; slam.kind=HazardKind::Slam; slam.pos=B;
    slam.radius=2.65f; slam.duration=1; slam.phase=.86f;
    auto& beam=s.hazards[s.hazardCount++]; beam.kind=HazardKind::Beam; beam.pos=A;
    beam.to=B+Vec2{5,0}; beam.radius=.41f; beam.duration=.93f; beam.phase=.84f;
    Geo rims,rimsAfter;
    const int edge=drawDangerRims(rims,s);
    CHECK(edge>0 && std::size_t(edge)<rims.vertices.size());
    Fx fx,base;
    Frame full,low,control;
    std::size_t peak=0,reduced=0;
    for (int tick=0;tick<24;++tick) {
        ++s.tick; s.eventCount=0;
        base.update(s,TickDt,2); control.draw(base);
        // All four simultaneous weapons, then every stage from all seats.
        for (int i=0;i<4;++i)
            s.events[s.eventCount++]=cue(i==2?R::Recall:i==1?R::Foundry:R::Scissor,i==1?B:A,B,i);
        for (int i=0;i<4;++i)
            s.events[s.eventCount++]=cue(i==2?R::Ricochet:i==1?R::Scrap:R::Guillotine,A,B,i);
        s.events[s.eventCount++]=cue(R::StreetStart);
        s.events[s.eventCount++]=cue(R::Tyrant);
        while (s.eventCount<MaxEvents) {
            const int k=s.eventCount,seat=k%4;
            const R kind=R(int(R::SparkRun)+(k/4)%4);
            const Vec2 hit=s.enemies[(k+tick)%s.enemyCount].pos;
            const bool hop=kind==R::SparkRun || kind==R::Assist;
            s.events[s.eventCount++]=cue(kind,hop?hit-Vec2{3.f,1.f}:hit,hit,seat,unsigned(k));
        }
        fx.update(s,TickDt,2); full.draw(fx); low.draw(fx,false);
        CHECK(full.lights.size()<=control.lights.size()+3 && low.lights.size()==full.lights.size());
        CHECK(full.lights.size()>control.lights.size() && fx.kick()==0.f);
        CHECK(dist(foot(full.lights[control.lights.size()].pos),A)<1.4f);
        peak=std::max(peak,full.triangles()-control.triangles());
        reduced=std::max(reduced,low.triangles()-control.triangles());
    }
    CHECK(peak>1100 && peak<3400 && reduced<peak);
    CHECK(drawDangerRims(rimsAfter,s)==edge); compare(rims,rimsAfter);
    s.players={}; s.enemyCount=s.eventCount=s.hazardCount=0; ++s.tick;
    fx.update(s,.75f,2); full.draw(fx);
    CHECK(full.triangles()==0 && full.lights.empty());
    std::printf("116 enemies, four fused divers and %d triggers per tick, high +%zu and low +%zu peak triangles\n",
                MaxEvents,peak,reduced);
}

void leadingHit() {
    State s{}; s.seed=24017; s.tick=117; s.enemyCount=s.remaining=116;
    auto& p=s.players[2]; p.active=true; p.pos=A; p.diver=Diver::Sable;
    for (int i=0;i<s.enemyCount;++i) {
        auto& e=s.enemies[i]; e.id=unsigned(i+1); e.pos=i?Vec2{57.f+float(i%10),48.f+float(i/10)}:B;
        e.radius=.39f; e.hp=100; e.action=EnemyAction::Chase;
        s.events[s.eventCount++]={i?EventKind::Kill:EventKind::Hit,i?Element::Fire:Element::Corruption,
                                 i?Vec2{60,50}:A,e.pos,38.f,i?1:2,e.id};
    }
    const auto draw=sample(s,false);
    CHECK(std::count_if(draw.lights.begin(),draw.lights.end(),[](const Light& light) {
        return dist(foot(light.pos),B)<.01f && light.color.b>light.color.r && light.intensity>1.f;
    })==1);
    std::puts("The observer's confirmed impact survives 115 subsequent kills");
}
} // namespace

int main() {
    releases();
    markers();
    fusion();
    direction();
    robustness();
    tyrants();
    crew();
    hierarchy();
    teamRouting();
    burstClearance();
    fireClearance();
    flood();
    leadingHit();
}

