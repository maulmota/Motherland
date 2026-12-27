#pragma once
#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace ml::locomotion {

// Steering is a unit-speed intent, before speed bonuses, movement penalties,
// collision or a weapon's lunge. Feeding resolved velocity back into this
// helper would turn the lunge into a second impulse on the following tick.
inline Vec2 steer(Vec2 drive, Vec2 requested, float dt = TickDt) {
    const float magnitude = lengthSq(requested);
    if (!std::isfinite(magnitude)) requested = {};
    else if (magnitude > 1.f) requested *= 1.f / std::sqrt(magnitude);
    if (!std::isfinite(lengthSq(drive))) drive = {};
    const Vec2 change = requested - drive;
    const float gap = length(change);
    // A direction change rounds a corner over several steps. A true reversal
    // brakes through zero without picking a side or drifting across a hazard.
    // Pick up speed sooner from a standing start and stop within a boot length.
    const float rate = lengthSq(requested)<1.e-6f || lengthSq(drive)<1.e-6f ? 30.f : 17.f;
    const float step = rate * std::max(0.f, dt);
    return gap <= step ? requested : drive + change * (step / gap);
}

// Bounded shortest-arc pivot with a constant angular braking distance near
// the target. Analytic integration preserves the endpoint across split frames.
// Only for walking/idle. Dash and attack heading belong to the action itself.
inline float face(float from, float to, float dt = TickDt, float speed = 17.f) {
    constexpr float tau = std::numbers::pi_v<float> * 2.f;
    constexpr float brake = .58f;
    float delta = std::remainder(to - from, tau);
    // The wire rounds yaw to 1/8192 radian. Resolve near-opposite headings
    // the same way on either side of that rounding boundary.
    if (delta < -.5f * tau + .00025f) delta += tau;
    const float remaining = std::abs(delta);
    float budget = speed * std::max(0.f, dt);
    const float constant = std::max(0.f, remaining - brake);
    if (budget < constant)
        return std::remainder(from + std::copysign(budget, delta), tau);
    budget -= constant;
    const float u = std::sqrt(std::min(remaining, brake) / brake) - budget / (2.f * brake);
    if (u <= 0.f) return std::remainder(to, tau);
    return std::remainder(to - std::copysign(brake * u * u, delta), tau);
}

} // namespace ml::locomotion
