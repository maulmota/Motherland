// ML_STACK_FLOW=1 motherland_flow --mute --out <empty directory> --log <test file>
// Use the real desktop controls and renderer, with two explicit late-run
// hands so we can check exhausted offers without playing 23 districts first.
static void stackFlow(Options& opts) {
    opts.menu=true;
    if(opts.width && opts.height)SetWindowSize(opts.width,opts.height);
    auto desktop=std::make_unique<Session>(opts,false);
    auto& s=*desktop;
    s.rng.seed(26122026);
    auto frame=[&]{keyboardFrame(s);};
    auto tap=[&](int k){event(2,k);frame();event(1,k);frame();};
    auto shot=[&](const char* name){
        std::cout<<"stack shot "<<name<<" frame "<<s.frame<<'\n';
        opts.shots.insert(s.frame);
        frame();
    };
    auto settle=[&]{frame();WaitTime(.30);frame();};
    event(7,16,16);
    frame();frame();frame();
    check(!s.useProfile && !s.active,"isolated menu");
    shot("menu");
    tap(KEY_DOWN);tap(KEY_DOWN);tap(KEY_DOWN);tap(KEY_ENTER);
    check(!s.active && s.ui.screen==UiScreen::Title,"Changelog opens without launching");
    shot("latest");tap(KEY_DOWN);shot("previous");
    for(int i=2;i<11;++i){
        tap(KEY_DOWN);
        if(opts.width==960)shot(("archive"+std::to_string(i)).c_str());
    }
    tap(KEY_END);shot("first");tap(KEY_HOME);tap(KEY_ESCAPE);
    tap(KEY_UP);tap(KEY_UP);tap(KEY_UP);
    check(!s.active && s.ui.screen==UiScreen::Title,"Back restores the title menu");
    tap(KEY_ENTER);tap(KEY_D);tap(KEY_FIVE);settle();
    check(s.ui.diver()==Diver::Rook && s.ui.difficulty()==Difficulty::Insane,"fifth tier in hero gallery");
    shot("gallery");
    tap(KEY_SIX);settle();
    check(s.ui.difficulty()==Difficulty::InsaneII,"four-guardian tier in hero gallery");
    shot("insane2");
    tap(KEY_SEVEN);settle();
    check(s.ui.difficulty()==Difficulty::InsaneIII,"five-guardian tier in hero gallery");
    shot("insane3");
    tap(KEY_C);tap(KEY_W);tap(KEY_D);settle();
    shot("pairs");tap(KEY_ESCAPE);tap(KEY_ENTER);
    check(s.sim && s.ready && !s.online && s.authority.difficulty==Difficulty::InsaneIII,"start INSANE III from gallery");
    auto& run=s.sim->state;
    auto& p=run.players[0];
    check(p.diver==Diver::Rook && run.remaining+run.reinforcements>=270 && run.remaining+run.reinforcements<=285,"fivefold opening budget");
    s.started=true;
    run.enemyCount=run.remaining=run.hazardCount=run.reinforcements=0;
    auto hand=[&](int room){
        run.room=room;run.phase=RunPhase::Choice;run.grid.choiceTicks=1800;
        p.level=room+1;p.choosing=true;p.redrawn=false;p.risk=-1;
        s.authority=s.shown=run;
        settle();
    };
    auto rank=[&](Boon b,int level) {
        p.boons|=1u<<unsigned(b);
        p.bonusRanks[unsigned(b)]=std::uint8_t(level-1);
    };
    run.depth=4;
    p.mutation=diverMod(p.diver,false);
    rank(Boon::Slipguard,1);rank(Boon::Teeth,3);rank(Boon::Adrenaline,1);rank(Boon::Longwave,2);
    p.choices={Boon::Rivet,Boon::Adrenaline,Boon::Longwave};
    hand(2);shot("hand");
    tap(KEY_R);shot("redline");tap(KEY_R);
    tap(KEY_TWO);frame();
    check(boonRank(p,Boon::Adrenaline)==2 && boonRank(p,Boon::Teeth)==3 && p.risk<0,"install a rank with no loss");
    p.scrap=5;p.reactor=0;
    p.choices={Boon::Isolation,Boon::Capacitor,Boon::Backlash};
    hand(3);tap(KEY_SPACE);tap(KEY_DOWN);shot("reactor");
    tap(KEY_ENTER);frame();settle();shot("purchase");tap(KEY_TWO);frame();
    check(p.reactor==1 && p.scrap==2 && boonRank(p,Boon::Capacitor)==1,"pay once for Spark and take a card");
    run.depth=23;
    for(int i=0;i<boonCount;++i)rank(Boon(i),boonCap(Boon(i)));
    p.choices={Boon::Shrapnel,Boon::Slipguard,Boon::Backlash};
    hand(1);shot("salvage");
    tap(KEY_I);shot("details");tap(KEY_ESCAPE);settle();
    const auto bank=p.renown;
    tap(KEY_THREE);frame();
    check(p.renown==bank+salvageReward && boonTotal(p)==totalBoonRanks && !p.choosing,"salvage without excess power");
    tap(KEY_ESCAPE);settle();shot("pause");
    check(s.ui.screen==UiScreen::Pause && errors==0,"full inventory pause and no rendering errors");
    std::cout<<checks<<" stack flow checks passed\n";
}
