#include "game.hpp"
#include "expedition.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>

namespace {
using namespace ml;
using Inputs = std::array<Input,MaxPlayers>;
#define CHECK(test) do { if (!(test)) { \
    std::fprintf(stderr,"boss_pressure_tests.cpp line %d: %s\n",__LINE__,#test); \
    std::exit(1); } } while (false)

Map arena() {
    Map map{};
    map.seed=24017;
    map.tiles.fill(Tile::Asphalt);
    map.spawn={50.5f,50.5f};
    for (auto& room:map.rooms) room={map.spawn,14};
    for (auto& site:map.sites) site={map.spawn,10};
    return map;
}

// Isolate a threshold, then use the live 60 Hz movement, attack and
// collision code. The boss and its normal phase summons remain targetable.
Enemy& setup(Sim& sim,const Map& map,int stage=1,int heat=0,BossForm form=BossForm::Guardian) {
    auto& s=sim.state;
    s.room=RoomCount-1;
    s.wave=s.waveTotal=1;
    s.reinforcements=s.hazardCount=s.pickupCount=0;
    s.enemyCount=s.remaining=1;
    s.bossForm=form;
    s.grid.traceTicks=std::uint16_t(unsigned(heat)*heatInterval(s.difficulty));
    auto& p=s.players[0];
    p.pos=map.spawn+Vec2{7,0};
    p.invuln=0;
    p.dashCd=8;
    auto& e=s.enemies[0];
    e={};
    e.id=4200;
    e.kind=EnemyKind::Boss;
    e.bossForm=form;
    e.stage=stage-1;
    e.hp=stage==1 ? 860.f : 400.f;
    e.maxHp=1400;
    e.radius=1.72f;
    e.duration=1.25f;
    e.pos=map.spawn;
    return e;
}

int events(const State& s,EventKind kind) {
    int count=0;
    for (int i=0;i<s.eventCount;++i) count+=s.events[i].kind==kind;
    return count;
}

void activation() {
    const auto m=arena();
    const auto lines=[&](unsigned depth,int stage,int heat,Difficulty d=Difficulty::Standard,
                         BossForm form=BossForm::Guardian) {
        Sim sim(m,Diver::Vesper,false,depth,m.seed,0,d);
        auto& e=setup(sim,m,stage,heat,form);
        sim.step({});
        CHECK(e.stage==stage && e.action==EnemyAction::Stagger && sim.state.remaining>1);
        return sim.state.hazardCount;
    };
    CHECK(lines(10,2,6,Difficulty::Story)==0);
    CHECK(lines(1,1,4)==0 && lines(1,2,4)==0);
    CHECK(lines(1,1,5)==1 && lines(1,2,6)==1);
    CHECK(lines(2,1,0)==1 && lines(2,2,0)==1);
    CHECK(lines(2,2,3)==2 && lines(2,1,5)==2);
    CHECK(lines(3,1,0)==1 && lines(3,2,0)==2);
    for (auto form:{BossForm::Guardian,BossForm::Harvester,BossForm::Widow,BossForm::Obelisk}) {
        CHECK(lines(5,1,0,Difficulty::Onslaught,form)==2);
        CHECK(lines(5,2,5,Difficulty::Cataclysm,form)==2);
    }
    Sim raid(m,Diver::Vesper,false,5,m.seed);
    auto& e=setup(raid,m,1,6);
    raid.state.grid.raid=true;
    raid.step({});
    CHECK(e.stage==0 && raid.state.hazardCount==0 && raid.state.remaining==1);
}

void stepOut(Vec2 move,bool hitFirst,bool hitSecond) {
    auto m=arena();
    m.tiles[50*MapSize+60]=Tile::Block;
    Sim sim(m,Diver::Rook,false,5,m.seed);
    auto& s=sim.state;
    setup(sim,m);
    const Vec2 mark=s.players[0].pos;
    sim.step({});
    CHECK(s.hazardCount==2);
    const auto a=s.hazards[0], b=s.hazards[1];
    CHECK(a.hostile && b.hostile && a.kind==HazardKind::Beam && b.kind==HazardKind::Beam);
    CHECK(a.duration==1.f && b.duration==1.65f && a.phase==0 && b.phase==0);
    CHECK(a.pos==m.spawn && a.to.x<60.001f && a.to.x>59.99f && a.to.z==mark.z);
    CHECK(b.pos.x==mark.x && b.to.x==mark.x && b.pos.z<mark.z && b.to.z>mark.z);
    CHECK(m.clearSegment(a.pos,a.to) && m.clearSegment(b.pos,b.to));
    for (int tick=1;tick<=99;++tick) {
        Inputs in{};
        // Wait 0.4 s, then walk for 0.4 s as the slowest diver with dash spent.
        if (tick>24 && tick<=48) in[0].move=move;
        sim.step(in);
        CHECK(!events(s,EventKind::Dash) && !events(s,EventKind::EnemyAttack));
        CHECK(events(s,EventKind::Hurt)==int((tick==60 && hitFirst) || (tick==99 && hitSecond)));
        CHECK(events(s,EventKind::Blast)==int(tick==60 || tick==99));
        CHECK((s.enemies[0].action==EnemyAction::Windup)==(tick>=75));
        CHECK(s.hazardCount==int(tick<60)+int(tick<99)+int(tick>=75));
        for (int i=0;i<s.hazardCount;++i) {
            const auto& h=s.hazards[i];
            if (h.kind==HazardKind::Slam) {
                CHECK(tick>=75 && h.duration>1.f);
                continue;
            }
            const auto& original=h.id==a.id ? a : b;
            CHECK(h.id==original.id && h.pos==original.pos && h.to==original.to);
            CHECK(std::abs(h.duration*h.phase-float(tick)*TickDt)<.0001f);
        }
    }
    CHECK((s.players[0].hp==s.players[0].maxHp)==(!hitFirst && !hitSecond));
}

void highHeat() {
    const auto m=arena();
    // A captured site and two ticks until maximum heat. Clock changes
    // can affect the next threshold, never a line already on screen.
    Sim sim(m,Diver::Rook,false,1,m.seed);
    auto& e=setup(sim,m);
    auto& s=sim.state;
    s.grid.taken=1;
    s.grid.traceTicks=std::uint16_t(5*heatInterval(s.difficulty)-2);
    sim.step({});
    CHECK(heatLevel(s)==5 && s.hazardCount==1);
    const auto line=s.hazards[0];
    for (int tick=1;tick<=60;++tick) {
        Inputs in{};
        if (tick>24 && tick<=48) in[0].move={0,1};
        sim.step(in);
        CHECK(heatLevel(s)==6 && s.hazardCount==int(tick<60));
        CHECK(!events(s,EventKind::Hurt) && !events(s,EventKind::Dash));
        if (tick<60) CHECK(s.hazards[0].id==line.id && s.hazards[0].to==line.to);
    }
    CHECK(e.stage==1 && events(s,EventKind::Blast)==1);
}

void ceiling() {
    const auto m=arena();
    for (auto form:{BossForm::Guardian,BossForm::Harvester,BossForm::Widow,BossForm::Obelisk}) {
        Sim sim(m,Diver::Sable,false,101,m.seed,0,Difficulty::Cataclysm);
        setup(sim,m,2,6,form);
        auto& s=sim.state;
        auto& p=s.players[0];
        p.boons=0;
        p.maxHp=p.hp=diverHp(p.diver);
        sim.step({});
        CHECK(s.hazardCount==2);
        for (int tick=1;tick<=120;++tick) {
            sim.step({});
            CHECK(!events(s,EventKind::EnemyAttack));
            CHECK(events(s,EventKind::Hurt)==int(tick==60 || tick==99));
            if (tick<106)
                for (int i=1;i<s.enemyCount;++i) CHECK(s.enemies[i].action!=EnemyAction::Windup);
        }
        CHECK(std::abs(p.hp-18.f)<.001f);
    }
}

void exits() {
    for (int layout=0;layout<3;++layout) {
        auto m=arena();
        if (layout==0) m.tiles[50*MapSize+54]=Tile::Block; // Hidden behind cover.
        if (layout==1) m.tiles[52*MapSize+57]=Tile::Block; // One short arm.
        if (layout==2) for (int x=54;x<=61;++x) {       // No lateral exit.
            m.tiles[49*MapSize+x]=m.tiles[51*MapSize+x]=Tile::Block;
        }
        Sim sim(m,Diver::Vesper,false,5,m.seed);
        setup(sim,m);
        sim.step({});
        CHECK(sim.state.hazardCount==int(layout==1));
    }
    // The lead can sidestep but their teammate is trapped along the second cut.
    auto m=arena();
    for (int z=52;z<61;++z) m.tiles[z*MapSize+56]=m.tiles[z*MapSize+58]=Tile::Block;
    Sim sim(m,Diver::Vesper,false,5,m.seed);
    sim.setRoster(3);
    setup(sim,m);
    auto& s=sim.state;
    s.players[1].pos=m.spawn+Vec2{7,3};
    sim.step({});
    CHECK(s.hazardCount==1 && s.hazards[0].pos==m.spawn);
}

void interference() {
    const auto m=arena();
    for (int layout=0;layout<4;++layout) {
        Sim sim(m,Diver::Rook,false,5,m.seed);
        setup(sim,m);
        auto& s=sim.state;
        const int before=s.hazardCount=layout<2 ? 1 : MaxHazards-(layout==2);
        for (int i=0;i<before;++i) {
            auto& h=s.hazards[i];
            h={};
            h.pos=h.to=s.players[0].pos;
            h.kind=layout==1 ? HazardKind::Pool : HazardKind::Slam;
            h.hostile=layout<2;
            h.radius=1;
            h.duration=10;
        }
        sim.step({});
        CHECK(s.hazardCount==before+int(layout==2));
        if (layout==2) CHECK(s.hazards[before].kind==HazardKind::Beam);
    }
    // A Gunner is aiming but has no hazard yet. Respect that existing tell.
    Sim sim(m,Diver::Sable,false,5,m.seed);
    setup(sim,m);
    auto& s=sim.state;
    s.remaining=s.enemyCount=2;
    auto& gunner=s.enemies[1];
    gunner={};
    gunner.id=4201;
    gunner.kind=EnemyKind::Gunner;
    gunner.action=EnemyAction::Windup;
    gunner.pos=m.spawn+Vec2{3,2};
    gunner.hp=gunner.maxHp=55;
    gunner.duration=.85f;
    sim.step({});
    CHECK(s.hazardCount==0 && gunner.action==EnemyAction::Windup);
}

void cancellation() {
    const auto m=arena();
    Sim sim(m,Diver::Sable,false,5,m.seed);
    auto& e=setup(sim,m);
    auto& s=sim.state;
    sim.step({});
    CHECK(s.hazardCount==2);
    const auto old=s.hazards[1].id;
    e.hp=400;
    sim.step({});
    CHECK(e.stage==2 && s.hazardCount==2 && s.hazards[0].id>old);
    CHECK(!events(s,EventKind::Hurt));
    // Let a real rifle shot end the fight before the warning completes.
    s.remaining=s.enemyCount=1;
    e.hp=1;
    Inputs in{};
    in[0].attack=true;
    in[0].aim=std::numbers::pi_v<float>;
    for (int tick=0;tick<18 && e.hp>0;++tick) sim.step(in);
    CHECK(e.hp==0 && s.hazardCount==0 && s.remaining==0);
    for (int tick=0;tick<120 && s.phase==RunPhase::Combat;++tick) {
        sim.step({});
        CHECK(!events(s,EventKind::Hurt) && !s.hazardCount);
    }
    CHECK(s.phase==RunPhase::Victory);
}

void droppedTarget() {
    const auto m=arena();
    Sim sim(m,Diver::Vesper,false,5,m.seed);
    sim.setRoster(3);
    auto& s=sim.state;
    setup(sim,m);
    s.players[1].pos=m.spawn+Vec2{0,5};
    sim.step({});
    CHECK(s.hazardCount==2 && s.hazards[0].to.x==m.spawn.x);
    const auto a=s.hazards[0], b=s.hazards[1];
    sim.setRoster(1);
    sim.step({});
    CHECK(s.hazardCount==2 && s.hazards[0].id==a.id && s.hazards[1].id==b.id);
    CHECK(s.hazards[0].to==a.to && s.hazards[1].pos==b.pos && s.hazards[1].to==b.to);
}

void rosterScaling() {
    const auto m=arena();
    for (auto tier:{Difficulty::Story,Difficulty::Standard,Difficulty::Cataclysm})
    for (unsigned depth:{1u,2u,3u,8u}) for (int seats:{1,4}) {
        Sim sim(m,Diver::Vesper,false,depth,m.seed,0,tier);
        sim.setRoster(std::uint8_t((1u<<seats)-1));
        auto& s=sim.state;
        // Enter from the road so the real spawn, then each roster change,
        // has to agree on both maximum health and progress through a phase.
        s.phase=RunPhase::Travel;
        s.room=RoomCount-1;
        s.wave=s.remaining=s.enemyCount=s.hazardCount=s.pickupCount=s.reinforcements=0;
        for (int i=0;i<seats;++i) s.players[i].pos=m.spawn+Vec2{7.f,float(i)};
        sim.step({});
        auto& e=s.enemies[0];
        CHECK(s.enemyCount==1 && e.kind==EnemyKind::Boss && e.hp==e.maxHp);
        const float base=tier!=Difficulty::Story && depth>=3 ? 1.12f : 1.f;
        const float extra=tier==Difficulty::Story ? .67f : depth==1 ? 1.10f : 1.35f;
        const float district=districtHealth(depth,tier);
        // This fixture alternates local and roaming bosses. The third
        // district replaces its normal guardian with a tyrant.
        const float target=depth==1?1.85f:depth==3?2.25f:1.60f;
        const float opening=target*(tier==Difficulty::Story?1.2f:1.f);
        const float weight=districtHealth(std::min(4u,depth),tier)/district;
        const float pace=std::max(1.f,.5f+(opening-.5f)*weight);
        auto life=[&](int n){return 1390.f*(district*(base+extra*std::max(0,n-1)))*pace;};
        CHECK(std::abs(e.maxHp-life(seats))<.01f);
        e.stage=1;
        e.hp=e.maxHp*.41f;
        // A guard follows ordinary party scaling. The little brood never scales.
        s.remaining=s.enemyCount=3;
        auto& guard=s.enemies[1];
        guard={};
        guard.kind=EnemyKind::Raider;
        guard.maxHp=guard.hp=100.f*(1.f+.67f*(seats-1));
        auto& brood=s.enemies[2];
        brood={};
        brood.kind=EnemyKind::Hound;
        brood.radius=.39f;
        brood.maxHp=22;
        brood.hp=9;
        for (unsigned mask:{15u,3u,5u,1u,0u,14u,15u,1u}) {
            sim.setRemoteRoster(std::uint8_t(mask),std::uint8_t(mask));
            const int n=std::popcount(mask);
            CHECK(std::abs(e.maxHp-life(n))<.01f && std::abs(e.hp-.41f*life(n))<.01f);
            CHECK(e.stage==1 && std::abs(guard.hp-100.f*(1.f+.67f*std::max(0,n-1)))<.01f);
            CHECK(brood.hp==9 && brood.maxHp==22);
        }
    }
}

void recoveryWindow() {
    const auto m=arena();
    Sim sim(m,Diver::Sable,false,3,m.seed);
    auto& s=sim.state;
    auto& e=setup(sim,m);
    for (auto action:{EnemyAction::Idle,EnemyAction::Chase,EnemyAction::Windup,EnemyAction::Strike,
                      EnemyAction::Stagger,EnemyAction::Dead,EnemyAction::Recover}) {
        e.action=action;
        CHECK(guardianVulnerable(s,e)==(action==EnemyAction::Recover));
    }
    e.hp=0; CHECK(!guardianVulnerable(s,e));
    e.hp=e.maxHp;
    e.kind=EnemyKind::Elite; CHECK(!guardianVulnerable(s,e));
    e.kind=EnemyKind::Boss;
    s.grid.raid=true; CHECK(!guardianVulnerable(s,e));
    s.grid.raid=false;
    --s.room; CHECK(!guardianVulnerable(s,e));
    ++s.room;
    s.phase=RunPhase::Victory; CHECK(!guardianVulnerable(s,e));

    // Compare actual carbine hits in otherwise identical states, including
    // both layers of the Blackout shield. Stagger is a phase break.
    auto shot=[&](unsigned depth,Difficulty tier,EnemyAction action,int relays) {
        Sim test(m,Diver::Sable,false,depth,m.seed,0,tier);
        auto& boss=setup(test,m);
        boss.hp=boss.maxHp;
        boss.action=action;
        auto& grid=test.state.grid;
        if (relays>=0) { grid.taken=8; grid.relays=std::uint8_t(relays); }
        Inputs in{};
        in[0].attack=true;
        in[0].aim=std::numbers::pi_v<float>;
        for (int tick=0;tick<18 && boss.hp==boss.maxHp;++tick) test.step(in);
        return boss.maxHp-boss.hp;
    };
    for (auto tier:{Difficulty::Story,Difficulty::Standard,Difficulty::Onslaught,Difficulty::Cataclysm})
    for (unsigned depth:{1u,2u,3u,4u}) for (int relays:{-1,0,1,3}) {
        const float normal=shot(depth,tier,EnemyAction::Stagger,relays);
        const float recovery=shot(depth,tier,EnemyAction::Recover,relays);
        const float factor=tier!=Difficulty::Story && depth>=3 ? 1.5f : 1.f;
        CHECK(normal>0 && std::abs(recovery-normal*factor)<.01f);
    }
}
} // namespace

int main() {
    activation();
    stepOut({},true,true);
    stepOut({1,0},true,false);
    stepOut({0,1},false,true);
    stepOut({1,1},false,false);
    stepOut({-1,-1},false,false);
    highHeat();
    ceiling();
    exits();
    interference();
    cancellation();
    droppedTarget();
    rosterScaling();
    recoveryWindow();
    std::puts("Boss pressure: phase cuts, cover, footwork, roster, recovery and cancellation passed.");
}
