#include "game.hpp"
#include "expedition.hpp"
#include "modifiers.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
using namespace ml;
void openGate(Sim& sim,const Map& m,int seats,bool spread) {
    sim.setRoster(std::uint8_t((1u<<seats)-1u));
    auto& s=sim.state;
    s.room=RoomCount-1;
    s.phase=RunPhase::Travel;
    s.wave=s.remaining=s.enemyCount=s.reinforcements=s.hazardCount=s.pickupCount=0;
    const auto room=m.rooms.back();
    for(int i=0;i<seats;++i) {
        auto& p=s.players[i];
        const float a=1.57079633f*float(i)+.1f*float(m.seed%62);
        p.pos=room.center;
        if(spread)p.pos=m.nearestFree(p.pos+dir(a)*(.42f*room.radius),.38f);
        p.invuln=5;
    }
    sim.step({});
    assert(s.phase==RunPhase::Combat && s.wave==1 && s.waveTotal==1);
}
int bosses(const State& s) {
    int n=0;
    for(int i=0;i<s.enemyCount;++i)if(s.enemies[i].kind==EnemyKind::Boss && s.enemies[i].hp>0)++n;
    return n;
}
void placement() {
    int scenarios=0;
    for(unsigned seed=23980;seed<24076;++seed) {
        const auto m=generateMap(seed);
        for(int seats:{1,2,3,4})for(bool spread:{false,true}) {
            const unsigned depth=1u+seed%8u;
            Sim insane(m,Diver::Rook,false,depth,seed,0,Difficulty::Insane);
            Sim base(m,Diver::Rook,false,depth,seed,0,Difficulty::Cataclysm);
            openGate(base,m,seats,spread);
            openGate(insane,m,seats,spread);
            const auto& s=insane.state;
            assert(bosses(base.state)==1);
            assert(bosses(s)==3 && s.remaining==3 && s.enemyCount==3 && !s.reinforcements);
            for(int j=0;j<3;++j) {
                const auto& b=s.enemies[j];
                assert(b.hp==b.maxHp && b.maxHp==base.state.enemies[0].maxHp);
                assert(b.bossForm==s.bossForm && b.id!=0 && m.walkable(b.pos,b.radius));
                assert(m.clearSegment(b.pos,m.rooms.back().center,b.radius));
                for(int k=0;k<seats;++k)
                    assert(dist(b.pos,s.players[k].pos)>=b.radius+3.699f);
                for(int k=0;k<j;++k) {
                    const auto& other=s.enemies[k];
                    assert(other.id!=b.id && b.duration>other.duration+.5f);
                    assert(dist(b.pos,other.pos)>b.radius+other.radius);
                }
            }
            ++scenarios;
        }
    }
    std::printf("%d seeded INSANE boss placements passed\n",scenarios);
}
void lastGuardian(bool siege) {
    Map m=generateMap(24017);
    Sim game(m,Diver::Sable,false,1,m.seed,0,Difficulty::Insane);
    auto& s=game.state;
    s.siege=siege;
    if(siege){s.bossForm=BossForm::Guardian;s.tyrant=expeditionTyrant(s.runSeed,s.depth,true);}
    openGate(game,m,1,false);
    auto& p=s.players[0];
    const auto initial=p.renown;
    // A living escort must outlast the first two guardians. Use one
    // real rifle shot per target to test the normal death and victory path.
    auto& escort=s.enemies[s.enemyCount++];
    escort={};escort.id=9001;escort.kind=EnemyKind::Hound;
    escort.radius=.43f;escort.hp=escort.maxHp=2800;escort.duration=120;
    escort.pos=p.pos+Vec2{-3,-3};
    ++s.remaining;
    for(int n=0;n<3;++n){
        auto& b=s.enemies[n];
        b.duration=120;b.hp=b.maxHp=1;
        b.pos=p.pos+Vec2{0,5};
        for(int k=n+1;k<3;++k)s.enemies[k].pos=p.pos+Vec2{float(k==1?-5:5),0};
    }
    int wins=0;
    for(int n=0;n<3;++n){
        Enemy* next=nullptr;
        for(int j=0;j<s.enemyCount;++j) {
            auto& b=s.enemies[j];
            if(b.kind!=EnemyKind::Boss || b.hp<=0)continue;
            if(!next){next=&b;b.pos=p.pos+Vec2{4,0};}
            else b.pos=p.pos+Vec2{0,float(j%2?5:-5)};
        }
        assert(next && next->hp==1);
        Input shot{};shot.attack=true;shot.element=int(Element::Corruption);
        for(int tick=0;tick<55;++tick) {
            game.step({shot});
            shot.attack=false;
            for(int i=0;i<s.eventCount;++i)wins+=s.events[i].kind==EventKind::Victory;
            if(bosses(s)==2-n && p.action!=Action::Attack)break;
        }
        assert(bosses(s)==2-n);
        if(n<2){
            assert(s.phase==RunPhase::Combat && !wins && p.renown==initial);
            assert(s.remaining==3-n);
            assert(std::any_of(s.enemies.begin(),s.enemies.begin()+s.enemyCount,
                               [](const auto& e){return e.id==9001 && e.hp>0;}));
        }
    }
    for(int t=0;t<70;++t) {
        game.step({});
        for(int i=0;i<s.eventCount;++i)wins+=s.events[i].kind==EventKind::Victory;
    }
    assert(wins==1 && s.phase==RunPhase::Victory && !s.remaining && !s.enemyCount);
    assert(p.renown==initial+sectorReward(s.depth,true,p.risk,s.difficulty)+(siege?arcologyReward:0u));
    assert(p.kills==4 && s.kills==4);
}
}
int main(){
    placement();
    lastGuardian(false);
    lastGuardian(true);
    std::puts("INSANE last-guardian and siege victory checks passed");
}
