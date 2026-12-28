// Offline companion to tests/pressure.cpp. Link against the matching
// ml_rules and ml_world. No game state is patched to obtain a result.
// Every run uses the same pilot with a different inventory or call input.
#include "pilot.hpp"
#include "run_clock.hpp"
#include <array>
#include <charconv>
#include <cstdio>
#include <cstring>

namespace {
using namespace ml;

struct Route {
    const char* name;
    LootFocus focus;
    int sectors; // -1 plays the whole map, otherwise call after this many sectors
};
constexpr Route routes[]={
    {"Any",LootFocus::Any,-1}, {"Hunt",LootFocus::Hunt,-1},
    {"Tempo",LootFocus::Tempo,-1}, {"Brawl",LootFocus::Brawl,-1},
    {"Rush",LootFocus::Any,0}, {"One",LootFocus::Any,1},
    {"Two",LootFocus::Any,2},
};
bool measure(unsigned seed,Diver diver,bool alternate,const Route& route,unsigned depth) {
    Map map=generateMap(seed);
    Sim sim(map,diver,alternate,1,seed,0,Difficulty::InsaneIII);
    auto& s=sim.state;
    for(;;) {
        // A defensive focus can turn a 1,240-enemy group into a long
        // fight. Allow up to 100 minutes in one district for this study.
        while(s.tick<360000 && s.phase!=RunPhase::Victory && s.phase!=RunPhase::Defeat) {
            std::array<Input,MaxPlayers> in{};
            in[0]=autopilot(s,map,0);
            if(s.players[0].items.focus!=route.focus)
                in[0].lootFocus=static_cast<std::int8_t>(route.focus);
            if(route.sectors>=0 && s.room>=route.sectors && canSummon(s))
                in[0].summon=true;
            sim.step(in);
        }
        const auto& p=s.players[0];
        const char* outcome=s.phase==RunPhase::Victory?"clear":s.phase==RunPhase::Defeat?"defeat":"timeout";
        std::printf("%u,%s,%d,%s,%u,%s,%d,%d,%u,%d,%d,%u,%u\n",
            seed,diverName(diver),int(alternate),route.name,s.depth,outcome,s.room+1,int(s.skipped),
            s.tick,s.kills,itemTotal(p),s.runTicks,p.renown);
        if(s.phase==RunPhase::Defeat)return true;
        if(s.phase!=RunPhase::Victory)return false;
        if(s.depth>=depth)return true;
        if(!sim.nextDistrict(map))return false;
    }
}
bool number(const char* arg,unsigned& n) {
    const char* end=arg+std::strlen(arg);
    auto parsed=std::from_chars(arg,end,n);
    return parsed.ec==std::errc{} && parsed.ptr==end;
}
}

int main(int argc,char** argv) {
    unsigned seed=0,depth=0;
    if((argc!=3 && argc!=4) || !number(argv[1],seed) || !number(argv[2],depth) ||
       !seed || !depth || depth>1000) {
        std::fprintf(stderr,"Usage: route_study SEED DISTRICTS [Any|Hunt|Tempo|Brawl|Rush|One|Two]\n");
        return 2;
    }
    std::puts("run,hero,alt,route,depth,result,sector,skipped,ticks,kills,items,liveTicks,renown");
    bool ok=true,matched=false;
    for(const auto& route:routes) {
        if(argc==4 && std::strcmp(argv[3],route.name)!=0)continue;
        matched=true;
        for(auto hero:{Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Mote})
            for(bool alternate:{false,true})ok&=measure(seed,hero,alternate,route,depth);
    }
    if(!matched){std::fprintf(stderr,"Unknown route.\n");return 2;}
    return ok?0:1;
}
