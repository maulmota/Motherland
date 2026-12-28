#pragma once
#include "game.hpp"
#include <cstdint>
#include <memory>
#include <string_view>

namespace ml {

inline constexpr std::uint16_t DefaultNetPort = 42963;
inline constexpr std::uint32_t NetProtocol = 0x4D4C0011u; // "ML", wire revision 17.

// Single-threaded game-loop endpoint. Only the host runs Sim. A dedicated
// server runs the same game without occupying a local player slot.
// Clients render snapshots and send intent. No platform headers leak into the renderer.
class Net final {
public:
    Net();
    ~Net();
    Net(const Net&) = delete;
    Net& operator=(const Net&) = delete;

    // Host with an empty key to create an eight-character invite. Port 0 selects a
    // free local port. The third argument is for loopback-only play and tests.
    bool host(std::uint16_t port = DefaultNetPort, std::string_view key = {},
              bool loopbackOnly = false, bool dedicated = false, int startParty = 1);
    // Starts a non-blocking connection. A valid return keeps the seat's existing
    // diver and loadout. New arrivals request both. Poll even while in menus.
    bool join(std::string_view address, std::uint16_t port, std::string_view key,
              Diver diver = Diver::Vesper, bool alternate = false, std::uint8_t tune = 0);
    // Offline guest after transport loss. Retry the last accepted endpoint
    // and invite without joining as a new diver if the claim has expired.
    bool canResume() const;
    bool retry();                 // Begins an asynchronous return. Poll as for join().
    void poll();
    void close();

    bool hosting() const;
    bool dedicated() const;       // Dedicated authority or guest admitted by one.
    int startParty() const;       // Initial dedicated threshold, then one after the first district.
    bool joining() const;
    bool connected() const;       // Active host or accepted client.
    int slot() const;             // Local player 0..3. Dedicated authority and offline return -1.
    std::uint8_t roster() const;  // Human seats only. State::bots belongs to the simulation.
    // Host-side assignments for occupied guest seats. Use roster() for occupancy.
    // A local host chooses independently. Guests read the authoritative snapshot.
    Party party() const;
    // Occupied guest seats only. Bits 0..3 choose alternate primaries,
    // 4..7 swap mobility skills, and 8..11 swap ultimates.
    PartyKits alternates() const;
    // Only a vacant host seat with a live ticket lost to a transport failure.
    // A clean departure can still rejoin, but never holds up the next district.
    bool awaitingResume() const;
    bool resumed() const;           // Guest was admitted on a live claim in this epoch.
    MissedClears missedClears() const; // Guest receipt for the current and prior district.
    // Host: consume both sticky masks just before applying the next roster.
    // First release vacated seats, then add the current roster. Pass the same
    // resume mask to both calls so an unrelated rejoin keeps its progression.
    // dropped receives the subset lost to transport with a live return ticket.
    std::uint8_t takeVacated(std::uint8_t* dropped=nullptr);
    std::uint8_t takeResumed();
    std::uint16_t port() const;
    int ping() const;             // Smoothed round-trip milliseconds, worst guest on host.
    int ping(int slot) const;    // Host only. Zero for a local, absent or unsampled seat.
    std::uint32_t epoch() const;  // Changes on each district or same-seed restart. Zero offline.
    std::uint32_t submitted() const;    // Local guest command sequence in this epoch.
    std::uint32_t acknowledged() const; // Highest guest sequence consumed by the host.
    std::string_view key() const;
    std::string_view status() const;

    // Host, once per simulation tick: consume each guest's input before step,
    // then publish after step. Snapshots are rate-limited internally to 20 Hz.
    Input input(int slot);
    void publish(const State&);

    // Client: submit at 60 Hz. After poll(), receive the latest complete snapshot
    // if one is available. Accepted events are delivered once per receive.
    void submit(const Input&);
    bool receive(State&);

    struct Stats {
        std::uint64_t bytesSent{}, bytesReceived{}, snapshotsSent{}, snapshotsReceived{};
        std::uint64_t commandsReceived{}, rejected{}, droppedEvents{}, throttled{}, oversizedSnapshots{};
        std::uint64_t recoveredEdges{}, trimmedReplays{}, encodeFailures{};
        // Per-recipient counts. Repair bytes exclude UDP and ENet headers.
        std::uint64_t deltaSnapshots{}, protectedSnapshots{}, repairedSnapshots{}, repairBytes{};
        std::uint32_t lastSnapshotBytes{}, maxSnapshotBytes{}; // Serialized, before compression.
        std::uint32_t lastPacketBytes{}, maxPacketBytes{};     // Compressed application message.
        std::uint32_t lastFlushBytes{}, maxFlushBytes{};       // Host UDP payload, all recipients.
        std::uint32_t maxEnemies{}, maxHazards{}, maxEvents{};
    };
    Stats stats() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace ml
