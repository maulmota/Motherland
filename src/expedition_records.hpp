#pragma once
#include "game.hpp"
#include <array>
#include <cstdint>
#include <filesystem>

namespace ml {

namespace expedition_detail {
struct Best {
    std::uint32_t depth{}, ticks{};
    bool operator==(const Best&) const = default;
};
struct Table {
    static constexpr unsigned divers=diverCount, perDiver=difficultyCount*MaxPlayers;
    std::array<Best,divers*perDiver> best{};
    std::array<std::uint16_t,divers*2> pairs{};
    bool operator==(const Table&) const = default;
};
} // namespace expedition_detail

// Only the local player's records live here. No career balance or network
// snapshot depends on these files. Zero means no qualifying time or clear yet.
class ExpeditionRecords {
    struct Attempt {
        Diver diver{};
        Difficulty difficulty{};
        int slot{-1}, party{};
        std::uint8_t bots{};
        std::uint32_t run{}, depth{}, epoch{}, elapsed{}, tick{}, live{};
        bool alternate{}, known{}, stable{}, finished{};
    };
    Attempt local{}, guest{};
    bool remote{}, dirty_{};
    expedition_detail::Table rows{};
    std::filesystem::path profile;
    static constexpr auto index(Diver d,Difficulty difficulty,int party) {
        return (unsigned(d)*difficultyCount+unsigned(difficulty))*MaxPlayers+unsigned(party-1);
    }
    static constexpr auto kit(Diver d,bool alternate) { return unsigned(d)*2u+unsigned(alternate); }
    expedition_detail::Best best(Diver d,Difficulty difficulty,int party) const {
        if(!validDiver(d) || !validDifficulty(difficulty) || party<1 || party>MaxPlayers)return {};
        return rows.best[index(d,difficulty,party)];
    }
public:
    std::uint32_t deepest(Diver d,Difficulty difficulty,int partySize) const {
        return best(d,difficulty,partySize).depth;
    }
    std::uint32_t fastest(Diver d,Difficulty difficulty,int partySize) const {
        return best(d,difficulty,partySize).ticks;
    }
    std::uint16_t pairs(Diver d,bool alternate) const {
        return validDiver(d)?rows.pairs[kit(d,alternate)]:0;
    }
    std::uint32_t runTicks() const {
        const auto& a=remote?guest:local;
        return a.known?a.elapsed+a.live:0;
    }
    // The first accepted snapshot and each district change establish identity.
    // An epoch of zero denotes the local authority. Only observe actual host states.
    void enter(const State&,int slot,bool resumed,bool crossing,std::uint32_t hostEpoch=0,MissedClears missed={});
    bool observe(const State&,int slot);
    bool load(const std::filesystem::path& profileDirectory);
    bool dirty() const { return dirty_; }
    bool save();
};

} // namespace ml
