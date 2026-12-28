// Generated maps, the public simulation, a real loopback lobby and in-memory
// profiles. No synthetic seat masks are written into the simulation state.
#include "dedicated.hpp"
#include "pilot.hpp"
#include "rewards.hpp"
#include <array>
#include <bit>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <thread>

namespace {
using namespace ml;
using Commands=std::array<Input,MaxPlayers>;
using enum RunPhase;
constexpr unsigned seed=24017;
constexpr Party party{Diver::Vesper,Diver::Sable,Diver::Rook,Diver::Rook};
constexpr auto story=Difficulty::Story;
int active(const State& s){
    int mask=0;
    for(int i=0;i<MaxPlayers;++i)if(s.players[i].active)mask|=1<<i;
    return mask;
}
void seats(const State& s,int humans,int bots){
    assert(!(humans&bots) && s.bots==bots && active(s)==(humans|bots));
}
void sameKit(const Player& a,const Player& b){
    assert(a.active && b.active && a.diver==b.diver && a.alternate==b.alternate && a.tune==b.tune);
    assert(a.mutation==b.mutation && a.reactor==b.reactor && a.scrap==b.scrap);
    assert(a.boons==b.boons && a.renown==b.renown && a.ultimate==b.ultimate);
}
Commands play(const State& s,const Map& map,std::uint8_t roads=0){
    Commands in{};
    for(int i=0;i<MaxPlayers;++i)if(s.players[i].active && !(s.bots&(1<<i)))
        in[i]=autopilot(s,map,i,roads);
    return in;
}
void reach(Sim& sim,const Map& map,RunPhase phase){
    const auto& s=sim.state;
    for(int t=0;t<24000 && s.phase!=phase && s.phase!=Defeat;++t)sim.step(play(s,map));
    assert(s.phase==phase);
}

void recruitment(){
    auto map=generateMap(seed);
    for(int lead=0;lead<diverCount;++lead)for(int ally=0;ally<diverCount-1;++ally){
        Sim squad(map,Diver(lead));
        squad.setBots(1,ally);
        assert(squad.state.players[3].diver==diverPartner(Diver(lead),ally));
        assert(squad.state.players[3].diver!=Diver(lead));
    }
    for(int lead=0;lead<3;++lead)for(bool other:{false,true}){
        const auto wanted=Diver((lead+(other?2:1))%3);
        const auto reserve=Diver((lead+(other?1:2))%3);
        Sim sim(map,Diver(lead),false,1,seed,0,story);
        sim.setBots(1,other);
        const auto& s=sim.state;
        seats(s,1,8);
        assert(s.players[3].diver==wanted);
        // Guests may double a role. An existing helper keeps their gear.
        sim.setRoster(3,0,{Diver(lead),wanted});
        seats(s,3,8);
        assert(s.players[3].diver==wanted);
        Sim fresh(map,Diver(lead),false,1,seed,0,story);
        fresh.setRoster(3,0,{Diver(lead),wanted});
        fresh.setBots(1,other);
        seats(fresh.state,3,8);
        assert(fresh.state.players[3].diver==reserve);
        Sim trio(map,Diver(lead));
        trio.setBots(2,other);
        seats(trio.state,1,12);
        assert(trio.state.players[3].diver==Diver((lead+1)%3));
        assert(trio.state.players[2].diver==Diver((lead+2)%3));
    }
    Sim campaign(map,Diver::Vesper,false,1,seed,0,story);
    campaign.setBots(1,true);
    reach(campaign,map,Victory);
    const auto expert=campaign.state.players[3];
    assert(expert.diver==Diver::Sable && expert.kills>0);
    assert(campaign.nextDistrict(map));
    seats(campaign.state,1,8);
    sameKit(expert,campaign.state.players[3]);
}

void dedicatedStart(){
    using namespace std::chrono_literals;
    using Clock=DedicatedRun::Clock;
    const auto map=generateMap(seed);
    Net host,one,two;
    assert(host.host(0,{},true,true,2));
    auto time=Clock::now();
    DedicatedRun run(host,map,time,story,3);
    const auto& s=run.state();
    auto tick=[&]{
        host.poll();
        time+=16ms;
        assert(run.tick(time)==DedicatedRun::Status::Running);
        one.poll();two.poll();
    };
    auto pump=[&](auto ready){
        const auto end=Clock::now()+5s;
        while(!ready()){
            assert(Clock::now()<end);
            tick();
            std::this_thread::sleep_for(1ms);
        }
    };
    for(int i=0;i<5;++i)tick();
    seats(s,0,0);
    assert(!run.started() && !s.tick && !run.peakParty());
    State view{};
    assert(one.join("127.0.0.1",host.port(),host.key(),Diver::Vesper));
    pump([&]{return one.receive(view);});
    seats(s,1,14);seats(view,1,14);
    assert(host.roster()==1 && one.roster()==1 && run.peakParty()==1);
    Input move;
    move.move={1,0};
    one.submit(move);
    pump([&]{return host.stats().commandsReceived>0;});
    assert(!s.tick && !run.started()); // Four actors, only one human.
    one.submit({});
    pump([&]{return host.stats().commandsReceived>1;});
    assert(two.join("127.0.0.1",host.port(),host.key(),Diver::Sable,true,2));
    pump([&]{return two.receive(view);});
    seats(s,3,12);seats(view,3,12);
    assert(!s.tick && !run.started() && two.slot()==1 && two.roster()==3);
    assert(view.players[1].diver==Diver::Sable && view.players[1].alternate && view.players[1].tune==2);
    two.submit(move);
    pump([&]{return run.started();});
    assert(run.peakParty()==2 && s.tick && !host.stats().encodeFailures);
    one.close();two.close();
    pump([&]{return !host.roster();});
    const auto frozen=s.tick;
    for(int i=0;i<12;++i)tick();
    seats(s,0,12);
    assert(s.tick==frozen);
}

void emptyAndSparse(){
    const auto map=generateMap(seed);
    Sim sim(map);
    const auto& s=sim.state;
    sim.setRemoteRoster(0);
    sim.setBots(3);
    for(int i=0;i<120;++i)sim.step({});
    seats(s,0,0);
    assert(!s.tick);
    sim.setRemoteRoster(4,0,party,seatKits(2,true,3));
    seats(s,4,11);
    assert(s.players[2].diver==Diver::Rook && s.players[2].alternate && s.players[2].tune==3);
    sim.step(play(s,map));
    assert(s.tick==1);
    // Slot zero previously belonged to a companion, despite also being a
    // legal first remote seat. A new guest must get their requested loadout.
    sim.setRemoteRoster(5,0,{Diver::Sable},seatKits(0,true,1));
    seats(s,5,10);
    assert(s.players[0].diver==Diver::Sable && s.players[0].alternate && s.players[0].tune==1);
    sim.setRemoteRoster(0);
    sim.step({});
    seats(s,0,10);
    assert(s.tick==1);
}

void dedicatedReturn(){
    for(int allies=1;allies<=3;++allies)for(bool loss:{false,true}){
        const auto map=generateMap(seed);
        Sim sim(map,Diver::Vesper,false,1,0,0,story);
        sim.setRemoteRoster(0);
        sim.setBots(allies);
        sim.setRemoteRoster(1,0,party);
        const auto& s=sim.state;
        reach(sim,map,Choice);
        sim.step(play(s,map));
        assert(s.phase==Travel);
        const auto before=s.players;
        const auto mask=s.bots;
        const auto time=s.tick;
        sim.setRemoteRoster(0,0,{},0,loss?1:0);
        seats(s,0,mask);
        for(int i=0;i<215;++i)sim.step({});
        assert(s.tick==time && !s.eventCount);
        sim.setRemoteRoster(1,1,party);
        seats(s,1,mask);
        for(int i=0;i<MaxPlayers;++i)if(before[i].active){
            assert(before[i].boons && before[i].mutation!=Mutation::None);
            sameKit(before[i],s.players[i]);
            assert(before[i].hp==s.players[i].hp);
        }
    }
}

void tickets(bool dropped){
    const auto map=generateMap(seed);
    Sim sim(map,Diver::Vesper,false,1,0,0,story);
    sim.setBots(3);
    const auto& s=sim.state;
    reach(sim,map,Choice);
    Commands input{};
    for(int i=1;i<MaxPlayers;++i){input[i].choice=4;input[i].deal=3;}
    sim.step(input);
    for(int i=1;i<MaxPlayers;++i){
        const auto& p=s.players[i];
        assert(p.boons && !p.choosing && p.risk<0 && !p.pact && p.mutation!=Mutation::None);
    }
    const auto other=s.players[2];
    const auto bit=std::uint8_t(8),loss=std::uint8_t(dropped?8:0);
    // The occupancy mask never changes here. Ownership does.
    seats(s,1,14);
    sim.setRoster(9,0,party,seatKits(3,true,3));
    seats(s,9,6);
    sameKit(other,s.players[2]);
    const auto& guest=s.players[3];
    assert(guest.diver==Diver::Rook && guest.alternate && guest.tune==3 && guest.choosing);
    assert(!guest.boons && !guest.scrap && !guest.renown && guest.mutation==Mutation::None);
    Rewards oldReceipt;
    Career profile;
    oldReceipt.enter(s,3,false,false,19);
    input={};input[3].choice=4;input[3].deal=1;
    sim.step(input);
    const auto saved=guest;
    assert(saved.mutation==Mutation::Foundry && saved.risk>=0 && saved.boons);
    sim.setRoster(1,0,{},0,loss);
    sim.setBots(3);
    seats(s,1,6);
    sim.step({});
    sim.setRoster(9,bit,{Diver::Vesper,Diver::Vesper,Diver::Vesper,Diver::Sable});
    seats(s,9,6);
    sameKit(guest,saved);
    assert(guest.risk==saved.risk && !guest.choosing);
    // One guest leaves as another takes over an AI seat. A resume in
    // the same host frame must still recover the old guest's private kit.
    sim.setRoster(5,0,party,seatKits(2,true,1),loss);
    seats(s,5,2);
    assert(s.players[2].choosing && !s.players[2].boons && s.players[2].tune==1);
    sim.setRoster(13,bit,party);
    seats(s,13,2);
    sameKit(guest,saved);
    sim.setRoster(1,0,{},0,loss);
    seats(s,1,2);
    const auto clock=s.grid.choiceTicks;
    for(unsigned t=1;t<guestReservationTicks;++t)sim.step({});
    seats(s,1,2);
    assert(s.phase==Choice && s.grid.choiceTicks==clock && s.players[0].choosing);
    sim.step({});
    seats(s,1,14);
    sim.step({});
    assert(guest.active && !guest.alternate && !guest.tune && guest.risk<0 && !guest.renown);
    assert(guest.mutation==diverMod(guest.diver,false) && !guest.choosing);
    sim.step(play(s,map));
    reach(sim,map,Choice);
    assert(guest.renown && guest.diver==saved.diver);
    assert(!oldReceipt.collect(s,3,profile) && !profile.dirty());
    // An expired claim cannot resurrect the old human, or award the bot's
    // earned balance to a replacement, even with a stale resume bit.
    sim.setRoster(9,bit,{Diver::Vesper,Diver::Vesper,Diver::Vesper,Diver::Sable});
    seats(s,9,6);
    assert(guest.diver==Diver::Sable && !guest.renown && !guest.scrap && guest.risk<0);
}

void freshStarts(){
    constexpr int masks[]{0,8,12,14};
    unsigned themes=0;
    for(unsigned n=0;n<4;++n){
        const auto map=generateMap(seed+n);
        themes|=1u<<unsigned(themeFor(map.seed));
        for(int count=0;count<=3;++count){
            Sim sim(map,Diver::Vesper,false,1,0,0,story);
            sim.setBots(count);
            const auto& s=sim.state;
            seats(s,1,masks[count]);
            assert(!s.tick && terminalHoldTicks(s)==raidHoldTicks);
            for(const auto& p:s.players)if(p.active)
                assert(p.hp==p.maxHp && !p.renown && !p.boons && !p.scrap && p.mutation==Mutation::None);
            reach(sim,map,Choice);
            const auto hand=s.players[0].choices;
            const auto timer=s.grid.choiceTicks;
            for(int i=0;i<=timer;++i)sim.step({});
            assert(s.phase==Choice && timer>0 && s.grid.choiceTicks==timer);
            assert(s.players[0].choosing && s.players[0].choices==hand);
            for(int i=1;i<MaxPlayers;++i)if(s.players[i].active)
                assert(!s.players[i].choosing && s.players[i].boons && s.players[i].risk<0);
            sim.step(play(s,map));
            assert(s.phase==Travel && s.room==1);
            sim.setBots(-1);seats(s,1,0);
            sim.setBots(9);seats(s,1,14);
        }
    }
    assert(themes==15);
}

void crossing(bool dropped){
    auto map=generateMap(seed);
    Sim sim(map,party[0],false,1,0,0,story);
    sim.setRoster(3,0,party,seatKits(1,true,2));
    sim.setBots(3);
    const auto& s=sim.state;
    seats(s,3,12);
    reach(sim,map,Victory);
    const auto saved=s.players;
    sim.setRoster(1,0,{},0,dropped?2:0);
    seats(s,1,12);
    assert(sim.nextDistrict(map));
    assert(s.depth==2 && !s.tick);
    for(int i:{0,2,3})sameKit(saved[i],s.players[i]);
    if(dropped){
        // The disconnected human owns the one vacancy through a crossing.
        seats(s,1,12);
        sim.setRoster(3,2);
        seats(s,3,12);
        sameKit(saved[1],s.players[1]);
    }else{
        // A clean ticket was only valid in the old district. Refill now,
        // even if there are no more peer joins or network callbacks.
        seats(s,1,14);
        assert(!s.players[1].renown && !s.players[1].alternate && !s.players[1].tune);
        sim.setRoster(3,2,{Diver::Vesper,Diver::Rook});
        seats(s,3,12);
        assert(s.players[1].diver==Diver::Rook && !s.players[1].renown && !s.players[1].scrap);
    }
}

void naturalRescue(bool respond){
    const auto map=generateMap(seed);
    Sim sim(map,Diver::Sable);
    sim.setBots(2);
    const auto& s=sim.state;
    int downs=0,rescues=0,wait=0;
    bool acknowledged=false;
    for(int t=0;t<3600 && s.phase==Combat;++t){
        const bool down=s.players[0].action==Action::Down;
        Input in{};
        if(respond && rescues==1 && !down && !acknowledged){
            in.interact=true;
            acknowledged=true;
        }
        sim.step({in});
        if(!down && s.players[0].action==Action::Down){++downs;wait=0;}
        if(s.players[0].action==Action::Down){
            ++wait;
            assert(wait<=12*60+2);
        }
        for(int i=0;i<s.eventCount;++i)if(s.events[i].kind==EventKind::Revive && s.events[i].slot==0){
            ++rescues;
            assert(down && s.players[0].hp>0 && s.players[0].invuln>0);
        }
        if(respond && rescues==2)break;
    }
    assert(downs==2 && acknowledged==respond);
    if(respond)assert(rescues==2 && s.phase==Combat);
    else assert(rescues==1 && s.phase==Defeat);
}

void circuit(int count){
    auto map=generateMap(seed);
    Sim sim(map,Diver::Vesper,false,1,0,0,story);
    sim.setBots(count);
    const auto& s=sim.state;
    const auto& host=s.players[0];
    const auto bots=s.bots;
    Rewards live,batch,returning;
    Career profile,delayed,missed;
    std::uint32_t total=0;
    for(unsigned depth=1;depth<=5;++depth){
        assert(s.depth==depth && s.siege==(depth==5));
        assert(s.seed==districtSeed(seed,depth) && std::popcount(unsigned(s.bots))==count);
        live.enter(s,0,false,depth>1);
        batch.enter(s,0,false,depth>1);
        if(s.siege)returning.enter(s,0,false,false,5);
        std::array<Rewards,MaxPlayers> rejected;
        for(int i=1;i<MaxPlayers;++i)rejected[i].enter(s,i,false,false);
        // The last road at depth four opens the optional Arcology.
        for(int tick=0;tick<24000 && s.phase!=Victory && s.phase!=Defeat;++tick){
            sim.step(play(s,map,depth==4?8:0));
            live.collect(s,0,profile);
            if(s.siege && s.phase!=Victory)returning.collect(s,0,missed);
        }
        assert(s.phase==Victory && s.bots==bots && (depth!=4 || blackoutWon(s)));
        const auto normal=4*sectorReward(depth,false,-1,story)+sectorReward(depth,true,-1,story);
        const auto bonus=depth==4?raidReward(depth,story)+blackoutReward(depth,story):depth==5?100u:0u;
        total+=normal+bonus;
        assert(host.renown==total && profile.earned(host.diver)==total && profile.clears(host.diver)==depth);
        // A single late snapshot needs the entire payment, including the
        // flat siege award. Replaying it cannot produce a second clear.
        assert(batch.collect(s,0,delayed));
        assert(!batch.collect(s,0,delayed) && !live.collect(s,0,profile));
        assert(delayed.earned(host.diver)==total && delayed.clears(host.diver)==depth);
        for(int i=1;i<MaxPlayers;++i) {
            if(s.players[i].active)assert(s.players[i].renown==total);
            assert(!rejected[i].collect(s,i,profile) && !rejected[i].credited());
            assert(!live.collect(s,i,profile));
        }
        assert(profile.earned(Diver::Sable)==0 && profile.earned(Diver::Rook)==0);
        const auto saved=s.players;
        if(depth==4)assert(sim.enterArcology(map));
        else assert(sim.nextDistrict(map));
        assert(s.bots==bots && !s.tick && (depth!=5 || !s.siege));
        for(int i=0;i<MaxPlayers;++i)if(saved[i].active)sameKit(saved[i],s.players[i]);
    }

    // A client misses the siege result. Its next snapshot already includes
    // the opening sector. Credit the 100 bonus to depth five exactly once
    // and keep the following sector out of that district's payment.
    assert(s.depth==6 && !missed.clears(host.diver));
    reach(sim,map,Choice);
    returning.enter(s,0,true,false,6);
    assert(returning.collect(s,0,missed) && !returning.collect(s,0,missed));
    assert(missed.earned(host.diver)==4*sectorReward(5,false,-1,story)+
           sectorReward(5,true,-1,story)+100u+sectorReward(6,false,-1,story));
    assert(missed.clears(host.diver)==1 && missed.bestDepth(host.diver)==6);
}
} // namespace

int main(){
    recruitment();
    dedicatedStart();
    emptyAndSparse();
    dedicatedReturn();
    tickets(false);
    tickets(true);
    freshStarts();
    crossing(false);
    crossing(true);
    naturalRescue(false);
    naturalRescue(true);
    for(int n=0;n<=3;++n)circuit(n);
    std::puts("Crew passed: dedicated start, 0-3 companions, tickets, rescue, four districts and siege rewards");
}
