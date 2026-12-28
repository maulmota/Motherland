    // Mote uses the three input positions for Frost, Gravity and Prism.
    // A cue describes the resolved geometry. Neither damage nor a delayed
    // state change ever depends on a client receiving it.
    enum class SpellCue { Bolt, Finisher, Split, Shatter, Pulse, Nova, Freeze };
    void moteCue(int slot,SpellCue cue,Vec2 from,Vec2 to,std::uint32_t id=0) {
        event(EventKind::Spell,s.players[slot].element,from,to,float(cue),slot,id);
    }

    // The two timers belong to this body and move with its brain on array
    // compaction. Scale ordinary pursuit only. Never retime a telegraph,
    // move a landing point or shorten a boss's scripted displacement.
    void moteChillStep(int i,Vec2 before) {
        auto& ai=brain[i];
        if(ai.chill<=0)return;
        ai.chill=countdown(ai.chill);
        ai.frozen=countdown(ai.frozen);
        auto& e=s.enemies[i];
        if(e.action!=EnemyAction::Chase || e.kind==EnemyKind::Boss ||
           lengthSq(e.pos-before)>squared(.35f) || lengthSq(ai.shove)>.01f)return;
        const float scale=e.kind==EnemyKind::Elite?.78f:.54f;
        const Vec2 next=before+(e.pos-before)*scale;
        if(!map.walkable(next,e.radius))return;
        const float cut=dist(e.pos,next);
        e.pos=next;
        e.vel=(next-before)/TickDt;
        e.stride-=cut;
        if(e.stride<0)e.stride+=25.6f;
    }

    void motePull(Vec2 centre,float radius,float distance) {
        for(int i=0;i<s.enemyCount;++i) {
            auto& e=s.enemies[i];
            const Vec2 delta=centre-e.pos;
            if(lengthSq(delta)>squared(radius+e.radius) || lengthSq(delta)<squared(.65f) ||
               e.radius>=.9f || e.kind==EnemyKind::Elite || e.kind==EnemyKind::Warden ||
               e.kind==EnemyKind::Brute || e.kind==EnemyKind::Breaker ||
               !canDisplace(e) || !map.clearSegment(centre,e.pos))continue;
            // A straight sweep respects the body's footprint when a wall
            // grazes the path. Keep enough space for bodies at the centre.
            e.pos=runEnd(e,normalized(delta),std::min(distance,length(delta)-.6f));
            brain[i].shove={};
            brain[i].repath=0;
        }
    }

    // Resolve the direct hit first so the original weapon owns its kill,
    // drive contacts and Echo. A split ray, satellite or ice fragment never
    // calls primaryContact and cannot award a second star.
    struct SpellImpact {
        DriveMarks touched{};
        int first{-1}, shattered{-1};
    };
    enum class SpellStage { Volley, Arrival, Starfall, Opening, Sustained, Closing };
    static bool moteCharged(SpellStage stage) {
        return stage==SpellStage::Starfall || stage==SpellStage::Opening;
    }
    void moteContact(int slot,int i,SpellImpact& impact,Vec2 from,float damage,SpellStage stage) {
        const auto& p=s.players[slot];
        const auto& e=s.enemies[i];
        if(e.hp<=0 || impact.touched[i])return;
        impact.touched[i]=true;
        const bool weapon=stage==SpellStage::Volley;
        // Keep centre-first fan order. A field or beam instead splits from
        // the closest live contact, independent of the compacted array.
        if(impact.first<0)impact.first=i;
        else if(!weapon) {
            const auto& first=s.enemies[impact.first];
            const float d2=lengthSq(e.pos-from),best=lengthSq(first.pos-from);
            if(d2<best || (d2==best && e.id<first.id))impact.first=i;
        }
        const int start=s.eventCount;
        auto& ai=brain[i];
        // A Warden that braced against the primary also stops its freeze.
        const bool blocked=weapon && e.kind==EnemyKind::Warden && e.action!=EnemyAction::Stagger &&
            e.action!=EnemyAction::Recover && dot(dir(e.yaw),normalized(p.pos-e.pos))>.30f;
        const bool ice=p.element==Element::Arc && stage!=SpellStage::Sustained && !blocked;
        const bool cracked=ice && ai.frozen>0;
        if(cracked)damage+=34.f;
        if(weapon)primaryContact(slot,i,damage,from,0,0);
        else hit(i,slot,damage,p.element,from);
        if(cracked) {
            ai.chill=ai.frozen=0;
            if(impact.shattered<0)impact.shattered=i;
            moteCue(slot,SpellCue::Shatter,e.pos,e.pos,e.id);
        } else if(ice && e.hp>0) {
            // The first contact chills. The second encases the victim.
            // Bosses and elites can be shattered but retain their poise.
            if(moteCharged(stage) || ai.chill>0) {
                ai.frozen=.95f;
                if(e.action!=EnemyAction::Stagger || e.duration*(1.f-e.phase)<ai.frozen)
                    stagger(i,ai.frozen);
                moteCue(slot,SpellCue::Freeze,e.pos,e.pos,e.id);
            }
            ai.chill=1.65f;
        }
        limitContacts(start);
    }

    void moteSecondary(int slot,const SpellImpact& impact,float damage) {
        if(impact.first<0)return;
        const auto& p=s.players[slot];
        if(impact.shattered>=0) {
            // One fragment cloud per volley. Shattering a dense group
            // cannot multiply damage quadratically on overlapping bodies.
            const Vec2 point=s.enemies[impact.shattered].pos;
            for(int i=0;i<s.enemyCount;++i) {
                const auto& e=s.enemies[i];
                if(!impact.touched[i] && e.hp>0 && lengthSq(e.pos-point)<=squared(2.4f+e.radius)
                   && map.clearSegment(point,e.pos))
                    mutationHit(slot,i,26.f,p.element,point,.16f);
            }
        }
        if(p.element!=Element::Corruption)return;
        const Vec2 point=s.enemies[impact.first].pos;
        const auto rays=cascadeTargets<2>(point,4.6f,[&](const Enemy& e){
            return !impact.touched[&e-s.enemies.data()];
        });
        for(int n=0;n<rays.count;++n) {
            const int i=rays.index[n];
            const auto& e=s.enemies[i];
            if(e.hp<=0)continue;
            const int start=s.eventCount;
            moteCue(slot,SpellCue::Split,point,e.pos,e.id);
            hit(i,slot,damage*.62f,p.element,point);
            limitContacts(start);
        }
    }

    void moteBolt(int slot) {
        auto& p=s.players[slot];
        const bool finish=p.combo==2;
        const float damage=strikeDamage(slot,finish?62.f:40.f);
        Player shot=p;
        shot.reach=moteReach(p.reach,p.alternate);
        // Trace all lanes before any foe dies, freezes or moves. A large
        // front body screens the rear lanes even on the killing volley.
        std::array<int,3> victims{-1,-1,-1};
        constexpr int lanes[]{0,-1,1};
        const int count=p.alternate?3:1;
        for(int n=0;n<count;++n) {
            shot.yaw=moteHeading(p.yaw,lanes[n]);
            const auto trace=traceRail(s,map,shot,false,false,0);
            const Enemy* e=nullptr;
            if(trace.count) {
                victims[n]=trace.line[0].index;
                e=&s.enemies[victims[n]];
            }
            moteCue(slot,finish?SpellCue::Finisher:SpellCue::Bolt,p.pos,
                    e?e->pos:trace.target,e?e->id:0);
        }
        SpellImpact impact;
        for(int i:victims) {
            if(i<0 || impact.touched[i])continue;
            const int bolts=int(std::count(victims.begin(),victims.end(),i));
            const float scale=p.alternate?.76f+.20f*float(bolts-1):1.f;
            moteContact(slot,i,impact,p.pos,damage*scale,SpellStage::Volley);
        }
        if(impact.first<0)return;
        const Vec2 point=s.enemies[impact.first].pos;
        if(p.charge<3)++p.charge;
        heal(p,0,finish?7.5f:5.f);
        if(p.element==Element::Fire)motePull(point,finish?4.25f:3.25f,finish?2.f:1.25f);
        moteSecondary(slot,impact,damage);
        if(finish) {
            mutationSatellite(slot,point);
            if(has(p,Boon::Aftershock))aftershock(slot,point,3.25f,damage);
        }
    }

    // Joining at least three targets on the closing beat completes a
    // constellation. Discharge around up to three points along the spell.
    // A body can take the discharge only once, even in a packed corridor.
    void constellation(int slot,const SpellImpact& impact,Vec2 centre) {
        if(impact.first<0)return;
        int count=0;
        std::array<int,3> knots{impact.first,-1,-1};
        for(int i=0;i<s.enemyCount;++i)if(impact.touched[i])++count;
        if(count<3)return;
        // Farthest-point sampling in sight, with stable ID tie breaks.
        for(int n=1;n<3;++n) {
            float best=2.25f;
            for(int i=0;i<s.enemyCount;++i)if(impact.touched[i]) {
                const auto& e=s.enemies[i];
                float gap=lengthSq(e.pos-s.enemies[knots[0]].pos);
                if(n>1)gap=std::min(gap,lengthSq(e.pos-s.enemies[knots[1]].pos));
                if(gap>best || (gap==best && knots[n]>=0 && e.id<s.enemies[knots[n]].id)) {
                    knots[n]=i;best=gap;
                }
            }
            if(knots[n]<0)break;
        }
        DriveMarks spent{};
        const auto& p=s.players[slot];
        Vec2 last=centre;
        for(const int at:knots) {
            if(at<0)break;
            const auto point=s.enemies[at].pos;
            moteCue(slot,SpellCue::Split,map.clearSegment(last,point)?last:centre,point,s.enemies[at].id);
            moteCue(slot,SpellCue::Nova,point,point);
            last=point;
            for(int i=0;i<s.enemyCount;++i){
                const auto& e=s.enemies[i];
                if(spent[i] || e.hp<=0 || lengthSq(e.pos-point)>squared(3.1f+e.radius) ||
                   !map.clearSegment(point,e.pos))continue;
                spent[i]=true;
                const int start=s.eventCount;
                hit(i,slot,128.f,p.element,point,.17f);
                limitContacts(start);
            }
        }
    }

    bool moteArea(int slot,Vec2 centre,float radius,float damage,SpellStage stage,bool full=false) {
        if(s.players[slot].element==Element::Fire)
            motePull(centre,radius,moteCharged(stage)?3.2f:.9f);
        SpellImpact impact;
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(e.hp>0 && lengthSq(centre-e.pos)<=squared(radius+e.radius) && map.clearSegment(centre,e.pos))
                moteContact(slot,i,impact,centre,damage,stage);
        }
        moteSecondary(slot,impact,damage);
        if(full || stage==SpellStage::Closing)constellation(slot,impact,centre);
        return impact.first>=0;
    }

    void moteArrival(int slot) {
        const Vec2 point=s.players[slot].pos;
        moteCue(slot,SpellCue::Nova,point,point);
        moteArea(slot,point,2.15f,24.f,SpellStage::Arrival);
    }

    void moteStarfall(int slot) {
        auto& p=s.players[slot];
        const unsigned stars=std::exchange(p.charge,std::uint8_t{});
        const auto trace=traceRail(s,map,p,false,false,0);
        const Vec2 point=trace.count?s.enemies[trace.line[0].index].pos:
            p.pos+dir(p.yaw)*shotLength(map,p.pos,dir(p.yaw),5.f);
        const float radius=moteCastRadius(stars);
        const float damage=(65.f+21.f*float(stars))*(1.f+boonFraction(p,Boon::HighVoltage));
        event(EventKind::Cast,p.element,p.pos,point,radius,slot);
        mutationEclipse(slot,point,radius,stars);
        // Reward aiming a full constellation. A miss, a cancelled cast or
        // a dozen simultaneous contacts can never print extra barriers.
        if(moteArea(slot,point,radius,damage,SpellStage::Starfall,stars==3) && stars==3) {
            grantShield(p,14.f);
            trigger(slot,Reaction::FluxShield,p.pos,p.pos);
        }
    }

    // Each pulse samples the current pose. The button spends one meter,
    // the first pulse alone can link, and cancelling the cast stops the
    // remaining pulses without leaving an invisible damaging field.
    void moteChannel(int slot,float old) {
        const auto& p=s.players[slot];
        const float start=diverCastPhase(Diver::Mote);
        for(int n=0;n<5;++n) {
            const float phase=start+(moteChannelEnd-start)*(.25f*float(n));
            if(old>=phase || p.phase<phase)continue;
            const bool radial=p.altUltimate();
            const Vec2 axis=dir(p.yaw);
            const float reach=radial?moteNovaRadius:shotLength(map,p.pos,axis,moteBeamReach);
            const Vec2 end=radial?p.pos:p.pos+axis*reach;
            if(!n) {
                linkUltimate(slot);
                event(EventKind::Ultimate,p.element,p.pos,end,std::max(.001f,reach),
                      slot,2u*unsigned(p.diver)+unsigned(radial));
            }
            moteCue(slot,SpellCue::Pulse,p.pos,end);
            // Frost locks on the opening beat and breaks on the last.
            const auto stage=!n?SpellStage::Opening:n==4?SpellStage::Closing:SpellStage::Sustained;
            if(radial) {
                moteArea(slot,p.pos,moteNovaRadius,35.f,stage);
                continue;
            }
            if(p.element==Element::Fire)motePull(p.pos+axis*(reach*.5f),4.6f,.9f);
            SpellImpact impact;
            for(int i=0;i<s.enemyCount;++i) {
                const auto& e=s.enemies[i];
                if(dot(e.pos-p.pos,axis)>=0 && mutationLane(e,p.pos,end,moteBeamWidth,true))
                    moteContact(slot,i,impact,p.pos,49.f,stage);
            }
            moteSecondary(slot,impact,49.f);
            if(stage==SpellStage::Closing)constellation(slot,impact,p.pos);
        }
    }
