#include "companions.hpp"
#include <array>
#include <bit>
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
using namespace ml;
using enum Diver;
using Commands=std::array<Input,MaxPlayers>;
constexpr Party squad{Vesper,Rook,Sable,Vesper};

Map yard() {
    Map m{};
    m.tiles.fill(Tile::Asphalt);
    for(int i=0;i<RoomCount;++i)m.rooms[i]={{20.5f+i*18.f,24.5f},8.f};
    m.spawn=m.rooms[0].center;
    m.sites[0]={{25.5f,40.5f},6.f};
    return m;
}

Player diver(Diver hero,Vec2 at) {
    Player p{};
    p.active=true;p.pos=at;p.diver=hero;
    p.reach=diverReach(hero);p.hp=p.maxHp=diverHp(hero);
    return p;
}

void down(Player& p) { p.hp=0;p.action=Action::Down;p.vel={}; }
bool strikes(const Input& in) { return in.attack || in.cast || in.ultimate; }
bool quiet(const Input& in) {
    return !strikes(in) && !in.dash && !in.interact && !in.cycle && !in.proceed &&
           !in.callRoute && !in.deal && in.choice==-1 && in.element==-1 && in.move==Vec2{};
}

Input sample(const State& s,const Map& m,int slot,int captain=0) {
    const auto in=companionInput(s,m,slot,captain);
    assert(std::isfinite(in.aim) && lengthSq(in.move)<=1.0001f);
    assert(!in.proceed && !in.callRoute && !in.deal && !in.cycle);
    assert(in.element>=-1 && in.element<=2 && in.choice>=-1 && in.choice<=2);
    assert(!in.ultimate || (s.players[slot].ultimate>=100.f && !in.dash && !in.cast && !in.attack));
    assert(in.choice<0 || (s.phase==RunPhase::Choice && s.players[slot].choosing));
    if(in.interact) {
        const auto verb=interactionTarget(s,m,slot);
        assert(verb==Interaction::Rescue || (verb==Interaction::Terminal && s.grid.hold &&
               s.grid.operatorSlot && !(s.bots&(1u<<(s.grid.operatorSlot-1)))));
    }
    return in;
}

void seatsAndCards() {
    const auto m=yard();
    State s{};
    s.bots=0b1010;
    for(int i=0;i<MaxPlayers;++i)s.players[i]=diver(squad[i],m.spawn);
    s.phase=RunPhase::Choice;
    for(auto& p:s.players) {
        p.choosing=true;p.choices={Boon::Reclaim,Boon::Adrenaline,Boon::Aftershock};
    }
    for(int slot:{-1,0,2,4,200})assert(quiet(companionInput(s,m,slot,0)));
    assert(sample(s,m,1).choice==2 && sample(s,m,3).choice==1);
    auto& q=s.players[3];
    q.boons=1u<<unsigned(Boon::Execute);
    assert(sample(s,m,3).choice==0);
    q.choosing=false;
    assert(quiet(sample(s,m,3)));
    q.choosing=true;
    for(auto phase:{RunPhase::Victory,RunPhase::Defeat}) {
        s.phase=phase;
        assert(quiet(sample(s,m,3)));
    }
    s.phase=RunPhase::Travel;s.room=1;
    s.players[0].active=false;
    s.players[2].pos=m.spawn+Vec2{0,8};
    // Sparse seats and an absent or misidentified captain.
    for(int seat:{0,1,2,-1,MaxPlayers})assert(sample(s,m,3,seat).move.z>.8f);
    q.active=false;assert(quiet(sample(s,m,3)));q.active=true;
    down(q);assert(quiet(sample(s,m,3)));
    q=diver(Sable,m.spawn);
    s.bots=0b1110;
    for(auto phase:{RunPhase::Choice,RunPhase::Travel,RunPhase::Combat}) {
        s.phase=phase;
        q.choosing=true;
        assert(quiet(sample(s,m,3)));
    }
    s.bots=0b1010;
    for(int room:{-1,RoomCount}){s.room=room;assert(quiet(sample(s,m,1)));}
}

void makeRoad(State& s) {
    s.phase=RunPhase::Travel;s.room=1;
    s.wave=s.enemyCount=s.remaining=s.hazardCount=s.reinforcements=s.eventCount=s.pickupCount=0;
    s.grid={};s.call={};
}

void rescueFirst() {
    auto m=yard();
    Sim sim(m);
    sim.setBots(3);
    auto& s=sim.state;
    makeRoad(s);
    auto& h=s.players[0];
    auto& near=s.players[1];
    auto& far=s.players[2];
    auto& fallen=s.players[3];
    down(h);down(fallen);
    const auto station=m.sites[0].center;
    h.pos=station;
    near.pos=station-Vec2{1.2f,0};far.pos=station-Vec2{10,0};
    fallen.pos=near.pos;
    s.pickupCount=1;s.pickups[0]={471,PickupKind::Cache,near.pos};
    assert(sample(s,m,1).interact && quiet(sample(s,m,2)));
    // A single live player can be badly wounded and still try a rescue.
    near.hp=1;
    s.phase=RunPhase::Combat;
    s.enemyCount=s.remaining=1;
    auto& foe=s.enemies[0];foe.hp=500;foe.pos=far.pos+Vec2{1,0};
    far.ultimate=100;
    for(int frame=0;frame<30;++frame,++s.tick) {
        assert(sample(s,m,1).interact && quiet(sample(s,m,2)));
    }
    // Human is farther than a fallen bot. Running through a cache must
    // never press interact until the real patient is in sight and range.
    makeRoad(s);
    near.pos=station-Vec2{5,0};
    fallen.pos=near.pos;
    s.pickupCount=1;s.pickups[0]={471,PickupKind::Cache,station};
    auto approach=sample(s,m,1);
    assert(approach.move.x>.9f && !approach.interact);
    near.pos=station-Vec2{2,0};
    m.tiles[40*MapSize+24]=Tile::Block;
    const auto blocked=sample(s,m,1);
    assert(!blocked.interact && std::abs(blocked.move.z)>.1f);
    m.tiles.fill(Tile::Asphalt);
    near.pos=station-Vec2{5,0};
    int holds=0,revivals=0;
    for(int frame=0;frame<140 && h.hp<=0;++frame) {
        Commands in{};
        for(int i=1;i<4;++i) {
            in[i]=sample(s,m,i);
            assert(!strikes(in[i]) && !in[i].dash);
            holds+=in[i].interact;
        }
        sim.step(in);
        for(int i=0;i<s.eventCount;++i)if(s.events[i].kind==EventKind::Revive && s.events[i].slot==0)++revivals;
        assert(s.pickupCount==1 && !s.grid.hold && !s.grid.raid);
    }
    assert(h.hp>0 && revivals==1 && holds>=45 && holds<=50);
    assert(!sample(s,m,1).interact);

    // Two people fall on opposite sides. Each gets a separate helper.
    s.bots=0b0110;
    down(h);down(fallen);
    h.pos=near.pos+Vec2{0,1};fallen.pos=far.pos-Vec2{0,1};
    const auto a=sample(s,m,1), b=sample(s,m,2);
    assert(a.interact && b.interact && dir(a.aim).z>.99f && dir(b.aim).z<-.99f);
}

void permissionAtPanel() {
    const auto m=yard();
    Sim sim(m);
    sim.setRoster(0b1001,0,squad);
    sim.setBots(2);
    auto& s=sim.state;
    makeRoad(s);
    assert(s.bots==0b0110 && terminalHoldTicks(s)==crewHoldTicks);
    const auto center=m.sites[0].center;
    s.players[0].pos=center+Vec2{0,1};
    s.players[1].pos=center-Vec2{.75f,0};
    s.players[2].pos=center+Vec2{1.25f,0};
    s.players[3].pos=m.spawn;
    setRoadCall(s.grid,0,RoadCall::Raid);
    for(int i=1;i<4;++i)assert(!sample(s,m,i).interact);
    s.grid.operatorSlot=1;s.grid.hold=1;
    assert(!sample(s,m,1).interact);
    s.grid.hold=20;
    assert(sample(s,m,1).interact);
    assert(!sample(s,m,2).interact && !sample(s,m,3).interact);
    for(int owner:{0,2,3,4,5}) {
        s.grid.operatorSlot=std::uint8_t(owner);
        for(int slot=1;slot<4;++slot)assert(!sample(s,m,slot).interact);
    }
    s.grid.operatorSlot=1;
    s.players[0].vel={4,0};
    assert(!sample(s,m,1).interact);
    s.players[0].vel={};
    s.pickupCount=1;s.pickups[0]={524,PickupKind::Cache,s.players[1].pos};
    assert(!sample(s,m,1).interact);
    s.pickupCount=0;
    const auto hold=[&](bool human) {
        Commands in{};
        in[0].interact=human;
        for(int i=1;i<MaxPlayers;++i)in[i]=sample(s,m,i);
        sim.step(in);
        return int(in[1].interact)+int(in[2].interact)+int(in[3].interact);
    };
    // Even the last, stale snapshot must be safe on a cancellation.
    const int required=terminalHoldTicks(s);
    s.grid.hold=std::uint8_t(required-1);
    assert(hold(false)==0 && !s.grid.raid && !s.grid.hold);
    const int partial=std::min(17,required/3);
    for(int i=0;i<partial;++i)hold(true);
    assert(s.grid.hold>partial && s.grid.operatorSlot==1);
    hold(false);hold(false);
    assert(!s.grid.hold && !s.grid.raid);
    int ticks=0,help=0;
    while(!s.grid.raid && ticks<required) {
        const int hands=hold(true);
        assert(hands<=1);
        help+=hands;
        ++ticks;
    }
    assert(s.grid.raid && help>0 && ticks>=required/3 && ticks<required);

    // One human keeps the shorter base duration. A helper can speed up
    // the hold only after the player actually starts it.
    Sim solo(m);
    solo.setBots(1);
    makeRoad(solo.state);
    solo.state.players[0].pos=center;
    solo.state.players[3].pos=center-Vec2{4.85f,0};
    assert(terminalHoldTicks(solo.state)==raidHoldTicks);
    int elapsed=0,dashes=0,presses=0;
    while(!solo.state.grid.raid && elapsed<raidHoldTicks) {
        Commands in{};
        in[0].interact=true;
        const auto helper=sample(solo.state,m,3);
        if(elapsed<6)assert(!helper.dash && !helper.interact);
        dashes+=helper.dash;
        presses+=helper.interact;
        solo.step(in);
        ++elapsed;
    }
    assert(solo.state.grid.raid && dashes==1 && presses>0);
    assert(elapsed>=raidHoldTicks/2 && elapsed<raidHoldTicks);
}

void humanResources() {
    const auto m=yard();
    Sim sim(m);
    sim.setBots(3);
    auto& s=sim.state;
    assert(s.bots==14);
    makeRoad(s);
    // Spawning a medkit directly under a wounded bot removes any
    // possibility of solving this by steering around the pickup.
    const auto drop=m.spawn+Vec2{5,0};
    s.pickupCount=3;
    s.pickups[0]={77,PickupKind::Heal,drop};
    s.pickups[1]={78,PickupKind::Energy,drop};
    s.pickups[2]={79,PickupKind::Cache,drop};
    for(int i=1;i<4;++i) {
        auto& p=s.players[i];
        p.pos=drop;p.hp=15;p.energy=0;
    }
    sim.step({});
    assert(s.pickupCount==3);
    auto& h=s.players[0];
    h.pos=drop;h.hp=50;h.energy=10;
    sim.step({});
    assert(h.hp>50 && h.energy>10 && s.pickupCount==1 && s.pickups[0].kind==PickupKind::Cache);

    // One person with a full crew can read a hand past the multiplayer
    // timeout. The other three offers resolve without spending their risks.
    s.phase=RunPhase::Choice;s.grid.choiceTicks=1800;
    for(auto& p:s.players) {
        p.choosing=true;
        p.choices={Boon::Adrenaline,Boon::Teeth,Boon::Longwave};
    }
    const auto choices=h.choices;
    for(int i=0;i<1810;++i)sim.step({});
    assert(s.phase==RunPhase::Choice && h.choosing && !h.redrawn && h.choices==choices && !h.boons);
    for(int i=1;i<4;++i) {
        const auto& p=s.players[i];
        assert(!p.choosing && p.boons && !p.redrawn && p.risk<0);
    }
    Commands in{};
    in[0].choice=2;
    sim.step(in);
    assert(s.phase==RunPhase::Travel && (h.boons&(1u<<unsigned(Boon::Longwave))));
}

void formation() {
    const auto m=yard();
    Sim sim(m);
    sim.setBots(3);
    auto& s=sim.state;
    makeRoad(s);
    const auto gate=m.rooms[1];
    const float boundary=gate.radius*.85f;
    auto& captain=s.players[0];
    for(auto& p:s.players)p.pos=m.spawn;
    s.objective=gate.center;
    // A captain looking around does not drag the formation in circles.
    // These identical starting positions must separate without a move order.
    for(int step=0;step<120;++step) {
        captain.yaw+=.1f;
        Commands in{};
        for(int i=1;i<4;++i)in[i]=sample(s,m,i);
        sim.step(in);
    }
    for(int i=1;i<4;++i) {
        assert(dist(s.players[i].pos,captain.pos)<3.3f);
        for(int j=0;j<i;++j)assert(dist(s.players[i].pos,s.players[j].pos)>1.25f);
    }
    // The visible waypoint is directly opposite the chosen detour.
    captain.pos=m.spawn-Vec2{11,0};
    for(int i=1;i<4;++i)assert(sample(s,m,i).move.x<-.85f);
    // Stand just outside the gate. Even a companion coming back from
    // the side cannot be the one to trigger the five-second rally.
    captain.pos=gate.center-Vec2{boundary+.1f,0};
    for(int i=1;i<4;++i)s.players[i].pos=m.spawn+Vec2{0,float(i-2)*2};
    for(int frame=0;frame<rallyDuration+60;++frame) {
        Commands in{};
        for(int i=1;i<4;++i)in[i]=sample(s,m,i);
        sim.step(in);
        assert(s.phase==RunPhase::Travel && !s.grid.rallyTicks);
        for(int i=1;i<4;++i)assert(dist(s.players[i].pos,gate.center)>=boundary);
    }
    captain.pos=gate.center-Vec2{boundary-.12f,0};
    for(int frame=0;frame<180 && s.phase==RunPhase::Travel;++frame) {
        Commands in{};
        for(int i=1;i<4;++i)in[i]=sample(s,m,i);
        sim.step(in);
    }
    assert(s.phase==RunPhase::Combat);
}

void tactics() {
    auto m=yard();
    State s{};
    s.bots=2;s.enemyCount=s.remaining=1;
    auto& human=s.players[0];auto& p=s.players[1];
    const auto at=m.spawn;
    human=diver(Sable,at-Vec2{3,0});human.action=Action::Attack;
    p=diver(Rook,at);
    auto& e=s.enemies[0];e.kind=EnemyKind::Hound;
    e.hp=e.maxHp=240;e.pos=at+Vec2{2,0};e.radius=.5f;e.id=71;
    const auto next=[&](){return sample(s,m,1);};
    // New swings have think time. Different seats never all press on
    // the same tick, even if they have identical kits and sightlines.
    s.bots=14;s.players[2]=s.players[3]=p;
    int presses[4]{};
    for(s.tick=0;s.tick<26;++s.tick) {
        int count=0;
        for(int i=1;i<4;++i) {
            const auto in=sample(s,m,i);
            if(in.attack){++count;++presses[i];}
        }
        assert(count<=1);
    }
    for(int slot=1;slot<4;++slot)assert(presses[slot]>0 && presses[slot]<10);
    s.players[2]=s.players[3]={};s.bots=2;
    s.tick=9;
    assert(next().attack && !next().cast);
    s.phase=RunPhase::Travel;s.room=1;
    assert(next().attack && !next().cast);
    s.phase=RunPhase::Combat;s.room=0;
    p.charge=3;assert(next().cast);
    p.energy=0;assert(!next().cast && next().attack);
    p.energy=100;p.action=Action::Attack;p.phase=.8f;s.tick=2;
    assert(next().cast); // charged cancel works outside an opening beat

    p=diver(Vesper,at);p.chain=.27f;
    e.kind=EnemyKind::Breaker;
    p.combo=0;assert(next().attack && !next().cast && next().element==int(Element::Fire));
    p.combo=1;assert(next().attack && !next().cast && next().element==int(Element::Arc));
    p.combo=2;assert(next().cast);
    // A melee guard peels the threat at the human's side. The more
    // distant marksman has a clear shot on a marked radio operator.
    p=diver(Rook,at);
    s.enemyCount=s.remaining=2;
    e.kind=EnemyKind::Raider;e.pos=at+Vec2{0,1.5f};
    auto& threat=s.enemies[1];
    threat=e;threat.id=73;threat.pos=at-Vec2{3.5f,0};
    threat.action=EnemyAction::Windup;threat.target=human.pos;
    assert(dir(next().aim).x<-.99f);
    p=diver(Sable,at);
    e.kind=EnemyKind::Gunner;e.pos=at+Vec2{0,8.5f};
    s.call={CallPhase::Calling,e.id,231,8};
    s.tick=9;
    assert(dir(next().aim).z>.99f && next().attack);
    s.enemyCount=s.remaining=1;s.call={};
    p.alternate=true;
    assert(!next().attack && next().move.z>.85f);
    p.charge=3;
    assert(next().cast); // scatter shortens the primary, not the lance
    p=diver(Sable,at);p.ultimate=100;
    assert(!next().ultimate);
    e.kind=EnemyKind::Elite;
    assert(next().ultimate);
    p.ultimate=0;p.castingUltimate=true;p.action=Action::Cast;p.yaw=-.91f;
    assert(next().aim==p.yaw);
    m.tiles[26*MapSize+20]=Tile::Block;
    assert(next().aim==p.yaw);
    p=diver(Sable,at);p.charge=3;p.ultimate=100;
    assert(!strikes(next()));
    m.tiles.fill(Tile::Asphalt);
    // Finite beam, no early fire, no response to a friendly hazard.
    p=diver(Rook,at);p.charge=3;
    e.pos=at+Vec2{2,0};
    s.hazardCount=1;
    auto& beam=s.hazards[0];beam.kind=HazardKind::Beam;
    beam.pos=at-Vec2{2,0};beam.to=at+Vec2{2,0};beam.radius=.55f;
    beam.duration=1;beam.phase=.93f;
    for(s.tick=0;s.tick<13;++s.tick) {
        const auto evade=next();
        assert(evade.dash && !strikes(evade) && std::abs(evade.move.z)>.99f);
    }
    s.phase=RunPhase::Travel;s.room=1;
    assert(next().dash && !strikes(next()));
    s.phase=RunPhase::Combat;s.room=0;
    beam.hostile=false;assert(!next().dash);
    beam.hostile=true;beam.to=at-Vec2{1.8f,0};
    assert(!next().dash);
    p.dashCd=1;beam.kind=HazardKind::Pool;beam.pos=at+Vec2{0,.4f};
    assert(next().move.z<-.95f);
    s.hazardCount=0;
    // The pilot would run the district here. A human who has put the
    // controls down gets no fresh attacks, even at full charge.
    human.action=Action::Idle;p.ultimate=100;
    for(int tick=0;tick<120;++tick,++s.tick)assert(!strikes(next()) && !next().dash);
}

void staffSupport() {
    const auto m=yard();
    // Keep the two original partners in place and complete each roster
    // with a fourth distinct role, including a human-led staff team.
    for(auto lead:{Vesper,Rook,Sable,Mote}){
        Sim crew(m,lead);
        crew.setBots(3);
        const auto& party=crew.state.players;
        unsigned roles=0;
        for(const auto& p:party)roles|=1u<<unsigned(p.diver);
        assert(roles==(1u<<diverCount)-1 && party[0].diver==lead);
        assert(party[3].diver==diverPartner(lead,false) && party[2].diver==diverPartner(lead,true));
        if(lead!=Mote)assert(party[1].diver==Mote);
    }
    State s{};
    s.bots=2;s.tick=9;s.enemyCount=s.remaining=1;
    auto& h=s.players[0];auto& mage=s.players[1];
    h=diver(Sable,m.spawn+Vec2{1,4});h.action=Action::Attack;
    mage=diver(Mote,m.spawn);
    auto& e=s.enemies[0];e.kind=EnemyKind::Howitzer;
    e.id=73;e.pos=m.spawn+Vec2{8,0};e.hp=e.maxHp=165;e.radius=.48f;
    const auto next=[&](){return sample(s,m,1);};
    const auto pilot=[&](){return autopilot(s,m,1);};
    for(auto in:{next(),pilot()})assert(in.attack && !in.cast && dir(in.aim).x>.99f);
    mage.alternate=true;
    for(auto in:{next(),pilot()})assert(!strikes(in) && in.move.x>.5f);
    mage.charge=2;
    for(auto in:{next(),pilot()})assert(in.cast && !in.attack && dir(in.aim).x>.99f);
    mage.alternate=false;mage.charge=0;
    s.enemyCount=s.remaining=2;
    auto& second=s.enemies[1];second=e;second.id=74;
    second.kind=EnemyKind::Conduit;
    second.pos=m.spawn+Vec2{7.8f,1.5f};
    for(auto in:{next(),pilot()})assert(in.attack && in.element==int(Element::Corruption));
    mage.charge=3;
    for(auto in:{next(),pilot()})assert(in.cast && in.element==int(Element::Fire));
    for(auto kind:{EnemyKind::Skater,EnemyKind::Leech}){
        second.kind=kind;second.action=EnemyAction::Windup;second.target=h.pos;
        for(auto in:{next(),pilot()})assert(in.cast && in.element==int(Element::Arc) && dir(in.aim).z>.1f);
    }
    mage.charge=0;mage.ultimate=100;
    s.enemyCount=s.remaining=1;
    e.kind=EnemyKind::Boss;
    for(auto form:{BossForm::Whiteout,BossForm::Maelstrom}){
        e.bossForm=form;
        for(auto in:{next(),pilot()})assert(in.ultimate && dir(in.aim).x>.99f);
        mage.tune=2;
        for(auto in:{next(),pilot()})assert(!in.ultimate);
        mage.tune=0;
    }
    mage.charge=3;mage.ultimate=0;mage.castingUltimate=true;
    mage.action=Action::Cast;mage.phase=.65f;mage.yaw=.8f;
    e.pos=m.spawn+Vec2{0,7};
    for(auto in:{next(),pilot()})assert(!strikes(in) && dir(in.aim).z>.99f);
    mage.action=Action::Idle;mage.castingUltimate=false;

    // Back away from both pursuers without turning the staff away from
    // them. Use Frost up close, then hold the charged cast through a slam.
    s.difficulty=Difficulty::Cataclysm;
    s.enemyCount=s.remaining=2;
    e.kind=second.kind=EnemyKind::Hound;
    e.action=second.action=EnemyAction::Chase;
    e.pos=m.spawn+Vec2{2.6f,0};second.pos=m.spawn+Vec2{2.6f,1.5f};
    for(auto in:{next(),pilot()}) {
        assert(in.cast && in.element==int(Element::Arc));
        assert(in.move.x<-.6f && dir(in.aim).x>.75f);
    }
    s.hazardCount=1;
    auto& slam=s.hazards[0];
    slam.kind=HazardKind::Slam;slam.pos=m.spawn;slam.radius=2.6f;
    slam.duration=1;slam.phase=.75f;
    mage.dashCd=.45f;
    for(auto in:{next(),pilot()})assert(!strikes(in) && !in.dash && lengthSq(in.move)>.99f);
    mage.dashCd=0;slam.phase=.95f;
    for(auto in:{next(),pilot()}) {
        assert(in.dash && !strikes(in));
        const auto landing=moteBlink(m,mage.pos,in.move);
        assert(dist(landing,slam.pos)>slam.radius+.4f && dist(landing,e.pos)>4.f);
    }
    s.hazardCount=0;
    h.pos=m.spawn+Vec2{1,0};down(h);
    assert(next().interact&&!strikes(next()));
    assert(pilot().interact && pilot().move==Vec2{});
}

void coverFire() {
    auto m=yard();
    State s{};
    s.bots=2;s.tick=9;
    const auto at=m.spawn;
    auto& h=s.players[0];auto& p=s.players[1];
    h=diver(Rook,at+Vec2{4,0});h.action=Action::Attack;
    p=diver(Sable,at);
    s.enemyCount=s.remaining=1;
    auto& light=s.enemies[0];
    light.id=62;light.kind=EnemyKind::Raider;
    light.pos=at+Vec2{6,0};light.radius=.48f;light.hp=49;
    const auto next=[&](){return sample(s,m,1);};
    assert(!strikes(next())); // one swing left in the hammer's reach
    auto& shooter=s.enemies[1];
    shooter=light;shooter.id=63;shooter.kind=EnemyKind::Gunner;
    shooter.pos=at+Vec2{0,7};
    s.enemyCount=s.remaining=2;
    const auto cover=next();
    assert(cover.attack && dir(cover.aim).z>.99f && cover.element==int(Element::Corruption));
    s.enemyCount=s.remaining=1;
    light.action=EnemyAction::Windup;light.target=h.pos;
    assert(next().attack);
    light.action=EnemyAction::Chase;
    s.street.phase=StreetPhase::Active;s.street.target=light.id;
    assert(next().attack);
    s.street={};
    h.hp=24;
    assert(next().attack);
    h.hp=h.maxHp;
    // The burst break can never strand a charged lance or ignore a call.
    light.hp=200;p.combo=2;p.chain=.27f;
    assert(!strikes(next()));
    p.charge=3;
    assert(next().cast);
    p.action=Action::Cast;p.yaw=-1.1f;
    light.hp=44;
    assert(next().aim==p.yaw); // target became covered before release
    p.action=Action::Idle;
    p.charge=0;
    s.call={CallPhase::Calling,light.id,102,12};
    assert(next().attack && next().element==int(Element::Arc));
}

void mutationAndRelays() {
    auto m=yard();
    State s{};
    s.bots=2;s.enemyCount=s.remaining=2;
    auto& p=s.players[1];auto& h=s.players[0];
    h=diver(Rook,m.spawn-Vec2{2,0});h.action=Action::Attack;
    p=diver(Vesper,m.spawn);p.mutation=Mutation::Scissor;
    auto& target=s.enemies[0];target.id=71;target.pos=p.pos+Vec2{2,0};
    target.hp=180;target.radius=.5f;
    auto& second=s.enemies[1];second=target;second.id=72;second.pos.x+=1;
    const auto next=[&](){return sample(s,m,1);};
    p.action=Action::Attack;p.combo=1;p.phase=.25f;
    assert(!next().dash);
    p.phase=.72f;
    auto cut=next();
    assert(cut.dash && cut.move.x>.99f && !strikes(cut));
    m.tiles[24*MapSize+24]=Tile::Block;
    assert(!next().dash);
    m.tiles.fill(Tile::Asphalt);
    p.action=Action::Idle;p.dashCd=.9f;p.chain=.12f;
    assert(next().attack && next().element==int(Element::Arc));

    s.depth=4;s.room=RoomCount-1;s.grid.taken=8;
    s.enemyCount=s.remaining=1;
    target.kind=EnemyKind::Boss;target.pos=m.rooms.back().center;
    target.hp=target.maxHp=1500;target.radius=1.72f;
    h.pos=relayPoint(m,1);p.pos=relayPoint(m,0);p.dashCd=0;
    p.combo=0;p.chain=0;
    assert(next().dash && !strikes(next()));
    // A real casualty overrides even a ready relay cut.
    down(h);h.pos=p.pos+Vec2{1,0};
    assert(next().interact && !next().dash && !strikes(next()));
}

void focusFire() {
    auto m=yard();
    State s{};
    s.bots=2;s.tick=9;
    const auto at=m.spawn;
    auto& h=s.players[0];auto& p=s.players[1];
    h=diver(Rook,at+Vec2{2,0});
    s.enemyCount=s.remaining=4;
    for(int i=0;i<4;++i) {
        auto& e=s.enemies[i];
        e.id=unsigned(81+i);e.kind=EnemyKind::Gunner;
        e.pos=at+Vec2{2.5f+1.2f*i,0};e.radius=.5f;e.hp=140;
    }
    auto& marked=s.enemies[3];
    marked.pos=at+Vec2{0,8};marked.kind=EnemyKind::Hound;
    const auto mark=marked.id;
    const auto next=[&](){return sample(s,m,1);};
    p=diver(Sable,at);
    assert(!strikes(next()));
    // This is the only human action. The captain hasn't moved or swung.
    s.focusOrder={mark,1,focusTicks};
    s.call={CallPhase::Calling,s.enemies[0].id,141,8};
    for(auto role:{Vesper,Rook,Sable}) {
        p=diver(role,at);
        const auto in=next();
        assert(dir(in.aim).z>.99f);
        if(role==Sable)assert(in.attack);
        else assert(in.move.z>.5f);
    }
    p.charge=3;
    assert(next().cast && dir(next().aim).z>.99f);
    // Compacting the enemy list doesn't point the order at another body.
    std::swap(s.enemies[0],marked);
    assert(next().cast && dir(next().aim).z>.99f);
    std::swap(s.enemies[0],marked);
    // A healthy diver can call through an ordinary enemy windup. A
    // critical diver without invulnerability gets the emergency peel.
    auto& threat=s.enemies[0];
    threat.action=EnemyAction::Windup;threat.target=h.pos;
    assert(dir(next().aim).z>.99f);
    h.hp=7;
    assert(dir(next().aim).x>.99f);
    h.invuln=1;
    assert(dir(next().aim).z>.99f);
    h.invuln=0;h.hp=h.maxHp;
    s.hazardCount=1;
    auto& slam=s.hazards[0];
    slam.kind=HazardKind::Slam;slam.pos=p.pos+Vec2{0,.35f};
    slam.radius=2;slam.phase=.97f;slam.duration=.92f;
    assert(next().dash && !strikes(next()));
    s.hazardCount=0;
    m.tiles[25*MapSize+20]=Tile::Block;
    assert(!strikes(next())); // no blind shot or opportunistic lane swap
    m.tiles.fill(Tile::Asphalt);
    for(const FocusOrder order:std::array<FocusOrder,7>{{
        {mark,1,0},{mark,1,211},{999,1,60},{mark,0,60},{mark,2,60},{mark,4,60},{mark,5,60}}}) {
        s.focusOrder=order;
        assert(!strikes(next()));
    }
    s.focusOrder={mark,1,1};
    assert(next().cast);
    marked.hp=0;assert(!strikes(next()));
    marked.hp=140;marked.action=EnemyAction::Dead;assert(!strikes(next()));
    marked.action=EnemyAction::Chase;
    // A guest's live order never displaces a downed human's revive.
    s.players[2]=diver(Vesper,at-Vec2{0,2});
    s.focusOrder={mark,3,60};
    down(h);
    assert(next().interact && !strikes(next()) && !next().dash);
}

void raidObjectives() {
    auto m=yard();
    State s{};
    s.bots=2;s.tick=9;s.grid.raid=true;
    const auto at=m.sites[0].center;
    const auto site=[&](RaidKind kind) {
        for(int i=0;i<RoomCount-1;++i)if(raidKind(s,i)==kind) {
            s.room=i+1;m.sites[i]=m.sites[0];return;
        }
        assert(false);
    };
    site(RaidKind::Survival);
    s.grid.raidTicks=raidDuration/2;
    auto& h=s.players[0];auto& p=s.players[1];
    h=diver(Sable,at+Vec2{11,0});p=diver(Sable,at);
    s.enemyCount=s.remaining=1;
    auto& add=s.enemies[0];
    add.id=71;add.hp=120;add.radius=.5f;add.pos=h.pos+Vec2{1,0};
    const auto back=autopilot(s,m,0);
    assert(!raidOccupied(s,m) && back.move.x<-.99f && !back.dash && !strikes(back));

    site(RaidKind::Bounty);
    s.grid.raidTicks=0;
    h.pos=at-Vec2{0,2};h.charge=p.charge=3;
    add.pos=at+Vec2{2,0};
    s.enemyCount=s.remaining=2;
    auto& mark=s.enemies[1];
    mark=add;mark.id=72;mark.kind=EnemyKind::Elite;mark.pos=at+Vec2{0,6};
    s.grid.raidTarget=mark.id;
    assert(!strikes(sample(s,m,1))); // a bounty isn't a human command
    h.action=Action::Run;
    assert(dir(autopilot(s,m,0).aim).z>.99f && dir(sample(s,m,1).aim).z>.99f);
    s.focusOrder={add.id,1,focusTicks};
    assert(dir(sample(s,m,1).aim).x>.99f);
    down(h);
    assert(sample(s,m,1).interact);
}

void hostCall() {
    const auto m=yard();
    Sim sim(m,Rook);
    sim.setRoster(0b0101,0,{Rook,Rook,Vesper});
    sim.setBots(1);
    auto& s=sim.state;
    assert(s.bots==8 && s.players[3].diver==Sable);
    s.players[0].pos=m.spawn-Vec2{3,0};
    s.players[2].pos=m.spawn-Vec2{0,2};
    s.players[3].pos=m.spawn;
    s.tick=1;s.reinforcements=0;s.remaining=s.enemyCount=2;
    for(int i=0;i<2;++i) {
        auto& e=s.enemies[i];e={};
        e.id=unsigned(700+i);e.kind=EnemyKind::Hound;e.hp=e.maxHp=200;
        e.radius=.5f;e.duration=5;
        e.pos=m.spawn+(i?Vec2{0,6}:Vec2{3,0});
    }
    Commands ping{};
    ping[2].callRoute=true;ping[2].aim=yaw({0,1});
    sim.step(ping);
    assert(s.focusOrder.owner==3 && s.focusOrder.target==701 && s.focusOrder.ticks==focusTicks);
    assert(s.players[3].action==Action::Attack && dir(s.players[3].yaw).z>.99f);
    sim.step({});
    assert(s.focusOrder.ticks==focusTicks-1);
    sim.step(ping);
    assert(!s.focusOrder.ticks && !s.focusOrder.target);
}

void teamBurst() {
    auto m=yard();
    State s{};
    s.bots=14;s.enemyCount=s.remaining=1;
    auto& h=s.players[0];h=diver(Vesper,m.spawn);
    for(int i=1;i<4;++i) {
        s.players[i]=diver(squad[i],m.spawn+Vec2{2,0});
        s.players[i].ultimate=100;
    }
    auto& boss=s.enemies[0];boss.id=77;boss.kind=EnemyKind::Boss;
    boss.pos=m.spawn+Vec2{5,0};boss.radius=1.72f;boss.hp=boss.maxHp=1400;
    const auto responders=[&]() {
        int mask=0;
        for(int i=1;i<4;++i)if(sample(s,m,i).ultimate)mask|=1<<i;
        return mask;
    };
    assert(!responders());
    h.linkTicks=linkWindowTicks;
    const auto answer=responders();
    assert(std::popcount(unsigned(answer))==1 && responders()==answer);
    auto& first=s.players[std::countr_zero(unsigned(answer))];
    first.castingUltimate=true;assert(!responders());
    first.castingUltimate=false;
    first.linkTicks=linkWindowTicks;assert(!responders());
    first.linkTicks=0;
    // A human staff's first pulse opens a link while the beam still runs.
    h.diver=Mote;h.action=Action::Cast;h.castingUltimate=true;h.phase=.60f;
    assert(std::popcount(unsigned(responders()))==1);
    h.linkTicks=0;
    for(s.tick=0;s.tick<13;++s.tick)assert(!responders());
    h=diver(Vesper,m.spawn);
    h.linkTicks=14;assert(!responders()); // no kit can release in time
    h.linkTicks=15;
    assert(std::popcount(unsigned(responders()))==1 && !(responders()&2));
    h.linkTicks=linkWindowTicks;
    m.tiles[24*MapSize+21]=Tile::Block; // visible boss, blocked human link
    assert(!responders());
    m.tiles.fill(Tile::Asphalt);
    h.pos=m.spawn-Vec2{15,0};assert(!responders());
    m.rooms[0].radius=18;
    assert(std::popcount(unsigned(responders()))==1); // opposite ends of one room
    m.rooms[0].radius=8;
    h.pos=m.spawn;
    boss.kind=EnemyKind::Hound;assert(!responders());
    boss.kind=EnemyKind::Boss;
    s.enemyCount=s.remaining=2;
    auto& mark=s.enemies[1];mark.id=81;mark.hp=30;mark.radius=.5f;mark.pos=m.spawn+Vec2{0,4};
    s.focusOrder={mark.id,1,focusTicks};
    assert(!responders()); // no off-order ultimate at the boss
    s.focusOrder={};s.bots=6;
    s.players[3].castingUltimate=true;s.players[3].action=Action::Cast;
    assert(!responders()); // the second human has already committed
    s.players[3].castingUltimate=false;down(s.players[3]);
    assert(sample(s,m,1).interact && responders()==4); // the medic stays put

    // Verify both release frames and the host's actual link event. None
    // of the three ready bots receives a scripted ultimate button.
    Sim sim(m);
    sim.setBots(3);
    auto& live=sim.state;
    live.enemyCount=live.remaining=1;live.reinforcements=0;
    auto& heavy=live.enemies[0];
    heavy={};heavy.id=931;heavy.kind=EnemyKind::Elite;
    heavy.action=EnemyAction::Recover;heavy.duration=20;
    heavy.pos=m.spawn+Vec2{4,0};heavy.radius=1;heavy.hp=heavy.maxHp=5000;
    for(auto& q:live.players)q.ultimate=100;
    int opened=-1,answered=-1,links=0,spent=0;
    for(int frame=0;frame<linkWindowTicks+45;++frame) {
        Commands in{};
        in[0].ultimate=frame==0;
        sim.step(in);
        for(int j=0;j<live.eventCount;++j) {
            const auto& e=live.events[j];
            if(e.kind==EventKind::Ultimate && e.slot==0)opened=frame;
            if(e.kind==EventKind::Ultimate && e.slot>0){answered=frame;++spent;}
            if(e.kind==EventKind::Trigger && e.value==float(Reaction::Link) && e.slot>0)++links;
        }
    }
    assert(opened>=0 && answered>opened && answered-opened<=linkWindowTicks);
    assert(links==1 && spent==1 && !live.players[0].linkTicks);
}

// Only the human seats use the capture pilot. Every companion sees the
// same pre-step state. Measure real contacts, including charged releases,
// instead of treating a requested button as a hit.
struct Trial {
    int hits{},human{},revives{},assists{},charges{},ultimates{},links{};
    unsigned crewHits{},roles{};
    int close{},road{},bunched{},arrivals{};
    bool won{};
};

Trial district(unsigned seed,int humans,int bots,std::uint8_t route,Party divers=squad,PartyKits kits=0) {
    const auto m=generateMap(seed);
    Sim sim(m,divers[0],bool(kits&1));
    sim.setRoster(std::uint8_t((1u<<humans)-1),0,divers,kits);
    sim.setBots(bots);
    const auto& s=sim.state;
    assert(std::popcount(unsigned(s.bots))==bots);
    Trial result{};
    int progress=0,entered=0;
    unsigned catching=0;
    std::array<int,MaxPlayers> lastUltimate{-100,-100,-100,-100};
    for(int frame=0;frame<60*240;++frame) {
        Commands in{};
        for(int i=0;i<humans;++i)in[i]=autopilot(s,m,i,route);
        // The guest follows the same path but leaves the panel to the
        // host, so an assisted hold has to come from the companions.
        if(humans>1 && s.phase==RunPhase::Travel)in[1].interact=false;
        for(int i=0;i<MaxPlayers;++i)if(s.bots&(1u<<i)) {
            const auto& p=s.players[i];
            const auto bot=sample(s,m,i);
            if(s.phase==RunPhase::Choice && p.choosing)assert(bot.choice>=0);
            if(s.phase==RunPhase::Travel) {
                assert(!strikes(bot));
                const float gap=dist(p.pos,s.players[0].pos);
                ++result.road;
                result.close+=gap<8;
                result.bunched+=gap<1;
                if(bot.interact && interactionTarget(s,m,i)==Interaction::Terminal)++result.assists;
            }
            if(p.action==Action::Down)assert(quiet(bot));
        }
        const auto phase=s.phase;
        const int wave=s.wave;
        sim.step(in); // Only the host supplies bot inputs.
        if(phase==RunPhase::Travel && s.phase==RunPhase::Combat && !s.grid.raid) {
            entered=frame;catching=s.bots;
        }
        if(catching && frame-entered<4*60) {
            const auto& gate=m.rooms[s.room];
            for(int i=0;i<MaxPlayers;++i)if(catching&(1u<<i)) {
                const auto pos=s.players[i].pos;
                if(dist(pos,gate.center)<gate.radius || dist(pos,s.players[0].pos)<8.f) {
                    catching&=~(1u<<i);
                    ++result.arrivals;
                }
            }
        }
        if(phase!=s.phase || wave!=s.wave)progress=frame;
        assert(!(s.grid.taken&~route));
        for(int i=0;i<s.eventCount;++i) {
            const auto& e=s.events[i];
            if(e.kind==EventKind::Revive && e.slot<humans)++result.revives;
            if(e.kind==EventKind::Hit)progress=frame;
            if(e.slot<0 || e.slot>=MaxPlayers)continue;
            if(!(s.bots&(1u<<e.slot))) {
                if(e.kind==EventKind::Hit)++result.human;
                continue;
            }
            if(e.kind==EventKind::Hit) {
                ++result.hits;
                result.crewHits|=1u<<e.slot;
                result.roles|=1u<<unsigned(s.players[e.slot].diver);
            }
            assert(e.kind!=EventKind::Pickup);
            if(e.kind==EventKind::Trigger && e.value==float(Reaction::Link))++result.links;
            if(e.kind==EventKind::Ultimate) {
                ++result.ultimates;
                lastUltimate[e.slot]=frame;
            }
            // Skywire and Fault Line also emit maximum-strength cues.
            const int age=frame-lastUltimate[e.slot];
            if((e.kind==EventKind::Rail && e.value>=4 && age>0) ||
               (e.kind==EventKind::Quake && e.id==4 && age>12))++result.charges;
        }
        if(s.phase==RunPhase::Defeat || s.phase==RunPhase::Victory)break;
        if(frame-progress>60*(phase==RunPhase::Travel?42:26)) {
            std::fprintf(stderr,"Companion trial stalled on seed %u room %d wave %d phase %d tick %u\n",
                         seed,s.room,s.wave,int(s.phase),s.tick);
            assert(false);
        }
    }
    result.won=s.phase==RunPhase::Victory;
    std::printf("seed %u H%d B%d route %u phase %d tick %u sites %u human/crew hits %d/%d "
                "revives %d helper ticks %d close %d/%d bunched %d arrivals %d charged %d ults %d links %d\n",
                seed,humans,bots,unsigned(route),int(s.phase),s.tick,unsigned(s.grid.taken),
                result.human,result.hits,result.revives,result.assists,
                result.close,result.road,result.bunched,result.arrivals,result.charges,result.ultimates,result.links);
    assert(result.won || s.phase==RunPhase::Defeat);
    assert(result.human>0 && result.hits>0 && result.crewHits==s.bots);
    if(result.won) {
        assert(s.grid.taken==route && result.road>0);
        // A dashing Sable outruns a hammer. Check that companions get
        // back into the fight quickly when humans cross the gate first.
        assert(result.arrivals>=(RoomCount-2)*bots && result.bunched*3<result.road);
        for(int i=0;i<MaxPlayers;++i)if(s.bots&(1u<<i))assert(s.players[i].risk<0);
    }
    return result;
}

void districts() {
    const auto trio=district(24017,1,3,0b0110);
    const auto pair=district(24018,1,2,0,{Sable},1);
    const auto one=district(24019,1,1,0);
    const auto mixed=district(24020,2,2,0b0110,{Vesper,Sable});
    assert(trio.roles==((1u<<unsigned(Rook))|(1u<<unsigned(Sable))|(1u<<unsigned(Mote))) &&
           trio.charges>0 && trio.ultimates>0);
    assert(mixed.assists>0);
    assert(trio.won || pair.won || one.won || mixed.won);
}

void noUnattendedClear() {
    const auto m=generateMap(24017);
    for(int release:{0,180}) {
        Sim sim(m);
        sim.setBots(3);
        const auto& s=sim.state;
        int revives=0;
        for(int i=0;i<60*120 && s.phase==RunPhase::Combat;++i) {
            Commands in{};
            if(i<release)in[0]=autopilot(s,m,0);
            if(i>release+60)for(int slot=1;slot<MaxPlayers;++slot) {
                const auto bot=sample(s,m,slot);
                assert(!strikes(bot) && !bot.dash);
            }
            sim.step(in);
            for(int j=0;j<s.eventCount;++j)
                if(s.events[j].kind==EventKind::Revive && s.events[j].slot==0)++revives;
            if(!release)assert(s.kills==0);
        }
        assert(revives<=1 && s.phase==RunPhase::Defeat && !s.room);
    }
}

} // namespace

int main() {
    seatsAndCards();
    rescueFirst();
    permissionAtPanel();
    humanResources();
    formation();
    tactics();
    staffSupport();
    coverFire();
    mutationAndRelays();
    focusFire();
    raidObjectives();
    hostCall();
    teamBurst();
    districts();
    noUnattendedClear();
}
