#include "pilot.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string_view>

namespace {
using namespace ml;
using Kind=StreetKind;
using Phase=StreetPhase;
using Inputs=std::array<Input,MaxPlayers>;
#define CHECK(condition) do { if(!(condition)){ \
    std::fprintf(stderr,"street_tests.cpp line %d: %s\n",__LINE__,#condition); \
    std::exit(1); } } while(false)

struct Fixture { unsigned seed; Kind kind; int duration; };
constexpr Fixture fixtures[]{
    {24009,Kind::Convoy,480},{24003,Kind::Storm,450},{24010,Kind::Invasion,600},
    {24001,Kind::Vault,540},{24017,Kind::Bloom,540},{24007,Kind::Hunter,300}
};

int cues(const State& s,Reaction reaction) {
    int count=0;
    for(int i=0;i<s.eventCount;++i){
        const auto& e=s.events[i];
        if(e.kind!=EventKind::Trigger || e.value!=float(reaction))continue;
        CHECK(e.slot>=0 && e.slot<MaxPlayers && s.players[e.slot].active);
        CHECK(e.from==s.street.pos && e.to==s.street.to && e.id==s.street.target);
        ++count;
    }
    return count;
}

void enter(Sim& sim,const Map& map,int room=1,bool detour=false) {
    auto& s=sim.state;
    s.phase=RunPhase::Travel;
    s.room=room;
    s.grid.taken=detour?std::uint8_t(1u<<(room-1)):0;
    s.wave=s.enemyCount=s.remaining=s.reinforcements=s.hazardCount=s.pickupCount=0;
    s.call={};
    for(auto& p:s.players)if(p.active){
        p.pos=map.rooms[room].center;
        p.invuln=60;
    }
    sim.step({});
    CHECK(s.phase==RunPhase::Combat && s.wave==1);
    CHECK(s.enemyCount==s.remaining);
    if(s.street.kind==Kind::None){
        CHECK(s.street.phase==Phase::Quiet && !cues(s,Reaction::StreetStart));
        return;
    }
    CHECK(s.street.phase==Phase::Warning && s.street.ticks==60);
    CHECK(cues(s,Reaction::StreetStart)==1 && !s.street.progress && s.street.goal);
    CHECK(!s.call.marks(s.street.target));
    CHECK(map.walkable(s.street.pos) && map.walkable(s.street.to));
}

void advance(Sim& sim,int ticks) {
    for(int i=0;i<ticks;++i)sim.step({});
}

void active(Sim& sim,const Map& map,Kind kind,int room=1) {
    enter(sim,map,room);
    CHECK(sim.state.street.kind==kind);
    advance(sim,59);
    CHECK(sim.state.street.phase==Phase::Warning && sim.state.street.ticks==1);
    sim.step({});
    CHECK(sim.state.street.phase==Phase::Active && !sim.state.street.progress);
}

Enemy& enemy(State& s,unsigned id) {
    for(int i=0;i<s.enemyCount;++i)if(s.enemies[i].id==id)return s.enemies[i];
    std::fprintf(stderr,"Missing street target %u\n",id);
    std::exit(1);
}

void retire(State& s,unsigned id) {
    auto& e=enemy(s,id);
    CHECK(e.hp>0);
    e.hp=e.phase=0;
    e.duration=.38f;
    e.action=EnemyAction::Dead;
    --s.remaining;
}

void settled(Sim& sim,bool won) {
    auto& s=sim.state;
    CHECK(s.street.phase==(won?Phase::Won:Phase::Lost));
    CHECK(s.street.ticks==120);
    CHECK((s.street.progress==s.street.goal)==won);
    CHECK(cues(s,Reaction::StreetWon)==int(won));
    CHECK(cues(s,Reaction::StreetLost)==int(!won));
    for(const auto& p:s.players)if(p.active){
        CHECK(p.scrap==int(won) && p.reactor==int(won));
    }
    if(s.phase!=RunPhase::Combat)return;
    for(int i=0;i<120;++i){
        sim.step({});
        CHECK(!cues(s,Reaction::StreetWon) && !cues(s,Reaction::StreetLost));
        for(const auto& p:s.players)if(p.active){
            CHECK(p.scrap==int(won) && p.reactor==int(won));
        }
    }
    CHECK(s.street.phase==Phase::Quiet && s.street.kind==Kind::None);
}

void schedules() {
    unsigned seen=0;
    for(unsigned seed=24000;seed<24040;++seed){
        const auto map=generateMap(seed);
        for(unsigned depth:{1u,4u,11u}){
            int jobs=0;
            for(int room=1;room<RoomCount;++room){
                Sim solo(map,Diver::Vesper,false,depth,seed,0,Difficulty::Story);
                Sim crew(map,Diver::Sable,true,depth,seed,0,Difficulty::Cataclysm);
                crew.setRoster(15);
                CHECK(solo.state.street.phase==Phase::Quiet);
                enter(solo,map,room);
                enter(crew,map,room,true);
                const auto& a=solo.state.street;
                const auto& b=crew.state.street;
                CHECK(a.kind==b.kind && a.goal==b.goal);
                if(a.kind==Kind::None)continue;
                CHECK(room<=2);
                if(!a.target)CHECK(a.pos==b.pos && a.to==b.to);
                seen|=1u<<unsigned(a.kind);
                ++jobs;
            }
            CHECK(jobs==1);
        }
    }
    CHECK(seen==0x7e);
}

void timeout() {
    for(const auto sample:fixtures){
        const auto map=generateMap(sample.seed);
        Sim sim(map);
        active(sim,map,sample.kind);
        auto& s=sim.state;
        CHECK(s.street.ticks==sample.duration);
        // Miss the very first gust. Other events use the full window.
        advance(sim,(sample.kind==Kind::Storm?streetGustTicks:sample.duration)-1);
        CHECK(s.street.phase==Phase::Active);
        sim.step({});
        CHECK(s.remaining>0 && s.phase==RunPhase::Combat);
        settled(sim,false);
    }
}

void convoy() {
    const auto map=generateMap(24009);
    Sim sim(map);
    auto& s=sim.state;
    active(sim,map,Kind::Convoy);
    const unsigned id=s.street.target;
    const auto start=s.street.pos;
    CHECK(enemy(s,id).kind==EnemyKind::Breaker);
    enemy(s,id).hp=enemy(s,id).maxHp*.5f;
    sim.setRoster(15);
    for(auto& p:s.players)p.invuln=60;
    advance(sim,240);
    CHECK(s.street.progress==50 && s.street.ticks==240);
    CHECK(dist(s.street.pos,(s.street.to+start)*.5f)<.3f);
    CHECK(enemy(s,id).action==EnemyAction::Chase);
    sim.setRoster(1);
    advance(sim,239);
    CHECK(s.street.ticks==1 && s.street.progress==50 && dist(s.street.pos,s.street.to)<.1f);
    retire(s,id);
    sim.step({});
    CHECK(s.street.phase==Phase::Active && !s.street.target && s.street.ticks==180);
    CHECK(s.street.progress==99 && s.street.pos==s.street.to && s.street.pos==enemy(s,id).pos);
    advance(sim,179);
    s.players[0].pos=s.street.pos+Vec2{streetVaultRadius-.1f,0};
    sim.step({});
    settled(sim,true);
}

void missedCargo() {
    const auto map=generateMap(24009);
    Sim sim(map);
    auto& s=sim.state;
    enter(sim,map);
    retire(s,s.street.target);
    sim.step({});
    CHECK(s.street.ticks==180 && !s.street.target);
    advance(sim,180);
    settled(sim,false);
}

void storm() {
    const auto map=generateMap(24003);
    Sim sim(map);
    auto& s=sim.state;
    active(sim,map,Kind::Storm);
    for(int gust=0;gust<3;++gust){
        const Vec2 here=s.street.pos,next=s.street.to;
        CHECK(gust==2 ? here==next : dist(here,next)>2.f*streetShelterRadius);
        advance(sim,streetGustTicks-1);
        CHECK(s.street.progress==gust);
        s.players[0].pos=here+Vec2{streetShelterRadius-.05f,0};
        sim.step({});
        CHECK(s.street.progress==gust+1 && s.street.pos==next);
    }
    settled(sim,true);
}

void gunners() {
    for(int first:{3,4}){
        const auto map=generateMap(24010);
        Sim sim(map);
        auto& s=sim.state;
        enter(sim,map);
        CHECK(s.street.kind==Kind::Invasion && s.street.goal==2);
        CHECK(s.enemies[3].kind==EnemyKind::Gunner && s.enemies[4].kind==EnemyKind::Gunner);
        const auto partner=s.enemies[7-first].id;
        retire(s,s.enemies[first].id);
        retire(s,s.enemies[0].id);
        advance(sim,30);
        CHECK(s.street.target==partner && s.street.progress==1 && s.street.pos==s.street.to);
        CHECK(s.street.pos==enemy(s,partner).pos && s.street.phase==Phase::Active);
        CHECK(s.street.ticks==121);
        advance(sim,120);
        CHECK(s.street.ticks==1);
        retire(s,partner);
        sim.step({});
        settled(sim,true);
    }
}

void crewRewards() {
    const auto map=generateMap(24010);
    Sim sim(map);
    auto& s=sim.state;
    sim.setRoster(15);
    active(sim,map,Kind::Invasion);
    s.players[0].hp=8;
    s.players[1].scrap=99;
    s.players[1].reactor=3;
    s.players[2].hp=0;
    s.players[2].action=Action::Down;
    retire(s,s.enemies[3].id);
    retire(s,s.enemies[4].id);
    sim.step({});
    CHECK(cues(s,Reaction::StreetWon)==1 && s.players[0].hp==8);
    CHECK(s.players[1].scrap==99 && s.players[1].reactor==3);
    CHECK(s.players[2].hp==0 && s.players[2].scrap==1 && s.players[2].reactor==1);
    sim.setRoster(7);
    sim.setRoster(15,8);
    sim.step({});
    CHECK(s.players[3].scrap==1 && s.players[3].reactor==1 && !cues(s,Reaction::StreetWon));
}

void vault() {
    const auto map=generateMap(24001);
    Sim sim(map);
    auto& s=sim.state;
    active(sim,map,Kind::Vault);
    sim.setRoster(3);
    for(auto& p:s.players)if(p.active){p.invuln=60;p.pos=s.street.pos;}
    advance(sim,60);
    CHECK(s.street.progress==60); // one shared clock
    s.players[0].pos=s.players[1].pos=map.rooms[1].center;
    advance(sim,6);
    CHECK(s.street.progress==58);
    sim.setRemoteRoster(2);
    const auto ticks=s.street.ticks;
    sim.setRemoteRoster(0);
    advance(sim,30);
    CHECK(s.street.ticks==ticks && s.street.progress==58);
    sim.setRemoteRoster(2,2);
    s.players[1].pos=s.street.pos;
    s.players[1].invuln=60;
    advance(sim,62);
    settled(sim,true);
}

void bloom() {
    const auto map=generateMap(24017);
    for(bool reverse:{false,true}){
        Sim sim(map);
        auto& s=sim.state;
        active(sim,map,Kind::Bloom);
        const auto a=reverse?s.street.to:s.street.pos;
        const auto b=reverse?s.street.pos:s.street.to;
        const auto toward=normalized(b-a);
        auto& p=s.players[0];
        p.pos=a;
        advance(sim,15);
        CHECK(!s.street.progress);
        Inputs in{};
        in[0].move=toward;
        in[0].dash=true;
        sim.step(in);
        CHECK(s.street.progress==1 && s.street.pos==b && s.street.to==b);
        CHECK(p.dashCd<=.51f);
        advance(sim,35);
        CHECK(s.street.progress==1 && !p.dashCd);
        p.pos=b-toward*(streetSporeRadius+.02f);
        sim.step(in);
        settled(sim,true);
    }
}

void hunter() {
    const auto map=generateMap(24007);
    Sim sim(map,Diver::Sable);
    auto& s=sim.state;
    active(sim,map,Kind::Hunter);
    const auto id=s.street.target;
    advance(sim,60);
    auto& hunter=enemy(s,id);
    CHECK(hunter.kind==EnemyKind::Elite && s.street.ticks==240);
    // Isolate one low-health hunter and a real carbine finish. Both
    // committed tells must vanish on death, before either one hits.
    s.hazardCount=0;
    auto& p=s.players[0];
    p.pos=map.rooms[1].center;
    for(int i=0;i<s.enemyCount;++i){
        auto& e=s.enemies[i];
        if(e.id==id)continue;
        e.pos=p.pos-Vec2{6,0};
    }
    hunter.action=EnemyAction::Idle;
    hunter.phase=0;
    hunter.duration=2;
    hunter.hp=1;
    hunter.pos=p.pos+Vec2{2.8f,0};
    sim.step({});
    CHECK(s.street.progress==99 && s.street.to==p.pos);
    const auto traps=[&](){
        int count=0;
        for(int i=0;i<s.hazardCount;++i){
            const auto& h=s.hazards[i];
            if(h.hostile && h.kind==HazardKind::Slam && h.element==Element::Fire &&
               (h.radius==1.65f || h.radius==1.45f))++count;
        }
        return count;
    };
    CHECK(traps()==2);
    Inputs in{};
    in[0].attack=true;
    for(int t=0;t<35 && s.street.phase==Phase::Active;++t)sim.step(in);
    CHECK(enemy(s,id).action==EnemyAction::Dead && !traps());
    settled(sim,true);
}

void transitions() {
    // Detour on the same road first. A raid cannot consume a street slot.
    const auto map=generateMap(24017);
    Sim raid(map);
    auto& r=raid.state;
    r.phase=RunPhase::Travel;
    r.room=1;
    r.wave=r.remaining=r.enemyCount=r.reinforcements=r.pickupCount=0;
    r.players[0].pos=map.sites[0].center;
    Inputs use{};
    use[0].interact=true;
    for(int t=0;t<raidHoldTicks && !r.grid.raid;++t)raid.step(use);
    CHECK(r.grid.raid && r.street.phase==Phase::Quiet);
    CHECK(r.grid.raidTicks==raidDuration);
    r.remaining=r.enemyCount=r.reinforcements=0;
    r.grid.raidTicks=1;
    advance(raid,32);
    CHECK(r.phase==RunPhase::Travel && !r.grid.raid);
    r.players[0].pos=map.rooms[1].center;
    raid.step({});
    CHECK(r.street.kind==Kind::Bloom && cues(r,Reaction::StreetStart)==1);

    // Wave changes keep a running timer, with no second entry or payout.
    const auto map2=generateMap(24001);
    Sim wave(map2);
    active(wave,map2,Kind::Vault);
    auto& s=wave.state;
    s.waveTotal=2;
    s.remaining=s.enemyCount=s.reinforcements=0;
    s.call={};
    s.players[0].pos=s.street.pos;
    advance(wave,66);
    CHECK(s.wave==2 && s.street.phase==Phase::Active && s.street.progress==66);
    CHECK(!cues(s,Reaction::StreetStart));
    advance(wave,54);
    settled(wave,true);
}

void missingMark() {
    const auto map=generateMap(24010);
    Sim sim(map);
    auto& s=sim.state;
    enter(sim,map);
    // Only seeing a dead body in the authoritative damage pass pays.
    // A removed mark or a recycled index is never a free kill.
    s.enemies[3].id=0xfadeu;
    sim.step({});
    settled(sim,false);
}

void noDelay() {
    const auto map=generateMap(24001);
    Sim sim(map);
    auto& s=sim.state;
    active(sim,map,Kind::Vault);
    s.waveTotal=s.wave;
    s.enemyCount=s.remaining=s.reinforcements=0;
    s.call={};
    advance(sim,31);
    CHECK(s.phase==RunPhase::Combat && s.street.phase==Phase::Active);
    sim.step({});
    CHECK(s.phase==RunPhase::Choice && s.street.phase==Phase::Lost);
    CHECK(cues(s,Reaction::StreetLost)==1 && !s.players[0].reactor);
    Inputs choose{};
    choose[0].choice=0;
    sim.step(choose);
    CHECK(s.room==2 && s.street.phase==Phase::Quiet);
}

void nextMap(Sim& sim,Map& map) {
    sim.state.phase=RunPhase::Victory;
    CHECK(sim.nextDistrict(map));
    CHECK(sim.state.street.phase==Phase::Quiet && !sim.state.vaultRoad);
}

void keepOne(State& s,unsigned id) {
    for(int i=0;i<s.enemyCount;++i){
        auto& e=s.enemies[i];
        if(e.id==id || e.hp<=0)continue;
        retire(s,e.id);
        e.phase=1;
    }
    s.call={};
    s.hazardCount=s.reinforcements=0;
    auto& e=enemy(s,id);
    e.action=EnemyAction::Idle;
    e.phase=0;
    e.duration=20;
    CHECK(s.remaining==1);
}

void hunterReturns() {
    auto map=generateMap(24007);
    Sim sim(map);
    auto& s=sim.state;
    s.trophies=8;
    float last=0;
    for(int rank=0;rank<=3;++rank){
        CHECK(s.grudge==rank && s.trophies==8);
        if(rank){
            // Rematches always save the seeded room for another job.
            enter(sim,map,1);
            if(s.street.phase==Phase::Quiet)enter(sim,map,2);
            CHECK(s.street.kind!=Kind::Hunter && s.street.kind!=Kind::None);
            s.street={};
        }
        active(sim,map,Kind::Hunter,rank?3:1);
        CHECK(s.street.ticks==(5+rank)*60);
        const auto id=s.street.target;
        keepOne(s,id);
        auto& mark=enemy(s,id);
        mark.pos=s.players[0].pos+Vec2{4,0};
        CHECK(mark.maxHp>last);
        last=mark.maxHp;
        const int kills=s.kills;
        int pulses=0;
        for(int t=0;t<(5+rank)*60;++t){
            sim.step({});
            for(int i=0;i<s.hazardCount;++i){
                const auto& h=s.hazards[i];
                if(h.phase>0 || h.kind!=HazardKind::Slam || h.radius!=1.65f)continue;
                CHECK(t==60+pulses*(135-15*rank));
                ++pulses;
            }
        }
        CHECK(pulses==std::max(2,rank+1));
        CHECK(s.kills==kills && !s.remaining && !s.enemyCount && !s.hazardCount);
        CHECK(s.street.phase==Phase::Lost && cues(s,Reaction::StreetLost)==1);
        CHECK(s.grudge==(rank+1)%4 && s.trophies==8);
        if(!rank){
            s.street={};
            enter(sim,map,3);
            CHECK(s.street.phase==Phase::Quiet); // no same-map rematch
            nextMap(sim,map);
            s.siege=true;
            enter(sim,map,3);
            CHECK(s.street.phase==Phase::Quiet && s.grudge==1);
        }
        nextMap(sim,map);
    }
    CHECK(!s.grudge && s.trophies==8);
}

void trapDamage() {
    const auto map=generateMap(24007);
    for(unsigned rank=0;rank<=3;++rank){
        Sim sim(map);
        auto& s=sim.state;
        s.grudge=std::uint8_t(rank);
        active(sim,map,Kind::Hunter,rank?3:1);
        keepOne(s,s.street.target);
        auto& p=s.players[0];
        auto& mark=enemy(s,s.street.target);
        mark.pos=p.pos+Vec2{4,0};
        mark.affix=Affix::Static;
        p.invuln=0;
        const auto hp=p.hp;
        advance(sim,123);
        CHECK(p.hp==hp);
        sim.step({});
        CHECK(std::abs((hp-p.hp)-(9.f+1.5f*float(rank)))<.01f);
    }
}

void lastHunterTick() {
    const auto map=generateMap(24007);
    Sim sim(map);
    auto& s=sim.state;
    s.grudge=3;
    s.trophies=31;
    // This seed would ordinarily host the first Hunter here.
    enter(sim,map);
    CHECK(s.street.kind!=Kind::None && s.street.kind!=Kind::Hunter);
    s.street={};
    active(sim,map,Kind::Hunter,3);
    advance(sim,479);
    CHECK(s.street.ticks==1 && s.grudge==3);
    retire(s,s.street.target);
    sim.step({});
    CHECK(!s.grudge && s.trophies==63);
    settled(sim,true);
}

void armRoad(Sim& sim,const Map& map) {
    active(sim,map,Kind::Vault);
    auto& s=sim.state;
    s.players[0].pos=s.street.pos;
    advance(sim,120);
    CHECK(s.vaultRoad==2 && s.trophies==8 && s.street.phase==Phase::Won);
    s.remaining=s.enemyCount=s.reinforcements=0;
    s.waveTotal=s.wave;
    s.call={};
    advance(sim,32);
    CHECK(s.phase==RunPhase::Choice && s.vaultRoad==2);
    s.players[0].pos=map.sites[1].center;
    Inputs in{};
    in[0].choice=0;
    sim.step(in);
    CHECK(s.phase==RunPhase::Travel && s.vaultRoad==s.room && siteOpen(s));
    in={};
    in[0].interact=true;
    for(int t=1;t<raidHoldTicks;++t)sim.step(in);
    CHECK(!s.grid.raid && s.grid.hold);
    sim.step({});
    CHECK(s.vaultRoad==2 && !s.grid.hold && s.phase==RunPhase::Travel);
}

void enterVault(Sim& sim,const Map& map) {
    armRoad(sim,map);
    auto& s=sim.state;
    Inputs in{};
    in[0].interact=true;
    for(int t=0;t<raidHoldTicks;++t)sim.step(in);
    CHECK(s.grid.raid && s.vaultRoad==s.room && s.street.phase==Phase::Quiet);
    CHECK(s.enemies[0].kind==EnemyKind::Elite && s.enemies[0].affix==Affix::Static);
    CHECK(s.enemies[0].maxHp>440);
}

void vaultKeeper() {
    const auto map=generateMap(24001);
    Sim sim(map);
    enterVault(sim,map);
    auto& s=sim.state;
    const auto id=s.enemies[0].id;
    keepOne(s,id);
    auto& keeper=enemy(s,id);
    keeper.hp=keeper.maxHp*.70f;
    s.players[0].invuln=60;
    const int scrap=s.players[0].scrap;
    Vec2 first{};
    int seals=0;
    for(int t=0;t<300 && seals<2;++t){
        sim.step({});
        int lines=0;
        Vec2 axis{};
        for(int i=0;i<s.hazardCount;++i){
            const auto& h=s.hazards[i];
            if(h.phase>0 || h.kind!=HazardKind::Beam || h.radius!=.50f)continue;
            axis=normalized(h.to-h.pos);
            ++lines;
        }
        if(!lines)continue;
        CHECK(lines==2);
        if(!seals){
            first=axis;
            enemy(s,id).hp=enemy(s,id).maxHp*.30f;
        }else CHECK(std::abs(dot(axis,first))<.01f);
        ++seals;
    }
    CHECK(seals==2);
    retire(s,id);
    sim.step({});
    CHECK(s.grid.raid && s.players[0].scrap==scrap);
    sim.setRoster(3);
    s.players[1].scrap=98;
    s.players[1].hp=0;
    s.players[1].action=Action::Down;
    advance(sim,31);
    CHECK(!s.grid.raid && !s.vaultRoad && (s.grid.taken&2));
    CHECK(s.players[0].scrap==scrap+3 && s.trophies==8);
    CHECK(s.players[1].scrap==99 && s.players[1].hp>0);
    advance(sim,12);
    CHECK(s.players[0].scrap==scrap+3);
}

void missedVault() {
    for(bool abort:{false,true}){
        auto map=generateMap(24001);
        Sim sim(map);
        auto& s=sim.state;
        if(abort)enterVault(sim,map);
        else armRoad(sim,map);
        const auto scrap=s.players[0].scrap;
        if(abort){
            // A failed reinforcement batch after the keeper's death
            // must not give a drive or bonus on an invalid custom pad.
            for(int i=0;i<s.enemyCount;++i)retire(s,s.enemies[i].id);
            const auto c=map.sites[1].center;
            map.tiles.fill(Tile::Void);
            map.tiles[int(c.z)*MapSize+int(c.x)]=Tile::Metal;
            for(int t=0;t<240 && s.grid.raid;++t)sim.step({});
            CHECK(s.phase==RunPhase::Travel && !s.grid.taken);
        }else{
            s.players[0].pos=map.rooms[2].center;
            sim.step({});
            CHECK(s.phase==RunPhase::Combat);
        }
        CHECK(!s.vaultRoad && !s.grid.raid && s.players[0].scrap==scrap);
    }
}

void wipe() {
    const auto map=generateMap(24017);
    Sim sim(map);
    active(sim,map,Kind::Bloom);
    sim.state.grudge=2;
    sim.state.vaultRoad=3;
    sim.state.players[0].hp=0;
    sim.state.players[0].action=Action::Down;
    sim.step({});
    CHECK(sim.state.phase==RunPhase::Defeat && !sim.state.grudge && !sim.state.vaultRoad);
    settled(sim,false);
}

// A diagnostic sweep for tuning. Production pilots have no obligation
// to pursue side jobs, so incidental success rates are observations.
void samplePilots() {
    struct Result { int started{}, won{}, early{}, clear{}, wipes{}; };
    Result results[7]{};
    int before=0;
    for(unsigned seed=24000;seed<24128;++seed){
        const auto map=generateMap(seed);
        for(int mode=0;mode<4;++mode){
            const int seats=mode==3?4:1;
            Sim sim(map,seats==4?Diver::Vesper:Diver(mode));
            if(seats==4)sim.setRoster(15,0,Party{Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Rook});
            const auto& s=sim.state;
            int start=-1;
            while(true){
                CHECK(s.tick<60*170);
                Inputs in{};
                for(int i=0;i<seats;++i)in[i]=autopilot(s,map,i);
                sim.step(in);
                if(start<0 && s.phase==RunPhase::Defeat){++before;break;}
                if(start<0 && s.street.phase==Phase::Warning)start=int(s.tick);
                if(s.street.phase!=Phase::Won && s.street.phase!=Phase::Lost)continue;
                CHECK(start>=0);
                auto& r=results[unsigned(s.street.kind)];
                ++r.started;
                if(s.street.phase==Phase::Won){
                    ++r.won;
                    if(int(s.tick)-start<60)++r.early;
                }
                r.clear+=s.phase==RunPhase::Choice;
                r.wipes+=s.phase==RunPhase::Defeat;
                break;
            }
        }
    }
    std::printf("Standard seeds 24000-24127, %d pre-event defeats\n",before);
    for(int i=1;i<=6;++i){
        const auto& r=results[i];
        std::printf("%-18s %3d/%3d wins, %d under 1s, %d ended at clear, %d wipes\n",
                    streetName(Kind(i)),r.won,r.started,r.early,r.clear,r.wipes);
    }
}
} // namespace

int main(int argc,char** argv) {
    if(argc==2 && std::string_view(argv[1])=="--sample"){samplePilots();return 0;}
    if(argc!=1)return 2;
    schedules();
    timeout();
    convoy();
    missedCargo();
    storm();
    gunners();
    crewRewards();
    vault();
    bloom();
    hunter();
    transitions();
    missingMark();
    noDelay();
    hunterReturns();
    trapDamage();
    lastHunterTick();
    vaultKeeper();
    missedVault();
    wipe();
    std::puts("Streets: 120 schedules, all six wins and losses, roster, rematches, vault, wipe and clear passed.");
}
