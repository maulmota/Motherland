#include "game.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numbers>
#include <set>
#include <vector>

namespace {
using namespace ml;
using enum EnemyAction;
using enum EnemyKind;
using Commands = std::array<Input,MaxPlayers>;

[[noreturn]] void fail(const char* check, int line) {
    std::fprintf(stderr,"outlaw_tests.cpp(%d) %s\n",line,check);
    std::exit(1);
}
#define CHECK(test) do { if (!(test)) fail(#test,__LINE__); } while(false)
bool close(float a, float b) { return std::abs(a-b)<0.001f; }
int events(const State& s, EventKind kind) {
    int n = 0;
    for (int i=0; i<s.eventCount; ++i) n += s.events[i].kind==kind;
    return n;
}

struct Attack {
    EnemyKind kind;
    float body, distance, radius, damage;
    int windupTicks;
    float strike, recover, runStart, travel;
};
constexpr Attack attacks[] = {
    {Raider, .48f, 3, 1.12f,10,33,.18f,.52f,.60f,2.0f},
    {Gunner, .53f, 7,  .18f, 8,51,.20f,.65f,1.f, 0.f},
    {Drone,  .46f, 8,  .52f,12,60,.20f,.65f,1.f, 0.f},
    {Breaker,1.04f,6, 2.25f,19,72,.30f,.95f,.50f,4.8f}
};

Map range() {
    Map m;
    m.tiles.fill(Tile::Asphalt);
    m.spawn = {20,20.5f};
    for (int i=0; i<RoomCount; ++i) m.rooms[i] = {{20+16*float(i),20.5f},10};
    return m;
}

// Wait out the first gate agent's private readiness timer on a test range.
// After that every phase, movement and contact is driven by Sim::step.
Enemy& place(Sim& sim, const Attack& a) {
    State& s = sim.state;
    s.enemyCount = s.remaining = 1;
    s.reinforcements = 0;
    Enemy& e = s.enemies[0];
    e = {};
    e.id = 100;
    e.pos = s.players[0].pos;
    e.kind = a.kind;
    e.radius = a.body;
    e.hp = e.maxHp = 200;
    e.duration = .7f;
    s.players[0].pos.x += a.distance;
    s.players[0].invuln = 0;
    return e;
}

void start(Sim& sim) {
    const Enemy& e = sim.state.enemies[0];
    for (int t=0; t<60 && e.action!=Windup; ++t) sim.step({});
    CHECK(e.action==Windup && e.phase==0 && e.pattern==0);
}

void contact(const Attack& a) {
    const Map m = range();
    Sim sim(m);
    auto& s = sim.state;
    const Player& p = s.players[0];
    const Enemy& e = place(sim,a);
    start(sim);
    const Vec2 origin = e.pos, target = e.target;
    const bool cannon = a.kind==Gunner, beam = a.kind==Drone;
    const auto element = beam ? Element::Arc : Element::Fire;
    CHECK(close(e.duration,a.windupTicks*TickDt));
    CHECK(close(dist(origin,target),beam ? 12.f : a.distance));
    const auto marker = cannon ? 0u : s.hazards[0].id;
    float previous = 0;
    for (int t=0; t<a.windupTicks; ++t) {
        CHECK(e.action==Windup && e.target==target && p.hp==p.maxHp);
        CHECK(s.hazardCount==(cannon ? 0 : 1));
        if (!cannon) {
            const auto& h = s.hazards[0];
            CHECK(h.id==marker && h.hostile && h.element==element);
            CHECK(h.kind==(beam ? HazardKind::Beam : HazardKind::Slam));
            CHECK(h.to==target && h.pos==(beam ? origin : target));
            CHECK(close(h.phase,e.phase) && close(h.radius,a.radius) && h.duration==e.duration);
        }
        if (e.phase<=a.runStart) CHECK(e.pos==origin);
        const float travel = dist(origin,e.pos);
        CHECK(travel>=previous && travel-previous<.25f);
        previous = travel;
        sim.step({});
    }
    CHECK(e.action==Strike && e.phase==0 && e.duration==a.strike);
    CHECK(close(dist(origin,e.pos),a.travel) && a.travel-previous<.25f);
    CHECK(events(s,EventKind::EnemyAttack)==1);
    for (int i=0; i<s.eventCount; ++i) if (s.events[i].kind==EventKind::EnemyAttack) {
        const Event& hit = s.events[i];
        CHECK(hit.id==e.id && hit.from==e.pos && hit.to==target && hit.element==element);
    }
    CHECK(s.hazardCount==(cannon ? 3 : 0));
    int hits = events(s,EventKind::Hurt);
    CHECK(hits==(cannon ? 0 : 1));
    for (int i=0; i<s.hazardCount; ++i) {
        const auto& h = s.hazards[i];
        CHECK(h.hostile && h.kind==HazardKind::Bolt && h.element==element && h.phase==0);
        CHECK(close(h.radius,a.radius) && close(length(h.vel),11.2f));
        CHECK(close(yaw(h.vel),float(i-1)*std::numbers::pi_v<float>/15.f));
    }
    bool recovered = false;
    for (int t=0; t<100 && e.action!=Chase; ++t) {
        if (e.action==Recover) { recovered = true; CHECK(e.duration==a.recover); }
        sim.step({});
        CHECK(events(s,EventKind::EnemyAttack)==0);
        hits += events(s,EventKind::Hurt);
    }
    CHECK(recovered && e.action==Chase && hits==1 && close(p.hp,p.maxHp-a.damage));
}

void escape(const Attack& a) {
    const Map m = range();
    Sim sim(m);
    const auto& s = sim.state;
    const auto& e = place(sim,a);
    start(sim);
    // A Gunner tracks the first change of direction, then commits even if
    // the player reverses. The other three commit on the first tell.
    Commands in{};
    in[0].move = {0,1};
    if (a.kind==Gunner) {
        for (int i=0; i<21; ++i) sim.step(in);
        CHECK(e.yaw>.18f && e.target.z>m.spawn.z+1.f);
        in[0].move = {0,-1};
    }
    const Vec2 mark = e.target;
    const float heading = e.yaw;
    for (int i=0; i<80 && e.action==Windup; ++i) {
        sim.step(in);
        CHECK(e.target==mark && heading==e.yaw);
    }
    CHECK(e.action==Strike);
    for (int i=0; i<76 && s.hazardCount; ++i) sim.step(in);
    CHECK(!s.hazardCount && s.players[0].hp==s.players[0].maxHp);
}

void interrupt(const Attack& a) {
    const Map m = range();
    Sim sim(m,Diver::Sable);
    const auto& s = sim.state;
    const auto& e = place(sim,a);
    start(sim);
    for (int i=0; i<a.windupTicks-8; ++i) sim.step({});
    Commands in{};
    in[0].attack = true;
    in[0].aim = std::numbers::pi_v<float>;
    for (int i=0; i<7 && e.action==Windup; ++i) sim.step(in);
    CHECK(e.action==Stagger && events(s,EventKind::Hit)==1 && s.hazardCount==0);
    for (int i=0; i<12; ++i) {
        sim.step({});
        CHECK(!events(s,EventKind::EnemyAttack) && !events(s,EventKind::Hurt));
    }
}

void cover(const Attack& a) {
    Map m = range();
    for (int z=0; z<MapSize; ++z) m.tiles[MapSize*z+21] = Tile::Block;
    m.spawn.x -= .25f;
    Sim sim(m);
    const auto& e = place(sim,a);
    for (int t=0; t<90; ++t) {
        sim.step({});
        CHECK(e.action!=Windup && !sim.state.hazardCount && m.walkable(e.pos,e.radius));
    }
}

void clippedRush() {
    Map m = range();
    m.tiles[21*MapSize+24] = Tile::Block;
    Sim sim(m);
    const auto& e = place(sim,attacks[3]);
    start(sim);
    const Vec2 mark = e.target;
    CHECK(mark.x>24.f && mark.x<25.f);
    for (int i=0; i<72; ++i) {
        sim.step({});
        CHECK(m.walkable(e.pos,e.radius) && close(e.pos.z,m.spawn.z) && e.target==mark);
    }
    CHECK(e.action==Strike && close(dist(e.pos,mark),1.2f));
    CHECK(events(sim.state,EventKind::Hurt)==1);
}

void edgeOfRush(const Attack& a) {
    const Map m = range();
    Sim sim(m);
    sim.setRoster(3);
    auto& s = sim.state;
    const auto& e = place(sim,a);
    s.players[0].pos.x += a.radius-.1f;
    s.players[1].pos = m.spawn+Vec2{12,0};
    start(sim);
    CHECK(e.pos==m.spawn && close(dist(e.pos,e.target),a.distance));
    // A partner crosses the approach after the circle has been drawn.
    s.players[1].pos = m.spawn+Vec2{1.f,0};
    s.players[1].invuln = 0;
    for (int i=0; i<a.windupTicks; ++i) sim.step({});
    CHECK(e.action==Strike && close(dist(e.pos,m.spawn),a.travel));
    CHECK(s.players[0].hp==100-a.damage && s.players[1].hp==100);
}

void beamCover() {
    for (bool wall : {false,true}) {
        Map m = range();
        if (wall) m.tiles[20*MapSize+29] = Tile::Block;
        Sim sim(m);
        sim.setRoster(3);
        auto& s = sim.state;
        const auto& e = place(sim,attacks[2]);
        s.players[1].pos = m.spawn+Vec2{11,0};
        s.players[1].invuln = 0;
        start(sim);
        CHECK(close(e.target.x,wall ? 29.f : 32.f));
        for (int i=0; i<60; ++i) sim.step({});
        CHECK(events(s,EventKind::Hurt)==(wall ? 1 : 2));
        CHECK(s.players[0].hp==88 && s.players[1].hp==(wall ? 100 : 88));
    }
}

void cannonFan() {
    const Map m = range();
    Sim sim(m);
    auto& s = sim.state;
    place(sim,attacks[1]);
    s.players[0].pos = m.spawn+Vec2{1.5f,0};
    start(sim);
    for (int i=0; i<51; ++i) sim.step({});
    CHECK(s.hazardCount==3);
    int hurt = 0;
    for (int i=0; i<15; ++i) { sim.step({}); hurt += events(s,EventKind::Hurt); }
    CHECK(!s.hazardCount && hurt==1 && s.players[0].hp==92);
}

void cannonSeatAndCover() {
    Map m = range();
    for (int z=0; z<MapSize; ++z) m.tiles[z*MapSize+25] = Tile::Block;
    Sim sim(m);
    sim.setRoster(3);
    auto& s = sim.state;
    const auto& e = place(sim,attacks[1]);
    const Vec2 lock = m.spawn+Vec2{4,0};
    s.players[1].pos = lock;
    start(sim);
    CHECK(e.target==lock);
    // The original target leaves during tracking. The incoming seat does
    // not inherit the aim and the other diver is safe behind the wall.
    sim.setRoster(1);
    sim.setRoster(3);
    s.players[1].pos = m.spawn+Vec2{1,3};
    for (int i=0; i<51; ++i) { sim.step({}); CHECK(e.target==lock); }
    CHECK(s.hazardCount==3);
    for (int i=0; i<35; ++i) sim.step({});
    CHECK(!s.hazardCount && s.players[0].hp==100 && s.players[1].hp==100);
}

void footwork() {
    const Map m = range();
    for (const auto& a : attacks) {
        Sim sim(m);
        auto& e = place(sim,a);
        e.action = Chase;
        sim.state.players[0].pos = m.spawn+Vec2{a.kind==Drone ? 7.f : 5.f,0};
        sim.step({});
        CHECK(e.action==Chase);
        switch (a.kind) {
        case Raider:  CHECK(e.vel.x>0 && std::abs(e.vel.z)>1.f); break;
        case Gunner:  CHECK(e.vel.x<0 && std::abs(e.vel.z)>.5f); break;
        case Drone:   CHECK(close(e.vel.x,0) && std::abs(e.vel.z)>2.f); break;
        case Breaker: CHECK(e.vel.x>2.f && close(e.vel.z,0)); break;
        default: CHECK(false);
        }
    }
}

using Counts = std::array<int,enemyKindCount>;
struct Group {
    int room{}, wave{};
    Counts kinds{};
    bool operator==(const Group&) const = default;
};
struct District {
    Counts kinds{};
    std::array<Counts,RoomCount> rooms{};
    std::vector<Group> groups;
    std::vector<int> waves;
    int gateTick{}, total{}, light{};
    bool operator==(const District&) const = default;
};

int bandits(const Counts& kinds) {
    return kinds[unsigned(Raider)]+kinds[unsigned(Gunner)]+kinds[unsigned(Warden)]+kinds[unsigned(Hexer)];
}

// Let the first reinforcement reach a live gate fight on the generated map.
// Then retire inspected groups to isolate composition from player skill.
// Wave changes, travel, crew draws and the boss handoff still belong to Sim.
District inspect(std::uint32_t seed,std::uint32_t depth,int party) {
    const Map m=generateMap(seed);
    Sim sim(m,Diver::Vesper,false,depth,seed);
    sim.setRoster(std::uint8_t((1u<<party)-1));
    State& s=sim.state;
    District result{};
    int observed=0, booked=0, previousRoom=-1, previousWave=-1;
    for (int tick=0; tick<1800 && s.phase!=RunPhase::Victory; ++tick) {
        CHECK(s.room>=0 && s.room<RoomCount);
        CHECK(s.remaining==s.enemyCount && s.enemyCount>=0 && s.enemyCount<=MaxEnemies);
        CHECK(s.reinforcements>=0 && s.reinforcements<=255);
        CHECK(s.eventCount>=0 && s.eventCount<=MaxEvents);
        CHECK(s.hazardCount>=0 && s.hazardCount<=MaxHazards);
        Commands input{};
        for (auto& p:s.players) if (p.active) p.invuln=2.f;
        if (s.phase==RunPhase::Choice) {
            CHECK(!s.remaining && !s.reinforcements && !booked);
            for (auto& command:input) command.choice=0;
        } else if (s.phase==RunPhase::Travel) {
            CHECK(!s.wave && !s.remaining);
            for (auto& p:s.players) if (p.active) p.pos=m.rooms[s.room].center;
        } else {
            CHECK(s.phase==RunPhase::Combat && s.wave>=1 && s.wave<=s.waveTotal && s.waveTotal<=3);
            if (s.enemyCount>observed) {
                if (s.room!=previousRoom || s.wave!=previousWave) {
                    CHECK(!booked);
                    CHECK(s.room==previousRoom ? s.wave==previousWave+1 :
                                                 s.room==previousRoom+1 && s.wave==1);
                    previousRoom=s.room;
                    previousWave=s.wave;
                    result.waves.push_back(0);
                }
                Group group{s.room,s.wave};
                for (int i=observed; i<s.enemyCount; ++i) {
                    const auto& e=s.enemies[i];
                    CHECK(e.hp>0 && e.hp==e.maxHp && e.radius>0 && m.walkable(e.pos,e.radius));
                    CHECK(unsigned(e.kind)<result.kinds.size());
                    ++result.kinds[unsigned(e.kind)];
                    ++result.rooms[s.room][unsigned(e.kind)];
                    ++group.kinds[unsigned(e.kind)];
                    ++result.waves.back();
                    ++result.total;
                    if (e.kind==Hound && e.radius<.42f) { CHECK(e.hp==22); ++result.light; }
                    if (e.kind==Warden) CHECK(close(e.radius,.65f));
                    if (e.kind==Hexer) CHECK(close(e.radius,.51f));
                    for (const auto& a:attacks) if (e.kind==a.kind) CHECK(close(e.radius,a.body));
                    CHECK((e.kind==Elite)==(e.affix!=Affix::None));
                }
                result.groups.push_back(group);
                if (observed) {
                    CHECK(result.groups.size()==2 && group.kinds[unsigned(Hexer)]>0);
                    result.gateTick=int(s.tick);
                }
                if (booked) CHECK(booked==s.remaining-observed+s.reinforcements);
                booked=s.reinforcements;
                observed=s.enemyCount;
                if (result.gateTick) {
                    s.enemyCount=s.remaining=observed=0;
                    s.hazardCount=0;
                }
            }
        }
        sim.step(input);
        // The constructor starts solo. The first host tick adds party slots.
        if (!tick) booked=s.reinforcements;
    }
    CHECK(s.phase==RunPhase::Victory && !booked && !s.remaining && !s.reinforcements);
    CHECK(result.gateTick>0 && result.gateTick<270);
    CHECK(result.waves.size()>=8 && result.waves.size()<=12);
    CHECK(result.kinds[unsigned(Boss)]==1 && result.waves.back()==1);
    CHECK(result.groups.back().room==RoomCount-1);
    CHECK(result.groups.front().kinds[unsigned(Raider)]>=2);
    CHECK(result.groups.front().kinds[unsigned(Warden)] && result.groups.front().kinds[unsigned(Gunner)]);
    CHECK(result.kinds[unsigned(Hexer)] && result.light>0);
    for (int room=1; room<RoomCount-1; ++room) CHECK(result.rooms[room][unsigned(Elite)]>0);
    return result;
}

void encounters() {
    std::array<Counts,themeCount> totals{};
    std::array<std::set<Counts>,themeCount> mixes{};
    std::array<std::set<int>,themeCount> times{};
    for (std::uint32_t seed=24017; seed<24017+16*themeCount; ++seed) {
        const auto biome=unsigned(themeFor(seed));
        const District d=inspect(seed,1,1);
        if(biome<unsigned(Theme::Frost))CHECK(bandits(d.kinds)*5>=d.total);
        else {
            const auto local=biome==unsigned(Theme::Frost) ? d.kinds[unsigned(Skater)]+d.kinds[unsigned(Howitzer)] :
                                                            d.kinds[unsigned(Leech)]+d.kinds[unsigned(Conduit)];
            CHECK(local>0 && (bandits(d.kinds)+local)*5>=d.total);
        }
        int occupied=0;
        for (const auto& room:d.rooms) occupied+=bandits(room)>0;
        CHECK(occupied>=3);
        mixes[biome].insert(d.kinds);
        times[biome].insert(d.gateTick);
        for (unsigned i=0; i<d.kinds.size(); ++i) totals[biome][i]+=d.kinds[i];
    }
    // The same biome offers different crews and timing. Its signature
    // specialist should still be overrepresented across complete districts.
    constexpr EnemyKind signature[]{Spitter,Drone,Gunner,Breaker,Skater,Leech};
    for (unsigned biome=0; biome<totals.size(); ++biome) {
        CHECK(mixes[biome].size()>=12 && times[biome].size()>=8);
        for (auto kind:{Raider,Gunner,Warden,Hexer,Drone,Breaker,Spitter,Brute})
            CHECK(totals[biome][unsigned(kind)]>0);
        const auto specialist=unsigned(signature[biome]);
        for (unsigned other=0; other<totals.size(); ++other)
            if (other!=biome) CHECK(totals[biome][specialist]>totals[other][specialist]);
    }
    for (std::uint32_t seed=24017; seed<=24022; ++seed) {
        const District solo=inspect(seed,1,1);
        CHECK(solo==inspect(seed,1,1));
        const District squad=inspect(seed,1,4);
        CHECK(squad.waves.size()==solo.waves.size());
        for (std::size_t i=0; i+1<solo.waves.size(); ++i)
            CHECK(squad.waves[i]==solo.waves[i]+solo.waves[i]*3/4);
        const District deep=inspect(seed,8,4);
        CHECK(deep.total>2*squad.total && deep.light>squad.light*2);
        CHECK(deep.kinds[unsigned(Elite)]>squad.kinds[unsigned(Elite)]);
        const District cap=inspect(seed,std::numeric_limits<std::uint32_t>::max(),4);
        CHECK(cap.total>deep.total);
        for (int size:cap.waves) CHECK(size>0 && size<=255);
    }
}
} // namespace

int main() {
    for (const auto& a : attacks) {
        contact(a);
        escape(a);
        interrupt(a);
        cover(a);
        if (a.travel>0) edgeOfRush(a);
    }
    clippedRush();
    beamCover();
    cannonFan();
    cannonSeatAndCover();
    footwork();
    encounters();
    std::puts("Motherland outlaw tests passed");
}
