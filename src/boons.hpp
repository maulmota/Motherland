#pragma once
#include <array>
#include <cstdint>

namespace ml {

// Wire values. Extend at the end, before Count.
enum class Boon : std::uint8_t {
    Teeth, Longwave, Aftershock,
    LightningRod, Brushfire, BloodRoot,
    Carapace, Slipstream, HeatSink, HighVoltage,
    GhostBlade, OpenCircuit, Reclaim, Counterpulse, Adrenaline,
    Detonator, Slipmine, Lifeline, FluxShield, Feedback, GravityWell, Execute, Purge, Echo,
    Rivet, Slipguard, Shrapnel, Isolation, Backlash, Capacitor,
    Count
};
inline constexpr int boonCount = static_cast<int>(Boon::Count);

inline constexpr int imprintCapacity=boonCount;
inline constexpr std::uint32_t salvageReward=5;
static_assert(boonCount<32);

// Each row is the cumulative value at ranks 1-5. Distances for Longwave
// and Brushfire are centimetres. Zero ends a row. Keeping the display and
// the simulation on the same curve prevents additive rounding drift.
inline constexpr std::array<std::array<int,5>,boonCount> boonCurves{{
    {9,16,21,25,28}, // Teeth
    {35,60,80,95}, // Longwave
    {22,33,40}, // Aftershock
    {1,2,3}, // LightningRod
    {230,320,380}, // Brushfire
    {25,45,60}, // BloodRoot
    {14,24,32,38}, // Carapace
    {12,21,28}, // Slipstream
    {10,18,24}, // HeatSink
    {14,25,33,39}, // HighVoltage
    {14,23,30}, // GhostBlade
    {10,17,22}, // OpenCircuit
    {1,2}, // Reclaim
    {25,40,50}, // Counterpulse
    {8,13,16}, // Adrenaline
    {28,44,55}, // Detonator
    {24,39,49}, // Slipmine
    {25}, // Lifeline
    {7,11,14}, // FluxShield
    {7,10}, // Feedback
    {4,5,6}, // GravityWell
    {6,9}, // Execute
    {5,8}, // Purge
    {20,31,38}, // Echo
    {22,34,42}, // Rivet
    {5,8}, // Slipguard
    {16,24,30}, // Shrapnel
    {10,16,20}, // Isolation
    {22,34,42}, // Backlash
    {2,3,4}, // Capacitor
}};
constexpr int boonCap(Boon b) {
    if(b>=Boon::Count)return 0;
    int n=0;
    for(int amount:boonCurves[unsigned(b)])if(amount)++n;
    return n;
}
constexpr int boonValue(Boon b,int rank) {
    const int cap=boonCap(b);
    return !cap || rank<=0?0:boonCurves[unsigned(b)][(rank<cap?rank:cap)-1];
}
constexpr int attackSpeedBonus(int rank) {
    return rank<=0?0:rank==1?6:rank==2?10:12;
}
constexpr int totalBoonRanks=[] {
    int count=0;
    for(int i=0;i<boonCount;++i)count+=boonCap(Boon(i));
    return count;
}();
// The simulation and the selection UI share one pairing table. Each link is
// derived from two installed bits. It has no network identity of its own.
struct ImprintPair {
    Boon effect, partner;
    const char* benefit;
    constexpr Boon other(Boon b)const{return b==effect ? partner : effect;}
    constexpr bool active(std::uint32_t installed)const{
        const auto bits=(1u<<unsigned(effect))|(1u<<unsigned(partner));
        return (installed&bits)==bits;
    }
};
inline constexpr ImprintPair imprintPairs[]{
    {Boon::Teeth,      Boon::Adrenaline,   "Primary kills cut both cooldowns by 0.08 s."},
    {Boon::Longwave,   Boon::LightningRod, "Chain lightning arcs back to the first target."},
    {Boon::Aftershock, Boon::HighVoltage,  "Powers also send a shockwave around you."},
    {Boon::Detonator,  Boon::Brushfire,    "Explosions leave burning ground."},
    {Boon::Slipmine,   Boon::GhostBlade,   "Drop a second mine where your dash ends."},
    {Boon::Lifeline,   Boon::Carapace,     "Reviving blasts nearby enemies away."},
    {Boon::FluxShield, Boon::HeatSink,     "Breaking your shield halves power cooldown."},
    {Boon::Feedback,   Boon::Slipstream,   "Perfect dodges also halve dash cooldown."},
    {Boon::GravityWell,Boon::OpenCircuit,  "Pulled enemies become cursed."},
    {Boon::Execute,    Boon::Reclaim,      "Executed enemies drop an energy cell."},
    {Boon::Purge,      Boon::BloodRoot,    "Each curse cleared also heals life equal to energy."},
    {Boon::Echo,       Boon::Counterpulse, "The first strike after a dash also echoes."},
    {Boon::Rivet,      Boon::Slipguard,    "Perfect dodge primes the next Rivet hit."},
    {Boon::Shrapnel,   Boon::Isolation,    "Shrapnel hits one more foe for half damage."},
    {Boon::Backlash,   Boon::Capacitor,   "Charging from a cell also readies Backlash."}
};
static_assert(std::size(imprintPairs)*2==boonCount);
constexpr const ImprintPair* pairFor(Boon b) {
    for(const auto& link:imprintPairs)if(link.effect==b || link.partner==b)return &link;
    return nullptr;
}
constexpr bool linked(std::uint32_t installed,Boon b){
    const auto* pair=pairFor(b);
    return pair && pair->active(installed);
}

namespace boon_detail {
struct Copy { const char* name; const char* description; };
inline constexpr auto text = std::to_array<Copy>({
    {"Sawtooth", "Increase primary weapon damage."},
    {"Longwave", "Increase weapon reach."},
    {"Aftershock", "Finish a combo with a shockwave."},
    {"Forked Current", "Arc jumps to extra targets."},
    {"Brushfire", "Burning kills ignite nearby foes."},
    {"Bloodroot", "Increase healing from Corruption."},
    {"Carapace", "Add maximum life. Heal only the increase."},
    {"Slipstream", "Shorten dash cooldown."},
    {"Heat Sink", "Shorten power cooldown."},
    {"High Voltage", "Raise power damage."},
    {"Ghost Blade", "Dash through enemies to cut them."},
    {"Open Circuit", "Deal more damage to burning or cursed foes."},
    {"Reclaim", "Kills heal you at most once per second."},
    {"Counterpulse", "Boost the first weapon strike after a dash."},
    {"Adrenaline", "Move and attack faster."},
    {"Detonator", "Every fifth kill explodes."},
    {"Slipmine", "Dash leaves a timed shock mine."},
    {"Lifeline", "Survive one fatal hit per district."},
    {"Flux Shield", "Power grants shield up to 32."},
    {"Feedback", "Perfect dodge adds ultimate and halves power cooldown."},
    {"Gravity Well", "Power pulls light foes inward."},
    {"Execute", "Finish non-bosses below the threshold."},
    {"Purge", "Dash cleanses and restores energy per curse."},
    {"Echo", "Every third primary hits twice."},
    {"Rivet", "Every fourth weapon hit on one foe deals bonus damage."},
    {"Slipguard", "Perfect dodges grant shield up to 32."},
    {"Shrapnel", "Weapon kills hit a second foe within 4 m."},
    {"Isolation", "Weapon damage rises against a lone target."},
    {"Backlash", "Losing life fires a shockwave every 2 s at most."},
    {"Capacitor", "Energy cells add ultimate once every 2 s."},
});
static_assert(text.size() == boonCount);
}

inline constexpr const char* boonName(Boon boon) {
    const auto i = static_cast<std::uint8_t>(boon);
    return i < boonCount ? boon_detail::text[i].name : "";
}
inline constexpr const char* boonDescription(Boon boon) {
    const auto i = static_cast<std::uint8_t>(boon);
    return i < boonCount ? boon_detail::text[i].description : "";
}

} // namespace ml
