// Controlled blacksite fights. All tells, contact, dodges and shutdowns
// run through Sim::step. No test invokes a private hazard callback.
#include "game.hpp"
#include "run_clock.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using namespace ml;
constexpr Theme themes[]{Theme::Salt,Theme::Brine,Theme::Glass,Theme::Graveyard};
#define CHECK(test) do { if(!(test)){std::fprintf(stderr,"site_machines_tests.cpp(%d) %s\n",__LINE__,#test);std::exit(1);} } while(false)

Map yard(Theme theme) {
    Map m;
    m.seed=24017+unsigned(theme);
    m.spawn={50.5f,50.5f};
    m.tiles.fill(Tile::Asphalt);
    for(int n=0;n<RoomCount;++n)m.rooms[n]={m.spawn+Vec2{float(n)*10,0},9.f};
    for(auto& pad:m.sites)pad={m.spawn,6};
    return m;
}

struct Raid {
    Map map;
    Sim sim;
    State& s=sim.state;
    Player& p=s.players[0];
    std::vector<Event> events;
    explicit Raid(Theme theme,Diver diver=Diver::Vesper,int room=4,
                  Difficulty tier=Difficulty::Standard)
        :map(yard(theme)),sim(map,diver,false,1,0,0,tier) {
        s.enemyCount=s.hazardCount=s.remaining=s.reinforcements=s.pickupCount=0;
        s.room=room;s.grid.raid=true;s.wave=s.waveTotal=1;
        p.pos=map.spawn;p.invuln=0;
    }
    Enemy& guard(Vec2 offset={},float hp=150) {
        auto& e=s.enemies[s.enemyCount++];
        ++s.remaining;
        e={};e.id=1000u+unsigned(s.enemyCount);e.pos=map.spawn+offset;
        e.kind=EnemyKind::Hound;e.duration=100.f;e.radius=.6f;
        e.hp=e.maxHp=hp;
        return e;
    }
    void step(Input cmd={}) {
        const int before=s.kills;
        sim.step({cmd});
        const auto end=s.events.begin()+s.eventCount;
        CHECK(s.kills-before==std::count_if(s.events.begin(),end,
            [](const Event& e){return e.kind==EventKind::Kill;}));
        events.insert(events.end(),s.events.begin(),end);
    }
    void run(int ticks,Input cmd={}){while(ticks-->0)step(cmd);}
    int count(EventKind kind,int slot)const{
        return int(std::count_if(events.begin(),events.end(),
            [&](const auto& e){return e.kind==kind && e.slot==slot;}));
    }
    int arm() {
        for(int t=0;t<65 && !s.hazardCount;++t)step();
        CHECK(s.hazardCount>0 && s.hazardCount<=3);
        const float time=s.hazards[0].duration;
        for(int i=0;i<s.hazardCount;++i) {
            const auto& h=s.hazards[i];
            CHECK(h.id && h.hostile && h.phase==0 && h.duration==time && time>=1.f);
            CHECK(map.clearSegment(h.pos,h.to));
        }
        return int(std::lround(time/TickDt));
    }
};

void tellsAndContact() {
    for(auto theme:themes) {
        Raid a(theme);
        auto& e=a.guard();
        if(theme==Theme::Graveyard) {
            // Straddling two press footprints must not double the damage.
            e.pos.z+=1.475f;a.p.pos=e.pos;
        }
        const int warning=a.arm();
        const auto h=a.s.hazards[0];
        CHECK(a.s.hazardCount==(theme==Theme::Glass?2:theme==Theme::Graveyard?3:1));
        CHECK(h.kind==(theme==Theme::Glass?HazardKind::Beam:HazardKind::Slam));
        if(theme==Theme::Salt)CHECK(h.element==Element::Corruption);
        if(theme==Theme::Brine)CHECK(h.element==Element::Arc);
        if(theme==Theme::Graveyard)CHECK(h.element==Element::Fire);
        a.run(warning-1);
        CHECK(a.p.hp==100 && e.hp==150 && a.s.hazards[0].phase>.97f);
        a.step();
        CHECK(a.p.hp<100 && a.p.hp>=82 && e.hp<150);
        CHECK(a.count(EventKind::Hurt,0)==1 && a.count(EventKind::Hit,-1)==1);
        if(theme==Theme::Brine || theme==Theme::Salt) {
            CHECK(a.s.hazardCount==1 && a.s.hazards[0].id!=h.id);
            const auto& follow=a.s.hazards[0];
            CHECK(follow.hostile && follow.phase==0 && follow.pos==h.pos);
            CHECK(follow.kind==(theme==Theme::Brine?HazardKind::Shockwave:HazardKind::Pool));
            a.run(108);
            CHECK(a.count(EventKind::Hurt,0)==(theme==Theme::Salt?3:1));
            CHECK(a.count(EventKind::Hit,-1)==(theme==Theme::Salt?3:1));
        }
        CHECK(!a.s.hazardCount);
    }
}

void ordinaryFootwork() {
    for(auto theme:themes)for(int room:{1,4}) {
        Raid a(theme,Diver::Rook,room);
        auto& bait=a.guard();
        a.p.dashCd=10;a.p.afflictions[0]=4.f;
        const int warning=a.arm();
        const auto locked=a.s.hazards[0];
        a.run(20); // Human reaction time before the slowest snared diver walks.
        Input move{};
        move.move=theme==Theme::Glass?Vec2{0,-1}:Vec2{1,0};
        a.run(warning-21,move);
        CHECK(a.s.hazards[0].pos==locked.pos && a.s.hazards[0].to==locked.to);
        a.run(34,move);
        a.run(76);
        CHECK(bait.hp<150 && a.p.hp==a.p.maxHp && a.p.dashCd>0);
    }
}

void secondPhases() {
    Raid salt(Theme::Salt);
    auto& entering=salt.guard({5,0});
    salt.p.pos.x+=1.5f;
    const int delay=salt.arm();
    const Vec2 mark=salt.p.pos;
    Input leave{};leave.move={-1,0};
    salt.run(delay,leave);
    CHECK(salt.s.hazardCount==1 && salt.s.hazards[0].kind==HazardKind::Pool);
    CHECK(salt.s.hazards[0].pos==mark && entering.hp==150);
    entering.pos=mark;
    salt.run(36);
    CHECK(entering.hp==141 && salt.p.hp==100);

    Raid brine(Theme::Brine);
    auto& crossed=brine.guard({3,0});
    brine.p.pos.z+=2.5f;
    brine.run(brine.arm());
    CHECK(brine.s.hazards[0].kind==HazardKind::Shockwave);
    CHECK(crossed.hp==150 && brine.p.hp==100);
    brine.run(26);
    Input dash{};dash.dash=true;dash.move={0,-1};
    brine.step(dash);dash.dash=false;
    brine.run(60,dash);
    CHECK(brine.p.hp==100 && brine.p.pos.z<brine.map.spawn.z-4.f);
    CHECK(crossed.hp==127 && brine.count(EventKind::Hit,-1)==1);
    CHECK(brine.count(EventKind::Blast,0)==1); // A real perfect crossing.
}

void coverAndAdmission() {
    for(auto theme:themes) {
        Raid a(theme);
        for(int z=35;z<65;++z)a.map.tiles[z*MapSize+51]=Tile::Block;
        auto& sheltered=a.guard({2.1f,0});
        CHECK(!a.map.clearSegment(a.p.pos,sheltered.pos));
        const int warning=a.arm();
        if(theme==Theme::Glass)for(int j=0;j<a.s.hazardCount;++j)CHECK(a.s.hazards[j].to.x<51.f);
        a.run(warning+94);
        CHECK(sheltered.hp==150 && a.p.hp<100);
    }
    Raid trapped(Theme::Salt);
    trapped.guard({3,0});
    for(int z=49;z<=51;++z)for(int x=49;x<=51;++x)
        if(z!=50 || x!=50)trapped.map.tiles[z*MapSize+x]=Tile::Block;
    trapped.run(105);
    CHECK(!trapped.s.hazardCount && trapped.p.hp==100);
    Raid busy(Theme::Glass);
    busy.guard();
    busy.s.hazardCount=1;
    busy.s.hazards[0]={900,HazardKind::Pool,Element::Corruption,{56,53},{56,53},{},1.f,0,5.f,true};
    busy.run(105);
    CHECK(busy.s.hazardCount==1 && busy.s.hazards[0].id==900 && busy.p.hp==100);
    Raid rescue(Theme::Graveyard);
    rescue.sim.setRoster(3);
    rescue.guard();
    auto& down=rescue.s.players[1];
    down.hp=0;down.action=Action::Down;down.pos=rescue.map.spawn+Vec2{4,0};
    rescue.run(105);
    CHECK(!rescue.s.hazardCount && rescue.p.hp==100);
    down.hp=50;down.action=Action::Idle;
    CHECK(rescue.arm()>=60);
}

void pressureLimits() {
    Raid story(Theme::Glass,Diver::Vesper,1,Difficulty::Story);
    story.guard();
    CHECK(story.arm()>=90 && story.s.hazardCount==1);
    Raid deep(Theme::Salt,Diver::Sable,4,Difficulty::Cataclysm);
    deep.s.depth=101;deep.s.runTicks=100*clockRankTicks;
    deep.guard();
    const int warning=deep.arm();
    const auto first=deep.s.hazards[0].id;
    deep.run(warning+90);
    CHECK(std::abs(deep.p.maxHp-deep.p.hp-26.f)<.01f && !deep.s.hazardCount);
    // The next cycle takes a new mark only after the first flood is gone.
    deep.p.pos.x-=1.f;
    CHECK(deep.arm()>=60 && deep.s.hazards[0].id!=first && deep.s.hazards[0].pos==deep.p.pos);
    Raid packed(Theme::Brine);
    for(int i=0;i<16;++i)packed.guard();
    packed.run(90);
    CHECK(!packed.s.hazardCount && packed.p.hp==100);

    Raid saturated(Theme::Graveyard);
    saturated.guard();
    saturated.s.hazardCount=MaxHazards-11;
    for(int i=0;i<saturated.s.hazardCount;++i)
        saturated.s.hazards[i]={unsigned(3000+i),HazardKind::Pool,Element::Arc,{56,53},{56,53},{},1.f,0,4.f,false};
    saturated.run(32);
    CHECK(saturated.s.hazardCount==MaxHazards-11);
    saturated.s.hazardCount-=2;
    saturated.run(12);
    CHECK(saturated.s.hazardCount==MaxHazards-10);
}

void compactAndClear() {
    // A friendly field expires in front of the machine's slots.
    Raid moving(Theme::Graveyard);
    moving.guard();
    moving.s.hazardCount=1;
    moving.s.hazards[0]={901,HazardKind::Pool,Element::Arc,{56,53},{56,53},{},1.f,0,.3f,false};
    moving.run(12);
    CHECK(moving.s.hazardCount==4);
    const auto id=moving.s.hazards[1].id;
    moving.run(12);
    CHECK(moving.s.hazardCount==3 && moving.s.hazards[0].id==id);
    moving.run(74);
    CHECK(moving.count(EventKind::Hit,-1)==1);

    Raid a(Theme::Salt);
    a.s.grid.raid=false;a.s.phase=RunPhase::Travel;a.s.wave=0;
    Input hold{};hold.interact=true;
    for(int i=0;i<120 && !a.s.grid.raid;++i)a.step(hold);
    CHECK(a.s.grid.raid && a.s.enemyCount>0);
    const auto prize=routeDrive(a.s,3);
    a.s.enemyCount=a.s.remaining=a.s.reinforcements=0;
    a.guard({},1);
    a.p.hp=70;a.p.kills=4;
    a.p.boons=(1u<<unsigned(Boon::Detonator))|(1u<<unsigned(Boon::Reclaim));
    const int wait=a.arm();
    Input move{};move.move={0,1};
    a.run(wait,move);
    CHECK(a.s.kills==1 && a.count(EventKind::Kill,-1)==1 && !a.s.remaining && !a.s.hazardCount);
    CHECK(a.p.hp==70 && a.p.kills==4 && !a.p.ultimate);
    a.run(45);
    CHECK(a.s.phase==RunPhase::Travel && !a.s.grid.raid && a.s.grid.taken==8);
    CHECK(hasDrive(a.s,prize) && !a.s.hazardCount);
    a.s.phase=RunPhase::Victory;
    CHECK(a.sim.nextDistrict(a.map));
    CHECK(a.s.grid.legacy==prize && !a.s.grid.raid && !a.s.hazardCount);
    a.run(15);
    CHECK(!a.s.hazardCount && a.p.hp==a.p.maxHp);
}
}
int main(){
    tellsAndContact();ordinaryFootwork();secondPhases();coverAndAdmission();pressureLimits();compactAndClear();
    std::puts("Four site machines passed: tells, walk-outs, bait, cover, timing, ownership and shutdown.");
}
