// Exercise the actual 60 Hz director and travel states on generated maps.
// Only the transition to a road is accelerated.
#include "run_clock.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
namespace {
using namespace ml;
using Commands=std::array<Input,MaxPlayers>;
void travel(Sim& sim,int room=1) {
    auto& s=sim.state;
    s.room=room;
    s.phase=RunPhase::Travel;
    s.enemyCount=s.remaining=s.reinforcements=s.wave=s.hazardCount=s.pickupCount=0;
    for(auto& p:s.players)if(p.active)p.invuln=200.f;
    s.kills=1;
}
void hold(Sim& sim,int ticks,int slot=0){
    Commands cmd{};cmd[slot].summon=true;
    for(int i=0;i<ticks;++i)sim.step(cmd);
}
void clockAndControls(){
    const auto map=generateMap(24021);
    Sim sim(map,Diver::Mote);
    auto& s=sim.state;
    const int start=threatLife(s);
    assert(!canSummon(s) && s.runTicks==0 && start==100);
    hold(sim,9);
    assert(!s.summonTicks && s.runTicks==9);
    travel(sim);
    s.phase=RunPhase::Choice;
    s.players[0].choosing=true;
    s.grid.choiceTicks=1500;
    for(int i=0;i<60;++i)sim.step({});
    assert(s.runTicks==9 && !canSummon(s));
    s.players[0].choosing=false;s.grid.choiceTicks=0;
    travel(sim);
    s.siege=true;assert(!canSummon(s));s.siege=false;
    s.grid.raid=true;assert(!canSummon(s));s.grid.raid=false;
    s.grid.hold=1;assert(!canSummon(s));s.grid.hold=0;
    assert(canSummon(s));
    sim.setRoster(3);
    hold(sim,100,1);
    assert(!s.summonTicks && s.runTicks==109);
    hold(sim,89);
    assert(s.summonTicks==89 && s.phase==RunPhase::Travel);
    sim.step({});
    assert(s.summonTicks==0);
    hold(sim,41);
    s.players[0].hp=0;s.players[0].action=Action::Down;
    hold(sim,1,1);
    assert(s.summonTicks==1 && leaderSlot(s)==1);
    s.grudge=2;s.vaultRoad=1;
    hold(sim,89,1);
    assert(s.grudge==2 && !s.vaultRoad);
    assert(!canSummon(s) && s.room==RoomCount-1 && s.skipped==RoomCount-2);
    assert(s.phase==RunPhase::Combat && s.remaining==1 && s.players[0].hp==0);
    assert(dist(s.players[0].pos,s.players[1].pos)<2.5f);
    s.runTicks=surgeTicks-1;
    assert(threatLife(s)==start && threatDamage(s)==100);
    sim.step({});
    assert(threatLife(s)>start && threatDamage(s)>100 && clockRank(s)==1);
    s.runTicks=clockRankTicks;
    assert(clockRank(s)==2 && threatLife(s)==118 && threatDamage(s)==112);
    s.arsenal=16;
    assert(threatLife(s)>118 && gearBudget(s)==4);
    assert(!threatFlank(s));
    s.arsenal=80;
    assert(!threatFlank(s));
    s.runTicks=clockRankTicks*2;
    assert(threatFlank(s)==1);
    s.runTicks=clockRankTicks*4;
    const int atEighty=threatLife(s),hit=threatDamage(s);
    s.arsenal=255;
    assert(threatLife(s)>atEighty && threatDamage(s)==hit && threatFlank(s)==2);
    s.difficulty=Difficulty::Story;
    assert(!threatFlank(s));
    s.difficulty=Difficulty::Standard;
    s.runTicks=UINT32_MAX;
    sim.step({});
    assert(s.runTicks==UINT32_MAX && threatLife(s)>0 && threatDamage(s)>0);
}
void roads(){
    std::array<int,themeCount> localSpawns{};
    for(unsigned seed=24017;seed<24041;++seed){
        auto m=generateMap(seed);
        Sim game(m,Diver::Mote);
        auto& s=game.state;
        travel(game);
        assert(s.patrolTicks==patrolGrace);
        for(int t=1;t<patrolGrace;++t){
            game.step({});
            assert(s.patrolTicks==patrolGrace-t);
        }
        assert(s.phase==RunPhase::Travel && !s.remaining);
        int start=0,events=0;
        for(int ticks=0;ticks<970;++ticks) {
            game.step({});
            assert(s.phase==RunPhase::Travel && s.remaining<=13 && !s.reinforcements);
            for(int j=0;j<s.eventCount;++j)if(s.events[j].kind==EventKind::Spawn){
                ++events;
                assert(dist(s.events[j].from,s.players[0].pos)>3.8f);
                const auto kind=EnemyKind(int(s.events[j].value));
                const auto t=themeFor(seed);
                if((t==Theme::Frost && (kind==EnemyKind::Skater || kind==EnemyKind::Howitzer)) ||
                   (t==Theme::Rain && (kind==EnemyKind::Leech || kind==EnemyKind::Conduit)))
                    ++localSpawns[unsigned(t)];
            }
            if(!ticks)start=s.remaining;
        }
        assert(start>0 && events>=6);
        s.players[0].pos=m.rooms[1].center;
        game.step({});
        assert(s.phase==RunPhase::Combat && s.wave==1 && s.room==1);
        assert(s.remaining>0 && s.remaining+s.reinforcements>=18);
        for(int i=0;i<s.enemyCount;++i)assert(dist(s.enemies[i].pos,m.rooms[1].center)<=m.rooms[1].radius+.1f);
    }
    assert(localSpawns[unsigned(Theme::Rain)] && localSpawns[unsigned(Theme::Frost)]);
}
void bossCalls(){
    for(unsigned seed=24017;seed<24041;++seed)for(int tier=0;tier<difficultyCount;++tier) {
        const auto d=Difficulty(tier);
        auto m=generateMap(seed);
        Sim game(m,Diver::Mote,false,1,seed,0,d);
        game.setRoster(15,0,Party{Diver::Mote,Diver::Rook,Diver::Sable,Diver::Vesper});
        auto& s=game.state;
        for(auto& p:s.players)p.invuln=5;
        s.kills=1;
        hold(game,summonDuration);
        assert(s.room==RoomCount-1 && s.skipped==RoomCount-1 && s.summonTicks==0);
        assert(s.phase==RunPhase::Combat && !s.reinforcements && s.remaining==waveMultiplier(d));
        for(const auto& p:s.players){
            assert(p.renown==0 && boonTotal(p)==0 && p.action==Action::Idle);
            assert(dist(m.rooms.back().center,p.pos)<1.2f);
        }
        for(int i=0;i<s.enemyCount;++i){
            const auto& e=s.enemies[i];
            assert(e.kind==EnemyKind::Boss && e.bossForm==districtBoss(seed,1));
            for(auto& p:s.players)assert(dist(p.pos,e.pos)>=e.radius+3.69f);
        }
        auto& a=s.enemies[0];
        const float original=a.maxHp;
        a.hp=original*.625f;
        s.runTicks=clockRankTicks*3;s.arsenal=50;
        // All reserved, paid seats count. Reconnect, expiration and voluntary
        // departures change party contribution only, never restore lost HP.
        game.setRoster(1,0,{},0,14);
        assert(a.maxHp==original && a.hp==original*.625f);
        game.setRoster(15,14);
        assert(a.maxHp==original && a.hp==original*.625f);
        game.setRoster(1);
        assert(a.maxHp<original && std::abs(a.hp/a.maxHp-.625f)<.001f);
        const auto solo=a.maxHp;
        game.setRoster(15);
        assert(a.maxHp==original && !boonTotal(s.players[2]));
        assert(itemTotal(s.players[2])==30);
        const auto kit=s.players[2].items.copies;
        game.setRoster(1);game.setRoster(15);
        assert(s.players[2].items.copies==kit);
        game.setRoster(1,0,{},0,14);
        s.tick+=guestReservationTicks-1;
        game.step({});
        assert(a.maxHp==solo && std::abs(a.hp/a.maxHp-.625f)<.001f);
    }
}
void deniedEntry(){
    auto map=generateMap(24017);
    Sim game(map,Diver::Rook,false,1,map.seed,0,Difficulty::InsaneIII);
    auto& s=game.state;
    travel(game);
    const float radius=map.rooms.back().radius;
    map.rooms.back().radius=1.f;
    hold(game,summonDuration);
    for(int i=0;i<67;++i)game.step({});
    assert(s.room==RoomCount-1 && s.phase==RunPhase::Combat && s.remaining==0);
    map.rooms.back().radius=radius;
    for(int i=0;i<25;++i)game.step({});
    assert(s.remaining==5 && s.phase==RunPhase::Combat);
}
}
int main(){
    clockAndControls();
    roads();
    bossCalls();
    deniedEntry();
    std::puts("Run clock, patrols, early calls, reconnect prices and blocked entrances passed.");
}
