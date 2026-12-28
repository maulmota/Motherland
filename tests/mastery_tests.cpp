// Use the public host step. Real windups create the owned hazards and all
// contacts use the live sweep, piston or ordered rail trace.
#include "pilot.hpp"

#include <algorithm>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <numbers>
#include <string_view>
#include <vector>

namespace {
using namespace ml;
using EnemyKind::Brute, EnemyKind::Elite, EnemyKind::Warden;
using enum Reaction;
constexpr float pi=std::numbers::pi_v<float>;
[[noreturn]] void fail(const char* test,int line) {
    std::fprintf(stderr,"mastery_tests.cpp(%d) %s\n",line,test);
    std::exit(1);
}
#define CHECK(test) do { if(!(test))fail(#test,__LINE__); } while(false)
bool close(float a,float b) {return std::abs(a-b)<.002f;}

Map range() {
    Map m;
    m.tiles.fill(Tile::Asphalt);
    m.spawn={30,30};
    m.seed=24017;
    for(int i=0;i<RoomCount;++i)m.rooms[i]={m.spawn+Vec2{14.f*i,0},11.f};
    return m;
}
struct Scene {
    Map map=range();
    Sim sim;
    State& s=sim.state;
    Player& p=s.players[0];
    std::vector<Event> log;
    Scene(Diver d,bool alt=false,Difficulty difficulty=Difficulty::Standard)
        :sim(map,d,alt,1,0,0,difficulty) {
        s.enemyCount=s.remaining=s.reinforcements=s.hazardCount=s.pickupCount=0;
        p.invuln=0;
    }
    Enemy& add(EnemyKind kind,Vec2 offset,float life=900.f) {
        auto& e=s.enemies[s.enemyCount++];
        ++s.remaining;
        e={};
        e.id=1000u+unsigned(s.enemyCount);
        e.kind=kind;
        e.pos=map.spawn+offset;
        e.hp=e.maxHp=life;
        e.radius=kind==Warden?.65f:kind==Brute?.83f:1.08f;
        e.duration=200;
        return e;
    }
    void tick(Input in={},Input ally={}) {
        sim.step({in,ally});
        log.insert(log.end(),s.events.begin(),s.events.begin()+s.eventCount);
    }
    void run(int ticks,Vec2 movement={}) {
        Input in;
        in.move=movement;
        while(ticks-->0)tick(in);
    }
    void windup(Enemy& e) {
        // The recycled gate actor has private readiness. Start the real tell
        // at a reproducible distance once that timer has expired.
        e.action=EnemyAction::Chase;
        const auto start=e.pos;
        for(int n=0;n<90 && e.action!=EnemyAction::Windup;++n) {
            e.pos=start;
            tick();
        }
        CHECK(e.action==EnemyAction::Windup && e.phase==0 && s.hazardCount);
    }
    int cue(Reaction reaction,std::uint32_t target=0) const {
        int n=0;
        for(const auto& e:log)
            if(e.kind==EventKind::Trigger && e.value==float(reaction) &&
               (!target || e.id==target))++n;
        return n;
    }
    void shoot(const Enemy& e) {
        Input in;
        in.attack=true;in.element=0;
        in.aim=yaw(e.pos-p.pos);
        tick(in);
        CHECK(p.action==Action::Attack);
        in.attack=false;
        for(int t=0;t<60 && p.action==Action::Attack;++t) {
            in.aim=yaw(e.pos-p.pos);
            tick(in);
        }
        CHECK(p.action==Action::Idle);
    }
};

void shield(bool alt) {
    // A genuine opener and a queued change can win early or late in a bash.
    for(int delay:{0,13}) {
        Scene r(Diver::Vesper,alt);
        auto& w=r.add(Warden,{3,0},102);
        r.windup(w);
        r.run(delay);
        Input in;
        in.attack=true;in.element=0;
        r.tick(in);
        in.element=1;
        for(int t=0;t<45 && !r.cue(Unhook);++t)r.tick(in);
        CHECK(r.cue(Unhook,w.id)==1 && r.cue(Block,w.id)==1);
        CHECK(w.action==EnemyAction::Recover && close(w.duration,.82f));
        CHECK(!r.s.hazardCount && r.p.trait==0);
        CHECK(close(w.hp,102-(29+34)*.32f*(alt?.8f:1.f)));
        r.run(24);
        CHECK(r.p.hp==r.p.maxHp && r.cue(Unhook)==1);
    }
    for(int failure=0;failure<3;++failure) {
        Scene r(Diver::Vesper,alt);
        auto& w=r.add(Warden,{3,0});
        r.windup(w);
        Input in;
        in.attack=true;
        // Same circuit, missed opener, then a different shield at the same index.
        if(failure==1)in.aim=pi;
        for(int n=0;n<24;++n)r.tick(in);
        if(failure==2)++w.id;
        in.aim=0;
        if(failure!=0)in.element=1;
        for(int n=0;n<19;++n)r.tick(in);
        CHECK(!r.cue(Unhook) && w.action==EnemyAction::Windup);
        r.run(13);
        CHECK(r.p.hp<r.p.maxHp && !r.cue(Unhook));
    }
}

void press(bool alt) {
    enum Case { Counter, Empty, AimAway, Lethal, StepOut, LethalOutside };
    for(auto attempt:{Counter,Empty,AimAway,Lethal,StepOut,LethalOutside}) {
        Scene r(Diver::Rook,alt);
        r.sim.setRoster(3);
        auto& ally=r.s.players[1];
        ally.pos=r.p.pos+Vec2{0,-1};ally.invuln=0;
        const bool lethal=attempt==Lethal || attempt==LethalOutside;
        auto& b=r.add(Brute,{2.7f,0},lethal?100.f:132.f);
        r.windup(b);
        r.p.charge=attempt==Empty?0:1;
        // This step takes Rook outside, leaving the die and ally inside.
        if(attempt==StepOut || attempt==LethalOutside)r.p.pos.x-=2.2f;
        Input in;
        in.cast=true;
        if(attempt==AimAway)in.aim=pi;
        r.tick(in);
        r.run(21);
        CHECK(!r.p.charge && r.p.energy<65 && r.p.castCd>4);
        const bool counter=attempt==Counter || attempt==Lethal;
        CHECK(r.cue(Brace,b.id)==int(counter));
        CHECK((b.hp==0)==lethal);
        if(attempt==Counter) {
            CHECK(!r.s.hazardCount && close(b.hp,11));
            CHECK(b.action==EnemyAction::Recover && close(b.duration,.72f));
        }
        r.run(37);
        CHECK((ally.hp==ally.maxHp)==(counter || lethal));
        CHECK(r.cue(Brace)==int(counter) && r.s.kills==int(lethal));
        CHECK(!r.p.shield && !r.cue(Bastion));
    }
    // Two simultaneous charged hits can claim a lethal mark only once.
    {
        Scene r(Diver::Rook,alt);
        r.sim.setRoster(3,0,Party{Diver::Rook,Diver::Rook},alt?2:0);
        auto& ally=r.s.players[1];
        ally.pos=r.p.pos;ally.invuln=0;
        r.p.charge=ally.charge=1;
        auto& b=r.add(Brute,{2.7f,0},100.f);
        const auto owner=b.id;
        r.windup(b);
        Input in;
        in.cast=true;
        r.tick(in,in);
        r.run(57);
        CHECK(!r.p.charge && !ally.charge && r.s.kills==1);
        CHECK(r.cue(Brace,owner)==1 && r.cue(Brace)==1 && !r.s.hazardCount);
    }
    // A delayed pin belongs to the same Elite, but is a separate threat.
    Scene marked(Diver::Rook,alt,Difficulty::Cataclysm);
    auto& elite=marked.add(Elite,{2,0});
    elite.affix=Affix::Static;
    marked.windup(elite);
    CHECK(elite.pattern==1 && marked.s.hazardCount==2);
    const auto pin=marked.s.hazards[0].id;
    marked.p.charge=1;
    Input cast;
    cast.cast=true;
    marked.tick(cast);
    marked.run(56);
    CHECK(marked.cue(Brace,elite.id)==1 && marked.p.hp==marked.p.maxHp);
    CHECK(marked.s.hazardCount==1 && marked.s.hazards[0].id==pin);
    marked.run(39);
    CHECK(marked.p.hp<marked.p.maxHp && marked.cue(Static)==1);
}

void sidestep(bool alt) {
    for(float direction:{-1.f,1.f}) {
        Scene r(Diver::Sable,alt);
        auto& mark=r.add(Elite,{3,0});
        auto& flank=r.add(Elite,{0,5*direction});
        for(int n=0;n<3;++n)r.shoot(mark);
        CHECK(r.p.focus==mark.id && r.p.trait==75);
        r.run(18,{0,direction});
        const float remaining=r.p.tempo;
        r.shoot(flank);
        CHECK(r.cue(Sidestep,mark.id)==1 && !r.cue(LockOn));
        CHECK(r.p.focus==mark.id && r.p.trait==75 && r.p.tempo<remaining);
        const float base=alt?45.f:28.f;
        CHECK(close(flank.maxHp-flank.hp,base));
        const float before=mark.hp;
        r.shoot(mark);
        CHECK(r.cue(LockOn,mark.id)==1 && close(before-mark.hp,104.f+base));
        CHECK(r.p.focus==0 && r.p.trait==0);
    }
    Scene twice(Diver::Sable,alt);
    auto& a=twice.add(Elite,{3,0});
    auto& b=twice.add(Elite,{0,5});
    twice.shoot(a);twice.shoot(a);
    twice.run(17,{0,1});
    twice.shoot(b);
    CHECK(twice.p.focus==a.id && twice.p.trait==50);
    twice.shoot(b);
    CHECK(twice.cue(Sidestep)==1 && twice.p.focus==b.id && twice.p.trait==25);

    for(int failure=0;failure<7;++failure) {
        Scene r(Diver::Sable,alt);
        auto& mark=r.add(Elite,{3,0});
        auto& flank=r.add(Elite,{0,5});
        r.shoot(mark);
        if(failure!=0)r.shoot(mark);
        switch(failure) {
        case 0:r.run(18,{0,1});break; // only one hit
        case 1:r.run(18,{1,0});break; // forward
        case 2:r.run(9,{0,1});break;  // too short
        case 3:{
            Input step;
            step.dash=true;step.move={0,1};
            r.tick(step);r.run(18);
            flank.pos=r.p.pos+Vec2{0,3};
            break;
        }
        case 4:
            r.run(18,{0,1});
            r.map.tiles[31*MapSize+31]=Tile::Block;
            CHECK(!r.map.clearSegment(r.p.pos,mark.pos));
            break;
        case 5:r.run(18,{0,1});r.run(135);break; // expired
        case 6:
            r.run(18,{0,1});
            mark.hp=0;mark.action=EnemyAction::Dead;
            --r.s.remaining;
            break;
        }
        r.shoot(flank);
        CHECK(!r.cue(Sidestep) && !r.cue(LockOn));
        CHECK(r.p.focus==flank.id && r.p.trait==25);
    }
}

void ownership() {
    // A fading body disappears between the two cuts. The shield is still
    // the same shield, even after it slides into the first enemy slot.
    {
        Scene r(Diver::Vesper);
        auto& dead=r.add(Elite,{-7,0});
        auto& guard=r.add(Warden,{3,0});
        const auto owner=guard.id;
        r.windup(guard);
        Input in;
        in.attack=true;
        for(int n=0;n<18;++n)r.tick(in);
        CHECK(r.cue(Block,owner)==1);
        dead.action=EnemyAction::Dead;dead.duration=TickDt;dead.hp=0;
        --r.s.remaining;
        in.element=1;
        for(int n=0;n<21;++n)r.tick(in);
        CHECK(r.s.enemyCount==1 && r.s.enemies[0].id==owner);
        CHECK(r.cue(Unhook,owner)==1 && !r.s.hazardCount);
    }
    // Two equally imminent smashes. One press always resolves the first
    // mark, a second Rook can stop the other, and neither can spend it twice.
    for(int casters:{1,2}) {
        Scene r(Diver::Rook);
        r.sim.setRoster(3,0,Party{Diver::Rook,Diver::Rook});
        auto& ally=r.s.players[1];
        ally.pos=r.p.pos;
        auto& a=r.add(Brute,{2.7f,-.75f});
        auto& b=r.add(Brute,{2.7f,.75f});
        r.run(75);
        a.action=b.action=EnemyAction::Chase;
        r.tick();
        CHECK(r.s.hazardCount==2 && r.s.hazards[0].id<r.s.hazards[1].id);
        r.p.charge=ally.charge=1;
        Input in;
        in.cast=true;
        r.tick(in,casters==1?Input{}:in);
        r.run(22);
        CHECK(r.cue(Brace)==casters && r.cue(Brace,a.id)==1);
        CHECK(r.cue(Brace,b.id)==casters-1 && r.s.hazardCount==2-casters);
        r.run(35);
        CHECK((r.p.hp==r.p.maxHp)==(casters==2));
        CHECK((ally.hp==ally.maxHp)==(casters==2));
    }
    // A reconnect restores the public pip count, never a banked sidestep.
    {
        Scene r(Diver::Sable);
        r.sim.setRemoteRoster(1,0,Party{Diver::Sable});
        r.p.invuln=0;
        auto& a=r.add(Elite,{3,0});
        auto& b=r.add(Elite,{0,5});
        r.shoot(a);r.shoot(a);r.run(19,{0,1});
        r.sim.setRemoteRoster(0);
        r.sim.setRemoteRoster(1,1);
        CHECK(r.p.diver==Diver::Sable && r.p.focus==a.id && r.p.trait==50);
        r.shoot(b);
        CHECK(!r.cue(Sidestep) && r.p.trait==25 && r.p.focus==b.id);
    }
}

// Optional observation pass for capture selection and tuning. The pilot
// follows its own combat policy. No target proc rate gates an ordinary build.
void sample() {
    constexpr unsigned seeds[]{24017,24018,24019,24020,24021,24022,24023,24024,
                               24025,24026,24027,24028,24053,24054,24055,24056};
    for(auto tier:{Difficulty::Standard,Difficulty::Onslaught})
        for(auto hero:{Diver::Vesper,Diver::Rook,Diver::Sable})for(bool alt:{false,true}) {
            const auto move=hero==Diver::Vesper?Unhook:hero==Diver::Rook?Brace:Sidestep;
            int wins=0,seen=0,total=0,peak=0;
            unsigned firstSeed=0,firstTick=0;
            for(unsigned seed:seeds) {
                const auto map=generateMap(seed);
                Sim sim(map,hero,alt,1,0,0,tier);
                const auto& state=sim.state;
                int count=0;
                while(state.phase!=RunPhase::Defeat && state.phase!=RunPhase::Victory) {
                    CHECK(state.tick<36000);
                    sim.step({autopilot(state,map,0)});
                    for(int i=0;i<state.eventCount;++i) {
                        const auto& cue=state.events[i];
                        if(cue.kind!=EventKind::Trigger || cue.value!=float(move))continue;
                        ++count;
                        if(!firstSeed) { firstSeed=seed; firstTick=state.tick; }
                    }
                }
                wins+=state.phase==RunPhase::Victory;
                seen+=count>0;
                total+=count;
                peak=std::max(peak,count);
            }
            std::printf("%s %s alt=%d wins=%d seen=%d total=%d peak=%d first=%u/t%u\n",
                tier==Difficulty::Standard?"Standard":"Onslaught",diverName(hero),int(alt),
                wins,seen,total,peak,firstSeed,firstTick);
        }
}
} // namespace

int main(int argc,char** argv) {
    if(argc==2 && std::string_view(argv[1])=="--sample") { sample();return 0; }
    for(bool alternate:{false,true}) {
        shield(alternate);
        press(alternate);
        sidestep(alternate);
    }
    ownership();
    std::puts("Mastery: switched shield returns, charged smash counters and moving Lock-On passed on both kits.");
}
