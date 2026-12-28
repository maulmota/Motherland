    // One controller per active pad. Clients already draw the exact shape,
    // endpoints, phase and duration of each hostile field. Never infer its
    // ownership from a colour, a compacted hazard index or an enemy ID.
    struct SiteMachine {
        int room{}, wait{}, cycles{}, contacts{};
        std::array<std::uint32_t,3> fields{};
        std::array<std::uint32_t,MaxEnemies> guards{};
        std::uint8_t players{};
    } machine;

    struct MachinePlan {
        HazardKind kind{HazardKind::Slam};
        Element element{Element::Arc};
        float radius{}, ring{};
        std::array<Vec2,3> start{}, end{};
        int count{};
        void add(Vec2 a,Vec2 b) {
            start[count]=a;end[count]=b;++count;
        }
        bool clear(Vec2 at) const {
            const float gap=(ring>0 ? ring+.42f : radius)+playerRadius+.12f;
            for(int j=0;j<count;++j)
                if(segmentDistanceSq(at,start[j],end[j])<=squared(gap))return false;
            return true;
        }
    };

    // Test the union, including the eventual reach of the Brine ring.
    // A caught player needs a straight walk to safety even with dash spent.
    bool machineExit(const MachinePlan& plan,const Player& p) const {
        if(!living(p) || plan.clear(p.pos))return true;
        const int steps=plan.ring>0 ? 12:6;
        for(int n=0;n<16;++n) {
            const Vec2 direction=dir(float(n)*pi/8);
            if(plan.ring>0 && dot(direction,p.pos-plan.start[0])<0)continue;
            for(int k=2;k<=steps;++k) {
                const auto to=p.pos+direction*(.5f*float(k));
                if(plan.clear(to) && map.clearSegment(p.pos,to,playerRadius))return true;
            }
        }
        return false;
    }

    MachinePlan machinePlan(Vec2 mark) const {
        const Room& pad=battlefield();
        const auto centre=pad.center;
        const auto road=map.rooms[s.room].center-centre;
        const Vec2 along=lengthSq(road)>.01f ? normalized(road):Vec2{1,0};
        const Vec2 across{-along.z,along.x};
        const bool late=s.room>=3;
        MachinePlan plan;
        switch(themeFor(s.seed)) {
        case Theme::Salt:
            // Bait the guards into the mark, then leave the puddle behind.
            plan.element=Element::Corruption;
            plan.radius=late?2.32f:2.05f;
            plan.add(mark,mark);
            break;
        case Theme::Brine:
            // The drain is fixed to the terminal. A walker can outrun the
            // expanding front. A dash through it consumes that crossing.
            plan.radius=1.52f;
            plan.ring=machineRing();
            plan.add(centre,centre);
            break;
        case Theme::Glass: {
            // A fixed emitter faces down the service road. The second
            // mirror leaves a widening wedge on the far side of the pad.
            plan.kind=HazardKind::Beam;
            plan.radius=.56f;
            const float reach=pad.radius-.75f;
            const Vec2 source=centre-along*shotLength(map,centre,-along,reach);
            for(int j=0;j<(late?2:1);++j) {
                const Vec2 axis=j ? along*.8f+across*(machine.cycles%2?-.6f:.6f) : along;
                const float span=shotLength(map,source,axis,reach*(j?1.55f:2.f));
                if(span>1.f)plan.add(source,source+axis*span);
            }
            break;
        }
        case Theme::Frost: {
            // Auger footprints close on the marked lane from both sides.
            const auto line=machine.cycles%2 ? along:across;
            plan.radius=late?1.94f:1.65f;
            for(float side:{-1.f,1.f}){
                const auto drill=centre+line*(2.f*side);
                plan.add(drill,drill);
            }
            break;
        }
        case Theme::Rain: {
            // The two flooded drains leave the opposite bank open.
            plan.element=Element::Corruption;
            plan.radius=late?1.93f:1.65f;
            plan.add(mark,mark);
            const auto drain=centre+across*(dot(mark-centre,across)>0.f?-2.5f:2.5f);
            if(dist(mark,drain)>2.f)plan.add(drain,drain);
            break;
        }
        case Theme::Graveyard: {
            // A single row closes together. Move along the road to clear
            // all three plates, or lure pursuers sideways through them.
            plan.element=Element::Fire;
            plan.radius=late?1.62f:1.4f;
            const Vec2 middle=centre+along*std::clamp(dot(mark-centre,along),-2.f,2.f);
            for(float side:{0.f,-1.f,1.f}) {
                const Vec2 foot=middle+across*(side*2.95f);
                if(dist(foot,centre)+plan.radius<=pad.radius && map.clearSegment(centre,foot,.08f))
                    plan.add(foot,foot);
            }
            break;
        }
        }
        return plan;
    }

    float machineRing() const {
        return std::min(battlefield().radius-.95f,s.room>=3?4.2f:3.8f);
    }

    void updateSiteMachine() {
        if(!s.grid.raid || s.phase!=RunPhase::Combat || s.room<=0 || s.room>=RoomCount) {
            if(machine.room)machine={};
            return;
        }
        if(machine.room!=s.room) {
            machine={};
            machine.room=s.room;
            machine.wait=9;
        }
        if(machine.wait>0 && --machine.wait>0)return;
        machine.wait=12; // Retry a busy pad without accumulating missed shots.
        const auto& pad=battlefield();
        if(pad.radius<4.f || !map.walkable(pad.center) || s.remaining<=0 || s.remaining>15 ||
           s.hazardCount>MaxHazards-12)return;
        for(int j=0;j<s.hazardCount;++j) {
            const auto& h=s.hazards[j];
            if(h.hostile && h.phase<1.f)return;
        }
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(e.hp>0 && (e.action==EnemyAction::Windup || e.action==EnemyAction::Strike))return;
        }
        const Player* target=nullptr;
        float nearest=squared(pad.radius-.35f);
        for(const auto& p:s.players) {
            const float d=lengthSq(p.pos-pad.center);
            if(p.active && p.action==Action::Down && d<squared(pad.radius+2.f))return;
            if(living(p) && d<=nearest && map.clearSegment(pad.center,p.pos)) {
                target=&p;nearest=d;
            }
        }
        if(!target)return;
        const auto plan=machinePlan(target->pos);
        if(!plan.count)return;
        for(const auto& p:s.players)if(!machineExit(plan,p))return;

        const bool story=s.difficulty==Difficulty::Story;
        const float warning=story?1.6f:1.35f;
        const float power=plan.element==Element::Corruption || plan.ring>0 ? 7.f:12.f;
        const float damage=std::min(power+float(s.room-1),18.f/(float(threatDamage(s))*.01f));
        machine.contacts=0;machine.players=0;machine.fields={};
        for(int j=0;j<plan.count;++j) {
            field(plan.kind,plan.element,plan.start[j],plan.end[j],plan.radius,warning,damage,0);
            machine.fields[j]=s.hazards[s.hazardCount-1].id;
        }
        ++machine.cycles;
        // Even on the fourth road the ring has faded for 23 ticks before
        // the next warning can start.
        machine.wait=story?300:246-14*s.room+(plan.ring>0?22:0);
    }

    // A guard can be led into a beam, a press or a moving front. Credit the
    // world kill once through fall(), bypassing player imprint and drop rolls.
    void machineImpact(const Hazard& h,float damage) {
        const bool wave=h.kind==HazardKind::Shockwave;
        const bool flood=h.kind==HazardKind::Pool;
        auto catches=[&](Vec2 at,float radius) {
            if(wave) {
                if(std::abs(dist(at,h.pos)-h.phase*h.radius)>.42f+radius)return false;
            } else if(segmentDistanceSq(at,h.pos,h.to)>squared(h.radius+radius))return false;
            return map.clearSegment(h.pos,at);
        };
        for(int slot=0;slot<MaxPlayers;++slot) {
            const auto& p=s.players[slot];
            if(!living(p) || (machine.players&(1u<<slot)) || !catches(p.pos,playerRadius))continue;
            machine.players|=std::uint8_t(1u<<slot);
            hurt(slot,damage,h.element,h.pos,Affix::None,!flood);
        }
        const float base=flood?9.f:h.element==Element::Corruption?20.f:
                         h.element==Element::Fire?38.f:h.kind==HazardKind::Beam?32.f:23.f;
        const float force=base*std::min(1.8f,std::sqrt(scaling()));
        for(int i=0;i<s.enemyCount && machine.contacts<MaxEnemies;++i) {
            auto& e=s.enemies[i];
            const auto end=machine.guards.begin()+machine.contacts;
            if(e.hp<=0 || std::find(machine.guards.begin(),end,e.id)!=end || !catches(e.pos,e.radius))continue;
            machine.guards[machine.contacts++]=e.id;
            e.hp-=force;
            if(e.hp<=0)fall(i,-1,h.element,h.pos,force);
            else {
                e.hurt=std::max(e.hurt,.09f);
                event(EventKind::Hit,h.element,h.pos,e.pos,force,-1,e.id);
            }
        }
    }

    bool siteMachineHazard(Hazard& h,Payload& data) {
        if(!h.id || !machine.room)return false;
        auto key=std::find(machine.fields.begin(),machine.fields.end(),h.id);
        if(key==machine.fields.end())return false;
        if(h.kind==HazardKind::Pool) {
            data.pulse=countdown(data.pulse);
            if(data.pulse>0)return true;
            data.pulse=.6f;
            machine.contacts=0;machine.players=0;
        } else if(h.kind!=HazardKind::Shockwave && h.phase<1.f)return true;
        machineImpact(h,data.damage);
        if(h.kind==HazardKind::Pool || h.kind==HazardKind::Shockwave)return true;
        event(EventKind::Blast,h.element,h.pos,h.to,h.radius,-1,h.id);
        if(h.kind!=HazardKind::Slam || h.element==Element::Fire ||
           (!s.remaining && !reinforcementsPending()))return true;
        // Reuse the same slot, with a fresh ID and lifetime. The telegraphed
        // second phase cannot be displaced by a simultaneous enemy volley.
        const bool flood=h.element==Element::Corruption;
        *key=h.id=++sequence;
        h.kind=flood?HazardKind::Pool:HazardKind::Shockwave;
        h.phase=0;h.duration=flood?1.45f:1.8f;
        if(!flood)h.radius=machineRing();
        data.born=s.tick;data.pulse=.6f;
        if(flood)data.damage=std::min(3.f,4.f/(float(threatDamage(s))*.01f));
        return true;
    }
