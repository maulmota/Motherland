// Exercise opt-in through the real menus and a disposable profile. Never
// direct the fixture at an installed player's RunHistory.
static void historyFlow(Options& opts){
    localProfile(opts.out);
    opts.menu=true;
    SetWindowSize(opts.width?opts.width:1440,opts.height?opts.height:810);
    const auto folder=storage()/"RunHistory";
    auto files=[&]{
        std::vector<fs::path> result;
        if(fs::is_directory(folder))
            for(const auto& f:fs::directory_iterator(folder))if(f.path().extension()==".json")result.push_back(f.path());
        return result;
    };
    auto s=std::make_unique<Session>(opts);
    auto frame=[&]{keyboardFrame(*s);};
    auto tap=[&](int key){event(2,key);frame();event(1,key);frame();};
    auto shot=[&](const char* tag){
        std::cout<<"history shot "<<tag<<" frame "<<s->frame<<'\n';
        opts.shots.insert(s->frame);frame();opts.shots.clear();
    };
    s->rng.seed(24017);
    event(7,10,10);frame();frame();frame();
    check(!s->history.enabled() && !fs::exists(folder),"history defaults to off on a new profile");
    tap(KEY_F8);
    check(s->history.enabled() && s->uiData(s->shown).runHistory,"F8 opts this profile in");
    shot("title");
    tap(KEY_ENTER);tap(KEY_TWO);tap(KEY_ENTER);frame();
    check(s->ready && !s->started,"menu starts an idle run");
    tap(KEY_F8);
    check(s->history.enabled(),"unpaused play ignores F8");
    event(2,KEY_W);for(int i=0;i<12;++i)frame();event(1,KEY_W);frame();
    tap(KEY_ESCAPE);frame();
    check(s->ui.screen==UiScreen::Pause && s->authority.tick>0,"live combat paused");
    shot("pause");
    tap(KEY_ESCAPE);frame();
    s->title();frame();s->history.flush();
    auto notes=files();
    check(notes.size()==1 && !s->history.takeFailure(),"one local file after a real menu exit");
    std::ifstream in(notes.front(),std::ios::binary);
    const std::string text(std::istreambuf_iterator<char>{in},{});
    check(text.find("\"outcome\":\"abandoned\"")!=std::string::npos &&
          text.find("\"role\":\"solo\"")!=std::string::npos &&
          text.find("\"source\":\"human\"")!=std::string::npos,"saved an unfinished solo record");
    in.close();s.reset();
    Options simulation=opts;
    simulation.autopilot=true;
    auto demo=std::make_unique<Session>(simulation);
    check(!demo->history.enabled() && !demo->history.setEnabled(true),"automated pilots cannot access the profile journal");
    demo.reset();
    s=std::make_unique<Session>(opts);frame();
    check(s->history.enabled(),"opt-in survives a restart");
    tap(KEY_F8);
    check(!s->history.enabled(),"F8 turns off future history");shot("off");
    tap(KEY_ENTER);tap(KEY_ENTER);frame();tap(KEY_A);s->title();frame();
    s.reset();
    check(files()==notes && !errors,"opt-out preserves previous records and adds no new one");
    // Exercise two independent client journals against a live ENet host.
    // Both use this test directory. No player directory is consulted.
    s=std::make_unique<Session>(opts);
    check(s->history.setEnabled(true),"allow a co-op fixture");
    auto peer=std::make_unique<Session>(opts);
    UiCommand room;
    room.action=UiAction::Host;room.difficulty=Difficulty::InsaneIII;
    room.diver=Diver::Rook;room.seed=24017;room.port=0;
    check(s->apply(room) && peer->history.enabled(),"isolated host ready");
    UiCommand join;
    join.action=UiAction::Join;join.address="127.0.0.1";join.diver=Diver::Sable;
    join.port=s->net.port();join.key=s->net.key();
    check(peer->apply(join),"guest connecting");
    auto connect=[&]{
        s->network();
        // A real frame publishes the current lobby while waiting for input.
        if(!s->started)s->net.publish(s->authority);
        peer->network();
        WaitTime(.002);
    };
    for(int i=0;i<250 && (!peer->ready || s->net.roster()!=3);++i)connect();
    check(peer->ready && peer->slot==1 && s->net.roster()==3,"two local players admitted");
    s->started=true;
    for(int i=0;i<45;++i){
        s->advance(TickDt,true);
        connect();
    }
    check(s->authority.tick>10 && peer->authority.tick>1,"guest sees confirmed play");
    const auto key=s->net.key();
    const std::string secret(key);
    peer->title();s->title();peer->history.flush();s->history.flush();
    const auto pair=files();
    check(pair.size()==3 && !s->history.takeFailure() && !peer->history.takeFailure(),"host and guest records coexist");
    bool hosted=false,joined=false;
    for(const auto& note:pair){
        if(note==notes.front())continue;
        std::ifstream read(note,std::ios::binary);
        const std::string body(std::istreambuf_iterator<char>{read},{});
        check(body.find("\"humans\":2,\"bots\":0")!=std::string::npos &&
              body.find("\"difficulty\":\"INSANE III\"")!=std::string::npos &&
              body.find(secret)==std::string::npos && body.find("127.0.0.1")==std::string::npos,
              "human co-op includes confirmed party size without connection data");
        hosted|=body.find("\"role\":\"host\"")!=std::string::npos && body.find("\"hero\":\"Rook\"")!=std::string::npos;
        joined|=body.find("\"role\":\"guest\"")!=std::string::npos && body.find("\"hero\":\"Sable\"")!=std::string::npos;
    }
    check(hosted && joined,"each player receives only their own hero report");
    std::cout<<checks<<" history flow checks passed\n";
}
