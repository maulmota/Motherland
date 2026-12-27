#pragma once
#include <cstdint>
#include <string_view>
namespace ml {
enum class Difficulty : std::uint8_t { Story, Standard, Onslaught, Cataclysm };
struct DifficultyTuning {
    const char* name;
    const char* description;
    int life, damage, reward;
};
inline constexpr DifficultyTuning difficulties[]={
    {"Story","Room to learn. Lighter patrols and softer hits.",80,65,80},
    {"Standard","Full strength. Mixed crews and roaming elites.",100,100,100},
    {"Onslaught","Reinforcements close in faster. More elites.",107,118,135},
    {"Cataclysm","Relentless hordes. Survive the crossfire.",114,135,175}
};
constexpr bool validDifficulty(Difficulty d){return unsigned(d)<4;}
constexpr const DifficultyTuning& difficultyTuning(Difficulty d){return difficulties[validDifficulty(d)?unsigned(d):1];}
constexpr const char* difficultyName(Difficulty d){return difficultyTuning(d).name;}
constexpr const char* difficultyDescription(Difficulty d){return difficultyTuning(d).description;}
constexpr bool parseDifficulty(std::string_view value,Difficulty& out) {
    constexpr std::string_view ids[]{"story","standard","onslaught","cataclysm"};
    for(unsigned i=0;i<4;++i) {
        if(value==ids[i]||value==difficulties[i].name||(value.size()==1&&value.front()=='0'+int(i))){
            out=Difficulty(i);return true;
        }
    }
    return false;
}
} // namespace ml
