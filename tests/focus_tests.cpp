#include "game.hpp"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace ml;
using Inputs=std::array<Input,MaxPlayers>;
#define CHECK(condition) do { if(!(condition)) { \
    std::fprintf(stderr,"focus_tests.cpp line %d: %s\n",__LINE__,#condition); \
    std::exit(1); } } while(false)

Map yard() {
    Map m{};
    m.seed=24017;
    m.tiles.fill(Tile::Asphalt);
    for(int i=0;i<RoomCount;++i)m.rooms[i]={{24.5f+17.f*i,32.5f},8.f};
    m.spawn=m.rooms[0].center;
    m.sites[0]={{32.5f,44.5f},6.f};
    return m;
}

// Control the sightlines and the opening wave. Only Sim writes an order,
// assigns seats, resolves attacks or advances the clock.
struct Match {
    Map map=yard();
    Sim sim;
    State& s;
    explicit Match(std::uint8_t humans=3,Diver hero=Diver::Vesper):sim(map,hero),s(sim.state) {
        sim.setRoster(humans);
        s.enemyCount=s.remaining=s.reinforcements=s.hazardCount=s.pickupCount=0;
        s.call={};
        for(int i=0;i<MaxPlayers;++i)
            if(s.players[i].active)s.players[i].pos=map.spawn+Vec2{0,1.5f*i};
    }
    Enemy& add(std::uint32_t id,Vec2 offset,float life=600) {
        auto& e=s.enemies[s.enemyCount++];
        e={};
        e.id=id;e.pos=map.spawn+offset;e.hp=e.maxHp=life;e.radius=.5f;
        e.kind=EnemyKind::Hound;e.action=EnemyAction::Recover;e.duration=30;
        ++s.remaining;
        return e;
    }
    void call(int seat,Vec2 point) {
        Inputs in{};
        in[seat].callRoute=true;
        in[seat].aim=yaw(point-s.players[seat].pos);
        sim.step(in);
    }
    void marked(std::uint32_t target,int owner,int ticks=focusTicks) const {
        CHECK(s.focusOrder.target==target);
        CHECK(s.focusOrder.owner==owner);
        CHECK(s.focusOrder.ticks==ticks);
        CHECK(!s.grid.calls);
    }
    void clear() const {
        CHECK(!s.focusOrder.target && !s.focusOrder.owner && !s.focusOrder.ticks);
    }
    int addCompanion() {
        sim.setBots(1);
        for(int i=0;i<MaxPlayers;++i)if(s.bots&(1u<<i))return i;
        CHECK(false);
        return -1;
    }
};

void sightlines() {
    Match m;
    const Vec2 east=m.map.spawn+Vec2{8,0};
    m.add(41,{-4,0});
    m.add(42,{2,4});
    m.add(43,{24,0});
    m.call(0,east);
    m.clear();

    // A body directly in the sights is still behind a solid tile.
    m.add(44,{8,0});
    const auto midpoint=(m.map.spawn+east)*.5f;
    auto& wall=m.map.tiles[int(midpoint.z)*MapSize+int(midpoint.x)];
    wall=Tile::Block;
    CHECK(!m.map.clearSegment(m.map.spawn,east));
    m.call(0,east);
    m.clear();
    wall=Tile::Asphalt;
    const auto near=m.add(70001,{4,0}).pos;
    m.call(0,east+Vec2{0,.4f});
    m.marked(70001,1);
    m.call(0,near);
    m.clear();
}

void handover() {
    Match m(7);
    const auto a=m.add(513,{8,0}).pos,b=m.add(715,{0,9}).pos;
    m.call(0,a);
    m.marked(513,1);
    m.call(1,b);
    m.marked(715,2);
    // A different owner can take over even on the same enemy.
    m.call(2,b);
    m.marked(715,3);
    m.call(2,b);
    m.clear();
    m.call(1,a);
    m.sim.setRoster(3);
    m.marked(513,2);
    m.sim.setRoster(7);
    m.sim.setRoster(5,0,{},0,2);
    m.clear();
    m.sim.setRoster(7,2);
    m.clear();
    m.call(1,b);
    m.marked(715,2);
    m.sim.setRoster(1);
    m.clear();
    m.call(0,a);
    m.clear();
    m.sim.setRoster(3);
    m.call(0,a);
    m.marked(513,1);
    m.sim.setRoster(1);
    m.clear();
}

void dedicated() {
    // No local host on a dedicated server. Sparse seats still own calls
    // by their actual player number, even when someone joins mid-order.
    Match m(1);
    m.sim.setRemoteRoster(0b1010);
    CHECK(!m.s.players[0].active);
    const auto goal=m.add(92882,{12,0}).pos;
    m.call(3,goal);
    m.marked(92882,4);
    m.sim.setRemoteRoster(0b1110);
    m.marked(92882,4);
    m.sim.setRemoteRoster(0b0110);
    m.clear();
    m.sim.setRemoteRoster(0b1110,0b1000);
    m.clear();
    m.call(1,goal);
    m.marked(92882,2);
    m.sim.setRemoteRoster(0);
    m.clear();
}

void limitPulses(){
    Match m;
    const auto at=m.add(727,{8,0}).pos;
    m.call(0,at);m.marked(727,1);
    m.call(0,at);m.clear();
    int changes=0;
    for(int tick=0;tick<60;++tick){
        const auto previous=m.s.focusOrder.target;
        m.call(0,at);
        changes+=previous!=m.s.focusOrder.target;
    }
    CHECK(changes==5);
}

void expiry() {
    Match m;
    const auto goal=m.add(727,{8,0}).pos;
    m.call(0,goal);
    m.marked(727,1);
    // A missed call does not steal, cancel or extend someone else's order.
    m.call(1,m.map.spawn+Vec2{-8,0});
    for(int left=focusTicks-1;left>0;--left) {
        m.marked(727,1,left);
        m.sim.step({});
    }
    m.clear();
    CHECK(m.s.remaining==1 && m.s.phase==RunPhase::Combat);
}

void shoot(Match& m,Vec2 target) {
    Inputs in{};
    in[0].aim=yaw(target-m.s.players[0].pos);
    in[0].attack=true;
    const int before=m.s.kills;
    for(int i=0;i<90 && m.s.kills==before;++i)m.sim.step(in);
    CHECK(m.s.kills==before+1);
}

void waveAndRoad(bool anotherWave) {
    Match m(3,Diver::Sable);
    auto& s=m.s;
    s.waveTotal=anotherWave?2:1;
    const auto west=m.add(31,{-7,0},1).pos;
    const auto east=m.add(32,{7,0},1).pos;
    const auto north=m.add(33,{0,7},1).pos;
    m.call(0,east);
    m.marked(32,1);
    CHECK(!s.players[0].focus); // Sable's personal lock-on remains separate.
    shoot(m,west);
    for(int i=0;i<60 && s.enemyCount==3;++i)m.sim.step({});
    CHECK(s.enemyCount==2 && s.enemies[0].id==32);
    CHECK(s.focusOrder.target==32 && s.focusOrder.owner==1);
    shoot(m,east);
    CHECK(s.remaining==1);
    m.clear();
    m.call(0,east); // The defeated body's fading pose is still in the array.
    m.clear();
    m.call(0,north);
    m.marked(33,1);
    shoot(m,north);
    CHECK(!s.remaining);
    m.clear();
    for(int i=0;i<120 && s.phase==RunPhase::Combat && s.wave==1;++i) {
        m.sim.step({});
        m.clear();
    }
    if(anotherWave) {
        CHECK(s.phase==RunPhase::Combat && s.wave==2 && s.remaining>0);
        return;
    }
    CHECK(s.phase==RunPhase::Choice);
    Inputs pick{};
    pick[0].choice=pick[1].choice=0;
    m.sim.step(pick);
    CHECK(siteOpen(s));
    for(auto wish:{RoadCall::Raid,RoadCall::Direct,RoadCall::Quiet}) {
        m.call(1,north);
        CHECK(roadCall(s.grid,1)==wish && roadCall(s.grid,0)==RoadCall::Quiet);
        CHECK(!s.grid.hold && !s.grid.raid);
        m.clear();
    }
}

// Put a closer, equally healthy foe on the opposite side. Compare the
// companion's actual motion with and without the human's order.
float response(bool signal,bool moving=true) {
    Match m(1);
    const int bot=m.addCompanion();
    auto& p=m.s.players[bot];
    p.pos=m.map.spawn+Vec2{0,2};
    const auto start=p.pos;
    const auto goal=m.add(81,{6,2}).pos;
    m.add(82,{-4,2});
    m.call(bot,goal);
    m.clear();
    for(int tick=0;tick<8;++tick) {
        Inputs in{};
        if(moving)in[0].move={0,-1};
        in[0].aim=yaw(goal-m.s.players[0].pos);
        in[0].callRoute=signal && !tick;
        m.sim.step(in);
        if(signal)m.marked(81,1,focusTicks-tick);
        else m.clear();
    }
    return p.pos.x-start.x;
}

void rescue() {
    Match m;
    const int bot=m.addCompanion();
    auto& casualty=m.s.players[1];
    casualty.pos=m.map.spawn+Vec2{-5,2};
    casualty.hp=0;casualty.action=Action::Down;
    m.s.players[bot].pos=m.map.spawn+Vec2{0,2};
    const auto goal=m.add(92,{6,0}).pos;
    m.call(1,goal);
    m.clear();
    m.call(0,goal);
    m.marked(92,1);
    // The caller stays outside revive range. The companion must leave
    // the attack line, cross to the casualty and complete a real rescue.
    for(int i=1;i<focusTicks && casualty.hp<=0;++i)m.sim.step({});
    CHECK(casualty.hp>0 && casualty.action!=Action::Down);
    CHECK(m.s.focusOrder.target==92 && m.s.focusOrder.owner==1);
}
}

int main() {
    sightlines();
    handover();
    dedicated();
    expiry();
    limitPulses();
    waveAndRoad(true);
    waveAndRoad(false);
    CHECK(response(false)<0);
    CHECK(response(true)>0);
    CHECK(response(true,false)>0);
    rescue();
    std::puts("Squad focus commands passed");
}
