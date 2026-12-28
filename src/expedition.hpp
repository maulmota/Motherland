#pragma once
#include "divers.hpp"
#include "boons.hpp"
#include "themes.hpp"
#include "difficulty.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>

namespace ml {
struct LoadoutInfo {
    const char* name;
    const char* primary;
    const char* mobility;
    const char* ultimate;
    const char* detail;
};
constexpr LoadoutInfo kitFor(Diver diver,bool alt) {
    switch(diver) {
    case Diver::Rook:
        if(alt)return {"Furnace","Kiln hammer","Cinder step","Meltdown","Scorch the pack, leave a trail of fire and erupt in a burning nova."};
        return {"Bulwark","Piston hammer","Ram","Fault Line","Hit enemies as you dash. Split the ground in a line ahead."};
    case Diver::Mote:
        if(alt)return {"Parallax","Trident staff","Nova Step","Supernova","Fan three bolts, blink into a burst and channel an expanding nova."};
        return {"Orrery","Orrery staff","Blink","North Star","Cycle Frost, Gravity and Prism. Charge Starfall with hits and steer your beam."};
    case Diver::Sable:
        if(alt)return {"Ambush","Scatter rail","Tripwire","Crossfire","Fire three close shots, plant a trap and shoot in every direction."};
        return {"Marksman","Rail carbine","Slip","Skywire","Evade with a long slide. Fire parallel beams through the crowd."};
    default:
        if(alt)return {"Reaper","Leech edge","Phase cut","Undertow","Steal life with cuts, dash through enemies and pull them into a vortex."};
        return {"Vanguard","Floodgate cutter","Dash","Tempest","Dodge through danger. Call a lightning storm around you."};
    }
}
// A hand has three different optional contracts. Derive the entire deal
// from its cards so an offline client and a returning guest see the same offer.
inline constexpr int contractCount=6;
constexpr int cardRisk(const std::array<Boon,3>& hand,int index){
    if(index<0 || index>=3)return -1;
    unsigned key=0x811c9dc5u;
    for(Boon b:hand)key=(key^unsigned(b))*16777619u;
    unsigned taken=0;
    for(int i=0;i<=index;++i) {
        const Boon b=hand[i];
        key^=key>>16;key*=0x7feb352du;key^=key>>15;
        for(int n=0;n<contractCount;++n) {
            const int r=(int(key%contractCount)+n)%contractCount;
            if((taken&(1u<<r)) || (r==1 && b==Boon::Slipstream) ||
               (r==2 && (b==Boon::Carapace || b==Boon::BloodRoot || b==Boon::Reclaim || b==Boon::Lifeline)))continue;
            if(i==index)return r;
            taken|=1u<<r;
            break;
        }
    }
    return -1;
}
constexpr const char* riskName(int risk) {
    constexpr const char* names[]{"Exposed","Drag","Drought","Blood Price","Backfire","Brownout"};
    return unsigned(risk)<contractCount?names[risk]:"None";
}
constexpr const char* riskText(int risk) {
    constexpr const char* texts[]{"+25% damage taken","+35% dash cooldown","-50% healing",
                                 "Powers cost 8 life","Dash leaves a delayed blast","No passive energy"};
    return unsigned(risk)<contractCount?texts[risk]:"";
}
constexpr unsigned extraDepth(std::uint32_t depth){return depth ? depth-1u : 0u;}
// The legacy extra curve now uses two-minute threat ranks. Its plateau
// stays tied to the size of the imprint pool. A defensive pick or a
// teammate joining never raises the current enemies' stats.
constexpr int stackDepth(std::uint32_t depth) {
    constexpr unsigned last=(totalBoonRanks+3u)/4u;
    return std::max(0,int(std::min(extraDepth(depth),last))-2);
}
constexpr int stackTier(Difficulty d) {
    return validDifficulty(d)?std::min(int(d),3):1;
}
// Bound physical scalars independently of the unbounded sequence of maps.
constexpr int hpPercent(std::uint32_t depth,Difficulty d=Difficulty::Standard){
    constexpr int extra[]{0,5,7,9};
    const int growth=18*int(std::min(extraDepth(depth),1000u))+extra[stackTier(d)]*stackDepth(depth);
    return ((100+growth)*difficultyTuning(d).life+50)/100;
}
constexpr int attackPercent(std::uint32_t depth,Difficulty d=Difficulty::Standard){
    const auto& a=difficultyTuning(d).attack;
    const int clears=int(std::min(extraDepth(depth),100u));
    constexpr int extra[]{0,2,3,4};
    return a.start+a.firstCircuit*std::min(clears,4)+a.later*std::max(0,clears-4)
           +extra[stackTier(d)]*std::max(0,stackDepth(depth)-3);
}
constexpr float districtHealth(std::uint32_t depth,Difficulty d=Difficulty::Standard){return float(hpPercent(depth,d))*.01f;}
constexpr float districtDamage(std::uint32_t depth,Difficulty d=Difficulty::Standard){return float(attackPercent(depth,d))*.01f;}
constexpr unsigned renownPercent(std::uint32_t depth,Difficulty d=Difficulty::Standard){
    return ((100u+20u*std::min(extraDepth(depth),100000u))*unsigned(difficultyTuning(d).reward)+50u)/100u;
}
constexpr std::uint32_t sectorReward(std::uint32_t depth,bool boss,int risk,Difficulty d=Difficulty::Standard){
    const std::uint64_t base=boss?40u:15u;
    const auto value=base*renownPercent(depth,d);
    return std::uint32_t((value*(risk<0?2u:3u)+100u)/200u);
}
// All active divers share a raid reward, even if temporarily down. This
// is bonus progress and does not spend or replace the regular sector reward.
constexpr std::uint32_t raidReward(std::uint32_t depth,Difficulty d=Difficulty::Standard){
    return (renownPercent(depth,d)+5u)/10u;
}
constexpr std::uint32_t blackoutReward(std::uint32_t depth,Difficulty d=Difficulty::Standard){
    return depth && depth%4u==0 ? sectorReward(depth,true,-1,d) : 0u;
}
constexpr std::uint32_t bankReward(std::uint32_t bank,std::uint32_t reward){
    const auto cap=std::numeric_limits<std::uint32_t>::max();
    return bank>cap-reward?cap:bank+reward;
}
} // namespace ml
