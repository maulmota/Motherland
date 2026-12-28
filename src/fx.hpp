#pragma once

#include "game.hpp"
#include "geo.hpp"
#include <memory>
#include <vector>

namespace ml {

// Append live danger borders for an alpha-blended pass after additive effects.
// Depth-test against the street and actors without writing to scene depth.
// Friendly Slam mines only appear in Fx::draw, never in this warning pass.
// Returns the first vertex in the imminent edge-only suffix. Draw it over
// crowd occluders without repainting any floor tint or countdown hands.
int drawDangerRims(Geo& rims, const State& state);

// Presentation-only. One instance for a viewport, including all co-op actors.
// Pass new State::events once per tick; advance intermediate frames with no events.
// dt is elapsed presentation time (seconds), excluding pauses. Use reset on replays.
class Fx final {
public:
    Fx();
    ~Fx();
    Fx(Fx&&) noexcept;
    Fx& operator=(Fx&&) noexcept;
    Fx(const Fx&) = delete;
    Fx& operator=(const Fx&) = delete;

    void reset();
    void update(const State&, float dt, int localPlayer = 0);
    // Appends geometry. The additive pass is two-sided, depth-tested, no depth writes.
    // Optional smoke uses alpha compositing before the additive pass.
    // Attacks retain their event-time anchors. Mote's channel retargets on
    // each confirmed pulse. Frost shells track enemy IDs and salvage follows
    // its original recipient. Lower detail retains contact shapes and timing.
    void draw(Geo& opaque, Geo& additive, std::vector<Light>& lights, Vector3 viewDir,
              Geo* smoke = nullptr, bool high = true) const;
    // Dimensionless impulse envelope [0,1]. Scale by user camera comfort settings.
    [[nodiscard]] float kick() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace ml
