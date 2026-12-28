#include "pilot.hpp"
#include "expedition.hpp"
#include "locomotion.hpp"

#include <array>
#include <cassert>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string_view>

namespace {
using namespace ml;
using enum Diver;
using Commands = std::array<Input,MaxPlayers>;

void flanked() {
    Map m{};
    m.tiles.fill(Tile::Asphalt);
    m.rooms[0].center={30.5f,30.5f};
    m.rooms[0].radius=11;
    State s{};
    s.difficulty=Difficulty::InsaneIII;
    auto& p=s.players[0];
    p.active=true;p.pos=m.rooms[0].center;
    p.energy=0;p.dashCd=2;
    s.enemyCount=s.remaining=4;
    for(int i=0;i<4;++i) {
        auto& e=s.enemies[i];
        e.hp=35;e.radius=.4f;e.pos=p.pos+Vec2{2.f,float(i)-1.5f};
    }
    for(auto d:{Vesper,Rook,Sable}) {
        p.diver=d;p.reach=diverReach(d);
        assert(!pilot_detail::needsEscapeRoute(s,p,3) && pilot_detail::needsEscapeRoute(s,p,4));
        const auto in=autopilot(s,m,0);
        assert(lengthSq(in.move)>.95f && in.attack && dir(in.aim).x>.9f);
        const auto landing=p.pos+in.move*2.35f;
        assert(m.clearSegment(p.pos,landing,.4f));
        if(d==Sable)assert(in.move.x<-.85f);
        else {
            float closest=20.f;
            for(int i=0;i<4;++i)closest=std::min(closest,dist(landing,s.enemies[i].pos)-.4f);
            assert(closest<=p.reach);
        }
        s.players[1].active=true;s.players[1].hp=0;s.players[1].pos=p.pos+Vec2{1,0};
        const auto rescue=autopilot(s,m,0);
        assert(rescue.interact && lengthSq(rescue.move)==0);
        s.players[1].active=false;
    }
}

void decisions() {
    Map m{};
    m.tiles.fill(Tile::Asphalt);
    m.rooms[0].center={24.5f,24.5f};
    m.rooms[0].radius=11;
    State s{};
    Player& p=s.players[0];
    p.active=true;
    p.pos=m.rooms[0].center;
    for(auto& e:s.enemies){e.hp=35;e.radius=.4f;}
    s.enemyCount=s.remaining=1;
    s.enemies[0].pos=p.pos+Vec2{5.7f,0};
    auto next=[&](Diver d){p.diver=d;p.reach=diverReach(d);return autopilot(s,m,0);};

    // Same position and target. The hammer closes, the carbine strafes and fires.
    auto hammer=next(Rook);
    auto rifle=next(Sable);
    assert(hammer.dash && hammer.move.x>.7f && !hammer.attack);
    assert(!rifle.dash && rifle.attack && std::abs(rifle.move.z)>.2f);
    s.enemies[0].pos=p.pos+Vec2{2.f,0};
    p.charge=3;
    assert(next(Rook).cast && next(Sable).cast);
    p.energy=0;
    assert(!next(Rook).cast && !next(Sable).cast);
    p.charge=0;
    p.energy=100;

    // A nonpiercing round tracks the close hound. The third round lines up two others.
    s.enemyCount=s.remaining=3;
    s.enemies[1].pos=p.pos+Vec2{0,4.5f};
    s.enemies[2].pos=p.pos+Vec2{0,7.0f};
    assert(dir(next(Sable).aim).x>.99f);
    p.action=Action::Attack;p.combo=2;
    assert(dir(next(Sable).aim).z>.99f);
    p.charge=3;
    auto lance=next(Sable);
    assert(lance.cast && dir(lance.aim).z>.99f);
    m.tiles[26*MapSize+24]=Tile::Block;
    assert(dir(next(Sable).aim).x>.99f);
    m.tiles[24*MapSize+25]=Tile::Block;
    auto hidden=next(Sable);
    assert(!hidden.attack && !hidden.cast && lengthSq(hidden.move)>0);

    m.tiles.fill(Tile::Asphalt);
    auto& ally=s.players[1];
    ally.active=true;ally.hp=0;ally.pos=p.pos+Vec2{1.f,0};
    auto assist=next(Sable);
    assert(assist.interact && !assist.dash && lengthSq(assist.move)==0);
    s.phase=RunPhase::Choice;
    p.choosing=true;
    p.choices={Boon::Reclaim,Boon::Adrenaline,Boon::Aftershock};
    assert(next(Rook).choice==2 && next(Sable).choice==1);
    p.choices={Boon::Teeth,Boon::Reclaim,Boon::Carapace};
    assert(next(Vesper).choice==0);
    p.hp=40;
    assert(next(Vesper).choice==2 && next(Rook).choice==2 && next(Sable).choice==2);
    p.hp=p.maxHp;s.depth=8;
    assert(next(Vesper).choice==2);
    p.choices[2]=Boon::Adrenaline;
    assert(next(Rook).choice==1);
    p.choosing=false;
    assert(next(Rook).choice==-1 && next(Sable).choice==-1);
    s.phase=RunPhase::Combat;
    p.hp=0;
    assert(!next(Rook).attack && !next(Sable).attack);
}

void lateDraft() {
    Map m{};
    State s{};
    s.phase=RunPhase::Choice;
    s.depth=22;
    auto& p=s.players[0];
    p.active=p.choosing=true;
    p.choices={Boon::Carapace,Boon::Reclaim,Boon::Shrapnel};
    for(int i=0;i<boonCount;++i){
        p.boons|=1u<<i;
        p.bonusRanks[i]=std::uint8_t(boonCap(Boon(i))-1);
    }
    for(auto diver:{Vesper,Rook,Sable}){
        p.diver=diver;
        p.hp=40;
        p.maxHp=diverHp(diver)+boonPower(p,Boon::Carapace);
        // With one upgrade left, even a wounded diver should prefer it
        // over a capped recovery card. The final hand must still settle.
        for(int index=0;index<3;++index){
            auto& extra=p.bonusRanks[int(p.choices[index])];
            --extra;
            assert(autopilot(s,m,0).choice==index);
            ++extra;
        }
        const auto salvage=autopilot(s,m,0).choice;
        assert(salvage>=0 && salvage<3);
    }
}

void kitsAndThreats() {
    Map m{};
    m.tiles.fill(Tile::Asphalt);
    m.rooms[0]={{24.5f,24.5f},11.f};
    State s{};
    auto& p=s.players[0];
    p.active=true;
    p.pos=m.rooms[0].center;
    auto next=[&](Diver d,bool alt=false) {
        p.diver=d;p.reach=diverReach(d);p.alternate=alt;
        return autopilot(s,m,0);
    };
    auto& foe=s.enemies[0];
    s.enemyCount=s.remaining=1;
    foe.kind=EnemyKind::Gunner;foe.hp=55;foe.radius=.5f;
    foe.pos=p.pos+Vec2{8.f,0};
    assert(next(Sable).attack);
    auto scatter=next(Sable,true);
    assert(!scatter.attack && scatter.move.x>.8f);
    foe.pos=p.pos+Vec2{2.4f,0};
    assert(!next(Vesper).dash && next(Vesper,true).dash);
    assert(!next(Rook).dash && next(Rook,true).dash);
    assert(next(Sable,true).attack);

    // Dodge only a threatening trajectory. A charging Breaker and Raider
    // use the same landing marker, while the drone paints a finite beam.
    s.hazardCount=1;
    auto& h=s.hazards[0];
    h.kind=HazardKind::Bolt;h.radius=.18f;h.pos=p.pos+Vec2{1.4f,0};h.vel={-11.f,0};
    assert(next(Vesper).dash);
    h.vel=-h.vel;
    assert(!next(Vesper).dash);
    foe.kind=EnemyKind::Drone;
    h.kind=HazardKind::Beam;h.phase=.9f;h.radius=.52f;
    h.to=p.pos+Vec2{-2.f,0};
    auto escape=next(Rook);
    assert(escape.dash && std::abs(escape.move.z)>.9f);
    h.to=p.pos+Vec2{4.f,0};
    assert(!next(Rook).dash);
    h.kind=HazardKind::Slam;h.pos=p.pos+Vec2{0,.5f};
    for(auto kind:{EnemyKind::Raider,EnemyKind::Breaker}) {
        foe.kind=kind;
        h.radius=kind==EnemyKind::Raider ? 1.12f : 2.25f;
        escape=next(Vesper);
        assert(escape.dash && escape.move.z<-.9f);
    }
    h.kind=HazardKind::Pool;p.dashCd=1.f;
    assert(next(Rook).move.z<-.9f);
    h.hostile=false;
    assert(next(Rook).move.z==0);
    s.hazardCount=0;
    p.dashCd=0;

    // Don't spend on a single light target. When a second lane fills,
    // aim the directional ultimates down it even with a closer enemy.
    p.ultimate=100;foe.kind=EnemyKind::Raider;
    assert(!next(Vesper).ultimate);
    s.enemyCount=s.remaining=4;
    for(int i=1;i<4;++i) {
        s.enemies[i]=foe;
        s.enemies[i].pos=p.pos+Vec2{0,2.5f+1.5f*i};
    }
    for(auto d:{Vesper,Rook,Sable})for(bool alt:{false,true}) {
        p.ultimate=99.9f;
        assert(!next(d,alt).ultimate);
        p.ultimate=100;
        const auto power=next(d,alt);
        assert(power.ultimate && !power.cast && !power.dash && !power.attack);
        if(!alt && d!=Vesper)assert(dir(power.aim).z>.99f);
        s.phase=RunPhase::Victory;
        const auto end=next(d,alt);
        assert(!end.proceed && !end.ultimate && !end.interact && end.choice==-1);
        s.phase=RunPhase::Combat;
    }
    // The outer rails are parallel even close to Sable. All three bodies
    // fit a single Skywire facing down the middle of the fan.
    for(int i=1;i<4;++i)s.enemies[i].pos=p.pos+Vec2{(i-2)*1.65f,5.f};
    auto skywire=next(Sable);
    assert(skywire.ultimate && dir(skywire.aim).z>.99f);
    p.action=Action::Cast;p.yaw=skywire.aim;p.ultimate=0;
    p.castingUltimate=true;
    assert(next(Sable).aim==skywire.aim);
    p.castingUltimate=false;p.action=Action::Idle;p.ultimate=100;
    for(int i=1;i<4;++i)s.enemies[i].pos=p.pos+Vec2{0,2.5f+1.5f*i};
    m.tiles[26*MapSize+24]=Tile::Block;
    assert(!next(Rook).ultimate && !next(Sable).ultimate);
}

void mixedSkills() {
    Map m{};
    m.tiles.fill(Tile::Asphalt);
    m.rooms[0]={{24.5f,24.5f},11.f};
    State s{};
    auto& p=s.players[0];
    p.active=true;p.pos=m.rooms[0].center;
    auto& foe=s.enemies[0];
    foe.kind=EnemyKind::Gunner;foe.hp=55;foe.radius=.5f;
    auto next=[&](Diver d) {
        p.diver=d;p.reach=diverReach(d);
        return autopilot(s,m,0);
    };
    for(bool primary:{false,true})for(std::uint8_t tune=0;tune<4;++tune) {
        p.alternate=primary;p.tune=tune;
        p.action=Action::Idle;p.ultimate=0;p.castingUltimate=false;
        const bool mobility=primary!=bool(tune&1);
        const bool ultimate=primary!=bool(tune&2);
        s.remaining=s.enemyCount=1;
        foe.pos=p.pos+Vec2{8.f,0};
        assert(next(Sable).attack==!primary);
        foe.pos=p.pos+Vec2{2.2f,0};
        assert(next(Vesper).dash==mobility && next(Rook).dash==mobility);
        assert(next(Sable).dash==mobility); // Tripwire can plant at this gap.

        // A distant elite is only in Undertow, Fault Line or Skywire range.
        p.ultimate=100;
        foe.kind=EnemyKind::Elite;foe.hp=200;
        foe.pos=p.pos+Vec2{9.3f,0};
        assert(next(Vesper).ultimate==ultimate);
        assert(next(Sable).ultimate==!ultimate);
        foe.pos=p.pos+Vec2{7.9f,0};
        assert(next(Rook).ultimate==!ultimate);
        foe.kind=EnemyKind::Gunner;foe.hp=55;

        // A zero-meter lance follows a moving target. Skywire alone holds
        // its parallel lanes, even if every target briefly goes behind cover.
        p.yaw=1.f;p.action=Action::Cast;p.ultimate=0;
        assert(std::abs(next(Sable).aim)<.001f);
        p.castingUltimate=true;
        assert((next(Sable).aim==p.yaw)==!ultimate);
        m.tiles[24*MapSize+26]=Tile::Block;
        if(!ultimate)assert(next(Sable).aim==p.yaw);
        m.tiles.fill(Tile::Asphalt);
    }
}

void closeQuarters() {
    Map m{};
    m.tiles.fill(Tile::Asphalt);
    m.rooms[0]={{24.5f,24.5f},11.f};
    State s{};
    s.depth=12;
    auto& p=s.players[0];
    p.active=true;p.pos=m.rooms[0].center;
    s.enemyCount=s.remaining=1;
    auto& foe=s.enemies[0];
    foe.hp=450;foe.kind=EnemyKind::Breaker;foe.radius=1.04f;
    foe.pos=p.pos+Vec2{3.f,0};
    auto next=[&]{return autopilot(s,m,0);};

    // Queue a different circuit while each cut is locked. Neither a
    // recovered cast nor a change in health should abandon the sequence.
    p.castCd=1;
    assert(next().element==int(Element::Corruption));
    p.castCd=0;p.action=Action::Attack;p.combo=0;
    assert(!next().cast && next().element==int(Element::Fire));
    p.action=Action::Dash;p.chain=.2f;p.combo=1;p.hp=36;
    assert(!next().cast && next().element==int(Element::Arc));
    p.chain=0;p.action=Action::Idle;p.hp=p.maxHp;
    assert(next().cast && next().element==int(Element::Arc));

    foe.kind=EnemyKind::Boss;foe.action=EnemyAction::Windup;
    foe.pattern=1;foe.phase=.9f;foe.duration=.97f;
    auto evade=next();
    assert(evade.dash && evade.move.x>.9f && !evade.attack && !evade.cast);
    foe.pattern=2;foe.duration=1.27f;
    assert(!next().attack && next().move.x<-.9f);

    // The rail clears this corner, but immediately retreating would put
    // the wall back between the muzzle and the last Breaker before release.
    p.diver=Sable;p.reach=diverReach(Sable);
    p.pos={24.45f,25.45f};
    foe.kind=EnemyKind::Breaker;foe.pos={26.35f,23.81f};
    foe.action=EnemyAction::Chase;
    m.tiles[25*MapSize+25]=Tile::Block;
    assert(m.walkable(foe.pos,foe.radius) && m.clearSegment(p.pos,foe.pos));
    assert(!m.clearSegment(p.pos,foe.pos,.38f));
    auto shot=next();
    assert(shot.attack && !shot.dash && shot.move.z<0);
    s.hazardCount=1;
    auto& h=s.hazards[0];
    h.kind=HazardKind::Slam;h.element=Element::Fire;h.radius=2.25f;
    h.pos=p.pos+Vec2{.4f,0};h.phase=.96f;
    assert(next().dash && next().move.x<-.9f);
}

// Isolate road steering from combat. Hold a 20 Hz sample for three ticks and
// delay it a further quarter second. A diver left at spawn must be able to
// rejoin at the last site even without dashing.
void longRoads() {
    for(unsigned seed:{24020u,24038u,24041u,24047u}) {
        const Map m=generateMap(seed);
        State s{};
        s.room=RoomCount-1;
        s.phase=RunPhase::Travel;
        auto& p=s.players[0];
        p.active=true;p.dashCd=1.f;p.pos=m.spawn;
        const auto& end=m.rooms[s.room];
        std::array<Input,16> queue{};
        Vec2 drive{};
        while(dist(p.pos,end.center)>end.radius*.85f && s.tick<60*45) {
            const auto i=s.tick%queue.size();
            queue[i]=s.tick%3 ? queue[(i+15)%16] : autopilot(s,m,0);
            const auto& in=queue[(i+1)%16];
            assert(!in.dash && !in.attack && !in.ultimate && !in.proceed);
            drive=locomotion::steer(drive,in.move);
            p.pos=m.move(p.pos,drive*(8.16f*TickDt));
            assert(m.walkable(p.pos));
            ++s.tick;
        }
        assert(s.tick<60*45);
    }
}

struct Lineup {
    int seats;
    Party divers;
    std::uint8_t alternates{};
    std::array<std::uint8_t,MaxPlayers> tune{};
};
constexpr Lineup rook{1,{Rook}}, sable{1,{Sable}};
constexpr Lineup mixed{4,{Vesper,Rook,Sable,Rook}}, gunners{4,{Sable,Sable,Sable,Sable}};
constexpr Lineup mixedKits{4,mixed.divers,0b0111};
constexpr Lineup lineups[]={
    {1,{Vesper}}, {1,{Vesper},1}, rook, {1,{Rook},1}, sable, {1,{Sable},1},
    mixed, gunners, mixedKits
};
const char* name(Lineup l) {
    if(l.seats==1)return kitFor(l.divers[0],l.alternates!=0).name;
    if(l.divers[0]==Sable)return "Four Sables";
    return l.alternates ? "Mixed kits" : "Mixed";
}

struct Result {
    bool victory{},stalled{};
    int ticks{},travel{},ultimates{},hits{},enemies{},bursts{},longestGap{};
};

// One district, with the exact inputs available to a local or remote seat.
// Delayed runs sample at 20 Hz. No correction or prediction in this test.
Result playDistrict(Sim& sim,const Map& map,Lineup lineup,int delay,bool checkKit=false) {
    const auto& s=sim.state;
    constexpr int capacity=16;
    assert(delay>=0 && delay<capacity);
    std::array<Commands,capacity> inputs{};
    for(int i=0;i<lineup.seats;++i) {
        assert(s.players[i].diver==lineup.divers[i]);
        assert(s.players[i].alternate==bool(lineup.alternates&(1u<<i)));
        assert(s.players[i].tune==lineup.tune[i]);
    }
    Result r{};
    int circuits=0,normal=0,piercing=0,charged=0;
    int progress=0,interval=0;
    std::array<int,MaxPlayers> release{-100,-100,-100,-100};
    for(int frame=0;frame<60*200;++frame) {
        auto& now=inputs[frame%capacity];
        if(delay && frame%3)now=inputs[(frame+capacity-1)%capacity];
        else for(int i=0;i<lineup.seats;++i) {
            now[i]=autopilot(s,map,i);
            assert(std::isfinite(now[i].aim) && lengthSq(now[i].move)<=1.0001f);
            assert(!now[i].proceed && now[i].choice>=-1 && now[i].choice<=2);
            assert(!now[i].ultimate || (s.phase==RunPhase::Combat && s.players[i].ultimate>=100.f));
        }
        const auto phase=s.phase;
        const int wave=s.wave,kills=s.kills;
        r.travel+=phase==RunPhase::Travel;
        sim.step(inputs[(frame+capacity-delay)%capacity]);
        r.ticks=frame+1;
        if(s.phase!=phase || s.wave!=wave)interval=progress=frame;
        if(s.kills!=kills)progress=frame;
        for(int i=0;i<s.enemyCount;++i)r.enemies|=1<<int(s.enemies[i].kind);
        int burst=0;
        for(int j=0;j<s.eventCount;++j) {
            const Event& e=s.events[j];
            if(e.kind==EventKind::Hit)progress=frame;
            if(e.kind==EventKind::Ultimate) {
                assert(e.slot>=0 && e.slot<lineup.seats);
                const auto& p=s.players[e.slot];
                assert(e.id==unsigned(p.diver)*2+unsigned(p.altUltimate()));
                ++r.ultimates;
                release[e.slot]=frame;
            }
            if(e.slot<0 || e.slot>=lineup.seats)continue;
            // Skywire also emits full-strength Rail events. Fault Line
            // repeats Quake events over the next twelve ticks. Don't let
            // either substitute for a normal fully charged cast.
            const int age=frame-release[e.slot];
            const auto d=lineup.divers[e.slot];
            if(age==0 || (d==Rook && !s.players[e.slot].altUltimate() && age<=12)) {
                if(e.kind==EventKind::Hit)++r.hits;
                continue;
            }
            // A real weave emits all three concentric blasts on one tick.
            if(e.slot==0 && d==Vesper && e.kind==EventKind::Blast && e.from==e.to)
                burst|=1<<int(e.element);
            if(e.kind==EventKind::Rail) {
                assert(d==Sable);
                normal+=e.value==0;
                piercing+=e.value==1;
                charged+=e.value==5;
            } else if(e.kind==EventKind::Quake) {
                assert(d==Rook);
                normal+=e.id==0;
                charged+=e.id==4;
            } else if(e.kind==EventKind::Swing && d==Vesper)++normal;
            else if(e.kind==EventKind::Cast && d==Vesper)++charged;
            else continue;
            circuits|=1<<int(e.element);
        }
        r.bursts+=burst==7;
        if(phase==RunPhase::Combat)r.longestGap=std::max(r.longestGap,frame-progress);
        if(s.phase==RunPhase::Defeat)return r;
        if(s.phase==RunPhase::Victory) {
            r.victory=true;
            if(checkKit) {
                assert(r.ultimates>0 && r.hits>0);
                assert(circuits==7 && normal>0 && charged>0);
                if(lineup.divers[0]==Sable)assert(piercing>0);
                if(lineup.divers[0]==Vesper)assert(r.bursts>0);
            }
            return r;
        }
        if((s.phase==RunPhase::Travel && frame-interval>=60*35) ||
           (s.phase!=RunPhase::Travel && frame-progress>=60*25))break;
    }
    const auto pos=s.players[0].pos;
    std::fprintf(stderr,"Possible softlock, seed %u, depth %u, %s tune %d, delay %d, tick %d, room %d wave %d, "
                 "phase %d, %d left, lead at %.2f %.2f\n",
                 map.seed,s.depth,name(lineup),lineup.tune[0],delay,r.ticks,s.room,s.wave,int(s.phase),s.remaining,pos.x,pos.z);
    r.stalled=true;
    return r;
}

Result play(const Map& map,Lineup lineup,int delay,bool checkKit=false) {
    Sim sim(map,lineup.divers[0],(lineup.alternates&1)!=0,1,map.seed,lineup.tune[0]);
    PartyKits kits{};
    for(int i=0;i<lineup.seats;++i)
        kits|=seatKits(i,bool(lineup.alternates&(1u<<i)),lineup.tune[i]);
    sim.setRoster(std::uint8_t((1u<<lineup.seats)-1),0,lineup.divers,kits);
    return playDistrict(sim,map,lineup,delay,checkKit);
}

// Revisit slow corners with the real carry-over gear, including the
// reported sector-four Breaker on the twelfth district of seed 24125.
// Combat outcomes may vary across platforms. A defeat ends a run normally.
bool marksmanSightlines() {
    for(unsigned seed:{23802u,24125u,24170u}) {
        auto map=generateMap(seed);
        Sim sim(map,Sable);
        for(int depth=1;depth<=12;++depth) {
            const auto r=playDistrict(sim,map,sable,0);
            if(r.stalled || r.longestGap>=60*10) {
                std::fprintf(stderr,"Marksman seed %u depth %d, longest combat gap %d ticks\n",
                             seed,depth,r.longestGap);
                return false;
            }
            if(!r.victory || depth==12)break;
            if(!sim.nextDistrict(map))return false;
        }
    }
    return true;
}

struct Summary {
    int runs{},wins{},stalls{},ticks{},travel{},longest{},ultimates{},unused{};
    void add(Result r) {
        ++runs;stalls+=r.stalled;
        ultimates+=r.ultimates;
        if(!r.victory)return;
        ++wins;
        unused+=r.ultimates==0;
        ticks+=r.ticks;travel+=r.travel;
        longest=std::max(longest,r.ticks);
    }
    void print(const char* label) const {
        const float mean=TickDt/std::max(1,wins);
        std::printf("  %-16s %4d/%-4d victories, %d defeats, %d stalls, clear %.2f s mean / %.2f s max, "
                    "travel %.2f s mean, %d ultimates, %d clears without one\n",
                    label,wins,runs,runs-wins-stalls,stalls,ticks*mean,longest*TickDt,travel*mean,ultimates,unused);
    }
};

int sweep(unsigned count,unsigned first,int onlyDelay) {
    Summary total{};
    for(int delay:{0,6,12,15}) {
        if(onlyDelay>=0 && delay!=onlyDelay)continue;
        std::printf("Seeds %u..%u, delay %d ticks\n",first,first+count-1,delay);
        Summary byKit[std::size(lineups)]{},byTheme[4]{};
        for(unsigned n=0;n<count;++n) {
            const auto map=generateMap(first+n);
            for(std::size_t i=0;i<std::size(lineups);++i) {
                const auto r=play(map,lineups[i],delay);
                byKit[i].add(r);
                byTheme[unsigned(themeFor(map.seed))].add(r);
                total.add(r);
            }
        }
        for(std::size_t i=0;i<std::size(lineups);++i)byKit[i].print(name(lineups[i]));
        for(unsigned i=0;i<4;++i)if(byTheme[i].runs)byTheme[i].print(themeName(Theme(i)));
        std::fflush(stdout);
    }
    total.print("Overall");
    return total.stalls || total.unused ? 1 : 0;
}

bool regressions() {
    bool ok=true;
    int seen=0;
    const auto check=[&](unsigned seed,Lineup l,int delay,bool kit=false) {
        const auto r=play(generateMap(seed),l,delay,kit);
        if(!r.victory) {
            std::fprintf(stderr,"%s tune %d failed to clear seed %u, delay %d, tick %d\n",
                         name(l),l.tune[0],seed,delay,r.ticks);
            ok=false;
        }
        seen|=r.enemies;
    };
    for(auto l:lineups)if(l.seats==1)
        for(std::uint8_t tune=0;tune<4;++tune) {
            l.tune[0]=tune;
            check(24017,l,0,true);
        }
    check(24017,{4,mixed.divers,0b0101,{0,1,2,3}},6);
    check(24017,mixed,6);
    check(24010,rook,6);
    check(24013,sable,6);
    check(24000,sable,10);
    check(24005,sable,15);
    check(24018,{1,{Vesper},1},0);
    check(24019,{1,{Sable},1},0);
    check(24020,{1,{Rook},1},0);
    check(24020,mixedKits,6);
    for(auto k:{EnemyKind::Raider,EnemyKind::Gunner,EnemyKind::Drone,EnemyKind::Breaker})
        assert(seen&(1<<int(k)));
    return marksmanSightlines() && ok;
}
} // namespace

int main(int argc,char** argv) {
    decisions();
    flanked();
    lateDraft();
    kitsAndThreats();
    mixedSkills();
    closeQuarters();
    longRoads();
    if(argc==1)return regressions()?0:1;
    const auto number=[](std::string_view s,unsigned& value) {
        const auto end=s.data()+s.size();
        const auto r=std::from_chars(s.data(),end,value);
        return r.ec==std::errc{} && r.ptr==end;
    };
    unsigned count=64,first=24000,delay=0;
    if(argc<=5 && std::string_view(argv[1])=="--sweep" &&
       (argc<3 || (number(argv[2],count) && count>0 && count<=4096)) &&
       (argc<4 || number(argv[3],first)) &&
       (argc<5 || (number(argv[4],delay) && (delay==0 || delay==6 || delay==12 || delay==15))))
        return sweep(count,first,argc==5?int(delay):-1);
    std::fprintf(stderr,"Usage: pilot_tests [--sweep [count (1..4096) [first-seed [delay (0,6,12,15)]]]]\n");
    return 2;
}
