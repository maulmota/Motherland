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
constexpr float boonFraction(const Player& p,Boon b) {
    return .01f*float(boonPower(p,b));
}
constexpr float movementScale(const Player& p) {
    return (1.f+boonFraction(p,Boon::Adrenaline))*(afflicted(p,Affix::Snare)?.70f:1.f);
}
constexpr float primaryDuration(const Player& p) {
    const int speed=attackSpeedBonus(boonRank(p,Boon::Adrenaline));
    return diverAttackTime(p.diver,p.combo)/(1.f+.01f*float(speed));
}
constexpr float dashCooldown(const Player& p) {
    return diverDashCd(p.diver)*(1.f-boonFraction(p,Boon::Slipstream))*(p.risk==1?1.35f:1.f);
}
inline void rewindDash(Player& p){p.dashCd=std::max(0.f,p.dashCd-.65f*itemPower(p,ItemId::Rewind));}
constexpr float powerCooldown(const Player& p) {
    return diverCastCd(p.diver)*(1.f-boonFraction(p,Boon::HeatSink));
}
// A market deal can leave a barrier above the normal gain limit.
inline void grantShield(Player& p,float amount) {
    p.shield=std::max(p.shield,std::min(32.f,p.shield+amount));
    if(p.diver==Diver::Rook)p.trait=std::min(100.f,p.shield*(100.f/32.f));
}
// A guest may replay the dash and spend the reclaimed energy on a buffered
// cast. The host alone applies the linked heal and emits a reaction cue.
inline float purgeAfflictions(Player& p) {
    const int amount=boonPower(p,Boon::Purge);
    if(!amount)return 0;
    int reclaimed=0;
    for(float& t:p.afflictions)if(t>0){reclaimed+=amount;t=0;}
    return float(reclaimed);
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
