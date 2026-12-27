#pragma once
#include "career.hpp"
#include "game.hpp"
#include "expedition.hpp"

namespace ml {
// Award only the difference between authoritative totals. Rendering, skipped
// travel packets and return tickets must never pay the same clearance twice.
// A locally started new expedition explicitly resets this transient receipt.
class Rewards {
    Diver who{};
    std::uint32_t run{},depth{},paid{};
    int seat{-1};
    bool valid{},outstandingClear{};
public:
    void reset(){*this={};}
    std::uint32_t credited()const{return paid;}
    // A new admission can have the same seed as an old expedition.
    // Preserve a receipt only for a real return or a live crossing.
    void enter(const State& s,int slot,bool resumed,bool crossing) {
        if(slot<0 || slot>=MaxPlayers || !s.players[slot].active){reset();return;}
        const Player& p=s.players[slot];
        const bool same=valid && who==p.diver && seat==slot && run==s.runSeed;
        const bool keep=same && ((resumed && depth==s.depth) ||
                                     (crossing && depth+1u==s.depth));
        // A fresh district snapshot can overtake the reliable victory
        // packet. A higher total before its first clear belongs to the boss
        // just defeated. Credit it at the original depth exactly once.
        outstandingClear=keep && crossing && s.room==0 && s.phase==RunPhase::Combat && p.renown>paid;
        if(!keep || p.renown<paid)paid=0;
        seat=slot;who=p.diver;run=s.runSeed;depth=s.depth;valid=true;
    }
    bool collect(const State& s,int slot,Career& career) {
        if(!valid || slot!=seat || s.runSeed!=run || s.depth!=depth)return false;
        const auto& p=s.players[slot];
        if(!p.active || p.diver!=who || p.renown<=paid)return false;
        // A single received sample can cover several cleared sectors. Limit
        // fresh credit to what a district with the best multiplier could pay.
        const auto delta=p.renown-paid;
        paid=p.renown;
        const bool crossed=outstandingClear;
        outstandingClear=false;
        const auto at=crossed?depth-1u:depth;
        const auto limit=4u*sectorReward(at,false,0)+sectorReward(at,true,0);
        return career.record(who,std::min(delta,limit),at,crossed || s.phase==RunPhase::Victory);
    }
};
} // namespace ml
