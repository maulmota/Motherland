    // Per-seat combat timers stay on the host. Durable copies travel in
    // Player, so a lost cue or an immediate boss clear cannot lose a prize.
    struct ItemTimers {
        int reverb{}, fork{}, saw{}, cannon{}, reflect{}, spectrum{};
        Element last{Element::Arc};
        bool striking{}, switched{};
    };
    std::array<ItemTimers,MaxPlayers> hardware{};
    unsigned dryKills{};
    bool resolvingItem{};

    // New arrivals and replacement bots start below the established crew.
    // A stable prefix per slot prevents fishing for relics by rejoining.
    // Resumes restore the real bag unchanged before reaching this function.
    void catchUpItems(int slot) {
        auto& bag=s.players[slot].items;
        const unsigned count=std::min(80u,3u*unsigned(s.arsenal)/5u);
        const auto seed=salvageHash(s.runSeed^(unsigned(slot+1)*0xd10d8f73u));
        for(unsigned n=0;n<count;++n){
            bag.last=rollItem(seed^(n*0x9e3779b9u),false);
            ++bag.copies[unsigned(bag.last)];
        }
        if(count)bag.received=s.runTicks;
    }

    void salvageGrant(Player& p,int slot,const Enemy& e,unsigned roll,bool guardian) {
        const auto seed=salvageHash(s.runSeed^salvageHash(s.seed+0x9e3779b9u*s.depth)^
                            (e.id*0x7feb352du)^((unsigned(slot)+1u)*0x846ca68bu)^(roll*0x51ed270bu));
        auto item=focusedItem(seed,guardian,p.items.focus);
        // Extremely long runs roll forward to another stack instead of wrapping.
        auto& bag=p.items;
        for(int n=0; n<itemCount && bag.copies[unsigned(item)]==65535u; ++n)
            item=ItemId((unsigned(item)+1u)%itemCount);
        auto& copies=bag.copies[unsigned(item)];
        if(copies==65535u)return;
        ++copies;
        bag.received=s.runTicks;
        bag.last=item;
        s.arsenal=std::uint8_t(std::max(int(s.arsenal),std::min(255,itemTotal(p))));
        if(p.active && &p==&s.players[slot])
            event(EventKind::Salvage,p.element,e.pos,p.pos,float(item),slot,e.id);
    }
    void salvageDrop(const Enemy& e) {
        const bool guardian=e.kind==EnemyKind::Boss;
        if(!guardian) {
            // Pity is party-wide and carries across districts. Elites have
            // four chances. Simultaneous kills roll independently of order.
            const unsigned odds=lootInterval(s.difficulty);
            const auto key=salvageHash(s.seed^0x51eb851fu^salvageHash(e.id));
            if(++dryKills<2u*odds && key%odds>=(e.kind==EnemyKind::Elite ? 4u:1u))return;
            dryKills=0;
        }
        const unsigned drops=guardian?unsigned(bossLoot(s.difficulty,s.runTicks)):1u;
        for(int i=0;i<MaxPlayers;++i) {
            // A downed diver or a reserved connection receives boss loot.
            // A bot that fills an empty seat cannot loot for an absent human.
            auto& held=reservations[i];
            auto& p=s.players[i].active?s.players[i]:held.fighter;
            if(!p.active || (!s.players[i].active && (!guardian || !held.dropped)))continue;
            for(unsigned n=0;n<drops;++n)salvageGrant(p,i,e,n,guardian);
        }
    }

    float itemAttack(const Player& p,const Enemy& e) const {
        const float gap=lengthSq(p.pos-e.pos);
        float bonus=.09f*itemPower(p,ItemId::Foil);
        if(gap<=3.5f*3.5f)bonus+=.18f*itemPower(p,ItemId::Spikes);
        if(gap>=5.f*5.f)bonus+=.18f*itemPower(p,ItemId::Lens);
        if(e.hp>=.90f*e.maxHp)bonus+=.32f*itemPower(p,ItemId::Primer);
        if(e.kind==EnemyKind::Elite || e.kind==EnemyKind::Boss)bonus+=.14f*itemPower(p,ItemId::Warrant);
        if(p.hp*2.f<p.maxHp)bonus+=.40f*itemPower(p,ItemId::Marrow);
        return 1.f+bonus;
    }
    // All secondary damage uses the normal kill, balance and authority
    // path. It cannot roll another item attack or generate an echo loop.
    void itemHit(int slot,int i,Vec2 from,float damage) {
        auto& e=s.enemies[i];
        if(e.hp<=0 || resolvingItem)return;
        resolvingItem=true;
        const auto element=s.players[slot].element;
        event(EventKind::Hit,element,from,e.pos,damage,slot,e.id);
        hit(i,slot,damage,element,from,.14f,0.f,false);
        resolvingItem=false;
    }
    void itemRing(int slot,Vec2 center,float radius,float damage,int limit) {
        event(EventKind::Blast,s.players[slot].element,center,center,radius,slot);
        for(int i=0;i<s.enemyCount && limit>0;++i) {
            const auto& e=s.enemies[i];
            if(e.hp<=0 || lengthSq(e.pos-center)>squared(radius+e.radius) || !map.clearSegment(center,e.pos))continue;
            itemHit(slot,i,center,damage);
            --limit;
        }
    }
    int itemTarget(Vec2 from,float range,int except=-1) const {
        int found=-1;
        float best=range*range;
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(i==except || e.hp<=0)continue;
            const float d=lengthSq(e.pos-from);
            if(d<best && map.clearSegment(from,e.pos)){found=i;best=d;}
        }
        return found;
    }
    void itemKill(int slot,const Enemy& victim) {
        auto& p=s.players[slot];
        p.castCd=std::max(0.f,p.castCd-.18f*itemPower(p,ItemId::Fuse));
        if(p.kills%3==0 && itemStacks(p,ItemId::Cell))heal(p,0,6.f*itemPower(p,ItemId::Cell));
        if(p.kills%4==0)combatCharge(slot,3.f*itemPower(p,ItemId::Flywheel));
        if(!resolvingItem && p.kills%6==0 && itemStacks(p,ItemId::Mine))
            itemRing(slot,victim.pos,3.25f,39.f*itemPower(p,ItemId::Mine),10);
    }
    void itemContact(int slot,int i) {
        auto& m=hardware[slot];
        auto& p=s.players[slot];
        const auto& e=s.enemies[i];
        if(m.striking && p.element!=m.last)m.switched=true;
        m.striking=true;m.last=p.element;
        if(m.switched && !m.spectrum && itemStacks(p,ItemId::Spectrum)) {
            m.spectrum=50;m.switched=false;
            itemRing(slot,e.pos,3.9f,58.f*itemPower(p,ItemId::Spectrum),10);
        }
        if(itemStacks(p,ItemId::Reverb) && ++m.reverb>=5) {
            m.reverb=0;
            itemHit(slot,i,p.pos,33.f*itemPower(p,ItemId::Reverb));
        }
        if(!m.fork && itemStacks(p,ItemId::Fork)) {
            const int other=itemTarget(e.pos,5.6f,i);
            if(other<0)return;
            m.fork=29;
            const auto& target=s.enemies[other];
            const float damage=31.f*itemPower(p,ItemId::Fork);
            event(EventKind::Chain,p.element,e.pos,target.pos,damage,slot,target.id);
            itemHit(slot,other,e.pos,damage);
        }
    }
    void itemDash(int slot) {
        auto& p=s.players[slot];
        if(itemStacks(p,ItemId::Mantle))grantShield(p,4.f*itemPower(p,ItemId::Mantle));
        if(!itemStacks(p,ItemId::Afterimage))return;
        Vec2 end=p.pos;
        for(int j=1;j<=24;++j) {
            const auto next=p.pos+motor[slot].dashDir*(.4f*float(j));
            if(!map.clearSegment(end,next,.08f))break;
            end=next;
        }
        event(EventKind::Chain,p.element,p.pos,end,35.f*itemPower(p,ItemId::Afterimage),slot);
        for(int i=0;i<s.enemyCount;++i){
            const auto& e=s.enemies[i];
            if(e.hp>0 && segmentDistanceSq(e.pos,p.pos,end)<=squared(e.radius+.4f) && map.clearSegment(p.pos,e.pos))
                itemHit(slot,i,p.pos,35.f*itemPower(p,ItemId::Afterimage));
        }
    }
    void itemPowerCast(int slot) {
        auto& p=s.players[slot];
        rewindDash(p);
        if(!itemStacks(p,ItemId::Bell))return;
        const auto point=map.move(p.pos,dir(p.yaw)*(diverRanged(p.diver)?4.f:2.f),.25f);
        const float r=4.6f+itemPower(p,ItemId::Bell)*.85f;
        trigger(slot,Reaction::GravityWell,p.pos,point);
        for(int i=0;i<s.enemyCount;++i){
            auto& e=s.enemies[i];
            const auto delta=point-e.pos;
            if(e.hp>0 && canDisplace(e) && lengthSq(delta)<r*r && map.clearSegment(e.pos,point,e.radius))
                e.pos=map.move(e.pos,limit(delta*.70f,4.f),e.radius);
        }
    }
    void itemUltimate(int slot) {
        auto& p=s.players[slot];
        if(!itemStacks(p,ItemId::Silence))return;
        for(int i=0;i<s.hazardCount;++i) {
            auto& h=s.hazards[i];
            if(h.hostile && h.kind==HazardKind::Bolt)h.phase=1;
        }
        grantShield(p,18.f*itemPower(p,ItemId::Silence));
        trigger(slot,Reaction::FluxShield,p.pos,p.pos);
    }
    bool spendHusk(int slot) {
        auto& p=s.players[slot];
        if(!itemStacks(p,ItemId::Husk) || p.items.spent)return false;
        p.items.spent=true;
        p.hp=p.maxHp*(float(huskPercent(p))*.01f);
        p.invuln=1.45f;
        p.afflictions={};
        event(EventKind::Revive,p.element,p.pos,p.pos,p.hp,slot);
        return true;
    }
    void itemRetaliation(int slot) {
        auto& m=hardware[slot];
        const auto& p=s.players[slot];
        if(m.reflect || !itemStacks(p,ItemId::Counter))return;
        m.reflect=75;
        itemRing(slot,p.pos,4.f,35.f*itemPower(p,ItemId::Counter),9);
    }
    void itemStep(int slot) {
        auto& m=hardware[slot];
        const auto& p=s.players[slot];
        if(!p.active || !validItem(p.items.last))return;
        auto dec=[](int& n){if(n>0)--n;};
        dec(m.fork);dec(m.saw);dec(m.cannon);dec(m.reflect);dec(m.spectrum);
        if(!living(p) || !s.remaining)return;
        if(!m.saw && itemStacks(p,ItemId::Saw)) {
            m.saw=9;
            if(itemTarget(p.pos,3.3f)>=0) {
                m.saw=65;
                itemRing(slot,p.pos,3.3f,23.f*itemPower(p,ItemId::Saw),8);
            }
        }
        if(!m.cannon && itemStacks(p,ItemId::Kestrel)) {
            m.cannon=10;
            const int target=itemTarget(p.pos,11.f);
            if(target>=0) {
                const auto& e=s.enemies[target];
                m.cannon=43;
                event(EventKind::Chain,p.element,p.pos,e.pos,44.f*itemPower(p,ItemId::Kestrel),slot,e.id);
                itemHit(slot,target,p.pos,44.f*itemPower(p,ItemId::Kestrel));
            }
        }
    }
