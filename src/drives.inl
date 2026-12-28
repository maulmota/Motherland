    // The installed bits belong to the crew. Only the host keeps contact
    // counters, planted fences and unspent shots. No effect reads the cue log.
    struct DriveLine {
        Vec2 from{}, to{};
        int ticks{}, count{};
        std::array<std::uint32_t,6> tripped{};
    };
    struct Shell {
        Vec2 centre{};
        int index{}; // Consumed this tick before updateCombat compacts enemies.
    };
    struct DriveSeat {
        Vec2 anchor{}, centre{};
        bool dashing{}, vortex{}, lens{}, reflected{};
        // Even a fully refunded Sable dash takes ten ticks. The oldest of
        // eight lines expires before she can lay a ninth.
        std::array<DriveLine,8> lines{};
        int nextLine{}, hits{}, shells{}, struck{};
        std::array<Shell,(MaxEnemies+2)/3> salvo{};
        std::array<std::uint32_t,12> bombed{};
        // Both the previous hazard pass and this tick's attacks can score.
        int bolts{};
        std::array<Vec2,(2*MaxEnemies+4)/5> hunts{};
    };
    std::array<DriveSeat,MaxPlayers> drives{};
    int crewKills{}, driveTurn{};

    void resetDriveSeat(int slot) { drives[slot]={}; }
    void resetDrives() { drives={}; crewKills=driveTurn=0; }

    // Indirect damage keeps normal kill attribution, imprint and drop rules.
    // It adds no direct status, weapon contact or ultimate charge.
    void driveHit(int slot,int i,float base,Element element,Vec2 from,float stun=0) {
        auto& m=motor[slot];
        const bool casting=std::exchange(m.overdrive,true);
        hit(i,slot,s.enemies[i].kind==EnemyKind::Boss ? base*.6f : base,element,from,stun,0,false);
        m.overdrive=casting;
    }
    using DriveMarks=std::array<bool,MaxEnemies>;
    int driveTarget(Vec2 from,float radius,const DriveMarks& skip={}) const {
        int best=-1;
        float range=squared(radius);
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            const float d=lengthSq(e.pos-from);
            if(e.hp<=0 || skip[i] || d>range || !map.clearSegment(from,e.pos))continue;
            best=i;range=d;
        }
        return best;
    }

    void driveDash(int slot) {
        if(s.phase!=RunPhase::Combat || !hasDrive(s,Drive::Wire))return;
        auto& d=drives[slot];
        d.anchor=s.players[slot].pos;
        d.dashing=true;
    }
    void plantWire(int slot) {
        auto& d=drives[slot];
        if(!std::exchange(d.dashing,false))return;
        // A sliding dash can finish around a corner. Clip the straight
        // strand back to the last visible point and reject wall taps.
        const auto end=s.players[slot].pos;
        const auto axis=normalized(end-d.anchor);
        const float span=shotLength(map,d.anchor,axis,dist(end,d.anchor));
        if(span<.35f)return;
        auto& line=d.lines[d.nextLine];
        d.nextLine=(d.nextLine+1)%int(d.lines.size());
        line={d.anchor,d.anchor+axis*span,72};
        trigger(slot,Reaction::Wire,line.from,line.to);
    }
    void tripWire(int slot,DriveLine& line) {
        --line.ticks;
        const auto axis=line.to-line.from;
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(e.hp<=0)continue;
            const auto point=line.from+axis*unit(dot(e.pos-line.from,axis)/lengthSq(axis));
            const auto last=line.tripped.begin()+line.count;
            if(lengthSq(point-e.pos)>squared(.23f+e.radius) ||
               std::find(line.tripped.begin(),last,e.id)!=last || !map.clearSegment(point,e.pos))continue;
            line.tripped[line.count++]=e.id;
            event(EventKind::Chain,Element::Arc,point,e.pos,24.f,slot,e.id);
            driveHit(slot,i,24.f,Element::Arc,point,.18f);
            if(line.count==int(line.tripped.size())){line.ticks=0;break;}
        }
    }

    // One primaryContact per body, including a lethal hit. Wait for every
    // weapon trace to finish before changing any neighbouring target.
    void driveContact(int slot,int index) {
        if(s.phase!=RunPhase::Combat)return;
        auto& d=drives[slot];
        if(motor[slot].contacts==1){d.struck=0;d.reflected=false;}
        if(!d.reflected && hasDrive(s,Drive::Lens))d.lens=true;
        if(hasDrive(s,Drive::Mortar) && ++d.hits==3) {
            d.hits=0;
            if(d.shells<int(d.salvo.size()))d.salvo[d.shells++]={s.enemies[index].pos,index};
        }
    }
    void mortar(int slot,const Shell& shell) {
        auto& d=drives[slot];
        int count=0;
        // Start at the marked body so a packed foreground can't screen it.
        // One wound per body per swing, even across ticks of compaction.
        for(int n=0;n<s.enemyCount && d.struck<int(d.bombed.size());++n) {
            const int i=(shell.index+n)%s.enemyCount;
            const auto& e=s.enemies[i];
            const auto last=d.bombed.begin()+d.struck;
            if(e.hp<=0 || lengthSq(e.pos-shell.centre)>squared(2.5f+e.radius) ||
               std::find(d.bombed.begin(),last,e.id)!=last || !map.clearSegment(shell.centre,e.pos))continue;
            if(!count)trigger(slot,Reaction::Mortar,s.players[slot].pos,shell.centre,s.enemies[shell.index].id);
            d.bombed[d.struck++]=e.id;
            driveHit(slot,i,24.f,Element::Fire,shell.centre,.14f);
            if(++count==4)break;
        }
    }
    void deflect(int slot) {
        const auto origin=s.players[slot].pos;
        float nearest=squared(4.f);
        int bolt=-1;
        for(int i=0;i<s.hazardCount;++i) {
            const auto& h=s.hazards[i];
            const float range=lengthSq(origin-h.pos);
            if(h.kind!=HazardKind::Bolt || !h.hostile || h.phase>=1 || range>nearest ||
               !map.clearSegment(origin,h.pos))continue;
            bolt=i;nearest=range;
        }
        if(bolt<0)return;
        drives[slot].reflected=true;
        auto& h=s.hazards[bolt];
        h.phase=1; // No later seat or hostile projectile pass can reuse it.
        const int target=driveTarget(h.pos,10.f);
        if(target>=0) {
            const auto& e=s.enemies[target];
            trigger(slot,Reaction::Lens,h.pos,e.pos,e.id);
            driveHit(slot,target,22.f,Element::Arc,h.pos);
        } else {
            const auto axis=lengthSq(h.vel)>.001f ? -normalized(h.vel) : dir(s.players[slot].yaw);
            trigger(slot,Reaction::Lens,h.pos,h.pos+axis*shotLength(map,h.pos,axis,2.5f));
        }
    }

    void drivePower(int slot) {
        if(s.phase!=RunPhase::Combat || !hasDrive(s,Drive::Graft))return;
        const auto origin=s.players[slot].pos;
        DriveMarks drained{};
        float pool=0;
        for(int n=0;n<3;++n) {
            const int i=driveTarget(origin,5.f,drained);
            if(i<0)break;
            drained[i]=true;
            const auto& e=s.enemies[i];
            if(!n)trigger(slot,Reaction::Graft,e.pos,origin,e.id);
            const float hp=e.hp;
            driveHit(slot,i,16.f,Element::Corruption,origin);
            pool+=std::min(16.f,hp-e.hp)*.25f;
        }
        if(pool<=0)return;
        // Split actual stolen life. Four casters can't each multiply their
        // return by four, and healthy teammates never dilute the share.
        const auto wounded=[](const Player& p){return living(p) && p.hp<p.maxHp;};
        const int count=int(std::count_if(s.players.begin(),s.players.end(),wounded));
        if(count)for(auto& p:s.players)if(wounded(p))heal(p,pool/float(count));
    }

    void driveKill(int slot,Vec2 pos) {
        if(s.phase!=RunPhase::Combat || !hasDrive(s,Drive::Hunter) || ++crewKills<5)return;
        crewKills=0;
        auto& d=drives[slot];
        if(d.bolts<int(d.hunts.size()))d.hunts[d.bolts++]=pos;
    }
    void huntBolts(int slot) {
        auto& d=drives[slot];
        // Spend only the opening batch. A fatal return shot can contribute
        // to a future fifth kill, but it cannot recurse through fall().
        DriveMarks hunted{};
        const int count=d.bolts;
        for(int n=0;n<count;++n) {
            const auto from=d.hunts[n];
            const int i=driveTarget(from,12.f,hunted);
            if(i<0)continue;
            hunted[i]=true;
            const auto& e=s.enemies[i];
            trigger(slot,Reaction::Hunter,from,e.pos,e.id);
            driveHit(slot,i,54.f,Element::Arc,from,.18f);
        }
        std::move(d.hunts.begin()+count,d.hunts.begin()+d.bolts,d.hunts.begin());
        d.bolts-=count;
    }

    void drivePerfect(int slot) {
        if(s.phase!=RunPhase::Combat || !hasDrive(s,Drive::Vortex))return;
        drives[slot].vortex=true;
        drives[slot].centre=s.players[slot].pos;
    }
    void sinkhole(int slot,Vec2 centre) {
        int count=0;
        for(int i=0;i<s.enemyCount;++i) {
            auto& e=s.enemies[i];
            if(e.hp<=0 || lengthSq(centre-e.pos)>squared(4.5f+e.radius) ||
               !map.clearSegment(centre,e.pos))continue;
            if(!count)trigger(slot,Reaction::Vortex,s.players[slot].pos,centre,e.id);
            // Never slide a committed attack away from its warning.
            const bool light=e.radius<.9f && e.kind!=EnemyKind::Boss && e.kind!=EnemyKind::Elite &&
                e.kind!=EnemyKind::Brute && e.kind!=EnemyKind::Warden && e.kind!=EnemyKind::Breaker &&
                e.action!=EnemyAction::Windup && e.action!=EnemyAction::Strike;
            if(light)e.pos=map.move(e.pos,limit((centre-e.pos)*.6f,2.6f),e.radius);
            driveHit(slot,i,38.f,Element::Arc,centre,light?.28f:0.f);
            if(++count==6)break;
        }
    }

    void updateDrives() {
        if(!s.grid.taken && s.grid.legacy==Drive::None)return;
        // Rotate first refusal on a shared projectile. Each seat has its
        // own damage, target and deflection limits.
        int winner=-1;
        for(int n=0;n<MaxPlayers;++n) {
            const int slot=(driveTurn+n)%MaxPlayers;
            auto& d=drives[slot];
            if(!s.players[slot].active)continue;
            if(!living(s.players[slot])){resetDriveSeat(slot);continue;}
            if(std::exchange(d.lens,false)) {
                deflect(slot);
                if(d.reflected && winner<0)winner=slot;
            }
            for(int j=0;j<d.shells;++j)mortar(slot,d.salvo[j]);
            d.shells=0;
            if(std::exchange(d.vortex,false))sinkhole(slot,d.centre);
            for(auto& line:d.lines)if(line.ticks)tripWire(slot,line);
        }
        for(int n=0;n<MaxPlayers;++n) {
            const int slot=(driveTurn+n)%MaxPlayers;
            if(drives[slot].bolts)huntBolts(slot);
        }
        if(winner>=0)driveTurn=(winner+1)%MaxPlayers;
    }
