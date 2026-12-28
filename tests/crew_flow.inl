// ML_CREW_FLOW=1 motherland_flow --mute --out <empty directory> --log <test file>
// One offline run. Only travel and the long fights use the pilot. Gallery,
// start, focus, every hand, pause and restart go through raylib's input queue.
static void crewFlow(Options& opts) {
    opts.menu=true;
    if(opts.width && opts.height)SetWindowSize(opts.width,opts.height);
    auto desktop=std::make_unique<Session>(opts,false);
    auto& s=*desktop;
    s.rng.seed(26122026);
    const auto& run=s.authority;
    const auto& hero=run.players[0];
    auto frame=[&]{keyboardFrame(s);};
    auto frames=[&](int n){while(n-->0)frame();};
    auto tap=[&](int key){event(2,key);frame();event(1,key);frame();};
    auto shot=[&](const char* label){
        std::cout<<"crew shot "<<label<<" frame "<<s.frame<<'\n';
        opts.shots.insert(s.frame);
        frame();
    };
    auto formed=[](const State& world){
        if(!world.players[0].active || world.players[0].diver!=Diver::Vesper || (world.bots&1))return false;
        int count=0;
        bool rook=false,sable=false;
        for(int i=1;i<MaxPlayers;++i){
            const auto& p=world.players[i];
            if(p.active!=bool(world.bots&(1u<<i)))return false;
            if(!p.active)continue;
            ++count;
            rook|=p.diver==Diver::Rook;
            sable|=p.diver==Diver::Sable;
        }
        return count==2 && rook && sable;
    };

    event(7,16,16);
    frames(3);
    check(!s.useProfile && s.ui.screen==UiScreen::Title && !s.active,"crew starts on a fresh in-memory title");
    tap(KEY_ENTER);
    check(s.ui.screen==UiScreen::Gallery && !s.active,"Solo opens the diver gallery");
    tap(KEY_ONE);
    tap(KEY_G);shot("one-ally");tap(KEY_G);
    shot("gallery");
    tap(KEY_ENTER);
    check(s.ready && s.sim && !s.online && run.difficulty==Difficulty::Story &&
          s.ui.screen==UiScreen::Playing && run.phase==RunPhase::Combat,"start a Story run from the gallery");
    check(s.bots==2 && formed(run) && formed(s.shown),"two G taps field Vesper with Rook and Sable");
    std::cout<<"crew seed "<<run.seed<<" AI mask "<<unsigned(run.bots)<<'\n';
    const auto start=hero.pos;
    frames(12);
    check(!s.started && !run.tick && !s.shown.tick && start==hero.pos,"AI crew waits for the human to start");
    event(2,KEY_W);frames(9);event(1,KEY_W);frame();
    check(s.started && run.tick && dist(start,hero.pos)>.3f,"W starts combat and moves Vesper");
    tap(KEY_TWO);
    check(hero.element==Element::Fire,"the human can still select a circuit");

    // Project an actual nearby enemy onto the same aim plane as Controls.
    // The only command sent to the simulation is a key press and a direction.
    float best=16.f;
    Vector2 aim{};
    for(int i=0;i<run.enemyCount;++i){
        const auto& e=run.enemies[i];
        const float range=dist(hero.pos,e.pos);
        if(e.hp<=0 || e.action==EnemyAction::Dead || range>=best || !s.map.clearSegment(hero.pos,e.pos))continue;
        const auto cursor=GetWorldToScreen({e.pos.x,.52f,e.pos.z},s.camera);
        if(cursor.x<0 || cursor.y<0 || cursor.x>=GetScreenWidth() || cursor.y>=GetScreenHeight())continue;
        best=range;aim=cursor;
    }
    check(best<16.f,"a live enemy is in sight for the first squad call");
    event(7,int(std::lround(aim.x)),int(std::lround(aim.y)));
    tap(KEY_G);
    const auto order=run.focusOrder;
    check(order.owner==1 && order.target && order.ticks && s.shown.focusOrder.target==order.target,
          "aim and G put the human's mark on the combat HUD");
    shot("focus");
    check(s.shown.focusOrder.target==order.target && s.shown.focusOrder.ticks==run.focusOrder.ticks &&
          run.focusOrder.ticks<order.ticks,
          "the rendered mark counts down after releasing G");
    event(7,16,16);
    tap(KEY_ESCAPE);
    const auto paused=run.tick;
    const auto remaining=run.focusOrder.ticks;
    frames(6);
    check(s.ui.screen==UiScreen::Pause && run.tick==paused && run.focusOrder.ticks==remaining,
          "solo pause freezes the whole squad and its call");
    tap(KEY_ESCAPE);frames(2);
    check(s.ui.screen==UiScreen::Playing && run.tick>paused && run.focusOrder.ticks<remaining,
          "resuming reopens combat and advances the mark");

    // Session::advance runs one production input, simulation and presentation
    // tick without drawing. Stop at Choice before the pilot can claim a card.
    unsigned attackers=0;
    for(int room=0;room<4;++room){
        s.pilot=true;
        for(int i=0;i<60*180 && (run.phase==RunPhase::Travel || run.phase==RunPhase::Combat);++i){
            s.advance(TickDt,true);
            for(int j=0;j<run.eventCount;++j){
                const auto& e=run.events[j];
                if(e.kind==EventKind::Hit && e.value>0 && unsigned(e.slot)<MaxPlayers)
                    attackers|=1u<<e.slot;
            }
        }
        s.pilot=false;
        check(run.phase==RunPhase::Choice && run.room==room && hero.choosing && !run.focusOrder.target,
              "crew clears the next sector and waits for the human draft");
        frame();
        WaitTime(.28); // The UI gates a new hand against accidental presses for 240 ms.
        frame();
        const auto card=hero.choices[1];
        const int level=hero.level,bank=hero.scrap,core=hero.reactor;
        if(room==0){
            check(hero.mutation==Mutation::None,"first hand offers the starting weapon mods");
            tap(KEY_Q);shot("weapon");
            check(hero.choosing && hero.mutation==Mutation::None && hero.scrap==bank,
                  "Q previews the second mod without claiming the hand");
        } else if(room==1){
            tap(KEY_I);shot("details");tap(KEY_THREE);tap(KEY_ESCAPE);
            check(hero.choosing && s.ui.screen==UiScreen::Playing && hero.level==level,
                  "run details consume number keys and Escape returns to the hand");
        } else if(room==3){
            check(canTrade(1,bank,core,hero.fused),"the four clears fund a reactor upgrade");
            tap(KEY_SPACE);tap(KEY_DOWN);tap(KEY_DOWN);shot("browse");
            tap(KEY_ESCAPE);
            check(s.ui.screen==UiScreen::Playing && hero.choosing && hero.scrap==bank,
                  "cancelling the market keeps the card and wallet intact");
            tap(KEY_E);shot("market");
            check(hero.choosing && hero.reactor==core && hero.scrap==bank,
                  "previewing the reactor leaves the wallet and equipment unchanged");
        }
        event(2,KEY_TWO);frame();
        if(room==3){
            int purchases=0;
            for(int i=0;i<run.eventCount;++i){
                const auto& e=run.events[i];
                if(e.kind==EventKind::Trigger && e.value==float(Reaction::Market) && e.slot==0 && e.id==1)
                    ++purchases;
            }
            check(purchases==1,"the human card commit emits one reactor purchase receipt");
        }
        event(1,KEY_TWO);frame();
        check(run.phase==RunPhase::Travel && run.room==room+1 && !hero.choosing &&
              hero.level==level+1 && (hero.boons & (1u<<unsigned(card))),
              "keyboard card two installs its imprint and releases the party");
        check(hero.mutation==diverMod(hero.diver,true),"the second weapon mod stays installed");
        if(room==3){
            check(hero.reactor==core+1 && hero.scrap<bank && hero.scrap==bank-tradeSpec(1).cost,
                  "the fourth hand installs and charges for exactly one reactor upgrade");
            std::cout<<"crew tick "<<run.tick<<" scrap "<<bank<<" -> "<<int(hero.scrap)
                     <<" reactor "<<core<<" -> "<<int(hero.reactor)<<'\n';
            shot("receipt");
        } else check(hero.scrap==bank && hero.reactor==core,"ordinary hands spend no scrap");
    }
    check(formed(run) && (attackers & run.bots)==run.bots,"Rook and Sable each dealt direct damage");

    const auto priorSeed=run.seed;
    tap(KEY_ESCAPE);tap(KEY_DOWN);tap(KEY_ENTER);
    frames(5);
    check(s.ui.screen==UiScreen::Playing && run.seed!=priorSeed && run.phase==RunPhase::Combat &&
          !run.room && !run.tick && !s.started,"New Run starts a fresh district and waits for input");
    check(s.bots==2 && formed(run) && formed(s.shown) && hero.mutation==Mutation::None &&
          !hero.scrap && !hero.reactor && !hero.boons && !run.focusOrder.target,
          "restart keeps both AI roles and clears the previous run's gear and orders");
    check(errors==0,"no renderer or runtime errors");
    std::cout<<checks<<" checks, "<<s.frame<<" displayed frames\n";
}
