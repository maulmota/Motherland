#pragma once
#include "net.hpp"
#include <bit>
#include <chrono>

namespace ml {

// A single private run. No window, audio, profile, renderer or local diver.
// Network maintenance happens independently from the 60 Hz game clock.
class DedicatedRun {
public:
    using Clock=std::chrono::steady_clock;
    enum class Status { Running, Finished, LobbyExpired, Abandoned };

    DedicatedRun(Net& transport,const Map& map,Clock::time_point now,Difficulty difficulty=Difficulty::Standard)
        :net(transport),sim(map,Diver::Vesper,false,1,0,0,difficulty),required(transport.startParty()),lastPresent(now){
        sim.setRemoteRoster(0);
        sim.state.eventCount=0;
        peakMobs=sim.state.remaining;
        net.publish(sim.state);
    }
    const State& state()const{return sim.state;}
    int peakParty()const{return peak;}
    int peakLiving()const{return peakMobs;}
    Sim::DodgeStats dodgeStats()const{return sim.dodgeStats();}
    bool started()const{return live;}
    bool ended()const{return over;}

    // Poll the socket before this call. The caller controls the fixed time
    // step. A visitor never needs a running simulation to receive a lobby.
    Status tick(Clock::time_point now){
        using namespace std::chrono_literals;
        const auto mask=net.roster();
        const auto leaving=net.takeVacated(),returning=net.takeResumed();
        // A full departure and return can fit into one frame. First save
        // the old build, then let the ticket for this seat decide its fate.
        if(mask!=prior||leaving||returning){
            const auto party=net.party();
            if(leaving)sim.setRemoteRoster(std::uint8_t(mask & ~leaving),returning,party,net.alternates());
            sim.setRemoteRoster(mask,returning,party,net.alternates());
        }
        prior=mask;
        const int count=std::popcount(mask);
        peak=std::max(count,peak);
        if(count)lastPresent=now;
        sim.state.eventCount=0;

        if(over){
            if(!count || now-completed>=90s)return Status::Finished;
            // All guests receive the result. Any active diver can lead the
            // crossing once the server has held the final frame for a beat.
            bool cross=false;
            for(int i=0;i<MaxPlayers;i++)if(mask&(1u<<i))cross|=net.input(i).proceed;
            if(cross && sim.state.phase==RunPhase::Victory && now-completed>=500ms &&
               sim.nextDistrict(nextMap)){
                over=false;
                // New map, new epoch, same active seats. As on initial entry,
                // hold enemies still while clients rebuild district geometry.
                live=false;
                required=1;
            }
        }else if(!live && !count && now-lastPresent>=15min){
            return Status::LobbyExpired;
        }else if(!count){
            if(live && now-lastPresent>=65s)return Status::Abandoned;
        }else{
            std::array<Input,MaxPlayers> inputs{};
            bool intent=false;
            for(int i=0;i<MaxPlayers;i++)if(mask&(1u<<i)){
                auto& c=inputs[i];
                sim.setLinkRtt(i,net.ping(i));
                c=net.input(i);
                intent|=lengthSq(c.move)>.01f || c.attack || c.cast || c.dash || c.ultimate;
            }
            // A start threshold is only a rendezvous. A disconnect during
            // the fight cannot strand the remaining players at that gate.
            if(!live && count>=required && intent)live=true;
            if(live){
                sim.step(inputs);
                peakMobs=std::max(peakMobs,sim.state.remaining);
                const auto phase=sim.state.phase;
                if(phase==RunPhase::Victory || phase==RunPhase::Defeat){
                    completed=now;
                    over=true;
                }
            }
        }
        net.publish(sim.state);
        return Status::Running;
    }
private:
    Net& net;
    Map nextMap{};
    Sim sim;
    int required{},peak{},peakMobs{};
    Clock::time_point lastPresent,completed{};
    std::uint8_t prior{};
    bool live{},over{};
};

} // namespace ml
