#pragma once
#include "game.hpp"
#include "geo.hpp"

namespace ml {
    // Timed Idle emerges unless pattern == -1. A zero-duration Idle is
    // the standing pose for inspection. Dead uses target as the hit origin.
    // Both functions use world metres and presentation time in seconds.
    // The original Guardian has district equipment. Other boss forms carry independent rigs.
    void drawMonster(Geo& geo, const Enemy& enemy, float timeSeconds, Theme theme=Theme::Salt, float crowdPressure=0.f);
    // Ranged bore, attack edge for Raider, Warden and Breaker, or body centre.
    Vector3 monsterMuzzle(const Enemy& enemy, float timeSeconds);
    // Nominal standing height for overlay and shadow placement.
    float monsterHeight(EnemyKind kind);
    float monsterHeight(const Enemy& enemy);
}
