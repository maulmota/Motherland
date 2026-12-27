#pragma once
#include <cstdint>

namespace ml {
enum class BossForm : std::uint8_t { Guardian, Harvester, Widow, Obelisk };
enum class Theme : std::uint8_t { Salt, Brine, Glass, Graveyard };
// A seed always names one district, including when shared as plain text.
constexpr Theme themeFor(std::uint32_t seed) { return Theme((seed-1u)&3u); }
constexpr const char* themeName(Theme t){
    switch(t) {
    case Theme::Brine: return "Brineworks";
    case Theme::Glass: return "Glass Reach";
    case Theme::Graveyard: return "Iron Wake";
    default: return "The Salt Divide";
    }
}
constexpr const char* bossName(Theme t) {
    switch(t) {
    case Theme::Brine: return "THE DROWNED BELL";
    case Theme::Glass: return "THE MIRROR SAINT";
    case Theme::Graveyard: return "THE SHIPBREAKER";
    default: return "CHOIR OF RUST";
    }
}
constexpr const char* bossName(Theme t,BossForm form) {
    switch(form) {
    case BossForm::Harvester: return "THE HARVESTER";
    case BossForm::Widow: return "THE GLASS WIDOW";
    case BossForm::Obelisk: return "THE OBELISK";
    default: return bossName(t);
    }
}
// Every other district meets its regional guardian. The intervening hunts
// rotate through roaming bosses without repeating one in adjacent fights.
constexpr BossForm districtBoss(std::uint32_t seed,std::uint32_t depth){
    const auto n=depth>0u?depth-1u:0u;
    const std::uint32_t group=(seed-1u)/4u;
    if(((group+n)&1u)==0)return BossForm::Guardian;
    const auto variant=(group/2u + ((seed-1u)&3u) + n/2u)%3u;
    return BossForm(1u+variant);
}
constexpr const char* sectorName(Theme t,int i) {
    constexpr const char* names[4][5]={
        {"Silt Gate","The Kilns","Jackal Row","The Cut","Motherwell"},
        {"Tide Lock","Pump Hall","The Narrows","Spillway","Deep Intake"},
        {"Sun Gate","Mirror Field","Prism Row","The Lens","Black Sun"},
        {"Dry Dock","The Shears","Scrap Line","Hull Nine","Dead Engine"}
    };
    return names[static_cast<unsigned>(t)&3u][i>=0 && i<5 ? i : 0];
}
constexpr std::uint32_t districtSeed(std::uint32_t runSeed,std::uint32_t depth){
    if(depth<=1)return runSeed;
    // Shuffle geometry per lap while giving every consecutive set of four
    // districts in a run all four themes. Every arithmetic step wraps.
    std::uint32_t x = runSeed+(depth-1u)*0x9e3779b9u;
    x=(x^(x>>16))*0x7feb352du;
    x=(x^(x>>15))*0x846ca68bu;
    x^=x>>16;
    return (x&~3u)|((runSeed+depth-1u)&3u);
}
} // namespace ml
