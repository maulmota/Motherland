    // Only the pin and its remaining lifetime travel to the client. A pin
    // never holds an enemy index across ticks or follows a recycled body.
    struct ArmedMutation {
        Mutation kind{};
        Element element{};
        std::uint32_t born{};
        unsigned pressure{};
        Vec2 landing{};
        bool dashing{};
    };
    std::array<ArmedMutation,MaxPlayers> armedMutations{};

    // A swept victim cannot take a second hit at landing. IDs survive
    // enemy compaction during the flight.
    struct ScrapFlight {
        Vec2 from{},to{};
        std::uint32_t body{},born{};
        Element element{};
        float width{},damage{},radius{},siphon{},boost{};
        unsigned pressure{};
        int count{};
        std::array<std::uint32_t,MaxEnemies> struck{};
    };
    std::array<ScrapFlight,MaxPlayers> scrapFlights{};
    std::array<bool,MaxPlayers> scrapLock{};
    static constexpr int scrapTicks=13;

    void resetMutationSeat(int slot) {
        auto& p=s.players[slot];
        if(scrapLock[slot])p.tempo=0;
        scrapLock[slot]=false;
        scrapFlights[slot]={};
        clearMutationPin(slot);
    }
    void clearMutationPin(int slot) {
        auto& p=s.players[slot];
        p.pin={};
        p.pinTicks=0;
        armedMutations[slot]={};
    }
    void resetMutations() {
        for(int slot=0;slot<MaxPlayers;++slot)resetMutationSeat(slot);
    }
    void pinMutation(int slot,Mutation kind,Vec2 point,std::uint16_t ticks,unsigned pressure=0) {
        auto& p=s.players[slot];
        p.pin=point;
        p.pinTicks=ticks;
        armedMutations[slot]={kind,p.element,s.tick,pressure,{},p.action==Action::Dash};
    }

    // Use the same secondary damage path as the installed drives. It credits
    // kills without generating fresh contacts, siphon, status or meter.
    void mutationHit(int slot,int i,float base,Element element,Vec2 from,float stun) {
        const int first=s.eventCount;
        const auto& e=s.enemies[i];
        if(e.action==EnemyAction::Stagger && e.duration*(1.f-e.phase)>=stun)stun=0;
        driveHit(slot,i,base,element,from,stun);
        limitContacts(first);
    }
    bool canDisplace(const Enemy& e) const {
        return e.hp>0 && e.kind!=EnemyKind::Boss && e.action!=EnemyAction::Dead &&
               e.action!=EnemyAction::Windup && e.action!=EnemyAction::Strike &&
               std::none_of(scrapFlights.begin(),scrapFlights.end(),
                   [&](const auto& flight){return flight.body==e.id;});
    }
    bool mutationLane(const Enemy& e,Vec2 from,Vec2 to,float width,bool roundEnds=false) const {
        if(e.hp<=0 || e.action==EnemyAction::Dead)return false;
        const Vec2 lane=to-from;
        const float t=dot(e.pos-from,lane)/std::max(.000001f,lengthSq(lane));
        if(!roundEnds && (t<0 || t>1))return false;
        const Vec2 point=from+lane*unit(t);
        return lengthSq(e.pos-point)<=squared(width+e.radius) &&
               map.clearSegment(point,e.pos) && map.clearSegment(from,e.pos);
    }

    void mutationDash(int slot) {
        const auto& p=s.players[slot];
        if(p.diver!=Diver::Vesper || !installed(p,Mutation::Scissor) ||
           !combatActive(s) || !s.remaining || p.combo!=1 || p.chain<=0)return;
        pinMutation(slot,Mutation::Scissor,p.pos,30);
    }

    // The two edges draw nearby bodies in from either side while winding
    // up. A foe must actually enter the narrow blade lane to take damage.
    void drawScissor(Vec2 from,Vec2 to) {
        const auto axis=to-from;
        for(int i=0;i<s.enemyCount;++i) {
            auto& e=s.enemies[i];
            if(!canDisplace(e))continue;
            const float t=dot(e.pos-from,axis)/lengthSq(axis);
            const Vec2 point=from+axis*std::clamp(t,.14f,.86f);
            if(segmentDistanceSq(e.pos,from,to)>squared(2.5f+e.radius) ||
               !map.clearSegment(point,e.pos) || !map.clearSegment(from,e.pos) ||
               !map.clearSegment(to,e.pos))continue;
            const Vec2 pull=limit(point-e.pos,.4f);
            e.pos=runEnd(e,normalized(pull),length(pull));
            brain[i].shove={};
        }
    }

    // Close the blades one tick ahead of the ordinary sweep. Otherwise
    // the first edge can erase the entire pack before the echo reaches it.
    void pinchScissor(int slot) {
        const auto& p=s.players[slot];
        const Vec2 from=p.pin, to=armedMutations[slot].landing;
        clearMutationPin(slot);
        const Vec2 centre=(from+to)*.5f;
        trigger(slot,Reaction::Scissor,from,to);
        for(int i=0;i<s.enemyCount;++i) {
            auto& e=s.enemies[i];
            if(!mutationLane(e,from,to,.95f) || !map.clearSegment(to,e.pos) ||
               !map.clearSegment(centre,e.pos))continue;
            if(canDisplace(e)) {
                const auto pull=limit((centre-e.pos)*.72f,1.65f);
                e.pos=runEnd(e,normalized(pull),length(pull));
                brain[i].shove={};
            }
            mutationHit(slot,i,82.f,p.element,centre,.36f);
        }
    }

    void mutationBlade(int slot,float before) {
        const auto& p=s.players[slot];
        if(!installed(p,Mutation::Guillotine) || p.diver!=Diver::Vesper ||
           !combatActive(s) || !s.remaining)return;
        const float start=diverAttackPhase(p.diver,2);
        // Sample the centre of the live arc exactly once. Only a target
        // already touched by this cut can qualify, even with Echo and Arc.
        const float middle=(start+diverAttackEnd(p.diver,2))*.5f;
        if(before>=middle || p.phase<middle)return;
        int pick=-1;
        const auto axis=dir(p.yaw);
        float best=.95f;
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(e.hp<=0 || brain[i].struck[slot]!=motor[slot].cutId)continue;
            const float aim=dot(axis,normalized(e.pos-p.pos));
            if(aim<best || (pick>=0 && aim==best && e.id>=s.enemies[pick].id) ||
               !map.clearSegment(p.pos,e.pos))continue;
            pick=i;
            best=aim;
        }
        if(pick<0)return;
        const auto& prey=s.enemies[pick];
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(i!=pick && e.hp>0 && lengthSq(e.pos-prey.pos)<=squared(3.25f) &&
               map.clearSegment(prey.pos,e.pos))return;
        }
        const float wound=std::clamp((prey.maxHp-prey.hp)*.25f,0.f,144.f);
        trigger(slot,Reaction::Guillotine,p.pos,prey.pos,prey.id);
        mutationHit(slot,pick,72.f+wound,p.element,p.pos,.42f);
    }

    // Select a live front body before the ordinary piston pass. A failed
    // throw leaves the shield and the normal Rupture intact.
    int mutationBat(int slot,Vec2 centre,unsigned pressure) const {
        const auto& p=s.players[slot];
        if(p.diver!=Diver::Rook || !installed(p,Mutation::Scrap) ||
           !combatActive(s) || !pressure || p.shield<=0 || scrapLock[slot])return -1;
        const Vec2 axis=dir(p.yaw);
        int pick=-1;
        float best=4.5f;
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(!canDisplace(e))continue;
            const float along=dot(e.pos-p.pos,axis);
            if(along<=0 || along>best || (pick>=0 && along==best && e.id>=s.enemies[pick].id) ||
               lengthSq(e.pos-(p.pos+axis*along))>squared(.65f+e.radius) ||
               !map.clearSegment(p.pos,e.pos) || !map.clearSegment(centre,e.pos) ||
               !map.clearSegment(e.pos,e.pos+axis*1.5f,e.radius))continue;
            pick=i;
            best=along;
        }
        return pick;
    }

    bool scrapTarget(const ScrapFlight& shot,const Enemy& e,Vec2 to) const {
        return mutationLane(e,shot.from,to,shot.width) ||
               (lengthSq(e.pos-to)<=squared(shot.radius+e.radius) && map.clearSegment(to,e.pos));
    }

    void launchScrap(int slot,int bat,unsigned pressure) {
        auto& p=s.players[slot];
        auto& body=s.enemies[bat];
        const Vec2 aim=dir(p.yaw);
        const float reach=5.f+float(pressure);
        ScrapFlight shot;
        shot.body=body.id;
        shot.from=body.pos;
        shot.to=runEnd(body,aim,reach);
        shot.width=std::max(.85f,body.radius);
        shot.radius=3.55f+.65f*float(pressure);
        shot.element=p.element;
        shot.pressure=pressure;
        shot.siphon=motor[slot].siphon;
        shot.boost=1.f+boonFraction(p,Boon::HighVoltage);
        shot.damage=(90.f+31.f*float(pressure))*shot.boost+p.shield;
        shot.born=s.tick;

        // Prefer a straight launch, then the smallest visible adjustment
        // inside the forward cone. A lone body still carries the power.
        const Vec2 straight=shot.to;
        int pick=-1;
        float best=.8f;
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(i==bat || e.hp<=0)continue;
            if(scrapTarget(shot,e,straight)){shot.to=straight;break;}
            const Vec2 delta=e.pos-shot.from;
            if(lengthSq(delta)>squared(reach+shot.radius+e.radius))continue;
            const auto axis=normalized(delta);
            const float angle=dot(axis,aim);
            if(angle<best || (pick>=0 && angle==best && e.id>=s.enemies[pick].id) ||
               !map.clearSegment(shot.from,e.pos))continue;
            const Vec2 end=runEnd(body,axis,reach);
            if(lengthSq(end-shot.from)<squared(1.5f) || !scrapTarget(shot,e,end))continue;
            best=angle;pick=i;shot.to=end;
        }
        // Spending Bastion cannot vent it or refund a power. The existing
        // shield cooldown readout shows the two-second rebuild lock.
        p.shield=p.trait=0;
        p.tempo=2.f;
        scrapLock[slot]=true;
        scrapFlights[slot]=shot;
        if(body.action!=EnemyAction::Stagger || body.duration*(1.f-body.phase)<.36f)
            pose(body,EnemyAction::Stagger,.36f);
        brain[bat].shove={};
        trigger(slot,Reaction::Scrap,shot.from,shot.to,shot.body);
    }

    void scrapHit(int slot,int index,ScrapFlight& shot,Vec2 from) {
        // Carry the original power's single direct hit and siphon allowance.
        // A dash during the flight must keep its separate allowance.
        const int first=s.eventCount;
        auto& m=motor[slot];
        std::swap(m.siphon,shot.siphon);
        hit(index,slot,shot.damage,shot.element,from,.68f);
        std::swap(m.siphon,shot.siphon);
        limitContacts(first);
    }

    void advanceScrap(int slot) {
        auto& shot=scrapFlights[slot];
        auto& p=s.players[slot];
        if(!living(p) || !installed(p,Mutation::Scrap) || !combatActive(s) || !s.remaining) {
            resetMutationSeat(slot);
            return;
        }
        if(p.tempo>0)p.shield=p.trait=0;
        else scrapLock[slot]=false;
        if(!shot.body || shot.born==s.tick)return;
        const int age=int(s.tick-shot.born);
        const auto point=[&](int tick) {
            const float t=float(tick)/float(scrapTicks);
            return shot.from+(shot.to-shot.from)*(t*(2.f-t));
        };
        const Vec2 last=point(age-1),next=point(age);
        const bool landed=age>=scrapTicks;
        if(landed)event(EventKind::Quake,shot.element,shot.from,shot.to,shot.radius,slot,1+shot.pressure);
        for(int i=0;i<s.enemyCount;++i) {
            auto& e=s.enemies[i];
            if(e.id==shot.body) {
                // Only the body live at release can ride this path, including
                // its short death animation. A replacement never inherits it.
                if(e.kind!=EnemyKind::Boss && e.action!=EnemyAction::Windup &&
                   e.action!=EnemyAction::Strike && lengthSq(e.pos-last)<1.f &&
                   map.clearSegment(e.pos,next,e.radius)) {
                    e.pos=next;
                    brain[i].shove={};
                    brain[i].repath=0;
                }
                if(landed && e.hp>0 && lengthSq(e.pos-shot.to)<=squared(shot.radius+e.radius) &&
                   map.clearSegment(shot.to,e.pos))scrapHit(slot,i,shot,shot.to);
                continue;
            }
            if(e.hp<=0 || shot.count>=MaxEnemies)continue;
            const bool lane=mutationLane(e,last,next,shot.width,true) && map.clearSegment(shot.from,e.pos);
            if(!lane && !(landed && lengthSq(e.pos-shot.to)<=squared(shot.radius+e.radius) &&
                          map.clearSegment(shot.to,e.pos)))continue;
            const auto end=shot.struck.begin()+shot.count;
            if(std::find(shot.struck.begin(),end,e.id)!=end)continue;
            shot.struck[shot.count++]=e.id;
            scrapHit(slot,i,shot,lane ? last : shot.to);
        }
        if(!landed)return;
        if(shot.element==Element::Fire)
            field(HazardKind::Fire,shot.element,shot.to,shot.to,shot.radius,3.f,8.f*shot.boost,0,slot);
        if(shot.element==Element::Corruption)
            field(HazardKind::Corruption,shot.element,shot.to,shot.to,shot.radius,3.6f,6.f*shot.boost,0,slot);
        shot={};
    }

    void ventFoundry(int slot) {
        const auto& charge=armedMutations[slot];
        const auto centre=s.players[slot].pin;
        const float radius=3.5f+.5f*float(charge.pressure);
        trigger(slot,Reaction::Foundry,centre,centre);
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(e.hp<=0 || lengthSq(e.pos-centre)>squared(radius+e.radius) ||
               !map.clearSegment(centre,e.pos))continue;
            mutationHit(slot,i,66.f+22.f*float(charge.pressure),charge.element,centre,.55f);
        }
    }

    void mutationRupture(int slot,Vec2 centre,unsigned pressure,int bat) {
        auto& p=s.players[slot];
        if(p.diver!=Diver::Rook || !combatActive(s))return;
        if(bat>=0)launchScrap(slot,bat,pressure);
        if(installed(p,Mutation::Foundry) && s.remaining>0) {
            // A refunded power can arrive before the fuse burns down. Vent
            // the old charge on impact instead of silently overwriting it.
            if(p.pinTicks)ventFoundry(slot);
            pinMutation(slot,Mutation::Foundry,centre,36,pressure);
        }
    }

    // Scatter and the carbine use the actual contacts from their completed
    // traces. A body that took three pellets is still just one bank surface.
    template<class T>
    void mutationVolley(int slot,int first,Vec2 end,const std::array<T,MaxEnemies>& struck) {
        const auto& p=s.players[slot];
        if(p.diver!=Diver::Sable || !combatActive(s) || !s.remaining)return;
        if(installed(p,Mutation::Recall)) {
            // Embed at the deepest impact, or at the clipped muzzle ray's
            // endpoint on a miss. The fixed pin survives its victim's death.
            int last=-1;
            float best=-1;
            for(int i=0;i<s.enemyCount;++i)if(struck[i]) {
                const auto& e=s.enemies[i];
                const float range=lengthSq(e.pos-p.pos);
                if(last<0 || range>best || (range==best && e.id<s.enemies[last].id)) {
                    best=range;
                    last=i;
                }
            }
            pinMutation(slot,Mutation::Recall,last<0 ? end : s.enemies[last].pos,36);
        }
        if(!installed(p,Mutation::Ricochet) || first<0)return;
        const Vec2 from=s.enemies[first].pos;
        const Vec2 axis=lengthSq(from-p.pos)>.000001f ? normalized(from-p.pos) : dir(p.yaw);
        int pick=-1;
        float best=squared(6.5f);
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(struck[i] || e.hp<=0)continue;
            const Vec2 delta=e.pos-from;
            const float range=lengthSq(delta);
            if(range<.01f || range>best || squared(dot(delta,axis))>.75f*range ||
               (pick>=0 && range==best && e.id>=s.enemies[pick].id) ||
               !map.clearSegment(from,e.pos))continue;
            pick=i;
            best=range;
        }
        if(pick<0)return;
        const auto& target=s.enemies[pick];
        trigger(slot,Reaction::Ricochet,from,target.pos,target.id);
        mutationHit(slot,pick,76.f,p.element,from,.26f);
    }
    void mutationRail(int slot,const RailTrace& trace) {
        if(s.players[slot].mutation==Mutation::None)return;
        DriveMarks struck{};
        for(int n=0;n<trace.count;++n)struck[trace.line[n].index]=true;
        mutationVolley(slot,trace.count ? trace.line[0].index : -1,trace.target,struck);
    }
    void mutationScatter(int slot,int first,Vec2 end,const std::array<int,MaxEnemies>& pellets) {
        mutationVolley(slot,first,end,pellets);
    }

    // One impact point per volley, even when all three Trident bolts land.
    // A lethal hit leaves its satellite at the actual point of contact.
    void mutationSatellite(int slot,Vec2 point) {
        const auto& p=s.players[slot];
        if(!installed(p,Mutation::Satellite) || !combatActive(s) || !s.remaining)return;
        moteCue(slot,SpellCue::Nova,point,point);
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(e.hp>0 && lengthSq(e.pos-point)<=squared(2.65f+e.radius) && map.clearSegment(point,e.pos))
                mutationHit(slot,i,52.f,p.element,point,.22f);
        }
    }

    void mutationEclipse(int slot,Vec2 point,float radius,unsigned stars) {
        const auto& p=s.players[slot];
        if(!stars || !installed(p,Mutation::Eclipse) || !combatActive(s) || !s.remaining)return;
        moteCue(slot,SpellCue::Nova,point,point);
        motePull(point,radius+2.5f,3.f);
    }

    void mutationStep(int slot,const Input& input) {
        auto& p=s.players[slot];
        if(scrapLock[slot] || scrapFlights[slot].body)advanceScrap(slot);
        if(!p.pinTicks)return;
        auto& armed=armedMutations[slot];
        if(!living(p) || !combatActive(s) || !s.remaining || !installed(p,armed.kind)) {
            resetMutationSeat(slot);
            return;
        }
        if(armed.kind==Mutation::Scissor) {
            // Capture the actual end before the next cut lunges or the diver
            // steers. Waiting out the combo or spending it on a cast cancels.
            if(armed.dashing && p.action!=Action::Dash) {
                // A sliding dash can turn a corner. Its echo cannot bend.
                if(lengthSq(p.pos-p.pin)<1.f || !map.clearSegment(p.pin,p.pos)) {
                    resetMutationSeat(slot);
                    return;
                }
                armed.landing=p.pos;
                armed.dashing=false;
            }
            const bool finish=p.action==Action::Attack && p.combo==2;
            if(!finish && (p.combo!=1 || p.chain<=0)) {
                clearMutationPin(slot);
                return;
            }
            if(!armed.dashing && (finish || input.attack))drawScissor(p.pin,armed.landing);
            if(finish && advance(p.phase,p.duration)>=diverAttackPhase(p.diver,2)) {
                pinchScissor(slot);
                return;
            }
        }
        // Tap fire may already be up on the discharge frame. Keep the pin
        // for at least one tick, then resolve from the new hero position.
        if(armed.born==s.tick)return;
        if(--p.pinTicks && (armed.kind!=Mutation::Recall || input.attack))return;
        if(armed.kind==Mutation::Foundry)ventFoundry(slot);
        else if(armed.kind==Mutation::Recall) {
            const Vec2 from=p.pin;
            const Vec2 axis=normalized(p.pos-from);
            const Vec2 to=from+axis*shotLength(map,from,axis,dist(p.pos,from));
            trigger(slot,Reaction::Recall,from,to);
            for(int i=0;i<s.enemyCount;++i)if(mutationLane(s.enemies[i],from,to,.46f,true))
                mutationHit(slot,i,68.f,armed.element,from,.23f);
        }
        clearMutationPin(slot);
    }
