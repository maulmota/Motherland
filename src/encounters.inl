    // Host-only wave plan. The queue counts bodies, so a blocked entry never
    // consumes a ticket and a dead body fading out cannot eat the next group.
    enum class Crew { Outlaws, Crossfire, Kennel, Convoy, Salvage, Breach };
    struct Director {
        int room{}, wave{}, base{}, rosterSize{}, group{}, ticks{}, limit{}, failures{};
        int elites{}, callerGroup{-1};
        float angle{}, turn{};
        Crew crew{};
        Dice schedule{}, sites{}, traits{};
    } director;

    // The open apron in each room is reachable even by a brute. Try the
    // intended formation first, then widen it. Never clamp an invalid point
    // through a wall, onto a player, or onto a live enemy.
    bool entryPoint(Vec2& point, Vec2 focus, float scatter, float radius) {
        const Room& room = map.rooms[s.room];
        const float range = std::max(room.radius-radius,0.0f);
        auto safe = [&](Vec2 pos) {
            if (lengthSq(pos-room.center)>squared(range)) return false;
            for (const Player& p:s.players)
                if (p.active && lengthSq(p.pos-pos)<squared(3.7f+radius)) return false;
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
            if (safe(pos)) { point=pos; return true; }
        }
        // Spread-out divers can deny the entire inner apron. Sweep from
        // the outer perimeter inwards before deferring a blocked group.
        constexpr int rings=11, spokes=48;
        for (int ring=0; ring<rings; ++ring) {
            const float distance = range*(1.0f-float(ring)/float(rings));
            if (distance<=0) break;
            for (int j=0; j<spokes; ++j) {
                const Vec2 pos = room.center+dir(float(j)*(2*pi/float(spokes))+float(ring)*0.1f)*distance;
                if (safe(pos)) { point=pos; return true; }
            }
        }
        return false;
    }

    bool placeEnemy(EnemyKind kind, Vec2 focus, float scatter, float delay, bool small, bool waiting) {
        if (s.enemyCount>=MaxEnemies) return false;
        Body b = bodies[unsigned(kind)];
        if (small) b.radius = swarmRadius;
        Vec2 point{};
        if (!entryPoint(point,focus,scatter,b.radius)) return false;
        const int i = s.enemyCount++;
        Enemy& e = s.enemies[i];
        e = {};
        e.id = ++sequence;
        e.kind = kind;
        if (kind==EnemyKind::Boss) e.bossForm = s.bossForm;
        if (kind==EnemyKind::Elite) e.affix = Affix(1+director.traits.pick(4));
        e.radius = b.radius;
        e.pos = point;
        e.hp = e.maxHp = small ? 22.0f : b.hp*scaling();
        const int target = firstLiving();
        e.target = target>=0 ? s.players[target].pos : focus;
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
        return true;
    }

    // Boss phase changes can request adds outside the scheduled groups.
    void spawn(EnemyKind kind, Vec2 center, float radius, float delay=0, bool small=false) {
        placeEnemy(kind,center,radius,delay,small,false);
    }

    int directorTier() const { return validDifficulty(s.difficulty) ? int(s.difficulty) : 1; }

    int waveBudget(int players) const {
        return std::min(248,director.base+director.base*(players-1)/4);
    }

    Crew nextCrew() {
        auto& d = director;
        // The district favours a signature approach, but every faction can
        // appear elsewhere. Consecutive groups do not use the same tactic.
        constexpr Crew signature[]{Crew::Kennel,Crew::Salvage,Crew::Crossfire,Crew::Convoy};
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
    }

    void deployCaller(Enemy& e) {
        const int bonus=std::min(36,6+4*directorTier()+int(std::min(s.depth-1u,18u)));
        s.call={CallPhase::Calling,e.id,BanditCall::duration,bonus};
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
        director.limit=std::min(116,director.limit+call.strength);
        director.ticks=1;
    }

    struct Entry { EnemyKind kind; bool small{}; };

    Entry arrival(int index) {
        using K = EnemyKind;
        auto& d = director;
        const bool gate = s.room==0 && s.wave==1;
        if (d.group==0 && gate && index<4) {
            constexpr K vanguard[]{K::Raider,K::Gunner,K::Warden,K::Raider};
            return {vanguard[index]};
        }
        if (d.elites>0 && index==(gate && d.group==0 ? 4 : 0)) return {K::Elite};
        if (gate && d.group==1 && index==1) return {K::Hexer};
        if(d.group==d.callerGroup && index==2)
            return {d.crew==Crew::Convoy ? K::Warden : d.crew==Crew::Salvage ? K::Hexer : K::Gunner};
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
        const int roll = d.schedule.pick(100);
        if (d.crew==Crew::Kennel || roll<63) return {K::Hound,true};
        return {roll<85 ? K::Raider : K::Hound};
    }
    Vec2 rallyPoint(int index) const {
        const auto& d = director;
        const Room& room = map.rooms[s.room];
        const float rim = std::min(7.5f,room.radius*0.67f);
        const float side = index%2 ? 1.0f : -1.0f;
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
        const int budget = waveBudget(d.rosterSize);
        const int space = std::min(MaxEnemies-s.enemyCount,d.limit-s.remaining);
        // Wait for a real opening instead of spawning a lone specialist on
        // every kill. Dead actors still occupy array slots during their fade.
        if (space<std::min(6,s.reinforcements)) { d.ticks=12; return; }
        const bool gate = d.group==0 && s.room==0 && s.wave==1;
        d.crew = gate ? Crew::Outlaws : nextCrew();
        if (d.group>0) d.angle += d.turn*d.schedule.range(1.0f,2.5f);
        const int batch = d.group==0 ? std::min(42,6+budget/4)
                                    : std::min(28,4+budget/9+d.schedule.pick(4));
        // Fold a small tail into the group instead of stranding one enemy.
        const int desired = d.group==0 ? std::min(batch,s.reinforcements-4)
                                     : s.reinforcements-batch<4 ? s.reinforcements : batch;
        const int count = std::min(space,desired);
        int sent = 0;
        for (int i=0; i<count; ++i) {
            const Entry entry = arrival(i);
            const float scatter = gate && i<4 ? 0.65f : 2.45f;
            const float delay = 0.078f*float(i%6)+(i>5 ? 0.14f : 0.0f);
            if (!placeEnemy(entry.kind,rallyPoint(i),scatter,delay,entry.small,gate)) break;
            if (entry.kind==EnemyKind::Elite) --d.elites;
            if(d.group==d.callerGroup && i==2)deployCaller(s.enemies[s.enemyCount-1]);
            --s.reinforcements;
            ++sent;
        }
        if (!sent) {
            // An impossible custom arena must never deadlock an empty wave.
            // In a crowded room wait for enemies to move or die instead.
            if (s.remaining==0 && ++d.failures>=5) s.reinforcements=0;
            d.ticks=12;
            return;
        }
        d.failures=0;
        ++d.group;
        // The cadence deliberately varies even if the party kites forever.
        // Between 0.8 s at peak pressure and 4.4 s for an early Story group.
        const int depth = int(std::min(s.depth-1u,30u));
        d.ticks = std::max(48,192-36*directorTier()-6*depth-5*s.room+d.schedule.pick(73));
        if (d.crew==Crew::Kennel) d.ticks=std::max(48,d.ticks*3/4);
    }

    bool reinforcementsPending() const {
        return s.reinforcements>0 && director.room==s.room && director.wave==s.wave;
    }

    void updateDirector() {
        updateCall();
        if (!reinforcementsPending()) return;
        auto& d = director;
        // The local seat is constructed before the host knows its roster.
        // Raise the current wave budget once per new high-water mark. A
        // reconnect cannot buy the same extra group again.
        if (party>d.rosterSize) {
            s.reinforcements += waveBudget(party)-waveBudget(d.rosterSize);
            d.rosterSize=party;
            d.limit=std::min(116,std::max(d.limit,waveBudget(party)));
        }
        // A fast kill earns an immediate new tell, never an empty wait.
        if (--d.ticks<=0 || (s.remaining==0 && !d.failures)) sendGroup();
    }

    void beginWave() {
        s.phase = RunPhase::Combat;
        s.objective = map.rooms[s.room].center;
        ++s.wave;
        nextWave = 0;
        director = {};
        s.call={};
        auto& d = director;
        d.room=s.room;
        d.wave=s.wave;
        d.rosterSize=std::max(1,party);
        const std::uint32_t waveKey = s.seed ^ (s.depth*0x27d4eb2du)
                                    ^ (std::uint32_t(4*s.room+s.wave)*0xd6e8feb9u);
        d.schedule = Dice{waveKey};
        d.sites = Dice{waveKey^0xaaf8c761u};
        d.traits = Dice{waveKey^0x79c22ab9u};
        s.reinforcements = 0;
        if (s.room==RoomCount-1) {
            s.waveTotal = 1;
            spawn(EnemyKind::Boss,s.objective,0,0.38f);
            return;
        }
        const int tier = directorTier();
        const int depth = int(std::min(s.depth-1u,120u));
        if (s.wave==1) {
            const int draw = d.schedule.pick(100);
            const bool bonus = draw < 6+tier*12+4*std::min(depth,7)+4*s.room;
            // Sometimes the third room is a single continuous siege. Its
            // larger queue trades the intermission for extra pressure.
            s.waveTotal = s.room==0 ? 2 : bonus ? 3 : (s.room==2 && draw>=68 ? 1 : 2);
        }
        constexpr int opening[]{10,14,22,30};
        constexpr int gained[]{2,5,8,11};
        d.base = opening[tier]+(2+tier)*s.room+2*(s.wave-1)+gained[tier]*depth+d.schedule.pick(4);
        if (s.waveTotal==1) d.base += d.base*3/4;
        d.limit = std::min(116,waveBudget(d.rosterSize));
        d.angle = d.schedule.range(-pi,pi);
        d.turn = d.schedule.pick(2) ? 1.0f : -1.0f;
        const bool last = s.wave==s.waveTotal;
        const bool champion = (last && s.room>=1) || (s.room>0 && tier>=2)
                           || (tier==3 && last) || depth>=2;
        d.elites = champion ? 1+std::min(3,(tier+depth+s.room/2)/6) : 0;
        s.reinforcements = waveBudget(d.rosterSize);
        scheduleCall();
        sendGroup();
    }
