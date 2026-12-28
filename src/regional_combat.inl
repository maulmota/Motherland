    // Inside Sim::Impl. The machines use the same locked fields as the
    // other hunts. Their turn order and path checks stay on the authority.
    static bool regionalBoss(const Enemy& e) {
        return e.kind==EnemyKind::Boss &&
               (e.bossForm==BossForm::Whiteout || e.bossForm==BossForm::Maelstrom);
    }

    static bool regionalUnit(EnemyKind kind) {
        return kind>=EnemyKind::Skater && kind<=EnemyKind::Conduit;
    }

    Move regionalMove(const Enemy& e,int variant) const {
        // Whiteout advances behind the drill, never past the marked diver.
        // The other seven moves brace in place. All delayed slams and
        // beams finish before recovery. The snow front continues outward.
        static constexpr Move moves[2][4]={
            {{1.35f,.65f,1.10f,18,15.f,.96f,.52f,3.f}, {1.30f,.70f,1.00f,16,0,1.80f},
             {1.50f,.45f,1.15f,17,0,2.90f}, {1.45f,.80f,1.25f,18,0,.74f}},
            {{1.30f,.75f,1.05f,15,0,1.75f}, {1.35f,.80f,1.10f,16,0,.62f},
             {1.40f,.65f,1.10f,13,0,2.18f}, {1.50f,.80f,1.25f,17,0,.65f}}
        };
        Move move=moves[e.bossForm==BossForm::Maelstrom][variant];
        move.windup-=float(huntPace(e))*TickDt;
        move.damage=std::min(move.damage,30.f/(float(threatDamage(s))*.01f));
        return move;
    }

    Vec2 regionalChase(const Enemy& e,const Brain& ai,Vec2 goal,float distance,
                       bool direct,Vec2 toward) const {
        const Vec2 axis=normalized(goal-e.pos);
        const Vec2 side=Vec2{-axis.z,axis.x}*(((e.id+ai.turns)&1u) ? 1.f : -1.f);
        if (e.kind==EnemyKind::Howitzer && distance<11.f) {
            // Stand inside the minimum range to silence both barrels.
            return distance<5.f ? side*.45f-axis*.84f : side*.34f+axis*std::clamp((distance-9.f)*.28f,-.6f,.5f);
        }
        if (e.kind==EnemyKind::Conduit && distance<10.f)
            return side*.68f+axis*std::clamp((distance-7.5f)*.32f,-.62f,.55f);
        if (regionalBoss(e) && distance<10.f) {
            if (e.bossForm==BossForm::Whiteout)
                return axis*std::clamp((distance-4.8f)*.38f,-.72f,.88f)+side*.22f;
            return side*.74f+axis*std::clamp((distance-6.8f)*.30f,-.60f,.60f);
        }
        if (!direct) return toward;
        if (e.kind==EnemyKind::Skater && distance<10.f) {
            // Carve across the old line between passes. Let the blade reset
            // before turning in, even if the first cut ended behind a diver.
            if (ai.cooldown>0 && distance<4.f) return side*.78f-axis*.54f;
            return normalized(axis+side*.53f);
        }
        if (e.kind==EnemyKind::Leech && distance>2.65f) {
            const float beat=float(s.tick%48u)*(2.f*pi/48.f)+float(e.id%8u)*pi*.25f;
            return normalized(axis+side*(.72f*std::sin(beat)));
        }
        return distance<e.radius+playerRadius+.1f ? Vec2{} : toward;
    }

    // Count both puddles and the large Corruption stamps that detonate()
    // will convert to puddles. Five siphons must leave some dry ground.
    int floodRoom() const {
        int left=3+party;
        for (int i=0;i<s.hazardCount;++i) {
            const auto& h=s.hazards[i];
            if (h.hostile && h.phase<1.f && (h.kind==HazardKind::Pool ||
                (h.kind==HazardKind::Slam && h.element==Element::Corruption && h.radius>2.f))) --left;
        }
        return left;
    }

    static float snowReach(const Enemy& e) { return 8.f+float(e.stage); }
    static constexpr float snowDuration=2.20f;

    // Try the slowest diver's walk after 0.4 s of reaction time. Include
    // other locked attacks, live pools and solid bosses. A lane can be
    // crossed once it fires, whereas a flood still covers its entire disc.
    bool regionalExits(const Enemy& e,int first,Vec2 landing) const {
        const bool snow=e.bossForm==BossForm::Whiteout && e.pattern==2;
        for (const auto& p:s.players) {
            if (!living(p)) continue;
            bool caught=snow && dist(p.pos,e.pos)<=snowReach(e)+.9f;
            for (int i=first;i<s.hazardCount;++i) {
                const auto& h=s.hazards[i];
                if (segmentDistanceSq(p.pos,h.pos,h.to)<=squared(h.radius+playerRadius+.08f)) caught=true;
            }
            if (!caught) continue;
            auto clear=[&](Vec2 axis,float reach) {
                const Vec2 end=p.pos+axis*reach;
                if (snow && (dot(axis,p.pos-e.pos)<0 || dist(end,e.pos)<snowReach(e)+.9f)) return false;
                for (int i=0;i<s.hazardCount;++i) {
                    const auto& h=s.hazards[i];
                    if (!h.hostile || h.phase>=1.f) continue;
                    const float gap=squared(h.radius+playerRadius+.08f);
                    if (h.kind==HazardKind::Pool) {
                        if (segmentDistanceSq(h.pos,p.pos,end)<=gap && lengthSq(h.pos-p.pos)>gap) return false;
                        if (lengthSq(h.pos-end)<=gap) return false;
                    }
                    if (h.kind!=HazardKind::Slam && h.kind!=HazardKind::Beam) continue;
                    const float time=(1.f-h.phase)*h.duration;
                    const Vec2 at=p.pos+axis*std::clamp((time-.4f)*5.3f,0.f,reach);
                    if (segmentDistanceSq(at,h.pos,h.to)<=gap) return false;
                    if (h.kind==HazardKind::Slam && h.element==Element::Corruption &&
                        h.radius>2.f && segmentDistanceSq(h.pos,at,end)<=gap) return false;
                }
                if (!map.clearSegment(p.pos,end,playerRadius)) return false;
                if (!bossFight(s)) return true;
                for (int i=0;i<s.enemyCount;++i) {
                    const auto& boss=s.enemies[i];
                    if (boss.hp<=0 || boss.kind!=EnemyKind::Boss) continue;
                    const float gap=std::min(dist(p.pos,boss.pos),boss.radius+.52f)-.01f;
                    if (segmentDistanceSq(boss.pos,p.pos,end)<squared(gap)) return false;
                    if (boss.id==e.id && segmentDistanceSq(landing,p.pos,end)<squared(gap)) return false;
                }
                return true;
            };
            bool exit=false;
            for (int n=0;n<16 && !exit;++n) {
                const Vec2 axis=dir(e.yaw+float(n)*pi/8.f);
                for (float reach:{1.65f,2.85f,4.2f,6.f,9.f,11.5f})
                    if (clear(axis,reach)) { exit=true; break; }
            }
            if (!exit) return false;
        }
        return true;
    }

    void markRegionalUnit(Enemy& e,Brain& ai,const Player& p,const Move& move,Vec2 forward) {
        if (e.kind==EnemyKind::Skater) {
            // Sweep the skates all the way through the braking distance.
            // The windup reaches blade contact, then the strike coasts out.
            const float d=dist(e.pos,p.pos);
            e.target=runEnd(e,forward,d+1.85f);
            if (dist(e.pos,e.target)+move.radius<d) return;
            ai.waypoint=e.pos+limit(e.target-e.pos,std::max(0.f,d-move.gap));
            field(HazardKind::Beam,Element::Arc,e.pos,e.target,move.radius,move.windup,move.damage,e.id);
        } else if (e.kind==EnemyKind::Leech) {
            ai.waypoint=runEnd(e,forward,std::max(0.f,dist(e.pos,p.pos)-move.gap));
            if (dist(ai.waypoint,p.pos)>move.gap+.1f) return;
            field(HazardKind::Slam,Element::Corruption,p.pos,p.pos,move.radius,move.windup,move.damage,e.id);
            // Let normal damage delivery apply the drain. A shield, dodge
            // or interrupted windup must never cost the diver any energy.
            payload[s.hazardCount-1].affix=Affix::Siphon;
        } else if (e.kind==EnemyKind::Howitzer) {
            // Bracket the retreat with a second shell. The shooter commits
            // both sights now. A strafe or a step toward it clears both.
            const Vec2 far=p.pos+forward*3.85f;
            tyrantStamp(e,p.pos,p.pos,Element::Arc,move.radius,move.windup,move.damage);
            tyrantStamp(e,p.pos,far,Element::Arc,1.62f,move.windup+.55f,move.damage*.72f);
        } else {
            // Conduct through a previous flood. The wire extinguishes at
            // impact and the new marked end stays wet for the next cast.
            if (floodRoom()<=0) return;
            tyrantStamp(e,p.pos,p.pos,Element::Corruption,move.radius,move.windup,move.damage);
            for (int i=0;i<s.hazardCount;++i) {
                const auto& h=s.hazards[i];
                if (h.kind!=HazardKind::Pool || !h.hostile || h.phase>=1.f ||
                    h.element!=Element::Corruption || dist(h.pos,p.pos)<3.f || dist(h.pos,p.pos)>10.f ||
                    !map.clearSegment(h.pos,p.pos)) continue;
                field(HazardKind::Beam,Element::Arc,h.pos,p.pos,.46f,move.windup,move.damage,e.id);
                break;
            }
        }
    }

    void markWhiteout(Enemy& e,Brain& ai,const Move& m,Vec2 mark,Vec2 axis,Vec2 side) {
        constexpr auto ice=Element::Arc;
        const float d=dist(e.pos,mark);
        if (e.pattern==0) {
            // The cutter can bore farther than the crawler can drive.
            // At higher pressure the drilled seam fractures to one side.
            e.target=e.pos+axis*shotLength(map,e.pos,axis,m.reach);
            const float travel=std::clamp(d-m.gap,0.f,3.5f);
            ai.waypoint=runEnd(e,axis,travel);
            for (int i=0;i<s.enemyCount;++i) {
                const auto& q=s.enemies[i];
                if (q.id!=e.id && q.hp>0 && q.kind==EnemyKind::Boss &&
                    segmentDistanceSq(q.pos,e.pos,ai.waypoint)<squared(q.radius+e.radius)) ai.waypoint=e.pos;
            }
            field(HazardKind::Beam,ice,e.pos,e.target,m.radius,m.windup,m.damage,e.id);
            if (e.stage) tyrantLane(e,mark,mark+side*3.25f,axis,5.f,4.f,ice,.64f,m.windup+.55f,m.damage*.75f);
        } else if (e.pattern==1) {
            // Two transverse faults peel away from the first impact.
            tyrantStamp(e,mark,mark,ice,m.radius,m.windup,m.damage);
            for (float sign:{-1.f,1.f})
                tyrantLane(e,mark,mark+axis*(sign*3.25f),side,3.8f+e.stage,3.8f+e.stage,
                           ice,.65f,m.windup+.6f,m.damage*.7f);
        } else if (e.pattern==2) {
            e.target=e.pos;
            tyrantStamp(e,e.pos,e.pos,ice,m.radius,m.windup,m.damage);
        } else {
            // Twin augers, then the bridge of ice between them drops.
            // Wait in the middle and step onto either spent track.
            for (float sign:{-1.f,1.f})
                tyrantLane(e,mark,mark+side*(sign*2.95f),axis,d,5.f,ice,m.radius,m.windup,m.damage);
            tyrantStamp(e,mark,mark,ice,2.20f+.10f*e.stage,m.windup+.7f,m.damage);
        }
    }

    void markMaelstrom(const Enemy& e,const Move& m,Vec2 mark,Vec2 axis,Vec2 side) {
        constexpr auto arc=Element::Arc;
        if (e.pattern==0) {
            // A tentacle curls back on a single flank. The other side
            // remains an open route all the way to the exposed siphon.
            tyrantStamp(e,mark,mark,arc,m.radius,m.windup,m.damage);
            const Vec2 elbow=mark+side*3.1f;
            tyrantStamp(e,mark,elbow,arc,m.radius,m.windup+.6f,m.damage);
            tyrantStamp(e,mark,elbow-axis*3.1f,arc,m.radius,m.windup+.6f,m.damage);
        } else if (e.pattern==1) {
            // Each blade of the impeller has its own impact clock. A
            // diagonal step clears the entire quarter turn.
            const float arm=4.6f+.65f*e.stage;
            tyrantLane(e,mark,mark,side,arm,arm,arc,m.radius,m.windup,m.damage);
            tyrantLane(e,mark,mark,axis,arm,arm,arc,m.radius,m.windup+.65f,m.damage);
        } else if (e.pattern==2) {
            // Flood the mark, then discharge across the waterline. Move
            // toward or away from the siphon to stay on the dry side.
            const bool second=e.stage && floodRoom()>=2;
            tyrantStamp(e,mark,mark,Element::Corruption,m.radius,m.windup,m.damage);
            if (second) tyrantStamp(e,mark,mark+side*4.35f,Element::Corruption,m.radius,m.windup,m.damage);
            tyrantLane(e,mark,mark,side,5.6f,5.6f,arc,.56f,m.windup+.55f,m.damage);
        } else {
            // Pinch two jets through the locked mark and vent the water
            // beyond it. A sideways step leaves the player beside the jets.
            for (float sign:{-1.f,1.f}) {
                const Vec2 nozzle=e.pos+side*(sign*1.5f);
                if (!map.clearSegment(e.pos,nozzle) || !map.clearSegment(nozzle,mark)) continue;
                const Vec2 jet=normalized(mark-nozzle);
                tyrantLane(e,nozzle,nozzle,jet,0,16.f,arc,m.radius,m.windup,m.damage);
            }
            if (floodRoom()>0)
                tyrantStamp(e,mark,mark+axis*3.15f,Element::Corruption,2.12f,m.windup+.65f,m.damage*.72f);
        }
    }

    // A fair turn among visible, ready guardians, independent of enemy
    // array compaction. Space the next first impact after the last delayed
    // one, even if a later stage has a shorter windup.
    struct RegionalTurn { std::uint32_t id{},tick{}; float lastImpact{}; } regionalTurn;

    bool regionalTurnReady(const Enemy& e,float windup) const {
        const auto& turn=regionalTurn;
        const auto elapsed=s.tick-turn.tick;
        if (turn.id && (elapsed<45 || float(elapsed)*TickDt+windup<turn.lastImpact+.55f)) return false;
        // Unsigned distance puts the last attacker at the back of the queue.
        const auto rank=[&](const Enemy& q){return q.id-turn.id-1u;};
        for (int i=0;i<s.enemyCount;++i) {
            const auto& q=s.enemies[i];
            if (!regionalBoss(q) || q.hp<=0 || q.action!=EnemyAction::Chase ||
                brain[i].cooldown>TickDt || brain[i].ready>TickDt || rank(q)>=rank(e)) continue;
            const int slot=targetFor(q);
            if (slot>=0 && dist(s.players[slot].pos,q.pos)<=13.5f &&
                map.clearSegment(q.pos,s.players[slot].pos,.05f)) return false;
        }
        return true;
    }

    bool startRegional(int index,int slot,float distance) {
        auto& e=s.enemies[index];
        auto& ai=brain[index];
        const auto& p=s.players[slot];
        const bool boss=regionalBoss(e);
        const bool ranged=e.kind==EnemyKind::Howitzer || e.kind==EnemyKind::Conduit;
        auto& last=(ranged ? lastRanged : lastMelee)[slot];
        if (s.hazardCount>MaxHazards-(boss ? 6 : 2)) return false;
        int variant=0;
        if (boss) {
            static constexpr int cycle[2][3][4]={
                {{0,2,1,3},{2,3,0,1},{3,1,2,0}},
                {{2,0,1,3},{1,3,2,0},{3,2,0,1}}
            };
            int beat=ai.turns;
            for (int i=0;i<s.enemyCount;++i)
                if (regionalBoss(s.enemies[i]) && s.enemies[i].id<e.id) ++beat;
            variant=cycle[e.bossForm==BossForm::Maelstrom][std::clamp(e.stage,0,2)][beat%4];
            if (e.bossForm==BossForm::Whiteout && variant==2 && distance>snowReach(e)+.8f) variant=0;
            if (e.bossForm==BossForm::Maelstrom && variant==2 && floodRoom()<=0) variant=1;
        } else if (distance>pattern(e.kind,0).reach || (e.kind==EnemyKind::Howitzer && distance<4.5f) ||
                   (last && s.tick-last<(ranged ? 42u : 18u))) return false;
        Move move=attackMove(e,variant);
        if (boss && !regionalTurnReady(e,move.windup)) return false;

        const int first=s.hazardCount;
        const Vec2 axis=dir(yaw(p.pos-e.pos));
        const Vec2 side=Vec2{-axis.z,axis.x}*(((e.id+ai.turns+s.seed)&1u) ? 1.f : -1.f);
        e.pattern=variant;
        e.target=p.pos;
        e.yaw=yaw(axis);
        ai.waypoint=e.pos;
        ai.repath=0;
        if (!boss) markRegionalUnit(e,ai,p,move,axis);
        else if (e.bossForm==BossForm::Whiteout) markWhiteout(e,ai,move,p.pos,axis,side);
        else markMaelstrom(e,move,p.pos,axis,side);
        if (s.hazardCount==first || s.hazards[first].duration>move.windup ||
            !regionalExits(e,first,ai.waypoint)) {
            // A service alley can block both jets or seal the only escape
            // from a drill. Replace the unpublished batch with a compact
            // foot strike. Keep the full warning and check that exit too.
            s.hazardCount=first;
            if (boss) {
                e.pattern=e.bossForm==BossForm::Whiteout ? 1 : 0;
                e.target=p.pos;
                ai.waypoint=e.pos;
                const auto stamp=regionalMove(e,e.pattern);
                move.windup=std::max(move.windup,stamp.windup);
                tyrantStamp(e,p.pos,p.pos,Element::Arc,1.16f,move.windup,stamp.damage*.75f);
            }
            if (s.hazardCount==first || !regionalExits(e,first,ai.waypoint)) {
                s.hazardCount=first;
                ai.ready=.25f;
                return false;
            }
        }
        if (boss) {
            regionalTurn={e.id,s.tick,move.windup};
            if (e.bossForm==BossForm::Whiteout && e.pattern==2) regionalTurn.lastImpact+=snowDuration;
            for (int i=first;i<s.hazardCount;++i)
                regionalTurn.lastImpact=std::max(regionalTurn.lastImpact,s.hazards[i].duration);
        } else last=s.tick;
        pose(e,EnemyAction::Windup,move.windup);
        ai.origin=e.pos;
        ai.shove={};
        ai.stuck=0;
        ++ai.turns;
        return true;
    }

    void releaseRegional(const Enemy& e,const Move& move) {
        const bool flood=e.kind==EnemyKind::Leech || e.kind==EnemyKind::Conduit ||
                         (e.bossForm==BossForm::Maelstrom && e.pattern==2);
        event(EventKind::EnemyAttack,flood ? Element::Corruption : Element::Arc,e.pos,e.target,
              float(e.pattern),-1,e.id);
        if (e.bossForm!=BossForm::Whiteout || e.pattern!=2 || s.hazardCount>=MaxHazards) return;
        // Slower than a walking Rook. A dash through the front or the
        // initial impact consumes this crossing, including during RTT grace.
        const int ring=s.hazardCount;
        field(HazardKind::Shockwave,Element::Arc,e.pos,e.pos,snowReach(e),snowDuration,move.damage*.72f,e.id);
        for (int i=0;i<MaxPlayers;++i)
            if (dist(s.players[i].pos,e.pos)<=move.radius+playerRadius && map.clearSegment(e.pos,s.players[i].pos))
                payload[ring].hit|=std::uint8_t(1u<<i);
    }

    void summonRegional(const Enemy& e) {
        // All the guardians share the same escort budget. Simultaneous
        // breaks cannot multiply the gunners or fill the room with pools.
        const bool ice=e.bossForm==BossForm::Whiteout;
        int room=2+party+(directorTier()>=2 ? 1 : 0);
        bool gunner=false;
        for (int i=0;i<s.enemyCount;++i) {
            const auto& q=s.enemies[i];
            if (q.hp<=0 || !regionalUnit(q.kind)) continue;
            --room;
            if (q.kind==EnemyKind::Howitzer || q.kind==EnemyKind::Conduit) gunner=true;
        }
        for (int n=0;n<std::min(room,1+party);++n) {
            const bool ranged=!gunner && (e.stage==2 ? n==0 : n==1);
            const auto kind=ice ? (ranged ? EnemyKind::Howitzer : EnemyKind::Skater)
                                : (ranged ? EnemyKind::Conduit : EnemyKind::Leech);
            spawn(kind,e.pos,7.5f,.45f+.28f*float(n));
        }
    }
