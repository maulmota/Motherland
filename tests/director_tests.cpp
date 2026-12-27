#include "game.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>

namespace {
using namespace ml;

#define REQUIRE(condition) do { if (!(condition)) { \
    std::fprintf(stderr,"director_tests.cpp line %d: %s\n",__LINE__,#condition); \
    std::exit(1); } } while (false)

void checkArrival(const Map& map,const State& s,const Enemy& e,bool waiting) {
    const auto& room = map.rooms[s.room];
    REQUIRE(e.action==EnemyAction::Idle && e.hp>0);
    REQUIRE(e.radius>0 && map.walkable(e.pos,e.radius));
    REQUIRE(map.clearSegment(e.pos,room.center,e.radius));
    REQUIRE(dist(e.pos,room.center)+e.radius<=room.radius+.001f);
    REQUIRE((e.pattern<0)==waiting);
    if (!waiting) REQUIRE(e.duration>=.6f);
    for (const Player& p:s.players)
        if (p.active) REQUIRE(dist(e.pos,p.pos)>=3.69f+e.radius);
    for (int i=0; i<s.enemyCount; ++i) {
        const auto& other = s.enemies[i];
        if (other.id!=e.id && other.hp>0)
            REQUIRE(dist(e.pos,other.pos)>=e.radius+other.radius);
    }
    REQUIRE((e.kind==EnemyKind::Elite)==(e.affix!=Affix::None));
    REQUIRE(unsigned(e.affix)<=unsigned(Affix::Rupture));
}

struct Opening {
    int firstTick{}, total{}, peak{};
    bool attacked{};
};

Opening opening(const Map& map,Difficulty tier,unsigned depth,bool squad=false) {
    Sim sim(map,Diver::Vesper,false,depth,map.seed,0,tier);
    State& s = sim.state;
    REQUIRE(s.phase==RunPhase::Combat && s.wave==1 && s.waveTotal==2);
    REQUIRE(s.reinforcements>0 && s.enemyCount>=4);
    REQUIRE(s.enemies[0].kind==EnemyKind::Raider);
    REQUIRE(s.enemies[1].kind==EnemyKind::Gunner);
    REQUIRE(s.enemies[2].kind==EnemyKind::Warden);
    REQUIRE(s.enemies[3].kind==EnemyKind::Raider);
    for (int i=0; i<s.enemyCount; ++i) {
        const auto& e=s.enemies[i];
        checkArrival(map,s,e,true);
        if (i<4) REQUIRE(dist(e.pos,map.spawn)<9.f);
    }
    if (squad) sim.setRoster(15);
    Opening result{};
    bool grenadier=false;
    for (int tick=1; tick<=1200; ++tick) {
        const int before = s.remaining;
        for (Player& p:s.players) if (p.active) p.invuln=2.0f;
        sim.step({});
        REQUIRE(s.phase==RunPhase::Combat && s.wave==1);
        REQUIRE(s.remaining==s.enemyCount && s.enemyCount<=MaxEnemies);
        if (tick==1) result.total=s.remaining+s.reinforcements;
        // Repeated seat changes must not enqueue the same group twice.
        if (squad && tick==12) sim.setRoster(1);
        if (squad && tick==20) sim.setRoster(15);
        REQUIRE(s.remaining+s.reinforcements==result.total);
        for (int i=before; i<s.enemyCount; ++i) {
            const auto& e = s.enemies[i];
            checkArrival(map,s,e,false);
            grenadier |= e.kind==EnemyKind::Hexer;
            if (!result.firstTick) result.firstTick=tick;
        }
        for (int i=0; i<s.eventCount; ++i)
            result.attacked |= s.events[i].kind==EventKind::EnemyAttack;
        result.peak=std::max(result.peak,s.remaining);
        if (!s.reinforcements && result.attacked) break;
    }
    REQUIRE(result.firstTick>=48 && result.firstTick<270);
    REQUIRE(result.attacked && grenadier && s.reinforcements==0);
    return result;
}

void pressure() {
    const Map map = generateMap(24017);
    const auto story = opening(map,Difficulty::Story,1);
    const auto standard = opening(map,Difficulty::Standard,1);
    const auto repeat = opening(map,Difficulty::Standard,1);
    const auto assault = opening(map,Difficulty::Onslaught,1);
    const auto cat = opening(map,Difficulty::Cataclysm,1);
    const auto deep = opening(map,Difficulty::Cataclysm,8);
    const auto squad = opening(map,Difficulty::Standard,1,true);
    REQUIRE(story.total<standard.total && standard.total<assault.total && assault.total<cat.total);
    REQUIRE(repeat.firstTick==standard.firstTick && repeat.peak==standard.peak);
    REQUIRE(squad.total>standard.total);
    REQUIRE(standard.peak<=20 && deep.peak>=100 && deep.peak>=3*cat.peak);
    std::set<int> timings;
    for (unsigned seed=24017; seed<=24024; ++seed)
        timings.insert(opening(generateMap(seed),Difficulty::Standard,1).firstTick);
    REQUIRE(timings.size()>=5);
}

// Exercise both limits. First leave a full horde alone, then retire one
// cohort at a time while its corpses still occupy the compact prefix.
void saturation() {
    const Map map = generateMap(24019);
    Sim sim(map,Diver::Vesper,false,std::numeric_limits<unsigned>::max(),
            map.seed,0,Difficulty::Cataclysm);
    sim.setRoster(15);
    State& s = sim.state;
    // Four players spread across the safe apron deny the usual lanes.
    for (int i=0; i<MaxPlayers; ++i)
        s.players[i].pos=map.rooms[0].center+dir(float(i)*1.570796327f)*4.8f;
    int total=0, retired=0;
    for (int t=0; t<1000; ++t) {
        for (Player& p:s.players) p.invuln=2;
        sim.step({});
        if (t==0) total=s.remaining+s.reinforcements;
        REQUIRE(total>=200 && total<=255);
        REQUIRE(s.remaining+retired+s.reinforcements==total);
        REQUIRE(s.remaining<=s.enemyCount && s.enemyCount<=MaxEnemies);
        REQUIRE(s.phase==RunPhase::Combat && s.wave==1);
        if (t==310) {
            REQUIRE(s.remaining>=105 && s.reinforcements>0);
            // Make every free slot a fading body through the next retry.
            while (s.enemyCount<MaxEnemies) {
                auto& e=s.enemies[s.enemyCount++];
                e={};
                e.action=EnemyAction::Dead;
                e.duration=.38f;
            }
        }
        if (t>=310 && (t-310)%65==0) {
            for (int i=0; i<24; ++i) {
                auto& e=s.enemies[i];
                REQUIRE(e.hp>0);
                e.hp=0; e.phase=0; e.duration=.38f; e.action=EnemyAction::Dead;
                --s.remaining; ++retired;
            }
        }
        if (!s.reinforcements) break;
    }
    REQUIRE(retired>100 && !s.reinforcements && retired+s.remaining==total);
}

// Fast-forward kills between groups so every sector's wave boundaries,
// empty-wave handoff and boss fallback can be tested across many seeds.
struct Tour {
    int bodies{}, waves{}, elites{};
    unsigned affixes{}, kinds{}, lengths{};
};

Tour tour(const Map& map,Difficulty tier,unsigned depth) {
    Sim sim(map,Diver::Vesper,false,depth,map.seed,0,tier);
    auto& s=sim.state;
    Tour result{};
    int outstanding=0;
    for (int tick=0; tick<1400; ++tick) {
        std::array<Input,MaxPlayers> inputs{};
        if (s.phase==RunPhase::Choice || s.phase==RunPhase::Travel) {
            const int target = s.room+int(s.phase==RunPhase::Choice);
            REQUIRE(outstanding==0 && target<RoomCount);
            s.players[0].pos=map.rooms[target].center;
            inputs[0].choice=0;
        } else {
            REQUIRE(s.phase==RunPhase::Combat);
            REQUIRE(s.wave>=1 && s.wave<=s.waveTotal && s.waveTotal<=3);
            REQUIRE(s.enemyCount==s.remaining);
            if (s.room==RoomCount-1) {
                REQUIRE(s.remaining==1 && !s.reinforcements && s.waveTotal==1);
                const auto& boss=s.enemies[0];
                checkArrival(map,s,boss,false);
                REQUIRE(boss.kind==EnemyKind::Boss && boss.bossForm==s.bossForm);
                return result;
            }
            if (outstanding>0) REQUIRE(s.remaining+s.reinforcements==outstanding);
            else if (s.remaining>0) {
                result.lengths |= 1u<<s.waveTotal;
                ++result.waves;
            }
            outstanding=s.reinforcements;
            result.bodies+=s.remaining;
            for (int i=0; i<s.enemyCount; ++i) {
                const auto& e=s.enemies[i];
                checkArrival(map,s,e,!tick);
                result.kinds |= 1u<<unsigned(e.kind);
                if (e.kind==EnemyKind::Elite) {
                    ++result.elites;
                    result.affixes |= 1u<<unsigned(e.affix);
                }
            }
            s.enemyCount=0;
            s.remaining=0;
        }
        sim.step(inputs);
    }
    REQUIRE(false);
    return result;
}

// Traverse ordinary wave transitions while clearing unrelated enemies in
// one tick. Leave the radio crew in play to exercise the full countdown.
void calls() {
    for(bool stop:{false,true})for(auto tier:{Difficulty::Story,Difficulty::Standard,
                                               Difficulty::Onslaught,Difficulty::Cataclysm}){
        auto map=generateMap(24021);
        Sim sim(map,Diver::Vesper,false,1,map.seed,0,tier);
        sim.setRoster(3,0,Party{Diver::Vesper,Diver::Sable});
        auto& s=sim.state;
        int seen=0;
        std::set<int> sectors;
        for(int t=0;t<4000 && s.room!=RoomCount-1;++t) {
            std::array<Input,MaxPlayers> in{};
            for(auto& p:s.players)if(p.active)p.invuln=500.f;
            if(s.phase==RunPhase::Choice || s.phase==RunPhase::Travel){
                const int room=s.room+int(s.phase==RunPhase::Choice);
                for(int i=0;i<2;++i) {
                    in[i].choice=0;
                    s.players[i].pos=map.rooms[room].center;
                }
            }else if(s.call.phase==CallPhase::Calling){
                REQUIRE(s.phase==RunPhase::Combat && s.call.ticks==BanditCall::duration);
                REQUIRE(s.room>0 && s.room<RoomCount-1 && sectors.insert(s.room).second);
                ++seen;
                const auto radio=s.call;
                auto begin=s.enemies.begin();
                auto caller=std::find_if(begin,begin+s.enemyCount,[&](const Enemy& e){return radio.marks(e.id);});
                REQUIRE(caller!=begin+s.enemyCount && caller->hp>0);
                REQUIRE(caller->kind==EnemyKind::Warden || caller->kind==EnemyKind::Gunner ||
                        caller->kind==EnemyKind::Hexer);
                // Move it to index zero, leave one caller and no queued group.
                // The objective must survive compaction with no queued bodies.
                for(auto it=begin;it!=begin+s.enemyCount;++it)if(it!=caller){
                    it->hp=0;it->action=EnemyAction::Dead;it->phase=1;it->duration=.38f;
                }
                s.remaining=1;s.reinforcements=0;
                s.players[0].ultimate=20;s.players[1].ultimate=96;
                for(int n=1;n<BanditCall::duration;++n) {
                    sim.step(in);
                    REQUIRE(s.call.marks(radio.target) && s.call.ticks==BanditCall::duration-n);
                }
                if(stop){
                    s.enemies[0].hp=0;s.enemies[0].action=EnemyAction::Dead;s.remaining=0;
                }
                sim.step(in);
                if(stop){
                    REQUIRE(s.call.phase==CallPhase::Jammed && s.reinforcements==0);
                    REQUIRE(s.players[0].ultimate==20+BanditCall::bonus && s.players[1].ultimate==100);
                }else{
                    REQUIRE(s.call.phase==CallPhase::Answered && !s.call.marks(radio.target));
                    REQUIRE(s.remaining+s.reinforcements==1+radio.strength);
                    REQUIRE(s.players[0].ultimate==20 && s.players[1].ultimate==96);
                }
                sim.step(in);
                REQUIRE(s.players[0].ultimate==(stop?20+BanditCall::bonus:20));
                continue;
            }else{
                REQUIRE(s.phase==RunPhase::Combat);
                s.remaining=s.enemyCount=0;
            }
            sim.step(in);
        }
        REQUIRE(s.room==RoomCount-1 && seen==int(tier));
        REQUIRE(s.call.phase==CallPhase::Quiet);
    }
}

void districts() {
    unsigned kinds=0, affixes=0, lengths=0;
    for (unsigned seed=24017; seed<=24032; ++seed) {
        const Map m=generateMap(seed);
        const auto standard=tour(m,Difficulty::Standard,1);
        REQUIRE(standard.elites>=3);
        REQUIRE(standard.waves>=7 && standard.waves<=11);
        kinds |= standard.kinds;
        affixes |= standard.affixes;
        lengths |= standard.lengths;
        if (seed<=24020) {
            const auto deep=tour(m,Difficulty::Cataclysm,8);
            REQUIRE(deep.elites>standard.elites);
            REQUIRE(deep.bodies>900 && deep.bodies>standard.bodies*4);
        }
    }
    REQUIRE((lengths&14u)==14u);
    REQUIRE((affixes&30u)==30u);
    for (auto kind : {EnemyKind::Raider,EnemyKind::Gunner,EnemyKind::Warden,EnemyKind::Hexer,
                      EnemyKind::Hound,EnemyKind::Drone,EnemyKind::Breaker,EnemyKind::Spitter,
                      EnemyKind::Brute,EnemyKind::Elite})
        REQUIRE((kinds&(1u<<unsigned(kind)))!=0);
}

} // namespace

int main() {
    pressure();
    saturation();
    districts();
    calls();
    std::puts("Director: timed flanks, district crews, escalation, safe entry and queue recovery passed.");
}
