#pragma once
#include "career.hpp"
#include "game.hpp"
#include "expedition.hpp"
#include <bit>

namespace ml {
// Each guest ticket has its own receipt. A solo run can happen between
// disconnect and return without touching the guest's high-water mark.
class Rewards {
    Diver who{};
    Difficulty difficulty{};
    std::uint32_t run{},depth{},epoch{},paid{},pending{},bossLimit{};
    int seat{-1};
    bool victory{},pendingClear{},siege{},pendingSiege{};

    std::uint32_t limit(std::uint32_t at,unsigned raids,bool blackout,bool arcology=false) const {
        return 4u*(sectorReward(at,false,0,difficulty)+salvageReward)+sectorReward(at,true,0,difficulty)
               +(arcology?arcologyReward:0u)+raids*raidReward(at,difficulty)+(blackout ? blackoutReward(at,difficulty) : 0u);
    }
    void observe(const State& s,const Player& p) {
        // Once the actual boss fight starts the contract is fixed. The last
        // blacksite uses the same room number and can still pay a raid.
        if(bossFight(s) && s.phase==RunPhase::Combat) {
            bossLimit=sectorReward(depth,true,p.risk,difficulty)+(s.siege?arcologyReward:0u);
            // The final relay cut can be lost with the victory packet.
            if(blackoutContract(s))bossLimit+=blackoutReward(depth,difficulty);
        }
        if(s.phase==RunPhase::Victory)victory=true;
    }
public:
    void reset(){*this={};}
    std::uint32_t credited()const{return paid;}
    void enter(const State& s,int slot,bool resumed,bool crossing,std::uint32_t hostEpoch=0,MissedClears missed={}) {
        if(slot<0 || slot>=MaxPlayers || (s.bots&(1u<<slot)) || !s.players[slot].active || !s.depth){reset();return;}
        const Player& p=s.players[slot];
        const bool same=seat==slot && who==p.diver && run==s.runSeed && difficulty==s.difficulty;
        const bool back=same && resumed && depth==s.depth && epoch==hostEpoch;
        // Both an active seat and a live transport reservation can return
        // in the next district. Zero denotes offline.
        // Use the transport's wrap-aware serial order for a returning guest.
        const bool advanced=epoch ? hostEpoch && hostEpoch!=epoch && hostEpoch-epoch<0x80000000u
                                  : !hostEpoch;
        const bool next=same && s.depth-1u==depth && (crossing || (resumed && advanced));
        if(next) {
            // A new map can arrive before its predecessor's victory packet.
            // Save only the unpaid part, before any later collect can fold
            // in another sector. If the first snapshot is already past the
            // gate, the last observed fight bounds its unpaid share.
            pending=!victory && p.renown>paid ? p.renown-paid : 0;
            // A final raid payout may have been in flight when the guest
            // dropped. Bank that delta without adding a missed guardian.
            pendingClear=!missed.previous;
            pendingSiege=siege;
            if(s.room>0 || s.phase==RunPhase::Choice)
                pending=std::min(pending,bossLimit ? bossLimit : limit(depth,4,true,siege));
            bossLimit=0;
            victory=false;
        } else if(!back) {
            // New admission, a stale return, or a same-seed restart. Existing
            // totals are a baseline. Only future increases belong to us.
            paid=p.renown;
            pending=bossLimit=0;
            victory=false;
        }
        if(missed.current)victory=true;
        siege=s.siege;
        seat=slot;who=p.diver;run=s.runSeed;depth=s.depth;difficulty=s.difficulty;epoch=hostEpoch;
        if(p.renown==paid)observe(s,p);
    }
    bool collect(const State& s,int slot,Career& career) {
        if(seat<0 || slot!=seat || s.runSeed!=run || s.depth!=depth || s.difficulty!=difficulty)return false;
        const auto& p=s.players[slot];
        if(!p.active || (s.bots&(1u<<slot)) || p.diver!=who || p.renown<paid)return false;
        const bool cleared=!victory && s.phase==RunPhase::Victory;
        observe(s,p);
        if(p.renown==paid)return false;
        auto delta=p.renown-paid;
        paid=p.renown;
        bool changed=false;
        if(pending) {
            // A crossing resets the site mask and relay state. Include all
            // four raids and any circuit bonus in the prior depth ceiling.
            const auto carried=std::min(delta,pending);
            changed=career.record(who,std::min(carried,limit(depth-1u,4,true,pendingSiege)),depth-1u,pendingClear);
            delta-=carried;
            pending=0;
        }
        if(!delta)return changed;
        const auto raids=unsigned(std::popcount(unsigned(s.grid.taken)&15u));
        return career.record(who,std::min(delta,limit(depth,raids,blackoutWon(s),siege && s.phase==RunPhase::Victory)),depth,cleared) || changed;
    }
};
} // namespace ml
