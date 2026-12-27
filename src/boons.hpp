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
    Count
};
inline constexpr int boonCount = static_cast<int>(Boon::Count);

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
    {Boon::Teeth,      Boon::Adrenaline,   "Primary kills cut both cooldowns by 0.15 s."},
    {Boon::Longwave,   Boon::LightningRod, "Chain lightning arcs back to the first target."},
    {Boon::Aftershock, Boon::HighVoltage,  "Powers also send a shockwave around you."},
    {Boon::Detonator,  Boon::Brushfire,    "Explosions leave burning ground."},
    {Boon::Slipmine,   Boon::GhostBlade,   "Drop a second mine where your dash ends."},
    {Boon::Lifeline,   Boon::Carapace,     "Reviving blasts nearby enemies away."},
    {Boon::FluxShield, Boon::HeatSink,     "Breaking your shield resets your power."},
    {Boon::Feedback,   Boon::Slipstream,   "Perfect dodges also reset your dash."},
    {Boon::GravityWell,Boon::OpenCircuit,  "Pulled enemies become cursed."},
    {Boon::Execute,    Boon::Reclaim,      "Executed enemies drop an energy cell."},
    {Boon::Purge,      Boon::BloodRoot,    "Each curse cleared also heals 12 life."},
    {Boon::Echo,       Boon::Counterpulse, "The first strike after a dash also echoes."}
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
    {"Sawtooth",      "Weapon hits deal 25% more damage."},
    {"Longwave",      "Extend weapon range by 0.9 m."},
    {"Aftershock",    "Finish a combo with a shockwave."},
    {"Forked Current","Arc chains to two extra targets."},
    {"Brushfire",     "Burning kills ignite nearby foes."},
    {"Bloodroot",     "Double healing from Corruption."},
    {"Carapace",      "Gain 35 max life and heal to full."},
    {"Slipstream",    "Dash recharges 35% sooner."},
    {"Heat Sink",     "Powers recharge 30% sooner."},
    {"High Voltage",  "Powers deal 45% more damage."},
    {"Ghost Blade",   "Your dash cuts through enemies."},
    {"Open Circuit",  "Deal +30% to burning or cursed foes."},
    {"Reclaim",       "Recover 4 life with every kill."},
    {"Counterpulse",  "First strike after a dash deals +65%."},
    {"Adrenaline",    "Move 20% faster. Attack 15% faster."},
    {"Detonator",     "Every fifth kill explodes for 65."},
    {"Slipmine",      "Dash leaves a timed shock mine."},
    {"Lifeline",      "Survive one fatal blow per district."},
    {"Flux Shield",   "Power casts grant 18 shield."},
    {"Feedback",      "Perfect dodges reset power and add 15% ultimate."},
    {"Gravity Well",  "Power casts pull light enemies inward."},
    {"Execute",       "Finish non-bosses under 15% life."},
    {"Purge",         "Dash cleanses and restores 12 energy per curse."},
    {"Echo",          "Every third primary echoes for 45%."},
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
