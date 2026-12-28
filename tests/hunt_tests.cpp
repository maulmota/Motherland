#include "game.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numbers>

namespace {
using namespace ml;
using enum EnemyAction;
using enum EnemyKind;
using enum BossForm;
using Inputs = std::array<Input,MaxPlayers>;
constexpr float pi = std::numbers::pi_v<float>;
[[noreturn]] void fail(const char* check, int line) {
    std::fprintf(stderr,"hunt_tests.cpp(%d) %s\n",line,check);
    std::exit(1);
}
#define CHECK(test) do { if (!(test)) fail(#test,__LINE__); } while(false)
bool close(float a, float b) { return std::abs(a-b)<.001f; }
int ticks(float duration) { return int(std::ceil(duration/TickDt-.0001f)); }

Map arena(unsigned seed=24017) {
    Map m;
    m.seed=seed;
    m.tiles.fill(Tile::Asphalt);
    m.spawn={50.5f,50.5f};
    for (auto& room:m.rooms) room={m.spawn,15.f};
    return m;
}
int fields(const State& s, HazardKind kind) {
    int n=0;
    for (int i=0; i<s.hazardCount; ++i) n += s.hazards[i].kind==kind;
    return n;
}
int events(const State& s, EventKind kind) {
    int n=0;
    for (int i=0; i<s.eventCount; ++i) n += s.events[i].kind==kind;
    return n;
}

// Isolate one actor and wait out the gate brain's private readiness.
// All subsequent attack selection, motion and contact use Sim::step.
Enemy& place(Sim& sim, EnemyKind kind, BossForm form, float distance=7.f) {
    auto& s=sim.state;
    s.room=RoomCount-1;
    s.wave=s.waveTotal=1;
    s.bossForm=form;
    s.reinforcements=s.hazardCount=s.pickupCount=0;
    s.enemyCount=s.remaining=1;
    auto& e=s.enemies[0];
    e={};
    e.id=4000;
    e.kind=kind;
    e.bossForm=form;
    e.radius=kind==Boss ? 1.72f : kind==Warden ? .65f : .51f;
    e.hp=e.maxHp=1400;
    e.duration=1.25f;
    e.pos=s.players[0].pos;
    s.players[0].pos.x+=distance;
    s.players[0].invuln=0;
    return e;
}

void start(Sim& sim) {
    const auto& e=sim.state.enemies[0];
    for (int t=0; t<160 && e.action!=Windup; ++t) sim.step({});
    CHECK(e.action==Windup && e.phase==0);
}

void release(Sim& sim, Element element, Vec2 escape={}) {
    const auto& s=sim.state;
    const auto& e=s.enemies[0];
    const auto target=e.target;
    const auto count=s.hazardCount;
    const auto initial=s.hazards;
    const int frames=ticks(e.duration);
    const float heading=e.yaw;
    Inputs input{};
    input[0].move=escape;
    for (int i=0; i<frames; ++i) {
        CHECK(e.action==Windup && e.target==target && e.yaw==heading);
        CHECK(s.hazardCount==count);
        for (int j=0; j<count; ++j) {
            const auto& h=s.hazards[j];
            CHECK(h.id==initial[j].id && h.pos==initial[j].pos && h.to==initial[j].to);
            CHECK(h.hostile && h.element==element && h.duration>=e.duration);
            CHECK(close(h.phase*h.duration,e.phase*e.duration));
        }
        sim.step(input);
        if (i+1<frames) CHECK(!events(s,EventKind::EnemyAttack) && !events(s,EventKind::Hurt));
    }
    CHECK(e.action==Strike && e.phase==0 && events(s,EventKind::EnemyAttack)==1);
    for (int i=0; i<s.eventCount; ++i) if (s.events[i].kind==EventKind::EnemyAttack) {
        const auto& event=s.events[i];
        CHECK(event.id==e.id && event.from==e.pos && event.to==target);
        CHECK(event.value==float(e.pattern) && event.element==element);
    }
}

void bandits() {
    for (const bool shield : {true,false}) {
        const auto kind=shield ? Warden : Hexer;
        const auto element=shield ? Element::Fire : Element::Arc;
        for (bool escort : {false,true}) for (bool dodge : {false,true}) {
            const Map m=arena();
            Sim sim(m);
            auto& s=sim.state;
            auto& e=place(sim,kind,Guardian,shield ? 2.65f : 9.5f);
            // The same attacker hits at full strength on the road and at
            // first-circuit solo strength when escorting a guardian.
            if(!escort)s.room=0;
            start(sim);
            CHECK(e.pattern==0 && e.duration==(shield ? .90f : 1.06f));
            CHECK(ticks(e.duration)==(shield ? 54 : 64));
            CHECK(s.hazardCount==1 && fields(s,HazardKind::Slam)==1);
            const auto& mark=s.hazards[0];
            CHECK(mark.radius==(shield ? 1.55f : 1.9f) && mark.pos==e.target && mark.to==e.target);
            CHECK(close(dist(e.pos,e.target),shield ? 1.55f : 9.5f));
            release(sim,element,dodge ? Vec2{0,1} : Vec2{});
            CHECK(!s.hazardCount && e.duration==.24f && e.pos==m.spawn);
            CHECK(events(s,EventKind::Hurt)==int(!dodge));
            CHECK(close(s.players[0].hp,100.f-(dodge ? 0.f : shield ? 15.f : 11.f)*(escort?.78f:1.f)));
            CHECK((s.players[0].afflictions[unsigned(Affix::Static)-1]>0)==(!shield && !dodge));
            for (int i=0; i<15; ++i) sim.step({});
            CHECK(e.action==Recover && e.duration==(shield ? .82f : .75f));
            const int pause=ticks(e.duration);
            for (int i=0; i<pause; ++i) {
                CHECK(e.action==Recover && e.pos==m.spawn);
                sim.step({});
            }
            CHECK(e.action==Chase);
            sim.step({});
            CHECK(shield ? e.vel.x>0 : length(e.vel)>1.f);
        }

        Map m=arena();
        for (int z=0; z<MapSize; ++z) m.tiles[z*MapSize+52]=Tile::Block;
        Sim covered(m);
        const auto& e=place(covered,kind,Guardian,shield ? 3.f : 8.f);
        for (int t=0; t<120; ++t) {
            covered.step({});
            CHECK(!covered.state.hazardCount && e.action!=Windup);
        }
    }
    const Map m=arena();
    Sim sim(m);
    auto& e=place(sim,Hexer,Guardian,4.f);
    e.action=Chase;
    sim.step({});
    CHECK(e.vel.x<0 && std::abs(e.vel.z)>1.f);
}

void openers(BossForm form, bool dodge) {
    auto m=arena();
    if (form!=Widow) m.tiles[50*MapSize+60]=Tile::Block;
    Sim sim(m);
    const auto& s=sim.state;
    const auto& e=place(sim,Boss,form);
    start(sim);
    const Vec2 target=e.target;
    const Vec2 escape=dodge ? (form==Widow ? Vec2{-1,0} : Vec2{0,1}) : Vec2{};
    if (form==Harvester) {
        CHECK(e.pattern==0 && ticks(e.duration)==69 && fields(s,HazardKind::Beam)==1);
        CHECK(s.hazards[0].pos==e.pos && s.hazards[0].to==target);
        CHECK(target.x>58.f && target.x<58.29f && m.clearSegment(e.pos,target,e.radius));
        release(sim,Element::Fire,escape);
        CHECK(close(dist(e.pos,m.spawn),7.f-2.35f));
    } else if (form==Widow) {
        CHECK(e.pattern==2 && ticks(e.duration)==78 && fields(s,HazardKind::Slam)==3);
        CHECK(s.hazards[0].pos==s.players[0].pos);
        release(sim,Element::Corruption,escape);
        CHECK(fields(s,HazardKind::Pool)==3 && s.hazards[0].pos==target);
    } else {
        CHECK(e.pattern==3 && ticks(e.duration)==78 && fields(s,HazardKind::Beam)==3);
        CHECK(close(s.hazards[0].to.x,60.f));
        release(sim,Element::Arc,escape);
        CHECK(fields(s,HazardKind::Beam)==3 && s.hazards[0].phase==0);
        CHECK(s.hazards[0].duration==e.duration);
    }
    CHECK(events(s,EventKind::Hurt)==int(!dodge));
    for (int i=0; i<100 && e.action==Strike; ++i) {
        const auto before=e.pos;
        sim.step({});
        CHECK(m.walkable(e.pos,e.radius) && dist(e.pos,before)<.7f);
        CHECK(!events(s,EventKind::Hurt));
    }
    CHECK(e.action==Recover && e.duration>=1.f);
    if (form==Harvester) CHECK(dist(e.pos,target)<.001f);
    if (form==Obelisk) CHECK(!s.hazardCount);
}

void moves(BossForm form, int stage) {
    const Map m=arena();
    Sim sim(m);
    auto& s=sim.state;
    auto& e=place(sim,Boss,form);
    e.stage=stage;
    auto& p=s.players[0];
    p.invuln=120;
    const auto elem=form==Harvester ? Element::Fire : form==Widow ? Element::Corruption : Element::Arc;
    int seen=0;
    for (int turn=0; turn<5; ++turn) {
        // Keep the next target in reach. Clear previous volleys and remove
        // summons to isolate one complete move without other attack events.
        p.pos=e.pos+Vec2{6,0};
        s.hazardCount=0;
        s.enemyCount=s.remaining=1;
        start(sim);
        CHECK(e.pattern>=0 && e.pattern<4);
        seen|=1<<e.pattern;
        const Vec2 origin=e.pos, target=e.target;
        const int pattern=e.pattern;
        CHECK(e.duration>=.75f);
        if (pattern==1) CHECK(!s.hazardCount);
        else CHECK(s.hazardCount>0);
        if (form==Harvester && pattern==3)
            CHECK(fields(s,HazardKind::Beam)==1 && fields(s,HazardKind::Slam)==2);
        if (form==Obelisk && pattern==3) CHECK(fields(s,HazardKind::Beam)==3+stage);
        if (form==Widow && pattern==3) CHECK(fields(s,HazardKind::Slam)==3);
        release(sim,elem);
        if (pattern==1) {
            CHECK(fields(s,HazardKind::Bolt)==5+2*stage);
            for (int i=0; i<s.hazardCount; ++i) {
                const auto& h=s.hazards[i];
                const Vec2 expected=dir(e.yaw+float(i-2-stage)*pi/15.f);
                CHECK(h.hostile && h.element==elem && h.phase==0);
                CHECK(dot(normalized(h.vel),expected)>.99999f && close(length(h.vel)*h.duration,17.f));
            }
        } else if (form==Harvester) {
            if (pattern==0 || pattern==3) CHECK(close(dist(e.pos,p.pos),2.35f));
            if (pattern==2) CHECK(events(s,EventKind::Blast)==(stage ? 3 : 2));
            if (pattern==3) CHECK(fields(s,HazardKind::Slam)==2);
        } else if (form==Widow) {
            if (pattern==0) CHECK(dist(e.pos,origin)>2 && close(dist(e.pos,target),2.15f));
            if (pattern==2) CHECK(fields(s,HazardKind::Pool)==3+stage);
            if (pattern==3) {
                CHECK(s.enemyCount==3+stage && fields(s,HazardKind::Slam)==2);
                for (int j=1; j<s.enemyCount; ++j)
                    CHECK(s.enemies[j].kind==Hound && s.enemies[j].radius<.42f && s.enemies[j].action==Idle);
            }
        } else if (pattern==2) CHECK(fields(s,HazardKind::Shockwave)==1);
        int beams=0;
        const int strike=ticks(e.duration);
        for (int frame=0; frame<strike; ++frame) {
            CHECK(e.action==Strike);
            if (form==Obelisk && pattern==3) {
                CHECK(fields(s,HazardKind::Beam)==3+stage);
                for (int j=0; j<s.hazardCount; ++j) {
                    const auto& h=s.hazards[j];
                    CHECK(h.pos==origin && m.clearSegment(h.pos,h.to));
                    // The next spoke turns by 28% of the preceding gap.
                    const float pitch=2*pi/float(3+stage);
                    const float angle=yaw(h.to-origin)-e.yaw-pitch*j;
                    CHECK(close(std::abs(std::remainder(angle,2*pi)),pitch*.28f*float(1+beams)));
                }
            }
            sim.step({});
            if (form==Obelisk && pattern==3 && events(s,EventKind::Blast)) ++beams;
        }
        CHECK(e.action==Recover && e.duration>=.85f);
        if (form==Harvester && (pattern==0 || pattern==3)) CHECK(dist(e.pos,target)<.001f);
        if (form==Harvester && pattern==3) CHECK(events(s,EventKind::Blast)==2);
        if (form==Widow && pattern==3) CHECK(events(s,EventKind::Blast)==1);
        if (form==Obelisk && pattern==3) CHECK(beams==(stage ? 2 : 1) && !s.hazardCount);
        if (form==Obelisk && pattern==2) CHECK(fields(s,HazardKind::Shockwave)==(stage ? 2 : 1));
        const int recovery=ticks(e.duration);
        for (int t=0; t<recovery; ++t) {
            CHECK(e.action==Recover);
            sim.step({});
        }
        CHECK(e.action==Chase);
    }
    CHECK(seen==15);
}

void thresholds(BossForm form) {
    const Map m=arena();
    Sim sim(m);
    auto& s=sim.state;
    auto& e=place(sim,Boss,form);
    start(sim);
    CHECK(s.hazardCount>0);
    for (int stage=1; stage<=2; ++stage) {
        const int old=s.enemyCount;
        e.hp=stage==1 ? .63f*e.maxHp : .30f*e.maxHp;
        sim.step({});
        CHECK(e.action==Stagger && e.stage==stage);
        CHECK(!s.hazardCount && !events(s,EventKind::Hurt));
        CHECK(s.enemyCount==s.remaining && s.enemyCount>old);
        const auto first=form==Harvester ? Warden : form==Widow ? Hound : Drone;
        CHECK(s.enemies[old].kind==first);
        for (int i=old; i<s.enemyCount; ++i) {
            const auto& add=s.enemies[i];
            CHECK(add.action==Idle && add.duration>0 && m.walkable(add.pos,add.radius));
            if (form==Widow) CHECK(add.kind==Hound && add.radius<.42f && add.bossForm==Widow);
        }
        if (form==Obelisk) CHECK(s.enemies[old+1].kind==Hexer);
        if (form==Harvester) CHECK(s.enemies[old+1].kind==(stage==1 ? Raider : Gunner));
    }
}

float openerTime(Difficulty difficulty, unsigned depth) {
    const Map m=arena();
    Sim sim(m,Diver::Vesper,false,depth,m.seed,0,difficulty);
    const auto& e=place(sim,Boss,Harvester);
    start(sim);
    return e.duration;
}

float turn(unsigned seed) {
    const Map m=arena(seed);
    Sim sim(m);
    const auto& e=place(sim,Boss,Obelisk);
    start(sim);
    release(sim,Element::Arc);
    const Vec2 ray=sim.state.hazards[0].to-e.pos;
    return yaw(ray)-e.yaw;
}

void tradesAndInterrupts() {
    const Map m=arena();
    for (EnemyKind kind : {Boss,Warden,Hexer}) {
        Sim sim(m,Diver::Sable);
        const auto& s=sim.state;
        const auto& e=place(sim,kind,kind==Boss ? Harvester : Guardian,kind==Warden ? 2.5f : 7.f);
        start(sim);
        // Arrange for the carbine's first contact on the release tick.
        const int aim=ticks(diverAttackTime(Diver::Sable,0)*diverAttackPhase(Diver::Sable,0));
        const int wait=ticks(e.duration)-aim;
        for (int t=0; t<wait; ++t) sim.step({});
        Inputs in{};
        in[0].attack=true;
        in[0].aim=pi;
        for (int t=0; t<aim; ++t) sim.step(in);
        CHECK(events(s,EventKind::Hit)==1 && e.hp<e.maxHp);
        if (kind==Hexer) {
            CHECK(e.action==Stagger && !s.hazardCount && !events(s,EventKind::Hurt));
            CHECK(!events(s,EventKind::EnemyAttack));
        } else {
            CHECK(e.action==Strike && events(s,EventKind::Hurt)==1);
            CHECK(events(s,EventKind::EnemyAttack)==1);
        }
    }
}

void broodPounce() {
    const Map m=arena();
    Sim sim(m);
    auto& s=sim.state;
    auto& e=place(sim,Hound,Widow,3.f);
    e.radius=.39f;
    start(sim);
    const Vec2 at=e.pos, mark=e.target;
    CHECK(ticks(e.duration)==36 && s.hazardCount==1);
    CHECK(mark==s.players[0].pos && s.hazards[0].pos==mark);
    release(sim,Element::Corruption,{0,1});
    CHECK(dist(at,e.pos)>2.f && close(dist(e.pos,mark),.9f));
    CHECK(s.players[0].hp==100 && !s.hazardCount);
}

void blockedPlow() {
    Map m=arena();
    // A clear firing line is too narrow for the chassis to follow.
    m.tiles[51*MapSize+54]=Tile::Block;
    Sim sim(m);
    const auto& e=place(sim,Boss,Harvester);
    start(sim);
    CHECK(e.pattern==1 && e.pos==m.spawn && !sim.state.hazardCount);
    release(sim,Element::Fire);
    CHECK(fields(sim.state,HazardKind::Bolt)==5);
    for (int i=0; i<40; ++i) sim.step({});
    CHECK(close(sim.state.players[0].hp,100.f-10.f*.78f));
}

void capacity() {
    const Map m=arena();
    Sim sim(m);
    auto& s=sim.state;
    const auto& e=place(sim,Boss,Obelisk);
    s.hazardCount=MaxHazards;
    for (auto& h:s.hazards) {
        h.kind=HazardKind::Slam;
        h.pos=h.to={15,15};
        h.radius=1;
        h.duration=60;
    }
    for (int t=0; t<160; ++t) {
        sim.step({});
        CHECK(e.action!=Windup && !events(s,EventKind::Hurt) && s.hazardCount==MaxHazards);
    }
    s.hazardCount=0;
    sim.step({});
    CHECK(e.action==Windup && fields(s,HazardKind::Beam)==3);
}

void ringCrossings() {
    // Choose a middle stage that opens with the two-pulse crush. Read the
    // live ring edge for each dash rather than scripting a contact tick.
    for (unsigned seed=1; seed<=64; ++seed) {
        const auto m=arena(seed);
        Sim sim(m);
        auto& s=sim.state;
        auto& e=place(sim,Boss,Obelisk,6.f);
        auto& p=s.players[0];
        e.stage=1;
        start(sim);
        if (e.pattern!=2) continue;
        release(sim,Element::Arc);
        int dashes=0;
        for (int frame=0; frame<190 && s.hazardCount; ++frame) {
            Inputs input{};
            const float distance=dist(p.pos,e.pos);
            if (distance<6.f) input[0].move={1,0};
            for (int i=0; i<s.hazardCount; ++i) {
                const auto& h=s.hazards[i];
                if (h.kind!=HazardKind::Shockwave) continue;
                const float gap=distance-h.radius*h.phase;
                if (gap>0 && gap<1.6f && p.dashCd==0) {
                    input[0].move={-1,0};
                    input[0].dash=true;
                }
            }
            sim.step(input);
            dashes+=events(s,EventKind::Dash);
            CHECK(!events(s,EventKind::Hurt));
        }
        CHECK(dashes==2 && !s.hazardCount && p.hp==p.maxHp);
        return;
    }
    CHECK(false);
}

void endDuringSpokes() {
    const Map m=arena();
    Sim sim(m,Diver::Sable);
    auto& s=sim.state;
    auto& e=place(sim,Boss,Obelisk);
    s.players[0].invuln=10;
    start(sim);
    release(sim,Element::Arc);
    CHECK(fields(s,HazardKind::Beam)==3);
    Inputs input{};
    input[0].attack=true;
    input[0].aim=pi;
    const int frames=ticks(diverAttackTime(Diver::Sable,0)*diverAttackPhase(Diver::Sable,0));
    for (int n=1; n<frames; ++n) sim.step(input);
    e.hp=1;
    sim.step(input);
    CHECK(e.action==Dead && !s.remaining && !s.hazardCount);
    for (int t=0; t<60 && s.phase==RunPhase::Combat; ++t) {
        sim.step({});
        CHECK(!events(s,EventKind::Hurt) && !s.hazardCount);
    }
    CHECK(s.phase==RunPhase::Victory);
}

void pressure() {
    const Map m=arena();
    Sim sim(m);
    sim.setRoster(3,0,{Diver::Vesper,Diver::Sable});
    auto& s=sim.state;
    auto& e=place(sim,Hexer,Guardian,6.f);
    s.players[1].pos=e.pos+Vec2{0,7};
    s.enemyCount=s.remaining=6;
    for (int i=1; i<6; ++i) {
        auto& bystander=s.enemies[i];
        bystander=e;
        bystander.id=e.id+i;
        bystander.pos=e.pos+Vec2{-8.f,float(i)};
        bystander.duration=15;
    }
    while ((e.id+s.seed)%3u) e.id+=10;
    start(sim);
    CHECK(e.target==s.players[1].pos);
    const auto mark=e.target;
    sim.setRoster(1);
    release(sim,Element::Arc);
    CHECK(e.target==mark && !events(s,EventKind::Hurt));
}

void crowd() {
    const Map m=arena();
    Sim sim(m);
    auto& s=sim.state;
    place(sim,Hexer,Guardian);
    auto& p=s.players[0];
    p.invuln=100;
    s.enemyCount=s.remaining=MaxEnemies;
    for (int i=0; i<MaxEnemies; ++i) {
        auto& e=s.enemies[i];
        e=s.enemies[0];
        e.id=4000+i;
        e.pos=p.pos+dir(2.f*pi*float(i)/MaxEnemies)*7.f;
    }
    int last=0, starts=0;
    for (int t=1; t<=370; ++t) {
        sim.step({});
        CHECK(s.enemyCount==MaxEnemies && s.hazardCount<=MaxHazards);
        for (const auto& e:s.enemies) {
            CHECK(m.walkable(e.pos,e.radius));
            if (e.action==Windup && e.phase==0) {
                CHECK(!last || t-last>=17);
                ++starts;
                last=t;
            }
        }
    }
    CHECK(starts>=12);
}
} // namespace

int main() {
    bandits();
    for (BossForm form : {Harvester,Widow,Obelisk}) {
        for (bool dodge : {false,true}) openers(form,dodge);
        for (int stage=0; stage<3; ++stage) moves(form,stage);
        thresholds(form);
    }
    CHECK(openerTime(Difficulty::Story,1)>openerTime(Difficulty::Standard,1));
    CHECK(openerTime(Difficulty::Onslaught,1)>openerTime(Difficulty::Cataclysm,1));
    CHECK(openerTime(Difficulty::Cataclysm,1)>openerTime(Difficulty::Cataclysm,7));
    CHECK(close(openerTime(Difficulty::Cataclysm,7),
                openerTime(Difficulty::Cataclysm,std::numeric_limits<unsigned>::max())));
    CHECK(turn(24017)*turn(24018)<0);
    tradesAndInterrupts();
    broodPounce();
    blockedPlow();
    capacity();
    ringCrossings();
    endDuringSpokes();
    pressure();
    crowd();
    std::puts("Motherland hunt tests passed");
}
