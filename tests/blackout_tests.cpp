#include "expedition.hpp"
#include "game.hpp"
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

namespace {
using namespace ml;
using Commands=std::array<Input,MaxPlayers>;
Map range() {
    Map m{};
    m.seed=24020;
    m.tiles.fill(Tile::Asphalt);
    for(int i=0;i<RoomCount;++i)m.rooms[i]={{18.f+18*i,41.f},10.f};
    m.spawn=m.rooms[0].center;
    return m;
}

struct Trial {
    Map m=range();
    Sim sim;
    State& s=sim.state;
    unsigned severs{},blackouts{};
    Trial(int seats=1,Diver d=Diver::Vesper,bool alt=false):sim(m,d,alt){
        sim.setRoster(std::uint8_t((1u<<seats)-1u));
        s.room=RoomCount-1;s.wave=s.waveTotal=1;
        s.depth=4;s.grid.taken=8;
        s.remaining=s.enemyCount=1;
        s.reinforcements=s.hazardCount=s.eventCount=0;
        auto& e=s.enemies[0];e={};
        e.id=11571;e.hp=e.maxHp=5200;
        e.kind=EnemyKind::Boss;e.radius=1.45f;
        e.pos=m.rooms.back().center;e.duration=100.f;
        for(int i=0;i<seats;++i){
            auto& p=s.players[i];
            p.pos=relayPoint(m,i&1)-Vec2{2.4f,0};
            p.invuln=0;p.yaw=0;p.boons=0;
            p.ultimate=i&1?94.f:0;
        }
    }
    void step(Commands commands={}){
        sim.step(commands);
        for(int j=0;j<s.eventCount;++j){
            const auto& e=s.events[j];
            if(e.kind!=EventKind::Trigger)continue;
            if(e.value!=float(Reaction::Sever) && e.value!=float(Reaction::Blackout))continue;
            assert(e.id>=1 && e.id<=2 && e.from==relayPoint(m,int(e.id)-1));
            assert(e.slot>=0 && e.slot<MaxPlayers && s.grid.relays&(1u<<(e.id-1)));
            severs+=e.value==float(Reaction::Sever);
            blackouts+=e.value==float(Reaction::Blackout);
        }
    }
    void dash(unsigned seats) {
        Commands active{};
        for(int i=0;i<MaxPlayers;++i)if(seats&(1u<<i)){
            active[i].dash=true;active[i].move={1,0};
        }
        step(active);
        for(int i=0;i<17;++i)step();
    }
    void win() {
        s.enemies[0].hp=0;s.enemies[0].action=EnemyAction::Dead;
        s.remaining=0;
        for(int k=0;k<45;++k)step();
        assert(s.phase==RunPhase::Victory);
    }
};

void geometry(){
    for(unsigned i=1;i<=1024;++i){
        const auto m=generateMap(districtSeed(i,4));
        const auto a=relayPoint(m,0),b=relayPoint(m,1);
        assert(dist(a,b)>diverDashDistance(Diver::Sable)+2.f*relayRadius);
        assert(m.clearSegment(a,b,.52f));
        for(const auto p:{a,b})assert(m.walkable(p,relayRadius+.5f));
    }
}
void conditions(){
    assert(blackoutReward(4)==64 && !blackoutReward(5) && blackoutReward(4,Difficulty::Cataclysm)==112);
    for(unsigned depth: {1u,3u,4u,5u,8u,12u,16u,20u,31u,1000000u})
    for(auto tier:{Difficulty::Story,Difficulty::Standard,Difficulty::Onslaught,Difficulty::Cataclysm}){
        for(unsigned mask:{0u,1u,7u,8u,15u}){
            Trial t;
            t.s.depth=depth;t.s.difficulty=tier;t.s.grid.taken=std::uint8_t(mask);
            const bool live=!(depth%4u) && (mask&8u);
            const bool beams=tier!=Difficulty::Story && !(depth%8u);
            assert(beamCircuit(t.s)==beams);
            assert(blackoutLive(t.s)==live);
            t.dash(1);
            assert(t.severs==unsigned(live && !beams) && !t.blackouts);
        }
    }
    Trial raid;
    raid.s.grid.taken=7;raid.s.grid.raid=true;raid.dash(1);
    assert(!raid.severs && !raid.s.grid.relays);
    Trial walk;
    Commands ordinary{};ordinary[0].move={1,0};
    for(int k=0;k<48;++k)walk.step(ordinary);
    assert(!walk.severs && walk.s.players[0].pos.x>relayPoint(walk.m,0).x);
    walk.win();
    assert(!blackoutWon(walk.s) && walk.s.players[0].renown==64);
}
void crew(){
    Trial t(4);
    t.dash(15); // two seats try each relay on the same tick
    assert(t.severs==1 && t.blackouts==1 && t.s.grid.relays==3);
    assert(guardianDamageScale(t.s)==1.f);
    for(int i=0;i<4;++i)assert(t.s.players[i].ultimate==(i&1?100.f:25.f));
    t.sim.setRoster(7);t.sim.setRoster(15,8);
    assert(t.s.grid.relays==3 && guardianDamageScale(t.s)==1.f);
    t.s.players[1].renown=std::numeric_limits<unsigned>::max()-2;
    t.s.players[2].risk=1;
    t.s.players[3].action=Action::Down;t.s.players[3].hp=0;
    t.win();
    assert(blackoutWon(t.s) && t.s.players[0].renown==128);
    assert(t.s.players[1].renown==std::numeric_limits<unsigned>::max());
    assert(t.s.players[2].renown==160 && t.s.players[3].renown==128);
    assert(t.sim.nextDistrict(t.m));
    assert(!t.s.grid.relays && !blackoutContract(t.s) && t.s.players[0].renown==128);
}
void solos(){
    for(int hero=0;hero<3;++hero)for(bool alt:{false,true}){
        Trial t(1,Diver(hero),alt);
        auto& p=t.s.players[0];
        assert(guardianDamageScale(t.s)==.5f);
        t.dash(1);
        assert(t.severs==1 && t.blackouts==0 && t.s.grid.relays==1 && p.dashCd<.52f);
        assert(guardianDamageScale(t.s)==.75f);
        for(int n:{0,1}){
            p.dashCd=0;
            p.pos=relayPoint(t.m,n);
            t.dash(1);
        }
        assert(t.severs==1 && t.blackouts==1 && t.s.grid.relays==3);
    }
    Trial late;
    late.s.remaining=0;late.s.enemies[0].hp=0;late.s.enemies[0].action=EnemyAction::Dead;
    late.dash(1);
    assert(!late.severs);
    Trial lost;
    lost.s.grid.relays=3;
    lost.s.players[0].hp=0;lost.s.players[0].action=Action::Down;
    lost.step();
    assert(lost.s.phase==RunPhase::Defeat && !blackoutWon(lost.s) && !lost.s.players[0].renown);
}

void aim(Trial& t,int relay,int slot=0){
    auto& s=t.s;
    const auto& boss=s.enemies[0];
    s.players[slot].pos=boss.pos+(relayPoint(t.m,relay)-boss.pos)*.7f;
}
void enterBeam(Trial& t,int stage=1){
    t.s.depth=8;
    auto& boss=t.s.enemies[0];
    boss.stage=stage-1;
    boss.hp=boss.maxHp*(stage==1?.60f:.25f);
    aim(t,0);
}
void beamGeometry(){
    Trial t;
    t.s.depth=0;
    assert(!beamCircuit(t.s));
    t.s.depth=8;
    t.s.room=0;
    assert(beamCircuit(t.s) && !blackoutLive(t.s));
    t.s.room=RoomCount-1;
    auto& h=t.s.hazards[0];
    const auto r=relayPoint(t.m,0);
    t.s.hazardCount=1;
    h={9101,HazardKind::Beam,Element::Arc,r-Vec2{4,1.01f},r+Vec2{4,-1.01f},{},relayBeamRadius,.5f,1.f,true};
    assert(!isRelayBeam(h) && !relayThreatened(t.s,t.m,0));
    h.relayShot=true;
    assert(relayThreatened(t.s,t.m,0) && !relayThreatened(t.s,t.m,1));
    assert(!relayThreatened(t.s,t.m,-1) && !relayThreatened(t.s,t.m,2));
    h.pos.z=h.to.z=r.z-1.02f;
    assert(!relayThreatened(t.s,t.m,0));
    h.pos.z=h.to.z=r.z;
    h.hostile=false;assert(!relayThreatened(t.s,t.m,0));
    h.hostile=true;
    h.phase=1;assert(!relayThreatened(t.s,t.m,0));
    h.phase=.99f;
    t.s.grid.relays=1;assert(!relayThreatened(t.s,t.m,0));
    t.s.grid.relays=0;
    t.m.tiles[int(r.z)*MapSize+int(r.x)-2]=Tile::Block;
    assert(!relayThreatened(t.s,t.m,0));
    t.m.tiles[int(r.z)*MapSize+int(r.x)-2]=Tile::Asphalt;
    h.radius=.52f; // Drone
    assert(!isRelayBeam(h) && !relayThreatened(t.s,t.m,0));
    t.step();
    assert(!t.s.grid.relays);
    // Matching the drawing dimensions alone cannot grant a relay.
    h.radius=relayBeamRadius;h.phase=.99f;
    t.s.hazardCount=1;
    t.step();
    assert(!t.s.grid.relays && !t.severs && !t.blackouts);
}
void beamBreaks(){
    Trial t(1,Diver::Rook);
    enterBeam(t);
    auto& s=t.s;
    auto& boss=s.enemies[0];
    boss.hp=boss.maxHp*.25f; // Both thresholds in one burst.
    t.step();
    assert(boss.stage==1 && s.hazardCount==1 && relayThreatened(s,t.m,0));
    const Hazard beam=s.hazards[0];
    assert(beam.phase==0 && beam.duration==1 && !relayThreatened(s,t.m,1));
    s.remaining=s.enemyCount=1; // Isolate the two committed attacks.
    for(int tick=1;tick<=60;++tick){
        Commands walk{};
        if(tick<=24)walk[0].move={1,0};
        t.step(walk);
        if(tick<60){
            assert(!s.grid.relays && relayThreatened(s,t.m,0));
            assert(s.hazards[0].id==beam.id && s.hazards[0].to==beam.to);
        }
    }
    assert(t.severs==1 && s.grid.relays==1 && guardianDamageScale(s)==.75f);
    assert(s.players[0].hp==s.players[0].maxHp && !s.hazardCount);
    for(int tick=1;tick<150;++tick){
        t.step();
        assert(boss.stage==1 && boss.action==EnemyAction::Stagger && !s.hazardCount);
        assert(!guardianVulnerable(s,boss));
    }
    aim(t,1);
    t.step();
    assert(boss.stage==2 && relayThreatened(s,t.m,1) && !relayThreatened(s,t.m,0));
    s.remaining=s.enemyCount=1;
    s.players[0].pos=boss.pos+Vec2{5,0};
    for(int i=0;i<60;++i)t.step();
    assert(t.severs==1 && t.blackouts==1 && s.grid.relays==3);
    assert(guardianDamageScale(s)==1.f && s.players[0].ultimate==25);
    t.win();
    assert(blackoutWon(s) && s.players[0].renown==2*blackoutReward(8));
}
void beamTiming(){
    Trial wait;
    enterBeam(wait);
    auto& s=wait.s;
    // A live slam must finish first, then the new warning gets its full second.
    s.hazardCount=1;
    s.hazards[0]={992,HazardKind::Slam,Element::Arc,{50,50},{50,50},{},1,0,.25f,true};
    for(int i=0;i<15;++i){
        wait.step();
        assert(!relayThreatened(s,wait.m,0) && !s.grid.relays);
    }
    wait.step();
    assert(relayThreatened(s,wait.m,0) && s.hazards[0].phase==0);

    Trial retry;
    enterBeam(retry,2);
    auto& scene=retry.s;
    auto& boss=scene.enemies[0];
    scene.players[0].pos=boss.pos+Vec2{5,0};
    retry.step();
    assert(isRelayBeam(scene.hazards[0]) && !relayThreatened(scene,retry.m,0));
    scene.remaining=scene.enemyCount=1;
    aim(retry,0);
    for(int tick=1;tick<300;++tick){
        retry.step();
        if(tick==60) { // Isolate the retry clock from intervening ordinary attacks.
            boss.action=EnemyAction::Idle;boss.phase=0;boss.duration=100.f;
        }
        assert(!scene.grid.relays && !relayThreatened(scene,retry.m,0));
    }
    retry.step();
    assert(relayThreatened(scene,retry.m,0));
}
void beamCancellation(){
    Trial t(1,Diver::Sable);
    enterBeam(t);
    t.step();
    auto& s=t.s;
    auto& boss=s.enemies[0];
    assert(relayThreatened(s,t.m,0));
    boss.hp=1;
    s.players[0].pos=boss.pos-Vec2{5,0};
    Commands fire{};fire[0].attack=true;
    for(int k=0;k<59 && s.phase==RunPhase::Combat;++k)t.step(fire);
    assert(s.phase==RunPhase::Victory && !s.grid.relays && !s.hazardCount);
    assert(!blackoutWon(s) && s.players[0].renown==blackoutReward(8));
}
void beamCrew(){
    Trial t(2);
    enterBeam(t,2);
    auto& s=t.s;
    auto& boss=s.enemies[0];
    // The guest draws the shot through both relays from one end of the room.
    // Their departure must neither turn the warning nor duplicate the reward.
    boss.pos=relayPoint(t.m,0)-Vec2{0,2.f};
    s.players[0].pos=boss.pos+Vec2{6,0};
    s.players[1].pos=boss.pos+Vec2{0,3.f};
    t.step();
    assert(relayThreatened(s,t.m,0) && relayThreatened(s,t.m,1));
    const auto lane=s.hazards[0];
    t.sim.setRoster(1);
    for(int i=0;i<60;++i){
        assert(s.hazards[0].id==lane.id && s.hazards[0].pos==lane.pos && s.hazards[0].to==lane.to);
        t.step();
    }
    assert(t.severs==1 && t.blackouts==1 && s.players[0].ultimate==25);
    assert(!relayThreatened(s,t.m,0) && !relayThreatened(s,t.m,1));
    assert(boss.action==EnemyAction::Stagger && boss.duration==2.5f);
}
void deepRoster(){
    // Locate the two adjacent depths straddling the snapshot number
    // limit, then spend and restore the final seat on a wounded boss.
    const Map m=range();
    unsigned threshold=1;
    while(threshold<1001 && 1390.f*districtHealth(threshold,Difficulty::Cataclysm)*(1.12f+1.35f*3)<1'000'000.f)++threshold;
    assert(threshold>40 && threshold<1001);
    for(unsigned depth:{threshold-1,threshold,1001u}) {
        Sim sim(m,Diver::Rook,false,depth,m.seed,0,Difficulty::Cataclysm);
        sim.setRemoteRoster(15);
        auto& s=sim.state;
        s.phase=RunPhase::Travel;
        s.room=RoomCount-1;
        s.wave=s.remaining=s.enemyCount=s.hazardCount=s.pickupCount=s.reinforcements=0;
        for(int i=0;i<4;++i)s.players[i].pos=m.rooms.back().center+Vec2{6.f,float(i)};
        sim.step({});
        auto& boss=s.enemies[0];
        assert(s.enemyCount==1 && boss.kind==EnemyKind::Boss && boss.hp==boss.maxHp);
        assert((boss.maxHp==1'000'000.f)==(depth>=threshold));
        boss.hp*=.375f;
        for(unsigned mask:{3u,7u,15u,0u,1u,15u}){
            sim.setRemoteRoster(std::uint8_t(mask),std::uint8_t(mask));
            const float seats=float(std::max(0,std::popcount(mask)-1));
            const float scale=districtHealth(depth,s.difficulty)*(1.12f+1.35f*seats);
            assert(boss.maxHp==std::min(1'000'000.f,1390.f*scale));
            assert(std::abs(boss.hp/boss.maxHp-.375f)<1.e-6f);
        }
    }
}
float shot(int relays,bool opted){
    Trial t(1,Diver::Sable);
    t.s.grid.relays=std::uint8_t(relays);
    if(!opted)t.s.grid.taken=0;
    auto& boss=t.s.enemies[0];
    t.s.players[0].pos=boss.pos-Vec2{5,0};
    Commands fire{};fire[0].attack=true;
    t.step(fire);
    for(int i=0;i<35 && boss.hp==boss.maxHp;++i)t.step();
    return boss.maxHp-boss.hp;
}
}
int main(){
    geometry();conditions();crew();solos();
    beamGeometry();beamBreaks();beamTiming();beamCancellation();beamCrew();deepRoster();
    const float ordinary=shot(0,false);
    assert(ordinary>0 && std::abs(shot(0,true)-.5f*ordinary)<.01f);
    assert(std::abs(shot(1,true)-.75f*ordinary)<.01f);
    assert(std::abs(shot(3,true)-ordinary)<.01f);
    std::puts("Blackout dash and beam gates, warnings, retries, cancellation and payouts passed.");
}
