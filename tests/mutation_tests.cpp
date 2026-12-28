// Public simulation inputs on a flat range. A distant sentry keeps the wave
// alive while a player sets up a combo, a return route or a delayed blast.
#include "game.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <utility>
#include <vector>

namespace {
using namespace ml;
using enum EnemyKind;
using Inputs=std::array<Input,MaxPlayers>;
constexpr float pi=std::numbers::pi_v<float>;
#define CHECK(test) do { if(!(test)){std::fprintf(stderr,"mutation_tests.cpp(%d) %s\n",__LINE__,#test);std::exit(1);} } while(false)
bool near(float a,float b) { return std::abs(a-b)<.003f; }
bool near(Vec2 a,Vec2 b) { return dist(a,b)<.003f; }

Map range() {
    Map map;
    map.seed=24017;
    map.tiles.fill(Tile::Asphalt);
    map.spawn={30.5f,30.5f};
    for(int i=0;i<RoomCount;++i)map.rooms[i]={map.spawn+Vec2{14.f*i,0},11};
    return map;
}

struct Arena {
    Map map=range();
    Sim sim;
    State& s=sim.state;
    Player& p=s.players[0];
    std::vector<Event> events;
    Arena(Diver d,Mutation m,bool alt=false):sim(map,d,alt) {
        s.enemyCount=s.remaining=s.reinforcements=s.hazardCount=s.pickupCount=0;
        p.mutation=m;
        add(p.pos+Vec2{-14,12});
    }
    Enemy& add(Vec2 at,EnemyKind kind=Elite,float hp=1200) {
        CHECK(s.enemyCount<MaxEnemies);
        auto& e=s.enemies[s.enemyCount++];
        ++s.remaining;
        e={};
        e.pos=at;
        e.kind=kind;
        e.id=1000u+unsigned(s.enemyCount);
        e.hp=e.maxHp=hp;
        e.radius=kind==Boss?1.72f:kind==Elite?1.08f:kind==Brute?.83f:.48f;
        e.duration=200.f;
        return e;
    }
    void wall(int x,int z=20) {
        for(;z<44;++z)map.tiles[z*MapSize+x]=Tile::Block;
    }
    void step(const Inputs& in) {
        sim.step(in);
        CHECK(s.eventCount<=MaxEvents && s.enemyCount<=MaxEnemies && s.hazardCount<=MaxHazards);
        events.insert(events.end(),s.events.begin(),s.events.begin()+s.eventCount);
    }
    void run(int n=1,Input in={}) { while(n-->0)step({in}); }
    int count(Reaction r,int slot=0) const {
        return int(std::count_if(events.begin(),events.end(),[&](const auto& e){
            return e.kind==EventKind::Trigger && e.value==float(r) && e.slot==slot;
        }));
    }
    int quakes() const {
        return int(std::count_if(events.begin(),events.end(),[](const Event& e){
            return e.kind==EventKind::Quake && e.slot==0;
        }));
    }
    Event cue(Reaction r) const {
        CHECK(count(r)==1);
        return *std::find_if(events.begin(),events.end(),[&](const auto& e){
            return e.kind==EventKind::Trigger && e.value==float(r) && e.slot==0;
        });
    }
    void finish(Input in) {
        const auto action=p.action;
        in.attack=in.cast=in.dash=false;
        for(int n=0;n<60 && p.action==action;++n)run(1,in);
        CHECK(p.action!=action);
    }
    void cut(float angle=0) {
        Input in;
        in.aim=angle;in.element=int(Element::Fire);in.attack=true;
        run(1,in);
        CHECK(p.action==Action::Attack);
        finish(in);
    }
    void prime() {
        cut(pi);cut(pi);
        CHECK(p.combo==1 && p.chain>0 && !p.pinTicks);
    }
    void dash(float angle=0) {
        Input in;
        in.dash=true;in.aim=angle;
        run(1,in);
        CHECK(p.action==Action::Dash);
        finish(in);
    }
    void rupture(Element element=Element::Fire) {
        Input in;
        in.cast=true;in.element=int(element);
        run(1,in);
        CHECK(p.action==Action::Cast);
        in.cast=false;
        for(int n=0;n<40 && p.phase<diverCastPhase(p.diver);++n)run(1,in);
        CHECK(p.action==Action::Cast && !p.charge);
    }
    void fire(bool hold=true) {
        Input in;
        in.attack=true;in.element=int(Element::Fire);
        run(1,in);
        CHECK(p.action==Action::Attack && p.combo==2);
        in.attack=hold;
        for(int n=0;n<20 && p.phase<diverAttackPhase(p.diver,2);++n)run(1,in);
        CHECK(p.phase>=diverAttackPhase(p.diver,2));
    }
};

void scissor(bool alt) {
    Arena a(Diver::Vesper,Mutation::Scissor,alt);
    a.prime();
    const auto start=a.p.pos;
    a.dash();
    const auto end=a.p.pos;
    CHECK(a.p.pin==start && a.p.pinTicks && !a.count(Reaction::Scissor));
    auto& left=a.add(start+Vec2{.7f,.4f},Hound);
    auto& right=a.add(start+Vec2{3.45f,.45f},Hound);
    const auto& drawn=a.add(start+Vec2{2,2.4f},Hound);
    const auto& outside=a.add(start+Vec2{2,3.1f},Hound);
    const auto& behind=a.add(start+Vec2{-3.1f,0},Hound);
    Input in;
    in.attack=true;
    for(int i=0;i<16 && !a.count(Reaction::Scissor);++i)a.run(1,in);
    const auto echo=a.cue(Reaction::Scissor);
    CHECK(echo.from==start && echo.to==end && !a.p.pinTicks && a.p.pin==Vec2{});
    CHECK(left.pos.x>start.x+1.4f && right.pos.x<start.x+2.8f);
    CHECK(drawn.hp==1118 && std::abs(drawn.pos.z-start.z)<.95f);
    CHECK(near(left.hp,1118) && near(right.hp,1118) && outside.hp==1200 && behind.hp==1200);
    CHECK(!a.p.ultimate && !a.p.trait && !left.burning && !right.burning);
    a.run(40);
    CHECK(a.count(Reaction::Scissor)==1);

    Arena stale(Diver::Vesper,Mutation::Scissor,alt);
    stale.prime();stale.dash();stale.run(12);
    CHECK(!stale.p.pinTicks && stale.p.pin==Vec2{} && !stale.p.chain);
    stale.cut();stale.cut();stale.cut();
    CHECK(!stale.count(Reaction::Scissor));

    Arena blocked(Diver::Vesper,Mutation::Scissor,alt);
    blocked.prime();
    blocked.p.pos=blocked.map.spawn;
    blocked.wall(31);
    const auto& hidden=blocked.add(blocked.p.pos+Vec2{3,0},Hound);
    blocked.dash();
    CHECK(!blocked.p.pinTicks);
    blocked.cut();
    CHECK(!blocked.count(Reaction::Scissor) && !blocked.p.pinTicks && hidden.hp==1200);

    // A real sliding dodge can clear the corner while a straight blade from
    // the same origin would pass through the blocked tile.
    Arena corner(Diver::Vesper,Mutation::Scissor,alt);
    corner.prime();
    corner.p.pos=corner.map.spawn;
    corner.map.tiles[31*MapSize+31]=Tile::Block;
    corner.dash(35.f*pi/180.f);
    CHECK(dist(corner.map.spawn,corner.p.pos)>3 && !corner.map.clearSegment(corner.map.spawn,corner.p.pos));
    CHECK(!corner.p.pinTicks);
    corner.cut();
    CHECK(!corner.count(Reaction::Scissor));

    Arena held(Diver::Vesper,Mutation::Scissor,alt);
    Input primary;
    primary.attack=true;
    for(int n=0;n<50 && !(held.p.combo==1 && held.p.phase>.45f);++n)held.run(1,primary);
    primary.dash=true;
    held.run(1,primary);
    primary.dash=false;
    held.run(36,primary);
    CHECK(held.count(Reaction::Scissor)==1 && !held.p.pinTicks);
}

void guillotine(bool alt) {
    for(int mode=0;mode<4;++mode) {
        Arena a(Diver::Vesper,Mutation::Guillotine,alt);
        a.prime();
        a.p.pos=a.map.spawn;
        auto& prey=a.add(a.p.pos+(mode==2 ? Vec2{2,1.6f} : Vec2{3.1f,0}));
        prey.hp=900.f;
        if(mode==1)a.add(prey.pos+Vec2{0,2.7f});
        if(mode==3)a.wall(32);
        a.cut();
        const float base=mode==3?0.f:52.f*(alt?.8f:1.f);
        const float extra=mode==0?72.f+(300.f+base)*.25f:0;
        CHECK(near(prey.hp,900.f-base-extra));
        CHECK(a.count(Reaction::Guillotine)==int(mode==0));
        if(!mode) {
            const auto event=a.cue(Reaction::Guillotine);
            CHECK(event.id==prey.id && event.to==prey.pos);
            CHECK(near(a.p.ultimate,.068f*base));
        }
    }

    Arena boss(Diver::Vesper,Mutation::Guillotine,alt);
    boss.prime();
    const auto& prey=boss.add(boss.p.pos+Vec2{3.1f,0},Boss,3000);
    boss.cut();
    CHECK(boss.cue(Reaction::Guillotine).id==prey.id && prey.hp<2915);
}

void scrap(bool alt) {
    Arena a(Diver::Rook,Mutation::Scrap,alt);
    const auto& body=a.add(a.p.pos+Vec2{2.7f,0});
    a.cut();
    CHECK(a.p.charge==1 && a.p.shield==7 && a.p.trait>0 && !a.count(Reaction::Scrap));
    const auto from=body.pos;
    const auto& first=a.add(from+Vec2{5.4f,0},Hound);
    const auto& second=a.add(from+Vec2{5.95f,.5f},Hound);
    const auto& side=a.add(from+Vec2{5.4f,2},Hound);
    const auto& outside=a.add(from+Vec2{5.4f,6},Hound);
    a.rupture();
    const auto launch=a.cue(Reaction::Scrap);
    constexpr float damage=128.f; // 121 from one pressure, plus 7 Bastion.
    CHECK(!a.quakes() && !a.s.hazardCount);
    CHECK(launch.id==body.id && launch.from==from && near(launch.to,from+Vec2{6,0}));
    CHECK(body.pos==from && !a.p.shield && !a.p.trait && !a.count(Reaction::Bastion));
    CHECK(first.hp==1200 && second.hp==1200 && side.hp==1200 && near(a.p.tempo,2));
    a.run(3);
    CHECK(body.pos.x>from.x+2 && body.pos.x<from.x+3 && first.hp==1200);
    a.run(9);
    CHECK(!a.quakes() && !a.s.hazardCount);
    CHECK(first.hp==1200-damage && second.hp==1200-damage && side.hp==1200);
    a.run();
    CHECK(a.quakes()==1 && a.s.hazardCount==1 && a.s.hazards[0].kind==HazardKind::Fire);
    CHECK(near(a.s.hazards[0].pos,launch.to));
    CHECK(std::any_of(a.s.events.begin(),a.s.events.begin()+a.s.eventCount,[&](const Event& e){
        return e.kind==EventKind::Quake && e.id==2 && e.from==from && e.to==launch.to;
    }));
    CHECK(near(body.pos,launch.to) && side.hp==1200-damage && outside.hp==1200);
    CHECK(first.hp==1200-damage && second.hp==1200-damage && a.count(Reaction::Scrap)==1);

    // A second close primary still earns pressure during the two-second
    // rebuild lock. Bastion is available again once its readout reaches zero.
    a.run(15);
    a.add(a.p.pos+Vec2{2,0});
    a.cut();
    CHECK(a.p.charge==1 && !a.p.shield && !a.p.trait && a.p.tempo>0);
    a.run(65);
    a.add(a.p.pos+Vec2{2,0});
    a.cut();
    CHECK(a.p.shield>0 && a.p.trait>0 && !a.p.tempo);

    // A lethal throw keeps the body alive until the wall-clipped landing.
    // The swept lane and final disk share a single hit per recipient.
    Arena b(Diver::Rook,Mutation::Scrap,alt);
    b.p.charge=3;b.p.shield=28;
    const auto& light=b.add(b.p.pos+Vec2{2.3f,0},Hound,37);
    const auto& inLine=b.add(b.p.pos+Vec2{6.5f,0},Hound);
    const auto& edge=b.add(b.p.pos+Vec2{6.85f,4.15f},Hound);
    const auto& beyond=b.add(b.p.pos+Vec2{9.5f,0},Hound);
    b.wall(38);
    b.rupture();
    const auto shot=b.cue(Reaction::Scrap);
    CHECK(shot.id==light.id && light.pos==shot.from && light.hp==37 && inLine.hp==1200);
    CHECK(shot.to.x>37.5f && shot.to.x<37.53f && b.map.clearSegment(shot.from,shot.to,light.radius));
    b.run(12);
    CHECK(light.hp==37 && inLine.hp==1200-211 && edge.hp==1200 && !b.quakes());
    b.run();
    CHECK(!light.hp && near(light.pos,shot.to) && b.p.kills==1 && !b.p.shield);
    CHECK(inLine.hp==1200-211 && edge.hp==1200-211 && b.quakes()==1);
    CHECK(beyond.hp==1200 && b.count(Reaction::Scrap)==1);
}

void scrapLimits() {
    for(int mode=0;mode<6;++mode) {
        Arena a(Diver::Rook,Mutation::Scrap);
        a.p.charge=mode==0?0:2;
        const float shield=mode==1?0.f:14.f;
        a.p.shield=shield;
        auto& body=a.add(a.p.pos+Vec2{mode==4?-.8f:2.f,0},mode==2?Boss:Hound);
        if(mode==3)body.action=EnemyAction::Strike;
        if(mode==5)a.wall(33);
        a.rupture();
        CHECK(a.p.shield==shield && !a.count(Reaction::Scrap) && a.quakes()==1);
    }
    enum Shot { Redirect, AgainstWall, Covered, Rear, Side };
    for(auto mode:{Redirect,AgainstWall,Covered,Rear,Side}) {
        Arena a(Diver::Rook,Mutation::Scrap);
        a.p.charge=1;a.p.shield=21;
        a.add(a.p.pos+Vec2{2,0},Hound,37);
        auto& target=a.add(a.p.pos+Vec2{mode==Rear?-6.f:9.f,3},Hound);
        if(mode==AgainstWall) {
            a.wall(40);
            target.pos={39.519f,33.5f}; // Just 1 mm of body clearance.
        }
        if(mode==Covered)a.wall(36);
        if(mode==Side)target.pos=a.p.pos+Vec2{2,9};
        a.rupture();
        CHECK(a.s.enemies[1].hp==37 && !a.quakes() && !a.p.shield);
        const auto launch=a.cue(Reaction::Scrap);
        CHECK(a.map.clearSegment(launch.from,launch.to,.48f));
        a.run(13);
        CHECK(a.quakes()==1 && !a.s.enemies[1].hp);
        CHECK(target.hp==((mode==Redirect || mode==AgainstWall)?1200-142:1200));
    }
    // A prior corpse dropping out of the array during flight must not
    // change which body is carried or erase a previous line contact.
    Arena a(Diver::Rook,Mutation::Scrap);
    a.p.charge=1;a.p.shield=14;
    a.add(a.p.pos+Vec2{2,0});
    a.add(a.p.pos+Vec2{7,0},Hound);
    a.rupture();
    const auto launch=a.cue(Reaction::Scrap);
    a.run(9);
    const float hp=a.s.enemies[2].hp;
    CHECK(hp<1200);
    auto& fading=a.s.enemies[0];
    fading.hp=0;fading.action=EnemyAction::Dead;fading.duration=.38f;fading.phase=.99f;
    --a.s.remaining;
    a.run(4);
    CHECK(a.s.enemyCount==2 && a.s.enemies[0].id==launch.id);
    CHECK(near(a.s.enemies[0].pos,launch.to) && a.s.enemies[1].hp==hp);
}

void scrapArc() {
    // The throw replaces the ordinary Arc fork, even when the two enemies
    // are close enough to chain at release.
    Arena a(Diver::Rook,Mutation::Scrap);
    a.p.shield=7;a.p.charge=1;
    a.add(a.p.pos+Vec2{4.35f,0});
    const auto& fork=a.add(a.p.pos+Vec2{7.3f,0},Hound);
    a.rupture(Element::Arc);
    CHECK(fork.hp==1200 && !a.quakes());
    a.run(13);
    CHECK(a.count(Reaction::Scrap)==1 && a.quakes()==1 && fork.hp==1200-128);
    CHECK(std::none_of(a.events.begin(),a.events.end(),[](const Event& e){return e.kind==EventKind::Chain;}));
}

void cancelFlight() {
    for(bool resume:{false,true}) {
        Arena a(Diver::Rook,Mutation::Scrap);
        const Party picks{Diver::Rook};
        a.sim.setRemoteRoster(1,0,picks);
        a.p.mutation=Mutation::Scrap;a.p.fused=true;
        a.p.shield=14;a.p.charge=1;
        a.add(a.p.pos+Vec2{2,0});
        const auto& side=a.add(a.p.pos+Vec2{9,2},Hound);
        a.rupture(Element::Arc);
        a.run(2);
        CHECK(a.p.tempo>0 && a.p.pinTicks && a.count(Reaction::Scrap)==1);
        a.sim.setRemoteRoster(0);
        a.sim.setRemoteRoster(1,resume?1:0,picks);
        CHECK(a.p.fused==resume && !a.p.pinTicks && !a.p.tempo);
        CHECK(a.p.mutation==(resume?Mutation::Scrap:Mutation::None));
        a.run(40);
        CHECK(side.hp==1200 && !a.count(Reaction::Foundry));
    }
}

void foundry(bool alt) {
    Arena a(Diver::Rook,Mutation::Foundry,alt);
    a.p.charge=2;a.p.shield=14;
    const auto centre=a.p.pos+Vec2{2.05f,0};
    const auto& original=a.add(centre);
    a.wall(34);
    const auto& behind=a.add(centre+Vec2{3,0});
    a.rupture(Element::Arc);
    CHECK(a.p.pinTicks==36 && near(a.p.pin,centre) && original.hp==1200-152);
    CHECK(!a.count(Reaction::Foundry) && behind.hp==1200 && a.p.shield==14);
    const float meter=a.p.ultimate;
    Input walk;
    walk.move={-1,0};walk.element=int(Element::Fire);
    a.run(35,walk);
    CHECK(a.p.pinTicks==1 && !a.count(Reaction::Foundry) && original.hp==1200-152);
    const auto& late=a.add(centre+Vec2{0,4},Hound);
    a.run(1,walk);
    const auto blast=a.cue(Reaction::Foundry);
    CHECK(near(blast.from,centre) && blast.to==blast.from && dist(a.p.pos,centre)>3);
    CHECK(!a.p.pinTicks && a.p.pin==Vec2{} && !a.p.charge && a.p.ultimate==meter);
    CHECK(original.hp==1200-152-110 && late.hp==1200-110 && !late.burning && behind.hp==1200);
    a.run(48);
    CHECK(a.count(Reaction::Foundry)==1);
}

void refund() {
    Arena a(Diver::Rook,Mutation::Foundry);
    a.p.charge=1;
    const auto& first=a.add(a.p.pos+Vec2{2,0});
    a.rupture(Element::Arc);
    const Vec2 prior=a.p.pin;
    a.run(6);
    a.p.castCd=0; // A refunded power can cancel recovery before detonation.
    a.p.pos.x+=12;
    a.rupture(Element::Arc);
    CHECK(a.cue(Reaction::Foundry).from==prior && first.hp==1200-121-88);
    CHECK(a.p.pinTicks==36 && dist(prior,a.p.pin)>11);
    const auto& b=a.add(a.p.pin,Hound);
    a.run(36);
    CHECK(a.count(Reaction::Foundry)==2 && b.hp==1200-66 && !a.p.pinTicks);
}

void recall(bool alt,bool cover) {
    Arena a(Diver::Sable,Mutation::Recall,alt);
    a.prime();
    const auto origin=a.p.pos;
    if(cover)a.wall(33,31);
    const auto& pierced=a.add(origin+Vec2{3,0},Hound);
    const auto& last=a.add(origin+Vec2{6,0},Hound,20);
    a.fire();
    CHECK(!last.hp && a.p.pinTicks==36 && near(a.p.pin,last.pos));
    CHECK(!a.count(Reaction::Recall) && a.p.charge==2);
    const auto pin=a.p.pin;
    const auto charge=a.p.charge;
    const auto focus=a.p.focus;
    const auto meter=a.p.ultimate;
    const float health=pierced.hp;
    Input in;
    in.attack=in.dash=true;
    in.move={0,1};
    a.run(1,in);
    CHECK(a.p.action==Action::Dash);
    in.dash=false;
    a.run(9,in);
    CHECK(a.p.action==Action::Idle && near(a.p.pos,origin+Vec2{0,4.8f}));
    CHECK(a.p.pin==pin && a.p.pinTicks==26 && !a.count(Reaction::Recall));
    // Two bodies enter only the return lane. The nearer one is on Sable's
    // side of the corner, while the far one is visible from the lodged slug.
    const auto& far=a.add(origin+Vec2{4.75f,1},Hound);
    const auto& nearPlayer=a.add(origin+Vec2{1.25f,3.8f},Hound);
    const auto before=a.p.pos;
    in.attack=false;
    a.run(1,in);
    const auto shot=a.cue(Reaction::Recall);
    CHECK(near(shot.from,pin) && !a.p.pinTicks && a.p.pin==Vec2{});
    CHECK(a.map.clearSegment(shot.from,shot.to) && !near(a.p.pos,before));
    if(cover)CHECK(shot.to.x>=34 && shot.to.x<34.01f && nearPlayer.hp==1200);
    else CHECK(near(shot.to,a.p.pos) && nearPlayer.hp==1132);
    CHECK(far.hp==1132 && !far.burning && pierced.hp==health);
    CHECK(a.p.charge==charge && a.p.focus==focus && near(a.p.ultimate,meter));
    a.run(50);
    CHECK(a.count(Reaction::Recall)==1);
}

void recallTiming(bool alt) {
    // A quick tap can be released before the third muzzle flash. A hold
    // never waits for a fourth shot or consumes the next combo's charge.
    for(bool held:{false,true}) {
        Arena a(Diver::Sable,Mutation::Recall,alt);
        a.prime();
        a.s.tick=0xfffffff0u;
        a.wall(36);
        a.fire(held);
        CHECK(a.p.pin.x>35.99f && a.p.pin.x<36 && a.p.pinTicks==36);
        const auto& victim=a.add(a.p.pos+Vec2{3,0},Hound);
        Input in;
        in.attack=held;in.aim=pi;
        if(held) {
            a.run(35,in);
            CHECK(a.p.pinTicks==1 && victim.hp==1200 && !a.count(Reaction::Recall));
        }
        a.run(1,in);
        CHECK(victim.hp==1132 && !a.p.pinTicks && a.count(Reaction::Recall)==1);
        CHECK(!a.p.charge && !a.p.ultimate);
        a.run(32);
        CHECK(a.count(Reaction::Recall)==1);
    }
}

void bank(bool alt) {
    Arena a(Diver::Sable,Mutation::Ricochet,alt);
    a.prime();
    const auto origin=a.p.pos;
    const auto& first=a.add(origin+Vec2{2.4f,0},Hound,10);
    const auto& pierced=a.add(origin+Vec2{3.25f,.68f},Hound);
    auto& high=a.add(origin+Vec2{2.4f,2.4f},Hound);
    auto& low=a.add(origin+Vec2{2.4f,-2.4f},Hound);
    std::swap(high.id,low.id); // Stable target ID wins even in reversed array order.
    const auto& other=a.add(origin+Vec2{4,3},Hound);
    a.fire();
    const auto shot=a.cue(Reaction::Ricochet);
    CHECK(!first.hp && near(shot.from,first.pos) && shot.id==low.id && near(shot.to,low.pos));
    CHECK(low.hp==1124 && !low.burning && high.hp==1200 && other.hp==1200);
    CHECK(pierced.hp==1200-(alt?52:49) && a.p.charge==2 && !a.p.pinTicks);
    a.run(36);
    CHECK(a.count(Reaction::Ricochet)==1);

    Arena wall(Diver::Sable,Mutation::Ricochet,alt);
    wall.prime();
    wall.add(wall.p.pos+Vec2{3,0},Hound);
    wall.add(wall.p.pos+Vec2{5,0},Hound);
    const auto& hidden=wall.add(wall.p.pos+Vec2{3,3},Hound);
    for(int x=29;x<=38;++x)wall.map.tiles[32*MapSize+x]=Tile::Block;
    wall.fire();
    CHECK(!wall.count(Reaction::Ricochet) && hidden.hp==1200);

    Arena missed(Diver::Sable,Mutation::Ricochet,alt);
    missed.prime();
    missed.add(missed.p.pos+Vec2{2,4},Hound);
    missed.fire();
    CHECK(!missed.count(Reaction::Ricochet));
}

void twinCore(bool alt,bool second) {
    // The chosen base affects neither the identity of the timed marker
    // nor the number of times the two weapon rules can fire.
    Arena v(Diver::Vesper,diverMod(Diver::Vesper,second),alt);
    v.p.fused=true;
    v.prime();
    const Vec2 anchor=v.p.pos;
    v.dash();
    CHECK(v.p.pinTicks && v.p.pin==anchor);
    const auto pack=v.add(anchor+Vec2{2,2.2f},Hound,37).id;
    const auto prey=v.add(v.p.pos+Vec2{4,0}).id;
    v.cut();
    CHECK(v.p.kills==1 && v.cue(Reaction::Scissor).from==anchor);
    CHECK(std::count_if(v.events.begin(),v.events.end(),[&](const Event& e){
        return e.kind==EventKind::Kill && e.id==pack;
    })==1);
    CHECK(v.cue(Reaction::Guillotine).id==prey && !v.p.pinTicks && v.p.pin==Vec2{});
    CHECK(v.p.mutation==diverMod(v.p.diver,second) && v.p.fused);

    Arena r(Diver::Rook,diverMod(Diver::Rook,second),alt);
    r.p.fused=true;r.p.shield=14;r.p.charge=2;
    const auto& body=r.add(r.p.pos+Vec2{2.3f,0});
    const auto& line=r.add(r.p.pos+Vec2{8,0},Hound);
    const Vec2 centre=r.p.pos+Vec2{2.05f,0};
    r.rupture(Element::Arc);
    const auto shot=r.cue(Reaction::Scrap);
    CHECK(shot.id==body.id && r.p.pinTicks==36 && near(r.p.pin,centre) && !r.p.shield);
    CHECK(!r.quakes() && body.hp==1200 && line.hp==1200);
    r.run(12);
    CHECK(!r.quakes() && body.hp==1200 && line.hp==1200-166);
    r.run();
    CHECK(r.quakes()==1 && body.hp==1200-166 && line.hp==1200-166);
    CHECK(near(body.pos,shot.to) && r.p.pinTicks==23 && near(r.p.pin,centre));
    const auto& late=r.add(centre,Hound);
    r.run(23);
    CHECK(near(r.cue(Reaction::Foundry).from,centre) && late.hp==1090 && !r.p.pinTicks);
    CHECK(r.p.tempo>0 && !r.p.shield && r.p.mutation==diverMod(r.p.diver,second));
    r.run(36);
    CHECK(r.count(Reaction::Scrap)==1 && r.count(Reaction::Foundry)==1);

    Arena s(Diver::Sable,diverMod(Diver::Sable,second),alt);
    s.p.fused=true;
    s.prime();
    const Vec2 at=s.p.pos+Vec2{5,0};
    const auto& struck=s.add(at,Hound);
    const auto& banked=s.add(at+Vec2{0,2.8f},Hound);
    s.fire();
    CHECK(s.p.pinTicks==36 && near(s.p.pin,at) && s.cue(Reaction::Ricochet).id==banked.id);
    CHECK(banked.hp==1124 && s.p.charge==1 && !s.count(Reaction::Recall));
    const float hp=struck.hp;
    s.run();
    CHECK(near(s.cue(Reaction::Recall).from,at) && struck.hp==hp-68 && !s.p.pinTicks);
    s.run(40);
    CHECK(s.count(Reaction::Ricochet)==1 && s.count(Reaction::Recall)==1 && s.p.charge==1);
    CHECK(s.p.mutation==diverMod(s.p.diver,second) && s.p.fused);
}

void lifetime() {
    for(bool resume:{false,true}) {
        Arena a(Diver::Rook,Mutation::Foundry);
        const Party party{Diver::Rook};
        a.sim.setRemoteRoster(1,0,party);
        a.p.mutation=Mutation::Foundry;
        a.p.charge=1;
        a.rupture(Element::Arc);
        CHECK(a.p.pinTicks);
        a.sim.setRemoteRoster(0);
        a.sim.setRemoteRoster(1,resume?1:0,party);
        CHECK(a.p.mutation==(resume?Mutation::Foundry:Mutation::None));
        CHECK(!a.p.pinTicks && a.p.pin==Vec2{});
        a.run(42);
        CHECK(!a.count(Reaction::Foundry));
    }
    Arena down(Diver::Rook,Mutation::Foundry);
    down.sim.setRoster(3);
    down.p.hp=1;down.p.invuln=0;down.p.risk=4;down.p.charge=1;
    down.wall(31);
    down.dash(); // A blocked dash leaves Rook inside the Backfire mark.
    down.rupture(Element::Arc);
    CHECK(down.p.pinTicks==36 && down.p.hp==1);
    for(int n=0;n<32 && down.p.hp>0;++n)down.run();
    CHECK(down.p.action==Action::Down && down.s.phase==RunPhase::Combat);
    CHECK(!down.p.pinTicks && down.p.pin==Vec2{} && down.p.mutation==Mutation::Foundry);
    down.run(42);
    CHECK(!down.count(Reaction::Foundry));

    Arena wave(Diver::Sable,Mutation::Recall);
    wave.prime();wave.fire();
    CHECK(wave.p.pinTicks);
    wave.s.remaining=wave.s.enemyCount=0;
    wave.run();
    CHECK(!wave.count(Reaction::Recall) && !wave.p.pinTicks && wave.p.mutation==Mutation::Recall);
    wave.s.phase=RunPhase::Victory;
    CHECK(wave.sim.nextDistrict(wave.map));
    CHECK(wave.p.mutation==Mutation::Recall && !wave.p.pinTicks && wave.p.pin==Vec2{});
}

void draft() {
    for(auto d:{Diver::Vesper,Diver::Rook,Diver::Sable})for(bool second:{false,true}) {
        Arena a(d,Mutation::None);
        a.s.wave=a.s.waveTotal;
        a.s.remaining=a.s.enemyCount=0;
        for(int n=0;n<48 && a.s.phase==RunPhase::Combat;++n)a.run();
        CHECK(a.s.room==0 && a.s.phase==RunPhase::Choice && a.p.choosing);
        Input pick;
        pick.choice=redrawChoice;pick.deal=1;
        a.run(1,pick);
        CHECK(a.p.mutation==Mutation::None && a.p.choosing);
        pick.choice=0;pick.deal=second?1:0;
        a.run(1,pick);
        CHECK(a.s.room==1 && !a.p.choosing && a.p.mutation==diverMod(d,second));
        a.s.phase=RunPhase::Victory;
        CHECK(a.sim.nextDistrict(a.map));
        CHECK(a.p.mutation==diverMod(d,second) && !a.p.pinTicks);
    }
}

void fullCrew() {
    Arena a(Diver::Rook,Mutation::Foundry);
    a.sim.setRoster(15,0,Party{Diver::Rook,Diver::Rook,Diver::Rook,Diver::Rook});
    Inputs all{};
    for(int slot=0;slot<MaxPlayers;++slot) {
        auto& p=a.s.players[slot];
        p.pos=a.map.spawn;
        p.mutation=Mutation::Foundry;
        p.charge=2;
        all[slot].cast=true;
    }
    a.step(all);
    for(int n=0;n<30 && !a.p.pinTicks;++n)a.run();
    CHECK(a.p.pinTicks==36);
    a.run(35);
    for(const auto& p:a.s.players)CHECK(p.pinTicks==1 && p.pin==a.p.pin);
    // Each seat finishes a different quarter of a saturated arena. The
    // sentry survives, keeping the fourth effect eligible for the same tick.
    while(a.s.enemyCount<MaxEnemies)a.add(a.p.pin,Hound,110.f*float(1+a.s.enemyCount%4));
    a.run();
    CHECK(a.s.remaining==1 && a.s.kills==MaxEnemies-1);
    for(int i=0;i<MaxPlayers;++i) {
        const auto& p=a.s.players[i];
        CHECK(a.count(Reaction::Foundry,i)==1 && !p.pinTicks && !p.ultimate);
        CHECK(p.kills>=31 && p.kills<=32);
    }
    CHECK(std::count_if(a.events.begin(),a.events.end(),[](const Event& e){
        return e.kind==EventKind::Kill;
    })==MaxEnemies-1);
}

void stock() {
    for(Diver d:{Diver::Vesper,Diver::Rook,Diver::Sable}) {
        Arena a(d,Mutation::None);
        if(d==Diver::Rook) {
            a.p.charge=3;a.p.shield=21;
            const auto& e=a.add(a.p.pos+Vec2{2,0});
            a.rupture(Element::Arc);
            CHECK(a.p.shield==21 && e.hp==1200-183 && !a.p.pinTicks);
        } else {
            a.prime();
            if(d==Diver::Vesper)a.dash();
            a.add(a.p.pos+Vec2{3,0});
            a.cut();
        }
        a.run(48);
        for(const auto& e:a.events)CHECK(e.kind!=EventKind::Trigger ||
            e.value<float(Reaction::Scissor) || e.value>float(Reaction::Ricochet));
        CHECK(!a.p.pinTicks && a.p.pin==Vec2{});
    }
}
} // namespace

int main() {
    for(bool alt:{false,true}) {
        scissor(alt);
        guillotine(alt);
        scrap(alt);
        foundry(alt);
        recall(alt,false);
        recall(alt,true);
        recallTiming(alt);
        bank(alt);
        for(bool second:{false,true})twinCore(alt,second);
    }
    scrapLimits();
    scrapArc();
    cancelFlight();
    refund();
    lifetime();
    draft();
    fullCrew();
    stock();
    std::puts("All six weapon mutations passed on both kits, including Twin Core, cover, timing, ownership and a full arena.");
}
