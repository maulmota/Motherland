    struct TeamSeat {
        int droneTicks{};
        bool finalTick{};
    };
    std::array<TeamSeat,MaxPlayers> team{};

    void resetTeamSeat(int slot) {
        s.players[slot].linkTicks=0;
        team[slot]={};
    }

    void resetTeam() {
        for (int slot=0;slot<MaxPlayers;++slot) resetTeamSeat(slot);
    }

    bool teamFight() const {
        // A lull between scheduled groups is still the same wave.
        return combatActive(s) && party>1 && (s.remaining || reinforcementsPending());
    }

    // Only the release frame can prime or spend a link. The second caster's
    // overdrive is still live, so neither impact nor kills refund the meter.
    void linkUltimate(int slot) {
        itemUltimate(slot);
        auto& caster=s.players[slot];
        if (!teamFight() || !living(caster)) return;
        int first=-1;
        for (int i=0;i<MaxPlayers;++i) {
            const auto& ally=s.players[i];
            if (i==slot || !living(ally) || ally.action==Action::Down ||
                (!ally.linkTicks && !team[i].finalTick) || (isBot(slot) && isBot(i))) continue;
            if (first>=0 && s.players[first].linkTicks>=ally.linkTicks) continue;
            if (map.clearSegment(ally.pos,caster.pos)) first=i;
        }
        if (first<0) {
            caster.linkTicks=linkWindowTicks;
            team[slot].finalTick=false;
            return;
        }

        const Vec2 from=s.players[first].pos, to=caster.pos;
        resetTeamSeat(first);
        resetTeamSeat(slot);
        trigger(slot,Reaction::Link,from,to);
        // One nearest-first selection across the whole footprint. Overlapping
        // end flares (even two coincident casts) can only hit a body once.
        const Vec2 centre=(from+to)*.5f;
        const auto victims=cascadeTargets<12>(centre,dist(from,to)*.5f+4.5f,[&](const Enemy& e) {
            const float nearEnd=std::min(lengthSq(e.pos-from),lengthSq(e.pos-to));
            if (nearEnd>squared(2.4f+e.radius) &&
                segmentDistanceSq(e.pos,from,to)>squared(1.25f+e.radius)) return false;
            return map.clearSegment(from,e.pos) && map.clearSegment(to,e.pos);
        });
        for (int n=0;n<victims.count;++n) {
            const int start=s.eventCount;
            hit(victims.index[n],slot,104.f,Element::Arc,centre,.24f,0,false);
            limitContacts(start);
        }
    }

    void updateTeam(const std::array<Input,MaxPlayers>& inputs) {
        if (!teamFight() || firstLiving()<0) {
            resetTeam();
            return;
        }
        for (int i=0;i<MaxPlayers;++i) {
            auto& p=s.players[i];
            auto& seat=team[i];
            if (living(p)) {
                seat.droneTicks=0;
                // This runs before releases. Retain eligibility through the
                // 90th tick while reporting the decremented value at tick end.
                seat.finalTick=p.linkTicks==1;
                if (p.linkTicks) --p.linkTicks;
                continue;
            }
            p.linkTicks=0;
            seat.finalTick=false;
            if (seat.droneTicks) --seat.droneTicks;
            if (seat.droneTicks || !inputs[i].attack || !droneActive(s,i)) continue;
            const int row=ml::droneAim(s,map,p.pos,inputs[i].aim);
            if (row<0) continue;
            auto& e=s.enemies[row];
            seat.droneTicks=27;
            // A support zap cannot proc Execute, pay kills or feed a downed
            // diver's meter. At fractional health it can never heal the foe.
            const bool boss=e.kind==EnemyKind::Boss;
            const float damage=6.f*(boss ? guardianDamageScale(s) : 1.f);
            e.hp-=std::clamp(e.hp-1.f,0.f,damage);
            e.hurt=std::max(e.hurt,.10f);
            if (!boss) e.corrupted=std::max(e.corrupted,.90f);
            trigger(i,Reaction::Drone,p.pos,e.pos,e.id);
        }
    }
