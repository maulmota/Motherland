#include "game.hpp"
#include "expedition.hpp"
#include "pilot.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {
using namespace ml;
using Inputs=std::array<Input,MaxPlayers>;
using enum EnemyAction;
[[noreturn]] void fail(const char* check,int line) {
    std::fprintf(stderr,"tyrant_tests.cpp(%d) %s\n",line,check);
    std::exit(1);
}
#define CHECK(x) do { if (!(x)) fail(#x,__LINE__); } while(false)

Map arena() {
    Map m{};
    m.seed=24017;
    m.tiles.fill(Tile::Asphalt);
    m.spawn={50.5f,50.5f};
    for (auto& room:m.rooms) room={m.spawn,14.f};
    for (auto& site:m.sites) site={m.spawn,10.f};
    return m;
}
bool close(float a,float b) { return std::abs(a-b)<.001f; }
int count(const State& s,EventKind kind) {
    int n=0;
    for (int i=0;i<s.eventCount;++i) {
        const auto& ev=s.events[i];
        n+=ev.kind==kind && (kind!=EventKind::Trigger || ev.value==float(Reaction::Tyrant));
    }
    return n;
}

// Replace just the opening formation. Allow the real gate readiness to
// expire before requesting any moves. All attacks pass through Sim::step.
Enemy& setup(Sim& sim,Tyrant kind,int stage=0,bool siege=false) {
    auto& s=sim.state;
    s.room=RoomCount-1;
    s.tyrant=kind;
    s.siege=siege;
    s.bossForm=BossForm::Guardian;
    s.wave=s.waveTotal=1;
    s.remaining=s.enemyCount=1;
    s.pickupCount=s.hazardCount=s.reinforcements=0;
    s.grid={};
    s.street={};
    auto& e=s.enemies[0];
    e={};
    e.kind=EnemyKind::Boss;
    e.id=7100;
    e.radius=1.72f;
    e.pos=s.players[0].pos;
    e.maxHp=2400.f;
    e.hp=2000.f-700.f*stage;
    e.stage=stage;
    e.duration=1.25f;
    for (auto& p:s.players) if (p.active) {
        p.pos=e.pos+Vec2{7,0};
        p.invuln=0;
        p.boons=0;
        p.mutation=Mutation::None;
        p.reactor=0;
        p.hp=p.maxHp=diverHp(p.diver);
        p.shield=0;
    }
    return e;
}
void start(Sim& sim) {
    auto& s=sim.state;
    const auto& boss=s.enemies[0];
    for (int frame=0;frame<250 && boss.action!=Windup;++frame) sim.step({});
    CHECK(boss.action==Windup && boss.phase==0 && count(s,EventKind::Trigger)==1);
    CHECK(s.hazardCount>0 && s.hazardCount<=6);
    for (int i=0;i<s.hazardCount;++i) {
        const auto& h=s.hazards[i];
        CHECK(h.hostile && h.phase==0 && h.duration>=1.1f && !h.relayShot);
    }
}
void contact(Sim& sim,int slot,Vec2 target,Element element=Element::Corruption) {
    for (int tick=0;tick<40;++tick) {
        Inputs in{};
        in[slot].attack=!tick;
        in[slot].aim=yaw(target-sim.state.players[slot].pos);
        in[slot].element=int(element);
        sim.step(in);
        if (count(sim.state,EventKind::Hit)) return;
    }
    CHECK(false);
}

void legs() {
    const Map m=arena();
    for (int stage=0;stage<3;++stage) for (bool exposed:{false,true}) {
        Sim sim(m,Diver::Sable,false,5,m.seed);
        auto& s=sim.state;
        auto& e=setup(sim,Tyrant::Engine,stage);
        start(sim);
        CHECK(e.pattern==(stage==1?3:0) && s.hazardCount==1+stage);
        CHECK(close(e.duration,1.35f));
        for (int i=0;i<s.hazardCount;++i)
            CHECK(s.hazards[i].kind==HazardKind::Slam && s.hazards[i].element==Element::Fire);
        auto& p=s.players[0];
        const float sign=e.pattern==0?1.f:-1.f;
        p.pos=e.pos+Vec2{0,sign*(exposed?6.f:-6.f)};
        const auto hp=e.hp;
        contact(sim,0,e.pos,Element::Fire);
        CHECK(e.hp<hp);
        if (exposed) {
            CHECK(e.action==Recover && close(e.duration,1.75f) && guardianVulnerable(s,e));
            CHECK(!s.hazardCount && count(s,EventKind::Trigger)==1);
            for (int tick=0;tick<81;++tick) {
                sim.step({});
                CHECK(!count(s,EventKind::EnemyAttack) && !count(s,EventKind::Hurt));
            }
        } else {
            CHECK(e.action==Windup && s.hazardCount==1+stage);
            // Walking onto the glowing side while a prior burn ticks cannot
            // break the leg without a new direct contact.
            p.pos=e.pos+Vec2{0,sign*6.f};
            for (int tick=0;tick<45;++tick) sim.step({});
            CHECK(e.action==Windup && e.hp<hp-28.f && s.hazardCount==1+stage);
        }
    }
}

void ritual() {
    const Map m=arena();
    for (int slain=0;slain<=2;++slain) {
        Sim sim(m,Diver::Sable,false,5,m.seed);
        auto& s=sim.state;
        auto& e=setup(sim,Tyrant::Prophet);
        auto& p=s.players[0];
        start(sim);
        CHECK(e.pattern==3 && close(e.duration,1.55f) && s.remaining==3);
        CHECK(e.target==s.enemies[1].pos);
        const auto life=e.hp;
        const auto mark=p.pos;
        // A third, unmarked small hound must survive. The ordinary death
        // animation of the first target compacts this row before release.
        auto& unrelated=s.enemies[s.enemyCount++];
        unrelated=s.enemies[1];
        unrelated.id=8910;
        unrelated.pos=m.spawn+Vec2{-8,0};
        unrelated.duration=20.f;
        ++s.remaining;
        for (int n=0;n<slain;++n) {
            int row=1;
            while (row<s.enemyCount && s.enemies[row].hp<=0) ++row;
            CHECK(row<s.enemyCount && s.enemies[row].id!=8910);
            const auto& pup=s.enemies[row];
            CHECK(pup.kind==EnemyKind::Hound && pup.radius<.42f);
            p.pos=pup.pos+Vec2{1.7f,0};
            contact(sim,0,pup.pos);
            CHECK(s.kills==n+1);
            if (n==1) CHECK(e.action==Recover && !s.hazardCount);
            for (int tick=0;tick<24;++tick) sim.step({});
        }
        p.pos=mark;
        for (int n=0;n<100 && e.action==Windup;++n) sim.step({});
        CHECK(s.remaining==2 && s.kills==slain && p.kills==slain);
        CHECK(close(e.hp,life+36.f*(2-slain)));
        CHECK(count(s,EventKind::Trigger)==2-slain);
        CHECK(count(s,EventKind::Hurt)==int(slain!=2));
        CHECK(e.action==(slain==2?Recover:Strike));
        CHECK(!s.hazardCount);
        for (int n=0;n<25;++n) sim.step({});
        CHECK(s.enemyCount==2 && s.enemies[1].id==8910 && s.enemies[1].hp>0);
    }
}

void sweep() {
    auto m=arena();
    for (int z=38;z<64;++z) m.tiles[z*MapSize+60]=Tile::Block;
    for (bool siege:{false,true}) for (bool move:{false,true}) {
        Sim sim(m,Diver::Rook,false,5,m.seed);
        auto& s=sim.state;
        const auto& e=setup(sim,Tyrant::Queen,2,siege);
        const auto& p=s.players[0];
        start(sim);
        const int lanes=5+int(siege);
        CHECK(e.pattern==0 && lanes==s.hazardCount);
        const auto before=s.hazards;
        for (int i=0;i<lanes;++i) {
            const auto& h=before[i];
            CHECK(h.kind==HazardKind::Beam && h.element==Element::Arc);
            CHECK(h.to.x<=60 && h.to.x>59.99f && m.clearSegment(h.pos,h.to));
            CHECK(close(h.duration,1.15f+.30f*i));
            if (i) CHECK(close(before[i-1].pos.z-h.pos.z,2.15f));
        }
        int fired=0,hurts=0;
        for (int tick=1;tick<=69+18*(lanes-1);++tick) {
            Inputs in{};
            // Step behind the sweep just after the adjacent lane fires.
            if (move && tick>69+18*(lanes/2-1)) in[0].move={0,1};
            sim.step(in);
            const bool impact=tick>=69 && (tick-69)%18==0;
            CHECK(count(s,EventKind::Blast)==int(impact));
            hurts+=count(s,EventKind::Hurt);
            fired+=impact;
            CHECK(s.hazardCount==lanes-fired && e.action==(tick<69?Windup:Strike));
            for (int i=0;i<s.hazardCount;++i) {
                const auto& h=s.hazards[i];
                const auto& locked=before[fired+i];
                CHECK(h.id==locked.id && h.pos==locked.pos && h.to==locked.to);
            }
        }
        CHECK(fired==lanes && hurts==int(!move));
        CHECK(close(p.hp,p.maxHp-(move?0.f:(siege?17.f:14.f)*districtDamage(5))));
    }
}

void mimic() {
    const Map m=arena();
    Sim sim(m,Diver::Vesper,false,5,m.seed);
    sim.setRoster(3,0,Party{Diver::Vesper,Diver::Sable});
    auto& s=sim.state;
    const auto& e=setup(sim,Tyrant::Mimic);
    s.players[0].pos=e.pos+Vec2{3,0};
    contact(sim,1,e.pos,Element::Fire);
    sim.setRoster(1);
    start(sim);
    CHECK(e.pattern==3 && s.hazardCount==1);
    const auto locked=s.hazards[0];
    CHECK(locked.kind==HazardKind::Beam && locked.pos==e.pos && locked.element==Element::Fire);
    contact(sim,0,e.pos);
    CHECK(e.pattern==3 && s.hazards[0].id==locked.id && s.hazards[0].element==Element::Fire);
    CHECK(s.hazards[0].pos==locked.pos && s.hazards[0].to==locked.to);
    while (e.action==Windup) sim.step({});
    CHECK(e.action==Strike && count(s,EventKind::Hurt)==1);
    start(sim);
    CHECK(e.pattern==0 && s.hazards[0].kind==HazardKind::Beam);
    CHECK(s.hazards[0].element==Element::Corruption && s.hazards[0].pos!=e.pos);

    Sim hammer(m,Diver::Rook,false,5,m.seed);
    const auto& heavy=setup(hammer,Tyrant::Mimic,2,true);
    hammer.state.players[0].pos=heavy.pos+Vec2{3,0};
    contact(hammer,0,heavy.pos,Element::Fire);
    start(hammer);
    CHECK(heavy.pattern==2 && hammer.state.hazardCount==4);
    for (int i=0;i<4;++i) {
        const auto& h=hammer.state.hazards[i];
        CHECK(h.kind==HazardKind::Slam && h.element==Element::Fire);
        CHECK(close(h.pos.x,heavy.target.x+2.9f*i));
    }
}

void earlyWarning() {
    const Map m=arena();
    for (auto kind:{Tyrant::Engine,Tyrant::Prophet,Tyrant::Queen,Tyrant::Mimic}) {
        Sim sim(m,Diver::Rook,false,5,m.seed);
        auto& s=sim.state;
        auto& lookout=setup(sim,kind);
        s.room=2;
        lookout.kind=EnemyKind::Brute;
        lookout.duration=30;
        for (int tick=1;tick<60;++tick) {
            sim.step({});
            CHECK(!count(s,EventKind::Trigger) && !s.hazardCount);
        }
        sim.step({});
        CHECK(count(s,EventKind::Trigger)==1);
        CHECK(s.hazardCount==(kind==Tyrant::Engine?2:kind==Tyrant::Queen?3:1));
        CHECK(s.hazards[0].kind==(kind==Tyrant::Queen?HazardKind::Beam:HazardKind::Slam));
        CHECK(s.remaining==1+int(kind==Tyrant::Prophet));
        int hurts=0;
        for (int tick=1;tick<=180;++tick) {
            sim.step({});
            hurts+=count(s,EventKind::Hurt);
            if (tick>93) CHECK(!count(s,EventKind::Trigger));
        }
        CHECK(hurts==1 && !s.hazardCount && s.remaining==1 && !s.kills);
    }
}

void pressure() {
    const auto m=arena();
    for (auto kind:{Tyrant::Engine,Tyrant::Prophet,Tyrant::Queen,Tyrant::Mimic}) {
        Sim sim(m,Diver::Vesper,false,8,m.seed);
        auto& s=sim.state;
        auto& e=setup(sim,kind);
        s.grid.taken=8;
        start(sim);
        e.hp=e.maxHp*.60f;
        sim.step({});
        CHECK(e.stage==1 && e.action==Stagger && s.hazardCount==1);
        CHECK(isRelayBeam(s.hazards[0]));
        CHECK(s.remaining>1);
        for (int tick=0;tick<60;++tick) sim.step({});
        CHECK(!s.hazardCount && count(s,EventKind::Blast)==1);
    }
    Sim sim(m,Diver::Sable,false,1001,m.seed,0,Difficulty::Cataclysm);
    auto& s=sim.state;
    auto& e=setup(sim,Tyrant::Engine,2,true);
    start(sim);
    while (e.action==Windup) sim.step({});
    CHECK(close(s.players[0].hp,diverHp(Diver::Sable)-27.f));
}

void limits() {
    auto m=arena();
    // A full field buffer must hold off the attack. Free exactly six
    // entries and check that the entire final sweep fits in the same tick.
    Sim busy(m,Diver::Rook);
    auto& s=busy.state;
    const auto& boss=setup(busy,Tyrant::Queen,2,true);
    s.hazardCount=MaxHazards;
    for (auto& h:s.hazards) {
        h.kind=HazardKind::Slam;
        h.hostile=false;
        h.duration=60;
        h.radius=1;
    }
    for (int t=0;t<100;++t) busy.step({});
    CHECK(boss.action==Chase && s.hazardCount==MaxHazards);
    s.hazardCount-=6;
    busy.step({});
    CHECK(boss.action==Windup && s.hazardCount==MaxHazards);
    for (int i=MaxHazards-6;i<MaxHazards;++i) CHECK(s.hazards[i].kind==HazardKind::Beam);

    // A full enemy buffer cannot grant a heal, erase an existing body or
    // turn the normal attack into a stale ritual.
    Sim packed(m,Diver::Vesper);
    const auto& prophet=setup(packed,Tyrant::Prophet);
    auto& crowd=packed.state;
    crowd.remaining=crowd.enemyCount=MaxEnemies;
    for (int i=1;i<MaxEnemies;++i) {
        auto& e=crowd.enemies[i];
        e={};
        e.id=9000+i;
        e.pos=m.spawn+Vec2{-8,0};
        e.hp=e.maxHp=22;
        e.radius=.39f;
        e.duration=25;
    }
    start(packed);
    CHECK(prophet.pattern==0 && crowd.remaining==MaxEnemies);
    for (int i=0;i<70;++i) packed.step({});
    CHECK(prophet.action==Strike && prophet.hp==2000 && crowd.remaining==MaxEnemies);

    // A one-tile road offers no lateral exit from the centreline.
    for (int x=53;x<66;++x) m.tiles[49*MapSize+x]=m.tiles[51*MapSize+x]=Tile::Block;
    Sim alley(m,Diver::Rook);
    setup(alley,Tyrant::Queen,2,true);
    start(alley);
    CHECK(alley.state.hazardCount==1 && alley.state.hazards[0].kind==HazardKind::Slam);
    Inputs walk{};
    walk[0].move={1,0};
    for (int t=0;t<75;++t) alley.step(walk);
    CHECK(alley.state.players[0].hp==diverHp(Diver::Rook));
}

void selection() {
    const auto m=arena();
    for (unsigned seed=24017;seed<=24024;++seed) for (unsigned depth=1;depth<=8;++depth) {
        Sim sim(m,Diver::Vesper,false,depth,seed);
        const auto& s=sim.state;
        CHECK(s.tyrant==expeditionTyrant(s.runSeed,depth));
        CHECK((s.tyrant!=Tyrant::None)==(depth>=3 && s.bossForm==BossForm::Guardian));
    }
    // If the third room finished before the ambush had a safe moment,
    // the final street grants another full second to get oriented.
    Sim sim(m,Diver::Rook);
    auto& lookout=setup(sim,Tyrant::Queen);
    auto& s=sim.state;
    lookout.kind=EnemyKind::Brute;
    lookout.duration=30;
    s.room=2;
    for (int tick=0;tick<50;++tick) sim.step({});
    s.room=3;
    for (int tick=0;tick<59;++tick) sim.step({});
    CHECK(!s.hazardCount);
    sim.step({});
    CHECK(s.hazardCount==3 && count(s,EventKind::Trigger)==1);
}

// Optional balance probe. Start with an ordinary fresh depth-four loadout
// at a simulated Blackout win. The crossing and all five rooms are live.
void routes() {
    for (auto hero:{Diver::Vesper,Diver::Rook,Diver::Sable})
    for (int seats:{1,3}) for (unsigned seed=24017;seed<=24020;++seed) {
        Map m=generateMap(districtSeed(seed,4));
        Sim sim(m,hero,false,4,seed);
        auto& s=sim.state;
        s.room=RoomCount-1;
        s.grid.taken=8;
        s.grid.relays=3;
        s.phase=RunPhase::Victory;
        CHECK(sim.enterArcology(m));
        CHECK(s.siege && s.bossForm==BossForm::Guardian && s.tyrant==expeditionTyrant(seed,5,true));
        sim.setBots(seats-1);
        int ticks=0,stage=0,early=0,peak=0,hits=0;
        while (s.tick<54000 && s.phase!=RunPhase::Victory && s.phase!=RunPhase::Defeat) {
            sim.step({autopilot(s,m,0)});
            const bool fighting=bossFight(s) && s.phase==RunPhase::Combat;
            int alive=0;
            for (int i=0;i<s.enemyCount;++i) {
                const auto& e=s.enemies[i];
                if (e.hp>0) ++alive;
                if (e.kind==EnemyKind::Boss) stage=std::max(stage,e.stage);
            }
            CHECK(alive==s.remaining && s.enemyCount<=MaxEnemies && s.hazardCount<=MaxHazards);
            if (fighting) { ++ticks; peak=std::max(peak,s.hazardCount); }
            for (int i=0;i<s.eventCount;++i) {
                const auto& ev=s.events[i];
                if (!fighting && ev.kind==EventKind::Trigger && ev.value==float(Reaction::Tyrant)) early=s.room;
                hits+=fighting && ev.kind==EventKind::Hurt && ev.value>0;
            }
        }
        CHECK(s.phase==RunPhase::Victory || s.phase==RunPhase::Defeat);
        std::printf("%s %u p%d %s %s preview%d boss%.1fs stage%d hits%d peak%d\n",
                    diverName(hero),seed,seats,tyrantName(s.tyrant),s.phase==RunPhase::Victory?"clear":"defeat",
                    early,ticks/60.0,stage,hits,peak);
    }
}
} // namespace

int main(int argc,char** argv) {
    legs();
    ritual();
    sweep();
    mimic();
    earlyWarning();
    pressure();
    limits();
    selection();
    if (argc==2 && std::string_view(argv[1])=="--routes") routes();
    std::puts("Tyrants: flanks, sacrifices, timed sweeps, copied contacts, early warnings and relay breaks passed.");
}
