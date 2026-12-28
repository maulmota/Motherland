// Real weapon traces, damage and roster changes through the public simulation.
// An empty floor keeps each effect separate from navigation and reinforcement.
#include "game.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
using namespace ml;
using Inputs=std::array<Input,MaxPlayers>;
bool near(float a,float b){return std::abs(a-b)<.003f;}
Map range() {
    Map m;
    m.seed=24017;
    m.spawn={30.5f,30.5f};
    m.tiles.fill(Tile::Asphalt);
    for(int i=0;i<RoomCount;++i)m.rooms[i]={m.spawn+Vec2{14.f*i,0},11.f};
    return m;
}
struct Arena {
    Map map=range();
    Sim sim;
    State& s=sim.state;
    Player& p=s.players[0];
    std::uint32_t sequence{1000};
    std::vector<Event> log;
    explicit Arena(Diver hero=Diver::Sable,bool alt=false):sim(map,hero,alt) {
        s.enemyCount=s.remaining=s.hazardCount=s.reinforcements=s.pickupCount=0;
        s.call={};
    }
    void partner(Diver hero) {
        sim.setRoster(3,0,{p.diver,hero});
        s.players[1].pos=map.spawn;
    }
    Enemy& add(Vec2 delta,float hp=1000.f,EnemyKind kind=EnemyKind::Elite) {
        assert(s.enemyCount<MaxEnemies);
        auto& e=s.enemies[s.enemyCount++];
        ++s.remaining;
        e={};
        e.id=++sequence;
        e.pos=map.spawn+delta;
        e.hp=e.maxHp=hp;
        e.kind=kind;
        e.radius=kind==EnemyKind::Elite?1.08f:.48f;
        e.duration=200.f;
        return e;
    }
    void line(int n=4,float z=0) {
        for(int i=0;i<n;++i)add({1.f+float(i%4),z},1.f,EnemyKind::Hound);
    }
    const Enemy& body(std::uint32_t id)const {
        const auto end=s.enemies.begin()+s.enemyCount;
        auto e=std::find_if(s.enemies.begin(),end,[&](const Enemy& enemy){return enemy.id==id;});
        assert(e!=end);
        return *e;
    }
    void step(const Inputs& in={}) {
        sim.step(in);
        assert(s.eventCount<=MaxEvents && s.enemyCount<=MaxEnemies && s.hazardCount<=MaxHazards);
        int live=0;
        for(int i=0;i<s.enemyCount;++i)live+=s.enemies[i].hp>0;
        assert(live==s.remaining);
        log.insert(log.end(),s.events.begin(),s.events.begin()+s.eventCount);
    }
    void run(int ticks){while(ticks-->0)step();}
    // Stop on release, before the next hop, pulse or tick of burn damage.
    void fire(int slot=0,bool power=true,Element element=Element::Fire,float aim=0) {
        Inputs in{};
        auto& input=in[slot];
        input.aim=aim;
        input.cast=power;
        input.attack=!power;
        input.element=std::int8_t(element);
        for(int tick=0;tick<70;++tick) {
            step(in);
            input.cast=input.attack=false;
            for(int i=0;i<s.eventCount;++i) {
                const auto& event=s.events[i];
                if(event.slot==slot && (event.kind==EventKind::Rail ||
                    event.kind==EventKind::Quake || event.kind==EventKind::Cast))return;
            }
        }
        assert(false && "expected an actual weapon release");
    }
    int count(Reaction r,int slot=-1)const {
        return int(std::count_if(log.begin(),log.end(),[&](const auto& e){
            return e.kind==EventKind::Trigger && e.value==float(r) && (slot<0 || e.slot==slot);
        }));
    }
    const Event& last(Reaction r)const {
        const auto it=std::find_if(log.rbegin(),log.rend(),[&](const auto& e){
            return e.kind==EventKind::Trigger && e.value==float(r);
        });
        assert(it!=log.rend());
        return *it;
    }
};

void tierBeats() {
    Arena road;
    road.s.phase=RunPhase::Travel;road.s.room=1;road.s.wave=0;
    road.p.reactor=1;
    road.line();
    const auto contact=road.add({4,2}).id;
    const auto secondary=road.add({4,4}).id;
    road.fire();
    assert(road.count(Reaction::SparkRun)==1 && road.body(contact).hp==960);
    road.run(4);
    assert(road.body(secondary).hp==968);

    float baseMeter=0;
    for(int tier=0;tier<=3;++tier) {
        Arena a;
        a.p.reactor=std::uint8_t(tier);
        a.p.kills=3; // Lifetime kills cannot advance a newly equipped reactor.
        a.line();
        const auto first=a.add({4,2}).id;
        const auto second=a.add({4,4}).id;
        const auto third=a.add({4,6},1000,EnemyKind::Hound).id;
        const auto fourth=a.add({4,8},1000,EnemyKind::Hound).id;
        a.fire();
        assert(a.p.kills==7 && a.s.kills==4);
        assert(a.count(Reaction::SparkRun)==int(tier>0));
        if(tier) {
            const auto& spark=a.last(Reaction::SparkRun);
            assert(spark.id==first && spark.to==a.body(first).pos);
            assert(spark.from==a.map.spawn+Vec2(4,0));
            assert(a.body(first).hp==960);
        }
        a.run(3);
        assert(a.body(second).hp==1000);
        a.step();
        if(tier) {
            assert(a.last(Reaction::SparkRun).id==second);
            assert(a.last(Reaction::SparkRun).from==a.body(first).pos);
            assert(a.body(second).hp==968);
        }
        a.run(4);
        assert(!a.count(Reaction::Fireburst));
        a.step();
        assert(a.count(Reaction::Fireburst)==int(tier>=2));
        if(tier>=2) {
            assert(a.last(Reaction::Fireburst).to==a.body(second).pos);
            assert(a.body(first).hp==932 && a.body(second).hp==940);
            assert(a.body(third).hp==972 && a.body(third).burning>2.5f);
            assert(a.body(fourth).hp==1000 && !a.body(fourth).burning);
        }
        a.run(5);
        assert(!a.count(Reaction::GravityRift));
        a.step();
        assert(a.count(Reaction::GravityRift)==int(tier==3));
        const auto centre=a.body(second).pos;
        assert(near(dist(a.body(third).pos,centre),tier==3?.8f:2.f));
        assert(near(dist(a.body(fourth).pos,centre),tier==3?1.6f:4.f));
        a.run(4);
        if(tier==3)assert(a.last(Reaction::SparkRun).id==third);
        a.run(4); // The first four corpses have compacted out by now.
        assert(a.s.enemyCount==4);
        if(tier==3)assert(a.last(Reaction::SparkRun).id==fourth);
        assert(a.count(Reaction::SparkRun)==(tier==3?4:tier?2:0));
        assert(a.body(third).hp==(tier==3?946:tier==2?972:1000));
        assert(a.body(fourth).hp==(tier==3?974:1000));
        assert(!a.s.hazardCount);
        if(!tier)baseMeter=a.p.ultimate;
        assert(near(a.p.ultimate,baseMeter));
    }
}

void coverAndWarnings() {
    Arena a;
    a.p.reactor=3;
    a.line();
    for(int z=16;z<50;++z)a.map.tiles[z*MapSize+36]=Tile::Block;
    const auto covered=a.add({6.5f,3},1000,EnemyKind::Hound).id;
    a.add({4,2});a.add({4,3});
    auto& windup=a.add({4,6},1000,EnemyKind::Hound);
    windup.action=EnemyAction::Windup;
    const auto locked=windup.pos;
    auto& strike=a.add({4,7},1000,EnemyKind::Hound);
    strike.action=EnemyAction::Strike;
    const auto planted=strike.pos;
    const auto brute=a.add({4,5},1000,EnemyKind::Brute).id;
    a.fire();a.run(15);
    assert(windup.pos==locked && strike.pos==planted);
    assert(a.body(brute).pos==a.map.spawn+Vec2(4,5));
    a.run(15);
    assert(a.body(covered).hp==1000 && !a.body(covered).burning);
    assert(a.body(covered).pos==a.map.spawn+Vec2(6.5f,3));
    for(const auto& e:a.log)if(e.kind==EventKind::Trigger)assert(a.map.clearSegment(e.from,e.to));

    Arena blind;
    blind.p.reactor=3;
    blind.line();
    for(int z=16;z<50;++z)blind.map.tiles[z*MapSize+36]=Tile::Block;
    blind.add({6.5f,2});
    blind.fire();blind.run(40);
    assert(!blind.count(Reaction::SparkRun) && !blind.count(Reaction::Fireburst) &&
           !blind.count(Reaction::GravityRift));

    // Two discharges from one volley. The first site is empty, but that
    // must not cost the second one half a second of dead time.
    Arena far;
    far.p.reactor=1;
    far.line();
    for(int i=0;i<4;++i)far.add({8.f+i,0},1);
    const auto exposed=far.add({12,2.5f}).id;
    far.fire();
    assert(far.p.kills==8 && !far.count(Reaction::SparkRun));
    far.step();
    assert(far.last(Reaction::SparkRun).id==exposed);

    Arena duo(Diver::Rook);
    duo.partner(Diver::Sable);
    duo.p.reactor=1;
    for(int z=16;z<50;++z)duo.map.tiles[z*MapSize+34]=Tile::Block;
    duo.add({2,0});
    const auto safe=duo.add({4.6f,0}).id;
    duo.fire();duo.fire(1,false);
    assert(duo.count(Reaction::Assist)==1 && duo.body(safe).hp==1000);
}

void noFeedback() {
    Arena a;
    a.p.reactor=3;
    a.line();
    for(float z:{2.f,3.f,3.3f,4.f,5.f,7.f,8.f})a.add({4,z},1.f);
    const auto survivor=a.add({4,10}).id;
    a.fire();
    const float meter=a.p.ultimate;
    a.run(110);
    assert(a.p.kills==11 && a.s.kills==11 && a.body(survivor).hp==1000);
    assert(a.count(Reaction::SparkRun)==4 && a.count(Reaction::Fireburst)==1 &&
           a.count(Reaction::GravityRift)==1 && near(a.p.ultimate,meter));
    int deaths=0;
    for(const auto& e:a.log)if(e.kind==EventKind::Kill){++deaths;assert(e.slot==0);}
    assert(deaths==11);

    Arena tied;
    tied.p.reactor=1;
    tied.line();
    const auto lower=tied.add({4,2}).id;
    tied.add({4,-2});
    std::swap(tied.s.enemies[4],tied.s.enemies[5]);
    tied.fire();
    assert(tied.last(Reaction::SparkRun).id==lower);

    Arena boss;
    boss.p.reactor=1;
    boss.line();
    const auto id=boss.add({4,2},1000,EnemyKind::Boss).id;
    boss.fire();boss.run(12);
    assert(boss.body(id).hp==976 && boss.count(Reaction::SparkRun)==1);
}

void independentSeats() {
    Arena a;
    a.partner(Diver::Sable);
    auto& q=a.s.players[1];
    q.pos=a.map.spawn+Vec2{0,18};
    a.p.reactor=q.reactor=1;
    a.line(3);a.line(3,18);
    a.add({4,3});a.add({4,21});
    a.fire(0);a.fire(1);a.run(40);
    assert(a.p.kills==3 && q.kills==3 && !a.count(Reaction::SparkRun));
    a.add({4,0},1);
    a.fire(0,false);
    assert(a.count(Reaction::SparkRun,0)==1 && !a.count(Reaction::SparkRun,1));
    a.add({4,18},1);
    a.fire(1,false);
    assert(a.count(Reaction::SparkRun,1)==1 && !a.count(Reaction::Assist));

    // Disconnect after the first bolt. Neither a ticket nor a new occupant
    // may spend the next hop, or an almost complete four-kill counter.
    for(bool resume:{false,true})for(int n:{3,4}) {
        Arena b;
        b.partner(Diver::Sable);
        b.s.players[1].reactor=3;
        b.line(n);
        b.add({4,2});b.add({4,4});
        b.fire(1);
        b.sim.setRoster(1);
        b.sim.setRoster(3,resume?2:0,{Diver::Sable,Diver::Sable});
        b.s.players[1].reactor=3;
        b.s.players[1].pos=b.map.spawn;
        b.run(36);
        b.add({4,0},1);
        b.fire(1,false);
        assert(b.count(Reaction::SparkRun)==int(n==4));
        assert(!b.count(Reaction::Fireburst) && !b.count(Reaction::GravityRift));
    }
}

void teamBursts() {
    // Identical slam and rail inputs for a cold party and either member
    // carrying a mutation or reactor. A single upgrade suffices.
    float energy[2]{}, cooldown[2]{};
    for(int mode=0;mode<4;++mode) {
        Arena a(Diver::Rook);
        a.partner(Diver::Sable);
        auto& q=a.s.players[1];
        if(mode==1)a.p.mutation=Mutation::Scrap;
        if(mode==2)a.p.reactor=1;
        if(mode==3)q.mutation=Mutation::Ricochet;
        a.p.energy=60;q.energy=20;q.castCd=3;
        const auto id=a.add({2,0}).id;
        const auto side=a.add({2,2}).id;
        a.fire();a.fire(1,false);
        assert(a.count(Reaction::Assist)==int(mode>0));
        assert(a.body(id).hp==1000-90-28-(mode?88:0));
        assert(a.body(side).hp==1000-90-(mode?28:0));
        if(mode) {
            const auto& cue=a.last(Reaction::Assist);
            assert(cue.slot==1 && cue.id==id && cue.from==a.p.pos && cue.to==a.body(id).pos);
        }
        for(int i=0;i<2;++i) {
            const auto& p=a.s.players[i];
            if(!mode){energy[i]=p.energy;cooldown[i]=p.castCd;}
            assert(near(p.energy,energy[i]+(mode?12.f:0.f)));
            assert(near(p.castCd,cooldown[i]-(mode?.6f:0.f)));
        }
    }

    // An Arc setup widens Rook's return slam. Only the three closest
    // neighbours take splash, even with many bodies in the original quake.
    Arena a;
    a.partner(Diver::Rook);
    a.p.reactor=1;
    const auto target=a.add({2,0}).id;
    a.fire(0,false,Element::Arc);
    for(float z:{1.5f,2.f,3.4f,3.5f})a.add({2,z});
    a.fire(1);
    assert(a.count(Reaction::Assist,1)==1 && a.last(Reaction::Assist).id==target);
    assert(a.body(target).hp==1000-28-90-56);
    for(int n=1;n<=4;++n)assert(a.s.enemies[n].hp==1000-90-(n<=3?44:0));

    // A lethal finisher still pays the team and can finish a neighbour.
    Arena lethal(Diver::Rook);
    lethal.partner(Diver::Sable);
    lethal.p.reactor=1;
    const auto prey=lethal.add({2,0},100).id;
    lethal.add({2,2},110);
    lethal.fire();lethal.fire(1,false);
    assert(lethal.count(Reaction::Assist)==1 && lethal.last(Reaction::Assist).id==prey);
    assert(lethal.s.players[1].kills==2 && !lethal.s.remaining);
}

void twoTeams() {
    // Disjoint pairs can cash out in the same frame. A global lock or
    // global primer would drop one team's reward.
    Arena a(Diver::Rook);
    a.sim.setRoster(15,0,{Diver::Rook,Diver::Sable,Diver::Vesper,Diver::Sable});
    a.s.players[1].pos=a.map.spawn;
    a.s.players[2].pos=a.s.players[3].pos=a.map.spawn+Vec2{0,18};
    a.p.reactor=1;
    a.s.players[2].mutation=Mutation::Guillotine;
    const auto lower=a.add({2,0}).id;
    const auto upper=a.add({2,18}).id;
    a.fire(0);a.fire(2);
    Inputs shots{};
    for(int slot:{1,3}) {
        shots[slot].attack=true;
        shots[slot].element=std::int8_t(Element::Fire);
    }
    a.step(shots);
    for(int t=0;t<10 && !a.count(Reaction::Assist);++t)a.step();
    assert(a.count(Reaction::Assist,1)==1 && a.count(Reaction::Assist,3)==1);
    assert(a.body(lower).hp==1000-90-28-88);
    assert(a.body(upper).hp==1000-55-28-56);
}

void companionCombo() {
    // The actual companion aims and shoots. It can set up an Assist,
    // but cannot consume a human mark or spend their cooldown.
    for(bool botFinishes:{false,true}) {
        Arena a(Diver::Rook);
        a.sim.setBots(1);
        int bot=0;
        while(bot<MaxPlayers && !(a.s.bots&(1u<<bot)))++bot;
        assert(bot>0 && bot<MaxPlayers);
        auto& q=a.s.players[bot];
        assert(q.diver==Diver::Sable);
        a.p.reactor=1;
        const auto target=a.add({2,0},5000).id;
        const auto nest=a.map.spawn+Vec2{-3,1};
        if(botFinishes) {
            q.pos=a.map.spawn+Vec2{-20,0};
            a.fire();
            q.pos=nest;
            for(int t=0;t<40 && !a.count(Reaction::Assist);++t)a.step();
        } else {
            q.pos=nest;
            Inputs walking{};
            walking[0].move={0,.1f};
            for(int t=0;t<40 && a.body(target).hp==5000;++t)a.step(walking);
            assert(a.body(target).hp<5000);
            a.fire();
        }
        if(botFinishes)assert(!a.count(Reaction::Assist));
        else {
            assert(a.count(Reaction::Assist,0)==1);
            assert(a.last(Reaction::Assist).id==target);
        }
    }
}

void primerLifetime() {
    Arena a(Diver::Rook);
    a.partner(Diver::Sable);
    a.p.reactor=1;
    a.add({2,0},5000);
    for(int pass=0;pass<3;++pass) {
        a.p.castCd=0;a.p.energy=100;
        a.fire();a.fire(1,false);
        assert(a.count(Reaction::Assist)==(pass<2?1:2));
        a.run(25);
    }

    // The inclusive 90-tick deadline also works across uint32 tick wrap.
    for(int age:{90,91}) {
        Arena b;
        b.partner(Diver::Rook);
        b.p.reactor=1;
        b.s.tick=0xfffffff0u;
        b.add({2,0});
        b.fire(0,false);
        const auto start=b.s.tick;
        const int windup=int(std::ceil(diverCastPhase(Diver::Rook)*diverCastTime(Diver::Rook)/TickDt));
        b.run(age-windup);
        b.fire(1);
        assert(b.s.tick-start==unsigned(age));
        assert(b.count(Reaction::Assist)==int(age==90));
    }
    for(bool rejoin:{false,true}) {
        Arena b;
        b.partner(Diver::Rook);
        b.p.reactor=1;
        b.add({2,0});
        b.fire(1);
        if(rejoin) {
            b.sim.setRoster(1);
            b.sim.setRoster(3,2,{Diver::Sable,Diver::Rook});
        } else b.run(91); // Lingering fire cannot renew a direct primer.
        b.fire(0,false);
        assert(!b.count(Reaction::Assist));
    }

    // A dead body fades out between setup and finish. The marked ID moves
    // to index zero. Reusing the same index for another body never pays.
    for(bool replacement:{false,true}) {
        Arena b;
        b.partner(Diver::Rook);
        b.p.reactor=1;
        b.line(1);
        const auto id=b.add({2,0}).id;
        b.fire();
        b.run(24);
        assert(b.s.enemyCount==1 && b.s.enemies[0].id==id);
        if(replacement)b.s.enemies[0].id=++b.sequence;
        b.fire(1);
        assert(b.count(Reaction::Assist)==int(!replacement));
    }
    Arena twins;
    twins.partner(Diver::Sable);
    twins.p.reactor=1;
    twins.add({3,0});
    twins.fire(0,false);twins.fire(1,false);
    assert(!twins.count(Reaction::Assist));
}

void primerPressure() {
    // Fill every mark slot, then introduce another enemy after the original
    // casualties fade. The lone survivor must keep its early setup.
    Arena a(Diver::Rook);
    a.partner(Diver::Sable);
    a.p.mutation=Mutation::Scrap;
    const auto oldest=a.add({2,0},5000).id;
    a.line(MaxEnemies-1);
    a.fire();a.run(24);
    assert(a.s.enemyCount==1 && a.body(oldest).hp>0);
    a.add({0,7});
    a.fire(1,false,Element::Fire,1.57079633f);
    assert(!a.count(Reaction::Assist));
    a.run(18);a.fire(1,false);
    assert(a.count(Reaction::Assist)==1 && a.last(Reaction::Assist).id==oldest);

    // A third diver's equipment cannot buy an unrelated duo an assist.
    Arena b(Diver::Rook);
    b.sim.setRoster(7,0,{Diver::Rook,Diver::Sable,Diver::Vesper});
    b.s.players[1].pos=b.map.spawn;
    b.s.players[2].reactor=1;
    b.add({2,0});
    b.fire();b.fire(1,false);
    assert(!b.count(Reaction::Assist));
}

void crowdLimits() {
    Arena a;
    a.p.reactor=3;
    a.line(40);
    for(int i=0;i<76;++i)a.add({4,2.f+float(i)*.03f},1200.f,EnemyKind::Hound);
    a.fire();
    const auto start=a.s.tick;
    a.run(9);
    int lit=0;
    for(int i=0;i<a.s.enemyCount;++i)lit+=a.s.enemies[i].hp>0 && a.s.enemies[i].burning>0;
    assert(lit==3);
    a.run(6);
    int pulled=0;
    for(int n=0;n<76;++n) {
        const auto& e=a.s.enemies[40+n];
        pulled+=!near(e.pos.z,a.map.spawn.z+2.f+float(n)*.03f);
    }
    assert(pulled==6); // Bodies already in the core leave all six pulls available.
    a.run(14);
    assert(a.s.tick-start==29 && a.count(Reaction::SparkRun)==4);
    // Bank a three-kill setup, never an extra volley from a stale
    // position during recovery, even after a 40-body attack.
    a.run(121);
    assert(a.p.kills==40 && a.count(Reaction::SparkRun)==4 &&
           a.count(Reaction::Fireburst)==1 && a.count(Reaction::GravityRift)==1);
}

void crowdedRelease(int bodies) {
    Arena a(Diver::Sable,true);
    Party team{};team.fill(Diver::Sable);
    a.sim.setRoster(15,0,team,15);
    a.s.waveTotal=a.s.wave;
    for(int i=0;i<bodies;++i)a.add({i<bodies-8?6.f:10.8f,.02f*(i%3)},1,EnemyKind::Hound);
    Inputs in{};
    for(int slot=0;slot<MaxPlayers;++slot) {
        auto& p=a.s.players[slot];
        p.pos=a.map.spawn;
        p.ultimate=100;
        p.reactor=3;
        p.boons=1u<<unsigned(Boon::Detonator);
        in[slot].ultimate=true;
    }
    a.step(in);a.run(100);
    int kills=0,clears=0;
    std::array<int,MaxPlayers> casts{},rails{};
    std::array<bool,MaxEnemies> dead{};
    for(const auto& e:a.log) {
        if(e.kind==EventKind::Kill) {
            assert(e.id>1000 && e.id<=1000u+unsigned(bodies) && !dead[e.id-1001]);
            dead[e.id-1001]=true;
            ++kills;
        }
        if(e.kind==EventKind::Clear)++clears;
        if(e.kind==EventKind::Ultimate)++casts[e.slot];
        if(e.kind==EventKind::Rail)++rails[e.slot];
    }
    assert(kills==bodies && a.s.kills==bodies && clears==1 && a.s.phase==RunPhase::Choice);
    assert(a.count(Reaction::SparkRun)>0);
    for(int i=0;i<MaxPlayers;++i)assert(casts[i]==1 && rails[i]==12);
}
}
int main() {
    tierBeats();coverAndWarnings();noFeedback();independentSeats();
    teamBursts();twoTeams();companionCombo();primerLifetime();primerPressure();
    crowdLimits();crowdedRelease(116);crowdedRelease(MaxEnemies);
    std::puts("Cascade timing, co-op, cover, rejoin, proc limits and crowded releases passed.");
}
