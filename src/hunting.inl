    // Travelling leaves the exits open. Patrols enter around the moving
    // party, independently of the street's finite queue. Never require a
    // straggler to die to operate a terminal or enter the next sector.
    struct Patrol {
        unsigned serial{};
        int owed{}, formation{};
        float angle{};
        Dice rng{};
    } patrol;
    int caller{-1};

    void disengagePatrol() {
        const bool fought=patrol.serial || s.enemyCount;
        patrol={};
        s.patrolTicks=patrolGrace;
        if(!fought)return;
        // Leave no delayed damage, focus marks or modifiers on the next field.
        faults={};burstCount=0;
        s.focusOrder={};
        s.remaining=s.enemyCount=s.reinforcements=s.hazardCount=0;
        resetTeam();
        resetMastery();
        resetMutations();
        resetDrives();
        resetCascades();
    }
    void sendPatrol(int slot) {
        auto& r=patrol;
        const int count=waveMultiplier(s.difficulty);
        const int tier=directorTier();
        const int age=int(std::min(12u,clockRank(s)-1u));
        const int cap=std::min(92,(10+tier*3+age+2*(party-1))*count);
        if(s.remaining>=cap || s.enemyCount>=MaxEnemies){s.patrolTicks=20;return;}
        if(!r.owed) {
            ++r.serial;
            r.rng=Dice{salvageHash(s.seed ^ (unsigned(s.room)*0xc2b2ae35u) ^ (r.serial*0x9e3779b9u))};
            r.formation=r.rng.pick(3); // trailing stragglers, pincer, encirclement
            r.angle=r.rng.range(-pi,pi);
            r.owed=(3+tier+r.rng.pick(3)+age/3+std::min(2,party-1))*count;
        }
        const auto theme=themeFor(s.seed);
        const auto origin=s.players[slot].pos;
        const int batch=std::min({r.owed,cap-s.remaining,MaxEnemies-s.enemyCount,
                                  r.formation==0?1:3+count});
        int sent=0;
        for(int j=0;j<batch;++j) {
            using K=EnemyKind;
            const bool heavy=(r.owed%7==0);
            const bool shooter=(r.owed%4==0);
            const bool veteran=heavy && (tier>=2 || age>=2) && (r.serial%3==0);
            K kind=veteran?K::Elite:heavy?K::Breaker:shooter?K::Gunner:r.rng.pick(3)?K::Raider:K::Hound;
            if(!veteran && theme==Theme::Frost)kind=shooter?K::Howitzer:K::Skater;
            if(!veteran && theme==Theme::Rain)kind=shooter?K::Conduit:K::Leech;
            const float radius=bodies[unsigned(kind)].radius;
            const float side=r.formation==0?0.f:r.formation==1?pi*float(r.owed%2):2.4f*float(r.owed);
            bool found=false;
            for(int trial=0;trial<30 && !found;++trial) {
                const auto angle=r.angle+side+(trial<9?r.rng.range(-.58f,.58f):r.rng.range(-pi,pi));
                const Vec2 at=origin+dir(angle)*r.rng.range(5.9f,10.7f);
                if(!map.clearSegment(origin,at,radius) || !map.walkable(at,radius))continue;
                bool safe=true;
                for(const auto& p:s.players)if(p.active && lengthSq(at-p.pos)<squared(3.9f+radius))safe=false;
                for(int i=0;i<s.enemyCount && safe;++i) {
                    const auto& e=s.enemies[i];
                    if(e.hp>0 && lengthSq(at-e.pos)<squared(radius+e.radius+.1f))safe=false;
                }
                if(!safe)continue;
                enterEnemy(kind,at,.27f+float(j)*.07f,false,false);
                found=true;
                --r.owed;
                ++sent;
            }
            if(!found)break;
        }
        if(!sent){s.patrolTicks=34;return;}
        const int interval=std::max(110,355-28*tier-14*age-std::min(58,int(s.arsenal)));
        s.patrolTicks=r.owed ? (r.formation==0?16:10) : interval+r.rng.pick(100);
    }
    void huntRoad() {
        if(s.enemyCount)advanceEnemies();
        updateHazards();
        updateCascades();
        resolveBursts();
        compactEnemies();
        const int slot=leaderSlot(s);
        if(slot<0 || s.grid.hold || s.grid.rallyTicks)return;
        if(s.patrolTicks && --s.patrolTicks)return;
        sendPatrol(slot);
    }
    bool signalBoss(const std::array<Input,MaxPlayers>& input) {
        const int lead=leaderSlot(s);
        if(lead<0 || !input[lead].summon || !canSummon(s)){
            s.summonTicks=0;caller=-1;return false;
        }
        if(caller!=lead){caller=lead;s.summonTicks=0;}
        if(++s.summonTicks<summonDuration)return false;
        s.summonTicks=0;caller=-1;
        // Respect a hit already waiting for its network dodge window.
        for(int i=0;i<MaxPlayers;++i)settleContact(i,true);
        if(leaderSlot(s)<0)return false;
        // A skipped vault is forfeited. An unresolved hunter grudge
        // still follows the expedition until the hunter is defeated.
        closeStreet();
        s.vaultRoad=0;
        vaultGuard={};
        resetDrives();resetCascades();resetMastery();resetMutations();resetTeam();
        // Pending quakes, detonations and ground pickups belong to the
        // street being abandoned. Never resolve them in the boss arena.
        faults={};burstCount=0;s.pickupCount=0;
        s.skipped=std::uint8_t(RoomCount-1-s.room);
        s.room=RoomCount-1;
        s.wave=s.remaining=s.enemyCount=s.reinforcements=s.hazardCount=0;
        s.grid.rallyTicks=s.grid.operatorSlot=s.grid.hold=0;
        s.grid.calls=0;
        s.street={};s.call={};
        joinAnchor=map.rooms.back().center;
        for(int i=0;i<MaxPlayers;++i){
            auto& p=s.players[i];
            if(!p.active)continue;
            p.pos=map.nearestFree(joinAnchor+dir(1.5707963f*float(i))*1.15f,playerRadius);
            p.vel={};p.castingUltimate=false;
            if(living(p)) {
                p.action=Action::Idle;
                p.phase=p.duration=p.chain=0.f;
                p.invuln=std::max(p.invuln,.75f);
            }
            auto& m=motor[i];
            m.drive=m.dashDir={};m.overdrive=false;
            m.linked=m.boosted=m.primed=m.perfect=m.attackHeld=m.pressurized=false;
            m.contacts=m.weave=0;
            m.echo=m.repeating=false;
            p.combo=0;
            m.requestCut=m.requestCast=m.requestUltimate=m.requestDash=0;
        }
        beginWave();
        return true;
    }
