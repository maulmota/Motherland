#pragma once
#include "difficulty.hpp"
#include <array>
#include <bit>
#include <cstdint>

namespace ml {
// Six pieces of stolen hardware. Values are stable on the wire.
enum class Drive : std::uint8_t { Wire, Mortar, Graft, Lens, Hunter, Vortex, None };
inline constexpr int driveCount = int(Drive::None);
struct DriveSpec {
    const char* name;
    const char* effect;
};
inline constexpr std::array<DriveSpec,driveCount+1> driveSpecs{{
    {"Arc fence",  "Dash leaves an electric trip line."},
    {"Hailstorm",  "Every third weapon hit calls a mortar strike."},
    {"Heart pump", "Powers drain nearby enemies to heal the crew."},
    {"Prism",      "Weapon hits deflect nearby enemy shots."},
    {"Bloodhound", "Every fifth crew kill sends a bolt hunting."},
    {"Sinkhole",   "Perfect dodges pull enemies into a slam."},
    {"Empty",      "Raid a blacksite to steal a drive."}
}};
constexpr const DriveSpec& driveSpec(Drive d){
    return driveSpecs[unsigned(d)<driveCount ? unsigned(d):driveCount];
}
constexpr std::uint8_t driveBit(Drive d) {
    return unsigned(d)<driveCount ? std::uint8_t(1u<<unsigned(d)):0;
}
struct GridState {
    std::uint32_t ticks{}; // live district time, unpaused 60 Hz, excludes cards
    std::uint8_t taken{};  // one bit per captured site, in road order
    Drive legacy{Drive::None}; // last stolen drive of previous district, for one district
    bool raid{}; // fighting at sites[room-1], not at rooms[room]
    std::uint8_t hold{}; // continuous interaction ticks at the current terminal
    std::uint8_t operatorSlot{}; // zero when idle, otherwise 1..4
    std::uint16_t choiceTicks{}; // remaining cooperative draft time
    std::uint16_t rallyTicks{};  // grace for a split team at a road fork
    std::uint16_t traceTicks{};  // live combat ticks with the team standing, capped
    std::uint8_t relays{}; // severed Blackout relays, one bit per tower
    std::uint8_t calls{};  // two bits per diver on the current fork only
    std::uint16_t raidTicks{}; // Survival time remaining, including paused holds
    std::uint32_t raidTarget{}; // Bounty captain, stable across enemy compaction
};
enum class RaidKind : std::uint8_t { Sweep, Survival, Bounty };
inline constexpr int raidDuration=30*60;
// Preferences are advisory. A crew member can change their mind without
// starting a timer, voting on a reward or spending an interaction.
enum class RoadCall : std::uint8_t { Quiet, Raid, Direct };
constexpr RoadCall roadCall(const GridState& g,int slot) {
    if(unsigned(slot)>=4u)return RoadCall::Quiet;
    return RoadCall((unsigned(g.calls)>>(2*slot))&3u);
}
constexpr void setRoadCall(GridState& g,int slot,RoadCall preference) {
    if(unsigned(slot)>=4u)return;
    const int shift=slot*2;
    g.calls=std::uint8_t((unsigned(g.calls)&~(3u<<shift)) | (unsigned(preference)<<shift));
}
constexpr RoadCall nextCall(RoadCall c){
    return c==RoadCall::Quiet ? RoadCall::Raid : c==RoadCall::Raid ? RoadCall::Direct : RoadCall::Quiet;
}
inline constexpr int raidHoldTicks=30;
inline constexpr int crewHoldTicks=90; // two operators charge it three times faster
inline constexpr int rallyDuration=300;
inline constexpr int maxTraceTicks=18000;
inline constexpr float terminalReach=1.6f;
inline constexpr float terminalSpeed=1.5f;
// A deterministic four-card subset with no repeats, including the inherited drive.
constexpr Drive siteDrive(std::uint32_t seed, int road, Drive legacy=Drive::None) {
    if(road<0||road>=4)return Drive::None;
    std::array<Drive,driveCount> list{};
    unsigned n=0;
    for(int k=0;k<driveCount;++k)if(Drive(k)!=legacy)list[n++]=Drive(k);
    std::uint32_t key=seed^0xbc75e471u;
    for(int i=0;i<=road;++i){
        key=(key^(key>>16))*0x7feb352du;
        key=(key^(key>>15))*0x846ca68bu;
        key^=key>>16;
        const auto k=key%n;
        if(i==road)return list[k];
        list[k]=list[--n];
    }
    return Drive::None;
}
// Oldest on the left. The rack ejects that drive when a third is stolen.
// Site history is independent so a replaced drive cannot be reclaimed.
constexpr std::array<Drive,2> driveRack(const GridState& g,std::uint32_t seed) {
    std::array<Drive,2> rack{g.legacy,Drive::None};
    for(int i=0;i<4;++i)if(g.taken & (1u<<i)){
        const auto d=siteDrive(seed,i,g.legacy);
        if(rack[0]==Drive::None)rack[0]=d;
        else if(rack[1]==Drive::None)rack[1]=d;
        else rack={rack[1],d};
    }
    return rack;
}
constexpr Drive displacedDrive(const GridState& g,std::uint32_t seed) {
    const auto rack=driveRack(g,seed);
    return rack[1]==Drive::None?Drive::None:rack[0];
}
constexpr std::uint8_t installedDrives(const GridState& g,std::uint32_t seed) {
    const auto rack=driveRack(g,seed);
    return driveBit(rack[0])|driveBit(rack[1]);
}
constexpr unsigned heatInterval(Difficulty d) {
    constexpr unsigned seconds[]{0,50,40,32,32,32,32};
    static_assert(std::size(seconds)==difficultyCount);
    return 60u*seconds[validDifficulty(d)?unsigned(d):1u];
}
inline constexpr int maxHeat=6;
inline constexpr int eliteTrace=4;
inline constexpr int laneTrace=5;
constexpr int traceWaveBonus(Difficulty d){
    return d==Difficulty::Story?0:(d==Difficulty::Standard?2:3);
}
constexpr bool traceLanes(std::uint32_t depth,int trace,Difficulty d) {
    return d!=Difficulty::Story && (depth>1 || trace>=laneTrace);
}
constexpr bool traceCross(std::uint32_t depth,int trace,int stage) {
    return depth>1 && (depth>=5 || trace>=laneTrace ||
                       (stage==2 && (depth>=3 || trace>=3)));
}
constexpr int heatLevel(const GridState& g,Difficulty d) {
    const auto period=heatInterval(d);
    if(!period)return 0;
    const auto units=g.traceTicks/period+unsigned(std::popcount(unsigned(g.taken)&15u));
    return int(units>=unsigned(maxHeat)?unsigned(maxHeat):units);
}
} // namespace ml
