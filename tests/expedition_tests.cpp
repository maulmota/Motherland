// Headless coverage for the contract shared by the menu, host and local career.
#include "rewards.hpp"
#include "pilot.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <limits>

using namespace ml;
namespace {
using Commands=std::array<Input,MaxPlayers>;
using enum RunPhase;
void hands() {
    int count=0,seen=0;
    for(int a=0;a<boonCount;++a)for(int b=0;b<boonCount;++b)for(int c=0;c<boonCount;++c){
        if(a==b || b==c || a==c)continue;
        std::array<Boon,3> hand{Boon(a),Boon(b),Boon(c)};
        assert(cardRisk(hand,-1)==-1 && cardRisk(hand,3)==-1);
        int mask=0;
        for(int i=0;i<3;i++) {
            const auto risk=cardRisk(hand,i);
            assert(risk>=0 && risk<contractCount && *riskName(risk) && *riskText(risk));
            assert(risk!=1 || hand[i]!=Boon::Slipstream);
            assert(risk!=2 || (hand[i]!=Boon::Carapace && hand[i]!=Boon::BloodRoot && hand[i]!=Boon::Reclaim && hand[i]!=Boon::Lifeline));
            mask|=1<<risk;
        }
        assert(std::popcount(unsigned(mask))==3);
        seen|=mask;
        ++count;
    }
    assert(seen==(1<<contractCount)-1);
    assert(count==boonCount*(boonCount-1)*(boonCount-2));
    std::printf("%d conflict-free hands\n",count);
}
void growth(){
    constexpr auto cap=std::numeric_limits<std::uint32_t>::max();
    assert(hpPercent(1,Difficulty::Story)==80 && attackPercent(1,Difficulty::Cataclysm)==230);
    constexpr int attacks[][4]={{65,72,93,100},{100,112,148,160},{160,184,256,272},{230,264,366,386}};
    for(int t=0;t<4;++t) {
        const Difficulty tier=Difficulty(t);
        int i=0;
        for(unsigned depth:{1u,2u,5u,6u}) {
            assert(attackPercent(depth,tier)==attacks[t][i]);
            ++i;
        }
        assert(attackPercent(0,tier)==attackPercent(1,tier));
        assert(attackPercent(cap,tier)==attackPercent(101,tier));
        for(unsigned depth=2;depth<=101;++depth) {
            assert(attackPercent(depth,tier)>attackPercent(depth-1,tier));
            if(t)assert(attackPercent(depth,tier)>attackPercent(depth,Difficulty(t-1)));
        }
    }
    static_assert(stackDepth(3)==0 && stackDepth(4)==1 && stackDepth(23)==20 && stackDepth(cap)==20);
    static_assert(hpPercent(3)==136 && hpPercent(4)==159 && hpPercent(5)==182);
    static_assert(attackPercent(7)==174 && attackPercent(23)==398);
    static_assert(hpPercent(7,Difficulty::Story)==166 && attackPercent(7,Difficulty::Story)==107);
    for(unsigned depth=1;depth<=101;++depth){
        assert(hpPercent(depth,Difficulty::Insane)==hpPercent(depth,Difficulty::Cataclysm));
        assert(attackPercent(depth,Difficulty::Insane)==attackPercent(depth,Difficulty::Cataclysm));
    }
    assert(renownPercent(2,Difficulty::Onslaught)==162 && renownPercent(2,Difficulty::Cataclysm)==210);
    assert(sectorReward(1,false,4,Difficulty::Cataclysm)==39 && sectorReward(1,true,-1,Difficulty::Story)==32);
    assert(sectorReward(cap,true,5,Difficulty::Cataclysm)==2100105);
    assert(hpPercent(1)==100 && attackPercent(1)==100 && renownPercent(1)==100);
    assert(hpPercent(2)==118 && attackPercent(2)==112 && renownPercent(2)==120);
    assert(bankReward(cap-1,2)==cap && bankReward(8,9)==17);
    assert(sectorReward(1,false,-1)==15 && sectorReward(1,true,-1)==40);
    assert(sectorReward(1,false,2)==23 && sectorReward(1,true,1)==60);
    assert(sectorReward(cap,true,2)==1200060 && sectorReward(cap,false,-1)==300015);
    for(unsigned seed:{0u,1u,24017u,24020u,cap}) {
        unsigned last=seed;
        for(unsigned i=1;i<=4096;++i){
            auto current=districtSeed(seed,i);
            if(i==1)assert(current==seed);
            else assert(unsigned(themeFor(current))==(1u+unsigned(themeFor(last)))%themeCount);
            if(i>themeCount)assert(current!=districtSeed(seed,i-themeCount));
            last=current;
        }
    }
}
void ledger(){
    State s{};s.runSeed=24017;s.depth=1;s.phase=Choice;
    const Diver d=Diver::Sable;
    auto& p=s.players[1];p.active=true;p.diver=d;
    Career career;
    Rewards r;
    assert(!r.collect(s,1,career));r.enter(s,1,false,false);
    assert(!r.collect(s,1,career));
    p.renown=15;assert(!r.collect(s,0,career));
    assert(r.collect(s,1,career));assert(!r.collect(s,1,career));
    r.enter(s,1,true,false);assert(!r.collect(s,1,career));
    p.renown=60;assert(r.collect(s,1,career));
    assert(career.earned(d)==60 && career.clears(d)==0);
    // A live crossing can outrun the reliable result on a different channel.
    s.phase=Combat;s.depth=2;s.seed=districtSeed(s.runSeed,2);p.renown=100;
    r.enter(s,1,false,true);assert(r.collect(s,1,career));assert(!r.collect(s,1,career));
    assert(career.earned(d)==100 && career.unlocked(d) && career.bestDepth(d)==1 && career.clears(d)==1);
    p.renown=118;s.phase=Choice;
    assert(r.collect(s,1,career));assert(career.bestDepth(d)==2 && career.earned(d)==118);
    s.phase=Defeat;assert(!r.collect(s,1,career));
    // Starting again, even on the same explicit route, is a fresh receipt.
    s.depth=1;s.phase=Combat;p.renown=0;
    r.enter(s,1,false,false);
    s.phase=Victory;p.renown=100;
    assert(r.collect(s,1,career));assert(!r.collect(s,1,career));
    assert(career.earned(d)==218 && career.clears(d)==2);
    p.renown=100;s.depth=2;s.phase=Combat;
    r.enter(s,1,false,true);assert(!r.collect(s,1,career));p.renown+=18;
    assert(r.collect(s,1,career));assert(career.clears(d)==2 && career.earned(d)==236);
    p.active=false;r.enter(s,1,true,false);assert(!r.collect(s,1,career));
    s.players[2].active=true;s.players[2].diver=Diver::Rook;
    r.enter(s,2,false,false);
    s.players[2].renown=std::numeric_limits<std::uint32_t>::max();
    assert(r.collect(s,2,career));
    assert(career.earned(Diver::Rook)==200 && career.earned(Diver::Vesper)==0);
}
void rejoin(){
    constexpr Party team{Diver::Vesper,Diver::Sable};
    constexpr auto d=team[1];
    auto map=generateMap(24017);
    Sim sim(map,team[0]);
    sim.setRoster(3,0,team);
    const auto& s=sim.state;
    Career profile;
    Rewards guest;
    guest.enter(s,1,false,false,7);
    for(int frame=0;frame<24000 && s.phase!=Victory;++frame) {
        guest.collect(s,1,profile);
        sim.step({autopilot(s,map,0,15),autopilot(s,map,1,15)});
    }
    // The client stops receiving just before the boss pays. The host
    // carries its still-active seat and detects the disconnect in depth 2.
    assert(s.phase==Victory && s.grid.taken==15 && s.players[1].renown==140);
    assert(profile.earned(d)==100 && !profile.clears(d));
    auto paid=guest,late=guest;
    auto paidProfile=profile,lateProfile=profile;
    assert(paid.collect(s,1,paidProfile));
    assert(sim.nextDistrict(map));
    sim.setRoster(1);
    sim.step({});
    sim.setRoster(3,2,team);
    assert(s.depth==2 && s.players[1].renown==140 && s.players[1].diver==d);

    // A local session in between uses its own receipt, even on the same seed.
    State solo{};
    solo.runSeed=s.runSeed;
    solo.players[0].active=true;
    solo.players[0].diver=d;
    Rewards local;
    local.enter(solo,0,false,false);
    solo.players[0].renown=15;
    assert(local.collect(solo,0,profile));
    guest.enter(s,1,true,false,8);
    assert(guest.collect(s,1,profile) && !guest.collect(s,1,profile));
    assert(profile.earned(d)==155 && profile.clears(d)==1 && profile.bestDepth(d)==1);
    paid.enter(s,1,true,false,8);
    assert(!paid.collect(s,1,paidProfile) && paidProfile.earned(d)==140 && paidProfile.clears(d)==1);
    // The first restored packet can already include another sector. Split
    // the known boss price from the new reward, then ignore retransmits.
    auto packet=s;
    packet.phase=Choice;
    packet.players[1].renown+=18;
    late.enter(packet,1,true,false,8);
    assert(late.collect(packet,1,lateProfile) && !late.collect(packet,1,lateProfile));
    assert(lateProfile.earned(d)==158 && lateProfile.clears(d)==1 && lateProfile.bestDepth(d)==2);
    assert(guest.collect(packet,1,profile) && profile.earned(d)==173 && profile.clears(d)==1);
}

void lostAtGuardian(){
    constexpr Party team{Diver::Vesper,Diver::Sable};
    auto map=generateMap(24017);
    Sim sim(map,team[0]);
    sim.setRoster(3,0,team);
    const auto& s=sim.state;
    Rewards receipt;
    Career career;
    receipt.enter(s,1,false,false,5);
    while(s.tick<24000 && !(bossFight(s) && s.phase==Combat)) {
        sim.step({autopilot(s,map,0,15),autopilot(s,map,1,15)});
        receipt.collect(s,1,career);
    }
    const auto before=s.players[1];
    assert(before.renown==100 && career.earned(team[1])==100 && !career.clears(team[1]));
    const auto lostAt=s.tick;
    sim.setRoster(1,0,team,0,2);
    while(s.phase==Combat && s.tick-lostAt<guestReservationTicks){
        assert(!s.players[1].active);
        sim.step({autopilot(s,map,0,15)});
    }
    assert(s.phase==Victory && s.tick-lostAt<guestReservationTicks);
    assert(s.players[0].renown==140 && !s.players[1].active);
    assert(sim.nextDistrict(map) && !s.players[1].active);
    sim.setRoster(3,2,team);
    const auto& p=s.players[1];
    assert(p.active && p.level==1 && p.hp==p.maxHp && p.renown==before.renown);
    assert(p.boons==before.boons && p.bonusRanks==before.bonusRanks);
    assert(p.ultimate==before.ultimate && p.element==before.element);
    assert(p.invuln>=1.1f && map.walkable(p.pos));
    receipt.enter(s,1,true,false,6,{false,true});
    assert(!receipt.collect(s,1,career) && !career.clears(team[1]));
    while(s.tick<6000 && s.phase!=Choice){
        sim.step({autopilot(s,map,0,15),autopilot(s,map,1,15)});
        receipt.collect(s,1,career);
    }
    assert(s.phase==Choice && p.renown>before.renown && career.earned(team[1])==p.renown);
    assert(!receipt.collect(s,1,career) && !career.clears(team[1]));
    std::printf("Guardian loss at %u renown, next district %u, first sector %u, absent clears 0.\n",
                before.renown,before.renown,p.renown);
}

void delayedRaidPayout(){
    // The last site paid before the host removed us, but the guest did not
    // see it. The party then won the guardian while our seat was vacant.
    for(bool crossed:{false,true}){
        State s{};
        s.runSeed=24017;s.depth=1;s.room=RoomCount-1;
        s.grid.raid=true;
        auto& p=s.players[1];
        p.active=true;p.diver=Diver::Sable;
        Career profile;
        Rewards receipt;
        receipt.enter(s,1,false,false,7);
        p.renown=90;
        assert(receipt.collect(s,1,profile));
        p.renown+=raidReward(1);
        s.grid.raid=false;
        if(crossed){s.room=0;s.depth=2;}
        else s.phase=Victory;
        const MissedClears away{!crossed,crossed};
        receipt.enter(s,1,true,false,crossed?8:7,away);
        assert(receipt.collect(s,1,profile) && !receipt.collect(s,1,profile));
        assert(profile.earned(p.diver)==100 && profile.clears(p.diver)==0);
        receipt.enter(s,1,true,false,crossed?8:7,away);
        assert(!receipt.collect(s,1,profile) && !profile.clears(p.diver));
        if(!crossed){
            s.depth=2;s.room=0;s.phase=Combat;
            receipt.enter(s,1,false,true,8,{false,true});
        }
        s.room=RoomCount-1;s.phase=Victory;
        p.renown+=sectorReward(2,true,-1);
        assert(receipt.collect(s,1,profile) && profile.clears(p.diver)==1);
    }
}

void reservationLimits(){
    for(int mode=0;mode<5;++mode){
        auto map=generateMap(24017);
        Sim sim(map);sim.setRoster(3);
        auto& s=sim.state;
        s.players[1].renown=57;
        sim.setRoster(1,0,{},0,mode==0?0:2);
        s.tick=mode==1?guestReservationTicks:guestReservationTicks-1;
        s.phase=Victory;
        assert(sim.nextDistrict(map) && !s.players[1].active);
        if(mode==2)sim.step({});
        if(mode==3){
            s.phase=Victory;
            assert(sim.nextDistrict(map) && !s.players[1].active);
        }
        sim.setRoster(3,2);
        assert(s.players[1].renown==(mode==4?57u:0u));
    }
    auto map=generateMap(24017);
    Sim sim(map);sim.setRoster(3);
    auto& p=sim.state.players[1];
    p.invuln=0;
    for(int i=0;i<3;++i){
        sim.setRoster(1,0,{},0,i?2:0);
        sim.state.tick+=120;
        sim.setRoster(3,2);
        assert(i==1 ? p.invuln>=1.1f : p.invuln==0);
    }
    p.hp=0;p.action=Action::Down;
    sim.setRoster(1,0,{},0,2);
    sim.setRoster(3,2);
    assert(p.hp==0 && p.action==Action::Down && p.invuln==0);
}

void carriedRanks(){
    constexpr Party team{Diver::Vesper,Diver::Sable};
    constexpr auto variants=seatKits(1,true,3);
    for(unsigned seed=24017;seed<24065;++seed){
        auto a=generateMap(districtSeed(seed,4)),b=a;
        Sim stayed(a,team[0],false,4,seed,0,Difficulty::Story);
        Sim lost(b,team[0],false,4,seed,0,Difficulty::Story);
        for(Sim* sim:{&stayed,&lost}){
            sim->setRoster(3,0,team,variants);
            sim->state.phase=Victory;
        }
        const auto old=lost.state.players[1];
        if(!std::any_of(std::begin(imprintPairs),std::end(imprintPairs),
                        [&](const auto& pair){return pair.active(old.boons);}))continue;
        assert(boonTotal(old)==12);
        if(std::popcount(old.boons)==boonTotal(old))continue;
        lost.setRoster(1,0,team,variants,2);
        assert(stayed.nextDistrict(a) && lost.nextDistrict(b) && !lost.state.players[1].active);
        lost.setRoster(3,2,team,variants);
        const auto& restored=lost.state.players[1];
        assert(restored.boons==old.boons && restored.bonusRanks==old.bonusRanks);
        assert(restored.hp==old.maxHp && restored.maxHp==old.maxHp && restored.reach==old.reach);
        assert(restored.renown==old.renown);
        assert(restored.diver==team[1] && restored.tune==3 && restored.alternate);
        auto firstOffer=[](Sim& sim,const Map& map){
            const auto& s=sim.state;
            while(s.tick<6000 && s.phase==Combat)
                sim.step({autopilot(s,map,0),autopilot(s,map,1)});
            assert(s.phase==Choice && s.players[1].choosing);
        };
        firstOffer(stayed,a);firstOffer(lost,b);
        const auto& live=stayed.state.players[1];
        assert(restored.choices==live.choices && restored.bonusRanks==live.bonusRanks && restored.boons==live.boons);
        assert(restored.boons==old.boons && restored.bonusRanks==old.bonusRanks);
        return;
    }
    assert(false && "no linked build with repeated cards found");
}

void admissions(){
    State s{};
    s.runSeed=24017;
    auto& p=s.players[1];
    p.active=true;p.diver=Diver::Rook;
    Rewards old;
    Career c;
    old.enter(s,1,false,false,3);
    p.renown=60;
    assert(old.collect(s,1,c));
    // A stale report inside the same ticket must never rewind the receipt.
    p.renown=15;
    old.enter(s,1,true,false,3);
    p.renown=60;
    assert(!old.collect(s,1,c));
    // A fresh admission or an unrelated 'resumed' indicator cannot pay
    // the balance it reports. Subsequent rewards remain eligible.
    auto baseline=[&](int slot,bool resumed,unsigned epoch) {
        auto receipt=old;
        Career fresh;
        auto& actor=s.players[slot];
        actor.renown=100;
        receipt.enter(s,slot,resumed,false,epoch);
        assert(!receipt.collect(s,slot,fresh) && receipt.credited()==100);
        actor.renown+=15;
        assert(receipt.collect(s,slot,fresh) && fresh.earned(actor.diver)==15);
    };
    baseline(1,false,3); // unrelated admission with the same explicit seed
    baseline(1,true,4);  // host restarted the same seed
    s.players[2]=p;
    baseline(2,true,3);
    p.diver=Diver::Sable;
    baseline(1,true,3);
    p.diver=Diver::Rook;
    ++s.runSeed;
    baseline(1,true,3);
    --s.runSeed;
    s.difficulty=Difficulty::Story;
    baseline(1,true,3);
    s.difficulty=Difficulty::Standard;
    s.depth=2;
    baseline(1,true,2); // old host epoch paired with a later depth
    baseline(1,true,3); // no host transition
    s.depth=3;
    baseline(1,true,5); // no receipt for the intervening district
}

void receiptLimits(){
    constexpr auto cap=std::numeric_limits<std::uint32_t>::max();
    constexpr auto d=Diver::Sable;
    for(auto difficulty:{Difficulty::Standard,Difficulty::Cataclysm}) {
        State s{};
        s.depth=4;s.difficulty=difficulty;s.room=RoomCount-1;
        auto& p=s.players[1];
        p.active=true;p.diver=d;
        const auto maximum=4u*sectorReward(4,false,0,difficulty)+sectorReward(4,true,0,difficulty)
                           +4u*raidReward(4,difficulty)+4u*5u;
        const auto bonus=blackoutReward(4,difficulty);
        if(difficulty==Difficulty::Standard)assert(bonus==64);
        auto check=[&](RunPhase phase,unsigned relays,bool crossing,unsigned expected) {
            auto packet=s;
            Career profile;
            Rewards receipt;
            receipt.enter(packet,1,false,false,2);
            packet.players[1].renown=cap;
            packet.phase=phase;
            if(crossing) {
                packet.depth=5;
                packet.room=0;
                receipt.enter(packet,1,false,true,19);
            } else {
                packet.grid.taken=15;
                packet.grid.relays=std::uint8_t(relays);
            }
            assert(receipt.collect(packet,1,profile) && !receipt.collect(packet,1,profile));
            assert(receipt.credited()==cap && profile.earned(d)==expected);
            assert(profile.bestDepth(d)==4 && profile.clears(d)==unsigned(crossing || phase==Victory));
        };
        check(Combat,0,true,maximum+bonus);
        check(Victory,1,false,maximum);
        check(Combat,3,false,maximum);
        check(Victory,3,false,maximum+bonus);
        // Near saturation, only the representable increase can be earned.
        Rewards receipt;
        Career profile;
        p.renown=cap-3;
        receipt.enter(s,1,false,false);
        p.renown=bankReward(p.renown,bonus);
        s.phase=Victory;
        assert(receipt.collect(s,1,profile) && !receipt.collect(s,1,profile));
        assert(profile.earned(d)==3 && profile.clears(d)==1 && receipt.credited()==cap);
    }
}
void blackoutReceipt(){
    constexpr unsigned seed=24017;
    const auto d=Diver::Vesper;
    for(unsigned relays:{1u,3u}) {
        auto map=generateMap(districtSeed(seed,4));
        Sim sim(map,d,false,4,seed);
        auto& s=sim.state;
        // The last hit has landed. Let the host settle the fight, pay
        // the boss and carry the crew exactly as in a normal crossing.
        s.room=RoomCount-1;
        s.wave=s.waveTotal=1;
        s.enemyCount=s.remaining=s.reinforcements=s.hazardCount=0;
        s.grid.taken=15;
        s.grid.relays=1;
        Rewards received,missed;
        Career first,second;
        received.enter(s,0,false,false);
        missed.enter(s,0,false,false);
        s.grid.relays=std::uint8_t(relays);
        for(int tick=0;tick<40 && s.phase!=Victory;++tick)sim.step({});
        const auto expected=relays==3?128u:64u;
        assert(s.phase==Victory && s.players[0].renown==expected);
        assert(received.collect(s,0,first));
        assert(sim.nextDistrict(map));
        received.enter(s,0,false,true);
        // The last relay cut, victory and opening waves may all be lost.
        auto packet=s;
        packet.room=1;
        missed.enter(packet,0,true,false);
        assert(!received.collect(s,0,first) && missed.collect(packet,0,second));
        for(const auto* profile:{&first,&second})
            assert(profile->earned(d)==expected && profile->clears(d)==1 && profile->bestDepth(d)==4);
    }
}
void expedition(Diver d,bool alt,unsigned seed,int card,Difficulty tier=Difficulty::Standard){
    Map map=generateMap(seed);Sim sim(map,d,alt,1,seed,0,tier);
    auto& s=sim.state;
    auto& p=s.players[0];
    Career lifetime;
    Rewards receipt;
    receipt.enter(s,0,false,false);
    assert(!sim.nextDistrict(map));
    std::uint32_t carry=0,earned=0;
    std::array<int,boonCount> ranks{};
    int total=0;
    auto checkInstalled=[&](){
        assert(p.boons==carry && boonTotal(p)==total);
        for(int i=0;i<boonCount;++i)assert(boonRank(p,Boon(i))==ranks[i]);
        const int life=boonValue(Boon::Carapace,ranks[int(Boon::Carapace)]);
        const int reach=boonValue(Boon::Longwave,ranks[int(Boon::Longwave)]);
        assert(p.maxHp==diverHp(d)+life);
        assert(std::abs(p.reach-diverReach(d)-.01f*reach)<.001f);
    };
    for(unsigned depth=1;depth<=4;++depth){
        assert(map.seed==districtSeed(seed,depth) && map.seed==s.seed && s.runSeed==seed && s.depth==depth);
        assert(p.active && p.risk<0 && p.diver==d && p.alternate==alt && p.renown==earned);
        assert(s.tick==0 && s.phase==Combat && s.room==0 && p.level==1 && !p.choosing && !p.redrawn);
        assert(p.hp==p.maxHp && total==4*int(depth-1));
        checkInstalled();
        unsigned picks=0;
        int risk=-1;
        for(int i=0;i<30000 && s.phase!=Victory && s.phase!=Defeat;++i){
            Commands inputs{};
            inputs[0]=autopilot(s,map,0);
            if(s.phase==Choice){
                assert(p.choosing && p.risk==risk);
                checkInstalled();
                const auto hand=p.choices;
                assert(hand[2]>=Boon::Detonator);
                for(auto b:hand)assert(b<Boon::Count && !boonMaxed(p,b));
                Commands bad{};bad[0].choice=7;sim.step(bad);
                assert(s.phase==Choice && p.choices==hand && p.choosing && p.risk==risk);
                checkInstalled();
                int index=card<0?0:int((unsigned(card)+picks)%3);
                if(tier==Difficulty::Story)
                    for(int j=0;j<3;++j)if(ranks[int(hand[j])]){index=j;break;}
                carry|=1u<<unsigned(hand[index]);
                ++ranks[int(hand[index])];
                ++total;
                if(card>=0 && risk<0)risk=cardRisk(hand,index);
                // A second request cannot overwrite the accepted contract.
                inputs[0].choice=std::int8_t(index+(card>=0?3:0));++picks;
            }
            const auto phase=s.phase;
            sim.step(inputs);
            if(phase==Choice){assert(!p.choosing);checkInstalled();}
            if(phase!=s.phase && (s.phase==Choice || s.phase==Victory))
                earned+=sectorReward(depth,s.phase==Victory,risk,tier);
            assert(p.renown==earned && p.risk==risk);
            assert(p.ultimate>=0 && p.ultimate<=100);
            receipt.collect(s,0,lifetime);
            assert(lifetime.earned(d)==earned && !receipt.collect(s,0,lifetime));
        }
        if(s.phase==Defeat && depth>1 && tier!=Difficulty::Story){assert(!sim.nextDistrict(map));break;}
        assert(s.phase==Victory && picks==4);
        checkInstalled();
        assert(lifetime.clears(d)==depth && lifetime.bestDepth(d)==depth);
        if(depth==1 && tier==Difficulty::Standard)
            assert(p.renown==(card>=0?144u:100u) && lifetime.unlocked(d));
        auto charge=p.ultimate;auto circuit=p.element;
        assert(sim.nextDistrict(map));
        receipt.enter(s,0,false,true);assert(!receipt.collect(s,0,lifetime));
        assert(p.ultimate==charge && p.element==circuit);
        checkInstalled();
    }
    if(tier==Difficulty::Story)assert(total==16 && std::popcount(p.boons)<total);
}
}
int main(){
    hands();growth();ledger();rejoin();lostAtGuardian();delayedRaidPayout();reservationLimits();carriedRanks();
    admissions();receiptLimits();blackoutReceipt();
    expedition(Diver::Rook,false,24017,-1,Difficulty::Story);
    int runs=1;
    for(int id=0;id<3;++id)for(bool alt:{false,true})for(int card=-1;card<=2;++card) {
        expedition(Diver(id),alt,24018u+unsigned(card),card);++runs;
    }
    std::printf("%d expeditions across every kit, seed family and contract lane passed\n",runs);
}
