    bool poweredArena() const {
        return s.room==RoomCount-1 && !s.grid.raid && s.difficulty!=Difficulty::Story;
    }

    // Host only. Guests see the locked beam, the boss's stagger and the
    // relay bits. A new district constructs a fresh order with its own IDs.
    struct RelayOrder {
        std::uint32_t shot{};
        int target{},wait{},retry{},stun{};
    } relayOrder;

    bool needsRelayBeam() const {
        return beamCircuit(s) && blackoutLive(s) && s.grid.relays!=3;
    }

    void landRelayBeam(const Hazard& h,const Payload& data) {
        auto& order=relayOrder;
        if (!order.shot || h.id!=order.shot) return;
        order.shot=0;
        if (!needsRelayBeam() || !isRelayBeam(h)) return;
        const int slot=living(s.players[order.target]) ? order.target : firstLiving();
        if (slot<0) return;
        for (int i=0;i<s.enemyCount;++i) {
            auto& boss=s.enemies[i];
            if (boss.id!=data.owner || boss.kind!=EnemyKind::Boss || boss.hp<=0) continue;
            const auto before=s.grid.relays;
            for (int n=0;n<2;++n)
                if (!(s.grid.relays&(1u<<n)) && relayBeamHits(h,map,n)) cutRelay(slot,n,boss);
            if (before!=s.grid.relays) {
                // Both cuts can share one line. Pay each relay once and
                // stagger for a single 2.5 s window starting on impact.
                order.stun=150;
                pose(boss,EnemyAction::Stagger,2.5f);
                if (s.grid.relays==3) order.retry=0;
            }
            return;
        }
    }

    void tryRelayOrder(Enemy& boss) {
        // Keep already committed moves and their counterattack window.
        // Never force a shot if the room stays unsafe for the whole wait.
        if (!relayOrder.stun && boss.action!=EnemyAction::Recover && lockBreakers(boss,true)) {
            relayOrder.wait=0;
            pose(boss,EnemyAction::Stagger,1.f);
        } else --relayOrder.wait;
    }

    void tripBreakers(Enemy& boss) {
        if (!needsRelayBeam()) {
            lockBreakers(boss,false);
            return;
        }
        relayOrder.wait=150;
        if (boss.stage==2) relayOrder.retry=300;
        tryRelayOrder(boss);
    }

    void updateRelayOrder() {
        auto& order=relayOrder;
        if (order.stun) --order.stun;
        if (!order.wait && !order.retry && !order.shot) return;
        if (!needsRelayBeam()) { order={}; return; }
        // Killing one of several guardians cancels its line before impact,
        // so landRelayBeam will never clear that shot. Let a survivor take
        // a fresh aim instead of holding every enemy behind a dead order.
        if (order.shot && std::none_of(s.hazards.begin(),s.hazards.begin()+s.hazardCount,
                [&](const Hazard& h){return h.id==order.shot && h.phase<1.f;})) {
            order.shot=0;
            order.wait=150;
        }
        if (order.retry && !--order.retry) {
            order.retry=300;
            order.wait=150;
        }
        if (!order.wait) return;
        for (int i=0;i<s.enemyCount;++i) {
            auto& e=s.enemies[i];
            if (e.kind==EnemyKind::Boss && e.hp>0) {
                tryRelayOrder(e);
                return;
            }
        }
        order={};
    }

    // A broken crown trips the district's breakers. Mark both cuts now,
    // through one fixed point. A diagonal step clears the cross without a
    // dash. The ordinary hazard owner cancels it on death or another break.
    bool lockBreakers(const Enemy& boss,bool relay) {
        if (!poweredArena()) return false;
        const int heat = heatLevel(s);
        // A contracted relay is the only way to break a beam shield.
        // A fast crew can reach it before ordinary lane attacks unlock.
        if (!relay && !traceLanes(clockRank(s),heat,s.difficulty)) return false;
        if (s.hazardCount>=MaxHazards) return false;

        // Leave existing attacks intact. A cancelled windup still occupies
        // its array slot until updateHazards compacts it later this tick.
        for (int i=0; i<s.hazardCount; ++i) {
            const auto& h = s.hazards[i];
            if (h.hostile && h.phase<1.f && h.kind!=HazardKind::Pool) return false;
        }
        for (int i=0; i<s.enemyCount; ++i) {
            const auto& e = s.enemies[i];
            if (e.hp>0 && (e.action==EnemyAction::Windup || e.action==EnemyAction::Strike)) return false;
        }

        const Player* target=nullptr;
        float best = squared(13.5f);
        for (const Player& p:s.players) {
            const float d = lengthSq(p.pos-boss.pos);
            if (living(p) && d>0.01f && d<best && map.clearSegment(boss.pos,p.pos,.05f)) {
                target = &p;
                best = d;
            }
        }
        if (!target) return false;

        const Vec2 mark=target->pos;
        // Choose relay endpoints on the same 1/128 m grid used by guests.
        // Keep the final sample on the visible side of a clipped wall.
        const auto snap=[](Vec2 p) {
            return Vec2{std::round(p.x*128.f)/128.f,std::round(p.z*128.f)/128.f};
        };
        const Vec2 start=relay ? snap(boss.pos) : boss.pos;
        const Vec2 axis = normalized(mark-start), side{-axis.z,axis.x};
        const float reach=shotLength(map,start,axis,15.f);
        Vec2 end=start+axis*reach;
        if (relay) {
            end=snap(end);
            if (!map.clearSegment(start,end)) end=snap(start+axis*std::max(0.f,reach-.02f));
            if (!map.clearSegment(start,end) || segmentDistanceSq(mark,start,end)>.01f) return false;
        }
        const float radius = relay ? relayBeamRadius : .82f;
        const float clear = radius+playerRadius+.1f;
        bool cross = !relay && traceCross(clockRank(s),heat,boss.stage);
        Vec2 left{}, right{};
        if (cross) {
            left = mark-side*shotLength(map,mark,-side,5.6f);
            right = mark+side*shotLength(map,mark,side,5.6f);
            cross = s.hazardCount+2<=MaxHazards && dist(left,mark)>=2.f &&
                    dist(right,mark)>=2.f && map.clearSegment(left,right);
        }

        // Test a short walk for every caught teammate, including a diver
        // pinned by a wall at the far end of the second line. Do not send
        // them through the boss or a lingering pool. Downgrade before firing.
        auto escapes = [&](const Player& p,bool both) {
            auto clearOfLines = [&](Vec2 at) {
                return segmentDistanceSq(at,start,end)>squared(clear) &&
                       (!both || segmentDistanceSq(at,left,right)>squared(clear));
            };
            if (!living(p) || clearOfLines(p.pos)) return true;
            const float gap = std::min(dist(p.pos,boss.pos),boss.radius+.52f)-.01f;
            for (int n=0;n<8;++n) {
                const Vec2 step = dir(float(n)*pi*.25f);
                const Vec2 to = p.pos+(axis*step.x+side*step.z)*2.35f;
                if (!clearOfLines(to) || !map.clearSegment(p.pos,to,playerRadius) ||
                    segmentDistanceSq(boss.pos,p.pos,to)<squared(gap)) continue;
                bool pool = false;
                for (int i=0; i<s.hazardCount; ++i) {
                    const auto& h = s.hazards[i];
                    if (h.hostile && h.phase<1.f && h.kind==HazardKind::Pool &&
                        segmentDistanceSq(h.pos,p.pos,to)<=squared(h.radius+playerRadius)) pool=true;
                }
                if (!pool) return true;
            }
            return false;
        };
        for (const Player& p:s.players) {
            if (cross && !escapes(p,true)) cross=false;
            if (!cross && !escapes(p,false)) return false;
        }

        // World-space lanes already carry position, width and time to guests.
        // At full strength both unmitigated hits together cost at most 60
        // before personal risks. The lightest diver has 78 base health.
        const float damage = std::min(12.f,30.f/(float(threatDamage(s))*.01f));
        field(HazardKind::Beam,Element::Arc,start,end,radius,1.f,damage,boss.id);
        if (relay) {
            s.hazards[s.hazardCount-1].relayShot=true;
            relayOrder.shot=s.hazards[s.hazardCount-1].id;
            relayOrder.target=int(target-s.players.data());
        }
        if (cross) field(HazardKind::Beam,Element::Arc,left,right,radius,1.65f,damage,boss.id);
        // The boss can begin its next tell 15 ticks after the first line.
        // Even the fastest hunt needs 46 more ticks, so its attack lands at
        // least 22 ticks after the cross. Adds wait for both lines to finish.
        // The boss spends the first readiness tick inside updateEnemy now.
        for (int i=0; i<s.enemyCount; ++i) {
            const int wait = s.enemies[i].id==boss.id ? 76 : (cross ? 106 : 67);
            brain[i].ready = std::max(brain[i].ready,float(wait)*TickDt);
        }
        return true;
    }
