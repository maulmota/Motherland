    // A side job borrows the room and its normal wave budget. Its own
    // seed never advances the encounter, loot or player offer streams.
    std::uint32_t streetPartner{}, streetResolvedAt{};

    bool hunterSeen{};

    StreetKind plannedStreet() const {
        if(s.grid.raid || s.siege || s.wave!=1 || s.room<1)return StreetKind::None;
        // A hunter that escaped earlier in THIS district cannot immediately
        // reappear. The Cut hosts only rematches carried across a crossing.
        if(s.room==3)return s.grudge && !hunterSeen?StreetKind::Hunter:StreetKind::None;
        if(s.room>2)return StreetKind::None;
        Dice plan{s.seed^(s.depth*0xc8e7fd3du)^0x3b1f25c9u};
        if(s.room!=1+plan.pick(2))return StreetKind::None;
        const auto kind=StreetKind(1+plan.pick(6));
        return s.grudge && kind==StreetKind::Hunter?StreetKind(1+plan.pick(5)):kind;
    }

    Entry streetEntry(int index,Entry scheduled) const {
        if(!index && !director.group && vaultRaid())return {EnemyKind::Elite};
        // Keep the leader, returning security pair and radio operator.
        // The replacements go through the director's usual safe placement.
        if(director.group || (index!=3 && index!=4))return scheduled;
        const auto kind=plannedStreet();
        if(kind==StreetKind::Invasion)return {EnemyKind::Gunner};
        if(index==3 && kind==StreetKind::Convoy)return {EnemyKind::Breaker};
        if(index==3 && kind==StreetKind::Hunter)return {EnemyKind::Elite};
        return scheduled;
    }

    int streetWindow(StreetKind kind) const {
        switch(kind){
        case StreetKind::Convoy:return 8*60;
        case StreetKind::Storm:return 3*streetGustTicks;
        case StreetKind::Invasion:return 10*60;
        case StreetKind::Vault:case StreetKind::Bloom:return 9*60;
        case StreetKind::Hunter:return (5+int(s.grudge))*60;
        default:return 0;
        }
    }

    bool streetLive() const {
        return s.street.phase==StreetPhase::Warning || s.street.phase==StreetPhase::Active;
    }

    void finishStreet(bool won,int slot) {
        auto& job=s.street;
        if(!streetLive())return;
        job.phase=won?StreetPhase::Won:StreetPhase::Lost;
        job.ticks=120;
        streetResolvedAt=s.tick;
        if(won){
            if(job.kind==StreetKind::Hunter)s.grudge=0;
            if(job.kind==StreetKind::Vault)s.vaultRoad=std::uint8_t(s.room+1);
            job.progress=job.goal;
            awardStreet();
        }
        // A wipe can leave only downed seats to announce a loss.
        if(slot<0)for(int i=0;i<MaxPlayers;++i)if(s.players[i].active){slot=i;break;}
        if(slot>=0)trigger(slot,won?Reaction::StreetWon:Reaction::StreetLost,job.pos,job.to,job.target);
    }

    void closeStreet(bool wiped=false) {
        if(wiped){
            s.grudge=s.vaultRoad=0;
            vaultGuard={};
        }
        if(streetLive())finishStreet(false,firstLiving());
    }

    Vec2 streetPoint(int index) const {
        // Three separated shelters on the open apron. The vault and the
        // two spores use the same seeded landmarks and never need a path job.
        Dice points{s.seed^0x59ccd137u};
        const float turn=points.range(-pi,pi)+float(index)*(2*pi/3);
        const auto& room=map.rooms[s.room];
        return room.center+dir(turn)*std::min(4.15f,room.radius*.42f);
    }

    void beginStreet() {
        // Walking past the marked terminal spends this opportunity only.
        if(!s.grid.raid && s.vaultRoad==s.room)s.vaultRoad=0;
        const auto kind=plannedStreet();
        const int slot=firstLiving();
        if(kind==StreetKind::None || slot<0 || s.street.phase!=StreetPhase::Quiet)return;
        // No objective on a hand-built map that refused the marked entry.
        const bool pair=kind==StreetKind::Invasion;
        const bool mark=pair || kind==StreetKind::Hunter || kind==StreetKind::Convoy;
        if(mark && s.enemyCount<(pair?5:4))return;
        auto& job=s.street;
        job={};
        job.kind=kind;
        job.phase=StreetPhase::Warning;
        job.ticks=60;
        streetPartner=0;
        if(mark){
            Enemy& e=s.enemies[3];
            job.target=e.id;
            job.pos=e.pos;
            job.goal=100;
            if(pair){
                auto& other=s.enemies[4];
                streetPartner=other.id;
                job.to=other.pos;
                job.goal=2;
                for(Enemy* gun:{&e,&other})gun->hp=gun->maxHp*=1.35f;
            }else if(kind==StreetKind::Hunter){
                hunterSeen=true;
                e.hp=e.maxHp*=1.35f+.55f*float(s.grudge);
                job.to=s.players[targetFor(e)].pos;
            }else{
                e.hp=e.maxHp*=1.25f;
                const auto& room=map.rooms[s.room];
                Vec2 axis=normalized(room.center-e.pos);
                if(lengthSq(axis)<.5f)axis={1,0};
                job.to=room.center+axis*std::min(6.5f,room.radius*.65f);
                if(!map.clearSegment(e.pos,job.to,e.radius))job.to=room.center;
                e.target=job.to;
                e.yaw=yaw(axis);
            }
        }else{
            job.pos=streetPoint(0);
            job.to=kind==StreetKind::Vault?job.pos:streetPoint(1);
            job.goal=kind==StreetKind::Vault?120:kind==StreetKind::Storm?3:2;
        }
        trigger(slot,Reaction::StreetStart,job.pos,job.to,job.target);
    }

    bool chaseStreet(int index) {
        const auto& job=s.street;
        Enemy& e=s.enemies[index];
        if(!streetLive() || job.kind!=StreetKind::Convoy || e.id!=job.target)return false;
        if(job.phase==StreetPhase::Active){
            // The heavy keeps the machine on the lane. Its normal chase
            // and attack decisions resume if the cargo gets through.
            const auto delta=job.to-e.pos;
            if(lengthSq(delta)>.0001f)e.yaw=yaw(delta);
            e.pos=map.move(e.pos,limit(delta/float(job.ticks),4.5f*TickDt),e.radius);
        }
        return true;
    }

    void dashStreet(int slot,Vec2 from,Vec2 to) {
        auto& job=s.street;
        if(!streetLive() || job.kind!=StreetKind::Bloom || lengthSq(to-from)<1.e-7f)return;
        const auto crossed=[&](Vec2 at){
            return segmentDistanceSq(at,from,to)<=squared(streetSporeRadius) && map.clearSegment(to,at);
        };
        const bool first=crossed(job.pos);
        if(!first && !crossed(job.to))return;
        if(++job.progress==job.goal){
            finishStreet(true,slot);
        }else{
            // Either order. Discard the touched spore immediately so a
            // second seat or the next segment cannot claim the same one.
            if(first)job.pos=job.to;
            else job.to=job.pos;
            auto& cd=s.players[slot].dashCd;
            cd=std::min(cd,.50f);
        }
    }

    int inStreetCircle(float radius) const {
        for(int i=0;i<MaxPlayers;++i){
            const Player& p=s.players[i];
            if(living(p) && lengthSq(p.pos-s.street.pos)<=squared(radius) &&
               map.clearSegment(p.pos,s.street.pos))return i;
        }
        return -1;
    }

    void shelterGust() {
        auto& job=s.street;
        const int seat=inStreetCircle(streetShelterRadius);
        if(seat<0){closeStreet();return;}
        // The baffle sheds light pursuers when a diver catches the gust.
        // Never displace a committed attack or an armoured heavy.
        for(int i=0;i<s.enemyCount;++i){
            const auto& e=s.enemies[i];
            const Vec2 away=e.pos-job.pos;
            if(e.hp>0 && e.radius<1.f && e.action==EnemyAction::Chase &&
               lengthSq(away)<squared(streetShelterRadius+1.f))
                brain[i].shove=normalized(away)*16.f;
        }
        if(++job.progress==job.goal)finishStreet(true,seat);
        else{
            job.pos=job.to;
            if(job.progress==1)job.to=streetPoint(2);
        }
    }

    const Enemy* streetEnemy(std::uint32_t id) const {
        for(int i=0;i<s.enemyCount;++i)if(s.enemies[i].id==id)return &s.enemies[i];
        return nullptr;
    }

    bool vaultRaid() const {
        return s.grid.raid && !s.siege && s.vaultRoad && s.vaultRoad==s.room;
    }

    // The first successful admission owns the lock. Retain its ID and
    // actual death across compaction, reinforcement gaps and reconnects.
    struct VaultGuard {
        std::uint32_t id{};
        int seals{}, wait{};
        bool down{};
    } vaultGuard;

    void armVault(int index,Enemy& e) {
        if(index || director.group || !vaultRaid() || e.kind!=EnemyKind::Elite)return;
        e.affix=Affix::Static;
        e.hp=e.maxHp*=1.45f;
        // Preview the first pair just before the deck machine's first
        // search. Once either owns the pad the other waits its turn.
        vaultGuard={e.id,0,4};
    }

    void updateVault() {
        auto& guard=vaultGuard;
        if(!guard.id || guard.down)return;
        const auto* keeper=streetEnemy(guard.id);
        if(!keeper)return;
        if(keeper->hp<=0){guard.down=true;return;}
        if(guard.wait){--guard.wait;return;}
        if(guard.seals>=2 || (guard.seals && keeper->hp>keeper->maxHp*.6f) ||
           s.hazardCount>MaxHazards-10)return;
        // Paired rails leave a safe central lane. The second lock turns
        // ninety degrees. Give the pad machine and any rescue priority.
        for(int i=0;i<s.hazardCount;++i){
            const auto& h=s.hazards[i];
            if(h.hostile && h.phase<1 && h.kind!=HazardKind::Bolt)return;
        }
        const auto& pad=battlefield();
        Vec2 axis=normalized(map.rooms[s.room].center-pad.center);
        if(lengthSq(axis)<.5f)axis={1,0};
        if(guard.seals)axis={-axis.z,axis.x};
        const Vec2 side=Vec2{-axis.z,axis.x}*1.8f;
        const Vec2 span=axis*std::min(4.25f,pad.radius-.9f);
        MachinePlan rails{};
        rails.radius=.5f;
        for(const auto shift:{side,-side}){
            const auto a=pad.center+shift-span,b=pad.center+shift+span;
            if(!map.clearSegment(a,b,.1f))return;
            rails.add(a,b);
        }
        for(const auto& p:s.players)
            if((p.active && p.action==Action::Down) || !machineExit(rails,p))return;
        const float tell=s.difficulty==Difficulty::Story?1.60f:1.20f;
        for(int i=0;i<rails.count;++i)
            field(HazardKind::Beam,Element::Arc,rails.start[i],rails.end[i],rails.radius,tell,11.f,keeper->id);
        ++guard.seals;
        guard.wait=90;
    }

    void finishVault() {
        if(!vaultRaid())return;
        if(vaultGuard.down && !director.forfeit && (s.grid.taken&(1u<<(s.room-1))))
            for(auto& p:s.players)if(p.active)p.scrap=std::uint8_t(std::min(99,p.scrap+2));
        vaultGuard={};
        s.vaultRoad=0;
    }

    void hunterTrap(const Enemy& hunter,const Player& prey) {
        // Every escape shortens the interval by a quarter second. Keep
        // the full dodge tell, including on the final rank's fourth shot.
        const int elapsed=streetWindow(StreetKind::Hunter)-s.street.ticks;
        const int gap=135-15*int(s.grudge);
        if(elapsed<60 || (elapsed-60)%gap || s.street.ticks<90 ||
           s.hazardCount>MaxHazards-10 || dist(hunter.pos,prey.pos)>13.5f ||
           !map.clearSegment(hunter.pos,prey.pos))return;
        const float damage=9.f+1.5f*float(s.grudge);
        const Vec2 landing=map.move(prey.pos,limit(prey.vel*.45f,2.5f),.12f);
        field(HazardKind::Slam,Element::Fire,landing,landing,1.65f,1.05f,damage,hunter.id);
        // Below half health the hunter also traps a retreat along the
        // sightline. Both attacks use its owner ID and die with the hunter.
        if(hunter.hp<=hunter.maxHp*.5f && s.difficulty!=Difficulty::Story){
            const Vec2 back=landing+normalized(landing-hunter.pos)*3.f;
            if(dist(back,landing)>2.9f && map.clearSegment(landing,back,.12f))
                field(HazardKind::Slam,Element::Fire,back,back,1.45f,1.45f,damage,hunter.id);
        }
    }

    void escapeHunter() {
        for(int i=0;i<s.enemyCount;++i){
            auto& e=s.enemies[i];
            if(e.id!=s.street.target || e.hp<=0)continue;
            // Evacuate before the normal compaction pass. No death, drop,
            // reaction chain or kill credit. The last rematch ends pursuit.
            cancelTelegraph(e.id);
            compactHazards();
            e.hp=0;
            e.phase=1;
            e.action=EnemyAction::Dead;
            --s.remaining;
            s.grudge=s.grudge<3?std::uint8_t(s.grudge+1):0;
            break;
        }
    }

    void updateStreetMark(int slot) {
        auto& job=s.street;
        const Enemy* mark=streetEnemy(job.target);
        if(!mark){closeStreet();return;}
        job.pos=mark->pos;
        if(job.kind==StreetKind::Invasion){
            if(streetPartner){
                const Enemy* other=streetEnemy(streetPartner);
                if(!other){closeStreet();return;}
                if(mark->hp>0 && other->hp>0){job.to=other->pos;return;}
                if(mark->hp<=0)mark=other;
                streetPartner=0;
                job.target=mark->id;
                job.progress=1;
                // The survivor signals for extraction. The second kill
                // must fit both the original and the new, shorter window.
                constexpr int extraction=150+1; // this hit tick plus 2.5 seconds
                job.ticks=std::uint16_t(job.phase==StreetPhase::Warning?extraction:std::min<int>(job.ticks,extraction));
                job.phase=StreetPhase::Active;
            }
            job.pos=job.to=mark->pos;
        }else{
            job.progress=std::uint16_t(std::clamp(100.f*(1.f-mark->hp/mark->maxHp),0.f,99.f));
            if(job.kind==StreetKind::Hunter && mark->hp>0){
                const auto& prey=s.players[targetFor(*mark)];
                job.to=prey.pos;
                if(job.phase==StreetPhase::Active)hunterTrap(*mark,prey);
            }
        }
        if(mark->hp>0)return;
        if(job.kind==StreetKind::Convoy){
            // The drive crew abandon a cargo crate. A close-range kill
            // collects it immediately. Distant shooters must race over.
            job.target=0;
            job.to=job.pos;
            job.phase=StreetPhase::Active;
            job.ticks=180+1; // this hit tick plus three seconds
        }else finishStreet(true,slot);
    }

    void updateStreet() {
        if(vaultRaid()){updateVault();return;}
        auto& job=s.street;
        if(job.phase==StreetPhase::Quiet)return;
        if(!streetLive()){
            // A dash can settle Bloom earlier in this same simulation step.
            if(streetResolvedAt!=s.tick && !--job.ticks)job={};
            return;
        }
        const int lead=firstLiving();
        if(lead<0)return; // defeat() retires the job
        // Inspect bodies after every source of damage but before compaction.
        // A warning-window snipe or a kill on the last tick still counts.
        if(job.target)updateStreetMark(lead);
        if(!streetLive())return;
        if(job.phase==StreetPhase::Warning){
            if(!--job.ticks){
                job.phase=StreetPhase::Active;
                job.ticks=std::uint16_t(streetWindow(job.kind));
            }
            return;
        }
        if(job.kind==StreetKind::Convoy && !job.target){
            const int seat=inStreetCircle(streetVaultRadius);
            if(seat>=0)finishStreet(true,seat);
        }
        if(job.kind==StreetKind::Storm && job.ticks%streetGustTicks==1)shelterGust();
        if(job.kind==StreetKind::Vault){
            const int seat=inStreetCircle(streetVaultRadius);
            if(seat>=0){
                if(++job.progress==job.goal)finishStreet(true,seat);
            }else if(job.progress && job.ticks%3==0)--job.progress;
        }
        if(streetLive() && !--job.ticks){
            if(job.kind==StreetKind::Hunter)escapeHunter();
            closeStreet();
        }
    }
