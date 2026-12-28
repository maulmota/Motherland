// Offline input for the Critical Mass field guide. This reads the same
// numbers as the in-game HUD. Compile with C++20 and the src include path.
#include "run_clock.hpp"
#include <cstdio>

using namespace ml;

int main() {
    State s{};
    s.difficulty=Difficulty::Standard;
    std::printf("{\"step\":%u,\"limit\":%d,\"spread\":%d,\"gear\":[",
                unsigned(surgeTicks/60),maxBaseWave,waveSpread);
    for(int n=0;n<=255;++n) {
        s.arsenal=static_cast<std::uint8_t>(n);
        std::printf("%s[%d,%d]",n?",":"",threatLife(s),gearBudget(s));
    }
    std::printf("],\"tiers\":[");
    for(int t=0;t<difficultyCount;++t) {
        s.difficulty=Difficulty(t);
        const auto d=s.difficulty;
        s.arsenal=0;
        std::printf("%s{\"name\":\"%s\",\"guardians\":%d,\"interval\":%u,\"steps\":[",
                    t?",":"",difficultyName(d),waveMultiplier(d),lootInterval(d));
        for(unsigned seconds=0;seconds<=3600;seconds+=surgeTicks/60) {
            s.runTicks=seconds*60;
            const int base=threatLife(s);
            std::printf("%s[%u,%d,%d,%d,%d]",seconds?",":"",clockRank(s),
                        base,threatDamage(s),clockWaveBase(s),bossLoot(d,s.runTicks));
            for(int n=0;n<=255;++n) {
                State factor{};
                factor.difficulty=Difficulty::Standard;
                factor.arsenal=s.arsenal=static_cast<std::uint8_t>(n);
                if(threatLife(s)!=(base*threatLife(factor)+50)/100)return 2;
            }
            s.arsenal=0;
        }
        std::printf("],\"groups\":[");
        for(int i=0;i<=maxBaseWave;++i) {
            std::printf("%s[",i?",":"");
            // Column order is solo, one to three AI crew, two to four humans.
            for(int j=0;j<7;++j) {
                const int bots=j<4 ? j:0;
                const int players=j<4 ? j+1:j-2;
                std::printf("%s%d",j?",":"",partyWave(i,d,players,bots));
            }
            std::printf("]");
        }
        std::printf("]}");
    }
    std::puts("]}");
}
