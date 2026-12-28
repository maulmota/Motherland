    // Host-only wave plan. The queue counts bodies, so a blocked entry never
    // consumes a ticket and a dead body fading out cannot eat the next group.
    enum class Crew { Outlaws, Crossfire, Kennel, Convoy, Salvage, Breach };
    struct Director {
        int guardsDue{}, guardRetry{};
        int room{}, wave{}, base{}, budget{}, group{}, ticks{}, limit{}, failures{};
        int elites{}, callerGroup{-1}, heat{}, healsDropped{};
        int pulseSize{}, pulseSent{}, pulseStart{}, pulseInterval{};
        // One short catch-up window after a genuine hit streak per wave.
        bool respite{};
        bool forfeit{}, escortSent{};
        std::array<std::uint32_t,MaxPlayers> injury{};
        float angle{}, turn{};
        Crew crew{};
        Dice schedule{}, sites{}, traits{};
    } director;

    // The open apron in each room is reachable even by a brute. Try the
    // intended formation first, then widen it. Never clamp an invalid point
    // through a wall, onto a player, or onto a live enemy.
    bool entryPoint(Vec2& point, Vec2 focus, float scatter, float radius, float& delay) {
        const Room& room = battlefield();
        const float range = std::max(room.radius-radius,0.0f);
        auto safe = [&](Vec2 pos,float reach,float gap) {
            if (lengthSq(pos-room.center)>squared(reach)) return false;
            for (const Player& p:s.players)
                if (p.active && lengthSq(p.pos-pos)<squared(gap+radius)) return false;
            for (int i=0; i<s.enemyCount; ++i) {
                const Enemy& e = s.enemies[i];
                if (e.hp>0 && lengthSq(e.pos-pos)<squared(e.radius+radius+0.04f)) return false;
            }
            return map.clearSegment(pos,room.center,radius);
        };
        for (int i=0; i<44; ++i) {
            const float a = director.sites.range(-pi,pi);
            const float distance = std::sqrt(director.sites.sample());
            const Vec2 pos = (i==0 || (i<16 && scatter>0)) ? focus+dir(a)*(scatter*distance)
                                  : room.center+dir(a)*(range*distance);
            if (safe(pos,range,3.7f)) { point=pos; return true; }
        }
        // Spread-out divers can deny the entire inner apron. Sweep from
        // the outer perimeter inwards before deferring a blocked group.
        const auto sweep=[&](float gap) {
            constexpr int rings=11, spokes=48;
            // Small decks can have only one free diagonal. Bias the outer
            // ring inward a millimetre so roundoff never discards it.
            const float rim=s.grid.raid ? range-.001f : range;
            for (int ring=0; ring<rings; ++ring) {
                const float distance = rim*(1.0f-float(ring)/float(rings));
                if (distance<=0) break;
                for (int j=0; j<spokes; ++j) {
                    const Vec2 pos = room.center+dir(float(j)*(2*pi/float(spokes))+float(ring)*0.1f)*distance;
                    if (safe(pos,range,gap)) { point=pos; return true; }
                }
            }
            return false;
        };
        if (sweep(3.7f)) return true;
        if (!s.grid.raid || s.room<=0 || s.room>=RoomCount || range<=0) return false;

        // A three-seat triangle can deny an elite the entire six-metre
        // deck. Try both access roads at full separation before tightening
        // the player exclusion on deck. Both backups get a longer tell.
        delay+=.55f;
        for (int end:{s.room-1,s.room}) {
            const auto& other=map.rooms[end];
            const Vec2 delta=other.center-room.center, along=normalized(delta);
            const Vec2 side{-along.z,along.x};
            const float limit=std::min(room.radius+5.f,length(delta)-.85f*other.radius)-radius;
            for (float t=range+.5f;t<=limit;t+=.5f) for (float shift:{0.f,.45f,-.45f}) {
                const Vec2 pos=room.center+along*t+side*shift;
                if (safe(pos,limit,3.7f)) { point=pos; return true; }
            }
        }
        if (sweep(2.2f)) return true;
        if (!safe(room.center,range,2.2f)) return false;
        point=room.center;
        return true;
    }

    bool placeEnemy(EnemyKind kind, Vec2 focus, float scatter, float delay, bool small, bool waiting) {
        if (s.enemyCount>=MaxEnemies) return false;
        Body b = bodies[unsigned(kind)];
        if (small) b.radius = swarmRadius;
        Vec2 point{};
        if (!entryPoint(point,focus,scatter,b.radius,delay)) return false;
        enterEnemy(kind,point,delay,small,waiting);
        return true;
    }

    void enterEnemy(EnemyKind kind,Vec2 point,float delay,bool small,bool waiting) {
        Body b=bodies[unsigned(kind)];
        if(small)b.radius=swarmRadius;
        const int i = s.enemyCount++;
        Enemy& e = s.enemies[i];
        e = {};
        e.id = ++sequence;
        e.kind = kind;
        if (kind==EnemyKind::Boss) e.bossForm = s.bossForm;
        if (kind==EnemyKind::Elite) e.affix = Affix(1+director.traits.pick(4));
        e.radius = b.radius;
        e.pos = point;
        e.hp = e.maxHp = small ? 22.0f : kind==EnemyKind::Boss ? guardianLife() : b.hp*scaling();
        const int target = firstLiving();
        e.target = target>=0 ? s.players[target].pos : point;
        e.yaw = yaw(e.target-e.pos);
        // Only the initial gate formation is standing at first sight. Every
        // subsequent entry telegraphs its exact location through Idle.
        e.pattern = waiting ? -1 : 0;
        e.duration = delay+(waiting ? director.sites.range(0.25f,0.52f)
                                    : director.sites.range(0.62f,0.84f));
        Brain& ai = brain[i];
        ai = {};
        ai.ready = e.duration+0.12f;
        ai.lastProbe = e.pos;
        ++s.remaining;
        event(EventKind::Spawn,Element::Corruption,e.pos,e.pos,float(kind),-1,e.id);
    }

    // Boss phase changes can request adds outside the scheduled groups.
    void spawn(EnemyKind kind, Vec2 center, float radius, float delay=0, bool small=false) {
        placeEnemy(kind,center,radius,delay,small,false);
    }

    int directorTier() const {
        return validDifficulty(s.difficulty) ? std::min(3,int(s.difficulty)) : 1;
    }

    int waveBudget() const {
        return partyWave(director.base,s.difficulty,party,botCount(),s.grid.raid);
    }

#include "raids.inl"

    // Each stolen device belongs to a different faction. Learn who guards
    // one by recognising its silhouette, before making a route commitment.
    struct Detail { Crew crew; EnemyKind keeper, escort; };
    Detail securityDetail() const {
        using K=EnemyKind;
        constexpr Detail detail[]{
            {Crew::Convoy,    K::Warden, K::Breaker},
            {Crew::Breach,    K::Hexer,  K::Brute},
            {Crew::Outlaws,   K::Brute,  K::Gunner},
            {Crew::Crossfire, K::Drone,  K::Gunner},
            {Crew::Kennel,    K::Breaker,K::Spitter},
            {Crew::Salvage,   K::Spitter,K::Drone}
        };
        static_assert(std::size(detail)==driveCount);
        return detail[unsigned(routeDrive(s,s.room-1))];
    }

    bool returningGuards() const {
        return s.room>0 && s.room<RoomCount && !s.grid.raid && s.wave==1 &&
               (s.grid.taken & (1u<<(s.room-1)));
    }

    void reinforceBoss() {
        if (s.room!=RoomCount-1 || director.escortSent || !returningGuards()) return;
        for (int i=0;i<s.enemyCount;++i) {
            const Enemy& boss=s.enemies[i];
            if (boss.kind!=EnemyKind::Boss || boss.stage!=1 || boss.hp<=0 ||
                boss.action==EnemyAction::Dead) continue;
            // This runs after phase summons and hazard damage. Never leave
            // a pending guard queue when the boss dies. Both guards wait
            // through even the longer of the two breaker beams.
            director.escortSent=true;
            const auto center=map.rooms[s.room].center;
            const auto gate=center+normalized(map.sites[s.room-1].center-center)*7.5f;
            const auto detail=securityDetail();
            if (placeEnemy(detail.keeper,gate,2.f,1.2f,false,false))
                placeEnemy(detail.escort,gate,2.f,1.4f,false,false);
            break;
        }
    }

    Crew nextCrew() {
        auto& d = director;
        // The district favours a signature approach, but every faction can
        // appear elsewhere. Consecutive groups do not use the same tactic.
        if(d.group==0 && (s.grid.raid || returningGuards()))return securityDetail().crew;
        constexpr Crew signature[]{Crew::Kennel,Crew::Salvage,Crew::Crossfire,Crew::Convoy,Crew::Breach,Crew::Outlaws};
        static_assert(std::size(signature)==themeCount);
        Crew next = d.schedule.pick(3)==0 ? signature[unsigned(themeFor(s.seed))]
                                          : Crew(d.schedule.pick(6));
        if (s.room==1 && s.wave==1 && !d.group) return signature[unsigned(themeFor(s.seed))];
        if (d.group>0 && next==d.crew) next = Crew((int(next)+1+d.schedule.pick(5))%6);
        return next;
    }

    // A selected crew has one radio operator. This stream is independent
    // of formation, placement and kit draws. No calls at the gate or boss.
    void scheduleCall() {
        const int tier=directorTier();
        if(!tier || s.room<1 || s.room>=RoomCount-1)return;
        Dice radio{s.seed ^ (s.depth*0x9e3779b9u) ^ 0xe71a9515u};
        const int lead=radio.pick(3);
        if((s.room-1+3-lead)%3>=tier)return;
        radio.cursor^=unsigned(s.room)*0x912a50d3u;
        if(s.wave==1+radio.pick(s.waveTotal))director.callerGroup=radio.pick(2);
        // Keep the radio operator out of the returning security detail.
        if(director.callerGroup==0 && returningGuards())director.callerGroup=1;
    }

    void deployCaller(Enemy& e) {
        const int bonus=std::min(36,6+4*directorTier()+int(std::min(clockRank(s)-1u,18u)));
        s.call={CallPhase::Calling,e.id,BanditCall::duration,bonus*waveMultiplier(s.difficulty)};
        e.hp=e.maxHp*=1.55f;
        director.callerGroup=-1;
    }

    void updateCall() {
        auto& call=s.call;
        if(call.phase==CallPhase::Quiet)return;
        if(call.phase!=CallPhase::Calling){
            if(--call.ticks<=0)call={};
            return;
        }
        // Kill on the last tick wins. Do not keep an index into the
        // compacting enemy array or grant the reward twice on a seat change.
        bool alive=false;
        for(int i=0;i<s.enemyCount;++i) {
            if(s.enemies[i].id==call.target && s.enemies[i].hp>0){alive=true;break;}
        }
        if(!alive) {
            call.phase=CallPhase::Jammed;
            call.ticks=85;
            for(auto& p:s.players)if(living(p))
                p.ultimate=std::min(100.f,p.ultimate+BanditCall::bonus);
            return;
        }
        if(--call.ticks>0)return;
        call.phase=CallPhase::Answered;
        call.ticks=100;
        s.reinforcements+=call.strength;
        // The existing placement and admission rules also govern backup.
        // Even a lone escapee can summon a new pack after the queue emptied.
        director.limit=std::min(maxLiveWave,director.limit+call.strength);
        director.ticks=1;
    }

    struct Entry { EnemyKind kind; bool small{}; };

    Entry arrival(int index) {
        using K = EnemyKind;
        auto& d = director;
        const bool gate = s.room==0 && s.wave==1;
        const auto habitat=themeFor(s.seed);
        const bool cold=habitat==Theme::Frost, wet=habitat==Theme::Rain;
        if (d.group==0 && gate && index<4) {
            constexpr K vanguard[]{K::Raider,K::Gunner,K::Warden,K::Raider};
            return {vanguard[index]};
        }
        if (d.group==0 && index<2 && (s.grid.raid || returningGuards())) {
            if (!index && s.grid.raid && raidKind(s,s.room-1)==RaidKind::Bounty)
                return {K::Elite};
            const auto detail=securityDetail();
            return {index==0 ? detail.keeper : detail.escort};
        }
        if (d.elites>0 && index==(gate && d.group==0 ? 4 : 0)) return {K::Elite};
        if (gate && d.group==1 && index==1) return {K::Hexer};
        if(d.group==d.callerGroup && index==2)
            return {d.crew==Crew::Convoy ? K::Warden : d.crew==Crew::Salvage ? K::Hexer : K::Gunner};
        if((cold || wet) && gate && !d.group && index==5)return {cold?K::Skater:K::Leech};
        if((cold || wet) && gate && !d.group && index==6)return {cold?K::Howitzer:K::Conduit};
        if((cold || wet) && index==1 && d.group%3!=2 && !(s.grid.raidTicks && d.pulseSent))
            return {cold?K::Howitzer:K::Conduit};
        // One late reinforcement in three arrives with a second flank
        // under cover. Higher threat doubles the frequency. Reserve the
        // caller, boss, raid, first formation and elite positions.
        if(d.group && !s.grid.raid && d.group%3<threatFlank(s)) {
            if(index==4)return {K::Warden};
            if(index==5)return {cold?K::Howitzer:wet?K::Conduit:
                                d.crew==Crew::Kennel?K::Spitter:d.group%2?K::Gunner:K::Hexer};
        }
        if((cold || wet) && (index==3 || (index>=5 && index%4==1)))
            return {cold?K::Skater:K::Leech};
        // Specialists shape the engagement, then light bodies carry the
        // pressure. Limit simultaneous shooters, shields and stomps even
        // when 100+ enemies are present.
        if (index<4) {
            switch (d.crew) {
            case Crew::Outlaws:  return {index==1 ? K::Gunner : K::Raider};
            case Crew::Crossfire:return {index<2 ? K::Gunner : K::Raider};
            case Crew::Kennel:   return {index==1 ? K::Spitter : K::Hound};
            case Crew::Convoy:   return {index==0 ? K::Breaker : index==1 ? K::Warden : K::Raider};
            case Crew::Salvage:  return {index==1 ? K::Drone : index==2 ? K::Hexer : K::Hound};
            case Crew::Breach:   return {index==0 ? K::Brute : index==1 ? K::Hexer : K::Raider};
            }
        }
        // Alternate flanking infantry and a heavy that punishes standing
        // still. Keep the first formation and small raid decks readable.
        if (d.group && !s.grid.raid) {
            if (directorTier()>=2 && index==6 && (d.group%2 || party>1))
                return {d.crew==Crew::Convoy ? K::Gunner : d.crew==Crew::Kennel ? K::Spitter : K::Raider};
            if (directorTier()==3 && index==9 && d.group%2==0)
                return {d.crew==Crew::Breach ? K::Warden : K::Breaker};
        }
        // Extra Survival infantry must not advance the Cataclysm clock.
        const bool wing=s.grid.raidTicks && index>=d.pulseSize;
        const int roll = (wing ? d.traits : d.schedule).pick(100);
        if (d.crew==Crew::Kennel || roll<63) return {K::Hound,true};
        return {roll<85 ? K::Raider : K::Hound};
    }
    Vec2 rallyPoint(int index) const {
        const auto& d = director;
        const Room& room = battlefield();
        const float rim = std::min(7.5f,room.radius*0.67f);
        const float side = index%2 ? 1.0f : -1.0f;
        if(!d.group && (index==3 || index==4) && plannedStreet()==StreetKind::Invasion)
            return room.center+dir(d.angle)*(side*rim);
        // Keep the gate's bandits in the player's first camera frame.
        if (d.group==0 && s.room==0 && s.wave==1 && index<4) {
            const Vec2 forward = normalized(room.center-map.spawn);
            const Vec2 right{-forward.z,forward.x};
            return room.center+right*(side*(index<2 ? 1.0f : 2.8f))
                              +forward*(index==1 ? 1.6f : 0.0f);
        }
        switch (d.crew) {
        case Crew::Outlaws:   // narrow, oblique flanking column
            return room.center+dir(d.angle+side*0.21f)*(rim-0.62f*float(index%4));
        case Crew::Crossfire: // diametrically opposed firing positions
            return room.center+dir(d.angle)*(side*rim);
        case Crew::Kennel:    // encirclement with a moving gap
            return room.center+dir(d.angle+float(index%10)*0.49f)*rim;
        case Crew::Convoy:    // armoured head with a trailing file
            return room.center+dir(d.angle)*(index<2 ? 3.8f : rim);
        case Crew::Salvage:   // a three-pronged advance
            return room.center+dir(d.angle+float(index%3)*(2*pi/3))*rim;
        case Crew::Breach:    // converging column with one close heavy
            return room.center+dir(d.angle+side*0.82f)*(index==0 ? 3.5f : rim);
        }
        return room.center;
    }

    void sendGroup() {
        auto& d = director;
        const auto& tuning=difficultyTuning(s.difficulty).waves;
        const int multiplier=waveMultiplier(s.difficulty);
        const bool insane=multiplier>1;
        const int extra=std::max(0,multiplier-3);
        const int retry=insane ? 6 : 12;
        const int space = std::min(MaxEnemies-s.enemyCount,d.limit-s.remaining);
        // Wait for a real opening instead of spawning a lone specialist on
        // every kill. Dead actors still occupy array slots during their fade.
        if (space<std::min(s.grid.raid?3:6,s.reinforcements)) { d.ticks=retry; return; }
        const bool gate = d.group==0 && s.room==0 && s.wave==1;
        if (!d.pulseSent) {
            d.crew = gate ? Crew::Outlaws : nextCrew();
            if (d.group>0) d.angle += d.turn*d.schedule.range(1.0f,2.5f);
        }
        const int batch = d.pulseSent ? s.reinforcements :
                          d.group==0 ? std::min(insane?48+4*extra:42,6+d.budget/4+tuning.groupBonus)
                                     : std::min(insane?36+4*extra:28,4+d.budget/9+d.schedule.pick(4)+tuning.groupBonus);
        // Fold a small tail into the group instead of stranding one enemy.
        const int desired = d.group==0 ? std::min(batch,s.reinforcements-4)
                                     : s.reinforcements-batch<4 ? s.reinforcements : batch;
        const int raidBatch=s.grid.raidTicks ? s.reinforcements : std::min(s.reinforcements,insane?8:6);
        // Avoid stranding the final few open slots below the minimum
        // group size when the queue extends well beyond the live limit.
        const int streetBatch=insane && space-desired<6 ? std::min(space,s.reinforcements) : desired;
        const int count = std::min(space,s.grid.raid ? raidBatch : streetBatch);
        int sent = 0;
        for (int i=d.pulseSent; i<d.pulseSent+count; ++i) {
            const Entry entry = streetEntry(i,arrival(i));
            const float scatter = gate && i<4 ? 0.65f : 2.45f;
            const float delay = 0.078f*float(i%6)+(i>5 ? 0.14f : 0.0f)
                              + (insane && s.grid.raidTicks ? .22f*float(i/12) : 0.f);
            if (!placeEnemy(entry.kind,rallyPoint(i),scatter,delay,entry.small,gate)) break;
            armVault(i,s.enemies[s.enemyCount-1]);
            armCaptain(i,s.enemies[s.enemyCount-1]);
            if (entry.kind==EnemyKind::Elite && d.elites>0) --d.elites;
            if(d.group==d.callerGroup && i==2)deployCaller(s.enemies[s.enemyCount-1]);
            --s.reinforcements;
            ++sent;
        }
        if (!sent) {
            // An impossible custom arena must never deadlock an empty wave.
            // In a crowded room wait for enemies to move or die instead.
            if (s.remaining==0 && ++d.failures>=5) {
                d.forfeit=s.grid.raid;
                s.reinforcements=0;
            }
            d.ticks=retry;
            return;
        }
        d.failures=0;
        if (!d.pulseSent) ++d.group;
        if(s.grid.raidTicks) {
            finishPulseBatch(sent);
            return;
        }
        // The cadence deliberately varies even if the party kites forever.
        // Insane accelerates backfill without shortening any enemy tell.
        const int depth = int(std::min(clockRank(s)-1u,30u));
        const int floor=insane ? 30-3*extra : 48;
        d.ticks = std::max(floor,tuning.interval-6*depth-5*s.room-std::min(18,int(s.arsenal)/3)+d.schedule.pick(tuning.jitter));
        if (d.crew==Crew::Kennel) d.ticks=std::max(floor,d.ticks*3/4);
        if (s.grid.raid)d.ticks=std::min(108,d.ticks);
        d.ticks=std::max(floor,d.ticks-d.heat*5);
    }

    bool reinforcementsPending() const {
        return (s.reinforcements>0 || director.guardsDue>0) && director.room==s.room && director.wave==s.wave;
    }

    void breathe(int slot,float damage){
        auto& d=director;
        if(damage<=0 || d.respite || !reinforcementsPending() || s.call.phase==CallPhase::Calling)return;
        const auto last=d.injury[slot];
        d.injury[slot]=s.tick;
        // A loss or two hits in the same second warrant an extra beat.
        // Keep the original queue, admits and wave identity intact.
        if(s.players[slot].hp>0 && (!last || s.tick-last>60))return;
        d.ticks+=42;
        d.respite=true;
    }

    void updateDirector() {
        updateCall();
        if(director.guardsDue && --director.guardRetry<=0)placeGuardians();
        reinforceBoss();
        if (!reinforcementsPending() || director.guardsDue) return;
        auto& d = director;
        // The local seat is constructed before the host knows its roster.
        // Track the largest paid budget, not just occupied seats. A human
        // can take over a bot slot, then reconnect without buying it twice.
        const int requested=waveBudget();
        if (requested>d.budget) {
            s.reinforcements+=requested-d.budget;
            d.budget=requested;
            d.limit=std::min(s.grid.raid?maxLiveRaid:maxLiveWave,std::max(d.limit,requested));
        }
        // A fast kill earns an immediate new tell, never an empty wait.
        if (--d.ticks<=0 || (s.remaining==0 && !d.failures)) sendGroup();
    }

    void beginWave() {
        if(s.phase==RunPhase::Travel)disengagePatrol();
        s.summonTicks=0;
        s.grid.calls=0;
        s.phase = RunPhase::Combat;
        s.objective = battlefield().center;
        ++s.wave;
        nextWave = 0;
        director = {};
        s.call={};
        auto& d = director;
        d.room=s.room;
        d.wave=s.wave;
        d.heat=heatLevel(s);
        const std::uint32_t waveKey = s.seed ^ (s.grid.raid?0x7243a591u:0u) ^ (s.depth*0x27d4eb2du)
                                    ^ (std::uint32_t(4*s.room+s.wave)*0xd6e8feb9u);
        d.schedule = Dice{waveKey};
        d.sites = Dice{waveKey^0xaaf8c761u};
        d.traits = Dice{waveKey^0x79c22ab9u};
        s.reinforcements = 0;
        if (s.grid.raid) {
            // Survival replaces its queue after every pulse. A Bounty
            // ends on the captain. Only a Sweep requires every last guard.
            s.waveTotal=1;
            const int tier=directorTier();
            const int depth=int(std::min(clockRank(s)-1u,12u));
            d.base=7+2*tier+s.room+d.heat+std::min(depth,8);
            if(tier>=2)d.base+=(tier-1)*(3+depth/2);
            d.budget=waveBudget();
            d.limit=std::min(maxLiveRaid,d.budget);
            const auto along=map.rooms[s.room].center-s.objective;
            d.angle=yaw(along)+d.schedule.range(-.55f,.55f);
            d.turn=d.schedule.pick(2)?1.f:-1.f;
            d.elites=tier>0 && (s.room>=3 || d.heat>=2 || tier>=2) ? waveMultiplier(s.difficulty):0;
            s.reinforcements=d.budget;
            if(s.grid.raidTicks)queuePulse();
            sendGroup();
            return;
        }
        if (s.room==RoomCount-1) {
            s.waveTotal = 1;
            guardianRank=clockRank(s);
            guardianPercent=threatLife(s);
            director.guardsDue=waveMultiplier(s.difficulty);
            placeGuardians();
            return;
        }
        const int tier = directorTier();
        const int depth = int(std::min(clockRank(s)-1u,120u));
        if (s.wave==1) {
            const int draw = d.schedule.pick(100);
            const bool bonus = draw < 6+tier*12+4*std::min(depth,7)+4*s.room;
            // Sometimes the third room is a single continuous siege. Its
            // larger queue trades the intermission for extra pressure.
            s.waveTotal = s.room==0 ? 2 : bonus ? 3 : (s.room==2 && draw>=68 ? 1 : 2);
        }
        d.base = clockWaveBase(s)+(2+tier)*s.room+2*(s.wave-1)+d.schedule.pick(waveSpread+1);
        if (s.waveTotal==1) d.base += d.base*3/4;
        // Add a fifth to the opening crew before heat and the normal party
        // scaling. Story gets the returning detail at its original size.
        if (tier && returningGuards()) d.base+=(d.base+2)/5;
        // Fixed at the start of this wave. Heat increases body count and
        // shifts the mix without speeding up already-telegraphed attacks.
        if(s.room>0)d.base+=d.heat*traceWaveBonus(s.difficulty);
        d.budget=waveBudget();
        d.limit=std::min(maxLiveWave,d.budget);
        d.angle = d.schedule.range(-pi,pi);
        d.turn = d.schedule.pick(2) ? 1.0f : -1.0f;
        const bool last = s.wave==s.waveTotal;
        const bool champion = (last && s.room>=1) || (s.room>0 && tier>=2)
                           || tier==3 || (tier==2 && last) || depth>=2;
        d.elites = champion ? 1+std::min(3,(tier+depth+s.room/2)/6) : 0;
        if(s.room>0 && last && d.heat>=eliteTrace)d.elites=std::min(d.elites+1,4);
        d.elites*=waveMultiplier(s.difficulty);
        s.reinforcements = d.budget;
        scheduleCall();
        sendGroup();
        beginStreet();
    }
