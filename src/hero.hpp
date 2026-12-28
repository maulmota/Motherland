#pragma once

#include "game.hpp"
#include "geo.hpp"
#include <array>

namespace ml {

// Attachment points come from the same solver that places the weapon.
// The blade tip, hammer face, carbine muzzle or orrery crystal is the live end.
// Mote's base is the floating staff's foot. Bolts travel along player yaw.
// Edge is a unit vector in the weapon frame, also used for trail orientation.
struct BladePose {
    Vector3 base{}, tip{}, edge{}, leftHand{}, rightHand{};
    float power{}; // 0..1 attack envelope, including brief follow-through
};

// Optional CPU-only attachment points, ordered left then right. Contact
// points are on the actual front and back of the lowest boot ring.
struct HeroSkeleton {
    std::array<Vector3,2> shoulder, elbow, hip, knee, ankle, toe, heel;
    Vector3 head, look;
    BladePose blade;
};
[[nodiscard]] HeroSkeleton heroSkeleton(const Player& player, float seconds);

// Sampling a normalized action phase is useful for subframe trail points.
// Omit the override to follow the current player state exactly.
[[nodiscard]] BladePose heroBlade(const Player& player, float seconds, float phase = -1.f);
// Livery 0 is always the local rescue suit. Other suits use 1..3 in
// roster order with the local entry removed. This is presentation only.
BladePose drawHero(Geo& geometry, const Player& player, float seconds);
BladePose drawHero(Geo& geometry, const Player& player, float seconds, int livery);

} // namespace ml
