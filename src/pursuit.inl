#include "hunts.inl"
#include "boss_pressure.inl"
#include "regional_combat.inl"

    // One short spacing clock per seat and role. A pack can commit a
    // melee blow while a shooter aims. Neither rank queues an entire
    // volley on one frame. Unsigned subtraction also handles tick wrap.
    std::array<std::uint32_t,MaxPlayers> lastMelee{}, lastRanged{};

    int targetFor(const Enemy& e) const {
        int slot = -1;
        float best = std::numeric_limits<float>::max();
        for (int i=0; i<MaxPlayers; ++i) {
            const Player& p = s.players[i];
            if (!living(p)) continue;
            const float score = lengthSq(p.pos-e.pos);
            if (score<best) { slot=i; best=score; }
        }
        // A wing of the pack cuts off a visible rifle within striking
        // distance, but never walks away from a diver already in its face.
        if (party>1 && slot>=0 && s.players[slot].diver!=Diver::Sable && s.enemyCount>=6 &&
            best>squared(2.5f) && (e.id+s.seed)%3u==0 &&
            (e.kind==EnemyKind::Raider || e.kind==EnemyKind::Hound || e.kind==EnemyKind::Hexer)) {
            for (int i=0; i<MaxPlayers; ++i) {
                const Player& p = s.players[i];
                if (!living(p) || p.diver!=Diver::Sable) continue;
                const float score = lengthSq(p.pos-e.pos);
                if (score<best*1.65f && score<squared(12.f) && map.clearSegment(e.pos,p.pos,.05f)) {
                    slot=i;
                    best=score/1.65f;
                }
            }
        }
        return slot;
    }

    static void pose(Enemy& e, EnemyAction action, float duration) {
        if (e.pattern<0) e.pattern=0;
        e.action = action;
        e.phase = 0;
        e.duration = duration;
        e.vel = {};
    }

    // A scripted Guardian can still visit either new region. Keep its
    // four-entry choreography, damage fields and release cue on one theme.
    Theme guardianSite() const {
        const Theme site=themeFor(s.seed);
        return site<=Theme::Graveyard ? site : Theme::Salt;
    }

    // A committed rush cannot slide around a corner. Sweep the actual body
    // before showing the warning and use this same endpoint for motion.
    Vec2 runEnd(const Enemy& e, Vec2 forward, float distance) const {
        const Vec2 landing = e.pos+forward*distance;
        if (map.clearSegment(e.pos,landing,e.radius)) return landing;
        float lo = 0, hi = 1;
        for (int n=0; n<10; ++n) {
            const float t = (lo+hi)*0.5f;
            if (map.clearSegment(e.pos,e.pos+forward*(distance*t),e.radius)) lo=t;
            else hi=t;
        }
        return e.pos+forward*(distance*lo);
    }

    bool windup(int index, int slot, int variant) {
        Enemy& e = s.enemies[index];
        Brain& ai = brain[index];
        const Player& p = s.players[slot];
        const Move move = attackMove(e,variant);
        const Vec2 forward = dir(yaw(p.pos-e.pos));
        if (roaming(e) && e.bossForm==BossForm::Harvester && (variant==0 || variant==3)) {
            const float distance = dist(p.pos,e.pos);
            const float travel = std::min(move.reach,distance+(variant==0 ? 2.6f : .65f));
            ai.waypoint = runEnd(e,forward,travel);
            ai.repath = 0;
            if (segmentDistanceSq(p.pos,e.pos,ai.waypoint)>squared(move.radius)) return false;
        } else if (move.runStart>0) {
            const float travel = std::clamp(dist(p.pos,e.pos)-move.gap,0.f,move.reach-move.gap);
            const Vec2 landing = runEnd(e,forward,travel);
            // A visible diver across a narrow gap can still be out of reach.
            if (dist(landing,p.pos)>move.gap+move.radius) return false;
            ai.waypoint = landing;
            ai.repath = 0;
        }
        e.pattern = variant;
        pose(e,EnemyAction::Windup,move.windup);
        ai.origin = e.pos;
        ai.shove = {};
        ++ai.turns;
        e.yaw = yaw(forward);
        if (roaming(e)) {
            markHunt(e,p,ai,move,forward);
            return true;
        }
        if (e.kind==EnemyKind::Hexer) {
            ai.stuck = 0;
            e.target = p.pos;
            field(HazardKind::Slam,Element::Arc,e.target,e.target,move.radius,move.windup,move.damage,e.id);
            return true;
        }
        if (e.kind==EnemyKind::Gunner) {
            ai.stuck = 0;
            ai.targetSlot = slot;
            ai.repath = 0;
            e.target = p.pos;
            return true;
        }
        if (e.kind==EnemyKind::Drone) {
            ai.stuck = 0;
            e.target = e.pos+forward*shotLength(map,e.pos,forward,move.reach);
            field(HazardKind::Beam,Element::Arc,e.pos,e.target,move.radius,move.windup,move.damage,e.id);
            return true;
        }
        if (e.kind==EnemyKind::Spitter || (e.kind==EnemyKind::Boss && variant==1)) {
            e.target = map.move(p.pos,limit(p.vel*0.21f,1.4f),0.08f);
            e.yaw = yaw(e.target-e.pos);
            return true;
        }
        if (e.kind==EnemyKind::Elite)extraTell(e,p,ai,move,forward);
        if (e.kind==EnemyKind::Elite && variant==0) {
            const float distance = std::min(move.reach,dist(p.pos,e.pos)+1.35f);
            e.target = runEnd(e,forward,distance);
            field(HazardKind::Beam,Element::Fire,e.pos,e.target,move.radius,move.windup,move.damage,e.id);
            return true;
        }
        if (e.kind==EnemyKind::Boss && variant==3) {
            // Each district has a signature pattern. Every damaging shape is
            // a simulation hazard, so co-op sees the exact locked footprint.
            e.target = p.pos;
            const Theme site=guardianSite();
            if(site==Theme::Glass) {
                // This fixed fan has walkable wedges even for a close player
                // who backs out during the charge. Each ray stops at cover.
                const int side=e.stage==2?2:1;
                for(int i=-side;i<=side;i++){
                    const Vec2 axis=dir(e.yaw+float(i)*(e.stage==2?.57f:.78f));
                    const float len=shotLength(map,e.pos,axis,15.f);
                    if(len>.1f)field(HazardKind::Beam,Element::Arc,e.pos,e.pos+axis*len,
                                     .53f,move.windup,move.damage,e.id);
                }
            } else if(site==Theme::Graveyard) {
                // The press closes in a row perpendicular to the attack.
                // Stepping forward or back clears the entire row.
                const Vec2 across{-forward.z,forward.x};
                const int side=e.stage==0?1:2;
                for(int i=-side;i<=side;i++){
                    const Vec2 where=p.pos+across*(3.5f*float(i));
                    if(!map.walkable(where,.06f)||!map.clearSegment(p.pos,where))continue;
                    field(HazardKind::Slam,Element::Fire,where,where,2.02f,move.windup,move.damage,e.id);
                }
            } else if(site==Theme::Brine) {
                // A pressure drop at the marked point produces a moving
                // ring at impact. Other seats don't stack duplicate circles.
                field(HazardKind::Slam,Element::Arc,p.pos,p.pos,2.f,move.windup,move.damage,e.id);
            } else {
                for(const Player& other:s.players)if(living(other))
                    field(HazardKind::Slam,Element::Corruption,other.pos,other.pos,move.radius,move.windup,move.damage,e.id);
            }
            return true;
        }
        if (move.runStart>0)
            e.target = ai.waypoint+limit(p.pos-ai.waypoint,move.gap);
        else e.target = map.move(e.pos,forward*move.reach,0.08f);
        const Element elem = e.kind==EnemyKind::Hound ? Element::Corruption :
                             e.kind==EnemyKind::Boss && variant==2 ? Element::Arc : Element::Fire;
        field(HazardKind::Slam,elem,e.target,e.target,move.radius,move.windup,swarm(e) ? 5.0f : move.damage,e.id);
        return true;
    }

    void prepareStrike(Enemy& e, Brain& ai, const Move& move) {
        if (move.runStart>0) {
            const float t = smooth((e.phase-move.runStart)/(1.f-move.runStart));
            e.pos = ai.origin+(ai.waypoint-ai.origin)*t;
        }
        // Track the original seat for 0.35 s. Breaking sight or leaving the
        // party freezes the last aim. Everyone gets a final 0.50 s to dodge.
        if (e.kind!=EnemyKind::Gunner || ai.targetSlot<0 ||
            e.phase*move.windup>move.windup-0.50f+1e-5f) return;
        const Player& p = s.players[ai.targetSlot];
        const Vec2 delta = p.pos-e.pos;
        if (!living(p) || lengthSq(delta)<1e-5f || !map.clearSegment(e.pos,p.pos,0.05f)) {
            ai.targetSlot = -1;
            return;
        }
        const float turn = std::clamp(shortTurn(yaw(delta)-e.yaw),-3.8f*TickDt,3.8f*TickDt);
        e.yaw = shortTurn(e.yaw+turn);
        const Vec2 axis = dir(e.yaw);
        e.target = e.pos+axis*shotLength(map,e.pos,axis,std::min(move.reach,length(delta)));
    }

    void release(int index) {
        Enemy& e = s.enemies[index];
        if (isTyrant(e)) { releaseTyrant(e); return; }
        const Move move = attackMove(e,e.pattern);
        pose(e,EnemyAction::Strike,move.strike);
        if (regionalBoss(e) || regionalUnit(e.kind)) {
            releaseRegional(e,move);
            return;
        }
        if (roaming(e)) {
            releaseHunt(e,move);
            return;
        }
        const bool boss = e.kind==EnemyKind::Boss;
        const bool volley = e.kind==EnemyKind::Spitter || (boss && e.pattern==1);
        const bool cannon = e.kind==EnemyKind::Gunner;
        const Theme site=guardianSite();
        const bool signature=boss && e.pattern==3;
        const bool bile=e.kind==EnemyKind::Hound || volley || (signature && site==Theme::Salt);
        const bool arc=e.kind==EnemyKind::Drone || e.kind==EnemyKind::Hexer || (boss && e.pattern==2) ||
                       (signature && (site==Theme::Brine || site==Theme::Glass));
        const Element elem=bile?Element::Corruption:arc?Element::Arc:Element::Fire;
        event(EventKind::EnemyAttack,elem,e.pos,e.target,float(e.pattern),-1,e.id);
        if (e.kind==EnemyKind::Elite)extraImpact(e,brain[index]);
        if (volley || cannon) {
            const int side = boss ? 2+e.stage : cannon ? 1 : 0;
            const float speed = boss ? 8.7f : cannon ? 11.2f : 9.8f;
            for (int n=-side; n<=side; ++n) {
                const Vec2 heading = dir(e.yaw+float(n)*12.0f*rad);
                const Vec2 from = e.pos+heading*(e.radius*0.50f);
                field(HazardKind::Bolt,elem,from,from+heading*(cannon ? 14.f : 16.f),move.radius,
                      cannon ? 1.25f : 2.35f,move.damage,e.id,-1,heading*speed);
            }
        } else if(signature && site==Theme::Brine) {
            field(HazardKind::Shockwave,elem,e.target,e.target,6.5f+e.stage,1.55f,11.f,e.id);
        } else if (boss && e.pattern==2) {
            field(HazardKind::Shockwave,elem,e.pos,e.pos,12.2f,1.55f,move.damage,e.id);
        }
    }

    bool readyToAttack(int index, int slot, float distance, bool visible) {
        Enemy& e = s.enemies[index];
        const Brain& ai = brain[index];
        if (relayOrder.wait || relayOrder.shot) return false;
        if (!visible || ai.cooldown>0 || ai.ready>0 || s.hazardCount>=MaxHazards) return false;
        int variant = 0;
        switch (e.kind) {
        case EnemyKind::Skater:
        case EnemyKind::Howitzer:
        case EnemyKind::Leech:
        case EnemyKind::Conduit:
            return startRegional(index,slot,distance);
        case EnemyKind::Hound:
            if (distance>(spiderling(e) ? attackMove(e,0).reach : 1.93f)) return false;
            break;
        case EnemyKind::Spitter: if (distance>11.2f) return false; break;
        case EnemyKind::Brute: if (distance>3.24f) return false; break;
        case EnemyKind::Warden:
        case EnemyKind::Raider:
        case EnemyKind::Breaker: {
            // Start as the diver enters the marked circle. Requiring the
            // centre to reach them leaves little time to raise the weapon.
            const Move move = pattern(e.kind,0);
            if (distance>move.reach+move.radius) return false;
            break;
        }
        case EnemyKind::Hexer:
        case EnemyKind::Gunner:
        case EnemyKind::Drone:
            if (distance>pattern(e.kind,0).reach) return false;
            break;
        case EnemyKind::Elite:
            if (distance>8.7f) return false;
            variant = distance<3.0f && (ai.turns%2==1 || distance<2.15f) ? 1 : 0;
            break;
        case EnemyKind::Boss: {
            if (distance>13.5f) return false;
            if (isTyrant(e)) return startTyrant(index,slot);
            if (regionalBoss(e)) return startRegional(index,slot,distance);
            if (roaming(e)) {
                // Leave space for a whole fan or two adjacent spoke sets.
                if (s.hazardCount>MaxHazards-10) return false;
                variant = huntPattern(e,ai.turns,distance);
                // A narrow lane may fit a shot but not the boss's body.
                if (windup(index,slot,variant)) return true;
                return windup(index,slot,1);
            }
            // Rust, Bell, Saint and Shipbreaker share an animation rig and
            // four windup poses. The opening, cadence and fourth move differ.
            constexpr int cycle[4][3][6]={
                {{0,1,0,2,1,3},{2,3,0,1,0,2},{3,2,1,0,2,1}},
                {{3,1,2,0,3,1},{2,3,1,0,2,3},{3,2,0,3,1,2}},
                {{3,0,1,2,3,1},{1,3,2,1,3,0},{3,1,2,3,1,0}},
                {{3,0,1,3,0,2},{0,3,2,0,1,3},{3,2,0,1,3,0}}
            };
            variant=cycle[unsigned(guardianSite())][std::clamp(e.stage,0,2)][ai.turns%6];
            if (variant==0 && distance>5.45f) variant = e.stage==0 ? 1 : 3;
            break;
        }
        }
        if (s.enemyCount<6 || e.kind==EnemyKind::Elite || e.kind==EnemyKind::Boss)
            return windup(index,slot,variant);
        const bool ranged = e.kind==EnemyKind::Spitter || e.kind==EnemyKind::Gunner ||
                            e.kind==EnemyKind::Drone || e.kind==EnemyKind::Hexer;
        auto& last = (ranged ? lastRanged : lastMelee)[slot];
        const int tier = directorTier();
        const auto spacing = unsigned(ranged ? 20-3*tier : 9-2*tier);
        if (last && s.tick-last<spacing) return false;
        if (!windup(index,slot,variant)) return false;
        last = s.tick;
        return true;
    }

    void chase(int index) {
        if (chaseStreet(index)) return;
        Enemy& e = s.enemies[index];
        Brain& ai = brain[index];
        const int slot = targetFor(e);
        if (slot<0) return;
        const Vec2 goal = s.players[slot].pos;
        const float distance = dist(e.pos,goal);
        // No attack starts beyond 13.5 m. Long-range visibility casts
        // would otherwise inspect a city-sized rectangle every single tick.
        const bool near = distance<15.0f;
        const bool visible = near && map.clearSegment(e.pos,goal,0.05f);
        if (readyToAttack(index,slot,distance,visible)) return;

        if (e.action!=EnemyAction::Chase) pose(e,EnemyAction::Chase,0.0f);
        e.target = goal;
        const bool direct = visible && map.clearSegment(e.pos,goal,e.radius);
        // Spread long detours across ticks when the whole party relocates.
        // Existing paths remain usable until their next query. New agents
        // simply steer toward the goal under swept collision in the interim.
        if (direct) {
            ai.targetSlot = slot;
            ai.waypoint = goal;
            ai.repath = 0;
        } else if ((slot!=ai.targetSlot || ai.repath<=0) && pathsLeft>0) {
            --pathsLeft;
            ai.targetSlot = slot;
            ai.waypoint = map.pathWaypoint(e.pos,goal,e.radius);
            ai.repath = (near ? std::max(0.18f,s.enemyCount*TickDt*0.55f) : 0.48f) + 0.016f*float(e.id%5);
        }
        const Vec2 toward = normalized((slot!=ai.targetSlot ? goal : ai.waypoint)-e.pos);
        Vec2 motion = toward;
        float speed = swarm(e) ? 5.45f : bodies[unsigned(e.kind)].speed;
        if (visible && (regionalUnit(e.kind) || regionalBoss(e))) {
            motion=regionalChase(e,ai,goal,distance,direct,toward);
        } else if (visible && e.kind==EnemyKind::Hexer && distance<9.f) {
            const Vec2 axis = normalized(goal-e.pos);
            const Vec2 side = Vec2{-axis.z,axis.x}*(((e.id+ai.turns)&1u) ? 1.f : -1.f);
            motion = side*.56f+axis*std::clamp((distance-7.f)*.38f,-.8f,.65f);
        } else if (visible && roaming(e) && distance<10.f) {
            const Vec2 axis = normalized(goal-e.pos);
            const Vec2 side = Vec2{-axis.z,axis.x}*(((s.seed+ai.turns)&1u) ? 1.f : -1.f);
            if (e.bossForm==BossForm::Widow) {
                speed = 4.8f;
                motion = side*.82f+axis*std::clamp((distance-5.5f)*.32f,-.55f,.55f);
            } else if (e.bossForm==BossForm::Obelisk) {
                motion = side*.48f+axis*std::clamp((distance-6.5f)*.30f,-.52f,.52f);
            } else if (distance<4.5f) motion = -axis*.78f;
        } else if (visible && e.kind==EnemyKind::Spitter) {
            if (distance<4.0f) motion = -normalized(goal-e.pos)*0.79f;
            else if (distance<8.0f) motion = Vec2{-toward.z,toward.x}*((e.id&1u) ? 0.42f : -0.42f);
        } else if (visible && (e.kind==EnemyKind::Drone || e.kind==EnemyKind::Gunner)) {
            const Vec2 axis = normalized(goal-e.pos);
            const Vec2 side = Vec2{-axis.z,axis.x}*(((e.id+ai.turns)&1u) ? 1.f : -1.f);
            if (e.kind==EnemyKind::Drone && distance<11.f) {
                // Cross the sightline between pulses, banking back on each pass.
                motion = side*0.77f+axis*std::clamp((distance-7.f)*0.30f,-0.60f,0.60f);
            } else if (e.kind==EnemyKind::Gunner && distance<9.f) {
                // Back out of blade range, then step sideways to line up the fan.
                motion = distance<5.5f ? side*0.34f-axis*0.72f : side*0.55f;
            }
        } else if (distance<e.radius+playerRadius+0.1f && visible) motion = {};
        else if (direct && spiderling(e) && distance>3.f) {
            const float angle = float(s.tick%60u)*(2.f*pi/60.f)+float(e.id%8u)*pi*.25f;
            motion = normalized(toward+Vec2{-toward.z,toward.x}*(.92f*std::sin(angle)));
        } else if (direct && distance>3.f && distance<11.f && s.enemyCount>=6 &&
                 (e.kind==EnemyKind::Raider || e.kind==EnemyKind::Hound || e.kind==EnemyKind::Warden)) {
            // Split moving targets between pursuers and interceptors.
            // Close the angle again near contact. Solid cover always wins.
            const bool wing = (e.id+s.seed)%3u!=1u && e.kind!=EnemyKind::Warden;
            const Vec2 lead = limit(s.players[slot].vel*(wing ? .48f : .18f),2.6f);
            const float flank = wing ? ((e.id&1u) ? 1.f : -1.f)*std::min(3.f,(distance-3.f)*.82f) : 0.f;
            motion = normalized(goal-e.pos+lead+Vec2{-toward.z,toward.x}*flank);
        } else if (direct && e.kind==EnemyKind::Raider && distance<7.f) {
            const Vec2 side{-toward.z,toward.x};
            const float flank = ((e.id+ai.turns)&1u) ? 0.55f : -0.55f;
            motion = normalized(toward+side*flank);
        } else if (direct && e.kind==EnemyKind::Hound && distance>2.9f) {
            // Fan out as a pack, then commit to a straight-line approach.
            const float orbit = 0.28f*float(int(e.id%5)-2);
            motion = normalized(toward+Vec2{-toward.z,toward.x}*orbit);
        }

        // Soft separation never displaces a telegraph or drags an ally.
        Vec2 repel{};
        for (int j=0; j<s.enemyCount; ++j) {
            const Enemy& q = s.enemies[j];
            if (index==j || q.hp<=0) continue;
            const Vec2 away = e.pos-q.pos;
            const float r = e.radius+q.radius+0.08f;
            const float d2 = lengthSq(away);
            if (d2<r*r) {
                const float d = std::sqrt(d2);
                repel += (d>0.001f ? away/d : dir(float(e.id)))*(r-d);
            }
        }
        for (const Player& p : s.players) {
            if (!living(p) || p.action==Action::Dash) continue;
            const Vec2 delta = e.pos-p.pos;
            const float r = e.radius+playerRadius;
            if (lengthSq(delta)<r*r) repel += normalized(delta)*(r-length(delta));
        }
        const Vec2 intent = motion*speed + limit(repel*7.5f,speed*1.3f);
        e.pos = map.move(e.pos,intent*TickDt,e.radius);
        const Vec2 facing = visible ? goal-e.pos : toward;
        if (lengthSq(facing)>1e-5f)
            e.yaw = shortTurn(e.yaw + std::clamp(shortTurn(yaw(facing)-e.yaw),-0.29f,0.29f));

        // A wide body may have no path into a narrow service alley. Recover
        // only after a sustained stall, far enough away to show a fresh tell.
        ai.probe += TickDt;
        if (ai.probe>=0.75f) {
            const bool blockedRun = !direct &&
                (e.kind==EnemyKind::Raider || e.kind==EnemyKind::Breaker || spiderling(e) ||
                 e.kind==EnemyKind::Skater || e.kind==EnemyKind::Leech);
            // A heavy standing off in firing range may be waiting for four
            // other bosses. Do not relocate it because its orbit is crowded.
            const bool holding=visible && ((regionalBoss(e) && distance<=13.5f) ||
                ((e.kind==EnemyKind::Howitzer || e.kind==EnemyKind::Conduit) && distance<=pattern(e.kind,0).reach));
            if (!holding && lengthSq(e.pos-ai.lastProbe)<0.16f && (!visible || distance>4.8f || blockedRun))
                ai.stuck += ai.probe;
            else ai.stuck = 0;
            ai.lastProbe = e.pos;
            ai.probe = 0;
        }
        if (ai.stuck>3.7f) {
            for (int trial=0; trial<12; ++trial) {
                const Vec2 safe = goal + dir(float(trial)*pi/6)*(5.0f+e.radius);
                if (!map.walkable(safe,e.radius) || !map.clearSegment(safe,goal)) continue;
                e.pos = safe;
                pose(e,EnemyAction::Idle,0.45f);
                ai.ready = std::max(ai.ready,0.9f); // Preserve any longer hold during a phase break.
                ai.repath = 0;
                event(EventKind::Spawn,Element::Corruption,e.pos,e.pos,float(e.kind),-1,e.id);
                break;
            }
            ai.stuck = 0;
        }
    }

    void metamorphose(int index) {
        Enemy& e = s.enemies[index];
        Brain& ai = brain[index];
        ++e.stage;
        ai.turns = 0;
        ai.cooldown = 0;
        ai.ready = 0.39f;
        pose(e,EnemyAction::Stagger,0.39f);
        cancelTelegraph(e.id);
        if (isTyrant(e)) endOffering(e.id);
        event(EventKind::Blast,Element::Corruption,e.pos,e.pos,4.3f,-1,e.id);
        if (regionalBoss(e)) summonRegional(e);
        else if (roaming(e)) summonHunt(e);
        else for (int n=0; n<2+party; ++n) {
            auto kind=n==0 && e.stage==2 ? EnemyKind::Spitter : EnemyKind::Hound;
            const auto site=guardianSite();
            if(n==0 && site==Theme::Brine)kind=e.stage==1?EnemyKind::Raider:EnemyKind::Drone;
            if(n==0 && site==Theme::Glass)kind=e.stage==1?EnemyKind::Gunner:EnemyKind::Drone;
            if(n==0 && site==Theme::Graveyard)kind=e.stage==1?EnemyKind::Raider:EnemyKind::Breaker;
            spawn(kind,e.pos,7.0f,0.21f);
        }
        // On hard runs a slow second group joins the phase transition.
        // Give the party the first stagger to punish the boss before the
        // flank closes. These summons die with it, like the regular brood.
        if (directorTier()>=2 && !regionalBoss(e)) {
            const int wing=directorTier()-1+int(std::min(3u,extraDepth(clockRank(s))/2u));
            for (int j=0;j<wing;++j)
                spawn(j==0 ? EnemyKind::Raider : EnemyKind::Hound,e.pos,8.f,.65f+.12f*float(j),j>0);
        }
        tripBreakers(e);
    }

    void updateEnemy(int index) {
        Enemy& e = s.enemies[index];
        Brain& ai = brain[index];
        e.hurt = countdown(e.hurt);
        if (e.action==EnemyAction::Dead) {
            e.phase = advance(e.phase,e.duration);
            return;
        }
        e.corrupted = countdown(e.corrupted);
        e.burning = countdown(e.burning);
        if (e.burning>0) {
            ai.burnCd = countdown(ai.burnCd);
            if (ai.burner<0) e.burning = 0;
            else if (ai.burnCd<=0) {
                ai.burnCd = 0.48f;
                hit(index,ai.burner,5.5f,Element::Fire,e.pos,0,0,false);
                if (e.hp<=0) return;
            }
        }
        // A burst can cross two thresholds. Finish the first aimed line
        // and its earned stun before taking the next aim. A kill still wins.
        if (e.kind==EnemyKind::Boss && !s.grid.raid && e.stage<2 &&
            !relayOrder.wait && !relayOrder.shot && !relayOrder.stun &&
            e.hp<=e.maxHp*float(2-e.stage)/3.0f)
            metamorphose(index);
        ai.ready = countdown(ai.ready);
        ai.cooldown = countdown(ai.cooldown);
        ai.repath = countdown(ai.repath);
        const Vec2 old = e.pos;
        if (lengthSq(ai.shove)>0.01f && e.action!=EnemyAction::Windup) {
            e.pos = map.move(e.pos,ai.shove*TickDt,e.radius);
            ai.shove *= 0.84f;
        }
        if (e.action!=EnemyAction::Chase) {
            const float previousPhase = e.phase;
            e.phase = advance(e.phase,e.duration);
            const Move move = attackMove(e,e.pattern);
            if (e.action==EnemyAction::Strike && roaming(e)) huntStrike(e,ai,move,previousPhase);
            if (e.action==EnemyAction::Strike && e.kind==EnemyKind::Skater)
                e.pos = ai.waypoint+(e.target-ai.waypoint)*smooth(e.phase);
            if (e.action==EnemyAction::Strike && e.kind==EnemyKind::Leech)
                e.pos = ai.waypoint+(ai.origin-ai.waypoint)*smooth(e.phase);
            if (e.action==EnemyAction::Windup) prepareStrike(e,ai,move);
            if (e.action==EnemyAction::Strike && e.kind==EnemyKind::Elite && e.pattern==0)
                e.pos = ai.origin+(e.target-ai.origin)*smooth(e.phase);
            if (e.phase>=1.0f) {
                switch (e.action) {
                case EnemyAction::Windup: release(index); break;
                case EnemyAction::Strike: pose(e,EnemyAction::Recover,move.recovery); break;
                case EnemyAction::Recover:
                    ai.cooldown = e.kind==EnemyKind::Boss ? 0.45f-0.12f*float(e.stage) : dice.range(0.37f,0.72f);
                    if (roaming(e) || regionalBoss(e)) ai.cooldown = .70f-.025f*huntPace(e);
                    // Deeper crowns spend less time circling between moves.
                    // Their full warning and vulnerable recovery both remain.
                    if (e.kind==EnemyKind::Boss && clockRank(s)>1 && poweredArena()) ai.cooldown*=.25f;
                    if (e.kind==EnemyKind::Gunner || e.kind==EnemyKind::Drone || e.kind==EnemyKind::Hexer)
                        ai.cooldown += 0.65f;
                    if (e.kind==EnemyKind::Howitzer || e.kind==EnemyKind::Conduit) ai.cooldown += 1.f;
                    pose(e,EnemyAction::Chase,0);
                    break;
                default: pose(e,EnemyAction::Chase,0); break;
                }
            }
        } else chase(index);
        const Vec2 displacement = e.pos-old;
        e.vel = lengthSq(displacement)<squared(1.1f) ? displacement/TickDt : Vec2{};
        e.stride = std::fmod(e.stride + length(e.vel)*TickDt,25.6f);
    }
