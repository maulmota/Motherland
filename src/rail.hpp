#pragma once
#include "game.hpp"
#include <cmath>
#include <limits>
#include <numbers>

namespace ml {
// The read-only sight and the server trace use the same obstruction and
// contact tests. Only the server simulation deals damage and consumes cells.
inline float shotLength(const Map& map, Vec2 origin, Vec2 forward, float reach) {
    if (map.clearSegment(origin,origin+forward*reach)) return reach;
    float lo=0, hi=reach;
    // Resolve the first blocked point to within a millimetre.
    for (int pass=0; pass<14; ++pass) {
        const float t = (lo+hi)*.5f;
        if (map.clearSegment(origin,origin+forward*t)) lo=t;
        else hi=t;
    }
    return lo;
}

// A small, line-of-sight limited correction helps a moving scatter shot.
// The local reticle and the authoritative volley must use the same heading.
inline float scatterHeading(const State& s,const Map& map,const Player& p) {
    float heading = p.yaw;
    float best = std::numeric_limits<float>::max();
    for (int i=0; i<s.enemyCount; ++i) {
        const Enemy& e = s.enemies[i];
        const Vec2 delta = e.pos-p.pos;
        const float d2 = lengthSq(delta);
        if (e.hp<=0 || d2<1e-6f || d2>4.25f*4.25f) continue;
        const float angle = yaw(delta);
        const float turn = std::abs(std::remainder(angle-p.yaw, 2.0f*std::numbers::pi_v<float>));
        const float score = turn+.012f*d2;
        if (turn>24*(std::numbers::pi_v<float>/180.f) || score>=best || !map.clearSegment(p.pos,e.pos)) continue;
        best = score;
        heading = angle;
    }
    return heading;
}

struct RailTrace {
    struct Contact { int index; float entry; };
    std::array<Contact, MaxEnemies> line{};
    int count{};
    Vec2 target{};
};
inline RailTrace traceRail(const State& s,const Map& map,const Player& p,bool power,bool finisher,unsigned cells) {
    const bool pierce = power || finisher;
    const float width = power ? .54f+.15f*float(cells) : finisher ? .38f : .21f;
    RailTrace result;
    auto& line = result.line;
    auto& count = result.count;
    const Vec2 axis = dir(p.yaw);
    const float reach = shotLength(map,p.pos,axis,p.reach+(power ? 2.f : 0.f));
    // Compare ray entry distances, not the order in the compacted enemy
    // array. A large foreground body can screen a small target behind it.
    for (int i=0; i<s.enemyCount; ++i) {
        const Enemy& e = s.enemies[i];
        if (e.hp<=0) continue;
        const Vec2 delta = e.pos-p.pos;
        const float along = dot(delta,axis);
        if (along<0 || along>reach+e.radius) continue;
        const float across = delta.x*axis.z-delta.z*axis.x;
        const float chord = (e.radius+width)*(e.radius+width)-across*across;
        if (chord<0 || !map.clearSegment(p.pos,e.pos)) continue;
        line[count++] = {i,std::max(0.f,along-std::sqrt(chord))};
    }
    std::sort(line.begin(),line.begin()+count,[](RailTrace::Contact a, RailTrace::Contact b){
        return a.entry==b.entry ? a.index<b.index : a.entry<b.entry;
    });
    const Enemy* first = count ? &s.enemies[line[0].index] : nullptr;
    const float end = !pierce && first ? std::min(reach,dot(first->pos-p.pos,axis)) : reach;
    result.target = p.pos + axis*end;
    return result;
}
} // namespace ml
