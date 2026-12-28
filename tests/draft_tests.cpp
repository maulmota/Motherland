// Exercise draft changes against the host. Never synthesize an offer in UI.
#include "expedition.hpp"
#include "game.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cassert>
#include <cstdio>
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
void fresh(const Player& p) {
    const auto hand=mask(p.choices);
    assert(p.choosing && !(p.boons&hand) && std::popcount(hand)==3);
    for(int i=0;i<3;++i)for(int j=i+1;j<3;++j)
        assert(cardRisk(p.choices,i)!=cardRisk(p.choices,j));
}
void agency(){
    for(unsigned i=0;i<1024;++i) {
        auto map=field(74123u*i+5);
        Sim sim(map);
        auto& s=sim.state;
        auto& p=s.players[0];
        // Include the fullest legal hand, with damage options already gone.
        const unsigned count=i%8u;
        for(unsigned b=0;b<count;++b)p.boons|=1u<<((i/8u+b*5u)%unsigned(boonCount));
        s.room=RoomCount-2;p.level=RoomCount-1;
        finish(sim);
        fresh(p);
        const auto seen=mask(p.choices),owned=p.boons;
        const auto bank=p.renown;
        auto bossUseful=[&](){
            constexpr auto poor=bit(Boon::Execute)|bit(Boon::Reclaim)|bit(Boon::Purge)|
                bit(Boon::GravityWell)|bit(Boon::Detonator)|bit(Boon::Brushfire)|bit(Boon::LightningRod);
            assert(!(bit(p.choices[0])&poor));
        };
        bossUseful();
        Commands cmd{};
        cmd[0].choice=redrawChoice;
        sim.step(cmd);
        fresh(p);
        bossUseful();
        assert(!(seen&mask(p.choices)) && p.redrawn && p.boons==owned && p.risk<0);
        assert(p.renown==bank && s.grid.choiceTicks==1800);
        const auto last=p.choices;
        sim.step(cmd);sim.step(cmd);
        assert(p.choices==last && p.choosing && s.phase==RunPhase::Choice);
        cmd[0].choice=4;
        sim.step(cmd);
        assert(!p.choosing && p.risk==cardRisk(last,1) && p.boons==(owned|bit(last[1])));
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
    Sim sim(map);
    sim.setRoster(3);
    auto& s=sim.state;
    auto& p=s.players[1];
    std::array<Boon,imprintCapacity> queue{};
    auto expected=[&](std::uint32_t full){
        for(auto b:queue)if(!linked(full,b))return b;
        return queue.front();
    };
    auto replace=[&](Boon outgoing,Boon incoming){
        auto pos=std::find(queue.begin(),queue.end(),outgoing);
        assert(pos!=queue.end());
        std::rotate(pos,pos+1,queue.end());
        queue.back()=incoming;
    };
    for(int j=0;j<imprintCapacity;++j){
        finish(sim);
        assert(p.choosing && p.retired==Boon::Count);
        queue[j]=p.choices[0];
        Commands in{};in[0].choice=in[1].choice=0;
        sim.step(in);
        assert(imprintPreview(p).outgoing==(j+1==imprintCapacity?expected(p.boons):Boon::Count));
        if(j==3 || j==7){s.phase=RunPhase::Victory;assert(sim.nextDistrict(map));}
    }
    const auto first=expected(p.boons);
    assert(std::popcount(p.boons)==imprintCapacity && imprintPreview(p).outgoing==first);
    sim.setRoster(1);
    assert(imprintPreview(p).outgoing==Boon::Count);
    sim.setRoster(3,2);
    assert(!p.choosing && imprintPreview(p).outgoing==first);
    sim.setRoster(1);
    finish(sim);
    sim.setRoster(3,2); // missed offer while away
    assert(p.retired==first && std::popcount(p.boons)==imprintCapacity-1);
    const auto old=mask(p.choices);
    Commands in{};in[1].choice=redrawChoice;
    sim.step(in);
    assert(p.redrawn && p.retired==first && !(old&mask(p.choices)));
    const auto hand=p.choices;
    sim.setRoster(1);sim.step({});sim.setRoster(3,2);
    assert(p.choices==hand && p.retired==first && p.redrawn);
    in[0].choice=in[1].choice=0;
    sim.step(in);
    replace(first,hand[0]);
    const auto second=expected(p.boons);
    assert(!p.choosing && p.retired==second && std::popcount(p.boons)==imprintCapacity);
    const auto kept=p.boons&~bit(second);
    sim.setRoster(1);
    finish(sim);sim.step(in);finish(sim);
    sim.setRoster(3,2); // completes the missed choice before the new offer
    assert(p.choosing && p.retired<Boon::Count && std::popcount(p.boons)==7);
    const auto afterAutoPick=p.boons|bit(p.retired);
    assert((afterAutoPick&kept)==kept && std::has_single_bit(afterAutoPick^kept));
    replace(second,Boon(std::countr_zero(afterAutoPick^kept)));
    assert(p.retired==expected(afterAutoPick));
    sim.setRoster(1);sim.setRoster(3); // replacement cannot inherit the old queue
    assert(p.choosing && !p.redrawn && p.level==3 && std::popcount(p.boons)==7);
    Sim freshSeat(map,Diver::Vesper,false,s.depth,s.runSeed);
    freshSeat.state.room=s.room;
    freshSeat.state.phase=RunPhase::Choice;
    freshSeat.setRoster(3);
    const auto& other=freshSeat.state.players[1];
    assert(p.retired==other.retired && p.boons==other.boons && p.choices==other.choices);
}
void previews(){
    // Fresh third-district seats receive the real eight-card catch-up build.
    // Compare its next expiry with the hand, then actually install the card.
    int broken=0,offered=0,redraws=0,unavailable=0;
    constexpr int samples=1024;
    for(int n=0;n<samples;++n){
        auto map=field(24017u+unsigned(n));
        Sim sim(map,Diver::Vesper,false,3,map.seed);
        const auto& p=sim.state.players[0];
        const auto full=p.boons;
        const auto before=imprintPreview(p);
        const auto old=before.outgoing;
        assert(old<Boon::Count && (full&bit(old)) && before.restoreIndex<0);
        const bool loses=linked(full,old);
        if(loses)for(int i=0;i<boonCount;++i)
            if(full&bit(Boon(i)))assert(linked(full,Boon(i)));
        assert(before.partner==(loses?pairFor(old)->other(old):Boon::Count));
        finish(sim);
        auto check=[&](){
            const auto now=imprintPreview(p);
            assert(now.outgoing==old && now.partner==before.partner);
            assert(p.boons==(full&~bit(old)) && !linked(p.boons,old));
            int restore=-1;
            for(int i=0;i<3;++i)if(linked(p.boons|bit(p.choices[i]),old))restore=i;
            assert(restore==now.restoreIndex);
            return restore;
        };
        Commands in{};
        int restore=check();
        if(loses){
            ++broken;
            if(restore>=0){
                if(++offered==1){
                    // A redraw excludes the previous three. Holding the old
                    // preview would promise a repair that is no longer legal.
                    Sim reroll(map,Diver::Vesper,false,3,map.seed);
                    finish(reroll);
                    const auto& q=reroll.state.players[0];
                    assert(imprintPreview(q).restoreIndex==restore);
                    in[0].choice=redrawChoice;
                    reroll.step(in);
                    assert(q.redrawn && q.retired==old && !(mask(q.choices)&bit(old)));
                    assert(imprintPreview(q).partner==before.partner && imprintPreview(q).restoreIndex<0);
                }
            }
            else{
                in[0].choice=redrawChoice;
                sim.step(in);
                restore=check();
                if(restore>=0)++redraws;
                else ++unavailable;
            }
        }
        in[0].choice=std::int8_t(restore>=0?restore:0);
        sim.step(in);
        assert(!p.choosing && linked(p.boons,old)==(restore>=0));
        assert(imprintPreview(p).outgoing!=old && imprintPreview(p).restoreIndex<0);
        if(restore>=0)assert(p.boons==full);
    }
    assert(offered && redraws && unavailable && broken<samples);
    std::printf("%d full racks, %d live links expiring. Restore now %d, on redraw %d, neither %d.\n",
                samples,broken,offered,redraws,unavailable);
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
            for(int n=0;n<MaxPlayers;++n)sim.state.players[n].boons=1u<<(k+n);
            finish(sim);
            for(int n=0;n<MaxPlayers;++n){
                const auto held=Boon(k+n);
                const auto& p=sim.state.players[n];
                fresh(p);
                count[k+n]+=bool(mask(p.choices)&bit(pairFor(held)->other(held)));
            }
        }
    }
    int largest=0;
    for(const auto& pair:imprintPairs) {
        const int a=count[int(pair.effect)],b=count[int(pair.partner)];
        largest=std::max(largest,std::abs(a-b));
        assert(a>samples/5 && a<samples*2/5 && b>samples/5 && b<samples*2/5);
    }
    assert(largest<samples/10);
    std::printf("All 24 partner orders, %d hands per order. Worst observed gap %.2f percentage points.\n",
        samples,100.0*largest/samples);
}
}
int main(){agency();seats();ticketedReturn();previews();equalChance();}
