    // Inside Sim::Impl. All contact goes through field(), including the
    // delayed beats. Turns stay on the host. A late joiner sees the locked
    // geometry, duration and phase of every current warning in State.
    static bool roaming(const Enemy& e) {
        return e.kind==EnemyKind::Boss && e.bossForm>=BossForm::Harvester && e.bossForm<=BossForm::Obelisk;
    }

    static bool spiderling(const Enemy& e) {
        return swarm(e) && e.bossForm==BossForm::Widow;
    }

    static Element huntElement(const Enemy& e) {
        if (e.bossForm==BossForm::Harvester) return Element::Fire;
        if (e.bossForm==BossForm::Widow) return Element::Corruption;
        return Element::Arc;
    }

    // Pressure shortens preparation by whole ticks. A fast fight still
    // leaves the full recovery to counterattack, even at maximum pace.
    int huntPace(const Enemy& e) const {
        constexpr int adjustment[]{-5,0,2,4};
        return 2*e.stage + int(std::min(extraDepth(clockRank(s))/2u,3u))
            + adjustment[directorTier()];
    }

    Move attackMove(const Enemy& e, int variant) const {
        if (spiderling(e)) return {.60f,.15f,.52f,5,3.15f,1.02f,.62f,.90f};
        if (regionalBoss(e) && unsigned(variant)<4u) return regionalMove(e,variant);
        if (!roaming(e) || unsigned(variant)>3u) return pattern(e.kind,variant);
        // Charge / volley / denial / signature. A plow closes to jaw
        // range at contact, then drives through to the end of the lane.
        static constexpr Move moves[3][4] = {
            {{1.15f,.55f,1.10f,23,12.5f,1.32f,.50f,2.35f}, {.95f,.30f,.90f,10,0,.19f},
             {1.20f,.35f,.98f,19,0,1.90f}, {1.40f,.65f,1.25f,21,13.5f,1.48f,.50f,2.35f}},
            {{1.05f,.30f,1.00f,21,9.5f,1.85f,.55f,2.15f}, {1.00f,.25f,.85f,11,0,.33f},
             {1.30f,.35f,1.00f,14,0,2.12f}, {1.25f,.60f,1.05f,16,0,1.65f}},
            {{1.10f,.30f,.95f,20,0,2.65f}, {1.05f,.30f,.95f,12,0,.24f},
             {1.35f,.35f,1.15f,17,0,2.55f}, {1.30f,.85f,1.25f,16,15.5f,.48f}}
        };
        Move move = moves[unsigned(e.bossForm)-1u][variant];
        const int pace = huntPace(e);
        move.windup -= float(pace)*TickDt;
        if (e.bossForm==BossForm::Obelisk) {
            if (variant==3) move.strike = float((e.stage ? 2 : 1)*(51-pace))*TickDt;
            if (variant==2 && e.stage) move.strike = 1.20f;
        }
        return move;
    }

    int huntPattern(const Enemy& e, int turns, float distance) const {
        // The first tell teaches this form. A high-damage party may only
        // see one attack per later stage, so vary the starting beat too.
        // A private seed keeps this independent of encounter and loot rolls.
        static constexpr int cycle[3][3][5] = {
            {{0,1,2,0,3},{2,3,1,2,0},{3,2,0,3,1}},
            {{2,0,1,3,0},{3,2,0,1,2},{0,3,1,2,3}},
            {{3,1,0,2,1},{2,3,0,1,3},{3,0,2,3,1}}
        };
        const int stage = std::clamp(e.stage,0,2);
        Dice order{s.seed ^ (s.depth*0x9e3779b9u) ^ (unsigned(stage)*0x85ebca6bu)};
        const int roll = order.pick(8);
        const int first = stage && roll<5 ? roll : 0;
        const bool reverse = (order.next() ^ unsigned(turns/5)) & 1u;
        const int beat = (first+(reverse ? 5-turns%5 : turns%5))%5;
        int variant = cycle[unsigned(e.bossForm)-1u][stage][beat];
        if (variant==0 && e.bossForm==BossForm::Widow && distance>9.5f) variant=1;
        return variant;
    }

    // Side marks never jump a wall even when the target is against cover.
    void huntSlam(const Enemy& e, Vec2 anchor, Vec2 at, float radius, float duration, float damage) {
        if (!map.clearSegment(anchor,at,.05f)) return;
        field(HazardKind::Slam,huntElement(e),at,at,radius,duration,damage,e.id);
    }

    void spokes(const Enemy& e, const Move& move, int beat, float duration) {
        const int count = 3+e.stage;
        const float pitch = 2.f*pi/float(count);
        const float spin = ((s.seed ^ s.depth ^ unsigned(e.stage))&1u) ? 1.f : -1.f;
        for (int n=0; n<count; ++n) {
            const Vec2 axis = dir(e.yaw+pitch*(float(n)+spin*float(beat)*.28f));
            const float reach = shotLength(map,e.pos,axis,move.reach);
            if (reach>.1f) field(HazardKind::Beam,Element::Arc,e.pos,e.pos+axis*reach,
                                move.radius,duration,move.damage,e.id);
        }
    }

    void markHunt(Enemy& e, const Player& p, Brain& ai, const Move& move, Vec2 forward) {
        const Vec2 side{-forward.z,forward.x};
        const Element elem = huntElement(e);
        e.target = p.pos;
        if (e.pattern==1) {
            // drawEnemyVfx shows 5/7/9 rays at 12 degrees. Lock that fan
            // now. Only the physical bolts created at release can hit.
            const float lead = e.bossForm==BossForm::Widow ? .38f :
                               e.bossForm==BossForm::Harvester ? .12f : .23f;
            e.target = map.move(p.pos,limit(p.vel*lead,2.f),.08f);
            e.yaw = yaw(e.target-e.pos);
        } else if (e.bossForm==BossForm::Harvester) {
            if (e.pattern==2) {
                // The two blades meet over the mark. In later stages a
                // rear piston discourages retreat, leaving the inside open.
                const int before = s.hazardCount;
                for (float sign : {-1.f,1.f})
                    huntSlam(e,p.pos,p.pos+side*(sign*1.48f),move.radius,move.windup,move.damage);
                if (s.hazardCount==before) huntSlam(e,p.pos,p.pos,move.radius,move.windup,move.damage);
                if (e.stage) huntSlam(e,p.pos,p.pos+forward*3.25f,move.radius,move.windup,move.damage);
            } else {
                // Keep the swept endpoint on the wire. The intermediate
                // waypoint places the front teeth at the original aim point
                // on the tick the entire lane ignites.
                e.target = ai.waypoint;
                const float approach = std::max(0.f,dist(e.pos,p.pos)-move.gap);
                ai.waypoint = e.pos+limit(e.target-e.pos,approach);
                field(HazardKind::Beam,elem,e.pos,e.target,move.radius,move.windup,move.damage,e.id);
                if (e.pattern==3) {
                    // Both teeth land as the axle stops. They are visible
                    // from frame zero, including throughout the plow.
                    for (float sign : {-1.f,1.f})
                        huntSlam(e,e.target,e.target+side*(sign*1.7f),2.05f+.12f*e.stage,
                                 move.windup+move.strike,18);
                }
            }
        } else if (e.bossForm==BossForm::Widow) {
            if (e.pattern==0) {
                e.target = ai.waypoint+limit(p.pos-ai.waypoint,move.gap);
                huntSlam(e,e.pos,e.target,move.radius,move.windup,move.damage);
            } else if (e.pattern==2) {
                // Large Corruption impacts become pools through detonate().
                // A shallow arc of eggs leaves the approach to her open.
                huntSlam(e,p.pos,p.pos,move.radius,move.windup,move.damage);
                const int eggs = 2+e.stage;
                for (int n=0; n<eggs; ++n) {
                    const float angle = mix(-1.46f,1.46f,float(n)/float(eggs-1));
                    huntSlam(e,p.pos,p.pos+dir(e.yaw+angle)*3.8f,move.radius,move.windup,move.damage);
                }
            } else {
                // Three stings travel away from the spider. Escape across
                // the line instead of running along it into the next hole.
                for (int n=0; n<3; ++n)
                    huntSlam(e,p.pos,p.pos+forward*(3.05f*n),move.radius,move.windup+.30f*n,move.damage);
            }
        } else if (e.pattern==3) {
            spokes(e,move,0,move.windup);
        } else {
            if (e.pattern==2) e.target=e.pos;
            huntSlam(e,e.pos,e.target,move.radius,move.windup,move.damage);
        }
    }

    void brood(const Enemy& e, int requested) {
        int capacity = 4+party+e.stage+(huntPace(e)>=5 ? 2 : 0);
        for (int i=0; i<s.enemyCount; ++i)
            if (swarm(s.enemies[i]) && s.enemies[i].hp>0) --capacity;
        for (int n=0; n<std::min(requested,capacity); ++n) {
            const int before = s.enemyCount;
            spawn(EnemyKind::Hound,e.pos,6.7f,.34f+.13f*n,true);
            // Retain the parent form on the one-cut body so the skitter
            // and pounce survive compaction without a new wire archetype.
            if (s.enemyCount>before) s.enemies[before].bossForm=BossForm::Widow;
        }
    }

    void summonHunt(const Enemy& e) {
        const int extra = huntPace(e)>=5 ? 1 : 0;
        if (e.bossForm==BossForm::Widow) {
            brood(e,2+party+e.stage+extra);
            return;
        }
        const bool rig = e.bossForm==BossForm::Harvester;
        const int count = party+1+extra;
        for (int n=0; n<count; ++n) {
            EnemyKind kind;
            if (rig) kind = n==0 ? EnemyKind::Warden :
                            n==1 && e.stage==2 ? EnemyKind::Gunner : EnemyKind::Raider;
            else kind = n==0 ? EnemyKind::Drone : n==1 ? EnemyKind::Hexer : EnemyKind::Hound;
            spawn(kind,e.pos,7.f,.28f+.24f*n);
        }
    }

    void crushRing(const Enemy& e) {
        field(HazardKind::Shockwave,Element::Arc,e.pos,e.pos,10.5f+float(e.stage),1.65f,13.f,e.id);
    }

    void releaseHunt(const Enemy& e, const Move& move) {
        const Element elem = huntElement(e);
        event(EventKind::EnemyAttack,elem,e.pos,e.target,float(e.pattern),-1,e.id);
        if (e.pattern==1) {
            const int side = 2+e.stage;
            const float speed = (e.bossForm==BossForm::Harvester ? 12.3f :
                                 e.bossForm==BossForm::Widow ? 7.2f : 9.2f) + .12f*huntPace(e);
            for (int i=-side; i<=side; ++i) {
                const Vec2 heading = dir(e.yaw+float(i)*12.f*rad);
                const Vec2 from = e.pos+heading*(e.radius*.50f);
                const float velocity = e.bossForm==BossForm::Obelisk ? speed+.85f*std::abs(i) : speed;
                field(HazardKind::Bolt,elem,from,from+heading*17.f,move.radius,17.f/velocity,
                      move.damage,e.id,-1,heading*velocity);
            }
        } else if (e.bossForm==BossForm::Widow && e.pattern==3) {
            brood(e,2+e.stage);
        } else if (e.bossForm==BossForm::Obelisk) {
            if (e.pattern==3) spokes(e,move,1,e.stage ? move.strike*.5f : move.strike);
            if (e.pattern==2) {
                crushRing(e);
                if (e.stage) huntSlam(e,e.pos,e.pos,move.radius,move.strike,move.damage);
            }
        }
    }

    void huntStrike(Enemy& e, const Brain& ai, const Move& move, float previousPhase) {
        if (e.bossForm==BossForm::Harvester && (e.pattern==0 || e.pattern==3))
            e.pos = ai.waypoint+(e.target-ai.waypoint)*smooth(e.phase);
        if (e.bossForm!=BossForm::Obelisk || !e.stage) return;
        // Only the current orientation is on screen. Each new set locks
        // when the last one fires. Crossing a stage cancels outstanding tells.
        if (e.pattern==3 && previousPhase<.5f-1e-5f && e.phase>=.5f-1e-5f)
            spokes(e,move,2,move.strike*.5f);
        if (e.pattern==2 && e.phase>=1.f) crushRing(e);
    }
