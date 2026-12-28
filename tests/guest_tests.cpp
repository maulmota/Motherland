#include "guest.hpp"
#include "locomotion.hpp"
#include "modifiers.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <iostream>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace ml;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + " " #expr); } while (false)

Map arena() {
    Map map;
    map.tiles.fill(Tile::Asphalt);
    map.spawn = {12, 14};
    map.seed = 88;
    return map;
}

State example(std::uint32_t tick = 100) {
    State s;
    s.seed = 88;
    s.tick = tick;
    s.players[0].active = s.players[1].active = true;
    s.players[0].pos = {21, 23};
    s.players[1].pos = {12, 14};
    s.players[1].hp = 34;
    s.players[1].energy = 17;
    s.players[1].castCd = 1.4f;
    return s;
}

void eventsAndAuthority() {
    const Map map = arena();
    GuestView view;
    CHECK(view.sample(map, 0).eventCount == 0);
    auto s = example();
    s.eventCount = 2;
    s.events[0] = {EventKind::Swing, Element::Fire, {1, 2}, {2, 3}, 5, 0, 10};
    s.events[1] = {EventKind::Hit, Element::Fire, {2, 3}, {4, 5}, 19, 0, 11};
    view.receive(s, 1, 0);
    s.tick += 3;
    s.eventCount = 1;
    s.events[0] = {EventKind::Kill, Element::Arc, {2, 3}, {4, 5}, 11, 0, 12};
    s.kills = 2;
    s.players[1].hp = 18;
    view.receive(s, 1, 0);
    view.receive(s, 1, 0); // Same-tick heartbeat.
    auto sample = view.sample(map, TickDt);
    CHECK(sample.eventCount == 3 && sample.events[2].kind == EventKind::Kill);
    CHECK(sample.events[0].id == 10 && sample.events[1].id == 11 && sample.events[2].id == 12);
    CHECK(sample.events[2].value == 11 && sample.events[2].to == s.events[0].to);
    CHECK(sample.players[1].hp == 18 && sample.kills == 2 && sample.tick == s.tick);
    CHECK(view.sample(map, TickDt).eventCount == 0);
    auto stale = example();
    stale.eventCount = 1;
    view.receive(stale, 1, 0);
    CHECK(view.sample(map, 0).tick == s.tick);
    constexpr int batches = MaxEvents / 50 + 1;
    for (int n = 0; n < batches; ++n) {
        s.tick += 3;
        s.eventCount = 50;
        for (int i = 0; i < s.eventCount; ++i) s.events[i].id = 50 * n + i;
        view.receive(s, 1, 0);
    }
    sample = view.sample(map, 0);
    CHECK(sample.eventCount == MaxEvents);
    CHECK(sample.events[0].id == 50*batches - MaxEvents && sample.events.back().id == 50*batches - 1);
    ++s.tick;
    view.receive(s, 1, 0);
    view.reset();
    s = example(0);
    view.receive(s, 1, 0);
    sample = view.sample(map, 0);
    CHECK(sample.eventCount == 0 && sample.tick == 0 && sample.players[1].pos == s.players[1].pos);
    s.tick = 3; s.eventCount = 1;
    view.receive(s, 1, 0);
    s.seed = 29; s.tick = 1; s.eventCount = 0; s.players[1].pos = {36, 40};
    view.receive(s, 1, 0);
    sample = view.sample(map, 0);
    CHECK(sample.seed == 29 && sample.eventCount == 0 && sample.players[1].pos == s.players[1].pos);
}

void relayOutage() {
    Map map = arena();
    map.rooms[RoomCount-2] = {{20,35},12};
    map.rooms.back() = {{35,35},12};
    auto beamFrame = [](int tick) {
        auto s = example(100 + tick);
        s.depth = 8;
        s.room = RoomCount-1;
        s.remaining = 1;
        s.grid.taken = 8;
        s.grid.traceTicks = std::uint16_t(400 + tick);
        s.hazardCount = 3;
        // An untagged lookalike keeps its normal 50 ms horizon.
        s.hazards[0] = {21,HazardKind::Beam,Element::Arc,{35,35},{35,20},{},relayBeamRadius,.1f,1.f,true};
        auto& lane = s.hazards[1];
        lane = s.hazards[0];
        lane.id = 22;
        lane.relayShot = true;
        lane.phase = std::round(float(tick) * 16384.f / 60.f) / 16384.f;
        s.hazards[2] = {23,HazardKind::Bolt,Element::Fire,{30,32},{38,32},{4,0},.2f,.2f,2.f,true};
        return s;
    };
    for (int last = 0; last < 60; ++last) {
        GuestView view;
        auto host = beamFrame(last);
        view.receive(host,1,0);
        for (int tick = last; tick <= 75; ++tick) {
            const auto shown = view.sample(map,tick == last ? 0.f : TickDt);
            CHECK(shown.tick == host.tick && shown.grid.traceTicks == host.grid.traceTicks);
            CHECK(shown.eventCount == 0 && !shown.grid.relays && shown.players[1].hp == 34);
            CHECK(relayThreatened(shown,map,0) == (tick < 60));
            CHECK(!relayThreatened(shown,map,1));
            CHECK(shown.hazardCount == (tick < 60 ? 3 : 2));
            CHECK(shown.hazards[0].id == 21 && shown.hazards[0].phase <= .15001f);
            CHECK(shown.hazards[shown.hazardCount-1].id == 23);
            if (tick < 60) {
                const auto& lane = shown.hazards[1];
                CHECK(lane.id == 22 && std::abs(lane.phase - tick * TickDt) < .0001f);
                CHECK(lane.pos == host.hazards[1].pos && lane.to == host.hazards[1].to);
            }
        }
        // A pre-impact packet can be newer than the last received snapshot.
        // Its warning has already finished on this guest.
        view.receive(beamFrame(59),1,0);
        CHECK(view.sample(map,0).hazardCount == 2);
        host.tick = 176;
        host.hazardCount = 0;
        host.grid.relays = last & 1;
        host.eventCount = 1;
        host.events[0].kind = host.grid.relays ? EventKind::Trigger : EventKind::Blast;
        host.events[0].value = float(Reaction::Sever);
        view.receive(host,1,0);
        const auto result = view.sample(map,TickDt);
        CHECK(result.grid.relays == host.grid.relays && result.eventCount == 1);
        CHECK(result.events[0].kind == host.events[0].kind && !result.hazardCount);
        view.receive(host,1,0);
        CHECK(!view.sample(map,TickDt).eventCount);
    }
    // Variable-rate frames and a long stall cannot predict a cut or mask
    // a fresh retry with a new ID.
    GuestView view;
    auto host = beamFrame(0);
    view.receive(host,1,0);
    view.sample(map,0);
    CHECK(relayThreatened(view.sample(map,.35f),map,0));
    CHECK(!relayThreatened(view.sample(map,2.f),map,0));
    host.tick += 300;
    host.hazards[1].id = 30;
    view.receive(host,1,0);
    CHECK(relayThreatened(view.sample(map,TickDt),map,0));
}

void localControl() {
    Map map = arena();
    GuestView view;
    auto s = example();
    view.receive(s, 1, 0);
    view.sample(map, 0);
    Input input;
    input.move = {1, 0};
    input.aim = 1.7f;
    input.cast = true; // Out of energy and still cooling down.
    input.element = 2;
    view.submit(input, 1);
    auto shown = view.sample(map, 1.f / 144);
    auto p = shown.players[1];
    CHECK(p.pos.x > 12.02f && p.pos.x < 12.15f && p.yaw == 0.f);
    CHECK(p.action == Action::Run && p.element == Element::Arc);
    CHECK(p.hp == 34 && p.energy == 17 && p.castCd == 1.4f && shown.eventCount == 0);
    Input left;
    left.move = {-1, 0};
    view.submit(left, 1); // A replayed sequence cannot replace the fresh input.
    CHECK(view.sample(map, 1.f / 144).players[1].pos.x > p.pos.x);
    view.submit({}, 2);
    ++s.tick;
    s.players[1].pos.x += 6.8f * TickDt;
    view.receive(s, 1, 1);
    for (int i = 0; i < 12; ++i) shown = view.sample(map, TickDt);
    CHECK(dist(shown.players[1].pos, s.players[1].pos) < .008f);
    CHECK(shown.players[1].action == Action::Idle && shown.players[1].hp == s.players[1].hp);

    // A correction during a small prediction error eases in. It must never
    // integrate the same commands again after the host acknowledges them.
    input = {};
    input.move = {1, 0};
    for (std::uint32_t seq = 3; seq <= 6; ++seq) {
        view.submit(input, seq);
        shown = view.sample(map, TickDt);
    }
    const float prior = shown.players[1].pos.x;
    s.tick += 6;
    view.receive(s, 1, 6);
    view.submit({}, 7);
    p = view.sample(map, TickDt).players[1];
    CHECK(p.pos.x < prior && p.pos.x > s.players[1].pos.x);
    for (int i = 0; i < 20; ++i) p = view.sample(map, TickDt).players[1];
    CHECK(dist(p.pos, s.players[1].pos) < .004f);

    // A stale network must never let local input cross the whole map.
    view.reset();
    view.receive(s, 1, 0);
    view.sample(map, 0);
    float lead = 0;
    for (int i = 1; i <= 90; ++i) {
        view.submit(input, i);
        p = view.sample(map, TickDt).players[1];
        lead = std::max(lead, dist(p.pos, s.players[1].pos));
    }
    CHECK(lead > .8f && lead < 1.8f && dist(p.pos, s.players[1].pos) < .01f);

    // Slide into a real one-cell obstacle. Quantization can place a received
    // center a few millimetres inside a wall, so repair that on the first sample.
    for (int z = 0; z < MapSize; ++z) map.tiles[z * MapSize + 20] = Tile::Block;
    view.reset();
    s = example();
    s.players[1].pos = {19.622f, 14};
    view.receive(s, 1, 0);
    CHECK(map.walkable(view.sample(map, 0).players[1].pos));
    input.move = {1, 1};
    for (int i = 1; i <= 10; ++i) {
        view.submit(input, i);
        p = view.sample(map, TickDt).players[1];
        CHECK(map.walkable(p.pos) && p.pos.x <= 19.6201f);
    }
    CHECK(p.pos.z > 14.6f);

    input.move.x = std::numeric_limits<float>::infinity();
    input.aim = std::numeric_limits<float>::quiet_NaN();
    view.submit(input, 11);
    p = view.sample(map, std::numeric_limits<float>::quiet_NaN()).players[1];
    CHECK(std::isfinite(p.yaw) && map.walkable(p.pos));
    s.tick += 3; s.players[1].pos = {65, 20};
    s.players[1].hp = 0; s.players[1].action = Action::Down;
    view.receive(s, 1, 11);
    view.submit(left, 12);
    p = view.sample(map, TickDt).players[1];
    CHECK(p.pos == s.players[1].pos && p.hp == 0 && p.action == Action::Down);
    s.tick += 3; s.phase = RunPhase::Choice;
    s.players[1].hp = 55; s.players[1].action = Action::Idle; s.players[1].choosing = true;
    view.receive(s, 1, 12);
    view.submit(left, 13);
    CHECK(view.sample(map, TickDt).players[1].pos == s.players[1].pos);
}

void identitiesAndClock() {
    const Map map = arena();
    GuestView view;
    State s = example();
    auto& r = s.players[0];
    r.action = Action::Run; r.stride = 3.15f; r.yaw = 3.10f; r.vel = {4, 0};
    s.enemyCount = s.hazardCount = 2;
    for (int i = 0; i < 2; ++i) {
        auto& e = s.enemies[i];
        e.id = 81 + i; e.hp = 20; e.action = EnemyAction::Chase; e.radius = .48f;
        e.pos = {14.f + 25 * i, 32}; e.vel = {4, 0}; e.stride = 25.55f;
        auto& b = s.hazards[i];
        b.id = 91 + i; b.kind = HazardKind::Bolt; b.duration = 2; b.radius = .2f;
        b.pos = {21.f + 25 * i, 18}; b.vel = {12, 0};
    }
    view.receive(s, 1, 0);
    view.sample(map, 0);
    view.sample(map, 2 * TickDt);
    s.tick += 3;
    r.pos.x += .2f; r.stride = .15f; r.yaw = -3.11f; r.hp = 3;
    std::swap(s.enemies[0], s.enemies[1]);
    std::swap(s.hazards[0], s.hazards[1]);
    for (int i = 0; i < 2; ++i) {
        s.enemies[i].pos.x += .2f;
        s.enemies[i].stride = .15f;
        s.enemies[i].hp = 10;
        s.hazards[i].pos.x += .6f;
        s.hazards[i].phase = .025f;
    }
    view.receive(s, 1, 0);
    auto shown = view.sample(map, TickDt);
    CHECK(shown.players[0].pos.x > 21.f && shown.players[0].pos.x < 21.2f);
    CHECK(std::abs(shown.players[0].yaw) > 3 && shown.players[0].hp == 3);
    CHECK(shown.players[0].stride > 3.1f || shown.players[0].stride < .16f);
    CHECK(shown.enemies[1].id == 81 && shown.enemies[1].hp == 10);
    CHECK(shown.enemies[1].pos.x > 14.f && shown.enemies[1].pos.x < 14.2f);
    CHECK(shown.enemies[1].stride > 25.5f || shown.enemies[1].stride < .16f);
    CHECK(shown.hazards[1].id == 91 && shown.hazards[1].pos.x > 21.f && shown.hazards[1].pos.x < 21.6f);
    for (int i = 0; i < 18; ++i) shown = view.sample(map, TickDt);
    CHECK(shown.enemies[1].pos.x > 14.2f && shown.enemies[1].pos.x < 14.46f);
    CHECK(shown.hazards[1].pos.x > 21.6f && shown.hazards[1].pos.x < 22.36f);
    const auto frozen = view.sample(map, .5f);
    CHECK(frozen.enemies[1].pos == shown.enemies[1].pos && frozen.hazards[1].pos == shown.hazards[1].pos);

    s.tick += 3;
    s.enemies[0].id = 1234;
    s.enemies[0].pos = {67, 64};
    s.enemies[0].action = EnemyAction::Windup;
    s.enemies[0].target = {54, 44};
    s.enemies[0].duration = .6f;
    s.enemies[0].phase = .25f;
    s.enemyCount = 1;
    s.hazardCount = 0;
    view.receive(s, 1, 0);
    shown = view.sample(map, TickDt);
    CHECK(shown.enemyCount == 1 && shown.hazardCount == 0);
    CHECK(shown.enemies[0].pos == s.enemies[0].pos && shown.enemies[0].target == s.enemies[0].target);
    CHECK(shown.enemies[0].phase >= .25f);
    const float warning = view.sample(map, .05f).enemies[0].phase;
    ++s.tick;
    view.receive(s, 1, 0);
    CHECK(view.sample(map, TickDt).enemies[0].phase >= warning);
    s.phase = RunPhase::Defeat; ++s.tick;
    s.eventCount = 1;
    s.events[0].kind = EventKind::Defeat;
    view.receive(s, 1, 0);
    shown = view.sample(map, .2f);
    CHECK(shown.phase == RunPhase::Defeat && shown.eventCount == 1);
    CHECK(shown.enemies[0].phase == .25f);
    view.receive(s, 1, 0);
    CHECK(view.sample(map, .2f).eventCount == 0);
}

void releaseAndDash() {
    const Map map = arena();
    GuestView view;
    auto s = example();
    auto& hero = s.players[1];
    hero.action = Action::Cast;
    hero.phase = .85f;
    hero.duration = .62f;
    view.receive(s, 1, 0);
    auto previous = view.sample(map, 0).players[1];
    Input command;
    command.move = {1, 0};
    constexpr float dt = 1.f / 144;
    int submitted = 0;
    for (int i = 1; i <= 10; ++i) {
        if (submitted < i*60/144) view.submit(command, ++submitted);
        const auto pose = view.sample(map, dt).players[1];
        CHECK(dist(previous.pos, pose.pos) < .13f && pose.action == Action::Cast);
        previous = pose;
    }
    // The first unlocked snapshot still has a large pending input history.
    // Replaying it in a single display frame used to cause a visible metre jump.
    s.tick += 6;
    hero.action = Action::Run;
    hero.pos.x += .23f;
    hero.phase = hero.duration = 0;
    view.receive(s, 1, 1);
    const auto released = view.sample(map, dt).players[1];
    CHECK(released.action == Action::Run && dist(previous.pos, released.pos) < .14f);
    s.tick += 3;
    hero.action = Action::Dash;
    hero.duration = .2f;
    hero.phase = .25f;
    hero.pos.x += 1.86f;
    s.eventCount = 1;
    s.events[0].kind = EventKind::Dash;
    view.receive(s, 1, 4);
    const auto dash = view.sample(map, dt);
    CHECK(dash.players[1].action == Action::Dash && dash.eventCount == 1);
    CHECK(dist(dash.players[1].pos, released.pos) < .33f);
    CHECK(view.sample(map, dt).eventCount == 0);
}

void confirmedBlade() {
    const auto map = arena();
    GuestView view;
    auto s = example();
    auto& p = s.players[1];
    p.action = Action::Attack;
    p.yaw = 1.4f;
    p.duration = .4f;
    p.phase = .22f;
    s.eventCount = 1;
    s.events[0].kind = EventKind::Swing;
    view.receive(s, 1, 0);
    Input input;
    input.attack = true;
    input.aim = -2.7f;
    float phase = p.phase;
    for (int i = 0; i < 10; ++i) {
        view.submit(input, i + 1);
        if (i == 6) {
            s.tick += 3;
            s.eventCount = 0;
            p.phase = .342f; // Quantized host update just behind the displayed swing.
            view.receive(s, 1, 3);
        }
        const auto shown = view.sample(map, TickDt);
        const auto& hero = shown.players[1];
        CHECK(hero.action == Action::Attack && hero.combo == 0 && hero.yaw == p.yaw);
        CHECK(hero.phase >= phase && hero.phase <= .64f);
        CHECK(shown.eventCount == (i == 0 ? 1 : 0));
        phase = hero.phase;
    }
    s.tick += 3; p.combo = 1; p.phase = .05f;
    view.receive(s, 1, 6);
    CHECK(std::abs(view.sample(map, TickDt).players[1].phase - (.05f + 5*TickDt/p.duration)) < .001f);
}

void diverMotion() {
    const auto map = arena();
    for (Diver diver : {Diver::Rook,Diver::Sable,Diver::Vesper,Diver::Mote}) {
        GuestView view;
        auto s = example();
        auto& p = s.players[1];
        p.diver = diver;
        p.charge = diver==Diver::Vesper?0:2;
        p.yaw = 0;
        view.receive(s,1,0);
        Input i{};
        i.aim = 1.3f;
        i.move = {1,0};
        view.submit(i,1);
        auto copy = view.sample(map,TickDt);
        // The authority and guest launch at half speed on the first tick.
        CHECK(std::abs((copy.players[1].pos.x-p.pos.x) - .5f*diverWalk(diver)*TickDt) < .00002f);
        CHECK(std::abs(copy.players[1].yaw-(diverRanged(diver)?i.aim:0.f)) < .00002f);
        CHECK(copy.players[1].charge==p.charge);
        // A body change at similar coordinates is still a cut. Never apply
        // another pilot's pending inputs, stride or buffered position.
        s.tick+=3;
        p.diver = diver==Diver::Rook?Diver::Sable:Diver::Rook;
        p.pos += Vec2{.85f,.7f};
        s.players[0].diver = Diver::Sable;
        s.players[0].pos += Vec2{1.5f,.5f};
        view.receive(s,1,0);
        copy=view.sample(map,TickDt);
        CHECK(copy.players[1].pos==p.pos);
        CHECK(copy.players[0].pos==s.players[0].pos);
        view.reset();
        s=example();p.diver=diver;p.action=Action::Dash;p.duration=diverDashTime(diver);
        p.phase=.4f;
        view.receive(s,1,0);
        view.sample(map,TickDt);
        copy=view.sample(map,TickDt);
        const float remain=1.f-copy.players[1].phase;
        const float intended=diver==Diver::Mote?0.f:diverDashDistance(diver)*(.6f*.6f-remain*remain);
        const float moved=copy.players[1].pos.x-p.pos.x;
        CHECK(std::abs(moved-intended*(1.f-std::exp(-76.f*TickDt)))<.000035f);
    }
    GuestView view;
    auto s = example();
    auto& p = s.players[1];
    p.diver=Diver::Sable;p.action=Action::Attack;p.duration=diverAttackTime(p.diver,0);
    p.vel={6.536f,0};
    view.receive(s,1,0);
    Input i{};i.move={1,0};i.aim=-1.05f;
    view.submit(i,1);
    auto copy=view.sample(map,TickDt);
    CHECK(std::abs(copy.players[1].pos.x-p.pos.x-6.536f*TickDt)<.00002f);
    CHECK(std::abs(copy.players[1].yaw-i.aim)<.0001f);
    s.tick+=3;s.eventCount=1;
    s.events[0]={EventKind::Rail,Element::Arc,p.pos,p.pos+Vec2{5,0},0,1,0};
    view.receive(s,1,1);
    copy=view.sample(map,TickDt);
    CHECK(copy.players[1].yaw==p.yaw && copy.eventCount==1);
}

void steering() {
    constexpr float pi=std::numbers::pi_v<float>;
    for(int start=0;start<8;++start) for(int end=0;end<8;++end) {
        const auto a=dir(start*pi/4.f), b=dir(end*pi/4.f);
        Vec2 drive=a;
        float facing=yaw(a);
        for(int i=0;i<16;++i) {
            const auto next=locomotion::steer(drive,b);
            CHECK(lengthSq(next)<=1.00001f);
            CHECK(dist(next,b)<=dist(drive,b)+1.e-5f);
            CHECK(dist(next,drive)<=17.f*TickDt+.00001f);
            if((start+4)%8==end) {
                // Reversing along a narrow catwalk must not steer off the edge.
                CHECK(std::abs(next.x*a.z-next.z*a.x)<.00001f);
                if(i==0)CHECK(dot(next,a)>.7f);
                if(i==3)CHECK(dot(next,a)<0.f);
            }
            drive=next;
            float nextYaw=locomotion::face(facing,yaw(b));
            CHECK(std::abs(std::remainder(nextYaw-facing,2*pi))<=17.f*TickDt+.00001f);
            float split=locomotion::face(facing,yaw(b),TickDt*.35f);
            split=locomotion::face(split,yaw(b),TickDt*.65f);
            CHECK(dist(dir(nextYaw),dir(split))<.00001f);
            facing=nextYaw;
        }
        CHECK(dist(drive,b)<.00001f && dist(dir(facing),b)<.00001f);
        CHECK(length(locomotion::steer(drive,{}))<.501f);
        CHECK(length(locomotion::steer(locomotion::steer(drive,{}),{}))<.00001f);
    }
    CHECK(locomotion::face(0.f,pi-.0001f)>0.f && locomotion::face(0.f,-pi+.0001f)>0.f);
    CHECK(locomotion::face(pi-.03f,-pi+.03f)>pi-.03f ||
          locomotion::face(pi-.03f,-pi+.03f)<-pi+.0299f);
    Vec2 diagonal{};
    for(int i=0;i<6;++i)diagonal=locomotion::steer(diagonal,{1,1});
    CHECK(std::abs(length(diagonal)-1.f)<.00001f);
    CHECK(locomotion::steer({}, {std::numeric_limits<float>::quiet_NaN(),1})==Vec2{});
}

void walkWithAuthority() {
    Map map=arena();
    for(int i=0;i<RoomCount;++i)map.rooms[i]={map.spawn+Vec2{16.f*i,0},10.f};
    for(Diver d : {Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Mote}) {
        Sim sim(map,d);
        auto& s=sim.state;
        // Keep the first encounter open while walking on an empty range.
        s.enemyCount=s.remaining=1;
        auto& e=s.enemies[0];e={};
        e.id=1000;e.kind=EnemyKind::Elite;e.pos={58,58};e.radius=.5f;
        e.hp=e.maxHp=1000;e.duration=300;
        const auto& p=s.players[0];
        GuestView guest;
        guest.receive(s,0,0);
        guest.sample(map,0);
        std::array<Input,MaxPlayers> command{};
        uint32_t seq=0;
        for(Vec2 requested : std::array<Vec2,7>{{{1,0},{0,1},{0,-1},{1,-1},{-1,1},{},{-1,0}}}) {
            for(int i=0;i<18;++i) {
                command[0].move=requested;command[0].aim=.6f;
                guest.submit(command[0],++seq);
                sim.step(command);
                const auto pred=guest.sample(map,TickDt).players[0];
                CHECK(dist(pred.pos,p.pos)<.0001f);
                CHECK(dist(pred.vel,p.vel)<.0002f);
                CHECK(dist(dir(pred.yaw),dir(p.yaw))<.0001f);
                CHECK(pred.action==p.action);
                if(seq%3==0)guest.receive(s,0,seq);
            }
        }
        // An emergency dash must take the new key immediately despite the
        // braking distance of a normal reversal.
        auto old=p.pos;
        command[0].move={1,0};command[0].dash=true;
        sim.step(command);
        CHECK(p.action==Action::Dash && (d==Diver::Mote ? p.pos==old : p.pos.x>old.x+.40f));
        CHECK(std::abs(p.pos.z-old.z)<.0001f && std::abs(p.yaw)<.0001f);
    }
}

void jitter(int fps, int pingMs) {
    const Map map = arena();
    GuestView view;
    State s = example(0);
    auto& remote = s.players[0];
    remote.action = Action::Run;
    remote.vel = {4, 0};
    s.enemyCount = 1;
    auto& e = s.enemies[0];
    e.id = 1; e.hp = e.maxHp = 50; e.action = EnemyAction::Chase; e.pos = {13, 33};
    e.vel = {4, 0}; e.radius = .48f;
    s.hazardCount = 1;
    auto& h = s.hazards[0];
    h.kind = HazardKind::Bolt; h.id = 8; h.pos = {9, 18}; h.vel = {12, 0};
    h.duration = 8; h.radius = .18f;
    view.receive(s, 1, 0);
    auto prev = view.sample(map, 0);
    const double latency = pingMs / 2000.0;
    const float dt = 1.f / fps;
    int sent = 0, next = 3, movingFrames = 0, measuredFrames = 0;
    float peakLocal = 0, peakRemote = 0, peakStep = 0;
    int deliveredEvents = 0, sampledEvents = 0;

    // 50 ms snapshots with predictable jitter and one isolated lost packet in
    // every nine. Guest changes direction halfway through the run.
    constexpr std::array<int, 9> jitterMs{3, 12, -5, 4, 0, 9, 1, -4, 7};
    // An independent straight-line oracle for the walk controller. Launch at
    // half speed, then brake through zero over eight ticks at the reversal.
    std::array<float,181> x{};
    x.front()=12.f;
    for(int t=1;t<=180;++t) {
        const float v=t<=90?std::min(1.f,.5f+(t-1)*17.f/60.f):std::max(-1.f,1.f-(t-90)*17.f/60.f);
        x[t]=x[t-1]+v*6.8f*TickDt;
    }
    auto path = [&](int tick) { return x.at(tick); };
    for (int f = 1; f <= fps * 3; ++f) {
        const double t = static_cast<double>(f) / fps;
        while (next / 60.0 + latency + jitterMs[(next / 3) % 9] / 1000.0 <= t) {
            const int tick = next; next += 3;
            if ((tick / 3) % 9 == 5) continue;
            const auto ack = std::max(0, tick - static_cast<int>(std::round(latency * 60)));
            s.tick = tick;
            s.players[1].pos.x = path(ack);
            remote.pos.x = 21 + tick / 15.f;
            e.pos.x = 13 + tick / 15.f;
            h.pos.x = 9 + tick / 5.f;
            s.eventCount = 1;
            s.events[0].id = ++deliveredEvents;
            view.receive(s, 1, ack);
        }
        while (sent < f * 60 / fps) {
            Input c;
            c.move = {sent < 90 ? 1.f : -1.f, 0};
            view.submit(c, ++sent);
        }
        const auto shown = view.sample(map, dt);
        sampledEvents += shown.eventCount;
        const auto& p = shown.players[1];
        CHECK(shown.tick == s.tick && p.hp == s.players[1].hp && map.walkable(p.pos));
        CHECK(shown.enemies[0].hp == 50 && shown.hazardCount == 1);
        const auto d = shown.players[0].pos.x - prev.players[0].pos.x;
        if (t > .3) {
            ++measuredFrames;
            if (d > .001f) ++movingFrames;
            peakStep = std::max(peakStep, d);
            CHECK(d >= -.002f);
            const float predicted = 21.f + 4.f * static_cast<float>(t - latency - 2.5 / 60.0);
            peakRemote = std::max(peakRemote, std::abs(shown.players[0].pos.x - predicted));
            CHECK(std::abs(shown.enemies[0].pos.x + 8.f - shown.players[0].pos.x) < .002f);
            CHECK(std::abs(shown.hazards[0].pos.x - 9.f - (shown.players[0].pos.x - 21.f) * 3) < .002f);
        }
        peakLocal = std::max(peakLocal, std::abs(p.pos.x - path(sent)));
        prev = shown;
    }
    std::cout << "Guest " << fps << " fps " << pingMs << " ms peak local/remote error "
              << peakLocal << '/' << peakRemote << " m, max remote step " << peakStep
              << ", moving frames " << movingFrames << '/' << measuredFrames << '\n';
    CHECK(deliveredEvents == sampledEvents);
    CHECK(peakLocal < .44f && peakRemote < .35f);
    CHECK(peakStep < 6.6f / fps + .015f && movingFrames >= measuredFrames * .91f);
}


void previewsAndRejections() {
    Map map = arena();
    for (int i=0;i<RoomCount;++i) map.rooms[i] = {map.spawn + Vec2{float(i*8),0}, 10.f};
    for (Diver d : {Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Mote}) {
        // Primary, dash, secondary and ultimate must respond on the same
        // command as the authority. No events or resource changes may leak.
        for (int rank=1; rank<=3; ++rank) for (int button=0; button<4; ++button) {
            Sim sim(map,d,button%2!=0);
            auto& world = sim.state;
            world.eventCount = 0;
            auto& p = world.players[0];
            p.boons = (1u<<unsigned(Boon::Adrenaline)) | (1u<<unsigned(Boon::Slipstream))
                    | (1u<<unsigned(Boon::HeatSink)) | (1u<<unsigned(Boon::Purge));
            for (auto b : {Boon::Adrenaline,Boon::Slipstream,Boon::HeatSink})
                p.bonusRanks[unsigned(b)] = std::uint8_t(rank-1);
            p.bonusRanks[unsigned(Boon::Purge)] = std::uint8_t(std::min(rank,2)-1);
            p.afflictions = {.075f,.07f,.1f,0.f};
            p.ultimate=100.f;
            const Player acknowledged=p;
            GuestView view;
            view.receive(world,0,0);
            view.sample(map,0);
            std::array<Input,MaxPlayers> input{};
            for (int tick=1;tick<=12;++tick) {
                Input& c = input[0];
                c.move={1.f,0.f}; c.aim=.16f*tick;
                c.attack=tick==1 && button==0;
                c.dash=tick==1 && button==1;
                c.cast=tick==1 && button==2;
                c.ultimate=tick==1 && button==3;
                view.submit(c,tick);
                sim.step(input);
                const auto sample = view.sample(map,TickDt);
                const auto& body = sample.players[0];
                CHECK(sample.eventCount==0);
                CHECK(body.action==p.action && body.combo==p.combo);
                CHECK(body.castingUltimate==p.castingUltimate);
                CHECK(std::abs(body.phase-p.phase)<.0002f && dist(body.pos,p.pos)<.0002f);
                CHECK(dist(dir(body.yaw),dir(p.yaw))<.0001f);
                CHECK(body.afflictions==acknowledged.afflictions && body.hp==acknowledged.hp);
                CHECK(body.boons==acknowledged.boons && body.bonusRanks==acknowledged.bonusRanks);
                CHECK(body.castCd==0 && body.dashCd==0 && body.energy==acknowledged.energy);
                CHECK(body.invuln==acknowledged.invuln && body.ultimate==100.f && body.shield==acknowledged.shield);
            }
            const auto m = view.metrics();
            CHECK(m.predictedActions==1 && !m.confirmedActions && !m.hardSnaps);
        }
    }

    // A single curse grants just enough energy for a buffered power at
    // Purge II. The projected pose can spend it, the guest HUD must wait.
    for (int rank : {1,2}) {
        Sim sim(map,Diver::Sable);
        auto& p=sim.state.players[0];
        p.boons=1u<<unsigned(Boon::Purge);
        p.bonusRanks[unsigned(Boon::Purge)]=std::uint8_t(rank-1);
        p.energy=33;
        p.risk=5; // No passive regeneration across the threshold.
        p.afflictions[0]=2.f;
        GuestView view;
        view.receive(sim.state,0,0);
        view.sample(map,0);
        for (int tick=1; tick<=14; ++tick) {
            Input c{};
            c.dash=tick==1;
            c.cast=tick==8;
            view.submit(c,tick);
            sim.step({c});
            const auto shown=view.sample(map,TickDt).players[0];
            CHECK(shown.action==p.action && std::abs(shown.phase-p.phase)<.0002f);
            CHECK(shown.energy==33 && shown.afflictions[0]==2.f && shown.castCd==0);
        }
        CHECK(p.action==(rank==1 ? Action::Idle : Action::Cast));
        CHECK(p.energy==(rank==1 ? 38.f : 1.f));
    }

    // A Rewind Coil refunds a regular power at release. Preview only
    // the newly available blink, leaving the displayed cooldown alone.
    for(bool coil:{false,true}){
        Sim sim(map,Diver::Mote);
        auto& p=sim.state.players[0];
        p.items.copies[unsigned(ItemId::Rewind)]=std::uint16_t(coil);
        p.dashCd=.9f;
        sim.step({Input{.cast=true}});
        for(int i=1;i<18;++i)sim.step({});
        const float cooldown=p.dashCd;
        GuestView guest;
        guest.receive(sim.state,0,18);guest.sample(map,0);
        for(int tick=19;tick<=29;++tick){
            Input c{};c.dash=tick==22;
            guest.submit(c,tick);sim.step({c});
            const auto shown=guest.sample(map,TickDt).players[0];
            CHECK(shown.dashCd==cooldown && shown.action==p.action);
            CHECK(dist(shown.pos,p.pos)<.0001f);
        }
        CHECK(p.action==(coil?Action::Dash:Action::Cast));
    }

    // A dead uplink with a live downstream must still retire unconfirmed
    // movement. Fresh snapshots alone are not proof that input was received.
    GuestView oneWay;
    State blocked = example();
    oneWay.receive(blocked,1,0);
    oneWay.sample(map,0);
    Input walk;
    walk.move={1,0};
    Player frozen{};
    for (int tick=1;tick<=100;++tick) {
        if (tick%3==0) {
            blocked.tick+=3;
            oneWay.receive(blocked,1,0);
        }
        oneWay.submit(walk,tick);
        frozen = oneWay.sample(map,TickDt).players[1];
    }
    CHECK(frozen.action==Action::Idle && dist(frozen.pos,blocked.players[1].pos)<.002f);
    blocked.tick+=3;
    oneWay.receive(blocked,1,100);
    oneWay.submit(walk,101);
    CHECK(oneWay.sample(map,TickDt).players[1].action==Action::Run);

    // Do not play the last acknowledged swing a second time when a silent
    // host times out after recovery has already finished on screen.
    GuestView silent;
    blocked.players[1].action=Action::Attack;
    blocked.players[1].phase=.80f;
    blocked.players[1].duration=.40f;
    silent.receive(blocked,1,0);
    silent.sample(map,0);
    for (int tick=1;tick<=45;++tick) {
        silent.submit({},tick);
        const Player pose=silent.sample(map,TickDt).players[1];
        if (tick>6) CHECK(pose.action==Action::Idle);
    }

    // Waiting for the host on the starting line must not bank an extra
    // animation tick. A late packet in the same session still reconciles.
    GuestView joining;
    State start = example(0);
    joining.receive(start,1,0);
    for (int t=0;t<30;++t) joining.sample(map,TickDt);
    start.tick=3;
    joining.receive(start,1,0);
    Input launch;
    launch.dash=true;
    joining.submit(launch,1);
    const Player first = joining.sample(map,TickDt).players[1];
    CHECK(std::abs(first.phase-TickDt/diverDashTime(first.diver))<.0001f);
    start.tick+=16;
    start.players[1].pos.x+=3.f;
    joining.receive(start,1,1);
    const Player corrected = joining.sample(map,TickDt).players[1];
    CHECK(dist(corrected.pos,first.pos)<.20f && joining.metrics().hardSnaps==0);

    // A host-denied dash causes a gradual correction. A replayed button
    // with the old sequence can never spend it again, even across wrap.
    GuestView view;
    State s = example();
    auto& p = s.players[1];
    const auto end = std::numeric_limits<std::uint32_t>::max();
    view.receive(s,1,end-1);
    view.sample(map,0);
    Input i; i.dash=true; i.aim=.4f;
    view.submit(i,end);
    const Player dash = view.sample(map,TickDt).players[1];
    CHECK(dash.action==Action::Dash && dist(dash.pos,p.pos)>.5f);
    s.tick+=3; p.dashCd=.90f;
    view.receive(s,1,end);
    view.submit(i,end);
    view.submit({},0);
    const auto rejected = view.sample(map,TickDt);
    CHECK(rejected.players[1].action==Action::Idle && rejected.eventCount==0);
    CHECK(dist(rejected.players[1].pos,p.pos)<dist(dash.pos,p.pos));
    CHECK(dist(rejected.players[1].pos,p.pos)>.05f);
    for (int t=1;t<=25;++t) {
        view.submit({},t);
        if (t%3==0) { s.tick+=3; view.receive(s,1,t); }
        CHECK(view.sample(map,TickDt).players[1].action==Action::Idle);
    }
    CHECK(view.metrics().predictedActions==1 && view.metrics().confirmedActions==0);
    CHECK(view.metrics().maxCorrection>0 && view.metrics().hardSnaps==0);
    s.tick+=3; p.pos.x+=9;
    view.receive(s,1,25);
    CHECK(view.sample(map,TickDt).players[1].pos==p.pos && view.metrics().hardSnaps==1);
    view.reset();
    CHECK(!view.metrics().samples && !view.metrics().hardSnaps && !view.metrics().predictedActions);
}

void recoverAroundCover() {
    // Sable can cross the far end of a kiosk in a single missed dash.
    // Reconciling directly through the wall used to jump nearly six metres.
    auto map=arena();
    for (int z=12;z<=16;++z)
        for (int x=13;x<=15;++x) map.tiles[z*MapSize+x]=Tile::Block;
    for (int fps : {30,60,144}) {
        GuestView guest;
        State s=example();
        Player& p=s.players[1];
        p.diver=Diver::Sable;
        p.pos={11.3f,14.5f};
        guest.receive(s,1,0);
        Vec2 previous=guest.sample(map,0).players[1].pos;
        p.pos.x+=5.697f;
        s.tick+=18;
        guest.receive(s,1,0);
        for (int frame=0;frame<fps;++frame) {
            const auto at=guest.sample(map,1.f/fps).players[1].pos;
            CHECK(map.walkable(at) && map.clearSegment(previous,at,.38f));
            CHECK(dist(at,previous)<22.01f/fps);
            previous=at;
        }
        CHECK(guest.metrics().hardSnaps==0 && dist(previous,p.pos)<.005f);
    }
}

void crowdAndAdaptiveDelay() {
    const auto map = arena();
    GuestView view;
    auto s = example();
    s.enemyCount = MaxEnemies;
    s.hazardCount = MaxHazards;
    for (int i=0;i<MaxEnemies;++i) {
        auto& e = s.enemies[i];
        e.id=500+i; e.action=EnemyAction::Chase; e.radius=.45f; e.hp=30;
        e.pos={10.f+float(i%16)*4.f,10.f+float(i/16)*4.f};
        e.vel={1.f,0};
    }
    for (int i=0;i<MaxHazards;++i) {
        auto& h = s.hazards[i];
        h.id=800+i; h.kind=HazardKind::Bolt; h.duration=4.f; h.radius=.15f;
        h.pos={10.f+float(i%16)*4.f,10.f+float(i/16)*4.f};
        h.vel={1.f,0};
    }
    view.receive(s,1,0);
    view.sample(map,0);
    const float quiet = view.metrics().interpolationMs;
    auto deliver = [&](int gap) {
        for (int tick=0;tick<gap;++tick) view.sample(map,TickDt);
        s.tick+=gap;
        for (auto& e:s.enemies) e.pos.x+=gap*TickDt;
        for (auto& h:s.hazards) h.pos.x+=gap*TickDt;
        std::reverse(s.enemies.begin(),s.enemies.end());
        std::reverse(s.hazards.begin(),s.hazards.end());
        view.receive(s,1,0);
    };
    for (int gap:{3,3,3,6,9,6,9,6}) deliver(gap);
    const auto sample = view.sample(map,0);
    for (int i=0;i<MaxEnemies;++i) {
        CHECK(sample.enemies[i].id==s.enemies[i].id);
        CHECK(dist(sample.enemies[i].pos,s.enemies[i].pos)<.15f);
    }
    for (int i=0;i<MaxHazards;++i) {
        CHECK(sample.hazards[i].id==s.hazards[i].id);
        CHECK(dist(sample.hazards[i].pos,s.hazards[i].pos)<.15f);
    }
    CHECK(view.metrics().interpolationMs>quiet+10.f && view.metrics().interpolationMs<93.f);
    for (int i=0;i<60;++i) deliver(3);
    CHECK(view.metrics().interpolationMs<quiet+1.f);
}


bool sameEvent(const Event& a, const Event& b) {
    return a.kind==b.kind && a.element==b.element && a.slot==b.slot && a.id==b.id &&
           a.value==b.value && a.from==b.from && a.to==b.to;
}

bool launch(const Event& e,int local) {
    return e.slot==local && (e.kind==EventKind::Swing || e.kind==EventKind::Dash ||
                             ((e.kind==EventKind::Rail || e.kind==EventKind::Spell) && e.value<2));
}

int launchTag(const Event& e) {
    return 10*int(e.kind) + int(e.value);
}

// These are precisely the events seen by targeting, recoil, audio and FX.
// All partner actions, powered shots and confirmed contacts stay in order.
// Restore the exact original batch, including every suppressed host launch.
void present(GuestView& guest, State& s, int local, std::vector<int>& visible) {
    const auto events = s.events;
    const int n = s.eventCount;
    guest.presentCues(s);
    int original = 0;
    for (int i=0;i<s.eventCount;++i) {
        const auto& e = s.events[i];
        if (launch(e,local)) {
            visible.push_back(launchTag(e));
            continue;
        }
        while (original<n && launch(events[original],local)) ++original;
        CHECK(original<n && sameEvent(events[original],e));
        ++original;
    }
    while (original<n && launch(events[original],local)) ++original;
    CHECK(original==n);
    guest.restoreEvents(s);
    CHECK(n==s.eventCount);
    for (int i=0;i<n;++i) CHECK(sameEvent(events[i],s.events[i]));
}

void localCues() {
    const Map map = arena();
    GuestView view;
    auto s = example();
    auto& p = s.players[1];
    view.receive(s,1,0);
    view.sample(map,0);
    Input attack;
    attack.attack=true; attack.aim=.75f; attack.element=1;
    view.submit(attack,1);
    auto shown=view.sample(map,TickDt);
    CHECK(shown.eventCount==0);
    view.presentCues(shown);
    view.presentCues(shown);
    CHECK(shown.eventCount==1);
    const Event swing=shown.events[0];
    CHECK(swing.kind==EventKind::Swing && swing.element==Element::Fire && !swing.id && swing.slot==1);
    CHECK(dist(normalized(swing.to-swing.from),dir(attack.aim))<.0001f);
    view.restoreEvents(shown);
    CHECK(!shown.eventCount);
    view.presentCues(shown);
    CHECK(!shown.eventCount);

    // The same packet contains a matching local swing, a partner's swing,
    // a hit, a kill, a powered beam and an unrelated local follow-up.
    p=shown.players[1];
    s.tick+=3; s.eventCount=6;
    s.events[0]=swing;
    s.events[1]=swing; s.events[1].slot=0;
    s.events[2]={EventKind::Hit,Element::Fire,p.pos,p.pos,42.f,1,33};
    s.events[3]={EventKind::Kill,Element::Fire,p.pos,p.pos,4.f,1,33};
    s.events[4]={EventKind::Rail,Element::Arc,p.pos,p.pos,3.f,1,9};
    s.events[5]=swing; s.events[5].value=1.f;
    view.receive(s,1,1);
    shown=view.sample(map,TickDt);
    view.presentCues(shown);
    CHECK(shown.eventCount==5);
    for (int i=0;i<5;++i) CHECK(sameEvent(shown.events[i],s.events[i+1]));
    view.restoreEvents(shown);
    CHECK(shown.eventCount==6 && sameEvent(shown.events[0],swing));

    // A buffered tap makes no sound until the blade clears its contact.
    view.reset(); s=example();
    p.action=Action::Attack; p.duration=.4f; p.phase=.48f;
    view.receive(s,1,0);
    view.sample(map,0);
    Input dodge; dodge.dash=true; dodge.move={0,1};
    int dashes=0;
    for (int tick=1;tick<=9;++tick) {
        view.submit(tick==1 ? dodge : Input{},tick);
        shown=view.sample(map,TickDt);
        view.presentCues(shown);
        if (shown.eventCount) {
            CHECK(tick==3 && shown.eventCount==1 && shown.players[1].action==Action::Dash);
            CHECK(shown.events[0].kind==EventKind::Dash && shown.events[0].id==0);
            ++dashes;
        }
        view.restoreEvents(shown);
    }
    CHECK(dashes==1);

    // A rejected prediction cannot swallow another local launch.
    view.reset(); s=example();
    view.receive(s,1,0);
    view.sample(map,0);
    view.submit(dodge,1);
    shown=view.sample(map,TickDt);
    view.presentCues(shown);
    CHECK(shown.eventCount==1);
    const auto denied=shown.events[0];
    view.restoreEvents(shown);
    s.tick+=3; p.dashCd=2.f;
    view.receive(s,1,1);
    shown=view.sample(map,TickDt);
    view.presentCues(shown); CHECK(!shown.eventCount); view.restoreEvents(shown);
    s.tick+=3; s.eventCount=1; s.events[0]=denied;
    view.receive(s,1,3);
    shown=view.sample(map,TickDt);
    view.presentCues(shown);
    CHECK(shown.eventCount==1 && !view.metrics().matchedLaunches);
    view.restoreEvents(shown);
}

void railCues() {
    auto map = arena();
    for(int z=0;z<MapSize;++z) map.tiles[z*MapSize+18]=Tile::Block;
    for (bool scatter : {false,true}) {
        GuestView view;
        auto s=example();
        auto& p=s.players[1];
        p.diver=Diver::Sable; p.reach=diverReach(p.diver); p.alternate=scatter;
        s.enemyCount=1;
        auto& target=s.enemies[0]; target.id=32; target.hp=40; target.radius=.45f;
        target.pos=p.pos+Vec2{3.8f,0};
        view.receive(s,1,0);
        view.sample(map,0);
        Input cmd;
        cmd.attack=true;
        for (int i=1;i<=3;++i) {
            cmd.aim=-.35f;
            view.submit(cmd,i);
            auto wait=view.sample(map,TickDt);
            view.presentCues(wait);
            CHECK(!wait.eventCount);
            view.restoreEvents(wait);
        }
        cmd.aim=0; view.submit(cmd,4); // release
        cmd.aim=1; view.submit(cmd,5); // post-release turn, same draw
        auto screen=view.sample(map,2*TickDt);
        view.presentCues(screen);
        const int count=scatter ? 3 : 1;
        CHECK(screen.eventCount==count && screen.enemies[0].hp==40);
        for (int i=0;i<count;++i) {
            const auto& e=screen.events[i];
            CHECK(e.kind==EventKind::Rail && !e.id && e.slot==1 && e.value==0.f);
            CHECK(e.to.x<=18.f && map.clearSegment(e.from,e.to));
            if (i==count-1) CHECK(dist(e.to,target.pos)<.001f);
            s.events[i]=e;
            s.events[i].id=target.id;
        }
        view.restoreEvents(screen);
        CHECK(!screen.eventCount);
        s.events[count]={EventKind::Hit,Element::Arc,p.pos,target.pos,28.f,1,target.id};
        s.events[count+1]=s.events[0]; s.events[count+1].slot=0;
        s.events[count+2]=s.events[0]; s.events[count+2].value=3.f;
        s.eventCount=count+3;
        p=screen.players[1]; s.tick+=6;
        view.receive(s,1,5);
        screen=view.sample(map,TickDt);
        view.presentCues(screen);
        CHECK(screen.eventCount==3 && screen.events[0].kind==EventKind::Hit);
        CHECK(screen.events[1].slot==0 && screen.events[2].value==3.f);
        CHECK(view.metrics().matchedLaunches==1 && view.metrics().previewedLaunches==1);
        view.restoreEvents(screen);
        CHECK(screen.eventCount==count+3 && screen.events[0].id==target.id);
    }

    // Never evict real events or play half of an alternate volley just to
    // make room for speculative feedback.
    GuestView full;
    auto s=example();
    s.players[1].diver=Diver::Sable;
    s.players[1].reach=diverReach(Diver::Sable);
    s.players[1].alternate=true;
    full.receive(s,1,0); full.sample(map,0);
    Input c; c.attack=true;
    for (int t=1;t<=3;++t) { full.submit(c,t); full.sample(map,TickDt); }
    s.tick+=3; s.eventCount=MaxEvents-1;
    for (int i=0;i<s.eventCount;++i) s.events[i]={EventKind::Hit,Element::Arc,{},{},1.f,0,1};
    full.receive(s,1,0); full.submit(c,4);
    auto shown=full.sample(map,TickDt);
    full.presentCues(shown);
    CHECK(shown.eventCount==s.eventCount && full.metrics().previewedLaunches==0);
    for (int i=0;i<s.eventCount;++i) CHECK(sameEvent(shown.events[i],s.events[i]));
    full.restoreEvents(shown);
}

void moteCues() {
    auto map=arena();
    for (int i=0;i<RoomCount;++i)map.rooms[i]={map.spawn+Vec2{float(i*8),0},10.f};
    // A blink clipped by a corner still moves as one step. A guest may
    // miss the whole dash animation between two ordinary walking poses.
    for(bool dropped:{false,true}){
        auto blocked=map;
        for(int z=0;z<MapSize;++z)blocked.tiles[z*MapSize+15]=Tile::Block;
        auto s=example();
        auto& p=s.players[1];
        p.diver=Diver::Mote;p.yaw=.31f;
        const auto end=moteBlink(blocked,p.pos,dir(p.yaw));
        CHECK(dist(end,p.pos)<diverDashDistance(p.diver) && blocked.walkable(end));
        GuestView guest;
        guest.receive(s,0,0);guest.sample(blocked,0);
        if(!dropped){
            p.action=Action::Dash;p.phase=.27f;p.duration=diverDashTime(p.diver);
            p.dashCd=diverDashCd(p.diver);
            s.tick+=3;
            guest.receive(s,0,0);
            CHECK(guest.sample(blocked,TickDt).players[1].pos==p.pos);
            p.phase=.56f;
        }
        p.pos=end;p.dashCd=diverDashCd(p.diver)-.2f;
        s.tick+=dropped?12:3;
        guest.receive(s,0,0);
        for(int j=0;j<10;++j)CHECK(guest.sample(blocked,TickDt*.5f).players[1].pos==end);
    }
    for (bool fan:{false,true}) {
        auto s=example();
        auto& p=s.players[1];
        p.diver=Diver::Mote;p.reach=diverReach(p.diver);p.alternate=fan;p.charge=2;
        s.enemyCount=s.remaining=1;
        auto& e=s.enemies[0];
        e.pos=p.pos+Vec2{4,.2f};e.radius=.5f;e.id=411;e.hp=e.maxHp=120.f;
        GuestView guest;
        guest.receive(s,1,0);
        guest.sample(map,0);
        const int count=fan?3:1;
        for(int tick=1;tick<=8;++tick) {
            Input c{};
            c.attack=true;c.aim=tick<8?.8f:0.f;c.element=int(Element::Corruption);
            guest.submit(c,tick);
            auto shown=guest.sample(map,TickDt);
            CHECK(shown.eventCount==0 && shown.players[1].pos==p.pos);
            CHECK(shown.players[1].charge==2 && shown.players[1].yaw==c.aim);
            guest.presentCues(shown);
            CHECK(shown.eventCount==(tick==8?count:0));
            for(int i=0;i<shown.eventCount;++i) {
                const auto& shot=shown.events[i];
                CHECK(shot.kind==EventKind::Spell && shot.slot==1 && !shot.id && shot.value==0);
                CHECK(shot.element==Element::Corruption && shot.from==p.pos);
                if(!i)CHECK(shot.to==e.pos);
                else CHECK(dist(shot.to,p.pos+dir(moteHeading(0,i==1?-1:1))*moteReach(p.reach,true))<.0001f);
                s.events[i]=shot;
            }
            guest.restoreEvents(shown);
            CHECK(!shown.eventCount);
        }
        // The early staff cue may hide the host volley only, never its
        // impact, split rays, the other seat or an unrelated item drop.
        s.tick+=8;
        s.eventCount=count;
        s.events[0].id=e.id;
        s.events[s.eventCount++]={EventKind::Hit,Element::Corruption,p.pos,e.pos,40,1,e.id};
        s.events[s.eventCount++]={EventKind::Spell,Element::Corruption,e.pos,e.pos+Vec2{2,1},2,1,412};
        s.events[s.eventCount++]={EventKind::Spell,Element::Arc,p.pos,e.pos,0,0,e.id};
        s.events[s.eventCount++]={EventKind::Salvage,Element::Arc,e.pos,e.pos,0,1,0};
        p.charge=3;
        guest.receive(s,1,8);
        auto received=guest.sample(map,TickDt);
        guest.presentCues(received);
        CHECK(received.eventCount==4 && received.players[1].charge==3);
        for(int i=0;i<4;++i)CHECK(sameEvent(received.events[i],s.events[count+i]));
        guest.restoreEvents(received);
        CHECK(received.eventCount==s.eventCount && received.events[0].id==e.id);
        CHECK(guest.metrics().previewedLaunches==1 && guest.metrics().matchedLaunches==1);
    }
    for(int cancel:{0,1,2}) {
        Sim sim(map,Diver::Mote);
        auto& s=sim.state;
        auto& p=s.players[0];
        p.ultimate=100;
        s.enemyCount=s.remaining=1;s.eventCount=0;
        auto& e=s.enemies[0];e={};e.id=801;e.hp=e.maxHp=5000;e.pos={60,70};e.duration=300;
        GuestView guest;
        guest.receive(s,0,0);guest.sample(map,0);
        const auto origin=p.pos;
        for(int tick=1;tick<=44;++tick) {
            Input c{};
            c.aim=.04f*tick;c.ultimate=tick==1;
            c.dash=cancel==1 && tick==26;c.cast=cancel==2 && tick==26;
            guest.submit(c,tick);sim.step({c});
            const auto shown=guest.sample(map,TickDt).players[0];
            CHECK(shown.action==p.action && shown.castingUltimate==p.castingUltimate);
            CHECK(std::abs(shown.phase-p.phase)<.0003f && dist(shown.pos,p.pos)<.0003f);
            CHECK(dist(shown.vel,p.vel)<.0001f && dist(dir(shown.yaw),dir(p.yaw))<.0001f);
            if(!cancel && tick<=43)CHECK(shown.castingUltimate);
            if(cancel && tick>=26)CHECK(!shown.castingUltimate);
            if(cancel==1 && shown.action==Action::Dash) {
                CHECK(shown.vel==Vec2{});
                const auto at=shown.phase<moteBlinkPhase?origin:moteBlink(map,origin,dir(shown.yaw));
                CHECK(dist(shown.pos,at)<.0002f);
            }
            if(tick%3==0)guest.receive(s,0,tick);
        }
    }
}

void heldRepeatWindow() {
    auto map=arena();
    for (int i=0;i<RoomCount;++i) map.rooms[i]={map.spawn+Vec2{float(i*8),0},10.f};
    enum class Attempt { First, Second, Third, Tap, Power, Ultimate };
    for (Diver d : {Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Mote}) {
        for (Attempt a : {Attempt::First,Attempt::Second,Attempt::Third,Attempt::Tap,Attempt::Power,Attempt::Ultimate}) {
            Sim host(map,d);
            auto& world=host.state;
            world.enemyCount=world.remaining=1;
            auto& dummy=world.enemies[0];
            dummy={}; dummy.id=1000; dummy.kind=EnemyKind::Elite; dummy.pos={90,90};
            dummy.radius=.5f; dummy.hp=dummy.maxHp=10000; dummy.duration=300;
            auto& p=world.players[0];
            p.ultimate=100.f;
            GuestView guest;
            guest.receive(world,0,0);
            guest.sample(map,0);
            const int repeat=1+int(std::ceil(diverAttackTime(d,0)/TickDt-.00001f));
            const int press=repeat+(a==Attempt::Second ? 2 : a==Attempt::Third ? 3 : 1);
            const bool cancel=a==Attempt::First || a==Attempt::Second;
            const int last=press+(cancel ? int(std::ceil(diverDashTime(d)/TickDt-.00001f)) : 0);
            std::array<Input,MaxPlayers> commands{};
            for (int t=1;t<=last;++t) {
                auto& c=commands[0];
                c.attack=a!=Attempt::Tap || t==1 || t>=repeat-1;
                c.cast=t==press && a==Attempt::Power;
                c.ultimate=t==press && a==Attempt::Ultimate;
                c.dash=t==press && !c.cast && !c.ultimate;
                guest.submit(c,t);
                host.step(commands);
                const Player shown=guest.sample(map,TickDt).players[0];
                CHECK(shown.action==p.action && shown.combo==p.combo);
                CHECK(dist(shown.pos,p.pos)<.0002f && std::abs(shown.phase-p.phase)<.0002f);
                if (t==repeat) CHECK(p.action==Action::Attack && p.combo==1);
                if (t==press) {
                    if (cancel) CHECK(p.action==Action::Dash && p.combo==0 && p.chain>0.f);
                    else CHECK(p.action==Action::Attack && p.combo==1 && p.ultimate==100.f);
                }
                if (t==last && cancel) CHECK(p.action==Action::Attack && p.combo==1);
                if (t%3==0) guest.receive(world,0,t);
            }
        }
    }
}

// Replay real host steps. A 60 Hz input may be held or coalesced by one tick,
// but an intervening button edge survives ahead of newer locomotion. The
// return path is a separate 20 Hz stream with quantization, jitter and loss.
Input combatInput(int tick) {
    constexpr Vec2 directions[]{{1,0},{0,1},{-1,0},{-1,1},{0,-1},{1,-1},{}, {1,1}};
    Input c;
    if (tick < 1 || tick > 495) return c;
    c.move = directions[((tick - 1) / 41) % 8];
    c.aim = .51f * float((tick/27) % 9) - 1.4f;
    c.attack = (tick>=36 && tick<=88) || (tick>=264 && tick<=342) || (tick>=383 && tick<=458);
    c.dash = tick==108 || tick==304 || tick==476;
    c.cast = tick==146;
    c.ultimate = tick==207;
    return c;
}

void quantize(Player& p) {
    const auto q = [](float v, float scale) { return std::round(v*scale) / scale; };
    p.pos = {q(p.pos.x,128), q(p.pos.z,128)};
    p.vel = {q(p.vel.x,128), q(p.vel.z,128)};
    p.yaw = q(p.yaw,8192);
    p.phase = q(p.phase,16384);
    p.duration = q(p.duration,1024);
    p.chain = q(p.chain,1024);
    p.dashCd = q(p.dashCd,256);
    p.castCd = q(p.castCd,256);
}

bool begins(const Player& p, const Player& prev) {
    if (p.action != Action::Dash && p.action != Action::Attack && p.action != Action::Cast) return false;
    return p.action != prev.action || (p.action==Action::Attack && p.combo!=prev.combo) || p.phase+.001f < prev.phase;
}

void combatTrace(Diver diver, int pingMs, int fps, bool alternate=false) {
    constexpr int ticks = 540;
    Map map = arena();
    map.spawn = {44,45};
    for (int i=0;i<RoomCount;++i) map.rooms[i] = {map.spawn + Vec2{float(i*8),0}, 10.f};
    Sim host(map,diver,alternate);
    auto& world = host.state;
    world.eventCount = 0;
    world.enemyCount = world.remaining = 1;
    auto& dummy = world.enemies[0];
    dummy = {};
    dummy.id=1000; dummy.kind=EnemyKind::Elite; dummy.pos={95,95};
    dummy.radius=.5f; dummy.hp=dummy.maxHp=10000; dummy.duration=300;
    auto& hero = world.players[0];
    hero.ultimate = 100;
    struct Packet { int arrival, ack; State state; };
    std::deque<Packet> packets;
    std::vector<Player> authority(ticks+1);
    std::vector<Event> events;
    GuestView view;
    view.receive(world,0,0);
    Player previous = view.sample(map,0).players[0];
    Player last = previous;
    std::vector<int> hostStarts, shownStarts, hostCues, visibleCues;
    const auto tag = [](const Player& p) { return 4*int(p.action) + (p.action==Action::Attack ? p.combo : 0); };
    int ack=0, cancellations=0;
    const int uplink = int(std::lround(.03*pingMs));
    const double downlink = .06 * pingMs - uplink;
    constexpr int jitter[]{-7,2,10,1,17,4,-8,3,6};
    std::array<Input,MaxPlayers> input{};
    for (int t=1; t<=ticks+uplink+2; ++t) {
        const int noise = t%13==5 ? -1 : t%13==9 ? 1 : 0;
        int next = std::clamp(t - uplink + noise, ack, ticks);
        for (int i=ack+1; i<next; ++i) {
            const Input c = combatInput(i);
            if (c.dash || c.cast || c.ultimate || (c.attack && !combatInput(i-1).attack)) {
                next = i;
                break;
            }
        }
        input[0] = combatInput(next);
        if (next==ack) input[0].dash = input[0].cast = input[0].ultimate = false;
        host.step(input);
        CHECK(world.phase == RunPhase::Combat && hero.hp > 0);
        if (next>ack) authority[next] = hero;
        ack = next;
        if (hero.action==Action::Dash && canCancelRepeat(last) && hero.combo!=last.combo) {
            // A valid two-tick cancel has no contact or committed swing.
            // Keep its actual event in the stream to catch late local echoes.
            CHECK(!hostStarts.empty() && hostStarts.back()==tag(last));
            hostStarts.pop_back();
            if (!diverRanged(diver)) {
                CHECK(!hostCues.empty() && hostCues.back()==10*int(EventKind::Swing)+last.combo);
                hostCues.pop_back();
            }
            ++cancellations;
        }
        if (begins(hero,last)) hostStarts.push_back(tag(hero));
        last = hero;
        for (int i=0;i<world.eventCount;++i)
            if (launch(world.events[i],0)) hostCues.push_back(launchTag(world.events[i]));
        events.insert(events.end(),world.events.begin(),world.events.begin()+world.eventCount);
        if (t%3) continue;
        const int n = t/3;
        if (n%13 != 3 && n!=74 && n!=75) {
            const int due = t + int(std::lround(downlink + jitter[n%9]*.06));
            packets.emplace_back(Packet{due,ack,world});
            auto& s = packets.back().state;
            quantize(s.players[0]);
            CHECK(events.size() <= MaxEvents);
            s.eventCount = static_cast<int>(events.size());
            std::copy(events.begin(),events.end(),s.events.begin());
            // Event serial replay on a later snapshot keeps the comparison
            // to the SAME host launch even if its first packet was dropped.
            events.clear();
        }
    }

    std::vector<float> errors;
    int expectedEvents=0, shownEvents=0, firstCut=0, firstDash=0;
    Player latest = previous;
    int sent = 0, firstVisible = 0, firstConfirmed = 0;
    const int frames = ticks*fps/60;
    for (int f=1;f<=frames;++f) {
        const int t = f*60/fps;
        while (!packets.empty() && packets.front().arrival<=t) {
            auto& packet = packets.front();
            view.receive(packet.state,0,packet.ack);
            expectedEvents += packet.state.eventCount;
            latest = packet.state.players[0];
            packets.pop_front();
        }
        while (sent<t) {
            ++sent;
            view.submit(combatInput(sent),sent);
        }
        auto screen = view.sample(map,1.f/fps);
        for (int i=0;i<screen.eventCount;++i)
            if (!firstConfirmed && launch(screen.events[i],0)) firstConfirmed=f;
        present(view,screen,0,visibleCues);
        if (!firstVisible && !visibleCues.empty()) firstVisible=f;
        const auto& p = screen.players[0];
        shownEvents += screen.eventCount;
        CHECK(shownEvents == expectedEvents);
        CHECK(p.energy == latest.energy && p.ultimate == latest.ultimate && p.dashCd == latest.dashCd);
        CHECK(p.hp == latest.hp && p.castCd == latest.castCd && p.charge == latest.charge);
        CHECK(map.walkable(p.pos) && std::isfinite(p.yaw));
        if (!firstCut && p.action==Action::Attack) firstCut=t;
        if (!firstDash && p.action==Action::Dash) firstDash=t;
        if (begins(p,previous)) shownStarts.push_back(tag(p));
        if (authority[t].active) {
            const auto& hostPose=authority[t];
            Vec2 localPos=p.pos,hostPos=hostPose.pos;
            // Movement coalescing may shift the single blink tick by one
            // command. Compare both landing points in just that window.
            // A missing, doubled or smeared blink still fails the bounds.
            if(diver==Diver::Mote && p.action==Action::Dash && hostPose.action==Action::Dash &&
               (p.phase<moteBlinkPhase)!=(hostPose.phase<moteBlinkPhase)){
                CHECK(std::abs(p.phase-hostPose.phase)*p.duration<2.01f*TickDt);
                if(p.phase<moteBlinkPhase)localPos=moteBlink(map,localPos,dir(p.yaw));
                else hostPos=moteBlink(map,hostPos,dir(hostPose.yaw));
            }
            errors.push_back(dist(localPos,hostPos));
        }
        previous=p;
    }
    std::sort(errors.begin(),errors.end());
    const float p95 = errors[errors.size()-1-errors.size()/20];
    std::cout << "Combat " << fps << " fps " << diverName(diver) << " " << pingMs << " ms"
              << " cut/dash delay " << firstCut-36 << "/" << firstDash-108 << " ticks"
              << " starts " << shownStarts.size() << "/" << hostStarts.size()
              << " error p95/max " << p95 << "/" << errors.back() << " m";
    const auto m = view.metrics();
    std::cout << (alternate ? " alternate" : "") << " cues " << visibleCues.size() << "/" << hostCues.size()
              << " first visible/host " << firstVisible << "/" << firstConfirmed
              << " matched " << m.matchedLaunches << "/" << m.previewedLaunches << " lead p95 " << m.launchLeadP95Ms;
    std::cout << " correction p95/max " << m.p95Correction << "/" << m.maxCorrection
              << " m confirmations " << m.confirmedActions << "/" << m.predictedActions
              << " feedback p95 " << m.feedbackP95Ms << " ms gap " << m.snapshotGapMaxMs << " ms\n";
    // This dash can be buffered behind Vesper's active third cut.
    CHECK(firstCut==36 && firstDash>=108 && firstDash<=(fps==30 ? 112 : 111));
    CHECK(shownStarts==hostStarts && m.predictedActions==shownStarts.size());
    if (diver==Diver::Rook && pingMs==200) CHECK(cancellations==1);
    CHECK(visibleCues==hostCues);
    CHECK(firstVisible>0 && firstVisible<firstConfirmed);
    const int firstTick = firstVisible * 60 / fps;
    CHECK(diver==Diver::Mote ? (firstTick>=42 && firstTick<=44) :
          diver==Diver::Sable ? (firstTick>=38 && firstTick<=40) : firstTick==36);
    CHECK(m.launchLeadP95Ms>=pingMs-40 && m.launchLeadP95Ms<pingMs+180);
    CHECK(m.previewedLaunches>0 && m.matchedLaunches==m.previewedLaunches);
    CHECK(m.samples==static_cast<unsigned>(frames) && m.hardSnaps==0);
    CHECK(m.confirmedActions+2 >= m.predictedActions && m.confirmedActions<=m.predictedActions);
    CHECK(m.feedbackP95Ms>=pingMs-20 && m.feedbackP95Ms<=pingMs+160);
    CHECK(m.snapshotGapMaxMs>=145 && m.snapshotGapMaxMs<=220);
    // The comparison pose is on a whole command tick. At high display
    // rates the guest can already be a fractional dash step ahead of it.
    CHECK(p95<(fps>60 ? .27f : .22f) && errors.back()<(fps>60 ? 1.38f : .90f));
    CHECK(m.p95Correction<2.f/fps && m.maxCorrection<.11f);
}

} // namespace

int main() {
    try {
        eventsAndAuthority();
        relayOutage();
        localControl();
        identitiesAndClock();
        releaseAndDash();
        confirmedBlade();
        diverMotion();
        steering();
        walkWithAuthority();
        previewsAndRejections();
        localCues();
        railCues();
        moteCues();
        heldRepeatWindow();
        recoverAroundCover();
        crowdAndAdaptiveDelay();
        for (int fps : {30,60,90,120,144,240}) combatTrace(Diver::Rook,200,fps);
        for (int fps : {30,60,90,120,144,240})
            for (int ping : {80,180,260,350})
                for (Diver d : {Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Mote}) combatTrace(d,ping,fps);
        for (int fps : {30,60,90,120,144,240})
            for (int ping : {80,180,260,350})
                for(Diver d:{Diver::Sable,Diver::Mote})combatTrace(d,ping,fps,true);
        for (int fps : {30, 60, 90, 120, 144})
            for (int ping : {40, 80, 96, 150, 180, 260, 350}) jitter(fps, ping);
        std::cout << "PASS guest presentation\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL guest presentation " << error.what() << '\n';
        return 1;
    }
}
