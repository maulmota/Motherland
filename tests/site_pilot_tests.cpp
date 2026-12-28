#include "pilot.hpp"
#include <array>
#include <cassert>
#include <cmath>

namespace {
using namespace ml;
constexpr Party crew{Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Rook};

void routes() {
    Map map{};
    map.tiles.fill(Tile::Asphalt);
    State s{};
    s.phase=RunPhase::Travel;
    for(int road=0;road<RoomCount-1;++road) {
        s.room=road+1;
        const auto bit=std::uint8_t(1u<<road);
        const Vec2 start{16.5f+road*16.f,20.5f};
        map.rooms[s.room]={start+Vec2{30,0},11};
        map.sites[road]={start+Vec2{0,20},6};
        for(int slot=0;slot<MaxPlayers;++slot) {
            auto& p=s.players[slot];
            p.active=true;
            p.diver=crew[slot];
            p.pos=start;
            assert(autopilot(s,map,slot).move.x>.99f);
            for(std::uint8_t mask=0;mask<16;++mask) {
                const Input in=autopilot(s,map,slot,mask);
                assert(in.dash && ((mask&bit) ? in.move.z : in.move.x)>.99f);
            }
        }
        // The earlier sites are taken. This one still needs a continuous
        // hold even when a different seat is the host's current operator.
        for(auto& p:s.players)p.pos=map.sites[road].center+Vec2{0,-1.25f};
        s.tick=0;
        assert(!autopilot(s,map,0).interact);
        for(int tick=0;tick<terminalHoldTicks(s);++tick) {
            s.tick=tick;
            s.grid.hold=std::uint8_t(tick);
            s.grid.operatorSlot=tick ? 3 : 0;
            for(int slot=0;slot<MaxPlayers;++slot) {
                const Input in=autopilot(s,map,slot,15);
                assert(in.interact && !in.dash && lengthSq(in.move)==0);
            }
        }
        s.grid.hold=s.grid.operatorSlot=0;
        s.grid.taken|=bit;
        for(int slot=0;slot<MaxPlayers;++slot) {
            const Input exit=autopilot(s,map,slot,15);
            assert(exit.move.x>.8f && exit.move.z<-.4f);
        }
    }
}

void terminal() {
    Map map{};
    map.tiles.fill(Tile::Asphalt);
    map.sites[0]={{24.5f,24.5f},6};
    map.rooms[1]={{48.5f,24.5f},11};
    State s{};
    s.phase=RunPhase::Travel;
    s.room=1;
    auto& p=s.players[0];
    p.active=true;
    const auto next=[&]{return autopilot(s,map,0,1);};
    p.pos={21.5f,24.5f};
    assert(!next().interact && next().move.x>.99f);
    // An offset of (145.49,144.49)/128 lies outside reach. The guest
    // sees a rounded position just inside and should still move closer.
    p.pos=map.sites[0].center-Vec2{145.f/128,144.f/128};
    const Input edge=next();
    assert(!edge.interact && edge.move.x>0 && edge.move.z>0 && !edge.dash);
    p.pos={22.5f,24.5f};
    // A visible main-road marker behind us should not attract either leg.
    map.roads[0].push_back({10.5f,24.5f});
    map.tiles[24*MapSize+23]=Tile::Block;
    const Input blocked=next();
    assert(!blocked.interact && std::abs(blocked.move.z)>.1f);
    s.grid.taken=1;
    assert(std::abs(next().move.z)>.1f);
    s.grid.taken=0;
    map.tiles[24*MapSize+23]=Tile::Asphalt;
    assert(!next().interact && next().move.x>0);
    p.pos={23.25f,24.5f};
    p.action=Action::Dash;
    assert(!next().interact && lengthSq(next().move)==0);
    p.action=Action::Run;
    p.vel={terminalSpeed+.01f,0};
    assert(!next().interact && lengthSq(next().move)==0);
    p.vel={terminalSpeed,0};
    assert(next().interact && lengthSq(next().move)==0);
    p.vel={};
    p.action=Action::Idle;
    // A press spent on a nearer cache cannot continue as a terminal hold.
    s.pickupCount=1;
    s.pickups[0]={1,PickupKind::Cache,{22.5f,24.5f}};
    assert(!next().interact && next().move.x>0);
    p.pos={23.75f,24.5f};
    p.vel={7,0};
    assert(!next().interact && lengthSq(next().move)==0);
    p.vel={};
    assert(next().interact);
    auto& ally=s.players[1];
    ally.active=true;
    ally.action=Action::Down;
    ally.pos=p.pos;
    assert(!next().interact);
    ally.action=Action::Idle;
    assert(next().interact);
    p.hp=0;
    assert(!next().interact);
}

void raid() {
    Map map{};
    map.tiles.fill(Tile::Asphalt);
    map.sites[3]={{24.5f,24.5f},6};
    map.rooms[4]={{48.5f,24.5f},11};
    State s{};
    s.room=4;
    s.grid.raid=true;
    auto& p=s.players[0];
    p.active=true;
    p.pos={32.5f,24.5f};
    // A direct pilot follows a teammate's raid even before enemies appear.
    for(auto diver:crew) {
        p.diver=diver;
        assert(autopilot(s,map,0).move.x<-.99f);
    }
    // At Sable's preferred range only the arena leash affects the X axis.
    p.diver=Diver::Sable;
    p.reach=diverReach(p.diver);
    p.pos={30.5f,24.5f};
    s.enemyCount=s.remaining=1;
    auto& e=s.enemies[0];
    e.hp=35;
    e.radius=.4f;
    e.pos=map.sites[3].center;
    const Input fight=autopilot(s,map,0);
    assert(fight.attack && fight.move.x<-.6f);
    s.grid.raid=false;
    assert(autopilot(s,map,0,15).move.x>.6f);
}

using Commands=std::array<Input,MaxPlayers>;

Map yard() {
    Map map{};
    map.tiles.fill(Tile::Asphalt);
    for(int i=0;i<RoomCount;++i)map.rooms[i]={{20.5f+i*18,20.5f},9};
    map.spawn=map.rooms[0].center;
    map.sites[0]={{20.5f,49.5f},6};
    return map;
}

void startRoad(State& s) {
    s.phase=RunPhase::Travel;
    s.room=1;
    s.wave=s.enemyCount=s.hazardCount=s.remaining=s.reinforcements=s.eventCount=0;
    s.call={};
}

void operate() {
    const auto map=yard();
    for(int seats:{1,2})for(int hands=1;hands<=seats;++hands) {
        Sim sim(map,Diver::Sable);
        sim.setRoster(std::uint8_t((1u<<seats)-1),0,Party{Diver::Sable,Diver::Sable});
        auto& s=sim.state;
        startRoad(s);
        // Identical approaches make both operators register on the same tick.
        for(int seat=0;seat<hands;++seat)s.players[seat].pos=map.sites[0].center-Vec2{5,0};
        const int rate=hands>1 ? 3 : 1;
        const int duration=seats==2 && hands==1 ? 90 : 30;
        int presses=0;
        bool braking=false;
        for(int tick=0;tick<240 && !s.grid.raid;++tick) {
            Commands in{};
            for(int seat=0;seat<hands;++seat)in[seat]=autopilot(s,map,seat,1);
            if(in[0].interact) {
                ++presses;
                assert(braking && lengthSq(in[0].move)==0);
                assert(interactionTarget(s,map,0)==Interaction::Terminal);
            } else if(lengthSq(in[0].move)==0 && length(s.players[0].vel)>terminalSpeed) {
                braking=true;
            }
            sim.step(in);
            if(!s.grid.raid)assert(s.grid.hold==rate*presses);
        }
        assert(s.grid.raid && !s.grid.hold && presses==duration);
    }

    // A stale movement command spends an already registered press.
    // Brake and release before starting a fresh uninterrupted hold.
    Sim sim(map,Diver::Sable);
    auto& s=sim.state;
    startRoad(s);
    s.players[0].pos=map.sites[0].center;
    Commands in{};
    in[0]=autopilot(s,map,0,1);
    sim.step(in);
    assert(s.grid.hold==1);
    in[0].move={1,0};
    sim.step(in);
    assert(!s.grid.hold && length(s.players[0].vel)>terminalSpeed);
    in[0]=autopilot(s,map,0,1);
    assert(!in[0].interact && lengthSq(in[0].move)==0);
    sim.step(in);
    for(int tick=0;tick<raidHoldTicks;++tick) {
        in[0]=autopilot(s,map,0,1);
        sim.step(in);
    }
    assert(s.grid.raid);
}

void lateArrival() {
    // Sable waits in the next room. Rook reaches the panel on foot
    // with less than a full solo operator's hold left on the countdown.
    const auto map=yard();
    for(bool cancel:{false,true}) {
        Sim sim(map,Diver::Sable);
        sim.setRoster(3,0,Party{Diver::Sable,Diver::Rook});
        auto& s=sim.state;
        startRoad(s);
        s.players[0].pos=map.rooms[1].center;
        s.players[1].pos=map.spawn;
        s.players[1].dashCd=10;
        bool expired=false;
        for(int tick=0;tick<rallyDuration+crewHoldTicks && s.phase==RunPhase::Travel;++tick) {
            Commands in{};
            in[0]=autopilot(s,map,0);
            in[1]=autopilot(s,map,1,1);
            if(s.grid.rallyTicks==1 && s.grid.hold) {
                expired=true;
                if(cancel)in[1].interact=false;
            }
            sim.step(in);
            if(!tick)assert(s.grid.rallyTicks==rallyDuration);
            if(cancel && expired)assert(s.phase==RunPhase::Combat);
        }
        assert(expired && !s.grid.rallyTicks && s.phase==RunPhase::Combat);
        assert(s.grid.raid==!cancel);
    }
}

using Delay=std::array<int,MaxPlayers>;
// Exercise every requested road up to the boss. A raid starts in Travel,
// fights in the same numbered sector and returns to the original route.
void playRoute(const Map& map,Party picks,int count,std::array<std::uint8_t,MaxPlayers> masks,
               Delay delay,Difficulty difficulty) {
    Sim sim(map,picks[0],false,1,map.seed,0,difficulty);
    if(count>1)sim.setRoster(std::uint8_t((1u<<count)-1),0,picks);
    const auto& s=sim.state;
    unsigned started=0,requested=0;
    for(int i=0;i<count;++i)requested|=masks[i];
    std::array<Commands,16> queue{};
    for(int tick=0;tick<60*240;++tick) {
        if(s.room==RoomCount-1 && s.phase==RunPhase::Combat && !s.grid.raid)break;
        // Sample delayed controls at 20 Hz and replay the previous sample.
        Commands applied{};
        for(int slot=0;slot<count;++slot) {
            const int lag=delay[slot];
            assert(lag>=0 && lag<16);
            queue[tick%16][slot]=lag && tick%3 ? queue[(tick+15)%16][slot]
                                               : autopilot(s,map,slot,masks[slot]);
            applied[slot]=queue[(tick+16-lag)%16][slot];
        }
        const int room=s.room,hold=s.grid.hold;
        const bool wasRaid=s.grid.raid;
        sim.step(applied);
        if(!wasRaid && s.grid.raid) {
            assert(s.phase==RunPhase::Combat && s.waveTotal==1 && s.room==room && room>0);
            const auto bit=1u<<(room-1);
            int operators=0;
            for(int seat=0;seat<count;++seat)if(masks[seat]&bit)++operators;
            const int left=terminalHoldTicks(s)-hold;
            assert(operators>0 && left>0 && left<=(operators>1 ? 3 : 1));
            assert(!(started & bit));
            started|=bit;
        } else if(wasRaid && !s.grid.raid) {
            assert(s.phase==RunPhase::Travel && s.room==room && s.grid.taken==started);
        }
    }
    assert(s.room==RoomCount-1 && s.phase==RunPhase::Combat && !s.grid.raid);
    assert(started==requested && s.grid.taken==started);
}

void playRoutes() {
    const auto map=generateMap(24017);
    playRoute(map,{Diver::Vesper},1,{5},{},Difficulty::Story);
    playRoute(map,{Diver::Rook},1,{10},{},Difficulty::Story);
    playRoute(map,{Diver::Sable},1,{15},{},Difficulty::Story);
    playRoute(map,crew,4,{15,15,15,15},{15,15,15,15},Difficulty::Story);

    // A direct pilot reaches the gate while the other diver works alone.
    // Exchange the fastest and slowest diver, with and without input lag.
    constexpr Party split{Diver::Sable,Diver::Rook};
    const auto fork=generateMap(1);
    playRoute(fork,{Diver::Vesper,Diver::Rook},2,{15,15},{},Difficulty::Standard);
    playRoute(fork,split,2,{0,0},{0,15},Difficulty::Standard);
    for(auto lag:{Delay{},Delay{0,15},Delay{15,15}}) {
        playRoute(fork,split,2,{0,15},lag,Difficulty::Standard);
        playRoute(fork,split,2,{15,0},lag,Difficulty::Standard);
    }
}
} // namespace

int main() {
    routes();
    terminal();
    raid();
    operate();
    lateArrival();
    playRoutes();
}
