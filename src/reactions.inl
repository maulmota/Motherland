    // All combat rules live on the authority. A trigger can explain a result to
    // clients, but playing or dropping that cue can never change the next tick.
    void trigger(int slot,Reaction reaction,Vec2 from,Vec2 to,std::uint32_t target=0) {
        event(EventKind::Trigger,s.players[slot].element,from,to,float(reaction),slot,target);
    }

    // The first warning remains the original blade lane or melee circle.
    // On tougher runs each elite adds a second spatial problem. Leave at
    // least eight hazard slots free for unrelated, already-committed casts.
    bool empowered(const Enemy& e,int turns) const {
        if(e.kind!=EnemyKind::Elite || e.affix==Affix::None || s.difficulty==Difficulty::Story)return false;
        if(s.hazardCount>MaxHazards-10)return false;
        return s.difficulty>=Difficulty::Cataclysm || clockRank(s)>=4 ||
               (turns%2)==int(s.difficulty==Difficulty::Onslaught || clockRank(s)>=2);
    }
    void extraTell(const Enemy& e,const Player& target,const Brain& ai,const Move& move,Vec2 forward){
        if(!empowered(e,ai.turns))return;
        if(e.affix==Affix::Snare){
            // Two late pins punish a sideways sidestep. Leave an escape
            // along the original aim and never paint both pins atop a wall.
            for(float side:{-1.f,1.f}){
                const Vec2 pos=target.pos+Vec2{-forward.z,forward.x}*(2.25f*side);
                if(map.walkable(pos,.18f) && map.clearSegment(target.pos,pos))
                    field(HazardKind::Slam,Element::Arc,pos,pos,1.18f,move.windup+.38f,9.f,e.id);
            }
        } else if(e.affix==Affix::Static) {
            // Lock once. Bait the delayed strike in one direction and turn.
            const Vec2 lead=map.move(target.pos,limit(target.vel*.5f,3.65f),.12f);
            field(HazardKind::Slam,Element::Arc,lead,lead,1.75f,move.windup+.61f,12.f,e.id);
        }
    }
    void extraImpact(const Enemy& e,const Brain& ai) {
        if(!empowered(e,ai.turns))return;
        if(e.affix==Affix::Siphon)
            field(HazardKind::Pool,Element::Corruption,e.target,e.target,2.6f,3.2f,5.f,e.id);
        if(e.affix==Affix::Rupture)
            field(HazardKind::Shockwave,Element::Fire,e.pos,e.pos,7.2f,1.45f,12.f,e.id);
    }
    void inflict(int slot,Affix a,Vec2 source) {
        if(a==Affix::None)return;
        Player& p=s.players[slot];
        constexpr float duration[]{2.0f,2.5f,3.f,3.5f};
        const unsigned n=unsigned(a)-1;
        if(n>=p.afflictions.size())return;
        if(p.afflictions[n]<=0)trigger(slot,Reaction(unsigned(Reaction::Snare)+n),source,p.pos);
        p.afflictions[n]=duration[n]; // Refresh duration, never stack strength.
    }

    // Resolve death chains iteratively, after each complete weapon trace.
    // Each victim dies once and at most one queue entry is added per death.
    struct Burst { Vec2 pos; int slot; };
    std::array<Burst,MaxEnemies> bursts{};
    int burstCount{};
    void shock(int slot,Vec2 pos,float radius,float amount,Element element,float push) {
        for(int i=0;i<s.enemyCount;++i) {
            const Enemy& e=s.enemies[i];
            if(e.hp>0 && lengthSq(e.pos-pos)<=squared(radius+e.radius) && map.clearSegment(pos,e.pos))
                hit(i,slot,amount,element,pos,.21f,push,false);
        }
    }
    void resolveBursts(){
        for(int i=0;i<burstCount;++i) {
            const auto b=bursts[i];
            trigger(b.slot,Reaction::Detonator,b.pos,b.pos);
            shock(b.slot,b.pos,3.4f,float(boonPower(s.players[b.slot],Boon::Detonator)),Element::Fire,4.f);
            if(linked(s.players[b.slot].boons,Boon::Detonator))
                field(HazardKind::Fire,Element::Fire,b.pos,b.pos,2.65f,2.1f,7.f,0,b.slot);
        }
        burstCount=0;
    }

    void primaryStart(int slot) {
        Player& p=s.players[slot];
        Motor& m=motor[slot];
        m.contacts=0;m.echo=false;
        if(!has(p,Boon::Echo))return;
        const int count=(p.procMask>>1)+1;
        m.echo=count==3;
        p.procMask=std::uint8_t((p.procMask&1u)|(m.echo?0u:unsigned(count)<<1));
        if(m.primed && linked(p.boons,Boon::Echo))m.echo=true;
    }

    // Called only by primary hit traces. Secondary damage, arcs, DoTs and
    // extra pellets from a scatter volley must never increment these meters.
    void primaryContact(int slot,int i,float damage,Vec2 origin,float stun,float shove,bool priority=true) {
        Player& p=s.players[slot];
        Motor& m=motor[slot];
        const Enemy& e=s.enemies[i];
        const bool wasAlive=e.hp>0;
        if(!wasAlive)return;
        const int start=s.eventCount;
        hit(i,slot,damage*weaponScale(slot,i),p.element,origin,stun,shove);
        if(p.diver==Diver::Vesper)masteryBlade(slot,i,start);
        // Award primary kills before any bonus hit can finish the victim.
        if(e.hp<=0 && linked(p.boons,Boon::Teeth)){
            p.castCd=std::max(0.f,p.castCd-.08f);
            p.dashCd=std::max(0.f,p.dashCd-.08f);
        }
        onWeaponContact(slot,i,wasAlive);
        ++m.contacts;
        driveContact(slot,i);
        if(p.diver==Diver::Vesper) {
            if(m.contacts>1)p.trait=std::min(100.f,p.trait+25.f);
            p.tempo=2.25f;
        } else if(p.diver==Diver::Rook) {
            if(m.contacts<=2 && lengthSq(e.pos-p.pos)<=squared(3.4f+e.radius)) {
                grantShield(p,7.f);
            }
        } else if(p.diver==Diver::Sable && priority && !masterySidestep(slot,i)) {
            p.trait=p.focus==e.id ? p.trait+25.f : 25.f;
            p.focus=e.id;p.tempo=2.15f;
            if(p.trait>=100.f) {
                trigger(slot,Reaction::LockOn,p.pos,e.pos,e.id);
                p.trait=0;p.focus=0;p.tempo=0;
                if(e.hp>0)hit(i,slot,104.f,p.element,p.pos,.35f,0,false);
            }
            if(e.hp<=0){p.trait=0;p.focus=0;p.tempo=0;}
        }
        if(m.echo) {
            if(m.contacts==1)trigger(slot,Reaction::Echo,p.pos,e.pos,e.id);
            if(e.hp>0)hit(i,slot,damage*boonFraction(p,Boon::Echo),p.element,p.pos,0,0,false);
        }
    }
    void cadence(int slot) {
        Player& p=s.players[slot];
        if(p.trait<100 || !motor[slot].contacts)return;
        p.trait=p.tempo=0;
        trigger(slot,Reaction::Cadence,p.pos,p.pos);
        shock(slot,p.pos,4.8f,74.f,p.element,7.f);
    }

    void powerRelease(int slot) {
        Player& p=s.players[slot];
        if(p.risk==3)p.hp=std::max(std::min(p.hp,1.f),p.hp-8.f);
        if(has(p,Boon::FluxShield)){
            grantShield(p,float(boonPower(p,Boon::FluxShield)));
            trigger(slot,Reaction::FluxShield,p.pos,p.pos);
        }
        drivePower(slot);
        const float range=float(boonPower(p,Boon::GravityWell));
        if(range<=0)return;
        const Vec2 centre=map.move(p.pos,dir(p.yaw)*2.f,.2f);
        trigger(slot,Reaction::GravityWell,p.pos,centre);
        for(int i=0;i<s.enemyCount;++i) {
            Enemy& e=s.enemies[i];
            if(e.hp<=0 || e.radius>=.9f || e.kind==EnemyKind::Elite || e.kind==EnemyKind::Boss ||
               e.kind==EnemyKind::Warden || e.kind==EnemyKind::Brute ||
               e.action==EnemyAction::Windup || e.action==EnemyAction::Strike)continue;
            const Vec2 delta=centre-e.pos;
            if(lengthSq(delta)<=squared(range) && map.clearSegment(centre,e.pos)) {
                e.pos=map.move(e.pos,limit(delta*.65f,3.6f),e.radius);
                if(linked(p.boons,Boon::GravityWell)){
                    e.corrupted=std::max(e.corrupted,2.f);
                    event(EventKind::Corrupt,Element::Corruption,centre,e.pos,2.f,slot,e.id);
                }
            }
        }
    }
    void armMine(int slot){
        const Vec2 pos=s.players[slot].pos;
        if(s.hazardCount>=MaxHazards)return;
        field(HazardKind::Slam,Element::Arc,pos,pos,2.8f,.65f,float(boonPower(s.players[slot],Boon::Slipmine)),0,slot);
        trigger(slot,Reaction::Slipmine,pos,pos);
    }
    void dashStart(int slot) {
        Player& p=s.players[slot];
        driveDash(slot);
        const float reclaimed=purgeAfflictions(p);
        if(reclaimed>0){
            heal(p,linked(p.boons,Boon::Purge)?reclaimed:0.f,reclaimed);
            trigger(slot,Reaction::Purge,p.pos,p.pos);
        }
        if(has(p,Boon::Slipmine))armMine(slot);
        if(p.risk==4 && s.hazardCount<MaxHazards) {
            field(HazardKind::Slam,Element::Fire,p.pos,p.pos,2.35f,.92f,16.f,0);
            payload[s.hazardCount-1].personal=slot;
            trigger(slot,Reaction::Backfire,p.pos,p.pos);
        }
    }
    void onPerfect(int slot){
        Player& p=s.players[slot];
        drivePerfect(slot);
        primeRivet(slot);
        if(!has(p,Boon::Feedback))return;
        p.castCd*=.5f;
        if(linked(p.boons,Boon::Feedback))p.dashCd*=.5f;
        p.ultimate=std::min(100.f,p.ultimate+float(boonPower(p,Boon::Feedback)));
        trigger(slot,Reaction::Feedback,p.pos,p.pos);
    }
    float absorb(int slot,float damage) {
        Player& p=s.players[slot];
        if(p.shield<=0)return damage;
        const float absorbed=std::min(p.shield,damage);
        p.shield-=absorbed;
        if(p.shield<=0 && linked(p.boons,Boon::FluxShield))p.castCd*=.5f;
        if(p.diver==Diver::Rook) {
            p.trait=std::min(100.f,p.shield*(100.f/32.f));
            if(p.shield<=0 && p.tempo<=0) {
                p.tempo=1.6f;
                trigger(slot,Reaction::Bastion,p.pos,p.pos);
                shock(slot,p.pos,4.5f,54.f,p.element,9.f);
            }
        }
        return damage-absorbed;
    }

    bool preventDeath(int slot) {
        Player& p=s.players[slot];
        if(!has(p,Boon::Lifeline) || (p.procMask&1u))return false;
        p.procMask|=1u;
        p.hp=p.maxHp*boonFraction(p,Boon::Lifeline);
        p.invuln=1.6f;
        p.afflictions={};
        trigger(slot,Reaction::Lifeline,p.pos,p.pos);
        if(linked(p.boons,Boon::Lifeline))shock(slot,p.pos,4.4f,72.f,Element::Arc,9.f);
        return true;
    }
