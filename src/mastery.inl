    // Private to the authority. Only interrupted attacks, the ordinary
    // Lock-On meter and successful contact cues enter snapshots.
    struct ShieldCatch {
        std::uint32_t warden{}, cut{}, tick{};
        Element circuit{};
    };
    struct SightStep {
        std::uint32_t mark{};
        Vec2 across{}, last{};
        float offset{};
        bool spent{};
    };
    std::array<ShieldCatch,MaxPlayers> shieldCatch{};
    std::array<SightStep,MaxPlayers> sightStep{};

    void resetMasterySeat(int slot) { shieldCatch[slot]={}; sightStep[slot]={}; }
    void resetMastery() { shieldCatch={}; sightStep={}; }

    void masteryStep() {
        for(int slot=0;slot<MaxPlayers;++slot) {
            const auto& p=s.players[slot];
            const auto& m=motor[slot];
            if(s.phase!=RunPhase::Combat || !living(p)) {
                resetMasterySeat(slot);
                continue;
            }
            auto& latch=shieldCatch[slot];
            if(latch.warden && (p.action==Action::Cast || p.combo>1 ||
               (p.action!=Action::Attack && p.chain<=0) ||
               (p.action==Action::Attack && p.combo==0 && latch.cut!=m.cutId)))
                latch={};

            auto& step=sightStep[slot];
            if(!step.mark)continue;
            if(p.focus!=step.mark || p.tempo<=0 || p.trait<50.f) { step={}; continue; }
            if(step.spent)continue;
            // Measure signed movement across the second shot's sightline.
            // Steering and actual travel must agree. A dodge, body pushing
            // Sable, or pressing against cover cannot supply a free step.
            const float delta=dot(p.pos-step.last,step.across);
            step.last=p.pos;
            if(p.action==Action::Dash || p.action==Action::Cast || p.hurt>0 ||
               p.invuln>0 || m.pending.allowance) {
                step.offset=0;
                continue;
            }
            const float intent=dot(m.drive,step.across)*diverWalk(p.diver)*movementScale(p)*TickDt;
            if(delta*intent>0)
                step.offset+=std::clamp(delta,-std::abs(intent),std::abs(intent));
        }
    }

    // The primary disc is made from this exact target and move. A delayed
    // Static mark or Snare pin can share both the owner and the hazard kind.
    bool masterySlam(const Enemy& e,int j) const {
        const auto& h=s.hazards[j];
        const auto& data=payload[j];
        return h.kind==HazardKind::Slam && h.hostile && h.phase<1 &&
               data.owner==e.id && data.slot<0 && data.personal<0 &&
               h.pos==e.target && h.duration==e.duration &&
               h.radius==pattern(e.kind,e.pattern).radius;
    }

    // Called after a real blade contact, never from an arc, echo or a dash.
    // The Warden already received the ordinary reduced frontal damage.
    void masteryBlade(int slot,int i,int firstEvent) {
        const auto& p=s.players[slot];
        auto& e=s.enemies[i];
        if(s.phase!=RunPhase::Combat || e.kind!=EnemyKind::Warden || e.hp<=0 ||
           e.action==EnemyAction::Stagger || e.action==EnemyAction::Recover ||
           dot(dir(e.yaw),normalized(p.pos-e.pos))<=.30f)return;
        auto& latch=shieldCatch[slot];
        if(p.combo==0) {
            const auto cut=motor[slot].cutId;
            if(!latch.warden || latch.cut!=cut || (latch.tick==s.tick && e.id<latch.warden))
                latch={e.id,cut,s.tick,p.element};
            return;
        }
        if(p.combo!=1 || latch.warden!=e.id || p.element==latch.circuit ||
           e.action!=EnemyAction::Windup)return;
        for(int j=0;j<s.hazardCount;++j)if(masterySlam(e,j)) {
            latch={};
            s.hazards[j].phase=1;
            pose(e,EnemyAction::Recover,pattern(e.kind,e.pattern).recovery);
            // Replace only this hit's clang. The result above also applies
            // when the cue budget has been exhausted.
            for(int n=firstEvent;n<s.eventCount;++n) {
                auto& cue=s.events[n];
                if(cue.kind==EventKind::Trigger && cue.slot==slot && cue.id==e.id &&
                   cue.value==float(Reaction::Block)) {
                    cue.value=float(Reaction::Unhook);
                    return;
                }
            }
            trigger(slot,Reaction::Unhook,p.pos,e.pos,e.id);
            return;
        }
    }

    // Lock one real warning before charged Rupture deals damage. A lethal
    // press should get the same acknowledgment as one against a tougher foe.
    std::uint32_t masteryMark(int slot,Vec2 centre) const {
        const auto& p=s.players[slot];
        int chosen=-1;
        float earliest=0;
        for(int j=0;j<s.hazardCount;++j) {
            const auto& h=s.hazards[j];
            if(h.kind!=HazardKind::Slam || !h.hostile || h.phase>=1 ||
               lengthSq(h.pos-p.pos)>squared(h.radius+playerRadius) ||
               lengthSq(h.pos-centre)>squared(h.radius) ||
               !map.clearSegment(h.pos,p.pos) || !map.clearSegment(h.pos,centre))continue;
            const float left=h.duration*(1.f-h.phase);
            if(chosen>=0 && (left>earliest || (left==earliest && h.id>=s.hazards[chosen].id)))continue;
            for(int i=0;i<s.enemyCount;++i) {
                const auto& e=s.enemies[i];
                if(e.id!=payload[j].owner || e.hp<=0 || e.action!=EnemyAction::Windup)continue;
                if((e.kind==EnemyKind::Brute || (e.kind==EnemyKind::Elite && e.pattern==1)) &&
                   masterySlam(e,j)) {
                    chosen=j;earliest=left;
                }
                break;
            }
        }
        return chosen<0 ? 0u : s.hazards[chosen].id;
    }

    // The piston has now applied its normal hit. A dead owner has already
    // cancelled its tells. A survivor loses only the selected primary mark.
    void masteryPress(int slot,std::uint32_t mark) {
        for(int j=0;j<s.hazardCount;++j) {
            auto& h=s.hazards[j];
            if(h.id!=mark)continue;
            const auto owner=payload[j].owner;
            h.phase=1;
            for(int i=0;i<s.enemyCount;++i) {
                auto& e=s.enemies[i];
                if(e.id!=owner)continue;
                if(e.hp>0 && e.action==EnemyAction::Windup)
                    pose(e,EnemyAction::Recover,pattern(e.kind,e.pattern).recovery);
                break;
            }
            trigger(slot,Reaction::Brace,s.players[slot].pos,h.pos,owner);
            return;
        }
    }

    // Only the leading target of a primary volley calls this. True skips
    // just the usual focus update. Damage, charge and pellet rules stand.
    bool masterySidestep(int slot,int i) {
        const auto& p=s.players[slot];
        const auto& e=s.enemies[i];
        auto& step=sightStep[slot];
        if(e.id==p.focus) {
            if(p.trait==25.f && e.hp>0) {
                const Vec2 aim=normalized(e.pos-p.pos);
                step={e.id,{-aim.z,aim.x},p.pos};
            }
            return false;
        }
        if(!step.spent && step.mark && step.mark==p.focus && p.trait>=50.f &&
           p.tempo>0 && std::abs(step.offset)>=1.5f) {
            for(int n=0;n<s.enemyCount;++n) {
                const auto& mark=s.enemies[n];
                if(mark.id!=step.mark || mark.hp<=0)continue;
                if(!map.clearSegment(p.pos,mark.pos))break;
                step.spent=true;
                trigger(slot,Reaction::Sidestep,p.pos,mark.pos,mark.id);
                return true;
            }
        }
        step={};
        return false;
    }
