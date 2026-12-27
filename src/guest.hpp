#pragma once
#include "game.hpp"

#include <cstdint>
#include <memory>

namespace ml {

// Guest-only display state. Sim, input decisions and run menus always use the
// host snapshot. Never feed a sampled pose back to the authoritative world.
class GuestView final {
public:
    // Applied reconciliation distance in metres per continuous local draw.
    // The remote target delay is in milliseconds, independent of round trip.
    struct Metrics {
        float meanCorrection{}, maxCorrection{}, interpolationMs{};
        std::uint32_t samples{}, hardSnaps{}, predictedActions{};
        // feedbackP95Ms is time to a matching ACKed host pose, not time
        // to the local preview. Empty distributions report zero.
        float p95Correction{}, feedbackP95Ms{}, snapshotGapMaxMs{};
        std::uint32_t confirmedActions{};
        std::uint32_t previewedLaunches{}, matchedLaunches{};
        float launchLeadP95Ms{}; // Local cue to a matched host event.
    };
    [[nodiscard]] Metrics metrics() const;

    GuestView();
    ~GuestView();
    GuestView(const GuestView&) = delete;
    GuestView& operator=(const GuestView&) = delete;
    GuestView(GuestView&&) noexcept;
    GuestView& operator=(GuestView&&) noexcept;

    // Reset before the first receive of a different session or Net::epoch().
    void reset();
    void receive(const State& state, int slot, std::uint32_t acknowledged);
    void submit(Input command, std::uint32_t sequence);

    // Call once per displayed frame. Events buffered since the last sample
    // are transferred exactly once, even across multiple receive calls.
    State sample(const Map&, float dt);

    // Use the same sampled State either side of the visual/audio pass.
    // Restore raw host events before recording telemetry or inspecting results.
    void presentCues(State& shown);
    void restoreEvents(State& shown);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace ml
