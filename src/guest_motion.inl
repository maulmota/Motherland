// Private to guest.cpp. Replay the kinematics of updateHero on a temporary
// Player. There is deliberately no Sim, hit query, resource award or event
// sink here. Only a projected pose can leave this code.
float remaining(float seconds) {
    return seconds <= TickDt + .00001f ? 0.f : seconds - TickDt;
}

float dashTravel(Diver diver, float from, float to) {
    const float a = 1 - from, b = 1 - to;
    return (a*a - b*b) * diverDashDistance(diver);
}

Vec2 dashOffset(const Map& map, const Player& p, float from, float to) {
    const Vec2 axis = dir(p.yaw);
    if (p.diver == Diver::Mote)
        return from < moteBlinkPhase && to >= moteBlinkPhase ? moteBlink(map,p.pos,axis) - p.pos : Vec2{};
    return axis * dashTravel(p.diver,from,to);
}

float lunge(const Player& p, float from) {
    if (diverRanged(p.diver)) return 0;
    constexpr float travel[]{.94f, .77f, 1.12f};
    const float distance = p.diver == Diver::Rook ? (p.combo == 0 ? .74f : .58f)
                                                  : travel[std::clamp(p.combo, 0, 2)];
    const auto thrust = [&](float phase) {
        const float t = unit((phase - .07f) / (diverAttackEnd(p.diver, p.combo) - .07f));
        return t*t*(3 - 2*t);
    };
    return distance * (thrust(p.phase) - thrust(from));
}

// Save only input-side history at each command. The host sends position,
// timers and ability state but does not serialize the controller's drive,
// buffered taps or button latches.
struct Motor {
    Vec2 drive{};
    float cut{}, cast{}, dash{}, ultimate{};
    bool held{}, heldRepeat{}, repeating{};
    Action action{};
    int combo{};
    float phase{}, consumed{};
    bool overdrive{};
    Element selected{};

    void reconcile(const Player& p) {
        if (walking(p.action)) selected = p.element;
        // The host may begin a held combo one tick before its local mirror.
        // Remember whether this ACKed command was a repeat even if the guest
        // still showed recovery when it was submitted. Never infer a new tap.
        if (canCancelRepeat(p) && (action != Action::Attack || p.combo != combo))
            repeating = heldRepeat;
        // A buffered edge can have been ACKed while the host is still in
        // the final tick of the preceding sweep. Restore only the unexpired
        // part of that tap, never an edge after a rejection while neutral.
        if (p.action == Action::Dash) {
            drive = {};
            dash = 0;
        } else if (action == Action::Dash && !walking(p.action) && p.dashCd <= 0 &&
                   phase * diverDashTime(p.diver) <= 2.1f * TickDt) {
            dash = std::max(dash, consumed);
        } else if (action == Action::Cast && p.action == Action::Attack &&
                   phase * diverCastTime(p.diver) <= 2.1f * TickDt) {
            if (overdrive && p.ultimate >= 100.f) ultimate = std::max(ultimate, consumed);
            if (!overdrive && p.castCd <= 0) cast = std::max(cast, consumed);
        }
    }

    void seed(const Player& p) {
        *this = {};
        selected = p.element;
        float steer = p.action == Action::Run ? 1.f : 0.f;
        if (p.action == Action::Cast) steer = diverSteerCast(p.diver);
        if (p.action == Action::Attack && diverRanged(p.diver))
            steer = diverSteerAttack(p.diver, p.combo, p.phase);
        if (steer > 0.f) drive = limited(p.vel / (walkSpeed(p) * steer), 1.f);
    }

    bool step(Player& p, const Input& input, const Map& map, const State& world) {
        const bool hammer = p.diver == Diver::Rook, ranged = diverRanged(p.diver);
        constexpr float chainWindow = .34f;
        consumed = remaining(consumed);
        p.chain = remaining(p.chain);
        advanceStatus(p);
        if (input.element >= 0 && input.element <= 2) selected = Element(input.element);
        else if (input.cycle) selected = Element((int(selected)+1)%3);

        cut = input.attack && !held ? .13f : remaining(cut);
        held = input.attack;
        heldRepeat = input.attack && cut <= 0;
        cast = input.cast ? .21f : remaining(cast);
        const float buffer = hammer ? .26f : p.action == Action::Attack && p.combo == 2 ? .29f : .17f;
        dash = input.dash ? buffer : remaining(dash);
        ultimate = input.ultimate && ultimate == 0 && p.ultimate >= 100.f ? .43f : remaining(ultimate);
        if (input.ultimate && ultimate == 0) ultimate = -1.f;

        // Input and host clocks can differ by a tick when two moves arrive
        // together. Preserve the submitted action's clock across small ACK
        // jitter, or recovery can finish early and begin a second combo that
        // never happened. A different action or a larger error wins outright.
        const bool cancelRepeat = repeating && canCancelRepeat(p) && dash > 0 && p.dashCd <= 0;
        const float incomingPhase = p.phase;
        // Never move an ACKed blink to the opposite side of its crossing.
        // Its position already includes all or none of the displacement.
        const bool blink = p.diver == Diver::Mote && p.action == Action::Dash;
        if (!walking(p.action) && action == p.action && combo == p.combo &&
            (!blink || (p.phase < moteBlinkPhase) == (phase < moteBlinkPhase)) &&
            std::abs(p.phase - phase)*p.duration <= 2.1f*TickDt) p.phase = phase;

        const bool neutral = walking(p.action);
        const bool recovery = (p.action == Action::Attack && p.phase >= diverAttackEnd(p.diver,p.combo))
                           || (p.action == Action::Cast && p.phase >= .55f);
        bool started = false;
        if (neutral || recovery || cancelRepeat) {
            const bool charged = ultimate > 0 && p.ultimate >= 100.f;
            const bool secondary = cast > 0 && p.castCd <= 0 && p.energy >= diverCastCost(p.diver);
            if (dash > 0 && p.dashCd <= 0) {
                if (cancelRepeat) {
                    const int length = hammer ? 2 : 3;
                    p.combo = (p.combo + length - 1) % length;
                }
                repeating = false;
                if (p.action == Action::Attack) p.chain = chainWindow;
                started = true;
                p.action = Action::Dash;
                p.castingUltimate = false;
                consumed = dash;
                p.phase = dash = 0;
                p.duration = diverDashTime(p.diver);
                p.yaw = lengthSq(input.move) > .04f ? yaw(input.move) : input.aim;
                const float reclaimed = purgeAfflictions(p);
                p.energy = std::min(p.maxEnergy, p.energy + reclaimed);
                p.dashCd = dashCooldown(p);
            } else if ((charged || secondary) && !(charged && neutral && cut > 0)) {
                started = true;
                p.action = Action::Cast;
                consumed = charged ? ultimate : cast;
                overdrive = charged;
                p.phase = p.chain = cast = 0;
                p.duration = diverCastTime(p.diver);
                p.yaw = input.aim;
                p.castingUltimate = charged;
                if (charged) {
                    ultimate = input.ultimate ? -1.f : 0.f;
                    p.ultimate = 0;
                } else {
                    p.castCd = powerCooldown(p);
                    p.energy -= diverCastCost(p.diver);
                }
            } else if (neutral && (input.attack || cut > 0)) {
                started = true;
                p.action = Action::Attack;
                repeating = heldRepeat;
                p.combo = p.chain > 0 ? (p.combo + 1) % (hammer ? 2 : 3) : 0;
                p.phase = p.chain = cut = 0;
                p.duration = primaryDuration(p);
                p.yaw = input.aim;
            }
        }

        if (neutral || started) p.element = selected;
        const Vec2 before = p.pos;
        const bool dashing = p.action == Action::Dash;
        drive = dashing ? Vec2{} : locomotion::steer(drive, input.move);
        const Vec2 walk = drive * (walkSpeed(p) * TickDt);
        const float old = started ? 0.f : incomingPhase;
        if (!walking(p.action)) {
            p.phase = phaseAt(p.phase, p.duration, TickDt);
            // The wire rounds phase to 1/16384 and duration to 1/1024.
            // A rounded 0.4 s swing must still finish on tick 24.
            if (p.phase > .998f) p.phase = 1;
            if (ranged && !dashing) p.yaw = input.aim;
        }
        Vec2 delta{};
        if (dashing) {
            delta = dashOffset(map,p,std::min(old,p.phase),p.phase);
        } else if (p.action == Action::Attack) {
            delta = walk * diverSteerAttack(p.diver, p.combo, p.phase) + dir(p.yaw) * lunge(p, std::min(old,p.phase));
        } else if (p.action == Action::Cast) {
            delta = walk * diverSteerCast(p.diver);
            const float release = diverCastPhase(p.diver);
            // Rewind can make a buffered dodge legal before another
            // snapshot arrives. Only the private motor spends that credit.
            if (old < release && p.phase >= release && !p.castingUltimate) rewindDash(p);
            if (p.diver != Diver::Mote && p.phase >= release) p.castingUltimate = false;
        } else {
            p.action = lengthSq(drive) > .001f ? Action::Run : Action::Idle;
            const float heading = !ranged && lengthSq(input.move) > .001f ? yaw(input.move) : input.aim;
            p.yaw = locomotion::face(p.yaw, heading);
            delta = walk;
        }
        p.pos = map.move(before, delta, PlayerRadius);
        if (!dashing) {
            p.pos = separateFromChoir(map, world, p.pos, .225f);
            p.stride = wrap(p.stride + dist(before,p.pos), HeroStride);
        }
        p.vel = dashing && p.diver == Diver::Mote ? Vec2{} : (p.pos - before) / TickDt;
        if (p.phase >= 1.f) {
            if (p.action == Action::Attack) p.chain = chainWindow;
            p.action = Action::Idle;
            p.phase = p.duration = 0;
            p.castingUltimate = false;
        }
        action = p.action;
        combo = p.combo;
        phase = p.phase;
        return started;
    }
};
