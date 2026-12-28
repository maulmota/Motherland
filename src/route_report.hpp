#pragma once
#include "game.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>

namespace ml {
// Optional local playtest report only. A guest joining at depth N has no
// observations for the first N-1 districts. Unknown means -1, never "skipped".
struct RouteReport {
    static constexpr unsigned limit=1000;
    std::array<std::uint8_t,limit> visits{};
    unsigned count{};
    void record(const State& s){
        if(!s.depth || s.depth>limit)return;
        count=std::max(count,s.depth);
        visits[s.depth-1]=std::uint8_t(0x80u | (s.grid.taken&15u) | (blackoutWon(s)?16u:0u));
    }
    std::string series(bool wins)const{
        std::string out="[";
        for(unsigned i=0;i<count;++i) {
            if(i)out+=",";
            const int row=visits[i];
            out+=std::to_string(!row?-1:wins?(row>>4)&1:row&15);
        }
        return out+"]";
    }
};
} // namespace ml
