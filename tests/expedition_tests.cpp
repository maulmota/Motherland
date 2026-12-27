// Headless coverage for the contract shared by the menu, host and local career.
#include "rewards.hpp"
#include "pilot.hpp"
#include <array>
#include <bit>
#include <cassert>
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
    assert(hpPercent(1,Difficulty::Story)==80 && attackPercent(1,Difficulty::Cataclysm)==135);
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
            else assert(unsigned(themeFor(current))==(1u+unsigned(themeFor(last)))%4u);
            if(i>4)assert(current!=districtSeed(seed,i-4));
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
    s.depth=1;s.phase=Victory;p.renown=100;
    r.enter(s,1,false,false);assert(r.collect(s,1,career));assert(!r.collect(s,1,career));
    assert(career.earned(d)==218 && career.clears(d)==2);
    p.renown=100;s.depth=2;s.phase=Combat;
    r.enter(s,1,false,true);assert(!r.collect(s,1,career));p.renown+=18;
    assert(r.collect(s,1,career));assert(career.clears(d)==2 && career.earned(d)==236);
    p.active=false;r.enter(s,1,true,false);assert(!r.collect(s,1,career));
    s.players[2].active=true;s.players[2].diver=Diver::Rook;s.players[2].renown=std::numeric_limits<std::uint32_t>::max();
    r.enter(s,2,false,false);assert(r.collect(s,2,career));
    assert(career.earned(Diver::Rook)==180 && career.earned(Diver::Vesper)==0);
}
void expedition(Diver d,bool alt,unsigned seed,int card){
    Map map=generateMap(seed);Sim sim(map,d,alt);
    auto& s=sim.state;
    auto& p=s.players[0];
    Career lifetime;
    Rewards receipt;
    receipt.enter(s,0,false,false);
    assert(!sim.nextDistrict(map));
    std::uint32_t carry=0,earned=0;
    for(unsigned depth=1;depth<=3;++depth){
        assert(map.seed==districtSeed(seed,depth) && map.seed==s.seed && s.runSeed==seed && s.depth==depth);
        assert(p.active && p.risk<0 && p.diver==d && p.alternate==alt && p.renown==earned);
        assert(s.tick==0 && s.phase==Combat && s.room==0 && p.level==1 && p.boons==carry);
        assert(p.hp==p.maxHp && p.hp==diverHp(d)+((carry&(1u<<int(Boon::Carapace)))?35.f:0.f));
        assert(std::abs(p.reach-(diverReach(d)+((carry&(1u<<int(Boon::Longwave)))?.9f:0.f)))<.001f);
        std::uint32_t installed=0;
        unsigned picks=0;
        int risk=-1;
        for(int i=0;i<30000 && s.phase!=Victory && s.phase!=Defeat;++i){
            Commands inputs{};
            inputs[0]=autopilot(s,map,0);
            if(s.phase==Choice){
                assert(p.choosing && p.risk==risk);
                for(auto b:p.choices)assert(!(p.boons&(1u<<unsigned(b))));
                const auto hand=p.choices;
                assert(hand[2]>=Boon::Detonator);
                Commands bad{};bad[0].choice=6;sim.step(bad);
                assert(s.phase==Choice && p.choices==hand && p.choosing && p.risk==risk);
                const int index=card<0?0:int((unsigned(card)+picks)%3);
                installed|=1u<<unsigned(hand[index]);
                if(card>=0 && risk<0)risk=cardRisk(hand,index);
                // A second request cannot overwrite the accepted contract.
                inputs[0].choice=std::int8_t(index+(card>=0?3:0));++picks;
            }
            const auto phase=s.phase;
            sim.step(inputs);
            if(phase!=s.phase && (s.phase==Choice || s.phase==Victory))
                earned+=sectorReward(depth,s.phase==Victory,risk);
            assert(p.renown==earned && p.risk==risk);
            assert(p.ultimate>=0 && p.ultimate<=100);
            receipt.collect(s,0,lifetime);
            assert(lifetime.earned(d)==earned && !receipt.collect(s,0,lifetime));
        }
        if(s.phase==Defeat && depth>1){assert(!sim.nextDistrict(map));break;}
        assert(s.phase==Victory && picks==4 && std::popcount(installed)==4);
        assert(p.boons==(installed|carry) && !(carry&installed));
        assert(lifetime.clears(d)==depth && lifetime.bestDepth(d)==depth);
        if(depth==1)assert(p.renown==(card>=0?144u:100u) && lifetime.unlocked(d));
        auto charge=p.ultimate;auto circuit=p.element;
        assert(sim.nextDistrict(map));
        receipt.enter(s,0,false,true);assert(!receipt.collect(s,0,lifetime));
        carry=installed;
        assert(p.boons==carry && p.ultimate==charge && p.element==circuit);
    }
}
}
int main(){
    hands();growth();ledger();
    int runs=0;
    for(int id=0;id<3;++id)for(bool alt:{false,true})for(int card=-1;card<=2;++card) {
        expedition(Diver(id),alt,24018u+unsigned(card),card);++runs;
    }
    std::printf("%d expeditions across every kit, seed family and contract lane passed\n",runs);
}
