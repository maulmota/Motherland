    // A press belongs to one verb until release. In particular, a successful
    // revive cannot open the crate underneath the ally or start a blacksite.
    enum class Use : std::uint8_t { Free, Rescue, Terminal, Cache, Spent };
    std::array<Use,MaxPlayers> use{};
    int raidSeat{-1};

    const Room& battlefield() const {
        return s.grid.raid && s.room>0 ? map.sites[s.room-1] : map.rooms[s.room];
    }

    void readUse(const std::array<Input,MaxPlayers>& input) {
        for(int i=0;i<MaxPlayers;++i) {
            const Player& p=s.players[i];
            auto& verb=use[i];
            if(!input[i].interact || !living(p)){verb=Use::Free;continue;}
            const auto target=interactionTarget(s,map,i);
            // Rescue takes priority even during a hold. After reviving
            // someone or opening a cache this press cannot spend itself twice.
            if(target==Interaction::Rescue){verb=Use::Rescue;continue;}
            if(verb==Use::Rescue || verb==Use::Spent)continue;
            if(verb==Use::Terminal && target!=Interaction::Terminal){verb=Use::Spent;continue;}
            if(target==Interaction::Terminal)verb=Use::Terminal;
            else if(target==Interaction::Cache)verb=Use::Cache;
        }
    }

    // Stop threat while regrouping, recovering a diver or reading the map.
    // Live time is kept separately so an expedition can still be timed.
    void advanceGrid() {
        const int before=heatLevel(s);
        if(s.grid.ticks<std::numeric_limits<std::uint32_t>::max())++s.grid.ticks;
        if(tracing(s) && s.grid.traceTicks<maxTraceTicks)++s.grid.traceTicks;
        const int after=heatLevel(s);
        if(after==before)return;
        const int i=firstLiving();
        if(i>=0)trigger(i,Reaction::Overload,s.players[i].pos,s.players[i].pos,unsigned(after));
    }

    bool connectTerminal() {
        auto& g=s.grid;
        int i=-1,count=0;
        for(int n=0;n<MaxPlayers;++n){
            if(use[n]!=Use::Terminal || interactionTarget(s,map,n)!=Interaction::Terminal)continue;
            // Companions can help with a human hold. A release or
            // cancellation immediately clears the lock for everyone.
            ++count;
            if(isBot(n))continue;
            if(i<0 || n+1==g.operatorSlot)i=n;
        }
        if(i<0){
            g.operatorSlot=g.hold=0;
            return false;
        }
        // The panel remembers progress across an uninterrupted handover.
        // Two operators can force the lock in half a second.
        g.operatorSlot=std::uint8_t(i+1);
        const int charge=int(g.hold)+(count>1?(people()>1?3:2):1);
        if(charge<terminalHoldTicks(s)){
            g.hold=std::uint8_t(charge);
            return false;
        }
        g.operatorSlot=g.hold=0;
        g.rallyTicks=0;
        for(auto& u:use)if(u==Use::Terminal)u=Use::Spent;
        raidSeat=i;
        g.raid=true;
        g.raidTicks=raidKind(s,s.room-1)==RaidKind::Survival ? raidDuration : 0;
        g.raidTarget=0;
        s.wave=0;
        // An inherited mine on the road should never ambush the new garrison.
        s.hazardCount=0;
        resetDrives();
        resetCascades();
        resetMastery();
        trigger(i,Reaction::RaidStart,s.players[i].pos,battlefield().center,unsigned(routeDrive(s,s.room-1)));
        beginWave();
        return true;
    }

    void finishRaid() {
        const int road=s.room-1;
        const int slot=raidSeat>=0 && living(s.players[raidSeat])?raidSeat:firstLiving();
        const Vec2 center=battlefield().center;
        // An invalid hand-built arena may admit no enemies. A deployment
        // failure must never create free hardware or a stuck expedition.
        if(director.group>0 && !director.forfeit && !(s.grid.taken & (1u<<road))) {
            s.grid.taken|=std::uint8_t(1u<<road);
            for(int i=0;i<MaxPlayers;++i) {
                auto& p=s.players[i];
                if(!p.active)continue;
                if(!living(p))revive(i);
                if(p.scrap<99)++p.scrap;
                p.renown=bankReward(p.renown,raidReward(s.depth,s.difficulty));
            }
            trigger(slot,Reaction::DriveWon,center,s.players[slot].pos,unsigned(routeDrive(s,road)));
        }
        finishVault();
        s.enemyCount=s.remaining=s.reinforcements=s.hazardCount=0;
        s.call={};
        s.grid.raid=false;
        s.grid.raidTicks=0;
        s.grid.raidTarget=0;
        s.wave=0;
        raidSeat=-1;
        nextWave=0;
        resetDrives();
        resetCascades();
        resetMastery();
        s.phase=RunPhase::Travel;
        s.objective=map.pathWaypoint(s.players[slot].pos,map.rooms[s.room].center,playerRadius);
    }
