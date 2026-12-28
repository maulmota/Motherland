#pragma once
#include <cstdint>

namespace ml {
enum class BossForm : std::uint8_t { Guardian, Harvester, Widow, Obelisk, Whiteout, Maelstrom };
inline constexpr unsigned bossFormCount=unsigned(BossForm::Maelstrom)+1u;
enum class Theme : std::uint8_t { Salt, Brine, Glass, Graveyard, Frost, Rain };
inline constexpr unsigned themeCount=unsigned(Theme::Rain)+1u;
// A seed always names one district, including when shared as plain text.
constexpr Theme themeFor(std::uint32_t seed) { return Theme((seed%themeCount+1u)%themeCount); }
// Select a seed in the same six-seed block without overflowing at UINT32_MAX.
constexpr std::uint32_t seedForTheme(std::uint32_t seed,Theme theme) {
    auto block=seed-seed%themeCount;
    if(block>UINT32_MAX-(themeCount-1u))block-=themeCount;
    return block+(unsigned(theme)+themeCount-1u)%themeCount;
}
constexpr const char* themeName(Theme t){
    switch(t) {
    case Theme::Brine: return "Brineworks";
    case Theme::Glass: return "Glass Reach";
    case Theme::Graveyard: return "Iron Wake";
    case Theme::Frost: return "Rime Array";
    case Theme::Rain: return "Floodline";
    default: return "The Salt Divide";
    }
}
constexpr const char* bossName(Theme t) {
    switch(t) {
    case Theme::Brine: return "THE DROWNED BELL";
    case Theme::Glass: return "THE MIRROR SAINT";
    case Theme::Graveyard: return "THE SHIPBREAKER";
    case Theme::Frost: return "WHITEOUT ENGINE";
    case Theme::Rain: return "THE MAELSTROM";
    default: return "CHOIR OF RUST";
    }
}
constexpr const char* bossName(Theme t,BossForm form) {
    switch(form) {
    case BossForm::Harvester: return "THE HARVESTER";
    case BossForm::Widow: return "THE GLASS WIDOW";
    case BossForm::Obelisk: return "THE OBELISK";
    case BossForm::Whiteout: return "WHITEOUT ENGINE";
    case BossForm::Maelstrom: return "THE MAELSTROM";
    default: return bossName(t);
    }
}
// Every other district meets its regional guardian. The intervening hunts
// rotate through roaming bosses without repeating one in adjacent fights.
constexpr BossForm districtBoss(std::uint32_t seed,std::uint32_t depth){
    const auto n=depth>0u?depth-1u:0u;
    const auto region=Theme((unsigned(themeFor(seed))+n%themeCount)%themeCount);
    if(region==Theme::Frost)return BossForm::Whiteout;
    if(region==Theme::Rain)return BossForm::Maelstrom;
    const std::uint32_t group=(seed-1u)/4u;
    if(((group+n)&1u)==0)return BossForm::Guardian;
    const auto variant=(group/2u + ((seed-1u)&3u) + n/2u)%3u;
    return BossForm(1u+variant);
}
constexpr const char* sectorName(Theme t,int i) {
    constexpr const char* names[themeCount][5]={
        {"Silt Gate","The Kilns","Jackal Row","The Cut","Motherwell"},
        {"Tide Lock","Pump Hall","The Narrows","Spillway","Deep Intake"},
        {"Sun Gate","Mirror Field","Prism Row","The Lens","Black Sun"},
        {"Dry Dock","The Shears","Scrap Line","Hull Nine","Dead Engine"},
        {"Sleet Line","White Docks","Lens Bank","Cold Front","Polar Eye"},
        {"Rain Gate","Sluice Nine","Spill Market","Low Tide","The Cistern"}
    };
    return names[unsigned(t)%themeCount][i>=0 && i<5 ? i : 0];
}
constexpr std::uint32_t districtSeed(std::uint32_t runSeed,std::uint32_t depth){
    if(depth<=1)return runSeed;
    // Shuffle geometry per lap while giving every consecutive set of six
    // districts in a run all six themes. Every arithmetic step wraps.
    std::uint32_t x = runSeed+(depth-1u)*0x9e3779b9u;
    x=(x^(x>>16))*0x7feb352du;
    x=(x^(x>>15))*0x846ca68bu;
    x^=x>>16;
    return seedForTheme(x,Theme((unsigned(themeFor(runSeed))+(depth-1u)%themeCount)%themeCount));
}
} // namespace ml
