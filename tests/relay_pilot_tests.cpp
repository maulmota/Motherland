#include "pilot.hpp"
#include <array>
#include <cassert>

namespace {
using namespace ml;
using Commands=std::array<Input,MaxPlayers>;

Party makeParty(int seats,int kit) {
    Party squad{};
    for(int i=0;i<seats;++i)squad[i]=Diver((kit/2+i)%3);
    return squad;
}
void roster(Sim& sim,Party squad,int seats,int kit) {
    PartyKits kits{};
    for(int i=0;i<seats;++i)kits|=seatKits(i,(kit&1)!=0,0);
    sim.setRoster(std::uint8_t((1u<<seats)-1),0,squad,kits);
}

void beamPlan(State s,const Map& map) {
    auto& guardian=s.enemies[0];
    auto& p=s.players[0];
    const auto play=[&](int slot=0){return autopilot(s,map,slot);};
    assert(beamCircuit(s) && blackoutLive(s));
    guardian.hp=guardian.maxHp*.71f;
    p.pos=guardian.pos-Vec2{3,0};
    s.players[3]=p;
    // Both seats arrive together at a right angle to the first shot.
    // One rounds the body, the other steps back to yield the lock.
    auto in=play();
    assert(!in.attack && !in.cast && !in.ultimate && std::abs(in.move.z)>.5f);
    assert(play(3).move.x<-.5f && !play(3).attack);

    p.pos=guardian.pos-Vec2{0,2.5f};
    assert(play().attack && play(3).attack);
    guardian.stage=1;
    guardian.hp=guardian.maxHp*.64f;
    auto& beam=s.hazards[0];
    s.hazardCount=1;
    beam.kind=HazardKind::Beam;
    beam.element=Element::Arc;
    beam.pos=guardian.pos;
    beam.to=guardian.pos-Vec2{0,12};
    beam.duration=1;
    beam.radius=relayBeamRadius;
    beam.relayShot=true;
    beam.phase=.1f;
    assert(relayThreatened(s,map,0));
    in=play();
    assert(!in.attack && !in.dash && std::abs(in.move.x)>.95f);
    assert(!play(3).attack);
    beam.phase=.85f;
    assert(play().dash && std::abs(play().move.x)>.95f);
    s.hazardCount=0;
    s.grid.relays=1;
    // The guardian survived. The next shot must use the opposite side.
    s.players[3].active=false;
    guardian.hp=guardian.maxHp*.37f;
    assert(!play().attack && std::abs(play().move.x)>.5f);
    p.hp=.3f*p.maxHp;
    assert(play().attack);
    p.hp=p.maxHp;
    s.players[3]=p;
    s.players[3].hp=0;
    s.players[3].action=Action::Down;
    assert(play().interact && lengthSq(play().move)==0);
    s.players[3].active=false;
    guardian.stage=2;
    guardian.hp=guardian.maxHp*.05f;
    assert(play().attack);
}

void assignments() {
    Map map{};
    map.tiles.fill(Tile::Asphalt);
    const Vec2 center{55.5f,55.5f};
    map.rooms[RoomCount-2]={{30.5f,55.5f},10};
    map.rooms.back()={center,14};
    const auto top=relayPoint(map,0), bottom=relayPoint(map,1);
    State s{};
    s.tick=1;
    s.depth=4;
    s.room=RoomCount-1;
    s.enemyCount=s.remaining=1;
    auto& e=s.enemies[0];
    e.kind=EnemyKind::Boss;
    e.hp=e.maxHp=1000;
    e.pos=center;
    e.radius=1.72f;
    auto& p=s.players[0];
    p.active=true;
    p.pos=top;
    const auto play=[&](int slot=0){return autopilot(s,map,slot);};
    // This seat requested the direct road. The whole party participates
    // only after a teammate actually takes the contract.
    assert(play().attack);
    s.grid.taken=8;
    s.depth=3;
    assert(play().attack);
    s.depth=8;
    s.grid.raid=true;
    assert(play().attack);
    s.grid.raid=false;
    s.grid.relays=3;
    assert(play().attack);
    s.grid.relays=0;
    beamPlan(s,map);
    s.depth=16;
    beamPlan(s,map);
    s.depth=12;
    for(auto diver:{Diver::Vesper,Diver::Rook,Diver::Sable}) {
        p.diver=diver;
        const Input cut=play();
        assert(cut.dash && cut.move.z>.99f && !cut.attack && !cut.cast);
        p.dashCd=.5f;
        p.pos=top-Vec2{6,0};
        assert(!play().dash && play().move.x>.95f);
        p.dashCd=0;
        p.pos=top;
    }
    p.diver=Diver::Vesper;
    s.grid.relays=1;
    assert(!play().dash && std::abs(play().move.x)>.4f);
    p.pos=bottom-Vec2{3,0};
    assert(play().dash && play().move.x>.99f);
    map.tiles[int(bottom.z)*MapSize+54]=Tile::Block;
    assert(!play().dash && std::abs(play().move.z)>.1f);
    map.tiles.fill(Tile::Asphalt);
    // A late beam across the approach requires a separate evasive dash.
    p.pos=bottom-Vec2{7,0};
    auto& beam=s.hazards[0];
    s.hazardCount=1;
    beam.kind=HazardKind::Beam;
    beam.pos=p.pos-Vec2{2,0};
    beam.to=p.pos+Vec2{2,0};
    beam.radius=.6f;
    beam.phase=.9f;
    assert(play().dash && std::abs(play().move.z)>.99f);
    s.hazardCount=0;
    // Identical starts and sparse slots must split the two sides.
    s.grid.relays=0;
    p.pos=center-Vec2{7,0};
    s.players[3]=p;
    assert(play().move.z<-.3f && play(3).move.z>.3f);
    s.players[1]=p;
    s.players[1].action=Action::Down;
    s.players[1].hp=0;
    s.players[1].pos=p.pos-Vec2{1,0};
    s.players[2]=p;
    assert(play().interact && lengthSq(play().move)==0);
    assert(play(2).move.z<-.3f && play(3).move.z>.3f);
    // Surviving guards cannot operate a dead guardian's shield.
    e.hp=0;
    s.enemyCount=2;
    auto& guard=s.enemies[1];
    guard.hp=25;
    guard.pos=p.pos+Vec2{2,0};
    assert(play(2).attack && !play(2).dash);
}

struct Fight {
    int first{},both{},dash{},blocked{},out{},sever{},blackout{};
    bool won{};
};

Fight duel(const Map& map,unsigned depth,Difficulty tier,int kit,int seats,int lag) {
    const auto squad=makeParty(seats,kit);
    Sim sim(map,squad[0],kit&1,depth,map.seed,0,tier);
    roster(sim,squad,seats,kit);
    auto& s=sim.state;
    s.phase=RunPhase::Travel;
    s.room=RoomCount-1;
    s.wave=s.remaining=s.enemyCount=s.hazardCount=s.pickupCount=s.reinforcements=0;
    s.call={};
    s.grid.taken=8;
    const Vec2 home=map.rooms.back().center;
    const Vec2 right=normalized(relayPoint(map,1)-home);
    for(int i=0;i<seats;++i) {
        auto& p=s.players[i];
        p.pos=home+Vec2{-right.z,right.x}*8.8f+right*(i-(seats-1)*.5f);
        p.dashCd=i%2 ? 1.3f : 0.f;
    }
    sim.step({});
    assert(blackoutLive(s) && !s.grid.relays);
    // Exercise local controls at 60 Hz and a delayed 20 Hz guest.
    std::array<Commands,16> queue{};
    Fight f{};
    const bool beam=beamCircuit(s);
    const int limit=beam ? 5400 : 600;
    for(int t=0;t<limit && s.phase==RunPhase::Combat && (beam || s.grid.relays!=3);++t) {
        Commands now{};
        for(int i=0;i<seats;++i) {
            queue[t%16][i]=lag && t%3 ? queue[(t+15)%16][i] : autopilot(s,map,i,8);
            now[i]=queue[(t+16-lag)%16][i];
        }
        const int before=s.grid.relays;
        const int marked=int(relayThreatened(s,map,0)) | (int(relayThreatened(s,map,1))<<1);
        sim.step(now);
        if(beam)assert(((before^s.grid.relays)&~marked)==0);
        for(int i=0;i<seats;++i)f.out+=!map.walkable(s.players[i].pos);
        if(s.grid.relays && !f.first)f.first=t+1;
        if(s.grid.relays==3 && !f.both)f.both=t+1;
        for(int j=0;j<s.eventCount;++j) {
            const auto& e=s.events[j];
            if(e.kind==EventKind::Trigger) {
                f.sever+=e.value==int(Reaction::Sever);
                f.blackout+=e.value==int(Reaction::Blackout);
            }
            if(e.kind==EventKind::Dash) {
                ++f.dash;
                f.blocked+=dist(e.from,e.to)<e.value-.05f;
            }
        }
    }
    f.won=s.phase==RunPhase::Victory;
    if(beam)assert(f.won || s.phase==RunPhase::Defeat);
    return f;
}

// This run starts fresh. Normal travel, raid, upgrade and next-district
// decisions supply the entire party and both cuts without fixture writes.
void campaign() {
    Map map=generateMap(24017);
    Sim sim(map,Diver::Vesper,false,1,map.seed);
    sim.setRoster(3,0,{Diver::Vesper,Diver::Rook});
    const auto& s=sim.state;
    for(unsigned depth=1;depth<=4;++depth) {
        int live=0,cut=0;
        while(s.tick<54000 && s.phase!=RunPhase::Victory && s.phase!=RunPhase::Defeat) {
            Commands in{};
            for(int i=0;i<2;++i)in[i]=autopilot(s,map,i,15);
            if(blackoutLive(s))++live;
            sim.step(in);
            if(!cut && s.grid.relays==3)cut=live;
        }
        assert(s.depth==depth && s.phase==RunPhase::Victory && s.grid.taken==15);
        if(depth<4) {
            assert(!live && !s.grid.relays && !blackoutWon(s));
            const bool advanced=sim.nextDistrict(map);
            assert(advanced);
        } else assert(blackoutWon(s) && cut>0 && cut<360);
    }
}

void pilots() {
    // Each held sample applies 15 ticks late. These two Cataclysm
    // openings put the cross-arena run through a slam and a beam fan.
    const auto slam=duel(generateMap(5),12,Difficulty::Cataclysm,4,1,15);
    const auto fan=duel(generateMap(11),12,Difficulty::Cataclysm,0,1,15);
    assert(slam.both && fan.both);

    const Map map=generateMap(11);
    for(int k=0;k<6;++k)for(int seats=1;seats<=4;++seats)
        for(int t=0;t<4;++t)for(int lag:{0,15}) {
            const auto f=duel(map,4,Difficulty(t),k,seats,lag);
            assert(f.first>0 && f.both>=f.first && f.both<360);
            assert(f.dash>=2 && !f.blocked && !f.out);
            assert(f.sever==1 && f.blackout==1);
        }
    // Story keeps the dash even on its second circuit.
    const auto story=duel(map,8,Difficulty::Story,0,1,0);
    assert(story.both && story.both<360 && story.dash>=2);

    // The bonus is optional. Across six weapons and three difficulties,
    // require repeatable successes in both solo and crew play. A miss
    // must still let the fight resolve.
    for(int seats=1;seats<=4;++seats) {
        int wins=0;
        for(int k=0;k<6;++k)for(int t=1;t<4;++t) {
            const auto f=duel(map,8,Difficulty(t),k,seats,0);
            assert(f.sever==int(f.first>0) && f.blackout==int(f.both>0));
            wins+=f.won && f.both;
        }
        assert(wins>=5);
    }
}

} // namespace

int main() {
    assignments();
    pilots();
    campaign();
}
