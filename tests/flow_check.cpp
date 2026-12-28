// Integration harness for a real raylib desktop context. Exercises the app,
// UI, input, simulation and renderer using only the hidden window's events.
// This never generates an OS event or takes foreground focus.
#include "session.hpp"
#include "dedicated.hpp"

using namespace ml;
using runtime::Session;

static int checks;
static void check(bool ok,const char* text) {
    if(!ok)throw std::runtime_error(text);
    std::cout<<"ok "<<++checks<<"  "<<text<<"\n";
}
static void event(unsigned type,int a,int b=0) {
    // raylib 5.5 AutomationEventType
    PlayAutomationEvent({0,type,{a,b,0,0}});
}

static void keyboardFrame(Session& session,bool focused=true) {
    // GLFW polls even while the test window is hidden. Ignore input from a
    // physical pad after each poll. Event 10 only clears raylib's ready bit
    // in this process. The player's controller and the OS are untouched.
    event(10,0);
    session.frameStep(TickDt,focused);
}

static void exercise(Session& s, Options& opts){
    auto frame=[&](){keyboardFrame(s);};
    auto frames=[&](int n){while(n-->0)frame();};
    auto snap=[&](){opts.shots.insert(s.frame);frame();};
    auto tap=[&](int k){event(2,k);frame();event(1,k);frame();};
    auto click=[&](int b){event(6,b);frame();event(5,b);frame();};
    auto phase=[&](){return s.authority.phase;};
    auto reach=[&](RunPhase target,int n){
        while(phase()!=target&&n-->0)frame();
        return phase()==target;
    };
    event(7,1100,405);
    frames(3);
    check(s.ui.screen==UiScreen::Title&&!s.active,"title startup");
    check(s.ui.diver()==Diver::Vesper,"Vesper is the default on a fresh profile");
    snap();
    tap(KEY_ENTER);snap();
    check(s.ui.screen==UiScreen::Gallery && !s.active,"select a mode before the hero");
    tap(KEY_RIGHT);snap();
    check(s.ui.diver()==Diver::Rook,"select the piston hammer in the gallery");
    tap(KEY_D);snap();
    check(s.ui.diver()==Diver::Sable,"select the rail carbine with D");
    tap(KEY_RIGHT);
    check(s.ui.diver()==Diver::Mote,"select Mote from the gallery");
    tap(KEY_RIGHT);
    check(s.ui.diver()==Diver::Vesper,"cycle from Mote back to Vesper");
    tap(KEY_THREE);
    check(s.ui.difficulty()==Difficulty::Onslaught && !s.active,"change difficulty before launch");
    tap(KEY_ESCAPE);tap(KEY_DOWN);tap(KEY_DOWN);tap(KEY_ENTER);
    check(s.ui.screen==UiScreen::Gallery,"pick a guest hero");
    tap(KEY_FOUR);snap();
    check(s.ui.difficulty()==Difficulty::Onslaught,"guest cannot override host settings");
    tap(KEY_ENTER);
    check(s.ui.screen==UiScreen::Join,"navigate to direct co-op");
    snap();tap(KEY_ESCAPE);tap(KEY_ESCAPE);
    tap(KEY_UP);tap(KEY_ENTER);tap(KEY_TWO);tap(KEY_ENTER);
    check(s.ui.screen==UiScreen::Host,"navigate to the host screen");
    snap();tap(KEY_ESCAPE);tap(KEY_ESCAPE);
    tap(KEY_UP);tap(KEY_ENTER);tap(KEY_ENTER);
    check(s.ready&&s.sim&&!s.online&&phase()==RunPhase::Combat,"launch solo from the menu");
    frames(12);
    check(!s.started && s.authority.tick==0,"solo gives the player time to read controls before moving");
    const auto initialPosition=s.authority.players[0].pos;
    event(2,KEY_W);frames(9);event(1,KEY_W);frame();
    check(dist(initialPosition,s.authority.players[0].pos)>.3f,"W moves the player");
    tap(KEY_TWO);
    check(s.authority.players[0].element==Element::Fire,"select fire");
    event(7,635,180);click(MOUSE_BUTTON_RIGHT);
    check(s.authority.players[0].action==Action::Cast,"right click starts a power");
    frames(18);snap();frames(22);
    event(6,MOUSE_BUTTON_LEFT);frames(6);
    check(s.authority.players[0].action==Action::Attack,"left hold starts melee");
    frames(24);
    check(s.authority.players[0].combo!=0,"holding chains another cut");
    event(5,MOUSE_BUTTON_LEFT);frames(32);
    tap(KEY_Q);
    check(s.authority.players[0].element==Element::Corruption,"cycle through circuits");
    tap(KEY_SPACE);
    check(s.authority.players[0].dashCd>0.f,"dash edge reaches the simulation");
    event(2,KEY_TAB);snap();event(1,KEY_TAB);frame();
    tap(KEY_ESCAPE);
    check(s.ui.screen==UiScreen::Pause,"open solo pause");
    const auto frozen=s.authority.tick;
    frames(6);snap();
    check(s.authority.tick==frozen,"simulation stays paused");
    tap(KEY_ESCAPE);frames(6);
    check(s.authority.tick>frozen,"resume combat");
    tap(KEY_F2);check(!s.prefs.high,"performance mode");
    tap(KEY_F2);check(s.prefs.high,"restore high quality");
    tap(KEY_F3);check(!s.prefs.motion && !s.uiData(s.authority).motion,"reduce camera and gallery motion");
    tap(KEY_F4);check(!s.prefs.numbers,"hide numbers");
    auto width=GetScreenWidth(),height=GetScreenHeight();
    SetWindowSize(1000,600);frames(3);
    check(GetScreenWidth()==1000&&GetScreenHeight()==600,"live resize");
    SetWindowSize(width,height);frames(3);
    check(GetScreenWidth()==width&&GetScreenHeight()==height,"restore original window");
    // Allow enemies to kill a real, unattended player. This covers a path
    // the combat pilot deliberately avoids.
    check(reach(RunPhase::Defeat,2700),"party wipe resolves a solo run");
    snap();WaitTime(.28);frame();
    auto seed=s.authority.seed;
    tap(KEY_ENTER);
    check(s.ready&&s.sim&&phase()==RunPhase::Combat&&s.authority.seed!=seed,"retry creates a fresh run");
    s.pilot=true;
    check(reach(RunPhase::Choice,1800),"fight to the first draft");
    s.pilot=false;frame();WaitTime(.28);snap();
    auto reward=s.authority.players[0].choices[1];
    tap(KEY_TWO);
    check((s.authority.players[0].boons&(1u<<unsigned(reward)))!=0,"install a real second imprint card");
    check(phase()==RunPhase::Travel,"travel after the draft");
    tap(KEY_ESCAPE);tap(KEY_DOWN);tap(KEY_DOWN);tap(KEY_ENTER);
    check(!s.active&&s.ui.screen==UiScreen::Title,"return to title");
    tap(KEY_DOWN);tap(KEY_ENTER);tap(KEY_RIGHT);snap();tap(KEY_ENTER);
    if(internetAvailable()){tap(KEY_DOWN);tap(KEY_ENTER);}
    tap(KEY_ENTER);
    check(s.authority.players[0].diver==Diver::Rook && s.authority.players[0].maxHp==145.f,
          "host form starts Rook at full armor");
    check(s.active&&s.net.hosting()&&s.net.roster()==1,"start isolated loopback host through UI");
    auto prior=s.authority.tick;
    frames(4);
    check(s.authority.tick==prior,"host waits safely for input");
    Net visitor;
    const auto key=std::string(s.net.key());
    const auto port=s.net.port();
    auto pump=[&](auto condition){
        for(int step=0;step<120;++step){
            visitor.poll();frame();visitor.poll();
            if(condition())return true;
            WaitTime(.004);
        }
        return false;
    };
    tap(KEY_ESCAPE);
    check(visitor.join("127.0.0.1",port,key,Diver::Sable),"guest connects while the host is sharing an invite");
    State remote{};
    check(pump([&]{return visitor.receive(remote);})&&visitor.slot()==1&&remote.tick==0,
          "a guest sees the initial chamber before the run");
    check(remote.players[0].diver==Diver::Rook && remote.players[1].diver==Diver::Sable &&
          remote.players[1].maxHp==78.f,"mixed identities in the lobby snapshot");
    Input early{};early.move={1,0};early.attack=true;
    visitor.submit(early);
    for(int i=0;i<12;i++){keyboardFrame(s,false);visitor.poll();}
    check(s.ui.screen==UiScreen::Pause&&s.authority.tick==0&&!s.started,
          "a guest cannot start the fight while the host is away");
    tap(KEY_ESCAPE);frames(3);
    check(s.authority.tick==0,"returning from the invite menu does not start combat");
    visitor.close();
    check(pump([&]{return !s.authority.players[1].active;}),"a guest can leave the lobby");
    event(2,KEY_W);frames(4);event(1,KEY_W);frame();
    check(s.authority.tick>prior,"host starts on movement");
    tap(KEY_ESCAPE);prior=s.authority.tick;
    frames(6);
    check(s.authority.tick==prior,"host without guests can pause");
    check(visitor.join("127.0.0.1",port,key,Diver::Sable),"guest submits invite");
    remote={};
    check(pump([&]{return visitor.receive(remote);})&&visitor.slot()==1&&s.authority.players[1].active,
          "guest admission updates the paused host");
    check(s.ui.screen==UiScreen::Pause&&s.authority.tick>prior,"a live party resumes under the host menu");
    Input select{};
    select.element=2;
    visitor.submit(select);
    check(pump([&]{return s.authority.players[1].element==Element::Corruption;}),"guest selects a circuit");
    visitor.close();
    check(pump([&]{return !s.authority.players[1].active;}),"departure updates the displayed roster");
    prior=s.authority.tick;frames(3);
    check(s.authority.tick==prior,"solo host refreezes under the open menu");
    check(visitor.join("127.0.0.1",port,key,Diver::Rook),"resubmit the same invite with a changed menu selection");
    remote={};
    check(pump([&]{return visitor.receive(remote);})&&visitor.slot()==1&&remote.players[1].active&&
          remote.players[1].element==Element::Corruption,"same guest recovers the original seat and circuit");
    check(remote.players[1].diver==Diver::Sable&&s.shown.players[1].diver==Diver::Sable,
          "resumed diver keeps the carbine on both screens");
    visitor.close();
    check(pump([&]{return !s.authority.players[1].active;}),"final guest exits");
    tap(KEY_DOWN);tap(KEY_DOWN);tap(KEY_ENTER);
    check(!s.active&&!s.net.hosting()&&s.ui.screen==UiScreen::Title,"host teardown");
    // A true guest occupies seat zero, waits for a second person, then
    // starts combat from the same desktop controls used during normal play.
    Net dedicated,partner;
    check(dedicated.host(0,{},true,true,2),"start a standalone private host");
    auto district=generateMap(24017);
    DedicatedRun game(dedicated,district,runtime::Clock::now());
    UiCommand join{};
    join.action=UiAction::Join;join.key=dedicated.key();join.diver=Diver::Sable;
    join.address="127.0.0.1";join.port=dedicated.port();
    check(s.apply(join),"connect desktop to private host");
    auto advanceRoom=[&](){
        dedicated.poll();partner.poll();
        if(game.tick(runtime::Clock::now())!=DedicatedRun::Status::Running)
            throw std::runtime_error("Unexpected test server closure");
        frame();
    };
    auto awaitRoom=[&](auto condition){
        for(int i=0;i<150&&!condition();i++){advanceRoom();WaitTime(.002);}
        return condition();
    };
    check(awaitRoom([&]{return s.ready&&s.slot==0&&s.net.dedicated()&&s.net.startParty()==2;}),
          "first guest sees the server's party requirement");
    auto entry=s.shown.players[0].pos;
    event(2,KEY_W);
    for(int i=0;i<10;i++)advanceRoom();
    event(1,KEY_W);advanceRoom();
    check(!game.started() && !s.authority.tick && dist(entry,s.shown.players[0].pos)<.005f,
          "waiting guest stays put while party size is unmet");
    snap();
    check(partner.join("127.0.0.1",join.port,join.key,Diver::Rook),"second player requests the available seat");
    check(awaitRoom([&]{return s.net.roster()==3&&s.authority.players[1].active;}),
          "party threshold reached without a phantom host");
    check(!game.started(),"arrival alone leaves the lobby still");
    check(s.shown.players[0].diver==Diver::Sable&&s.shown.players[1].diver==Diver::Rook,
          "dedicated guest zero has Sable and sees Rook");
    snap();
    event(2,KEY_W);
    const bool action=awaitRoom([&]{return s.authority.tick>2;});
    event(1,KEY_W);advanceRoom();
    check(action && dist(entry,s.authority.players[0].pos)>.05f,"first guest starts combat with W");
    partner.close();
    check(awaitRoom([&]{return s.net.roster()==1&&s.authority.tick>6;}),
          "a departed partner does not pause an active dedicated run");
    tap(KEY_ESCAPE);tap(KEY_DOWN);tap(KEY_ENTER);
    check(!s.active && s.ui.screen==UiScreen::Title,"slot zero leaves via guest controls");
    dedicated.close();
    tap(KEY_ESCAPE);tap(KEY_ENTER);
    check(s.quit,"quit requires explicit confirmation");
    check(errors==0,"no renderer or runtime errors");
}

#include "profile_flow.inl"
#include "recovery_flow.inl"
#include "crew_flow.inl"
#include "stack_flow.inl"
#include "frontier_flow.inl"
#include "history_flow.inl"

static bool flowRequested(const char* name){
#ifdef _MSC_VER
    char flag[8]{};
    std::size_t size=0;
    return getenv_s(&size,flag,sizeof(flag),name)==0 && std::string_view(flag)=="1";
#else
    const auto* flag=std::getenv(name);
    return flag && std::string_view(flag)=="1";
#endif
}

int main(int argc,char** argv){
    try {
        Options options(argc,argv);
        if(options.out.empty()||options.hidden||options.fixed||!options.silent)
            throw std::runtime_error("Use --mute --out <empty directory> --log <test file>");
        options.loopback=true;
        sessionLog.open(options.log);
        SetTraceLogCallback(logOutput);
        SetConfigFlags(FLAG_WINDOW_HIDDEN|FLAG_WINDOW_UNFOCUSED|FLAG_WINDOW_ALWAYS_RUN|FLAG_WINDOW_RESIZABLE);
        InitWindow(1280,720,"Motherland test");
        SetExitKey(KEY_NULL);
        if(!IsWindowReady())throw std::runtime_error("Hidden desktop context unavailable");
        if(flowRequested("ML_HISTORY_FLOW"))historyFlow(options);
        else if(flowRequested("ML_STACK_FLOW"))stackFlow(options);
        else if(flowRequested("ML_FRONTIER_FLOW"))frontierFlow(options);
        else if(flowRequested("ML_CREW_FLOW"))crewFlow(options);
        else if(recoveryFlowRequested())recoveryFlow(options);
        else if(options.menu)profileFlow(options);
        else {
            auto s=std::make_unique<Session>(options,false);
            s->rng.seed(26122026);
            exercise(*s,options);
            std::cout<<checks<<" checks, "<<s->frame<<" displayed frames\n";
        }
        CloseWindow();return 0;
    }catch(const std::exception& e){
        std::cerr<<"Flow test failed after "<<checks<<" checks: "<<e.what()<<'\n';
        if(IsWindowReady())CloseWindow();
        return 1;
    }
}
