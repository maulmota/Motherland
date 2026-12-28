#include "mote_magic.inl"

    void cast(int slot) {
        Player& p = s.players[slot];
        const Element elem = p.element;
        const bool lightning = elem==Element::Arc;
        const bool fire = elem==Element::Fire;
        const Vec2 aim = castTarget(p);
        const float radius = lightning ? 5.2f : fire ? 3.9f : 4.7f;
        const float boost = 1.f+boonFraction(p,Boon::HighVoltage);
        const float damage = (lightning ? 69.0f : fire ? 55.0f : 38.0f)*boost;
        event(EventKind::Cast,elem,p.pos,aim,radius,slot);
        event(EventKind::Blast,elem,p.pos,aim,radius,slot);
        for (int i=0; i<s.enemyCount; ++i) {
            const Enemy& e = s.enemies[i];
            if (e.hp<=0 || lengthSq(aim-e.pos)>squared(radius+e.radius) || !map.clearSegment(aim,e.pos)) continue;
            const int start = s.eventCount;
            if (lightning) event(EventKind::Chain,elem,aim,e.pos,damage,slot,e.id);
            hit(i,slot,damage,elem,aim,lightning ? 0.64f : 0.24f,fire ? 4.5f : 0);
            limitContacts(start);
        }
        if (fire) field(HazardKind::Fire,elem,aim,aim,radius,3,8*boost,0,slot);
        if (elem==Element::Corruption) field(HazardKind::Corruption,elem,aim,aim,radius,3.6f,6*boost,0,slot);
    }

    // Weapon traces are straight. The movement solver slides along walls,
    // which would let a shot or a piston impact turn around a corner.
    float strikeDamage(int slot, float base) const {
        const auto& p=s.players[slot];
        const float counter=motor[slot].boosted ? boonFraction(p,Boon::Counterpulse) : 0.f;
        return base*(1.f+boonFraction(p,Boon::Teeth))*(1.f+counter);
    }

    // Each hero resolves in turn. Share one allowance across their direct
    // hits, elemental procs and aftershocks this step. Keep all deaths and
    // attack cues, reducing only repeated contact effects in dense packs.
    int contactsLeft{};
    void limitContacts(int first) {
        int kept = first;
        for (int i=first; i<s.eventCount; ++i) {
            if (s.events[i].kind!=EventKind::Kill) {
                if (contactsLeft<=0) continue;
                --contactsLeft;
            }
            if (kept!=i) s.events[kept] = s.events[i];
            ++kept;
        }
        s.eventCount = kept;
    }

    void aftershock(int slot, Vec2 origin, float radius, float damage) {
        const Player& p = s.players[slot];
        const float wave = damage*boonFraction(p,Boon::Aftershock);
        event(EventKind::Blast,p.element,origin,origin,radius,slot);
        for (int i=0; i<s.enemyCount; ++i) {
            const Enemy& e = s.enemies[i];
            if (e.hp>0 && lengthSq(e.pos-origin)<squared(radius+e.radius) && map.clearSegment(origin,e.pos)) {
                const int start = s.eventCount;
                hit(i,slot,wave,p.element,origin,.18f,5.f);
                limitContacts(start);
            }
        }
    }

    void piston(int slot, bool power) {
        Player& p = s.players[slot];
        const Vec2 axis = dir(p.yaw);
        const Vec2 centre = p.pos + axis*shotLength(map,p.pos,axis,2.05f);
        const unsigned pressure = power ? std::exchange(p.charge,std::uint8_t{}) : 0;
        const float radius = power ? 3.55f+.65f*float(pressure)
                                   : 2.8f+.5f*(p.reach-diverReach(p.diver));
        const float boost = 1.f+boonFraction(p,Boon::HighVoltage);
        const float damage = power ? (90.f+31.f*float(pressure))*boost
                                   : strikeDamage(slot,p.alternate ? 69.6f : 87.f);
        const auto brace = pressure ? masteryMark(slot,centre) : 0u;
        const int bat = mutationBat(slot,centre,pressure);
        // Scrap carries this Rupture. Only the landing can emit its quake.
        if (bat>=0) {
            if (brace) masteryPress(slot,brace);
            mutationRupture(slot,centre,pressure,bat);
            return;
        }
        event(EventKind::Quake,p.element,p.pos,centre,radius,slot,power ? 1+pressure : 0);
        bool struck = false;
        for (int i=0; i<s.enemyCount; ++i) {
            const Enemy& e = s.enemies[i];
            if (e.hp<=0 || lengthSq(e.pos-centre)>squared(radius+e.radius)
                || !map.clearSegment(centre,e.pos)) continue;
            const int start = s.eventCount;
            if (power) hit(i,slot,damage,p.element,centre,.68f,p.element==Element::Corruption ? 0.f : 10.f);
            else primaryContact(slot,i,damage,centre,.36f,6.f);
            if (!power && p.alternate && p.element!=Element::Fire && e.hp>0) ignite(i,slot,centre);
            if (!struck && p.element==Element::Arc) arc(i,slot,damage*.49f);
            limitContacts(start);
            if (!power) heal(p,0,7.5f);
            struck = true;
        }
        if (power) {
            if(brace)masteryPress(slot,brace);
            mutationRupture(slot,centre,pressure,bat);
            if (p.element==Element::Fire)
                field(HazardKind::Fire,p.element,centre,centre,radius,3.f,8.f*boost,0,slot);
            if (p.element==Element::Corruption)
                field(HazardKind::Corruption,p.element,centre,centre,radius,3.6f,6.f*boost,0,slot);
        } else {
            if (struck && p.charge<3) ++p.charge;
            if (has(p,Boon::Aftershock)) aftershock(slot,centre,radius+1.4f,damage);
        }
    }

    void scatter(int slot) {
        Player& p = s.players[slot];
        const bool finisher = p.combo==2;
        const float aim = scatterHeading(s,map,p);
        const float pellet = strikeDamage(slot,finisher ? 26.f : 15.f);
        Player shot = p;
        shot.reach -= 4.f;
        std::array<int,MaxEnemies> pellets{};
        int first = -1;
        float nearest = std::numeric_limits<float>::max();
        Vec2 end{};
        // Sample all three rays before applying damage. Killing the front
        // target with one pellet cannot open the same volley to the next.
        // The centre rail is last so the displayed recoil follows the shot.
        for (int side : {-1,1,0}) {
            shot.yaw = aim + float(side)*12*rad;
            const RailTrace trace = traceRail(s,map,shot,false,finisher,0);
            end = trace.target;
            event(EventKind::Rail,p.element,p.pos,end,finisher ? 1.f : 0.f,slot,
                  trace.count ? s.enemies[trace.line[0].index].id : 0);
            for (int n=0; n<trace.count; ++n) {
                const auto contact = trace.line[n];
                ++pellets[contact.index];
                if (contact.entry<nearest) {
                    nearest = contact.entry;
                    first = contact.index;
                }
                if (!finisher) break;
            }
        }
        contactsLeft -= 3;
        for (int i=0; i<s.enemyCount; ++i) {
            if (!pellets[i] || s.enemies[i].hp<=0) continue;
            const int start = s.eventCount;
            primaryContact(slot,i,pellet*float(pellets[i]),p.pos,
                           finisher ? .24f : .08f,finisher ? 4.5f : 1.8f,i==first);
            heal(p,0,finisher ? 7.5f : 5.f);
            if (p.charge<3) ++p.charge;
            limitContacts(start);
        }
        if (first>=0 && p.element==Element::Arc) {
            const int start = s.eventCount;
            arc(first,slot,pellet*float(pellets[first])*.49f);
            limitContacts(start);
        }
        if (finisher && has(p,Boon::Aftershock))
            aftershock(slot,first>=0 ? s.enemies[first].pos : end,3.25f,strikeDamage(slot,49.f));
        if (finisher) mutationScatter(slot,first,end,pellets);
    }

    void rail(int slot, bool power) {
        Player& p = s.players[slot];
        if (!power && p.alternate) { scatter(slot); return; }
        const bool finisher = !power && p.combo==2;
        const bool pierce = power || finisher;
        const unsigned cells = power ? std::exchange(p.charge,std::uint8_t{}) : 0;
        const float damage = power ? (78.f+25.f*float(cells))*(1.f+boonFraction(p,Boon::HighVoltage))
                                   : strikeDamage(slot,finisher ? 49.f : 28.f);
        const auto trace = traceRail(s,map,p,power,finisher,cells);
        const int count = trace.count;
        const auto& line = trace.line;
        const auto target = trace.target;
        const Enemy* first = count ? &s.enemies[line[0].index] : nullptr;
        event(EventKind::Rail,p.element,p.pos,target,power ? 2.f+float(cells) : finisher ? 1.f : 0.f,
              slot,first ? first->id : 0);
        for (int n=0; n<count; ++n) {
            const int i = line[n].index;
            if (s.enemies[i].hp<=0) continue;
            const int start = s.eventCount;
            if (power) hit(i,slot,damage,p.element,p.pos,.52f,9.f);
            else {
                primaryContact(slot,i,damage,p.pos,finisher ? .24f : .08f,finisher ? 4.5f : 1.8f,n==0);
                heal(p,0,finisher ? 7.5f : 5.f);
                if (p.charge<3) ++p.charge;
            }
            if (!n && p.element==Element::Arc) arc(i,slot,damage*.49f);
            limitContacts(start);
            if (!pierce) break;
        }
        if (finisher && has(p,Boon::Aftershock))
            aftershock(slot,first ? first->pos : target,3.25f,damage);
        if (finisher) mutationRail(slot,trace);
    }

    void blade(int slot, float before) {
        Player& p = s.players[slot];
        Motor& m = motor[slot];
        const bool hammer = p.diver==Diver::Rook;
        const Cut& cut = hammer ? hammerSweep : cuts[p.combo];
        const float start = diverAttackPhase(p.diver,p.combo);
        const float end = diverAttackEnd(p.diver,p.combo);
        if (before>=end || p.phase<start) return;
        const float first = cut.angle(before,start,end);
        const float last = cut.angle(p.phase,start,end);
        const float middle = (first+last)*0.5f;
        const float half = std::abs(last-first)*0.5f;
        const bool finisher = p.combo==2;
        const float damage = strikeDamage(slot,cut.damage*(p.alternate ? .8f : 1.f));
        for (int i=0; i<s.enemyCount; ++i) {
            const Enemy& e = s.enemies[i];
            if (e.hp<=0 || brain[i].struck[slot]==m.cutId) continue;
            const Vec2 delta = e.pos-p.pos;
            const float d2 = lengthSq(delta);
            if (d2>squared(p.reach+e.radius)) continue;
            // Test the entire angular interval swept *this tick*, not a single
            // ray. A target touched on adjacent ticks still takes one hit.
            const float width = e.radius+(hammer ? .35f : .15f);
            if (d2>width*width) {
                const float padding = std::asin(unit(width/std::sqrt(d2)));
                if (std::abs(shortTurn(yaw(delta)-p.yaw-middle))>half+padding) continue;
            }
            if (!map.clearSegment(p.pos,e.pos)) continue;
            brain[i].struck[slot] = m.cutId;
            if (hammer) {
                if (!m.pressurized && p.charge<3) ++p.charge;
                m.pressurized = true;
            } else m.weave |= 1u<<unsigned(p.element);
            const float stun = hammer ? .30f : finisher ? .25f : .11f;
            const float life = e.hp;
            const int contact = s.eventCount;
            primaryContact(slot,i,damage,p.pos,stun,hammer ? 5.f : finisher ? 8.f : 3.1f);
            heal(p,0,finisher ? 7.5f : 5.0f);
            if (p.alternate && hammer && p.element!=Element::Fire && e.hp>0) ignite(i,slot,p.pos);
            if (!m.linked) {
                m.linked = true;
                if (p.alternate && !hammer) {
                    const float stolen = std::min(2.f,life-e.hp);
                    heal(p,stolen);
                    if (p.element!=Element::Corruption)
                        event(EventKind::Corrupt,Element::Corruption,p.pos,e.pos,stolen,slot,e.id);
                }
                if (p.element==Element::Arc) arc(i,slot,damage*.49f);
            }
            limitContacts(contact);
        }
        if(!hammer && finisher)mutationBlade(slot,before);
        if(!hammer && finisher && p.phase>=end)cadence(slot);
        // Only actual blade contact records an element. Changing the switch
        // three times on a single cut, or missing a cut, earns no burst.
        if (finisher && p.phase>=end && m.weave==7) {
            const float radius = p.reach+2.3f;
            heal(p,0,20);
            for (int n=0; n<3; ++n)
                event(EventKind::Blast,Element(n),p.pos,p.pos,radius*(1.0f-0.20f*float(n)),slot);
            for (int i=0; i<s.enemyCount; ++i) {
                const Enemy& e = s.enemies[i];
                if (e.hp>0 && lengthSq(e.pos-p.pos)<=squared(radius+e.radius) && map.clearSegment(p.pos,e.pos)) {
                    const int contact = s.eventCount;
                    hit(i,slot,48,Element::Arc,p.pos,0.34f,7.5f);
                    limitContacts(contact);
                }
            }
        }
        if (finisher && p.phase>=end && has(p,Boon::Aftershock))
            aftershock(slot,p.pos,p.reach+1.4f,damage);
    }

    // Fault Line keeps the point and direction of release. Recovery can be
    // cancelled into a dash or another power without moving the later blows.
    struct FaultLine {
        Vec2 from{}, axis{};
        Element element{};
        float reach{}, siphon{};
        std::uint32_t born{};
    };
    std::array<FaultLine,MaxPlayers> faults{};

    void quakeStep(int slot) {
        FaultLine& line = faults[slot];
        Motor& m = motor[slot];
        const auto age = s.tick-line.born;
        // A replacement or returning fighter starts with a fresh motor.
        if (!m.cutId || !living(s.players[slot]) || age>12) { line = {}; return; }
        if (age%6!=0) return;
        const float along = std::min(line.reach,2.f+.5f*float(age));
        const Vec2 centre = line.from+line.axis*along;
        constexpr float radius = 2.25f;
        event(EventKind::Quake,line.element,line.from,centre,radius,slot,4);
        // Late strikes share the original Corruption allowance. They can't
        // refund meter or spend a subsequent dash's life-steal allowance.
        const bool casting = std::exchange(m.overdrive,true);
        const float saved = std::exchange(m.siphon,line.siphon);
        for (int i=0; i<s.enemyCount; ++i) {
            const Enemy& e = s.enemies[i];
            const float depth = dot(e.pos-line.from,line.axis);
            if (e.hp<=0 || depth<0 || depth>line.reach+e.radius ||
                lengthSq(e.pos-centre)>squared(radius+e.radius) ||
                !map.clearSegment(line.from,e.pos) || !map.clearSegment(centre,e.pos)) continue;
            const int start = s.eventCount;
            hit(i,slot,166.f,line.element,centre,.85f,6.f);
            limitContacts(start);
        }
        line.siphon = std::exchange(m.siphon,saved);
        m.overdrive = casting;
        // At a wall the final impact lands on the near face just once.
        if (along+radius>=line.reach) line = {};
    }

    void railStorm(int slot, float reach) {
        const Player& p = s.players[slot];
        const bool radial = p.altUltimate();
        const int lanes = radial ? 12 : 3;
        const Vec2 axis = dir(p.yaw);
        const Vec2 right{-axis.z,axis.x};
        Player shot = p;
        shot.reach = reach-2.f; // traceRail adds 2 m to a powered shot.
        std::array<float,MaxEnemies> damage{};
        for (int n=1; n<=lanes; ++n) {
            const int lane = n%lanes; // keep the centre ray last for recoil
            if (radial) shot.yaw = p.yaw+float(lane)*2*pi/float(lanes);
            else {
                shot.pos = p.pos+right*(lane==1 ? -1.65f : lane==2 ? 1.65f : 0.f);
                if (!map.clearSegment(p.pos,shot.pos)) continue;
            }
            const auto trace = traceRail(s,map,shot,true,false,radial ? 1 : 2);
            std::uint32_t first = 0;
            for (int j=0; j<trace.count; ++j) {
                const int i = trace.line[j].index;
                if (!radial && lane && !map.clearSegment(p.pos,s.enemies[i].pos)) continue;
                if (!first) first = s.enemies[i].id;
                float& amount = damage[i];
                amount = std::max(amount,radial ? 172.f : lane ? 185.f : 245.f);
            }
            event(EventKind::Rail,p.element,shot.pos,trace.target,radial ? 3.f : 5.f,slot,first);
        }
        // The muzzle and the Choir can span many rays. Each body takes the
        // strongest rail that reached it, with a single elemental proc.
        contactsLeft -= lanes;
        for (int i=0; i<s.enemyCount; ++i) {
            if (damage[i]<=0) continue;
            const int start = s.eventCount;
            hit(i,slot,damage[i],p.element,p.pos,.62f,9.f);
            limitContacts(start);
        }
    }

    void ultimate(int slot) {
        const Player& p = s.players[slot];
        const Vec2 axis = dir(p.yaw);
        const auto announce = [&](Vec2 to, float size) {
            event(EventKind::Ultimate,p.element,p.pos,to,size,slot,2u*unsigned(p.diver)+unsigned(p.altUltimate()));
        };
        if (p.diver==Diver::Sable) {
            const float range = (p.altUltimate() ? 9.f : 16.f)+(p.reach-diverReach(p.diver));
            const float reach = p.altUltimate() ? range : shotLength(map,p.pos,axis,range);
            announce(p.altUltimate() ? p.pos : p.pos+axis*reach,reach);
            railStorm(slot,range);
            return;
        }
        if (p.diver==Diver::Rook && !p.altUltimate()) {
            const float reach = shotLength(map,p.pos,axis,8.f);
            announce(p.pos+axis*reach,reach);
            ++motor[slot].cutId;
            faults[slot] = {p.pos,axis,p.element,reach,motor[slot].siphon,s.tick};
            quakeStep(slot);
            return;
        }

        const bool meltdown = p.diver==Diver::Rook;
        const bool undertow = !meltdown && p.altUltimate();
        const Element element = meltdown ? Element::Fire : undertow ? Element::Corruption : Element::Arc;
        const float radius = meltdown ? 7.f : undertow ? 7.2f : 8.5f;
        const float damage = meltdown ? 148.f : undertow ? 86.f : 156.f;
        const Vec2 centre = undertow ? p.pos+axis*shotLength(map,p.pos,axis,2.6f) : p.pos;
        announce(centre,radius);
        event(EventKind::Blast,element,p.pos,centre,radius,slot);
        for (int i=0; i<s.enemyCount; ++i) {
            const Enemy& e = s.enemies[i];
            if (e.hp<=0 || lengthSq(e.pos-centre)>squared(radius+e.radius)
                || !map.clearSegment(centre,e.pos)) continue;
            const int start = s.eventCount;
            if (element==Element::Arc) event(EventKind::Chain,element,centre,e.pos,damage,slot,e.id);
            hit(i,slot,damage,element,centre,undertow ? .45f : .9f,meltdown ? 5.f : 0.f);
            limitContacts(start);
        }
        if (undertow) field(HazardKind::Corruption,element,centre,centre,radius,4.05f,11.f,0,slot);
        if (meltdown) field(HazardKind::Fire,element,centre,centre,radius,3.15f,12.f,0,slot);
    }

    void pulseTripwires(int slot) {
        int arcs = 0;
        for (int j=0; j<s.hazardCount; ++j) {
            const Hazard& h = s.hazards[j];
            const Payload& data = payload[j];
            if (data.slot!=slot || h.kind!=HazardKind::Pool || h.element!=Element::Arc
                || h.phase>=1 || (s.tick-data.born)%18!=1) continue;
            for (int i=0; i<s.enemyCount; ++i) {
                const Enemy& e = s.enemies[i];
                if (e.hp<=0 || lengthSq(h.pos-e.pos)>squared(h.radius+e.radius)
                    || !map.clearSegment(h.pos,e.pos)) continue;
                const int start = s.eventCount;
                if (arcs++<2) event(EventKind::Chain,h.element,h.pos,e.pos,data.damage,slot,e.id);
                hit(i,slot,data.damage,h.element,h.pos,0,0,false);
                limitContacts(start);
            }
        }
    }

    void beginCut(int slot, float aim) {
        Player& p = s.players[slot];
        Motor& m = motor[slot];
        p.action = Action::Attack;
        const int length = p.diver==Diver::Rook ? 2 : 3;
        p.combo = p.chain>0 ? (p.combo+1)%length : 0;
        p.phase = p.chain = 0;
        p.duration = primaryDuration(p);
        p.yaw = aim;
        m.repeating=m.attackHeld && m.requestCut<=0;
        m.priorProc=p.procMask;
        m.requestCut = 0;
        m.linked = false;
        m.pressurized = false;
        primaryStart(slot);
        m.siphon = 3.6f;
        if (p.combo==0) m.weave = 0;
        m.boosted = std::exchange(m.primed,false);
        ++m.cutId;
        if (p.diver!=Diver::Sable && p.diver!=Diver::Mote)
            event(EventKind::Swing,p.element,p.pos,p.pos+dir(p.yaw)*p.reach,float(p.combo),slot);
    }

    void beginDash(int slot, float aim, Vec2 move) {
        Player& p = s.players[slot];
        Motor& m = motor[slot];
        p.action = Action::Dash;
        // A dodge can end a live beam. No future pulse survives the dodge,
        // and its damage must be able to earn fresh ultimate charge.
        m.overdrive = p.castingUltimate = false;
        p.phase = 0;
        p.duration = diverDashTime(p.diver);
        p.invuln = std::max(p.duration+.06f,p.invuln);
        p.dashCd = dashCooldown(p);
        m.requestDash = 0;
        m.dashDir = lengthSq(move)>0.04f ? normalized(move) : dir(aim);
        p.yaw = yaw(m.dashDir);
        m.primed = has(p,Boon::Counterpulse);
        m.perfect = false;
        m.siphon = 3.0f;
        ++m.cutId;
        const float distance = diverDashDistance(p.diver);
        const Vec2 landing = p.diver==Diver::Mote ? moteBlink(map,p.pos,m.dashDir)
                                                 : map.move(p.pos,m.dashDir*distance);
        event(EventKind::Dash,p.element,p.pos,landing,distance,slot);
        dashStart(slot);
        itemDash(slot);
        mutationDash(slot);
        if (p.altMobility() && p.diver==Diver::Rook)
            field(HazardKind::Fire,Element::Fire,p.pos,p.pos,1.5f,1.8f,6.f,0,slot);
        if (p.altMobility() && p.diver==Diver::Sable && s.hazardCount<MaxHazards) {
            constexpr float lifetime = 1.65f;
            field(HazardKind::Pool,Element::Arc,p.pos,p.pos,2.1f,lifetime,7.f,0,slot);
            // Arc has its own faster pulse and no ignition. Leave the shared
            // fire/corruption pulse dormant until the pool has expired.
            payload[s.hazardCount-1].pulse = lifetime+TickDt;
            event(EventKind::Blast,Element::Arc,p.pos,p.pos,2.1f,slot);
        }
    }

    void beginCast(int slot, float aim, bool overdrive) {
        Player& p = s.players[slot];
        Motor& m = motor[slot];
        p.action = Action::Cast;
        p.phase = p.chain = 0;
        p.duration = diverCastTime(p.diver);
        m.overdrive = overdrive;
        p.castingUltimate = overdrive;
        if (overdrive) p.ultimate = 0;
        else {
            p.energy = std::max(0.0f,p.energy-diverCastCost(p.diver));
            p.castCd = powerCooldown(p);
        }
        p.yaw = aim;
        m.requestCast = 0;
        m.siphon = 8.7f;
    }

    void updateHero(int slot, const Input& input) {
        Player& p = s.players[slot];
        // Reserve one kill per body and four action cues per occupied seat.
        contactsLeft = (MaxEvents-s.enemyCount)/party-4;
        if (faults[slot].reach>0) quakeStep(slot);
        if (!p.active) return;
        Motor& m = motor[slot];
        if (p.altMobility() && p.diver==Diver::Sable) pulseTripwires(slot);
        p.hurt = countdown(p.hurt);
        p.invuln = countdown(p.invuln);
        advanceStatus(p);
        p.chain = countdown(p.chain);
        if (!living(p)) return;
        const Vec2 requested = limit(input.move,1.0f);
        const float aim = std::isfinite(input.aim) ? shortTurn(input.aim) : p.yaw;
        const bool hammer = p.diver==Diver::Rook;
        const bool rifle = p.diver==Diver::Sable;
        const bool mage = p.diver==Diver::Mote;
        const float speed = diverWalk(p.diver)*movementScale(p);
        if (input.element>=0 && input.element<=2) m.next = Element(input.element);
        else if (input.cycle) m.next = Element((int(m.next)+1)%3);
        // Buffer a deliberate new tap. Holding repeats, but releasing a
        // long hold during recovery must never launch another attack.
        m.requestCut = (input.attack && !m.attackHeld) ? 0.13f : countdown(m.requestCut);
        m.attackHeld = input.attack;
        m.requestCast = input.cast ? 0.21f : countdown(m.requestCast);
        // Positive is a queued tap, zero is armed, negative waits for button
        // release. A hold across a refill can never spend a second meter.
        const bool pressed = input.ultimate && m.requestUltimate==0;
        m.requestUltimate = pressed && p.ultimate>=100.f ? ultimateBuffer : countdown(m.requestUltimate);
        if (input.ultimate && m.requestUltimate==0) m.requestUltimate = -1.f;
        // A dash pressed during the active sweep survives to the first
        // recovery tick, including on the slower two-handed finisher.
        const float dashBuffer = hammer ? .26f : p.action==Action::Attack && p.combo==2 ? .29f : .17f;
        m.requestDash = input.dash ? dashBuffer : countdown(m.requestDash);
        const bool neutral = p.action==Action::Idle || p.action==Action::Run;
        const bool through = (p.action==Action::Attack && p.phase>=diverAttackEnd(p.diver,p.combo))
                          || (p.action==Action::Cast && p.phase>=0.55f);
        const bool cancelRepeat=m.repeating && canCancelRepeat(p) && m.requestDash>0 && p.dashCd<=0;
        if (neutral || through || cancelRepeat) {
            if (neutral) p.element = m.next;
            // Dodge can cancel recovery but never erases the contact window.
            if (m.requestDash>0 && p.dashCd<=0) {
                if(cancelRepeat){
                    const int length=hammer?2:3;
                    p.combo=(p.combo+length-1)%length;
                    p.procMask=std::uint8_t((m.priorProc&6u)|(p.procMask&1u));
                    m.repeating=false;
                }
                if (p.action==Action::Attack) p.chain = grace;
                p.element = m.next;
                beginDash(slot,aim,requested);
            } else if (m.requestUltimate>0 && p.ultimate>=100.f) {
                // A fresh primary tap wins a simultaneous press. Its active
                // window fits in the buffer, including Rook's opening sweep.
                if (neutral && m.requestCut>0) beginCut(slot,aim);
                else {
                    p.element = m.next;
                    m.requestUltimate = input.ultimate ? -1.f : 0.f;
                    beginCast(slot,aim,true);
                }
            } else if (m.requestCast>0 && p.castCd<=0 && p.energy>=diverCastCost(p.diver)) {
                p.element = m.next;
                beginCast(slot,aim,false);
            } else if (neutral && (input.attack || m.requestCut>0)) beginCut(slot,aim);
        }

        m.drive = p.action==Action::Dash ? Vec2{} : locomotion::steer(m.drive,requested);
        const Vec2 move = m.drive;
        const Vec2 before = p.pos;
        const float old = p.phase;
        const auto walk=[&](Vec2 step) {
            return separateFromChoir(map,s,map.move(p.pos,step),.225f);
        };
        // Ranged weapons track the reticle all the way to release. The heavy
        // weapons instead commit to their opening direction for each move.
        if ((rifle || mage) && (p.action==Action::Attack || p.action==Action::Cast)) p.yaw=aim;
        const Vec2 forward = dir(p.yaw);
        if (p.action==Action::Attack) {
            p.phase = advance(old,p.duration);
            const float end = diverAttackEnd(p.diver,p.combo);
            const float steer = diverSteerAttack(p.diver,p.combo,p.phase);
            if (rifle || mage) {
                p.pos = walk(move*(speed*TickDt*steer));
                if (old<end && p.phase>=end) {
                    if (mage) moteBolt(slot);
                    else rail(slot,false);
                }
            } else {
                const float travel = hammer ? (p.combo==0 ? hammerSweep.travel : .58f) : cuts[p.combo].travel;
                auto thrust = [&](float t) { return smooth((t-.07f)/(end-.07f)); };
                const float lunge = (thrust(p.phase)-thrust(old))*travel;
                p.pos = walk(forward*lunge+move*(speed*TickDt*steer));
                if (hammer && p.combo==1) {
                    if (old<end && p.phase>=end) piston(slot,false);
                } else blade(slot,old);
            }
        } else if (p.action==Action::Dash) {
            p.phase = advance(old,p.duration);
            const bool blink = mage && old<moteBlinkPhase && p.phase>=moteBlinkPhase;
            if (blink) {
                p.pos = moteBlink(map,p.pos,m.dashDir);
                if (p.altMobility()) moteArrival(slot);
            } else if (!mage) {
                const float travel = (squared(1-old)-squared(1-p.phase))*diverDashDistance(p.diver);
                p.pos = map.move(p.pos,m.dashDir*travel);
            }
            severRelay(slot,before,p.pos);
            if(p.phase>=1.f)plantWire(slot);
            if(p.phase>=1.f && linked(p.boons,Boon::Slipmine))armMine(slot);
            if (hammer && p.altMobility() && old<.4f && p.phase>=.4f && dist(before,p.pos)>.01f)
                field(HazardKind::Fire,Element::Fire,p.pos,p.pos,1.5f,1.8f,6.f,0,slot);
            const float ghost = float(boonPower(p,Boon::GhostBlade));
            const bool phaseCut = p.altMobility() && p.diver==Diver::Vesper;
            if (hammer || phaseCut || (ghost>0 && (!mage || blink))) {
                for (int i=0; i<s.enemyCount; ++i) {
                    const Enemy& e = s.enemies[i];
                    if (e.hp<=0 || brain[i].struck[slot]==m.cutId
                        || segmentDistanceSq(e.pos,before,p.pos)>squared(e.radius+0.62f)
                        || !map.clearSegment(p.pos,e.pos)) continue;
                    brain[i].struck[slot] = m.cutId;
                    const int start = s.eventCount;
                    hit(i,slot,(hammer ? 14.f : phaseCut ? 26.f : 0.f)+ghost,p.element,before,
                        hammer ? .32f : .25f,hammer ? 11.f : 3.1f);
                    limitContacts(start);
                }
            }
        } else if (p.action==Action::Cast) {
            p.phase = advance(old,p.duration);
            p.pos = walk(move*(speed*TickDt*diverSteerCast(p.diver)));
            const float release = diverCastPhase(p.diver);
            if (mage && m.overdrive) {
                moteChannel(slot,old);
            } else if (old<release && p.phase>=release) {
                if (m.overdrive) {
                    linkUltimate(slot);
                    ultimate(slot);
                    m.overdrive = false;
                    p.castingUltimate = false;
                } else {
                    powerRelease(slot);
                    itemPowerCast(slot);
                    if (hammer) piston(slot,true);
                    else if (rifle) rail(slot,true);
                    else if (mage) moteStarfall(slot);
                    else cast(slot);
                    if(linked(p.boons,Boon::Aftershock))aftershock(slot,p.pos,3.8f,85.f);
                }
            }
        } else {
            const bool moving = lengthSq(move)>0.001f;
            p.action = moving ? Action::Run : Action::Idle;
            // Movement leads the silhouette between attacks. A new cut still
            // goes exactly where the cursor was aiming on its first tick.
            const float targetYaw = !rifle && !mage && lengthSq(requested)>.001f ? yaw(requested) : aim;
            p.yaw = locomotion::face(p.yaw,targetYaw);
            p.pos = walk(move*(speed*TickDt));
        }
        // Blink is a discontinuity, never 270 m/s of extrapolated motion.
        p.vel = mage && p.action==Action::Dash ? Vec2{} : (p.pos-before)/TickDt;
        if (p.action!=Action::Dash) p.stride = std::fmod(p.stride+dist(p.pos,before),3.2f);
        if (p.phase>=1.0f) {
            if (p.action==Action::Attack) p.chain = grace;
            if (mage) m.overdrive = p.castingUltimate = false;
            p.action = Action::Idle;
            p.phase = p.duration = 0;
            p.element = m.next;
        }
    }
