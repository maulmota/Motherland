#include "game.hpp"
#include "locomotion.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numbers>
#include <vector>

namespace {
using namespace ml;
constexpr float pi = std::numbers::pi_v<float>;
constexpr auto divers = std::array{Diver::Vesper,Diver::Rook,Diver::Sable};
constexpr auto bit(Boon b) { return 1u<<unsigned(b); }
using Commands = std::array<Input,MaxPlayers>;

[[noreturn]] void fail(const char* expression, int line) {
    std::cerr << "skill_tests.cpp(" << line << "): " << expression << '\n';
    std::exit(1);
}
#define CHECK(test) do { if (!(test)) fail(#test,__LINE__); } while(false)
bool near(float a, float b) { return std::abs(a-b)<.001f; }
bool near(Vec2 a, Vec2 b) { return dist(a,b)<.001f; }

// Each selection is absolute. Only the constructor takes swaps relative to
// the weapon, so expected damage and event IDs need no simulation helpers.
struct Selection {
    bool weapon, mobility, ultimate;
    constexpr std::uint8_t tune() const {
        return std::uint8_t((mobility!=weapon ? 1 : 0) | (ultimate!=weapon ? 2 : 0));
    }
    void check(const Player& p,Diver d) const {
        CHECK(p.active && p.diver==d && p.alternate==weapon && p.tune==tune());
        CHECK(p.altMobility()==mobility && p.altUltimate()==ultimate);
    }
};
constexpr std::array<Selection,8> builds{{
    {false,false,false},{false,false,true},{false,true,false},{false,true,true},
    {true,false,false},{true,false,true},{true,true,false},{true,true,true}
}};

Map range() {
    Map m;
    m.seed = 24017;
    m.tiles.fill(Tile::Asphalt);
    m.spawn = {30.5f,30.5f};
    for (int i=0; i<RoomCount; ++i) m.rooms[i] = {m.spawn+Vec2{16.f*float(i),0},10};
    return m;
}

// Observe only public host state. Idle elites stay put between hits, while
// their smaller test radii let a dash, shove or vortex move them normally.
struct Trial {
    Map map = range();
    Sim sim;
    State& s = sim.state;
    Player& p = s.players[0];
    std::vector<Event> events;

    explicit Trial(Diver d, bool alt=false) : Trial(d,Selection{alt,alt,alt}) {}
    Trial(Diver d, Selection kit) : sim(map,d,kit.weapon,1,0,kit.tune()) {
        kit.check(p,d);
        CHECK(!p.castingUltimate);
        s.enemyCount = s.remaining = s.pickupCount = s.hazardCount = s.reinforcements = 0;
    }
    Enemy& add(Vec2 offset, float hp=1000.f, float radius=.5f) {
        CHECK(s.enemyCount<MaxEnemies);
        Enemy& e = s.enemies[s.enemyCount++];
        ++s.remaining;
        e = {};
        e.id = 1000u+unsigned(s.enemyCount);
        e.kind = EnemyKind::Elite;
        e.hp = e.maxHp = hp;
        e.radius = radius;
        e.duration = 300.f;
        e.pos = map.spawn+offset;
        return e;
    }
    void wall(int x=32) {
        for (int z=0; z<MapSize; ++z) map.tiles[z*MapSize+x] = Tile::Ruin;
    }
    void advance(const Commands& commands) {
        sim.step(commands);
        CHECK(s.eventCount>=0 && s.eventCount<=MaxEvents && s.hazardCount<=MaxHazards);
        events.insert(events.end(),s.events.begin(),s.events.begin()+s.eventCount);
    }
    void tick(Input input={}) { advance(Commands{input}); }
    void run(int frames, Input input={}) { for (int i=0; i<frames; ++i) tick(input); }
    int count(EventKind k) const {
        return int(std::count_if(events.begin(),events.end(),[&](const Event& e){return e.kind==k;}));
    }
    Event last(EventKind k) const {
        for (auto i=events.rbegin(); i!=events.rend(); ++i) if (i->kind==k) return *i;
        fail("missing skill event",__LINE__);
    }
    Event release(float aim=0, float follow=0, std::int8_t element=0) {
        p.ultimate = 100;
        tick({.aim=aim,.element=element,.ultimate=true});
        CHECK(p.action==Action::Cast && p.castingUltimate && p.ultimate==0 && near(p.duration,diverCastTime(p.diver)));
        const float contact = diverCastPhase(p.diver);
        for (int i=0; i<60 && p.phase<contact; ++i) {
            CHECK(p.castingUltimate && !count(EventKind::Ultimate));
            tick({.aim=follow});
        }
        CHECK(p.action==Action::Cast && p.phase>=contact && p.phase-contact<TickDt/p.duration);
        CHECK(!p.castingUltimate && count(EventKind::Ultimate)==1 && p.ultimate==0);
        const Event e = last(EventKind::Ultimate);
        CHECK(e.from==p.pos && e.slot==0 && e.element==Element(element) && e.value>0);
        CHECK(e.id==2u*unsigned(p.diver)+unsigned(p.altUltimate()));
        // The mixer consumes the companion cue with the release, while
        // later quakes remain separate contacts out in the lane.
        CHECK(s.eventCount>=2 && s.events[0].kind==EventKind::Ultimate);
        const auto companion = p.diver==Diver::Sable ? EventKind::Rail :
            p.diver==Diver::Rook && !p.altUltimate() ? EventKind::Quake : EventKind::Blast;
        CHECK(s.events[1].kind==companion && s.events[1].slot==e.slot);
        return e;
    }
};

void primaries() {
    for (Selection kit : builds) {
        const bool alt = kit.weapon;
        Trial v(Diver::Vesper,kit);
        v.p.hp = 40;
        v.p.energy = 0;
        v.add({2.5f,0});
        v.tick({.attack=true});
        v.run(23);
        CHECK(near(v.last(EventKind::Hit).value,alt ? 23.2f : 29.f));
        CHECK(near(v.p.hp,alt ? 42.f : 40.f) && near(v.p.energy,6.6f));
        CHECK(v.p.ultimate>0 && v.p.charge==0 && v.s.enemies[0].corrupted==0);

        Trial rook(Diver::Rook,kit);
        Enemy& heavy = rook.add({2,0});
        rook.run(40,{.attack=true});
        CHECK(near(rook.last(EventKind::Hit).value,alt ? 46.4f : 58.f));
        CHECK(rook.p.charge==1 && (heavy.burning>0)==alt);
        rook.tick({.attack=true});
        rook.run(24);
        CHECK(near(rook.last(EventKind::Hit).value,alt ? 69.6f : 87.f));
        CHECK(rook.p.charge==2 && rook.count(EventKind::Quake)==1);
        CHECK((heavy.burning>2.f)==alt);
    }

    Trial weave(Diver::Vesper,true);
    weave.p.boons = bit(Boon::Aftershock);
    weave.p.hp = 50;
    weave.add({3,0});
    weave.add({3,.5f});
    weave.run(24,{.attack=true,.element=0});
    CHECK(near(weave.p.hp,52.f)); // one Leech edge payment per cut
    weave.run(26,{.attack=true,.element=1});
    weave.run(34,{.attack=true,.element=2});
    CHECK(weave.count(EventKind::Blast)==4 && weave.p.hp>56.f);

    Trial leech(Diver::Vesper,true);
    leech.p.risk = 2;
    leech.p.hp = 50;
    leech.add({3.5f,0},1); // leave any dropped medpack outside pickup range
    leech.run(15,{.attack=true});
    CHECK(near(leech.p.hp,50.5f)); // Drought halves the one life left to steal.
    CHECK(near(leech.p.ultimate,1.75f+.068f));
}

void scatter() {
    for (Selection kit : builds) {
        const bool alt = kit.weapon;
        Trial t(Diver::Sable,kit);
        const float angle = pi/9.f;
        Enemy& close = t.add(dir(angle)*2.5f);
        t.tick({.aim=pi,.attack=true});
        t.run(3);
        CHECK(t.count(EventKind::Rail)==(alt ? 3 : 1));
        CHECK(near(close.hp,alt ? 955.f : 1000.f) && t.p.charge==int(alt));
        const Event rail = t.last(EventKind::Rail);
        CHECK(near(yaw(rail.to-rail.from),alt ? angle : 0.f));
        CHECK(t.count(EventKind::Hit)==int(alt));

        Trial far(Diver::Sable,kit);
        Enemy& back = far.add({7.5f,0});
        far.run(4,{.attack=true});
        CHECK(near(back.hp,alt ? 1000.f : 972.f));
        if (alt) CHECK(near(dist(far.map.spawn,far.last(EventKind::Rail).to),6.5f));
    }
    Trial line(Diver::Sable,true);
    line.p.boons = bit(Boon::Aftershock);
    line.add({2,0});
    Enemy& rear = line.add({6.25f,0});
    line.run(36,{.attack=true,.element=1});
    CHECK(line.p.charge==2 && rear.hp==1000 && line.count(EventKind::Rail)==6);
    line.run(9,{.attack=true});
    // The rear target is beyond the shockwave. Only the centre pellet
    // pierces it, even though the two outer pellets hit the front body.
    CHECK(line.p.charge==3 && near(rear.hp,974) && line.count(EventKind::Rail)==9);
    CHECK(line.count(EventKind::Blast)==1 && line.last(EventKind::Rail).value==1);

    Trial screened(Diver::Sable,true);
    screened.add({2,0},1);
    Enemy& next = screened.add({4,0});
    screened.run(4,{.attack=true,.element=1});
    CHECK(screened.s.kills==1 && next.hp==1000 && screened.p.charge==1);

    Trial boosted(Diver::Sable,true);
    boosted.p.bonusRanks[unsigned(Boon::Longwave)] = 3;
    boosted.p.reach += .95f;
    boosted.p.boons = bit(Boon::Longwave)|bit(Boon::Teeth);
    boosted.add({7.5f,0});
    boosted.run(4,{.attack=true});
    CHECK(near(boosted.last(EventKind::Hit).value,15.f*1.09f));

    Trial wrapped(Diver::Sable,true);
    const Vec2 target = dir(-pi+.15f);
    wrapped.add(target*2.5f);
    wrapped.run(4,{.aim=pi-.16f,.attack=true});
    const Event centre = wrapped.last(EventKind::Rail);
    CHECK(near(normalized(centre.to-centre.from),target));
    Trial hidden(Diver::Sable,true);
    hidden.wall();
    hidden.add({3,1});
    hidden.run(4,{.attack=true});
    CHECK(near(hidden.last(EventKind::Rail).to.z,hidden.map.spawn.z));
    CHECK(!hidden.count(EventKind::Hit));

    Trial counter(Diver::Sable,true);
    counter.p.boons = bit(Boon::Counterpulse)|bit(Boon::Teeth);
    counter.add({7.2f,0});
    counter.tick({.dash=true});
    counter.run(9);
    counter.run(4,{.attack=true});
    CHECK(near(counter.last(EventKind::Hit).value,45.f*1.09f*1.25f));
    counter.run(18,{.attack=true});
    CHECK(near(counter.last(EventKind::Hit).value,45.f*1.09f));
}

void motion() {
    for (auto d : divers) for (Selection kit : builds) {
        Trial t(d,kit);
        t.add({20,20});
        t.p.yaw = pi/2;
        t.tick({.move={1,0},.aim=pi/2});
        CHECK(near(t.p.yaw,d==Diver::Sable ? pi/2 : locomotion::face(pi/2,0)));
        CHECK(near(t.p.vel.x,diverWalk(d)*locomotion::steer({},{1,0}).x));
        t.run(4,{.move={1,0}});
        const Vec2 start = t.p.pos;
        t.p.risk = 1;
        t.p.boons = bit(Boon::Slipstream);
        t.tick({.move={0,2},.aim=pi,.dash=true});
        CHECK(near(t.p.yaw,pi/2) && near(t.p.duration,diverDashTime(d)));
        CHECK(near(t.p.dashCd,diverDashCd(d)*1.35f*.88f));
        for (int i=0; i<20 && t.p.action==Action::Dash; ++i) t.tick({.move={-1,0}});
        CHECK(t.p.action==Action::Idle && near(t.p.pos,start+Vec2{0,diverDashDistance(d)}));
        const Vec2 stop = t.p.pos;
        t.tick();
        CHECK(near(t.p.pos,stop));
        t.tick({.aim=pi,.attack=true});
        CHECK(near(t.p.yaw,pi));
    }
    Trial invalid(Diver::Vesper);
    invalid.add({20,20});
    const float nan = std::numeric_limits<float>::quiet_NaN();
    invalid.tick({.move={nan,1},.aim=nan});
    CHECK(invalid.p.pos==invalid.map.spawn && std::isfinite(invalid.p.yaw));
    for (Selection kit : builds) for (bool ghost : {false,true}) {
        const bool alt = kit.mobility;
        Trial t(Diver::Vesper,kit);
        t.p.boons = ghost ? bit(Boon::GhostBlade) : 0;
        Enemy& e = t.add({2,0});
        t.tick({.dash=true});
        t.run(12);
        CHECK(near(e.hp,1000-(alt ? 26.f : 0.f)-(ghost ? 14.f : 0.f)));
        CHECK(t.count(EventKind::Hit)==int(alt || ghost));
    }
    for (Selection kit : builds) {
        Trial cinder(Diver::Rook,kit);
        Enemy& edge = cinder.add({0,1.4f});
        cinder.tick({.dash=true});
        cinder.run(27);
        CHECK(cinder.s.hazardCount==(kit.mobility ? 2 : 0));
        CHECK((edge.burning>0)==kit.mobility && near(edge.hp,kit.mobility ? 994.f : 1000.f));
        if (kit.mobility) {
            CHECK(dist(cinder.s.hazards[0].pos,cinder.s.hazards[1].pos)>2);
            for (int i=0; i<2; ++i)
                CHECK(cinder.s.hazards[i].kind==HazardKind::Fire && !cinder.s.hazards[i].hostile);
        }

        Trial wire(Diver::Sable,kit);
        Enemy& trapped = wire.add({0,1.4f});
        wire.tick({.dash=true,.element=1});
        CHECK(wire.s.hazardCount==int(kit.mobility));
        if (kit.mobility) {
            const auto& pool = wire.s.hazards[0];
            CHECK(pool.kind==HazardKind::Pool && !pool.hostile);
            CHECK(pool.pos==wire.map.spawn && pool.element==Element::Arc);
        }
        wire.run(101);
        CHECK(near(trapped.hp,kit.mobility ? 958.f : 1000.f) && trapped.burning==0 && trapped.corrupted==0);
        CHECK(wire.count(EventKind::Chain)==(kit.mobility ? 6 : 0) && wire.p.charge==0 && wire.s.hazardCount==0);
    }

    Trial full(Diver::Sable,true);
    full.add({20,20});
    full.s.hazardCount = MaxHazards;
    for (Hazard& h : full.s.hazards) {
        h.kind = HazardKind::Fire;
        h.pos = {70,70};
        h.duration = 5;
        h.radius = 1;
    }
    full.tick({.dash=true});
    CHECK(full.s.hazardCount==MaxHazards && full.p.action==Action::Dash);
    CHECK(full.s.hazards.back().kind==HazardKind::Fire && !full.count(EventKind::Blast));
}

void powerAndMeter() {
    for (auto d : divers) for (Selection kit : builds) {
        const auto cells = std::uint8_t(d==Diver::Vesper ? 0 : 3);
        Trial power(d,kit);
        power.add({3,0});
        power.p.boons = bit(Boon::HeatSink)|bit(Boon::HighVoltage);
        power.p.charge = cells;
        power.tick({.cast=true});
        CHECK(near(power.p.energy,60) && near(power.p.castCd,.9f*diverCastCd(d)));
        CHECK(power.p.charge==cells && power.p.action==Action::Cast);
        CHECK(!power.p.castingUltimate);
        for (int n=0; n<23; ++n) {
            power.tick();
            CHECK(!power.p.castingUltimate);
        }
        const float base = d==Diver::Vesper ? 69.f : d==Diver::Rook ? 183.f : 153.f;
        CHECK(near(power.last(EventKind::Hit).value,base*1.14f));
        CHECK(power.p.ultimate>0 && power.p.charge==0 && power.count(EventKind::Ultimate)==0);
        // The original charged power remains available with every weapon.
        if (d==Diver::Vesper) {
            CHECK(power.count(EventKind::Cast)==1 && near(power.last(EventKind::Cast).value,5.2f));
            CHECK(power.count(EventKind::Chain)==1 && near(power.last(EventKind::Blast).to,power.map.spawn+Vec2{3,0}));
        } else if (d==Diver::Rook) {
            const auto quake = power.last(EventKind::Quake);
            CHECK(power.count(EventKind::Quake)==1 && quake.id==4 && near(quake.value,5.5f));
            CHECK(near(quake.to-quake.from,{2.05f,0}));
        } else {
            const auto lance = power.last(EventKind::Rail);
            CHECK(power.count(EventKind::Rail)==1 && near(lance.value,5));
            CHECK(near(lance.to-lance.from,{12.5f,0}));
        }

        Trial full(d,kit);
        full.p.energy = 0;
        full.p.charge = cells;
        full.p.castCd = 3;
        full.add({2,0});
        CHECK(full.release(0,0,2).id==2u*unsigned(d)+unsigned(kit.ultimate));
        CHECK(near(full.p.energy,4*TickDt*float(full.s.tick)));
        CHECK(near(full.p.castCd,3-TickDt*float(full.s.tick)) && full.p.charge==cells);
        CHECK(full.count(EventKind::Cast)==0);

        Trial held(d,kit);
        held.add({25,25});
        held.p.ultimate = 99.99f;
        held.tick({.ultimate=true});
        held.p.ultimate = 100;
        held.run(35,{.ultimate=true});
        CHECK(held.p.action==Action::Idle && held.p.ultimate==100);
        held.tick();
        held.run(25,{.ultimate=true});
        CHECK(held.count(EventKind::Ultimate)==1 && held.p.ultimate==0);
        held.p.ultimate = 100;
        held.run(70,{.ultimate=true});
        CHECK(held.count(EventKind::Ultimate)==1 && held.p.ultimate==100);
        held.tick();
        held.run(25,{.ultimate=true});
        CHECK(held.count(EventKind::Ultimate)==2);
    }
}

void rankedSkills() {
    // Check cumulative values through real attacks, independently of the
    // curves used by the HUD. A fifth Sawtooth never grants five bonuses.
    constexpr float teeth[]{1.09f,1.16f,1.21f,1.25f,1.28f};
    constexpr float counter[]{1.25f,1.40f,1.50f};
    constexpr float movement[]{1.08f,1.13f,1.16f};
    constexpr float speed[]{1.06f,1.10f,1.12f};
    constexpr float dash[]{.88f,.79f,.72f};
    constexpr float ghost[]{14.f,23.f,30.f};
    constexpr float power[]{1.14f,1.25f,1.33f,1.39f};
    constexpr float cooldown[]{.90f,.82f,.76f};
    for (int i=0; i<5; ++i) {
        const int n=std::min(i,2);
        Trial t(Diver::Sable);
        t.p.boons=bit(Boon::Teeth)|bit(Boon::Counterpulse)|bit(Boon::Adrenaline)
                |bit(Boon::Slipstream)|bit(Boon::GhostBlade);
        t.p.bonusRanks[unsigned(Boon::Teeth)]=std::uint8_t(i);
        for (auto b : {Boon::Counterpulse,Boon::Adrenaline,Boon::Slipstream,Boon::GhostBlade})
            t.p.bonusRanks[unsigned(b)]=std::uint8_t(n);
        t.add({2,0}); t.add({9,0});
        t.tick({.move={1,0}});
        CHECK(near(t.p.vel.x,diverWalk(t.p.diver)*movement[n]*locomotion::steer({},{1,0}).x));
        t.tick({.dash=true});
        CHECK(near(t.p.dashCd,diverDashCd(t.p.diver)*dash[n]));
        t.run(9);
        CHECK(near(t.s.enemies[0].hp,1000.f-ghost[n]));
        t.tick({.attack=true});
        CHECK(near(t.p.duration,diverAttackTime(t.p.diver,0)/speed[n]));
        t.run(4);
        CHECK(near(t.last(EventKind::Hit).value,28.f*teeth[i]*counter[n]));
    }
    for (int i=0; i<4; ++i) for (auto d : divers) {
        Trial t(d);
        t.add({3,0});
        t.p.boons=bit(Boon::HighVoltage)|bit(Boon::HeatSink);
        t.p.bonusRanks[unsigned(Boon::HighVoltage)]=std::uint8_t(i);
        t.p.bonusRanks[unsigned(Boon::HeatSink)]=std::uint8_t(std::min(i,2));
        t.tick({.cast=true});
        CHECK(near(t.p.castCd,diverCastCd(d)*cooldown[std::min(i,2)]));
        t.run(23);
        const float base=d==Diver::Vesper ? 69.f : d==Diver::Rook ? 90.f : 78.f;
        CHECK(near(t.last(EventKind::Hit).value,base*power[i]));
    }
}

void priority() {
    for (auto d : divers) for (bool dodge : {false,true}) {
        Trial t(d);
        t.add({2,0});
        t.p.ultimate = 100;
        t.tick({.attack=!dodge,.dash=dodge,.ultimate=true});
        CHECK(t.p.action==(dodge ? Action::Dash : Action::Attack) && t.p.ultimate==100 && !t.p.castingUltimate);
        for (int n=0; n<30 && t.p.action!=Action::Cast; ++n) t.tick();
        CHECK(t.p.action==Action::Cast && t.p.ultimate==0 && t.p.castingUltimate);
        if (!dodge) CHECK(t.count(EventKind::Hit)==1);
        t.run(26);
        CHECK(t.count(EventKind::Ultimate)==1 && !t.p.castingUltimate);
    }
    Trial held(Diver::Rook);
    held.add({2,0});
    held.p.ultimate = 100;
    held.run(15,{.attack=true});
    held.tick({.attack=true,.ultimate=true});
    held.run(37,{.attack=true});
    CHECK(held.count(EventKind::Swing)==1 && held.count(EventKind::Ultimate)==1);

    // A regular power can take over once the ultimate releases. The two
    // delayed quakes must neither steal pressure nor refund the meter.
    Trial cancel(Diver::Rook);
    cancel.add({2,0});
    cancel.p.charge = 3;
    cancel.release();
    cancel.tick({.cast=true});
    cancel.run(14);
    CHECK(cancel.p.castCd>0 && cancel.p.charge==3 && cancel.p.ultimate==0);
    cancel.run(15);
    CHECK(cancel.p.charge==0 && cancel.p.ultimate>0 && cancel.count(EventKind::Ultimate)==1);
    CHECK(cancel.count(EventKind::Quake)==4 && near(cancel.last(EventKind::Quake).value,5.5f));
}

void interruptions() {
    for (auto d : divers) for (Selection kit : builds) {
        // Start the windup inside a real slam tell. A knockout before the
        // contact frame must remove the sight without firing the ability.
        Trial down(d,kit);
        Enemy& brute = down.add({1.6f,0},500,.83f);
        brute.kind = EnemyKind::Brute;
        brute.action = EnemyAction::Chase;
        down.p.hp = 1;
        down.p.invuln = 0;
        for (int n=0; n<150 && (!down.s.hazardCount || down.s.hazards[0].phase<.84f); ++n) down.tick();
        CHECK(down.s.hazardCount==1 && down.s.hazards[0].kind==HazardKind::Slam);
        down.p.ultimate = 100;
        down.tick({.ultimate=true});
        CHECK(down.p.castingUltimate);
        down.run(20);
        CHECK(down.s.phase==RunPhase::Defeat && down.p.action==Action::Down);
        CHECK(!down.p.castingUltimate && down.count(EventKind::Down)==1 && !down.count(EventKind::Ultimate));

        // The last kill starts a short pause before showing the card hand.
        // An ability started late in that pause cannot carry into travel.
        Trial clear(d,kit);
        clear.s.wave = 2;
        clear.run(28);
        clear.p.ultimate = 100;
        clear.tick({.ultimate=true});
        CHECK(clear.p.castingUltimate);
        clear.run(5);
        CHECK(clear.s.phase==RunPhase::Choice && clear.p.action==Action::Idle && !clear.p.castingUltimate);
        clear.tick({.choice=0});
        clear.run(60);
        kit.check(clear.p,d);
        CHECK(clear.s.phase==RunPhase::Travel && !clear.p.castingUltimate && !clear.count(EventKind::Ultimate));
    }
}

void mixedSeats() {
    // All four weapon/mobility pairs, then invert just the ultimate plane.
    // Specify the seat bits directly to catch accidental shifts across seats.
    for (auto d : divers) for (bool flip : {false,true}) {
        const Selection seats[MaxPlayers]{
            {false,false,flip},{true,false,!flip},{false,true,!flip},{true,true,flip}
        };
        const PartyKits packed = flip ? 0x36a : 0xc6a;
        Trial t(d,seats[0]);
        t.sim.setRoster(15,0,{d,d,d,d},packed);
        t.add({20,20});
        Commands all{};
        for (int i=0; i<MaxPlayers; ++i) {
            seats[i].check(t.s.players[i],d);
            t.s.players[i].ultimate = 100;
            all[i].ultimate = true;
        }
        t.advance(all);
        for (const Player& p : t.s.players) CHECK(p.castingUltimate);
        t.sim.setRoster(1);
        t.sim.setRoster(15,14); // returning players keep their builds and cancel unfinished casts
        for (int i=0; i<MaxPlayers; ++i) {
            seats[i].check(t.s.players[i],d);
            CHECK(t.s.players[i].castingUltimate==(i==0));
        }
        t.run(60);
        CHECK(t.count(EventKind::Ultimate)==1 && t.last(EventKind::Ultimate).slot==0);
        CHECK(t.last(EventKind::Ultimate).id==2u*unsigned(d)+unsigned(flip));

        // Finish the district during a fresh windup in every seat. The
        // victory frame freezes, so there is no recovery tick to clear it.
        t.s.room = RoomCount-1;
        t.s.wave = t.s.waveTotal = 1;
        t.s.enemyCount = t.s.remaining = 0;
        t.run(28);
        for (auto& p : t.s.players) p.ultimate = 100;
        t.advance(all);
        for (const Player& p : t.s.players) CHECK(p.castingUltimate);
        t.run(5);
        CHECK(t.s.phase==RunPhase::Victory && t.count(EventKind::Ultimate)==1);
        for (const Player& p : t.s.players) CHECK(!p.castingUltimate);
        CHECK(t.sim.nextDistrict(t.map));
        CHECK(t.s.depth==2 && t.s.phase==RunPhase::Combat);
        for (int i=0; i<MaxPlayers; ++i) {
            const Player& p = t.s.players[i];
            seats[i].check(p,d);
            CHECK(!p.castingUltimate && p.action==Action::Idle && p.ultimate==0);
        }
        t.run(30);
        CHECK(t.count(EventKind::Ultimate)==1);
    }
}

void releases(bool weapon, bool mobility) {
    const Selection base{weapon,mobility,false}, alternate{weapon,mobility,true};
    Trial storm(Diver::Vesper,base);
    Enemy& left = storm.add({-8,0});
    Enemy& right = storm.add({8,0});
    Enemy& outside = storm.add({0,9.2f});
    const Event tempest = storm.release(0,pi/2,1);
    CHECK(tempest.to==storm.p.pos && near(tempest.value,8.5f));
    CHECK(near(left.hp,844) && near(right.hp,844) && outside.hp==1000);
    CHECK(storm.count(EventKind::Chain)==2 && storm.last(EventKind::Chain).element==Element::Arc);

    Trial vortex(Diver::Vesper,alternate);
    Enemy& dragged = vortex.add({7,0});
    const Event undertow = vortex.release(0,pi/2);
    CHECK(near(undertow.to,vortex.map.spawn+Vec2{2.6f,0}) && near(undertow.value,7.2f));
    CHECK(near(dragged.hp,914) && dragged.corrupted>0 && vortex.s.hazardCount==1);
    CHECK(vortex.s.hazards[0].kind==HazardKind::Corruption && !vortex.s.hazards[0].hostile);
    vortex.run(28);
    CHECK(dist(dragged.pos,undertow.to)<3 && dragged.hp<914);

    Trial line(Diver::Rook,base);
    Enemy& front = line.add({2,0});
    Enemy& mid = line.add({5,0});
    Enemy& back = line.add({8,0});
    Enemy& behind = line.add({-2,0});
    Enemy& flank = line.add({5,3});
    const Event fault = line.release(0,pi/2);
    CHECK(near(fault.to,line.map.spawn+Vec2{8,0}) && near(fault.value,8));
    CHECK(near(front.hp,834) && mid.hp==1000 && back.hp==1000);
    line.tick({.move={0,1},.dash=true,.element=1});
    line.run(5,{.move={0,1}});
    CHECK(line.p.action==Action::Dash && near(mid.hp,834) && back.hp==1000);
    line.run(6);
    CHECK(near(back.hp,834) && behind.hp==1000 && flank.hp==1000 && line.p.ultimate==0);
    CHECK(line.count(EventKind::Quake)==3 && line.last(EventKind::Quake).element==Element::Arc);
    CHECK(line.count(EventKind::Ultimate)==1 && line.last(EventKind::Quake).to==fault.to);

    Trial kiln(Diver::Rook,alternate);
    Enemy& scorched = kiln.add({-6,0});
    const Event meltdown = kiln.release();
    CHECK(meltdown.to==kiln.p.pos && near(meltdown.value,7) && near(scorched.hp,852));
    CHECK(scorched.burning>0 && kiln.s.hazardCount==1 && kiln.s.hazards[0].kind==HazardKind::Fire);
    kiln.run(30);
    CHECK(scorched.hp<840);

    Trial sky(Diver::Sable,base);
    Enemy& nearGun = sky.add({3,0});
    Enemy& far = sky.add({15,0});
    Enemy& shoulder = sky.add({14,-2.4f});
    Enemy& wide = sky.add({10,4});
    const Event skywire = sky.release(pi/2,0);
    CHECK(near(skywire.to,sky.map.spawn+Vec2{16,0}) && near(skywire.value,16));
    CHECK(near(nearGun.hp,755) && near(far.hp,755) && near(shoulder.hp,815) && wide.hp==1000);
    CHECK(sky.count(EventKind::Rail)==3);
    for (const Event& e : sky.events) if (e.kind==EventKind::Rail) CHECK(near(e.to-e.from,{16,0}));

    Trial corner(Diver::Sable,base);
    corner.map.tiles[30*MapSize+32] = Tile::Block;
    Enemy& covered = corner.add({5,1.3f});
    CHECK(!corner.map.clearSegment(corner.p.pos,covered.pos));
    CHECK(corner.map.clearSegment(corner.p.pos+Vec2{0,1.65f},covered.pos));
    corner.release();
    CHECK(covered.hp==1000);
    for (const Event& e : corner.events) if (e.kind==EventKind::Rail) CHECK(e.id==0);

    Trial cross(Diver::Sable,alternate);
    for (Vec2 at : {Vec2{1,0},Vec2{8,0},Vec2{-6,0},Vec2{0,6}}) cross.add(at);
    Enemy& gap = cross.add(dir(pi/12)*8);
    const Event crossfire = cross.release();
    CHECK(crossfire.to==cross.p.pos && near(crossfire.value,9) && cross.count(EventKind::Rail)==12);
    for (int i=0; i<4; ++i) CHECK(near(cross.s.enemies[i].hp,828));
    CHECK(gap.hp==1000);
}

void cover() {
    // Once the current footprint reaches the wall, don't stack another
    // almost coincident quake there. A shortened lane retains its true end.
    for (int x : {34,37}) {
        Trial clipped(Diver::Rook);
        clipped.wall(x);
        Enemy& hidden = clipped.add({float(x)+2-clipped.map.spawn.x,0});
        const Event line = clipped.release();
        clipped.run(14);
        CHECK(near(line.to.x,float(x)) && near(line.value,float(x)-clipped.map.spawn.x));
        CHECK(clipped.count(EventKind::Quake)==(x==34 ? 1 : 2));
        CHECK(hidden.hp==1000);
    }
    for (auto d : divers) for (bool alt : {false,true}) {
        Trial t(d,alt);
        t.wall();
        Enemy& safe = t.add({3,.5f});
        const Event cast = t.release();
        if (!alt && d!=Diver::Vesper) CHECK(near(cast.value,1.5f));
        t.run(55);
        t.tick({.dash=true});
        t.run(110,{.attack=true,.element=1});
        CHECK(safe.hp==1000 && safe.burning==0 && safe.corrupted==0);
        CHECK(t.p.pos.x<32 && t.map.walkable(t.p.pos));
        for (const Event& e : t.events) {
            if (e.kind==EventKind::Ultimate || e.kind==EventKind::Quake || e.kind==EventKind::Rail)
                CHECK(t.map.clearSegment(e.from,e.to));
        }
    }
}

void parties() {
    for (auto d : divers) for (bool alt : {false,true}) {
        Trial t(d,alt);
        t.sim.setRoster(15,0,{d,d,d,d},alt ? 15 : 0);
        for (int i=0; i<MaxEnemies; ++i) t.add({2,0},320,1);
        Commands all{};
        for (int slot=0; slot<MaxPlayers; ++slot) {
            auto& p = t.s.players[slot];
            p.pos = t.map.spawn;
            p.ultimate = 100;
            p.boons = bit(Boon::Brushfire);
            all[slot].ultimate = true;
            all[slot].element = 1;
        }
        t.advance(all);
        t.run(23);
        CHECK(t.count(EventKind::Ultimate)==MaxPlayers && t.count(EventKind::Kill)==MaxEnemies);
        CHECK(t.events.size()<MaxEvents && t.s.remaining==0);
        for (const Player& p : t.s.players) CHECK(p.ultimate==0);
    }
    // The most expensive alternate finishers all land together, with one
    // shockwave per diver. Every body must take all four direct and splash
    // hits even when cosmetic contact events need thinning.
    for (auto d : divers) {
        Trial t(d,true);
        t.sim.setRoster(15,0,{d,d,d,d},15);
        for (int i=0; i<MaxEnemies; ++i) t.add({2,0},1000,1);
        Commands all{};
        for (int slot=0; slot<MaxPlayers; ++slot) {
            auto& p = t.s.players[slot];
            p.pos = t.map.spawn;
            p.boons = bit(Boon::Aftershock);
            p.combo = d==Diver::Rook ? 0 : 1;
            p.chain = .3f;
            all[slot].attack = true;
            all[slot].element = 1;
        }
        t.advance(all);
        t.run(27);
        CHECK(t.events.size()<MaxEvents && t.count(EventKind::Blast)==MaxPlayers);
        if (d==Diver::Sable) CHECK(t.count(EventKind::Rail)==3*MaxPlayers);
        if (d==Diver::Rook) CHECK(t.count(EventKind::Quake)==MaxPlayers);
        const float direct = d==Diver::Vesper ? 41.6f : d==Diver::Rook ? 69.6f : 78.f;
        const float shock = .22f*(d==Diver::Sable ? 49.f : direct);
        const float cadence = d==Diver::Vesper ? 74.f : 0.f;
        if(cadence>0)CHECK(t.count(EventKind::Trigger)==MaxPlayers);
        for (const Enemy& e : t.s.enemies) CHECK(near(e.hp,1000-4*(direct+shock+cadence)));
    }
    Trial seat(Diver::Vesper);
    seat.sim.setRoster(3,0,{Diver::Vesper,Diver::Rook});
    seat.add({8,0});
    seat.s.players[1].pos = seat.map.spawn;
    seat.s.players[1].ultimate = 100;
    Commands cmd{};
    cmd[1].ultimate = true;
    seat.advance(cmd);
    seat.run(21);
    CHECK(seat.count(EventKind::Quake)==1 && seat.last(EventKind::Ultimate).slot==1);
    seat.sim.setRoster(1);
    seat.sim.setRoster(3,2);
    seat.run(16);
    CHECK(seat.count(EventKind::Quake)==1 && seat.s.enemies[0].hp==1000);
}
} // namespace

int main() {
    primaries();
    scatter();
    motion();
    powerAndMeter();
    rankedSkills();
    priority();
    interruptions();
    mixedSeats();
    for (bool weapon : {false,true}) for (bool mobility : {false,true}) releases(weapon,mobility);
    cover();
    parties();
    std::cout << "Skills passed for all 24 loadouts, including simultaneous four-player releases.\n";
}
