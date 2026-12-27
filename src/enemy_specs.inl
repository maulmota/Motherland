struct Body { float radius, speed, hp; };
constexpr Body bodies[] = {
    {0.48f, 3.80f,  37.0f}, {0.56f, 2.90f, 51.0f},
    {0.83f, 2.70f, 132.0f}, {1.08f, 3.20f,308.0f},
    {1.72f, 2.45f,1390.0f},
    {0.48f, 4.25f,  44.0f}, // Raider
    {0.53f, 3.15f,  55.0f}, // Gunner
    {0.46f, 3.65f,  42.0f}, // Drone
    {1.04f, 2.60f, 158.0f}, // Breaker
    {0.65f, 3.35f, 102.0f}, // Warden
    {0.51f, 3.45f,  64.0f}  // Hexer
};
static_assert(std::size(bodies)==unsigned(EnemyKind::Hexer)+1);

// The small orange-striped variant remains a one-cut kill even in a
// four-person run. Group size scales instead of hit points for these mobs.
constexpr float swarmRadius = 0.39f;
inline bool swarm(const Enemy& e) { return e.kind==EnemyKind::Hound && e.radius<=0.42f; }

struct Move {
    float windup, strike, recovery;
    float damage, reach, radius;
    // A running blow travels during Windup. Reach includes the gap between
    // the body at rest and the centre of the announced hit.
    float runStart{}, gap{};
};
constexpr Move pattern(EnemyKind kind, int index) {
    switch (kind) {
    case EnemyKind::Hound:   return {0.46f,0.13f,0.36f, 8,1.22f,1.12f};
    case EnemyKind::Spitter: return {0.73f,0.18f,0.48f,10,0.00f,0.24f};
    case EnemyKind::Brute:   return {0.93f,0.24f,0.72f,18,1.65f,2.45f};
    case EnemyKind::Raider:  return {0.55f,0.18f,0.52f,10,3.00f,1.12f,0.60f,1.00f};
    case EnemyKind::Gunner:  return {0.85f,0.20f,0.65f, 8,10.5f,0.18f};
    case EnemyKind::Drone:   return {1.00f,0.20f,0.65f,12,12.0f,0.52f};
    case EnemyKind::Breaker: return {1.20f,0.30f,0.95f,19,6.00f,2.25f,0.50f,1.20f};
    case EnemyKind::Warden:  return {0.90f,0.24f,0.82f,15,1.55f,1.55f};
    case EnemyKind::Hexer:   return {1.06f,0.24f,0.75f,11,9.50f,1.90f};
    case EnemyKind::Elite:
        if (index == 0)      return {0.85f,0.22f,0.75f,20,9.50f,1.16f};
        return                      {0.91f,0.26f,0.72f,19,0.00f,3.30f};
    case EnemyKind::Boss:
        if (index == 0)      return {1.04f,0.32f,0.94f,25,2.40f,4.35f};
        if (index == 1)      return {0.97f,0.27f,0.94f,13,0.00f,0.29f};
        if (index == 2)      return {1.27f,0.32f,0.94f,21,0.00f,2.50f};
        return                      {1.36f,0.26f,0.94f,18,0.00f,2.25f};
    }
    return {};
}
