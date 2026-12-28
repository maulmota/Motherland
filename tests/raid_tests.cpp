#include "game.hpp"
#include "expedition.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace {
using namespace ml;
using Kind=RaidKind;
using Inputs=std::array<Input,MaxPlayers>;
static_assert(raidDuration==1800 && maxLiveRaid==15);
struct Pressure { Difficulty tier; int count; };
constexpr Pressure tiers[]{{Difficulty::Cataclysm,1},{Difficulty::Insane,3},
                           {Difficulty::InsaneII,4},{Difficulty::InsaneIII,5}};
#define CHECK(test) do { if(!(test)) { \
    std::fprintf(stderr,"raid_tests.cpp line %d: %s\n",__LINE__,#test); \
    std::exit(1); } } while(false)

void distribution() {
    State s{};
    s.seed=24017;
    CHECK(raidKind(s,0)==Kind::Survival && raidKind(s,1)==Kind::Bounty);
    CHECK(raidKind(s,2)==Kind::Sweep && raidKind(s,3)==Kind::Sweep);
    s.vaultRoad=1;
    CHECK(raidKind(s,0)==Kind::Sweep && raidKind(s,1)==Kind::Bounty);
    s.vaultRoad=0;
    bool depthChanges=false;
    for(unsigned depth:{1u,4u}) {
        unsigned layouts=0;
        for(unsigned seed=0;seed<256;++seed) {
            s.seed=seed;
            s.depth=depth;
            std::array<Kind,4> plan{};
            for(int i=0;i<4;++i) {
                s.phase=RunPhase::Choice;
                s.room=i;
                plan[i]=raidKind(s,i);
                s.phase=RunPhase::Travel;
                ++s.room;
                ++s.tick;
                CHECK(raidKind(s,i)==plan[i]);
                s.depth=1;
                depthChanges|=raidKind(s,i)!=plan[i];
                s.depth=depth;
            }
            const int survival=plan[0]==Kind::Survival ? 0:3;
            const int bounty=plan[1]==Kind::Bounty ? 1:2;
            CHECK(plan[survival]==Kind::Survival && plan[3-survival]==Kind::Sweep);
            CHECK(plan[bounty]==Kind::Bounty && plan[3-bounty]==Kind::Sweep);
            layouts|=1u<<((survival==0)*2+(bounty==1));
        }
        CHECK(layouts==15);
    }
    CHECK(depthChanges);
}

int cues(const State& s,Reaction effect) {
    int n=0;
    for(int i=0;i<s.eventCount;++i)
        n+=s.events[i].kind==EventKind::Trigger && s.events[i].value==float(effect);
    return n;
}

void connect(Sim& sim,const Map& map,int road,Kind kind) {
    auto& s=sim.state;
    s.phase=RunPhase::Travel;
    s.room=road+1;
    s.wave=s.remaining=s.enemyCount=s.reinforcements=s.hazardCount=s.pickupCount=0;
    s.call={};
    CHECK(siteOpen(s) && raidKind(s,road)==kind && !s.grid.raidTicks && !s.grid.raidTarget);
    Inputs hold{};
    for(int i=0;i<MaxPlayers;++i)if(s.players[i].active) {
        s.players[i].pos=map.sites[road].center;
        s.players[i].invuln=60;
        hold[i].interact=true;
    }
    for(int i=0;i<crewHoldTicks && !s.grid.raid;++i)sim.step(hold);
    CHECK(s.grid.raid && s.phase==RunPhase::Combat && s.remaining>0 && cues(s,Reaction::RaidStart)==1);
    CHECK(raidKind(s,road)==kind && s.grid.raidTicks==(kind==Kind::Survival ? raidDuration:0));
    CHECK((s.grid.raidTarget!=0)==(kind==Kind::Bounty));
}

void extracted(Sim& sim,int road,int scrap=1) {
    const auto& s=sim.state;
    CHECK(s.phase==RunPhase::Travel && s.room==road+1 && !s.grid.raid && !siteOpen(s));
    CHECK(!s.grid.raidTicks && !s.grid.raidTarget && !s.wave && !s.remaining);
    CHECK(!s.enemyCount && !s.reinforcements && !s.hazardCount && cues(s,Reaction::DriveWon)==1);
    CHECK(s.grid.taken==(1u<<road) && hasDrive(s,routeDrive(s,road)));
    Inputs hold{};
    for(auto& in:hold)in.interact=true;
    for(int t=0;t<=crewHoldTicks;++t) {
        for(const auto& p:s.players)if(p.active)
            CHECK(p.renown==raidReward(s.depth,s.difficulty) && p.scrap==scrap);
        if(t==crewHoldTicks)break;
        sim.step(hold);
        CHECK(!s.grid.raid && !cues(s,Reaction::DriveWon));
    }
}

// Retire a whole batch through the usual corpse compaction pass. Keep the
// director's queue intact, including when the deck is completely empty.
void retire(State& s) {
    for(int i=0;i<s.enemyCount;++i) {
        auto& e=s.enemies[i];
        if(e.hp<=0)continue;
        e.hp=0;
        e.action=EnemyAction::Dead;
        e.phase=1;
        e.duration=.25f;
        --s.remaining;
    }
    CHECK(!s.remaining);
}

void survival(const Map& map,bool wipe) {
    Sim sim(map);
    auto& s=sim.state;
    connect(sim,map,0,Kind::Survival);
    std::array<int,3> refills{};
    for(int t=1;t<raidDuration;++t) {
        if(t<raidDuration-180)retire(s);
        sim.step({});
        CHECK(s.phase==RunPhase::Combat && s.grid.raid && s.grid.raidTicks==raidDuration-t);
        CHECK(!s.grid.taken && !s.grid.raidTarget && !cues(s,Reaction::DriveWon) && s.reinforcements>0);
        if(t<raidDuration-180 && s.remaining>0)++refills[t/600];
    }
    for(int n:refills)CHECK(n>=2);
    CHECK(s.remaining>0 && !s.players[0].renown);
    if(wipe) {
        s.players[0].hp=0;
        s.players[0].action=Action::Down;
    }
    sim.step({});
    if(!wipe)extracted(sim,0);
    else {
        CHECK(s.phase==RunPhase::Defeat && !s.grid.taken && !cues(s,Reaction::DriveWon));
        CHECK(!s.players[0].renown && !s.players[0].scrap && !hasDrive(s,routeDrive(s,0)));
    }
}

void presence(const Map& map) {
    Sim sim(map);
    sim.setRoster(3);
    connect(sim,map,0,Kind::Survival);
    auto& s=sim.state;
    const auto& site=map.sites[0];
    CHECK(raidReach(site)==site.radius+3.5f);
    sim.step({});
    CHECK(s.grid.raidTicks==raidDuration-1);
    s.players[0].pos=map.rooms[0].center;
    auto& guest=s.players[1];
    guest.pos=site.center+Vec2{raidReach(site)-.01f,0};
    CHECK(raidOccupied(s,map));
    guest.pos=site.center+Vec2{raidReach(site)+.01f,0};
    CHECK(!raidOccupied(s,map));
    guest.pos=site.center;
    sim.step({});
    CHECK(s.grid.raidTicks==raidDuration-2);
    guest.pos=s.players[0].pos;
    s.players[2].pos=site.center; // An unoccupied seat must not hold the pad.
    for(int t=0;t<120;++t)sim.step({});
    CHECK(!raidOccupied(s,map) && s.grid.raidTicks==raidDuration-2);
    guest.pos=site.center;
    guest.hp=0;
    guest.action=Action::Down;
    sim.setBots(1);
    CHECK(s.bots);
    for(int i=0;i<MaxPlayers;++i)if(s.bots&(1u<<i))s.players[i].pos=site.center;
    sim.step({});
    CHECK(!raidOccupied(s,map) && s.grid.raidTicks==raidDuration-2);
    s.players[0].pos=site.center;
    sim.step({});
    CHECK(raidOccupied(s,map) && s.grid.raidTicks==raidDuration-3);
}

// Leave every spawn alive. A full deck can defer one pulse, never bank a
// backlog. Through Cataclysm the ceilings are 52 live and 17 queued.
int crowd(Sim& sim,int ticks) {
    const auto& s=sim.state;
    int peak=0;
    for(int t=0;t<ticks;++t) {
        sim.step({});
        CHECK(s.grid.raid && s.remaining>=0 && s.remaining<=52);
        CHECK(s.reinforcements>0 && s.reinforcements<=17);
        CHECK(s.remaining<=s.enemyCount && s.enemyCount<=MaxEnemies);
        peak=std::max(peak,s.remaining);
    }
    return peak;
}

void pressure(const Map& map) {
    int previous=0;
    for(auto tier:{Difficulty::Story,Difficulty::Standard,Difficulty::Onslaught,Difficulty::Cataclysm}) {
        Sim sim(map,Diver::Vesper,false,1,map.seed,0,tier);
        connect(sim,map,0,Kind::Survival);
        const int peak=crowd(sim,600);
        CHECK(peak>previous);
        previous=peak;
    }

    // Final road at a circuit boundary. A full crew can earn Blackout
    // without killing anyone or triggering a guardian during the hold.
    Sim sim(map,Diver::Vesper,false,24,map.seed,0,Difficulty::Cataclysm);
    sim.setRoster(15);
    auto& s=sim.state;
    connect(sim,map,3,Kind::Survival);
    const int peak=crowd(sim,raidDuration-1);
    CHECK(peak>previous && !bossFight(s) && !blackoutContract(s) && s.grid.raidTicks==1);
    for(auto& p:s.players)p.pos=map.rooms[3].center;
    sim.step({});
    CHECK(s.grid.raidTicks==1 && !s.grid.taken);
    s.players[3].pos=map.sites[3].center;
    sim.step({});
    extracted(sim,3);
    CHECK(blackoutContract(s) && !blackoutLive(s));
    for(auto& p:s.players)p.pos=map.rooms.back().center;
    sim.step({});
    CHECK(blackoutLive(s) && s.enemies[0].kind==EnemyKind::Boss);
}

// On an empty deck every Cataclysm pulse fits in one batch. Use its
// actual arrival ticks and sizes as a reference for split formations.
using Schedule=std::array<int,raidDuration>;
Schedule throughput(const Map& map,Pressure plan,unsigned depth,int road,int seats,const Schedule* cat) {
    Sim sim(map,Diver::Vesper,false,depth,map.seed,0,plan.tier);
    sim.setRoster(std::uint8_t((1u<<seats)-1));
    connect(sim,map,road,Kind::Survival);
    auto& s=sim.state;
    Schedule entries{};
    int admitted=0,expected=0,pending=0,retry=0;
    for(int t=0;t<raidDuration;++t) {
        CHECK(s.grid.raidTicks==raidDuration-t && s.remaining==s.enemyCount && s.remaining<=52);
        CHECK(s.reinforcements>0 && s.reinforcements<=17*plan.count);
        entries[t]=s.remaining;
        admitted+=s.remaining;
        if(!cat) {
            if(s.remaining)CHECK(s.remaining==(depth==1 ? 11+2*(t/600):17));
        } else {
            if((*cat)[t]) {
                CHECK(!pending);
                pending=(*cat)[t]*plan.count;
                expected+=pending;
                retry=t;
            }
            if(pending && t==retry) {
                CHECK(s.remaining>0 && s.remaining<=pending);
                pending-=s.remaining;
                retry=t+6;
            } else CHECK(!s.remaining);
            if(pending)CHECK(s.reinforcements==pending);
            else CHECK(s.reinforcements%plan.count==0);
        }
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            CHECK(e.hp>0 && e.action==EnemyAction::Idle && e.duration>=.6f);
            CHECK(map.walkable(e.pos,e.radius));
            for(const auto& p:s.players)if(p.active)CHECK(dist(e.pos,p.pos)>=2.19f+e.radius);
            for(int j=0;j<i;++j)CHECK(dist(e.pos,s.enemies[j].pos)>=e.radius+s.enemies[j].radius);
        }
        retire(s);
        sim.step({});
    }
    CHECK(!pending && admitted>300 && (!cat || admitted==expected));
    extracted(sim,road);
    return entries;
}

// The first or second pulse overfills the deck. Retiring the crowd must
// expose just the undelivered tail, with no new leader or banked waves.
void blockedPulse(const Map& map,Pressure plan) {
    Sim sim(map,Diver::Vesper,false,1,map.seed,0,plan.tier);
    auto& s=sim.state;
    connect(sim,map,0,Kind::Survival);
    const int pulse=11*plan.count;
    const int limit=35+4*(plan.count-1);
    for(int t=0;t<180;++t) {
        sim.step({});
        CHECK(s.remaining<=limit && s.reinforcements>0 && s.reinforcements<=pulse);
    }
    CHECK(s.remaining>=limit-2 && s.remaining+s.reinforcements==(limit/pulse+1)*pulse);
    int pending=s.reinforcements;
    CHECK(pending<pulse);
    retire(s);
    for(int t=0;t<30 && pending;++t) {
        sim.step({});
        CHECK(s.remaining<=pending);
        pending-=s.remaining;
        CHECK(s.reinforcements==(pending ? pending:pulse));
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            CHECK(e.duration>=.6f && (e.kind==EnemyKind::Raider || e.kind==EnemyKind::Hound));
        }
        if(pending)retire(s);
    }
    CHECK(!pending);
    while(s.grid.raidTicks>1) {
        sim.step({});
        CHECK(s.remaining<=52 && s.reinforcements>0 && s.reinforcements<=15*plan.count);
    }
    sim.step({});
    extracted(sim,0);
}

void insaneSurvival(const Map& map) {
    for(unsigned depth:{1u,24u}) {
        const int road=depth==1 ? 0:3, seats=depth==1 ? 1:4;
        const auto cat=throughput(map,tiers[0],depth,road,seats,nullptr);
        // The solo pulse just before the final speed change splits on
        // II and III. Finishing it must preserve the original interval.
        if(depth==1)CHECK(cat[1196]==13);
        for(auto plan:tiers)if(plan.count>1) {
            throughput(map,plan,depth,road,seats,&cat);
            if(depth==1)blockedPulse(map,plan);
        }
    }
}

void finiteRaids(const Map& map) {
    for(int road:{1,2})for(int seats:{1,4})for(bool vault:{false,true}) {
        const auto kind=road==1 && !vault ? Kind::Bounty:Kind::Sweep;
        int cat=0;
        for(auto [tier,count]:tiers) {
            Sim sim(map,Diver::Vesper,false,1,map.seed,0,tier);
            sim.setRoster(std::uint8_t((1u<<seats)-1));
            auto& s=sim.state;
            if(vault)s.vaultRoad=std::uint8_t(road+1);
            s.grid.traceTicks=maxTraceTicks;
            connect(sim,map,road,kind);
            const int budget=s.remaining+s.reinforcements;
            if(tier==Difficulty::Cataclysm) {
                const int solo=26+road;
                cat=budget;
                CHECK(cat==solo+solo*(seats-1)/4);
            } else CHECK(budget==count*cat);
            for(int t=0;t<180 && s.remaining<15;++t) {
                sim.step({});
                CHECK(s.grid.raid && s.remaining+s.reinforcements==budget);
            }
            CHECK(s.remaining==15 && s.reinforcements>0);
            int retired=0;
            for(int t=0;t<300 && s.grid.raid;++t) {
                CHECK(s.remaining<=maxLiveRaid && s.remaining+s.reinforcements+retired==budget);
                retired+=s.remaining;
                retire(s);
                sim.step({});
            }
            CHECK(kind==Kind::Bounty ? retired<budget : retired==budget);
            extracted(sim,road,vault ? 3:1);
        }
    }
}

Enemy& liveEnemy(State& s,std::uint32_t id) {
    const auto end=s.enemies.begin()+s.enemyCount;
    auto e=std::find_if(s.enemies.begin(),end,[&](const Enemy& enemy){return enemy.id==id;});
    CHECK(e!=end && e->hp>0);
    return *e;
}

// Stop on the carbine kill frame so even a one-step extraction lag fails.
void shoot(Sim& sim,std::uint32_t id) {
    auto& s=sim.state;
    auto& e=liveEnemy(s,id);
    e.hp=1;
    e.pos=s.players[0].pos+Vec2{2,0};
    Inputs in{};
    in[0].attack=true;
    in[0].element=int(Element::Corruption);
    const int before=s.kills;
    for(int t=0;t<30 && s.kills==before;++t)sim.step(in);
    CHECK(s.kills==before+1);
    CHECK(std::any_of(s.events.begin(),s.events.begin()+s.eventCount,[&](const Event& event){
        return event.kind==EventKind::Kill && event.id==id && event.slot==0;
    }));
}

void bounty(const Map& map) {
    Sim sim(map,Diver::Sable);
    connect(sim,map,1,Kind::Bounty);
    auto& s=sim.state;
    const auto target=s.grid.raidTarget;
    CHECK(s.remaining>=3 && liveEnemy(s,target).kind==EnemyKind::Elite);
    // Reorder the idle arrivals and let the first casualty compact away.
    // An index or the first death must never stand in for the marked ID.
    std::swap(liveEnemy(s,target),s.enemies[2]);
    shoot(sim,s.enemies[0].id);
    for(int t=0;t<24;++t)sim.step({});
    CHECK(s.grid.raid && s.grid.raidTarget==target && !s.grid.taken && s.remaining>=2);
    shoot(sim,target);
    CHECK(s.kills==2);
    extracted(sim,1);
}

void sweep(const Map& map,bool vault) {
    Sim sim(map,Diver::Sable);
    auto& s=sim.state;
    const int road=vault ? 1:2;
    if(vault)s.vaultRoad=std::uint8_t(road+1);
    connect(sim,map,road,Kind::Sweep);
    const int budget=s.remaining+s.reinforcements;
    CHECK(s.reinforcements>0);
    if(vault)CHECK(s.enemies[0].kind==EnemyKind::Elite && s.enemies[0].affix==Affix::Static);
    shoot(sim,s.enemies[0].id);
    for(int t=0;t<45;++t)sim.step({});
    CHECK(s.grid.raid && s.remaining && !s.grid.taken && !s.players[0].renown);
    int retired=0;
    for(int t=0;t<360 && s.grid.raid;++t) {
        retired+=s.remaining;
        retire(s);
        sim.step({});
    }
    CHECK(!s.vaultRoad && retired+s.kills==budget);
    extracted(sim,road,vault ? 3:1);
}
}

int main() {
    distribution();
    const auto map=ml::generateMap(24017);
    survival(map,false);
    survival(map,true);
    presence(map);
    pressure(map);
    insaneSurvival(map);
    finiteRaids(map);
    bounty(map);
    sweep(map,false);
    sweep(map,true);
    std::puts("Raids: seeded objectives, timed survival, occupancy, pressure, bounty, sweep and vault passed.");
}
