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
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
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
#define WAIT(expr) wait([&] { return (expr); }, pump, #expr, __LINE__)

template<class Predicate, class Pump>
void wait(Predicate ready, Pump pump, const char* name, int line = 0) {
    const auto limit = Clock::now() + 4s;
    while (!ready()) {
        pump();
        if (Clock::now() >= limit) throw std::runtime_error(std::string("timeout waiting for ") + name +
                                                          (line ? " at line " + std::to_string(line) : ""));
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

constexpr std::uint32_t allBoons = (1u << boonCount) - 1u;

void maxRanks(Player& p) {
    p.boons = allBoons;
    for (int i = 0; i < boonCount; ++i)
        p.bonusRanks[i] = static_cast<std::uint8_t>(boonCap(static_cast<Boon>(i)) - 1);
}

void checkGrid(const State& view, const State& sent) {
    CHECK(view.difficulty == sent.difficulty);
    const auto& a = view.grid;
    const auto& b = sent.grid;
    CHECK(a.ticks == b.ticks && a.taken == b.taken && a.legacy == b.legacy);
    CHECK(a.raid == b.raid && a.hold == b.hold && a.operatorSlot == b.operatorSlot);
    CHECK(a.raidTicks==b.raidTicks && a.raidTarget==b.raidTarget);
    CHECK(a.rallyTicks == b.rallyTicks && a.traceTicks == b.traceTicks && a.relays == b.relays);
    CHECK(a.calls == b.calls);
    CHECK(a.choiceTicks == b.choiceTicks && heatLevel(view) == heatLevel(sent));
    CHECK(installedDrives(a, view.seed) == installedDrives(b, sent.seed) && siteOpen(view) == siteOpen(sent));
    CHECK(view.bots == sent.bots && view.tyrant == sent.tyrant && view.siege == sent.siege);
    CHECK(view.grudge == sent.grudge && view.vaultRoad == sent.vaultRoad && view.trophies == sent.trophies);
    CHECK(view.focusOrder.target == sent.focusOrder.target && view.focusOrder.owner == sent.focusOrder.owner);
    CHECK(view.focusOrder.ticks == sent.focusOrder.ticks);
    CHECK(view.street.kind == sent.street.kind && view.street.phase == sent.street.phase);
    CHECK(view.street.ticks == sent.street.ticks && view.street.goal == sent.street.goal);
    CHECK(view.street.progress == sent.street.progress && view.street.target == sent.street.target);
    CHECK(dist(view.street.pos, sent.street.pos) < .006f && dist(view.street.to, sent.street.to) < .006f);
    for (int i = 0; i < MaxPlayers; ++i) {
        const auto& p = view.players[i];
        const auto& original = sent.players[i];
        CHECK(p.active == original.active);
        if (!original.active) continue;
        CHECK(p.boons == original.boons && p.bonusRanks == original.bonusRanks && p.level == original.level);
        CHECK(p.redrawn == original.redrawn && p.mutation == original.mutation);
        CHECK(p.fused == original.fused && p.linkTicks == original.linkTicks);
        CHECK(p.reactor == original.reactor && p.scrap == original.scrap && p.pact == original.pact);
        CHECK(p.pinTicks == original.pinTicks && dist(p.pin, original.pin) < .006f);
    }
}

void roundTrip(const State& s, const State& sent = example()) {
    CHECK(s.seed == sent.seed && s.tick == 10 && s.room == 3 && s.wave == 2 && s.remaining == 3 && s.kills == 310);
    CHECK(s.runSeed == sent.runSeed && s.depth == sent.depth);
    checkGrid(s, sent);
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
    CHECK(!client.join("127.0.0.1", host.port(), host.key(), static_cast<Diver>(diverCount)));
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
    state.grid = {8, 0b0011, Drive::Lens, false, 0, 0, 1800};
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
        input.summon=i==2;
        input.lootFocus=static_cast<std::int8_t>(i+1);
        input.ultimate = i == 1;
        input.deal = static_cast<std::uint8_t>(4 + i);
        guests[i].submit(input);
    }
    WAIT(host.stats().commandsReceived == 3);
    for (int i = 0; i < MaxPlayers - 1; ++i) {
        const auto action = host.input(i + 1);
        CHECK(approxEqual(action.move.x, .8f) && approxEqual(action.move.z, -.6f) && length(action.move) <= 1.00001f);
        CHECK(approxEqual(action.aim, -1.75f) && action.cast == (i == 0) && action.dash == (i == 1) && action.cycle == (i == 2));
        CHECK(action.attack && action.interact && action.choice == 5 - i && action.element == i);
        CHECK(action.ultimate == (i == 1) && !action.proceed && action.deal == 4 + i);
        const auto held = host.input(i + 1);
        CHECK(action.lootFocus==i+1 && action.summon==(i==2));
        CHECK(held.lootFocus==i+1 && held.summon==(i==2));
        CHECK(held.attack && held.interact && !held.cast && !held.dash && !held.cycle && held.choice == -1 && held.element == -1);
        CHECK(!held.ultimate && !held.proceed && !held.deal);
    }
    CHECK(!host.input(-1).attack && !host.input(0).attack && !host.input(4).attack);
    Input invalid;
    invalid.aim = std::numeric_limits<float>::quiet_NaN();
    guests[0].submit(invalid);
    invalid = {}; invalid.element = 3;
    guests[0].submit(invalid);
    invalid = {}; invalid.choice = redrawChoice + 1;
    guests[0].submit(invalid);
    invalid.choice = -2;
    guests[0].submit(invalid);
    invalid = {}; invalid.deal = maxDeal + 1; invalid.choice = 0;
    guests[0].submit(invalid);
    invalid = {}; invalid.deal = 1;
    guests[0].submit(invalid);
    invalid.proceed = true; invalid.choice = 1;
    guests[0].submit(invalid);
    invalid.proceed = false; invalid.choice = redrawChoice;
    guests[0].submit(invalid);
    invalid = {}; invalid.proceed = true; invalid.deal = 2;
    guests[0].submit(invalid);
    invalid.deal = 0; invalid.choice = 0;
    guests[0].submit(invalid);
    invalid={};invalid.lootFocus=4;guests[0].submit(invalid);
    invalid.lootFocus=-2;guests[0].submit(invalid);
    CHECK(guests[0].stats().rejected == 12 && guests[0].submitted() == 1);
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
        --state.grid.choiceTicks;
        state.eventCount = 1;
        state.events[0] = (i & 1)
            ? Event{EventKind::Rail, Element::Arc, {8, 7}, {18.5f, 7}, 5, 2, 0}
            : Event{EventKind::Quake, Element::Corruption, {9, 7}, {11, 7}, 4.25f, 1, 4};
        host.publish(state);
        pump();
    }
    WAIT(guests[0].stats().snapshotsReceived == 3);
    CHECK(guests[0].receive(received) && received.tick == 16 && received.eventCount == 6);
    checkGrid(received, state);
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
    CHECK(received.grid.choiceTicks == 1794 && !guests[1].stats().deltaSnapshots);
    checkGrid(received, state);
    CHECK(received.players[2].diver == Diver::Sable && received.players[2].charge == 2);
    CHECK(received.players[2].tune == 3 && received.players[2].castingUltimate);

    state.phase = RunPhase::Victory; ++state.tick;
    state.grid = {11, 0b0111, Drive::Lens};
    state.eventCount = 1; state.events[0].kind = EventKind::Victory;
    host.publish(state);
    WAIT(guests[1].receive(received));
    CHECK(received.phase == RunPhase::Victory && received.eventCount == 1 && received.events[0].kind == EventKind::Victory);
    checkGrid(received, state);

    // A same-seed restart can rewind the tick counter. Old edges cannot cross runs.
    const auto oldEpoch = host.epoch();
    guests[0].submit(tap);
    WAIT(host.stats().commandsReceived == 6);
    state = example(1);
    host.publish(state);
    CHECK(!host.input(1).dash);
    WAIT(guests[1].receive(received));
    CHECK(received.tick == 1 && received.phase == RunPhase::Combat && received.eventCount == 2);
    checkGrid(received, state);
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

    CHECK(host.stats().rejected == 1); // full lobby only
    CHECK(host.stats().bytesSent > 0 && host.stats().bytesReceived > 0);
    CHECK(host.ping() >= 0);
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
        checkGrid(view, state);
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
    sim.state.players[0].boons = 1u << unsigned(Boon::BloodRoot);
    sim.state.players[0].bonusRanks[unsigned(Boon::BloodRoot)] = 1;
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
    CHECK(state.players[0].element == Element::Corruption && boonRank(state.players[0], Boon::BloodRoot) == 2);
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
    CHECK(state.players[0].bonusRanks == Player{}.bonusRanks);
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

// Exercise all motion flags, drive codes and terminal operators. None
// of these choices should grow a snapshot.
void snapshotFlags() {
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
        state.phase = batch < MaxPlayers ? RunPhase::Travel : RunPhase::Combat;
        state.grid = {state.tick, 0b0011, static_cast<Drive>(batch % (driveCount + 1))};
        state.grid.rallyTicks = static_cast<std::uint16_t>(rallyDuration - batch);
        state.grid.traceTicks = static_cast<std::uint16_t>(maxTraceTicks - batch);
        if (state.phase == RunPhase::Travel) {
            constexpr std::array<std::uint8_t, 4> holds{raidHoldTicks, 31, 32, crewHoldTicks};
            state.grid.hold = holds[batch];
            state.grid.operatorSlot = static_cast<std::uint8_t>(batch + 1);
        } else state.grid.raid = true;
        for (int i = 0; i < MaxPlayers; ++i) {
            auto& p = state.players[i];
            p.combo = i;
            p.tune = static_cast<std::uint8_t>(batch % 4);
            p.action = Action::Cast;
            p.castingUltimate = batch >= 4;
            p.redrawn = (batch + i) % 2 != 0;
        }
        host.publish(state);
        State view{};
        WAIT(guest.receive(view));
        if (!bytes) bytes = guest.stats().lastSnapshotBytes;
        CHECK(bytes && guest.stats().lastSnapshotBytes == bytes);
        checkGrid(view, state);
        for (int i = 0; i < MaxPlayers; ++i) {
            const auto& p = view.players[i];
            CHECK(p.combo == i && p.tune == batch % 4 && p.castingUltimate == (batch >= 4));
        }
    }
    // A joiner must see live countdown/target, including progress and
    // the first subsequent frame without either optional field.
    state.seed=state.runSeed=24017;
    state.depth=1;
    state.room=1;
    state.grid={};
    state.grid.raid=true;
    state.grid.raidTicks=raidDuration;
    auto raidSnapshot=[&] {
        state.tick+=3;
        host.publish(state);
        State view{};
        WAIT(guest.receive(view));
        CHECK(view.tick==state.tick && view.room==state.room);
        checkGrid(view,state);
    };
    CHECK(raidKind(state,0)==RaidKind::Survival);
    raidSnapshot();
    state.grid.raidTicks-=3;
    raidSnapshot();
    state.room=2;
    state.grid.raidTicks=0;
    state.enemies[1].kind=EnemyKind::Elite;
    state.grid.raidTarget=state.enemies[1].id;
    CHECK(raidKind(state,1)==RaidKind::Bounty);
    raidSnapshot();
    state.grid={};
    state.phase=RunPhase::Travel;
    state.focusOrder={state.enemies[1].id,2,focusTicks};
    raidSnapshot();
    state.focusOrder={};
    // Solo is determined by active players, even for a sparse seat assignment.
    state.players = {};
    state.players[guest.slot()].active = true;
    state.tick += 3;
    state.phase = RunPhase::Travel;
    state.grid = {state.tick, 0, Drive::None, false, raidHoldTicks, 2};
    state.patrolTicks=183;
    state.summonTicks=89;
    host.publish(state);
    State solo{};
    WAIT(guest.receive(solo));
    checkGrid(solo, state);
    CHECK(terminalHoldTicks(solo) == raidHoldTicks);
    CHECK(solo.patrolTicks==state.patrolTicks && solo.summonTicks==89 && !solo.skipped);
}

// Both relay orders must decode consistently with the guardian shield,
// including the reliable outcome and the first snapshot of the next run.
void blackoutSnapshots() {
    for (bool won : {false, true}) {
        Net host, guest;
        CHECK(host.host(0, {}, true));
        auto pump = [&] { host.poll(); guest.poll(); };
        CHECK(guest.join("127.0.0.1", host.port(), host.key()));
        WAIT(guest.connected());
        auto state = example();
        state.depth = 4;
        state.room = RoomCount - 1;
        state.grid.taken = 8;
        State view{};
        auto send = [&] {
            state.tick += 3;
            host.publish(state);
            WAIT(guest.receive(view));
            CHECK(view.tick == state.tick && view.phase == state.phase);
            CHECK(view.eventCount == state.eventCount);
            checkGrid(view, state);
            for (int i = 0; i < view.eventCount; ++i)
                CHECK(view.events[i].kind == EventKind::Trigger && view.events[i].value == state.events[i].value);
        };
        state.eventCount = 0;
        send();
        CHECK(blackoutLive(view) && guardianDamageScale(view) == .5f);
        const auto bytes = guest.stats().lastSnapshotBytes;
        state.grid.relays = won ? 1 : 2;
        state.eventCount = 1;
        state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, float(Reaction::Sever), guest.slot()};
        send();
        CHECK(guardianDamageScale(view) == .75f);
        if (won) {
            state.grid.relays = 3;
            state.events[1] = {EventKind::Trigger, Element::Arc, {}, {}, float(Reaction::Blackout), guest.slot()};
            state.eventCount = 2;
            send();
            CHECK(guardianDamageScale(view) == 1.f);
        }
        state.eventCount = 0;
        state.phase = won ? RunPhase::Victory : RunPhase::Defeat;
        send();
        CHECK(blackoutWon(view) == won && !blackoutLive(view));
        // Confirm all previous cues. The new frame occupies the same bytes.
        guest.submit({});
        WAIT(host.stats().commandsReceived == 1);
        ++state.depth;
        state.phase = RunPhase::Combat;
        state.grid.relays = 0;
        send();
        CHECK(!blackoutContract(view) && guest.stats().lastSnapshotBytes == bytes);
        CHECK(!host.stats().rejected && !guest.stats().droppedEvents);
    }
}

// Only the real lane gets a lock. Ordinary attacks may become numerically
// identical after quantization. Both the start and impact must beat the
// normal three-tick cadence regardless of the tick on which they occur.
void relayPriority() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); };
    CHECK(guest.join("127.0.0.1",host.port(),host.key()));
    WAIT(guest.connected());
    State state=example(), view;
    state.depth=8;
    state.difficulty=Difficulty::Standard;
    state.room=RoomCount-1;
    state.grid.taken=8;
    state.eventCount=0;
    state.hazardCount=2;
    state.hazards[0]={61,HazardKind::Beam,Element::Arc,{1,1},{9,1},{},.811f,0,1.f,true};
    state.hazards[1]={62,HazardKind::Beam,Element::Arc,{1,1},{9,1},{},relayBeamRadius,0,.99965f,true};
    const auto deliver=[&]{
        const auto before=host.stats().snapshotsSent;
        host.publish(state);
        CHECK(host.stats().snapshotsSent==before+1);
        WAIT(guest.receive(view));
        CHECK(view.tick==state.tick);
    };
    deliver();
    for(int i=0;i<2;i++){
        auto& h=view.hazards[i];
        CHECK(h.radius==relayBeamRadius && h.duration==1.f);
        CHECK(!isRelayBeam(h) && !h.relayShot);
    }
    ++state.tick;
    state.hazardCount=3;
    state.hazards[2]={63,HazardKind::Beam,Element::Arc,{1,1},{9,1},{},relayBeamRadius,0,1.f,true,true};
    deliver();
    CHECK(isRelayBeam(view.hazards[2]));
    ++state.tick;
    state.hazardCount=2; // a miss must also clear the warning promptly
    deliver();
    CHECK(view.hazardCount==2 && !view.grid.relays);
    ++state.tick;
    state.grid.relays=2;
    deliver();
    CHECK(view.grid.relays==2 && !guest.stats().rejected);
    const auto before=host.stats().snapshotsSent;
    ++state.tick;
    host.publish(state);
    CHECK(host.stats().snapshotsSent==before); // ordinary timing resumes
}

void failedSnapshot() {
    for (int bad = 0; bad < 144; ++bad) {
        Net host, guest;
        CHECK(host.host(0, {}, true));
        auto pump = [&] { host.poll(); guest.poll(); };
        CHECK(guest.join("127.0.0.1", host.port(), host.key()));
        WAIT(guest.connected());
        auto state = example();
        if (bad == 0) state.players[0].maxHp = std::numeric_limits<float>::quiet_NaN();
        if (bad == 1) state.eventCount = MaxEvents + 1;
        if (bad == 2) state.players[1].diver = static_cast<Diver>(diverCount);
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
        if (bad == 17) state.events[1] = {EventKind::Ultimate, Element::Arc, {}, {}, 5.f, 1, 8u};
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
        if (bad == 29) state.difficulty = static_cast<Difficulty>(difficultyCount);
        if (bad == 30) state.bossForm = static_cast<BossForm>(bossFormCount);
        if (bad == 31) state.enemies[1].bossForm = static_cast<BossForm>(bossFormCount);
        if (bad == 32) state.enemies[0].affix = static_cast<Affix>(5);
        if (bad == 33) state.waveTotal = 256;
        if (bad == 34) state.reinforcements = 65536;
        if (bad == 35) state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, float(Reaction::Count), 0};
        if (bad == 36) state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, 0.f, -1};
        if (bad == 37) state.events[1] = {EventKind::Trigger, Element::Arc, {}, {}, 2.5f, 0};
        if (bad == 38) state.players[0].choices[0] = Boon::Count;
        if (bad == 39) state.enemyCount = MaxEnemies + 1;
        if (bad == 40) state.call = {CallPhase::Calling, 0, 100, 14};
        if (bad == 41) state.call = {CallPhase::Calling, 1, 0, 14};
        if (bad == 42) state.call = {CallPhase::Answered, 1, 23, 37};
        if (bad == 43) state.call = {static_cast<CallPhase>(4), 1, 23, 22};
        if (bad == 44) state.grid.taken = 16;
        if (bad == 45) state.grid.legacy = static_cast<Drive>(7);
        if (bad == 46) state.grid.legacy = static_cast<Drive>(8); // Would spill into the raid bit.
        if (bad == 47) state.grid = {10, 0, Drive::None, false, crewHoldTicks + 1, 1};
        if (bad == 48) state.grid = {10, 0, Drive::None, false, 255, 2};
        if (bad == 49) state.grid = {10, 0, Drive::None, false, 1, 5};
        if (bad == 50) state.grid = {10, 0, Drive::None, false, 1, 9}; // Would alias seat one.
        if (bad == 51) state.grid.choiceTicks = 1801;
        if (bad == 52) state.grid.hold = 1;
        if (bad == 53) state.grid.operatorSlot = 1;
        if (bad == 54) { state.room = 0; state.grid.raid = true; }
        if (bad == 55) { state.room = 0; state.grid.hold = state.grid.operatorSlot = 1; }
        if (bad == 56) state.grid.rallyTicks = rallyDuration + 1;
        if (bad == 57) state.grid.traceTicks = maxTraceTicks + 1;
        if (bad == 58) {
            state.players = {};
            state.players[1].active = true;
            state.grid = {10, 0, Drive::None, false, raidHoldTicks + 1, 2};
        }
        if (bad == 59) {
            state.players[2].active = false;
            state.grid = {10, 0, Drive::None, false, 1, 3};
        }
        if (bad >= 60 && bad <= 66) {
            state.depth = 4; state.room = RoomCount - 1;
            state.grid.taken = 8; state.grid.relays = 1;
            if (bad == 60) state.grid.relays = 4;
            if (bad == 61) state.depth = 3;
            if (bad == 62) --state.room;
            if (bad == 63) state.grid.taken = 7;
            if (bad == 64) state.grid.raid = true;
            if (bad == 65) state.phase = RunPhase::Travel;
            if (bad == 66) state.phase = RunPhase::Choice;
        }
        if (bad == 67) state.players[1].bonusRanks[0] = 1; // Unowned while choosing.
        if (bad >= 68 && bad <= 78) {
            state.phase = RunPhase::Travel;
            const int seat = (bad - 68) % MaxPlayers;
            setRoadCall(state.grid, seat, RoadCall::Raid);
            if (bad <= 71) state.grid.calls = static_cast<std::uint8_t>(3u << (seat * 2));
            else if (bad <= 75) state.players[seat].active = false;
            if (bad == 76) state.phase = RunPhase::Combat;
            if (bad == 77) state.room = 0;
            if (bad == 78) state.grid.taken |= 1u << (state.room - 1);
        }
        if (bad == 79) state.players[0].bonusRanks[14] = 255;
        if (bad == 80) {
            auto& p = state.players[0];
            p.boons = 1u << unsigned(Boon::Lifeline);
            p.bonusRanks[unsigned(Boon::Lifeline)] = 1; // Single-rank boon.
        }
        if (bad == 81) {
            maxRanks(state.players[0]);
            state.players[0].boons &= ~1u; // Extra copy left behind on removal.
        }
        if (bad == 82) state.players[0].boons = 1u << boonCount;
        if (bad == 83) { maxRanks(state.players[0]); ++state.players[0].bonusRanks.back(); }
        if (bad == 84) {
            state.difficulty = Difficulty::Insane;
            state.call = {CallPhase::Calling, 1, 23, 109};
        }
        if (bad >= 85 && bad <= 87) {
            state.depth = 8;
            state.room = RoomCount - 1;
            state.grid.taken = bad == 85 ? 0 : 8;
            auto& beam = state.hazards[0];
            beam = {101,HazardKind::Beam,Element::Arc,{1,1},{2,2},{},relayBeamRadius,.5f,1.f,true,true};
            if (bad == 86) beam.radius = .811f; // alias after quantization
            if (bad == 87) state.hazards[1] = beam;
        }
        if (bad == 88) state.bots = 16; // Must not alias a tyrant.
        if (bad == 89) { state.bots = 8; state.players[3].active = false; }
        if (bad == 90) state.bots = 2; // A human already occupies this seat.
        if (bad == 91) state.tyrant = static_cast<Tyrant>(5);
        if (bad == 92) state.tyrant = static_cast<Tyrant>(8);
        if (bad == 93) state.street.kind = static_cast<StreetKind>(8);
        if (bad == 94) state.street.phase = static_cast<StreetPhase>(5);
        if (bad == 95) state.street.phase = StreetPhase::Active;
        if (bad == 96) state.street.target = 1;
        if (bad == 97) {
            state.street = {StreetKind::Hunter, StreetPhase::Warning, 60, 100, 0, 1};
            state.street.to.z = std::numeric_limits<float>::infinity();
        }
        if (bad == 98) state.players[0].mutation = static_cast<Mutation>(8);
        if (bad == 99) state.players[0].mutation = Mutation::Recall;
        if (bad == 100) state.players[0].reactor = 4;
        if (bad == 101) state.players[0].scrap = 100;
        if (bad == 102) state.players[0].pinTicks = 1;
        if (bad == 103) state.players[0].pin.x = 2;
        if (bad == 104) {
            state.players[0].mutation = Mutation::Scissor;
            state.players[0].pinTicks = 1;
            state.players[0].pin.x = std::numeric_limits<float>::quiet_NaN();
        }
        if (bad == 105) state.street = {StreetKind::Storm, StreetPhase::Active, 0, 3};
        if (bad == 106) state.street = {StreetKind::Vault, StreetPhase::Warning, 60, 0};
        if (bad == 107) state.street = {StreetKind::Storm, StreetPhase::Active, 10, 3, 4};
        if (bad == 108) state.street = {StreetKind::Storm, StreetPhase::Won, 10, 3, 1};
        if (bad == 109) state.street.kind = StreetKind::Vault;
        if (bad >= 110 && bad <= 113) {
            state.siege = true;
            state.depth = bad == 110 ? 1 : bad == 111 ? 6 : 5;
            state.tyrant = expeditionTyrant(state.runSeed, state.depth, true);
            if (bad == 112) state.bossForm = BossForm::Widow;
            if (bad == 113) state.tyrant = Tyrant::None;
        }
        if (bad == 114 || bad == 115) {
            state.bots = 8;
            state.phase = RunPhase::Travel;
            if (bad == 114) setRoadCall(state.grid, 3, RoadCall::Direct);
            else { state.grid.operatorSlot = 4; state.grid.hold = 1; }
        }
        if (bad == 116) state.street = {StreetKind::Hunter, StreetPhase::Active, 300, 100};
        if (bad == 117) state.street = {StreetKind::Bloom, StreetPhase::Active, 30, 2, 1, 1};
        if (bad >= 118 && bad <= 129) {
            auto& order = state.focusOrder;
            auto& target = state.enemies[1];
            order = {target.id, 2, focusTicks};
            if (bad == 118) order.target = 0;
            if (bad == 119) order.owner = 0;
            if (bad == 120) order.owner = 5;
            if (bad == 121) order.ticks = 0;
            if (bad == 122) order.ticks = focusTicks + 1;
            if (bad == 123) { state.bots = 4; order.owner = 3; }
            if (bad == 124) state.players[1].active = false;
            if (bad == 125) state.phase = RunPhase::Choice;
            if (bad == 126) target.hp = 0;
            if (bad == 127) target.action = EnemyAction::Dead;
            if (bad == 128) ++order.target;
            if (bad == 129) order.owner = 4; // Unoccupied human transport seat.
        }
        if (bad == 130) state.grudge = 4;
        if (bad == 131) state.vaultRoad = 5;
        if (bad == 132) state.trophies = 64; // Would alias a hunter escape.
        if (bad == 133) state.players[0].fused = true; // No installed weapon mod.
        if (bad == 134) state.players[0].linkTicks = linkWindowTicks + 1;
        if (bad == 135) state.players[0].linkTicks = 255;
        if (bad == 136) state.players[0].scrap = 128; // Would alias a link.
        if (bad == 137) state.players[0].scrap = 255;
        if (bad >= 138) {
            state.seed=state.runSeed=24017;
            state.depth=1;
            state.room=1;
            state.grid.raid=bad!=138 && bad!=139;
            if (bad==138 || bad==140 || bad==141) state.grid.raidTicks=raidDuration;
            if (bad==139 || bad==140 || bad==142) state.grid.raidTarget=42;
            if (bad==141) state.room=2; // Bounty cannot carry time.
            if (bad==143) state.grid.raidTicks=raidDuration+1;
        }
        if (state.grid.hold || state.grid.operatorSlot) state.phase = RunPhase::Travel;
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
        checkGrid(view, s);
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
            if (guestDiver == Diver::Mote) {
                cast |= got.kind == EventKind::Cast;
                attack |= got.kind == EventKind::Spell && got.value < 2;
            } else if (guestDiver == Diver::Sable) {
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
    // After a simulated outage, forget the old socket and its queued data.
    void resetClient() {
        pending.clear();
        tick = -1;
        client = {};
        clientBytes = 0;
    }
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
            largest = std::max(largest, n);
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

void overdriveSnapshots() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); };
    CHECK(guest.join("127.0.0.1", host.port(), host.key(), Diver::Rook));
    WAIT(guest.connected());
    State state = example(), view{};
    state.bots = 12;
    state.runSeed = 1;
    state.depth = 3;
    state.seed = districtSeed(state.runSeed, state.depth);
    state.tyrant = expeditionTyrant(state.runSeed, state.depth);
    state.eventCount = 0;
    auto send = [&] {
        host.publish(state);
        WAIT(guest.receive(view));
        CHECK(view.tick == state.tick && guest.roster() == 3 && host.roster() == 3);
        CHECK(view.eventCount == state.eventCount);
        checkGrid(view, state);
    };
    send();
    const auto plain = guest.stats().lastSnapshotBytes;
    for (int n = 1; n <= int(StreetKind::Hunter); ++n) {
        guest.submit({});
        WAIT(host.stats().commandsReceived == unsigned(n));
        state.tick += 3;
        auto& job = state.street;
        job.kind = static_cast<StreetKind>(n);
        job.phase = static_cast<StreetPhase>(1 + (n - 1) % 4);
        job.goal = 100;
        job.progress = job.phase == StreetPhase::Won ? job.goal : std::uint16_t(n);
        job.ticks = std::uint16_t(65 - n);
        job.pos = {-5.173f, 90.32f}; job.to = {14.567f, 7.2f};
        job.target = n == 1 || n == 3 || n == 6 ? state.enemies[1].id : 0;
        state.grudge = std::uint8_t(n % 4);
        state.vaultRoad = std::uint8_t(n % 5);
        state.trophies = std::uint8_t((1u << n) - 1u);
        state.enemies[0].id = 37;
        state.enemies[0].hp = state.enemies[0].maxHp = 50;
        state.focusOrder = {37, 2, std::uint8_t(focusTicks - n)};
        for (int i = 0; i < MaxPlayers; ++i) {
            auto& p = state.players[i];
            p.mutation = diverMod(p.diver, (n & 1) != 0);
            p.reactor = static_cast<std::uint8_t>((i + n) % 4);
            p.scrap = static_cast<std::uint8_t>(i ? 99 - i : 0);
            p.pact = ((n + i) & 1) != 0;
            p.fused = (n % 3) == 0;
            p.linkTicks = std::uint8_t((i + n) % 3 == 0 ? 0 : linkWindowTicks - i);
            const bool armed = installed(p, Mutation::Scissor) || installed(p, Mutation::Foundry) ||
                               installed(p, Mutation::Recall);
            p.pinTicks = armed ? std::uint16_t(n + i) : 0;
            p.pin = armed ? Vec2{43.12f, 8.37f} : Vec2{};
        }
        send();
        CHECK(guest.stats().deltaSnapshots == unsigned(n));
    }
    // All four Ark rulers override a normally roaming boss on floor five.
    unsigned rulers = 0;
    for (std::uint32_t seed = 5; seed <= 8; ++seed) {
        state = example(0);
        state.runSeed = seed;
        state.depth = 5;
        state.seed = districtSeed(seed, state.depth);
        CHECK(districtBoss(seed, state.depth) != BossForm::Guardian);
        state.siege = true;
        state.tyrant = expeditionTyrant(seed, state.depth, true);
        state.bots = 12;
        state.eventCount = 1;
        state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, float(Reaction::Tyrant), 3};
        send();
        CHECK(view.siege && view.bossForm == BossForm::Guardian && view.tyrant != Tyrant::None);
        CHECK(view.events[0].value == float(Reaction::Tyrant));
        rulers |= 1u << unsigned(view.tyrant);
    }
    CHECK(rulers == 30 && plain && !host.stats().rejected && !guest.stats().droppedEvents);
}

void checkCue(const Event& actual, const Event& sent) {
    CHECK(actual.kind == sent.kind && actual.element == sent.element && actual.slot == sent.slot);
    CHECK(actual.id == sent.id && actual.value == sent.value);
    const auto onGrid = [](Vec2 pos) {
        return Vec2{std::round(pos.x * 128) / 128, std::round(pos.z * 128) / 128};
    };
    CHECK(actual.from == onGrid(sent.from) && actual.to == onGrid(sent.to));
}

void spawnReplay() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); };
    CHECK(guest.join("127.0.0.1", host.port(), host.key()));
    WAIT(guest.connected());
    State s = example(), view{};
    s.enemyCount = MaxEnemies;
    s.eventCount = 0;
    for (int i = 0; i < s.enemyCount; ++i) {
        auto& body = s.enemies[i];
        body = {};
        body.id = 0xffff0000u + i;
        body.kind = EnemyKind(i % enemyKindCount);
        body.pos = {-.401f * i, .123f * i};
        body.hp = body.maxHp = 100;
        body.radius = .75f;
        s.events[i] = {EventKind::Spawn, Element::Corruption, body.pos, body.pos, float(body.kind), -1, body.id};
    }
    auto send = [&] {
        s.tick += 3;
        host.publish(s);
        WAIT(guest.receive(view));
        CHECK(view.tick == s.tick && view.eventCount == s.eventCount);
        for (int i = 0; i < s.eventCount; ++i) checkCue(view.events[i], s.events[i]);
    };
    send();
    const auto idle = guest.stats().lastSnapshotBytes;
    s.eventCount = MaxEnemies;
    send();
    CHECK(guest.stats().lastSnapshotBytes == idle + MaxEnemies); // All 128 row codes.
    guest.submit({});
    WAIT(host.stats().commandsReceived == 1);
    host.input(1);
    // Reordered actors, small displacements, an absolute escape and a
    // removed actor. Nonstandard cues must preserve their extra data too.
    std::swap(s.enemies.front(), s.enemies[9]);
    s.enemies[1].pos += Vec2{.375f, -.078f};
    s.enemies[2].pos += Vec2{11, -7};
    s.enemies[3].id = 47;
    s.events[4].element = Element::Arc;
    s.events[5].slot = 2;
    s.events[6].value = 13.375f;
    s.events[7].to.x += 5;
    s.events[8].id = 0;
    send();
    CHECK(guest.stats().deltaSnapshots == 1 && !guest.stats().droppedEvents && !host.stats().encodeFailures);
}

// Capture the expensive transition from the actual five-district LAN pilot.
// Replay the same ticks to fresh peers, with and without the first wave packet.
void arcologyWave() {
    auto map = generateMap(24022);
    Sim sim(map, Diver::Rook, true, 1, 0, 0, Difficulty::Standard);
    sim.setBots(2);
    sim.setRoster(3, 0, Party{Diver::Rook, Diver::Sable});
    const auto& s = sim.state;
    CHECK(s.bots == 12 && s.players[2].diver == Diver::Vesper && s.players[3].diver == Diver::Sable);
    std::vector<State> window(7);
    auto step = [&] {
        std::array<Input, MaxPlayers> in{};
        for (int i = 0; i < 2; ++i) {
            const auto& p = s.players[i];
            auto& cmd = in[i];
            cmd = autopilot(s, map, i, 15);
            if (cmd.choice >= 0 && cmd.choice < redrawChoice) {
                cmd.deal = p.mutation == Mutation::None ? 1 : (s.room == 3 ? 2 : 0);
                if (p.risk < 0) cmd.choice = 3;
            }
        }
        sim.step(in);
    };
    for (int depth = 1; depth <= 4; ++depth) {
        while (s.tick < 20000 && s.phase != RunPhase::Victory && s.phase != RunPhase::Defeat) step();
        CHECK(s.phase == RunPhase::Victory && s.grid.taken == 15);
        CHECK(depth == 4 ? sim.enterArcology(map) : sim.nextDistrict(map));
    }
    CHECK(s.siege && s.players[0].alternate && s.players[0].mutation == Mutation::Foundry);
    CHECK(s.players[1].mutation == Mutation::Ricochet);
    while (s.tick < 20000 && s.phase != RunPhase::Victory && s.phase != RunPhase::Defeat) {
        window[s.tick % 3] = s;
        step();
        if (std::count_if(s.events.begin(), s.events.begin() + s.eventCount,
                          [](const auto& e) { return e.kind == EventKind::Spawn; }) >= 40) break;
    }
    CHECK(s.enemyCount >= 40 && s.eventCount >= 40);
    std::rotate(window.begin(), window.begin() + s.tick % 3, window.begin() + 3);
    window[3] = s;
    for (int i = 4; i < 7; ++i) { step(); window[i] = s; }
    for (bool drop : {false, true}) {
        Net host, guest;
        CHECK(host.host(0, {}, true));
        LoopbackHop hop(host.port());
        auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
        CHECK(guest.join("127.0.0.1", hop.local.port, host.key(), Diver::Sable));
        WAIT(guest.connected());
        State view{};
        host.publish(window[0]);
        WAIT(guest.receive(view));
        guest.submit({});
        WAIT(host.stats().commandsReceived == 1);
        host.input(1);
        std::vector<Event> cues;
        hop.dropServer = drop;
        std::uint32_t waveBytes{};
        for (int i = 1; i <= 6; ++i) {
            const auto& frame = window[i];
            cues.insert(cues.end(), frame.events.begin(), frame.events.begin() + frame.eventCount);
            host.publish(frame);
            CHECK(host.hosting() && !host.stats().oversizedSnapshots && !host.stats().encodeFailures);
            if (i % 3) continue;
            CHECK(host.stats().snapshotsSent == unsigned(i / 3 + 1));
            if (i == 3) waveBytes = host.stats().lastPacketBytes;
            if (i == 3 && drop) {
                WAIT(!hop.dropServer);
                CHECK(!guest.receive(view));
                continue;
            }
            WAIT(guest.receive(view));
            CHECK(view.tick == frame.tick && view.enemyCount == frame.enemyCount);
            checkGrid(view, frame);
            CHECK(view.eventCount == int(cues.size()));
            for (int j = 0; j < view.eventCount; ++j) checkCue(view.events[j], cues[j]);
            cues.clear();
            if (i == 3) {
                guest.submit({});
                WAIT(host.stats().commandsReceived == 2);
                host.input(1);
            }
        }
        CHECK(!guest.stats().droppedEvents && !host.stats().trimmedReplays && !host.stats().rejected);
        std::cout << "Ark wave tick " << window[3].tick << (drop ? " lost first" : " healthy")
                  << ", " << window[3].enemyCount << " enemies, wave/next " << waveBytes << "/"
                  << host.stats().lastPacketBytes << " bytes, max " << host.stats().maxPacketBytes
                  << " bytes, every cue recovered once.\n";
    }
}

void rewardSnapshots() {
    Net host, guest, late;
    CHECK(host.host(0, {}, true));
    LoopbackHop hop(host.port());
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); late.poll(); };
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key(), Diver::Rook));
    WAIT(guest.connected());
    State state = example(), view{}, newer{};
    state.players[2] = state.players[3] = {};
    state.eventCount = 0;
    auto& p = state.players[1];
    p.mutation = Mutation::Scrap;
    auto send = [&] {
        state.tick += 3;
        host.publish(state);
        WAIT(guest.receive(view));
        CHECK(view.tick == state.tick);
        checkGrid(view, state);
    };
    send();
    const auto idle = guest.stats().lastSnapshotBytes;
    p.fused = true;
    state.trophies = 63;
    state.grudge = 1;
    send();
    CHECK(guest.stats().lastSnapshotBytes == idle + 1);
    state.grudge = 3;
    state.vaultRoad = 4;
    p.linkTicks = linkWindowTicks;
    send();
    CHECK(guest.stats().lastSnapshotBytes == idle + 4);
    p.scrap = 99;
    send();
    CHECK(guest.stats().lastSnapshotBytes == idle + 4);

    // A fused Rook can arm Foundry while Scrap remains the installed mod.
    p.pinTicks = 13;
    p.pin = {5, 8};
    constexpr Reaction cues[]{Reaction::Link, Reaction::Drone, Reaction::Market, Reaction::Market, Reaction::Market};
    constexpr unsigned ids[]{0, 17, 6, 7, 8};
    state.eventCount = 5;
    for (int i = 0; i < state.eventCount; ++i)
        state.events[i] = {EventKind::Trigger, Element::Arc, p.pos, p.pin, float(cues[i]), 1, ids[i]};
    hop.dropServer = true;
    state.tick += 3;
    host.publish(state);
    WAIT(!hop.dropServer);
    CHECK(!guest.receive(view));
    state.eventCount = 0;
    --p.linkTicks;
    send();
    CHECK(view.eventCount == 5);
    for (int i = 0; i < view.eventCount; ++i) {
        const auto& cue = view.events[i];
        CHECK(cue.kind == EventKind::Trigger && cue.slot == 1 && cue.value == float(cues[i]) && cue.id == ids[i]);
    }
    // No acknowledgement yet. Repeated receipts are suppressed and new
    // arrivals see current progress without replaying someone else's purchase.
    CHECK(late.join("127.0.0.1", host.port(), host.key()));
    WAIT(late.connected());
    state.players[2].active = true;
    send();
    WAIT(late.receive(newer));
    checkGrid(newer, state);
    CHECK(!view.eventCount && !newer.eventCount);
    late.close();
    WAIT(host.roster() == 3);
    state.players[2] = {};
    state.grudge = state.vaultRoad = state.trophies = 0;
    p.fused = false;
    p.pin = {};
    p.pinTicks = p.scrap = p.linkTicks = 0;
    send();
    CHECK(!view.eventCount && !guest.stats().droppedEvents && !host.stats().encodeFailures);
}

void focusSnapshots() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); };
    CHECK(guest.join("127.0.0.1", host.port(), host.key()));
    WAIT(guest.connected());
    State state = example(), view{};
    state.bots = 12;
    state.eventCount = 0;
    auto send = [&] {
        host.publish(state);
        WAIT(guest.receive(view));
        CHECK(view.tick == state.tick);
        checkGrid(view, state);
    };
    send();
    const auto idle = guest.stats().lastSnapshotBytes;
    ++state.tick;
    state.focusOrder = {state.enemies[1].id, 2, focusTicks};
    send();
    CHECK(guest.stats().lastSnapshotBytes == idle + 7); // Five-byte ID, owner and ticks.
    ++state.tick;
    state.focusOrder.owner = 1;
    --state.focusOrder.ticks;
    send();
    guest.submit({});
    WAIT(host.stats().commandsReceived == 1);
    host.input(1);
    std::swap(state.enemies[0], state.enemies[1]); // The marked enemy changes rows.
    state.tick += 3;
    state.focusOrder.ticks = 1;
    send();
    CHECK(guest.stats().deltaSnapshots && view.enemies[0].id == view.focusOrder.target);
    ++state.tick;
    state.enemies[0].hp = 0;
    state.enemies[0].action = EnemyAction::Dead;
    state.focusOrder = {};
    send();
    CHECK(!view.focusOrder.target && !host.stats().encodeFailures);
}

void focusCall() {
    Net host, caller, observer;
    CHECK(host.host(0, {}, true));
    LoopbackHop hop(host.port());
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); caller.poll(); observer.poll(); };
    CHECK(caller.join("127.0.0.1", hop.local.port, host.key()));
    WAIT(caller.connected());
    CHECK(observer.join("127.0.0.1", host.port(), host.key()));
    WAIT(observer.connected());
    const auto map = generateMap(24017);
    Sim sim(map);
    sim.setRoster(host.roster());
    sim.setBots(1);
    auto& s = sim.state;
    auto& enemy = s.enemies[0];
    s.enemyCount = s.remaining = 1;
    s.players[1].pos = map.rooms[0].center;
    enemy.pos = s.players[1].pos + Vec2{3, 0};
    enemy.hp = enemy.maxHp = 2000;
    enemy.action = EnemyAction::Idle;
    enemy.duration = 10;
    CHECK(enemy.id && map.clearSegment(s.players[1].pos, enemy.pos));
    auto publish = [&] {
        host.publish(s);
        CHECK(host.hosting());
        for (auto* peer : {&caller, &observer}) if (peer->connected()) {
            State view{};
            WAIT(peer->receive(view));
            checkGrid(view, s);
        }
    };
    publish();
    auto ping = [&](bool drop) {
        Input press{};
        press.aim = yaw(enemy.pos - s.players[1].pos);
        press.callRoute = true;
        const auto before = host.stats().commandsReceived;
        if (drop) hop.discard(caller, press);
        else caller.submit(press);
        caller.submit({});
        WAIT(host.stats().commandsReceived > before);
        std::array<Input, MaxPlayers> commands{};
        commands[1] = host.input(1);
        CHECK(commands[1].callRoute && !host.input(1).callRoute);
        sim.step(commands);
        CHECK(s.focusOrder.owner == 2 && s.focusOrder.ticks == focusTicks && s.focusOrder.target == enemy.id);
        publish();
    };
    ping(true);
    CHECK(host.stats().recoveredEdges == 1 && !s.grid.calls);
    s.focusOrder.ticks = 1;
    sim.step({});
    CHECK(!s.focusOrder.target);
    publish();
    ping(false);
    caller.close();
    WAIT(host.roster() == 5);
    CHECK(host.takeVacated() == 2);
    sim.setRoster(host.roster());
    CHECK(!s.focusOrder.target && !s.focusOrder.ticks && !s.focusOrder.owner);
    publish();
}

void streetSnapshots() {
    using Kind = StreetKind;
    using Phase = StreetPhase;
    struct Scenario { unsigned seed; Kind kind; std::uint8_t grudge{}; };
    constexpr Scenario cases[]{{24009, Kind::Convoy}, {24003, Kind::Storm}, {24010, Kind::Invasion},
                               {24001, Kind::Vault}, {24017, Kind::Bloom}, {24007, Kind::Hunter},
                               {24007, Kind::Hunter, 2}, {24007, Kind::Hunter, 3}};
    Net host, guest;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); };
    CHECK(guest.join("127.0.0.1", host.port(), host.key()));
    WAIT(guest.connected());
    enum class End { Win, Timeout, Wipe };
    for (auto [seed, kind, grudge] : cases) {
        const auto map = generateMap(seed);
        for (auto end : {End::Win, End::Timeout, End::Wipe}) {
            Sim sim(map);
            sim.setRoster(host.roster());
            auto& s = sim.state;
            auto& job = s.street;
            auto advance = [&](int ticks) { while (ticks-- > 0) sim.step({}); };
            auto send = [&](Phase phase) {
                CHECK(job.phase == phase && job.kind == (phase == Phase::Quiet ? Kind::None : kind));
                const auto before = host.stats().snapshotsSent;
                host.publish(s);
                CHECK(host.hosting() && host.stats().snapshotsSent == before + 1);
                State view{};
                WAIT(guest.receive(view));
                CHECK(view.tick == s.tick && view.phase == s.phase);
                checkGrid(view, s);
                if (phase == Phase::Warning || phase == Phase::Won || phase == Phase::Lost) {
                    const auto cue = phase == Phase::Warning ? Reaction::StreetStart :
                                     phase == Phase::Won ? Reaction::StreetWon : Reaction::StreetLost;
                    CHECK(std::count_if(view.events.begin(), view.events.begin() + view.eventCount,
                        [&](const auto& e) { return e.kind == EventKind::Trigger &&
                                                    e.value == float(cue) && e.id == job.target; }) == 1);
                }
                const auto ack = host.stats().commandsReceived;
                guest.submit({});
                WAIT(host.stats().commandsReceived == ack + 1);
                host.input(1);
            };
            // Place both players at the gate. Sim schedules and starts the
            // job. Script mark deaths before the normal damage/cleanup pass.
            s.phase = RunPhase::Travel;
            s.room = grudge ? 3 : 1;
            s.grudge = grudge;
            s.wave = s.enemyCount = s.remaining = s.reinforcements = s.hazardCount = s.pickupCount = 0;
            s.call = {};
            for (auto& p : s.players) if (p.active) { p.pos = map.rooms[s.room].center; p.invuln = 60; }
            auto retire = [&] {
                auto last = s.enemies.begin() + s.enemyCount;
                auto e = std::find_if(s.enemies.begin(), last, [&](const auto& body) { return body.id == job.target; });
                CHECK(e != last && e->hp > 0);
                e->action = EnemyAction::Dead;
                e->hp = e->phase = 0;
                e->duration = .38f;
                --s.remaining;
                sim.step({});
            };
            sim.step({});
            send(Phase::Warning);
            advance(60);
            send(Phase::Active);
            if (kind == Kind::Convoy || kind == Kind::Invasion) {
                const auto marked = job.target;
                retire();
                if (kind == Kind::Convoy) CHECK(!job.target && job.ticks == 180 && job.pos == job.to);
                else CHECK(job.target && job.target != marked && job.progress == 1);
                send(Phase::Active);
            }
            auto& hero = s.players[0];
            if (end == End::Wipe) {
                for (auto& p : s.players) if (p.active) { p.hp = 0; p.action = Action::Down; }
                sim.step({});
                CHECK(s.phase == RunPhase::Defeat);
            } else if (end == End::Timeout) {
                advance(kind == Kind::Storm ? streetGustTicks : job.ticks);
            } else if (kind == Kind::Convoy || kind == Kind::Vault) {
                hero.pos = job.pos;
                advance(kind == Kind::Convoy ? 1 : 120);
            } else if (kind == Kind::Invasion || kind == Kind::Hunter) {
                retire();
            } else if (kind == Kind::Storm) {
                for (int n = 0; n < 3; ++n) {
                    advance(streetGustTicks - 1);
                    hero.pos = job.pos;
                    sim.step({});
                }
            } else {
                std::array<Input, MaxPlayers> dash{};
                const auto toward = normalized(job.to - job.pos);
                hero.pos = job.pos;
                dash[0].dash = true;
                dash[0].move = toward;
                sim.step(dash);
                CHECK(job.progress == 1);
                advance(35);
                hero.pos = job.to - toward * (streetSporeRadius + .02f);
                sim.step(dash);
            }
            send(end == End::Win ? Phase::Won : Phase::Lost);
            CHECK(s.players[1].scrap == (end == End::Win) && s.players[1].reactor == (end == End::Win));
            CHECK(s.trophies == (end == End::Win ? 1u << (unsigned(kind) - 1) : 0u));
            CHECK(s.vaultRoad == (end == End::Win && kind == Kind::Vault ? s.room + 1 : 0));
            CHECK(s.grudge == (end == End::Timeout && kind == Kind::Hunter && grudge < 3 ? grudge + 1 : 0));
            if (end != End::Wipe) {
                advance(120);
                send(Phase::Quiet);
            }
        }
    }
    CHECK(!host.stats().encodeFailures && guest.stats().deltaSnapshots && !guest.stats().droppedEvents);
    std::cout << "Streets: six jobs, delivery, timeout, wipe, rewards, hunter rematches and expiry.\n";
}

void lateSiegeJoin() {
    Net host, leader, late;
    CHECK(host.host(0, {}, true, true));
    LoopbackHop hop(host.port());
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); leader.poll(); late.poll(); };
    CHECK(leader.join("127.0.0.1", hop.local.port, host.key()));
    WAIT(leader.connected());
    constexpr auto seed = 5u; // The ordinary fifth district would be a roaming hunt.
    const auto district = generateMap(districtSeed(seed, 4));
    Sim sim(district, Diver::Vesper, false, 4, seed);
    sim.setRemoteRoster(host.roster());
    auto& s = sim.state;
    s.phase = RunPhase::Victory;
    s.room = RoomCount - 1;
    s.grid.taken = 8;
    s.grid.relays = 3;
    s.eventCount = 0;
    host.publish(s);
    State early{}, newer{};
    WAIT(leader.receive(early));
    CHECK(blackoutWon(early));
    Map ark{};
    CHECK(sim.enterArcology(ark));
    hop.dropServer = true;
    host.publish(s);
    WAIT(!hop.dropServer);
    CHECK(!leader.receive(early));
    CHECK(late.join("127.0.0.1", host.port(), host.key(), Diver::Sable));
    WAIT(late.connected());
    sim.setRemoteRoster(host.roster(), 0, host.party(), host.alternates());
    host.publish(s);
    WAIT(leader.receive(early));
    WAIT(late.receive(newer));
    CHECK(early.siege && newer.siege && newer.bossForm == BossForm::Guardian);
    CHECK(newer.depth == 5 && leader.epoch() == late.epoch() && late.slot() == 1);
    checkGrid(early, s);
    checkGrid(newer, s);
    CHECK(!host.stats().encodeFailures && !late.stats().deltaSnapshots);
}

void emptyBeforeCompanion() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); };
    const auto map = generateMap(24017);
    Sim sim(map);
    sim.setRoster(5);
    sim.setBots(2);
    sim.setRoster(1);
    const auto& s = sim.state;
    CHECK(s.bots == 10 && !s.players[2].active);
    const auto veteran = s.players[1];
    host.publish(s);
    CHECK(guest.join("127.0.0.1", host.port(), host.key(), Diver::Sable));
    WAIT(guest.connected());
    CHECK(guest.slot() == 2 && host.roster() == 5 && !guest.resumed());
    sim.setRoster(host.roster(), 0, host.party(), host.alternates());
    host.publish(s);
    State view{};
    WAIT(guest.receive(view));
    checkGrid(view, s);
    CHECK(view.bots == 10 && view.players[1].diver == veteran.diver && view.players[2].diver == Diver::Sable);
    CHECK(!host.stats().encodeFailures && !host.stats().rejected);
}

void companionHandoff() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); };
    State state = example(), view{};
    state.phase = RunPhase::Choice;
    state.bots = 14;
    state.players[1].mutation = Mutation::Foundry;
    state.players[1].scrap = 99;
    state.eventCount = 0;
    host.publish(state);
    auto join = [&](bool returning) {
        CHECK(guest.join("127.0.0.1", host.port(), host.key(), Diver::Sable));
        WAIT(guest.connected());
        CHECK(guest.slot() == 1 && guest.roster() == 3 && host.roster() == 3);
        CHECK(guest.resumed() == returning && host.takeResumed() == (returning ? 2 : 0));
    };
    auto leave = [&] {
        guest.close();
        WAIT(host.roster() == 1);
        CHECK(host.takeVacated() == 2);
    };
    join(false);
    // Hello reached the host ahead of its simulation tick. No bot offer,
    // gameplay control or reusable ownership should escape that interval.
    host.publish(state);
    Input premature;
    premature.dash = true;
    guest.submit(premature);
    WAIT(host.stats().commandsReceived == 1);
    CHECK(!host.input(1).dash && !host.stats().snapshotsSent && !guest.receive(view));
    leave();
    join(false);
    state.bots = 12;
    auto& player = state.players[1];
    player = {};
    player.diver = host.party()[1];
    player.active = player.choosing = true;
    host.publish(state);
    WAIT(guest.receive(view));
    checkGrid(view, state);
    CHECK(view.players[1].diver == Diver::Sable && !view.players[1].scrap && !host.input(1).dash);
    Input click;
    click.choice = 1;
    click.deal = 2;
    guest.submit(click);
    WAIT(host.stats().commandsReceived == 2);
    const auto accepted = host.input(1);
    CHECK(accepted.choice == 1 && accepted.deal == 2);
    leave();
    player.active = false; // A live human claim remains vacant.
    host.publish(state);
    join(true);
    player.active = true;
    player.scrap = 12;
    host.publish(state);
    WAIT(guest.receive(view));
    checkGrid(view, state);
    // If an authority does reassign the seat, a stale human claim can
    // never turn the companion into a "resumed" player.
    leave();
    state.bots = 14;
    host.publish(state);
    join(false);
    CHECK(!host.stats().encodeFailures && !host.stats().rejected);
}

// With all four bodies active the entire time, admit three real guests,
// settle their purchases in Sim, rejoin and open the optional district.
void fullCompanionCrew(bool advanced) {
    Net host;
    std::array<Net, MaxPlayers - 1> guests;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); for (auto& guest : guests) guest.poll(); };
    const auto map = generateMap(24017);
    Sim sim(map);
    auto& state = sim.state;
    sim.setBots(3);
    state.eventCount = 0;
    auto purchase = [advanced](int slot) { return advanced ? std::array{0, 4, 6, 5}[slot] : slot; };
    auto publish = [&](bool purchases = false) {
        host.publish(state);
        CHECK(host.hosting());
        for (auto& guest : guests) if (guest.connected()) {
            State view{};
            WAIT(guest.receive(view));
            CHECK(guest.roster() == host.roster() && !(guest.roster() & view.bots));
            CHECK(view.tick == state.tick && view.phase == state.phase);
            checkGrid(view, state);
            unsigned receipts = 0;
            for (int index = 0; index < view.eventCount; ++index) {
                const auto& e = view.events[index];
                if (e.kind != EventKind::Trigger || e.value != float(Reaction::Market)) continue;
                CHECK(e.slot > 0 && e.slot < MaxPlayers && !(receipts & (1u << e.slot)));
                const auto item = unsigned(purchase(e.slot));
                CHECK(item == 6 ? e.id >= 6 && e.id <= 8 : e.id == item);
                receipts |= 1u << e.slot;
            }
            CHECK(receipts == (purchases ? 14u : 0u));
        }
    };
    publish();
    CHECK(state.bots == 14 && host.roster() == 1);
    for (int i = 1; i < MaxPlayers; ++i) {
        auto& guest = guests[i - 1];
        auto& old = state.players[i];
        old.scrap = 99;
        old.reactor = 3;
        old.pact = true;
        old.fused = true;
        old.linkTicks = linkWindowTicks;
        old.mutation = diverMod(old.diver, false);
        CHECK(guest.join("127.0.0.1", host.port(), host.key(), mixed[i], false, swaps[i]));
        WAIT(guest.connected());
        CHECK(guest.slot() == i && !guest.resumed());
        auto sent = host.stats().snapshotsSent;
        host.publish(state); // A stale copy precedes the roster application.
        CHECK(host.stats().snapshotsSent == sent);
        sim.setRoster(host.roster(), 0, host.party(), host.alternates());
        CHECK((host.roster() | state.bots) == 15 && !(host.roster() & state.bots));
        CHECK(old.active && old.diver == mixed[i] && old.tune == swaps[i]);
        CHECK(!old.scrap && !old.reactor && !old.pact && !old.fused && !old.linkTicks &&
              old.mutation == Mutation::None);
        publish();
    }
    CHECK(!state.bots && host.roster() == 15);
    for (bool market : {false, true}) {
        // Script the sector boundary. The actual decisions, deductions and
        // retransmission handling run through the ordinary guest and Sim APIs.
        state.phase = RunPhase::Choice;
        state.room = market ? 3 : 0;
        state.grid.choiceTicks = 1800;
        if (advanced && market) {
            state.trophies = 63;
            state.vaultRoad = 4;
            state.grudge = 3;
        }
        for (auto& p : state.players) {
            p.choosing = true;
            p.level = state.room + 1;
            p.scrap = 9;
            p.choices = {Boon::Adrenaline, Boon::Longwave, Boon::HighVoltage};
        }
        publish();
        const auto before = host.stats().commandsReceived;
        for (auto& guest : guests) {
            Input click{};
            click.choice = market ? 1 : 0;
            click.deal = market ? std::uint8_t(purchase(guest.slot())) : 1;
            guest.submit(click);
            guest.submit({});
        }
        WAIT(host.stats().commandsReceived == before + 2 * guests.size());
        std::array<Input, MaxPlayers> commands{};
        for (int i = 1; i < MaxPlayers; ++i) {
            commands[i] = host.input(i);
            CHECK(commands[i].choice == int(market) && commands[i].deal == (market ? purchase(i) : 1));
            const auto next = host.input(i);
            CHECK(next.choice == -1 && !next.deal);
        }
        sim.step(commands);
        publish(market);
        for (int i = 1; i < MaxPlayers; ++i) {
            const auto& p = state.players[i];
            const auto deal = market ? purchase(i) : 0;
            CHECK(p.mutation == diverMod(p.diver, deal != 4));
            CHECK(!p.choosing && p.scrap == 9 - tradeSpec(deal).cost);
            CHECK(p.pact == (deal == 3) && p.reactor == (deal == 1));
            if (deal != 6) CHECK(p.fused == (deal == 5));
        }
        if (market && !advanced) CHECK(state.players[2].ultimate == 100 && state.players[2].shield >= 45);
    }
    auto& returning = guests.back();
    returning.close();
    WAIT(host.roster() == 7);
    CHECK(host.takeVacated() == 8);
    sim.setRoster(host.roster(), 0, host.party(), host.alternates());
    CHECK(!state.players[3].active && !state.bots);
    publish();
    CHECK(returning.join("127.0.0.1", host.port(), host.key(), Diver::Vesper));
    WAIT(returning.connected());
    const auto resumed = host.takeResumed();
    CHECK(resumed == 8 && returning.resumed() && returning.slot() == 3);
    sim.setRoster(host.roster(), resumed, host.party(), host.alternates());
    CHECK(state.players[3].pact == !advanced && state.players[3].fused == advanced);
    CHECK(state.players[3].diver == Diver::Sable);
    publish();

    state.depth = 4;
    state.seed = districtSeed(state.runSeed, state.depth);
    state.bossForm = districtBoss(state.runSeed, state.depth);
    state.tyrant = expeditionTyrant(state.runSeed, state.depth);
    state.room = RoomCount - 1;
    state.grid = {};
    state.grid.taken = 8;
    state.grid.relays = 3;
    state.phase = RunPhase::Victory;
    state.players[0].choosing = false;
    state.eventCount = 0;
    publish();
    Input onward;
    onward.proceed = true;
    onward.deal = 1;
    returning.submit(onward);
    Input vote;
    WAIT((vote = host.input(3)).proceed);
    CHECK(vote.deal == 1 && !host.input(3).proceed);
    Map ark{};
    CHECK(sim.enterArcology(ark));
    publish();
    CHECK(state.siege && state.depth == 5 && state.tyrant != Tyrant::None);
    CHECK(state.players[1].reactor == !advanced && state.players[1].scrap == 9 - tradeSpec(purchase(1)).cost);
    CHECK(!state.players[3].pact && state.players[3].mutation == Mutation::Ricochet);
    CHECK(state.players[3].fused == advanced);
    if (advanced) CHECK(state.trophies == 63 && state.grudge == 3 && !state.vaultRoad);

    // Advance the simulation clock to either side of the one-minute cap.
    // A companion can fill the hole only after the return claim expires.
    auto& expired = guests[1];
    expired.close();
    WAIT(host.roster() == 11);
    CHECK(host.takeVacated() == 4);
    sim.setRoster(host.roster(), 0, host.party(), host.alternates());
    state.phase = RunPhase::Choice;
    state.grid.choiceTicks = 1800;
    state.players[0].choosing = true;
    state.tick += guestReservationTicks - 2;
    sim.step({});
    CHECK(!state.players[2].active && !state.bots);
    publish();
    sim.step({});
    CHECK(state.players[2].active && state.bots == 4);
    publish();
    CHECK(expired.join("127.0.0.1", host.port(), host.key(), Diver::Vesper));
    WAIT(expired.connected());
    CHECK(expired.slot() == 2 && !expired.resumed() && !host.takeResumed());
    sim.setRoster(host.roster(), 0, host.party(), host.alternates());
    CHECK(!state.bots && state.players[2].diver == Diver::Vesper);
    publish();
    CHECK(!host.stats().rejected && !host.stats().encodeFailures);
    std::cout << "Overdrive: three human handoffs, market " << (advanced ? "4-6" : "1-3")
              << ", clean rejoin and Ark.\n";
}

// Saturate a dedicated run with all four offers, including slot zero. Lose
// a slice of the keyframe and of its all-spawn delta on the observed link.
void packetLimits() {
    Net host;
    std::array<Net, MaxPlayers> guests;
    CHECK(host.host(0, {}, true, true));
    LoopbackHop hop(host.port());
    auto& viewer = guests[1];
    auto pump = [&] {
        hop.pump();
        host.poll();
        hop.pump();
        for (auto& guest : guests) guest.poll();
    };
    for (auto& guest : guests) {
        CHECK(guest.join("127.0.0.1", &guest == &viewer ? hop.local.port : host.port(), host.key()));
        WAIT(guest.connected());
    }
    CHECK(host.roster() == 15 && viewer.slot() == 1);
    auto state = example();
    State received{};
    state.enemyCount = MaxEnemies; state.hazardCount = MaxHazards;
    state.pickupCount = MaxPickups; state.eventCount = MaxEvents;
    // Use every sparse field, long IDs and distinct endpoints to exercise the
    // raw frame limit, irrespective of how well the resulting packet compresses.
    constexpr std::uint32_t baseId = 0xF0000000u;
    state.phase = RunPhase::Choice;
    state.depth = 0xFFFFFFFFu;
    state.kills = std::numeric_limits<int>::max();
    state.grid = {0xFFFFFFFFu, 15, Drive::Vortex, false, 0, 0, 1800, rallyDuration, maxTraceTicks};
    state.difficulty = Difficulty::InsaneIII;
    state.call = {CallPhase::Calling, baseId, BanditCall::duration, 180};
    state.reinforcements = 1240 + 180;
    state.bossForm = BossForm::Guardian;
    state.tyrant = Tyrant::Mimic;
    state.street = {StreetKind::Convoy, StreetPhase::Active, 65535, 65535, 65534, baseId, {1, 2}, {3, 4}};
    state.grudge = 3;
    state.vaultRoad = 4;
    state.trophies = 63;
    for (auto& player : state.players) {
        maxRanks(player);
        player.choosing = player.redrawn = true;
        player.afflictions.fill(10);
        player.trait = player.shield = 100;
        player.tempo = 10;
        player.focus = player.renown = baseId;
        player.level = player.kills = std::numeric_limits<int>::max();
        player.mutation = diverMod(player.diver, player.diver == Diver::Rook);
        player.scrap = 99;
        player.reactor = 3;
        player.pact = true;
        player.fused = true;
        player.linkTicks = linkWindowTicks;
        player.pinTicks = 65535;
        player.pin = {29.991f, -3.752f};
    }
    for (int i = 0; i < MaxEnemies; ++i) {
        auto& enemy = state.enemies[i];
        if (i < 3) {
            enemy.kind = EnemyKind::Boss;
            enemy.bossForm = state.bossForm;
        }
        enemy.id = baseId + 100 + i; enemy.hp = 123.f + i; enemy.maxHp = 500;
        enemy.vel = {1, 2}; enemy.phase = .4f; enemy.duration = .8f; enemy.hurt = .2f;
        enemy.burning = 2; enemy.corrupted = 3; enemy.pattern = 1;
    }
    for (int i = 0; i < MaxHazards; ++i) {
        auto& hazard = state.hazards[i];
        hazard.id = baseId + 500 + i; hazard.to = {7, 8}; hazard.vel = {1, 2};
    }
    for (int i = 0; i < MaxPickups; ++i) state.pickups[i].id = baseId + 800 + i;
    for (int i = 0; i < MaxEvents; ++i)
        state.events[i] = {EventKind::Trigger, Element::Arc, {1, 2}, {9, 4},
                           float(i % int(Reaction::Count)), i % MaxPlayers, baseId + 900 + i};
    hop.dropServer = true;
    host.publish(state);
    WAIT(viewer.receive(received));
    CHECK(!hop.dropServer && viewer.stats().repairedSnapshots == 1);
    CHECK(received.enemyCount == MaxEnemies && received.enemies.back().id == baseId + 100 + MaxEnemies - 1);
    CHECK(received.call.strength == 180 && received.reinforcements == 1420);
    CHECK(received.bossForm == state.bossForm);
    for (int i = 0; i < 3; ++i)
        CHECK(received.enemies[i].kind == EnemyKind::Boss && received.enemies[i].bossForm == state.bossForm);
    CHECK(received.hazardCount == MaxHazards && received.hazards.back().id == baseId + 500 + MaxHazards - 1);
    CHECK(received.pickupCount == MaxPickups && received.pickups.back().id == baseId + 800 + MaxPickups - 1);
    CHECK(received.eventCount == MaxEvents && received.events.back().id == baseId + 900 + MaxEvents - 1);
    for (int i = 0; i < MaxEvents; ++i) CHECK(received.events[i].value == state.events[i].value);
    CHECK(received.players[3].diver == Diver::Sable && received.players[3].charge == 3);
    checkGrid(received, state);
    CHECK(host.stats().maxSnapshotBytes <= 16 * 1024);
    const auto keyframeBytes = viewer.stats().lastSnapshotBytes;
    CHECK(viewer.stats().droppedEvents == 0);
    CHECK(host.stats().maxEnemies == MaxEnemies && host.stats().maxHazards == MaxHazards);
    CHECK(host.stats().maxEvents == MaxEvents && host.stats().oversizedSnapshots > 0);
    CHECK(host.stats().maxSnapshotBytes > host.stats().maxPacketBytes);
    CHECK(host.stats().lastPacketBytes == viewer.stats().lastPacketBytes);
    CHECK(host.stats().protectedSnapshots == MaxPlayers);

    // The largest enemy encoding is a delta in which every row needs both
    // a new-spawn marker and a full body. Keep every other prefix saturated.
    viewer.submit({});
    WAIT(host.stats().commandsReceived == 1);
    host.input(viewer.slot());
    state.tick += 3;
    --state.street.ticks;
    --state.players[3].pinTicks;
    --state.players[2].linkTicks;
    state.players[2].pact = false;
    state.players[1].reactor = 2;
    for (auto& enemy : state.enemies) enemy.id += 1000;
    hop.dropServer = true;
    host.publish(state);
    WAIT(viewer.receive(received));
    CHECK(!hop.dropServer && viewer.stats().repairedSnapshots == 2 && viewer.stats().deltaSnapshots == 1);
    CHECK(hop.largest <= ENET_HOST_DEFAULT_MTU && !host.stats().rejected);
    CHECK(viewer.stats().lastSnapshotBytes == keyframeBytes + MaxEnemies);
    // These small serials use one byte. At most four more bytes each for
    // four ACKs, four offers and the baseline must still fit before packing.
    constexpr auto extraBytes = 4 * (2 * MaxPlayers + 1);
    CHECK(viewer.stats().lastSnapshotBytes + extraBytes <= 16 * 1024);
    CHECK(received.enemies.back().id == state.enemies.back().id && received.eventCount == MaxEvents);
    for (int i = 0; i < MaxEvents; ++i) CHECK(received.events[i].id == state.events[i].id);
    CHECK(!viewer.stats().droppedEvents && !host.stats().encodeFailures);
    checkGrid(received, state);
    const auto offerBytes = viewer.stats().lastSnapshotBytes;
    // Combat trades the offer serials for a five-byte focus ID. Keep all
    // entity prefixes, long counters and fresh cues at maximum load.
    viewer.submit({});
    WAIT(host.stats().commandsReceived == 2);
    host.input(viewer.slot());
    state.tick += 3;
    state.phase = RunPhase::Combat;
    state.grid.choiceTicks = 0;
    for (auto& e : state.enemies) e.id += 1000;
    state.focusOrder = {state.enemies.back().id, 4, focusTicks};
    hop.dropServer = true;
    host.publish(state);
    WAIT(viewer.receive(received));
    CHECK(!hop.dropServer && viewer.stats().repairedSnapshots == 3 && viewer.stats().deltaSnapshots == 2);
    CHECK(received.eventCount == MaxEvents && !viewer.stats().droppedEvents);
    CHECK(viewer.stats().lastSnapshotBytes + 4 * (MaxPlayers + 1) <= 16 * 1024);
    checkGrid(received, state);
    std::cout << "Frame limits: " << keyframeBytes << " keyframe bytes, " << offerBytes
              << " offer delta bytes, " << viewer.stats().lastSnapshotBytes
              << " combat delta bytes, largest UDP payload " << hop.largest << ", all repaired.\n";
}

// A scripted authority isolates the transport from map generation and raid balance.
void raidChannel() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    LoopbackHop hop(host.port());
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key()));
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    WAIT(guest.connected());
    State state{}, view{};
    state.seed = state.runSeed = 24017;
    state.tick = 3000;
    state.room = RoomCount - 1;
    state.phase = RunPhase::Travel;
    state.grid = {heatInterval(state.difficulty) - crewHoldTicks, 0b0101, Drive::Graft};
    state.grid.rallyTicks = rallyDuration;
    state.grid.traceTicks = static_cast<std::uint16_t>(heatInterval(state.difficulty) - 1);
    auto receive = [&] {
        WAIT(guest.receive(view));
        CHECK(view.tick == state.tick && view.phase == state.phase);
        checkGrid(view, state);
    };
    // A bare world fits below the compression threshold. Populate the actors
    // for the remaining frames to exercise the packed path as well.
    host.publish(state);
    receive();
    CHECK(siteOpen(view) && guest.stats().lastSnapshotBytes == guest.stats().lastPacketBytes);
    state.players[0].active = state.players[1].active = true;

    Input hold{}, cast{};
    hold.interact = true;
    cast.cast = true;
    cast.aim = .75f;
    // A short tap can still open a cache. Once a channel is active, an
    // older action buffered before release cannot finish the crew hold.
    auto released = [&](Input press) {
        const auto before = host.stats().commandsReceived;
        guest.submit(press);
        WAIT(host.stats().commandsReceived == before + 1);
        guest.submit({});
        WAIT(host.stats().commandsReceived == before + 2);
        return host.input(guest.slot());
    };
    CHECK(released(hold).interact);
    state.tick += 3;
    state.grid.operatorSlot = 2;
    state.grid.hold = crewHoldTicks - 1;
    host.publish(state);
    receive();
    Input dash = hold;
    dash.dash = true;
    const auto interrupted = released(dash);
    CHECK(interrupted.dash && !interrupted.interact);
    state.grid.hold = state.grid.operatorSlot = 0;
    state.tick += 3;
    host.publish(state);
    receive();

    // A recovered, older cast must keep its aim without interrupting E/B.
    const auto start = Clock::now();
    for (int i = 1; i <= crewHoldTicks; ++i) {
        std::this_thread::sleep_until(start + std::chrono::microseconds(i * 1'000'000LL / 60));
        if (i >= 8 && i <= 10) hop.discard(guest, hold);
        else {
            if (i == 1) hop.discard(guest, cast);
            const auto before = host.stats().commandsReceived;
            guest.submit(hold);
            if (i == 1) wait([&] { return host.stats().recoveredEdges == 1; },
                             [&] { hop.pump(); host.poll(); }, "recover cast during hold");
            else WAIT(host.stats().commandsReceived == before + 1);
        }
        const auto command = host.input(guest.slot());
        CHECK(command.interact && command.cast == (i == 1));
        if (command.cast) CHECK(approxEqual(command.aim, cast.aim));
        ++state.tick;
        ++state.grid.ticks;
        --state.grid.rallyTicks;
        ++state.grid.hold;
        state.grid.operatorSlot = static_cast<std::uint8_t>(guest.slot() + 1);
        if (state.grid.hold < crewHoldTicks) {
            host.publish(state);
            if (i % 3 == 0) receive();
        }
    }
    CHECK(state.grid.hold == crewHoldTicks && view.grid.hold == crewHoldTicks - 3 && view.grid.operatorSlot == 2);
    CHECK(guest.stats().lastPacketBytes < guest.stats().lastSnapshotBytes);

    // Drop the transition on tick ninety. A delta against the last travel frame
    // must still restore the raid and replay its start cue exactly once.
    const auto drive = routeDrive(state, state.room - 1);
    state.grid.hold = state.grid.operatorSlot = 0;
    state.grid.rallyTicks = 0;
    ++state.grid.traceTicks;
    state.grid.raid = true;
    state.phase = RunPhase::Combat;
    state.enemyCount = 1;
    state.enemies[0].id = 101;
    state.eventCount = 2;
    state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, float(Reaction::Overload), 0, unsigned(heatLevel(state))};
    state.events[1] = {EventKind::Trigger, Element::Arc, {}, {}, float(Reaction::RaidStart),
                       guest.slot(), static_cast<std::uint32_t>(drive)};
    hop.dropServer = true;
    host.publish(state);
    hop.drain(host, false);
    CHECK(!hop.dropServer && !guest.receive(view));
    state.tick += 3;
    state.grid.ticks += 3;
    state.grid.traceTicks += 3;
    state.eventCount = 0;
    host.publish(state);
    receive();
    CHECK(view.grid.raid && guest.stats().deltaSnapshots > 0 && !hasDrive(view, drive));
    CHECK(!view.grid.rallyTicks && heatLevel(view) == 3);
    CHECK(view.eventCount == 2 && view.events[0].kind == EventKind::Trigger && view.events[1].kind == EventKind::Trigger);
    CHECK(view.events[0].value == float(Reaction::Overload) && view.events[0].id == unsigned(heatLevel(view)));
    CHECK(view.events[1].value == float(Reaction::RaidStart) && view.events[1].id == unsigned(drive));

    ++state.tick;
    ++state.grid.ticks;
    state.grid.raid = false;
    state.grid.taken |= static_cast<std::uint8_t>(1u << (state.room - 1));
    state.phase = RunPhase::Travel;
    state.enemyCount = 0;
    state.eventCount = 1;
    state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, float(Reaction::DriveWon), guest.slot(), unsigned(drive)};
    host.publish(state);
    receive();
    CHECK(!siteOpen(view) && hasDrive(view, drive) && !guest.stats().droppedEvents);
    CHECK(view.eventCount == 1 && view.events[0].kind == EventKind::Trigger);
    CHECK(view.events[0].value == float(Reaction::DriveWon) && view.events[0].id == unsigned(drive));
    std::cout << "Raid: held interact for 90 ticks through input loss, recovered the raid and installed its drive.\n";
}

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
    state.grid.choiceTicks = 1800;
    auto& p = state.players[1];
    p.choosing = true;
    p.risk = -1;
    constexpr std::array<std::int8_t, 7> picks{redrawChoice, 5, 0, 4, 1, 3, 2};
    constexpr std::array<std::uint8_t, 7> deals{0, 1, 2, 3, 4, 5, 6};
    int accepted = 0, issued = 0, acceptedAt = -1, clickedAt = -1;
    bool repeated = false;
    hop.fixedRtt = true;
    for (hop.tick = 1; hop.tick <= 270; ++hop.tick) {
        const int t = hop.tick;
        hop.forward();
        pump();
        Input intent{};
        if (guest.receive(view) && view.players[1].choosing && issued == accepted && issued < int(picks.size()) &&
            (acceptedAt < 0 || t > acceptedAt + 3) &&
            view.room == state.room && view.wave == state.wave && view.seed == state.seed &&
            view.players[1].choices == p.choices && view.tick + 12 >= state.tick) {
            CHECK(view.players[1].redrawn == p.redrawn);
            CHECK(view.grid.choiceTicks == state.grid.choiceTicks + state.tick - view.tick);
            if (issued == 1 && !repeated) {
                // A second redraw must leave the replacement hand selectable.
                intent.choice = redrawChoice;
                repeated = true;
            } else {
                intent.deal = deals[issued];
                intent.choice = picks[issued++];
                clickedAt = t;
                hop.blackoutUntil = t + 7;
            }
        }
        if (clickedAt > 0 && t == clickedAt + 1) {
            // A second click while the first is lost cannot change its price.
            intent.choice = 2;
            intent.deal = 3;
        }
        const int dropped = hop.dropped;
        guest.submit(intent);
        hop.drain(guest);
        if (t < hop.blackoutUntil) CHECK(hop.dropped > dropped);
        pump();
        const auto input = host.input(1);
        if (input.choice >= 0) {
            CHECK(accepted < issued && input.choice == picks[accepted]);
            CHECK(input.deal == deals[accepted]);
            CHECK(t - clickedAt >= 18 && t - clickedAt < 26);
            ++accepted;
            acceptedAt = t;
        } else CHECK(!input.deal);
        // Let a few redundant copies arrive before closing each offer.
        // Then change just one part of the identity while retries are in flight.
        if (t == acceptedAt + 3 && acceptedAt > 0) {
            switch (accepted) {
            case 1:
                p.redrawn = true;
                p.choices = {Boon::Aftershock, Boon::Carapace, Boon::Echo};
                hop.dropServer = true; // Lose the first snapshot of the new hand too.
                break;
            case 2: ++state.room; break;
            case 3: ++state.wave; break;
            case 4: std::swap(p.choices[0], p.choices[1]); break;
            case 5: ++state.seed; state.tick = 0; p.redrawn = false; break;
            case 6: ++state.room; break;
            default: p.choosing = false; state.phase = RunPhase::Travel; break;
            }
        }
        ++state.tick;
        --state.grid.choiceTicks;
        host.publish(state);
        hop.drain(host, false);
        CHECK(!hop.dropServer);
        pump();
    }
    CHECK(repeated && issued == int(picks.size()) && accepted == issued && hop.dropped >= 7 * issued);
    CHECK(host.hosting() && guest.connected() && !view.players[1].choosing);
    CHECK(host.stats().rejected == 0 && guest.stats().rejected == 0);
    std::cout << "Offers: redraw and six exact card/deal pairs at 350 ms RTT, seven upstream ticks lost per click, "
              << "first new hand lost, no leakage.\n";
}

// Start in a draft so the real simulation deals the joining seat its first
// hand. A dedicated guest alone pauses the timer. A local host keeps it live.
void redrawReconnect(bool dedicated) {
    Net host, guest;
    CHECK(host.host(0, {}, true, dedicated));
    const auto map = generateMap(24017);
    Sim sim(map);
    if (dedicated) sim.setRemoteRoster(0);
    auto& state = sim.state;
    state.phase = RunPhase::Choice;
    state.grid.choiceTicks = 81;
    const int seat = dedicated ? 0 : 1;
    auto pump = [&] { host.poll(); guest.poll(); };
    auto roster = [&](std::uint8_t resumed) {
        if (dedicated) sim.setRemoteRoster(host.roster(), resumed, host.party(), host.alternates());
        else sim.setRoster(host.roster(), resumed, host.party(), host.alternates());
        host.publish(state);
    };
    State view{};
    auto join = [&](bool returning) {
        CHECK(guest.join("127.0.0.1", host.port(), host.key()));
        WAIT(guest.connected());
        CHECK(guest.slot() == seat && guest.resumed() == returning);
        const auto resumed = host.takeResumed();
        CHECK(resumed == (returning ? 1 << seat : 0));
        roster(resumed);
        WAIT(guest.receive(view));
        CHECK(view.phase == RunPhase::Choice && view.players[seat].choosing);
        checkGrid(view, state);
    };
    auto click = [&](std::int8_t choice) {
        const auto before = host.stats().commandsReceived;
        Input intent{};
        intent.choice = choice;
        guest.submit(intent);
        WAIT(host.stats().commandsReceived == before + 1);
        const auto input = host.input(seat);
        CHECK(host.input(seat).choice == -1);
        return input;
    };

    join(false);
    const auto first = view.players[seat].choices;
    CHECK(!view.players[seat].redrawn);
    std::array<Input, MaxPlayers> inputs{};
    inputs[seat] = click(redrawChoice);
    CHECK(inputs[seat].choice == redrawChoice);
    sim.step(inputs);
    host.publish(state);
    WAIT(guest.stats().snapshotsReceived == 2);
    CHECK(click(1).choice == -1); // Poll saw the new offer, the caller still has the old one.
    CHECK(guest.receive(view));
    const auto hand = view.players[seat].choices;
    for (const auto card : hand) CHECK(std::find(first.begin(), first.end(), card) == first.end());
    CHECK(view.room == 0 && view.players[seat].choosing && view.players[seat].redrawn);
    CHECK(view.grid.choiceTicks == (dedicated ? 81 : 80) && !view.players[seat].boons);
    CHECK(click(redrawChoice).choice == -1);

    guest.close();
    WAIT(!(host.roster() & (1 << seat)));
    CHECK(host.takeVacated() == (1 << seat));
    roster(0);
    join(true);
    CHECK(view.players[seat].redrawn && view.players[seat].choices == hand);
    CHECK(view.grid.choiceTicks == (dedicated ? 81 : 80));
    CHECK(click(redrawChoice).choice == -1);
    inputs[seat] = click(5);
    CHECK(inputs[seat].choice == 5);
    sim.step(inputs);
    host.publish(state);
    WAIT(guest.receive(view));
    CHECK(!view.players[seat].choosing && view.players[seat].redrawn);
    CHECK(view.players[seat].risk == cardRisk(hand, 2) && view.players[seat].boons == (1u << unsigned(hand[2])));
    CHECK(!host.stats().rejected && !guest.stats().rejected);
}

// Use a loopback ENet peer so this exercises the authority independently of
// Net::submit, which normally filters out spent redraws and stale offers.
void offerAuthority() {
    Net host;
    CHECK(host.host(0, {}, true));
    constexpr std::uint32_t revision = NetProtocol;
    ENetAddress address{ENET_HOST_TO_NET_32(0x7F000001u), host.port()};
    std::unique_ptr<ENetHost, decltype(&enet_host_destroy)> client(
        enet_host_create(nullptr, 1, 3, 0, 0), enet_host_destroy);
    CHECK(client);
    client->checksum = enet_crc32;
    bool connected = false, disconnected = false;
    auto pump = [&] {
        host.poll();
        ENetEvent event{};
        while (enet_host_service(client.get(), &event, 0) > 0) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) connected = true;
            if (event.type == ENET_EVENT_TYPE_DISCONNECT) { connected = false; disconnected = true; }
            if (event.type == ENET_EVENT_TYPE_RECEIVE) enet_packet_destroy(event.packet);
        }
    };
    CHECK(enet_host_connect(client.get(), &address, 3, revision - 1));
    WAIT(disconnected);
    CHECK(host.roster() == 1 && host.stats().rejected == 1 && !host.takeVacated());
    auto* peer = enet_host_connect(client.get(), &address, 3, revision);
    CHECK(peer);
    WAIT(connected);
    std::vector<std::uint8_t> bytes;
    auto word = [&](std::uint32_t n) {
        for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
    };
    auto send = [&](std::uint8_t channel) {
        auto* packet = enet_packet_create(bytes.data(), bytes.size(), ENET_PACKET_FLAG_RELIABLE);
        CHECK(packet && enet_peer_send(peer, channel, packet) == 0);
        enet_host_flush(client.get());
        bytes.clear();
    };
    word(revision);
    bytes.push_back(0); // Hello
#ifdef ML_GAME_BUILD
    word(ML_GAME_BUILD);
#else
    word(0);
#endif
    bytes.insert(bytes.end(), 18, 0); // No return claim, default diver and kit.
    bytes.insert(bytes.end(), host.key().begin(), host.key().end());
    auto hello = bytes;
    send(0);
    WAIT(host.roster() == 3);
    auto state = example();
    state.phase = RunPhase::Choice;
    state.grid.choiceTicks = 600;
    host.publish(state);
    std::uint32_t sequence = 0;
    auto click = [&](std::uint8_t offer, std::int8_t choice, std::uint8_t deal = 0) {
        word(revision);
        bytes.push_back(2); // Command
        word(host.epoch()); word(++sequence); word(state.tick); word(offer);
        // Neutral movement, yaw, buttons and element. Choice is offset by one.
        bytes.insert(bytes.end(), {0, 128, 0, 128, 0, 128, 0, static_cast<std::uint8_t>(deal << 3),
                                  static_cast<std::uint8_t>(choice + 1), offer});
        send(2);
        WAIT(host.stats().commandsReceived == sequence);
        const auto picked = host.input(1);
        CHECK(picked.deal == (picked.choice < 0 ? 0 : deal));
        return picked.choice;
    };
    CHECK(click(1, redrawChoice) == redrawChoice);
    state.players[1].redrawn = true; // Even identical cards must open a new offer.
    host.publish(state);
    CHECK(host.stats().snapshotsSent == 2);
    CHECK(click(1, 2, 4) == -1 && click(1, redrawChoice) == -1);
    CHECK(click(2, redrawChoice) == -1);
    CHECK(click(2, 4, 5) == 4 && click(2, 0, 6) == -1);
    CHECK(host.roster() == 3 && host.stats().rejected == 1);

    // A lost connection without a return ticket cannot hold a result screen.
    enet_peer_disconnect_now(peer, 0);
    WAIT(host.roster() == 1);
    CHECK(!host.awaitingResume() && host.takeVacated() == 2);
    // A nonempty ticket disqualified by the protocol cannot hold a result.
    struct Malformed { std::uint8_t buttons, selection, card; };
    constexpr Malformed malformed[]{
        {0, 4, 0},     // Missing route pulse.
        {32, 128, 0},  // Reserved selection bit.
        {32, 8, 0},    // Orphan purchase.
        {128, 8, 0},   // Missing proceed pulse.
        {160, 8, 1},   // Two owners for one purchase.
        {160, 16, 0},  // Proceed supports only regular or Ark.
        {32, 56, 1},   // Deal seven is reserved.
        {32, 32, 7},   // A redraw cannot buy anything.
        {160, 0, 1},   // Simultaneous card and proceed.
    };
    for (std::size_t bad = 0; bad <= std::size(malformed); ++bad) {
        connected = disconnected = false;
        peer = enet_host_connect(client.get(), &address, 3, revision);
        CHECK(peer);
        WAIT(connected);
        hello[9] = 1; // first byte of the ticket
        bytes = hello;
        send(0);
        WAIT(host.roster() != 1);
        if (!bad) {
            bytes = hello; // repeated hello after entering
            send(0);
        } else {
            word(revision);
            bytes.push_back(2); // Command
            word(host.epoch()); word(1); word(state.tick); word(1);
            bytes.insert(bytes.end(), {0, 128, 0, 128, 0, 128});
            const auto m = malformed[bad - 1];
            bytes.insert(bytes.end(), {m.buttons, m.selection, m.card});
            if (m.card) bytes.push_back(1);
            send(2);
        }
        WAIT(disconnected && host.roster() == 1);
        CHECK(host.stats().rejected == std::uint32_t(2 + bad) && host.takeVacated() && !host.awaitingResume());
    }
}

void draftSnapshots() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    auto pump = [&] { host.poll(); guest.poll(); };
    CHECK(guest.join("127.0.0.1", host.port(), host.key()));
    WAIT(guest.connected());
    auto s = example();
    s.eventCount = 0;
    s.phase = RunPhase::Choice;
    State view{};
    auto send = [&] {
        s.tick += 3;
        host.publish(s);
        WAIT(guest.receive(view));
        checkGrid(view, s);
        for (int i = 0; i < MaxPlayers; ++i) {
            const auto& got = view.players[i];
            const auto& sent = s.players[i];
            CHECK(got.choosing == sent.choosing && got.choices == sent.choices);
        }
        return guest.stats().lastSnapshotBytes;
    };
    for (auto& p : s.players) { p.boons = 0; p.level = 129; }
    const auto base = send();
    auto& sparse = s.players[1];
    sparse.boons = (1u << unsigned(Boon::Teeth)) | (1u << unsigned(Boon::Capacitor));
    sparse.bonusRanks[unsigned(Boon::Teeth)] = std::uint8_t(boonCap(Boon::Teeth) - 1);
    sparse.bonusRanks[unsigned(Boon::Capacitor)] = std::uint8_t(boonCap(Boon::Capacitor) - 1);
    CHECK(send() == base + 1);
    sparse.bonusRanks = {};
    for (auto& p : s.players) p.boons = allBoons;
    CHECK(send() == base); // First copies need only the mask, even during a draft.
    for (auto& p : s.players) maxRanks(p);
    CHECK(boonTotal(s.players[0]) == totalBoonRanks);
    CHECK(send() == base + 6 * MaxPlayers);

    // Keep the acknowledged enemy baseline. Each player's ranks must still
    // be self-contained as a hand changes, shrinks or loses its last stack.
    guest.submit({});
    WAIT(host.stats().commandsReceived == 1);
    host.input(guest.slot());
    s.players[0].bonusRanks = {};
    s.players[1].redrawn = true;
    s.players[1].choices = {Boon::GhostBlade, Boon::Lifeline, Boon::Feedback};
    s.players[2].boons = 0;
    s.players[2].bonusRanks = {};
    for (int i = 0; i < boonCount; ++i) {
        if (i % 3 == 1) {
            s.players[1].boons &= ~(1u << i);
            s.players[1].bonusRanks[i] = 0;
        }
        s.players[3].bonusRanks[i] = static_cast<std::uint8_t>(i % boonCap(static_cast<Boon>(i)));
    }
    send();
    CHECK(guest.stats().deltaSnapshots == 1);
    s.players[1].choosing = false;
    s.phase = RunPhase::Travel;
    for (auto& p : s.players) p.bonusRanks = {};
    send();
    CHECK(guest.stats().deltaSnapshots == 2);
    CHECK(!host.stats().encodeFailures && !guest.stats().rejected);
}

void choices() {
    draftSnapshots();
    choiceRetry();
    redrawReconnect(false);
    redrawReconnect(true);
    offerAuthority();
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
                                  Difficulty::Onslaught, Difficulty::Cataclysm, Difficulty::Insane,
                                  Difficulty::InsaneII, Difficulty::InsaneIII}) {
        const auto map = generateMap(24017u + static_cast<unsigned>(difficulty));
        for (const auto depth : {1u, 1001u}) {
            Sim sim(map, Diver::Vesper, false, depth, map.seed, 0, difficulty);
            sim.setRoster(host.roster(), 0, host.party(), host.alternates());
            auto& state = sim.state;
            CHECK(state.difficulty == difficulty && state.enemyCount > 0);
            state.arsenal=255;
            for(auto& p:state.players){
                p.items.copies.fill(4242);
                p.items.spent=true;p.items.last=ItemId::Husk;
                p.items.received=state.runTicks;
            }
            const auto check = [&] {
                host.publish(state);
                CHECK(host.hosting() && !host.stats().encodeFailures);
                for (auto& guest : guests) {
                    WAIT(guest.receive(view));
                    CHECK(view.tick == state.tick && view.depth == depth && view.seed == map.seed);
                    checkGrid(view, state);
                    if (depth == 1001) {
                        for (const auto& p : view.players) CHECK(boonTotal(p) == totalBoonRanks);
                    }
                    CHECK(view.difficulty == difficulty && view.bossForm == state.bossForm);
                    CHECK(view.runTicks == state.runTicks && view.arsenal == 255);
                    for(int pi=0;pi<MaxPlayers;++pi){
                        const auto& bag=view.players[pi].items;
                        CHECK(bag.copies==state.players[pi].items.copies);
                        const auto& sentBag=state.players[pi].items;
                        CHECK(bag.spent && bag.last==sentBag.last && bag.received==sentBag.received);
                    }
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
            if (waveMultiplier(difficulty) > 1) {
                // Cross the final threshold with an acknowledged street
                // baseline. Every guardian must arrive in one delta.
                state.phase = RunPhase::Travel;
                state.room = RoomCount - 1;
                state.wave = state.enemyCount = state.remaining = state.reinforcements = 0;
                for (auto& p : state.players) p.pos = map.rooms.back().center;
                for (int i = 0; i < 3; ++i) sim.step({});
                CHECK(state.enemyCount == waveMultiplier(difficulty));
                for (int i = 0; i < waveMultiplier(difficulty); ++i)
                    CHECK(state.enemies[i].kind == EnemyKind::Boss && state.enemies[i].bossForm == state.bossForm);
                const auto deltas = host.stats().deltaSnapshots;
                check();
                CHECK(host.stats().deltaSnapshots == deltas + guests.size());
            }
            for (auto& guest : guests) CHECK(guest.epoch() == host.epoch());
        }
    }
    CHECK(host.stats().deltaSnapshots >= 2 * difficultyCount * guests.size());
    std::cout << "Deployment: all seven difficulties at depths 1 and 1001, four-player opening states and deltas.\n";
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
    state.grid = {70002, 0b0001, Drive::Mortar, true, 0, 0, 0, 0, maxTraceTicks};
    state.bossForm = BossForm::Whiteout;
    state.call = {CallPhase::Calling, 70002, BanditCall::duration, 36};
    state.wave = state.waveTotal = 255;
    state.reinforcements = 65535;
    state.kills = std::numeric_limits<int>::max();
    state.enemies[1].kind = EnemyKind::Warden;
    state.enemies[1].affix = Affix::Rupture;
    state.enemies[2].kind = EnemyKind::Hexer;
    state.enemies[3].bossForm = BossForm::Maelstrom;
    state.events[0] = {EventKind::Trigger, Element::Arc, {}, {}, 31, 1, 57u};
    auto& p = state.players[1];
    p.redrawn = true;
    p.trait = std::nextafter(100.f, 0.f);
    p.shield = 100.f;
    p.tempo = 10.f;
    p.procMask = 255;
    p.focus = 0xFFFFFFFFu;
    p.afflictions = {.01f, .5f, 3.08f, 10.f};
    p.choices = {Boon::Purge, Boon::Echo, Boon::Detonator};
    p.boons = (1u << unsigned(Boon::Execute)) | 0x3fu; // seven installed during a redraw
    p.risk = 5;

    // Lost first slice, including the message header. The repair slice must
    // reconstruct it from the remainder without another snapshot or round trip.
    hop.dropServer = true;
    host.publish(state);
    WAIT(guest.receive(view));
    CHECK(!hop.dropServer && guest.stats().repairedSnapshots == 1 && host.stats().protectedSnapshots == 1);
    CHECK(view.tick == 15 && view.enemyCount == MaxEnemies && view.kills == state.kills);
    CHECK(hop.largest <= ENET_HOST_DEFAULT_MTU);
    checkGrid(view, state);
    CHECK(view.waveTotal == 255 && view.wave == 255 && view.reinforcements == 65535);
    CHECK(view.call.marks(70002) && view.call.ticks == BanditCall::duration && view.call.strength == 36);
    CHECK(view.difficulty == state.difficulty && view.bossForm == state.bossForm);
    CHECK(view.enemies[1].kind == EnemyKind::Warden && view.enemies[1].affix == Affix::Rupture);
    CHECK(view.enemies[2].kind == EnemyKind::Hexer && view.enemies[3].bossForm == BossForm::Maelstrom);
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
    state.grid.ticks += 6;
    state.players[1].risk = 3;
    maxRanks(state.players[1]); // Existing guest gets a delta, late arrival gets the same ranks in a keyframe.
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
        checkGrid(*v, state);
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

    // A returning seat needs the ongoing raid even with no tick change,
    // no enemy baseline and no replay of the start cue.
    late.close();
    WAIT(host.roster() == 3);
    CHECK(late.join("127.0.0.1", host.port(), host.key()));
    WAIT(late.connected());
    CHECK(late.resumed() && late.slot() == 2 && !host.input(2).interact);
    host.publish(state);
    WAIT(late.receive(other));
    CHECK(other.tick == state.tick && other.grid.raid && !other.eventCount && !late.stats().deltaSnapshots);
    checkGrid(other, state);

    // A loss can end the run inside the site. The reliable result must keep
    // that location, even with enough actors to require fragmentation.
    ++state.tick;
    ++state.grid.ticks;
    state.phase = RunPhase::Defeat;
    state.eventCount = 1;
    state.events[0] = {EventKind::Defeat};
    host.publish(state);
    WAIT(late.receive(other));
    CHECK(other.phase == RunPhase::Defeat && other.eventCount == 1 && other.events[0].kind == EventKind::Defeat);
    checkGrid(other, state);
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

// Two clients share a host. Only one loses an interval. A run of identical,
// cheap impacts followed by distinct hits defeats an average-size estimate.
void trimmedBurst(int windows, int repeated) {
    Net host, slow, fast;
    CHECK(host.host(0, "TRIM", true));
    LoopbackHop lag(host.port()), clear(host.port());
    auto pump = [&] {
        lag.pump(); clear.pump(); host.poll();
        lag.pump(); clear.pump(); slow.poll(); fast.poll();
    };
    CHECK(slow.join("127.0.0.1", lag.local.port, host.key()));
    WAIT(slow.connected());
    CHECK(fast.join("127.0.0.1", clear.local.port, host.key()));
    WAIT(fast.connected());
    auto ack = [&](Net& guest) {
        const auto before = host.stats().commandsReceived;
        guest.submit({});
        WAIT(host.stats().commandsReceived == before + 1);
        host.input(guest.slot());
    };
    State state = example(), late{}, live{};
    auto send = [&](int drop) {
        lag.dropPieces = drop;
        state.tick += 3;
        host.publish(state);
        // Both downstream queues must drain before moving the loss window.
        const auto sent = host.stats().bytesSent;
        wait([&] { return lag.hostBytes + clear.hostBytes >= sent; },
             [&] { lag.pump(); clear.pump(); }, "drain two loopback links");
        WAIT(fast.receive(live));
        CHECK(live.tick == state.tick && live.eventCount == state.eventCount);
    };
    state.eventCount = 0;
    send(0);
    WAIT(slow.receive(late));
    ack(slow); ack(fast);

    constexpr int lost = 180, fresh = 12;
    std::array<Event, lost + fresh> hits{};
    unsigned random = 0x830017u;
    auto next = [&] { random = random * 1664525u + 1013904223u; return random; };
    auto x = [&] { return float((next() >> 8) & 16383u) / 128.f; };
    for (int i = 0; i < lost + fresh; ++i) {
        Event hit{EventKind::Hit, Element(i % 3), {x(), x()}, {x(), x()}, x() * .73451f, int(next() >> 30), next()};
        if (i < repeated) hit = {EventKind::Hit, Element::Arc, {3, 8}, {5, 11}, 4, 2, unsigned(i)};
        hits[i] = hit;
    }
    for (int i = 0; i < windows; ++i) {
        state.eventCount = lost / windows;
        std::copy_n(hits.begin() + i * state.eventCount, state.eventCount, state.events.begin());
        send(32);
        CHECK(!slow.receive(late));
        ack(fast);
    }
    // Send one old ACK after the ACK for the recovery snapshot.
    lag.tick = 0; lag.fixedRtt = true; slow.submit({}); lag.drain(slow); lag.tick = -1;
    CHECK(!lag.pending.empty());
    const auto trims = host.stats().trimmedReplays;
    state.eventCount = fresh;
    std::copy_n(hits.begin() + lost, fresh, state.events.begin());
    send(1);
    WAIT(slow.receive(late));
    CHECK(late.tick == state.tick && !lag.dropPieces && slow.stats().repairedSnapshots == 1);
    CHECK(host.stats().trimmedReplays == trims + 1);
    CHECK(late.eventCount >= fresh + 60 && late.eventCount < lost + fresh);
    const int skipped = lost + fresh - late.eventCount;
    CHECK(slow.stats().droppedEvents == static_cast<unsigned>(skipped));
    for (int i = 0; i < late.eventCount; ++i) CHECK(late.events[i].id == hits[skipped + i].id);
    for (int i = 0; i < fresh; ++i) CHECK(live.events[i].id == hits[lost + i].id);
    // A clean link gets one packet. The other gets two data slices and repair.
    CHECK(fast.stats().lastPacketBytes < 1168 && slow.stats().lastPacketBytes <= 2 * 1168);
    CHECK(lag.largest <= ENET_HOST_DEFAULT_MTU && clear.largest <= ENET_HOST_DEFAULT_MTU);
    std::cout << "Trim after " << windows << " losses: " << late.eventCount - fresh << "/" << lost
              << " recovered + " << fresh << " live in " << slow.stats().lastPacketBytes
              << " bytes, healthy link " << fast.stats().lastPacketBytes << " bytes.\n";
    // With no acknowledgment yet, a smaller or longer suffix must not play
    // twice. A stale ACK arriving after a fresh one must not enlarge it again.
    ack(fast);
    state.eventCount = 0;
    send(0);
    WAIT(slow.receive(late));
    CHECK(!late.eventCount && slow.stats().droppedEvents == static_cast<unsigned>(skipped));
    ack(slow); ack(fast);
    lag.tick = 11; lag.forward(); lag.tick = -1; pump();
    CHECK(lag.pending.empty());
    send(0);
    WAIT(slow.receive(late));
    CHECK(late.tick == state.tick && !late.eventCount && !live.eventCount);
    CHECK(slow.stats().lastSnapshotBytes == fast.stats().lastSnapshotBytes);
    CHECK(!host.stats().encodeFailures && !host.stats().rejected && !fast.stats().droppedEvents);
}

// Run these cases in their own process. Silence both directions and advance
// only ENet's process-local clock so its real timeout handlers run quickly.
void loseConnection(Net& host, Net& guest, LoopbackHop& hop) {
    const auto seat = 1u << guest.slot();
    hop.tick = 0; // hold queued traffic, including ENet pings
    hop.fixedRtt = true;
    for (int i = 0; i < 100 && ((host.roster() & seat) || guest.connected()); ++i) {
        enet_time_set(enet_time_get() + 500);
        host.poll(); guest.poll(); hop.pump();
    }
    hop.drain(guest);
    hop.drain(host, false);
    CHECK(!(host.roster() & seat) && host.awaitingResume() && !host.canResume());
    CHECK(!guest.connected() && !guest.joining() && guest.canResume());
    hop.resetClient();
}

void retrySeat() {
    Net host, guest;
    CHECK(!guest.canResume() && !guest.retry());
    CHECK(host.host(0, "KEEP", true) && !host.retry());
    LoopbackHop hop(host.port());
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key(), Diver::Sable, true, 3));
    WAIT(guest.connected());
    CHECK(!guest.canResume() && !guest.retry() && guest.connected());
    auto state = example();
    host.publish(state);
    State view{};
    WAIT(guest.receive(view));
    guest.submit({});
    WAIT(host.stats().commandsReceived == 1);
    for (int i = 0; i < 4; ++i) pump();

    // The guest can notice silence first. Its first retry must not take
    // over a still-connected seat, and a later retry must remain possible.
    hop.tick = 0; hop.fixedRtt = true;
    for (int i = 0; i < 100 && guest.connected(); ++i) {
        enet_time_set(enet_time_get() + 500);
        guest.poll(); hop.pump();
    }
    hop.drain(guest);
    hop.resetClient();
    CHECK(guest.canResume() && !host.awaitingResume() && host.roster() == 3);
    CHECK(guest.retry());
    WAIT(!guest.joining());
    CHECK(guest.canResume() && guest.status().find("still active") != std::string_view::npos);
    CHECK(host.roster() == 3 && !host.takeVacated() && !host.awaitingResume());
    hop.drain(guest);
    hop.tick = 0;
    for (int i = 0; i < 100 && host.roster() != 1; ++i) {
        enet_time_set(enet_time_get() + 500);
        host.poll(); hop.pump();
    }
    hop.drain(host, false);
    hop.resetClient();
    CHECK(host.takeVacated() == 2 && host.awaitingResume());

    // A failed retry and an invalid manual attempt must retain the original
    // accepted address, invitation and ticket. Neither renews its deadline.
    hop.tick = 0;
    CHECK(guest.retry() && guest.joining() && !guest.canResume());
    for (int i = 0; i < 40 && guest.joining(); ++i) {
        enet_time_set(enet_time_get() + 500);
        guest.poll(); hop.pump();
    }
    hop.drain(guest);
    hop.resetClient();
    CHECK(guest.canResume() && !guest.connected() && host.awaitingResume());
    CHECK(!guest.join("127.0.0.1", 0, "WRONG", Diver::Rook));
    guest.close(); // returning to the menu after the loss
    CHECK(guest.canResume() && guest.retry() && !guest.retry());
    WAIT(guest.connected());
    CHECK(guest.resumed() && guest.slot() == 1 && !guest.canResume());
    CHECK(!guest.missedClears().current && !guest.missedClears().previous);
    CHECK(!host.awaitingResume() && host.takeResumed() == 2);
    CHECK(host.party()[1] == Diver::Sable && host.alternates() == 0x222);
    CHECK(host.stats().rejected == 1);

    // A restart clears vacant claims. Retry cannot silently admit a fresh
    // character, change another seat or hold the new run open.
    loseConnection(host, guest, hop);
    std::uint8_t dropped{};
    CHECK(host.takeVacated(&dropped) == 2 && dropped == 2);
    ++state.runSeed;
    host.publish(state);
    CHECK(!host.awaitingResume() && guest.retry());
    WAIT(!guest.joining());
    CHECK(!guest.connected() && !guest.canResume() && !guest.retry());
    CHECK(guest.status().find("Seat expired") != std::string_view::npos);
    CHECK(host.roster() == 1 && !host.takeVacated() && !host.takeResumed());
    CHECK(host.stats().rejected == 2);
    hop.drain(guest);
    hop.resetClient();

    CHECK(guest.join("127.0.0.1", hop.local.port, host.key(), Diver::Rook));
    WAIT(guest.connected());
    CHECK(!guest.resumed() && host.party()[1] == Diver::Rook);
    host.close();
    WAIT(!guest.connected());
    CHECK(!guest.canResume() && !guest.retry());
    std::cout << "Retry: early reconnect, two-sided loss, failed retry, kit return, expired claim and clean close.\n";
}

// Host and guest use the real timeout handlers. The surviving diver
// finishes the guardian alone and crosses before the guest can reconnect.
void lostAcrossDistrict() {
    Net host, guest;
    CHECK(host.host(0, "HOLD", true));
    LoopbackHop hop(host.port());
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    auto map = generateMap(24017);
    Sim sim(map);
    const auto& state = sim.state;
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key(), Diver::Sable));
    WAIT(guest.connected());
    sim.setRoster(host.roster(), 0, host.party(), host.alternates());
    host.publish(state);
    State view{};
    WAIT(guest.receive(view));
    const auto epoch = guest.epoch();
    while (state.tick < 24000 && !(state.phase == RunPhase::Combat && bossFight(state)))
        sim.step({autopilot(state, map, 0, 15), autopilot(state, map, 1, 15)});
    host.publish(state);
    WAIT(guest.receive(view));
    CHECK(view.tick == state.tick && view.players[1].renown == 100);
    const auto held = view.players[1];
    loseConnection(host, guest, hop);
    std::uint8_t dropped{};
    CHECK(host.takeVacated(&dropped) == 2 && dropped == 2);
    sim.setRoster(host.roster(), 0, host.party(), host.alternates(), dropped);
    const auto left = state.tick;
    while (state.phase == RunPhase::Combat && state.tick - left < guestReservationTicks) {
        sim.step({autopilot(state, map, 0, 15)});
        host.publish(state);
        CHECK(!state.players[1].active && host.roster() == 1 && host.awaitingResume());
    }
    const auto absent = state.tick - left;
    CHECK(state.phase == RunPhase::Victory && state.players[0].renown == 140);
    CHECK(sim.nextDistrict(map));
    host.publish(state);
    CHECK(host.epoch() != epoch && host.awaitingResume() && !state.players[1].active);
    CHECK(guest.retry());
    WAIT(guest.connected());
    CHECK(guest.resumed() && guest.slot() == 1 && host.roster() == 3 && !host.awaitingResume());
    CHECK(!guest.missedClears().current && guest.missedClears().previous);
    const auto resumed = host.takeResumed();
    CHECK(resumed == 2 && !host.takeVacated());
    sim.setRoster(host.roster(), resumed, host.party(), host.alternates());
    host.publish(state);
    WAIT(guest.receive(view));
    const auto& p = view.players[1];
    CHECK(view.depth == 2 && !view.tick && guest.epoch() == host.epoch());
    CHECK(p.active && p.level == 1 && p.diver == held.diver && p.renown == held.renown);
    CHECK(p.boons == held.boons && p.ultimate == held.ultimate && p.element == held.element);
    CHECK(p.invuln >= 1.1f && !host.stats().rejected && !host.stats().encodeFailures);
    guest.close();
    WAIT(host.roster() == 1);
    CHECK(host.takeVacated(&dropped) == 2 && !dropped && !host.awaitingResume());
    std::cout << "Lost across a district: " << absent << " guardian ticks away, "
              << p.renown << " retained, boons " << p.boons << ", guard " << p.invuln << " s.\n";
}

// The guest loses the last raid packet, misses the guardian kill and
// briefly rejoins on the frozen scorecard. A second loss before delivery
// must not erase the missed clear, even if the crew advances in between.
void delayedReceipt() {
    Net host, guest;
    CHECK(host.host(0, "BANK", true));
    LoopbackHop hop(host.port());
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    CHECK(guest.join("127.0.0.1", hop.local.port, host.key()));
    WAIT(guest.connected());
    auto s = example();
    s.seed = s.runSeed = 24017; s.depth = 1;
    s.players[1].renown = 90;
    host.publish(s);
    State view{};
    WAIT(guest.receive(view));
    CHECK(view.players[1].renown == 90);
    s.players[1].renown += raidReward(1);
    loseConnection(host, guest, hop);
    CHECK(host.takeVacated() == 2);
    s.room = RoomCount - 1; s.phase = RunPhase::Victory;
    host.publish(s);
    CHECK(guest.retry());
    WAIT(guest.connected());
    CHECK(guest.resumed() && guest.missedClears().current && !guest.missedClears().previous);
    CHECK(host.takeResumed() == 2);
    loseConnection(host, guest, hop);
    CHECK(host.takeVacated() == 2);
    s.phase = RunPhase::Combat; s.room = 0; s.tick = 0;
    s.depth = 2; s.seed = districtSeed(s.runSeed, 2);
    host.publish(s);
    CHECK(guest.retry());
    WAIT(guest.connected());
    CHECK(guest.resumed() && !guest.missedClears().current && guest.missedClears().previous);
    CHECK(host.takeResumed() == 2);
    host.publish(s);
    WAIT(guest.receive(view));
    CHECK(view.players[1].renown == 100 && view.depth == 2);
    CHECK(!host.stats().rejected && !host.stats().encodeFailures);
}

void claimBoundaries() {
    for (int mode = 0; mode < 5; ++mode) {
        Net host, guest;
        CHECK(host.host(0, "TIME", true));
        LoopbackHop hop(host.port());
        auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
        CHECK(guest.join("127.0.0.1", hop.local.port, host.key()));
        WAIT(guest.connected());
        auto s = example();
        s.seed = s.runSeed = 24017;
        s.depth = 1;
        host.publish(s);
        State view{};
        WAIT(guest.receive(view));
        loseConnection(host, guest, hop);
        CHECK(host.takeVacated() == 2);
        auto cross = [&](unsigned steps) {
            s.phase = RunPhase::Victory;
            s.room = RoomCount - 1;
            host.publish(s);
            s.phase = RunPhase::Combat;
            s.depth += steps;
            s.seed = districtSeed(s.runSeed, s.depth);
            s.room = 0; s.tick = 0;
            host.publish(s);
        };
        if (mode == 0) cross(0); // same-seed restart
        if (mode == 1) cross(2); // cannot skip a district
        if (mode == 2) { cross(1); CHECK(host.awaitingResume()); cross(1); }
        if (mode == 3) {
            s.tick += guestReservationTicks - 1;
            cross(1);
            CHECK(host.awaitingResume());
            ++s.tick;
            host.publish(s);
        }
        if (mode == 4) {
            s.tick += guestReservationTicks;
            host.publish(s);
        }
        CHECK(!host.awaitingResume() && guest.retry());
        WAIT(!guest.joining());
        CHECK(!guest.connected() && !guest.canResume() && host.roster() == 1);
        CHECK(!host.takeResumed() && host.stats().rejected == 1 && !host.stats().encodeFailures);
    }
}

// Opt-in integration test. The only player times out on the first victory,
// restores the same ticket, crosses, wins again and intentionally leaves.
void victoryResume() {
    using Run = DedicatedRun;
    using Status = Run::Status;
    Net host, guest;
    CHECK(!host.awaitingResume() && !guest.awaitingResume());
    CHECK(host.host(0, "CROSS", true, true));
    LoopbackHop hop(host.port());
    const auto map = generateMap(24017);
    auto now = Clock::now();
    Run run(host, map, now, Difficulty::Story);
    State view{};
    auto wire = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    auto step = [&] {
        wire();
        now += 16667us;
        CHECK(run.tick(now) == Status::Running);
        hop.pump(); guest.poll(); guest.receive(view);
    };
    auto join = [&](bool returning) {
        view = {};
        if (returning) CHECK(guest.canResume() && guest.retry());
        else CHECK(guest.join("127.0.0.1", hop.local.port, host.key(), Diver::Vesper));
        wait([&] { return guest.connected() && view.players[0].active; }, step, "victory seat");
        CHECK(guest.slot() == 0 && guest.resumed() == returning);
        CHECK(!guest.missedClears().current && !guest.missedClears().previous);
        CHECK(!host.awaitingResume() && !guest.awaitingResume());
    };
    auto finish = [&](const Map& district) {
        // Keep even pulse duplicates below the authority's packet budget.
        const auto start = Clock::now();
        for (int n = 1; n <= 3000 && !run.ended(); ++n) {
            std::this_thread::sleep_until(start + 6ms * n);
            guest.submit(autopilot(view, district, 0));
            hop.drain(guest);
            for (int i = 0; i < 3; ++i) step();
            CHECK(guest.connected() && !host.stats().throttled);
        }
        CHECK(run.ended() && run.state().phase == RunPhase::Victory);
        wait([&] { return view.phase == RunPhase::Victory; }, step, "victory snapshot");
    };
    join(false);
    finish(map);
    const auto paid = view.players[0];
    const auto tick = view.tick, epoch = guest.epoch();
    CHECK(paid.renown && paid.boons && !host.awaitingResume());

    loseConnection(host, guest, hop);
    now += 82s;
    CHECK(run.tick(now) == Status::Running);
    now += 15s; // beyond the original 90-second score screen
    CHECK(run.tick(now) == Status::Running);
    CHECK(run.state().tick == tick && run.ended() && !run.state().players[0].active);
    join(true);
    CHECK(view.phase == RunPhase::Victory && view.tick == tick && guest.epoch() == epoch);
    CHECK(view.players[0].boons == paid.boons && view.players[0].renown == paid.renown);
    Input onward{}; onward.proceed = true;
    guest.submit(onward);
    wait([&] { return view.depth == 2; }, step, "solo resumed crossing");
    CHECK(!run.ended() && !run.started() && guest.epoch() != epoch);
    CHECK(!view.tick && view.players[0].boons == paid.boons && view.players[0].renown == paid.renown);
    finish(generateMap(view.seed));
    guest.close();
    wait([&] { return !host.roster(); }, wire, "clean last exit");
    CHECK(!host.awaitingResume() && !guest.canResume() && !guest.retry());
    CHECK(run.tick(now) == Status::Finished);
    CHECK(!host.stats().rejected && !host.stats().encodeFailures);
    std::cout << "Victory: timeout, ticketed return, unchanged rewards, crossing and immediate clean exit.\n";
}

// Every seat can signal independently, including dedicated slot zero. The
// final seat uses a UDP hop so its input or response can vanish in transit.
void routeCalls() {
    Net host;
    std::array<Net, MaxPlayers> guests;
    CHECK(host.host(0, "ROAD", true, true));
    LoopbackHop hop(host.port());
    auto pump = [&] {
        hop.pump(); host.poll(); hop.pump();
        for (auto& guest : guests) guest.poll();
    };
    for (int i = 0; i < MaxPlayers; ++i) {
        auto& guest = guests[i];
        const auto port = i == MaxPlayers - 1 ? hop.local.port : host.port();
        CHECK(guest.join("127.0.0.1", port, host.key()));
        WAIT(guest.connected());
        CHECK(guest.slot() == i);
    }
    auto state = example();
    state.eventCount = 0;
    state.phase = RunPhase::Travel;
    state.grid.taken = 3;
    CHECK(siteOpen(state));
    auto send = [&](bool lose = false) {
        hop.dropServer = lose;
        state.tick += 3;
        host.publish(state);
        for (auto& guest : guests) {
            State view{};
            if (lose && &guest == &guests.back()) {
                WAIT(!hop.dropServer);
                CHECK(!guest.receive(view));
                continue;
            }
            WAIT(guest.receive(view));
            CHECK(view.tick == state.tick);
            checkGrid(view, state);
        }
    };
    send();
    const auto baseline = guests[0].stats().lastSnapshotBytes;
    state.grid.operatorSlot = 4;
    state.grid.hold = 15;
    for (int pattern = 1; pattern <= 81; ++pattern) {
        int value = pattern % 81;
        for (int i = 0; i < MaxPlayers; ++i, value /= 3)
            setRoadCall(state.grid, i, static_cast<RoadCall>(value % 3));
        send();
        CHECK(guests[0].stats().lastSnapshotBytes == baseline + (pattern != 81));
    }
    // After a missed update the next snapshot restores the entire signal,
    // including a change of mind by the caller in the highest two bits.
    setRoadCall(state.grid, 0, RoadCall::Raid);
    setRoadCall(state.grid, 3, RoadCall::Direct);
    CHECK(state.grid.calls == 0x81);
    send(true);
    setRoadCall(state.grid, 3, RoadCall::Raid);
    send();

    for (int i = 0; i < MaxPlayers; ++i) {
        auto& guest = guests[i];
        auto submit = [&](Input command) {
            const auto before = host.stats().commandsReceived;
            guest.submit(command);
            // Only service the upstream path. Delayed reliable retransmits
            // cannot beat the six recovery copies in this part of the test.
            wait([&] { return host.stats().commandsReceived > before; },
                 [&] { hop.pump(); host.poll(); }, "road pulse");
            return host.input(i);
        };
        Input signal{};
        signal.element = static_cast<std::int8_t>(i - 1);
        signal.callRoute = true;
        if (i == 3) for (int lost = 0; lost < 6; ++lost) hop.discard(guest, signal);
        const auto first = submit(signal);
        CHECK(first.callRoute && first.element == signal.element && !first.interact);
        CHECK(!host.input(i).callRoute);
        CHECK(!submit(signal).callRoute);
        signal.dash = true;
        const auto dash = submit(signal);
        CHECK(dash.dash && !dash.callRoute);
        CHECK(!submit({}).callRoute);
        signal.dash = false;
        CHECK(submit(signal).callRoute);
        for (int copy = 0; copy < 7; ++copy) CHECK(!submit({}).callRoute);
    }
    CHECK(host.stats().recoveredEdges == 1);
    state.grid.calls = state.grid.hold = state.grid.operatorSlot = 0;
    state.phase = RunPhase::Combat;
    send();
    for (int i = 0; i < MaxPlayers; ++i) CHECK(!host.input(i).callRoute);
    CHECK(!host.stats().rejected && !host.stats().encodeFailures);
    std::cout << "Routes: 81 four-seat signals, one optional byte, one press through six lost inputs.\n";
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
    p.boons = 0x7F;
    state.runSeed = 0;
    state.kills = 100000;
    state.phase = RunPhase::Choice;
    state.grid = {65537, 0b0011, Drive::Wire, false, 0, 0, 1739};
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
    checkGrid(view, state);
    CHECK(view.players[0].alternate && view.players[0].risk == 2 && view.players[0].boons == 0x7F);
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
    pulse.deal = 6;
    hop.discard(guest, pulse);
    auto upstream = [&] { hop.pump(); host.poll(); };
    guest.submit({});
    wait([&] { return host.stats().commandsReceived > 0; }, upstream, "repeat ultimate");
    const auto recovered = host.input(0);
    CHECK(recovered.ultimate && recovered.choice == 5 && recovered.deal == 6 && approxEqual(recovered.aim, .61f));
    const auto released = host.input(0);
    CHECK(!released.ultimate && !released.deal && released.choice == -1 && host.stats().recoveredEdges == 1);

    // Do not publish a heartbeat. The reliable result must recover on its own.
    ++state.tick;
    state.phase = RunPhase::Victory;
    state.grid = {70000, 0b1011, Drive::Wire};
    p.renown += 290;
    state.eventCount = 1;
    state.events[0] = {EventKind::Victory};
    hop.dropServer = true;
    host.publish(state);
    WAIT(!hop.dropServer);
    WAIT(guest.receive(view));
    CHECK(view.phase == RunPhase::Victory && view.players[0].renown == p.renown);
    checkGrid(view, state);
    CHECK(view.eventCount == 1 && view.events[0].kind == EventKind::Victory);
    CHECK(!host.input(0).ultimate);
    Input proceed;
    proceed.proceed = true;
    proceed.deal = 1;
    hop.discard(guest, proceed);
    guest.submit({});
    Input onward;
    WAIT((onward = host.input(0)).proceed);
    CHECK(onward.deal == 1 && onward.choice == -1);
    const auto quiet = host.input(0);
    CHECK(!quiet.proceed && !quiet.deal);

    // Even a repeated seed and tick are a new epoch when depth changes.
    const auto firstEpoch = host.epoch();
    ++state.depth;
    state.grid = {0, 0, routeDrive(state, 3)};
    state.phase = RunPhase::Combat;
    state.eventCount = 0;
    host.publish(state);
    CHECK(host.epoch() != firstEpoch && host.alternates() == 0x11);
    guest.submit(proceed); // In flight before the guest can see the reset.
    WAIT(guest.receive(view));
    CHECK(guest.epoch() == host.epoch() && !guest.submitted() && !guest.acknowledged());
    CHECK(view.depth == state.depth && view.players[0].renown == p.renown && !view.eventCount);
    checkGrid(view, state);
    CHECK(!host.input(0).proceed);

    // Lose the next terminal packet and deliver a newer district on the
    // real-time channel before allowing any reliable retransmissions.
    state.phase = RunPhase::Victory;
    state.grid.taken = 15;
    state.eventCount = 1;
    state.events[0] = {EventKind::Victory};
    hop.dropServer = true;
    host.publish(state);
    wait([&] { return !hop.dropServer; }, [&] { hop.pump(); }, "drop delayed result");
    state.tick = 0;
    state.grid = {0, 0, routeDrive(state, 3)};
    ++state.seed;
    ++state.depth;
    state.phase = RunPhase::Combat;
    state.eventCount = 0;
    host.publish(state);
    wait([&] { return guest.receive(view); }, [&] { hop.pump(); guest.poll(); }, "first next district");
    CHECK(view.depth == state.depth && view.phase == RunPhase::Combat && !view.eventCount);
    checkGrid(view, state);
    CHECK(view.players[0].renown == p.renown && guest.epoch() == host.epoch());
    const auto count = hop.downstreamFrames;
    WAIT(hop.downstreamFrames > count); // Old reliable result reached the guest.
    CHECK(guest.connected() && !guest.receive(view) && guest.epoch() == host.epoch());
    CHECK(!host.input(0).proceed && !guest.stats().rejected && !host.stats().rejected);
    std::cout << "Expedition: kit, contracts, foes, meter, reliable results and stale epoch rejection.\n";
}

void ultimatePlayback() {
    constexpr Party heroes{Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Mote};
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
            CHECK(guests[i].join("127.0.0.1", host.port(), host.key(), heroes[i], variant, swaps[i]));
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
                        // Mote remains in Cast through the last pulse of the channel.
                        CHECK(p.action == Action::Cast && (p.diver==Diver::Mote || !(seen[g.slot()] & (1u << i))));
                        windups[g.slot()] |= 1u << i;
                    }
                }
                for (int i = 0; i < view.eventCount; ++i) {
                    const auto& e = view.events[i];
                    if (e.kind != EventKind::Ultimate) continue;
                    CHECK(e.slot >= 0 && e.slot < MaxPlayers && e.value > 0);
                    CHECK(e.id == unsigned(heroes[e.slot])*2u + unsigned(variant != bool(swaps[e.slot] & 2)));
                    const auto bit = 1u << e.slot;
                    CHECK((view.players[e.slot].diver==Diver::Mote || !view.players[e.slot].castingUltimate) &&
                          (windups[g.slot()] & bit));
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
    std::cout << "Ultimates: all eight abilities released in four-seat sessions and decoded once by each guest.\n";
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
            checkGrid(view, state);
            for (int j = 0; j < MaxPlayers; ++j) {
                const auto& p = view.players[j];
                CHECK(p.active && p.diver == mixed[j] && p.alternate == bool(variants & (1u << j)));
                CHECK(p.tune == swaps[j] && !p.castingUltimate);
                CHECK(p.risk == state.players[j].risk && p.renown == state.players[j].renown);
                CHECK(p.boons == state.players[j].boons && p.ultimate == state.players[j].ultimate);
                CHECK(p.items.copies == state.players[j].items.copies && p.items.last == state.players[j].items.last);
                CHECK(p.items.focus==state.players[j].items.focus);
                CHECK(view.runTicks==state.runTicks && view.arsenal==state.arsenal);
                CHECK(view.summonTicks==state.summonTicks && view.skipped==state.skipped);
            }
        }
    };
    state.summonTicks=69;
    state.players[1].items.focus=LootFocus::Brawl;
    synchronize();
    state.summonTicks=0;
    // Prepare one circuit of every district without relying on combat balance.
    // Exercise the real Sim::nextDistrict in place, as the game and server do.
    unsigned visited = 1u << unsigned(themeFor(state.seed));
    for (std::uint32_t step = 1; step < themeCount; ++step) {
        const auto epoch = authority.epoch();
        // Fast-forward the encounters but run the real draft and rank logic.
        for (int sector = 0; sector < RoomCount - 1; ++sector) {
            state.phase = RunPhase::Combat;
            state.enemyCount = state.hazardCount = state.remaining = state.reinforcements = 0;
            state.wave = state.waveTotal;
            for (int t = 0; t < 42 && state.phase == RunPhase::Combat; ++t) sim.step({});
            CHECK(state.phase == RunPhase::Choice);
            std::array<Input, MaxPlayers> choices{};
            for (int i = 0; i < MaxPlayers; ++i) choices[i].choice = (sector + i) % 3;
            sim.step(choices);
            CHECK(state.phase == RunPhase::Travel);
        }
        const auto picked = state.players;
        state.phase = RunPhase::Victory;
        state.eventCount = 1;
        state.events[0] = {EventKind::Victory};
        state.tick += 100;
        state.room=RoomCount-1;
        state.skipped=std::uint8_t(1+(step%4));
        for (auto& p : state.players) {
            p.items.focus=LootFocus((step+unsigned(&p-state.players.data()))%4);
            p.items.copies[step]=std::uint16_t(step*7);
            p.items.last=ItemId(step);
            p.items.received=state.runTicks;
            p.renown = 100 * step; // isolate carry from reward tuning
            p.redrawn = true;
            p.risk = int(step) - 1;
            p.ultimate = 72.5f;
            CHECK(boonTotal(p) == int(step) * (RoomCount - 1));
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
        for (int i = 0; i < MaxPlayers; ++i) {
            const auto& p = state.players[i];
            CHECK(p.items.copies[step]==step*7);
            CHECK(p.items.focus==LootFocus((step+unsigned(i))%4));
            CHECK(p.renown == 100 * step && p.ultimate == 72.5f && p.risk == -1);
            CHECK(p.boons == picked[i].boons && p.bonusRanks == picked[i].bonusRanks && !p.redrawn);
        }
        synchronize();
        CHECK(authority.epoch() != epoch && !authority.input(first).proceed);
        CHECK(!peers[first].submitted() && !peers[first].acknowledged());
    }
    CHECK(visited == (1u<<themeCount)-1 && authority.stats().rejected == 0);
    std::cout << "District handoff: " << (dedicated ? "dedicated" : "player host")
              << ", all six themes, both loadouts and four active seats.\n";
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
    bool requestedRedraw = false;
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
            if (relay && i == rook && intent.choice >= 0 && !p.redrawn) {
                // Click once and wait for the replacement before selecting a risk.
                intent.choice = requestedRedraw ? -1 : redrawChoice;
                if (!requestedRedraw) relay->blackoutUntil = relay->tick + 8;
                requestedRedraw = true;
            }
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
            if (relay && i == rook && intent.choice >= 0 && intent.choice < redrawChoice) {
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
        CHECK(requestedRedraw && player.redrawn);
        CHECK(clicks == RoomCount - 1 && relay->dropped >= (clicks + 1) * 7);
        CHECK(selectedBoons && (player.boons & selectedBoons) == selectedBoons);
        std::cout << "Rook at 350 ms RTT: one redraw, " << clicks << " single picks, " << relay->dropped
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

// Five complete districts with two companions. Both pilots play from their
// own view. Send even the guest's ordinary movement over the real transport.
void crewSoak() {
    Net host, guest;
    CHECK(host.host(0, {}, true));
    LoopbackHop hop(host.port());
    auto pump = [&] { hop.pump(); host.poll(); hop.pump(); guest.poll(); };
    auto map = generateMap(24017);
    Sim sim(map, Diver::Vesper, false, 1, 0, 0, Difficulty::Story);
    sim.setBots(2);
    const auto& s = sim.state;
    State view{};
    unsigned frames = 0, street = 0, pinned = 0, focus = 0, cascades = 0, calls = 0, purchases = 0;
    auto publish = [&] {
        CHECK(s.bots == 12 && s.players[2].active && s.players[3].active);
        CHECK(host.roster() == (guest.connected() ? 3 : 1) && s.players[1].active == guest.connected());
        host.publish(s);
        const auto stats = host.stats();
        CHECK(host.hosting() && !stats.encodeFailures && !stats.rejected && !stats.throttled);
        if (stats.snapshotsSent == frames) return;
        CHECK(guest.connected() && stats.snapshotsSent == frames + 1);
        pump();
        WAIT(guest.receive(view));
        ++frames;
        CHECK(guest.epoch() == host.epoch() && guest.roster() == 3 && guest.slot() == 1);
        CHECK(view.tick == s.tick && view.depth == s.depth && view.seed == map.seed && view.phase == s.phase);
        CHECK(view.enemyCount == s.enemyCount && view.hazardCount == s.hazardCount && view.kills == s.kills);
        CHECK(!guest.stats().rejected && !guest.stats().droppedEvents);
        checkGrid(view, s);
        if (view.street.phase == StreetPhase::Active) ++street;
        for (const auto& p : view.players) if (p.pinTicks) { ++pinned; break; }
        if (view.focusOrder.target) {
            ++focus;
            calls |= 1u << (view.focusOrder.owner - 1);
        }
        for (int i = 0; i < view.eventCount; ++i) {
            const auto& e = view.events[i];
            if (e.kind != EventKind::Trigger) continue;
            if (e.value >= float(Reaction::SparkRun) && e.value <= float(Reaction::GravityRift)) ++cascades;
            if (e.value == float(Reaction::Market) && e.id == 1) purchases |= 1u << e.slot;
        }
    };
    auto join = [&](bool retry, bool returning) {
        if (retry) CHECK(guest.retry());
        else CHECK(guest.join("127.0.0.1", hop.local.port, host.key(), Diver::Rook));
        WAIT(guest.connected());
        CHECK(guest.resumed() == returning && guest.slot() == 1 && host.roster() == 3);
        const auto resumed = host.takeResumed();
        CHECK(resumed == (returning ? 2 : 0) && !host.awaitingResume());
        sim.setRoster(host.roster(), resumed, host.party(), host.alternates());
        publish();
        CHECK(view.players[1].diver == Diver::Rook && view.tick == s.tick);
    };
    join(false, false);
    bool lost = false, left = false;
    Player held{};
    auto leave = [&](bool outage) {
        held = s.players[1];
        if (outage) loseConnection(host, guest, hop);
        else {
            guest.close();
            WAIT(host.roster() == 1);
            hop.resetClient();
        }
        std::uint8_t dropped{};
        CHECK(host.takeVacated(&dropped) == 2 && dropped == (outage ? 2 : 0));
        sim.setRoster(host.roster(), 0, host.party(), host.alternates(), dropped);
        publish();
        CHECK(host.awaitingResume() == outage);
    };
    auto resume = [&](bool outage) {
        join(outage, true);
        const auto& p = view.players[1];
        CHECK(p.boons == held.boons && p.renown == held.renown && p.mutation == held.mutation);
        CHECK(p.fused == held.fused && p.scrap == held.scrap && p.reactor == held.reactor);
    };

    // Two datagrams per command at most. Stay below the normal host budget
    // even when the pilots press an ability on every tick of a fight.
    auto next = Clock::now();
    for (unsigned depth = 1; depth <= 5; ++depth) {
        CHECK(s.depth == depth && s.siege == (depth == 5));
        const std::uint8_t roads = depth == 4 ? 8 : 0;
        auto pilot = [&](const State& shown, int slot) {
            auto command = autopilot(shown, map, slot, roads);
            const auto& p = shown.players[slot];
            command.callRoute = shown.phase == RunPhase::Combat && s.tick % 180 == (slot ? 102u : 12u);
            if (command.choice >= 0 && command.choice < redrawChoice) {
                // Rook picks Foundry. Buy a reactor for both pilots so a
                // failed street cannot silently remove all cascade coverage.
                if (p.mutation == Mutation::None) command.deal = slot == 1;
                else if (shown.room == 3 && canTrade(1, p.scrap, p.reactor, p.fused)) command.deal = 1;
            }
            return command;
        };
        while (s.tick < 24000 && s.phase != RunPhase::Victory && s.phase != RunPhase::Defeat) {
            if (depth == 1 && !lost && s.phase == RunPhase::Combat && bossFight(s)) {
                leave(true);
                lost = true;
            }
            if (depth == 3 && !left && s.phase == RunPhase::Travel) {
                leave(false);
                resume(false);
                left = true;
            }
            std::array<Input, MaxPlayers> commands{};
            commands[0] = pilot(s, 0);
            if (guest.connected()) {
                std::this_thread::sleep_until(next);
                next = Clock::now() + 8ms;
                const auto before = host.stats().commandsReceived;
                guest.submit(pilot(view, 1));
                pump();
                WAIT(host.stats().commandsReceived == before + 1);
                commands[1] = host.input(1);
            } else CHECK(host.awaitingResume() && depth == 1);
            sim.step(commands);
            publish();
        }
        std::cout << "Crew depth " << depth << " tick " << s.tick << " kills " << s.kills << " frames "
                  << frames << " active street/pin/focus frames " << street << "/" << pinned << "/" << focus
                  << " cascade cues " << cascades << " host errors " << host.stats().encodeFailures
                  << "/" << host.stats().rejected << "/" << host.stats().throttled << std::endl;
        CHECK(s.phase == RunPhase::Victory && (depth != 4 || (blackoutWon(s) && blackoutWon(view))));
        if (depth == 5) break;
        const auto epoch = host.epoch();
        CHECK(depth == 4 ? sim.enterArcology(map) : sim.nextDistrict(map));
        publish();
        CHECK(host.epoch() != epoch);
        if (depth == 1) {
            CHECK(lost && host.awaitingResume());
            resume(true);
            CHECK(guest.missedClears().previous);
        }
        CHECK(view.depth == depth + 1 && !view.tick);
    }
    CHECK(lost && left && street && pinned && focus && calls == 3 && purchases == 3 && cascades);
    CHECK(view.phase == RunPhase::Victory && view.siege && view.depth == 5);
    CHECK(host.stats().snapshotsSent == frames && !host.stats().droppedEvents && guest.stats().deltaSnapshots);
    std::cout << "Crew: five clears, Blackout, Ark, lost crossing and clean rejoin, "
              << frames << " frames decoded.\n";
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
            checkGrid(view, s);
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
        if (argc == 2 && std::string_view(argv[1]) == "--arcology-wave") { spawnReplay(); arcologyWave(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--crew-soak") { crewSoak(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--pressure") { pressure(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--mixed-ping") { mixedLatency(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--choices") { choices(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--raid") { raidChannel(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--replay") {
            effectBurst(); trimmedBurst(3, 0); trimmedBurst(6, 64); blackoutSnapshots(); relayPriority(); return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--routes") {
            routeCalls(); offerAuthority(); failedSnapshot(); return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--retry") {
            retrySeat(); lostAcrossDistrict(); delayedReceipt(); claimBoundaries(); return 0;
        }
        if (argc == 2 && std::string_view(argv[1]) == "--victory-resume") { victoryResume(); return 0; }
        if (argc == 2 && std::string_view(argv[1]) == "--overdrive") {
            overdriveSnapshots(); spawnReplay(); rewardSnapshots(); focusSnapshots(); focusCall(); streetSnapshots(); lateSiegeJoin();
            emptyBeforeCompanion(); companionHandoff(); fullCompanionCrew(false); fullCompanionCrew(true);
            failedSnapshot(); packetLimits();
            offerAuthority(); choiceRetry(); expedition(); return 0;
        }
        addressAndKey();
        party();
        dedicatedParty();
        rejoin();
        deferredDisconnect();
        snapshotFlags();
        overdriveSnapshots();
        spawnReplay();
        rewardSnapshots();
        focusSnapshots();
        focusCall();
        streetSnapshots();
        lateSiegeJoin();
        emptyBeforeCompanion();
        companionHandoff();
        fullCompanionCrew(false);
        fullCompanionCrew(true);
        blackoutSnapshots();
        relayPriority();
        failedSnapshot();
        packetLimits();
        combat(Diver::Vesper, Diver::Vesper);
        combat(Diver::Rook, Diver::Sable);
        combat(Diver::Sable, Diver::Rook);
        combat(Diver::Sable, Diver::Mote);
        lossRecovery();
        routeCalls();
        raidChannel();
        effectBurst();
        trimmedBurst(3, 0);
        trimmedBurst(6, 64);
        crowdRecovery();
        deployment();
        choices();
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
