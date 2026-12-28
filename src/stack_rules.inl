    // Rank effects are host-only. Echoes, mines and shrapnel all go
    // through hit(), never primaryContact(), so they cannot feed themselves.
    void primeRivet(int slot) {
        auto& p=s.players[slot];
        if(!has(p,Boon::Slipguard))return;
        grantShield(p,float(boonPower(p,Boon::Slipguard)));
        if(linked(p.boons,Boon::Slipguard))motor[slot].ranks.primed=true;
        event(EventKind::Blast,Element::Arc,p.pos,p.pos,1.15f,slot);
    }

    float weaponScale(int slot,int i) const {
        const auto& p=s.players[slot];
        if(!has(p,Boon::Isolation))return 1.f;
        const Vec2 target=s.enemies[i].pos;
        for(int j=0;j<s.enemyCount;++j) {
            const auto& other=s.enemies[j];
            if(j!=i && other.hp>0 && lengthSq(other.pos-target)<=16.f &&
               map.clearSegment(target,other.pos))return 1.f;
        }
        return 1.f+boonFraction(p,Boon::Isolation);
    }

    void onWeaponContact(int slot,int i,bool wasAlive) {
        if(!wasAlive)return;
        itemContact(slot,i);
        auto& r=motor[slot].ranks;
        const auto& p=s.players[slot];
        const auto& target=s.enemies[i];
        // Only a kill from the original swing or shot sprays fragments.
        const bool killed=target.hp<=0;
        if(has(p,Boon::Rivet)) {
            if(r.target!=target.id){r.target=target.id;r.contacts=0;}
            if(++r.contacts==4 || r.primed) {
                r.contacts=0;
                r.primed=false;
                if(!killed) {
                    const float damage=float(boonPower(p,Boon::Rivet));
                    event(EventKind::Hit,Element::Arc,p.pos,target.pos,damage,slot,target.id);
                    hit(i,slot,damage,Element::Arc,p.pos,0,0,false);
                }
            }
        }
        if(!killed || !has(p,Boon::Shrapnel))return;
        const Vec2 source=target.pos;
        int previous=-1;
        const int shards=linked(p.boons,Boon::Shrapnel)?2:1;
        for(int shard=0;shard<shards;++shard) {
            int pick=-1;
            float best=16.f;
            for(int j=0;j<s.enemyCount;++j) {
                const auto& e=s.enemies[j];
                if(j==previous || e.hp<=0)continue;
                const float d=lengthSq(e.pos-source);
                if(d>best || !map.clearSegment(source,e.pos))continue;
                pick=j;best=d;
            }
            if(pick<0)break;
            previous=pick;
            const auto& e=s.enemies[pick];
            const float damage=float(boonPower(p,Boon::Shrapnel))*(shard?.5f:1.f);
            event(EventKind::Chain,Element::Fire,source,e.pos,damage,slot,e.id);
            hit(pick,slot,damage,Element::Fire,source,0,0,false);
        }
    }

    void backlash(int slot) {
        const auto& p=s.players[slot];
        auto& r=motor[slot].ranks;
        if(r.backlash || !has(p,Boon::Backlash))return;
        r.backlash=120;
        event(EventKind::Blast,Element::Fire,p.pos,p.pos,3.5f,slot);
        shock(slot,p.pos,3.5f,float(boonPower(p,Boon::Backlash)),Element::Fire,3.f);
    }

    void chargeCell(int slot) {
        auto& p=s.players[slot];
        auto& r=motor[slot].ranks;
        if(r.capacitor || !has(p,Boon::Capacitor))return;
        r.capacitor=120;
        p.ultimate=std::min(100.f,p.ultimate+float(boonPower(p,Boon::Capacitor)));
        if(linked(p.boons,Boon::Capacitor))r.backlash=0;
    }

    void placeGuardians() {
        // A temporarily blocked entrance cannot turn into a free victory.
        // Retry missing bodies alone, always relative to the room centre.
        const Vec2 center=map.rooms[s.room].center;
        const Vec2 approach=map.rooms[s.room-1].center-center;
        const float base=yaw(approach)+pi;
        const float radius=battlefield().radius*.47f;
        const int count=waveMultiplier(s.difficulty);
        while(director.guardsDue>0) {
            const int n=count-director.guardsDue;
            const float angle=base+float(n)*(2.f*pi/float(count));
            const Vec2 target=count==1?center:center+dir(angle)*radius;
            if(!placeEnemy(EnemyKind::Boss,target,0.f,.38f+.88f*float(n),false,false))break;
            --director.guardsDue;
        }
        director.guardRetry=24;
    }
