// Optional headless counterfactual. Every route starts with a fresh Sim.
// This never touches a live profile or a render/network backend.
#include "pilot.hpp"
#include "expedition.hpp"
#include <array>
#include <bit>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string_view>
#include <chrono>

namespace {
using namespace ml;
using Clock=std::chrono::steady_clock;
unsigned number(const char* input,unsigned lo,unsigned hi){
    std::string_view str(input);
    unsigned value{};
    auto emit=std::from_chars(input,input+str.size(),value);
    if(emit.ec!=std::errc{} || emit.ptr!=input+str.size() || value<lo || value>hi) {
        std::fprintf(stderr,"Out of range: %s\n",input);
        std::exit(2);
    }
    return value;
}

bool measure(unsigned seed,Difficulty tier,unsigned kit,unsigned seats,unsigned mask,unsigned districts){
    Map map=generateMap(seed);
    Party squad{};
    PartyKits kits{};
    for(unsigned i=0;i<seats;++i){
        squad[i]=Diver((kit/2+i)%3);
        kits|=seatKits(i,(kit&1u)!=0,0);
    }
    Sim sim(map,squad[0],kit&1u,1,seed,0,tier);
    sim.setRoster(std::uint8_t((1u<<seats)-1),0,squad,kits);
    auto& s=sim.state;
    for(;;) {
        std::array<int,6> drives{};
        std::array<int,3> counter{};
        unsigned spent=0,travel=0,raids=0,boss=0,peak=0,drops=0;
        int health=100,downs=0,falls=0,starts=0,wins=0,regular=0;
        int cuts=0,uncharged=0,padKills=0,hitByBoss=0;
        const auto bank=s.players[0].renown;
        const unsigned inherited=driveBit(s.grid.legacy);
        bool valid=true;
        const auto begin=Clock::now();
        while(s.tick<54000 && s.phase!=RunPhase::Victory && s.phase!=RunPhase::Defeat) {
            std::array<Input,MaxPlayers> input{};
            for(unsigned i=0;i<seats;++i){
                const auto& p=s.players[i];
                health=std::min(health,int(100.f*p.hp/p.maxHp+.5f));
                input[i]=autopilot(s,map,int(i),std::uint8_t(mask));
            }
            spent+=s.phase==RunPhase::Choice;
            travel+=s.phase==RunPhase::Travel;
            raids+=s.grid.raid;
            boss+=s.phase==RunPhase::Combat && s.room==RoomCount-1 && !s.grid.raid;
            peak=std::max(peak,unsigned(s.remaining));
            const int old=s.kills;
            const bool choosing=s.phase==RunPhase::Choice;
            std::array<std::uint32_t,MaxPlayers> balances{};
            if(choosing)for(unsigned i=0;i<seats;++i){
                const auto& p=s.players[i];
                const int pick=input[i].choice;
                if(!p.choosing || pick<0 || pick>2)return false;
                const bool salvage=boonMaxed(p,p.choices[pick]);
                if(salvage && boonTotal(p)<totalBoonRanks)valid=false;
                balances[i]=bankReward(p.renown,salvage?salvageReward:0u);
            }
            sim.step(input);
            if(choosing)for(unsigned i=0;i<seats;++i)
                valid&=s.players[i].renown==balances[i] && !s.players[i].choosing;
            int deaths=0;
            for(int i=0;i<s.eventCount;++i) {
                const Event& e=s.events[i];
                if(e.kind==EventKind::Trigger){
                    const int r=int(e.value);
                    if(r>=int(Reaction::Wire) && r<=int(Reaction::Vortex))++drives[r-int(Reaction::Wire)];
                    if(r>=int(Reaction::Unhook) && r<=int(Reaction::Sidestep))++counter[r-int(Reaction::Unhook)];
                    starts+=r==int(Reaction::RaidStart);
                    wins+=r==int(Reaction::DriveWon);
                    cuts+=r==int(Reaction::Sever) || r==int(Reaction::Blackout);
                }
                deaths+=e.kind==EventKind::Kill;
                padKills+=s.grid.raid && e.kind==EventKind::Kill && e.slot<0;
                hitByBoss+=bossFight(s) && e.kind==EventKind::Hurt && e.value>0;
                downs+=e.kind==EventKind::Down;
                regular+=e.kind==EventKind::Clear;
            }
            uncharged+=blackoutLive(s) && s.grid.relays!=3;
            if(s.kills!=old+deaths)++drops;
            falls+=deaths;
            if(s.remaining<0 || s.remaining>MaxEnemies || s.enemyCount>MaxEnemies || s.hazardCount>MaxHazards ||
               (s.grid.taken&~mask) || (s.grid.raid && !s.room) || !s.depth)valid=false;
        }
        const auto elapsed=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
        const auto won=s.phase==RunPhase::Victory;
        const auto ended=s.phase==RunPhase::Defeat || won;
        const auto ranks=std::min(totalBoonRanks,4*int(s.depth-1)+s.room);
        for(unsigned i=0;i<seats;++i){
            const auto& p=s.players[i];
            valid&=p.renown==s.players[0].renown && boonTotal(p)==ranks;
            for(int b=0;b<boonCount;++b)valid&=boonRank(p,Boon(b))<=boonCap(Boon(b));
        }
        valid&=std::popcount(s.grid.relays)==cuts && (!cuts || blackoutContract(s)) &&
            std::popcount(installedDrives(s.grid,s.seed))<=2;
        valid&=ended && s.grid.ticks+spent==s.tick && !drops && falls==s.kills &&
            wins==std::popcount(s.grid.taken) && (!won || (starts==wins && regular==RoomCount));
        std::printf("%u,%d,%u,%u,%u,%u,%u,%s,%d,%u,%d,%u,%u,%u,%u,%u,%u,%d,%d,%d,%u,%d,%d,%u,%u",
            seed,int(tier),kit,seats,mask,s.depth,s.seed,won?"clear":ended?"defeat":"timeout",s.room+1,
            unsigned(s.grid.taken),heatLevel(s),s.tick,s.grid.ticks,travel,raids,boss,peak,s.kills,health,downs,
            s.players[0].renown-bank,starts,wins,inherited,unsigned(installedDrives(s.grid,s.seed)));
        for(int n:drives)std::printf(",%d",n);
        for(int n:counter)std::printf(",%d",n);
        std::printf(",%d,%d,%d,%d,%d,%d,%d,%u,%d,%.3f\n",cuts,uncharged,int(blackoutWon(s)),padKills,
            hitByBoss,std::popcount(s.players[0].boons),boonTotal(s.players[0]),drops,int(valid),elapsed);
        std::fflush(stdout);
        if(!valid || !won || s.depth>=districts)return valid;
        if(!sim.nextDistrict(map))return false;
    }
}
}
int main(int argc,char** argv) {
    if(argc!=7 && argc!=8){
        std::fputs("motherland_routes FIRST_SEED COUNT DEPTH TIER(0-4) SEATS(1-4) ROUTE_BITS(0-15) [KIT(0-5)]\n",stderr);
        return 2;
    }
    const unsigned seed=number(argv[1],0,0xffffffffu),count=number(argv[2],1,100000),
        depth=number(argv[3],1,1000),tier=number(argv[4],0,ml::difficultyCount-1),seats=number(argv[5],1,4),
        mask=number(argv[6],0,15),kit=argc>7?number(argv[7],0,5):6;
    if(seed+count-1u<seed)return 2;
    std::puts("seed,tier,kit,seats,requested,depth,map,result,sector,taken,heat,ticks,live,travel,raid,boss,peak,kills,lowPct,downs,renown,starts,wins,inherited,drives,wire,mortar,graft,lens,hunter,vortex,unhook,brace,sidestep,relays,shieldTicks,blackout,padKills,bossHits,imprints,ranks,lostKills,valid,milliseconds");
    bool ok=true;
    for(unsigned i=0;i<count;++i)for(unsigned k=0;k<6;++k)
        if(kit==6 || kit==k)ok=measure(seed+i,ml::Difficulty(tier),k,seats,mask,depth) && ok;
    return ok?0:1;
}
