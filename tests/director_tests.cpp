#include "game.hpp"
#include "expedition.hpp"
#include "pilot.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <set>
#include <string_view>

namespace {
using namespace ml;

#define REQUIRE(condition) do { if (!(condition)) { \
    std::fprintf(stderr,"director_tests.cpp line %d: %s\n",__LINE__,#condition); \
    std::exit(1); } } while (false)

static_assert(difficultyCount==7 && unsigned(Difficulty::Insane)==4 &&
              unsigned(Difficulty::InsaneII)==5 && unsigned(Difficulty::InsaneIII)==6);
static_assert(lastDifficulty==Difficulty::InsaneIII && !validDifficulty(Difficulty(7)));
static_assert(maxBaseWave==248 && maxWave==1240 && maxLiveWave==116 && maxLiveRaid==15);
constexpr int counts[]{1,1,1,1,3,4,5};
constexpr Difficulty insaneTiers[]{Difficulty::Insane,Difficulty::InsaneII,Difficulty::InsaneIII};
static_assert(std::size(counts)==difficultyCount);

void difficultyIds() {
    constexpr std::string_view names[]{"Story","Standard","Onslaught","Cataclysm","INSANE","INSANE II","INSANE III"};
    constexpr std::string_view ids[]{"story","standard","onslaught","cataclysm","insane","insane-ii","insane-iii"};
    static_assert(std::size(names)==difficultyCount && std::size(ids)==difficultyCount);
    Difficulty parsed{};
    for(int i=0;i<difficultyCount;++i) {
        const auto tier=Difficulty(i);
        REQUIRE(validDifficulty(tier) && difficultyName(tier)==names[i]);
        REQUIRE(waveMultiplier(tier)==counts[i]);
        const auto number=std::string_view("0123456").substr(i,1);
        for(auto value:{ids[i],names[i],number})REQUIRE(parseDifficulty(value,parsed) && parsed==tier);
    }
    REQUIRE(parseDifficulty("Insane",parsed) && parsed==Difficulty::Insane);
    for(auto id:{"insane2","insane-2","Insane II","insane ii"})
        REQUIRE(parseDifficulty(id,parsed) && parsed==Difficulty::InsaneII);
    for(auto id:{"insane3","insane-3","Insane III","insane iii"})
        REQUIRE(parseDifficulty(id,parsed) && parsed==Difficulty::InsaneIII);
    for(auto id:{"","-1","7","05","6x","insane-iv","insane4","insane-","insane-iii "})
        REQUIRE(!parseDifficulty(id,parsed) && parsed==Difficulty::InsaneIII);
}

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
        if ((!s.reinforcements || result.peak==maxLiveWave) && result.attacked) break;
    }
    constexpr int earliest[]{48,48,48,48,30,27,24};
    REQUIRE(result.firstTick>=earliest[int(tier)] && result.firstTick<270);
    REQUIRE(result.attacked && grenadier);
    REQUIRE(s.reinforcements==std::max(0,result.total-maxLiveWave));
    return result;
}

void pressure() {
    const Map map = generateMap(24017);
    const auto story = opening(map,Difficulty::Story,1);
    const auto standard = opening(map,Difficulty::Standard,1);
    const auto repeat = opening(map,Difficulty::Standard,1);
    const auto assault = opening(map,Difficulty::Onslaught,1);
    const auto cat = opening(map,Difficulty::Cataclysm,1);
    for(auto tier:insaneTiers) {
        const auto insane=opening(map,tier,1);
        REQUIRE(insane.total==counts[int(tier)]*cat.total);
        REQUIRE(insane.peak==maxLiveWave && insane.firstTick<cat.firstTick);
    }
    const auto deep = opening(map,Difficulty::Cataclysm,8);
    const auto squad = opening(map,Difficulty::Standard,1,true);
    REQUIRE(story.total<standard.total && standard.total<assault.total && assault.total<cat.total);
    REQUIRE(repeat.firstTick==standard.firstTick && repeat.peak==standard.peak);
    REQUIRE(squad.total>standard.total);
    REQUIRE(standard.peak>=18 && standard.peak<=21 && deep.peak==116);
    REQUIRE(cat.peak>=54 && cat.peak>=2*standard.peak && deep.peak>=2*cat.peak);
    REQUIRE(deep.total>=3*cat.total && deep.total>=173);
    std::set<int> timings;
    for (unsigned seed=24017; seed<=24024; ++seed)
        timings.insert(opening(generateMap(seed),Difficulty::Standard,1).firstTick);
    REQUIRE(timings.size()>=5);
}

// A future preview must reflect the wave actually paid for, even if a
// human replaces a companion without changing the number of occupied seats.
void gateBudgets() {
    constexpr int initial[]={10,18,34,54}, gain[]={2,7,12,17};
    for(unsigned seed=24017;seed<24033;++seed) {
        const Map map=generateMap(seed);
        for(int t=0;t<difficultyCount;++t)for(unsigned depth:{1u,2u,5u,8u,10001u}) {
            const auto tier=Difficulty(t);
            Sim sim(map,Diver::Vesper,false,depth,seed,0,tier);
            auto& s=sim.state;
            auto due=[&](){return s.remaining+s.reinforcements+s.kills;};
            const int curve=std::min(t,3);
            const int base=std::min(248,initial[curve]+gain[curve]*int(depth-1));
            const int multiplier=counts[t];
            const int solo=due()/multiplier;
            REQUIRE(due()==solo*multiplier);
            if(multiplier>1) {
                Sim cat(map,Diver::Vesper,false,depth,seed,0,Difficulty::Cataclysm);
                REQUIRE(solo==cat.state.remaining+cat.state.reinforcements);
            }
            REQUIRE(solo>=base && solo<=std::min(248,base+3));
            REQUIRE(s.remaining>=4 && s.reinforcements>0);
            if(depth==1 && curve==3) {
                REQUIRE(s.enemies[4].kind==EnemyKind::Elite);
                REQUIRE(s.remaining>=24);
            }
            sim.setBots(1);
            sim.step({});
            REQUIRE(due()==partyWave(solo,tier,2,1));
            sim.setBots(0);
            sim.setRoster(3);
            sim.step({});
            const int duo=partyWave(solo,tier,2,0);
            REQUIRE(due()==duo);
            sim.setRoster(1);
            sim.step({});
            sim.setRoster(3);
            sim.step({});
            REQUIRE(due()==duo);
            sim.setRoster(15);
            sim.step({});
            REQUIRE(due()==partyWave(solo,tier,4,0) && due()<=multiplier*248);
        }
    }
}

struct Sector {
    int waves{},elites{},callWave{},strength{};
    std::array<int,3> bodies{};
};

// Drain whole seeded waves, including the single-wave siege and the
// returning security detail. Jam callers by retiring them with the group.
Sector sector(const Map& map,Difficulty tier,unsigned depth,int room,bool robbed,int seats) {
    Sim sim(map,Diver::Vesper,false,depth,map.seed,0,tier);
    sim.setRoster(std::uint8_t((1u<<seats)-1));
    auto& s=sim.state;
    s.phase=RunPhase::Travel;
    s.room=room;
    s.wave=s.remaining=s.enemyCount=s.reinforcements=s.pickupCount=0;
    s.grid.taken=robbed ? std::uint8_t(1u<<(room-1)) : 0;
    s.grid.traceTicks=robbed ? maxTraceTicks : 0;
    for(auto& p:s.players)if(p.active)p.pos=map.rooms[room].center;
    sim.step({});
    Sector result{};
    result.waves=s.waveTotal;
    REQUIRE(result.waves>=1 && result.waves<=3);
    int pending=0;
    for(int tick=0;tick<500;++tick) {
        REQUIRE(s.phase==RunPhase::Combat && s.wave>=1 && s.wave<=result.waves);
        REQUIRE(s.remaining==s.enemyCount && s.remaining<=116);
        if(pending)REQUIRE(s.remaining+s.reinforcements==pending);
        pending=s.reinforcements;
        result.bodies[s.wave-1]+=s.remaining;
        if(s.call.phase==CallPhase::Calling) {
            REQUIRE(!result.callWave);
            result.callWave=s.wave;
            result.strength=s.call.strength;
        }
        for(int i=0;i<s.enemyCount;++i) {
            checkArrival(map,s,s.enemies[i],false);
            result.elites+=s.enemies[i].kind==EnemyKind::Elite;
        }
        if(s.wave==result.waves && !pending)return result;
        s.enemyCount=s.remaining=0;
        sim.step({});
    }
    REQUIRE(false);
    return {};
}

void insaneBudgets() {
    constexpr unsigned rewards[]{275,325,375};
    for(auto tier:insaneTiers) {
        const int count=counts[int(tier)];
        REQUIRE(heatInterval(tier)==32*60 && renownPercent(1,tier)==rewards[count-3]);
        REQUIRE(hpPercent(1,tier)==114 && attackPercent(1,tier)==230);
        REQUIRE(attackPercent(5,tier)==366 && attackPercent(6,tier)==386);
        REQUIRE(partyWave(baseWave(1,tier),tier,1,0)==54*count);
        REQUIRE(partyWave(baseWave(1,tier)+waveSpread,tier,1,0)==57*count);
        // Party fractions round down and cap in single-wave units, including
        // on the small decks where each seat buys half its street share.
        for(int players=1;players<=MaxPlayers;++players)for(int bots=0;bots<players;++bots)
            for(int base=1;base<=250;++base)for(bool raid:{false,true}) {
                const int weight=2*(players-1)-bots;
                const int paid=std::min(248,base+base*weight/(raid?8:4));
                REQUIRE(partyWave(base,Difficulty::Cataclysm,players,bots,raid)==paid);
                REQUIRE(partyWave(base,tier,players,bots,raid)==count*paid);
            }
    }
    unsigned lengths=0;
    for(unsigned seed=24017;seed<24026;++seed) {
        const auto map=generateMap(seed);
        for(int room=1;room<RoomCount-1;++room)for(bool robbed:{false,true}) {
            const unsigned depth=seed==24025 ? 10001u : 1u;
            const int seats=1+int(seed%4);
            const auto cat=sector(map,Difficulty::Cataclysm,depth,room,robbed,seats);
            REQUIRE(cat.callWave && cat.strength==(depth==1 ? 18:36));
            for(auto tier:insaneTiers) {
                const int count=counts[int(tier)];
                const auto insane=sector(map,tier,depth,room,robbed,seats);
                REQUIRE(cat.waves==insane.waves && cat.callWave==insane.callWave);
                REQUIRE(insane.strength==count*cat.strength);
                REQUIRE(insane.elites>cat.elites);
                lengths|=1u<<insane.waves;
                for(int i=0;i<cat.waves;++i) {
                    REQUIRE(cat.bodies[i]>0 && insane.bodies[i]==count*cat.bodies[i]);
                    REQUIRE(insane.bodies[i]<=248*count && (depth==1 || insane.bodies[i]==248*count));
                }
            }
        }
    }
    REQUIRE(lengths==14);
}

// Observe a real collision after its windup. This catches a preview that
// scales correctly while the authoritative damage path still uses old data.
void houndDamage() {
    const auto map=generateMap(24017);
    for(int t=0;t<difficultyCount;++t)for(unsigned depth:{1u,2u,5u,8u}) {
        const auto tier=Difficulty(t);
        Sim sim(map,Diver::Vesper,false,depth,map.seed,0,tier);
        auto& s=sim.state;
        auto& p=s.players[0];
        p.pos=map.rooms[0].center;
        s.enemyCount=s.remaining=1;
        s.reinforcements=s.pickupCount=0;
        auto& e=s.enemies[0];
        e={};
        e.kind=EnemyKind::Hound;e.id=999;e.hp=e.maxHp=100;
        e.action=EnemyAction::Chase;e.radius=.48f;e.pos=p.pos+Vec2{1.f,0};
        const float before=p.hp;
        bool tell=false;
        for(int tick=0;tick<240 && p.hp==before;++tick) {
            sim.step({});
            tell|=e.action==EnemyAction::Windup;
        }
        REQUIRE(tell && std::abs(before-p.hp-8.f*districtDamage(depth,tier))<.01f);
    }
}

// Exercise both limits. First leave a full horde alone, then retire one
// cohort at a time while its corpses still occupy the compact prefix.
void saturation(Difficulty tier) {
    const Map map = generateMap(24019);
    Sim sim(map,Diver::Vesper,false,std::numeric_limits<unsigned>::max(),
            map.seed,0,tier);
    sim.setRoster(15);
    State& s = sim.state;
    // Four players spread across the safe apron deny the usual lanes.
    for (int i=0; i<MaxPlayers; ++i)
        s.players[i].pos=map.rooms[0].center+dir(float(i)*1.570796327f)*4.8f;
    int total=0, retired=0;
    const int expected=248*counts[int(tier)];
    // The longest queue needs 47 full retirement cycles after the gate fills.
    for (int t=0; t<std::max(2500,310+65*(expected/24+2)); ++t) {
        for (Player& p:s.players) p.invuln=2;
        sim.step({});
        if (t==0) total=s.remaining+s.reinforcements;
        REQUIRE(total==expected);
        REQUIRE(s.remaining<=116);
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
                REQUIRE(s.remaining==counts[int(tier)] && !s.reinforcements && s.waveTotal==1);
                for(int i=0;i<s.remaining;++i) {
                    const auto& boss=s.enemies[i];
                    checkArrival(map,s,boss,false);
                    REQUIRE(boss.kind==EnemyKind::Boss && boss.bossForm==s.bossForm);
                }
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
    for(bool stop:{false,true})for(int index=0;index<difficultyCount;++index) {
        const auto tier=Difficulty(index);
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
                REQUIRE(radio.strength==counts[index]*(6+4*std::min(3,index)));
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
        REQUIRE(s.room==RoomCount-1 && seen==std::min(3,int(tier)));
        REQUIRE(s.call.phase==CallPhase::Quiet);
    }
}

// Leave a deep street full through the radio countdown. Backup can exceed
// the wave ceiling but must never increase the number admitted at once.
void fullRadioQueue() {
    const auto map=generateMap(24017);
    for(auto tier:insaneTiers) {
        Sim sim(map,Diver::Vesper,false,10001,map.seed,0,tier);
        auto& s=sim.state;
        s.phase=RunPhase::Travel;
        s.room=3;
        s.wave=s.remaining=s.enemyCount=s.reinforcements=s.pickupCount=0;
        s.players[0].pos=map.rooms[s.room].center;
        s.players[0].invuln=60;
        const int count=counts[int(tier)];
        for(int t=0;t<1000 && s.call.phase!=CallPhase::Answered;++t) {
            sim.step({});
            REQUIRE(s.phase==RunPhase::Combat && s.remaining<=116);
            for(int i=0;i<s.enemyCount;++i)s.enemies[i].duration=60;
            if(s.call.phase==CallPhase::Quiet && s.remaining==116) {
                // Callers arrive with one of the first two groups.
                s.enemyCount=s.remaining=s.reinforcements=0;
            }
            if(s.call.phase==CallPhase::Calling)
                REQUIRE(s.remaining+s.reinforcements==248*count);
        }
        REQUIRE(s.call.phase==CallPhase::Answered && s.call.strength==36*count);
        for(int t=0;t<110;++t) {
            REQUIRE(s.remaining==116 && s.remaining+s.reinforcements==(248+36)*count);
            sim.step({});
        }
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
        if(seed==24021 || seed==24022) {
            const auto cat=tour(m,Difficulty::Cataclysm,1);
            for(auto tier:insaneTiers) {
                const auto run=tour(m,tier,1);
                REQUIRE(run.waves==cat.waves && run.bodies==counts[int(tier)]*cat.bodies);
            }
        }
    }
    REQUIRE((lengths&14u)==14u);
    REQUIRE((affixes&30u)==30u);
    for (auto kind : {EnemyKind::Raider,EnemyKind::Gunner,EnemyKind::Warden,EnemyKind::Hexer,
                      EnemyKind::Hound,EnemyKind::Drone,EnemyKind::Breaker,EnemyKind::Spitter,
                      EnemyKind::Brute,EnemyKind::Elite})
        REQUIRE((kinds&(1u<<unsigned(kind)))!=0);
}

// Count unique pickup ids, not frames spent on the ground. A pack can be
// consumed during the same tick as the killing blow.
void medicine() {
    constexpr int odds[]{24,48,80,120,360,480,600};
    static_assert(std::size(odds)==difficultyCount);
    for(int i=0;i<difficultyCount;++i) {
        const auto tier=Difficulty(i);
        const int cap=i==0?2:1;
        REQUIRE(difficultyTuning(tier).waves.healOdds==odds[i]);
        REQUIRE(healDropLimit(tier,1)==cap && healDropLimit(tier,2)==cap);
        REQUIRE(healDropLimit(tier,3)==cap+1 && healDropLimit(tier,4)==cap+1);
        int total=0,second=0;
        for(unsigned seed=24017;seed<24033;++seed) {
            auto map=generateMap(seed);
            Sim sim(map,Diver::Rook,false,1,seed,0,tier);
            auto& s=sim.state;
            std::set<std::uint32_t> seen;
            int count[2]{};
            const int timeout=std::max(12000,4000*counts[i]);
            for(int t=0;t<timeout && s.phase==RunPhase::Combat;++t) {
                s.players[0].invuln=1;
                const int wave=s.wave;
                REQUIRE(wave==1 || wave==2);
                std::array<Input,MaxPlayers> in{};
                in[0]=autopilot(s,map,0);
                sim.step(in);
                for(int j=0;j<s.pickupCount;++j) {
                    const auto& p=s.pickups[j];
                    if(p.kind==PickupKind::Heal && seen.insert(p.id).second)++count[wave-1];
                }
                for(int j=0;j<s.eventCount;++j) {
                    const auto& e=s.events[j];
                    if(e.kind==EventKind::Pickup && e.value==float(PickupKind::Heal) &&
                       seen.insert(e.id).second)++count[wave-1];
                }
                REQUIRE(count[wave-1]<=cap);
            }
            REQUIRE(s.phase==RunPhase::Choice);
            total+=count[0]+count[1];
            second+=count[1];
        }
        // Both sparse drops and a fresh budget in the second wave.
        REQUIRE(total>second && second>0 && total<32*cap);
    }
}
} // namespace

int main() {
    difficultyIds();
    pressure();
    gateBudgets();
    insaneBudgets();
    houndDamage();
    saturation(Difficulty::Cataclysm);
    for(auto tier:insaneTiers)saturation(tier);
    districts();
    medicine();
    calls();
    fullRadioQueue();
    std::puts("Director: timed flanks, district crews, escalation, safe entry and queue recovery passed.");
}
