#include "pilot.hpp"
#include "rewards.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>

namespace {
using namespace ml;
using K=EnemyKind;
using Inputs=std::array<Input,MaxPlayers>;
constexpr float turn=2.f*std::numbers::pi_v<float>;
constexpr K leaders[]{K::Warden,K::Hexer,K::Brute,K::Drone,K::Breaker,K::Spitter};
unsigned sample;
#define CHECK(test) do { if(!(test)) { \
    std::fprintf(stderr,"security_tests.cpp line %d sample %u: %s\n",__LINE__,sample,#test); \
    std::exit(1); } } while(false)

void travel(Sim& sim,int road,int seats) {
    sim.setRoster(std::uint8_t((1u<<seats)-1));
    auto& s=sim.state;
    s.phase=RunPhase::Travel;
    s.room=road+1;
    s.wave=s.remaining=s.enemyCount=s.hazardCount=s.pickupCount=s.reinforcements=0;
    s.call={};
}

void connect(Sim& sim) {
    Inputs in{};
    for(auto& p:in)p.interact=true;
    auto& s=sim.state;
    for(int i=0;i<crewHoldTicks && !s.grid.raid;++i)sim.step(in);
    CHECK(s.grid.raid && s.phase==RunPhase::Combat && s.wave==1);
    const auto kind=raidKind(s,s.room-1);
    CHECK(s.remaining>0 && s.enemyCount<=(kind==RaidKind::Survival?17:6) && s.reinforcements>0);
    CHECK(s.enemies[0].kind==(kind==RaidKind::Bounty?K::Elite:leaders[unsigned(routeDrive(s,s.room-1))]));
    CHECK((s.grid.raidTarget!=0)==(kind==RaidKind::Bounty));
    CHECK((s.grid.raidTicks!=0)==(kind==RaidKind::Survival));
}

bool won(const State& s) {
    for(int n=0;n<s.eventCount;++n)
        if(s.events[n].kind==EventKind::Trigger && s.events[n].value==float(Reaction::DriveWon))return true;
    return false;
}

void retire(State& s) {
    for(int n=0;n<s.enemyCount;++n) {
        auto& e=s.enemies[n];
        if(e.hp<=0)continue;
        e.hp=0;
        e.phase=1;
        e.duration=.25f;
        e.action=EnemyAction::Dead;
        --s.remaining;
    }
    CHECK(s.remaining==0);
}

struct Access { int road{},close{}; };

void checkBatch(const Map& m,const State& s,Access& access) {
    const auto site=m.sites[s.room-1];
    CHECK(s.enemyCount==s.remaining && s.remaining<=(s.grid.raidTicks?17:maxLiveRaid));
    for(int n=0;n<s.enemyCount;++n) {
        const auto& e=s.enemies[n];
        CHECK(e.action==EnemyAction::Idle && e.duration>=.62f);
        CHECK(m.clearSegment(e.pos,site.center,e.radius));
        const bool outside=dist(e.pos,site.center)+e.radius>site.radius+.001f;
        CHECK(dist(e.pos,site.center)+e.radius<=site.radius+5.001f);
        bool close=false;
        for(const auto& p:s.players)if(p.active) {
            const float gap=dist(p.pos,e.pos)-e.radius;
            CHECK(gap>=2.199f);
            close|=gap<3.699f;
        }
        if(close || outside)CHECK(e.duration>=1.169f);
        if(outside) {
            CHECK(!close);
            const auto& next=m.rooms[s.room];
            CHECK(dist(next.center,e.pos)>=.85f*next.radius+e.radius-.001f);
            ++access.road;
        }
        if(close)++access.close;
        for(int j=0;j<n;++j)CHECK(dist(e.pos,s.enemies[j].pos)>=e.radius+s.enemies[j].radius);
    }
}

void encirclement(int seats,bool roads,Access& access) {
    constexpr int road=2;
    unsigned seed=1;
    State candidate{};
    candidate.depth=1;
    candidate.seed=seed;
    while(siteDrive(seed,road)!=Drive::Hunter || raidKind(candidate,road)!=RaidKind::Sweep)candidate.seed=++seed;
    auto map=generateMap(seed);
    const auto c=map.sites[road].center;
    if(!roads) {
        // The leg ends inside the neighbouring room's exclusion zone.
        // The deck itself is still a valid, clear six-metre arena.
        map.rooms[road]={c+Vec2{13,0},10};
        map.rooms[road+1]={c-Vec2{13,0},10};
    }
    Sim sim(map);
    travel(sim,road,seats);
    auto& s=sim.state;
    for(int k=0;k<seats;++k)s.players[k].pos=c+dir(turn*k/seats)*2.5f;
    s.players[0].pos=c;
    connect(sim);
    const int budget=s.remaining+s.reinforcements;
    int cleared=0;
    bool elite=false;
    for(int t=0;t<360 && s.grid.raid;++t) {
        CHECK(s.call.phase==CallPhase::Quiet && !s.grid.taken && !won(s));
        CHECK(s.remaining+s.reinforcements+cleared==budget);
        checkBatch(map,s,access);
        for(int n=0;n<s.enemyCount;++n)elite|=s.enemies[n].kind==K::Elite;
        cleared+=s.remaining;
        retire(s);
        // Four divers can shut down the normal spawn ring in the gap
        // between groups even though the original keeper was admitted.
        for(int k=0;k<seats;++k)s.players[k].pos=c+dir(turn*k/seats)*(seats==4 ? 3.5f : 2.5f);
        sim.step({});
    }
    CHECK(elite && cleared==budget && s.phase==RunPhase::Travel && won(s));
    CHECK(s.grid.taken==(1u<<road));
    for(const auto& p:s.players)if(p.active)CHECK(p.renown==raidReward(1));
}

void stances() {
    // Vary both the pad and the four-player stance, including uneven
    // angular spacing and a keeper that needs over a metre of clearance.
    unsigned state=8912, seed=0;
    auto draw=[&] { state=state*1664525u+1013904223u; return float(state>>8)/16777216.f; };
    Access access{};
    for(int road=0;road<4;++road) {
        while(siteDrive(++seed,road)!=Drive::Hunter) {}
        const auto map=generateMap(seed);
        for(int j=0;j<250;++j) {
            sample=unsigned(250*road+j);
            Sim sim(map);
            travel(sim,road,4);
            for(int k=0;k<4;++k) {
                const auto axis=dir(turn*draw());
                const float reach=k ? 3.5f : terminalReach-.01f;
                sim.state.players[k].pos=map.sites[road].center+axis*(reach*std::sqrt(draw()));
            }
            connect(sim);
            checkBatch(map,sim.state,access);
        }
    }
    CHECK(access.road>0);
}

void impossible(bool partial) {
    auto m=generateMap(24017);
    Sim sim(m);
    travel(sim,0,1);
    auto& s=sim.state;
    const auto c=m.sites[0].center;
    s.players[0].pos=c;
    if(partial) { connect(sim); retire(s); }
    // Simulate an invalid custom pad with only the operator's tile left.
    // A partially delivered wave must never pay when the queue times out.
    m.tiles.fill(Tile::Void);
    m.tiles[int(c.z)*MapSize+int(c.x)]=Tile::Metal;
    if(!partial) {
        Inputs in{}; in[0].interact=true;
        for(int t=0;t<raidHoldTicks;++t)sim.step(in);
        CHECK(s.grid.raid && s.remaining==0 && s.reinforcements>0);
    }
    for(int t=0;t<240 && s.grid.raid;++t) {
        sim.step({});
        CHECK(!won(s) && !s.grid.taken && !s.players[0].renown);
    }
    CHECK(siteOpen(s) && s.phase==RunPhase::Travel && !s.reinforcements);
}

void startRoom(Sim& sim,const Map& map,int road,bool robbed) {
    travel(sim,road,1);
    auto& s=sim.state;
    // Both paths have equal heat and the same schedule seed.
    s.grid.taken=std::uint8_t(robbed ? 1u<<road : 1u<<(road-1));
    s.players[0].pos=map.rooms[s.room].center;
    sim.step({});
    CHECK(s.phase==RunPhase::Combat && s.wave==1 && !s.grid.raid);
}

int budget(const State& s) { return s.remaining+s.reinforcements; }

void returning() {
    unsigned kinds=0;
    int calls=0,later=0;
    for(unsigned seed=1;seed<=24;++seed)for(int tier=0;tier<4;++tier) {
        sample=seed;
        constexpr int road=1;
        auto map=generateMap(seed);
        Sim plain(map,Diver::Rook,false,1,seed,0,Difficulty(tier));
        Sim alert(map,Diver::Rook,false,1,seed,0,Difficulty(tier));
        startRoom(plain,map,road,false);
        startRoom(alert,map,road,true);
        auto& a=plain.state;
        auto& b=alert.state;
        const auto drive=routeDrive(b,road);
        kinds|=driveBit(drive);
        CHECK(b.waveTotal==a.waveTotal && b.call.phase==CallPhase::Quiet);
        CHECK(b.enemyCount>=2 && b.enemies[0].kind==leaders[unsigned(drive)]);
        CHECK(b.enemies[0].kind!=b.enemies[1].kind);
        if(tier==1) {
            Sim site(map);
            travel(site,road,1);
            site.state.players[0].pos=map.sites[road].center;
            connect(site);
            // Bounties replace only the keeper with the marked elite.
            CHECK(site.state.enemies[0].kind==(site.state.grid.raidTarget?K::Elite:b.enemies[0].kind));
            CHECK(b.enemies[1].kind==site.state.enemies[1].kind);
        }
        const int base=budget(a)-heatLevel(a)*(tier>=2 ? 3:2);
        CHECK(budget(b)==budget(a)+(tier ? (base+2)/5:0));
        retire(b);
        alert.step({});
        if(b.call.phase==CallPhase::Calling) {
            ++calls;
            CHECK(b.enemyCount>=3 && b.call.marks(b.enemies[2].id));
        }
        if(b.waveTotal>1) {
            for(auto* sim:{&plain,&alert}) {
                for(int t=0;t<240 && sim->state.wave==1;++t) {
                    retire(sim->state);
                    sim->step({});
                }
                CHECK(sim->state.wave==2);
            }
            ++later;
            CHECK(budget(a)==budget(b));
        }
    }
    CHECK(kinds==63 && calls && later);
}

void pressure() {
    // Joining the raid increases the queue once. Repeating that same
    // roster must not add another group, even with a full live arena.
    const auto map=generateMap(24019u);
    Sim sim(map,Diver::Vesper,false,30,map.seed,0,Difficulty::Cataclysm);
    travel(sim,2,1);
    auto& s=sim.state;
    CHECK(raidKind(s,2)==RaidKind::Sweep);
    s.grid.traceTicks=maxTraceTicks;
    s.players[0].pos=map.sites[2].center;
    connect(sim);
    const int solo=budget(s), total=solo+solo*3/4;
    sim.setRoster(15);
    int peak=0,cleared=0;
    for(int tick=0;tick<600 && s.grid.raid;++tick) {
        if(tick==30)sim.setRoster(1);
        if(tick==50)sim.setRoster(15);
        for(auto& p:s.players)if(p.active)p.invuln=2.f;
        sim.step({});
        peak=std::max(peak,s.remaining);
        CHECK(s.remaining<=15 && budget(s)+cleared==total);
        if(tick>=300) {
            cleared+=s.remaining;
            retire(s);
        }
    }
    CHECK(peak>=12 && cleared==total && won(s));

    Sim late(map,Diver::Vesper,false,150,map.seed,0,Difficulty::Cataclysm);
    startRoom(late,map,2,true);
    late.setRoster(15);
    auto& high=late.state;
    for(int t=0;t<180;++t) {
        for(auto& p:high.players)p.invuln=2.f;
        late.step({});
        CHECK(high.remaining<=116 && budget(high)==248);
    }
}

void liveRaid(unsigned seed,int seats,int road) {
    sample=seed;
    const auto map=generateMap(seed);
    const auto c=map.sites[road].center;
    Sim sim(map);
    travel(sim,road,seats);
    auto& s=sim.state;
    for(int k=0;k<seats;++k)s.players[k].pos=c;
    connect(sim);
    const int count=budget(s);
    const auto kind=raidKind(s,road);
    int ticks=0;
    for(int k=0;k<seats;++k)s.players[k].pos=c+dir(turn*k/seats)*(seats==4 ? 3.5f : 2.5f);
    for(int tick=0;tick<2400 && s.grid.raid && s.phase==RunPhase::Combat;++tick) {
        ++ticks;
        Inputs in{};
        for(int k=0;k<seats;++k)in[k]=autopilot(s,map,k,15);
        sim.step(in);
        if(kind==RaidKind::Survival)CHECK(s.remaining<=52 && s.reinforcements<=17);
        else if(s.grid.raid || kind==RaidKind::Sweep)CHECK(s.kills+budget(s)==count);
    }
    CHECK(s.phase==RunPhase::Travel && won(s));
    if(kind==RaidKind::Survival)CHECK(ticks>=raidDuration && s.kills>count);
    else if(kind==RaidKind::Bounty)CHECK(s.kills>=1 && s.kills<=count);
    else CHECK(s.kills==count);
}

void boss() {
    for(int tier=0;tier<4;++tier)for(unsigned seed=1;seed<=8;++seed) {
        sample=seed;
        const auto map=generateMap(seed);
        Sim plain(map,Diver::Rook,false,1,seed,0,Difficulty(tier));
        Sim alert(map,Diver::Rook,false,1,seed,0,Difficulty(tier));
        for(auto* sim:{&plain,&alert}) {
            sim->state.bossForm=BossForm(seed%4);
            startRoom(*sim,map,3,sim==&alert);
            auto& s=sim->state;
            CHECK(s.enemyCount==1 && s.enemies[0].kind==K::Boss);
            s.enemies[0].hp=.62f*s.enemies[0].maxHp;
            sim->step({});
            CHECK(s.enemies[0].stage==1 && !s.reinforcements && s.call.phase==CallPhase::Quiet);
        }
        auto& s=alert.state;
        CHECK(s.remaining==plain.state.remaining+2);
        const int first=s.enemyCount-2;
        CHECK(s.enemies[first].kind==leaders[unsigned(routeDrive(s,3))]);
        for(int n=first;n<s.enemyCount;++n) {
            const auto& e=s.enemies[n];
            CHECK(e.action==EnemyAction::Idle && e.duration>1.65f);
            CHECK(dist(e.pos,s.players[0].pos)>=3.69f+e.radius);
            CHECK(map.clearSegment(e.pos,map.rooms.back().center,e.radius));
        }
        for(auto* sim:{&plain,&alert}) {
            auto& e=sim->state.enemies[0];
            sim->step({});
            e.hp=.25f*e.maxHp;
            sim->step({});
            CHECK(e.stage==2);
        }
        CHECK(s.remaining==plain.state.remaining+2);
    }
    const auto map=generateMap(24017);
    Sim sim(map);
    startRoom(sim,map,3,true);
    retire(sim.state);
    sim.step({});
    CHECK(!sim.state.remaining && !sim.state.enemyCount && !sim.state.reinforcements);
}
}

int main() {
    // Real attacks and machine kills must exhaust the very same budget
    // checked by the isolated admission tests.
    for(unsigned seed=24017;seed<=24020;++seed)
        for(int seats:{3,4})for(int road=0;road<4;++road)liveRaid(seed,seats,road);
    Access access{};
    for(auto seats:{3,4})for(bool roads:{true,false}) encirclement(seats,roads,access);
    CHECK(access.road>0 && access.close>0);
    stances();
    impossible(false);
    impossible(true);
    returning();
    pressure();
    boss();
    std::puts("Security: 32 raids, 1000 stances, 3/4-seat cordons, forfeit, returning crews, radio and boss passed.");
}
