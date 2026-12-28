#include "guest.hpp"
#include "locomotion.hpp"
#include "modifiers.hpp"
#include "rail.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace ml {
namespace {

using U32 = std::uint32_t;

constexpr int History = 6;
constexpr int PredictionTicks = 40;   // 667 ms covers high RTT, 20 Hz sampling and short packet bursts.
constexpr float PlayerRadius = .38f;
constexpr float HeroStride = 3.2f;
constexpr float EnemyStride = 25.6f;
constexpr float Tau = 2 * std::numbers::pi_v<float>;
constexpr double DelayTicks = 2.5;    // Nominal 42 ms at 60 Hz. Grows to 92 ms on a jittery link.
constexpr double CoastTicks = 3.5;

bool later(U32 a, U32 b) { return a != b && a - b < 0x80000000u; }
bool live(RunPhase phase) { return phase == RunPhase::Combat || phase == RunPhase::Travel; }
bool walking(Action action) { return action == Action::Idle || action == Action::Run; }
bool mobile(const Player& p) { return p.active && p.hp > 0 && !p.choosing && p.action != Action::Down; }
float unit(float x) { return std::clamp(x, 0.f, 1.f); }
float approach(float rate, float dt) { return 1.f - std::exp(-rate * dt); }
float turn(float a, float b, float t) { return std::remainder(a + std::remainder(b - a, Tau) * t, Tau); }
float wrap(float x, float period) { return x - period * std::floor(x / period); }
float cycle(float a, float b, float t, float period) { return wrap(a + std::remainder(b - a, period) * t, period); }

Vec2 limited(Vec2 v, float maxLength) {
    const auto d2 = lengthSq(v);
    if (!std::isfinite(d2)) return {};
    return d2 > maxLength * maxLength ? v * (maxLength / std::sqrt(d2)) : v;
}

float walkSpeed(const Player& p) {
    return diverWalk(p.diver) * movementScale(p);
}

float phaseAt(float phase, float duration, float elapsed) {
    return duration > .001f ? unit(phase + elapsed / duration) : phase;
}

// FX builds ribbons from consecutive poses. Small clock corrections must never
// rewind the same swing and cause another ribbon to be emitted.
bool sameMove(const Player& a, const Player& b) {
    return a.active && b.active && a.diver == b.diver && a.action == b.action &&
           a.combo == b.combo && a.element == b.element &&
           (a.diver != Diver::Mote || a.castingUltimate == b.castingUltimate);
}

template<class T, std::size_t N>
const T* keyed(const std::array<T, N>& objects, int count, const T& key, int hint) {
    // Stable packet order is common even at the crowd cap. Handle swaps,
    // compaction and ID replacement explicitly when a slot no longer matches.
    if (hint < count && objects[hint].id == key.id && objects[hint].kind == key.kind) return &objects[hint];
    for (int i = 0; i < count; ++i)
        if (objects[i].id == key.id && objects[i].kind == key.kind) return &objects[i];
    return nullptr;
}

// Render time moves forward even when a late packet crosses an earlier estimate.
// Only transforms use the buffered clock. Presence, health, targets, turns of
// combat and newly arriving events are always from the newest host state.
struct Window {
    const State& a;
    const State& b;
    float blend;
    float coast;

    Vec2 position(const Map& map, Vec2 from, Vec2 to, Vec2 velocity, float radius) const {
        if (lengthSq(to - from) > 4.5f * 4.5f) return to;
        if (coast > 0) return map.move(to, limited(velocity * coast, 1.75f), radius);
        if (from == to || blend >= 1) return to;
        return map.move(from, (to - from) * blend, radius);
    }

    float stride(float from, float to, float speed, float period) const {
        return wrap(cycle(from, to, blend, period) + speed * coast, period);
    }
};

#include "guest_motion.inl"

struct Intent {
    Input input{};
    U32 sequence{};
    Motor after{};
    bool replayed{};
    Action preview{Action::Idle};
    int combo{};
    double started{};
};

// Fixed-cost recording, nearest millimetre or millisecond. Quantiles are
// queried only when the session requests a report.
struct Histogram {
    std::array<U32, 2049> bins{};
    void record(float value) {
        ++bins[std::clamp(int(std::lround(value)), 0, int(bins.size()-1))];
    }
    float p95(U32 count) const {
        if (!count) return 0.f;
        U32 rank = count - count/20;
        for (std::size_t i = 0; i < bins.size(); ++i) {
            if (bins[i] >= rank) return static_cast<float>(i);
            rank -= bins[i];
        }
        return 0.f;
    }
};

#include "guest_cues.inl"

} // namespace

struct GuestView::Impl {
    std::array<State, History> frames{};
    int head{-1}, count{}, local{-1};
    State displayed{};
    bool visible{}, fresh{};
    double clock{}, rate{1}, delay{DelayTicks}, interval{};
    float age{};
    Metrics metrics{};
    Histogram corrections{}, confirmations{}, launchLead{};
    WeaponCues cues{};
    double displayTime{};

    std::array<Event, MaxEvents> events{};
    int eventCount{};
    std::array<Intent, PredictionTicks> pending{};
    int firstPending{}, pendingCount{}, newInputs{}, receivedCount{};
    U32 submitted{}, acknowledged{};
    Motor anchor{};
    float commandAge{1}, fraction{};
    bool tracking{}, routing{};
    Vec2 waypoint{}, routeGoal{};
    float blocked{};

    Intent& intent(int n) { return pending[(firstPending + n) % PredictionTicks]; }

    const State& frame(int back = 0) const { return frames[(head + History - back) % History]; }

    void stopPredicting() {
        firstPending = pendingCount = newInputs = receivedCount = 0;
        anchor = {};
        cues.cancel();
        commandAge = 1;
        fraction = 0;
        tracking = routing = false;
        blocked = 0;
    }

    void reset() {
        head = local = -1;
        count = eventCount = 0;
        acknowledged = submitted = 0;
        visible = fresh = false;
        clock = interval = age = 0;
        delay = DelayTicks;
        rate = 1;
        metrics = {};
        corrections = {};
        confirmations = {};
        launchLead = {};
        cues.clear();
        displayTime = 0;
        stopPredicting();
    }

    void appendEvents(const State& s) {
        const int n = std::clamp(s.eventCount, 0, MaxEvents);
        const int keep = std::min(eventCount, MaxEvents - n);
        if (keep < eventCount) std::move(events.begin() + eventCount - keep, events.begin() + eventCount, events.begin());
        std::copy_n(s.events.begin(), n, events.begin() + keep);
        eventCount = keep + n;
    }

    void receive(const State& s, int slot, U32 ack) {
        if (slot < 0 || slot >= MaxPlayers) slot = -1;
        if (count && (local != slot || s.seed != frame().seed)) reset();
        if (count && s.tick < frame().tick) return; // The caller resets explicitly on an epoch change.
        local = slot;
        const bool first = count == 0;
        const bool newTick = first || s.tick != frame().tick;
        const bool cut = first || !visible || !live(s.phase) || !live(frame().phase);
        const bool stalled = !cut && s.tick - frame().tick > 12;
        if (newTick) appendEvents(s);
        if (newTick && !first && live(s.phase) && live(frame().phase))
            metrics.snapshotGapMaxMs = std::max(metrics.snapshotGapMaxMs, float(interval * 1000.));
        if (first || later(ack, acknowledged)) {
            acknowledged = ack;
            if (first || later(ack, submitted)) submitted = ack;
            while (pendingCount && !later(intent(0).sequence, ack)) {
                const Intent& consumed = intent(0);
                if (local >= 0 && !walking(consumed.preview) && live(s.phase)) {
                    const Player& p = s.players[local];
                    if (mobile(p) && p.diver == frame().players[local].diver && p.action == consumed.preview &&
                        (p.action != Action::Attack || p.combo == consumed.combo)) {
                        ++metrics.confirmedActions;
                        confirmations.record(float((displayTime - consumed.started) * 1000.));
                    }
                }
                if (consumed.replayed) anchor = consumed.after;
                else if (local >= 0) anchor.seed(s.players[local]);
                firstPending = (firstPending + 1) % PredictionTicks;
                --pendingCount;
            }
            newInputs = std::min(newInputs, pendingCount);
        }
        if (local < 0 || !live(s.phase) || !mobile(s.players[local])) {
            stopPredicting();
        } else {
            const auto& p = s.players[local];
            const bool replace = first || !live(frame().phase) || !mobile(frame().players[local])
                              || p.diver != frame().players[local].diver;
            // A Sable dash alone can move 4.8 m between lost packets.
            const bool warp = !replace && dist(p.pos, frame().players[local].pos) >= 6.5f;
            if (replace || warp) {
                if (warp && visible) ++metrics.hardSnaps;
                stopPredicting();
                cues.clear();
                anchor.seed(p);
            } else if (commandAge >= .09f && !pendingCount) {
                anchor.seed(p);
            } else anchor.reconcile(p);
        }

        if (cut || stalled) {
            // Discard stale remote brackets after a stall, while preserving
            // the local smoothing origin if this is still the same body.
            count = 0;
            visible = stalled;
            delay = stalled ? 5.5 : DelayTicks;
            clock = static_cast<double>(s.tick) - delay;
            rate = 1;
        } else if (newTick) {
            // Subtract the *host* tick gap from the display interval. Constant
            // latency costs no extra buffer. A dropped snapshot (6+ ticks)
            // temporarily buys more runway for the next burst of loss.
            const double gap = s.tick - frame().tick;
            const double jitter = std::abs(interval / TickDt - gap);
            const double missing = std::max(0.0, gap - 3.0);
            const double want = DelayTicks + std::min(3.0, jitter * 1.2 + missing * .55);
            delay += (want - delay) * (want > delay ? .24 : .075);
            const double error = static_cast<double>(s.tick) - delay - clock;
            rate = std::clamp(1.0 + .085 * error, .84, 1.16);
            if (error > 6.0) clock = static_cast<double>(s.tick) - delay;
        }
        if (newTick || !count) {
            head = (head + 1) % History;
            count = std::min(History, count + 1);
            age = 0;
            interval = 0;
            receivedCount = pendingCount;
            fresh = true;
        }
        auto& dst = frames[head];
        dst = s;
        dst.enemyCount = std::clamp(s.enemyCount, 0, MaxEnemies);
        dst.hazardCount = std::clamp(s.hazardCount, 0, MaxHazards);
        dst.pickupCount = std::clamp(s.pickupCount, 0, MaxPickups);
        dst.eventCount = 0;
    }

    void submit(Input input, U32 sequence) {
        if (!count || local < 0 || !live(frame().phase) || !mobile(frame().players[local])) return;
        if (!later(sequence, submitted) || !later(sequence, acknowledged)) return;
        submitted = sequence;
        const auto& p = frame().players[local];
        input.move = limited(input.move, 1);
        input.aim = std::isfinite(input.aim) ? std::remainder(input.aim, Tau) : p.yaw;
        // Keep the oldest unconfirmed edges in chronological order. If the
        // host stops consuming input, freeze at the horizon instead of silently
        // replacing the dash that the following recovery depended on.
        if (pendingCount == PredictionTicks) return;
        intent(pendingCount++) = {input, sequence};
        ++newInputs;
        commandAge = 0;
    }

    Window window(float dt) {
        const double newest = frame().tick;
        interval += dt;
        clock = std::min(newest + CoastTicks, clock + rate * dt / TickDt);
        int back = 0;
        while (back + 1 < count && frame(back + 1).tick > clock) ++back;
        const auto& b = frame(back);
        const auto& a = frame(std::min(back + 1, count - 1));
        const float mix = a.tick == b.tick ? 1.f : unit(static_cast<float>((clock - a.tick) / (b.tick - a.tick)));
        return {a, b, mix, static_cast<float>(std::max(0.0, clock - newest)) * TickDt};
    }

    void remotePlayer(Player& p, int slot, const Map& map, const Window& w) const {
        if (!mobile(p)) return;
        const auto& a = w.a.players[slot];
        const auto& b = w.b.players[slot];
        // Keep the blink endpoint. Interpolating between the two packets
        // straddling that tick would visibly drag the hero back to takeoff.
        if (p.diver == Diver::Mote && (p.action == Action::Dash ||
            (a.action == Action::Dash && a.phase < moteBlinkPhase) ||
            b.dashCd > a.dashCd + .1f)) return; // a lost packet can hide the entire blink
        if (mobile(a) && mobile(b) && a.diver == p.diver && b.diver == p.diver && dist(a.pos, p.pos) < 5.f) {
            p.pos = w.position(map, a.pos, b.pos, p.vel, PlayerRadius);
            p.stride = w.stride(a.stride, b.stride, length(p.vel), HeroStride);
            if (walking(p.action) && walking(a.action) && walking(b.action)) {
                p.yaw = turn(a.yaw, b.yaw, w.blend);
                p.vel = a.vel + (b.vel - a.vel) * w.blend;
            }
        }
    }

    void remoteEnemies(State& out, const Map& map, const Window& w) const {
        for (int i = 0; i < out.enemyCount; ++i) {
            auto& e = out.enemies[i];
            const auto* a = keyed(w.a.enemies, w.a.enemyCount, e, i);
            const auto* b = keyed(w.b.enemies, w.b.enemyCount, e, i);
            if (a && b && e.action != EnemyAction::Dead && dist(a->pos, e.pos) < 4.5f) {
                e.pos = w.position(map, a->pos, b->pos, e.vel, std::clamp(e.radius, .01f, 2.f));
                e.stride = w.stride(a->stride, b->stride, length(e.vel), EnemyStride);
                if (e.action == EnemyAction::Chase && a->action == b->action && b->action == e.action)
                    e.yaw = turn(a->yaw, b->yaw, w.blend);
            }
            // A telegraph uses the current target and its current countdown
            // immediately. Delaying its clock would conceal part of the warning.
            if (e.action != EnemyAction::Chase && (e.action != EnemyAction::Idle || e.pattern>=0))
                e.phase = phaseAt(e.phase, e.duration, std::min(age, .05f));
            if (visible && (e.action == EnemyAction::Windup || e.action == EnemyAction::Strike ||
                            e.action == EnemyAction::Dead || e.action == EnemyAction::Idle)) {
                const auto* old = keyed(displayed.enemies, displayed.enemyCount, e, i);
                if (old && old->action == e.action && old->pattern == e.pattern && old->stage == e.stage)
                    e.phase = std::max(e.phase, old->phase);
            }
        }
    }

    void projectiles(State& out, const Map& map, const Window& w, float elapsed) const {
        const bool circuit = beamCircuit(out) && blackoutLive(out);
        for (int i = 0; i < out.hazardCount; ++i) {
            auto& h = out.hazards[i];
            // Only the relay shot has a fixed, locked one-second countdown.
            // Run out that warning even during silence. Late snapshots cannot
            // rewind it, and unrelated projectiles keep their 50 ms horizon.
            const bool relay = circuit && isRelayBeam(h);
            h.phase = phaseAt(h.phase, h.duration, relay ? age : std::min(age, .05f));
            if (visible) {
                const auto* old = keyed(displayed.hazards, displayed.hazardCount, h, i);
                if (old) {
                    const float prior = relay && isRelayBeam(*old)
                        ? phaseAt(old->phase, old->duration, elapsed) : old->phase;
                    h.phase = std::max(h.phase, prior);
                }
            }
            // A timer rounded down on the snapshot grid must end on the
            // impact frame, not one draw after it.
            if (relay && h.phase >= 1.f - 1.f/16384.f) h.phase = 1.f;
            if (h.kind != HazardKind::Bolt) continue;
            const auto* a = keyed(w.a.hazards, w.a.hazardCount, h, i);
            const auto* b = keyed(w.b.hazards, w.b.hazardCount, h, i);
            if (!a || !b || dist(a->pos, h.pos) > 5.f) continue;
            h.pos = w.position(map, a->pos, b->pos, h.vel, std::clamp(h.radius, .01f, 1.f));
        }
    }

    // The display can run at any rate. Resolve the fractional tick using
    // the last collision-tested velocity, with the exact dash easing curve.
    Vec2 substep(const Player& p, const Map& map, float seconds) const {
        if (seconds == 0 || p.action == Action::Idle) return p.pos;
        if (p.action == Action::Dash && p.duration > .001f) {
            // The blink is one discrete, collision-tested command. A
            // fractional draw must never advance or undo that command.
            if (p.diver == Diver::Mote) return p.pos;
            const float phase = phaseAt(p.phase, p.duration, seconds);
            return map.move(p.pos,dashOffset(map,p,p.phase,phase),PlayerRadius);
        }
        return map.move(p.pos, limited(p.vel * seconds, .24f), PlayerRadius);
    }

    void localPlayer(Player& p, const Map& map, float dt) {
        const Player& old = displayed.players[local];
        const bool continuous = tracking && visible && mobile(old) && old.diver == p.diver;
        const Vec2 base = map.walkable(p.pos, PlayerRadius) ? p.pos : map.nearestFree(p.pos, PlayerRadius);
        Vec2 goal = base, motion{};
        const float priorFraction = fraction;
        if (!pendingCount && commandAge >= .09f)
            fraction = std::fmod(std::max(0.f, fraction) + dt, TickDt);
        else fraction = std::clamp(fraction + dt - newInputs * TickDt, -.99f * TickDt, TickDt);

        // A long RTT with regular snapshots is healthy. A silent host gets
        // just 15 more predicted ticks, a brief hold, then a smooth return.
        // Downstream updates can keep arriving with a frozen input ACK.
        // A full history stops accepting commands and ages out independently.
        const bool stalled = age >= .35f || (pendingCount == PredictionTicks && commandAge >= .09f);
        const bool active = !stalled && (commandAge < .09f || age < .09f);
        const int steps = active ? std::min(pendingCount, receivedCount + 15) : 0;
        if (steps) {
            const int prior = std::min(steps, pendingCount - newInputs);
            Player body = p;
            body.pos = base;
            Motor motor = anchor;
            int start = -1;
            Vec2 from{};
            Vec2 before = substep(body, map, priorFraction);
            for (int i = 0; i < steps; ++i) {
                auto& item = intent(i);
                const Vec2 origin = body.pos;
                const bool early = i < 2 && motor.repeating && canCancelRepeat(body);
                const int combo = body.combo;
                const bool started = motor.step(body, item.input, map, frame());
                item.after = motor;
                item.replayed = true;
                if (started) { start = i; from = origin; }
                if (early && started && body.action == Action::Dash) {
                    cues.canceledCombo = combo;
                    cues.cancelCommand = item.sequence;
                }
                if (i >= prior) cues.release(body,item.sequence);
                if (i + 1 == prior) before = substep(body, map, priorFraction);
            }
            if (start >= 0 && !walking(body.action) && !sameMove(old, body) &&
                intent(start).preview == Action::Idle) {
                ++metrics.predictedActions;
                auto& preview = intent(start);
                preview.preview = body.action;
                preview.combo = body.combo;
                preview.started = displayTime;
                cues.start(map,body,local,from,preview.sequence);
            }
            goal = substep(body, map, fraction);
            // Split voluntary motion from the ACK correction. This preserves
            // the very first dash tick while easing a changed host position.
            motion = goal - before;
            p.vel = body.vel;
            p.yaw = body.yaw;
            p.action = body.action;
            if (!walking(p.action)) p.element = body.element;
            p.duration = body.duration;
            p.combo = body.combo;
            p.phase = phaseAt(body.phase, body.duration, fraction);
            p.castingUltimate = body.castingUltimate;
            p.stride = wrap(body.stride + (p.action == Action::Dash ? 0.f : length(body.vel) * fraction), HeroStride);
            if (walking(p.action)) {
                const Input& input = intent(steps - 1).input;
                const float heading = !diverRanged(p.diver) && lengthSq(input.move) > .001f ? yaw(input.move) : input.aim;
                p.yaw = continuous ? locomotion::face(body.yaw, heading, fraction) : heading;
            }
        } else if (stalled) {
            // The last host pose may be a swing already played to completion.
            // Return to its position without re-emitting a stale weapon trail.
            p.action = Action::Idle;
            p.phase = p.duration = 0;
            p.castingUltimate = false;
            p.vel = {};
        } else if (!walking(p.action)) {
            // Late join or no outstanding input. Briefly continue only the
            // action the host actually reports.
            const float elapsed = std::min(age, .05f);
            const float start = p.phase;
            p.phase = phaseAt(start, p.duration, elapsed);
            Vec2 delta = p.vel * elapsed;
            if (p.action == Action::Dash) delta = dashOffset(map,p,start,p.phase);
            const bool blink = p.diver == Diver::Mote && p.action == Action::Dash;
            goal = map.move(base,blink ? delta : limited(delta, 2.65f),PlayerRadius);
        }

        tracking = true;
        if (!continuous) {
            p.pos = goal;
            return;
        }
        // The crossing is voluntary motion. Easing the whole displacement
        // as an ACK correction would drag the caster through the blink.
        if (p.diver == Diver::Mote && p.action == Action::Dash && p.phase >= moteBlinkPhase &&
            (old.action != Action::Dash || old.phase < moteBlinkPhase)) motion = goal-old.pos;
        if (!walking(p.action) && sameMove(old,p)) p.phase = std::max(p.phase,old.phase);
        const bool dash = p.action == Action::Dash && !steps;
        const Vec2 moved = map.move(old.pos, motion, PlayerRadius);
        const Vec2 error = goal - moved;
        const float catchUp = std::clamp(11.f + 3.f * (length(error) - 2.5f), 11.f, 22.f);
        const float cap = dash ? (p.diver == Diver::Sable ? 60.f : 46.f) : catchUp;
        const Vec2 correction = limited(error * approach(dash ? 76.f : 19.f, dt), cap * dt);
        p.pos = map.move(moved, correction, PlayerRadius);
        // A missed dash can put the host on the opposite side of a kiosk.
        // Use the same radius-aware route as the world. A straight correction
        // can slide into the same dead end forever, or cut through the kiosk.
        const bool stuck = lengthSq(p.pos - moved) < .20f * lengthSq(correction);
        if (dt > 0 && lengthSq(error) > .55f * .55f && (routing || stuck) &&
            !map.clearSegment(moved, goal, PlayerRadius)) {
            if (!routing || dist(waypoint,moved) < .12f || dist(routeGoal,goal) > .9f ||
                !map.clearSegment(moved,waypoint,PlayerRadius)) {
                waypoint = map.pathWaypoint(moved,goal,PlayerRadius);
                routeGoal = goal;
            }
            routing = true;
            const Vec2 step = limited(waypoint - moved, catchUp * dt);
            p.pos = map.move(moved,step,PlayerRadius);
            blocked = lengthSq(p.pos - moved) < 1e-9f ? blocked + dt : 0.f;
            if (blocked > .20f) {
                // No connected route in the collision map. Only a genuine
                // discontinuity may relocate the player to the host's side.
                p.pos = goal;
                ++metrics.hardSnaps;
                routing = false;
                blocked = 0;
            }
        } else if (dt > 0) {
            routing = false;
            blocked = 0;
        }
        const float applied = dist(moved,p.pos);
        corrections.record(applied * 1000.f);
        ++metrics.samples;
        metrics.meanCorrection += (applied - metrics.meanCorrection) / metrics.samples;
        metrics.maxCorrection = std::max(metrics.maxCorrection, applied);
    }

    State sample(const Map& map, float dt) {
        if (!count) return {};
        const float elapsed = std::isfinite(dt) ? std::clamp(dt, 0.f, 1.f) : 0.f;
        const float step = std::min(elapsed, .05f);
        if (!fresh) age = std::min(1.f, age + elapsed);
        fresh = false;
        cues.beginFrame();
        const Window w = window(elapsed);
        State out = frame();
        if (live(out.phase)) {
            for (int i = 0; i < MaxPlayers; ++i) {
                auto& p = out.players[i];
                if (!mobile(p)) continue;
                if (i != local && !walking(p.action)) {
                    p.phase = phaseAt(p.phase, p.duration, std::min(age, .05f));
                    if (visible && sameMove(displayed.players[i], p))
                        p.phase = std::max(p.phase, displayed.players[i].phase);
                }
                if (i == local) localPlayer(p, map, step);
                else remotePlayer(p, i, map, w);
            }
            remoteEnemies(out, map, w);
            if (local>=0 && local<MaxPlayers) {
                auto& p=out.players[local];
                if (mobile(p) && p.action!=Action::Dash)
                    p.pos=separateFromChoir(map,out,p.pos,13.5f*step);
            }
            projectiles(out, map, w, elapsed);
            if (local >= 0) cues.finish(out,map,local,submitted);
        }
        displayTime += elapsed;
        newInputs = 0;
        commandAge = std::min(1.f, commandAge + elapsed);
        displayed = out;
        visible = true;
        // Keep the completed phase in local history to reject late copies,
        // but hide the lane from both the renderer and the dodge prompt.
        // Relay bits, damage and events still come only from the host.
        if (beamCircuit(out) && blackoutLive(out)) {
            auto first = out.hazards.begin();
            const auto end = std::remove_if(first, first + out.hazardCount,
                [](const Hazard& h) { return h.phase >= 1.f && isRelayBeam(h); });
            out.hazardCount = int(end - first);
        }
        out.eventCount = eventCount;
        std::copy_n(events.begin(), eventCount, out.events.begin());
        eventCount = 0;
        return out;
    }
};

GuestView::GuestView() : impl(std::make_unique<Impl>()) {}
GuestView::~GuestView() = default;
GuestView::GuestView(GuestView&&) noexcept = default;
GuestView& GuestView::operator=(GuestView&&) noexcept = default;
GuestView::Metrics GuestView::metrics() const {
    auto result = impl->metrics;
    result.interpolationMs = static_cast<float>(impl->delay * TickDt * 1000.);
    result.p95Correction = impl->corrections.p95(result.samples) * .001f;
    result.feedbackP95Ms = impl->confirmations.p95(result.confirmedActions);
    result.launchLeadP95Ms = impl->launchLead.p95(result.matchedLaunches);
    return result;
}
void GuestView::presentCues(State& shown) {
    if (!impl->visible || shown.seed != impl->displayed.seed || shown.tick != impl->displayed.tick) return;
    if (shown.eventCount < 0 || shown.eventCount > MaxEvents) return;
    impl->cues.present(shown,impl->local,impl->acknowledged,impl->displayTime,
                       impl->frame(),impl->metrics,impl->launchLead);
}
void GuestView::restoreEvents(State& shown) { impl->cues.restore(shown); }
void GuestView::reset() { impl->reset(); }
void GuestView::receive(const State& state, int slot, U32 acknowledged) { impl->receive(state, slot, acknowledged); }
void GuestView::submit(Input command, U32 sequence) { impl->submit(command, sequence); }
State GuestView::sample(const Map& map, float dt) { return impl->sample(map, dt); }

} // namespace ml
