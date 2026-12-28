    // Human admissions belong to the transport. The controller can only
    // occupy an unclaimed slot and cannot mint a rejoin ticket or a save.
    int requestedBots{}, rescueClock{};
    int partnerIndex{};
    // A group of helpers shares a damage budget with diminishing returns.
    // Their knockback, interrupts, rescue and control still have full effect.
    float companionDamage() const {
        return botCount()>=3?.30f:botCount()==2?.37f:.45f;
    }
    bool rescueWindow(const std::array<Input,MaxPlayers>& inputs) {
        if(!s.bots)return true;
        bool standing=false, recoverable=false;
        for(int i=0;i<MaxPlayers;++i) {
            const auto& p=s.players[i];
            if(isBot(i) || !p.active)continue;
            auto& saved=motor[i].waitingAfterRescue;
            if(living(p)) {
                standing=true;
                const auto& c=inputs[i];
                if(lengthSq(c.move)>.01f || c.attack || c.dash || c.cast || c.ultimate ||
                   c.interact || c.callRoute)saved=false;
            }else if(!saved)recoverable=true;
        }
        if(standing){rescueClock=0;return true;}
        // One recovery is always available. A player must come back to
        // the controls before a companion can keep saving them forever.
        // A separated helper may not keep an all-down fight alive forever.
        return recoverable && ++rescueClock<=12*60;
    }
    bool isBot(int i) const {return (s.bots&(1u<<i))!=0;}
    int botCount() const {return std::popcount(unsigned(s.bots));}
    int people() const {return party-botCount();}
    int humanLead() const {
        for(int i=0;i<MaxPlayers;++i)if(!isBot(i) && living(s.players[i]))return i;
        for(int i=0;i<MaxPlayers;++i)if(!isBot(i) && s.players[i].active)return i;
        return -1;
    }

    void crewRoster(std::uint8_t humanMask,std::uint8_t resumeMask,bool remote,
                    Party picks,PartyKits kits,std::uint8_t dropped=0) {
        humanMask=std::uint8_t((humanMask|(remote?0:1))&15);
        const auto humanSeats=unsigned(humanMask);
        std::uint8_t ai=0;
        // Freeze veteran companions if a dedicated host loses its last
        // human. A ticketed return must not rebuild their gear or health.
        // A brand new, empty lobby still has no actors.
        bool waiting=remote && remoteRoster && people()>0;
        if(remote && !humanSeats)for(const auto& ticket:reservations)
            waiting|=ticket.fighter.active && s.tick-ticket.tick<guestReservationTicks;
        int openings=humanSeats?requestedBots:waiting?std::min(requestedBots,botCount()):0;
        unsigned used=0;
        int leader=-1;
        for(int i=0;i<MaxPlayers;++i)if(humanSeats&(1u<<i)){
            const auto& saved=reservations[i];
            const auto d= s.players[i].active && !isBot(i) && (i!=0 || remote==remoteRoster)
                         ?s.players[i].diver
                         :((resumeMask&(1u<<i)) && saved.fighter.active ? saved.fighter.diver : picks[i]);
            if(!validDiver(d))continue;
            used|=1u<<unsigned(d);
            if(leader<0)leader=int(d);
        }
        // Keep the surviving companions' kits and health when a friend
        // joins. Fill missing roles before duplicating any of the crew.
        for(int pass=0;pass<2 && openings;++pass){
            for(int i=MaxPlayers-1;i>=0 && openings;--i){
                const auto bit=std::uint8_t(1u<<i);
                if((humanSeats|ai|dropped)&bit)continue;
                const auto& r=reservations[i];
                // Both a clean departure and a dropped connection can
                // still have a valid guest ticket for this district.
                if((s.players[i].active && !isBot(i) && remote==remoteRoster)
                    || (r.fighter.active && s.tick-r.tick<guestReservationTicks))continue;
                if(isBot(i)!=(pass==0))continue;
                ai|=bit;
                --openings;
                if(isBot(i))picks[i]=s.players[i].diver;
                else{
                    // Respect the host's pick. If that role is taken,
                    // fill a missing role in the original party order.
                    const auto captain=leader<0 ? Diver::Vesper : Diver(leader);
                    for(auto candidate:{diverPartner(captain,partnerIndex),
                                        diverPartner(captain,0),diverPartner(captain,1),
                                        diverPartner(captain,2)}){
                        if(used&(1u<<unsigned(candidate)))continue;
                        picks[i]=candidate;
                        break;
                    }
                }
                used|=1u<<unsigned(picks[i]);
                kits=PartyKits(kits&~seatKits(i,true,3));
            }
        }
        setRoster(std::uint8_t(humanSeats|ai),resumeMask,remote,picks,kits,dropped,ai);
    }

    void refreshCrew(){
        Party picks{};
        for(int i=0;i<MaxPlayers;++i)picks[i]=s.players[i].diver;
        crewRoster(std::uint8_t(roster&~s.bots),0,remoteRoster,picks,0);
    }

    // A call is a direction only. Resolve the mark from what the caller
    // can see right now, preferring a body under the ray over aim assist.
    std::uint32_t aimOrder(const Player& captain,float heading) const {
        if(!std::isfinite(heading))return 0;
        const auto axis=dir(heading);
        std::uint32_t target=0;
        float best=std::numeric_limits<float>::max();
        for(int i=0;i<s.enemyCount;++i) {
            const auto& enemy=s.enemies[i];
            if(enemy.hp<=0 || enemy.action==EnemyAction::Dead)continue;
            const auto rel=enemy.pos-captain.pos;
            const float reach=dot(rel,axis);
            if(reach<=0 || reach>16.f+enemy.radius)continue;
            const float side=std::abs(rel.x*axis.z-rel.z*axis.x);
            const float miss=std::max(0.f,side-enemy.radius);
            if(miss>.12f+.095f*reach)continue;
            const float score=reach+miss*15.f+side*.2f;
            if(score>=best || !map.clearSegment(captain.pos,enemy.pos))continue;
            target=enemy.id;
            best=score;
        }
        return target;
    }

    void callFocus(std::array<Input,MaxPlayers>& inputs) {
        auto& order=s.focusOrder;
        if(!combatActive(s) || party<2){order={};return;}
        if(order.ticks && !--order.ticks)order={};
        bool marked=false;
        for(int i=0;i<MaxPlayers;++i) {
            // Two fast taps can still place and cancel. One new call
            // refills every 12 ticks so held pulses cannot force 60 Hz
            // snapshot broadcasts for everyone on the server.
            auto& credit=motor[i].focusCredit;
            credit=std::min(24,credit+1);
            if(isBot(i) || !inputs[i].callRoute || !living(s.players[i]))continue;
            const auto target=aimOrder(s.players[i],inputs[i].aim);
            if(!target)continue;
            // On a road, a tap on a patrol marks a foe. A tap on open
            // ground still votes for a route. Never spend a tap twice.
            if(s.phase==RunPhase::Travel)inputs[i].callRoute=false;
            if(credit<12 || marked)continue;
            credit-=12;
            if(order.owner==i+1 && order.target==target)order={};
            else order={target,std::uint8_t(i+1),focusTicks};
            marked=true;
        }
    }
    void checkFocus() {
        auto& order=s.focusOrder;
        if(!order.target)return;
        if(party>=2 && combatActive(s) && order.owner && order.owner<=MaxPlayers &&
            !isBot(order.owner-1) && living(s.players[order.owner-1])) {
            for(int i=0;i<s.enemyCount;++i) {
                const auto& e=s.enemies[i];
                if(e.id==order.target && e.hp>0 && e.action!=EnemyAction::Dead)return;
            }
        }
        order={};
    }

    void stepCrew(std::array<Input,MaxPlayers> inputs){
        const int captain=humanLead();
        if(captain<0)return;
        callFocus(inputs);
        for(int i=0;i<MaxPlayers;++i)if(isBot(i)){
            auto& command=inputs[i];
            command=companionInput(s,map,i,captain);
            command.proceed=command.callRoute=false;
            // A companion never signs a contract or takes the player's loot.
            if(s.phase==RunPhase::Choice){
                if(command.choice<0 || command.choice>2)command.choice=0;
                command.deal=s.players[i].mutation==Mutation::None?std::uint8_t(i==1):0;
            }
        }
        step(inputs);
        checkFocus();
    }
