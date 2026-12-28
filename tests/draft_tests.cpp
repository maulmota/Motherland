// Exercise draft changes against the host. Never synthesize an offer in UI.
#include "expedition.hpp"
#include "game.hpp"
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
using Hand=std::array<Boon,3>;
constexpr auto bit(Boon b) {return 1u<<unsigned(b);}
constexpr auto mask(const Hand& h){return bit(h[0])|bit(h[1])|bit(h[2]);}

Map field(unsigned seed) {
    Map m{};
    m.seed=seed;
    m.tiles.fill(Tile::Asphalt);
    for(int i=0;i<RoomCount;++i)m.rooms[i]={{15.f+17*i,33},8};
    m.spawn=m.rooms[0].center;
    return m;
}
void finish(Sim& sim) {
    auto& s=sim.state;
    s.phase=RunPhase::Combat;
    s.enemyCount=s.hazardCount=s.remaining=s.reinforcements=0;
    s.wave=s.waveTotal;
    for(int i=0;i<42 && s.phase==RunPhase::Combat;++i)sim.step({});
    assert(s.phase==RunPhase::Choice);
}
void fresh(const Player& p,std::uint32_t excluded=0) {
    assert(p.choosing);
    for(auto card:p.choices)assert(card<Boon::Count);
    const auto hand=mask(p.choices);
    assert(!(hand&excluded) && std::popcount(hand)==3);
    int eligible=0,offered=0;
    for(int i=0;i<boonCount;++i) {
        const auto b=Boon(i);
        if((excluded&bit(b)) || boonRank(p,b)>=boonCap(b))continue;
        ++eligible;
        offered+=bool(hand&bit(b));
    }
    // No maxed filler may displace an upgrade, even on a redraw.
    assert(offered==std::min(3,eligible));
    for(int i=0;i<3;++i)for(int j=i+1;j<3;++j)
        assert(cardRisk(p.choices,i)!=cardRisk(p.choices,j));
}
void checkBuild(const Player& p,int expected){
    assert(boonTotal(p)==expected);
    int counted=0;
    for(int i=0;i<boonCount;++i){
        const auto b=Boon(i);
        const int rank=boonRank(p,b);
        assert(rank>=0 && rank<=boonCap(b));
        assert(bool(p.boons&bit(b))==(rank!=0));
        assert(p.bonusRanks[i]==std::max(0,rank-1));
        assert(boonPower(p,b)==boonValue(b,rank));
        counted+=rank;
    }
    assert(counted==expected);
    assert(p.maxHp==diverHp(p.diver)+boonPower(p,Boon::Carapace));
    assert(std::abs(p.reach-diverReach(p.diver)-.01f*boonPower(p,Boon::Longwave))<.001f);
}
void checkPick(const Player& before,const Player& after,Boon card){
    const bool capped=boonMaxed(before,card);
    assert(after.boons==(before.boons|bit(card)));
    for(int i=0;i<boonCount;++i){
        const auto b=Boon(i);
        assert(boonRank(after,b)==boonRank(before,b)+int(!capped && b==card));
    }
    checkBuild(after,boonTotal(before)+int(!capped));
    assert(after.renown==bankReward(before.renown,capped?5u:0u));
    assert(after.level==before.level+1);
    assert(!after.choosing);
}
void agency(){
    for(unsigned i=0;i<1024;++i) {
        auto map=field(74123u*i+5);
        Sim sim(map);
        auto& s=sim.state;
        auto& p=s.players[0];
        // Owned cards are legal upgrades. Vary the spread of first ranks.
        const unsigned count=i%(boonCount+1u);
        for(unsigned b=0;b<count;++b)p.boons|=1u<<((i/8u+b*7u)%unsigned(boonCount));
        p.hp=p.maxHp=diverHp(p.diver)+boonPower(p,Boon::Carapace);
        p.reach=diverReach(p.diver)+.01f*boonPower(p,Boon::Longwave);
        s.room=RoomCount-2;p.level=RoomCount-1;
        finish(sim);
        fresh(p);
        const auto seen=mask(p.choices),owned=p.boons;
        const auto bank=p.renown;
        auto bossUseful=[&](){
            constexpr auto poor=bit(Boon::Execute)|bit(Boon::Reclaim)|bit(Boon::Purge)|
                bit(Boon::GravityWell)|bit(Boon::Detonator)|bit(Boon::Brushfire)|bit(Boon::LightningRod)|
                bit(Boon::Shrapnel);
            assert(!(bit(p.choices[0])&poor));
        };
        bossUseful();
        Commands cmd{};
        cmd[0].choice=redrawChoice;
        sim.step(cmd);
        fresh(p,seen);
        bossUseful();
        assert(!(seen&mask(p.choices)) && p.redrawn && p.boons==owned && p.risk<0);
        assert(p.renown==bank && s.grid.choiceTicks==1800);
        const auto last=p.choices;
        sim.step(cmd);sim.step(cmd);
        assert(p.choices==last && p.choosing && s.phase==RunPhase::Choice);
        const auto before=p;
        cmd[0].choice=4;
        sim.step(cmd);
        checkPick(before,p,last[1]);
        assert(p.risk==cardRisk(last,1));
    }
}
void seats(){
    auto map=field(789);
    Sim sim(map);
    sim.setRoster(7);
    auto& s=sim.state;
    finish(sim);
    auto& p=s.players[1];
    const auto old=p.choices,other=s.players[2].choices;
    Commands cmd{};
    cmd[1].choice=redrawChoice;
    cmd[0].choice=1;
    sim.step(cmd);
    assert(s.phase==RunPhase::Choice && s.grid.choiceTicks==1799);
    assert(p.redrawn && !(mask(old)&mask(p.choices)) && p.choosing);
    assert(!s.players[0].redrawn && !s.players[0].choosing && !s.players[2].redrawn);
    assert(s.players[2].choices==other);
    const auto redrawn=p.choices;
    sim.setRoster(5);
    sim.step({});
    sim.setRoster(7,2);
    assert(p.choices==redrawn && p.redrawn && p.choosing);
    sim.step(cmd);
    assert(p.choices==redrawn && s.grid.choiceTicks==1797 && !s.players[0].redrawn);
    cmd[1].choice=2;
    cmd[2].choice=redrawChoice;
    s.grid.choiceTicks=1;
    sim.step(cmd);
    assert(s.phase==RunPhase::Travel && !p.choosing && p.boons==bit(redrawn[2]));
    assert(!s.players[2].redrawn && s.players[2].boons==bit(other[0]));
    finish(sim);
    const auto noMore=p.choices;
    cmd={};cmd[1].choice=redrawChoice;
    sim.step(cmd);
    assert(p.choosing && p.choices==noMore && p.redrawn);
    s.phase=RunPhase::Victory;
    assert(sim.nextDistrict(map));
    assert(!p.choosing && !p.redrawn);
}
void ticketedReturn(){
    auto map=field(74123);
    Sim sim(map,Diver::Vesper,false,1,map.seed,0,Difficulty::Story);
    sim.setRoster(3);
    auto& s=sim.state;
    auto& p=s.players[1];
    Commands in{};in[0].choice=in[1].choice=0;
    for(int j=0;j<12;++j){
        const auto held=p;
        finish(sim);
        fresh(p);
        assert(p.boons==held.boons && p.bonusRanks==held.bonusRanks);
        const auto before=p;
        sim.step(in);
        checkPick(before,p,before.choices[0]);
        if(s.room==RoomCount-1){
            s.phase=RunPhase::Victory;
            assert(sim.nextDistrict(map));
        }
        checkBuild(p,j+1);
    }
    const auto held=p;
    sim.setRoster(1);
    assert(!p.active && !boonTotal(p));
    sim.setRoster(3,2);
    assert(!p.choosing && p.boons==held.boons && p.bonusRanks==held.bonusRanks);
    sim.setRoster(1);
    finish(sim);
    sim.setRoster(3,2); // Missed this offer, but the party is still choosing.
    fresh(p);
    assert(p.renown==held.renown && p.boons==held.boons && p.bonusRanks==held.bonusRanks);
    const auto old=mask(p.choices);
    in[0].choice=-1;in[1].choice=redrawChoice;
    sim.step(in);
    fresh(p,old);
    const auto redrawn=p;
    sim.setRoster(1);sim.step({});sim.setRoster(3,2);
    assert(p.choices==redrawn.choices && p.redrawn && p.choosing);
    in[0].choice=in[1].choice=0;
    sim.step(in);
    checkPick(redrawn,p,redrawn.choices[0]);

    // Leave with a hand pending. The returning diver gets exactly its
    // first card and can still choose from the following sector's hand.
    finish(sim);
    const auto pending=p;
    sim.setRoster(1);
    sim.step(in);
    finish(sim);
    sim.setRoster(3,2);
    fresh(p);
    assert(p.level==3 && p.redrawn && p.renown==pending.renown);
    for(int i=0;i<boonCount;++i)
        assert(boonRank(p,Boon(i))==boonRank(pending,Boon(i))+int(Boon(i)==pending.choices[0]));
    checkBuild(p,14);
    sim.setRoster(1);sim.setRoster(3); // A replacement starts with its own seeded build.
    assert(p.choosing && !p.redrawn && p.level==3 && !p.renown);
    Sim freshSeat(map,Diver::Vesper,false,s.depth,s.runSeed,0,s.difficulty);
    freshSeat.state.room=s.room;
    freshSeat.state.phase=RunPhase::Choice;
    freshSeat.setRoster(3);
    const auto& other=freshSeat.state.players[1];
    assert(p.bonusRanks==other.bonusRanks && p.boons==other.boons && p.choices==other.choices);
    checkBuild(p,14);
}
void curves(){
    assert(boonCap(Boon::Count)==0 && !pairFor(Boon::Count));
    for(int i=0;i<boonCount;++i){
        const auto b=Boon(i);
        assert(*boonName(b) && *boonDescription(b));
        const int cap=boonCap(b);
        assert(cap>=1 && cap<=5 && boonValue(b,0)==0 && boonValue(b,-1)==0);
        assert(boonValue(b,cap+1)==boonValue(b,cap));
        int previous=std::numeric_limits<int>::max();
        for(int rank=1;rank<=cap;++rank){
            const int gain=boonValue(b,rank)-boonValue(b,rank-1);
            assert(gain>0 && gain<=previous);
            previous=gain;
        }
        const auto* pair=pairFor(b);
        assert(pair && pair->other(b)!=b && pairFor(pair->other(b))==pair);
        const auto other=pair->other(b);
        assert(!linked(bit(b),b) && !linked(bit(other),b) && linked(bit(b)|bit(other),b));
    }
}
void stacking(){
    // Accelerate only the fights. Every hand, pick and crossing goes
    // through the host, up to and beyond a fully ranked build.
    for(unsigned seed:{24017u,51731u}){
        auto map=field(seed);
        Sim sim(map,seed==24017u?Diver::Rook:Diver::Sable,false,1,seed,0,Difficulty::Story);
        auto& s=sim.state;
        auto& p=s.players[0];
        int repeats=0,links=0;
        for(int draw=0;draw<totalBoonRanks+8;++draw){
            const auto held=p;
            finish(sim);
            fresh(p);
            assert(p.boons==held.boons && p.bonusRanks==held.bonusRanks);
            int pick=0;
            for(int i=0;i<3;++i){
                const auto b=p.choices[i];
                if(boonMaxed(p,b))continue;
                pick=i;
                if(boonRank(p,b))break;
            }
            const auto card=p.choices[pick];
            if(draw<totalBoonRanks){
                assert(!boonMaxed(p,card));
                repeats+=boonRank(p,card)>0;
            }
            // Carapace must preserve existing damage and heal just the gain.
            p.hp=p.maxHp-27.f;
            const auto before=p;
            Commands cmd{};cmd[0].choice=std::int8_t(pick);
            sim.step(cmd);
            checkPick(before,p,card);
            assert(p.hp==p.maxHp-27.f);
            int active=0;
            for(const auto& pair:imprintPairs)active+=pair.active(p.boons);
            const bool completed=!boonRank(before,card) && boonRank(before,pairFor(card)->other(card));
            assert(active==links+int(completed));
            links=active;
            if(s.room==RoomCount-1){
                const auto earned=p;
                s.phase=RunPhase::Victory;
                assert(sim.nextDistrict(map));
                assert(p.boons==earned.boons && p.bonusRanks==earned.bonusRanks);
                assert(p.level==1 && p.hp==p.maxHp && p.renown==earned.renown);
                checkBuild(p,std::min(draw+1,totalBoonRanks));
            }
        }
        assert(repeats==totalBoonRanks-boonCount && links*2==boonCount);
    }
}
void dropIns(){
    constexpr unsigned maxDepth=std::numeric_limits<std::uint32_t>::max();
    for(unsigned depth:{0u,1u,2u,3u,4u,11u,22u,23u,24u,0x40000001u,0x80000001u,maxDepth}){
        auto map=field(districtSeed(51731,depth));
        Sim sim(map,Diver::Rook,true,depth,51731);
        auto& s=sim.state;
        assert(s.depth==std::max(1u,depth));
        const auto carried=4ull*(s.depth-1u);
        const auto expected=[&](int room){return int(std::min<std::uint64_t>(totalBoonRanks,carried+room));};
        checkBuild(s.players[0],expected(0));
        assert(!s.players[0].renown && s.players[0].level==1);
        for(int room=0;room<RoomCount;++room){
            s.room=room;
            s.phase=room==RoomCount-1?RunPhase::Combat:RunPhase::Choice;
            sim.setRoster(3,0,{Diver::Rook,Diver::Sable});
            const auto& p=s.players[1];
            checkBuild(p,expected(room));
            assert(p.level==room+1 && !p.renown && p.hp==p.maxHp);
            if(s.phase==RunPhase::Choice)fresh(p);
            else assert(!p.choosing);
            sim.setRoster(1);
        }
        if(depth==maxDepth){
            s.phase=RunPhase::Victory;
            assert(!sim.nextDistrict(map) && s.depth==maxDepth);
        }
    }
}
void sparseHands(){
    // All remaining upgrades are normally poor against the guardian.
    // They still take priority over capped filler in the last hand.
    constexpr Boon upgrades[]{Boon::Execute,Boon::Brushfire,Boon::Detonator,Boon::Purge,
                               Boon::LightningRod,Boon::Reclaim,Boon::GravityWell,Boon::Shrapnel};
    for(int left=0;left<=int(std::size(upgrades));++left){
        auto map=field(24017u+unsigned(left));
        Sim sim(map,Diver::Vesper,false,25,map.seed);
        auto& s=sim.state;
        auto& p=s.players[0];
        checkBuild(p,totalBoonRanks);
        for(int i=0;i<left;++i){
            auto& extra=p.bonusRanks[unsigned(upgrades[i])];
            assert(extra);
            --extra;
        }
        s.room=RoomCount-2;p.level=RoomCount-1;
        finish(sim);
        fresh(p);
        const auto first=mask(p.choices);
        Commands in{};in[0].choice=redrawChoice;
        sim.step(in);
        fresh(p,first);
        const auto hand=p.choices;
        sim.step(in);
        assert(p.redrawn && p.choices==hand);
        checkBuild(p,totalBoonRanks-left);
        if(left==0)p.renown=std::numeric_limits<std::uint32_t>::max()-2u;
        const auto before=p;
        in[0].choice=3;
        sim.step(in);
        checkPick(before,p,hand[0]);
        assert(p.risk==cardRisk(hand,0));
    }
}
void salvageSeats(){
    auto map=field(24017);
    Sim sim(map,Diver::Vesper,false,25,map.seed);
    sim.setRoster(3);
    auto& s=sim.state;
    auto& guest=s.players[1];
    checkBuild(guest,totalBoonRanks);
    finish(sim);
    const auto bank=guest.renown;
    sim.setRoster(1);
    Commands in{};in[0].choice=0;
    sim.step(in);
    sim.setRoster(3,2);
    // No salvage for the catch-up pick on a missed hand.
    assert(guest.level==2 && guest.renown==bank);
    checkBuild(guest,totalBoonRanks);
    finish(sim);
    const auto pending=guest;
    in[0].choice=-1;in[1].choice=2;
    sim.step(in);sim.step(in);
    // Repeating a live pick while the host decides pays exactly once.
    assert(s.phase==RunPhase::Choice && guest.renown==pending.renown+5u);
    checkPick(pending,guest,pending.choices[2]);
}
void equalChance(){
    // Test the direction of each link over a uniform spread of independent
    // first hands, with the partner occupying either one or two roles.
    constexpr int samples=2048;
    int count[boonCount]{};
    for(int j=0;j<samples;++j) {
        auto map=field(0x47b6591u*unsigned(j+1));
        for(int k=0;k<boonCount;k+=MaxPlayers){
            Sim sim(map);
            sim.setRoster(15);
            for(int n=0;n<MaxPlayers && k+n<boonCount;++n)sim.state.players[n].boons=1u<<(k+n);
            finish(sim);
            for(int n=0;n<MaxPlayers && k+n<boonCount;++n){
                const auto held=Boon(k+n);
                const auto& p=sim.state.players[n];
                fresh(p);
                count[k+n]+=bool(mask(p.choices)&bit(pairFor(held)->other(held)));
            }
        }
    }
    // Compare with the unweighted chance of seeing a card in three draws.
    // This keeps the same 1.6x to 3.2x range as the 24-card draft.
    constexpr double neutral=3.0*samples/boonCount;
    int largest=0;
    for(const auto& pair:imprintPairs) {
        const int a=count[int(pair.effect)],b=count[int(pair.partner)];
        largest=std::max(largest,std::abs(a-b));
        for(int n:{a,b})assert(n>1.6*neutral && n<3.2*neutral);
    }
    assert(largest<samples/10);
    std::printf("All %d partner orders, %d hands per order. Worst observed gap %.2f percentage points.\n",
        boonCount,samples,100.0*largest/samples);
}
}
int main(){
    curves();agency();seats();ticketedReturn();stacking();dropIns();sparseHands();salvageSeats();equalChance();
}
