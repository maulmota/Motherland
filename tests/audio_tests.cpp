#include "audio.hpp"
#include <raylib.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <span>
#include <string>
#include <vector>

namespace {
using namespace ml;
namespace fs=std::filesystem;
using Pcm=std::vector<std::int16_t>;
using Samples=std::span<const std::int16_t>;

constexpr std::array enemies{EnemyKind::Raider,EnemyKind::Gunner,EnemyKind::Drone,EnemyKind::Breaker,
                             EnemyKind::Warden,EnemyKind::Hexer,EnemyKind::Skater,EnemyKind::Howitzer,
                             EnemyKind::Leech,EnemyKind::Conduit};
constexpr int originalReactions=int(Reaction::Backfire)+1;
constexpr int overdriveCount=int(Reaction::Assist)-int(Reaction::Scissor)+1;
struct TyrantMove { Tyrant kind; int pattern; };
constexpr TyrantMove tyrantMoves[]{
    {Tyrant::Engine,0},{Tyrant::Prophet,0},{Tyrant::Prophet,3},{Tyrant::Queen,0},
    {Tyrant::Queen,2},{Tyrant::Mimic,0},{Tyrant::Mimic,2},{Tyrant::Mimic,3}
};
constexpr int tyrantCount=int(std::size(tyrantMoves));
enum Scene {
    Tempest,Undertow,FaultLine,Meltdown,Skywire,Crossfire,Starbeam,Orbit,
    Raider,Gunner,Drone,Breaker,Warden,Hexer,Skater,Howitzer,Leech,Conduit,
    BladeReady,GunReady,BeamReady,RamReady,Brace,HexReady,SkateReady,BreechReady,DrainReady,CoilReady,
    Remote,AllyThenLocal,GroundSteps,PartyBurst,MissingOwner,Invalid,
    Scatter,ScatterFinish,ScatterHit,ScatterParty,Late,
    ReactionStart,ReactionEnd=ReactionStart+originalReactions-1,RemoteBlock,GuestFirst,
    SpiderReady,SpiderLeap,ArcContact,FireContact,RotContact,
    BossReady,BossAttack=BossReady+bossFormCount,Bell=BossAttack+4*bossFormCount,Prism,Press,Glacier,TwinJet,
    Horde,Collision,
    DriveStart,DriveEnd=DriveStart+driveCount-1,RaidStart,RaidEnd=RaidStart+driveCount-1,
    WonStart,WonEnd=WonStart+driveCount-1,HeatStart,HeatEnd=HeatStart+maxHeat-1,
    RemoteWire,GuestWireFirst,FarReward,DriveBurst,GridCollision,PeakStack,
    Unhook,SlamCancel,Sidestep,CounterStack,
    FirstCut,FinalCut,RelayPair,RelaySignals,RelayCollision,
    RoomClear,SmallPickup,Win,PickupWin,CircuitSwitch,SwitchClear,SwitchWin,
    NearbyCast,NearbyDash,NearbySwing,RecentFlame,
    ModStart,ModEnd=ModStart+overdriveCount-1,
    JobStart,JobEnd=JobStart+int(StreetKind::Hunter)-1,JobWon,JobLost,FarJob,
    PreviewStart,PreviewEnd=PreviewStart+int(Tyrant::Mimic)-1,
    TyrantReady,TyrantAttack=TyrantReady+tyrantCount,TyrantEnd=TyrantAttack+tyrantCount-1,
    JointBreak,SaleStart,SaleEnd=SaleStart+maxDeal+1, // box results use receipts 6..8
    LocalHit,HammerHit,LongShot,BotHit,BotHitFirst,BotMod,BotModFirst,RemoteAssist,RemoteAssistFirst,
    FarCrew,BotVolley,Interrupted,FeedPreview,AssistStack,GuestAssistStack,OverdriveCollision,
    LinkFirst,LinkSecond,LinkAway,LinkAwayFirst,DroneOwn,DroneAcross,DroneBack,DroneAllyFirst,
    QuietTeam,TeamStack,TeamCollision,
    FrostBolt,GravityBolt,PrismBolt,Trident,Finisher,Split,Shatter,Pulse,Nova,Freeze,Blink,
    FrostCast,GravityCast,PrismCast,CommonDrop,RareDrop,RelicDrop,RemoteBolt,FarBolt,RemoteFan,StaffCollision,
    Hold,TailLimit,ReactorRun,DroneRun,PulseRun,Count
};
static_assert(Raider==2*diverCount&&BladeReady-Raider==enemies.size()&&CoilReady+1-BladeReady==enemies.size());
static_assert(TwinJet-Bell+2==themeCount);
constexpr int blocks=60,samplesPerBlock=800*2;

void release(State& s,unsigned id,int slot,bool full,Vec2 origin={}){
    auto add=[&](EventKind kind,Vec2 from,float value,unsigned key){
        s.events[s.eventCount++]={kind,Element::Arc,from,{12,0},value,slot,key};
    };
    // The ID is authoritative even with a different equipped circuit or
    // a later player snapshot. Skywire's outer rays have offset origins.
    add(EventKind::Ultimate,origin,8.f,id);
    if(!full)return;
    if(id==Skywire||id==Crossfire){
        const int rays=id==Skywire?3:12;
        for(int i=0;i<rays;++i){
            const float z=id==Skywire ? float(i-1)*1.65f : 0.f;
            add(EventKind::Rail,origin+Vec2{0,z},id==Skywire?5.f:3.f,108);
        }
    }else if(id==Starbeam||id==Orbit)add(EventKind::Spell,origin,4.f,0);
    else if(id==FaultLine)add(EventKind::Quake,origin,2.25f,4);
    else add(EventKind::Blast,origin,7.f,0);
}
void hostile(State& s,EnemyKind kind,bool winding,Vec2 from={}){
    auto& e=s.enemies[s.enemyCount++];
    e.id=581u+unsigned(kind)*7;
    e.kind=kind;
    e.action=winding?EnemyAction::Windup:EnemyAction::Strike;
    e.pos=from;
    if(!winding)s.events[s.eventCount++]={EventKind::EnemyAttack,Element::Fire,from,{-8,0},0,-1,e.id};
}
void boss(State& s,BossForm form,bool winding,int pattern,Vec2 from={6,0}){
    hostile(s,EnemyKind::Boss,winding,from);
    auto& enemy=s.enemies[s.enemyCount-1];
    enemy.bossForm=s.bossForm=form;
    enemy.pattern=pattern;
    if(!winding)s.events[s.eventCount-1].value=float(pattern);
}
void trigger(State& s,Reaction r,int slot=0,Vec2 at={6,0},unsigned id=42){
    s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,{-8,0},at,float(r),slot,id};
}
void relay(State& s,bool last,int slot,unsigned id){
    const Vec2 tower{last?6.f:-6.f,0};
    const auto r=last?Reaction::Blackout:Reaction::Sever;
    s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,tower,{},float(r),slot,id};
}
void horde(State& s,bool full){
    // In the dense replay, farther packmates and low-priority procs all
    // arrive first. The selected onsets should match the compact replay.
    if(full){
        while(s.enemyCount<MaxEnemies-3){
            const int i=s.enemyCount;
            hostile(s,enemies[i%enemies.size()],i%2!=0,{-10,0});
            auto& e=s.enemies[i];
            e.id=1100u+i;
            if(e.action==EnemyAction::Strike)s.events[s.eventCount-1].id=e.id;
        }
        while(s.eventCount<MaxEvents-7){
            const int i=s.eventCount;
            trigger(s,Reaction(i%originalReactions),1+i%3,{-12,0});
        }
        trigger(s,Reaction::Echo,0,{-1,0});
        trigger(s,Reaction::FluxShield,0,{-1,0});
    }
    hostile(s,EnemyKind::Warden,true,{2,0});
    hostile(s,EnemyKind::Hexer,false,{3,0});
    boss(s,BossForm::Harvester,false,3,{3,0});
    trigger(s,Reaction::Static,0,{});
    trigger(s,Reaction::Block,0,{1,0});
    trigger(s,Reaction::Lifeline,1,{-1,0});
    assert(!full||(s.eventCount==MaxEvents&&s.enemyCount==MaxEnemies));
}

void hit(State& s,int slot,Vec2 at){
    s.events[s.eventCount++]={EventKind::Hit,Element::Arc,{},at,55.f,slot,42};
}
void overdriveScene(State& s,int scene,bool full){
    s.bots=0x0e;
    for(auto& p:s.players)p.active=true;
    if(scene<=ModEnd){
        const auto r=Reaction(int(Reaction::Scissor)+scene-ModStart);
        if(r==Reaction::Assist)s.bots=0; // only a human can finish a setup
        if(full){
            for(int seat=1;seat<MaxPlayers;++seat)trigger(s,r,seat,{-1,0});
            trigger(s,r,0,{-14,0});
        }
        trigger(s,r);
        if(r==Reaction::Fireburst){
            s.events[s.eventCount-1].from={6,0};
            if(full)for(unsigned id=1;id<=3;++id)
                s.events[s.eventCount++]={EventKind::Ignite,Element::Fire,{6,0},{6,float(id)},2.6f,0,id};
        }
    }else if(scene<=FarJob){
        s.street.kind=scene<=JobEnd?StreetKind(1+scene-JobStart):StreetKind::Convoy;
        const auto r=scene==JobWon?Reaction::StreetWon:scene==JobLost?Reaction::StreetLost:Reaction::StreetStart;
        if(full&&r!=Reaction::StreetStart)s.street={}; // a late result outlives the mark
        trigger(s,r,full?3:0,{6,0},full?0:91);
        if(scene==FarJob)s.events[0].from={-54,0};
    }else if(scene<=PreviewEnd){
        s.room=2;
        s.tyrant=Tyrant(1+scene-PreviewStart);
        trigger(s,Reaction::Tyrant,full?1:0); // no boss body in this room
    }else if(scene<=TyrantEnd){
        const auto move=tyrantMoves[(scene-TyrantReady)%tyrantCount];
        s.tyrant=move.kind;
        s.room=RoomCount-1;
        const bool windup=scene<TyrantAttack;
        boss(s,BossForm::Guardian,windup,move.pattern);
        auto& body=s.enemies[0];
        if(full&&windup){
            trigger(s,Reaction::Tyrant,2,{-4,0},body.id);
            s.events[0].from=body.pos; // the pose and trigger describe one mark
        }
        if(full&&!windup){
            body.pattern=(move.pattern+1)%4;
            if(move.kind==Tyrant::Prophet&&move.pattern==3){
                for(int n=0;n<4;++n)trigger(s,Reaction::Tyrant,1,body.pos,body.id);
                std::rotate(s.events.begin(),s.events.begin()+1,s.events.begin()+s.eventCount);
            }
        }
    }else if(scene==JointBreak){
        s.room=RoomCount-1;
        s.tyrant=Tyrant::Engine;
        boss(s,BossForm::Guardian,true,0);
        s.enemies[0].action=EnemyAction::Recover;
        trigger(s,Reaction::Tyrant,full?2:0,{6,0},s.enemies[0].id);
    }else if(scene<=SaleEnd){
        const unsigned deal=1+scene-SaleStart;
        if(full)trigger(s,Reaction::Market,2,{},deal%3+1);
        trigger(s,Reaction::Market,0,{},deal);
        if(full)s.events[s.eventCount++]={EventKind::Boon,Element::Arc,{},{},1,0,0};
    }else if(scene<=LongShot){
        if(scene==HammerHit){
            s.players[0].diver=Diver::Rook;
            s.players[0].action=Action::Attack;
        }else if(scene==LongShot)s.players[0].diver=Diver::Sable;
        if(full){
            while(s.eventCount<MaxEvents-2){
                const int seat=1+s.eventCount%3;
                s.players[seat].diver=s.players[0].diver;
                s.players[seat].action=s.players[0].action;
                hit(s,seat,{-2,0});
            }
            hit(s,0,{-20,0});
        }
        hit(s,0,{scene==LongShot?17.f:6.f,0});
    }else if(scene==BotHit||scene==BotHitFirst)hit(s,2,{-6,0});
    else if(scene==BotMod||scene==BotModFirst)trigger(s,Reaction::Scissor,1,{-6,0});
    else if(scene==RemoteAssist||scene==RemoteAssistFirst){
        s.bots=0;
        trigger(s,Reaction::Assist,1,{-6,0});
    }else if(scene==FarCrew){
        for(int slot=1;slot<MaxPlayers;++slot){
            const Vec2 at{float(-16-slot),0};
            for(int r=int(Reaction::Scissor);r<=int(Reaction::Assist);++r)
                trigger(s,Reaction(r),slot,at);
            for(auto k:{EventKind::Hit,EventKind::Kill,EventKind::Rail,EventKind::Quake,
                        EventKind::Swing,EventKind::Cast,EventKind::Dash,EventKind::Chain,
                        EventKind::Ignite,EventKind::Corrupt,EventKind::Blast,EventKind::Ultimate})
                s.events[s.eventCount++]={k,Element::Fire,at,at,1,slot,2};
        }
    }else if(scene==BotVolley){
        if(full)while(s.eventCount<MaxEvents-1){
            const int n=s.eventCount;
            const auto kind=n%3==0?EventKind::Quake:n%3==1?EventKind::Cast:EventKind::Dash;
            s.events[s.eventCount++]={kind,Element::Corruption,{-12,0},{-12,0},1,1+n%3,0};
        }
        s.players[2].diver=Diver::Sable;
        s.events[s.eventCount++]={EventKind::Rail,Element::Arc,{6,0},{-4,0},0,2,0};
    }else if(scene==Interrupted){
        // An old mark on a recovering boss is neither a fresh warning nor
        // proof of a broken joint. An armed weapon pin is silent as well.
        s.players[0].mutation=Mutation::Foundry;
        s.players[0].pinTicks=1;
        s.room=RoomCount-1;
        s.tyrant=Tyrant::Engine;
        boss(s,BossForm::Guardian,true,3);
        s.enemies[0].action=EnemyAction::Recover;
        trigger(s,Reaction::Tyrant,0,{},s.enemies[0].id);
        s.events[0].from=s.enemies[0].pos;
    }else if(scene==FeedPreview){
        s.room=3;
        s.tyrant=Tyrant::Prophet;
        trigger(s,Reaction::Tyrant);
    }else{
        if(scene==OverdriveCollision){
            s.room=RoomCount-1;
            s.tyrant=Tyrant::Mimic;
            boss(s,BossForm::Guardian,false,3);
            for(int i=0;i<MaxPlayers;++i)release(s,unsigned(i+2),i,full);
            trigger(s,Reaction::Lifeline,0,{});
            trigger(s,Reaction::Vortex,0,{});
            trigger(s,Reaction::Static,0,{});
            trigger(s,Reaction::Unhook,0,{});
            trigger(s,Reaction::Ricochet,2,{-2,0});
            if(full)while(s.eventCount<MaxEvents-4)
                trigger(s,Reaction::SparkRun,1+s.eventCount%3,{-1,0});
        }
        hostile(s,EnemyKind::Gunner,true,{6,0});
        hit(s,0,{6,0});
        trigger(s,Reaction::Scissor);
        trigger(s,Reaction::SparkRun);
        trigger(s,Reaction::Assist);
        if(scene==GuestAssistStack){
            // Repeat the exact mix from a different seat and map location.
            s.bots=0x0b;
            const Vec2 at{32,27};
            s.players[2].pos=at;
            s.enemies[0].pos+=at;
            for(int n=0;n<s.eventCount;++n){
                auto& e=s.events[n];
                e.slot=2;e.from+=at;e.to+=at;
            }
        }
        assert(scene!=OverdriveCollision||!full||s.eventCount==MaxEvents);
    }
}

void teamScene(State& s,int scene,bool full){
    for(auto& p:s.players)p.active=true;
    s.bots=0x08;
    auto send=[&](Reaction r,int slot,Vec2 from,Vec2 to){
        trigger(s,r,slot,to,r==Reaction::Drone?42:0);
        s.events[s.eventCount-1].from=from;
    };
    if(scene==QuietTeam){
        s.players[0].linkTicks=linkWindowTicks;
        send(Reaction::Link,1,{18,0},{23,0});
        send(Reaction::Drone,2,{-19,0},{-24,0});
        send(Reaction::Drone,0,{},{droneRange+1.f,0});
        send(Reaction::Link,0,{},{2.f*MapSize,0});
        send(Reaction::Drone,3,{},{6,0}); // AI seats have no support weapon
        return;
    }
    if(scene==LinkAway||scene==LinkAwayFirst)return send(Reaction::Link,1,{8,0},{2,0});
    if(scene==DroneOwn||scene==DroneRun){
        s.players[0].action=Action::Down;
        s.players[0].hp=0;
        if(full)send(Reaction::Drone,1,{6,0},{-6,0});
        return send(Reaction::Drone,0,{},{6,0});
    }
    if(scene>=DroneAcross&&scene<=DroneAllyFirst){
        const float side=scene==DroneBack?-6.f:6.f;
        auto& ally=s.players[1];
        ally.pos={-side,0};
        ally.hp=0;ally.action=Action::Down;
        send(Reaction::Drone,1,ally.pos,{side,0});
        if(full){
            // A later snapshot can already show a rescue and a moving mark.
            ally.hp=55;ally.action=Action::Run;ally.pos={22,1};
            s.enemies[s.enemyCount++].id=42;
        }
        return;
    }
    if(scene==TeamCollision)release(s,Tempest,0,full);
    if(full)send(Reaction::Link,2,{-5,0},{-8,0});
    if(scene==LinkSecond)send(Reaction::Link,0,{10,0},{});
    else send(Reaction::Link,3,{},{10,0}); // our AI partner finishes the link
    if(scene==TeamStack||scene==TeamCollision){
        hostile(s,EnemyKind::Gunner,true,{6,0});
        hit(s,0,{6,0});
        trigger(s,Reaction::Assist);
        send(Reaction::Drone,1,{-6,0},{6,0});
    }
    if(scene==TeamCollision){
        release(s,Skywire,3,full,{10,0});
        if(full)while(s.eventCount<MaxEvents){
            if(s.eventCount%2)send(Reaction::Drone,1,{-6,0},{6,0});
            else send(Reaction::Link,3,{},{10,0});
        }
    }
}

void staffScene(State& s,int scene,bool full){
    const int slot=scene==RemoteBolt||scene==FarBolt||scene==RemoteFan?1:0;
    s.players[slot].diver=Diver::Mote;
    s.players[slot].alternate=scene==Trident||scene==RemoteFan;
    const Vec2 origin=slot?Vec2{scene==FarBolt?-22.f:-6.f,0}:Vec2{};
    auto add=[&](EventKind kind,Element element,float value,Vec2 from=Vec2{}){
        s.events[s.eventCount++]={kind,element,from,{6,0},value,slot,42};
    };
    if(scene>=CommonDrop&&scene<=RelicDrop){
        // A guardian can award several items to a seat on one tick.
        if(full){
            add(EventKind::Salvage,Element::Arc,float(ItemId::Foil));
            if(scene==RelicDrop)add(EventKind::Salvage,Element::Arc,float(ItemId::Fork));
        }
        const auto item=scene==CommonDrop?ItemId::Primer:scene==RareDrop?ItemId::Bell:ItemId::Spectrum;
        add(EventKind::Salvage,Element::Arc,float(item));
    }else if(scene==Blink)add(EventKind::Dash,Element::Arc,4.5f);
    else if(scene>=FrostCast&&scene<=PrismCast)add(EventKind::Cast,Element(scene-FrostCast),3.1f);
    else if(scene>=Split&&scene<=Freeze){
        if(full&&scene==Shatter){
            add(EventKind::Spell,Element::Corruption,2);
            add(EventKind::Spell,Element::Arc,6);
        }
        const float code=float(scene-Split+2);
        const Element element=scene==Split?Element::Corruption:Element::Arc;
        add(EventKind::Spell,element,code,scene==Pulse?Vec2{}:Vec2{6,0});
    }else if(scene==StaffCollision){
        release(s,Starbeam,0,full);
        release(s,Orbit,1,full,{-5,0});
        boss(s,BossForm::Maelstrom,false,3);
        hostile(s,EnemyKind::Howitzer,true,{3,0});
        hit(s,0,{6,0});
        add(EventKind::Spell,Element::Arc,3);
        add(EventKind::Salvage,Element::Arc,float(ItemId::Spectrum));
        if(full)while(s.eventCount<MaxEvents)add(EventKind::Spell,Element::Corruption,2);
    }else{
        const auto element=scene<=PrismBolt?Element(scene-FrostBolt):Element::Arc;
        for(int i=0;i<(full&&s.players[slot].alternate?3:1);++i)
            add(EventKind::Spell,element,scene==Finisher?1.f:0.f,origin);
        // A full remote fan cannot advance pitch jitter on a local bolt.
        if(scene==RemoteFan){
            s.players[0].diver=Diver::Mote;
            s.events[s.eventCount++]={EventKind::Spell,Element::Fire,{},{6,0},0,0,0};
        }
    }
}

Pcm readCapture(const fs::path& path,unsigned blockCount){
    const auto bytes=fs::file_size(path);
    assert(bytes==44+blockCount*samplesPerBlock*2);
    std::ifstream input(path,std::ios::binary);
    std::vector<unsigned char> file(bytes);
    assert(input.read(reinterpret_cast<char*>(file.data()),std::streamsize(bytes)));
    Wave w=LoadWaveFromMemory(".wav",file.data(),int(bytes));
    assert(w.data&&w.channels==2&&w.sampleRate==48000&&w.sampleSize==16);
    assert(w.frameCount==blockCount*800);
    const auto* data=static_cast<const std::int16_t*>(w.data);
    Pcm result(data,data+2*w.frameCount);
    UnloadWave(w);
    return result;
}

Pcm render(Mixer& mix,const fs::path& path,bool full){
    assert(mix.beginCapture(path));
    assert(!mix.beginCapture(path));
    for(int scene=0;scene<Count;++scene){
        mix.reset();
        State s{};
        s.players[0].active=true;
        if(scene<=Orbit)release(s,unsigned(scene),0,full);
        else if(scene<=CoilReady){
            ++s.enemyCount; // unrelated enemy at index zero
            const auto kind=enemies[(scene-Raider)%enemies.size()];
            // Distant packmates should not steal a closer warning.
            if(full&&scene>=BladeReady){
                hostile(s,kind,true,{-10,0});
                ++s.enemies[1].id;
            }
            hostile(s,kind,scene>=BladeReady,{6,0});
        }else if(scene==Remote||scene==AllyThenLocal){
            release(s,Tempest,1,full,{-6,0});
            if(scene==AllyThenLocal)release(s,Tempest,0,full);
        }else if(scene==GroundSteps)release(s,FaultLine,0,full);
        else if(scene==PartyBurst){
            for(int i=0;i<MaxPlayers;++i){
                release(s,unsigned(i+2),i,full);
                hostile(s,enemies[i],false);
            }
            s.events[s.eventCount++]={EventKind::Hit,Element::Arc,{},{},160,0,42};
            s.events[s.eventCount++]={EventKind::Kill,Element::Arc,{},{},160,0,42};
        }else if(scene==MissingOwner){
            hostile(s,EnemyKind::Hound,false);
            if(full)s.enemyCount=0; // same legacy fallback after the attacker despawns
        }else if(scene==Invalid){
            release(s,2*diverCount,0,false);
            release(s,UINT32_MAX,0,false);
            release(s,Tempest,-1,false);
            release(s,Tempest,MaxPlayers,false);
            trigger(s,Reaction::Echo,-1);
            trigger(s,Reaction::Echo,MaxPlayers);
            for(auto r:{Reaction::RaidStart,Reaction::DriveWon}){
                trigger(s,r,0,{},driveCount);
                trigger(s,r,1,{},UINT32_MAX);
                trigger(s,r,-1,{},0);
            }
            trigger(s,Reaction::Overload,0,{},0);
            trigger(s,Reaction::Overload,0,{},maxHeat+1);
            trigger(s,Reaction::Mortar,0,{std::numeric_limits<float>::quiet_NaN(),0});
            trigger(s,Reaction::Brace,MaxPlayers);
            trigger(s,Reaction::Scissor,-1);
            trigger(s,Reaction::Recall,MaxPlayers);
            trigger(s,Reaction::Assist,0,{std::numeric_limits<float>::infinity(),0});
            trigger(s,Reaction::SparkRun,0,{std::numeric_limits<float>::quiet_NaN(),0});
            trigger(s,Reaction::Market,0,{},0);
            trigger(s,Reaction::Market,0,{},maxDeal+3);
            trigger(s,Reaction::Market,0,{},UINT32_MAX);
            trigger(s,Reaction::Market,1,{},1);
            trigger(s,Reaction::Link,-1);
            trigger(s,Reaction::Drone,MaxPlayers);
            trigger(s,Reaction::Drone,0,{},0);
            trigger(s,Reaction::Drone,0,{std::numeric_limits<float>::quiet_NaN(),0});
            trigger(s,Reaction::Link);
            s.events[s.eventCount-1].from.x=std::numeric_limits<float>::infinity();
            s.tyrant=Tyrant(255);
            s.street.kind=StreetKind(255);
            trigger(s,Reaction::Tyrant);
            trigger(s,Reaction::StreetStart);
            for(bool last:{false,true}){
                relay(s,last,-1,1);
                relay(s,last,MaxPlayers,2);
                relay(s,last,0,0);
                relay(s,last,0,3);
                relay(s,last,0,UINT32_MAX);
            }
            for(float code:{-1.f,2.5f,float(Reaction::Assist)+.5f,float(Reaction::Count),std::numeric_limits<float>::infinity(),
                            std::numeric_limits<float>::quiet_NaN()})
                s.events[s.eventCount++]={EventKind::Trigger,Element::Fire,{},{},code,0,0};
            boss(s,BossForm::Widow,false,9);
            boss(s,BossForm(255),true,1);
            for(const auto kind:{EventKind::Spell,EventKind::Salvage}){
                for(float value:{-1.f,1.5f,kind==EventKind::Spell?7.f:float(itemCount),
                                 std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()})
                    s.events[s.eventCount++]={kind,Element::Arc,{},{},value,0,0};
                for(int slot:{-1,MaxPlayers})
                    s.events[s.eventCount++]={kind,Element::Arc,{},{},0.f,slot,0};
            }
            s.events[s.eventCount++]={EventKind::Spell,Element(255),{},{},0.f,0,0};
            s.events[s.eventCount++]={EventKind::Salvage,Element::Arc,{},{},0.f,1,0};
        }else if(scene>=Scatter&&scene<=ScatterParty){
            // Simultaneous guests arrive before the listener's own shot.
            for(int i=scene==ScatterParty?MaxPlayers-1:0;i>=0;--i){
                auto& p=s.players[i];
                p.diver=Diver::Sable;
                p.alternate=true;
                for(int ray=0;ray<(full?3:1);++ray)
                    s.events[s.eventCount++]={EventKind::Rail,Element::Arc,{},{4,float(ray)},
                                              scene==ScatterFinish?1.f:0.f,i,unsigned(10+ray)};
            }
            if(scene==ScatterHit){
                s.events[s.eventCount++]={EventKind::Hit,Element::Arc,{},{},70,0,10};
                s.events[s.eventCount++]={EventKind::Kill,Element::Arc,{},{},70,0,10};
            }
        }else if(scene>=ReactionStart&&scene<=ReactionEnd){
            const auto r=Reaction(scene-ReactionStart);
            if(full){
                trigger(s,r,2,{-3,0});
                trigger(s,r,0,{-10,0});
            }
            trigger(s,r);
        }else if(scene==RemoteBlock||scene==GuestFirst)trigger(s,Reaction::Block,2,{-6,0});
        else if(scene==SpiderReady||scene==SpiderLeap){
            hostile(s,EnemyKind::Hound,scene==SpiderReady,{6,0});
            s.enemies[0].bossForm=BossForm::Widow;
            s.enemies[0].radius=.39f;
        }else if(scene>=ArcContact&&scene<=RotContact){
            const auto element=Element(scene-ArcContact);
            if(full)for(int i=0;i<16;++i)
                s.events[s.eventCount++]={EventKind::Blast,Element(i%3),{}, {-9,0},2,-1,5};
            s.events[s.eventCount++]={EventKind::Blast,element,{-8,0},{6,0},2,-1,5};
        }else if(scene>=BossReady&&scene<=TwinJet){
            const bool winding=scene<BossAttack;
            s.seed=24017u+(scene>=Bell?scene-Bell+1:0);
            const auto form=winding?BossForm(scene-BossReady):
                            scene>=Bell?BossForm::Guardian:BossForm((scene-BossAttack)/4);
            boss(s,form,winding,winding||scene>=Bell?3:(scene-BossAttack)%4);
            // A later snapshot can already show the next pattern.
            if(full&&!winding)s.enemies[0].pattern=(s.enemies[0].pattern+1)%4;
        }else if(scene==Horde)horde(s,full);
        else if(scene>=DriveStart&&scene<=DriveEnd){
            const auto r=Reaction(int(Reaction::Wire)+scene-DriveStart);
            if(full){
                trigger(s,r,2,{-1,0}); // nearer ally cannot steal the local effect
                trigger(s,r,0,{-10,0});
            }
            trigger(s,r);
        }else if(scene>=RaidStart&&scene<=WonEnd){
            const auto r=scene<=RaidEnd?Reaction::RaidStart:Reaction::DriveWon;
            const unsigned id=scene-(r==Reaction::RaidStart?RaidStart:WonStart);
            if(full)trigger(s,r,1,{-12,0},(id+1)%driveCount);
            trigger(s,r,full?3:0,{6,0},id);
        }else if(scene>=HeatStart&&scene<=HeatEnd){
            trigger(s,Reaction::Overload,full?2:0,{full?-36.f:0.f,0},scene-HeatStart+1);
        }else if(scene==RemoteWire||scene==GuestWireFirst)
            trigger(s,Reaction::Wire,2,{-6,0});
        else if(scene==FarReward)trigger(s,Reaction::DriveWon,1,{-58,0},0);
        else if(scene==DriveBurst){
            if(full)while(s.eventCount<MaxEvents-1){
                const auto r=Reaction(int(Reaction::Wire)+s.eventCount%(driveCount-1));
                trigger(s,r,0,{-1,0});
            }
            trigger(s,Reaction::Vortex);
        }else if(scene==Collision||scene==GridCollision||scene==RelayCollision){
            // Four ultimates, a boss plow and multiple local/remote reactions
            // in one presentation. Visual traces must not change the trim.
            horde(s,false);
            trigger(s,Reaction::Lifeline,0,{});
            for(int i=0;i<MaxPlayers;++i)release(s,unsigned((i+3)%6),i,full);
            s.events[s.eventCount++]={EventKind::Hit,Element::Fire,{},{},99,0,71};
            s.events[s.eventCount++]={EventKind::Hurt,Element::Arc,{},{},12,0,71};
            s.events[s.eventCount++]={EventKind::Ignite,Element::Fire,{},{},1,0,71};
            s.events[s.eventCount++]={EventKind::Corrupt,Element::Corruption,{},{},1,0,71};
            if(scene==GridCollision||scene==RelayCollision){
                if(scene==RelayCollision){
                    relay(s,false,2,2);
                    relay(s,true,3,1);
                }
                // Force both site transitions and a heat tick into the boss
                // collision. A late snapshot must still fit under full scale.
                trigger(s,Reaction::Overload,1,{},maxHeat);
                trigger(s,Reaction::RaidStart,1,{},unsigned(Drive::Wire));
                trigger(s,Reaction::DriveWon,2,{},unsigned(Drive::Mortar));
                if(full)while(s.eventCount<MaxEvents-2)trigger(s,Reaction::Lens,0,{});
                trigger(s,Reaction::Cadence,0,{});
                trigger(s,Reaction::Vortex,0,{});
            }
        }else if(scene==PeakStack){
            trigger(s,Reaction::Wire,0,{});
            trigger(s,Reaction::RaidStart,0,{},unsigned(Drive::Wire));
            trigger(s,Reaction::DriveWon,0,{},unsigned(Drive::Wire));
        }else if(scene>=Unhook&&scene<=Sidestep){
            const auto r=scene==Unhook?Reaction::Unhook:scene==SlamCancel?Reaction::Brace:Reaction::Sidestep;
            if(full){
                trigger(s,r,3,{-1,0});
                trigger(s,r,0,{-10,0});
            }
            trigger(s,r);
        }else if(scene==CounterStack){
            trigger(s,Reaction::Wire);
            trigger(s,Reaction::Static);
            trigger(s,Reaction::Cadence);
            trigger(s,Reaction::Unhook);
        }else if(scene>=FirstCut&&scene<=RelaySignals){
            // Either tower can be first. A guest can hear a crew cut after
            // the state has already advanced to the end of the fight.
            if(full){s.phase=RunPhase::Victory;s.grid.relays=3;}
            if(scene!=FinalCut)relay(s,false,full?3:0,full?1:2);
            if(scene!=FirstCut)relay(s,true,full?0:2,full?2:1);
            if(scene==RelaySignals){
                hostile(s,EnemyKind::Gunner,true,{6,0});
                hostile(s,EnemyKind::Raider,false,{6,0});
                trigger(s,Reaction::Sidestep);
            }
        }else if(scene>=RoomClear&&scene<=SwitchWin){
            auto signal=[&](EventKind kind){s.events[s.eventCount++]={kind,Element::Arc,{},{},1,0,0};};
            if(scene==RoomClear)signal(EventKind::Clear);
            if(scene==SmallPickup||scene==PickupWin)signal(EventKind::Pickup);
            if(scene==Win||scene==PickupWin){
                if(full)signal(EventKind::Clear);
                signal(EventKind::Victory);
                if(full){signal(EventKind::Victory);signal(EventKind::Clear);}
            }
        }else if(scene>=NearbyCast&&scene<=NearbySwing){
            const auto k=scene==NearbyCast?EventKind::Cast:scene==NearbyDash?EventKind::Dash:EventKind::Swing;
            // A teammate uses the same sample on the left first. A full
            // queue of local copies still gives one clean release on the right.
            s.events[s.eventCount++]={k,Element::Fire,{}, {-6,0},0,2,0};
            do{s.events[s.eventCount++]={k,Element::Fire,{}, {6,0},0,0,0};}
            while(full&&s.eventCount<MaxEvents);
        }else if(scene==RecentFlame){
            s.events[s.eventCount++]={EventKind::Ignite,Element::Fire,{}, {-6,0},0,1,0};
        }else if(scene>=ModStart&&scene<=OverdriveCollision)overdriveScene(s,scene,full);
        else if((scene>=LinkFirst&&scene<=TeamCollision)||scene==DroneRun)teamScene(s,scene,full);
        else if(scene>=FrostBolt&&scene<=StaffCollision)staffScene(s,scene,full);
        else if(scene==PulseRun)staffScene(s,Pulse,full);
        else if(scene==TailLimit)trigger(s,Reaction::GravityWell);
        else if(scene==ReactorRun)trigger(s,Reaction::SparkRun);
        else{
            ++s.enemyCount;
            hostile(s,EnemyKind::Drone,true);
            boss(s,BossForm::Obelisk,true,3);
            s.enemies[1].phase=s.enemies[2].phase=scene==Late?.85f:.01f;
        }
        for(int block=0;block<blocks;++block){
            // At dt=0 each step still writes one block. The beds remain at
            // zero, isolating effects until the cooldown scenes.
            mix.frame(scene>=Hold?TickDt:0.f,true,false,false,full);
            if(block==0)mix.events(s,scene==GuestAssistStack?2:0);
            else if((scene==LinkAwayFirst||scene==DroneAllyFirst)&&block==1){
                s.eventCount=0;
                teamScene(s,scene==LinkAwayFirst?LinkSecond:DroneOwn,false);
                mix.events(s,0);
            }else if(scene==DroneRun&&(block==27||block==54||(full&&(block==1||block==28||block==55))))
                mix.events(s,0);
            else if(scene==PulseRun&&block<=21&&(block%5==0||(full&&block%5==1)))
                mix.events(s,0);
            else if(scene==FeedPreview&&(block==32||(full&&block==33))){
                // Compress the gap between the street warning and return.
                if(block==32)std::swap(s.events[0].from,s.events[0].to);
                mix.events(s,0);
            }else if((scene==BotHitFirst||scene==BotModFirst||scene==RemoteAssistFirst)&&block==1){
                s.eventCount=0;
                if(scene==BotHitFirst)hit(s,0,{6,0});
                else if(scene==RemoteAssistFirst){
                    // A teammate finishes our setup just after two other
                    // players combined. Only the finisher has a seat ID.
                    trigger(s,Reaction::Assist,3);
                    s.events[0].from={.12f,0};
                }else trigger(s,Reaction::Scissor);
                mix.events(s,0);
            }else if((scene==GuestFirst||scene==GuestWireFirst)&&block==1){
                s.eventCount=0;
                trigger(s,scene==GuestFirst?Reaction::Block:Reaction::Wire);
                mix.events(s,0);
            }else if(full&&block==1&&((scene>=DriveStart&&scene<=HeatEnd)||
                                      (scene>=Unhook&&scene<=RelaySignals)||
                                      (scene>=ModStart&&scene<=LongShot)||
                                      (scene>=LinkFirst&&scene<=TeamStack)||
                                      (scene>=FrostBolt&&scene<=RelicDrop)||scene==Starbeam||scene==Orbit)){
                mix.events(s,0); // a duplicate snapshot cannot spend a second onset
            }else if(scene==PeakStack&&block==7){
                // Deliberately line up four identical local releases against
                // the terminal tails. The unprotected sum clips both channels.
                s.eventCount=0;
                for(int i=0;i<4;++i)release(s,Tempest,0,full);
                mix.events(s,0);
            }else if(scene>=CircuitSwitch&&scene<=SwitchWin&&block==1){
                s.players[0].element=Element::Corruption;
                mix.events(s,0);
            }else if((scene==SwitchClear||scene==SwitchWin)&&block==9){
                // Seed 24017, Vesper with all sites. The circuit switch
                // precedes the fourth guardian's clear by eight frames.
                s.events[s.eventCount++]={EventKind::Clear};
                if(scene==SwitchWin)s.events[s.eventCount++]={EventKind::Victory};
                mix.events(s,0);
            }else if(full&&((scene==Win&&block==1)||
                            ((scene==SwitchClear||scene==SwitchWin)&&block==10))){
                mix.events(s,0);
            }else if(scene==RecentFlame&&(block==11||(full&&block==12))){
                // A rail accent spent the shared cooldown eleven ticks
                // before the listener's cast on the mixed route.
                s.events[0]={EventKind::Cast,Element::Fire,{}, {6,0},0,0,0};
                mix.events(s,0);
            }else if(scene==ReactorRun){
                // Actual tier-three timing. Repeated snapshots immediately
                // after each beat cannot eat the next hop's time slot.
                if(block==4||block==9||block==15||block==19||block==23){
                    s.eventCount=0;
                    trigger(s,block==9?Reaction::Fireburst:block==15?Reaction::GravityRift:Reaction::SparkRun);
                    mix.events(s,0);
                }else if(full&&(block==1||block==5||block==10||block==16||block==20||block==24))
                    mix.events(s,0);
            }else if(scene==TailLimit){
                // Three distinct clips overlap at 300 ms. A fourth at the
                // same priority must wait until one of the tails has ended.
                s.eventCount=0;
                if(block==6)trigger(s,Reaction::Detonator);
                if(block==12)trigger(s,Reaction::Cadence);
                if(block==18&&full)trigger(s,Reaction::Execute);
                if(block==25)trigger(s,Reaction::Execute);
                mix.events(s,0);
            }else if(scene==GroundSteps&&(block==6||block==12)){
                s.eventCount=1;
                s.events[0]={EventKind::Quake,Element::Arc,{},{block==6?5.f:8.f,0},2.25f,0,4};
                mix.events(s,0);
            }else if(scene==Hold&&full){
                std::rotate(s.enemies.begin(),s.enemies.begin()+1,s.enemies.begin()+s.enemyCount);
                mix.events(s,0);
            }
        }
    }
    assert(mix.endCapture());
    return readCapture(path,Count*blocks);
}
int peak(Samples samples){
    int value=0;
    for(auto sample:samples)value=std::max(value,std::abs(int(sample)));
    return value;
}
double energy(Samples samples,int side){
    double result=0;
    for(std::size_t n=side;n<samples.size();n+=2)result+=double(samples[n])*samples[n];
    return result;
}
void weatherCheck(Mixer& mix,const fs::path& path){
    // Repeat the same music transitions with and without weather. The
    // difference isolates the stereo generator, including its fade-outs.
    auto capture=[&](bool wet){
        assert(mix.beginCapture(path));
        State s{};
        s.players[0].active=true;
        for(int i=0;i<720;++i){
            const bool pause=i>=120&&i<240;
            const bool play=i<480||i>=600;
            if(i==660)mix.reset();
            s.seed=!wet||i>=660?24017u:i<240||i>=600?24021u:24022u;
            mix.frame(TickDt,play,pause,i>=360&&i<480,wet);
            if(play&&!pause)mix.events(s,0);
        }
        assert(mix.endCapture());
        return readCapture(path,720);
    };
    const auto dry=capture(false);
    auto weather=capture(true);
    for(std::size_t n=0;n<weather.size();++n){
        const int diff=weather[n]-dry[n];
        assert(std::abs(diff)<1600); // even a close drop stays below the staff
        weather[n]=std::int16_t(diff);
    }
    auto second=[&](int n){return Samples(weather).subspan(n*blocks*samplesPerBlock,blocks*samplesPerBlock);};
    auto power=[](Samples a){return (energy(a,0)+energy(a,1))/double(a.size());};
    auto edges=[&](Samples a){
        double sum=0;
        for(std::size_t n=2;n<a.size();++n){
            const double delta=a[n]-a[n-2];
            sum+=delta*delta;
        }
        return sum/(power(a)*double(a.size()));
    };
    const auto snow=second(1),rain=second(5);
    for(auto a:{snow,rain}){
        assert(power(a)>25*25&&power(a)<200*200);
        assert(energy(a,0)>.75*energy(a,1)&&energy(a,0)<1.25*energy(a,1));
    }
    assert(edges(rain)>2*edges(snow)); // patter above the wind's lower band
    assert(power(second(3))<.10*power(snow)); // pause
    assert(power(second(7))<.75*power(rain)); // boss
    assert(peak(second(9))<=1); // back at the menu
    assert(peak(second(10))>100&&peak(second(11))==0); // reset between runs
}
// With a real clock the beds are audible. Match a block against the
// isolated onset, differencing adjacent frames per channel so a sustained
// bass tail cannot stand in for a missing transient.
void matchAttack(Samples ref,Samples run){
    double power=0,match=0;
    for(int n=2;n<samplesPerBlock;++n){
        const double edge=ref[n]-ref[n-2];
        power+=edge*edge;
        match+=edge*(run[n]-run[n-2]);
    }
    assert(match>.70*power&&match<1.30*power);
}
} // namespace

int main(){
    SetTraceLogLevel(LOG_WARNING);
    const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
    const auto file=fs::temp_directory_path()/("motherland-audio-"+std::to_string(stamp)+".wav");
    Mixer mix(false);
    const auto pcm=render(mix,file,false);
    // Device mute, duplicate visual rays and repeated snapshots must leave
    // the offline mix unchanged. Reopen the same mixer to check reset too.
    assert(render(mix,file,true)==pcm);
    weatherCheck(mix,file);
    assert(fs::remove(file));
    auto clip=[&](int scene){return Samples(pcm).subspan(scene*blocks*samplesPerBlock,blocks*samplesPerBlock);};
    for(int i=Tempest;i<=CoilReady;++i){
        const auto a=clip(i);
        assert(peak(a.first(samplesPerBlock))>80); // first 16.7 ms
        assert(peak(a)>(i<=Orbit?7800:950));
        for(int j=0;j<i;++j)assert(!std::ranges::equal(a,clip(j)));
        if(i>=Raider)assert(energy(a,1)>2*energy(a,0)); // shooter right, victim left
    }
    assert(peak(clip(Invalid))==0&&peak(clip(Late))==0);
    assert(peak(clip(MissingOwner))>400);
    assert(energy(clip(Remote),0)>2*energy(clip(Remote),1));
    assert(peak(clip(Remote))<peak(clip(Tempest))/2);
    assert(peak(clip(AllyThenLocal))>=peak(clip(Tempest)));
    const auto plain=clip(FaultLine),travel=clip(GroundSteps);
    assert(std::ranges::equal(plain.first(6*samplesPerBlock),travel.first(6*samplesPerBlock)));
    assert(!std::ranges::equal(plain,travel));
    assert(peak(clip(Scatter))>6500&&peak(clip(ScatterFinish))>6500);
    assert(peak(clip(Scatter).subspan(26*samplesPerBlock))==0);
    assert(peak(clip(ScatterHit).subspan(26*samplesPerBlock))>100);
    assert(peak(clip(ScatterParty))>6500&&peak(clip(ScatterParty))<17500);
    for(int i=ReactionStart;i<=TwinJet;++i){
        if(i==GuestFirst||i==RemoteBlock)continue;
        const auto a=clip(i);
        assert(peak(a.first(samplesPerBlock))>150);
        assert(peak(a)>1100);
        assert(energy(a,1)>2*energy(a,0));
        // Even the slowest Obelisk impact must ring out within one second.
        const int stop=i<=ReactionEnd?30:i>=ArcContact&&i<=RotContact?11:57;
        assert(peak(a.subspan(stop*samplesPerBlock))==0);
        for(int j=ReactionStart;j<i;++j)assert(!std::ranges::equal(a,clip(j)));
    }
    const auto local=clip(ReactionStart+int(Reaction::Block));
    const auto remote=clip(RemoteBlock),both=clip(GuestFirst);
    assert(energy(remote,0)>2*energy(remote,1)&&peak(remote)<peak(local)/2);
    assert(std::ranges::equal(remote.first(samplesPerBlock),both.first(samplesPerBlock)));
    assert(energy(both,1)>5*energy(remote,1));
    assert(peak(clip(Horde))>6000&&peak(clip(Horde))<27000);
    assert(peak(clip(Collision))>8000&&peak(clip(Collision))<27000);
    for(int i=DriveStart;i<=HeatEnd;++i){
        const auto a=clip(i);
        assert(peak(a.first(samplesPerBlock))>150);
        assert(peak(a)>1200);
        if(i<HeatStart)assert(energy(a,1)>2*energy(a,0)); // contact on right, source on left
        else{
            const double balance=energy(a,1)/energy(a,0);
            assert(balance>.8&&balance<1.2&&peak(a)<peak(clip(DriveStart)));
        }
        const int stop=i<=DriveEnd?26:i<=WonEnd?38:16;
        assert(peak(a.subspan(stop*samplesPerBlock))==0);
        for(int j=ReactionStart;j<i;++j)assert(!std::ranges::equal(a,clip(j)));
    }
    assert(std::ranges::equal(clip(DriveBurst),clip(DriveStart+int(Drive::Vortex))));
    const auto allyWire=clip(RemoteWire),wirePair=clip(GuestWireFirst);
    assert(energy(allyWire,0)>2*energy(allyWire,1)&&peak(allyWire)<peak(clip(DriveStart))/2);
    assert(std::ranges::equal(allyWire.first(samplesPerBlock),wirePair.first(samplesPerBlock)));
    assert(energy(wirePair,1)>5*energy(allyWire,1));
    assert(energy(clip(FarReward),0)>2*energy(clip(FarReward),1));
    assert(peak(clip(FarReward))>peak(clip(WonStart))/2);
    assert(peak(clip(GridCollision))>8000&&peak(clip(GridCollision))<27000);
    assert(peak(clip(PeakStack))>26214);
    for(int i=Unhook;i<=Sidestep;++i){
        const auto a=clip(i);
        assert(peak(a.first(samplesPerBlock))>150&&peak(a)>1700);
        assert(energy(a,1)>2*energy(a,0));
        assert(peak(a.subspan(16*samplesPerBlock))==0);
        for(int j=ReactionStart;j<i;++j)assert(!std::ranges::equal(a,clip(j)));
    }
    // Below the gain budget all four layers must survive independently,
    // to within the final PCM rounding of each isolated reference.
    const auto stack=clip(CounterStack),wire=clip(DriveStart),catchBlade=clip(Unhook);
    const auto status=clip(ReactionStart+int(Reaction::Static));
    const auto trait=clip(ReactionStart+int(Reaction::Cadence));
    for(std::size_t i=0;i<stack.size();++i)
        assert(std::abs(stack[i]-wire[i]-status[i]-trait[i]-catchBlade[i])<=2);
    const auto first=clip(FirstCut),last=clip(FinalCut),pair=clip(RelayPair);
    assert(energy(first,0)>2*energy(first,1)&&energy(last,1)>2*energy(last,0));
    assert(peak(first.first(samplesPerBlock))>150&&peak(last.first(samplesPerBlock))>150);
    assert(peak(first)>3000&&peak(last)>peak(first));
    assert(energy(last,1)>2*energy(first,0));
    assert(peak(first.subspan(13*samplesPerBlock))==0);
    assert(peak(last.subspan(18*samplesPerBlock))==0);
    const auto signals=clip(RelaySignals),warning=clip(GunReady),attack=clip(Raider),step=clip(Sidestep);
    for(std::size_t i=0;i<pair.size();++i){
        assert(std::abs(pair[i]-first[i]-last[i])<=1);
        assert(std::abs(signals[i]-pair[i]-warning[i]-attack[i]-step[i])<=2);
    }
    assert(peak(clip(RelayCollision))>8000&&peak(clip(RelayCollision))<27000);
    const auto win=clip(Win),prior=clip(CircuitSwitch),overlap=clip(SwitchWin);
    assert(peak(clip(SmallPickup))>500&&peak(clip(RoomClear))>peak(clip(SmallPickup)));
    assert(peak(win)>peak(clip(RoomClear))&&peak(prior)>500);
    assert(std::ranges::equal(win,clip(PickupWin)));
    const std::size_t at=9*samplesPerBlock;
    assert(std::ranges::equal(prior.first(at),overlap.first(at)));
    const auto clear=clip(RoomClear),ordinary=clip(SwitchClear);
    assert(std::ranges::equal(prior.first(at),ordinary.first(at)));
    for(std::size_t i=at;i<overlap.size();++i){
        assert(std::abs(overlap[i]-prior[i]-win[i-at])<=1);
        assert(std::abs(ordinary[i]-prior[i]-clear[i-at])<=1);
    }
    for(int i=NearbyCast;i<=NearbySwing;++i){
        const auto a=clip(i);
        assert(energy(a,1)>2*energy(a,0));
        assert(peak(a)>4500&&peak(a)<12500);
    }
    const auto fire=clip(RecentFlame);
    const auto before=fire.first(11*samplesPerBlock),after=fire.subspan(11*samplesPerBlock);
    assert(energy(before,0)>2*energy(before,1)&&peak(before)>500);
    assert(energy(after,1)>2*energy(after,0)&&peak(after)>4500);
    for(int i=ModStart;i<=LongShot;++i){
        const auto a=clip(i);
        assert(peak(a.first(192))>600); // first 2 ms, including distant rail feedback
        assert(peak(a)>2300&&peak(a)<14000);
        if(i>=SaleStart&&i<=SaleEnd){
            const auto balance=energy(a,1)/energy(a,0);
            assert(balance>.80&&balance<1.2);
        }else if(i>=JobStart&&i<=PreviewEnd)assert(energy(a,0)>2*energy(a,1));
        else assert(energy(a,1)>2*energy(a,0));
        const int stop=i<=ModEnd?23:i>=LocalHit?11:34;
        assert(peak(a.subspan(stop*samplesPerBlock))==0);
        for(int j=ModStart;j<i;++j)assert(!std::ranges::equal(a,clip(j)));
    }
    assert(peak(clip(FarJob))>peak(clip(JobStart))/2);
    assert(peak(clip(FarCrew))==0&&peak(clip(Interrupted))==0);
    const auto preview=clip(PreviewStart+int(Tyrant::Prophet)-1),fed=clip(FeedPreview);
    assert(std::ranges::equal(preview.first(32*samplesPerBlock),fed.first(32*samplesPerBlock)));
    const auto swallow=fed.subspan(32*samplesPerBlock);
    assert(peak(swallow)>2500&&energy(swallow,0)>2*energy(swallow,1));
    const auto volley=clip(BotVolley);
    assert(peak(volley)>500&&peak(volley)<3000&&energy(volley,1)>2*energy(volley,0));
    for(int i:{BotHit,BotMod,RemoteAssist}){
        const auto ally=clip(i),mixPair=clip(i+1),own=clip(i==BotHit?LocalHit:i==RemoteAssist?ModEnd:ModStart);
        assert(peak(ally)>500&&peak(ally)<peak(own)/(i==RemoteAssist?2:3));
        assert(energy(ally,0)>2*energy(ally,1));
        assert(std::ranges::equal(ally.first(samplesPerBlock),mixPair.first(samplesPerBlock)));
        for(std::size_t n=samplesPerBlock;n<mixPair.size();++n)
            assert(std::abs(mixPair[n]-ally[n]-own[n-samplesPerBlock])<=1);
    }
    // A warning, weapon contact, mutation, reactor and combo can coincide.
    // Below the onset budget the entire sum must survive PCM rounding.
    const auto linked=clip(AssistStack),contact=clip(LocalHit),shears=clip(ModStart),assist=clip(ModEnd);
    assert(std::ranges::equal(linked,clip(GuestAssistStack)));
    const auto hop=clip(ModStart+int(Reaction::SparkRun)-int(Reaction::Scissor));
    for(std::size_t n=0;n<linked.size();++n)
        assert(std::abs(linked[n]-warning[n]-contact[n]-shears[n]-hop[n]-assist[n])<=3);
    assert(peak(clip(OverdriveCollision))>8500&&peak(clip(OverdriveCollision))<27000);

    const auto pulse=clip(LinkFirst),drone=clip(DroneOwn),across=clip(DroneAcross),back=clip(DroneBack);
    assert(std::ranges::equal(pulse,clip(LinkSecond))); // both roles hear the same midpoint
    assert(peak(pulse)>peak(assist)*3/2&&peak(pulse)>peak(clip(LinkAway))*3/2);
    assert(energy(pulse,1)>2*energy(pulse,0)&&peak(pulse.subspan(30*samplesPerBlock))==0);
    assert(peak(pulse.subspan(8*samplesPerBlock,5*samplesPerBlock))>4500);
    assert(peak(clip(QuietTeam))==0);
    assert(peak(drone)>1200&&peak(drone)<3000&&peak(across)<peak(drone)/2);
    for(auto sound:{drone,across,back})assert(peak(sound.subspan(8*samplesPerBlock))==0);
    // The first two blocks contain only the body. By block four the
    // return chirp is at the marked target, even after a rescue.
    for(int side:{0,1}){
        const auto path=side?back:across;
        const auto body=path.first(2*samplesPerBlock),mark=path.subspan(4*samplesPerBlock);
        assert(energy(body,side)>2*energy(body,1-side));
        assert(energy(mark,1-side)>2*energy(mark,side));
    }
    const auto team=clip(TeamStack),links=clip(LinkAwayFirst),shots=clip(DroneAllyFirst);
    const auto away=clip(LinkAway);
    for(std::size_t n=0;n<team.size();++n){
        assert(std::abs(team[n]-pulse[n]-across[n]-warning[n]-contact[n]-assist[n])<=3);
        const int ownLink=n<samplesPerBlock?0:pulse[n-samplesPerBlock];
        const int ownShot=n<samplesPerBlock?0:drone[n-samplesPerBlock];
        assert(std::abs(links[n]-away[n]-ownLink)<=1);
        assert(std::abs(shots[n]-across[n]-ownShot)<=1);
    }
    assert(peak(clip(TeamCollision))>8500&&peak(clip(TeamCollision))<27000);
    for(int i=FrostBolt;i<=RelicDrop;++i){
        const auto a=clip(i);
        assert(peak(a.first(samplesPerBlock))>500);
        assert(peak(a)>2100&&peak(a)<14500);
        assert(peak(a.subspan(36*samplesPerBlock))==0);
        if((i>=Split&&i<=PrismCast)&&i!=Pulse)assert(energy(a,1)>2*energy(a,0));
        else{
            const auto balance=energy(a,1)/energy(a,0);
            assert(balance>.80&&balance<1.2);
        }
        for(int j=FrostBolt;j<i;++j)assert(!std::ranges::equal(a,clip(j)));
    }
    const auto remoteStaff=clip(RemoteBolt);
    assert(energy(remoteStaff,0)>2*energy(remoteStaff,1)&&peak(remoteStaff)<peak(clip(FrostBolt))/2);
    assert(peak(clip(FarBolt))==0);
    assert(peak(clip(StaffCollision))>6500&&peak(clip(StaffCollision))<27000);
    assert(peak(clip(RelicDrop).subspan(18*samplesPerBlock))>100);
    assert(peak(clip(CommonDrop).subspan(18*samplesPerBlock))==0);
    for(int beat:{0,5,10,15,20})
        matchAttack(clip(Pulse),clip(PulseRun).subspan(beat*samplesPerBlock));
    for(int beat:{0,27,54}){
        const auto run=clip(DroneRun).subspan(beat*samplesPerBlock);
        constexpr int mark=42*48*2; // source-to-target delay in stereo samples
        matchAttack(drone,run);
        matchAttack(drone.subspan(mark),run.subspan(mark));
    }
    for(int beat:{0,4,9,15,19,23}){
        const auto r=beat==9?Reaction::Fireburst:beat==15?Reaction::GravityRift:Reaction::SparkRun;
        const auto ref=clip(ModStart+int(r)-int(Reaction::Scissor));
        const auto run=clip(ReactorRun).subspan(beat*samplesPerBlock);
        matchAttack(ref,run);
    }
    assert(peak(clip(PartyBurst))>8000&&peak(pcm)<=30802); // .94 stereo ceiling
}
