#include "game.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <numbers>

namespace {
using namespace ml;
using Commands=std::array<Input,MaxPlayers>;
constexpr float pi=std::numbers::pi_v<float>;
constexpr Party squad{Diver::Sable,Diver::Sable,Diver::Sable,Diver::Sable};
[[noreturn]] void fail(const char* expr,int line) {
    std::fprintf(stderr,"teamplay_tests.cpp(%d) %s\n",line,expr);
    std::exit(1);
}
#define CHECK(x) do { if (!(x)) fail(#x,__LINE__); } while(false)

Map yard() {
    Map m{};
    m.seed=24017;
    m.tiles.fill(Tile::Asphalt);
    m.spawn={50.5f,50.5f};
    for (auto& room:m.rooms) room={m.spawn,16.f};
    for (auto& site:m.sites) site={m.spawn,8.f};
    return m;
}

struct Trial {
    Map m=yard();
    Sim sim{m,Diver::Sable};
    State& s=sim.state;
    explicit Trial(unsigned mask=3) {
        sim.setRoster(std::uint8_t(mask),0,squad);
        s.enemyCount=s.remaining=s.hazardCount=s.pickupCount=s.reinforcements=0;
        s.wave=s.waveTotal=1;
        for (int i=0;i<MaxPlayers;++i) {
            auto& p=s.players[i];
            if (!p.active) continue;
            p.pos=m.spawn+Vec2{i&1 ? 6.f : -6.f,0};
            p.ultimate=100;
            p.invuln=0;
        }
    }
    Enemy& add(Vec2 at,float hp=1000.f) {
        auto& e=s.enemies[s.enemyCount++];
        ++s.remaining;
        e={};
        e.id=4000+s.enemyCount;
        e.kind=EnemyKind::Elite;
        e.pos=at;
        e.radius=.4f;
        e.hp=e.maxHp=hp;
        e.duration=120.f;
        return e;
    }
    int cues(Reaction kind) const {
        int count=0;
        for (int i=0;i<s.eventCount;++i)
            count+=s.events[i].kind==EventKind::Trigger && s.events[i].value==float(kind);
        return count;
    }
    const Event& cue(Reaction kind) const {
        for (int i=0;i<s.eventCount;++i)
            if (s.events[i].kind==EventKind::Trigger && s.events[i].value==float(kind)) return s.events[i];
        fail("missing team cue",__LINE__);
    }
    // Aim each real Skywire out of the test lane. Only the linked pulse
    // can hit between the two muzzle positions.
    void tick(unsigned press=0) {
        Commands in{};
        for (int i=0;i<MaxPlayers;++i) {
            in[i].aim=i&1 ? 0 : pi;
            in[i].ultimate=(press&(1u<<i))!=0;
        }
        sim.step(in);
    }
    void release(unsigned press) {
        for (int frame=0;frame<15;++frame) tick(frame ? 0 : press);
        int casts=0;
        for (int i=0;i<s.eventCount;++i) casts+=s.events[i].kind==EventKind::Ultimate;
        CHECK(casts==std::popcount(press));
    }
    Player& down(int slot=0) {
        auto& p=s.players[slot];
        p.hp=0;
        p.action=Action::Down;
        p.vel={};
        p.yaw=-1.3f;
        return p;
    }
    void zap(float aim=0,bool helping=false) {
        Commands in{};
        in[0].attack=true;
        in[0].aim=aim;
        in[1].interact=helping;
        sim.step(in);
    }
};

void patrolTeam() {
    Trial t;
    t.s.phase=RunPhase::Travel;t.s.wave=0;t.s.room=1;
    t.m.rooms[1].center=t.m.spawn+Vec2{30.f,0.f};
    const auto& enemy=t.add(t.m.spawn);
    Commands call{};
    call[0].callRoute=call[1].callRoute=true;
    call[0].aim=0;call[1].aim=pi;
    t.sim.step(call);
    CHECK(t.s.focusOrder.target==enemy.id && !t.s.grid.calls);
    call[0].aim=pi;call[1].callRoute=false;
    t.sim.step(call);
    CHECK(t.s.focusOrder.target==enemy.id && t.s.grid.calls);
    t.release(3);
    CHECK(t.cues(Reaction::Link)==1 && enemy.hp==896);
    t.down();
    CHECK(droneActive(t.s,0));
    t.zap();
    CHECK(t.cues(Reaction::Drone)==1 && enemy.hp<896);
    Trial r;
    r.s.phase=RunPhase::Travel;r.s.room=1;r.s.wave=0;
    r.m.rooms[1].center=r.m.spawn+Vec2{30.f,0.f};
    r.add(r.m.spawn);
    r.s.players[1].level=2;
    r.sim.setRoster(1,0,squad,0,2);
    r.sim.setRoster(3,2,squad);
    CHECK(r.s.players[1].invuln>=1.09f);
    r.s.players[1].invuln=0;
    r.sim.setRoster(1,0,squad,0,2);
    r.sim.setRoster(3,2,squad);
    CHECK(r.s.players[1].invuln==0);
}

void releaseWindow() {
    for (int gap:{0,1,linkWindowTicks-1,linkWindowTicks,linkWindowTicks+1}) {
        Trial t;
        const auto& enemy=t.add(t.m.spawn);
        const auto& first=t.s.players[0];
        const auto& last=t.s.players[1];
        for (int frame=0;frame<gap+15;++frame) {
            t.tick((frame==0?1u:0u)|(frame==gap?2u:0u));
            if (frame<14) CHECK(first.castingUltimate && !first.linkTicks);
            if (frame==14 && gap) CHECK(first.linkTicks==linkWindowTicks);
            if (frame<gap+14) CHECK(!t.cues(Reaction::Link) && enemy.hp==1000);
        }
        CHECK(!first.ultimate && !last.ultimate);
        CHECK(!first.linkTicks && !last.castingUltimate);
        if (gap<=linkWindowTicks) {
            CHECK(!last.linkTicks && enemy.hp==896 && t.cues(Reaction::Link)==1);
            const auto& ev=t.cue(Reaction::Link);
            CHECK(ev.from==first.pos && ev.to==last.pos && ev.slot==1 && !ev.id);
        } else CHECK(last.linkTicks==linkWindowTicks && enemy.hp==1000 && !t.cues(Reaction::Link));
    }
    Trial solo(1);
    solo.add(solo.m.spawn);
    solo.release(1);
    CHECK(!solo.s.players[0].linkTicks && !solo.cues(Reaction::Link));
}

void footprints() {
    Trial t;
    const Vec2 a=t.s.players[0].pos;
    const auto& centre=t.add(t.m.spawn);
    const auto& overlap=t.add(a+Vec2{1,0});
    const auto& flare=t.add(a+Vec2{.8f,-2.3f});
    const auto& off=t.add(t.m.spawn+Vec2{0,2.1f});
    const auto& hidden=t.add(a+Vec2{.8f,2.3f});
    t.m.tiles[51*MapSize+44]=Tile::Block;
    CHECK(!t.m.clearSegment(a,hidden.pos));
    t.release(3);
    CHECK(centre.hp==896 && overlap.hp==896 && flare.hp==896);
    CHECK(off.hp==1000 && hidden.hp==1000);

    Trial wall;
    const auto& covered=wall.add(wall.m.spawn+Vec2{2,0});
    wall.m.tiles[50*MapSize+50]=Tile::Block;
    wall.release(3);
    CHECK(covered.hp==1000 && !wall.cues(Reaction::Link));
    CHECK(wall.s.players[0].linkTicks==90 && wall.s.players[1].linkTicks==90);

    Trial crowded;
    for (int i=0;i<MaxEnemies;++i) crowded.add(crowded.m.spawn).id=8000-i;
    crowded.release(3);
    CHECK(crowded.cues(Reaction::Link)==1);
    for (int i=0;i<MaxEnemies;++i)
        CHECK(crowded.s.enemies[i].hp==(i>=MaxEnemies-12 ? 896 : 1000));

    Trial four(15);
    const auto& target=four.add(four.m.spawn);
    four.release(15);
    CHECK(target.hp==792 && four.cues(Reaction::Link)==2);
    for (const auto& p:four.s.players) CHECK(!p.ultimate && !p.linkTicks);

    Trial payout;
    for (int i=0;i<12;++i) payout.add(payout.m.spawn,35);
    payout.add(payout.m.spawn+Vec2{0,8});
    payout.release(3);
    CHECK(payout.s.remaining==1 && payout.s.players[1].kills==12);
    CHECK(!payout.s.players[1].ultimate && !payout.s.players[0].ultimate);
}

void lifetime() {
    Trial leave;
    leave.add(leave.m.spawn);
    leave.release(2);
    CHECK(leave.s.players[1].linkTicks==90);
    leave.sim.setRoster(1,0,squad,0,2);
    leave.sim.setRoster(3,2,squad);
    CHECK(!leave.s.players[1].linkTicks);
    leave.release(1);
    CHECK(!leave.cues(Reaction::Link));
    leave.s.phase=RunPhase::Travel;
    leave.tick();
    CHECK(!leave.s.players[0].linkTicks);

    Trial clear;
    clear.add(clear.m.spawn);
    clear.release(1);
    clear.s.enemyCount=clear.s.remaining=0;
    clear.tick();
    CHECK(!clear.s.players[0].linkTicks);

    Trial pick(7);
    pick.add(pick.m.spawn);
    pick.s.players[0].linkTicks=45;
    pick.s.players[1].linkTicks=70;
    pick.release(4);
    CHECK(pick.cues(Reaction::Link)==1 && pick.cue(Reaction::Link).from==pick.s.players[1].pos);
    CHECK(pick.s.players[0].linkTicks==30 && !pick.s.players[1].linkTicks && !pick.s.players[2].linkTicks);
}

void companions() {
    Trial t(1);
    t.sim.setBots(2);
    auto& p=t.s.players[0];
    p.chain=2;
    p.pos=t.m.spawn-Vec2{4,0};
    t.add(t.m.spawn,10000);
    int bots=0;
    for (int i=1;i<MaxPlayers;++i) if (t.s.bots&(1u<<i)) {
        auto& bot=t.s.players[i];
        bot.pos=p.pos+Vec2{0,i==2?-1.f:1.f};
        bot.ultimate=100;
        ++bots;
    }
    CHECK(bots==2);
    int released=0;
    for (int n=0;n<42;++n) {
        t.tick();
        CHECK(!t.cues(Reaction::Link));
        for (int i=0;i<t.s.eventCount;++i) released+=t.s.events[i].kind==EventKind::Ultimate;
    }
    CHECK(released==2);
    t.release(1);
    CHECK(t.cues(Reaction::Link)==1 && t.cue(Reaction::Link).slot==0);
    CHECK(!p.linkTicks);
}

void droneControl() {
    Trial t;
    auto& p=t.down();
    p.ultimate=13;
    p.boons=1u<<unsigned(Boon::Execute);
    const auto body=p.pos;
    auto& target=t.add(body+Vec2{6,0});
    target.hp=8;
    auto& off=t.add(body+Vec2{3,2});
    auto& far=t.add(body+Vec2{12.01f,0});
    CHECK(droneActive(t.s,0) && !droneActive(t.s,1));
    t.zap(std::numeric_limits<float>::quiet_NaN());
    CHECK(!t.cues(Reaction::Drone));
    t.zap(pi);
    CHECK(!t.cues(Reaction::Drone));
    t.zap();
    const auto ev=t.cue(Reaction::Drone);
    CHECK(ev.from==body && ev.to==target.pos && ev.slot==0 && ev.id==target.id);
    CHECK(target.hp==2 && target.corrupted>.8f && off.hp==1000 && far.hp==1000);
    for (int tick=1;tick<=54;++tick) {
        t.zap();
        CHECK(t.cues(Reaction::Drone)==int(tick%27==0));
        CHECK(p.pos==body && p.yaw==-1.3f && p.action==Action::Down && p.hp==0);
        CHECK(!p.kills && p.ultimate==13 && !p.revive && !t.s.kills);
    }
    CHECK(target.hp==1 && t.s.remaining==3);
    target.hp=.25f;
    target.corrupted=2;
    for (int tick=0;tick<27;++tick) t.zap();
    CHECK(target.hp==.25f && target.corrupted>1.5f);

    Trial aim;
    const auto origin=aim.down().pos;
    const auto& blocked=aim.add(origin+Vec2{5,0});
    auto& visible=aim.add(origin+Vec2{0,7});
    auto& tied=aim.add(visible.pos);
    tied.id=3000;
    aim.m.tiles[50*MapSize+46]=Tile::Block;
    aim.zap();
    CHECK(!aim.cues(Reaction::Drone) && blocked.hp==1000);
    aim.zap(pi*.5f);
    CHECK(aim.cue(Reaction::Drone).id==tied.id && tied.hp==994 && visible.hp==1000);

    Trial armoured;
    auto& boss=armoured.add(armoured.m.spawn);
    boss.kind=EnemyKind::Boss;
    armoured.s.room=RoomCount-1;
    armoured.s.depth=4;
    armoured.s.grid.taken=8;
    armoured.down();
    armoured.zap();
    CHECK(boss.hp==997 && !boss.corrupted);
}

void rescue() {
    Trial t;
    auto& casualty=t.down();
    auto& rescuer=t.s.players[1];
    rescuer.pos=casualty.pos+Vec2{0,1.8f};
    auto& target=t.add(t.m.spawn);
    int shots=0;
    for (int tick=0;tick<48;++tick) {
        t.zap(0,true);
        shots+=t.cues(Reaction::Drone);
    }
    CHECK(casualty.action==Action::Idle && casualty.hp>0 && !casualty.revive);
    CHECK(!droneActive(t.s,0) && shots==2 && target.hp==988);
    t.zap();
    CHECK(!t.cues(Reaction::Drone) && casualty.action==Action::Attack);

    Trial wipe;
    wipe.down(0);
    wipe.down(1);
    const auto& foe=wipe.add(wipe.m.spawn);
    wipe.zap();
    CHECK(wipe.s.phase==RunPhase::Defeat && !wipe.cues(Reaction::Drone) && foe.hp==1000);

    Trial helper(1);
    helper.sim.setBots(1);
    helper.add(helper.m.spawn);
    helper.down(3);
    CHECK(!droneActive(helper.s,3));
    Commands in{};
    in[3].attack=true;
    helper.sim.step(in);
    CHECK(!helper.cues(Reaction::Drone));
}

void dedicatedCrew() {
    // A dedicated match can have no seat zero. Both decisions must follow
    // the actual remote input owner, even with holes in the roster.
    Trial t(1);
    t.sim.setRemoteRoster(12,0,squad);
    auto& first=t.s.players[2];
    auto& second=t.s.players[3];
    first.pos=t.m.spawn-Vec2{6,0};
    second.pos=t.m.spawn+Vec2{6,0};
    first.ultimate=second.ultimate=100;
    const auto& e=t.add(t.m.spawn);
    t.release(12);
    CHECK(t.cue(Reaction::Link).slot==3 && e.hp==896);
    for (int n=0;n<25;++n) t.tick();
    t.down(2);
    Commands in{};
    in[2].attack=true;
    in[3].attack=true;
    in[3].aim=pi;
    t.sim.step(in);
    CHECK(t.cue(Reaction::Drone).slot==2 && e.hp==890);
    // A teammate really gains the normal 16% vulnerability on their shot.
    for (int n=0;n<5;++n) {
        in[2].attack=in[3].attack=false;
        t.sim.step(in);
    }
    CHECK(std::abs(e.hp-(890.f-28.f*1.16f))<.001f);
}
} // namespace

int main() {
    patrolTeam();
    releaseWindow();
    footprints();
    lifetime();
    companions();
    droneControl();
    rescue();
    dedicatedCrew();
    std::puts("Team play: paired releases, bounded pulses, cover, disconnect, drone controls and rescue passed.");
}
