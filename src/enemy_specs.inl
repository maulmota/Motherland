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
    {0.51f, 3.45f,  64.0f}, // Hexer
    {0.48f, 4.95f,  46.0f}, // Skater
    {0.91f, 2.40f, 118.0f}, // Howitzer
    {0.43f, 5.10f,  35.0f}, // Leech
    {0.60f, 3.05f,  72.0f}  // Conduit
};
static_assert(std::size(bodies)==enemyKindCount);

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
    case EnemyKind::Skater:  return {0.85f,0.30f,0.70f,11,6.25f,0.62f,0.62f,0.95f};
    case EnemyKind::Howitzer:return {1.35f,0.65f,0.95f,14,13.0f,2.05f};
    case EnemyKind::Leech:   return {0.70f,0.35f,0.55f, 7,2.65f,1.00f,0.60f,1.05f};
    case EnemyKind::Conduit: return {1.25f,0.30f,0.85f,10,10.5f,2.12f};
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
