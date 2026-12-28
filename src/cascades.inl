    // Authority only. Contacts and kills book work. Resolve it once after all
    // weapons and hazards, while every body from this tick still has its ID.
    struct CascadeMark {
        std::uint32_t id{}, tick{};
        int slot{-1};
        Element element{};
    };
    struct CascadeAssist {
        Vec2 point{};
        std::uint32_t id{};
        int ally{-1};
        Element element{};
    };
    struct CascadeRun {
        Vec2 point{};
        std::array<std::uint32_t,4> struck{};
        int hits{}, tier{}, age{};
    };
    struct CascadeSeat {
        int kills{}, recovery{}, assistCd{}, queued{};
        std::array<Vec2,2> starts{};
        CascadeRun run{};
        CascadeAssist assist{};
    };
    std::array<CascadeSeat,MaxPlayers> cascades{};
    std::array<CascadeMark,MaxEnemies> cascadeMarks{};
    int cascadeMarkCount{};
    bool resolvingCascades{};

    void resetCascades() {
        cascades={};
        cascadeMarkCount=0;
    }
    void resetCascadeSeat(int slot) {
        cascades[slot]={};
        for(auto& seat:cascades)if(seat.assist.ally==slot)seat.assist={};
        for(int n=cascadeMarkCount-1;n>=0;--n)
            if(cascadeMarks[n].slot==slot)cascadeMarks[n]=cascadeMarks[--cascadeMarkCount];
    }
    static bool cascadeEquipped(const Player& p) {
        return p.reactor || p.mutation!=Mutation::None;
    }

    // Both fighters spend the same 1.2 s lockout, so a whole fan of rails
    // on a primed crowd still earns one assist. Bots use ordinary contacts.
    void cascadeContact(int slot,int i,Element elem) {
        const auto& player=s.players[slot];
        auto& seat=cascades[slot];
        if(party<2 || s.phase!=RunPhase::Combat || seat.assistCd || !living(player))return;
        if(!cascadeEquipped(player) && std::none_of(s.players.begin(),s.players.end(),
            [](const Player& p){return living(p) && cascadeEquipped(p);}))return;

        const auto& e=s.enemies[i];
        const auto end=cascadeMarks.begin()+cascadeMarkCount;
        auto mark=std::find_if(cascadeMarks.begin(),end,[&](const auto& m){return m.id==e.id;});
        if(mark!=end) {
            const int ally=mark->slot;
            const auto& primer=s.players[ally];
            // Crew set the target up. Only human follow-through can
            // spend the team combo, so an AI pair cannot steal the payoff.
            if(!isBot(slot) && ally!=slot && primer.diver!=player.diver && living(primer) &&
               (cascadeEquipped(primer) || cascadeEquipped(player)) &&
               !cascades[ally].assistCd && s.tick-mark->tick<=90u) {
                seat.assist={e.pos,e.id,ally,mark->element};
                seat.assistCd=cascades[ally].assistCd=72;
                *mark=cascadeMarks[--cascadeMarkCount];
                return;
            }
        } else {
            // Corpses may have compacted away before their primers expire.
            // On overflow recover their slots, keeping even the oldest live
            // mark. There is always room for an unmarked living enemy.
            if(cascadeMarkCount==MaxEnemies) {
                const auto last=s.enemies.begin()+s.enemyCount;
                mark=std::remove_if(cascadeMarks.begin(),end,[&](const auto& m){
                    return std::none_of(s.enemies.begin(),last,[&](const Enemy& prey){
                        return prey.id==m.id && prey.hp>0;
                    });
                });
                if(mark==end)return;
                cascadeMarkCount=int(mark-cascadeMarks.begin());
            }
            ++cascadeMarkCount;
        }
        *mark={e.id,s.tick,slot,elem};
    }

    // A separate personal counter starts at acquisition. No borrowed kills
    // from the run total, Detonator or Hunter. A dense group can prime
    // the next discharge, but never fire on an empty site seconds later.
    void cascadeKill(int slot,Vec2 pos) {
        const auto& p=s.players[slot];
        if(resolvingCascades || !p.reactor || !living(p) || s.phase!=RunPhase::Combat)return;
        auto& seat=cascades[slot];
        if(seat.kills<3){++seat.kills;return;}
        if(seat.recovery || seat.queued>=int(seat.starts.size()))return;
        seat.kills=0;
        seat.starts[seat.queued++]=pos;
    }

    // Small nearest-first selection. Check sight only for candidates that
    // could enter the result. ID breaks exact ties across array compaction.
    template<int N> struct CascadeTargets {
        std::array<int,N> index{};
        int count{};
    };
    template<int N,class Accept>
    CascadeTargets<N> cascadeTargets(Vec2 origin,float radius,Accept accept,std::uint32_t focus=0) const {
        CascadeTargets<N> out;
        std::array<float,N> score{};
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            const float d2=lengthSq(e.pos-origin);
            if(e.hp<=0 || d2>squared(radius) || !accept(e))continue;
            const float rank=e.id==focus?-1.f:d2;
            int n=out.count;
            while(n>0 && (rank<score[n-1] ||
                (rank==score[n-1] && e.id<s.enemies[out.index[n-1]].id)))--n;
            if(n==N || !map.clearSegment(origin,e.pos))continue;
            if(out.count<N)++out.count;
            for(int j=out.count-1;j>n;--j) {
                score[j]=score[j-1];
                out.index[j]=out.index[j-1];
            }
            score[n]=rank;
            out.index[n]=i;
        }
        return out;
    }

    void cascadeTeamHit(int slot,const CascadeAssist& assist) {
        const auto& ally=s.players[assist.ally];
        if(!living(ally))return;
        const auto& player=s.players[slot];
        const auto centre=assist.point;
        const auto from=map.clearSegment(ally.pos,centre)?ally.pos:centre;
        trigger(slot,Reaction::Assist,from,centre,assist.id);
        // A lethal finisher still repays the setup and splashes the impact.
        for(int member:{slot,assist.ally}) {
            auto& p=s.players[member];
            heal(p,0,12.f);
            p.castCd=std::max(0.f,p.castCd-.6f);
        }
        const bool shatter=ally.diver==Diver::Rook && player.diver==Diver::Sable;
        const bool thunder=assist.element==Element::Arc && player.diver==Diver::Rook;
        const auto targets=cascadeTargets<4>(centre,thunder?3.8f:2.8f,
            [](const Enemy&){return true;},assist.id);
        for(int n=0;n<std::min(targets.count,thunder?4:3);++n) {
            const int i=targets.index[n];
            const bool primary=s.enemies[i].id==assist.id;
            const float amount=primary?(shatter?88.f:56.f):(thunder?44.f:28.f);
            driveHit(slot,i,amount,assist.element,centre);
        }
    }

    void cascadeSpark(int slot,CascadeRun& run,float damage) {
        const auto targets=cascadeTargets<1>(run.point,7.f,[&](const Enemy& e){
            const auto end=run.struck.begin()+run.hits;
            return std::find(run.struck.begin(),end,e.id)==end;
        });
        if(!targets.count)return;
        const int i=targets.index[0];
        const auto& e=s.enemies[i];
        const auto from=run.point;
        run.point=e.pos;
        run.struck[run.hits++]=e.id;
        trigger(slot,Reaction::SparkRun,from,e.pos,e.id);
        driveHit(slot,i,damage,Element::Arc,from);
    }
    void cascadeFire(int slot,const CascadeRun& run) {
        trigger(slot,Reaction::Fireburst,run.point,run.point,run.struck[run.hits-1]);
        // Three ignitions alone cannot pay for another four-kill discharge.
        const auto targets=cascadeTargets<3>(run.point,3.2f,[](const Enemy&){return true;});
        for(int n=0;n<targets.count;++n) {
            const int i=targets.index[n];
            driveHit(slot,i,28.f,Element::Fire,run.point);
            if(s.enemies[i].hp>0)ignite(i,slot,run.point);
        }
    }
    void cascadeRift(int slot,const CascadeRun& run) {
        trigger(slot,Reaction::GravityRift,run.point,run.point,run.struck[run.hits-1]);
        // A live warning always keeps its landing point. Heavy bodies also
        // stay planted. Do not spend a pull on bodies already in the core.
        const auto targets=cascadeTargets<6>(run.point,5.4f,[&](const Enemy& e){
            return lengthSq(e.pos-run.point)>squared(.75f) && e.radius<.9f &&
                e.kind!=EnemyKind::Boss && e.kind!=EnemyKind::Elite &&
                e.kind!=EnemyKind::Brute && e.kind!=EnemyKind::Warden && e.kind!=EnemyKind::Breaker &&
                e.action!=EnemyAction::Windup && e.action!=EnemyAction::Strike;
        });
        for(int n=0;n<targets.count;++n) {
            auto& e=s.enemies[targets.index[n]];
            e.pos=map.move(e.pos,limit((run.point-e.pos)*.6f,2.6f),e.radius);
        }
    }

    void cascadeStep(int slot) {
        auto& seat=cascades[slot];
        auto& run=seat.run;
        if(!s.remaining || !s.players[slot].reactor) {
            seat.queued=0;
            run={};
            return;
        }
        if(!run.tier) {
            if(!seat.queued)return;
            run.point=seat.starts[0];
            if(--seat.queued)seat.starts[0]=seat.starts[1];
            run.tier=s.players[slot].reactor;
        }
        // One beat per seat per tick. Each hop resolves from the actual last
        // impact, never a target index from an earlier simulation frame.
        switch(run.age++) {
        case 0:
            cascadeSpark(slot,run,40.f);
            // Another four kills in the same volley can supply a fallback
            // if the first impact was empty. Only a real spark starts recovery.
            if(!run.hits)run={};
            else {seat.queued=0;seat.recovery=150;}
            break;
        case 4: cascadeSpark(slot,run,32.f);break;
        case 9: if(run.tier>=2)cascadeFire(slot,run);break;
        case 15:if(run.tier>=3)cascadeRift(slot,run);break;
        case 19:case 23:if(run.tier>=3)cascadeSpark(slot,run,26.f);break;
        case 29:run={};break;
        }
    }
    void updateCascades() {
        if(s.phase!=RunPhase::Combat)return;
        if(!s.remaining)cascadeMarkCount=0;
        for(int n=cascadeMarkCount-1;n>=0;--n) {
            const auto& m=cascadeMarks[n];
            if(s.tick-m.tick>90u || !living(s.players[m.slot]))
                cascadeMarks[n]=cascadeMarks[--cascadeMarkCount];
        }
        resolvingCascades=true;
        for(int slot=0;slot<MaxPlayers;++slot) {
            auto& seat=cascades[slot];
            if(!living(s.players[slot])){seat={};continue;}
            if(seat.assistCd)--seat.assistCd;
            if(seat.recovery)--seat.recovery;
            if(seat.assist.ally>=0) {
                cascadeTeamHit(slot,seat.assist);
                seat.assist={};
            }
        }
        for(int slot=0;slot<MaxPlayers;++slot)
            if(cascades[slot].queued || cascades[slot].run.tier)cascadeStep(slot);
        resolvingCascades=false;
    }
