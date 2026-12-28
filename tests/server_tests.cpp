#include "dedicated.hpp"
#include <cassert>
#include <iostream>
#include <thread>

using namespace ml;
using namespace std::chrono_literals;

int main(){
    using Status=DedicatedRun::Status;
    using Clock=DedicatedRun::Clock;
    const auto map=generateMap(24017);
    const auto begin=Clock::now();
    Net host,first,second;
    assert(!host.host(0,{},true,true,0));
    assert(!host.host(0,{},true,true,5));
    assert(!host.host(0,{},true,false,2));
    assert(host.host(0,{},true,true,2) && host.startParty()==2);
    DedicatedRun run(host,map,begin);
    assert(host.dedicated() && host.slot()==-1 && host.roster()==0);
    assert(!run.state().players[0].active && run.state().tick==0);
    int loops=0;
    auto clock=begin;
    auto step=[&](){
        ++loops;
        host.poll();
        assert(run.tick(clock+loops*16ms)==Status::Running);
        first.poll();second.poll();
    };
    auto pump=[&](auto condition){
        auto end=Clock::now()+4s;
        while(!condition()){
            assert(Clock::now()<end);
            step();
            std::this_thread::sleep_for(1ms);
        }
    };
    auto join=[&](Net& guest,int seat,Diver request,Diver expected){
        assert(guest.join("127.0.0.1",host.port(),host.key(),request));
        State incoming{};
        pump([&]{return guest.receive(incoming);});
        assert(guest.dedicated() && guest.startParty()==2 && guest.slot()==seat && incoming.players[seat].active);
        assert(incoming.seed==24017);
        assert(host.party()[seat]==expected && run.state().players[seat].diver==expected);
        assert(incoming.players[seat].diver==expected && incoming.players[seat].maxHp==diverHp(expected));
    };
    join(first,0,Diver::Sable,Diver::Sable);
    clock+=16min;
    step();
    assert(!run.started() && !run.state().tick); // Occupied lobbies stay open.
    const auto seen=first.stats().snapshotsReceived;
    pump([&]{return first.stats().snapshotsReceived>seen;});
    State pulse{};
    assert(first.receive(pulse) && !pulse.tick && !pulse.eventCount);
    Input move;move.move={1,0};
    first.submit(move);
    pump([&]{return host.stats().commandsReceived>0;});
    assert(!run.started() && !run.state().tick);
    first.submit({});
    pump([&]{return host.stats().commandsReceived>1;});
    join(second,1,Diver::Rook,Diver::Rook);
    assert(!run.started() && !run.state().tick);
    Input switchOnly;switchOnly.element=2;
    second.submit(switchOnly);
    pump([&]{return host.stats().commandsReceived>2;});
    assert(!run.started());
    second.submit(move);
    pump([&]{return run.started();});
    assert(run.peakParty()==2 && run.state().tick>0);
    const auto tick=run.state().tick;
    first.close();
    pump([&]{return host.roster()==2;});
    step();
    assert(!run.state().players[0].active && run.state().players[1].active && run.state().tick>tick);
    second.close();
    pump([&]{return host.roster()==0;});
    const auto frozen=run.state().tick;
    for(int i=0;i<8;++i)step();
    assert(!run.state().players[0].active && !run.state().players[1].active && run.state().tick==frozen);
    join(first,0,Diver::Rook,Diver::Sable);
    step();
    assert(run.state().tick>frozen && run.state().players[0].active && !run.state().players[1].active);
    first.close();
    pump([&]{return host.roster()==0;});
    assert(run.tick(clock+loops*16ms+66s)==Status::Abandoned);
    Net waiting;
    assert(waiting.host(0,{},true,true));
    DedicatedRun empty(waiting,map,begin);
    assert(empty.tick(begin+15min)==Status::LobbyExpired);
    assert(!waiting.awaitingResume() && !host.awaitingResume());
    std::cout<<"Dedicated host, initial threshold, guest start, empty freeze and return passed.\n";
}
