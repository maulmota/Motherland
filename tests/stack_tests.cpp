// Exercise real contact traces. Only the arena and target positions are
// fixtures. No direct calls into the authority's private effect handlers.
#include "game.hpp"
#include "expedition.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <array>
using namespace ml;
namespace {
bool near(float a,float b){return std::abs(a-b)<.02f;}
Map court() {
    Map m{};
    m.seed=24017;
    m.tiles.fill(Tile::Asphalt);
    m.spawn={40,40};
    for(auto& room:m.rooms)room={m.spawn,15};
    return m;
}
struct Range {
    Map map=court();
    Sim sim;
    State& s=sim.state;
    Player& p=s.players[0];
    explicit Range(Diver who=Diver::Sable):sim(map,who) {
        s.enemyCount=s.remaining=s.reinforcements=s.hazardCount=s.pickupCount=0;
        p.invuln=0;
    }
    void wear(Boon b,int rank=1){
        assert(rank>=1 && rank<=boonCap(b));
        p.boons|=1u<<unsigned(b);
        p.bonusRanks[unsigned(b)]=std::uint8_t(rank-1);
    }
    Enemy& add(Vec2 rel,float hp=1000) {
        auto& e=s.enemies[s.enemyCount++];
        ++s.remaining;
        e={};
        e.kind=EnemyKind::Elite;e.radius=.6f;
        e.pos=p.pos+rel;e.hp=e.maxHp=hp;
        e.id=std::uint32_t(500+s.enemyCount);e.duration=200.f;
        return e;
    }
    void idle(int ticks){for(int i=0;i<ticks;++i)sim.step({});}
    void shoot(int index=0) {
        // Corruption avoids chain-lightning or a lingering burn. Clear
        // the old status to isolate the next shot's direct impact.
        auto& e=s.enemies[index];
        e.corrupted=0;
        Input in{};in.attack=true;in.element=int(Element::Corruption);
        in.aim=yaw(e.pos-p.pos);
        sim.step({in});
        assert(p.action==Action::Attack);
        in.attack=false;
        for(int n=0;n<60 && p.action==Action::Attack;++n)sim.step({in});
        assert(p.action!=Action::Attack);
    }
    void cell(){
        p.energy=0;
        s.pickups[s.pickupCount++]={904,PickupKind::Energy,p.pos};
        idle(1);
        assert(p.energy>=26);
    }
    void windup() {
        auto& e=add({1.45f,0},1400);
        e.action=EnemyAction::Chase;
        for(int t=0;t<180 && !s.hazardCount;++t)idle(1);
        assert(s.hazardCount);
    }
    void hurt() {
        const float hp=p.hp,shield=p.shield;
        for(int i=0;i<180 && p.hp==hp && p.shield==shield;++i)idle(1);
        assert(p.hp<hp || p.shield<shield);
    }
};
void rankBudget() {
    static_assert(totalBoonRanks==88 && boonCount==30 && std::size(imprintPairs)==15);
    for(int i=0;i<boonCount;++i){
        const auto b=Boon(i);
        assert(boonCap(b)>=1 && boonCap(b)<=5);
        for(int n=1;n<=boonCap(b);++n){
            const int gain=boonValue(b,n)-boonValue(b,n-1);
            assert(gain>0);
            if(n>1)assert(gain<=boonValue(b,n-1)-boonValue(b,n-2));
        }
        assert(boonValue(b,9999)==boonValue(b,boonCap(b)));
        assert(boonValue(b,0)==0 && boonValue(b,-1)==0);
    }
    assert(boonCap(Boon::Lifeline)==1 && boonCap(Boon::Execute)==2 && boonCap(Boon::Reclaim)==2);
}
void focusedShots() {
    for(int rank=1;rank<=3;++rank){
        Range test,control;
        test.wear(Boon::Rivet,rank);
        for(auto* a:{&test,&control}){a->add({5,0});a->add({0,5});}
        for(int index:{0,0,0,1,0,0,0}) {
            test.shoot(index);control.shoot(index);
            assert(near(test.s.enemies[index].hp,control.s.enemies[index].hp));
        }
        test.shoot();control.shoot();
        const float bonus=control.s.enemies[0].hp-test.s.enemies[0].hp;
        assert(near(bonus,1.16f*boonValue(Boon::Rivet,rank)));
        for(int group:{0,1}) {
            Range lone;
            lone.wear(Boon::Isolation,rank);
            auto& e=lone.add({4,0});
            if(group)lone.add({4,3});
            lone.shoot();
            assert(near(1000-e.hp,28.f*(1.f+(group?0.f:.01f*boonValue(Boon::Isolation,rank)))));
        }
    }
}
void fragments() {
    for(int rank=1;rank<=3;++rank)for(bool linked:{false,true}) {
        Range a;
        a.wear(Boon::Shrapnel,rank);
        if(linked)a.wear(Boon::Isolation);
        a.add({5,0},1);
        a.add({5,1.5f},1);
        auto& second=a.add({5,-2.2f});
        auto& last=a.add({5,3.4f});
        a.shoot();
        assert(a.p.kills==2);
        assert(near(second.hp,1000.f-(linked?.5f*boonValue(Boon::Shrapnel,rank):0.f)));
        assert(last.hp==1000);
    }
    Range a;
    a.wear(Boon::Shrapnel,3);
    a.add({5,0},1);
    auto& far=a.add({5,4.5f});
    a.shoot();
    assert(far.hp==1000);
}
void capacitor() {
    for(int rank=1;rank<=3;++rank) {
        Range a;
        a.add({6,0});
        const float gain=float(boonValue(Boon::Capacitor,rank));
        a.wear(Boon::Capacitor,rank);
        a.p.ultimate=0;
        a.cell();
        assert(a.p.ultimate==gain);
        a.cell();a.idle(117);a.cell();
        assert(a.p.ultimate==gain);
        a.cell();
        assert(a.p.ultimate==gain*2);
        a.idle(120);a.p.ultimate=99;a.cell();assert(a.p.ultimate==100);
    }
}
void thorns(){
    for(bool pair:{false,true}) {
        Range a(Diver::Vesper);
        a.wear(Boon::Backlash,3);
        if(pair)a.wear(Boon::Capacitor);
        a.windup();
        auto& foe=a.s.enemies[0];
        a.p.shield=45;
        a.hurt();
        assert(a.p.hp==a.p.maxHp && foe.hp==1400);
        a.p.shield=0;
        a.hurt();
        assert(near(foe.hp,1400-42));
        const auto now=a.s.tick;
        a.cell();
        // Set a fresh attacker to avoid depending on the first attack's recovery.
        a.p.invuln=0;
        a.windup();
        a.hurt();
        assert(a.s.tick-now<120);
        assert(near(a.s.enemies[1].hp,pair?1400.f-42.f:1400.f));
    }
}
void dodge(){
    for(int rank:{1,2}) {
        Range a(Diver::Vesper);
        a.wear(Boon::Slipguard,rank);a.wear(Boon::Rivet,2);
        a.windup();
        while(a.s.hazards[0].phase<.935f)a.idle(1);
        a.sim.step({Input{.dash=true}});
        for(int n=0;n<24 && a.p.action==Action::Dash;++n)a.idle(1);
        assert(a.p.hp==a.p.maxHp && a.p.shield==float(boonValue(Boon::Slipguard,rank)));
        auto& e=a.s.enemies[0];
        e.pos=a.p.pos+Vec2{2,0};e.action=EnemyAction::Idle;e.phase=0;e.duration=10;
        a.shoot();
        // The primed hit spends the charge before four contacts.
        assert(near(1400-e.hp,29.f+1.16f*34.f));
    }
}
}
int main(){
    rankBudget();focusedShots();fragments();capacitor();thorns();dodge();
    std::puts("Stack caps, combat triggers and linked effects passed");
}
