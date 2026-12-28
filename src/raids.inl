    // Authority only. An active Survival site queues a single pulse. If
    // the pad is full, defer that pulse rather than building a backlog.
    struct RaidPulse { int bodies, live, interval; };

    RaidPulse survivalPulse() const {
        static constexpr RaidPulse tuning[]={{5,14,100},{7,21,78},{9,28,64},{11,35,53}};
        const auto plan=tuning[directorTier()];
        const int step=(raidDuration-s.grid.raidTicks)/(10*60);
        const int depth=int(std::min(6u,extraDepth(clockRank(s))/2u));
        const int crew=std::max(0,people()-1)*2+botCount();
        const int extraLive=4*(waveMultiplier(s.difficulty)-1);
        return {std::min(17,plan.bodies+2*step+depth/2+crew/2),
                std::min(52,plan.live+4*step+depth+crew+extraLive),
                std::max(34,plan.interval-9*step-depth)};
    }

    void queuePulse() {
        const auto pulse=survivalPulse();
        director.limit=pulse.live;
        if(director.pulseSent)return;
        director.pulseSize=pulse.bodies;
        s.reinforcements=pulse.bodies*waveMultiplier(s.difficulty);
    }

    void finishPulseBatch(int sent) {
        auto& d=director;
        // Higher tiers add infantry wings to each seeded pulse. A crowded
        // deck may split the formation. Keep its undelivered tail and
        // count retries against the interval, without banking more pulses.
        if(!d.pulseSent){
            d.pulseStart=s.grid.raidTicks;
            d.pulseInterval=survivalPulse().interval;
        }
        if(waveMultiplier(s.difficulty)>1 && s.reinforcements) {
            d.pulseSent+=sent;
            d.ticks=6;
            return;
        }
        const int elapsed=d.pulseStart-s.grid.raidTicks;
        d.ticks=std::max(1,d.pulseInterval+d.schedule.pick(10)-elapsed);
        d.pulseSent=0;
        queuePulse();
    }

    void armCaptain(int index,Enemy& e) {
        if(index || director.group || !s.grid.raid ||
           raidKind(s,s.room-1)!=RaidKind::Bounty)return;
        s.grid.raidTarget=e.id;
        e.hp=e.maxHp*=1.75f;
    }

    // Called after all impacts including the last tick. Wipes resolve
    // first. Extraction despawns surviving escorts with no kill credit.
    bool updateRaidObjective() {
        auto& grid=s.grid;
        if(!grid.raid)return false;
        if(director.forfeit){finishRaid();return true;}
        if(grid.raidTicks) {
            s.objective=battlefield().center;
            if(!raidOccupied(s,map))return true;
            if(!--grid.raidTicks){finishRaid();return true;}
            if(--director.ticks<=0) {
                // Re-evaluate after a ten-second boundary or crew change.
                // Preserve the rest of a partially delivered formation.
                queuePulse();
                sendGroup();
            }
            return true;
        }
        if(grid.raidTarget) {
            for(int i=0;i<s.enemyCount;++i) {
                const auto& e=s.enemies[i];
                if(e.id!=grid.raidTarget || e.hp<=0 || e.action==EnemyAction::Dead)continue;
                s.objective=e.pos;
                updateDirector();
                return true;
            }
            finishRaid();
            return true;
        }
        return false;
    }
