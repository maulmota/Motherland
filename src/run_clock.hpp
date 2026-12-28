#pragma once
#include "game.hpp"
#include "expedition.hpp"

namespace ml {
// The client's menus never advance this clock. Clock rank replaces map
// number in the director. Six smaller steps smooth the interval between
// ranks, without making a monster gain life while it is being attacked.
inline constexpr unsigned clockRankTicks=120u*60u;
inline constexpr unsigned surgeTicks=clockRankTicks/6u;
inline constexpr int summonDuration=90;
constexpr unsigned clockRank(const State& s) {return 1u+s.runTicks/clockRankTicks;}
constexpr unsigned clockStep(const State& s) {return s.runTicks/surgeTicks;}
constexpr int clockCurve(const State& s,bool life) {
    const unsigned rank=clockRank(s);
    const int part=int(clockStep(s)%6u);
    auto value=[&](unsigned n){return life?hpPercent(n,s.difficulty):attackPercent(n,s.difficulty);};
    const int a=value(rank);
    return a+((value(rank+1)-a)*part+3)/6;
}
constexpr int threatLife(const State& s) {
    // One point per item to 80, then half a point to 255. Late-run
    // item effects have diminishing returns too. Never multiply damage
    // by gear or raise a living enemy's health in response to a drop.
    const int gear=std::min<int>(80,s.arsenal)+std::max(0,int(s.arsenal)-80)/2;
    return (clockCurve(s,true)*(100+gear)+50)/100;
}
constexpr int threatDamage(const State& s){return clockCurve(s,false);}
constexpr int gearBudget(const State& s) {return std::min(20,int(s.arsenal)/4);}
// The second flank is a composition change, not a larger wave. Keep
// free farming in the opening minutes from buying an immediate ambush.
constexpr int threatFlank(const State& s) {
    if(s.difficulty==Difficulty::Story || clockRank(s)<3 || s.arsenal<24)return 0;
    return clockRank(s)>=5 && s.arsenal>=80 ? 2:1;
}
constexpr int clockWaveBase(const State& s) {
    // Apply the same bonuses before the 3/4/5x multiplier and seat rounding.
    return baseWave(clockRank(s),s.difficulty)+gearBudget(s);
}
constexpr int leaderSlot(const State& s) {
    for(int i=0;i<MaxPlayers;++i)
        if(s.players[i].active && !(s.bots&(1u<<i)) && s.players[i].hp>0)return i;
    return -1;
}
constexpr bool canSummon(const State& s) {
    return !s.siege && !s.grid.raid && !s.grid.hold && s.kills>0 &&
           (s.phase==RunPhase::Travel || (s.phase==RunPhase::Combat && s.room<RoomCount-1 && s.remaining>0));
}
} // namespace ml
