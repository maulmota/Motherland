    // Private decisions only. Each locked attack is a set of ordinary fields,
    // so a late joiner needs neither this memory nor a history of triggers.
    struct StolenMove {
        Diver diver{};
        Element element{};
        bool power{}, scatter{};
    };
    struct TyrantMemory {
        StolenMove last{};
        std::uint32_t copiedFrom{}, altar{}, preview{}, called{};
        std::array<std::uint32_t,4> offerings{};
        Vec2 origin{};
        int previewTicks{}, previewRoom{};
        Element release{};
        float strike{};
    } tyrant;

    bool isTyrant(const Enemy& e) const {
        return e.kind==EnemyKind::Boss && e.bossForm==BossForm::Guardian &&
               s.tyrant!=Tyrant::None && s.bossForm==BossForm::Guardian && bossFight(s);
    }

    static StolenMove stealMove(const Player& p) {
        const bool finisher=p.action==Action::Attack && p.combo==(p.diver==Diver::Rook ? 1 : 2);
        return {p.diver,p.element,p.action==Action::Cast || finisher,
                p.diver==Diver::Sable && p.alternate};
    }

    static Vec2 raisedLeg(const Enemy& e) {
        const Vec2 f=dir(e.yaw);
        return Vec2{-f.z,f.x}*(e.pattern==0 ? 1.f : -1.f);
    }

    void tyrantHit(Enemy& e,int slot) {
        if (!isTyrant(e)) return;
        const auto& p=s.players[slot];
        if (!living(p)) return;
        if (s.tyrant==Tyrant::Mimic) {
            // Copy a resolved contact, never a button press or a cue. Further
            // hits during a windup can only supply the following attack.
            tyrant.last=stealMove(p);
            tyrant.copiedFrom=e.id;
        } else if (s.tyrant==Tyrant::Engine && e.action==EnemyAction::Windup) {
            const Vec2 side=raisedLeg(e);
            if (dot(side,normalized(p.pos-e.pos))<=.45f || !map.clearSegment(e.pos,p.pos)) return;
            const Vec2 joint=e.pos+side*1.62f+dir(e.yaw)*.55f;
            cancelTelegraph(e.id);
            pose(e,EnemyAction::Recover,1.75f);
            trigger(slot,Reaction::Tyrant,p.pos,joint,e.id);
            event(EventKind::Blast,Element::Fire,joint,joint,1.2f,-1,e.id);
        }
    }

    // A ritual only owns the pups it actually called. The array can compact
    // or a threshold can interrupt it without sacrificing unrelated enemies.
    void endOffering(std::uint32_t owner) {
        if (owner!=tyrant.altar) return;
        tyrant.altar=0;
        tyrant.offerings={};
    }

    void callOffering(Enemy& e,int count) {
        tyrant.altar=e.id;
        tyrant.origin=e.pos;
        tyrant.called=s.tick;
        tyrant.offerings={};
        const Vec2 f=dir(e.yaw), side{-f.z,f.x};
        for (int n=0;n<count && n<int(tyrant.offerings.size());++n) {
            const Vec2 post=e.pos+side*((n&1)?-3.6f:3.6f)+f*(n<2 ? 2.6f : -2.6f);
            const int row=s.enemyCount;
            if (!placeEnemy(EnemyKind::Hound,post,0,0,true,false)) break;
            const auto& pup=s.enemies[row];
            brain[row].ready=1.70f;
            tyrant.offerings[n]=pup.id;
            if (!n) {
                e.target=pup.pos;
                e.yaw=yaw(e.target-e.pos);
            }
        }
        if (!tyrant.offerings[0]) endOffering(e.id);
    }

    bool offered(const Enemy& pup) const {
        const auto& marked=tyrant.offerings;
        return pup.id && pup.hp>0 && swarm(pup) &&
               std::find(marked.begin(),marked.end(),pup.id)!=marked.end();
    }

    void checkOffering() {
        for (int i=0;i<s.enemyCount;++i) if (offered(s.enemies[i])) return;
        // Show the earned safe opening immediately when the last pup falls.
        cancelTelegraph(tyrant.altar);
        for (int i=0;i<s.enemyCount;++i) {
            auto& e=s.enemies[i];
            if (e.id==tyrant.altar && e.hp>0 && e.action==EnemyAction::Windup)
                pose(e,EnemyAction::Recover,1.75f);
        }
        endOffering(tyrant.altar);
    }

    int feedProphet(std::uint32_t owner,Vec2 centre) {
        if (tyrant.altar!=owner) return 0;
        const int slot=firstLiving();
        int eaten=0;
        for (int i=0;i<s.enemyCount;++i) {
            auto& pup=s.enemies[i];
            if (!offered(pup) || !map.clearSegment(pup.pos,centre)) continue;
            if (slot>=0) trigger(slot,Reaction::Tyrant,pup.pos,centre,owner);
            // A sacrifice neither pays a kill nor rolls a drop.
            cancelTelegraph(pup.id);
            pup.hp=0;
            pup.target=centre;
            pose(pup,EnemyAction::Dead,.38f);
            --s.remaining;
            ++eaten;
        }
        endOffering(owner);
        if (!eaten) cancelTelegraph(owner);
        return eaten;
    }

    // Each line is built outwards from a visible point. Clip each half to
    // cover separately, including offset lanes at a street corner.
    void tyrantLane(const Enemy& e,Vec2 mark,Vec2 at,Vec2 axis,float back,float front,
                    Element element,float width,float time,float damage) {
        if (!map.clearSegment(mark,at,.02f)) return;
        const Vec2 a=at-axis*shotLength(map,at,-axis,back);
        const Vec2 b=at+axis*shotLength(map,at,axis,front);
        if (lengthSq(b-a)>.01f && map.clearSegment(a,b))
            field(HazardKind::Beam,element,a,b,width,time,damage,e.id);
    }

    void tyrantStamp(const Enemy& e,Vec2 mark,Vec2 at,Element element,
                     float radius,float time,float damage) {
        if (map.clearSegment(mark,at,.02f))
            field(HazardKind::Slam,element,at,at,radius,time,damage,e.id);
    }

    // Try short steps and a sustained walk. In a rolling sweep it is safe
    // to cross a lane after its impact, even though the whole board was lit.
    bool tyrantExits(const Enemy& e,int first,bool preview) const {
        auto safe=[&](Vec2 start,Vec2 axis,float reach) {
            for (int i=first;i<s.hazardCount;++i) {
                const auto& h=s.hazards[i];
                // Allow .4 seconds to react and use less than Rook's pace.
                const Vec2 at=start+axis*std::min(reach,(h.duration-.4f)*5.4f);
                if (segmentDistanceSq(at,h.pos,h.to)<=squared(h.radius+playerRadius+.08f)) return false;
            }
            return true;
        };
        for (const auto& p:s.players) {
            if (!living(p) || safe(p.pos,{},0)) continue;
            bool exit=false;
            const float gap=std::min(dist(e.pos,p.pos),e.radius+.52f)-.01f;
            for (int n=0;n<16 && !exit;++n) {
                const Vec2 axis=dir(e.yaw+float(n)*pi/8.f);
                for (const float reach:{1.6f,3.25f,5.5f,7.75f,10.f}) {
                    const Vec2 to=p.pos+axis*reach;
                    if (!safe(p.pos,axis,reach) || !map.clearSegment(p.pos,to,playerRadius)) continue;
                    if (!preview && segmentDistanceSq(e.pos,p.pos,to)<squared(gap)) continue;
                    exit=true;
                    break;
                }
            }
            if (!exit) return false;
        }
        return true;
    }

    void stolenAttack(const Enemy& e,Vec2 mark,StolenMove copy,int extra,float windup,float damage) {
        const Vec2 f=dir(e.yaw), side{-f.z,f.x};
        const int beats=std::min(4,1+extra+int(copy.power));
        for (int n=0;n<beats;++n) {
            const float time=windup+.30f*n;
            const float flank=n&1 ? 1.f : -1.f;
            if (copy.diver==Diver::Vesper) {
                // A pair of crossing cuts, then a finisher on the old mark.
                if (n==2) tyrantStamp(e,mark,mark,copy.element,1.7f,time,damage);
                else tyrantLane(e,mark,mark,dir(e.yaw+flank*.89f),3.3f,3.3f,
                                copy.element,copy.power?.76f:.52f,time,damage);
            } else if (copy.diver==Diver::Rook) {
                tyrantStamp(e,mark,mark+f*(2.9f*n),copy.element,copy.power?2.f:1.72f,time,damage);
            } else {
                const int offset=(n+1)/2;
                const Vec2 ray=copy.scatter ? dir(e.yaw+flank*.36f*offset) : f;
                const Vec2 from=e.pos+(copy.scatter ? Vec2{} : side*(flank*2.15f*offset));
                tyrantLane(e,e.pos,from,ray,0,15.f,copy.element,copy.power?.74f:.48f,time,damage);
            }
        }
    }

    // No part of the strike is targeted again after this call. The brief
    // street appearance uses the same geometry with a smaller damage budget.
    void markTyrant(Enemy& e,int slot,int turn,bool preview) {
        const auto& p=s.players[slot];
        const Vec2 mark=p.pos;
        e.target=mark;
        e.yaw=yaw(mark-e.pos);
        const Vec2 f=dir(e.yaw), side{-f.z,f.x};
        const int first=s.hazardCount;
        const int extra=preview ? 0 : e.stage+int(s.siege);
        const float cap=preview ? 11.f : s.siege ? 27.f : 23.f;
        const float damage=std::min(preview ? 6.f : s.siege ? 17.f : 14.f,
                                    cap/districtDamage(s.depth,s.difficulty));
        float windup=1.15f;
        Element element=Element::Fire;
        switch (s.tyrant) {
        case Tyrant::Engine: {
            windup=1.35f;
            e.pattern=(turn+e.stage)&1 ? 3 : 0;
            const int steps=preview ? 2 : 1+extra;
            for (int n=0;n<steps;++n) {
                const Vec2 step=mark+f*(2.9f*n)-raisedLeg(e)*(n&1 ? 1.5f : 0.f);
                tyrantStamp(e,mark,step,element,1.86f,windup+.30f*n,damage);
            }
            break;
        }
        case Tyrant::Prophet: {
            element=Element::Corruption;
            e.pattern=0;
            if (!turn) {
                // One feeding per health band. Killing the offerings before
                // the release cancels both the heal and its single impact.
                callOffering(e,preview ? 1 : 2+extra);
                if (tyrant.altar==e.id) { e.pattern=3; windup=1.55f; }
            }
            tyrantStamp(e,mark,mark,element,1.84f,windup,damage);
            if (e.pattern==0) {
                const Vec2 across=turn&1 ? side : f;
                for (int n=0;n<=extra;++n) {
                    const float sign=n&1 ? -1.f : 1.f;
                    const Vec2 at=mark+across*(sign*3.35f*(1+n/2));
                    tyrantStamp(e,mark,at,element,1.6f,windup+.30f*(1+n/2),damage);
                }
            }
            break;
        }
        case Tyrant::Queen: {
            if (e.stage==1 && !turn) {
                e.pattern=2;
                tyrantStamp(e,mark,mark,element,1.96f,windup,damage);
                break;
            }
            e.pattern=(turn+e.stage)&1 ? 3 : 0;
            element=Element::Arc;
            const int lanes=3+extra;
            for (int n=0;n<lanes;++n) {
                const float shift=float(lanes/2-n)*(e.pattern==0 ? 2.15f : -2.15f);
                tyrantLane(e,mark,mark+side*shift,f,9.f,9.f,element,.63f,windup+.30f*n,damage);
            }
            break;
        }
        case Tyrant::Mimic: {
            const auto copy=tyrant.copiedFrom==e.id ? tyrant.last : stealMove(p);
            element=copy.element;
            e.pattern=copy.diver==Diver::Vesper ? 0 : copy.diver==Diver::Rook ? 2 : 3;
            stolenAttack(e,mark,copy,extra,windup,damage);
            break;
        }
        default: return;
        }
        if (s.hazardCount==first || !tyrantExits(e,first,preview)) {
            // Tight alleys cannot support a broad sweep. Replace the whole
            // unpublished batch with a single small, equally slow tell.
            s.hazardCount=first;
            tyrantStamp(e,mark,mark,element,1.15f,windup,damage);
            if (!tyrantExits(e,first,preview)) s.hazardCount=first;
        }
        if (!preview) {
            tyrant.release=element;
            tyrant.strike=.15f;
            for (int i=first;i<s.hazardCount;++i)
                tyrant.strike=std::max(tyrant.strike,s.hazards[i].duration-windup+.15f);
            pose(e,EnemyAction::Windup,windup);
        }
        trigger(slot,Reaction::Tyrant,e.pos,e.target,e.id);
    }

    bool startTyrant(int index,int slot) {
        if (s.hazardCount>MaxHazards-6) return false;
        auto& ai=brain[index];
        ai.shove={};
        markTyrant(s.enemies[index],slot,ai.turns++,false);
        return true;
    }

    void releaseTyrant(Enemy& e) {
        if (s.tyrant==Tyrant::Prophet && e.pattern==3) {
            const int count=feedProphet(e.id,e.pos);
            if (!count) {
                pose(e,EnemyAction::Recover,1.75f);
                return;
            }
            const float ceiling=e.maxHp*float(3-e.stage)/3.f;
            e.hp=std::min(ceiling,e.hp+e.maxHp*(.015f*count));
        }
        pose(e,EnemyAction::Strike,tyrant.strike);
        event(EventKind::EnemyAttack,tyrant.release,e.pos,e.target,float(e.pattern),-1,e.id);
    }

    void updateTyrants() {
        if (s.tyrant==Tyrant::None || s.bossForm!=BossForm::Guardian || s.grid.raid) return;
        if (tyrant.altar) checkOffering();
        // A street contract can consume the entire third room. In that
        // case use the next room and grant a fresh second of breathing room.
        if (s.room!=2 && s.room!=3) return;
        if (tyrant.preview) {
            if (tyrant.altar==tyrant.preview && s.tick-tyrant.called>=93u)
                feedProphet(tyrant.preview,tyrant.origin);
            return;
        }
        if (tyrant.previewRoom!=s.room) { tyrant.previewRoom=s.room; tyrant.previewTicks=0; }
        const int slot=firstLiving();
        if (slot<0 || !s.remaining || ++tyrant.previewTicks<60 || s.hazardCount>MaxHazards-6 ||
            s.street.phase==StreetPhase::Warning || s.street.phase==StreetPhase::Active) return;
        // No boss body or extra wave ticket. Keep the warning near the
        // party, even when the lead has drawn the pack onto the road.
        const Vec2 mark=s.players[slot].pos;
        Vec2 axis=normalized(map.rooms[s.room].center-mark);
        if (lengthSq(axis)<.01f) axis=dir(s.players[slot].yaw);
        Enemy echo{};
        echo.id=tyrant.preview=++sequence;
        echo.pos=mark+axis*shotLength(map,mark,axis,6.f);
        markTyrant(echo,slot,0,true);
    }
