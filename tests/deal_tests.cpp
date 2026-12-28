// Drive generated districts through the public host API. The test observes
// the state but never edits an offer, wallet, enemy, timer or phase.
#include "pilot.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
using namespace ml;
using Commands=std::array<Input,MaxPlayers>;
constexpr Party duo{Diver::Vesper,Diver::Sable};
bool close(float a,float b){return std::abs(a-b)<.001f;}
Input pick(int card,int deal=0){
    Input in;
    in.choice=std::int8_t(card);
    in.deal=std::uint8_t(deal);
    return in;
}
int withoutHeal(const Player& p){return p.choices[0]==Boon::Carapace?1:0;}
bool owns(const Player& p,Boon b){return (p.boons&(1u<<unsigned(b)))!=0;}
int cues(const State& s,Reaction what,int slot=-1) {
    int n=0;
    for(int i=0;i<s.eventCount;++i){
        const auto& e=s.events[i];
        if(e.kind==EventKind::Trigger && e.value==float(what) && (slot<0 || e.slot==slot))++n;
    }
    return n;
}
unsigned receipt(const State& s,int slot) {
    assert(cues(s,Reaction::Market,slot)==1);
    for(int i=0;i<s.eventCount;++i){
        const auto& e=s.events[i];
        if(e.kind==EventKind::Trigger && e.value==float(Reaction::Market) && e.slot==slot)return e.id;
    }
    return 0;
}

struct Run {
    Map map;
    Sim sim;
    const State& s=sim.state;
    const Player& host=s.players[0];
    const Player& guest=s.players[1];

    explicit Run(Diver hero=Diver::Vesper,bool alt=false,unsigned seed=24017)
        :map(generateMap(seed)),sim(map,hero,alt,1,0,0,Difficulty::Story){}

    Commands controls(std::uint8_t raids=0) const {
        Commands in{};
        for(int i=0;i<MaxPlayers;++i)if(s.players[i].active)in[i]=autopilot(s,map,i,raids);
        return in;
    }
    // Check every ordinary tick, including the frame immediately following
    // an award. A street win can pay alongside a normal sector clear.
    void play(const Commands& in) {
        assert(s.phase==RunPhase::Travel || s.phase==RunPhase::Combat);
        const auto taken=s.grid.taken;
        std::array<int,MaxPlayers> wallet{};
        for(int i=0;i<MaxPlayers;++i)wallet[i]=s.players[i].scrap;
        sim.step(in);
        const int raid=int(s.grid.taken!=taken);
        assert(cues(s,Reaction::DriveWon)==raid);
        const int income=int(s.phase==RunPhase::Choice)+raid+cues(s,Reaction::StreetWon);
        for(int i=0;i<MaxPlayers;++i)if(s.players[i].active)
            assert(s.players[i].scrap==std::min(99,wallet[i]+income));
    }
    void advance(RunPhase target,std::uint8_t raids=0){
        for(int n=0;n<24000 && s.phase!=target;++n)play(controls(raids));
        assert(s.phase==target);
    }
    void firstThree(std::uint8_t raids=0) {
        for(int room=0;room<3;++room){
            advance(RunPhase::Choice,raids);
            assert(s.room==room && host.choosing);
            auto in=controls();
            const auto before=host;
            // Send a stale market request during each intervening sector.
            in[0].deal=room==0 && host.mutation==Mutation::None?1:3;
            sim.step(in);
            assert(host.mutation==(before.mutation==Mutation::None?diverMod(host.diver,true):before.mutation));
            assert(!host.pact && host.scrap==before.scrap && !cues(s,Reaction::Market));
        }
    }
    void fourthHand(std::uint8_t raids=0) {
        firstThree(raids);
        advance(RunPhase::Choice,raids);
        assert(s.room==3 && host.choosing);
    }
};

void firstHands(){
    constexpr Mutation pairs[][2]={{Mutation::Scissor,Mutation::Guillotine},
                                   {Mutation::Scrap,Mutation::Foundry},
                                   {Mutation::Recall,Mutation::Ricochet}};
    for(auto hero:{Diver::Vesper,Diver::Rook,Diver::Sable})for(bool alt:{false,true}){
        for(int mod:{0,1,maxDeal,255}){
            Run r(hero,alt);
            const auto& p=r.host;
            r.advance(RunPhase::Choice);
            assert(p.scrap==1 && p.mutation==Mutation::None && !p.boons);
            if(mod==1) {
                const auto old=p.choices;
                r.sim.step({pick(redrawChoice,1)});
                assert(p.choices!=old && p.redrawn && p.choosing && p.mutation==Mutation::None);
                const auto next=p.choices;
                r.sim.step({pick(redrawChoice,3)});
                assert(p.choices==next && !p.boons && !p.pact && p.scrap==1);
            }
            const auto card=p.choices[1];
            r.sim.step({pick(mod==1?4:1,mod)});
            assert(owns(p,card) && !p.choosing && p.alternate==alt);
            assert(p.mutation==pairs[unsigned(hero)][mod==1] && (p.risk>=0)==(mod==1));
            assert(r.s.phase==RunPhase::Travel && p.scrap==1 && !cues(r.s,Reaction::Market));
        }
    }
}

void invalidAndLate(){
    Run r;
    r.fourthHand();
    const auto& p=r.host;
    const auto before=p;
    r.sim.step({pick(redrawChoice,1)});
    const auto hand=p.choices;
    assert(p.choosing && p.redrawn && hand!=before.choices);
    for(int index:{-1,redrawChoice+1,127}){
        r.sim.step({pick(index,3)});
        assert(p.choosing && !p.pact && p.scrap==before.scrap && p.hp==before.hp);
        assert(p.choices==hand && p.boons==before.boons && !cues(r.s,Reaction::Market));
    }
    // A fresh arrival gets a basic weapon and catch-up cards, with none
    // of the previous occupant's income. All prices exceed this balance.
    r.sim.setRoster(15,0,{Diver::Vesper,Diver::Sable,Diver::Rook,Diver::Vesper});
    for(int i=1;i<MaxPlayers;++i){
        const auto& late=r.s.players[i];
        assert(late.choosing && !late.scrap && !late.reactor && late.mutation==diverMod(late.diver,false));
    }
    const auto seats=r.s.players;
    r.sim.step({pick(0,maxDeal+1),pick(1,1),pick(2,2),pick(0,4)});
    assert(r.s.phase==RunPhase::Travel && !cues(r.s,Reaction::Market));
    for(int i=0;i<MaxPlayers;++i){
        const auto& after=r.s.players[i];
        assert(owns(after,seats[i].choices[i%3]) && after.level==seats[i].level+1);
        assert(!after.pact && after.scrap==seats[i].scrap && after.reactor==seats[i].reactor);
        assert(after.ultimate==seats[i].ultimate && after.shield==seats[i].shield);
    }
}

void rewire(){
    Run r;
    r.sim.setRoster(7,0,{Diver::Vesper,Diver::Rook,Diver::Sable});
    // The host chose its second mod. The two guests took their first.
    // Reverse the swap in the next district, after checking carry.
    for(int visit=0;visit<2;++visit) {
        r.fourthHand();
        const auto before=r.s.players;
        r.sim.step({pick(0,4),pick(1,4),pick(2,4)});
        for(int i=0;i<3;++i){
            const auto& p=r.s.players[i];
            const bool hadSecond=visit==0?i==0:i!=0;
            assert(before[i].mutation==diverMod(p.diver,hadSecond));
            assert(p.mutation==diverMod(p.diver,!hadSecond) && !p.fused);
            assert(!installed(p,before[i].mutation) && owns(p,before[i].choices[i]));
            assert(receipt(r.s,i)==4 && p.scrap==before[i].scrap-2);
        }
        if(!visit) {
            r.advance(RunPhase::Victory);
            assert(r.sim.nextDistrict(r.map));
        }
    }
}

void twinCore(){
    Run r;
    r.sim.setRoster(7,0,{Diver::Vesper,Diver::Rook,Diver::Sable});
    // Try to buy early, pay for both mods, then bank the next district's
    // income so even a second Twin core would be affordable.
    constexpr int requests[][3]={{5,5,5},{5,5,5},{0,0,0},{4,5,6}};
    for(int visit=0;visit<4;++visit) {
        r.fourthHand();
        const auto before=r.s.players;
        Commands in{};
        for(int i=0;i<3;++i)in[i]=pick(i,requests[visit][i]);
        r.sim.step(in);
        for(int i=0;i<3;++i) {
            const auto& p=r.s.players[i];
            assert(owns(p,before[i].choices[i]) && p.mutation==before[i].mutation);
            assert(before[i].fused==(visit>=2) && p.fused==(visit>=1));
            if(visit>=1) {
                assert(installed(p,diverMod(p.diver,true)) && installed(p,diverMod(p.diver,false)));
                for(auto d:{Diver::Vesper,Diver::Rook,Diver::Sable})if(d!=p.diver)
                    assert(!installed(p,diverMod(d,true)) && !installed(p,diverMod(d,false)));
            }
            if(!visit)assert(before[i].scrap<8);
            if(visit==1 || visit==3)assert(before[i].scrap>=8);
            if(visit==1)assert(receipt(r.s,i)==5 && p.scrap==before[i].scrap-8);
            else assert(!cues(r.s,Reaction::Market) && p.scrap==before[i].scrap);
        }
        if(visit<3) {
            r.advance(RunPhase::Victory);
            assert(r.sim.nextDistrict(r.map));
        }
    }
}

void blindBoxes(){
    // Each map exercises a different receipt. Delay the same hand and
    // redraw it on the second run. A player cannot reroll the outcome.
    unsigned seen=0;
    for(unsigned seed:{24017u,24020u,24025u}){
        unsigned result=0;
        for(bool redraw:{false,true}){
            Run r(Diver::Rook,false,seed);
            r.fourthHand();
            const auto& p=r.host;
            const auto before=p;
            if(redraw){
                r.sim.step({pick(redrawChoice,6)});
                assert(p.redrawn && !p.fused && p.scrap==before.scrap && !cues(r.s,Reaction::Market));
                for(int n=0;n<30;++n)r.sim.step({});
            }
            const auto card=p.choices[int(redraw)];
            r.sim.step({pick(int(redraw),6)});
            const auto outcome=receipt(r.s,0);
            assert(outcome>=6 && outcome<=8 && (!redraw || outcome==result));
            result=outcome;
            seen|=1u<<(result-6);
            assert(owns(p,card) && p.scrap==before.scrap-3 && p.mutation==before.mutation);
            assert(!p.pact && p.reactor==before.reactor && p.fused==(outcome==7));
            if(outcome==8) {
                assert(before.ultimate<100 && before.shield<45);
                assert(p.ultimate==100 && p.shield==45 && p.trait==100);
            } else assert(p.ultimate==before.ultimate && p.shield==before.shield && p.trait==before.trait);
        }
    }
    assert(seen==7);
}

void raidsAndSurge(){
    Run r(Diver::Rook);
    r.sim.setRoster(3,0,{Diver::Rook,Diver::Sable});
    r.fourthHand(15);
    const auto& p=r.host;
    const auto& q=r.guest;
    assert(r.s.grid.taken==7 && p.scrap>=7 && p.scrap==q.scrap);
    const auto host=p,guest=q;
    assert(host.ultimate<100 && host.shield<45);
    r.sim.step({pick(2,2),pick(redrawChoice,1)});
    assert(r.s.phase==RunPhase::Choice && !p.choosing && q.choosing && q.redrawn);
    assert(p.ultimate==100 && p.shield==std::max(45.f,host.shield) && p.trait==100);
    assert(p.scrap==host.scrap-2 && q.scrap==guest.scrap && q.reactor==guest.reactor);
    assert(cues(r.s,Reaction::Market,0)==1 && !cues(r.s,Reaction::Market,1));
    // A retransmitted input cannot charge an already settled seat. An
    // unconfirmed purchase is also ignored when the other seat times out.
    const auto automatic=q.choices[0];
    for(int n=0;n<1800 && r.s.phase==RunPhase::Choice;++n) {
        r.sim.step({pick(2,2),pick(-1,3)});
        assert(!cues(r.s,Reaction::Market) && p.scrap==host.scrap-2);
    }
    assert(r.s.phase==RunPhase::Travel && !q.choosing && owns(q,automatic));
    assert(!q.pact && q.scrap==guest.scrap && q.reactor==guest.reactor);
    assert(p.ultimate==100 && p.shield>=45);
    r.advance(RunPhase::Victory,15);
    assert(r.s.grid.taken==15 && p.scrap==host.scrap-1 && q.scrap==guest.scrap+1);
}

void woundedPact(){
    Run r;
    r.firstThree();
    const auto& s=r.s;
    const auto& p=r.host;
    // Approach the last pair before an ongoing attack finishes both.
    // A full-health hand would miss a charge based on maximum life.
    bool wounded=false;
    for(int n=0;n<9000 && s.phase!=RunPhase::Choice;++n) {
        auto in=r.controls();
        if(s.phase==RunPhase::Combat && s.wave==s.waveTotal &&
           s.remaining>0 && s.remaining<=2 && !s.reinforcements && !wounded) {
            wounded=p.hp<=p.maxHp*.42f;
            if(!wounded)for(int i=0;i<s.enemyCount;++i)if(s.enemies[i].hp>0) {
                in[0]={};
                in[0].move=normalized(s.enemies[i].pos-p.pos);
                break;
            }
        }
        r.play(in);
    }
    assert(wounded && s.phase==RunPhase::Choice && p.hp<p.maxHp-5);
    const auto before=p;
    r.sim.step({pick(withoutHeal(p),3)});
    assert(p.pact && close(p.hp,before.hp*.7f) && p.maxHp==before.maxHp && p.scrap==before.scrap);
}

void pactAndCarry(){
    Run r,control;
    for(auto* run:{&r,&control}){
        run->sim.setRoster(3,0,duo);
        run->fourthHand();
    }
    const auto& p=r.host;
    const auto& q=r.guest;
    const auto host=p,guest=q;
    assert(guest.scrap>=3 && guest.reactor<3);
    const auto index=withoutHeal(p);
    r.sim.step({pick(index,3),pick(1,1)});
    control.sim.step({pick(index),pick(1,1)});
    assert(p.pact && !q.pact && close(p.hp,host.hp*.70f) && p.scrap==host.scrap);
    assert(!control.host.pact && control.host.hp==host.hp && control.host.scrap==host.scrap);
    assert(q.scrap==guest.scrap-3 && q.reactor==guest.reactor+1 && p.reactor==host.reactor);
    assert(cues(r.s,Reaction::Market,0)==1 && cues(r.s,Reaction::Market,1)==1);

    // Replay identical movement and attacks until the first direct hit.
    // Both players have the same weapon and card in the comparison run.
    bool compared=false;
    for(int n=0;n<3000 && !compared;++n) {
        const auto input=control.controls();
        control.play(input);
        r.play(input);
        for(int i=0;i<control.s.eventCount && !compared;++i) {
            const auto& hit=control.s.events[i];
            if(hit.kind!=EventKind::Hit || hit.slot!=0)continue;
            for(int j=0;j<r.s.eventCount;++j){
                const auto& boosted=r.s.events[j];
                if(boosted.kind==hit.kind && boosted.slot==hit.slot && boosted.id==hit.id) {
                    assert(hit.value>0 && close(boosted.value,hit.value*1.25f));
                    compared=true;
                    break;
                }
            }
            assert(compared);
        }
    }
    assert(compared);
    r.advance(RunPhase::Victory);
    const auto saved=r.s.players;
    r.sim.setRoster(1,0,{},0,2); // Carry the guest's paid upgrade on a dropped ticket.
    assert(r.sim.nextDistrict(r.map));
    assert(!q.active);
    r.sim.setRoster(3,2);
    for(int i=0;i<2;++i){
        const auto& next=r.s.players[i];
        assert(next.active && !next.pact && next.hp==next.maxHp && next.level==1);
        assert(next.boons==saved[i].boons && next.mutation==saved[i].mutation);
        assert(next.reactor==saved[i].reactor && next.scrap==saved[i].scrap);
    }
    // Earn the cap through normal play, then try another upgrade.
    for(int district=2;district<=4;++district) {
        r.fourthHand();
        const auto bank=q.scrap;
        const auto tier=q.reactor;
        assert(bank>=3);
        r.sim.step({pick(0),pick(0,1)});
        if(tier==3) {
            assert(q.scrap==bank && q.reactor==3 && !cues(r.s,Reaction::Market));
            return;
        }
        assert(q.scrap==bank-3 && q.reactor==tier+1);
        r.advance(RunPhase::Victory);
        assert(r.sim.nextDistrict(r.map));
    }
    assert(false && "No capped reactor purchase attempted");
}
} // namespace

int main(){
    firstHands();
    invalidAndLate();
    rewire();
    twinCore();
    blindBoxes();
    raidsAndSurge();
    woundedPact();
    pactAndCarry();
    std::puts("Deals passed: 3 heroes, both kits, redraw, timeout, raids, rewire, fusion, 3 box outcomes, pact damage and carry");
}
