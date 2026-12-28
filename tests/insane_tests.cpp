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
struct Formation { Difficulty tier; int count; };
constexpr Formation formations[]{{Difficulty::Insane,3},{Difficulty::InsaneII,4},{Difficulty::InsaneIII,5}};
static_assert(maxGuardians==5);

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
            Sim base(m,Diver::Rook,false,depth,seed,0,Difficulty::Cataclysm);
            openGate(base,m,seats,spread);
            assert(bosses(base.state)==1 && base.state.remaining==1 && !base.state.reinforcements);
            for(auto [tier,count]:formations) {
                Sim game(m,Diver::Rook,false,depth,seed,0,tier);
                openGate(game,m,seats,spread);
                const auto& s=game.state;
                assert(bosses(s)==count && s.remaining==count && s.enemyCount==count && !s.reinforcements);
                assert(s.bossForm==base.state.bossForm);
                for(int j=0;j<count;++j) {
                    const auto& b=s.enemies[j];
                    assert(b.hp==b.maxHp && b.maxHp==base.state.enemies[0].maxHp);
                    assert(b.bossForm==s.bossForm && b.id!=0 && m.walkable(b.pos,b.radius));
                    assert(b.action==EnemyAction::Idle && b.duration>=1.f);
                    assert(m.clearSegment(b.pos,m.rooms.back().center,b.radius));
                    assert(std::count_if(s.events.begin(),s.events.begin()+s.eventCount,[&](const Event& e){
                        return e.kind==EventKind::Spawn && e.id==b.id && e.value==float(EnemyKind::Boss);
                    })==1);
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
    }
    std::printf("%d seeded INSANE boss placements passed\n",scenarios);
}
void lastGuardian(const Map& m,Formation formation,bool siege) {
    const auto [tier,count]=formation;
    Sim game(m,Diver::Sable,false,1,m.seed,0,tier);
    auto& s=game.state;
    s.siege=siege;
    if(siege){s.bossForm=BossForm::Guardian;s.tyrant=expeditionTyrant(s.runSeed,s.depth,true);}
    openGate(game,m,1,false);
    assert(bosses(s)==count && s.remaining==count && s.enemyCount==count);
    if(!siege && m.seed==24021)assert(s.bossForm==BossForm::Whiteout);
    if(!siege && m.seed==24022)assert(s.bossForm==BossForm::Maelstrom);
    auto& p=s.players[0];
    const auto initial=p.renown;
    // A living escort must outlast every guardian except the last. Use one
    // real rifle shot per target to test the normal death and victory path.
    auto& escort=s.enemies[s.enemyCount++];
    escort={};escort.id=9001;escort.kind=EnemyKind::Hound;
    escort.radius=.43f;escort.hp=escort.maxHp=2800;escort.duration=120;
    escort.pos=p.pos+Vec2{-3,-3};
    ++s.remaining;
    for(int n=0;n<count;++n){
        auto& b=s.enemies[n];
        b.duration=120;b.hp=b.maxHp=1;
    }
    int wins=0,clears=0,escortKills=0;
    auto observe=[&](std::uint32_t target) {
        int hits=0;
        for(int i=0;i<s.eventCount;++i) {
            const auto& e=s.events[i];
            wins+=e.kind==EventKind::Victory;
            clears+=e.kind==EventKind::Clear;
            if(e.kind!=EventKind::Kill)continue;
            assert(e.slot==0 && (e.id==target || e.id==9001));
            hits+=e.id==target;
            escortKills+=e.id==9001;
        }
        return hits;
    };
    for(int n=0;n<count;++n){
        const int left=count-n-1;
        std::uint32_t target=0;
        int parked=0;
        for(int j=0;j<s.enemyCount;++j) {
            auto& b=s.enemies[j];
            if(b.kind!=EnemyKind::Boss || b.hp<=0)continue;
            assert(b.hp==1);
            if(!target){target=b.id;b.pos=p.pos+Vec2{4,0};}
            else {
                // Keep the other guardians away from the piercing rail.
                b.pos=p.pos+Vec2{parked<2 ? 2.f:-3.f,parked%2 ? -6.f:6.f};
                ++parked;
            }
        }
        assert(target && parked==left);
        Input shot{};shot.attack=true;shot.element=int(Element::Corruption);
        int kills=0;
        for(int tick=0;tick<55;++tick) {
            game.step({shot});
            shot.attack=false;
            kills+=observe(target);
            if(bosses(s)==left && p.action!=Action::Attack)break;
        }
        assert(kills==1 && bosses(s)==left);
        if(left){
            assert(s.phase==RunPhase::Combat && !wins && !clears && !escortKills && p.renown==initial);
            assert(s.remaining==left+1 && s.kills==n+1 && p.kills==n+1);
            assert(std::any_of(s.enemies.begin(),s.enemies.begin()+s.enemyCount,
                               [](const auto& e){return e.id==9001 && e.hp>0;}));
        } else assert(escortKills==1 && !s.remaining);
    }
    for(int t=0;t<70;++t) {
        game.step({});
        const int kills=observe(0);
        assert(!kills);
    }
    assert(clears==1 && wins==1 && escortKills==1);
    assert(s.phase==RunPhase::Victory && !s.remaining && !s.enemyCount && !s.reinforcements);
    assert(p.renown==initial+sectorReward(s.depth,true,p.risk,s.difficulty)+(siege?arcologyReward:0u));
    assert(p.kills==count+1 && s.kills==count+1);
}
}
int main(){
    placement();
    for(unsigned seed:{24017u,24021u,24022u}) {
        const auto map=generateMap(seed);
        for(auto formation:formations) {
            lastGuardian(map,formation,false);
            if(seed==24017u)lastGuardian(map,formation,true);
        }
    }
    std::puts("INSANE last-guardian and siege victory checks passed");
}
