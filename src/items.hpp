#pragma once
#include "difficulty.hpp"
#include <array>
#include <cstdint>
#include <limits>

namespace ml {
// A run owns its inventory. Stable IDs are also used for the HUD, replay
// events and the position of each counter in a co-op snapshot.
enum class ItemId : std::uint8_t {
    Foil, Spikes, Lens, Fuse, Rewind, Cell, Primer, Mantle,
    Reverb, Flywheel, Kevlar, Warrant, Bell, Fork, Saw, Mine,
    Capacitor, Afterimage, Marrow, Counter, Kestrel, Silence, Husk, Spectrum, Count
};
inline constexpr int itemCount=int(ItemId::Count);
enum class Rarity : std::uint8_t { Common, Rare, Relic };
struct ItemSpec { const char *name, *hint; Rarity rarity; };
inline constexpr ItemSpec itemCatalog[]{
    {"Razor Foil",    "+9% damage on direct hits.",Rarity::Common},
    {"Pit Spikes",    "+18% damage inside 3.5 m.",Rarity::Common},
    {"Spotter Lens",  "+18% damage beyond 5 m.",Rarity::Common},
    {"Quick Fuse",    "Kills cool power by 0.18 s.",Rarity::Common},
    {"Rewind Coil",   "Power cools dash by 0.65 s.",Rarity::Common},
    {"Dry Cell",      "Every third kill gives 6 energy.",Rarity::Common},
    {"Doorbreaker",   "+32% damage vs. fresh targets.",Rarity::Common},
    {"Phase Mantle",  "Dashing grants 4 shield.",Rarity::Common},
    {"Reverb Pin",    "Every fifth hit strikes again.",Rarity::Common},
    {"Flywheel",      "Every fourth kill adds 3% ult.",Rarity::Common},
    {"Weave Plate",   "Take 6% less damage.",Rarity::Common},
    {"Death Warrant", "+14% vs. elites and bosses.",Rarity::Common},
    {"Gravity Bell",  "Casting pulls nearby foes together.",Rarity::Rare},
    {"Tuning Fork",   "Weapon hits arc to a second foe.",Rarity::Rare},
    {"Saw Halo",      "Blades spin through nearby enemies.",Rarity::Rare},
    {"Salt Mine",     "Every sixth kill detonates.",Rarity::Rare},
    {"Flux Catcher",  "Perfect dodges add 12% ult.",Rarity::Rare},
    {"Afterimage",    "Dash fires a piercing lance.",Rarity::Rare},
    {"Neon Marrow",   "+40% damage below half life.",Rarity::Rare},
    {"Porcupine",     "Being hurt launches a shock ring.",Rarity::Rare},
    {"Kestrel",       "An autonomous cannon hunts foes.",Rarity::Relic},
    {"Quiet Sun",     "Ults erase bolts and give shield.",Rarity::Relic},
    {"Spare Husk",    "Cheat death once per district.",Rarity::Relic},
    {"Spectrum",      "Changing elements primes a burst.",Rarity::Relic}
};
static_assert(std::size(itemCatalog)==itemCount);
constexpr bool validItem(ItemId id){return int(id)<itemCount;}
constexpr const ItemSpec& itemSpec(ItemId id){return itemCatalog[validItem(id)?unsigned(id):0u];}
// A personal signal biases future drops within a rarity. It never
// changes the number of drops, another player's roll, or gear on hand.
enum class LootFocus : std::uint8_t { Any, Hunt, Tempo, Brawl };
constexpr LootFocus itemFocus(ItemId id) {
    using I=ItemId;
    switch(id) {
    case I::Foil: case I::Lens: case I::Primer: case I::Warrant:
    case I::Fork: case I::Mine: case I::Kestrel: case I::Spectrum:
        return LootFocus::Hunt;
    case I::Fuse: case I::Rewind: case I::Cell: case I::Flywheel:
    case I::Bell: case I::Capacitor: case I::Afterimage: case I::Silence:
        return LootFocus::Tempo;
    case I::Spikes: case I::Mantle: case I::Reverb: case I::Kevlar:
    case I::Saw: case I::Marrow: case I::Counter: case I::Husk:
        return LootFocus::Brawl;
    default:return LootFocus::Any;
    }
}
struct Inventory {
    LootFocus focus{};
    std::array<std::uint16_t,itemCount> copies{};
    ItemId last{ItemId::Count};
    std::uint32_t received{};
    bool spent{}; // Spare Husk resets on a district boundary only.
};
constexpr int inventoryCount(const Inventory& bag) {
    int total=0;
    for(auto n:bag.copies)total+=n;
    return total;
}
// Every tier awards a complete roll per diver per guardian. Late runs
// earn two further rolls at ten and twenty minutes of live play.
constexpr int bossLoot(Difficulty d,std::uint32_t ticks) {
    const unsigned tier=validDifficulty(d) ? unsigned(d):1u;
    return 1+int(tier>=2)+int(tier>=4)+int(tier>=5)+int(tier>=6)+int(std::min(2u,ticks/36000u));
}
constexpr unsigned lootInterval(Difficulty d) {
    return 72u+16u*unsigned(waveMultiplier(d)-1);
}
// Draws never touch the combat, map, boon, or director RNG streams.
constexpr std::uint32_t salvageHash(std::uint32_t x) {
    x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;
    return x^(x>>16);
}
constexpr ItemId rollItem(std::uint32_t seed,bool guardian) {
    const auto roll=salvageHash(seed)%100u;
    const auto index=salvageHash(seed^0x9e3779b9u);
    if(roll<(guardian?12u:3u))return ItemId(20u+index%4u);
    if(roll<(guardian?57u:27u))return ItemId(12u+index%8u);
    return ItemId(index%12u);
}
constexpr ItemId focusedItem(std::uint32_t seed,bool guardian,LootFocus focus) {
    const ItemId base=rollItem(seed,guardian);
    if(focus==LootFocus::Any || focus>LootFocus::Brawl || salvageHash(seed^0x622b714fu)%3u==0u)
        return base;
    std::array<ItemId,8> candidates{};
    unsigned n=0;
    for(unsigned j=0;j<itemCount;++j){
        const auto item=ItemId(j);
        if(itemFocus(item)==focus && itemSpec(item).rarity==itemSpec(base).rarity)
            candidates[n++]=item;
    }
    return n ? candidates[salvageHash(seed^0xcc77d3d5u)%n]:base;
}
} // namespace ml
