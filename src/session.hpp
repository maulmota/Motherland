#pragma once
#include "runtime.hpp"
#include "presentation.hpp"
#include "targeting.hpp"
#include "rewards.hpp"
#include "aftermath.hpp"
#include "audio.hpp"
#include "fx.hpp"
#include "guest.hpp"
#include "net.hpp"
#include "lan.hpp"
#include <iostream>
#include "pilot.hpp"
#include "ui.hpp"
#include <bit>
#include <chrono>
#include <cstring>
#include <random>
#include <numeric>
#include <memory>
#include <stdexcept>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#ifndef ML_GAME_BUILD
#define ML_GAME_BUILD 0U
#endif
namespace ml::runtime {
using Clock=std::chrono::steady_clock;
inline double secondsSince(Clock::time_point t){return std::chrono::duration<double>(Clock::now()-t).count();}
inline bool terminal(const State& s){return s.phase==RunPhase::Victory||s.phase==RunPhase::Defeat;}

struct Session {
    const Options& opts;
    Preferences prefs;
    Career career;
    Rewards rewards;
    Targeting targeting;
    bool alternate{},proceed{},cursorHidden{},justUnlocked{},careerOK{true};
    std::uint8_t tune{},unlockedSwaps{};
    int finishTicks{},ultimateCount{};
    float pilotAim{};
    std::mt19937 rng{std::random_device{}()};
    Map map{};
    State shown{},authority{};
    std::unique_ptr<Sim> sim;
    Net net;
    GuestView guest;
    Renderer renderer;
    Ui ui;
    DamageText numbers;
    Fx fx;
    Aftermath scars;
    Impact impact;
    Finale finale;
    DuelFrame duel;
    CrowdFrame crowd;
    PartySpacing spacing;
    Mixer mixer;
    Controls controls;
    FollowCamera follow;
    Camera3D camera{};
    std::ofstream raw,eventLog;
    std::ostream* video{};
    std::string address;
    Clock::time_point lastSnapshot{};
    std::vector<double> framesMs;
    Clock::time_point start{Clock::now()};
    uint32_t epoch{};
    double accumulator{};
    float clock{},motionTime{};
    int endHold{},slot{-1},selection{-1},frame{},drawn{},maxTeam{},peak{},maxTris{},initialTicks{},peakTick{},observedPeers{};
    bool active{},online{},quit{},ready{},skipClock{},lost{},changed{},testMenu{},pausedLast{},started{};
    bool pilot{},waitForRelease{},remoteResults{};
    bool useProfile{};
    Diver selected{Diver::Vesper};
    Difficulty difficulty{Difficulty::Standard};
    int peakCharge{},rails{},quakes{},peakLiving{},triggers{};
    int peakFrame{},firstCall{-1},jammed{},answered{};
    CallPhase lastCall{};
    Party resultRoster{};
    std::uint8_t resultSlots{};
    explicit Session(const Options& o,bool profile=true):opts(o),mixer(!o.silent||o.audioCheck),useProfile(profile&&!o.hidden&&!o.fixed){
        if(!opts.mix.empty() && !mixer.beginCapture(opts.mix))throw std::runtime_error("Cannot open the offline mix");
        if(useProfile){
            prefs.load();
            careerOK=career.load(storage()/"career.dat");
            if(!careerOK)ui.notify("Progress could not be read. Your existing record will be preserved.");
            else if(career.recovered())ui.notify("Recovered progress from the last good save.");
        }
        ui.setPresets(prefs.presets);
        difficulty=opts.difficulty.value_or((opts.self||opts.autopilot)?Difficulty::Standard:prefs.difficulty);
        ui.setDifficulty(difficulty);
        // A reproducible demo never inherits the previous interactive fighter.
        selected=opts.diver.value_or((opts.autopilot||opts.self)?Diver::Vesper:prefs.diver);
        ui.setDiver(selected);
        if(opts.low)prefs.high=false;
        if(opts.silent)prefs.mute=true;
        follow.goal=opts.zoom>0.f?opts.zoom:prefs.zoom;
        if(opts.stream=="-"){
#ifdef _WIN32
            const int handle=_fileno(stdout);
            if(handle<0 || _setmode(handle,_O_BINARY)==-1)
                throw std::runtime_error("Redirect stdout to a binary file or encoder");
#endif
            video=&std::cout;
        }else if(!opts.stream.empty()){
            raw.open(opts.stream,std::ios::binary);
            if(!raw)throw std::runtime_error("Capture output could not be opened");
            video=&raw;
        }
        if(!opts.events.empty()){
            eventLog.open(opts.events);
            if(!eventLog)throw std::runtime_error("Event log could not be opened");
        }
        if(!opts.menu && (opts.host||!opts.join.empty()||opts.standalone)){
            UiCommand cmd;
            cmd.action=opts.host?UiAction::Host:!opts.join.empty()?UiAction::Join:UiAction::Solo;
            cmd.address=opts.join;cmd.key=opts.key;cmd.port=opts.port;cmd.seed=opts.seed;cmd.diver=selected;
            cmd.alternate=opts.alternate;
            cmd.difficulty=difficulty;
            if(!apply(cmd))throw std::runtime_error(std::string("Could not start game. ")+std::string(net.status()));
            pilot=opts.autopilot;
        }
    }
    ~Session(){
        if(cursorHidden)ShowCursor();
        if(useProfile && careerOK && career.dirty())career.save(storage()/"career.dat");
        if(useProfile && changed){
            prefs.zoom=follow.goal;
            prefs.save();
        }
    }
    UiFrame uiData(const State& data) const {
        return {data,map,camera,ready?slot:-1,online,net.hosting(),net.status(),net.key(),prefs.mute,
            IsWindowFullscreen()||IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE),net.ping(),net.port(),address,
            (online && ready && !net.hosting())?float(secondsSince(lastSnapshot)):0.f,net.dedicated()||remoteResults,net.startParty(),&career,remoteResults,justUnlocked,unlockedSwaps,pilot||opts.autopilot,prefs.motion};
    }
    void resetPresentation(){
        remoteResults=false;proceed=false;finishTicks=endHold=0;
        targeting.clear();
        guest.reset();fx.reset();scars.reset();impact.clear();finale.clear();duel.clear();crowd.clear();spacing.clear();numbers.clear();follow.reset();
        mixer.reset();controls.clear();selection=-1;clock=motionTime=0;accumulator=0;
        skipClock=true;ready=false;shown={};authority={};
    }
    void setupMap(uint32_t seed){
        sim.reset();resetPresentation();started=false;observedPeers=0;
        resultSlots=0;peakCharge=rails=quakes=ultimateCount=0;
        map=generateMap(seed);renderer.rebuild(map);
        TraceLog(LOG_INFO,"Motherland: new run seed %u game version %08x",seed,unsigned(ML_GAME_BUILD));
    }
    void localRun(std::optional<uint32_t> seed,int theme=-1){
        uint32_t firstSeed=seed.value_or(static_cast<uint32_t>(rng()));
        if(!seed && theme>=0 && theme<4)firstSeed=(firstSeed&~3u)|((static_cast<unsigned>(theme)+1u)&3u);
        setupMap(firstSeed);
        sim=std::make_unique<Sim>(map,selected,alternate,1,0,tune,difficulty);
        slot=0;sim->setRoster(online?net.roster():1,0,online?net.party():Party{},online?net.alternates():0);
        beginDistrict(false);
    }
    void beginDistrict(bool crossing){
        justUnlocked=false;unlockedSwaps=0;
        rewards.enter(sim->state,slot,false,crossing);
        authority=shown=sim->state;
        pilotAim=shown.players[slot].yaw;
        if(online)net.publish(authority);
        // A menu click can remain down for several frames. It is never the first cut.
        waitForRelease=IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        epoch=net.epoch();ready=true;
        camera=follow.update(shown.players[0],0,0,0);
        fx.update(shown,0,0);scars.update(shown,map,0);
        shown.eventCount=0;ui.startPlay();
    }
    void cross(){
        if(!sim || (online && !net.hosting()) || !sim->nextDistrict(map))return;
        resetPresentation();
        started=false;resultSlots=0;observedPeers=0;
        renderer.rebuild(map);
        beginDistrict(true);
    }
    void award(const State& data){
        if(pilot || opts.autopilot || !useProfile || !careerOK || slot<0 || slot>=MaxPlayers)return;
        const auto d=data.players[slot].diver;
        const bool locked=!career.unlocked(d);
        const auto previous=career.swapMask(d);
        if(!rewards.collect(data,slot,career))return;
        if(locked && career.unlocked(d))justUnlocked=true;
        unlockedSwaps|=std::uint8_t(career.swapMask(d)&~previous);
        if(!career.save(storage()/"career.dat"))
            ui.notify("Progress is in memory. The game will retry saving.");
    }
    void title(){
        active=online=ready=pilot=false;slot=-1;sim.reset();net.close();resetPresentation();
        ui.toTitle();
    }
    bool apply(const UiCommand& cmd){
        if(cmd.action==UiAction::Solo||cmd.action==UiAction::Host||cmd.action==UiAction::Join){
            if(!validDiver(cmd.diver))return false;
            selected=cmd.diver;
            if(cmd.action!=UiAction::Join) {
                if(!validDifficulty(cmd.difficulty))return false;
                difficulty=cmd.difficulty;
                ui.setDifficulty(difficulty);
            }
            alternate=cmd.alternate && (career.unlocked(selected)||opts.autopilot||opts.hidden);
            tune=cmd.tune&career.swapMask(selected);
            ui.setDiver(selected);
        }
        switch(cmd.action){
            case UiAction::None:return true;
            case UiAction::Title:title();break;
            case UiAction::Quit:quit=true;break;
            case UiAction::Mute:prefs.mute=!prefs.mute;changed=true;break;
            case UiAction::Fullscreen:
#ifdef __APPLE__
                ToggleFullscreen();
#else
                ToggleBorderlessWindowed();
#endif
                skipClock=true;break;
            case UiAction::Choose:selection=cmd.choice;break;
            case UiAction::Proceed:
                if(ready && authority.phase==RunPhase::Victory && !remoteResults){
                    if(sim)cross();
                    else if(net.dedicated())proceed=true;
                }
                break;
            case UiAction::Restart:
                if(!online||net.hosting())localRun({});
                break;
            case UiAction::Host:
                net.close();
                if(!net.host(opts.loopback && !opts.host?0:cmd.port,cmd.key,opts.loopback)){
                    ui.notify(net.status());return false;
                }
                address=opts.loopback?"127.0.0.1":localIPv4();
                online=active=true;localRun(cmd.seed,cmd.theme);break;
            case UiAction::Solo:
                net.close();online=false;active=true;localRun(cmd.seed,cmd.theme);break;
            case UiAction::Join:
                sim.reset();resetPresentation();slot=-1;epoch=0;
                if(!net.join(cmd.address,cmd.port,cmd.key,selected,alternate,tune)){
                    online=active=false;ui.notify(net.status());return false;
                }
                online=active=true;ui.startPlay();break;
        }
        if(cmd.action!=UiAction::Mute && cmd.action!=UiAction::Choose)mixer.confirm();
        return true;
    }
    void advancedOptions(){
        auto toggle=[&](KeyboardKey key,bool& v,const char* yes,const char* no){
            if(IsKeyPressed(key)){v=!v;ui.notify(v?yes:no);changed=true;}
        };
        toggle(KEY_F2,prefs.high,"Reflections and contact shadows on","Performance mode");
        toggle(KEY_F3,prefs.motion,"Camera motion on","Reduced camera motion");
        toggle(KEY_F4,prefs.numbers,"Damage numbers on","Damage numbers off");
    }
    void network(){
        if(!online||remoteResults)return;
        const bool keepResult=ready && terminal(authority) && net.dedicated();
        net.poll();
        if(!net.connected()&&!net.joining()){
            // A remote server hosts one run. Keep the completed scorecard
            // readable after it exits instead of offering a stale reconnect.
            if(keepResult){remoteResults=true;net.close();return;}
            auto why=std::string(net.status());
            TraceLog(LOG_WARNING,"Connection ended: %s",why.c_str());
            const bool guestForm=!sim;
            lost=true;title();
            if(guestForm)ui.screen=UiScreen::Join; // Form retains the invite in memory for a retry.
            ui.notify(why.empty()?"Connection ended":why);
            if(opts.hidden)quit=true;
            return;
        }
        if(net.hosting()){
            // A disconnect and a join can share a render frame. Observe the
            // empty slot even when the occupied bitmask is identical afterwards.
            const auto mask=net.roster(),vacated=net.takeVacated(),resumed=net.takeResumed();
            std::uint8_t current=0;
            for(int i=0;i<MaxPlayers;i++)if(authority.players[i].active)current|=std::uint8_t(1u<<i);
            if(sim && (vacated || resumed || current!=mask)){
                if(vacated)sim->setRoster(std::uint8_t(mask & ~vacated),resumed,net.party(),net.alternates());
                sim->setRoster(mask,resumed,net.party(),net.alternates());
                authority=shown=sim->state;
                authority.eventCount=shown.eventCount=0;
                observe(authority);
            }
            return;
        }
        if(!net.connected())return;
        State packet{};
        if(!net.receive(packet))return;
        lastSnapshot=Clock::now();
        slot=net.slot();
        if(!ready || packet.seed!=map.seed || epoch!=net.epoch()) {
            const bool crossing=ready && packet.depth>1 && packet.depth==authority.depth+1u
                               && packet.runSeed==authority.runSeed;
            rewards.enter(packet,slot,!ready && net.resumed(),crossing);
            justUnlocked=false;unlockedSwaps=0;
            setupMap(packet.seed);epoch=net.epoch();
            initialTicks=int(packet.tick);ready=true;clock=float(packet.tick)*TickDt;
            shown=packet;
            pilotAim=shown.players[slot].yaw;
            if(packet.players[slot].diver!=selected)
                ui.notify("Rejoined as "+std::string(diverName(packet.players[slot].diver))+".");
            camera=follow.update(shown.players[slot],0,0,0);
            if(ui.screen!=UiScreen::Playing)ui.startPlay();
        }
        authority=packet;
        award(authority);
        guest.receive(packet,slot,net.acknowledged());
    }
    void observe(const State& data){
        int team=0;
        for(auto& p:data.players)team+=p.active;
        // The host stays alive to deliver the terminal snapshot after guests
        // start closing. Preserve the finishing roster for the run receipt.
        if(!resultSlots && terminal(data)){
            for(int i=0;i<MaxPlayers;i++)if(data.players[i].active){
                resultSlots|=std::uint8_t(1u<<i);
                resultRoster[i]=data.players[i].diver;
            }
        }
        if(team!=observedPeers){
            if(online && observedPeers){
                if(team>observedPeers)ui.notify("A diver joined the run.");
                else if(team<observedPeers)ui.notify("A diver left the run.");
            }
            TraceLog(LOG_INFO,"Motherland: party %d, slot %d tick %u",team,slot,data.tick);
            observedPeers=team;
        }
        maxTeam=std::max(maxTeam,team);peak=std::max(peak,data.enemyCount);
        if(data.remaining>peakLiving){peakFrame=frame;peakLiving=data.remaining;}
        if(lastCall!=data.call.phase) {
            lastCall=data.call.phase;
            if(lastCall==CallPhase::Calling && firstCall<0)firstCall=frame;
            if(lastCall==CallPhase::Jammed)++jammed;
            if(lastCall==CallPhase::Answered)++answered;
        }
        peakTick=std::max(peakTick,int(data.tick));
    }
    void present(float dt){
        clock+=dt;
        localObjective(shown,map,slot);
        finale.update(shown,dt);
        if(!sim)guest.presentCues(shown);
        targeting.update(shown,slot,dt);
        impact.update(shown,slot,dt,prefs.motion);
        spacing.update(shown,map,slot,dt);
        fx.update(shown,dt,slot);scars.update(shown,map,dt);
        numbers.update(shown,dt,slot);mixer.events(shown,slot);
        if(!sim)guest.restoreEvents(shown);
        if(!opts.report.empty() && slot>=0 && slot<MaxPlayers){
            peakCharge=std::max(peakCharge,int(shown.players[slot].charge));
            for(int i=0;i<shown.eventCount;i++)if(shown.events[i].slot==slot){
                rails+=shown.events[i].kind==EventKind::Rail;
                quakes+=shown.events[i].kind==EventKind::Quake;
                ultimateCount+=shown.events[i].kind==EventKind::Ultimate;
                triggers+=shown.events[i].kind==EventKind::Trigger;
            }
        }
        if(eventLog.is_open())for(int i=0;i<shown.eventCount;i++){
            const auto& e=shown.events[i];
            eventLog<<frame<<' '<<shown.tick<<' '<<shown.room<<' '<<int(e.kind)<<' '<<int(e.element)
                <<' '<<e.value<<' '<<e.slot<<' '<<e.id<<' '<<e.to.x-shown.players[slot].pos.x
                <<' '<<e.to.z-shown.players[slot].pos.z<<'\n';
        }
        shown.eventCount=0;
        observe(shown);
    }
    void advance(float dt,bool focused) {
        waitForRelease=waitForRelease&&IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        const bool waitingGuest=online && !sim && authority.tick==0 &&
            (!net.dedicated() || std::popcount(net.roster())<net.startParty());
        const bool captured=ui.capturesInput(uiData(authority))||!focused||waitForRelease||waitingGuest;
        if(!pilot && captured)controls.clear();
        else if(!pilot){
            controls.poll(shown.players[slot],camera);
            float wheel=GetMouseWheelMove();
            if(wheel!=0.f){follow.zoom(wheel);changed=true;}
        }
        const float priorFraction=float(accumulator);
        accumulator+=double(dt);
        int steps=0;
        while(accumulator+1e-8>=TickDt && steps<8){
            accumulator-=TickDt;steps++;
            Input cmd=pilot?autopilot(authority,map,slot):controls.take();
            if(pilot){
                pilotAim=cmd.aim;
                if(cmd.choice>=0 && opts.riskCard>=0 && authority.players[slot].risk<0)
                    cmd.choice=int8_t(opts.riskCard+3);
                if(authority.phase==RunPhase::Victory && authority.depth<unsigned(opts.districts)){
                    ++finishTicks;
                    if(finishTicks>=96){
                        if(sim){cross();return;}
                        if(net.dedicated() && !(finishTicks%12))proceed=true;
                    }
                }
            }
            if(selection>=0){cmd.choice=int8_t(selection);selection=-1;}
            if(proceed){cmd.proceed=true;proceed=false;}
            if(sim){
                std::array<Input,MaxPlayers> inputs{};
                inputs[0]=cmd;
                if(online){
                    for(int i=1;i<MaxPlayers;i++)if(net.roster()&(1<<i)){
                        sim->setLinkRtt(i,net.ping(i));
                        inputs[i]=net.input(i);
                    }
                }
                // Invitees can arrive while the host is copying a key or outside the game.
                // Only an explicit test rendezvous starts on its own at a given roster size.
                const bool hostActs=lengthSq(cmd.move)>.01f||cmd.cast||cmd.dash||cmd.attack||cmd.ultimate||pilot;
                const bool begin=opts.waitForGuest && authority.depth==1?std::popcount(net.roster())>=opts.waitParty:hostActs;
                if(started || begin || (!online && (opts.hidden||opts.fixed))){
                    sim->step(inputs);started=true;
                }else sim->state.eventCount=0;
                authority=sim->state;
                award(authority);
                if(online)net.publish(authority);
                shown=authority;
                // Pay only the part of the step not shown in the last display
                // frame. Sub-tick updates have no events and cannot touch Sim.
                present(steps==1?std::max(0.f,TickDt-priorFraction):TickDt);
            } else if(!waitingGuest && !remoteResults) {
                net.submit(cmd);
                // Wait for the authoritative start before predicting a guest
                // step. The starting input is still delivered immediately.
                if(authority.tick)guest.submit(cmd,net.submitted());
            }
        }
        if(steps>0)controls.finishFrame();
        if(steps==8 && accumulator>=TickDt)accumulator=0;
        if(!sim){shown=guest.sample(map,dt);present(dt);}
        else {
            const float fraction=std::clamp(float(accumulator),0.f,TickDt);
            const float extra=fraction-(steps?0.f:priorFraction);
            if(extra>.000001f){
                shown=authority;
                advancePose(shown,map,fraction);
                present(extra);
            }
        }
        motionTime+=dt;
        camera=follow.update(shown.players[slot],dt,fx.kick(),motionTime,prefs.motion?1.f:0.f);
        crowd.update(camera,shown,slot,dt,prefs.motion);
        duel.update(camera,shown,map,slot,dt,prefs.motion);
        finale.frame(camera,prefs.motion);
    }
    void drawGame(){
        if(ready) {
            const auto& p=shown.players[slot];
            const float kick=prefs.motion?std::max(fx.kick(),impact.accent):0.f;
            const float scale=opts.renderScale*std::min(1.f,(prefs.high?2440.f:1500.f)/std::max(1,GetRenderWidth()));
            renderer.render(shown,fx,camera,{clock,kick,p.hurt/.18f,prefs.motion?1.f:0.f,1.f,slot,prefs.high,scale},&scars);
            auto metrics=renderer.metrics();
            maxTris=std::max(maxTris,metrics.staticTris+metrics.dynamicTris+metrics.fxTris);
            if(!opts.clean && !finale.hidden() && prefs.numbers && shown.phase==RunPhase::Combat)numbers.draw(camera,shown);
            if((!useProfile || pilot || cursorHidden) && !opts.clean && !finale.hidden() &&
               ui.screen==UiScreen::Playing && !ui.capturesInput(uiData(shown)))
                targeting.draw(camera,shown,map,slot,pilot?pilotAim:controls.heading(),pilot||controls.usingPad(),
                               GetMousePosition(),clock,prefs.motion,true);
        }
        if(!ready || (!opts.clean && !(ui.screen==UiScreen::Playing && finale.hidden())))ui.draw(uiData(shown));
        targeting.aperture();
    }
    void capture(){
        bool shot=opts.shots.contains(frame);
        const bool stream=video!=nullptr && frame>=opts.captureFrom && (frame-opts.captureFrom)%opts.every==0;
        if(shot||opts.self||stream){
            fs::path name;
            if(shot){
                char buffer[56];
                std::snprintf(buffer,sizeof(buffer),"Motherland-%06d.png",frame);
                name=opts.out/buffer;
            }
            writeFrame(name,stream?video:nullptr,opts.self);
        }
    }
    void frameStep(float elapsed,bool focused){
        auto begin=Clock::now();
        float dt=opts.fixed?TickDt:std::clamp(elapsed,.000001f,.12f);
        network();
        if(quit)return;
        if(!opts.fixed && !opts.hidden && !(ready && ui.screen==UiScreen::Playing && finale.hidden())){
            auto cmd=ui.update(uiData(authority));
            if(!active && ui.diver()!=prefs.diver){
                prefs.diver=ui.diver();changed=true;
            }
            if(!active && ui.difficulty()!=prefs.difficulty){prefs.difficulty=ui.difficulty();changed=true;}
        if(!active && ui.presets()!=prefs.presets){prefs.presets=ui.presets();changed=true;}
            if(cmd.action==UiAction::Restart)pilot=false;
            apply(cmd);
            if(quit)return;
            if(active)advancedOptions();
        }
        const bool alone=!online || (net.hosting() && net.roster()==1);
        const bool pauseSolo=active&&alone&&(ui.screen==UiScreen::Pause||(!focused&&!opts.hidden&&!opts.fixed));
        if(pausedLast!=pauseSolo){controls.clear();skipClock=true;pausedLast=pauseSolo;}
        if(skipClock){dt=0;skipClock=false;}
        mixer.frame(dt,active,pauseSolo,ready&&shown.room==RoomCount-1,prefs.mute);
        if(active && ready && !pauseSolo) advance(dt,focused);
        else {accumulator=0;controls.clear();}
        if(useProfile){
            const bool cursor=active && ready && focused && !pilot && !opts.clean && !finale.hidden() &&
                !ui.capturesInput(uiData(shown)) && targeting::visible(shown,slot);
            if(cursor!=cursorHidden){
                if(cursor)HideCursor();else ShowCursor();
                cursorHidden=cursor;
            }
        }
        const bool draw=(!opts.fixed||opts.self||
            (frame>=opts.captureFrom && (frame-opts.captureFrom)%opts.every==0) || opts.shots.contains(frame));
        if(draw){
            BeginDrawing();
            ClearBackground({5,8,12,255});
            drawGame();
            capture();
            EndDrawing();
            drawn++;
            if(opts.timing && drawn>8)framesMs.push_back(1000.*secondsSince(begin));
        }
        frame++;
    }
    void writeReport(){
        if(opts.report.empty())return;
        std::sort(framesMs.begin(),framesMs.end());
        auto quant=[&](float f){return framesMs.empty()?0.:framesMs[size_t(f*(framesMs.size()-1))];};
        const auto stats=net.stats();
        const auto dodge=sim ? sim->dodgeStats() : Sim::DodgeStats{};
        const auto motion=guest.metrics(); // Last played district, reset on map and authority changes.
        std::ofstream out(opts.report);
        if(!out)throw std::runtime_error("Report could not be written");
        out<<"{\n"
          <<"  \"diver\": \""<<diverName(slot>=0&&slot<MaxPlayers?shown.players[slot].diver:selected)
          <<"\", \"peakCharge\": "<<peakCharge<<", \"rails\": "<<rails<<", \"quakes\": "<<quakes<<",\n"
          <<"  \"difficulty\": "<<int(shown.difficulty)<<", \"bossForm\": "<<int(shown.bossForm)
          <<", \"peakLiving\": "<<peakLiving<<", \"triggers\": "<<triggers<<",\n"
          <<"  \"peakFrame\": "<<peakFrame<<", \"firstCall\": "<<firstCall
          <<", \"jammed\": "<<jammed<<", \"answered\": "<<answered<<",\n"
          <<"  \"depth\": "<<shown.depth<<", \"runSeed\": "<<shown.runSeed<<", \"ultimates\": "<<ultimateCount<<",\n"
          <<"  \"alternate\": "<<int(slot>=0&&slot<MaxPlayers?shown.players[slot].alternate:alternate)
          <<", \"tune\": "<<int(slot>=0&&slot<MaxPlayers?shown.players[slot].tune:tune)
          <<", \"renown\": "<<(slot>=0&&slot<MaxPlayers?shown.players[slot].renown:0)
          <<", \"risk\": "<<(slot>=0&&slot<MaxPlayers?shown.players[slot].risk:-1)<<",\n"
          <<"  \"partyDivers\": [";
        for(int i=0;i<MaxPlayers;++i){
            const auto& p=shown.players[i];
            if(i)out<<", ";
            if(resultSlots ? (resultSlots&(1u<<i))!=0 : p.active)
                out<<'\"'<<diverName(resultSlots?resultRoster[i]:p.diver)<<'\"';
            else out<<"null";
        }
        out<<"],\n"
          <<"  \"compatibility\": "<<unsigned(ML_GAME_BUILD)<<",\n"
          <<"  \"seed\": "<<shown.seed<<", \"tick\": "<<shown.tick<<", \"peakTick\": "<<peakTick<<",\n"
          <<"  \"phase\": "<<int(shown.phase)<<", \"room\": "<<shown.room<<", \"kills\": "<<shown.kills<<",\n"
          <<"  \"frames\": "<<frame<<", \"drawn\": "<<drawn<<", \"seconds\": "<<secondsSince(start)<<",\n"
          <<"  \"peakMobs\": "<<peak<<", \"peakTriangles\": "<<maxTris<<",\n"
          <<"  \"slot\": "<<slot<<", \"peakParty\": "<<maxTeam<<", \"joinedTick\": "<<initialTicks<<",\n"
          <<"  \"snapshotsIn\": "<<stats.snapshotsReceived<<", \"snapshotsOut\": "<<stats.snapshotsSent<<",\n"
          <<"  \"commandsIn\": "<<stats.commandsReceived<<", \"maxPacket\": "<<stats.maxPacketBytes<<",\n"
          <<"  \"maxSnapshot\": "<<stats.maxSnapshotBytes<<", \"peakFlush\": "<<stats.maxFlushBytes<<",\n"
          <<"  \"oversized\": "<<stats.oversizedSnapshots<<", \"droppedEvents\": "<<stats.droppedEvents<<",\n"
          <<"  \"deltaSnapshots\": "<<stats.deltaSnapshots<<", \"protectedSnapshots\": "<<stats.protectedSnapshots
          <<", \"repairedSnapshots\": "<<stats.repairedSnapshots<<", \"repairBytes\": "<<stats.repairBytes<<",\n"
          <<"  \"previewedLaunches\": "<<motion.previewedLaunches<<", \"matchedLaunches\": "<<motion.matchedLaunches
          <<", \"launchLeadP95Ms\": "<<motion.launchLeadP95Ms<<",\n"
          <<"  \"contactsHeld\": "<<dodge.held<<", \"lateDodges\": "<<dodge.saved<<",\n"
          <<"  \"correctionSamples\": "<<motion.samples<<", \"correctionMean\": "<<motion.meanCorrection
          <<", \"correctionP95\": "<<motion.p95Correction<<", \"correctionMax\": "<<motion.maxCorrection<<",\n"
          <<"  \"hardSnaps\": "<<motion.hardSnaps<<", \"predictedActions\": "<<motion.predictedActions
          <<", \"confirmedActions\": "<<motion.confirmedActions<<", \"interpolationMs\": "<<motion.interpolationMs<<",\n"
          <<"  \"feedbackP95Ms\": "<<motion.feedbackP95Ms<<", \"snapshotGapMaxMs\": "<<motion.snapshotGapMaxMs<<",\n"
          <<"  \"recoveredEdges\": "<<stats.recoveredEdges<<", \"trimmedReplays\": "<<stats.trimmedReplays<<", \"encodeFailures\": "<<stats.encodeFailures<<",\n"
          <<"  \"rejected\": "<<stats.rejected<<", \"lostConnection\": "<<int(lost)<<",\n"
          <<"  \"p50Ms\": "<<quant(.5f)<<", \"p95Ms\": "<<quant(.95f)<<", \"p99Ms\": "<<quant(.99f)<<",\n"
          <<"  \"errors\": "<<errors<<"\n}\n";
    }
    void run(){
        while(!quit){
            if(!opts.hidden && WindowShouldClose())break;
            if(opts.frames&&frame>=opts.frames)break;
            frameStep(GetFrameTime(),IsWindowFocused());
            if(opts.exitOnEnd && ready && terminal(authority) &&
               (authority.phase==RunPhase::Defeat || authority.depth>=unsigned(opts.districts))){
                if(++endHold>(net.hosting()?125:12))break;
            }
        }
        if(!opts.mix.empty() && !mixer.endCapture())throw std::runtime_error("Offline mix failed");
        if(video && !video->flush())throw std::runtime_error("Video output failed");
        if(eventLog.is_open())eventLog.flush();
        writeReport();
        if(opts.self&&(!ready||drawn<1||!maxTris||errors))throw std::runtime_error("Selftest failed");
        if(opts.self)TraceLog(LOG_INFO,"Motherland selftest passed");
    }
};
} // namespace ml::runtime
