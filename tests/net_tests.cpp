#include "net.hpp"
#include "dedicated.hpp"
#include "expedition.hpp"
#include "pilot.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <enet/enet.h>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace ml;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(std::string("line ") + std::to_string(__LINE__) + " " #expr); } while (false)
#define WAIT(expr) wait([&] { return (expr); }, pump, #expr)

template<class Predicate, class Pump>
void wait(Predicate ready, Pump pump, const char* name) {
    const auto limit = Clock::now() + 4s;
    while (!ready()) {
        pump();
        if (Clock::now() >= limit) throw std::runtime_error(std::string("timeout waiting for ") + name);
        std::this_thread::sleep_for(1ms);
    }
}

bool approxEqual(float a, float b, float eps = .005f) { return std::abs(a - b) <= eps; }

constexpr Party mixed{Diver::Vesper, Diver::Rook, Diver::Sable, Diver::Sable};
// A mobility swap, an ultimate swap, both, and neither. The two Sables
// deliberately make different choices even when using the same primary.
constexpr std::array<std::uint8_t, MaxPlayers> swaps{1, 2, 3, 0};

State example(std::uint32_t tick = 10) {
    State s;
    s.seed = 0xFACEB00Cu;
    s.runSeed = 0xCAB00D1Eu;
    s.depth = 65537;
    s.tick = tick;
    s.phase = RunPhase::Combat;
    s.room = RoomCount - 2;
    s.wave = 2;
    s.remaining = 3;
    s.kills = 310;
    s.objective = {6.8f, 98.041f};
    for (int i = 0; i < MaxPlayers; ++i) {
        auto& p = s.players[i];
        p.active = true;
        p.diver = mixed[i];
        p.charge = static_cast<std::uint8_t>(i);
        p.alternate = i == 2;
        p.tune = swaps[i];
        p.risk = i - 1;
        p.ultimate = i == 2 ? std::nextafter(100.f, 0.f) : i == 3 ? 100.f : 23.75f * i;
        p.renown = i == 3 ? 0xFFFFFFFFu : 40029u * i;
        p.pos = {32.07f + i, 67.9f}; p.vel = {-3.8f, .25f}; p.yaw = -2.7f; p.stride = 72.25f;
        p.hp = 14.375f; p.maxHp = 225; p.energy = 33; p.maxEnergy = 131;
        p.element = Element::Corruption; p.action = i >= 2 ? Action::Cast : Action::Attack;
        p.combo = i; p.castingUltimate = i == 2;
        p.phase = .332f; p.duration = .781f; p.chain = .12f; p.invuln = .035f;
        p.dashCd = .22f; p.castCd = 4.5f; p.hurt = .031f; p.revive = .941f;
        p.choosing = i == 1;
        p.choices = {Boon::Adrenaline, Boon::Longwave, Boon::HighVoltage};
        p.level = 4; p.kills = i * 98000; p.boons = 1u << 14; p.reach = diverReach(p.diver) + .9f;
    }
    s.enemyCount = 2;
    auto& boss = s.enemies[1];
    boss.id = 0xCAFED00Du; boss.kind = EnemyKind::Boss; boss.action = EnemyAction::Strike;
    boss.pos = {22.05f, 90.74f}; boss.vel = {-0.5f, -9.5f}; boss.target = {20.25f, 91.95f};
    boss.yaw = 2.972f; boss.hp = 17863.25f; boss.maxHp = 19500; boss.radius = 2.14f; boss.stride = 110.0f;
    boss.phase = .341f; boss.duration = 1.92f; boss.hurt = .068f; boss.burning = 1.5f;
    boss.corrupted = 2.6f; boss.pattern = 5; boss.stage = 2;
    s.hazardCount = 2;
    s.hazards[1] = {41, HazardKind::Shockwave, Element::Fire, {39, 12}, {35, 2}, {-1.725f, 20}, 3.5f, .4f, 2.25f, false};
    s.pickupCount = 1;
    s.pickups[0] = {112, PickupKind::Cache, {51.327f, 106.147f}};
    s.eventCount = 2;
    s.events[0] = {EventKind::Hit, Element::Arc, {42.414f, 31.81f}, {42, 32}, 357.9f, 2, 0xABCD1234u};
    s.events[1] = {EventKind::Kill, Element::Fire, {43, 30}, {42, 31}, 451, -1, 91};
    return s;
}

void roundTrip(const State& s, const State& sent = example()) {
    CHECK(s.seed == sent.seed && s.tick == 10 && s.room == 3 && s.wave == 2 && s.remaining == 3 && s.kills == 310);
    CHECK(s.runSeed == sent.runSeed && s.depth == sent.depth);
    CHECK(dist(s.objective, sent.objective) < .006f);
    CHECK(s.enemyCount == 2 && s.hazardCount == 2 && s.pickupCount == 1 && s.eventCount == 2);
    for (int i = 0; i < MaxPlayers; ++i) {
        const auto& a = s.players[i];
        const auto& b = sent.players[i];
        CHECK(a.active && approxEqual(a.yaw, b.yaw, .0001f) && a.stride == b.stride);
        CHECK(a.diver == b.diver && a.charge == b.charge);
        CHECK(a.alternate == b.alternate && a.risk == b.risk);
        CHECK(a.tune == b.tune && a.castingUltimate == b.castingUltimate);
        CHECK(a.ultimate == b.ultimate && a.renown == b.renown);
        CHECK(dist(a.pos, b.pos) < .006f && dist(a.vel, b.vel) < .006f);
        CHECK(a.hp == b.hp && a.maxHp == b.maxHp && a.energy == b.energy && a.maxEnergy == b.maxEnergy);
        CHECK(a.element == b.element && a.action == b.action && a.combo == b.combo);
        CHECK(approxEqual(a.phase, b.phase, .0001f) && approxEqual(a.duration, b.duration) && approxEqual(a.chain, b.chain));
        CHECK(approxEqual(a.dashCd, b.dashCd) && approxEqual(a.castCd, b.castCd) && approxEqual(a.invuln, b.invuln));
        CHECK(approxEqual(a.hurt, b.hurt) && approxEqual(a.revive, b.revive) && a.choosing == b.choosing);
        CHECK(a.choices == b.choices && a.boons == b.boons && a.level == b.level && a.kills == b.kills);
        CHECK(approxEqual(a.reach, b.reach));
    }
    const auto& b = s.enemies[1];
    CHECK(b.kind == EnemyKind::Boss && b.action == EnemyAction::Strike && b.id == 0xCAFED00Du && b.stage == 2);
    CHECK(approxEqual(b.target.z, 91.95f) && b.hp == 17863.25f && b.maxHp == 19500 && approxEqual(b.corrupted, 2.6f));
    CHECK(s.hazards[1].id == 41 && s.hazards[1].kind == HazardKind::Shockwave && !s.hazards[1].hostile);
    CHECK(approxEqual(s.hazards[1].vel.x, -1.725f) && approxEqual(s.hazards[1].phase, .4f));
    CHECK(s.pickups[0].kind == PickupKind::Cache && approxEqual(s.pickups[0].pos.z, 106.147f));
    CHECK(s.events[0].slot == 2 && s.events[0].id == 0xABCD1234u && s.events[0].value == 357.9f);
    CHECK(s.events[1].kind == EventKind::Kill && s.events[1].slot == -1);
}

void addressAndKey() {
    Net host, client;
    CHECK(!host.connected() && !host.joining() && !host.hosting() && host.slot() == -1 && host.roster() == 0);
    CHECK(host.epoch() == 0);
    CHECK(!host.host(0, "!", true));
    CHECK(host.host(0, {}, true));
    CHECK(host.port() != 0 && host.key().size() == 8 && host.roster() == 1);
    CHECK(!client.host(host.port(), "busy", true));
    CHECK(!client.join("127.0.0.1", 0, host.key()));
    CHECK(!client.join("127.0.0.1", host.port(), ""));
    CHECK(!client.join("127.0.0.1", host.port(), "punctuation!"));
    CHECK(!client.join("127.0.0.1", host.port(), std::string(25, 'A')));
    CHECK(!client.join("127.0.0.1", host.port(), host.key(), static_cast<Diver>(3)));
    CHECK(!client.join("127.0.0.1", host.port(), host.key(), static_cast<Diver>(255)));
    CHECK(!client.join("127.0.0.1", host.port(), host.key(), Diver::Rook, true, 4));
    CHECK(!client.join("127.0.0.1", host.port(), host.key(), Diver::Sable, false, 255));
    CHECK(!client.joining() && !client.connected() && host.roster() == 1);
    for (const auto* addr : {"", "127.0.0.1:42963", "localhost/", "::1", "127..1", "-bad", "0.0.0.0", "255.255.255.255"})
        CHECK(!client.join(addr, host.port(), host.key()));
    CHECK(client.join("localhost", host.port(), host.key()));
    client.close(); // Cancellation during resolution must not mutate a subsequent join.
    CHECK(!client.joining() && !client.connected() && client.key().empty());
    auto pump = [&] { host.poll(); client.poll(); };
    CHECK(client.join("127.0.0.1", host.port(), "BAD-INVITE"));
    WAIT(!client.joining());
    CHECK(!client.connected() && client.status().find("key") != std::string_view::npos);
    CHECK(host.roster() == 1 && host.stats().rejected == 1);
    CHECK(client.join(" localhost ", host.port(), host.key()));
    WAIT(client.connected());
    CHECK(client.slot() == 1 && host.roster() == 3);
    host.close();
    WAIT(!client.connected());
    CHECK(client.status().find("closed") != std::string_view::npos && client.slot() == -1);
    // A full-length key still fits in the guest control message with a diver.
    CHECK(host.host(0, std::string(24, 'Z'), true));
    CHECK(client.join("127.0.0.1", host.port(), host.key(), Diver::Sable, true, 3));
    WAIT(client.connected());
    CHECK(host.party()[1] == Diver::Sable && host.alternates() == 0x222 && !client.resumed());
}

void party() {
    Net host, extra;
    std::array<Net, MaxPlayers - 1> guests;
    CHECK(host.host(0, " test-Key ", true));
    CHECK(!host.dedicated());
    CHECK(host.key() == "TEST-KEY" && host.hosting() && host.connected() && host.slot() == 0);
    auto pump = [&] {
        host.poll();
        for (auto& guest : guests) guest.poll();
        extra.poll();
    };
    for (int i = 0; i < MaxPlayers - 1; ++i) {
        auto& guest = guests[i];
        CHECK(guest.join("127.0.0.1", host.port(), "Test-key", mixed[i + 1], i == 1, swaps[i + 1]));
        WAIT(guest.connected());
        CHECK(guest.slot() == i + 1 && !guest.hosting() && !guest.dedicated() && !guest.joining());
    }
    CHECK(host.roster() == 15 && host.party() == mixed && host.alternates() == 0x644);
    CHECK(!host.ping(-1) && !host.ping(0) && !host.ping(MaxPlayers) && !guests[0].ping(1));
    CHECK(host.ping(1) > 0 && host.ping(2) > 0 && host.ping(3) > 0);
    CHECK(host.ping() == std::max({host.ping(1), host.ping(2), host.ping(3)}));
    CHECK(host.epoch() != 0 && guests[0].epoch() == host.epoch());
    CHECK(extra.join("127.0.0.1", host.port(), host.key()));
    WAIT(!extra.joining());
    CHECK(!extra.connected() && extra.status().find("full") != std::string_view::npos && host.roster() == 15);
    auto state = example();
    state.phase = RunPhase::Choice;
    for (int i = 1; i < MaxPlayers; ++i) state.players[i].choosing = true;
    host.publish(state);
    State received;
    for (auto& guest : guests) {
        WAIT(guest.receive(received));
        roundTrip(received, state);
        CHECK(guest.roster() == 15 && !guest.receive(received));
        CHECK(guest.ping() >= 0 && guest.port() == host.port());
    }
    CHECK(host.stats().snapshotsSent == 3);
    for (int i = 0; i < MaxPlayers - 1; ++i) {
        Input input;
        input.move = {4, -3}; input.aim = -1.75f; input.attack = true; input.interact = true;
        input.cast = i == 0; input.dash = i == 1; input.cycle = i == 2;
        input.element = static_cast<std::int8_t>(i);
        input.choice = static_cast<std::int8_t>(5 - i);
        input.ultimate = i == 1;
        input.proceed = i == 2;
        guests[i].submit(input);
    }
    WAIT(host.stats().commandsReceived == 3);
    for (int i = 0; i < MaxPlayers - 1; ++i) {
        const auto action = host.input(i + 1);
        CHECK(approxEqual(action.move.x, .8f) && approxEqual(action.move.z, -.6f) && length(action.move) <= 1.00001f);
        CHECK(approxEqual(action.aim, -1.75f) && action.cast == (i == 0) && action.dash == (i == 1) && action.cycle == (i == 2));
        CHECK(action.attack && action.interact && action.choice == 5 - i && action.element == i);
        CHECK(action.ultimate == (i == 1) && action.proceed == (i == 2));
        const auto held = host.input(i + 1);
        CHECK(held.attack && held.interact && !held.cast && !held.dash && !held.cycle && held.choice == -1 && held.element == -1);
        CHECK(!held.ultimate && !held.proceed);
    }
    CHECK(!host.input(-1).attack && !host.input(0).attack && !host.input(4).attack);
    Input invalid;
    invalid.aim = std::numeric_limits<float>::quiet_NaN();
    guests[0].submit(invalid);
    invalid = {}; invalid.element = 3;
    guests[0].submit(invalid);
    invalid = {}; invalid.choice = 6;
    guests[0].submit(invalid);
    invalid.choice = -2;
    guests[0].submit(invalid);
    CHECK(guests[0].stats().rejected == 4 && guests[0].submitted() == 1);
    std::this_thread::sleep_for(325ms);
    CHECK(!host.input(1).attack && !host.input(2).interact && !host.input(3).cycle);
    Input tap;
    tap.dash = true; tap.aim = 2.5f;
    guests[1].submit(tap); guests[1].submit({});
    WAIT(host.stats().commandsReceived == 5);
    CHECK(host.input(2).dash && !host.input(2).dash);

    // A 20 Hz snapshot carries all three 60 Hz event batches. Two snapshots
    // arriving before the next rendered frame must not lose or duplicate hits.
    for (int i = 1; i <= 6; ++i) {
        ++state.tick;
        state.eventCount = 1;
        state.events[0] = (i & 1)
            ? Event{EventKind::Rail, Element::Arc, {8, 7}, {18.5f, 7}, 5, 2, 0}
            : Event{EventKind::Quake, Element::Corruption, {9, 7}, {11, 7}, 4.25f, 1, 4};
        host.publish(state);
        pump();
    }
    WAIT(guests[0].stats().snapshotsReceived == 3);
    CHECK(guests[0].receive(received) && received.tick == 16 && received.eventCount == 6);
    for (int i = 0; i < 6; ++i) {
        const auto& e = received.events[i];
        if (i & 1) CHECK(e.kind == EventKind::Quake && e.slot == 1 && e.value == 4.25f && e.id == 4);
        else CHECK(e.kind == EventKind::Rail && e.slot == 2 && e.value == 5 && e.to.x == 18.5f);
    }
    CHECK(host.party() == mixed);
    host.publish(state);
    CHECK(host.stats().snapshotsSent == 9);
    CHECK(guests[0].acknowledged() == guests[0].submitted() && guests[0].submitted() == 1);

    guests[1].close();
    WAIT(host.roster() == 11);
    CHECK(host.party()[2] == Diver::Vesper); // No stale identity advertised for a free seat.
    CHECK(host.alternates() == 0x200 && !guests[1].resumed());
    CHECK(!host.input(2).attack);
    CHECK(guests[1].join("127.0.0.1", host.port(), host.key(), Diver::Rook, false, 1));
    WAIT(guests[1].connected());
    CHECK(host.roster() == 15 && guests[1].slot() == 2 && host.party() == mixed);
    CHECK(host.alternates() == 0x644 && guests[1].resumed());
    CHECK(host.takeVacated() == 4 && host.takeResumed() == 4);
    CHECK(!host.takeVacated() && !host.takeResumed());
    state.eventCount = 0;
    ++state.tick;
    host.publish(state);
    WAIT(guests[1].receive(received));
    CHECK(received.tick == 17 && received.eventCount == 0 && received.seed == state.seed);
    CHECK(received.players[2].diver == Diver::Sable && received.players[2].charge == 2);
    CHECK(received.players[2].tune == 3 && received.players[2].castingUltimate);

    state.phase = RunPhase::Victory; ++state.tick;
    state.eventCount = 1; state.events[0].kind = EventKind::Victory;
    host.publish(state);
    WAIT(guests[1].receive(received));
    CHECK(received.phase == RunPhase::Victory && received.eventCount == 1 && received.events[0].kind == EventKind::Victory);

    // A same-seed restart can rewind the tick counter. Old edges cannot cross runs.
    const auto oldEpoch = host.epoch();
    guests[0].submit(tap);
    WAIT(host.stats().commandsReceived == 6);
    state = example(1);
    host.publish(state);
    CHECK(!host.input(1).dash);
    WAIT(guests[1].receive(received));
    CHECK(received.tick == 1 && received.phase == RunPhase::Combat && received.eventCount == 2);
    CHECK(host.epoch() != oldEpoch && guests[1].epoch() == host.epoch());
    CHECK(guests[1].acknowledged() == 0 && guests[1].submitted() == 0);
    CHECK(!guests[1].resumed() && host.alternates() == 0x644 && received.players[2].alternate);
    WAIT(guests[0].epoch() == host.epoch());
    guests[0].submit({});
    WAIT(host.stats().commandsReceived == 7);
    CHECK(!host.input(1).dash && host.stats().recoveredEdges == 0);
    state.seed = 1;
    host.publish(state);
    WAIT(guests[1].receive(received));
    CHECK(received.seed == 1 && received.eventCount == 2);

    // Validate packet fragmentation and bounded prefixes under maximum load.
    state.tick += 3;
    state.enemyCount = MaxEnemies; state.hazardCount = MaxHazards;
    state.pickupCount = MaxPickups; state.eventCount = MaxEvents;
    // Use every sparse field, long IDs and distinct endpoints to exercise the
    // raw frame limit, irrespective of how well the resulting packet compresses.
    constexpr std::uint32_t baseId = 0xF0000000u;
    for (int i = 0; i < MaxEnemies; ++i) {
        auto& enemy = state.enemies[i];
        enemy.id = baseId + 100 + i; enemy.hp = 123.f + i; enemy.maxHp = 200;
        enemy.vel = {1, 2}; enemy.phase = .4f; enemy.duration = .8f; enemy.hurt = .2f;
        enemy.burning = 2; enemy.corrupted = 3; enemy.pattern = 1;
    }
    for (int i = 0; i < MaxHazards; ++i) {
        auto& hazard = state.hazards[i];
        hazard.id = baseId + 500 + i; hazard.to = {7, 8}; hazard.vel = {1, 2};
    }
    for (int i = 0; i < MaxPickups; ++i) state.pickups[i].id = baseId + 800 + i;
    for (int i = 0; i < MaxEvents; ++i)
        state.events[i] = {EventKind::Rail, Element::Arc, {1, 2}, {9, 4}, 5, 2, baseId + 900 + i};
    host.publish(state);
    WAIT(guests[1].receive(received));
    CHECK(received.enemyCount == MaxEnemies && received.enemies.back().id == baseId + 100 + MaxEnemies - 1);
    CHECK(received.hazardCount == MaxHazards && received.hazards.back().id == baseId + 500 + MaxHazards - 1);
    CHECK(received.pickupCount == MaxPickups && received.pickups.back().id == baseId + 800 + MaxPickups - 1);
    CHECK(received.eventCount == MaxEvents && received.events.back().id == baseId + 900 + MaxEvents - 1);
    CHECK(received.players[3].diver == Diver::Sable && received.players[3].charge == 3);
    CHECK(host.stats().maxSnapshotBytes <= 16 * 1024);
    CHECK(guests[1].stats().droppedEvents == 0);
    CHECK(host.stats().maxEnemies == MaxEnemies && host.stats().maxHazards == MaxHazards);
    CHECK(host.stats().maxEvents == MaxEvents && host.stats().oversizedSnapshots > 0);
    CHECK(host.stats().maxSnapshotBytes > host.stats().maxPacketBytes);
    CHECK(host.stats().lastPacketBytes == guests[1].stats().lastPacketBytes);
    CHECK(host.stats().rejected == 1); // full lobby only
    CHECK(host.stats().bytesSent > 0 && host.stats().bytesReceived > 0);
    CHECK(host.ping() >= 0);
    std::cout << "Party: " << host.stats().snapshotsSent << " snapshots sent, "
              << host.stats().bytesSent << " UDP payload bytes including handshakes.\n";
}

void dedicatedParty() {
    Net server, replacement;
    std::array<Net, MaxPlayers> guests;
    CHECK(server.host(0, {}, true, true));
    CHECK(server.dedicated() && server.hosting() && server.connected() && server.slot() == -1);
    CHECK(!server.roster() && !server.takeVacated() && !server.takeResumed());
    auto pump = [&] {
        server.poll();
        for (auto& guest : guests) guest.poll();
        replacement.poll();
    };
    auto join = [&](Net& guest, int slot, Diver diver = Diver::Vesper, bool alternate = false,
                    std::uint8_t tune = 0) {
        CHECK(guest.join("127.0.0.1", server.port(), server.key(), diver, alternate, tune));
        CHECK(!guest.dedicated() && guest.slot() == -1);
        WAIT(!guest.joining());
        CHECK(guest.slot() == slot && !guest.hosting());
        CHECK(guest.dedicated() == (slot >= 0) && guest.connected() == (slot >= 0));
    };
    const auto map = generateMap(24017);
    Sim sim(map);
    const auto& state = sim.state;
    auto apply = [&](int departed, int returning) {
        const auto mask = server.roster(), vacated = server.takeVacated(), resumed = server.takeResumed();
        CHECK(vacated == departed && resumed == returning);
        CHECK(!server.takeVacated() && !server.takeResumed());
        if (vacated) sim.setRemoteRoster(static_cast<std::uint8_t>(mask & ~vacated), resumed, server.party(), server.alternates());
        sim.setRemoteRoster(mask, resumed, server.party(), server.alternates());
        for (int i = 0; i < MaxPlayers; ++i) {
            CHECK(state.players[i].active == bool(mask & (1 << i)));
            if (state.players[i].active) CHECK(state.players[i].diver == server.party()[i]);
            CHECK(state.players[i].alternate == bool(server.alternates() & (1u << i)));
            CHECK((server.alternates() & seatKits(i, true, 3)) ==
                  seatKits(i, state.players[i].alternate, state.players[i].tune));
        }
    };
    auto publish = [&](const std::array<Input, MaxPlayers>& input = {}) {
        sim.step(input);
        server.publish(state);
    };
    auto receive = [&](Net& guest) {
        State view;
        WAIT(guest.receive(view));
        CHECK(guest.roster() == server.roster() && guest.epoch() == server.epoch() && view.tick == state.tick);
        for (int i = 0; i < MaxPlayers; ++i) {
            CHECK(view.players[i].active == state.players[i].active);
            CHECK(view.players[i].diver == state.players[i].diver && view.players[i].charge == state.players[i].charge);
            CHECK(view.players[i].boons == state.players[i].boons && view.players[i].element == state.players[i].element);
            CHECK(view.players[i].alternate == state.players[i].alternate && view.players[i].risk == state.players[i].risk);
            CHECK(view.players[i].tune == state.players[i].tune);
            CHECK(view.players[i].castingUltimate == state.players[i].castingUltimate);
            CHECK(view.players[i].ultimate == state.players[i].ultimate && view.players[i].renown == state.players[i].renown);
        }
    };
    apply(0, 0);
    publish();
    CHECK(!state.tick && !server.stats().snapshotsSent && !server.input(0).cast);
    join(guests[0], 0, Diver::Rook, true, swaps[0]);
    CHECK(server.roster() == 1 && guests[0].roster() == 1);
    apply(0, 0);
    CHECK(state.players[0].diver == Diver::Rook && state.players[0].maxHp == diverHp(Diver::Rook));
    publish();
    receive(guests[0]); // A one-player dedicated run still needs snapshots.
    for (int i = 1; i < MaxPlayers; ++i) join(guests[i], i, mixed[i], false, swaps[i]);
    CHECK(server.roster() == 15);
    CHECK(server.alternates() == 0x651);
    join(replacement, -1);
    CHECK(replacement.status().find("full") != std::string_view::npos);
    apply(0, 0);
    sim.state.players[0].boons = 1u << 5;
    for (int i = 0; i < MaxPlayers; ++i) {
        for (int j = 0; j < i; ++j) guests[i].submit({});
        Input press;
        press.aim = .25f * i;
        press.cast = true;
        if (!i) press.element = 2;
        guests[i].submit(press);
    }
    WAIT(server.stats().commandsReceived == 10);
    std::array<Input, MaxPlayers> commands{};
    for (int i = 0; i < MaxPlayers; ++i) {
        commands[i] = server.input(i);
        CHECK(commands[i].cast && approxEqual(commands[i].aim, .25f * i));
        CHECK(!server.input(i).cast);
    }
    publish(commands);
    CHECK(state.players[0].element == Element::Corruption && state.players[0].action == Action::Cast);
    for (auto& guest : guests) {
        receive(guest);
        CHECK(guest.acknowledged() == guest.submitted() && guest.submitted() == std::uint32_t(guest.slot()+1));
    }
    sim.state.players[0].charge = 2;
    sim.state.players[0].renown = 286;
    sim.state.players[0].risk = 2;
    sim.state.players[0].ultimate = 70.125f;
    guests[0].close();
    CHECK(!guests[0].dedicated());
    WAIT(server.roster() == 14);
    apply(1, 0);
    publish();
    for (int i = 1; i < MaxPlayers; ++i) receive(guests[i]); // No player in slot zero.
    join(guests[0], 0, Diver::Sable, false, 2);
    apply(0, 1);
    CHECK(state.players[0].element == Element::Corruption && state.players[0].boons == (1u << 5));
    CHECK(state.players[0].diver == Diver::Rook && state.players[0].charge == 2);
    CHECK(guests[0].resumed() && state.players[0].alternate && state.players[0].renown == 286);
    CHECK(state.players[0].tune == swaps[0] && server.alternates() == 0x651);
    CHECK(state.players[0].risk == 2 && state.players[0].ultimate == 70.125f);
    publish();
    receive(guests[0]);
    CHECK(!guests[0].acknowledged() && !server.input(0).cast);
    guests[0].close();
    WAIT(server.roster() == 14);
    join(replacement, 0, Diver::Sable);
    apply(1, 0);
    CHECK(state.players[0].element == Element::Arc && !state.players[0].boons);
    CHECK(state.players[0].diver == Diver::Sable && !state.players[0].charge);
    CHECK(state.players[0].maxHp == diverHp(Diver::Sable));
    CHECK(!replacement.resumed() && !state.players[0].alternate && !state.players[0].renown);
    CHECK(!state.players[0].tune && !state.players[0].castingUltimate && server.alternates() == 0x640);
    CHECK(state.players[0].risk == -1 && !state.players[0].ultimate);
    replacement.close();
    WAIT(server.roster() == 14);
    apply(1, 0);
    join(guests[0], 0);
    apply(0, 0); // A replacement consumed the original claim.
    CHECK(state.players[0].diver == Diver::Vesper && state.players[0].maxHp == diverHp(Diver::Vesper));
    for (auto& guest : guests) guest.close();
    WAIT(server.roster() == 0);
    apply(15, 0);
    CHECK(server.dedicated() && server.connected());
    const auto sent = server.stats().snapshotsSent;
    const auto epoch = server.epoch();
    sim.state.tick = 0; // Same seed, empty server.
    publish();
    CHECK(server.epoch() != epoch && server.stats().snapshotsSent == sent);
    join(guests[0], 0);
    apply(0, 0); // Even an empty run invalidates claims on restart.
    publish();
    receive(guests[0]);
    server.close();
    WAIT(!guests[0].connected());
    CHECK(!server.dedicated() && !guests[0].dedicated());
    std::cout << "Dedicated: zero to four guests, slot-zero commands, sparse roster and protected rejoin.\n";
}

void rejoin() {
    Net host, first, second, third, replacement;
    CHECK(host.host(0, "PARTY", true));
    auto pump = [&] { host.poll(); first.poll(); second.poll(); third.poll(); replacement.poll(); };
    auto join = [&](Net& guest, int slot, Diver diver = Diver::Vesper, bool alternate = false,
                    std::uint8_t tune = 0) {
        CHECK(guest.join("127.0.0.1", host.port(), "party", diver, alternate, tune));
        WAIT(guest.connected());
        CHECK(guest.slot() == slot);
    };
    const auto map = generateMap(24017);
    Sim sim(map, Diver::Rook);
    auto apply = [&](int departed, int returning) {
        const auto mask = host.roster(), vacated = host.takeVacated(), resumed = host.takeResumed();
        CHECK(vacated == departed && resumed == returning);
        CHECK(!host.takeVacated() && !host.takeResumed());
        if (vacated) sim.setRoster(static_cast<std::uint8_t>(mask & ~vacated), resumed, host.party(), host.alternates());
        sim.setRoster(mask, resumed, host.party(), host.alternates());
        CHECK(sim.state.players[0].diver == Diver::Rook);
    };
    join(first, 1); join(second, 2, Diver::Sable, true, 3); join(third, 3, Diver::Rook);
    apply(0, 0);
    sim.state.players[1].boons = 1u << 3;
    sim.state.players[2].boons = 1u << 5;
    sim.state.players[2].hp = 37;
    sim.state.players[2].kills = 9;
    sim.state.players[2].charge = 3;
    sim.state.players[2].risk = 0;
    sim.state.players[2].renown = 477;
    sim.state.players[2].ultimate = 92.5f;
    sim.state.players[2].action = Action::Cast;
    sim.state.players[2].castingUltimate = true;
    sim.state.players[3].boons = 1u << 1;
    first.close(); second.close();
    WAIT(host.roster() == 9);
    apply(6, 0);
    CHECK(!sim.state.players[2].active);
    // Cancelling resolution and an invalid invite must not consume the ticket.
    CHECK(second.join("localhost", host.port(), "party"));
    second.close();
    CHECK(second.join("127.0.0.1", host.port(), "WRONG"));
    WAIT(!second.joining());
    CHECK(!second.connected() && !host.takeResumed());
    join(second, 2, Diver::Rook, false, 2); // A lower slot is open but the original one wins.
    third.close();
    WAIT(host.roster() == 5);
    apply(8, 4); // Unrelated vacancy arrives during the same frame.
    const auto& p = sim.state.players[2];
    CHECK(p.active && p.boons == (1u << 5) && p.hp == 37 && p.kills == 9);
    CHECK(p.diver == Diver::Sable && p.charge == 3 && host.party()[2] == Diver::Sable);
    CHECK(p.alternate && p.risk == 0 && p.renown == 477 && p.ultimate == 92.5f);
    CHECK(host.alternates() == 0x444 && second.resumed());
    CHECK(p.tune == 3 && !p.castingUltimate && p.action == Action::Idle);
    join(first, 1); join(third, 3);
    apply(0, 10);
    CHECK(sim.state.players[1].boons == (1u << 3) && sim.state.players[3].boons == (1u << 1));
    host.publish(sim.state);
    State state;
    WAIT(second.receive(state));
    CHECK(state.players[2].boons == p.boons && state.players[2].hp == 37);
    CHECK(state.players[0].diver == Diver::Rook && state.players[2].diver == Diver::Sable && state.players[2].charge == 3);
    CHECK(state.players[2].tune == 3 && !state.players[2].castingUltimate);

    // A stranger may fill the last free seat immediately but gets no imprints.
    second.close();
    WAIT(host.roster() == 11);
    join(replacement, 2, Diver::Sable);
    replacement.close();
    WAIT(host.roster() == 11);
    join(replacement, 2, Diver::Rook); // Two ownership changes before even one simulation tick.
    apply(4, 0);
    CHECK(p.active && p.boons == 0 && p.kills == 0);
    CHECK(p.diver == Diver::Rook && !p.charge);
    CHECK(!p.alternate && p.risk == -1 && !p.renown && !p.ultimate && !replacement.resumed());
    CHECK(!p.tune && !p.castingUltimate && !host.alternates());
    sim.state.players[2].boons = 1u << 7;
    replacement.close();
    WAIT(host.roster() == 11);
    join(second, 2);
    apply(4, 0);
    CHECK(p.active && p.boons == 0 && p.diver == Diver::Vesper);
    CHECK(!second.resumed() && !p.alternate && !p.tune);

    // Resumption is sticky only for a current owner, and never across runs.
    second.close();
    WAIT(host.roster() == 11);
    join(second, 2);
    second.close();
    WAIT(host.roster() == 11);
    apply(4, 0);
    const auto oldEpoch = host.epoch();
    host.publish(example(22));
    CHECK(oldEpoch != host.epoch());
    join(second, 2, Diver::Sable);
    apply(0, 0);
    CHECK(p.diver == Diver::Sable && !p.charge);
    CHECK(!second.takeVacated() && !second.takeResumed());
    std::cout << "Rejoin: restored imprints and prevented ownership transfer and cross-run resume.\n";
}

void deferredDisconnect() {
    Net host, guest, busy, more;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); busy.poll(); more.poll(); };
    CHECK(guest.join("127.0.0.1", host.port(), host.key(), Diver::Rook));
    WAIT(guest.connected());
    CHECK(busy.join("127.0.0.1", host.port(), host.key()));
    WAIT(busy.connected());
    CHECK(more.join("127.0.0.1", host.port(), host.key()));
    WAIT(more.connected());
    pump();
    // Fill one poll's 256-event budget, leaving 255 command events queued.
    // Each cast sends two copies. Split them across two clients to stay within
    // each ENet reliable window and the game's command-rate limits.
    Input cast;
    cast.cast = true;
    for (int i = 0; i < 255; ++i) (i & 1 ? busy : more).submit(cast);
    busy.submit({});
    std::this_thread::sleep_for(2ms);
    host.poll();
    // ENet reads both datagrams, marks the departing peer ZOMBIE and returns
    // the command as event 256. Its disconnect is still awaiting dispatch.
    busy.submit({});
    guest.close();
    std::this_thread::sleep_for(2ms);
    host.poll();
    CHECK(host.roster() == 15 && host.stats().commandsReceived == 257);
    host.publish(example());
    CHECK(host.stats().snapshotsSent == 2);
    WAIT(host.roster() == 13);
    CHECK(host.takeVacated() == 2 && host.takeResumed() == 0);
    CHECK(guest.join("127.0.0.1", host.port(), host.key()));
    WAIT(guest.connected());
    CHECK(guest.slot() == 1 && host.takeResumed() == 2 && host.party()[1] == Diver::Rook);
    CHECK(!host.takeVacated() && host.stats().rejected == 0);
    std::cout << "Deferred disconnect: returned to the same seat after an intervening publish.\n";
}

// Exercise every valid combination of combo index, skill swaps and
// ultimate windup. None of these choices should grow a snapshot.
void skillFlags() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); };
    CHECK(guest.join("127.0.0.1", host.port(), host.key()));
    WAIT(guest.connected());
    auto state = example();
    state.eventCount = 0;
    std::uint32_t bytes{};
    for (int batch = 0; batch < 8; ++batch) {
        state.tick += 3;
        for (int i = 0; i < MaxPlayers; ++i) {
            auto& p = state.players[i];
            p.combo = i;
            p.tune = static_cast<std::uint8_t>(batch % 4);
            p.action = Action::Cast;
            p.castingUltimate = batch >= 4;
        }
        host.publish(state);
        State view{};
        WAIT(guest.receive(view));
        if (!bytes) bytes = guest.stats().lastSnapshotBytes;
        CHECK(bytes && guest.stats().lastSnapshotBytes == bytes);
        for (int i = 0; i < MaxPlayers; ++i) {
            const auto& p = view.players[i];
            CHECK(p.combo == i && p.tune == batch % 4 && p.castingUltimate == (batch >= 4));
        }
    }
}

void failedSnapshot() {
    for (int bad = 0; bad < 44; ++bad) {
        Net host, guest;
        CHECK(host.host(0, {}, true));
        auto pump = [&] { host.poll(); guest.poll(); };
        CHECK(guest.join("127.0.0.1", host.port(), host.key()));
        WAIT(guest.connected());
        auto state = example();
        if (bad == 0) state.players[0].maxHp = std::numeric_limits<float>::quiet_NaN();
        if (bad == 1) state.eventCount = MaxEvents + 1;
        if (bad == 2) state.players[1].diver = static_cast<Diver>(3);
        if (bad == 3) state.players[2].charge = 4;
        if (bad == 4) state.events[0].kind = static_cast<EventKind>(255);
        if (bad == 5) state.events[0] = {EventKind::Rail, Element::Fire, {}, {}, 1.f, -1};
        if (bad == 6) state.events[0] = {EventKind::Rail, Element::Fire, {}, {}, -1.f, 0};
        if (bad == 7) state.events[0] = {EventKind::Quake, Element::Fire, {}, {}, 0.f, 1};
        if (bad == 8) state.depth = 0;
        if (bad == 9) state.players[3].risk = 6;
        if (bad == 10) state.players[2].risk = -2;
        if (bad == 11) state.players[1].ultimate = std::numeric_limits<float>::quiet_NaN();
        if (bad == 12) state.players[1].ultimate = 101;
        if (bad == 13) state.players[0].ultimate = -.01f;
        if (bad == 14) state.enemies[0].kind = static_cast<EnemyKind>(255);
        if (bad == 15) state.events[1] = {EventKind::Ultimate, Element::Arc, {}, {}, 5.f, -1, 1u};
        if (bad == 16) state.events[1] = {EventKind::Ultimate, Element::Arc, {}, {}, 0.f, 1, 0u};
        if (bad == 17) state.events[1] = {EventKind::Ultimate, Element::Arc, {}, {}, 5.f, 1, 6u};
        if (bad == 18) state.kills = -1;
        if (bad == 19) state.players[2].level = -1;
        if (bad == 20) state.players[1].combo = -1;
        if (bad == 21) state.players[1].combo = 4;
        if (bad == 22) state.players[2].tune = 4;
        if (bad == 23) state.players[0].tune = 255;
        if (bad == 24) state.players[2].action = Action::Dash; // Can't wind up while dashing.
        if (bad == 25) state.players[3].trait = std::numeric_limits<float>::quiet_NaN();
        if (bad == 26) state.players[3].shield = -1;
        if (bad == 27) state.players[1].tempo = 11;
        if (bad == 28) state.players[0].afflictions[2] = 11;
        if (bad == 29) state.difficulty = static_cast<Difficulty>(4);
        if (bad == 30) state.bossForm = static_cast<BossForm>(4);
        if (bad == 31) state.enemies[1].bossForm = static_cast<BossForm>(4);
        if (bad == 32) state.enemies[0].affix = static_cast<Affix>(5);
        if (bad == 33) state.waveTotal = 256;
        if (bad == 34) state.reinforcements = 65536;
        if (bad == 35) state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, 32.f, 0};
        if (bad == 36) state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, 0.f, -1};
        if (bad == 37) state.events[1] = {EventKind::Trigger, Element::Arc, {}, {}, 2.5f, 0};
        if (bad == 38) state.players[0].choices[0] = Boon::Count;
        if (bad == 39) state.enemyCount = MaxEnemies + 1;
        if (bad == 40) state.call = {CallPhase::Calling, 0, 100, 14};
        if (bad == 41) state.call = {CallPhase::Calling, 1, 0, 14};
        if (bad == 42) state.call = {CallPhase::Answered, 1, 23, 37};
        if (bad == 43) state.call = {static_cast<CallPhase>(4), 1, 23, 22};
        host.publish(state);
        CHECK(!host.connected() && host.stats().encodeFailures == 1 && host.stats().snapshotsSent == 0);
        CHECK(host.status().find("encode") != std::string_view::npos);
        WAIT(!guest.connected());
        CHECK(guest.status() == host.status());
    }
}

void combat(Diver hostDiver, Diver guestDiver) {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    CHECK(guest.join("127.0.0.1", host.port(), host.key(), guestDiver, false, 1));
    auto pump = [&] { host.poll(); guest.poll(); };
    WAIT(guest.connected());
    const auto map = generateMap(0xE674D00Du);
    Sim sim(map, hostDiver);
    sim.setRoster(host.roster(), 0, host.party(), host.alternates());
    host.publish(sim.state);
    State view;
    WAIT(guest.receive(view));
    CHECK(view.seed == map.seed && view.players[1].active && !view.players[2].active);
    CHECK(generateMap(view.seed).tiles == map.tiles);
    CHECK(!view.players[1].alternate && view.players[1].tune == 1);
    CHECK(view.players[1].altMobility() && !view.players[1].altUltimate());
    const auto base = host.stats();
    std::vector<Event> expected;
    bool cast = false, attack = false, dash = false;
    for (std::uint32_t frame = 1; frame <= 120; ++frame) {
        Input local;
        local.move = normalized(view.objective - view.players[1].pos);
        local.aim = yaw(local.move);
        local.attack = frame > 40;
        local.cast = frame == 1;
        local.dash = frame == 80;
        local.element = frame == 1 ? 1 : -1;
        guest.submit(local);
        WAIT(host.stats().commandsReceived == frame);
        std::array<Input, MaxPlayers> commands{};
        commands[0].attack = true;
        commands[1] = host.input(1);
        sim.step(commands);
        const auto& s = sim.state;
        expected.insert(expected.end(), s.events.begin(), s.events.begin() + s.eventCount);
        const auto before = host.stats().snapshotsSent;
        host.publish(s);
        CHECK(host.stats().rejected == 0);
        if (before == host.stats().snapshotsSent) continue;
        WAIT(guest.receive(view));
        CHECK(view.tick == s.tick && view.seed == s.seed && view.room == s.room);
        CHECK(view.enemyCount == s.enemyCount && view.phase == s.phase && view.kills == s.kills);
        CHECK(view.players[0].diver == hostDiver && view.players[1].diver == guestDiver);
        CHECK(view.players[0].charge == s.players[0].charge && view.players[1].charge == s.players[1].charge);
        CHECK(view.players[1].element == Element::Fire && view.players[1].action == s.players[1].action);
        CHECK(view.players[1].tune == 1 && !view.players[1].castingUltimate);
        CHECK(dist(view.players[1].pos, s.players[1].pos) < .006f);
        CHECK(static_cast<std::size_t>(view.eventCount) == expected.size());
        for (int i = 0; i < view.eventCount; ++i) {
            const auto& got = view.events[i];
            const auto& sent = expected[i];
            CHECK(got.kind == sent.kind && got.element == sent.element && got.slot == sent.slot && got.id == sent.id);
            CHECK(got.value == sent.value && dist(got.to, sent.to) < .006f && dist(got.from, sent.from) < .006f);
            if (got.slot != 1) continue;
            if (guestDiver == Diver::Sable) {
                cast |= got.kind == EventKind::Rail && got.value >= 2.f;
                attack |= got.kind == EventKind::Rail && got.value < 2.f;
            } else {
                cast |= guestDiver == Diver::Rook ? got.kind == EventKind::Quake && got.id > 0
                                                  : got.kind == EventKind::Cast;
                attack |= got.kind == EventKind::Swing;
            }
            dash |= got.kind == EventKind::Dash;
        }
        expected.clear();
    }
    CHECK(cast && attack && dash);
    CHECK(host.stats().snapshotsSent - base.snapshotsSent == 40);
    CHECK(guest.acknowledged() == 120 && guest.submitted() == 120);
    CHECK(guest.stats().droppedEvents == 0);
    std::cout << "Combat " << diverName(guestDiver) << ": 120 input ticks, 40 snapshots, "
              << (host.stats().bytesSent - base.bytesSent) / 2 << " host UDP bytes per simulated second.\n";
}

// Local, test-only UDP hop. Drop a whole datagram at a chosen time without
// changing socket policies, routes, machine settings, or any packet's contents.
struct LoopbackHop {
    ENetSocket socket{ENET_SOCKET_NULL};
    ENetAddress local{}, server{}, client{};
    bool dropServer{}, discardUpstream{};
    std::uint64_t clientBytes{}, hostBytes{};
    int dropPieces{};
    unsigned downstreamFrames{};

    // Virtual ticks let the same UDP hop exercise jitter, reordering and loss
    // without requiring a traffic shaper, internet access or wall-clock sleeps.
    struct Transit { int due; ENetAddress to; std::vector<char> payload; };
    int tick{-1}, dropped{}, largest{}, blackoutUntil{};
    bool fixedRtt{};
    std::uint32_t noise{0x8677D12u};
    std::vector<Transit> pending;
    void forward() {
        for (auto i = pending.begin(); i != pending.end();) {
            if (i->due > tick) { ++i; continue; }
            ENetBuffer packet{};
            packet.data = i->payload.data();
            packet.dataLength = i->payload.size();
            CHECK(enet_socket_send(socket, &i->to, &packet, 1) == int(packet.dataLength));
            i = pending.erase(i);
        }
    }
    explicit LoopbackHop(std::uint16_t serverPort) {
        socket = enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
        CHECK(socket != ENET_SOCKET_NULL);
        CHECK(enet_address_set_host_ip(&local, "127.0.0.1") == 0);
        CHECK(enet_socket_bind(socket, &local) == 0);
        CHECK(enet_socket_get_address(socket, &local) == 0);
        CHECK(enet_socket_set_option(socket, ENET_SOCKOPT_NONBLOCK, 1) == 0);
        server = local; server.port = serverPort;
    }
    ~LoopbackHop() { enet_socket_destroy(socket); }
    // A send can reach the loopback socket after the submitting thread has
    // resumed. Drain the exact UDP payload count ENet reported before changing
    // a virtual clock or loss window. This never polls the guest or changes
    // its retransmission timer, and it handles split ACK/command datagrams.
    void drain(const Net& endpoint, bool upstream = true) {
        const auto target = endpoint.stats().bytesSent;
        const auto& seen = upstream ? clientBytes : hostBytes;
        pump();
        wait([&] { return seen >= target; }, [&] { pump(); }, "drain loopback traffic");
        CHECK(seen == target);
    }
    void discard(Net& guest, Input command) {
        drain(guest);
        const auto before = clientBytes;
        discardUpstream = true;
        guest.submit(command);
        drain(guest);
        discardUpstream = false;
        CHECK(clientBytes > before);
    }
    void pump() {
        std::array<char, 2048> bytes{};
        for (int i = 0; i < 64; ++i) {
            ENetAddress from{};
            ENetBuffer packet{};
            packet.data = bytes.data();
            packet.dataLength = bytes.size();
            const int n = enet_socket_receive(socket, &from, &packet, 1);
            CHECK(n >= 0);
            if (!n) return;
            CHECK(from.host == local.host);
            const bool upstream = from.port != server.port;
            if (upstream && !client.port) client = from;
            CHECK(!upstream || from.port == client.port);
            (upstream ? clientBytes : hostBytes) += static_cast<std::uint64_t>(n);
            if (upstream && discardUpstream) continue;
            if (!upstream && dropPieces && n > 64) { --dropPieces; continue; }
            if (!upstream && dropServer && n > 64) { dropServer = false; continue; }
            if (!upstream && n > 64) ++downstreamFrames;
            if (tick >= 0) {
                largest = std::max(largest, n);
                noise = noise * 1664525u + 1013904223u;
                if (fixedRtt ? (upstream && tick < blackoutUntil) : ((noise >> 24) < 20u)) {
                    ++dropped;
                    continue;
                }
                const int latency = fixedRtt ? (upstream ? 11 : 10) : 6 + int((noise >> 12) % 5u);
                pending.push_back({tick + latency, upstream ? server : client, {bytes.begin(), bytes.begin() + n}});
                continue;
            }
            packet.dataLength = static_cast<std::size_t>(n);
            CHECK(enet_socket_send(socket, upstream ? &server : &client, &packet, 1) == n);
        }
    }
};

// Moving crowd with stationary and mobile targets, damage, bolts and FX.
// The v7 comparison uses this exact trace with only the enemy cap raised.
State crowd(int tick) {
    State state = example(tick);
    state.enemyCount = state.remaining = MaxEnemies;
    state.hazardCount = 10;
    state.eventCount = tick % 3 == 0 ? 2 : 0;
    state.events[0].id = 40000 + tick;
    for (int i = 0; i < state.enemyCount; ++i) {
        auto& e = state.enemies[i];
        e = {};
        e.kind = EnemyKind(i % 9);
        e.action = i % 7 == 0 ? EnemyAction::Windup : EnemyAction::Chase;
        e.id = 1500 + i + (i % 24 == 0 ? tick / 48 * 200 : 0);
        e.maxHp = 40.f + 7.f * (i % 9);
        e.hp = e.maxHp - (i % 5 == 0 ? float(tick % 9) : 0.f);
        e.radius = .4f + .03f * (i % 4);
        const float a = tick * .006f + i * 1.617f;
        const float radius = 4.f + (i * 31 % 101) * .12f;
        e.pos = {60.f + radius * std::cos(a), 50.f + radius * std::sin(a)};
        e.yaw = a + 1.57f;
        e.vel = {-.36f * radius * std::sin(a), .36f * radius * std::cos(a)};
        e.target = i % 4 ? state.players[i % 4].pos : e.pos + e.vel;
        e.stride = std::fmod(.006f * radius * tick + .2f * i, 25.6f);
        if (e.action == EnemyAction::Windup) {
            e.phase = float((tick + i) % 45) / 45.f;
            e.duration = .75f;
        }
    }
    for (int i = 0; i < state.hazardCount; ++i) {
        auto& h = state.hazards[i];
        h.id = 12000 + i;
        h.pos = h.to = {40.f + i * 1.2f, 51.f + (tick % 60) * .16f};
        h.vel = {0, 9.6f};
    }
    return state;
}

void pressure() {
    Net host, guest;
    CHECK(host.host(0, "WIND", true));
    LoopbackHop hop(host.port());
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key()));
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    WAIT(guest.connected());
    State view{};
    const auto before = host.stats();
    int last = 0, longest = 0, casts = 0, dashes = 0, ultimates = 0, acknowledgements = 0;
    constexpr int duration = 216;
    for (hop.tick = 1; hop.tick <= duration + 12; ++hop.tick) {
        const auto t = hop.tick;
        hop.forward();
        pump();
        if (guest.receive(view)) {
            CHECK(int(view.tick) > last && view.enemyCount == MaxEnemies);
            const auto source = crowd(int(view.tick));
            for (int i = 0; i < view.enemyCount; ++i) {
                const auto& e = view.enemies[i];
                const auto& s = source.enemies[i];
                CHECK(e.id == s.id && e.hp == s.hp && e.action == s.action && e.kind == s.kind);
                CHECK(dist(e.pos, s.pos) < .006f && dist(e.target, s.target) < .006f && dist(e.vel, s.vel) < .006f);
                CHECK(approxEqual(e.yaw, std::remainder(s.yaw, 6.283185307179586f), .0001f));
                CHECK(approxEqual(e.stride, s.stride) && approxEqual(e.phase, s.phase, .0001f));
            }
            longest = std::max(longest, int(view.tick) - last);
            last = int(view.tick);
            CHECK(int(guest.acknowledged()) >= acknowledgements && int(guest.acknowledged()) <= t);
            acknowledgements = int(guest.acknowledged());
        }
        if (t <= duration) {
            Input intent{};
            intent.move = {1, 0};
            intent.aim = .5f;
            intent.cast = t == 45;
            intent.dash = t == 92;
            intent.ultimate = t == 155;
            guest.submit(intent);
            // The relay clock is synthetic. Do not advance it until the OS
            // has delivered all bytes sent at this tick in both directions.
            hop.drain(guest);
        }
        const auto input = host.input(1);
        casts += input.cast;
        dashes += input.dash;
        ultimates += input.ultimate;
        if (t <= duration) {
            host.publish(crowd(t));
            hop.drain(host, false);
        }
        pump();
    }
    const auto sent = host.stats().snapshotsSent - before.snapshotsSent;
    const auto received = guest.stats().snapshotsReceived;
    std::cout << "Pressure: " << received << "/" << sent << " frames, max gap " << longest
              << " ticks, " << (host.stats().bytesSent - before.bytesSent) * 60 / duration
              << " host UDP bytes/s, " << hop.dropped << " discarded datagrams, max UDP payload " << hop.largest
              << ", last ACK " << acknowledgements << ", edges " << casts << "/" << dashes << "/" << ultimates
              << ", repaired " << guest.stats().repairedSnapshots << ", deltas " << guest.stats().deltaSnapshots
              << ", repair bytes " << host.stats().repairBytes << std::endl;
    CHECK(received * 100 >= sent * 85 && longest <= 12 && guest.stats().repairedSnapshots > 0);
    CHECK(guest.stats().deltaSnapshots > sent / 2 && host.stats().protectedSnapshots > 0);
    CHECK(hop.largest < 1400);
    CHECK(host.connected() && guest.connected() && hop.dropped > 0 && sent == duration / 3);
    CHECK(casts == 1 && dashes == 1 && ultimates == 1 && acknowledgements > duration - 36);
}

// Real-time integration with a direct guest and a lossy, distant guest on the
// same authority. Unlike the accelerated trace, ENet's resend timers run too.
void mixedLatency() {
    Net host, local, remote;
    CHECK(host.host(0, "MIX1", true));
    LoopbackHop hop(host.port());
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); local.poll(); remote.poll(); };
    CHECK(local.join("127.0.0.1", host.port(), host.key()));
    WAIT(local.connected());
    CHECK(remote.join("127.0.0.1", hop.local.port, host.key()));
    WAIT(remote.connected());
    const auto start = Clock::now();
    constexpr int duration = 360;
    State nearView{}, farView{};
    int last = 0, gap = 0, dash = 0, casts = 0, ultimate = 0;
    int nearDelay = 0, farDelay = 0;
    for (hop.tick = 1; hop.tick <= duration + 15; ++hop.tick) {
        const int t = hop.tick;
        std::this_thread::sleep_until(start + std::chrono::microseconds(1'000'000ll * t / 60));
        hop.forward();
        pump();
        if (remote.receive(farView)) {
            CHECK(int(farView.tick) > last && farView.enemyCount == MaxEnemies);
            gap = std::max(gap, int(farView.tick) - last);
            last = int(farView.tick);
            const auto sample = crowd(last);
            CHECK(dist(farView.enemies[11].pos, sample.enemies[11].pos) < .006f);
            if (t > 60) farDelay = std::max(farDelay, t - int(remote.acknowledged()));
        }
        if (t <= duration) {
            Input intent{};
            intent.move = {1, 0};
            intent.aim = -.75f;
            intent.dash = t == 60;
            intent.cast = t == 136;
            intent.ultimate = t == 251;
            remote.submit(intent);
            local.submit({});
            pump();
            host.input(local.slot());
        }
        const auto command = host.input(remote.slot());
        dash += command.dash;
        casts += command.cast;
        ultimate += command.ultimate;
        if (t <= duration) host.publish(crowd(t));
        pump();
        if (local.receive(nearView)) {
            CHECK(nearView.enemyCount == MaxEnemies);
            if (t > 60) nearDelay = std::max(nearDelay, t - int(local.acknowledged()));
        }
    }
    const auto closeCount = local.stats().snapshotsReceived;
    const auto remoteCount = remote.stats().snapshotsReceived;
    std::cout << "Mixed links: direct " << closeCount << ", delayed " << remoteCount << "/" << duration / 3
              << " frames, max ACK ages " << nearDelay << "/" << farDelay << " ticks, delayed gap " << gap
              << ", discarded datagrams " << hop.dropped << ", recovered edges " << host.stats().recoveredEdges
              << ", repaired frames " << remote.stats().repairedSnapshots << std::endl;
    CHECK(host.hosting() && remote.connected() && local.connected());
    CHECK(dash == 1 && casts == 1 && ultimate == 1 && hop.dropped > 0);
    CHECK(closeCount == duration / 3 && remoteCount * 100 >= closeCount * 85 && gap <= 12);
    CHECK(nearDelay < 6 && farDelay > 12 && farDelay < 36);
    CHECK(local.stats().deltaSnapshots > 100 && remote.stats().deltaSnapshots > 80);
}

// Exact 350 ms network RTT (11 ticks up, 10 down). Drop the first seven
// ticks of each click, including the reliable original and all combat backups.
// Later neutral commands must carry a human's one-shot pick until confirmed.
void choiceRetry() {
    Net host, guest;
    CHECK(host.host(0, "PICK", true));
    LoopbackHop hop(host.port());
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key()));
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    WAIT(guest.connected());
    State state = example(), view{};
    state.phase = RunPhase::Choice;
    state.room = state.wave = 0;
    state.eventCount = 0;
    auto& p = state.players[1];
    p.choosing = true;
    p.risk = -1;
    constexpr std::array<std::int8_t, 6> picks{5, 0, 4, 1, 3, 2};
    int accepted = 0, issued = 0, acceptedAt = -1, clickedAt = -1;
    hop.fixedRtt = true;
    for (hop.tick = 1; hop.tick <= 235; ++hop.tick) {
        const int t = hop.tick;
        hop.forward();
        pump();
        Input intent{};
        if (guest.receive(view) && view.players[1].choosing && issued == accepted && issued < int(picks.size()) &&
            (acceptedAt < 0 || t > acceptedAt + 3) &&
            view.room == state.room && view.wave == state.wave && view.seed == state.seed &&
            view.players[1].choices == p.choices && view.tick + 12 >= state.tick) {
            intent.choice = picks[issued++];
            clickedAt = t;
            hop.blackoutUntil = t + 7;
        }
        const int dropped = hop.dropped;
        guest.submit(intent);
        hop.drain(guest);
        if (t < hop.blackoutUntil) CHECK(hop.dropped > dropped);
        pump();
        const auto input = host.input(1);
        if (input.choice >= 0) {
            CHECK(accepted < issued && input.choice == picks[accepted]);
            CHECK(t - clickedAt >= 18 && t - clickedAt < 26);
            ++accepted;
            acceptedAt = t;
        }
        // Let a few redundant copies arrive before closing each offer.
        // Then change just one part of the identity while retries are in flight.
        if (t == acceptedAt + 3 && acceptedAt > 0) {
            switch (accepted) {
            case 1: ++state.room; break;
            case 2: ++state.wave; break;
            case 3: std::swap(p.choices[0], p.choices[1]); break;
            case 4: ++state.seed; state.tick = 0; break;
            case 5: ++state.room; break;
            default: p.choosing = false; state.phase = RunPhase::Travel; break;
            }
        }
        ++state.tick;
        host.publish(state);
        hop.drain(host, false);
        pump();
    }
    CHECK(issued == int(picks.size()) && accepted == issued && hop.dropped >= 7 * issued);
    CHECK(host.hosting() && guest.connected() && !view.players[1].choosing);
    CHECK(host.stats().rejected == 0 && guest.stats().rejected == 0);
    std::cout << "Offers: six exact one-click choices at 350 ms RTT after seven lost ticks each, no leakage.\n";
}

void deployment() {
    Net host;
    std::array<Net, MaxPlayers - 1> guests;
    CHECK(host.host(0, "DROP", true));
    auto pump = [&] { host.poll(); for (auto& guest : guests) guest.poll(); };
    for (int i = 0; i < MaxPlayers - 1; ++i) {
        auto& guest = guests[i];
        CHECK(guest.join("127.0.0.1", host.port(), host.key(), mixed[i + 1], true, swaps[i + 1]));
        WAIT(guest.connected());
    }
    CHECK(host.roster() == 15);
    State view{};
    for (const auto difficulty : {Difficulty::Story, Difficulty::Standard,
                                  Difficulty::Onslaught, Difficulty::Cataclysm}) {
        const auto map = generateMap(24017u + static_cast<unsigned>(difficulty));
        for (const auto depth : {1u, 1001u}) {
            Sim sim(map, Diver::Vesper, false, depth, map.seed, 0, difficulty);
            sim.setRoster(host.roster(), 0, host.party(), host.alternates());
            const auto& state = sim.state;
            CHECK(state.difficulty == difficulty && state.enemyCount > 0);
            const auto check = [&] {
                host.publish(state);
                CHECK(host.hosting() && !host.stats().encodeFailures);
                for (auto& guest : guests) {
                    WAIT(guest.receive(view));
                    CHECK(view.tick == state.tick && view.depth == depth && view.seed == map.seed);
                    CHECK(view.difficulty == difficulty && view.bossForm == state.bossForm);
                    CHECK(view.enemyCount == state.enemyCount && view.reinforcements == state.reinforcements);
                    CHECK(view.wave == state.wave && view.waveTotal == state.waveTotal);
                    for (int i = 0; i < view.enemyCount; ++i) {
                        const auto& got = view.enemies[i];
                        const auto& sent = state.enemies[i];
                        CHECK(got.id == sent.id && got.kind == sent.kind && got.affix == sent.affix);
                        CHECK(got.bossForm == sent.bossForm && got.radius > 0 && got.maxHp > 0);
                        CHECK(got.hp == sent.hp && got.maxHp == sent.maxHp);
                        CHECK(dist(got.pos, sent.pos) < .006f);
                    }
                }
            };
            check();
            const auto before = host.stats().commandsReceived;
            for (auto& guest : guests) guest.submit({});
            WAIT(host.stats().commandsReceived == before + guests.size());
            for (int i = 0; i < 3; ++i) sim.step({});
            check();
            for (auto& guest : guests) CHECK(guest.epoch() == host.epoch());
        }
    }
    CHECK(host.stats().deltaSnapshots >= 8 * guests.size());
    std::cout << "Deployment: all four difficulties at depths 1 and 1001, four-player opening states and deltas.\n";
}

void crowdRecovery() {
    Net host, guest, late;
    CHECK(host.host(0, "DUST", true));
    LoopbackHop hop(host.port());
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key()));
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); late.poll(); };
    WAIT(guest.connected());
    State view{}, other{};
    auto state = crowd(15);
    state.difficulty = Difficulty::Cataclysm;
    state.bossForm = BossForm::Obelisk;
    state.call = {CallPhase::Calling, 70002, BanditCall::duration, 36};
    state.wave = state.waveTotal = 255;
    state.reinforcements = 65535;
    state.kills = std::numeric_limits<int>::max();
    state.enemies[1].kind = EnemyKind::Warden;
    state.enemies[1].affix = Affix::Rupture;
    state.enemies[2].kind = EnemyKind::Hexer;
    state.enemies[3].bossForm = BossForm::Widow;
    state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, 31, 1, 57u};
    auto& p = state.players[1];
    p.trait = std::nextafter(100.f, 0.f);
    p.shield = 100.f;
    p.tempo = 10.f;
    p.procMask = 255;
    p.focus = 0xFFFFFFFFu;
    p.afflictions = {.01f, .5f, 3.08f, 10.f};
    p.choices = {Boon::Purge, Boon::Echo, Boon::Detonator};
    p.boons = (1u << 24) - 1;
    p.risk = 5;

    // Lost first slice, including the message header. The repair slice must
    // reconstruct it from the remainder without another snapshot or round trip.
    hop.dropServer = true;
    host.publish(state);
    WAIT(guest.receive(view));
    CHECK(!hop.dropServer && guest.stats().repairedSnapshots == 1 && host.stats().protectedSnapshots == 1);
    CHECK(view.tick == 15 && view.enemyCount == MaxEnemies && view.kills == state.kills);
    CHECK(view.waveTotal == 255 && view.wave == 255 && view.reinforcements == 65535);
    CHECK(view.call.marks(70002) && view.call.ticks == BanditCall::duration && view.call.strength == 36);
    CHECK(view.difficulty == state.difficulty && view.bossForm == state.bossForm);
    CHECK(view.enemies[1].kind == EnemyKind::Warden && view.enemies[1].affix == Affix::Rupture);
    CHECK(view.enemies[2].kind == EnemyKind::Hexer && view.enemies[3].bossForm == BossForm::Widow);
    CHECK(view.events[0].kind == EventKind::Trigger && view.events[0].value == 31);
    const auto& r = view.players[1];
    CHECK(r.shield == p.shield && r.trait == p.trait && r.tempo == p.tempo && r.risk == p.risk);
    CHECK(r.procMask == p.procMask && r.focus == p.focus && r.choices == p.choices && r.boons == p.boons);
    for (std::size_t i = 0; i < p.afflictions.size(); ++i) CHECK(approxEqual(r.afflictions[i], p.afflictions[i]));

    // Two lost pieces exceed the repair budget. Only the previous *received*
    // frame is eligible as the next baseline, so a newer frame still decodes.
    hop.dropPieces = 2;
    host.publish(crowd(18));
    WAIT(!hop.dropPieces);
    CHECK(!guest.receive(other));
    guest.submit({});
    WAIT(host.stats().commandsReceived == 1);
    host.input(1);
    CHECK(late.join("127.0.0.1", host.port(), host.key()));
    WAIT(late.connected());
    state.tick = 21;
    state.players[1].risk = 3;
    state.players[1].afflictions = {};
    state.players[1].trait = state.players[1].shield = state.players[1].tempo = 0;
    state.players[1].focus = state.players[1].procMask = 0;
    state.eventCount = 0;
    std::swap(state.enemies[1], state.enemies[125]);
    auto& e = state.enemies[125];
    e.pattern = -1; e.stage = 254; e.duration = .54f; e.action = EnemyAction::Stagger;
    e.hurt = .41f; e.corrupted = 1.35f; e.burning = .73f;
    e.target = {14.f, 29.f}; e.hp = 0.f; e.pos = {190.f, 42.5f};
    host.publish(state);
    WAIT(guest.receive(view));
    WAIT(late.receive(other));
    CHECK(guest.stats().deltaSnapshots == 1 && !late.stats().deltaSnapshots && host.stats().deltaSnapshots == 1);
    for (const auto* v : {&view, &other}) {
        CHECK(v->tick == 21 && v->players[1].risk == 3 && v->players[1].afflictions == state.players[1].afflictions);
        CHECK(!v->players[1].trait && !v->players[1].shield && !v->players[1].tempo && !v->players[1].procMask);
        const auto& got = v->enemies[125];
        CHECK(got.id == e.id && got.kind == e.kind && got.affix == e.affix && got.hp == 0);
        CHECK(got.action == e.action && got.pattern == -1 && got.stage == 254);
        CHECK(approxEqual(got.hurt, e.hurt) && approxEqual(got.corrupted, e.corrupted));
        CHECK(approxEqual(got.burning, e.burning) && approxEqual(got.duration, e.duration));
        CHECK(dist(got.pos, e.pos) < .006f && dist(got.target, e.target) < .006f);
    }
    CHECK(guest.acknowledged() == 1);
    // No fresh command ACKs. Once the base ages out, the host must send
    // full frames again, even with a completely silent client.
    for (int i = 0; i < 23; ++i) {
        state.tick += 3;
        state.players[1].risk = i % 7 - 1;
        host.publish(state);
        WAIT(guest.receive(view));
        WAIT(late.receive(other));
        CHECK(view.players[1].risk == state.players[1].risk && other.players[1].risk == state.players[1].risk);
    }
    const auto deltas = guest.stats().deltaSnapshots;
    CHECK(deltas > 1 && deltas < 23);
    state.tick += 3;
    host.publish(state);
    WAIT(guest.receive(view));
    CHECK(guest.stats().deltaSnapshots == deltas);
    std::cout << "Crowd: repaired a lost slice, skipped two losses, synchronized a late join and expired stale ACKs.\n";
}

void effectBurst() {
    Net host, guest;
    CHECK(host.host(0, "ECHO", true));
    LoopbackHop hop(host.port());
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key()));
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    WAIT(guest.connected());
    State state = example(), view{};
    state.eventCount = 0;
    host.publish(state);
    WAIT(guest.receive(view));
    auto publish = [&](unsigned id, bool drop) {
        state.tick += 3;
        state.eventCount = id ? 1 : 0;
        state.events[0].id = id;
        hop.dropServer = drop;
        host.publish(state);
        hop.drain(host, false);
        CHECK(!hop.dropServer);
        if (drop) CHECK(!guest.receive(view));
        else WAIT(guest.receive(view));
    };

    // Three consecutive snapshots can be lost in a 110 ms outage at 20 Hz.
    // Recover their cues in chronological order along with the current one.
    for (unsigned id = 1; id <= 3; ++id) publish(id, true);
    publish(4, false);
    CHECK(view.eventCount == 4 && view.tick == state.tick);
    for (int i = 0; i < 4; ++i) CHECK(view.events[i].id == unsigned(i + 1));
    publish(0, false); // ACK still in flight. Repeated effects must not play twice.
    CHECK(!view.eventCount && !guest.stats().droppedEvents);

    // Confirm a new burst and verify that even recent effects immediately
    // leave that recipient's next packet. Keep enemy encoding identical.
    guest.submit({});
    WAIT(host.stats().commandsReceived == 1);
    host.input(1);
    publish(0, false);
    const auto empty = guest.stats().lastSnapshotBytes;
    publish(5, false);
    CHECK(view.eventCount == 1 && view.events[0].id == 5);
    publish(0, false);
    CHECK(!view.eventCount && guest.stats().lastSnapshotBytes > empty);
    guest.submit({});
    WAIT(host.stats().commandsReceived == 2);
    host.input(1);
    publish(0, false);
    CHECK(!view.eventCount && guest.stats().lastSnapshotBytes == empty);

    // Beyond the replay window, keep the latest world and report the lost
    // effect explicitly instead of reviving a stale strike.
    publish(6, true);
    for (int i = 0; i < 9; ++i) publish(0, true);
    publish(7, false);
    CHECK(view.eventCount == 1 && view.events[0].id == 7 && guest.stats().droppedEvents == 1);
    CHECK(host.stats().protectedSnapshots == 0 && !host.stats().encodeFailures);

    // Several volleys during a 350 ms downlink outage. Even after one
    // fragment of the recovery frame is lost, all contacts arrive once.
    guest.submit({});
    WAIT(host.stats().commandsReceived == 3);
    host.input(1);
    constexpr int rows = 10, windows = 8;
    for (int window = 0; window < windows; ++window) {
        state.tick += 3;
        state.eventCount = rows;
        for (int j = 0; j < rows; ++j) {
            const auto id = static_cast<unsigned>(window * rows + j + 1);
            auto v = id * 2654435761u;
            auto coordinate = [&] {
                v = v * 1664525u + 1013904223u;
                return float((v >> 8) & 4095u) / 128.f;
            };
            const Vec2 from{coordinate(), coordinate()}, to{coordinate(), coordinate()};
            state.events[j] = {EventKind::Hit, Element::Arc, from, to, coordinate(),
                               int(id % 4u), id * 2654435761u};
        }
        const bool recover = window == windows - 1;
        hop.dropPieces = recover ? 1 : 32;
        host.publish(state);
        hop.drain(host, false);
        if (!recover) CHECK(!guest.receive(view));
    }
    WAIT(guest.receive(view));
    CHECK(view.tick == state.tick && view.eventCount == rows * windows);
    for (int i = 0; i < view.eventCount; ++i)
        CHECK(view.events[i].id == static_cast<unsigned>(i + 1) * 2654435761u);
    CHECK(!hop.dropPieces && guest.stats().repairedSnapshots == 1);
    CHECK(guest.stats().droppedEvents == 1 && !host.stats().encodeFailures);
    publish(0, false);
    CHECK(!view.eventCount && guest.stats().droppedEvents == 1);
}

void lossRecovery() {
    Net host, guest;
    CHECK(host.host(0, "LOOP", true));
    LoopbackHop hop(host.port());
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key()));
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    WAIT(guest.connected());
    State state = example();
    State received;
    host.publish(state);
    WAIT(guest.receive(received));
    roundTrip(received);

    hop.dropServer = true;
    state.tick += 3; state.eventCount = 1; state.events[0].id = 31337;
    host.publish(state);
    WAIT(!hop.dropServer);
    CHECK(!guest.receive(received));
    state.tick += 3; state.eventCount = 0;
    host.publish(state);
    WAIT(guest.receive(received));
    CHECK(received.tick == state.tick && received.eventCount == 1 && received.events[0].id == 31337);
    state.tick += 3;
    host.publish(state);
    WAIT(guest.receive(received));
    CHECK(received.eventCount == 0 && guest.stats().droppedEvents == 0);

    // No client service during the burst, so ENet cannot retransmit yet.
    auto upstream = [&] { hop.pump(); host.poll(); };
    auto drop = [&](Input command) { hop.discard(guest, command); };
    Input input;
    input.cast = true;
    input.aim = -1.35f;
    Input next;
    next.dash = true;
    next.aim = 2;
    for (std::uint64_t losses = 1; losses <= 6; ++losses) {
        const auto before = host.stats().commandsReceived;
        drop(input);
        for (std::uint64_t i = 1; i < losses; ++i) drop({});
        guest.submit(next);
        wait([&] { return host.stats().commandsReceived > before; }, upstream, "piggyback lost cast");
        const auto cast = host.input(1);
        const auto dash = host.input(1);
        CHECK(cast.cast && !cast.dash && approxEqual(cast.aim, -1.35f));
        CHECK(dash.dash && !dash.cast && approxEqual(dash.aim, 2));
        CHECK(host.stats().recoveredEdges == losses);
        for (int i = 0; i < 4; ++i) {
            guest.submit({});
            pump();
        }
        WAIT(host.stats().commandsReceived == before + 5);
        const auto tail = host.input(1);
        CHECK(!tail.cast && !tail.dash);
    }

    // Lose all real-time copies. The independent reliable channel can still
    // recover this cast even after a newer dash was already consumed.
    const auto before = host.stats().commandsReceived;
    drop(input);
    for (int i = 0; i < 6; ++i) drop({});
    guest.submit(next);
    wait([&] { return host.stats().commandsReceived > before; }, upstream, "grant later dash");
    const auto dash = host.input(1);
    CHECK(dash.dash && !dash.cast && approxEqual(dash.aim, 2));
    Input cast;
    wait([&] { cast = host.input(1); return cast.cast; }, pump, "recover earlier cast");
    CHECK(cast.cast && approxEqual(cast.aim, -1.35f));
    const auto stale = host.input(1);
    CHECK(!stale.cast && !stale.dash && approxEqual(stale.aim, 2));
    CHECK(host.stats().recoveredEdges == 6);
    std::cout << "Loopback loss: recovered dropped effects, 1-6 lost commands and a cast after a newer dash.\n";
}

void expedition() {
    // Keep this test independent of room balance. One real dedicated guest
    // chooses an alternate, earns rewards and crosses two district boundaries.
    Net host, guest;
    CHECK(host.host(0, {}, true, true));
    LoopbackHop hop(host.port());
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key(), Diver::Rook, true, swaps[0]));
    WAIT(guest.connected());
    CHECK(guest.dedicated() && guest.slot() == 0 && host.alternates() == 0x11);
    CHECK(host.ping(0) > 0 && !host.ping(1));
    State state = example(), view;
    for (int i = 1; i < MaxPlayers; ++i) state.players[i] = {};
    auto& p = state.players[0];
    p.diver = Diver::Rook;
    p.alternate = true;
    p.charge = 3;
    p.ultimate = 100;
    p.risk = 2;
    p.renown = 67232;
    p.boons = 0xFF;
    state.runSeed = 0;
    state.kills = 100000;
    state.phase = RunPhase::Choice;
    p.choosing = true;
    state.enemyCount = 4;
    const std::array foes{EnemyKind::Raider, EnemyKind::Gunner, EnemyKind::Drone, EnemyKind::Breaker};
    for (int i = 0; i < state.enemyCount; ++i) {
        auto& e = state.enemies[i];
        e.id = i + 1;
        e.kind = foes[i];
        e.maxHp = e.hp = 40000;
    }
    state.eventCount = 6;
    for (int i = 0; i < 6; ++i)
        state.events[i] = {EventKind::Ultimate, Element::Fire, {16, 14}, {22, 14}, 6.f, 0, std::uint32_t(i)};
    host.publish(state);
    WAIT(guest.receive(view));
    CHECK(view.runSeed == 0 && view.depth == state.depth && view.kills == state.kills);
    CHECK(view.players[0].alternate && view.players[0].risk == 2 && view.players[0].boons == 0xFF);
    CHECK(view.players[0].tune == swaps[0] && !view.players[0].altMobility() && view.players[0].altUltimate());
    CHECK(view.players[0].ultimate == 100 && view.players[0].renown == p.renown);
    CHECK(view.enemyCount == 4 && view.eventCount == 6);
    for (int i = 0; i < 4; ++i) CHECK(view.enemies[i].kind == foes[i] && view.enemies[i].maxHp == 40000);
    for (int i = 0; i < 6; ++i) {
        const auto& e = view.events[i];
        CHECK(e.kind == EventKind::Ultimate && e.slot == 0 && e.id == std::uint32_t(i) && e.value == 6.f);
    }

    // Drop a complete upstream datagram. Its next movement sample carries
    // the missing one-shot with the aim and card that were actually chosen.
    Input pulse;
    pulse.aim = .61f;
    pulse.ultimate = true;
    pulse.choice = 5;
    hop.discard(guest, pulse);
    auto upstream = [&] { hop.pump(); host.poll(); };
    guest.submit({});
    wait([&] { return host.stats().commandsReceived > 0; }, upstream, "repeat ultimate");
    const auto recovered = host.input(0);
    CHECK(recovered.ultimate && recovered.choice == 5 && approxEqual(recovered.aim, .61f));
    CHECK(!host.input(0).ultimate && host.stats().recoveredEdges == 1);

    // Do not publish a heartbeat. The reliable result must recover on its own.
    ++state.tick;
    state.phase = RunPhase::Victory;
    p.renown += 290;
    state.eventCount = 1;
    state.events[0] = {EventKind::Victory};
    hop.dropServer = true;
    host.publish(state);
    WAIT(!hop.dropServer);
    WAIT(guest.receive(view));
    CHECK(view.phase == RunPhase::Victory && view.players[0].renown == p.renown);
    CHECK(view.eventCount == 1 && view.events[0].kind == EventKind::Victory);
    CHECK(!host.input(0).ultimate);
    Input proceed;
    proceed.proceed = true;
    guest.submit(proceed);
    WAIT(host.input(0).proceed);
    CHECK(!host.input(0).proceed);

    // Even a repeated seed and tick are a new epoch when depth changes.
    const auto firstEpoch = host.epoch();
    ++state.depth;
    state.phase = RunPhase::Combat;
    state.eventCount = 0;
    host.publish(state);
    CHECK(host.epoch() != firstEpoch && host.alternates() == 0x11);
    guest.submit(proceed); // In flight before the guest can see the reset.
    WAIT(guest.receive(view));
    CHECK(guest.epoch() == host.epoch() && !guest.submitted() && !guest.acknowledged());
    CHECK(view.depth == state.depth && view.players[0].renown == p.renown && !view.eventCount);
    CHECK(!host.input(0).proceed);

    // Lose the next terminal packet and deliver a newer district on the
    // real-time channel before allowing any reliable retransmissions.
    state.phase = RunPhase::Victory;
    state.eventCount = 1;
    state.events[0] = {EventKind::Victory};
    hop.dropServer = true;
    host.publish(state);
    wait([&] { return !hop.dropServer; }, [&] { hop.pump(); }, "drop delayed result");
    state.tick = 0;
    ++state.seed;
    ++state.depth;
    state.phase = RunPhase::Combat;
    state.eventCount = 0;
    host.publish(state);
    wait([&] { return guest.receive(view); }, [&] { hop.pump(); guest.poll(); }, "first next district");
    CHECK(view.depth == state.depth && view.phase == RunPhase::Combat && !view.eventCount);
    CHECK(view.players[0].renown == p.renown && guest.epoch() == host.epoch());
    const auto count = hop.downstreamFrames;
    WAIT(hop.downstreamFrames > count); // Old reliable result reached the guest.
    CHECK(guest.connected() && !guest.receive(view) && guest.epoch() == host.epoch());
    CHECK(!host.input(0).proceed && !guest.stats().rejected && !host.stats().rejected);
    std::cout << "Expedition: kit, contracts, foes, meter, reliable results and stale epoch rejection.\n";
}

void ultimatePlayback() {
    Net host;
    std::array<Net, MaxPlayers> guests;
    const auto map = generateMap(24017);
    for (bool variant : {false, true}) {
        CHECK(host.host(0, {}, true, true));
        auto pump = [&] {
            host.poll();
            for (auto& g : guests) g.poll();
        };
        for (int i = 0; i < MaxPlayers; ++i) {
            CHECK(guests[i].join("127.0.0.1", host.port(), host.key(), mixed[i], variant, swaps[i]));
            WAIT(guests[i].connected());
        }
        Sim sim(map);
        sim.setRemoteRoster(host.roster(), 0, host.party(), host.alternates());
        for (auto& p : sim.state.players) p.ultimate = 100;
        State view;
        host.publish(sim.state);
        for (auto& g : guests) {
            WAIT(g.receive(view));
            Input press;
            press.aim = view.players[g.slot()].yaw;
            press.ultimate = true;
            g.submit(press);
        }
        WAIT(host.stats().commandsReceived == MaxPlayers);
        std::array<unsigned, MaxPlayers> seen{}, windups{};
        for (int frame = 0; frame < 42; ++frame) {
            std::array<Input, MaxPlayers> input{};
            for (int i = 0; i < MaxPlayers; ++i) input[i] = host.input(i);
            sim.step(input);
            const auto before = host.stats().snapshotsSent;
            host.publish(sim.state);
            CHECK(host.connected() && !host.stats().encodeFailures);
            if (before == host.stats().snapshotsSent) continue;
            for (auto& g : guests) {
                WAIT(g.receive(view));
                CHECK(view.tick == sim.state.tick && view.players[g.slot()].alternate == variant);
                CHECK(view.players[g.slot()].ultimate == sim.state.players[g.slot()].ultimate);
                for (int i = 0; i < MaxPlayers; ++i) {
                    const auto& p = view.players[i];
                    CHECK(p.tune == swaps[i] && p.castingUltimate == sim.state.players[i].castingUltimate);
                    if (p.castingUltimate) {
                        CHECK(p.action == Action::Cast && !(seen[g.slot()] & (1u << i)));
                        windups[g.slot()] |= 1u << i;
                    }
                }
                for (int i = 0; i < view.eventCount; ++i) {
                    const auto& e = view.events[i];
                    if (e.kind != EventKind::Ultimate) continue;
                    CHECK(e.slot >= 0 && e.slot < MaxPlayers && e.value > 0);
                    CHECK(e.id == unsigned(mixed[e.slot])*2u + unsigned(variant != bool(swaps[e.slot] & 2)));
                    const auto bit = 1u << e.slot;
                    CHECK(!view.players[e.slot].castingUltimate && (windups[g.slot()] & bit));
                    CHECK(!(seen[g.slot()] & bit));
                    seen[g.slot()] |= bit;
                }
            }
        }
        for (auto& g : guests) {
            CHECK(windups[g.slot()] == 15 && seen[g.slot()] == 15 && !g.stats().droppedEvents);
            g.close();
        }
    }
    std::cout << "Ultimates: all six abilities released in four-seat sessions and decoded once by each guest.\n";
}

void nextDistrict(bool dedicated) {
    Net authority;
    std::array<Net, MaxPlayers> peers;
    const int first = dedicated ? 0 : 1;
    CHECK(authority.host(0, {}, true, dedicated, dedicated ? 4 : 1));
    auto pump = [&] {
        authority.poll();
        for (int i = first; i < MaxPlayers; ++i) peers[i].poll();
    };
    // Duplicate Sables use different loadouts. Seat zero must also work as
    // either an ordinary guest or the locally owned player host.
    constexpr std::uint8_t variants = 0b0111;
    for (int i = first; i < MaxPlayers; ++i) {
        CHECK(peers[i].join("127.0.0.1", authority.port(), authority.key(), mixed[i], variants & (1u << i), swaps[i]));
        WAIT(peers[i].connected());
        CHECK(peers[i].slot() == i);
    }
    CHECK(authority.alternates() == (dedicated ? 0x657 : 0x646));
    Map map = generateMap(0);
    Sim sim(map, mixed[0], true, 1, 0, swaps[0]);
    if (dedicated) sim.setRemoteRoster(authority.roster(), 0, authority.party(), authority.alternates());
    else sim.setRoster(authority.roster(), 0, authority.party(), authority.alternates());
    auto& state = sim.state;
    auto synchronize = [&] {
        authority.publish(state);
        const int minimum = dedicated && state.depth == 1 ? 4 : 1;
        CHECK(authority.startParty() == minimum);
        for (int i = first; i < MaxPlayers; ++i) {
            State view;
            WAIT(peers[i].receive(view));
            CHECK(peers[i].epoch() == authority.epoch() && view.depth == state.depth && view.runSeed == 0);
            CHECK(peers[i].startParty() == minimum);
            CHECK(view.seed == map.seed && view.phase == state.phase && view.tick == state.tick);
            for (int j = 0; j < MaxPlayers; ++j) {
                const auto& p = view.players[j];
                CHECK(p.active && p.diver == mixed[j] && p.alternate == bool(variants & (1u << j)));
                CHECK(p.tune == swaps[j] && !p.castingUltimate);
                CHECK(p.risk == state.players[j].risk && p.renown == state.players[j].renown);
                CHECK(p.boons == state.players[j].boons && p.ultimate == state.players[j].ultimate);
            }
        }
    };
    synchronize();
    // Prepare three completed districts without relying on combat balance.
    // Exercise the real Sim::nextDistrict in place, as the game and server do.
    unsigned visited = 1u << unsigned(themeFor(state.seed));
    for (std::uint32_t step = 1; step <= 3; ++step) {
        const auto epoch = authority.epoch();
        const auto picked = 0xFu << ((step - 1) * 4);
        state.phase = RunPhase::Victory;
        state.eventCount = 1;
        state.events[0] = {EventKind::Victory};
        state.tick += 100;
        for (auto& p : state.players) {
            p.renown += 100;
            p.risk = int(step) - 1;
            p.ultimate = 72.5f;
            p.boons |= picked;
        }
        synchronize();
        Input confirm;
        confirm.proceed = true;
        peers[first].submit(confirm);
        WAIT(authority.input(first).proceed);
        CHECK(sim.nextDistrict(map));
        CHECK(state.depth == step + 1 && state.tick == 0 && state.phase == RunPhase::Combat);
        CHECK(map.seed == districtSeed(0, step + 1));
        visited |= 1u << unsigned(themeFor(state.seed));
        for (auto& p : state.players) {
            CHECK(p.renown == 100 * step && p.ultimate == 72.5f && p.risk == -1);
            CHECK(p.boons == picked);
        }
        synchronize();
        CHECK(authority.epoch() != epoch && !authority.input(first).proceed);
        CHECK(!peers[first].submitted() && !peers[first].acknowledged());
    }
    CHECK(visited == 15 && authority.stats().rejected == 0);
    std::cout << "District handoff: " << (dedicated ? "dedicated" : "player host")
              << ", all four themes, both loadouts and four active seats.\n";
}

// Real dedicated-server handoff. Play one full district, leave three seats
// empty on the scorecard, then let the remaining guest cross and move alone.
void crossing(bool lossy) {
    using Run = DedicatedRun;
    Net host;
    std::array<Net, MaxPlayers> clients;
    std::array<State, MaxPlayers> views{};
    auto district = generateMap(24017);
    CHECK(host.host(0, {}, true, true, MaxPlayers));
    Run run(host, district, Clock::now());
    constexpr int rook = 1;
    std::optional<LoopbackHop> relay;
    if (lossy) relay.emplace(host.port());
    int lastClick = -1, clicks = 0;
    std::uint32_t selectedBoons{};
    auto pump = [&] {
        if (relay) {
            if (relay->tick >= 0) ++relay->tick;
            relay->forward();
            if (relay->tick >= 0 && clients[rook].connected()) relay->drain(clients[rook]);
            else relay->pump();
        }
        host.poll();
        CHECK(run.tick(Clock::now()) == Run::Status::Running);
        if (relay) relay->pump();
        for (int i = 0; i < MaxPlayers; ++i) {
            clients[i].poll();
            clients[i].receive(views[i]);
        }
    };
    for (int i = 0; i < MaxPlayers; ++i) {
        const auto port = relay && i == rook ? relay->local.port : host.port();
        CHECK(clients[i].join("127.0.0.1",port,host.key(),mixed[i],i != 3,swaps[i]));
        WAIT(clients[i].connected() && views[i].players[i].active);
        CHECK(clients[i].slot() == i && clients[i].startParty() == MaxPlayers);
    }
    CHECK(!run.started() && run.peakParty() == MaxPlayers);
    if (relay) { relay->tick = 0; relay->fixedRtt = true; }
    const auto begin = Clock::now();
    std::array<bool, MaxPlayers> requested{};
    std::array<int, MaxPlayers> expectedRisk{};
    expectedRisk.fill(-1);
    bool ultimateSeen = false;
    for (int tick = 0; !run.ended() && tick < 18000; ++tick) {
        std::this_thread::sleep_until(begin + std::chrono::microseconds((tick + 1ULL)*1000000/60));
        for (int i = 0; i < MaxPlayers; ++i) {
            CHECK(clients[i].connected());
            const auto& p = views[i].players[i];
            auto intent = autopilot(views[i], district, i);
            if (intent.choice >= 0 && intent.choice < 3 && p.risk < 0) {
                // Use the risk displayed by this guest. It can differ from
                // the card index when the offered imprint would conflict.
                expectedRisk[i] = cardRisk(p.choices, intent.choice);
                intent.choice += 3;
            }
            if (p.ultimate < 100) requested[i] = false;
            else if (!requested[i] && views[i].phase == RunPhase::Combat) {
                intent.ultimate = true;
                requested[i] = true;
            }
            if (relay && i == rook && intent.choice >= 0) {
                // A human only clicks once. Lose that command and the next
                // six ticks every time, including the first Redline offer.
                if (lastClick == views[i].room) intent.choice = -1;
                else {
                    lastClick = views[i].room;
                    ++clicks;
                    selectedBoons |= 1u << static_cast<unsigned>(p.choices[intent.choice % 3]);
                    relay->blackoutUntil = relay->tick + 8; // The next pump advances one tick.
                }
            }
            clients[i].submit(intent);
            if (p.risk >= 0) CHECK(p.risk == expectedRisk[i]);
        }
        pump();
        for (int i = 0; i < run.state().eventCount; ++i)
            ultimateSeen |= run.state().events[i].kind == EventKind::Ultimate;
    }
    CHECK(run.ended() && run.state().phase == RunPhase::Victory && ultimateSeen);
    for (int i = 0; i < MaxPlayers; ++i) {
        WAIT(views[i].phase == RunPhase::Victory);
        CHECK(views[i].players[i].renown == run.state().players[i].renown);
        CHECK(views[i].players[i].alternate == (i != 3));
        CHECK(views[i].players[i].tune == swaps[i]);
        CHECK(expectedRisk[i] >= 0 && views[i].players[i].risk == expectedRisk[i]);
    }
    if (relay) {
        const auto& player = views[rook].players[rook];
        CHECK(clicks == RoomCount - 1 && relay->dropped >= clicks * 7);
        CHECK(selectedBoons && (player.boons & selectedBoons) == selectedBoons);
        std::cout << "Rook at 350 ms RTT: " << clicks << " single clicks, " << relay->dropped
                  << " dropped datagrams, risk " << player.risk << ", renown " << player.renown << "\n";
    }
    constexpr int seat = 2;
    auto& remaining = clients[seat];
    const auto before = views[seat].players[seat];
    const auto priorEpoch = remaining.epoch();
    CHECK(before.renown > 100 && before.risk >= 0 && before.boons);
    for (int i = 0; i < MaxPlayers; ++i) if (i != seat) clients[i].close();
    WAIT(host.roster() == (1u << seat) && remaining.roster() == host.roster());
    const auto hold = Clock::now();
    WAIT(Clock::now() >= hold + 550ms);
    Input continueRun;
    continueRun.proceed = true;
    remaining.submit(continueRun);
    WAIT(views[seat].depth == 2);
    const auto& next = views[seat];
    CHECK(!run.started() && !run.ended() && next.phase == RunPhase::Combat && !next.tick);
    CHECK(remaining.epoch() != priorEpoch && host.startParty() == 1 && remaining.startParty() == 1);
    CHECK(next.seed == districtSeed(24017,2) && next.runSeed == 24017);
    const auto& p = next.players[seat];
    CHECK(p.active && p.alternate && p.diver == before.diver && p.risk == -1);
    CHECK(p.tune == before.tune && p.tune == swaps[seat] && !p.castingUltimate);
    CHECK(p.renown == before.renown && p.ultimate == before.ultimate && p.boons == before.boons);
    Input move;
    move.move = {1,0};
    remaining.submit(move);
    WAIT(views[seat].tick > 0);
    CHECK(run.started() && host.roster() == (1u << seat));
    CHECK(clients[0].join("127.0.0.1",host.port(),host.key(),Diver::Rook));
    WAIT(clients[0].connected() && views[0].depth == 2);
    CHECK(!clients[0].resumed() && clients[0].startParty() == 1);
    CHECK(views[0].players[0].diver == Diver::Rook && !views[0].players[0].alternate);
    CHECK(!views[0].players[0].tune && !views[0].players[0].castingUltimate);
    CHECK(!views[0].players[0].renown && views[0].players[seat].renown == before.renown);
    CHECK(host.connected() && !host.stats().rejected && !host.stats().throttled);
    std::cout << "Crossing: four guests finished, slot two retained " << before.renown
              << " renown and started alone. A new arrival joined the second district.\n";
}

void burst() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    CHECK(guest.join("127.0.0.1", host.port(), host.key()));
    auto pump = [&] { host.poll(); guest.poll(); };
    WAIT(guest.connected());
    for (int i = 0; i < 360; ++i) {
        guest.submit({});
        pump();
    }
    WAIT(host.stats().throttled != 0);
    CHECK(host.roster() == 3 && guest.connected() && host.stats().rejected == 0);
}

// Opt-in wall-clock checks. One guest's seat expires while the other tests a
// paused host event pump long enough to exceed the old connection timeout.
void timing() {
    Net host, guest, absent;
    CHECK(host.host(0, {}, true));
    // Leave this loopback socket unserviced to reproduce an unanswered invite.
    Net missing;
    LoopbackHop silent(host.port());
    CHECK(missing.join("127.0.0.1", silent.local.port, host.key()));
    auto pump = [&] { host.poll(); guest.poll(); absent.poll(); };
    CHECK(absent.join("127.0.0.1", host.port(), host.key(), Diver::Sable));
    WAIT(absent.connected());
    CHECK(guest.join("127.0.0.1", host.port(), host.key(), Diver::Rook));
    WAIT(guest.connected());
    CHECK(host.party()[1] == Diver::Sable && host.party()[2] == Diver::Rook);
    absent.close();
    WAIT(host.roster() == 5);
    CHECK(host.takeVacated() == 2 && host.takeResumed() == 0);
    const auto start = Clock::now();
    Input command;
    command.cast = true;
    guest.submit(command);
    while (Clock::now() - start < 9s) {
        guest.poll();
        missing.poll();
        CHECK(guest.connected());
        std::this_thread::sleep_for(10ms);
    }
    missing.poll();
    CHECK(!missing.joining() && !missing.connected() && missing.status().find("UDP port") != std::string_view::npos);
    WAIT(host.stats().commandsReceived > 0);
    const auto map = generateMap(24017);
    Sim sim(map);
    sim.setRoster(host.roster(), 0, host.party());
    auto& state = sim.state;
    state.tick = 10;
    host.publish(state);
    State view;
    WAIT(guest.receive(view));
    CHECK(guest.connected() && view.tick == 10 && host.roster() == 5);
    CHECK(view.players[2].diver == Diver::Rook);
    std::cout << "Stall: connection recovered after a 9 second host pause." << std::endl;

    // Settle the loopback connection, then stop servicing the guest entirely.
    // The host keeps publishing until ENet declares the silent peer lost.
    const auto settle = Clock::now() + 1s;
    while (Clock::now() < settle) {
        pump();
        std::this_thread::sleep_for(5ms);
    }
    const auto silence = Clock::now();
    while (host.roster() == 5 && Clock::now() - silence < 45s) {
        host.poll();
        state.tick += 3;
        host.publish(state);
        std::this_thread::sleep_for(50ms);
    }
    const auto elapsed = Clock::now() - silence;
    CHECK(host.roster() == 1 && host.takeVacated() == 4 && !host.takeResumed());
    CHECK(host.stats().rejected == 0);
    sim.setRoster(host.roster(), 0, host.party());
    guest.close();
    CHECK(guest.join("127.0.0.1", host.port(), host.key()));
    WAIT(guest.connected());
    const auto resumed = host.takeResumed();
    CHECK(guest.slot() == 2 && resumed == 4 && host.party()[2] == Diver::Rook);
    sim.setRoster(host.roster(), resumed, host.party());
    host.publish(state);
    WAIT(guest.receive(view));
    CHECK(view.players[2].active && view.players[2].diver == Diver::Rook);
    std::cout << "Timeout: rejoined after " << std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count()
              << " ms of guest silence." << std::endl;
    while (Clock::now() - start < 60100ms) {
        pump();
        std::this_thread::sleep_for(10ms);
    }
    CHECK(absent.join("127.0.0.1", host.port(), host.key()));
    WAIT(absent.connected());
    CHECK(host.roster() == 7 && absent.slot() == 1 && host.takeResumed() == 0);
    CHECK(host.party()[1] == Diver::Vesper && host.party()[2] == Diver::Rook);
    sim.setRoster(host.roster(), 0, host.party());
    host.publish(state);
    WAIT(absent.receive(view));
    CHECK(view.players[1].active && view.players[1].diver == Diver::Vesper);
    CHECK(view.players[2].active && view.players[2].diver == Diver::Rook);
    std::cout << "Expiry: 60 second return deadline enforced." << std::endl;
}

// Exercise a whole four-player run. The quick mode advances the host at 5x,
// feeding pilot intent directly from each guest's actual decoded view.
// The paced mode also sends every command over UDP, with normal rate limits.
void soak(bool paced, std::uint32_t seed, bool dedicated, const Party& lineup,
          std::uint8_t variants, const std::array<std::uint8_t, MaxPlayers>& tune) {
    Net host;
    std::array<Net, MaxPlayers> endpoints;
    std::array<State, MaxPlayers> views;
    const int first = dedicated ? 0 : 1;
    std::span<Net> guests(endpoints.data(), MaxPlayers - first);
    CHECK(host.host(0, {}, true, dedicated));
    auto pump = [&] {
        host.poll();
        for (auto& guest : guests) guest.poll();
    };
    for (std::size_t i = 0; i < guests.size(); ++i) {
        auto& guest = guests[i];
        const auto slot = i + first;
        CHECK(guest.join("127.0.0.1", host.port(), host.key(), lineup[slot], variants & (1u << slot), tune[slot]));
        WAIT(guest.connected());
    }
    const auto map = generateMap(seed);
    Sim sim(map, lineup[0], (variants & 1) != 0, 1, 0, tune[0]);
    if (dedicated) sim.setRemoteRoster(host.roster(), 0, host.party(), host.alternates());
    else sim.setRoster(host.roster(), 0, host.party(), host.alternates());
    const auto& s = sim.state;
    for (int i = 0; i < MaxPlayers; ++i) {
        CHECK(s.players[i].diver == lineup[i]);
        CHECK(s.players[i].alternate == bool(variants & (1u << i)));
        CHECK(s.players[i].tune == tune[i]);
    }
    host.publish(s);
    for (std::size_t i = 0; i < guests.size(); ++i) {
        WAIT(guests[i].receive(views[i]));
        CHECK(guests[i].dedicated() == dedicated && views[i].seed == map.seed && views[i].players[i + first].active);
    }
    const auto start = Clock::now();
    int previousRoom = -1;
    const auto report = [&] {
        const auto a = host.stats();
        std::cout << (dedicated ? "Dedicated " : "Soak ") << (paced ? "60 Hz" : "fast") << " seed " << seed << " room " << s.room + 1
                  << " tick " << s.tick << " kills " << s.kills << " max enemies/hazards/events "
                  << a.maxEnemies << "/" << a.maxHazards << "/" << a.maxEvents
                  << " max raw/packed/flush bytes " << a.maxSnapshotBytes << "/" << a.maxPacketBytes << "/" << a.maxFlushBytes
                  << " oversized broadcasts " << a.oversizedSnapshots << "/" << a.snapshotsSent / guests.size()
                  << " trimmed replays " << a.trimmedReplays << " rejected " << a.rejected
                  << " throttled " << a.throttled << std::endl;
    };
    while (s.tick < 18000 && s.phase != RunPhase::Victory && s.phase != RunPhase::Defeat) {
        if (s.room != previousRoom) { report(); previousRoom = s.room; }
        const auto rate = paced ? 60u : 300u;
        std::this_thread::sleep_until(start + std::chrono::microseconds((s.tick + 1ULL) * 1000000 / rate));
        std::array<Input, MaxPlayers> commands{};
        if (!dedicated) commands[0] = autopilot(s, map, 0);
        for (std::size_t i = 0; i < guests.size(); ++i) {
            auto& guest = guests[i];
            CHECK(guest.connected() && guest.epoch() == host.epoch());
            const auto command = autopilot(views[i], map, guest.slot());
            if (paced) guest.submit(command);
            else commands[guest.slot()] = command;
        }
        pump();
        if (paced)
            for (int i = first; i < MaxPlayers; ++i) commands[i] = host.input(i);
        sim.step(commands);
        const auto before = host.stats().snapshotsSent;
        host.publish(s);
        CHECK(host.roster() == 15 && host.stats().rejected == 0);
        if (before == host.stats().snapshotsSent) continue;
        pump();
        for (std::size_t i = 0; i < guests.size(); ++i) {
            auto& view = views[i];
            try {
                WAIT(guests[i].receive(view) || !guests[i].connected());
                CHECK(guests[i].connected());
            } catch (...) {
                report();
                std::cerr << "Slot " << i + first << " prior tick " << view.tick << " " << guests[i].status()
                          << " sent " << host.stats().snapshotsSent << " received " << guests[i].stats().snapshotsReceived
                          << " last flush " << host.stats().lastFlushBytes << "\n";
                throw;
            }
            CHECK(view.tick == s.tick && view.room == s.room && view.phase == s.phase && view.kills == s.kills);
            CHECK(view.enemyCount == s.enemyCount && view.hazardCount == s.hazardCount);
            for (int j = 0; j < MaxPlayers; ++j) {
                CHECK(view.players[j].active && view.players[j].diver == lineup[j]);
                CHECK(view.players[j].charge == s.players[j].charge);
                CHECK(view.players[j].risk == s.players[j].risk && view.players[j].alternate == s.players[j].alternate);
                CHECK(view.players[j].tune == s.players[j].tune);
                CHECK(view.players[j].castingUltimate == s.players[j].castingUltimate);
                CHECK(view.players[j].renown == s.players[j].renown && view.players[j].ultimate == s.players[j].ultimate);
            }
            for (int e = 0; e < s.enemyCount; ++e) {
                const auto& source = s.enemies[e];
                const auto& target = view.enemies[e];
                CHECK(source.kind == target.kind && source.action == target.action && source.pattern == target.pattern && source.id == target.id);
                CHECK(dist(source.pos, target.pos) < .006f && dist(source.target, target.target) < .006f);
            }
        }
    }
    report();
    for (const auto& guest : guests) {
        CHECK(guest.stats().rejected == 0 && guest.stats().droppedEvents == 0);
        CHECK(guest.stats().snapshotsReceived * guests.size() == host.stats().snapshotsSent);
        if (paced) CHECK(guest.acknowledged() > 0 && guest.submitted() - guest.acknowledged() < 8);
    }
    CHECK(host.stats().throttled == 0 && host.stats().droppedEvents == 0 && host.stats().encodeFailures == 0);
    CHECK(s.phase == RunPhase::Victory || s.phase == RunPhase::Defeat);
    std::cout << (s.phase == RunPhase::Victory ? "Victory" : "Defeat") << ", host UDP bytes/s per guest "
              << host.stats().bytesSent * 60 / s.tick / guests.size();
    if (paced) std::cout << ", guest UDP bytes/s per guest " << host.stats().bytesReceived * 60 / s.tick / guests.size();
    std::cout << std::endl;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--pressure") { pressure(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--mixed-ping") { mixedLatency(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--choices") { choiceRetry(); return 0; }
        addressAndKey();
        party();
        dedicatedParty();
        rejoin();
        deferredDisconnect();
        skillFlags();
        failedSnapshot();
        combat(Diver::Vesper, Diver::Vesper);
        combat(Diver::Rook, Diver::Sable);
        combat(Diver::Sable, Diver::Rook);
        lossRecovery();
        effectBurst();
        crowdRecovery();
        deployment();
        choiceRetry();
        pressure();
        expedition();
        ultimatePlayback();
        nextDistrict(false);
        nextDistrict(true);
        burst();
        if (argc > 1 && std::string_view(argv[1]) == "--timing") timing();
        else if (argc == 2 && std::string_view(argv[1]) == "--crossing") crossing(false);
        else if (argc == 2 && std::string_view(argv[1]) == "--crossing-loss") crossing(true);
        else if (argc > 1) {
            const std::string_view mode(argv[1]);
            CHECK(mode == "--soak" || mode == "--fast" || mode == "--dedicated");
            const auto select = argc < 4 ? std::string_view{} : std::string_view(argv[3]);
            const bool variants = select == "--variants" || select == "--swaps";
            CHECK(argc <= 4 && (argc < 4 || select == "--mixed" || variants));
            soak(mode != "--fast", argc > 2 ? static_cast<std::uint32_t>(std::stoul(argv[2])) : 24017,
                 mode == "--dedicated", argc == 4 ? mixed : Party{}, variants ? 0b0111 : 0,
                 select == "--swaps" ? swaps : decltype(swaps){});
        }
        std::cout << "PASS Motherland co-op loopback\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL Motherland co-op: " << error.what() << '\n';
        return 1;
    }
}
