#include "run_history.hpp"
#include "pilot.hpp"
#include <cassert>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

namespace {
using namespace ml;
namespace fs=std::filesystem;
struct TempProfile {
    fs::path path=fs::canonical(fs::temp_directory_path())/("motherland-history-test-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    TempProfile(){assert(fs::create_directory(path));}
    ~TempProfile(){std::error_code ignored;fs::remove_all(path,ignored);}
    std::vector<fs::path> files() const {
        std::vector<fs::path> out;
        if(fs::is_directory(path/"RunHistory"))
            for(auto& f:fs::directory_iterator(path/"RunHistory"))
                if(f.path().extension()==".json")out.push_back(f.path());
        std::sort(out.begin(),out.end());
        return out;
    }
};
std::string content(const fs::path& path){
    std::ifstream in(path,std::ios::binary);
    std::ostringstream out;out<<in.rdbuf();return out.str();
}
bool has(const std::string& s,const std::string& token){return s.find(token)!=std::string::npos;}
int count(const std::string& s,const std::string& token){
    std::size_t at=0;
    int n=0;
    while((at=s.find(token,at))!=std::string::npos){++n;at+=token.size();}
    return n;
}
std::string one(RunHistory& h,const TempProfile& p) {
    h.flush();assert(!h.takeFailure());
    const auto files=p.files();assert(files.size()==1);
    const auto text=content(files.front());
    assert(text.starts_with("{\"schema\":1,\"run\":\"") && text.ends_with("}\n"));
    return text;
}
State initial(){
    State s{};s.runSeed=s.seed=24017;s.players[0].active=true;s.remaining=9;
    return s;
}
void consent(){
    TempProfile p;
    RunHistory h;
    auto s=initial();
    assert(!h.enabled() && !h.setEnabled(true));
    h.configure(p.path);
    assert(!h.enabled());
    h.enter(s,0,RunRole::Solo);
    ++s.tick;++s.grid.ticks;h.observe(s,0);h.finish();h.flush();
    assert(fs::is_empty(p.path));
    assert(h.setEnabled(true));
    h.enter(s,0,RunRole::Host);
    h.finish();h.flush();assert(p.files().empty()); // Lobby only.
    s.bots=1;
    h.enter(s,0,RunRole::Solo);h.enter(s,-1,RunRole::Guest);
    ++s.tick;++s.grid.ticks;h.observe(s,0);h.finish();h.flush();assert(p.files().empty());
    s.bots=0;
    h.enter(s,0,RunRole::Solo);
    ++s.tick;++s.grid.ticks;h.observe(s,0);
    assert(h.setEnabled(false));
    h.finish();h.flush();assert(p.files().empty());
    assert(!fs::exists(p.path/"play.cfg") && !fs::exists(p.path/"career.dat"));
}

void host(){
    TempProfile p;
    RunHistory h;
    h.configure(p.path);assert(h.setEnabled(true));
    auto s=initial();
    h.enter(s,0,RunRole::Host);
    auto& player=s.players[0];
    s.players[1].active=true;
    h.observe(s,0);
    s.tick=s.grid.ticks=4;player.action=Action::Attack;
    s.kills=3;player.kills=1;player.hp=20;
    auto emit=[&](EventKind k,int slot,float value){
        s.events[s.eventCount++]={k,Element::Fire,{},{},value,slot,12345};
    };
    emit(EventKind::Hurt,0,80);
    emit(EventKind::Pickup,1,0);
    emit(EventKind::Pickup,0,0);
    emit(EventKind::Trigger,0,float(Reaction::SparkRun));
    emit(EventKind::Trigger,1,float(Reaction::SparkRun));
    emit(EventKind::Ultimate,0,1);
    emit(EventKind::Dash,0,1);
    h.observe(s,0,120);h.observe(s,0,120); // Same tick cannot replay events.
    s.eventCount=0;s.tick=s.grid.ticks=9;s.phase=RunPhase::Choice;
    player.hp=36;player.choosing=true;
    player.choices={Boon::Rivet,Boon::Teeth,Boon::Slipguard};s.grid.choiceTicks=1800;
    h.observe(s,0,160);
    auto first=one(h,p);
    assert(has(first,"\"outcome\":\"in_progress\"") && has(first,"\"ticks\":9"));
    assert(has(first,"\"humans\":2,\"bots\":0") && has(first,"\"lowTicks\":5"));
    assert(has(first,"\"lostHp\":80.00,\"gainedHp\":16.00") && has(first,"\"lastElement\":\"Fire\""));
    assert(has(first,"\"heals\":1") && has(first,"\"sparks\":1") && has(first,"\"dashes\":1"));
    assert(has(first,"\"ultimates\":1") && has(first,"\"hitsTaken\":1") && has(first,"\"peakPingMs\":160"));
    s.tick+=300;player.redrawn=true;s.grid.choiceTicks=1500;
    player.choices={Boon::Reclaim,Boon::Purge,Boon::Isolation};
    h.observe(s,0);
    s.tick+=3;player.choosing=false;player.risk=4;player.boons=1u<<unsigned(Boon::Reclaim);
    s.room=1;s.phase=RunPhase::Travel;s.grid.choiceTicks=0;
    h.observe(s,0);
    s.tick+=22;s.grid.ticks+=22;
    s.phase=RunPhase::Combat;s.grid.raid=true;
    h.observe(s,0);
    s.tick+=12;s.grid.ticks+=12;player.hp=0;s.phase=RunPhase::Defeat;
    h.observe(s,0);h.finish(RunExit::Restarted);
    const auto end=one(h,p);
    assert(has(end,"\"outcome\":\"defeat\"") && has(end,"\"role\":\"host\""));
    assert(has(end,"\"ticks\":43,\"kills\":1,\"teamKills\":3"));
    assert(has(end,"\"ranks\":{\"Reclaim\":1}") && has(end,"\"risk\":\"Backfire\""));
    assert(has(end,"\"picked\":\"Reclaim\",\"rank\":1") && has(end,"\"redrawn\":true"));
    assert(has(end,"\"offers\":[\"Rivet\",\"Sawtooth\",\"Slipguard\"]"));
    assert(has(end,"\"downs\":1") && has(end,"\"result\":\"defeat\""));
    assert(count(end,"\"peak\":")==2 && count(end,"\"offers\":")==2);
    for(auto word:{"invite","ticket","address","password","\"id\":12345","clipboard","username","sessionId","127.0.0.1"})
        assert(!has(end,word));
}

void guest(){
    TempProfile p;RunHistory h;
    h.configure(p.path);assert(h.setEnabled(true));
    auto s=initial();s.players[1].active=true;s.players[1].diver=Diver::Sable;
    s.players[2].active=true;s.bots=4;
    s.tick=s.grid.ticks=700;s.kills=72;
    auto& player=s.players[1];player.kills=35;
    h.enter(s,1,RunRole::Guest);
    s.tick+=60;s.grid.ticks+=60;s.kills+=8;player.kills+=2;
    h.observe(s,1,105);
    s.tick+=700;s.grid.ticks+=700;
    h.enter(s,1,RunRole::Guest,false,true);
    s.tick+=60;s.grid.ticks+=60;h.observe(s,1,135);
    h.finish(RunExit::Disconnected);
    const auto data=one(h,p);
    assert(has(data,"\"role\":\"guest\",\"humans\":2,\"bots\":1"));
    assert(has(data,"\"resumes\":1,\"partial\":true"));
    assert(has(data,"\"hero\":\"Sable\"") && has(data,"\"outcome\":\"disconnected\""));
    assert(has(data,"\"ticks\":120,\"kills\":2,\"teamKills\":8"));
    assert(has(data,"\"avgPingMs\":120,\"peakPingMs\":135"));
}

// Unit fixture only. The actual desktop excludes demo pilots before configure.
void twoDistricts(){
    TempProfile p;RunHistory h;h.configure(p.path);assert(h.setEnabled(true));
    Map map=generateMap(24017);Sim sim(map,Diver::Rook,false,1,24017,0,Difficulty::Story);
    auto& s=sim.state;
    for(int i=0;i<2;++i){
        if(i)assert(sim.nextDistrict(map));
        h.enter(s,0,RunRole::Solo,i!=0);
        while(s.tick<72000 && s.phase!=RunPhase::Victory && s.phase!=RunPhase::Defeat){
            std::array<Input,MaxPlayers> input{};
            input[0]=autopilot(s,map,0,15);
            sim.step(input);
            h.observe(s,0);
        }
        assert(s.phase==RunPhase::Victory);
        h.flush();assert(!h.takeFailure());
        const auto files=p.files();
        assert(files.size()==unsigned(i+1));
        const auto body=content(files.back());
        assert(has(body,"\"outcome\":\"cleared\"") && has(body,"\"partial\":false"));
        assert(has(body,"\"ticks\":"+std::to_string(s.grid.ticks)+",\"kills\":"+std::to_string(s.players[0].kills)+","));
        assert(has(body,"\"kind\":\"boss\"") && has(body,"\"kind\":\"survival\""));
        assert(count(body,"\"offers\":")==4 && count(body,"\"result\":\"cleared\"")==9);
        assert(has(body,"\"raids\":4"));
    }
    h.finish();
    const auto files=p.files();
    assert(files[0].stem().string().substr(0,36)==files[1].stem().string().substr(0,36));
    assert(files[0].string().ends_with("-d1.json") && files[1].string().ends_with("-d2.json"));
}
void clockAndItems(){
    TempProfile profile;
    RunHistory h;
    h.configure(profile.path);assert(h.setEnabled(true));
    auto s=initial();
    s.players[0].diver=Diver::Mote;
    s.difficulty=Difficulty::InsaneIII;
    s.runTicks=7200;
    auto& p=s.players[0];p.items.copies[unsigned(ItemId::Foil)]=1;
    h.enter(s,0,RunRole::Solo);
    auto advance=[&](unsigned dt){s.tick+=dt;s.grid.ticks+=dt;s.runTicks+=dt;h.observe(s,0);};
    advance(120);
    s.room=RoomCount-1;s.skipped=RoomCount-1;
    advance(1);
    p.items.copies[unsigned(ItemId::Husk)]=2;
    p.items.focus=LootFocus::Brawl;
    s.phase=RunPhase::Victory;
    advance(90);
    const auto data=one(h,profile);
    assert(has(data,"\"lootFocus\":\"Brawl\""));
    assert(has(data,"\"runTicks\":7411,\"entryItems\":1,\"skippedSectors\":4"));
    assert(has(data,"\"items\":{\"Razor Foil\":1,\"Spare Husk\":2}"));
    assert(has(data,"\"result\":\"skipped\"") && has(data,"\"itemsIn\":1,\"itemsOut\":3,\"threat\":2"));
    assert(has(data,"\"hero\":\"Mote\"") && has(data,"\"difficulty\":\"INSANE III\""));
}
void patrol(){
    TempProfile profile;
    RunHistory h;
    h.configure(profile.path);assert(h.setEnabled(true));
    auto s=initial();s.phase=RunPhase::Travel;s.room=1;
    h.enter(s,0,RunRole::Solo);
    s.tick=s.grid.ticks=s.runTicks=62;s.kills=3;h.observe(s,0);
    s.tick=s.grid.ticks=s.runTicks=70;s.phase=RunPhase::Defeat;h.observe(s,0);
    const auto data=one(h,profile);
    assert(has(data,"\"roadTicks\":70,\"roadKills\":3,\"roadPeak\":9,\"roadDefeat\":true"));
}
void exits(){
    TempProfile p;
    {
        RunHistory h;
        h.configure(p.path);assert(h.setEnabled(true));
        auto s=initial();
        h.enter(s,0,RunRole::Solo);
        s.tick=s.grid.ticks=45;h.observe(s,0);
        s=initial();h.enter(s,0,RunRole::Solo);
        s.tick=s.grid.ticks=1800;h.observe(s,0);
        h.flush();assert(!h.takeFailure());
        assert(p.files().size()==2);
    }
    const auto files=p.files();assert(files.size()==2);
    const auto text=content(files[0])+content(files[1]);
    assert(count(text,"\"outcome\":\"abandoned\"")==1 && count(text,"\"outcome\":\"restarted\"")==1);
}
} // namespace
int main(){
    consent();host();guest();exits();twoDistricts();clockAndItems();patrol();
    std::cout<<"Local history verified for default-off profiles, consent, draft and fight metrics, guest sampling, exits and two districts with all raids.\n";
}
