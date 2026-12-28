// ML_FRONTIER_FLOW=1 motherland_flow --mute --out <fresh directory> --log <log>
// Hidden-window integration only. No career, profile, OS events or real run history.
// Gear, health and a charged ultimate are explicit late-run test fixtures.
#include "run_clock.hpp"
static void frontierFlow(Options& opts){
    opts.menu=true;
    if(opts.width && opts.height)SetWindowSize(opts.width,opts.height);
    auto desktop=std::make_unique<Session>(opts,false);
    auto& s=*desktop;
    s.rng.seed(28122026);
    auto frame=[&]{keyboardFrame(s);};
    auto frames=[&](int n){while(n-->0)frame();};
    auto tap=[&](int k){event(2,k);frame();event(1,k);frame();};
    auto shot=[&](const std::string& name){
        std::cout<<"frontier shot "<<name<<" frame "<<s.frame<<'\n';
        opts.shots.insert(s.frame);frame();opts.shots.clear();
    };
    auto settle=[&]{frame();WaitTime(.28);frame();};
    const auto w=GetScreenWidth(),h=GetScreenHeight();
    event(7,16,16);frames(3);
    check(!s.active && !s.useProfile,"offline menu, no live profile");
    tap(KEY_ENTER);tap(KEY_A);tap(KEY_SEVEN);
    tap(KEY_LEFT_BRACKET);tap(KEY_LEFT_BRACKET);
    check(s.ui.diver()==Diver::Mote && s.ui.difficulty()==Difficulty::InsaneIII,"Mote and seventh tier in gallery");
    settle();shot("mage");
    tap(KEY_T);settle();shot("kit");tap(KEY_ESCAPE);
    for(int scene=0;scene<3;++scene) {
        const bool rain=scene!=0,storm=scene==2;
        if(rain){
            s.title();frame();tap(KEY_ENTER);
            if(!storm)tap(KEY_RIGHT_BRACKET);
            tap(storm?KEY_SIX:KEY_TWO);
        }
        tap(KEY_ENTER);
        check(s.sim && s.ready && s.authority.players[0].diver==Diver::Mote,"mage deployed from gallery");
        check(themeFor(s.map.seed)==(rain?Theme::Rain:Theme::Frost),"picked storm district");
        auto& state=s.sim->state;
        auto& p=state.players[0];
        p.invuln=200;
        const std::string label=storm?"storm":rain?"rain":"frost";
        event(7,w*2/3,h*2/5);
        event(2,KEY_W);frames(15);event(1,KEY_W);frames(22);
        shot(label);
        event(2,KEY_TAB);frame();shot(label+"map");event(1,KEY_TAB);frame();
        if(!rain) {
            event(2,KEY_I);frame();
            const auto clock=state.runTicks;
            check(s.ui.inventoryOpen() && !itemTotal(p),"empty salvage overlay");
            shot("empty");frames(3);
            tap(KEY_TWO);
            check(s.lootFocus==2 && p.element==Element::Arc && state.runTicks==clock,
                  "changing loot focus while paused does not switch schools");
            check(clock==state.runTicks,"inspecting salvage pauses solo time");
            event(1,KEY_I);frames(2);
            check(!s.ui.inventoryOpen() && state.runTicks>clock,"resumes solo time");
            check(p.items.focus==LootFocus::Tempo,"selected focus reaches the next simulation tick");
            for(int i=0;i<itemCount;++i)p.items.copies[i]=std::uint16_t(1+((i*7)%5));
            p.items.last=ItemId::Husk;p.items.received=state.runTicks;p.items.spent=true;
            state.arsenal=std::uint8_t(itemTotal(p));frames(4);
            event(2,KEY_I);frame();shot("full");tap(KEY_ONE);shot("hunt");tap(KEY_Q);
            event(1,KEY_I);frames(2);
            check(p.items.focus==LootFocus::Any && p.element==Element::Arc,"Q restores unbiased drops");
            p.items={};
            for(auto id:{ItemId::Foil,ItemId::Kestrel,ItemId::Rewind,ItemId::Bell,ItemId::Mantle,ItemId::Reverb,ItemId::Spectrum})
                p.items.copies[unsigned(id)]=std::uint16_t(1+int(id)%3);
            p.items.last=ItemId::Kestrel;p.items.received=state.runTicks;
            state.arsenal=std::uint8_t(itemTotal(p));
            frames(13);shot("drop");event(2,KEY_I);frame();shot("build");event(1,KEY_I);frames(2);
            tap(KEY_TWO);frames(2);
            check(p.element==Element::Fire,"Mote uses slot two for gravity");
            p.charge=3;
            event(6,MOUSE_BUTTON_RIGHT);frame();event(5,MOUSE_BUTTON_RIGHT);frames(20);shot("gravity");
            frames(30);
        }
        tap(rain?KEY_ONE:KEY_THREE);
        p.ultimate=100;tap(KEY_R);frames(15);shot(label+"cast");frames(11);shot(label+"beam");
        frames(26);
        if(!state.kills)state.kills=1; // Direct fixture for the shortcut input.
        event(2,KEY_B);frames(50);
        check(state.summonTicks>30 && state.room==0,"a tap cannot skip districts");
        shot(label+"call");
        frames(40);event(1,KEY_B);frames(16);
        check(state.room==RoomCount-1 && state.skipped==RoomCount-1 &&
              state.bossForm==(rain?BossForm::Maelstrom:BossForm::Whiteout),
              "hold brings the party into the marked arena");
        int bosses=0;
        for(int i=0;i<state.enemyCount;++i)bosses+=state.enemies[i].kind==EnemyKind::Boss;
        check(bosses==(storm?4:rain?1:5),"full boss roster");
        shot(label+"arrival");frames(76);shot(label+"boss");
        frames(70);shot(label+"battle");
        tap(KEY_ESCAPE);settle();shot(label+"pause");tap(KEY_ESCAPE);
        check(!errors && !s.online && s.ui.screen==UiScreen::Playing,"resume without a renderer error");
    }
    // The road sample begins in a fresh Standard run. Use ordinary pilot
    // inputs up to the first card, then stand still to attract a patrol.
    s.title();frame();tap(KEY_ENTER);tap(KEY_TWO);tap(KEY_G);tap(KEY_ENTER);
    check(s.sim && s.authority.difficulty==Difficulty::Standard && s.bots==1,"fresh standard road run with one ally");
    auto& road=s.sim->state;
    s.pilot=true;
    for(int i=0;i<60*120 && road.phase==RunPhase::Combat;++i)s.advance(TickDt,true);
    s.pilot=false;
    check(road.phase==RunPhase::Choice && road.kills>0,"reach the first draft without a fixture");
    settle();tap(KEY_TWO);frames(10);
    check(road.phase==RunPhase::Travel && !road.remaining && road.patrolTicks>420,
          "the road starts with an eight second patrol warning");
    shot("road");
    for(int i=0;i<60*12 && !road.remaining;++i)s.advance(TickDt,true);
    check(road.phase==RunPhase::Travel && road.remaining>0,"hunters arrive without entering an arena");
    // Aim the real reticle at an approaching scout. An attack order on
    // the road should wake our ally without voting for either route.
    Vector2 aim{};
    bool spotted=false;
    for(int i=0;i<240 && !spotted;++i) {
        s.advance(TickDt,true);
        const auto& hero=road.players[0];
        for(int j=0;j<road.enemyCount;++j) {
            const auto& e=road.enemies[j];
            if(e.hp<=0 || e.action==EnemyAction::Dead || dist(hero.pos,e.pos)>6.5f ||
               !s.map.clearSegment(hero.pos,e.pos))continue;
            aim=GetWorldToScreen({e.pos.x,.52f,e.pos.z},s.camera);
            spotted=aim.x>12 && aim.x<w-12 && aim.y>35 && aim.y<h-55;
            if(spotted)break;
        }
    }
    check(spotted,"a live patrol approaches the crew");
    event(7,int(std::lround(aim.x)),int(std::lround(aim.y)));
    tap(KEY_G);
    check(road.focusOrder.target && !road.grid.calls && s.shown.focusOrder.target==road.focusOrder.target,
          "G marks a patrol independently of a route vote");
    shot("patrol");
    int ally=-1;
    for(int i=1;i<MaxPlayers;++i)
        if((road.bots&(1u<<i)) && road.players[i].active)ally=i;
    check(ally>=0,"find the active AI teammate");
    bool joined=false;
    for(int i=0;i<125 && !joined;++i) {
        s.advance(TickDt,true);
        const auto action=road.players[ally].action;
        joined=action==Action::Attack || action==Action::Cast;
    }
    check(joined && road.phase==RunPhase::Travel,"ally engages the marked patrol");
    frames(8);shot("patrolfight");
    event(2,KEY_B);frames(summonDuration+1);event(1,KEY_B);frames(3);
    check(road.phase==RunPhase::Combat && road.room==RoomCount-1 && road.skipped==RoomCount-2 &&
          road.remaining==1 && road.patrolTicks==patrolGrace && !errors,"leave the live patrol for the guardian");
    std::cout<<checks<<" frontier flow checks passed\n";
}
