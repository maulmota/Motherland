// Run with motherland_flow --menu --mute --out <new directory> --log <file>.
// Only this process sees the temporary profile. Never read or overwrite a real save.
static void localProfile(const fs::path& where){
    auto root=fs::absolute(where/"isolated");
    if(!fs::create_directory(root))throw std::runtime_error("Profile fixture needs a fresh output folder");
#ifdef _WIN32
    if(_wputenv_s(L"LOCALAPPDATA",root.c_str())!=0)throw std::runtime_error("Isolating LOCALAPPDATA");
    auto expected=root/"Motherland";
#elif defined(__APPLE__)
    if(setenv("HOME",root.c_str(),1)!=0)throw std::runtime_error("Isolating HOME");
    auto expected=root/"Library/Application Support/Motherland";
#else
    if(setenv("XDG_DATA_HOME",root.c_str(),1)!=0)throw std::runtime_error("Isolating XDG_DATA_HOME");
    auto expected=root/"Motherland";
#endif
    if(storage()!=expected)throw std::runtime_error("Refusing to run against a live profile");
    fs::create_directories(expected);
    // A copy of the 0.2 format. The user already chose Sable and customized zoom.
    std::ofstream(expected/"play.cfg")<<"1 0 1 1 1 12.1 2\n";
}
static void profileFlow(Options& opts){
    localProfile(opts.out);
    auto file=storage()/"career.dat";
    SetWindowSize(opts.width?opts.width:1600,opts.height?opts.height:900);
    opts.report=opts.out/"profile.json"; // Enable game receipt counters.
    const auto d=Diver::Sable;
    auto s=std::make_unique<Session>(opts,true);
    s->rng.seed(26122026);
    auto frame=[&](){keyboardFrame(*s);};
    auto tap=[&](int k){event(2,k);frame();event(1,k);frame();};
    auto snap=[&](const std::string& name){
        const auto n=s->frame;
        opts.shots.insert(n);frame();opts.shots.erase(n);
        char fileName[80];std::snprintf(fileName,sizeof(fileName),"Motherland-%06d.png",n);
        fs::rename(opts.out/fileName,opts.out/(name+".png"));
    };
    frame();frame();frame();
    event(7,GetScreenWidth()*2/3,GetScreenHeight()/3);frame();
    check(s->ui.diver()==d && s->prefs.zoom==12.1f && !s->ui.presets(),"legacy settings open with the original weapon");
    check(!s->career.unlocked(d) && !fs::exists(file),"new profile has no inherited progress");
    snap("title");
    tap(KEY_ENTER);
    check(s->ui.screen==UiScreen::Gallery && !s->active && s->ui.difficulty()==Difficulty::Standard,
          "a legacy save opens the solo gallery on Standard");
    tap(KEY_C);tap(KEY_D);tap(KEY_W);tap(KEY_ENTER);snap("collection");
    check(!s->active && s->ui.screen==UiScreen::Gallery && s->ui.diver()==d &&
          !s->ui.presets() && !fs::exists(file) && !fs::exists(storage()/"expeditions.dat"),
          "browsing links cannot launch a run, change a diver or create progress");
    tap(KEY_ESCAPE);
    check(s->ui.screen==UiScreen::Gallery && !s->active,"Escape returns from Collection to the same gallery");
    tap(KEY_D);snap("mote");tap(KEY_D);snap("vesper");
    tap(KEY_D);tap(KEY_FOUR);snap("rook");
    tap(KEY_D);tap(KEY_TWO);
    check(s->ui.diver()==d && s->ui.difficulty()==Difficulty::Standard,"restore Sable and Standard");
    tap(KEY_T);tap(KEY_DOWN);snap("locked");tap(KEY_ENTER);
    check(!s->ui.presets() && !s->active,"inspect a locked weapon without equipping it");
    tap(KEY_ESCAPE);tap(KEY_RIGHT_BRACKET);tap(KEY_RIGHT_BRACKET);
    snap("opener");tap(KEY_ENTER);
    check(s->ready && themeFor(s->map.seed)==Theme::Brine && !s->alternate,"choose a random Brineworks layout");
    const auto seed=s->map.seed;
    int risk=-1;
    for(int sector=0;sector<RoomCount;sector++){
        // Use the pilot only to fight. It is ineligible for profile writes.
        // Hand control back at the exact clearance snapshot, and inspect
        // persistence through the normal desktop frame and UI handlers.
        s->pilot=true;
        int budget=15000;
        const auto end=sector+1<RoomCount?RunPhase::Choice:RunPhase::Victory;
        while(s->authority.phase!=end && s->authority.phase!=RunPhase::Defeat && --budget)
            s->advance(TickDt,true);
        check(s->authority.phase==end && budget>0,"clear a live sector");
        if(!sector)check(!fs::exists(file),"the combat driver alone never writes rewards");
        s->pilot=false;
        for(int i=0;i<170 && s->finale.hidden();i++)s->advance(TickDt,true);
        frame();frame();WaitTime(.275);frame();
        Career disk;
        const auto& p=s->authority.players[0];
        check(disk.load(file) && disk.earned(d)==p.renown && disk.earned(Diver::Rook)==0,"sector banked on disk before leaving the screen");
        const auto before=disk.earned(d);
        for(int i=0;i<12;i++)s->award(s->authority);
        check(s->career.earned(d)==before,"repeated frames never pay twice");
        if(end==RunPhase::Victory)break;
        if(!sector){
            snap("normal");tap(KEY_R);
            int pick=1;
            for(int i=0;i<3;++i)if(cardRisk(p.choices,i)==1)pick=i;
            tap(KEY_ONE+pick);
            WaitTime(.28);for(int settle=0;settle<8;++settle)frame();
            snap("redline");
            check(s->authority.phase==RunPhase::Choice && p.risk<0,"Redline numbers focus without accepting a cost");
            risk=cardRisk(p.choices,pick);
            tap(KEY_ENTER);
        } else {
            if(sector==1)snap("contract");
            tap(KEY_ONE);
        }
        check(s->authority.phase==RunPhase::Travel && p.risk==risk,"accept one personal penalty and keep it for the district");
        if(!sector){snap("risk-hud");event(2,KEY_TAB);snap("record");event(1,KEY_TAB);frame();}
    }
    snap("victory");
    check(s->justUnlocked && s->career.unlocked(d) && s->career.earned(d)==144 && s->career.clears(d)==1,
          "first Redline clear unlocks Ambush on Sable only");
    const auto carry=s->authority.players[0].boons;
    tap(KEY_ENTER);
    check(s->authority.depth==2 && s->map.seed==districtSeed(seed,2) && s->authority.players[0].boons==carry &&
          s->authority.players[0].risk<0 && s->authority.players[0].renown==144,"push deeper from the desktop scorecard");
    tap(KEY_W);snap("crossed");check(s->authority.tick>0,"W starts the new district");
    tap(KEY_ESCAPE);tap(KEY_DOWN);tap(KEY_DOWN);tap(KEY_ENTER);frame();
    check(!s->active && s->ui.screen==UiScreen::Title,"bank the run and change kits");
    tap(KEY_ENTER);tap(KEY_T);tap(KEY_DOWN);snap("unlocked");tap(KEY_ENTER);
    check(s->ui.presets()==(1u<<unsigned(d)),"equip Ambush from the loadout screen");
    snap("equipped");s.reset();
    s=std::make_unique<Session>(opts,true);frame();frame();
    check(s->ui.diver()==d && s->career.earned(d)==144 && s->ui.presets()==4u,"reopen settings and the saved diver career");
    tap(KEY_ENTER);tap(KEY_ENTER);
    check(s->ready && s->authority.players[0].alternate && s->authority.players[0].renown==0 &&
          s->authority.depth==1 && !s->authority.players[0].boons && !s->justUnlocked,"alternate starts fresh after reopening the game");
    s->authority.players[0].ultimate=s->sim->state.players[0].ultimate=100;
    tap(KEY_R);
    check(s->authority.players[0].ultimate==0 && s->authority.players[0].action==Action::Cast,"combat R spends the meter on Crossfire");
    for(int i=0;i<70 && !s->ultimateCount;++i)frame();
    check(s->ultimateCount==1,"Crossfire releases once");snap("crossfire");
    s->writeReport();
    // The 144-point disk check above is pure play. Use explicit fixtures
    // for later ranks to verify the two independent switches and re-open.
    s->title();frame();
    check(s->career.record(d,106,2,true),"fixture reaches 250 Renown");
    tap(KEY_ENTER);tap(KEY_T);tap(KEY_Q);tap(KEY_E);snap("mobility");tap(KEY_ENTER);tap(KEY_ENTER);
    auto p=s->authority.players[0];
    check(p.alternate && !p.altMobility() && p.altUltimate(),"rank three can mix mobility only");
    s->title();frame();check(s->career.record(d,250,3,true),"fixture reaches 500 Renown");
    tap(KEY_ENTER);tap(KEY_T);tap(KEY_E);snap("mixed");tap(KEY_ENTER);tap(KEY_ENTER);
    p=s->authority.players[0];
    check(p.alternate && !p.altMobility() && !p.altUltimate(),"rank four can mix either ability");
    s.reset();s=std::make_unique<Session>(opts,true);frame();tap(KEY_ENTER);tap(KEY_ENTER);
    p=s->authority.players[0];
    check(p.alternate && p.tune==3 && s->career.earned(d)==500,"all unlocked swaps survive a second restart");
    s->title();frame();tap(KEY_ENTER);tap(KEY_T);tap(KEY_UP);tap(KEY_E);snap("marksman");tap(KEY_ENTER);
    check(s->ui.presets()==(256u|2048u|16384u),"save distinct swaps for both weapons");
    s.reset();s=std::make_unique<Session>(opts,true);frame();tap(KEY_ENTER);tap(KEY_T);tap(KEY_DOWN);tap(KEY_ENTER);tap(KEY_ENTER);
    p=s->authority.players[0];
    check(p.alternate && p.tune==3,"changing weapons preserves the original mix");
    s->title();frame();tap(KEY_ENTER);tap(KEY_THREE);tap(KEY_ENTER);
    check(s->ready && s->authority.difficulty==Difficulty::Onslaught &&
          s->authority.players[0].tune==3,"the gallery launches Onslaught with the saved kit");
    // A named rendering fixture, isolated at the opening tick. Stack all
    // four penalties above a live contract and overlap a mark with an elite.
    // Nothing from this fixture is stepped, sent on the wire or banked.
    {
        auto& world=s->sim->state;
        auto& self=world.players[0];
        self.afflictions={2.5f,1.7f,1.2f,.8f};
        self.risk=2;self.shield=16;self.trait=75;self.tempo=1.45f;
        if(world.enemyCount) {
            auto& elite=world.enemies[0];
            elite.kind=EnemyKind::Elite;elite.affix=Affix::Rupture;
            elite.pos=self.pos+Vec2{2.25f,-1.25f};
            self.focus=elite.id;
        }
        frame();snap("fixture-status");
        check(!s->authority.tick && s->shown.players[0].trait==75 && s->career.earned(d)==500,
              "render stacked afflictions and Lock-on without advancing the simulation");
    }
    s.reset();s=std::make_unique<Session>(opts,true);frame();
    check(s->ui.screen==UiScreen::Title && s->ui.difficulty()==Difficulty::Onslaught &&
          s->ui.diver()==d && s->career.earned(d)==500,"difficulty, diver and career survive reopening");
    check(!errors,"no errors in the private profile flow");
    std::cout<<checks<<" checks, isolated profile round trip\n";
}
