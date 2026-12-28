// Fixed-rate inputs through the public simulation. The flat range lets us
// compare the same contacts with inherited hardware, a raid prize or neither.
#include "game.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
using namespace ml;
using Inputs=std::array<Input,MaxPlayers>;
#define CHECK(test) do{if(!(test)){std::fprintf(stderr,"drive_tests.cpp(%d) %s\n",__LINE__,#test);std::exit(1);}}while(false)
bool near(float a,float b){return std::abs(a-b)<.003f;}
Map range() {
    Map m;
    m.seed=24017;
    m.tiles.fill(Tile::Asphalt);
    m.spawn={30.5f,30.5f};
    for(int n=0;n<RoomCount;++n)m.rooms[n]={m.spawn+Vec2{14.f*n,0},11.f};
    return m;
}
struct Arena {
    Map map=range();
    Sim sim;
    State& s=sim.state;
    Player& p=s.players[0];
    std::vector<Event> log;
    Arena(Drive drive,Diver diver=Diver::Vesper,bool alternate=false):sim(map,diver,alternate) {
        s.grid.legacy=drive;
        s.enemyCount=s.remaining=s.reinforcements=s.hazardCount=s.pickupCount=0;
        p.invuln=0;
    }
    void wall(int x){
        for(int z=24;z<37;++z)map.tiles[z*MapSize+x]=Tile::Block;
    }
    Enemy& add(Vec2 offset,float hp=1200.f,EnemyKind kind=EnemyKind::Elite) {
        auto& e=s.enemies[s.enemyCount++];
        ++s.remaining;
        e={};
        e.id=1000u+unsigned(s.enemyCount);
        e.kind=kind;
        e.pos=map.spawn+offset;
        e.hp=e.maxHp=hp;
        e.radius=kind==EnemyKind::Elite?1.08f:.6f;
        e.duration=200.f;
        return e;
    }
    void bolt(Vec2 offset,bool hostile=true) {
        const auto at=map.spawn+offset;
        auto& h=s.hazards[s.hazardCount++];
        h={2000u+unsigned(s.hazardCount),HazardKind::Bolt,Element::Fire,at,map.spawn,{},.1f,0,4.f,hostile};
    }
    void step(const Inputs& in={}) {
        sim.step(in);
        CHECK(s.eventCount<=MaxEvents && s.hazardCount<=MaxHazards && s.enemyCount<=MaxEnemies);
        log.insert(log.end(),s.events.begin(),s.events.begin()+s.eventCount);
    }
    void run(int n){while(n-->0)step();}
    void press(Action action,int slot=0,float aim=0,int element=-1) {
        Inputs in{};
        auto& cmd=in[slot];
        cmd.aim=aim;
        cmd.element=std::int8_t(element);
        cmd.attack=action==Action::Attack;
        cmd.cast=action==Action::Cast;
        cmd.dash=action==Action::Dash;
        step(in);
        const auto& player=s.players[slot];
        CHECK(player.action==action);
        cmd.attack=cmd.cast=cmd.dash=false;
        for(int t=0;t<90 && player.action==action;++t)step(in);
        CHECK(player.action!=action);
    }
    int count(Reaction kind,int slot=-1)const{
        return int(std::count_if(log.begin(),log.end(),[&](const auto& e){
            return e.kind==EventKind::Trigger && e.value==float(kind) && (slot<0 || slot==e.slot);
        }));
    }
    const Event& cue(Reaction kind)const{
        CHECK(count(kind)>0);
        return *std::find_if(log.begin(),log.end(),[&](const auto& e){
            return e.kind==EventKind::Trigger && e.value==float(kind);
        });
    }
};

void wire() {
    Arena patrol(Drive::Wire);
    patrol.s.phase=RunPhase::Travel;patrol.s.room=1;patrol.s.wave=0;
    auto& scout=patrol.add({1,0});
    patrol.press(Action::Dash);
    CHECK(scout.hp==1176 && patrol.count(Reaction::Wire)==1);

    Arena a(Drive::Wire);
    auto& first=a.add({1,0});
    auto& crossing=a.add({2,2});
    auto& late=a.add({3,2});
    a.press(Action::Dash);
    const auto wire=a.cue(Reaction::Wire);
    CHECK(a.count(Reaction::Wire)==1 && wire.from==a.map.spawn && dist(wire.to,a.p.pos)<.001f);
    CHECK(first.hp==1176 && crossing.hp==1200 && !a.p.ultimate);
    a.run(40);
    crossing.pos.z=a.map.spawn.z;
    a.run(32);
    late.pos.z=a.map.spawn.z;
    a.run(5);
    CHECK(first.hp==1176 && crossing.hp==1176 && late.hp==1200);
    Arena clipped(Drive::Wire);
    clipped.wall(32);
    auto& behind=clipped.add({3.5f,0});
    clipped.press(Action::Dash);
    CHECK(clipped.cue(Reaction::Wire).to.x<32 && behind.hp==1200);
    Arena swap(Drive::Wire);
    auto& target=swap.add({2,2});
    swap.press(Action::Dash);
    swap.sim.setRemoteRoster(1);
    target.pos.z=swap.map.spawn.z;
    swap.run(5);
    CHECK(target.hp==1200);
}

void mortar() {
    for(Diver diver:{Diver::Vesper,Diver::Rook,Diver::Sable})for(bool alt:{false,true}){
        Arena a(Drive::Mortar,diver,alt);
        const auto& enemy=a.add({2,0});
        a.p.boons=1u<<unsigned(Boon::Echo);
        a.press(Action::Cast);
        a.press(Action::Attack,0,3.1415926f);
        for(int n=0;n<3;++n){
            a.p.pos=a.map.spawn;
            a.press(Action::Attack);
            CHECK(a.count(Reaction::Mortar)==int(n==2));
        }
        CHECK(a.cue(Reaction::Mortar).id==enemy.id);
    }
    Arena dense(Drive::Mortar);
    for(int n=0;n<12;++n)dense.add({2,0});
    dense.press(Action::Attack,0,0,int(Element::Fire));
    CHECK(dense.count(Reaction::Mortar)==3);
    for(int i=0;i<12;++i)CHECK(dense.s.enemies[i].hp==1200-29-24);

    Arena site(Drive::None,Diver::Sable);
    for(unsigned seed=1;seed<1000;++seed)if(siteDrive(seed,0)==Drive::Mortar){site.s.seed=seed;break;}
    site.s.grid.taken=1;
    CHECK(hasDrive(site.s,Drive::Mortar));
    site.wall(36);
    auto& target=site.add({5,0});
    auto& protectedEnemy=site.add({7,0});
    for(int n=0;n<3;++n)site.press(Action::Attack);
    CHECK(site.count(Reaction::Mortar)==1 && target.hp==1200-28-28-49-24 && protectedEnemy.hp==1200);

    // A ticket restores the fighter, but neither a ticket nor a fresh
    // replacement can spend a practically complete Hailstorm volley.
    for(bool resume:{false,true}){
        Arena swap(Drive::Mortar,Diver::Sable);
        Party picks{Diver::Sable};
        swap.sim.setRemoteRoster(1,0,picks);
        swap.add({6,0});
        swap.press(Action::Attack);swap.press(Action::Attack);
        swap.sim.setRemoteRoster(0);
        swap.sim.setRemoteRoster(1,resume?1:0,picks);
        swap.press(Action::Attack);
        CHECK(!swap.count(Reaction::Mortar));
        swap.press(Action::Attack);swap.press(Action::Attack);
        CHECK(swap.count(Reaction::Mortar)==1);
    }
}

void graft() {
    Arena a(Drive::Graft,Diver::Sable);
    a.sim.setRoster(15);
    auto& ally=a.s.players[1];
    auto& down=a.s.players[2];
    a.p.hp=25;
    ally.hp=50;ally.risk=2;
    down.hp=0;down.action=Action::Down;down.pos={10,10};
    a.wall(27);
    const auto& first=a.add({-2,0});
    a.add({-2,2});
    a.add({-2,-3});
    const auto& fourth=a.add({-1,4});
    const auto& covered=a.add({-4,0});
    a.press(Action::Cast);
    CHECK(a.count(Reaction::Graft)==1 && a.cue(Reaction::Graft).id==first.id);
    CHECK(first.hp==1184 && fourth.hp==1200 && covered.hp==1200);
    CHECK(a.p.hp==31 && ally.hp==53 && down.hp==0 && a.s.players[3].hp==100);
    Arena overkill(Drive::Graft,Diver::Sable);
    overkill.p.hp=35;
    overkill.add({-3,0},1);
    overkill.add({-8,0});
    overkill.press(Action::Cast);
    CHECK(near(overkill.p.hp,35.25f) && overkill.p.kills==1);
    Arena empty(Drive::Graft,Diver::Sable);
    empty.p.hp=25;
    empty.add({-8,0});
    empty.press(Action::Cast);
    CHECK(empty.p.hp==25 && !empty.count(Reaction::Graft));
}

void lens() {
    // Let an actual Spitter release a hostile shot. Only the armed run
    // should intercept it before the normal collision and damage pass.
    for(bool armed:{false,true}) {
        Arena a(armed ? Drive::Lens : Drive::None,Diver::Sable);
        auto& gun=a.add({7,0},1200,EnemyKind::Spitter);
        gun.action=EnemyAction::Chase;
        for(int t=0;t<240 && (!a.s.hazardCount || dist(a.s.hazards[0].pos,a.p.pos)>3.5f);++t)a.step();
        CHECK(a.s.hazardCount==1 && a.s.hazards[0].kind==HazardKind::Bolt);
        a.press(Action::Attack);
        a.run(10);
        CHECK(a.count(Reaction::Lens)==int(armed) && !a.s.hazardCount);
        CHECK((a.p.hp==a.p.maxHp)==armed && gun.hp==1200-28-(armed?22:0));
    }
    Arena party(Drive::Lens,Diver::Sable);
    Party team{};team.fill(Diver::Sable);
    party.sim.setRoster(15,0,team);
    auto& victim=party.add({6,0});
    Inputs fire{};
    for(int i=0;i<MaxPlayers;++i){
        party.s.players[i].pos=party.map.spawn;
        party.bolt({1.f+.5f*i,0});
        fire[i].attack=true;
    }
    party.bolt({0,1},false);
    party.wall(29);
    party.bolt({-1.8f,0});
    party.step(fire);party.run(7);
    for(int i=0;i<MaxPlayers;++i)CHECK(party.count(Reaction::Lens,i)==1);
    CHECK(party.s.hazardCount==2 && victim.hp==1200-4*(28+22));
    CHECK(party.s.hazards[0].id==2005 && party.s.hazards[1].id==2006);

    // Only two seats occupied, one contested shot per volley. Empty
    // seats must never donate extra priority to seat zero.
    Arena duo(Drive::Lens,Diver::Sable);
    duo.sim.setRoster(3,0,team);
    duo.s.players[1].pos=duo.map.spawn;
    duo.add({6,0},4000);
    for(int n=0;n<4;++n) {
        duo.bolt({2,0});
        duo.step(fire);duo.run(30);
    }
    CHECK(duo.count(Reaction::Lens,0)==2 && duo.count(Reaction::Lens,1)==2);
}

void hunter() {
    Arena a(Drive::Hunter);
    a.sim.setRoster(3);
    a.s.players[1].pos=a.map.spawn+Vec2{9,0};
    for(int i=0;i<4;++i)a.add({2,0},1);
    a.add({11,0},1);
    const auto id=a.add({15,0}).id;
    a.press(Action::Attack,0,0,int(Element::Corruption));
    CHECK(a.p.kills==4 && !a.count(Reaction::Hunter));
    a.press(Action::Attack,1,0,int(Element::Corruption));
    CHECK(a.s.players[1].kills==1 && a.count(Reaction::Hunter,1)==1);
    CHECK(a.cue(Reaction::Hunter).id==id && a.s.enemies[a.s.enemyCount-1].hp==1146);
    Arena boss(Drive::Hunter);
    for(int i=0;i<10;++i)boss.add({2,0},1);
    boss.add({10,0},1200,EnemyKind::Boss);
    boss.press(Action::Attack,0,0,int(Element::Corruption));
    CHECK(boss.s.kills==10 && boss.count(Reaction::Hunter)==1);
    CHECK(near(boss.s.enemies[boss.s.enemyCount-1].hp,1200-54*.6f));
    Arena covered(Drive::Hunter);
    covered.wall(34);
    for(int i=0;i<5;++i)covered.add({2,0},1);
    covered.add({6,0});
    covered.press(Action::Attack,0,0,int(Element::Corruption));
    CHECK(covered.s.kills==5 && !covered.count(Reaction::Hunter));
}

void crowdedRelease() {
    // The first radial ultimate earns 21 bolts. Twenty live targets beyond
    // the rails can each receive one. Keep all releases and all kill cues
    // even when showing each bolt would require more than MaxEvents.
    Arena a(Drive::Hunter,Diver::Sable,true);
    Party team{};team.fill(Diver::Sable);
    a.sim.setRoster(15,0,team,15);
    for(int i=0;i<MaxEnemies;++i)a.add({i<108?.3f:10.8f,.02f*(i%3)},1,EnemyKind::Hound);
    Inputs in{};
    for(int slot=0;slot<MaxPlayers;++slot){
        auto& p=a.s.players[slot];
        p.pos=a.map.spawn;p.ultimate=100;
        in[slot].ultimate=true;
    }
    a.step(in);a.run(21);
    int kills=0;
    std::array<int,MaxPlayers> casts{},rails{};
    for(const auto& e:a.log){
        if(e.kind==EventKind::Kill)++kills;
        if(e.kind==EventKind::Ultimate)++casts[e.slot];
        if(e.kind==EventKind::Rail)++rails[e.slot];
    }
    CHECK(a.s.kills==MaxEnemies && kills==MaxEnemies && a.count(Reaction::Hunter)>0);
    for(int i=0;i<MaxPlayers;++i)CHECK(casts[i]==1 && rails[i]==12);
}

void vortex() {
    for(bool delayed:{false,true}){
        Arena a(Drive::Vortex);
        if(delayed){
            a.sim.setRemoteRoster(1);
            a.sim.setLinkRtt(0,350);
            a.p.invuln=0;
        }
        auto& striker=a.add({1.45f,0});
        striker.action=EnemyAction::Chase;
        auto& light=a.add({0,3.5f},1200,EnemyKind::Hound);
        auto& heavy=a.add({0,-3.5f},1200,EnemyKind::Brute);
        const auto planted=heavy.pos;
        for(int n=0;n<220 && !a.s.hazardCount;++n)a.step();
        CHECK(a.s.hazardCount);
        for(int n=0;n<90 && a.s.hazardCount && a.s.hazards[0].phase<.94f;++n)a.step();
        if(delayed){
            for(int n=0;n<12 && !a.sim.dodgeStats().held;++n)a.step();
            CHECK(a.sim.dodgeStats().held==1);
            a.run(4);
        }
        a.press(Action::Dash);
        const auto& cue=a.cue(Reaction::Vortex);
        CHECK(a.count(Reaction::Vortex)==1 && a.p.hp==a.p.maxHp);
        CHECK(light.hp==1162 && dist(light.pos,cue.to)<2.2f);
        CHECK(heavy.hp==1162 && heavy.pos==planted);
        if(delayed)CHECK(a.sim.dodgeStats().saved==1);
    }
    Arena empty(Drive::Vortex);
    empty.add({1,0});
    empty.press(Action::Dash);
    CHECK(!empty.count(Reaction::Vortex));
}
}
int main() {
    wire();mortar();graft();lens();hunter();crowdedRelease();vortex();
    std::puts("Six shared drives passed, including crew credit, cover, deflection and delayed dodge.");
}
