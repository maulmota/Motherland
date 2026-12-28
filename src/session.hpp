#pragma once
#include "runtime.hpp"
#include "presentation.hpp"
#include "targeting.hpp"
#include "rewards.hpp"
#include "expedition_records.hpp"
#include "run_history.hpp"
#include "route_report.hpp"
#include "aftermath.hpp"
#include "audio.hpp"
#include "fx.hpp"
#include "guest.hpp"
#include "net.hpp"
#include "internet.hpp"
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
    ExpeditionRecords records;
    RunHistory history;
    bool recordsOK{};
    Clock::time_point recordRetry{};
    // A solo game between visits cannot replace the guest's receipt.
    Rewards rewards, guestRewards;
    Targeting targeting;
    bool alternate{},proceed{},cursorHidden{},justUnlocked{},careerOK{true};
    std::uint8_t tune{},unlockedSwaps{};
    int finishTicks{},ultimateCount{};
    float pilotAim{};
    std::mt19937 rng{std::random_device{}()};
    Map map{};
    State shown{},authority{};
    std::unique_ptr<Sim> sim;
    Internet internet;
    bool awaitingLink{},relayOnlyForTest{};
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
    int bots{};
    int partnerIndex{};
    std::int8_t lootFocus{-1};
    std::uint8_t selectedDeal{};
    int endHold{},slot{-1},selection{-1},frame{},drawn{},maxTeam{},peak{},maxTris{},initialTicks{},peakTick{},observedPeers{};
    bool active{},online{},quit{},ready{},skipClock{},lost{},changed{},testMenu{},pausedLast{},started{};
    bool pilot{},waitForRelease{},remoteResults{},returning{};
    bool useProfile{};
    Diver selected{Diver::Vesper};
    Difficulty difficulty{Difficulty::Standard};
    RouteReport routeReport{};
    std::array<unsigned,unsigned(Reaction::Count)> reactions{};
    int maxBots{},botKills{},linkBursts{},droneShots{},streetWins{};
    std::uint8_t resultBots{};
    int peakCharge{},rails{},quakes{},peakLiving{},triggers{};
    int peakFrame{},firstCall{-1},jammed{},answered{};
    CallPhase lastCall{};
    Party resultRoster{};
    std::uint8_t resultSlots{};
    explicit Session(const Options& o,bool profile=true):opts(o),mixer(!o.silent||o.audioCheck),useProfile(profile&&!o.hidden&&!o.fixed&&!o.autopilot&&!o.self){
        if(!opts.mix.empty() && !mixer.beginCapture(opts.mix))throw std::runtime_error("Cannot open the offline mix");
        if(useProfile){
            prefs.load();
            // Never include render, benchmark or capture sessions as human play.
            if(!opts.frames && !opts.timing && !opts.audioCheck && !opts.waitForGuest &&
               opts.stream.empty() && opts.mix.empty() && opts.shots.empty() && opts.events.empty())
                history.configure(storage());
            careerOK=career.load(storage()/"career.dat");
            recordsOK=records.load(storage());
            if(!recordsOK)ui.notify("Expedition records unreadable. This session will stay in memory.");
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
            cmd.alternate=opts.alternate;cmd.bots=opts.bots;cmd.partnerIndex=opts.partnerIndex;
            cmd.difficulty=difficulty;
            if(!apply(cmd))throw std::runtime_error(std::string("Could not start game. ")+std::string(net.status()));
            pilot=opts.autopilot;
        }
    }
    ~Session(){
        history.finish();
        if(cursorHidden)ShowCursor();
        if(useProfile && !pilot && recordsOK && records.dirty() && !records.save())
            TraceLog(LOG_WARNING,"Expedition records could not be saved.");
        if(useProfile && careerOK && career.dirty())career.save(storage()/"career.dat");
        if(useProfile && changed){
            prefs.zoom=follow.goal;
            prefs.save();
        }
    }
    UiFrame uiData(const State& data) const {
        const bool linked=internet.active();
        return {data,map,camera,ready?slot:-1,online,net.hosting(),net.status(),linked?std::string_view{}:net.key(),prefs.mute,
            IsWindowFullscreen()||IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE),net.ping(),net.port(),address,
            (online && ready && !net.hosting())?float(secondsSince(lastSnapshot)):0.f,net.dedicated()||remoteResults,net.startParty(),&career,remoteResults,justUnlocked,unlockedSwaps,pilot||opts.autopilot,prefs.motion,
            remoteResults && authority.phase==RunPhase::Victory && net.canResume(),remoteResults && returning,
            useProfile && !pilot ? &records : nullptr,
            linked,internet.invite(),internet.status(),internet.failed(),history.enabled(),lootFocus};
    }
    void resetPresentation(){
        remoteResults=returning=false;proceed=false;finishTicks=endHold=0;
        lootFocus=-1;
        targeting.clear();
        guest.reset();fx.reset();scars.reset();impact.clear();finale.clear();duel.clear();crowd.clear();spacing.clear();numbers.clear();follow.reset();
        mixer.reset();controls.clear();selection=-1;selectedDeal=0;clock=motionTime=0;accumulator=0;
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
        if(!seed && theme>=0 && unsigned(theme)<themeCount)firstSeed=seedForTheme(firstSeed,Theme(theme));
        setupMap(firstSeed);
        sim=std::make_unique<Sim>(map,selected,alternate,1,0,tune,difficulty);
        slot=0;sim->setRoster(online?net.roster():1,0,online?net.party():Party{},online?net.alternates():0);
        sim->setBots(bots,partnerIndex);
        beginDistrict(false);
    }
    void beginDistrict(bool crossing){
        justUnlocked=false;unlockedSwaps=0;
        rewards.enter(sim->state,slot,false,crossing);
        if(useProfile && !pilot){
            records.enter(sim->state,slot,false,crossing);
            history.enter(sim->state,slot,online?RunRole::Host:RunRole::Solo,crossing);
        }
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
    void cross(bool assault=false){
        if(!sim || (online && !net.hosting()))return;
        if(assault && blackoutWon(sim->state)){
            if(!sim->enterArcology(map))return;
        }else if(!sim->nextDistrict(map))return;
        resetPresentation();
        started=false;resultSlots=0;observedPeers=0;
        renderer.rebuild(map);
        beginDistrict(true);
    }
    void award(const State& data){
        if(pilot || opts.autopilot || !useProfile || slot<0 || slot>=MaxPlayers)return;
        // Guests arrive here once per accepted host snapshot. Local play
        // arrives once per fixed step, before the display interpolates poses.
        history.observe(data,slot,online && history.enabled()?net.ping():0);
        records.observe(data,slot);
        if(!careerOK)return;
        const auto d=data.players[slot].diver;
        const bool locked=!career.unlocked(d);
        const auto previous=career.swapMask(d);
        if(!(sim?rewards:guestRewards).collect(data,slot,career))return;
        if(locked && career.unlocked(d))justUnlocked=true;
        unlockedSwaps|=std::uint8_t(career.swapMask(d)&~previous);
        if(!career.save(storage()/"career.dat"))
            ui.notify("Progress is in memory. The game will retry saving.");
    }
    void title(RunExit reason=RunExit::Abandoned){
        history.finish(reason);
        active=online=ready=pilot=awaitingLink=false;slot=-1;sim.reset();net.close();internet.close();address.clear();resetPresentation();
        ui.toTitle();
    }
    bool apply(const UiCommand& cmd){
        if(active && ready && cmd.lootFocus>=0)lootFocus=cmd.lootFocus;
        if(cmd.action==UiAction::Solo||cmd.action==UiAction::Host||cmd.action==UiAction::Join){
            if(!validDiver(cmd.diver))return false;
            selected=cmd.diver;
            if(cmd.action!=UiAction::Join) {
                if(!validDifficulty(cmd.difficulty))return false;
                bots=std::clamp(cmd.bots,0,MaxPlayers-1);
                partnerIndex=bots==1?cmd.partnerIndex:0;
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
            case UiAction::RunHistory:{
                const bool enable=!history.enabled();
                if(!history.setEnabled(enable)){
                    ui.notify("Could not change local run history.");
                    break;
                }
                if(enable && ready && !pilot && !terminal(authority))
                    history.enter(authority,slot,!online?RunRole::Solo:sim?RunRole::Host:RunRole::Guest);
                ui.notify(enable?"Run history on. Saved only on this device.":"Run history off. Previous reports kept.");
                break;
            }
            case UiAction::Fullscreen:
#ifdef __APPLE__
                ToggleFullscreen();
#else
                ToggleBorderlessWindowed();
#endif
                skipClock=true;break;
            case UiAction::Choose:selection=cmd.choice;selectedDeal=cmd.deal;break;
            case UiAction::Proceed:
                if(ready && authority.phase==RunPhase::Victory && !remoteResults){
                    if(sim)cross(cmd.deal==1);
                    else if(net.dedicated()){proceed=true;selectedDeal=cmd.deal;}
                }
                break;
            case UiAction::Rejoin:
                if(remoteResults && !returning && authority.phase==RunPhase::Victory && net.canResume()){
                    returning=net.retry();
                    if(!returning)ui.notify(net.status());
                }
                break;
            case UiAction::RetryInternet:
                if(online && net.hosting() && internet.failed() && net.roster()==1){
                    if(!internet.host(net.port(),net.key(),relayOnlyForTest))ui.notify("Could not restart internet play.");
                }
                break;
            case UiAction::Restart:
                if(!online||net.hosting()){history.finish(RunExit::Restarted);localRun({});}
                break;
            case UiAction::Host:
                net.close();internet.close();awaitingLink=false;address.clear();
                if(cmd.internet){
                    // The local simulation is authoritative. Only the authenticated
                    // transport may forward network traffic to this loopback port.
                    if(!net.host(0,{},true)){ui.notify(net.status());return false;}
                    if(!internet.host(net.port(),net.key(),relayOnlyForTest)){
                        net.close();ui.notify("Could not start internet play.");return false;
                    }
                    online=active=true;
                    localRun(cmd.seed,cmd.theme);
                    ui.screen=UiScreen::Pause;
                    break;
                }
                if(!net.host(opts.loopback && !opts.host?0:cmd.port,cmd.key,opts.loopback)){
                    ui.notify(net.status());return false;
                }
                address=opts.loopback?"127.0.0.1":localIPv4();
                online=active=true;localRun(cmd.seed,cmd.theme);break;
            case UiAction::Solo:
                net.close();internet.close();awaitingLink=false;online=false;active=true;localRun(cmd.seed,cmd.theme);break;
            case UiAction::Join:
                sim.reset();resetPresentation();slot=-1;epoch=0;address.clear();
                net.close();internet.close();awaitingLink=false;
                if(cmd.internet){
                    if(!internet.join(cmd.internetInvite,relayOnlyForTest)){
                        active=online=false;ui.screen=UiScreen::Join;
                        ui.notify("Invalid invite. Ask the host to copy a fresh one.");return false;
                    }
                    awaitingLink=online=active=true;ui.startPlay();break;
                }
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
        if(!online||(remoteResults&&!returning))return;
        if(internet.active()){
            internet.poll();
            if(!sim && internet.failed()){
                const auto why=internet.status();
                lost=true;title(RunExit::Disconnected);ui.screen=UiScreen::Join;ui.notify(why);
                if(opts.hidden)quit=true;
                return;
            }
            if(awaitingLink){
                // ENet starts its own handshake timer only once the private
                // endpoint is authenticated. A relay lookup may take longer.
                if(!internet.ready())return;
                awaitingLink=false;
                if(!net.join("127.0.0.1",internet.localPort(),internet.localKey(),selected,alternate,tune)){
                    const auto why=std::string(net.status());
                    title();ui.screen=UiScreen::Join;ui.notify(why);return;
                }
            }
        }
        const bool keepResult=remoteResults || (ready && terminal(authority) && net.dedicated());
        net.poll();
        if(!net.connected()&&!net.joining()){
            // A clean server shutdown leaves a final scorecard. A lost link
            // at Victory leaves that scorecard readable throughout a retry.
            if(keepResult){
                remoteResults=true;
                if(returning)ui.notify(net.status());
                returning=false;
                if(authority.phase!=RunPhase::Victory || !net.canResume())net.close();
                return;
            }
            // One automatic, ticket-only recovery for active online play.
            // Never turn a failed return into a new diver or an endless loop.
            const bool retryAllowed=!sim && ready && !returning && !opts.hidden && net.canResume();
            if(retryAllowed && internet.active())internet.repin();
            if(retryAllowed && net.retry()){
                resetPresentation();returning=true;slot=-1;epoch=0;
                ui.startPlay();ui.notify("Signal lost. Rejoining your party...");
                return;
            }
            auto why=std::string(net.status());
            TraceLog(LOG_WARNING,"Connection ended: %s",why.c_str());
            const bool guestForm=!sim;
            lost=true;title(RunExit::Disconnected);
            if(guestForm)ui.screen=UiScreen::Join; // Form retains the invite in memory for a retry.
            ui.notify(why.empty()?"Connection ended":why);
            if(opts.hidden)quit=true;
            return;
        }
        if(net.hosting()){
            // A disconnect and a join can share a render frame. Observe the
            // empty slot even when the occupied bitmask is identical afterwards.
            std::uint8_t dropped{};
            const auto mask=net.roster(),vacated=net.takeVacated(&dropped),resumed=net.takeResumed();
            std::uint8_t current=0;
            for(int i=0;i<MaxPlayers;i++)if(authority.players[i].active && !(authority.bots&(1u<<i)))current|=std::uint8_t(1u<<i);
            if(sim && (vacated || resumed || current!=mask)){
                if(vacated)sim->setRoster(std::uint8_t(mask & ~vacated),resumed,net.party(),net.alternates(),dropped);
                sim->setRoster(mask,resumed,net.party(),net.alternates());
                authority=shown=sim->state;
                if(useProfile && !pilot){
                    records.observe(authority,slot);
                    history.observe(authority,slot);
                }
                authority.eventCount=shown.eventCount=0;
                observe(authority);
            }
            return;
        }
        if(!net.connected())return;
        internet.admitted();
        State packet{};
        if(!net.receive(packet))return;
        lastSnapshot=Clock::now();
        slot=net.slot();
        const bool returned=returning && net.resumed();
        if(returning || !ready || packet.seed!=map.seed || epoch!=net.epoch()) {
            const bool crossing=ready && packet.depth>1 && packet.depth==authority.depth+1u
                               && packet.runSeed==authority.runSeed;
            const bool resumed=(!ready || returned) && net.resumed();
            const auto missed=net.missedClears();
            guestRewards.enter(packet,slot,resumed,crossing,net.epoch(),missed);
            if(useProfile && !pilot){
                records.enter(packet,slot,resumed,crossing,net.epoch(),missed);
                history.enter(packet,slot,RunRole::Guest,crossing,resumed);
            }
            justUnlocked=false;unlockedSwaps=0;
            setupMap(packet.seed);epoch=net.epoch();
            initialTicks=int(packet.tick);ready=true;clock=float(packet.tick)*TickDt;
            shown=packet;
            pilotAim=shown.players[slot].yaw;
            if(returned)ui.notify("Rejoined your party.");
            else if(packet.players[slot].diver!=selected)
                ui.notify("Rejoined as "+std::string(diverName(packet.players[slot].diver))+".");
            camera=follow.update(shown.players[slot],0,0,0);
            if(ui.screen!=UiScreen::Playing)ui.startPlay();
        }
        authority=packet;
        award(authority);
        guest.receive(packet,slot,net.acknowledged());
    }
    void observe(const State& data){
        if(!opts.report.empty()){
            routeReport.record(data);
            maxBots=std::max(maxBots,std::popcount(unsigned(data.bots)));
            if(!resultSlots){
                botKills=0;
                for(int i=0;i<MaxPlayers;++i)if(data.bots & (1u<<i))botKills+=data.players[i].kills;
                resultBots=data.bots;
            }
        }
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
        const int humans=team-std::popcount(unsigned(data.bots));
        if(humans!=observedPeers){
            if(online && observedPeers){
                if(humans>observedPeers)ui.notify("A diver joined the run.");
                else if(humans<observedPeers)ui.notify("A diver left the run.");
            }
            TraceLog(LOG_INFO,"Motherland: party %d, slot %d tick %u",team,slot,data.tick);
            observedPeers=humans;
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
        numbers.update(shown,dt,slot);mixer.events(shown,slot);ui.events(shown);
        if(!sim)guest.restoreEvents(shown);
        if(!opts.report.empty() && slot>=0 && slot<MaxPlayers){
            peakCharge=std::max(peakCharge,int(shown.players[slot].charge));
            for(int i=0;i<shown.eventCount;i++)if(shown.events[i].kind==EventKind::Trigger){
                const float code=shown.events[i].value;
                linkBursts+=code==float(Reaction::Link);
                droneShots+=code==float(Reaction::Drone);
                streetWins+=code==float(Reaction::StreetWon);
            }
            for(int i=0;i<shown.eventCount;i++)if(shown.events[i].slot==slot){
                rails+=shown.events[i].kind==EventKind::Rail;
                quakes+=shown.events[i].kind==EventKind::Quake;
                ultimateCount+=shown.events[i].kind==EventKind::Ultimate;
                if(shown.events[i].kind==EventKind::Trigger){
                    ++triggers;
                    const auto code=shown.events[i].value;
                    if(code>=0 && code<float(Reaction::Count))++reactions[unsigned(code)];
                }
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
            Input cmd=pilot?autopilot(authority,map,slot,opts.siteMask):controls.take();
            if(pilot){
                pilotAim=cmd.aim;
                if(cmd.choice>=0 && cmd.choice<6)
                    cmd.deal=authority.players[slot].mutation==Mutation::None?std::uint8_t(opts.secondMod):
                             (authority.room==3?opts.buy:std::uint8_t(0));
                if(cmd.choice>=0 && opts.riskCard>=0 && authority.players[slot].risk<0)
                    cmd.choice=int8_t(opts.riskCard+3);
                if(authority.phase==RunPhase::Victory && authority.depth<unsigned(opts.districts)){
                    ++finishTicks;
                    if(finishTicks>=96){
                        const bool siege=opts.assault && blackoutWon(authority);
                        if(sim){cross(siege);return;}
                        if(net.dedicated() && !(finishTicks%12)){proceed=true;selectedDeal=std::uint8_t(siege);}
                    }
                }
            }
            // Repeat an absolute preference through lost packets. Gameplay
            // buttons remain neutral while the co-op inventory is open.
            if(!pilot)cmd.lootFocus=lootFocus;
            if(selection>=0){cmd.choice=int8_t(selection);cmd.deal=selectedDeal;selection=-1;selectedDeal=0;}
            if(proceed){cmd.proceed=true;cmd.deal=selectedDeal;proceed=false;selectedDeal=0;}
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
            if(!opts.clean && !finale.hidden() && prefs.numbers && (shown.phase==RunPhase::Combat || shown.phase==RunPhase::Travel))numbers.draw(camera,shown,slot);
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
        const bool pauseSolo=active&&alone&&(ui.screen==UiScreen::Pause||ui.inventoryOpen()||(!focused&&!opts.hidden&&!opts.fixed));
        if(pausedLast!=pauseSolo){controls.clear();skipClock=true;pausedLast=pauseSolo;}
        if(skipClock){dt=0;skipClock=false;}
        mixer.frame(dt,active,pauseSolo,ready&&bossFight(shown),prefs.mute);
        if(active && ready && !pauseSolo) advance(dt,focused);
        else {accumulator=0;controls.clear();}
        if(useProfile){
            if(history.takeFailure())ui.notify("Run history could not be saved. Your progress is separate.");
            // A second running client may be saving its own clear. Never
            // wait for that writer during combat or report it every frame.
            if(!pilot && recordsOK && records.dirty() && begin>=recordRetry){
                if(records.save())recordRetry={};
                else {
                    if(recordRetry==Clock::time_point{})ui.notify("Records are in memory. The game will retry saving.");
                    recordRetry=begin+std::chrono::seconds(5);
                }
            }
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
        routeReport.record(shown);
        std::ofstream out(opts.report);
        if(!out)throw std::runtime_error("Report could not be written");
        const Player& diver=shown.players[slot>=0 && slot<MaxPlayers?slot:0];
        out<<"{\n"
          <<"  \"bots\": "<<std::popcount(unsigned(resultBots))<<", \"botMask\": "<<int(resultBots)
          <<", \"peakBots\": "<<maxBots<<", \"botKills\": "<<botKills<<",\n"
          <<"  \"mod\": \""<<modSpec(diver.mutation).name<<"\", \"reactor\": "<<int(diver.reactor)
          <<", \"scrap\": "<<int(diver.scrap)<<", \"pact\": "<<int(diver.pact)<<",\n"
          <<"  \"assists\": "<<reactions[unsigned(Reaction::Assist)]<<", \"arcs\": "<<reactions[unsigned(Reaction::SparkRun)]
          <<", \"market\": "<<reactions[unsigned(Reaction::Market)]<<", \"streetWins\": "<<streetWins<<",\n"
          <<"  \"fused\": "<<int(diver.fused)<<", \"links\": "<<linkBursts<<", \"droneShots\": "<<droneShots
          <<", \"trophies\": "<<int(shown.trophies)<<", \"grudge\": "<<int(shown.grudge)<<",\n"
          <<"  \"siege\": "<<int(shown.siege)<<", \"tyrant\": \""<<tyrantName(shown.tyrant)<<"\",\n"
          <<"  \"diver\": \""<<diverName(slot>=0&&slot<MaxPlayers?shown.players[slot].diver:selected)
          <<"\", \"peakCharge\": "<<peakCharge<<", \"rails\": "<<rails<<", \"quakes\": "<<quakes<<",\n"
          <<"  \"items\": "<<itemTotal(diver)<<", \"runTicks\": "<<shown.runTicks
          <<", \"skippedSectors\": "<<int(shown.skipped)<<", \"arsenal\": "<<int(shown.arsenal)<<",\n"
          <<"  \"difficulty\": "<<int(shown.difficulty)<<", \"bossForm\": "<<int(shown.bossForm)
          <<", \"sites\": "<<int(shown.grid.taken)<<", \"heat\": "<<heatLevel(shown)
          <<", \"traceTicks\": "<<shown.grid.traceTicks<<", \"relays\": "<<int(shown.grid.relays)
          <<", \"blackout\": "<<int(blackoutWon(shown))
          <<", \"activeTicks\": "<<shown.grid.ticks<<", \"drives\": "<<int(installedDrives(shown.grid,shown.seed))
          <<", \"inRaid\": "<<int(shown.grid.raid)<<", \"legacy\": "<<int(shown.grid.legacy)
          <<", \"peakLiving\": "<<peakLiving<<", \"triggers\": "<<triggers<<",\n"
          <<"  \"peakFrame\": "<<peakFrame<<", \"firstCall\": "<<firstCall
          <<", \"jammed\": "<<jammed<<", \"answered\": "<<answered<<",\n"
          <<"  \"depth\": "<<shown.depth<<", \"runSeed\": "<<shown.runSeed<<", \"ultimates\": "<<ultimateCount<<",\n"
          <<"  \"alternate\": "<<int(slot>=0&&slot<MaxPlayers?shown.players[slot].alternate:alternate)
          <<", \"tune\": "<<int(slot>=0&&slot<MaxPlayers?shown.players[slot].tune:tune)
          <<", \"renown\": "<<(slot>=0&&slot<MaxPlayers?shown.players[slot].renown:0)
          <<", \"risk\": "<<(slot>=0&&slot<MaxPlayers?shown.players[slot].risk:-1)<<",\n"
          <<"  \"siteHistory\": "<<routeReport.series(false)<<", \"blackoutHistory\": "<<routeReport.series(true)<<",\n"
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
