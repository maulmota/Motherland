// Instrument ordinary runs without a window, profile or network. This is a
// balance probe, not a requirement that an automated pilot clear every tier.
#include "pilot.hpp"
#include "run_clock.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using namespace ml;
using Clock=std::chrono::steady_clock;

bool readNumber(const char* str,unsigned& n) {
    const auto end=str+std::strlen(str);
    const auto parse=std::from_chars(str,end,n);
    return parse.ec==std::errc{} && parse.ptr==end && n>0;
}

bool measure(unsigned seed,Diver diver,bool alternate,Difficulty tier,unsigned districts){
    Map map=generateMap(seed);
    Sim sim(map,diver,alternate,1,seed,0,tier);
    auto& s=sim.state;
    for(;;) {
        int living=0, crowded=0, hazards=0, events=0, pending=0, signature=0;
        int first=0, ultimate=0, links=0, maxGroup=0, lastCount=0, worstFrame=0;
        int jammed=0, answered=0, operatorPeak=0, operatorTick=0;
        CallPhase last=CallPhase::Quiet;
        float low=s.players[0].hp;
        std::vector<double> cost;
        cost.reserve(12000);
        while(s.tick<108000 && s.phase!=RunPhase::Victory && s.phase!=RunPhase::Defeat) {
            const auto& p=s.players[0];
            if(s.call.phase==CallPhase::Calling && s.remaining>operatorPeak) {
                operatorPeak=s.remaining;
                operatorTick=int(s.tick);
            }
            if(s.call.phase!=last) {
                jammed+=s.call.phase==CallPhase::Jammed;
                answered+=s.call.phase==CallPhase::Answered;
                last=s.call.phase;
            }
            if(s.remaining>living){living=s.remaining; worstFrame=int(s.tick);}
            crowded+=s.remaining>=40;
            hazards=std::max(hazards,s.hazardCount);
            events=std::max(events,s.eventCount);
            pending=std::max(pending,s.reinforcements);
            const int count=s.remaining+s.kills;
            maxGroup=std::max(maxGroup,count-lastCount);
            lastCount=count;
            low=std::min(low,p.hp);
            for(int i=0;i<s.eventCount;i++) {
                const auto& event=s.events[i];
                if(event.kind==EventKind::Trigger && int(event.value)==int(diver))++signature;
                if(event.kind==EventKind::Ultimate)++ultimate;
                if(event.kind==EventKind::Hurt && !first)first=int(s.tick);
            }
            std::array<Input,MaxPlayers> input{};
            input[0]=autopilot(s,map,0);
            const auto start=Clock::now();
            sim.step(input);
            cost.push_back(std::chrono::duration<double,std::micro>(Clock::now()-start).count());
        }
        const auto& p=s.players[0];
        for(auto pair:imprintPairs)links+=pair.active(p.boons);
        std::sort(cost.begin(),cost.end());
        const char* result=s.phase==RunPhase::Victory?"clear":s.phase==RunPhase::Defeat?"defeat":"timeout";
        std::printf("%u,%s,%d,%s,%u,%u,%s,%d,%u,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.0f,%.0f,%u,%.2f,%.2f,%.2f,%d,%d,%d,%d,%u,%d,%d,%u,%d,%d\n",
            seed,diverName(diver),int(alternate),difficultyName(tier),s.depth,s.seed,result,s.room+1,s.tick,
            s.kills,living,worstFrame,crowded,maxGroup,pending,hazards,events,signature,ultimate,links,first,
            double(std::min(p.hp,low)),double(p.hp),p.renown,cost[cost.size()/2],cost[cost.size()*95/100],cost[cost.size()*99/100],jammed,answered,operatorPeak,operatorTick,
            s.runTicks,itemTotal(p),int(std::count_if(p.items.copies.begin(),p.items.copies.end(),[](auto n){return n>0;})),
            clockRank(s),threatLife(s),threatDamage(s));
        std::fflush(stdout);
        if(s.phase==RunPhase::Defeat)return true;
        if(s.phase!=RunPhase::Victory)return false;
        if(s.depth>=districts)return true;
        if(!sim.nextDistrict(map))return false;
    }
}
}

int main(int argc,char** argv) {
    unsigned start=24017,count=1,districts=3;
    if(argc>4 || (argc>1 && !readNumber(argv[1],start)) || (argc>2 && !readNumber(argv[2],count)) ||
       (argc>3 && !readNumber(argv[3],districts)) || count>10000 || districts>1000 || start+count-1<start) {
        std::fprintf(stderr,"usage: motherland_pressure [first-seed [seed-count [districts]]]\n");
        return 2;
    }
    std::puts("run,hero,alt,difficulty,depth,seed,result,sector,ticks,kills,peak,peakTick,ticks40,group,queue,hazards,events,signature,ultimates,links,firstHurt,lowHp,hp,renown,medianUs,p95Us,p99Us,jammed,answered,operatorPeak,operatorTick,liveTicks,items,itemTypes,threat,foeHealth,foeDamage");
    bool ok=true;
    for(unsigned n=0;n<count;++n)
        for(auto tier:{Difficulty::Story,Difficulty::Standard,Difficulty::Onslaught,Difficulty::Cataclysm,Difficulty::Insane,Difficulty::InsaneII,Difficulty::InsaneIII})
            for(auto hero:{Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Mote})for(bool alternate:{false,true})
                if(!measure(start+n,hero,alternate,tier,districts))ok=false;
    return ok?0:1;
}
