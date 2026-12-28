#include "game.hpp"
#include "pilot.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numbers>
#include <string_view>
#include <vector>

namespace {
using namespace ml;
using Commands = std::array<Input,MaxPlayers>;
using enum RunPhase;
constexpr float pi = std::numbers::pi_v<float>;

[[noreturn]] void fail(const char* expression, int line) {
    std::cerr << "sim_tests.cpp(" << line << "): " << expression << '\n';
    std::exit(1);
}
#define CHECK(test) do { if (!(test)) fail(#test,__LINE__); } while(false)
bool close(float a, float b, float tolerance=0.001f) { return std::abs(a-b)<tolerance; }
bool finite(Vec2 p) { return std::isfinite(p.x) && std::isfinite(p.z); }
int count(const State& s, EventKind wanted) {
    int n = 0;
    for (int i=0; i<s.eventCount; ++i) if (s.events[i].kind==wanted) ++n;
    return n;
}

Map range() {
    Map m;
    m.tiles.fill(Tile::Asphalt);
    m.spawn = {20,20};
    for (int i=0; i<RoomCount; ++i) m.rooms[i] = {{20+16*float(i),20},10};
    return m;
}

// A static target on an empty test range makes individual attack timings
// observable. Run-throughs below use normal generated maps and only Input.
Enemy& dummy(Sim& sim, Vec2 at, float hp=1000, int index=0) {
    State& s = sim.state;
    s.reinforcements = 0;
    s.enemyCount = s.remaining = index+1;
    Enemy& e = s.enemies[index];
    e = {};
    e.id = 1000+index;
    e.pos = at;
    e.hp = e.maxHp = hp;
    e.kind = EnemyKind::Elite;
    e.radius = 0.5f;
    e.duration = 300.0f;
    return e;
}

void checkState(const Map& m, const State& s) {
    CHECK(s.room>=0 && s.room<RoomCount);
    CHECK(s.waveTotal>0 && s.waveTotal<=3 && s.wave>=0 && s.wave<=s.waveTotal);
    CHECK(s.enemyCount>=0 && s.enemyCount<=MaxEnemies);
    CHECK(s.eventCount>=0 && s.eventCount<=MaxEvents);
    CHECK(s.hazardCount>=0 && s.hazardCount<=MaxHazards);
    CHECK(s.pickupCount>=0 && s.pickupCount<=MaxPickups);
    CHECK(finite(s.objective));
    for (const Player& p : s.players) {
        if (!p.active) continue;
        CHECK(validDiver(p.diver) && p.charge<=3);
        CHECK(p.diver!=Diver::Vesper || p.charge==0);
        CHECK(p.diver!=Diver::Rook || p.combo!=2);
        CHECK(finite(p.pos) && finite(p.vel) && std::isfinite(p.yaw));
        CHECK(m.walkable(p.pos));
        CHECK(p.hp>=0 && p.hp<=p.maxHp);
        CHECK(p.energy>=0 && p.energy<=p.maxEnergy);
        CHECK(p.combo>=0 && p.combo<=2 && p.phase>=0 && p.phase<=1);
        CHECK(p.chain>=0 && p.chain<0.35f);
        CHECK(p.dashCd>=0 && p.castCd>=0 && p.invuln>=0);
        CHECK(p.level==1+std::popcount(p.boons));
        CHECK(p.revive>=0 && p.revive<=1);
        CHECK((p.hp<=0)==(p.action==Action::Down));
        if (p.choosing) {
            CHECK(s.phase==Choice);
            for (int j=0; j<3; ++j) {
                const Boon b = p.choices[j];
                CHECK(b<Boon::Count && (p.boons & (1u<<unsigned(b)))==0);
                CHECK(*boonName(b) && *boonDescription(b));
                for (int k=0; k<j; ++k) CHECK(p.choices[k]!=b);
            }
        }
    }
    int live = 0;
    for (int i=0; i<s.enemyCount; ++i) {
        const Enemy& e = s.enemies[i];
        CHECK(e.id!=0 && e.radius>0 && e.hp>=0 && e.hp<=e.maxHp+1e-3f);
        CHECK(e.phase>=0 && e.phase<=1 && e.stage>=0 && e.stage<=2);
        CHECK(e.hurt>=0 && e.hurt<=0.13f);
        CHECK(finite(e.pos) && finite(e.vel) && finite(e.target) && std::isfinite(e.yaw));
        CHECK(m.walkable(e.pos,e.radius));
        CHECK((e.hp<=0)==(e.action==EnemyAction::Dead));
        if (e.hp>0) ++live;
        for (int j=0; j<i; ++j) CHECK(e.id!=s.enemies[j].id);
    }
    CHECK(live==s.remaining);
    for (int i=0; i<s.hazardCount; ++i) {
        const Hazard& h = s.hazards[i];
        CHECK(h.id!=0 && h.radius>0 && h.duration>0 && h.phase>=0 && h.phase<1);
        CHECK(finite(h.pos) && finite(h.to) && finite(h.vel));
    }
    for (int i=0; i<s.eventCount; ++i) {
        const Event& event = s.events[i];
        CHECK(finite(event.from) && finite(event.to) && std::isfinite(event.value));
        CHECK(event.slot>=-1 && event.slot<MaxPlayers);
    }
}

void swordWindows() {
    const Map m = range();
    Sim sim(m);
    auto& s = sim.state;
    auto& p = s.players[0];
    auto& e = dummy(sim,m.spawn+Vec2{3.60f,0});
    Commands input{};
    input[0].attack = true;
    std::array<int,3> contacts{};
    int swings = 0;
    for (int frame=0; frame<84; ++frame) {
        sim.step(input);
        checkState(m,s);
        swings += count(s,EventKind::Swing);
        if (count(s,EventKind::Hit)>0) {
            CHECK(p.action==Action::Attack && count(s,EventKind::Hit)==1);
            CHECK(p.phase>=0.19f && p.phase<=0.70f);
            ++contacts[p.combo];
        }
    }
    CHECK(swings==3 && contacts[0]==1 && contacts[1]==1 && contacts[2]==1);
    CHECK(close(e.hp,1000-29-34-52));
    CHECK(close(p.chain,0.34f) && p.action==Action::Idle && p.combo==2);
    for (int frame=0; frame<22; ++frame) sim.step({});
    CHECK(p.chain==0);
    sim.step(input);
    CHECK(p.combo==0 && p.action==Action::Attack);

    Sim behind(m);
    dummy(behind,m.spawn-Vec2{1.8f,0});
    behind.step(input);
    for (int frame=0; frame<24; ++frame) behind.step({});
    CHECK(behind.state.enemies[0].hp==1000);
    auto wall = range();
    for (int z=0; z<MapSize; ++z) wall.tiles[z*MapSize+21]=Tile::Ruin;
    Sim blocked(wall);
    dummy(blocked,m.spawn+Vec2{3,0});
    for (int frame=0; frame<84; ++frame) {
        blocked.step(input);
        checkState(wall,blocked.state);
    }
    CHECK(blocked.state.enemies[0].hp==1000 && blocked.state.players[0].pos.x<21);
}

// A rail reports its straight endpoint even on a miss. A piston reports
// where it hit the road. These events are the renderer's contact contract.
const Event& one(const State& s, EventKind kind) {
    CHECK(count(s,kind)==1);
    for (int i=0; i<s.eventCount; ++i) if (s.events[i].kind==kind) return s.events[i];
    fail("Expected contact",__LINE__);
}

void diverSeats() {
    const Map m = range();
    Sim sim(m,Diver::Rook);
    auto& s = sim.state;
    Party roster{Diver::Sable,Diver::Sable,Diver::Rook,Diver::Vesper};
    sim.setRoster(3,0,roster);
    // A host never replaces its own kit with a guest's announcement.
    CHECK(s.players[0].diver==Diver::Rook && s.players[0].maxHp==145);
    Player& guest = s.players[1];
    CHECK(guest.diver==Diver::Sable && guest.maxHp==78 && guest.reach==10.5f);
    guest.hp=39; guest.charge=2;
    roster[1]=Diver::Rook;
    sim.setRoster(7,0,roster);
    CHECK(s.players[2].diver==Diver::Rook && guest.diver==Diver::Sable);
    sim.setRoster(5);
    sim.setRoster(7,2,roster);
    CHECK(guest.diver==Diver::Sable && guest.hp==39 && guest.charge==2);
    sim.setRoster(5);
    sim.setRoster(7,0,roster);
    CHECK(guest.diver==Diver::Rook && guest.hp==145 && guest.charge==0);
    sim.setRemoteRoster(15,0,roster);
    CHECK(s.players[0].diver==Diver::Sable && s.players[0].maxHp==78);
    s.players[0].charge=3;
    sim.setRemoteRoster(14);
    sim.setRemoteRoster(15,1);
    CHECK(s.players[0].diver==Diver::Sable && s.players[0].charge==3);
    sim.setRemoteRoster(14);
    s.tick+=60*60;
    roster[0]=Diver::Rook;
    sim.setRemoteRoster(15,1,roster);
    CHECK(s.players[0].diver==Diver::Rook && s.players[0].charge==0);
    checkState(m,s);
}

void hammerCombo() {
    const Map m = range();
    Sim sim(m,Diver::Rook);
    auto& s = sim.state;
    const auto& p = s.players[0];
    dummy(sim,m.spawn+Vec2{2.6f,-.65f});
    dummy(sim,m.spawn+Vec2{2.6f,.65f},1000,1);
    dummy(sim,m.spawn-Vec2{2.4f,0},1000,2);
    Commands input{};
    input[0].attack = true;
    input[0].element = 1; // Fire avoids chaining to the control behind us.
    int sweeps=0, slams=0;
    for (int t=0; t<90; ++t) {
        sim.step(input);
        checkState(m,s);
        if (!count(s,EventKind::Hit)) continue;
        if (p.combo==0) {
            CHECK(p.phase>=.29f && p.phase<.64f && p.charge==1);
            sweeps+=count(s,EventKind::Hit);
        } else {
            const auto& strike = one(s,EventKind::Quake);
            CHECK(p.phase>=.47f && p.phase<.50f && p.charge==2);
            CHECK(strike.id==0 && close(strike.value,2.8f));
            CHECK(close(strike.to.x,p.pos.x+2.05f) && close(strike.to.z,p.pos.z));
            ++slams;
        }
    }
    CHECK(sweeps==2 && slams==1 && s.enemies[2].hp==1000);
    CHECK(close(p.pos.x,m.spawn.x+1.32f));
    CHECK(p.action==Action::Idle && p.combo==1 && p.charge==2);
    sim.step(input);
    CHECK(p.combo==0);
}

void firingLine() {
    const Map m = range();
    Sim sim(m,Diver::Sable);
    auto& s = sim.state;
    const auto& p = s.players[0];
    // Deliberately insert the far target first.
    dummy(sim,m.spawn+Vec2{8,0});
    const auto& near = dummy(sim,m.spawn+Vec2{4,0},1000,1);
    dummy(sim,m.spawn+Vec2{6,2},1000,2);
    Commands input{};
    input[0].attack=true;
    input[0].element=1;
    int shots=0;
    for (int t=0; t<65; ++t) {
        sim.step(input);
        checkState(m,s);
        CHECK(!count(s,EventKind::Swing));
        if (!count(s,EventKind::Rail)) continue;
        const Event& e=one(s,EventKind::Rail);
        CHECK(e.id==near.id && e.from==p.pos && e.value==(shots==2 ? 1 : 0));
        if (shots<2) {
            CHECK(p.phase>=.20f && p.phase<.26f && p.combo==shots);
            CHECK(e.to.x<m.spawn.x+6 && count(s,EventKind::Hit)==1 && s.enemies[0].hp==1000);
        } else {
            CHECK(p.phase>=.30f && p.phase<.34f && p.combo==2);
            CHECK(close(e.to.x,m.spawn.x+p.reach) && count(s,EventKind::Hit)==2);
            CHECK(s.enemies[0].hp<1000);
        }
        CHECK(p.charge==++shots);
    }
    CHECK(shots==3 && s.enemies[2].hp==1000);

    // A strafe can line up a shot after the trigger was pressed.
    Sim moving(m,Diver::Sable);
    const auto& shooter=moving.state.players[0];
    dummy(moving,m.spawn+Vec2{0,6});
    input[0].move={1,0};
    moving.step(input);
    input[0].aim=pi*.5f;
    for (int t=1;t<4;t++) moving.step(input);
    const auto& rail=one(moving.state,EventKind::Rail);
    CHECK(rail.id==1000 && close(rail.to.x,shooter.pos.x));
    CHECK(close(shooter.vel.x,diverWalk(Diver::Sable)*.86f) && shooter.stride>.3f);
}

void weaponPowers() {
    const Map m = range();
    for (auto d : {Diver::Rook,Diver::Sable}) for (int cells=0; cells<=3; ++cells) {
        Sim sim(m,d);
        auto& s=sim.state;
        auto& p=s.players[0];
        p.charge=std::uint8_t(cells);
        const bool rifle=d==Diver::Sable;
        auto& body=dummy(sim,m.spawn+Vec2{rifle ? 11.f : 3.f,0});
        Commands input{};
        input[0].cast=true;
        int releases=0;
        for (int t=0;t<60;t++) {
            sim.step(input);
            input={};
            checkState(m,s);
            if (t==0) CHECK(p.energy==60 && p.castCd==diverCastCd(d));
            if (!releases && p.phase<diverCastPhase(d)) {
                CHECK(body.hp==1000 && p.charge==cells);
                continue;
            }
            CHECK(p.charge==0);
            const EventKind kind=rifle ? EventKind::Rail : EventKind::Quake;
            if (!count(s,kind)) continue;
            const auto& blast=one(s,kind);
            CHECK(blast.slot==0 && p.phase>=diverCastPhase(d));
            CHECK(p.phase<diverCastPhase(d)+TickDt/p.duration+.0001f);
            if (rifle) {
                CHECK(blast.value==2+cells && blast.id==body.id);
                CHECK(close(blast.to.x,p.pos.x+12.5f));
                CHECK(close(body.hp,1000-(78.f+25.f*cells)));
            } else {
                CHECK(blast.id==1u+unsigned(cells) && close(blast.value,3.55f+.65f*cells));
                CHECK(close(blast.to.x,p.pos.x+2.05f));
                CHECK(close(body.hp,1000-(90.f+31.f*cells)));
            }
            ++releases;
        }
        CHECK(releases==1);
    }
}

void diverObstacles() {
    Map m=range();
    for (int z=0;z<MapSize;z++) m.tiles[z*MapSize+21]=Tile::Block;
    for (auto d : {Diver::Rook,Diver::Sable}) {
        Sim sim(m,d);
        auto& s=sim.state;
        const auto& target=dummy(sim,m.spawn+Vec2{3,0});
        Commands input{};
        input[0].attack=true;
        input[0].aim=.17f;
        input[0].element=1;
        int stops=0;
        for (int t=0;t<190;t++) {
            input[0].cast=t==91;
            sim.step(input);
            checkState(m,s);
            CHECK(target.hp==1000 && s.players[0].charge==0);
            for (int n=0;n<s.eventCount;n++) {
                const auto& e=s.events[n];
                if (e.kind!=EventKind::Rail && e.kind!=EventKind::Quake) continue;
                CHECK(e.to.x<21 && e.to.x>20.99f && m.clearSegment(e.from,e.to));
                CHECK(close(yaw(e.to-e.from),.17f,.002f));
                ++stops;
            }
        }
        CHECK(stops>=2);
    }
}

void diverImprints() {
    const Map m=range();
    for (auto d : {Diver::Rook,Diver::Sable}) {
        const bool hammer=d==Diver::Rook;
        for (bool ghost : {false,true}) {
            Sim sim(m,d);
            auto& s=sim.state;
            auto& p=s.players[0];
            p.invuln=0;
            const auto& target=dummy(sim,m.spawn+Vec2{2,0});
            if (ghost) { p.boons=1u<<unsigned(Boon::GhostBlade); ++p.level; }
            Commands input{};
            input[0].dash=true;
            sim.step(input);
            CHECK(close(p.invuln,diverDashTime(d)+.06f) && p.dashCd==diverDashCd(d));
            for (int t=1; t<16; ++t) sim.step({});
            CHECK(p.action==Action::Idle && close(p.pos.x,m.spawn.x+diverDashDistance(d)));
            CHECK(target.hp==1000-(hammer ? 14 : 0)-(ghost ? 33 : 0) && p.charge==0);
            checkState(m,s);
        }
        for (int elem=0; elem<3; ++elem) {
            Sim sim(m,d);
            auto& s=sim.state;
            auto& p=s.players[0];
            p.boons=(1u<<unsigned(Boon::HighVoltage))|(1u<<unsigned(Boon::HeatSink));
            p.level=3; p.charge=3; p.hp-=10;
            const auto& target=dummy(sim,m.spawn+Vec2{3,0});
            Commands input{};
            input[0].element=std::int8_t(elem);
            input[0].cast=true;
            sim.step(input);
            CHECK(close(p.castCd,diverCastCd(d)*.7f));
            for (int t=1; t<30 && p.charge; ++t) sim.step({});
            CHECK(p.charge==0 && close(target.hp,1000-(hammer ? 183.f : 153.f)*1.45f));
            CHECK(s.hazardCount==(hammer && elem!=0 ? 1 : 0));
            if (elem==1) CHECK(target.burning>0);
            if (elem==2) CHECK(target.corrupted>0 && p.hp>p.maxHp-10);
            checkState(m,s);
        }
    }
}

void powers() {
    Map m = range();
    for (int elem=0; elem<3; ++elem) {
        Sim sim(m);
        auto& s = sim.state;
        auto& p = s.players[0];
        dummy(sim,m.spawn+Vec2{3.6f,0});
        Commands in{};
        in[0].cast = true;
        in[0].element = std::int8_t(elem);
        int releases = 0;
        for (int t=0; t<60; ++t) {
            sim.step(in);
            in = {};
            checkState(m,s);
            releases += count(s,EventKind::Cast);
            if (t==0) CHECK(p.energy==60 && p.castCd==5 && p.action==Action::Cast);
            if (t<14) CHECK(s.enemies[0].hp==1000);
            if (t==14) CHECK(count(s,EventKind::Cast)==1 && s.enemies[0].hp<1000);
        }
        CHECK(releases==1);
        if (elem==0) CHECK(s.hazardCount==0 && close(s.enemies[0].hp,931));
        if (elem==1) CHECK(s.hazardCount==1 && s.enemies[0].burning>0);
        if (elem==2) CHECK(s.hazardCount==1 && s.enemies[0].corrupted>0);
        CHECK(p.castCd>3.9f && p.hp==100);
    }

    Sim link(m);
    dummy(link,m.spawn+Vec2{2.7f,0});
    dummy(link,m.spawn+Vec2{6.0f,0},1000,1);
    dummy(link,m.spawn+Vec2{9.5f,0},1000,2);
    Commands in{};
    in[0].attack = true;
    int hops = 0;
    for (int t=0; t<24; ++t) {
        link.step(in);
        hops += count(link.state,EventKind::Chain);
    }
    CHECK(hops==2 && link.state.enemies[2].hp<1000);

    Sim locked(m);
    dummy(locked,m.spawn+Vec2{2,0});
    locked.step(in);
    in = {};
    in[0].element = 1;
    locked.step(in);
    CHECK(locked.state.players[0].element==Element::Arc);
    for (int t=0; t<22; ++t) locked.step({});
    CHECK(locked.state.players[0].element==Element::Fire);

    Sim dash(m);
    dummy(dash,m.spawn+Vec2{2,0});
    auto& p = dash.state.players[0];
    p.invuln = 0;
    in = {};
    in[0].dash = true;
    in[0].move = {14,0};
    dash.step(in);
    for (int t=0; t<11; ++t) dash.step({});
    CHECK(close(p.pos.x,m.spawn.x+4.25f));
    CHECK(p.dashCd>1.0f && p.invuln>0 && p.action==Action::Idle);
    dash.step(in);
    CHECK(p.action!=Action::Dash);
}

void choicesAndCoop() {
    const auto m = range();
    Sim sim(m);
    sim.setRoster(0xff);
    auto& s = sim.state;
    CHECK(s.players[3].active);
    const float scaled = s.enemies[0].maxHp;
    sim.setRoster(1);
    CHECK(s.enemies[0].maxHp<scaled && !s.players[3].active);
    sim.setRoster(3);
    s.wave = s.waveTotal;
    dummy(sim,m.spawn+Vec2{3,0},1);
    Commands in{};
    in[0].attack = true;
    for (int t=0; t<100 && s.phase!=Choice; ++t) sim.step(in);
    CHECK(s.phase==Choice && s.kills==1);
    in = {};
    in[0].choice = 7; // 3..5 Redline, 6 redraws the hand
    sim.step(in);
    CHECK(s.players[0].choosing);
    in[0].choice = 1;
    sim.step(in);
    CHECK(s.players[0].level==2 && s.players[1].choosing && s.phase==Choice);
    sim.setRoster(1);
    sim.step({});
    CHECK(s.phase==Travel && s.room==1 && s.wave==0);
    sim.setRoster(9);
    CHECK(s.players[3].active && s.players[3].level==2);
    auto& friend3 = s.players[3];
    friend3.action = Action::Down;
    friend3.hp = 0;
    for (int frame=0; frame<96; ++frame) sim.step({});
    CHECK(friend3.hp>0 && friend3.invuln>0 && friend3.action==Action::Idle);
    checkState(m,s);
}

void seatLifetime() {
    const auto m = range();
    Sim sim(m);
    auto& s = sim.state;
    sim.setRoster(3);
    dummy(sim,m.spawn+Vec2{7,0});
    Player& p = s.players[1];
    const Vec2 origin = p.pos;
    s.tick = std::numeric_limits<std::uint32_t>::max()-17;
    p.hp = 34;
    p.energy = 29;
    p.kills = 11;
    p.element = Element::Fire;
    p.castCd = 4;
    p.dashCd = 1;
    p.invuln = 0.25f;
    p.action = Action::Attack;
    p.phase = 0.31f;
    p.duration = 0.40f;
    sim.setRoster(1);
    CHECK(!p.active && !p.choosing && p.kills==0 && p.boons==0);
    for (int t=0; t<30; ++t) sim.step({});
    sim.setRoster(3,2);
    CHECK(p.active && p.hp==34 && p.energy==29 && p.kills==11 && p.pos==origin);
    CHECK(p.action==Action::Idle && p.phase==0 && p.invuln==0);
    CHECK(close(p.castCd,3.5f) && close(p.dashCd,0.5f));
    sim.step({});
    CHECK(p.element==Element::Fire && count(s,EventKind::Swing)==0);
    sim.setRoster(1);
    for (int t=0; t<3599; ++t) sim.step({});
    sim.setRoster(3,2);
    CHECK(p.hp==34 && p.kills==11 && p.castCd==0 && p.dashCd==0);
    sim.setRoster(1);
    for (int t=0; t<3600; ++t) sim.step({});
    sim.setRoster(3,2);
    CHECK(p.hp==100 && p.kills==0 && p.element==Element::Arc);

    // No bit, wrong seat, new occupant, or a matching seed on a new run
    // must never bring back a previous player's counter.
    p.kills = 17;
    sim.setRoster(1);
    sim.setRoster(5,6);
    CHECK(s.players[2].active && s.players[2].kills==0);
    sim.setRoster(3);
    CHECK(p.kills==0);
    p.kills = 2;
    sim.setRoster(1);
    sim.setRoster(3,2);
    CHECK(p.kills==2);
    sim.setRoster(1);
    Sim restart(m);
    restart.setRoster(3,2);
    CHECK(restart.state.players[1].kills==0);
}

// Finish only the last pack of a test sector. Offers, heals, choices and
// travel all use the same transitions as a generated run.
void finishSector(Sim& sim, const Map& m, int slot=0) {
    State& s = sim.state;
    if (s.phase==Travel) {
        for(auto& p:s.players)if(p.active)p.pos=m.rooms[s.room].center;
        sim.step({});
    }
    CHECK(s.phase==Combat);
    s.wave = s.waveTotal;
    dummy(sim,s.players[slot].pos+Vec2{2.9f,0},1);
    Commands in{};
    in[slot].attack = true;
    for (int t=0; t<100 && s.phase!=Choice; ++t) sim.step(in);
    CHECK(s.phase==Choice);
}

void remoteSeats() {
    const auto m = range();
    Sim sim(m);
    auto& s = sim.state;
    sim.setRemoteRoster(0xf0);
    for (const Player& p : s.players) CHECK(!p.active);
    Commands spam{};
    for (Input& in : spam) in.cast = in.attack = in.interact = true;
    const auto gate = s.enemies[0];
    for (int t=0; t<120; ++t) sim.step(spam);
    CHECK(s.tick==0 && s.phase==Combat && s.eventCount==0);
    CHECK(s.enemies[0].pos==gate.pos && s.enemies[0].phase==gate.phase);

    sim.setRemoteRoster(1);
    CHECK(s.players[0].active && s.players[0].pos==m.spawn);
    auto& target = dummy(sim,m.spawn+Vec2{3.6f,0});
    Commands cast{};
    cast[0].element = 1;
    cast[0].cast = true;
    for (int t=0; t<15; ++t) sim.step(cast);
    CHECK(target.burning>0 && s.hazardCount==1);
    const float hp = target.hp;
    const float cd = s.players[0].castCd;
    sim.setRemoteRoster(0xff);
    CHECK(close(target.hp,hp*3.01f) && close(target.maxHp,3010));
    s.players[3].pos = {31,20};
    const Vec2 near = dummy(sim,{32,20},1000,1).pos;
    sim.setRemoteRoster(0xf8);
    CHECK(s.players[3].active && !s.players[0].active && s.objective==near);
    CHECK(close(target.hp,hp) && close(target.maxHp,1000));
    CHECK(target.burning==0 && s.hazardCount==0);
    for (int t=0; t<60; ++t) sim.step(cast); // seat zero is sending stale input
    CHECK(close(target.hp,hp) && s.hazardCount==0 && !s.players[0].active);
    sim.setRemoteRoster(9,1);
    CHECK(s.players[0].element==Element::Fire && close(s.players[0].castCd,cd-1));
    sim.setRemoteRoster(0);
    const auto tick = s.tick;
    for (int t=0; t<3700; ++t) sim.step(spam);
    CHECK(s.tick==tick && s.phase==Combat && s.eventCount==0 && close(target.hp,hp));
    sim.setRemoteRoster(1,1);
    CHECK(s.players[0].element==Element::Fire && close(s.players[0].castCd,cd-1));
    sim.setRemoteRoster(0);
    sim.setRemoteRoster(1);
    CHECK(s.players[0].element==Element::Arc && s.players[0].castCd==0);
    sim.setRemoteRoster(8);
    sim.setRoster(0);
    CHECK(s.players[0].active && !s.players[3].active);
    checkState(m,s);
}

void remoteProgress() {
    const auto m = range();
    Sim sim(m);
    auto& s = sim.state;
    sim.setRemoteRoster(5);
    finishSector(sim,m);
    const auto offer = s.players[2].choices;
    Commands picks{};
    picks[0].choice = 1;
    sim.step(picks);
    const auto build = s.players[0].boons;
    CHECK(build!=0 && !s.players[0].choosing && s.phase==Choice);
    sim.setRemoteRoster(0);
    const auto tick = s.tick;
    for (int t=0; t<1900; ++t) sim.step(picks);
    CHECK(s.phase==Choice && s.tick==tick);
    sim.setRemoteRoster(5,5);
    CHECK(s.players[0].boons==build && !s.players[0].choosing);
    CHECK(s.players[2].choosing && s.players[2].choices==offer);
    sim.setRemoteRoster(4);
    picks[2].choice = 2;
    sim.step(picks);
    CHECK(s.phase==Travel && s.room==1 && count(s,EventKind::Boon)==1);
    finishSector(sim,m,2);
    const auto anchor = s.players[2].pos;
    sim.setRemoteRoster(0);
    sim.setRemoteRoster(1,1);
    CHECK(s.players[0].pos==anchor && s.players[0].boons==build && s.players[0].choosing);
    sim.step(picks);
    CHECK(s.phase==Travel && s.room==2 && s.players[0].level==3);
    sim.setRemoteRoster(0);
    sim.setRemoteRoster(8);
    auto& p = s.players[3];
    CHECK(p.pos==anchor && p.level==3 && p.kills==0);
    CHECK(s.objective==m.pathWaypoint(p.pos,m.rooms[2].center));
    finishSector(sim,m,3);
    sim.setRemoteRoster(0);
    sim.setRemoteRoster(2);
    CHECK(s.players[1].choosing && s.players[1].level==3 && !s.players[0].active);
    checkState(m,s);
}

void remoteDefeat() {
    const auto m = range();
    Sim sim(m);
    auto& s = sim.state;
    sim.setRemoteRoster(9);
    auto& fallen = s.players[3];
    fallen.hp = 0;
    fallen.action = Action::Down;
    fallen.revive = 0.999f;
    const Vec2 pos = fallen.pos;
    sim.setRemoteRoster(8);
    Commands in{};
    in[0].interact = true;
    sim.step(in);
    CHECK(s.phase==Defeat && count(s,EventKind::Defeat)==1 && count(s,EventKind::Revive)==0);
    CHECK(s.events[s.eventCount-1].from==pos && s.events[s.eventCount-1].to==pos);
    checkState(m,s);
}

void remoteRun() {
    const auto m = generateMap(24017);
    for (int seats : {8,14}) {
        Sim sim(m);
        auto& s = sim.state;
        sim.setRemoteRoster(std::uint8_t(seats));
        for (int t=0; t<60*200 && s.phase!=Victory && s.phase!=Defeat; ++t) {
            Commands in{};
            in[0].attack = in[0].cast = in[0].interact = true;
            for (int i=1; i<MaxPlayers; ++i) in[i] = autopilot(s,m,i);
            sim.step(in);
            checkState(m,s);
            CHECK(!s.players[0].active && s.players[0].kills==0);
            for (int i=0; i<s.eventCount; ++i) CHECK(s.events[i].slot!=0);
        }
        CHECK(s.phase==Victory && s.room==RoomCount-1);
    }
}

void seatProgress() {
    const auto m = range();
    Sim sim(m), reference(m);
    auto& s = sim.state;
    Player& p = s.players[1];
    for (Sim* trial : {&sim,&reference}) {
        trial->setRoster(3);
        finishSector(*trial,m);
    }
    p.hp = 21;
    p.energy = 5;
    p.kills = 13;
    const auto cards = p.choices;
    sim.setRoster(1);
    sim.step({});
    sim.setRoster(3,2);
    CHECK(p.choosing && p.choices==cards && p.hp==21 && p.energy==5);
    Commands guestPick{};
    guestPick[1].choice = 1;
    sim.step(guestPick);
    reference.step(guestPick);
    CHECK(!p.choosing && p.level==2 && s.phase==Choice);
    const auto chosen = p.boons;
    const auto hp = p.hp;
    sim.setRoster(1);
    sim.step({});
    sim.setRoster(3,2);
    sim.step(guestPick);
    CHECK(!p.choosing && p.boons==chosen && p.level==2 && p.hp==hp);
    CHECK(count(s,EventKind::Boon)==0);

    // The uninterrupted seat accepts its next first card while the returning
    // seat misses the same sector. The following card roll should match.
    p.hp = 10;
    p.energy = 5;
    p.element = Element::Corruption;
    sim.setRoster(1);
    Commands allPick{};
    allPick[0].choice = allPick[1].choice = 0;
    for (Sim* trial : {&sim,&reference}) {
        trial->step(allPick);
        finishSector(*trial,m);
        trial->step(allPick);
        finishSector(*trial,m);
    }
    CHECK(s.room==2 && s.phase==Choice);
    sim.setRoster(3,2);
    const auto& ref = reference.state.players[1];
    CHECK(p.level==3 && p.choosing && p.boons==ref.boons && (p.boons & chosen)==chosen);
    CHECK(p.choices==ref.choices && p.maxHp==ref.maxHp && p.reach==ref.reach);
    CHECK(p.hp==42 && p.energy==85 && p.kills==13 && p.element==Element::Corruption);
    CHECK(dist(p.pos,s.players[0].pos)<=1.36f && m.walkable(p.pos));
    CHECK(count(s,EventKind::Boon)==0);
    const auto pending = p.choices;
    sim.setRoster(1);
    sim.step(allPick);
    CHECK(s.phase==Travel && s.room==3);
    sim.setRoster(3,2);
    CHECK(p.level==4 && !p.choosing && p.hp==42 && p.energy==85);
    CHECK(p.boons==(ref.boons | (1u<<unsigned(pending[0]))));
    const auto restored = p.boons;
    sim.setRoster(3,2);
    CHECK(p.boons==restored && p.level==4);
    sim.step({});
    CHECK(p.element==Element::Corruption && p.kills==13);
    checkState(m,s);
    sim.setRoster(1);
    sim.setRoster(3);
    CHECK(p.kills==0 && p.level==4 && p.element==Element::Arc);
    CHECK((p.boons & chosen)==0); // The fresh build picks the damage column.
}

void seatRescue() {
    auto m = range();
    for (int z=15; z<=25; ++z) m.tiles[z*MapSize+19] = Tile::Block;
    m.spawn = {21,20};
    Sim sim(m);
    sim.setRoster(3);
    auto& s = sim.state;
    dummy(sim,m.spawn+Vec2{6,0});
    auto& guest = s.players[1];
    guest.hp = 0;
    guest.action = Action::Down;
    guest.pos = {18.75f,20};
    sim.setRoster(1);
    sim.step({});
    sim.setRoster(3,2);
    CHECK(guest.hp==0 && guest.action==Action::Down && guest.revive==0);
    CHECK(dist(guest.pos,m.spawn)<2.5f && m.clearSegment(guest.pos,m.spawn));
    for (int t=0; t<96; ++t) sim.step({});
    CHECK(guest.action==Action::Idle && close(guest.hp,55));
    guest.hp = 0;
    guest.action = Action::Down;
    sim.setRoster(1);
    finishSector(sim,m);
    sim.setRoster(3,2);
    CHECK(guest.choosing && guest.action==Action::Idle && close(guest.hp,71));
    sim.setRoster(1);
    sim.setRoster(3,2);
    CHECK(close(guest.hp,71));
    checkState(m,s);
}

void elementalMastery() {
    const Map m = range();
    for (int miss=0; miss<2; ++miss) {
        Sim sim(m);
        dummy(sim,m.spawn+Vec2{3.6f,0});
        sim.state.players[0].energy = 0;
        int mask = 0;
        int blasts = 0;
        for (int frame=0; frame<84; ++frame) {
            Commands in{};
            in[0].attack = true;
            in[0].element = std::int8_t(frame<24 ? 0 : frame<50 ? 1 : 2);
            if (miss && in[0].element==1) in[0].aim = pi;
            sim.step(in);
            const auto& s = sim.state;
            for (int i=0; i<s.eventCount; ++i) if (s.events[i].kind==EventKind::Blast) {
                mask |= 1<<unsigned(s.events[i].element);
                ++blasts;
            }
        }
        if (miss) CHECK(blasts==0);
        else {
            CHECK(mask==7 && blasts==3);
            CHECK(sim.state.players[0].energy>=42);
        }
    }
}

void telegraphs() {
    const Map m = range();
    for (int mode=0; mode<4; ++mode) {
        Sim sim(m);
        auto& s = sim.state;
        auto& p = s.players[0];
        p.invuln = 0;
        p.energy = 0;
        const bool charge = mode==1;
        const bool dodge = mode==2;
        const bool interrupt = mode==3;
        auto& e = dummy(sim,m.spawn+Vec2{charge ? 5.0f : 1.6f,0},400);
        e.action = EnemyAction::Chase;
        e.kind = charge ? EnemyKind::Elite : interrupt ? EnemyKind::Hound : EnemyKind::Brute;
        e.radius = charge ? 1.08f : interrupt ? 0.48f : 0.83f;
        int tells = 0;
        int perfect = 0;
        int hurt = 0;
        bool dodged = false, struck = false;
        for (int t=0; t<150; ++t) {
            Commands in{};
            if (s.hazardCount>0) {
                const auto& h = s.hazards[0];
                CHECK(h.kind==(charge ? HazardKind::Beam : HazardKind::Slam));
                CHECK(e.action==EnemyAction::Windup && close(e.phase,h.phase));
                CHECK(h.hostile && h.duration==e.duration);
                ++tells;
                if (interrupt) in[0].attack = true;
                if (dodge && !dodged && h.phase>0.962f) {
                    in[0].dash = true;
                    p.castCd = 3;
                    dodged = true;
                }
            }
            sim.step(in);
            checkState(m,s);
            hurt += count(s,EventKind::Hurt);
            for (int j=0; j<s.eventCount; ++j) {
                const Event& event = s.events[j];
                if (event.kind==EventKind::Blast && event.slot==0) ++perfect;
            }
            if (interrupt && e.action==EnemyAction::Stagger) break;
            if (e.action==EnemyAction::Strike) {
                struck = true;
                CHECK(count(s,EventKind::EnemyAttack)==1 && e.phase==0);
                break;
            }
        }
        CHECK(tells>0 && s.hazardCount==0);
        if (interrupt) CHECK(!struck && e.action==EnemyAction::Stagger && hurt==0);
        else if (dodge) {
            CHECK(struck && perfect==1 && p.hp==100 && p.energy>18 && p.castCd<2);
            CHECK(p.dashCd<0.90f && hurt==0);
        } else CHECK(struck && hurt==1 && p.hp==(charge ? 80 : 82));
    }
}

void bossPatterns() {
    auto m = range(); m.seed=24017;
    Sim sim(m);
    auto& s = sim.state;
    auto& boss = dummy(sim,m.spawn+Vec2{3.25f,0},1400);
    boss.kind = EnemyKind::Boss;
    boss.radius = 1.72f;
    boss.action = EnemyAction::Chase;
    s.players[0].invuln = 100;
    int moves = 0;
    bool pool = false;
    for (int f=0; f<1200 && !(moves==15 && pool); ++f) {
        sim.step({});
        checkState(m,s);
        if (boss.action==EnemyAction::Strike && boss.phase==0) {
            moves |= 1<<boss.pattern;
            int bolts = 0;
            bool ring = false;
            for (int i=0; i<s.hazardCount; ++i) {
                if (s.hazards[i].kind==HazardKind::Bolt) ++bolts;
                ring |= s.hazards[i].kind==HazardKind::Shockwave;
                pool |= s.hazards[i].kind==HazardKind::Pool;
            }
            if (boss.pattern==1) CHECK(bolts==5);
            if (boss.pattern==2) CHECK(ring);
        }
    }
    CHECK(moves==15 && pool);
    boss.hp = 900;
    sim.step({});
    CHECK(boss.stage==1 && s.remaining==4);
    boss.hp = 400;
    sim.step({});
    CHECK(boss.stage==2 && s.remaining==7);
}

void themedChoir() {
    for(unsigned seed=24018;seed<=24020;++seed) {
        auto m=range();m.seed=seed;
        const auto site=themeFor(seed);
        Sim sim(m);
        auto& s=sim.state;
        auto& boss=dummy(sim,m.spawn+Vec2{6,0},1400);
        boss.kind=EnemyKind::Boss;
        boss.radius=1.72f;
        boss.action=EnemyAction::Chase;
        s.players[0].invuln=100;
        for(int i=0;i<130 && boss.action!=EnemyAction::Windup;++i)sim.step({});
        CHECK(boss.action==EnemyAction::Windup && boss.pattern==3);
        CHECK(s.hazardCount==(site==Theme::Brine?1:3));
        auto locked=s.players[0].pos;
        for(int j=0;j<s.hazardCount;++j){
            const auto& h=s.hazards[j];
            CHECK(h.hostile && h.duration>=1.3f);
            if(site==Theme::Glass) {
                CHECK(h.kind==HazardKind::Beam && h.element==Element::Arc && h.pos==boss.pos);
                CHECK(m.clearSegment(h.pos,h.to));
            }else {
                CHECK(h.kind==HazardKind::Slam && h.element==(site==Theme::Brine?Element::Arc:Element::Fire));
                CHECK(close(h.pos.x,locked.x));
            }
        }
        Commands in{};in[0].move={0,1};
        for(int i=0;i<91 && boss.action==EnemyAction::Windup;++i)sim.step(in);
        CHECK(boss.action==EnemyAction::Strike && boss.target==locked);
        if(site==Theme::Brine)CHECK(s.hazardCount==1 && s.hazards[0].kind==HazardKind::Shockwave &&
                                   s.hazards[0].pos==locked && s.hazards[0].radius==6.5f);
        else CHECK(!s.hazardCount);
        boss.hp=900;sim.step({});
        CHECK(boss.stage==1 && s.remaining==4);
        CHECK(s.enemies[1].kind==(site==Theme::Glass?EnemyKind::Gunner:EnemyKind::Raider));
        boss.hp=400;sim.step({});
        CHECK(boss.stage==2 && s.remaining==7);
        CHECK(s.enemies[4].kind==(site==Theme::Graveyard?EnemyKind::Breaker:EnemyKind::Drone));
    }
}

void bossEndsFight() {
    const auto m = range();
    Sim sim(m);
    auto& s = sim.state;
    s.room = RoomCount-1;
    s.wave = s.waveTotal = 1;
    auto& boss = dummy(sim,m.spawn+Vec2{3,0},1);
    boss.kind = EnemyKind::Boss;
    boss.radius = 1.72f;
    auto& survivor = dummy(sim,m.spawn+Vec2{0,9},51,1);
    survivor.kind = EnemyKind::Spitter;
    Commands in{};
    in[0].attack = true;
    for (int t=0; t<24 && boss.hp>0; ++t) sim.step(in);
    CHECK(boss.hp==0 && survivor.hp==0 && s.remaining==0);
    CHECK(count(s,EventKind::Kill)==2 && s.players[0].kills==2);
    for (int t=0; t<40 && s.phase!=Victory; ++t) sim.step({});
    CHECK(s.phase==Victory && s.hazardCount==0 && count(s,EventKind::Victory)==1);
}

void cacheAndTimeout() {
    Map m = range();
    m.stashes.push_back(m.spawn+Vec2{1.0f,0});
    Sim sim(m);
    sim.setRoster(3);
    auto& s = sim.state;
    auto& p = s.players[0];
    p.hp = 48;
    p.energy = 0;
    p.castCd = 2;
    s.players[1].hp = 24;
    s.wave = s.waveTotal;
    dummy(sim,m.spawn+Vec2{2.8f,0},1);
    sim.step({});
    CHECK(s.pickupCount==1);
    Commands in{};
    in[0].interact = true;
    in[0].attack = true;
    sim.step(in);
    CHECK(s.pickupCount==0 && count(s,EventKind::Pickup)==1);
    CHECK(p.hp==84 && p.energy>=65 && p.castCd==0 && s.players[1].hp==60);
    for (int frame=0; frame<55 && s.phase!=Choice; ++frame) sim.step({});
    CHECK(s.phase==Choice);
    const auto first = s.players[1].choices[0];
    for (int frame=0; frame<1798; ++frame) sim.step({});
    CHECK(s.phase==Choice);
    for (int frame=0; frame<4; ++frame) sim.step({});
    CHECK(s.phase==Travel && s.players[1].boons==(1u<<unsigned(first)));
}

void inputAndRosterNoise() {
    const auto m = generateMap(95084);
    Sim sim(m);
    auto& s = sim.state;
    std::uint32_t stream = 17;
    auto next = [&]() { stream = stream*1664525u+1013904223u; return stream; };
    for (int frame=0; frame<2400 && s.phase!=Victory && s.phase!=Defeat; ++frame) {
        if (frame%37==0) sim.setRoster(std::uint8_t(next()>>24));
        Commands input{};
        for (auto& in : input) {
            in.aim = frame%127==0 ? std::numeric_limits<float>::infinity() : float(next())*0.3f;
            in.move.x = frame%131==0 ? std::numeric_limits<float>::quiet_NaN() : float(next()%17)-8;
            in.move.z = frame%157==0 ? std::numeric_limits<float>::max() : float(next()%19)-9;
            in.attack = (next()&32u)!=0;
            in.dash = next()%91==0;
            in.cast = next()%59==0;
            in.interact = next()%5==0;
            in.cycle = next()%51==0;
            in.element = std::int8_t(int(next()%9)-4);
            in.choice = std::int8_t(int(next()%9)-4);
        }
        sim.step(input);
        checkState(m,s);
        CHECK(s.players[0].active);
    }
}

void bufferedInput() {
    const auto m = range();
    for (int tap=0; tap<=1; ++tap) {
        Sim sim(m);
        dummy(sim,m.spawn+Vec2{3,0});
        int swings = 0;
        for (int t=0; t<28; ++t) {
            Commands input{};
            input[0].attack = tap ? t==0 || t==21 : t<22;
            sim.step(input);
            swings += count(sim.state,EventKind::Swing);
        }
        CHECK(swings==(tap ? 2 : 1));
    }
    Sim sim(m);
    dummy(sim,m.spawn+Vec2{3.6f,0});
    bool requested = false, dashed = false;
    for (int t=0; t<90; ++t) {
        const Player& p = sim.state.players[0];
        Commands input{};
        input[0].attack = true;
        if (!requested && p.action==Action::Attack && p.combo==2 && p.phase>0.225f) {
            input[0].dash = requested = true;
        }
        sim.step(input);
        if (p.action==Action::Dash) { dashed = true; break; }
    }
    CHECK(requested && dashed);
}

void assistLimits() {
    const auto m=range();
    Sim sim(m);
    sim.setRoster(3);
    dummy(sim,m.spawn+Vec2{5,0});
    auto& friend1 = sim.state.players[1];
    friend1.hp = 0;
    friend1.action = Action::Down;
    Commands in{};
    in[0].interact = true;
    for (int t=0; t<47; ++t) sim.step(in);
    CHECK(friend1.action==Action::Down && friend1.hp==0);
    sim.step(in);
    CHECK(friend1.action==Action::Idle && friend1.hp>0 && count(sim.state,EventKind::Revive)==1);
}

void defeat() {
    const auto m = generateMap(508);
    Sim sim(m);
    auto& s = sim.state;
    int tells = 0, attacks = 0;
    for (int frame=0; frame<60*90 && s.phase!=Defeat; ++frame) {
        sim.step({});
        checkState(m,s);
        if (s.hazardCount>0) ++tells;
        attacks += count(s,EventKind::EnemyAttack);
    }
    CHECK(s.phase==Defeat && s.players[0].action==Action::Down);
    CHECK(count(s,EventKind::Defeat)==1 && tells>0 && attacks>0);
    const auto terminal = s.tick;
    sim.step({});
    CHECK(s.eventCount==0 && s.tick==terminal);
}

struct Record {
    bool won{};
    int firstBoss{-1}, stage{}, elites{}, kills{}, ticks{}, room{}, peak{}, largestBurst{};
    float hp{};
};

Record play(std::uint32_t seed, int team, bool verbose=false, Party picks={}) {
    auto m = generateMap(seed);
    Sim sim(m,picks[0]);
    sim.setRoster(std::uint8_t((1u<<team)-1),0,picks);
    State& s = sim.state;
    Record record;
    int lastRoom = -1;
    std::uint32_t elite = 0;
    for (int frame=0; frame<60*200; ++frame) {
        if (s.phase==Victory || s.phase==Defeat) break;
        Commands input{};
        for (int slot=0; slot<team; ++slot) input[slot] = autopilot(s,m,slot);
        sim.step(input);
        checkState(m,s);
        if (verbose && (lastRoom!=s.room || s.tick%300==0)) {
            const auto& p = s.players[0];
            std::cout << " t " << s.tick/60 << " room " << s.room << " wave " << s.wave
                      << " phase " << int(s.phase) << " pack " << s.remaining << " hp " << p.hp
                      << " pos " << p.pos.x << " " << p.pos.z << " kills " << s.kills << '\n';
        }
        record.peak = std::max(record.peak,s.remaining);
        record.largestBurst = std::max(record.largestBurst,s.eventCount);
        lastRoom = s.room;
        for (int i=0; i<s.enemyCount; ++i) {
            const auto& e = s.enemies[i];
            if (e.kind==EnemyKind::Elite && e.id!=elite) { ++record.elites; elite=e.id; }
            if (e.kind==EnemyKind::Boss) {
                if (record.firstBoss<0) record.firstBoss = int(s.tick);
                record.stage = std::max(record.stage,e.stage);
            }
        }
    }
    record.won = s.phase==Victory;
    record.kills = s.kills;
    record.room = s.room;
    record.ticks = int(s.tick);
    record.hp = s.players[0].hp;
    if (record.won) {
        sim.step({});
        CHECK(s.phase==Victory && s.tick==std::uint32_t(record.ticks) && s.eventCount==0);
    }
    if (verbose) std::cout << "seed " << seed << " team " << team << " " << (record.won ? "win" : "loss")
                           << " s " << s.tick/60 << " kills " << s.kills << " hp " << record.hp << '\n';
    return record;
}
// Deliberately move the whole squad across the district as the third
// sector starts. This stresses host simulation and route queries in
// isolation. Neither the pilot nor map generation is inside the timing.
void benchmark(int seeds) {
    using Clock = std::chrono::steady_clock;
    std::vector<float> ordinary, chase;
    for (int seed=0; seed<seeds; ++seed) {
        const Map m = generateMap(std::uint32_t(seed));
        Sim sim(m);
        sim.setRoster(15);
        State& s = sim.state;
        bool moved = false, arrived = false;
        for (int t=0; t<60*130; ++t) {
            if (!moved && s.room==2 && s.wave==1) {
                CHECK(s.remaining==31);
                moved = true;
                for (int slot=0; slot<MaxPlayers; ++slot) {
                    s.players[slot].pos = m.rooms[0].center+Vec2{0,float(slot)};
                    s.players[slot].invuln = 130;
                }
            }
            Commands in{};
            if (!moved) for (int i=0; i<MaxPlayers; ++i) in[i] = autopilot(s,m,i);
            const auto start = Clock::now();
            sim.step(in);
            const auto end = Clock::now();
            (moved ? chase : ordinary).push_back(std::chrono::duration<float,std::micro>(end-start).count());
            if (moved) {
                arrived = s.enemyCount==31;
                for (int i=0; i<s.enemyCount; ++i) {
                    const Enemy& e = s.enemies[i];
                    // Spitters intentionally kite at range, outside the
                    // scrum. Count them when they are within firing distance.
                    const float radius = e.kind==EnemyKind::Spitter ? 15.0f : 8.5f;
                    arrived &= dist(e.pos,m.rooms[0].center)<radius;
                }
                if (arrived) break;
            }
        }
        if (!arrived) {
            std::cerr << "Profile seed " << seed << " saw " << s.remaining << " enemies in phase " << int(s.phase) << '\n';
            for (int i=0; i<s.enemyCount; ++i)
                std::cerr << "  " << i << " dist " << dist(s.enemies[i].pos,m.rooms[0].center) << " kind " << int(s.enemies[i].kind) << '\n';
        }
        CHECK(arrived);
    }
    auto summarize = [](const char* label, std::vector<float>& sample) {
        std::sort(sample.begin(),sample.end());
        auto percentile = [&](size_t n) { return sample[(sample.size()-1)*n/1000]; };
        std::cout << label << " / " << sample.size() << " ticks (microseconds)"
                  << "  median " << percentile(500) << "  p99 " << percentile(990)
                  << "  p99.9 " << percentile(999) << "  max " << sample.back() << '\n';
    };
    summarize("Approach",ordinary);
    summarize("31 pursuing",chase);
}

// Slot order affects the host, spawn offsets and each player's upgrade rolls.
// Enumerate ordered picks with repeats so those differences get exercised.
void partyMatrix() {
    constexpr std::array divers{Diver::Vesper,Diver::Rook,Diver::Sable};
    constexpr int options=int(divers.size());
    int wins=0, runs=0, peak=0;
    for (int team=1, combinations=options; team<=MaxPlayers; ++team, combinations*=options) {
        for (int code=0; code<combinations; ++code) {
            Party picks{};
            for (int slot=0, n=code; slot<team; ++slot, n/=options)
                picks[slot]=divers[n%options];
            const Record record=play(24017,team,false,picks);
            ++runs;
            wins+=record.won;
            peak=std::max(peak,record.largestBurst);
            if (!record.won || record.largestBurst==MaxEvents) {
                std::cerr << "Check seed 24017 with";
                for (int slot=0; slot<team; ++slot) std::cerr << ' ' << diverName(picks[slot]);
                std::cerr << '\n';
            }
        }
    }
    std::cout << wins << "/" << runs << " party wins, " << peak << " peak events.\n";
    CHECK(wins==runs && peak<MaxEvents);
}

void control(int seeds) {
    for (int style=0; style<3; ++style) {
        int wins = 0, losses = 0;
        for (int n=0; n<seeds; ++n) {
            const Map m = generateMap(std::uint32_t(n));
            Sim sim(m);
            const State& s = sim.state;
            for (int frame=0; frame<60*200 && s.phase!=Victory && s.phase!=Defeat; ++frame) {
                Commands input{};
                input[0] = autopilot(s,m,0);
                if (style>0) { input[0].dash = false; input[0].element = 0; }
                if (style==2) input[0].cast = false;
                sim.step(input);
            }
            wins += s.phase==Victory;
            losses += s.phase==Defeat;
        }
        const char* name = style==0 ? "All actions" : style==1 ? "Arc, no dash" : "Arc blade only";
        std::cout << name << " / " << wins << " wins, " << losses << " losses, "
                  << seeds-wins-losses << " timed out\n";
        CHECK(wins+losses==seeds);
    }
}
} // namespace

int main(int argc, char** argv) {
    swordWindows();
    diverSeats();
    hammerCombo();
    firingLine();
    weaponPowers();
    diverObstacles();
    diverImprints();
    powers();
    choicesAndCoop();
    seatLifetime();
    seatProgress();
    seatRescue();
    remoteSeats();
    remoteProgress();
    remoteDefeat();
    remoteRun();
    elementalMastery();
    telegraphs();
    bossPatterns();
    themedChoir();
    bossEndsFight();
    cacheAndTimeout();
    inputAndRosterNoise();
    bufferedInput();
    assistLimits();
    defeat();
    auto verifyRun = [](int team, Party picks={}) {
        const Record record = play(24017,team,false,picks);
        CHECK(record.won && record.firstBoss>0 && record.elites>=2 && record.stage==2);
        // The opening gate guarantees overlapping squads. The previous
        // director's single fixed swarm is no longer the district peak.
        CHECK(record.peak>=9 && record.peak<=MaxEnemies && record.kills>125);
        CHECK(record.largestBurst<MaxEvents);
    };
    for (int team : {1,2,3,4}) verifyRun(team);
    verifyRun(1,{Diver::Rook});
    verifyRun(1,{Diver::Sable});
    verifyRun(4,{Diver::Sable,Diver::Rook,Diver::Vesper,Diver::Sable});
    if (argc>1 && std::string_view(argv[1])=="--parties") {
        partyMatrix();
    } else if (argc>1 && std::string_view(argv[1])=="--profile") {
        benchmark(argc>2 ? std::clamp(std::atoi(argv[2]),1,5000) : 16);
    } else if (argc>1 && std::string_view(argv[1])=="--control") {
        control(argc>2 ? std::clamp(std::atoi(argv[2]),1,5000) : 32);
    } else if (argc>1) {
        const int seeds = std::clamp(std::atoi(argv[1]),1,5000);
        for (int team : {1,2,3,4}) {
            int victories = 0;
            int events = 0;
            int timeouts = 0;
            float seconds = 0;
            int kills = 0;
            float hp = 0;
            for (int n=0; n<seeds; ++n) {
                const auto record = play(std::uint32_t(n),team,false);
                events = std::max(events,record.largestBurst);
                if (record.ticks>=60*200) { ++timeouts; std::cout << "timeout seed " << n << " team " << team << '\n'; }
                if (!record.won) continue;
                ++victories;
                seconds += float(record.ticks)/60;
                kills += record.kills;
                hp += record.hp;
            }
            const float denom = float(std::max(1,victories));
            std::cout << "Team " << team << " :: " << victories << "/" << seeds << " wins, "
                      << timeouts << " stalls, " << seconds/denom << " s, " << float(kills)/denom
                      << " kills, " << hp/denom << " HP, " << events << " peak events.\n";
            CHECK(timeouts==0);
        }
    }
    std::cout << "Motherland simulation tests passed\n";
    return 0;
}
