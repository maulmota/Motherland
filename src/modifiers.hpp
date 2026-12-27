#pragma once
#include "game.hpp"
#include <algorithm>
namespace ml {
constexpr const char* affixName(Affix a){
    switch(a){
        case Affix::Snare:return "SNARE";
        case Affix::Siphon:return "SIPHON";
        case Affix::Static:return "STATIC";
        case Affix::Rupture:return "RUPTURE";
        default:return "";
    }
}
constexpr bool afflicted(const Player& p,Affix a){
    return a!=Affix::None && unsigned(a)<=p.afflictions.size() && p.afflictions[unsigned(a)-1]>0;
}
constexpr float movementScale(const Player& p) {
    const bool haste=(p.boons&(1u<<unsigned(Boon::Adrenaline)))!=0;
    return (haste?1.2f:1.f)*(afflicted(p,Affix::Snare)?.70f:1.f);
}
// A held primary may roll into the next combo one command before a
// separately delivered dodge. A deliberate tap still commits normally.
constexpr bool canCancelRepeat(const Player& p) {
    return p.action==Action::Attack && p.phase*p.duration<=2.1f*TickDt &&
           p.phase<diverAttackPhase(p.diver,p.combo);
}
inline void advanceStatus(Player& p) {
    if(afflicted(p,Affix::Siphon))p.energy=std::max(0.f,p.energy-10.f*TickDt);
    const float dt=afflicted(p,Affix::Static) ? TickDt*.5f : TickDt;
    p.dashCd=std::max(0.f,p.dashCd-dt);
    p.castCd=std::max(0.f,p.castCd-dt);
    if(p.dashCd<.00001f)p.dashCd=0;
    if(p.castCd<.00001f)p.castCd=0;
    for(auto& time:p.afflictions)time=time<=TickDt+.00001f?0.f:time-TickDt;
    p.tempo=p.tempo<=TickDt+.00001f?0.f:p.tempo-TickDt;
    if(p.active && p.hp>0 && p.risk!=5)p.energy=std::min(p.maxEnergy,p.energy+4.f*TickDt);
    if(p.tempo<=0 && p.diver!=Diver::Rook){p.focus=0;p.trait=0;}
}
} // namespace ml
