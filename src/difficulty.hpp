#pragma once
#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string_view>
namespace ml {
enum class Difficulty : std::uint8_t { Story, Standard, Onslaught, Cataclysm, Insane=4, InsaneII=5, InsaneIII=6 };
inline constexpr Difficulty lastDifficulty=Difficulty::InsaneIII;
inline constexpr int difficultyCount=int(lastDifficulty)+1;
// Opening values, then percentage points per two minutes of active play.
// Taper the steep curves after four ranks so the horde grows before every
// ordinary hit becomes lethal.
struct AttackCurve { int start, firstCircuit, later; };
struct WaveCurve {
    int opening, perClear, groupBonus;
    int interval, jitter; // 60 Hz ticks, before room, depth and Trace
    int seatShare;        // units of 1/16 per extra human, half per AI
    int healOdds;         // chance per ordinary kill before the wave limit
};
struct DifficultyTuning {
    const char* name;
    int life, reward;
    AttackCurve attack;
    WaveCurve waves;
    int multiplier{1};
};
// Each INSANE step adds one Cataclysm wave and one simultaneous guardian.
// Preserve damage, health and the seeded wave draw. Extra bodies must not
// turn the same street into a more plentiful source of medpacks.
constexpr DifficultyTuning insaneTier(const char* name,int count) {
    return {name,114,175+50*(count-1),{230,34,20},
            {54,17,8+2*(count-3),42-4*(count-3),21,8,120*count},count};
}
inline constexpr DifficultyTuning difficulties[]={
    {"Story",      80, 80, { 65, 7, 7}, {10, 2,0, 192,73,4, 24}},
    {"Standard",  100,100, {100,12,12}, {18, 7,0, 145,61,4, 48}},
    {"Onslaught", 107,135, {160,24,16}, {34,12,2,  96,49,6, 80}},
    {"Cataclysm", 114,175, {230,34,20}, {54,17,5,  64,37,8,120}},
    insaneTier("INSANE",3),
    insaneTier("INSANE II",4),
    insaneTier("INSANE III",5)
};
static_assert(std::size(difficulties)==difficultyCount);
constexpr bool validDifficulty(Difficulty d){return unsigned(d)<difficultyCount;}
constexpr const DifficultyTuning& difficultyTuning(Difficulty d){return difficulties[validDifficulty(d)?unsigned(d):1];}
constexpr const char* difficultyName(Difficulty d){return difficultyTuning(d).name;}
// Shared by all reinforcements, including every pulse of a Survival raid.
// AI teammates cannot generate extra health for their owner.
constexpr int healDropLimit(Difficulty d,int humans) {
    return 1+int(d==Difficulty::Story)+int(humans>=3);
}
constexpr int waveMultiplier(Difficulty d) { return difficultyTuning(d).multiplier; }
inline constexpr int maxGuardians=waveMultiplier(lastDifficulty);
inline constexpr int maxBaseWave=248, maxWave=maxGuardians*maxBaseWave, maxLiveWave=116, maxLiveRaid=15, waveSpread=3;
static_assert(maxWave+36*maxGuardians<=65535 && maxGuardians*36<=255);
// Keep the seed draw, special openings and party rounding in single-wave
// units. Only multiply the final capped plan, including in the preview.
constexpr int baseWave(std::uint32_t depth,Difficulty d) {
    const auto& w=difficultyTuning(d).waves;
    const int extra=int(std::min(depth ? depth-1u : 0u,120u));
    return w.opening+w.perClear*extra;
}
// A raid takes place on a small deck. It keeps the original 25% / 12.5%
// party adjustment, even when street groups get larger on the hard tiers.
constexpr int partyWave(int base,Difficulty d,int players,int bots,bool raid=false) {
    const int extra=std::max(0,players-1);
    const int weight=2*extra-std::clamp(bots,0,extra);
    const int share=raid ? 4 : difficultyTuning(d).waves.seatShare;
    return waveMultiplier(d)*std::min(maxBaseWave,base+base*weight*share/32);
}
constexpr bool parseDifficulty(std::string_view value,Difficulty& out) {
    constexpr std::string_view ids[]{"story","standard","onslaught","cataclysm","insane","insane-ii","insane-iii"};
    static_assert(std::size(ids)==difficultyCount);
    if(value=="Insane")value="insane";
    if(value=="insane2" || value=="insane-2" || value=="Insane II" || value=="insane ii")value="insane-ii";
    if(value=="insane3" || value=="insane-3" || value=="Insane III" || value=="insane iii")value="insane-iii";
    for(unsigned i=0;i<difficultyCount;++i) {
        if(value==ids[i]||value==difficulties[i].name||(value.size()==1&&value.front()=='0'+int(i))){
            out=Difficulty(i);return true;
        }
    }
    return false;
}
} // namespace ml
