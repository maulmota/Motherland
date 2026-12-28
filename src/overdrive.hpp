#pragma once
#include "map.hpp"
#include "divers.hpp"
#include "themes.hpp"
#include <cstdint>
#include <bit>
#include <iterator>

namespace ml {
enum class Mutation : std::uint8_t { None, Scissor, Guillotine, Scrap, Foundry, Recall, Ricochet,
    Satellite, Eclipse };
struct ModSpec { const char* name; const char* hint; };
inline constexpr ModSpec mutationNames[]={
    {"Stock","Clear the first sector to modify your weapon."},
    {"Scissor Cut","Dash before cut three to pinch a pack with an afterimage."},
    {"Guillotine","Focus your third cut on an isolated target."},
    {"Scrap Cannon","Cash in shield on a charged power to launch a foe."},
    {"Foundry","Your hammer leaves a delayed blast at impact."},
    {"Recall Rail","Step aside and release fire to recall your third shot."},
    {"Bank Shot","Bounce your third shot into a second target."},
    {"Satellite","Your third bolt bursts around its first impact."},
    {"Eclipse","Spend a star to pull distant foes into Starfall before it hits."}
};
constexpr const ModSpec& modSpec(Mutation m){
    return mutationNames[unsigned(m)<std::size(mutationNames)?unsigned(m):0u];
}
constexpr Mutation diverMod(Diver d,bool second){
    return Mutation(1u+2u*unsigned(d)+unsigned(second));
}
static_assert(std::size(mutationNames)==1u+2u*diverCount);

// The sight, prediction and authority share Mote's spell geometry. The
// outward lanes on the Trident never extend beyond the central bolt.
constexpr float moteReach(float reach,bool alternate){return reach-(alternate?2.f:0.f);}
constexpr float moteHeading(float heading,int lane){return heading+.30f*float(lane);}
constexpr float moteCastRadius(unsigned stars){return 3.1f+.35f*float(stars);}
inline constexpr float moteBeamReach=12.5f, moteBeamWidth=1.1f, moteNovaRadius=6.f;
inline constexpr float moteBlinkPhase=.36f, moteChannelEnd=.96f;
inline Vec2 moteBlink(const Map& map,Vec2 from,Vec2 heading) {
    // A blink crosses the whole segment in one tick, including the hero's
    // footprint. Stop at the first wall without sliding around its corner.
    float lo=0.f, hi=diverDashDistance(Diver::Mote);
    if(map.clearSegment(from,from+heading*hi,.38f))return from+heading*hi;
    for(int pass=0;pass<14;++pass) {
        const float mid=.5f*(lo+hi);
        if(map.clearSegment(from,from+heading*mid,.38f))lo=mid;
        else hi=mid;
    }
    return from+heading*lo;
}
inline constexpr unsigned arcologyReward=100;
inline constexpr int linkWindowTicks=90;
inline constexpr float ultimateBuffer=.43f;
inline constexpr int maxDeal=6;
struct SiegeEpilogue {const char *title,*line;};
constexpr SiegeEpilogue siegeEpilogue(unsigned trophies) {
    const int count=std::popcount(trophies&63u);
    if(count==6)return {"FIRST LIGHT","All six crews answer your signal. The sky fills with returning ships."};
    if(count>=3)return {"OPEN FREQUENCY","Your crew turns the spire into a beacon. A caravan answers."};
    return {"DEAD AIR","You cut the last feed. For the first time, the city is quiet."};
}
struct TradeSpec { const char* name; const char* hint; int cost; };
inline constexpr TradeSpec trades[]={
    {"Keep scrap", "Save your scrap for another district.",0},
    {"Reactor", "Every fourth kill can fire a chain of sparks.",3},
    {"Surge", "Bank a full ultimate and 45 shield for the guardian.",2},
    {"Blood pact", "Give up 30% current life for +25% damage until district clear.",0},
    {"Rewire", "Swap to your weapon's other modification.",2},
    {"Twin core", "Install both weapon mods together for this run.",8},
    {"Blind box", "1 in 3 each. Twin core, a full Surge or an empty box.",3}
};
constexpr const TradeSpec& tradeSpec(unsigned deal){return trades[deal<=maxDeal?deal:0];}
constexpr bool canTrade(unsigned deal,unsigned scrap,unsigned reactor,bool fused=false){
    return deal<=maxDeal && scrap>=unsigned(tradeSpec(deal).cost) && (deal!=1 || reactor<3)
           && (!fused || deal<4);
}
constexpr const char* reactorName(unsigned level){
    constexpr const char* names[]{"Cold","Spark","Fireburst","Gravity rift"};
    return names[level<=3?level:0];
}
constexpr const char* reactorEffect(unsigned level){
    constexpr const char* effects[]{
        "Win a street job or buy a level for 3 scrap.",
        "Spark arcs to two enemies within 7 m per hop.",
        "Fireburst adds a blast that ignites up to three enemies.",
        "Gravity Rift pulls in six light foes and adds two arcs."
    };
    return effects[level<=3?level:0];
}
inline constexpr float streetShelterRadius=2.55f, streetVaultRadius=2.15f, streetSporeRadius=1.45f;
inline constexpr int streetGustTicks=150;
// One shared call, replaced by the next deliberate human ping. No client
// supplies coordinates, target identity or duration.
struct FocusOrder {
    std::uint32_t target{};
    std::uint8_t owner{},ticks{};
};
inline constexpr int focusTicks=210;

enum class StreetKind : std::uint8_t { None, Convoy, Storm, Invasion, Vault, Bloom, Hunter };
enum class StreetPhase : std::uint8_t { Quiet, Warning, Active, Won, Lost };
struct StreetState {
    StreetKind kind{};
    StreetPhase phase{};
    std::uint16_t ticks{}, goal{}, progress{};
    std::uint32_t target{};
    Vec2 pos{}, to{};
};
constexpr const char* streetName(StreetKind kind){
    constexpr const char* names[]{"","Armoured convoy","Sandstorm","Corporate drop","Lost vault","Outbreak","Bounty hunter"};
    return names[unsigned(kind)<=unsigned(StreetKind::Hunter)?unsigned(kind):0u];
}
enum class Tyrant : std::uint8_t { None, Engine, Prophet, Queen, Mimic };
// Every other district is a roaming hunt. Cycle all four rulers along
// the interleaved guardian route. The optional assault always has a ruler.
constexpr Tyrant expeditionTyrant(std::uint32_t seed,std::uint32_t depth,bool siege=false){
    if(!siege && (depth<3u || districtBoss(seed,depth)!=BossForm::Guardian))return Tyrant::None;
    return Tyrant(1u+(((seed-1u)&3u)+(depth?depth-1u:0u)/2u+unsigned(siege))%4u);
}
constexpr const char* tyrantName(Tyrant kind){
    constexpr const char* names[]{"","Cathedral Engine","Red Prophet","Convoy Queen","The Mimic"};
    return names[unsigned(kind)<=unsigned(Tyrant::Mimic)?unsigned(kind):0u];
}
} // namespace ml
