#include "game.hpp"
#include "modifiers.hpp"
#include "run_clock.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>

namespace {
using namespace ml;
using enum EnemyKind;
using enum EnemyAction;
using enum BossForm;
constexpr float pi=std::numbers::pi_v<float>;
constexpr unsigned frost=24021,rain=24022;

#define CHECK(test) do { if (!(test)) { \
    std::fprintf(stderr,"regional_combat_tests.cpp(%d) %s\n",__LINE__,#test); \
    std::exit(1); } } while (false)

bool close(float a,float b) { return std::abs(a-b)<.001f; }
int ticks(float t) { return int(std::ceil(t/TickDt-.0001f)); }

Map arena(unsigned seed) {
    Map m;
    m.seed=seed;
    m.tiles.fill(Tile::Asphalt);
    m.spawn={50.5f,50.5f};
    for (auto& room:m.rooms) room={m.spawn,15.f};
    m.rooms[RoomCount-2].center.x-=20.f;
    return m;
}

int count(const State& s,HazardKind kind) {
    int n=0;
    for (int i=0;i<s.hazardCount;++i) n+=s.hazards[i].kind==kind;
    return n;
}
int events(const State& s,EventKind kind) {
    int n=0;
    for (int i=0;i<s.eventCount;++i) n+=s.events[i].kind==kind;
    return n;
}

void openingRoster() {
    for (auto seed:{frost,rain}) {
        const auto map=generateMap(seed);
        const Sim sim(map);
        const auto& s=sim.state;
        CHECK(s.bossForm==(seed==frost ? Whiteout : Maelstrom));
        bool melee=false,ranged=false;
        for (int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            CHECK(e.radius>0 && e.hp>0 && map.walkable(e.pos,e.radius));
            melee|=e.kind==(seed==frost ? Skater : Leech);
            ranged|=e.kind==(seed==frost ? Howitzer : Conduit);
        }
        CHECK(melee && ranged);
    }
}

// Only replace the opening formation. Let the initial private readiness
// elapse, then drive attack choice, movement and contact through Sim::step.
struct Trial {
    Map map;
    Sim sim;
    State& s=sim.state;
    Enemy& e=s.enemies[0];
    Player& p=s.players[0];

    Trial(EnemyKind kind,BossForm form,float distance,Diver diver=Diver::Rook,
          Difficulty difficulty=Difficulty::Standard,int seats=1)
        :map(arena(form==Maelstrom || kind==Conduit || kind==Leech ? rain : frost)),
         sim(map,diver,false,1,map.seed,0,difficulty) {
        if (seats>1) sim.setRoster(std::uint8_t((1u<<seats)-1u),0,{diver});
        s.room=kind==Boss ? RoomCount-1 : 0;
        s.wave=s.waveTotal=1;
        s.tyrant=Tyrant::None;
        s.bossForm=form;
        s.reinforcements=s.hazardCount=s.pickupCount=0;
        s.enemyCount=s.remaining=1;
        e={};
        e.id=4100;
        e.kind=kind;
        e.bossForm=form;
        e.radius=kind==Boss ? 1.72f : kind==Skater ? .48f : kind==Leech ? .43f :
                 kind==Howitzer ? .91f : .6f;
        e.hp=e.maxHp=1500;
        e.pos=map.spawn;
        e.duration=1.3f;
        p.pos=e.pos+Vec2{distance,0};
        p.invuln=0;
        p.dashCd=10;
    }

    void start() {
        for (int i=0;i<240 && e.action!=Windup;++i) sim.step({});
        CHECK(e.action==Windup && e.phase==0 && s.hazardCount>0);
    }

    // Stand still for the first 400 ms. Every delayed field must be locked
    // on frame zero and agree with the release event even after a sidestep.
    void release(Vec2 escape={}) {
        const auto hazards=s.hazards;
        const int size=s.hazardCount;
        const auto mark=e.target;
        const auto heading=e.yaw;
        const int frames=ticks(e.duration);
        for (int n=0;n<frames;++n) {
            CHECK(e.action==Windup && e.target==mark && e.yaw==heading);
            CHECK(s.hazardCount==size && map.walkable(e.pos,e.radius));
            for (int i=0;i<size;++i) {
                const auto& h=s.hazards[i];
                CHECK(h.hostile && h.phase<1.f && !h.relayShot);
                CHECK(h.kind==HazardKind::Slam || h.kind==HazardKind::Beam);
                CHECK(h.id==hazards[i].id && h.pos==hazards[i].pos && h.to==hazards[i].to);
                CHECK(h.duration>=e.duration && h.radius==hazards[i].radius);
                CHECK(map.clearSegment(h.pos,h.to));
                CHECK(close(h.phase*h.duration,float(n)*TickDt));
            }
            Input input{};
            if (n>=24) input.move=escape;
            sim.step({input});
            CHECK(!events(s,EventKind::Dash));
            if (n+1<frames) CHECK(!events(s,EventKind::Hurt) && !events(s,EventKind::EnemyAttack));
        }
        CHECK(e.action==Strike && e.phase==0 && events(s,EventKind::EnemyAttack)==1);
        for (int i=0;i<s.eventCount;++i) {
            const auto& ev=s.events[i];
            if (ev.kind==EventKind::EnemyAttack)
                CHECK(ev.id==e.id && ev.value==float(e.pattern) && ev.from==e.pos && ev.to==mark);
        }
    }
};

void units() {
    struct Case { EnemyKind kind; float gap,damage; int frames; };
    constexpr Case cases[]={{Skater,6.25f,11,51},{Howitzer,9,14,81},{Leech,2.65f,7,42},{Conduit,9,10,75}};
    for (auto [kind,gap,damage,frames]:cases) {
        for (bool dodge:{false,true}) {
            Trial t(kind,Guardian,gap);
            auto& [map,sim,s,e,p]=t;
            t.start();
            const auto origin=e.pos;
            CHECK(ticks(e.duration)==frames);
            CHECK(s.hazardCount==(kind==Howitzer ? 2 : 1));
            const auto aim=p.pos;
            if (kind==Skater) {
                CHECK(s.hazards[0].kind==HazardKind::Beam && s.hazards[0].to==e.target);
                CHECK(s.hazards[0].pos==origin && e.target.x>aim.x+1.f);
            } else CHECK(s.hazards[0].kind==HazardKind::Slam && s.hazards[0].pos==aim);
            if (kind==Howitzer) CHECK(close(s.hazards[1].duration,e.duration+.55f) && s.hazards[1].pos.x>aim.x+3.f);
            t.release(dodge ? Vec2{0,1} : Vec2{});
            CHECK(events(s,EventKind::Hurt)==int(!dodge));
            CHECK(close(p.hp,p.maxHp-(dodge ? 0.f : damage)));
            CHECK(afflicted(p,Affix::Siphon)==(kind==Leech && !dodge));
            if (kind==Skater || kind==Leech) CHECK(close(dist(e.pos,aim),kind==Skater ? .95f : 1.05f));
            if (kind==Conduit) CHECK(count(s,HazardKind::Pool)==1 && s.hazards[0].pos==aim);
            while (e.action==Strike) {
                sim.step({});
                CHECK(map.walkable(e.pos,e.radius) && !events(s,EventKind::Hurt));
            }
            CHECK(e.action==Recover && e.duration>=.5f);
            if (kind==Skater) CHECK(dist(e.target,e.pos)<.001f);
            else CHECK(dist(e.pos,origin)<.001f);
            if (kind==Leech) CHECK((p.energy<p.maxEnergy)==!dodge);
        }
        Trial interrupt(kind,Guardian,gap,Diver::Sable);
        interrupt.start();
        Input shot{}; shot.attack=true; shot.aim=pi;
        for (int i=0;i<15 && interrupt.e.action==Windup;++i) interrupt.sim.step({shot});
        CHECK(interrupt.e.action==Stagger && !interrupt.s.hazardCount && !interrupt.p.hurt);

        Trial blocked(kind,Guardian,6);
        for (int z=0;z<MapSize;++z) blocked.map.tiles[z*MapSize+53]=Tile::Block;
        for (int i=0;i<145;++i) {
            blocked.sim.step({});
            CHECK(blocked.e.action!=Windup && !blocked.s.hazardCount);
        }
    }
}

void artilleryAndWater() {
    Trial shielded(Leech,Guardian,2.5f);
    shielded.p.shield=20.f;
    shielded.start();
    shielded.release();
    CHECK(shielded.p.shield<20.f && !afflicted(shielded.p,Affix::Siphon));

    Trial closeUp(Howitzer,Guardian,1.8f);
    for (int i=0;i<110;++i) closeUp.sim.step({});
    CHECK(!closeUp.s.hazardCount && closeUp.e.action==Chase && closeUp.e.vel.x<0);
    closeUp.start();
    CHECK(dist(closeUp.e.pos,closeUp.p.pos)>=4.5f);

    Trial shell(Howitzer,Guardian,7.f);
    shell.start();
    const auto far=shell.s.hazards[1].pos;
    shell.release({1,0});
    CHECK(shell.s.hazardCount==1 && shell.s.hazards[0].pos==far && !shell.p.hurt);
    shell.p.pos=far;
    for (int tick=1;tick<=33;++tick) {
        shell.sim.step({});
        CHECK(events(shell.s,EventKind::Hurt)==int(tick==33));
    }

    Trial edge(Skater,Guardian,6.25f);
    edge.map.tiles[50*MapSize+58]=Tile::Block;
    edge.start();
    CHECK(edge.e.target.x<57.53f && edge.map.clearSegment(edge.e.pos,edge.e.target,edge.e.radius));
    edge.release({0,1});
    while (edge.e.action==Strike) edge.sim.step({});
    CHECK(edge.map.walkable(edge.e.pos,edge.e.radius) && dist(edge.e.pos,edge.e.target)<.001f);

    Trial water(Conduit,Guardian,7.f);
    water.start();
    const auto old=water.e.target;
    water.release({0,1});
    CHECK(water.s.hazards[0].kind==HazardKind::Pool && water.s.hazards[0].pos==old);
    water.start();
    CHECK(count(water.s,HazardKind::Beam)==1 && count(water.s,HazardKind::Slam)==1);
    const auto& wire=water.s.hazards[water.s.hazardCount-1];
    CHECK(wire.pos==old && wire.to==water.p.pos && wire.phase==0);

    // Dropping the nearer guest cannot move a locked pool onto the host.
    Trial guest(Conduit,Guardian,9.f,Diver::Rook,Difficulty::Standard,2);
    const auto anchor=guest.e.pos+Vec2{0,5};
    guest.s.players[1].pos=anchor;
    guest.start();
    CHECK(guest.e.target==anchor);
    guest.sim.setRoster(1);
    guest.release();
    CHECK(guest.s.hazardCount==1 && guest.s.hazards[0].pos==anchor && guest.p.hp==guest.p.maxHp);
}

void patterns(BossForm form,int stage) {
    Trial t(Boss,form,7.f,Diver::Rook,Difficulty::InsaneIII);
    auto& [map,sim,s,e,p]=t;
    e.stage=stage;
    s.runTicks=6*clockRankTicks;
    int seen=0;
    for (int turn=0;turn<4;++turn) {
        // Isolate the next tell from the previous pool or travelling wave.
        s.hazardCount=0;
        p.pos=e.pos+Vec2{7,0};
        p.invuln=0;
        p.dashCd=20;
        t.start();
        CHECK(e.pattern>=0 && e.pattern<4 && e.duration>=1.f);
        seen|=1<<e.pattern;
        const auto origin=e.pos,mark=p.pos;
        const int beams=count(s,HazardKind::Beam),slams=count(s,HazardKind::Slam);
        if (form==Whiteout) {
            if (e.pattern==0) CHECK(beams==1+int(stage>0) && !slams);
            if (e.pattern==1 || e.pattern==3) CHECK(beams==2 && slams==1);
            if (e.pattern==2) CHECK(!beams && slams==1 && e.target==origin);
        } else {
            if (e.pattern==0) CHECK(!beams && slams==3);
            if (e.pattern==1) CHECK(beams==2 && !slams);
            if (e.pattern==2) CHECK(beams==1 && slams==1+int(stage>0));
            if (e.pattern==3) CHECK(beams==2 && slams==1);
        }
        // No dash even at the fastest pace. Step away from the curled
        // arm or the side fracture. Cross the impeller diagonally. For
        // twin drills wait for both tracks to go dark, then step onto one.
        const Vec2 axis=dir(e.yaw),side{-axis.z,axis.x};
        const bool bridge=form==Whiteout && e.pattern==3;
        Vec2 escape=side;
        if (e.pattern==2) escape=axis;
        if (form==Maelstrom && e.pattern==1) escape=normalized(axis+side);
        if (e.pattern==0 && s.hazardCount>1 && dot(s.hazards[1].pos-p.pos,side)>0) escape=-side;
        t.release(bridge ? Vec2{} : escape);
        if (form==Whiteout && e.pattern==0)
            CHECK(close(dist(origin,e.pos),std::clamp(dist(origin,mark)-3.f,0.f,3.5f)));
        else CHECK(origin==e.pos);
        if (form==Whiteout && e.pattern==2) CHECK(count(s,HazardKind::Shockwave)==1);
        while (e.action==Strike) {
            Input walk{};
            if (bridge || (form==Whiteout && e.pattern==2)) walk.move=escape;
            sim.step({walk});
            CHECK(!count(s,HazardKind::Bolt) && !events(s,EventKind::EnemyAttack));
        }
        CHECK(e.action==Recover && e.duration>=1.f && map.walkable(e.pos,e.radius));
        CHECK(!count(s,HazardKind::Beam) && !count(s,HazardKind::Slam));
        if (form==Maelstrom && (e.pattern==2 || e.pattern==3)) CHECK(count(s,HazardKind::Pool)>0);
        while (e.action==Recover) sim.step({});
        CHECK(e.action==Chase && p.hp==p.maxHp);
    }
    CHECK(seen==15);
}

void coverAndCapacity() {
    Trial alley(Boss,Whiteout,7);
    for (int x=54;x<MapSize;++x) for (int z:{49,51}) alley.map.tiles[z*MapSize+x]=Tile::Block;
    alley.start();
    // A lane the full width of the service tunnel has no exit. The
    // replacement stamp allows a retreat on foot, even without a dash.
    CHECK(alley.e.pattern==1 && alley.s.hazardCount==1 && alley.s.hazards[0].kind==HazardKind::Slam);
    CHECK(alley.s.hazards[0].pos==alley.p.pos && alley.e.duration>=1.35f);
    alley.release({1,0});
    CHECK(alley.p.hp==alley.p.maxHp && alley.e.pos==alley.map.spawn);

    for (auto form:{Whiteout,Maelstrom}) {
        Trial busy(Boss,form,7);
        auto& s=busy.s;
        s.hazardCount=MaxHazards-1;
        for (int i=0;i<s.hazardCount;++i) {
            auto& h=s.hazards[i];
            h.kind=HazardKind::Slam;
            h.duration=60;
            h.radius=1;
            h.pos=h.to={15,15};
        }
        for (int i=0;i<120;++i) {
            busy.sim.step({});
            CHECK(busy.e.action!=Windup && s.hazardCount==MaxHazards-1 && !events(s,EventKind::EnemyAttack));
        }
        s.hazardCount=0;
        busy.start();
        CHECK(s.hazardCount==(form==Whiteout ? 1 : 2));
    }
}

void footwork() {
    for (const auto form:{Whiteout,Maelstrom}) for (bool dodge:{false,true}) {
        Trial t(Boss,form,7.f);
        t.start();
        CHECK(t.e.pattern==(form==Whiteout ? 0 : 2));
        t.release(!dodge ? Vec2{} : form==Whiteout ? Vec2{0,1} : Vec2{1,0});
        CHECK(events(t.s,EventKind::Hurt)==int(!dodge));
        if (dodge) {
            while (t.e.action==Strike) t.sim.step({});
            CHECK(t.p.hp==t.p.maxHp);
        }
    }
    for (bool dodge:{false,true}) {
        Trial t(Boss,Whiteout,5.f);
        t.e.stage=1;
        t.start();
        CHECK(t.e.pattern==2);
        t.release(dodge ? Vec2{1,0} : Vec2{});
        CHECK(t.s.hazardCount==1 && t.s.hazards[0].kind==HazardKind::Shockwave);
        int hits=0;
        for (int i=0;i<132;++i) {
            t.sim.step({});
            hits+=events(t.s,EventKind::Hurt);
        }
        CHECK(hits==int(!dodge) && !count(t.s,HazardKind::Shockwave));
    }
    Trial core(Boss,Whiteout,2.7f);
    core.e.stage=1;
    core.start();
    core.release();
    CHECK(events(core.s,EventKind::Hurt)==1 && count(core.s,HazardKind::Shockwave)==1);
    const float after=core.p.hp;
    for (int i=0;i<132;++i) core.sim.step({});
    CHECK(core.p.hp==after);
}

void paceAndFallback() {
    // The clock crosses a rank in the middle of a locked drill. Both the
    // release and the impact must still land on the original frame.
    Trial crossing(Boss,Whiteout,7.f);
    crossing.s.runTicks=2*clockRankTicks-120;
    crossing.start();
    CHECK(clockRank(crossing.s)==2 && ticks(crossing.e.duration)==81);
    crossing.release();
    CHECK(clockRank(crossing.s)==3 && events(crossing.s,EventKind::Hurt)==1);

    // Waiting a long time on the first map must not turn this one hit
    // into a one-shot. After eight minutes the early solo reduction
    // expires, even when no districts have been cleared.
    Trial late(Boss,Whiteout,7.f);
    late.s.runTicks=110*clockRankTicks;
    late.start();
    CHECK(ticks(late.e.duration)==78);
    late.release();
    CHECK(close(late.p.maxHp-late.p.hp,30.f));
    // Conversely, advancing through multiple summons before rank five
    // retains the early solo safety margin.
    Trial quick(Boss,Whiteout,7.f);
    quick.s.depth=7;
    quick.s.runTicks=0;
    quick.start();quick.release();
    Trial first(Boss,Whiteout,7.f);
    first.start();first.release();
    CHECK(first.p.hp<first.p.maxHp && close(quick.p.hp,first.p.hp));

    for (auto form:{Whiteout,Maelstrom}) {
        Trial classic(Boss,form,7.f);
        classic.s.bossForm=classic.e.bossForm=Guardian;
        classic.e.stage=2;
        classic.start();
        CHECK(classic.e.pattern==3 && classic.s.hazards[0].element==Element::Corruption);
        classic.release({0,1});
        for (int i=0;i<classic.s.eventCount;++i)
            if (classic.s.events[i].kind==EventKind::EnemyAttack)
                CHECK(classic.s.events[i].element==Element::Corruption);
    }
}

void crowd(BossForm form,int number,int seats) {
    Trial t(Boss,form,7,Diver::Rook,Difficulty::InsaneIII,seats);
    auto& [map,sim,s,e,p]=t;
    s.enemyCount=s.remaining=number;
    for (int j=0;j<seats;++j) {
        s.players[j].invuln=120;
        s.players[j].pos=map.spawn+dir(float(j)*pi*.5f)*.65f;
    }
    for (int i=0;i<number;++i) {
        auto& b=s.enemies[i];
        b=e;
        b.id=4100+i;
        b.pos=map.spawn+dir(float(i)*2.f*pi/float(number))*7.f;
    }
    unsigned last=0,seen=0;
    for (int frame=0;frame<1500;++frame) {
        std::array<Vec2,maxGuardians> before{};
        for (int i=0;i<number;++i) before[i]=s.enemies[i].pos;
        sim.step({});
        CHECK(s.remaining==number && s.hazardCount<MaxHazards && !count(s,HazardKind::Bolt));
        CHECK(count(s,HazardKind::Pool)<=3+seats);
        for (int i=0;i<number;++i) {
            const auto& b=s.enemies[i];
            CHECK(map.walkable(b.pos,b.radius));
            CHECK(dist(before[i],b.pos)<.5f);
        }
        for (int i=0;i<s.eventCount;++i) {
            const auto& ev=s.events[i];
            if (ev.kind!=EventKind::EnemyAttack) continue;
            CHECK(ev.id>=4100 && ev.id<4100u+unsigned(number));
            CHECK(!last || s.tick-last>=33u);
            last=s.tick;
            seen|=1u<<(ev.id-4100);
        }
    }
    CHECK(seen==(1u<<number)-1u);
    // Synchronized stage breaks cancel only their owners' pending lines.
    for (int i=0;i<number;++i) s.enemies[i].hp=.60f*s.enemies[i].maxHp;
    sim.step({});
    CHECK(s.enemyCount>number && s.enemyCount<=number+3+seats);
    CHECK(!count(s,HazardKind::Beam) && !count(s,HazardKind::Slam));
    int ranged=0;
    for (int i=number;i<s.enemyCount;++i) {
        const auto& add=s.enemies[i];
        CHECK(add.action==Idle && map.walkable(add.pos,add.radius));
        if (form==Whiteout) CHECK(add.kind==Skater || add.kind==Howitzer);
        else CHECK(add.kind==Leech || add.kind==Conduit);
        ranged+=add.kind==Howitzer || add.kind==Conduit;
    }
    CHECK(ranged==1);
}

void relayOwnerDeath() {
    Trial t(Boss,Whiteout,6.f,Diver::Sable);
    auto& [map,sim,s,e,p]=t;
    s.depth=8;
    s.grid.taken=8;
    s.enemyCount=s.remaining=2;
    auto& other=s.enemies[1];
    other=e;
    other.id=4201;
    other.pos=map.spawn+Vec2{6,7};
    e.hp=.60f*e.maxHp;
    sim.step({});
    CHECK(s.hazardCount==1 && isRelayBeam(s.hazards[0]));
    const auto first=s.hazards[0].id;
    s.enemyCount=s.remaining=2;
    e.hp=1;
    Input shot{}; shot.attack=true; shot.aim=pi;
    for (int i=0;i<15 && e.hp>0;++i) sim.step({shot});
    CHECK(!e.hp && s.remaining==1 && s.phase==RunPhase::Combat);
    CHECK(s.hazardCount==1 && isRelayBeam(s.hazards[0]) && s.hazards[0].id!=first);
    CHECK(s.hazards[0].phase==0 && s.hazards[0].pos==other.pos);
    p.invuln=10;
    for (int i=0;i<200 && s.enemies[0].action!=Windup;++i) sim.step({});
    CHECK(s.enemies[0].id==4201 && s.enemies[0].action==Windup);
}
} // namespace

int main() {
    CHECK(themeFor(frost)==Theme::Frost && themeFor(rain)==Theme::Rain);
    CHECK(districtBoss(frost,1)==Whiteout && districtBoss(rain,1)==Maelstrom);
    openingRoster();
    units();
    artilleryAndWater();
    coverAndCapacity();
    footwork();
    paceAndFallback();
    for (const auto form:{Whiteout,Maelstrom}) {
        for (int stage=0;stage<3;++stage) patterns(form,stage);
        for (int n=1;n<=5;++n) for (int seats:{1,4}) crowd(form,n,seats);
    }
    relayOwnerDeath();
    std::puts("Regional combat, telegraphs, counterplay and simultaneous guardians passed.");
    return 0;
}
