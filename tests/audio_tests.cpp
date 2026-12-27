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
                             EnemyKind::Warden,EnemyKind::Hexer};
constexpr int reactions=int(Reaction::Backfire)+1;
enum Scene {
    Tempest,Undertow,FaultLine,Meltdown,Skywire,Crossfire,
    Raider,Gunner,Drone,Breaker,Warden,Hexer,BladeReady,GunReady,BeamReady,RamReady,Brace,HexReady,
    Remote,AllyThenLocal,GroundSteps,PartyBurst,MissingOwner,Invalid,
    Scatter,ScatterFinish,ScatterHit,ScatterParty,Late,
    ReactionStart,ReactionEnd=ReactionStart+reactions-1,RemoteBlock,GuestFirst,
    SpiderReady,SpiderLeap,ArcContact,FireContact,RotContact,
    BossReady,BossAttack=BossReady+4,Bell=BossAttack+16,Prism,Press,
    Horde,Collision,Hold,TailLimit,Count
};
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
    }else if(id==FaultLine)add(EventKind::Quake,origin,2.25f,4);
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
void trigger(State& s,Reaction r,int slot=0,Vec2 at={6,0}){
    s.events[s.eventCount++]={EventKind::Trigger,Element::Arc,{-8,0},at,float(r),slot,42};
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
            trigger(s,Reaction(i%reactions),1+i%3,{-12,0});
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

Pcm render(Mixer& mix,const fs::path& path,bool full){
    assert(mix.beginCapture(path));
    assert(!mix.beginCapture(path));
    for(int scene=0;scene<Count;++scene){
        mix.reset();
        State s{};
        s.players[0].active=true;
        if(scene<=Crossfire)release(s,unsigned(scene),0,full);
        else if(scene<=HexReady){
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
            release(s,6,0,false);
            release(s,UINT32_MAX,0,false);
            release(s,Tempest,-1,false);
            release(s,Tempest,MaxPlayers,false);
            trigger(s,Reaction::Echo,-1);
            trigger(s,Reaction::Echo,MaxPlayers);
            for(float code:{-1.f,2.5f,float(reactions),std::numeric_limits<float>::infinity(),
                            std::numeric_limits<float>::quiet_NaN()})
                s.events[s.eventCount++]={EventKind::Trigger,Element::Fire,{},{},code,0,0};
            boss(s,BossForm::Widow,false,9);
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
        }else if(scene>=BossReady&&scene<=Press){
            const bool winding=scene<BossAttack;
            s.seed=24017u+(scene>=Bell?scene-Bell+1:0);
            const auto form=winding?BossForm(scene-BossReady):
                            scene>=Bell?BossForm::Guardian:BossForm((scene-BossAttack)/4);
            boss(s,form,winding,winding||scene>=Bell?3:(scene-BossAttack)%4);
            // A later snapshot can already show the next pattern.
            if(full&&!winding)s.enemies[0].pattern=(s.enemies[0].pattern+1)%4;
        }else if(scene==Horde)horde(s,full);
        else if(scene==Collision){
            // Four ultimates, a boss plow and multiple local/remote reactions
            // in one presentation. Visual traces must not change the trim.
            horde(s,false);
            trigger(s,Reaction::Lifeline,0,{});
            for(int i=0;i<MaxPlayers;++i)release(s,unsigned((i+3)%6),i,full);
            s.events[s.eventCount++]={EventKind::Hit,Element::Fire,{},{},99,0,71};
            s.events[s.eventCount++]={EventKind::Hurt,Element::Arc,{},{},12,0,71};
            s.events[s.eventCount++]={EventKind::Ignite,Element::Fire,{},{},1,0,71};
            s.events[s.eventCount++]={EventKind::Corrupt,Element::Corruption,{},{},1,0,71};
        }else if(scene==TailLimit)trigger(s,Reaction::GravityWell);
        else{
            ++s.enemyCount;
            hostile(s,EnemyKind::Drone,true);
            boss(s,BossForm::Obelisk,true,3);
            s.enemies[1].phase=s.enemies[2].phase=scene==Late?.85f:.01f;
        }
        for(int block=0;block<blocks;++block){
            // At dt=0 each step still writes one block. The beds remain at
            // zero, isolating effects until the two cooldown scenes.
            mix.frame(scene>=Hold?TickDt:0.f,true,false,false,full);
            if(block==0)mix.events(s,0);
            else if(scene==GuestFirst&&block==1){
                s.eventCount=0;
                trigger(s,Reaction::Block);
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
    const auto bytes=fs::file_size(path);
    assert(bytes==44+Count*blocks*samplesPerBlock*2);
    std::ifstream input(path,std::ios::binary);
    std::vector<unsigned char> file(bytes);
    assert(input.read(reinterpret_cast<char*>(file.data()),std::streamsize(bytes)));
    Wave w=LoadWaveFromMemory(".wav",file.data(),int(bytes));
    assert(w.data&&w.channels==2&&w.sampleRate==48000&&w.sampleSize==16);
    assert(w.frameCount==Count*blocks*800);
    const auto* data=static_cast<const std::int16_t*>(w.data);
    Pcm result(data,data+2*w.frameCount);
    UnloadWave(w);
    return result;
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
    assert(fs::remove(file));
    auto clip=[&](int scene){return Samples(pcm).subspan(scene*blocks*samplesPerBlock,blocks*samplesPerBlock);};
    for(int i=Tempest;i<=HexReady;++i){
        const auto a=clip(i);
        assert(peak(a.first(samplesPerBlock))>80); // first 16.7 ms
        assert(peak(a)>(i<=Crossfire?7800:950));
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
    for(int i=ReactionStart;i<=Press;++i){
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
    assert(peak(clip(PartyBurst))>8000&&peak(pcm)<32000);
}
