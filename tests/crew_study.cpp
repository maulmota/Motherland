// Matched headless runs. Only the human seats supply inputs. Sim owns the
// companion decisions, roster scaling, credit, rescues and district changes.
#include "pilot.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string_view>

namespace {
using namespace ml;
using Inputs=std::array<Input,MaxPlayers>;
constexpr unsigned hz=60, limit=900*hz, idleWindow=120*hz, parkAt=3*hz;
constexpr unsigned decision=12, stallAfter=30*hz;

[[noreturn]] void usage() {
    std::cerr<<"motherland_crew FIRST_SEED COUNT DEPTH TIER(0-3) HUMANS(1-4) BOTS(0-3) "
               "ROUTE_BITS(0-15) [KIT(0-5)|all] [pilot|paced|idle|park] [other]\n"
               "At most four seats. Idle and park observe only the opening district.\n";
    std::exit(2);
}
unsigned number(std::string_view text,unsigned lo,unsigned hi) {
    unsigned value{};
    const auto end=text.data()+text.size();
    const auto parsed=std::from_chars(text.data(),end,value);
    if(parsed.ec!=std::errc{} || parsed.ptr!=end || value<lo || value>hi)usage();
    return value;
}

struct Trial {
    unsigned seed,depth,tier,humans,bots,route,kit;
    std::string_view style;
    bool other;
    bool idle() const {return style=="idle" || style=="park";}
    unsigned release() const {return style=="park"?parkAt:0;}
    unsigned budget() const {return idle()?release()+idleWindow:limit;}
    unsigned humanMask() const {return (1u<<humans)-1u;}
    Diver diver(unsigned seat) const {return Diver((kit/2+seat)%3);}
};

struct Pilot {
    Input current{},queued{};
    unsigned left{};
    Input read(const State& s,const Map& map,int seat,const Trial& run) {
        if(run.idle() && s.tick>=run.release())return {};
        const auto route=std::uint8_t(run.route);
        if(run.style!="paced")return autopilot(s,map,seat,route);
        // Read combat at 5 Hz, execute the previous sample for 200 ms.
        // Flush both commands while down or outside combat. The same route
        // and draft policy keeps travel and card selection comparable.
        if(s.phase!=RunPhase::Combat || s.players[seat].hp<=0) {
            *this={};
            return autopilot(s,map,seat,route);
        }
        if(!left) {
            current=queued;
            queued=autopilot(s,map,seat,route);
            left=decision;
        }
        --left;
        return current;
    }
};

int health(const Player& p) {
    return p.maxHp>0 && std::isfinite(p.hp)?int(std::lround(100.f*p.hp/p.maxHp)):0;
}
bool roster(const State& s,const Trial& run,unsigned mask) {
    unsigned active=0;
    for(unsigned i=0;i<MaxPlayers;++i) {
        const auto& p=s.players[i];
        if(!p.active)continue;
        if(!validDiver(p.diver) || (i<run.humans && (p.diver!=run.diver(i) ||
           p.alternate!=bool(run.kit&1u) || p.tune)))return false;
        active|=1u<<i;
    }
    return s.bots==mask && !(mask&run.humanMask()) && unsigned(std::popcount(mask))==run.bots &&
           active==(mask|run.humanMask());
}

struct Study {
    unsigned choices{},travel{},raid{},boss{},quiet{},maxQuiet{},stalls{},leadDownTicks{};
    int sectors{},starts{},wins{},botStarts{},low=100;
    int leadDowns{},humanDowns{},botDowns{},rescues{},boundaryRevives{},botRevives{};
    int neutral{},lost{},extra{},lateKills{},lateClears{},lateBotKills{};
    unsigned lateRenown{},lastKillTick{},lateBotAttackTicks{},lateBotDashTicks{},lateBastionKills{};
    std::array<int,MaxPlayers> credit{};
    bool valid=true;

    void sample(Sim& sim,const Inputs& commands,const Trial& run,unsigned mask) {
        const auto& s=sim.state;
        const auto tick=s.tick;
        const auto phase=s.phase;
        const int kills=s.kills,wave=s.wave;
        const auto bank=s.players[0].renown;
        const auto taken=s.grid.taken;
        choices+=phase==RunPhase::Choice;
        travel+=phase==RunPhase::Travel;
        raid+=s.grid.raid;
        boss+=phase==RunPhase::Combat && bossFight(s);
        leadDownTicks+=s.players[0].hp<=0;
        sim.step(commands);
        if(s.tick!=tick+1 || !roster(s,run,mask) || unsigned(s.eventCount)>MaxEvents ||
           unsigned(s.room)>=RoomCount || unsigned(s.remaining)>MaxEnemies ||
           unsigned(s.enemyCount)>MaxEnemies || unsigned(s.hazardCount)>MaxHazards ||
           unsigned(s.pickupCount)>MaxPickups || (s.grid.taken&~run.route)) {
            valid=false;
            return;
        }
        low=std::min(low,health(s.players[0]));
        // Revive identifies the patient, never the helper. Exclude entire
        // clear ticks so automatic sector/raid refills cannot inflate saves.
        const bool boundary=taken!=s.grid.taken ||
            (phase==RunPhase::Combat && (s.phase==RunPhase::Choice || s.phase==RunPhase::Victory));
        // Leave five seconds for already committed attacks after parking.
        const bool late=run.style=="idle" || (run.style=="park" && tick>=parkAt+5*hz);
        if(late)lateRenown+=s.players[0].renown-bank;
        int deaths=0;
        unsigned bastion=0;
        bool progress=phase!=s.phase || wave!=s.wave;
        for(int n=0;n<s.eventCount;++n) {
            const auto& e=s.events[n];
            const bool player=unsigned(e.slot)<MaxPlayers && s.players[e.slot].active;
            const bool bot=player && (mask&(1u<<e.slot));
            switch(e.kind) {
            case EventKind::Hit: progress=true; break;
            case EventKind::Kill:
                progress=true;
                ++deaths;
                lastKillTick=s.tick;
                if(player)++credit[e.slot];
                else if(e.slot==-1)++neutral;
                else valid=false;
                lateKills+=late;
                lateBotKills+=late && bot;
                lateBastionKills+=late && player && (bastion&(1u<<e.slot));
                break;
            case EventKind::Down:
                if(!player)valid=false;
                if(e.slot==0){++leadDowns;low=0;}
                ++(bot?botDowns:humanDowns);
                break;
            case EventKind::Revive:
                if(!player)valid=false;
                if(bot)++botRevives;
                else if(boundary)++boundaryRevives;
                else ++rescues;
                break;
            case EventKind::Clear: ++sectors;lateClears+=late;break;
            case EventKind::Trigger:
                // A Rook shield can break much later, even without a new
                // command. Match the cue to subsequent same-seat kills.
                if(player && e.value==float(Reaction::Bastion))bastion|=1u<<e.slot;
                if(e.value==float(Reaction::RaidStart)) {
                    ++starts;
                    botStarts+=bot;
                    if(!player || !s.room || !(run.route&(1u<<(s.room-1))))valid=false;
                }
                wins+=e.value==float(Reaction::DriveWon);
                break;
            default: break;
            }
        }
        const int missing=s.kills-kills-deaths;
        lost+=std::max(0,missing);
        extra+=std::max(0,-missing);
        for(int i=0;i<MaxPlayers;++i) {
            const auto& p=s.players[i];
            if(late && (mask&(1u<<i))) {
                lateBotAttackTicks+=p.action==Action::Attack || p.action==Action::Cast;
                lateBotDashTicks+=p.action==Action::Dash;
            }
            if(credit[i]!=p.kills || (p.active && !(p.hp>=0 && p.hp<=p.maxHp && p.maxHp>0)))valid=false;
        }
        quiet=progress?0:quiet+1;
        maxQuiet=std::max(maxQuiet,quiet);
        stalls+=quiet==stallAfter;
    }

    bool write(const Trial& run,const State& s,unsigned bank) const {
        const auto& lead=s.players[0];
        const bool won=s.phase==RunPhase::Victory,defeat=s.phase==RunPhase::Defeat;
        const char* result=won?"clear":defeat?"defeat":run.idle()?"held":"timeout";
        int humanKills=0,botKills=0,topBot=0;
        for(int i=0;i<MaxPlayers;++i) {
            const auto& p=s.players[i];
            if(s.bots&(1u<<i)){botKills+=p.kills;topBot=std::max(topBot,p.kills);}
            else if(p.active)humanKills+=p.kills;
        }
        const bool ok=valid && !lost && !extra && !botStarts && s.grid.ticks+choices==s.tick &&
            humanKills+botKills+neutral==s.kills && rescues+boundaryRevives<=humanDowns &&
            botRevives<=botDowns && wins==std::popcount(s.grid.taken) &&
            starts==wins+int(s.grid.raid) && (!won || (sectors==RoomCount && s.grid.taken==run.route));
        std::cout<<run.seed<<','<<run.tier<<','<<run.kit<<','<<run.humans<<','<<run.bots<<','
            <<unsigned(s.bots)<<','<<run.route<<','<<run.style<<','<<s.depth<<','<<s.seed<<','
            <<result<<','<<s.room+1<<','<<sectors<<','<<starts<<','<<wins<<','<<unsigned(s.grid.taken)
            <<','<<s.tick<<','<<s.grid.ticks<<','<<travel<<','<<raid<<','<<boss<<','<<maxQuiet<<','<<stalls
            <<','<<s.kills<<','<<lead.kills<<','<<humanKills<<','<<botKills<<','<<topBot<<','<<neutral
            <<','<<lost<<','<<extra<<','<<lead.renown-bank<<','<<low<<','<<health(lead)<<','<<leadDowns
            <<','<<leadDownTicks<<','<<humanDowns<<','<<botDowns<<','<<rescues<<','<<boundaryRevives
            <<','<<botRevives<<','<<botStarts<<','<<lateKills<<','<<lateBotKills<<','<<lateClears
            <<','<<lateRenown<<','<<lateBotAttackTicks<<','<<lateBotDashTicks<<','<<lateBastionKills
            <<','<<lastKillTick;
        for(int i=1;i<MaxPlayers;++i) {
            const auto& p=s.players[i];
            std::cout<<','<<(p.active?int(p.diver)*2+int(p.alternate):-1)<<','<<p.kills;
        }
        std::cout<<','<<int(ok)<<'\n';
        return ok;
    }
};

bool measure(const Trial& run) {
    auto map=generateMap(run.seed);
    Party party{};
    PartyKits kits{};
    for(unsigned i=0;i<run.humans;++i) {
        party[i]=run.diver(i);
        kits|=seatKits(int(i),run.kit&1u,0);
    }
    Sim sim(map,party[0],run.kit&1u,1,run.seed,0,Difficulty(run.tier));
    sim.setRoster(std::uint8_t(run.humanMask()),0,party,kits);
    sim.setBots(int(run.bots),run.other);
    const auto& s=sim.state;
    const unsigned mask=s.bots;
    for(unsigned depth=1;;++depth) {
        Study stats{};
        std::array<Pilot,MaxPlayers> pilots{};
        const auto bank=s.players[0].renown;
        stats.valid=roster(s,run,mask) && s.depth==depth && s.tick==0 && s.seed==map.seed &&
                    s.runSeed==run.seed && s.difficulty==Difficulty(run.tier);
        while(stats.valid && s.tick<run.budget() && s.phase!=RunPhase::Victory && s.phase!=RunPhase::Defeat) {
            Inputs input{};
            for(unsigned i=0;i<run.humans;++i)input[i]=pilots[i].read(s,map,int(i),run);
            stats.sample(sim,input,run,mask);
        }
        if(!stats.write(run,s,bank))return false;
        if(s.phase!=RunPhase::Victory || depth==run.depth)return true;
        if(!sim.nextDistrict(map))return false;
    }
}
}

int main(int argc,char** argv) {
    if(argc<8 || argc>11)usage();
    const unsigned first=number(argv[1],0,std::numeric_limits<std::uint32_t>::max());
    const unsigned count=number(argv[2],1,100000);
    const unsigned depth=number(argv[3],1,1000),tier=number(argv[4],0,3);
    const unsigned humans=number(argv[5],1,ml::MaxPlayers),bots=number(argv[6],0,ml::MaxPlayers-1);
    const unsigned route=number(argv[7],0,15);
    const bool all=argc<9 || std::string_view(argv[8])=="all";
    const unsigned kit=all?0:number(argv[8],0,5);
    const std::string_view style=argc<10?"pilot":argv[9];
    const bool other=argc==11;
    if(other && (bots!=1 || humans!=1 || std::string_view(argv[10])!="other"))usage();
    if(humans+bots>ml::MaxPlayers || first>std::numeric_limits<std::uint32_t>::max()-(count-1) ||
       (style!="pilot" && style!="paced" && !((style=="idle" || style=="park") && depth==1)))usage();
    std::cout<<"seed,tier,kit,humans,bots,botMask,requested,style,depth,map,result,sector,sectors,starts,"
               "wins,taken,ticks,live,travel,raid,boss,maxQuiet,stalls,kills,leadKills,humanKills,botKills,"
               "topBotKills,neutralKills,lostKills,extraKills,renown,leadLowPct,leadEndPct,leadDowns,"
               "leadDownTicks,humanDowns,botDowns,humanRescues,boundaryRevives,botRevives,botStarts,"
               "lateKills,lateBotKills,lateClears,lateRenown,lateBotAttackTicks,lateBotDashTicks,"
               "lateBastionKills,lastKillTick,"
               "slot1Kit,slot1Kills,slot2Kit,slot2Kills,slot3Kit,slot3Kills,valid\n";
    bool ok=true;
    for(unsigned i=0;i<count;++i)for(unsigned k=kit;k<(all?6:kit+1);++k) {
        if(!measure({first+i,depth,tier,humans,bots,route,k,style,other})) {
            std::cerr<<"Invalid crew trial for seed "<<first+i<<", kit "<<k<<'\n';
            ok=false;
        }
    }
    return ok && std::cout.flush()?0:1;
}
