// Contacts here go through the real input, kill and award paths. Only the
// location/health of test targets and the party's starting gear are fixtures.
#include "game.hpp"
#include "run_clock.hpp"
#include "modifiers.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <set>
#include <string_view>

namespace {
using namespace ml;
using I=ItemId;
Map pad(){
    Map m{};
    m.seed=24017;
    m.tiles.fill(Tile::Asphalt);
    m.spawn={51,51};
    for(auto& r:m.rooms)r={m.spawn,17};
    return m;
}
struct Trial {
    Map map=pad();
    Sim sim;
    State& s=sim.state;
    Player& p=s.players[0];
    explicit Trial(Diver d=Diver::Sable,Difficulty tier=Difficulty::Standard):
        sim(map,d,false,1,map.seed,0,tier) {
        clear();
        p.invuln=0;
    }
    void clear(){
        s.reinforcements=s.enemyCount=s.hazardCount=s.pickupCount=s.remaining=0;
        s.wave=s.waveTotal=1;
    }
    void grant(I item,int count=1){
        p.items.copies[unsigned(item)]=std::uint16_t(count);
        p.items.last=item;
    }
    Enemy& add(Vec2 rel,float hp=5000,EnemyKind kind=EnemyKind::Elite){
        auto& e=s.enemies[s.enemyCount++];
        ++s.remaining;e={};e.id=std::uint32_t(90+s.enemyCount);
        e.kind=kind;e.radius=.57f;e.duration=300;e.pos=p.pos+rel;
        e.hp=e.maxHp=hp;
        return e;
    }
    void idle(int ticks=1){while(ticks-->0)sim.step({});}
    void shoot(int school=2){
        auto& e=s.enemies[0];
        e.corrupted=0;
        Input cmd{};cmd.aim=yaw(e.pos-p.pos);cmd.element=std::int8_t(school);cmd.attack=true;
        sim.step({cmd});
        assert(p.action==Action::Attack);
        cmd.attack=false;
        for(int i=0;i<64 && p.action==Action::Attack;++i)sim.step({cmd});
        assert(p.action!=Action::Attack);
    }
    void telegraph(){
        auto& e=add({1.45f,0},1400);
        e.action=EnemyAction::Chase;
        for(int n=0;n<180 && !s.hazardCount;++n)idle();
        assert(s.hazardCount);
    }
    void hurt(){
        const float hp=p.hp;
        for(int n=0;n<180 && p.hp==hp;++n)idle();
        assert(p.hp!=hp);
    }
};
void preferences(){
    for(auto group:{LootFocus::Any,LootFocus::Hunt,LootFocus::Tempo,LootFocus::Brawl}) {
        int favored=0;
        std::set<int> pool;
        for(unsigned n=1;n<=12000;++n){
            const bool boss=(n&1)!=0;
            const auto base=rollItem(n,boss),item=focusedItem(n,boss,group);
            assert(validItem(item) && itemSpec(item).rarity==itemSpec(base).rarity);
            if(group==LootFocus::Any)assert(item==base);
            if(itemFocus(item)==group)++favored;
            pool.insert(int(item));
        }
        assert(pool.size()==itemCount);
        if(group!=LootFocus::Any)assert(favored>8600 && favored<10000);
    }
    Trial crew;
    crew.sim.setRoster(3);
    std::array<Input,MaxPlayers> in{};
    in[0].lootFocus=int(LootFocus::Hunt);
    in[1].lootFocus=int(LootFocus::Tempo);
    crew.sim.step(in);
    in[0].lootFocus=-2;in[1].lootFocus=100;
    crew.sim.step(in);
    assert(crew.p.items.focus==LootFocus::Hunt && crew.s.players[1].items.focus==LootFocus::Tempo);
    assert(!itemTotal(crew.p) && !itemTotal(crew.s.players[1]));
}
void catalog(){
    std::set<std::string_view> names;
    std::array<int,3> tier{};
    std::array<int,itemCount> seen{},boss{};
    for(int i=0;i<itemCount;++i) {
        const auto id=I(i);
        const auto& spec=itemSpec(id);
        ++tier[unsigned(spec.rarity)];
        assert(names.insert(spec.name).second && std::strlen(spec.hint)>10);
        Player p{};
        assert(itemPower(p,id)==0);
        float previous=0,last=2;
        for(int count=1;count<=500;++count){
            p.items.copies[i]=std::uint16_t(count);
            float now=itemPower(p,id);
            assert(now>previous && now-previous<=last+.00001f && now<11.f);
            last=now-previous;previous=now;
        }
        p.items.copies[i]=65535;
        assert(itemPower(p,id)<11 && itemPower(p,id)>previous);
        assert(itemTotal(p)==65535);
    }
    assert(tier[0]==12 && tier[1]==8 && tier[2]==4);
    for(unsigned n=0;n<100000;++n){
        ++seen[unsigned(rollItem(n,false))];
        ++boss[unsigned(rollItem(n,true))];
    }
    for(int n=0;n<itemCount;++n)assert(seen[n]>500 && boss[n]>2000);
}
void damage(){
    auto hit=[](I id,float distance,int count=1){
        Trial t;auto& e=t.add({distance,0});
        if(validItem(id))t.grant(id,count);
        t.p.hp=31;
        t.shoot();
        return e.maxHp-e.hp;
    };
    const float full=hit(I::Count,3),far=hit(I::Count,6);
    auto ratio=[&](I id,float percent){
        assert(std::abs(hit(id,3)/full-percent)<.002f);
    };
    ratio(I::Foil,1.09f);ratio(I::Warrant,1.14f);ratio(I::Spikes,1.18f);
    ratio(I::Lens,1.f);ratio(I::Primer,1.32f);ratio(I::Marrow,1.40f);
    assert(std::abs(hit(I::Lens,6)/far-1.18f)<.002f && hit(I::Spikes,6)==far);
    assert(hit(I::Warrant,3,4)>1.45f*full && hit(I::Warrant,3,4)<1.56f*full);
    Trial a;a.grant(I::Fork);a.grant(I::Reverb);a.grant(I::Spectrum);
    a.add({4,0});auto& secondary=a.add({4,2.5f});
    a.shoot();assert(secondary.hp<secondary.maxHp);
    const float before=secondary.hp;
    a.shoot(1);
    assert(before-secondary.hp>48);
    Trial b,reference;
    b.grant(I::Reverb);
    b.add({4,0});reference.add({4,0});
    for(int i=0;i<5;++i){b.shoot();reference.shoot();}
    assert(reference.s.enemies[0].hp-b.s.enemies[0].hp>30);
}
void devices(){
    Trial a;
    a.add({3,0});a.grant(I::Mantle,2);a.grant(I::Afterimage);
    a.sim.step({Input{.dash=true}});
    assert(a.p.shield>7 && a.s.enemies[0].hp<4990);
    Trial b;
    b.grant(I::Rewind);b.grant(I::Bell);b.p.dashCd=3;
    auto& pulled=b.add({4,3},900,EnemyKind::Hound);
    const auto start=pulled.pos;
    b.sim.step({Input{.cast=true}});b.idle(28);
    assert(dist(start,pulled.pos)>1 && b.p.dashCd<2.f);
    for(int i=0;i<diverCount;++i) {
        Trial c{Diver(i)};
        c.add({5,0});c.p.ultimate=100;c.grant(I::Silence);
        c.sim.step({Input{.ultimate=true}});c.idle(42);
        assert(c.p.shield>=17.9f);
    }
    Trial d;d.grant(I::Kestrel);d.grant(I::Saw);
    const auto& close=d.add({2,0});
    const auto& side=d.add({1,2});
    const auto& far=d.add({7,0});
    d.idle();
    assert(close.hp<4940 && side.hp<4990 && far.hp==5000);
    Trial e,ref;
    for(Trial* t:{&e,&ref}){
        t->p.castCd=4;t->p.energy=0;t->p.kills=11;
        t->add({4,0},1,EnemyKind::Hound);t->add({4,2.5f});
    }
    e.grant(I::Flywheel);e.grant(I::Mine);e.grant(I::Cell);e.grant(I::Fuse);
    e.shoot();ref.shoot();
    assert(e.p.kills==12 && e.p.castCd<ref.p.castCd-.17f && e.p.energy>ref.p.energy+5.9f);
    assert(e.p.ultimate>ref.p.ultimate+2.9f && e.s.enemies[1].hp<4990);
}
void defenses(){
    Trial a(Diver::Vesper),b(Diver::Vesper);
    a.grant(I::Kevlar,500);a.grant(I::Counter);
    a.telegraph();b.telegraph();
    a.hurt();b.hurt();
    assert(std::abs((a.p.maxHp-a.p.hp)/(b.p.maxHp-b.p.hp)-.54f)<.01f);
    assert(a.s.enemies[0].hp<b.s.enemies[0].hp);
    Trial c(Diver::Vesper);
    c.grant(I::Capacitor);
    c.telegraph();
    while(c.s.hazards[0].phase<.935f)c.idle();
    c.sim.step({Input{.dash=true}});
    c.idle(22);
    assert(c.p.hp==c.p.maxHp && c.p.ultimate>=12);
    Trial d(Diver::Vesper);
    d.grant(I::Husk,2);d.p.hp=1;
    d.telegraph();d.hurt();
    assert(d.p.items.spent && d.p.invuln>1 && std::abs(d.p.hp-30)<.01f);
    d.p.invuln=0;d.p.hp=1;
    for(int i=0;i<300 && d.p.hp>0;++i)d.idle();
    assert(d.p.hp==0 && d.s.phase==RunPhase::Defeat);
}
void payout(){
    constexpr int first[]{1,1,2,2,3,4,5};
    for(int tier=0;tier<difficultyCount;++tier)for(unsigned t:{0u,36000u,72000u}) {
        const auto difficulty=Difficulty(tier);
        const int promised=first[tier]+int(t/36000u);
        assert(bossLoot(difficulty,t)==promised);
        Trial a(Diver::Sable,difficulty);
        auto& s=a.s;
        a.sim.setRoster(15,0,Party{Diver::Sable,Diver::Mote,Diver::Vesper,Diver::Rook});
        s.runTicks=t;s.room=RoomCount-1;
        s.players[1].hp=0;s.players[1].action=Action::Down;
        a.sim.setRoster(3,0,{},0,4); // one paid drop, one voluntary exit
        a.add({4,0},1,EnemyKind::Boss);
        a.shoot();
        assert(s.kills==1 && itemTotal(a.p)==promised && itemTotal(s.players[1])==promised);
        a.sim.setRoster(15,12);
        assert(itemTotal(s.players[2])==promised && itemTotal(s.players[3])==0);
        const auto awarded=s.players[2].items.copies;
        a.sim.setRoster(3,0,{},0,12);
        a.idle(64);
        assert(s.phase==RunPhase::Victory);
        auto& leader=s.players[0];
        leader.items.spent=true;
        if(!itemStacks(leader,I::Husk))++leader.items.copies[unsigned(I::Husk)];
        const auto own=leader.items.copies;
        s.arsenal=244; // the record holder left the run
        const unsigned elapsed=s.runTicks;
        assert(a.sim.nextDistrict(a.map));
        assert(s.runTicks==elapsed && !leader.items.spent && leader.items.copies==own);
        assert(s.arsenal==itemTotal(leader));
        a.sim.setRoster(7,4);
        assert(s.players[2].items.copies==awarded);
    }
}
void randomDrops(){
    // Only one fragile hound at a time. Comparing two copies of the same
    // encounter ensures neither combat timing nor game RNG rolls drive loot.
    int drops=0,longest=0;
    for(unsigned seed=1;seed<=24;++seed){
        Trial a,b;
        for(auto* t:{&a,&b}) {
            t->s.runSeed=seed;
            t->s.seed=seed;
            t->sim.setRoster(3);
        }
        int last=0,dry=0;
        for(int i=0;i<160;++i){
            for(auto* t:{&a,&b}) {
                t->clear();
                t->s.phase=RunPhase::Combat;
                t->p.items={}; // no automatic attacks influence the next kill
                auto& h=t->add({4,0},1,EnemyKind::Hound);
                h.id=900u+unsigned(i);
                t->shoot();
            }
            const int count=itemTotal(a.s.players[1]);
            assert(a.s.players[1].items.copies==b.s.players[1].items.copies);
            assert(count==last+itemTotal(a.p));
            if(count>last){++drops;dry=0;}else longest=std::max(longest,++dry);
            last=count;
        }
    }
    assert(drops>=32 && drops<=96 && longest<144);
    std::printf("%d team drops across 3840 ordinary kills, maximum dry spell %d.\n",drops,longest);
}
}
int main(){
    preferences();catalog();damage();devices();defenses();payout();randomDrops();
    std::puts("All 24 salvage effects, roll bounds, boss payouts and reconnect carry passed.");
}
