#include "game.hpp"
#include "expedition.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

namespace {
using namespace ml;
[[noreturn]] void fail(const char* condition,int line) {
    std::cerr<<"mote_tests.cpp("<<line<<"): "<<condition<<'\n';
    std::exit(1);
}
#define CHECK(condition) do { if(!(condition))fail(#condition,__LINE__); } while(false)
bool near(float a,float b){return std::abs(a-b)<.002f;}
constexpr unsigned boon(Boon b){return 1u<<unsigned(b);}

Map range() {
    Map map;
    map.seed=24017;
    map.tiles.fill(Tile::Asphalt);
    map.spawn={30.5f,30.5f};
    for(int i=0;i<RoomCount;++i)map.rooms[i]={map.spawn+Vec2{16.f*float(i),0},10};
    return map;
}
struct Trial {
    Map map=range();
    Sim sim;
    State& s=sim.state;
    Player& p=s.players[0];
    std::vector<Event> events;
    explicit Trial(bool alternate=false,std::uint8_t tune=0):sim(map,Diver::Mote,alternate,1,0,tune) {
        CHECK(p.active && p.diver==Diver::Mote && p.alternate==alternate && p.tune==tune);
        CHECK(p.charge==0 && p.hp==85 && p.reach==9.25f);
        s.enemyCount=s.remaining=s.pickupCount=s.hazardCount=s.reinforcements=0;
    }
    Enemy& add(Vec2 offset,EnemyKind kind=EnemyKind::Hound,float hp=1000.f) {
        CHECK(s.enemyCount<MaxEnemies);
        auto& e=s.enemies[s.enemyCount++];
        ++s.remaining;
        e={};
        e.id=1000u+unsigned(s.enemyCount);
        e.kind=kind;
        e.pos=map.spawn+offset;
        e.radius=.4f;
        e.hp=e.maxHp=hp;
        e.duration=300;
        return e;
    }
    void wall(int x) {
        for(int z=0;z<MapSize;++z)map.tiles[z*MapSize+x]=Tile::Ruin;
    }
    void tick(Input input={}) {
        sim.step({input});
        CHECK(s.eventCount>=0 && s.eventCount<=MaxEvents);
        CHECK(p.charge<=3 && !p.focus && !p.trait);
        for(int i=0;i<s.eventCount;++i) {
            const auto& e=s.events[i];
            CHECK(e.kind!=EventKind::Swing && e.kind!=EventKind::Rail && e.kind!=EventKind::Quake);
            CHECK(e.kind!=EventKind::Ignite && e.kind!=EventKind::Corrupt && e.kind!=EventKind::Chain);
            events.push_back(e);
        }
    }
    void run(int frames,Input input={}){while(frames-->0)tick(input);}
    int count(EventKind kind,int value=-1) const {
        return int(std::count_if(events.begin(),events.end(),[&](const auto& e){
            return e.kind==kind && (value<0 || e.value==float(value));
        }));
    }
    const Event& first(EventKind kind) const {
        for(const auto& e:events)if(e.kind==kind)return e;
        fail("missing event",__LINE__);
    }
};

void identityAndAim() {
    static_assert(unsigned(Diver::Mote)==3 && validDiver(Diver::Mote));
    static_assert(diverMod(Diver::Mote,false)==Mutation::Satellite &&
                  diverMod(Diver::Mote,true)==Mutation::Eclipse);
    CHECK(std::string_view(diverName(Diver::Mote))=="Mote");
    CHECK(std::string_view(kitFor(Diver::Mote,false).primary)=="Orrery staff");
    CHECK(std::string_view(kitFor(Diver::Mote,true).primary)=="Trident staff");
    Trial t;
    auto& rear=t.add({9.2f,0});
    auto& front=t.add({6.f,0});
    t.p.risk=5;
    t.p.energy=0;
    t.tick({.aim=1.57f,.attack=true});
    t.run(6);
    CHECK(!t.count(EventKind::Spell) && t.p.pos==t.map.spawn);
    t.tick();
    const auto& shot=t.first(EventKind::Spell);
    CHECK(shot.from==t.p.pos && shot.to==front.pos && shot.id==front.id && shot.value==0);
    CHECK(front.hp==960 && rear.hp==1000 && t.p.charge==1 && near(t.p.energy,5));
    CHECK(near(t.p.ultimate,.068f*40.f) && t.count(EventKind::Hit)==1);

    Trial wall;
    auto& blocked=wall.add({7.f,0});
    wall.wall(34);
    wall.run(8,{.attack=true});
    CHECK(!wall.p.charge && blocked.hp==1000 && !wall.first(EventKind::Spell).id);
    CHECK(wall.first(EventKind::Spell).to.x<=34);
    Trial miss;
    miss.add({11.f,0});
    miss.run(8,{.attack=true});
    CHECK(near(dist(miss.p.pos,miss.first(EventKind::Spell).to),9.25f) && !miss.p.charge);
}

void frost() {
    Trial t;
    auto& a=t.add({6.f,0});
    auto& b=t.add({6.f,1.7f});
    t.run(8,{.attack=true});
    CHECK(a.action!=EnemyAction::Stagger && !t.count(EventKind::Spell,6));
    t.run(24,{.attack=true});
    CHECK(a.action==EnemyAction::Stagger && near(a.duration,.95f) && t.count(EventKind::Spell,6)==1);
    t.run(31,{.attack=true});
    CHECK(t.count(EventKind::Spell,1)==1 && t.count(EventKind::Spell,3)==1);
    CHECK(near(a.hp,824.f) && near(b.hp,974.f) && t.p.charge==3);
    CHECK(!a.burning && !a.corrupted && !b.burning && !b.corrupted);

    Trial slow,control;
    auto& chilled=slow.add({8.f,0});
    auto& plain=control.add({8.f,0});
    slow.run(8,{.attack=true});
    control.run(8);
    chilled.action=plain.action=EnemyAction::Chase;
    const Vec2 before=chilled.pos;
    slow.tick();
    control.tick();
    CHECK(dist(before,plain.pos)>.01f);
    CHECK(near(dist(before,chilled.pos),.54f*dist(before,plain.pos)));
    // An expired chill must restart the sequence.
    chilled.action=EnemyAction::Idle;
    chilled.duration=300.f;
    slow.run(105);
    slow.run(8,{.attack=true});
    CHECK(!slow.count(EventKind::Spell,6));

    Trial warden;
    auto& shield=warden.add({6.f,0},EnemyKind::Warden);
    shield.yaw=3.1415926f;
    warden.run(32,{.attack=true});
    CHECK(near(shield.hp,1000.f-80.f*.32f) && !warden.count(EventKind::Spell,6));
    warden.tick({.cast=true});
    warden.run(20);
    CHECK(shield.action==EnemyAction::Stagger && warden.count(EventKind::Spell,6)==1);
}

void gravityAndPrism() {
    Trial gravity;
    auto& core=gravity.add({6,0});
    auto& light=gravity.add({6,2.7f});
    auto& heavy=gravity.add({6,-2.7f},EnemyKind::Brute);
    auto& warned=gravity.add({7,1.8f});
    warned.action=EnemyAction::Windup;
    const Vec2 locked=warned.pos,planted=heavy.pos;
    gravity.run(8,{.attack=true,.element=1});
    CHECK(near(dist(light.pos,core.pos),1.45f) && heavy.pos==planted && warned.pos==locked);
    CHECK(core.hp==960 && light.hp==1000 && !core.burning && !gravity.s.hazardCount);

    Trial prism;
    prism.p.hp=40;
    auto& point=prism.add({6,0});
    auto& left=prism.add({6,-1.5f});
    auto& right=prism.add({6,1.5f});
    auto& far=prism.add({6,3.5f});
    prism.run(8,{.attack=true,.element=2});
    CHECK(near(left.hp,975.2f) && near(right.hp,975.2f) && far.hp==1000);
    CHECK(point.hp==960 && prism.count(EventKind::Spell,2)==2 && prism.count(EventKind::Hit)==3);
    CHECK(!point.corrupted && !left.corrupted && !right.corrupted && prism.p.hp==40 && prism.p.charge==1);

    Trial cover;
    cover.add({3.f,0});
    auto& hidden=cover.add({5.f,0});
    cover.wall(35);
    cover.run(8,{.attack=true,.element=2});
    CHECK(hidden.hp==1000 && !cover.count(EventKind::Spell,2));

    // The field's nearest contact, not the first row, anchors the split.
    Trial field;
    field.add({6.f,-3.f});
    field.add({6.f,0});
    auto& split=field.add({6.f,4.2f});
    field.run(21,{.cast=true,.element=2});
    CHECK(near(split.hp,1000.f-65.f*.62f) && field.count(EventKind::Spell,2)==1);
}

void tridentAndStarfall() {
    Trial fan(true);
    fan.p.risk=5;
    fan.p.energy=0;
    for(int lane:{0,-1,1})fan.add(dir(moteHeading(0,lane))*5.f);
    fan.run(8,{.attack=true});
    CHECK(fan.count(EventKind::Spell,0)==3 && fan.count(EventKind::Hit)==3);
    CHECK(fan.p.charge==1 && fan.p.energy==5);
    for(int i=0;i<3;++i)CHECK(near(fan.s.enemies[i].hp,969.6f));
    Trial overlap(true);
    overlap.add({1,0});
    overlap.run(8,{.attack=true});
    CHECK(overlap.count(EventKind::Hit)==1 && overlap.p.charge==1);
    CHECK(near(overlap.first(EventKind::Hit).value,46.4f));

    Trial cast;
    auto& a=cast.add({7.f,0});
    auto& b=cast.add({7.f,4.25f});
    cast.p.charge=3;
    cast.p.boons=boon(Boon::HighVoltage)|boon(Boon::FluxShield);
    cast.p.risk=5;
    cast.tick({.cast=true});
    cast.run(19);
    CHECK(cast.p.energy==60 && cast.p.charge==3 && !cast.count(EventKind::Cast));
    cast.tick();
    const auto& star=cast.first(EventKind::Cast);
    CHECK(star.to==a.pos && near(star.value,moteCastRadius(3)) && cast.p.charge==0);
    CHECK(near(a.hp,1000.f-128.f*1.14f) && near(b.hp,a.hp));
    CHECK(cast.p.shield>0 && cast.p.castCd>0 && cast.count(EventKind::Spell,6)==2);
    CHECK(!cast.s.hazardCount && cast.count(EventKind::Hit)==2);

    for(int stars=0;stars<=3;++stars) {
        Trial ward;
        ward.p.charge=std::uint8_t(stars);
        ward.add({6,0});ward.add({6,1});
        ward.run(21,{.cast=true,.element=2});
        CHECK(near(ward.p.shield,stars==3?14.f:0.f));
    }
    // Three targets unlock the area discharge. Overlap must not triple
    // it. A fourth foe outside the initial circle can catch the blast.
    Trial group;
    group.p.charge=3;
    for(float z:{-2.f,0.f,2.f})group.add({6,z});
    auto& fringe=group.add({6,5.5f});
    group.run(21,{.cast=true});
    for(int i=0;i<3;++i)CHECK(near(group.s.enemies[i].hp,744.f));
    CHECK(near(fringe.hp,872.f) && near(group.p.shield,14.f));
    Trial miss;
    miss.p.charge=3;
    miss.add({-8,0});
    miss.run(21,{.cast=true,.element=1});
    CHECK(!miss.p.shield && !miss.p.charge);
    Trial light;
    light.add({6.f,0});
    auto& edge=light.add({6.f,4.25f});
    light.run(21,{.cast=true,.element=1});
    CHECK(edge.hp==1000 && near(light.first(EventKind::Hit).value,65.f));
    CHECK(!light.s.hazardCount && !light.s.enemies[0].burning);
}

void blinkAndChannel() {
    for(bool alt:{false,true})for(std::uint8_t tune=0;tune<4;++tune) {
        Trial blink(alt,tune);
        auto& target=blink.add({5.25f,0});
        blink.tick({.dash=true});
        blink.run(2);
        CHECK(blink.p.pos==blink.map.spawn && blink.p.invuln>0);
        blink.tick();
        CHECK(blink.p.pos==blink.first(EventKind::Dash).to && blink.p.vel==Vec2{});
        CHECK(near(dist(blink.p.pos,blink.map.spawn),4.5f));
        blink.run(9);
        CHECK(blink.p.dashCd>0 && blink.p.action==Action::Idle);
        CHECK(target.hp==(blink.p.altMobility()?976.f:1000.f) && !blink.p.charge);

        Trial channel(alt,tune);
        auto& side=channel.add({0,4.f});
        auto& ahead=channel.add({10.f,0});
        channel.p.ultimate=100;
        channel.tick({.ultimate=true});
        channel.run(19);
        CHECK(channel.p.castingUltimate && channel.p.ultimate==0 && !channel.count(EventKind::Ultimate));
        channel.tick();
        const bool radius=channel.p.altUltimate();
        CHECK(channel.first(EventKind::Ultimate).id==(radius?7u:6u));
        CHECK(channel.count(EventKind::Spell,4)==1 && channel.p.castingUltimate);
        channel.run(21);
        CHECK(channel.count(EventKind::Spell,4)==5 && channel.p.castingUltimate);
        channel.run(2);
        CHECK(!channel.p.castingUltimate && !channel.p.ultimate && !channel.p.charge);
        CHECK(channel.count(EventKind::Ultimate)==1);
        CHECK(side.hp==(radius?791.f:1000.f) && ahead.hp==(radius?1000.f:721.f));
    }
    Trial wall(true);
    auto& hidden=wall.add({3.f,0});
    wall.wall(32);
    wall.run(11,{.dash=true});
    CHECK(wall.p.pos==wall.first(EventKind::Dash).to && wall.map.walkable(wall.p.pos));
    CHECK(wall.p.pos.x<32 && hidden.hp==1000);

    Trial steer;
    auto& ahead=steer.add({9,0});
    auto& side=steer.add({0,9});
    steer.p.ultimate=100;
    steer.tick({.element=2,.ultimate=true});
    steer.run(20);
    steer.run(6,{.aim=1.5707963f});
    CHECK(near(ahead.hp,951.f) && near(side.hp,951.f));
    steer.tick({.dash=true});
    CHECK(steer.p.action==Action::Dash && !steer.p.castingUltimate);
    steer.run(17);
    CHECK(steer.count(EventKind::Spell,4)==2 && !steer.p.ultimate);
    steer.run(8,{.attack=true});
    CHECK(steer.p.ultimate>0);

    Trial cancel;
    cancel.add({7.f,0});
    cancel.p.ultimate=100;
    cancel.tick({.element=2,.ultimate=true});
    cancel.run(23,{.element=1});
    CHECK(cancel.p.element==Element::Corruption);
    cancel.tick({.cast=true});
    CHECK(cancel.p.element==Element::Fire && cancel.p.action==Action::Cast && !cancel.p.castingUltimate);
    cancel.run(22);
    CHECK(cancel.count(EventKind::Spell,4)==1 && cancel.count(EventKind::Cast)==1 && cancel.p.ultimate>0);

    Trial ghost;
    ghost.p.boons=boon(Boon::GhostBlade);
    auto& crossing=ghost.add({2.3f,0});
    ghost.run(11,{.dash=true,.element=1});
    CHECK(near(crossing.hp,986.f) && ghost.count(EventKind::Hit)==1);
}

void mutationsAndKills() {
    Trial road;
    road.s.phase=RunPhase::Travel;road.s.room=1;road.s.wave=0;
    road.p.mutation=Mutation::Satellite;
    road.add({6,0});
    road.run(63,{.attack=true,.element=2});
    CHECK(road.s.phase==RunPhase::Travel && road.p.charge==3 && road.count(EventKind::Spell,5)==1);

    for(bool alt:{false,true}) {
        Trial t(alt);
        t.p.mutation=Mutation::Satellite;
        t.p.fused=true;
        auto& primary=t.add({6,0});
        auto& pulled=t.add({6,6});
        const Vec2 before=pulled.pos;
        t.run(63,{.attack=true,.element=2});
        CHECK(t.p.charge==3 && t.count(EventKind::Spell,5)==1);
        CHECK(near(primary.hp,1000.f-142.f*(alt?.76f:1.f)-52.f) && pulled.hp==1000);
        t.tick({.cast=true,.element=0});
        t.run(20);
        CHECK(t.count(EventKind::Spell,5)==2 && near(pulled.hp,872.f));
        // The first target can resume chasing during Starfall's windup.
        CHECK(t.p.charge==0 && near(dist(before,pulled.pos),3.f));
        CHECK(dist(primary.pos,pulled.pos)<moteCastRadius(3));
    }
    Trial empty;
    empty.p.mutation=Mutation::Eclipse;
    empty.add({6,0});
    auto& edge=empty.add({6,5});
    empty.run(21,{.cast=true});
    CHECK(edge.hp==1000 && !empty.count(EventKind::Spell,5));

    Trial hit;
    hit.p.boons=boon(Boon::Teeth)|boon(Boon::Brushfire);
    hit.add({7,0},EnemyKind::Hound,1);
    auto& nearby=hit.add({7,1.8f});
    hit.run(8,{.attack=true,.element=1});
    CHECK(hit.p.kills==1 && hit.count(EventKind::Kill)==1 && !nearby.burning);
    CHECK(near(hit.first(EventKind::Hit).value,43.6f) && near(hit.p.ultimate,1.75f+.068f));
}

void denseCast() {
    // Contact effects can run out of space. Every body must still freeze,
    // shatter and die once even when one cue per enemy no longer fits.
    Trial t;
    for(int i=0;i<MaxEnemies;++i)t.add({4.f,0},EnemyKind::Hound,160.f);
    t.run(21,{.cast=true});
    CHECK(t.count(EventKind::Spell,6)<MaxEnemies && t.p.ultimate==100);
    for(const auto& e:t.s.enemies)CHECK(e.action==EnemyAction::Stagger && near(e.hp,95.f));
    t.run(3);
    t.tick({.ultimate=true});
    t.run(20);
    CHECK(t.count(EventKind::Ultimate)==1 && t.count(EventKind::Spell,4)==1);
    CHECK(t.p.ultimate==0 && t.p.kills==0);
    for(const auto& e:t.s.enemies)CHECK(near(e.hp,12.f));
    t.run(5);
    CHECK(t.p.kills==MaxEnemies && t.count(EventKind::Kill)==MaxEnemies && !t.s.remaining);
    CHECK(!t.p.ultimate && !t.p.charge);
}
} // namespace

int main() {
    identityAndAim();
    frost();
    gravityAndPrism();
    tridentAndStarfall();
    blinkAndChannel();
    mutationsAndKills();
    denseCast();
    std::cout<<"Mote schools, contacts, Starfall, blinks, channels, mutations and all eight kits passed.\n";
}
