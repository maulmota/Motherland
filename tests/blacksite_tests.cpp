#include "pilot.hpp"
#include "expedition.hpp"
#include "rewards.hpp"
#include <algorithm>
#include <cassert>
#include <bit>
#include <cstdio>
#include <limits>

namespace {
using namespace ml;
using Inputs=std::array<Input,MaxPlayers>;

void contracts() {
    unsigned histogram[driveCount]{};
    for(unsigned seed=0;seed<2048;++seed){
        for(unsigned k=0;k<=driveCount;++k) {
            GridState g{};
            g.legacy=Drive(k);
            auto expected=driveBit(g.legacy);
            for(int i=0;i<4;++i){
                Drive d=siteDrive(seed,i,g.legacy);
                assert(d!=Drive::None && d!=g.legacy && !(expected&driveBit(d)));
                ++histogram[int(d)];
                g.taken|=std::uint8_t(1u<<i);
                expected|=driveBit(d);
                const Drive older = i ? siteDrive(seed,i-1,g.legacy):g.legacy;
                assert(installedDrives(g,seed)==(driveBit(d)|driveBit(older)));
                assert(displacedDrive(g,seed)==older);
            }
            assert(std::popcount(expected)==4+int(k!=driveCount));
        }
    }
    for(unsigned n:histogram)assert(n>8500 && n<10500);
    assert(siteDrive(115,-1)==Drive::None && siteDrive(17,4)==Drive::None);
    assert(raidReward(1)==10 && raidReward(1,Difficulty::Story)==8);
    GridState g{};
    for(int i=1;i<=3;++i) {
        const auto d=Difficulty(i);
        g.taken=0;
        g.traceTicks=std::uint16_t(heatInterval(d)-1);
        assert(heatLevel(g,d)==0);
        ++g.traceTicks;
        assert(heatLevel(g,d)==1);
        g.taken=13;
        assert(heatLevel(g,d)==4);
        g.traceTicks=maxTraceTicks;
        assert(heatLevel(g,d)==maxHeat && heatLevel(g,Difficulty::Story)==0);
    }
}
Map yard() {
    Map m{};
    m.seed=24017;
    m.tiles.fill(Tile::Asphalt);
    for(int i=0;i<RoomCount;++i)m.rooms[i]={{15.5f+20*i,18.5f},9.f};
    for(int i=0;i<RoomCount-1;++i)m.sites[i]={{25.5f+20*i,40.5f},6.f};
    m.spawn=m.rooms[0].center+Vec2{4,4};
    return m;
}
void travel(Sim& sim,const Map& m,int road=0) {
    State& s=sim.state;
    s.phase=RunPhase::Travel;s.room=road+1;s.wave=0;
    s.enemyCount=s.hazardCount=s.remaining=s.reinforcements=s.eventCount=0;
    s.call={};
    for(int i=0;i<MaxPlayers;++i)if(s.players[i].active)
        s.players[i].pos=m.sites[road].center+Vec2{.3f*i,0};
}
int cues(const State& s,Reaction effect) {
    int n=0;
    for(int j=0;j<s.eventCount;++j)n+=s.events[j].kind==EventKind::Trigger && s.events[j].value==float(effect);
    return n;
}
void crewCalls(){
    auto m=yard();
    Sim sim(m);
    auto& s=sim.state;
    Inputs in{};
    for(auto& cmd:in)cmd.callRoute=true;
    travel(sim,m);sim.step(in);
    assert(!s.grid.calls && !s.grid.hold);
    sim.setRoster(15);travel(sim,m);
    sim.step(in);
    assert(s.grid.calls==0x55 && !s.grid.hold && !s.grid.rallyTicks);
    sim.step({});
    in[1].callRoute=in[3].callRoute=false;
    sim.step(in);
    assert(s.grid.calls==0x66 && roadCall(s.grid,2)==RoadCall::Direct &&
           roadCall(s.grid,1)==RoadCall::Raid && roadCall(s.grid,-1)==RoadCall::Quiet);
    sim.step(in);
    assert(s.grid.calls==0x44 && !s.grid.raid && !s.grid.taken);
    // A replacement cannot inherit the old occupant's preference.
    sim.setRoster(13);sim.setRoster(15,2);
    assert(s.grid.calls==0x40);
    for(auto& cmd:in)cmd.interact=true;
    for(int i=0;i<raidHoldTicks;++i)sim.step(in);
    assert(!s.grid.calls && s.grid.raid);
    sim.step(in);
    assert(!s.grid.calls);
    // Repeated calls do not delay or accelerate the direct route.
    Sim other(m); other.setRoster(3);
    auto& d=other.state;
    travel(other,m,1);
    d.players[0].pos=m.rooms[2].center;
    for(auto& cmd:in)cmd.interact=false;
    other.step(in);
    assert(d.grid.calls==1 && d.grid.rallyTicks==rallyDuration);
    for(int n=0;n<rallyDuration-1;n++)other.step(in);
    assert(d.phase==RunPhase::Combat && !d.grid.raid && !d.grid.calls && !d.grid.taken);
    Sim cleared(m);cleared.setRoster(3);travel(cleared,m);
    cleared.state.grid.taken=1;
    cleared.step(in);
    assert(!cleared.state.grid.calls);
}
void deploymentAndRewards() {
    for(int road=0;road<4;++road)for(int count:{1,4}) {
        auto m=yard(); Sim sim(m);
        const auto mask=std::uint8_t((1u<<count)-1);
        sim.setRoster(mask);
        auto& s=sim.state;travel(sim,m,road);
        auto expected=routeDrive(s,road);
        Inputs press{};
        for(auto& in:press)in.interact=true;
        for(int k=1;k<raidHoldTicks;++k){
            sim.step(press);
            assert(s.phase==RunPhase::Travel && s.grid.operatorSlot==1 && s.grid.hold==k*(count==1?1:3));
        }
        sim.step(press);
        assert(s.grid.raid && s.phase==RunPhase::Combat && s.waveTotal==1);
        assert(!s.grid.hold && !s.grid.operatorSlot && !s.grid.taken);
        assert(cues(s,Reaction::RaidStart)==1 && s.enemyCount>0);
        const int budget=s.remaining+s.reinforcements;
        const int limit=s.grid.raidTicks?raidDuration:480;
        for(int t=0;s.grid.raid && t<limit;++t) {
            for(int i=0;i<s.enemyCount;++i) {
                auto& e=s.enemies[i];
                if(e.hp<=0)continue;
                assert(e.kind!=EnemyKind::Boss && m.walkable(e.pos,e.radius));
                assert(dist(e.pos,m.sites[road].center)<=6.01f-e.radius);
                e.hp=0;e.phase=0;e.duration=.2f;e.action=EnemyAction::Dead;--s.remaining;
            }
            sim.step({});
        }
        assert(budget>=8 && s.phase==RunPhase::Travel && s.room==road+1 && !s.grid.raid);
        assert(!siteOpen(s) && s.grid.taken==(1u<<road) && hasDrive(s,expected));
        assert(heatLevel(s)==1 && cues(s,Reaction::DriveWon)==1);
        for(int k=0;k<90;++k)sim.step(press);
        for(int i=0;i<count;++i) {
            assert(s.players[i].renown==10 && s.players[i].level==1 && !s.players[i].choosing);
        }
        for(int i=0;i<count;++i)s.players[i].pos=m.rooms[s.room].center;
        sim.step({});
        assert(!s.grid.raid && s.phase==RunPhase::Combat && s.wave==1);
        if(road==3)assert(s.enemyCount==1 && s.enemies[0].kind==EnemyKind::Boss);
    }
}
void vacantRaid() {
    for(bool rejoinBeforeClear:{true,false}){
        auto m=yard();Sim sim(m);
        sim.setRoster(3);
        travel(sim,m);
        auto& s=sim.state;
        Inputs press{};
        for(auto& input:press)input.interact=true;
        for(int i=0;i<raidHoldTicks;++i)sim.step(press);
        assert(s.grid.raid && s.phase==RunPhase::Combat);
        auto& ally=s.players[1];
        ally.level=2;ally.renown=37;
        ally.pos=s.players[0].pos+Vec2{5,0};
        ally.hp=ally.invuln=0;ally.action=Action::Down;
        sim.setRoster(1,0,{},0,2);
        assert(!ally.active);
        if(rejoinBeforeClear){
            sim.setRoster(3,2);
            assert(ally.hp==0 && ally.action==Action::Down && ally.invuln==0);
            assert(ally.renown==37);
        }
        const int limit=s.grid.raidTicks?raidDuration:480;
        for(int i=0;s.grid.raid && i<limit;++i){
            for(int j=0;j<s.enemyCount;++j){
                auto& e=s.enemies[j];
                if(e.hp<=0)continue;
                e.hp=e.phase=0;e.duration=.2f;e.action=EnemyAction::Dead;--s.remaining;
            }
            sim.step({});
        }
        assert(s.phase==RunPhase::Travel && s.grid.taken==1);
        if(!rejoinBeforeClear){
            assert(!ally.active);
            sim.setRoster(3,2);
        }
        assert(ally.active && ally.hp==ally.maxHp*.55f && ally.action==Action::Idle);
        assert(ally.renown==37u+(rejoinBeforeClear?raidReward(s.depth,s.difficulty):0u));
        for(int i=0;i<2;++i)s.players[i].pos=m.rooms[s.room].center;
        sim.step({});
        const auto trace=s.grid.traceTicks;
        sim.step({});
        assert(s.phase==RunPhase::Combat && s.grid.traceTicks==trace+1);
    }
}

void interrupted() {
    auto m=yard();Sim sim(m);sim.setRoster(3);
    auto& s=sim.state;travel(sim,m);
    Inputs in{};
    in[1].interact=true;
    for(int k=0;k<raidHoldTicks-1;++k)sim.step(in);
    assert(s.grid.operatorSlot==2 && s.grid.hold==raidHoldTicks-1);
    sim.setRoster(1);
    assert(!s.grid.operatorSlot && !s.grid.hold);
    sim.setRoster(3,2);
    in[0].interact=true;
    sim.step(in);
    assert(s.grid.hold==3 && !s.grid.raid);
    s.players[0].pos=m.rooms[0].center;
    sim.step(in);
    assert(s.grid.hold==4 && s.grid.operatorSlot==2);
    sim.step({});
    assert(!s.grid.hold && !s.grid.raid);
    s.players[0].pos=m.rooms[1].center;
    sim.step({});
    assert(s.phase==RunPhase::Travel && s.grid.rallyTicks==rallyDuration);
    for(int i=0;i<rallyDuration;++i)sim.step({});
    assert(s.phase==RunPhase::Combat && !s.grid.raid && !s.grid.taken && !s.grid.rallyTicks);
}
void rescue() {
    auto m=yard();m.stashes.push_back(m.sites[0].center);
    Sim sim(m);
    sim.setRoster(3);travel(sim,m);
    auto& s=sim.state;
    auto& ally=s.players[1];
    ally.hp=0;ally.action=Action::Down;
    Inputs in{};in[0].interact=true;
    for(int i=0;i<100;++i)sim.step(in);
    assert(ally.hp>0 && s.pickupCount==1 && !s.grid.raid && !s.grid.hold);
    sim.step({});
    s.players[0].pos=m.sites[0].center;
    for(int i=0;i<crewHoldTicks;++i)sim.step(in);
    assert(s.grid.raid && s.pickupCount==1);
}
void timeAndStrength() {
    auto m=yard();Sim sim(m);
    auto& s=sim.state;travel(sim,m);
    s.grid.traceTicks=std::uint16_t(heatInterval(s.difficulty)-1u);
    sim.step({});
    assert(heatLevel(s)==0 && !cues(s,Reaction::Overload));
    sim.setRoster(3);
    sim.setRoster(1);
    // Keep this clock test alive through the new road patrols.
    for(int k=0;k<60*31;++k){s.players[0].invuln=2.f;sim.step({});}
    assert(s.enemyCount && s.players[0].hp>0);
    assert(!heatLevel(s));
    s.players[0].pos=m.rooms[1].center;
    sim.step({});
    assert(s.phase==RunPhase::Combat && !heatLevel(s));
    sim.setRoster(3,2);
    auto& ally=s.players[1];
    ally.action=Action::Down;ally.hp=0;
    sim.step({});
    assert(heatLevel(s)==0 && s.grid.traceTicks+1u==heatInterval(s.difficulty));
    sim.setRoster(1);
    sim.step({});
    assert(heatLevel(s)==1 && cues(s,Reaction::Overload)==1);
    sim.step({});
    assert(!cues(s,Reaction::Overload));
    const auto stamp=s.grid.ticks;
    s.phase=RunPhase::Choice;s.grid.choiceTicks=1800;s.players[0].choosing=true;
    for(int j=0;j<100;++j)sim.step({});
    assert(s.grid.ticks==stamp && s.grid.choiceTicks==1800);
    sim.setRoster(3);
    for(int j=0;j<30;++j)sim.step({});
    assert(s.grid.ticks==stamp && s.grid.choiceTicks==1770);
    auto admission=[&](int heat,Difficulty tier) {
        Sim other(m,Diver::Vesper,false,1,0,0,tier);travel(other,m);
        auto& t=other.state;
        t.grid.traceTicks=std::uint16_t(heat*heatInterval(tier));
        t.players[0].pos=m.rooms[1].center;
        other.step({});
        return t.remaining+t.reinforcements;
    };
    assert(admission(5,Difficulty::Standard)==admission(0,Difficulty::Standard)+10);
    assert(admission(5,Difficulty::Cataclysm)==admission(0,Difficulty::Cataclysm)+15);
    assert(admission(5,Difficulty::Story)==admission(0,Difficulty::Story));
}
void carry() {
    auto m=yard();Sim sim(m);sim.setRoster(3);
    auto& s=sim.state;
    s.grid.taken=11;
    s.grid.ticks=7823;
    const auto drive=routeDrive(s,3);
    s.phase=RunPhase::Victory;
    assert(sim.nextDistrict(m));
    assert(s.grid.legacy==drive && !s.grid.taken && !s.grid.ticks);
    assert(hasDrive(s,drive));
    sim.setRoster(1);sim.setRoster(3,2);
    assert(hasDrive(s,drive));
    s.phase=RunPhase::Victory;
    assert(sim.nextDistrict(m) && s.grid.legacy==Drive::None && !hasDrive(s,drive));
}
}
int main() {
    contracts();crewCalls();deploymentAndRewards();vacantRaid();interrupted();rescue();timeAndStrength();carry();
    std::puts("Livewire: deterministic offers, heat, 8 deployments, branch lock, rescue, authority and carry passed.");
}
