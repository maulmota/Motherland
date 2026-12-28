// Exercise loadout and affliction rules through public, fixed-rate inputs.
// The empty range isolates hit reactions. All attacks use normal traces.
#include "game.hpp"
#include "modifiers.hpp"
#include "expedition.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace ml;
namespace {
constexpr unsigned bit(Boon b){return 1u<<unsigned(b);}
bool near(float a,float b){return std::abs(a-b)<.015f;}
Map floorPlan(){
    Map m;
    m.tiles.fill(Tile::Asphalt);
    m.spawn={30.f,30.f};
    m.seed=24017;
    for(int n=0;n<RoomCount;++n)m.rooms[n]={m.spawn+Vec2{14.f*n,0},11.f};
    return m;
}
struct Scene {
    Map map=floorPlan();
    Sim sim;
    State& s=sim.state;
    Player& p=s.players[0];
    std::vector<Event> log;
    Scene(Diver d=Diver::Vesper,bool alt=false,Difficulty difficulty=Difficulty::Standard)
        :sim(map,d,alt,1,0,0,difficulty){
        s.enemyCount=s.remaining=s.reinforcements=s.hazardCount=s.pickupCount=0;
        p.invuln=0;
    }
    void equip(Boon b,int rank){
        assert(rank>=1 && rank<=boonCap(b));
        p.boons|=bit(b);
        p.bonusRanks[unsigned(b)]=std::uint8_t(rank-1);
    }
    Enemy& add(Vec2 offset,float hp=1200,EnemyKind k=EnemyKind::Elite){
        Enemy& e=s.enemies[s.enemyCount++];
        ++s.remaining;
        e={};
        e.pos=map.spawn+offset;
        e.id=std::uint32_t(1000+s.enemyCount);
        e.kind=k;
        e.hp=e.maxHp=hp;
        e.duration=200.f;
        e.radius=.6f;
        return e;
    }
    void step(Input in={}) {
        sim.step({in});
        log.insert(log.end(),s.events.begin(),s.events.begin()+s.eventCount);
    }
    void run(int n){while(n-->0)step();}
    void press(Action a,float aim=0){
        Input in{};in.aim=aim;
        in.attack=a==Action::Attack;in.dash=a==Action::Dash;in.cast=a==Action::Cast;
        step(in);
        assert(p.action==a);
        in.attack=in.dash=in.cast=false;
        for(int t=0;t<90 && p.action==a;++t)step(in);
        assert(p.action!=a);
    }
    int cue(Reaction v)const{
        return int(std::count_if(log.begin(),log.end(),[&](const Event& e){
            return e.kind==EventKind::Trigger && e.value==float(v);
        }));
    }
    void attacker(Affix affix,EnemyKind kind=EnemyKind::Elite){
        Enemy& e=add({1.45f,0},1400.f,kind);
        e.affix=affix;
        e.action=EnemyAction::Chase;
        for(int t=0;t<180 && !s.hazardCount;++t)step();
        assert(s.hazardCount);
    }
    void contact(){
        const float hp=p.hp,shield=p.shield;
        for(int t=0;t<175 && p.hp==hp && p.shield==shield;++t)step();
        assert(p.hp!=hp || p.shield!=shield);
    }
};

void identities(){
    for(bool alt:{false,true}) {
        Scene lone(Diver::Vesper,alt);
        lone.add({2,0});
        for(int n=0;n<3;++n){lone.p.pos=lone.map.spawn;lone.press(Action::Attack);}
        assert(lone.p.trait==0 && !lone.cue(Reaction::Cadence));
        Scene crowd(Diver::Vesper,alt);
        for(int n=0;n<5;++n)crowd.add({2,.1f*n});
        for(int n=0;n<3;++n){
            crowd.p.pos=crowd.map.spawn;
            for(int i=0;i<5;++i)crowd.s.enemies[i].pos=crowd.map.spawn+Vec2{2.f,.08f*i};
            crowd.press(Action::Attack);
            if(n==0)assert(crowd.p.trait==100);
        }
        assert(crowd.cue(Reaction::Cadence)==1 && !crowd.p.trait);

        Scene rook(Diver::Rook,alt);
        for(int i=0;i<5;++i)rook.add({2,0});
        rook.press(Action::Attack);
        assert(rook.p.shield==14 && rook.p.trait>0);
        rook.p.action=Action::Idle;
        rook.p.pos=rook.map.spawn;
        rook.attacker(Affix::Snare);
        rook.contact();
        assert(rook.cue(Reaction::Bastion)==1 && rook.p.shield==0 && rook.p.tempo>0);

        Scene sable(Diver::Sable,alt);
        auto& mark=sable.add({3,0});
        for(int n=0;n<4;++n){
            mark.pos=sable.map.spawn+Vec2{3,0};
            sable.press(Action::Attack);
            assert(sable.p.trait==float((n+1)%4)*25);
        }
        assert(sable.cue(Reaction::LockOn)==1 && sable.p.focus==0);
        mark.pos=sable.map.spawn+Vec2{3,0};
        sable.press(Action::Attack);
        auto id=sable.p.focus;
        mark.pos=sable.map.spawn+Vec2{0,7};
        sable.add({3,0});
        sable.press(Action::Attack);
        assert(sable.p.focus && sable.p.focus!=id && sable.p.trait==25);
        sable.run(135);assert(sable.p.trait==0 && sable.p.focus==0);
    }
}

void triggers(){
    Scene echo(Diver::Sable);
    echo.p.boons=bit(Boon::Echo);
    auto& target=echo.add({6,0});
    for(int n=0;n<3;++n){target.pos=echo.map.spawn+Vec2{6,0};echo.press(Action::Attack);}
    assert(echo.cue(Reaction::Echo)==1 && near(target.hp,1200-28-28-49*1.20f));
    Scene shield;
    shield.p.boons=bit(Boon::FluxShield)|bit(Boon::GravityWell);
    shield.p.risk=3;
    auto& far=shield.add({2,3.9f},1400,EnemyKind::Hound);
    auto& heavy=shield.add({2,-3.9f},1400,EnemyKind::Brute);
    shield.press(Action::Cast);
    assert(shield.p.shield==7 && shield.p.hp==92 && shield.cue(Reaction::GravityWell)==1);
    assert(far.pos.z<shield.map.spawn.z+3 && near(heavy.pos.z,shield.map.spawn.z-3.9f));
    shield.p.energy=100;shield.p.castCd=0;shield.p.hp=4;
    shield.press(Action::Cast);
    assert(shield.p.hp==1 && shield.p.shield==14);

    Scene purge;
    purge.sim.setRoster(3);
    auto& ally=purge.s.players[1];
    ally.pos=purge.map.spawn;ally.invuln=0;
    purge.p.risk=4;
    purge.p.boons=bit(Boon::Slipmine)|bit(Boon::Purge);
    purge.p.energy=0;purge.p.afflictions={1,1,1,1};
    auto& mined=purge.add({0,1.7f});
    purge.press(Action::Dash);
    assert(purge.cue(Reaction::Purge)==1 && purge.cue(Reaction::Slipmine)==1 && purge.cue(Reaction::Backfire)==1);
    assert(purge.p.energy>=20 && purge.p.energy<21);
    for(float t:purge.p.afflictions)assert(!t);
    purge.run(31);
    assert(mined.hp==1176 && ally.hp==ally.maxHp);
    purge.p.pos=purge.map.spawn;purge.run(22);
    assert(purge.p.hp==84 && ally.hp==ally.maxHp);

    Scene chain;
    chain.p.kills=4;chain.p.boons=bit(Boon::Detonator);
    chain.add({2,0},1);
    for(int i=0;i<5;++i)chain.add({4.95f,.08f*i},27);
    chain.add({7.9f,0},500);
    Input attack{};attack.attack=true;attack.element=2;
    chain.step(attack);chain.run(25);
    assert(chain.cue(Reaction::Detonator)==2 && chain.p.kills==10 && chain.s.kills==6);
    assert(chain.s.enemies[chain.s.enemyCount-1].hp==472);

    for(bool boss:{false,true}){
        Scene finish(Diver::Sable);
        finish.p.boons=bit(Boon::Execute);
        auto& victim=finish.add({5,0},1000,boss?EnemyKind::Boss:EnemyKind::Elite);
        victim.hp=80;
        finish.press(Action::Attack);
        assert(finish.cue(Reaction::Execute)==int(!boss) && (victim.hp>0)==boss);
    }
}
void rankedReactions(){
    constexpr float echo[]{.20f,.31f,.38f},shock[]{.22f,.33f,.40f};
    constexpr float shield[]{7,11,14},mine[]{24,39,49},blast[]{28,44,55};
    constexpr float spread[]{2.3f,3.2f,3.8f},leech[]{1.25f,1.45f,1.60f},circuit[]{1.10f,1.17f,1.22f};
    for(int i=0;i<3;++i){
        Scene finisher(Diver::Sable);
        finisher.equip(Boon::Echo,i+1);finisher.equip(Boon::Aftershock,i+1);
        finisher.p.combo=1;finisher.p.chain=.25f;finisher.p.procMask=4;
        auto& target=finisher.add({6,0});
        finisher.press(Action::Attack);
        assert(finisher.cue(Reaction::Echo)==1 && near(target.hp,1200-49*(1+echo[i]+shock[i])));

        Scene barrier;
        barrier.equip(Boon::FluxShield,i+1);barrier.equip(Boon::GravityWell,i+1);
        auto& inside=barrier.add({2,3.9f+i},1000,EnemyKind::Hound);
        auto& outside=barrier.add({2,-4.1f-i},1000,EnemyKind::Hound);
        barrier.press(Action::Cast);
        assert(barrier.p.shield==shield[i] && inside.pos.z<barrier.map.spawn.z+3);
        assert(near(outside.pos.z,barrier.map.spawn.z-4.1f-i));

        Scene trap;
        trap.equip(Boon::Slipmine,i+1);
        auto& byMine=trap.add({0,1.7f});
        trap.press(Action::Dash);trap.run(31);
        assert(near(byMine.hp,1200-mine[i]));

        Scene bomb(Diver::Sable);
        bomb.equip(Boon::Brushfire,i+1);bomb.equip(Boon::Detonator,i+1);
        bomb.p.kills=4;bomb.add({5,0},1);
        auto& byBlast=bomb.add({5,3.4f});
        bomb.step({.attack=true,.element=1});bomb.run(4);
        assert(near(byBlast.hp,1200-blast[i]) && (byBlast.burning>0)==(i>0));
        assert(std::any_of(bomb.log.begin(),bomb.log.end(),[&](const auto& e){
            return e.kind==EventKind::Blast && near(e.value,spread[i]);
        }));

        Scene blood(Diver::Sable);
        blood.equip(Boon::BloodRoot,i+1);blood.equip(Boon::OpenCircuit,i+1);
        blood.p.hp=30;
        auto& cursed=blood.add({6,0});cursed.corrupted=2;
        blood.step({.attack=true,.element=2});blood.run(4);
        assert(near(blood.p.hp,30+1.45f*leech[i]) && near(cursed.hp,1200-28*1.16f*circuit[i]));

        Scene arcs(Diver::Sable);
        arcs.equip(Boon::LightningRod,i+1);
        for(int j=0;j<7;++j)arcs.add({5,1.5f*j});
        arcs.press(Action::Attack);
        assert(std::count_if(arcs.log.begin(),arcs.log.end(),[](const auto& e){
            return e.kind==EventKind::Chain;
        })==3+i);
    }
    for(int rank:{1,2}){
        Scene harvest(Diver::Sable);
        harvest.equip(Boon::Reclaim,rank);harvest.equip(Boon::Execute,rank);
        harvest.p.hp=30;harvest.p.combo=1;harvest.p.chain=.25f;
        harvest.add({5,0},1000).hp=rank==1?105.f:135.f;
        harvest.add({7,0},1);harvest.add({-9,0});
        harvest.press(Action::Attack);
        assert(harvest.cue(Reaction::Execute)==1 && harvest.p.kills==2 && harvest.p.hp==30+rank);
        harvest.run(45);harvest.add({5,0},1);harvest.press(Action::Attack);
        assert(harvest.p.kills==3 && harvest.p.hp==30+2*rank);
    }
}

void stackingLimits(){
    for(float initial:{29.f,45.f}){
        Scene rook(Diver::Rook);
        rook.equip(Boon::FluxShield,3);rook.p.shield=initial;
        rook.add({2,0});rook.press(Action::Cast);
        assert(rook.p.shield==std::max(initial,32.f) && rook.p.trait==100);
        rook.press(Action::Attack);
        assert(rook.p.shield==std::max(initial,32.f));
    }
    // The rail leaves the target alive. Echo finishes it and must never
    // grant the cooldown reduction reserved for direct weapon kills.
    Scene bonus(Diver::Sable);
    bonus.p.boons=bit(Boon::Teeth)|bit(Boon::Adrenaline)|bit(Boon::Echo);
    bonus.p.procMask=4;bonus.p.dashCd=bonus.p.castCd=3;
    bonus.add({5,0},33);bonus.add({-8,0});
    bonus.press(Action::Attack);
    assert(bonus.p.kills==1 && bonus.cue(Reaction::Echo)==1);
    assert(near(bonus.p.dashCd,3-bonus.s.tick*TickDt) && bonus.p.dashCd==bonus.p.castCd);

    // The spent Lifeline bit survives a real ally revival and an Echo
    // counter wrap. Only starting the next district grants a new rescue.
    Scene ward;
    ward.sim.setRoster(3);
    auto& ally=ward.s.players[1];
    ally.pos=ward.map.spawn;ally.invuln=20;
    ward.p.boons=bit(Boon::Lifeline)|bit(Boon::Echo);ward.p.procMask=4;
    ward.p.hp=1;ward.attacker(Affix::Snare);ward.contact();
    assert(ward.p.procMask==5 && near(ward.p.hp,ward.p.maxHp*.25f));
    ward.press(Action::Attack);
    assert(ward.p.procMask==1);
    ward.p.hp=1;ward.p.invuln=0;ward.contact();
    assert(ward.p.action==Action::Down);
    for(int tick=0;tick<100 && ward.p.action==Action::Down;++tick)ward.step();
    assert(ward.p.hp>0 && ward.p.procMask==1);
    ward.p.hp=1;ward.p.invuln=0;ward.contact();
    assert(ward.p.action==Action::Down && ward.cue(Reaction::Lifeline)==1);
}

void pairs(){
    // Every pairing works from either side and never spends any extra bits.
    unsigned seen=0;
    for(const auto& pair:imprintPairs){
        unsigned mask=bit(pair.effect)|bit(pair.partner);
        assert(!(seen&mask) && linked(mask,pair.effect) && linked(mask,pair.partner));
        assert(!linked(bit(pair.effect),pair.effect) && !linked(bit(pair.partner),pair.partner));
        assert(pairFor(pair.effect)->other(pair.effect)==pair.partner && *pair.benefit);
        seen|=mask;
    }
    assert(seen==((1u<<boonCount)-1u) && !pairFor(Boon::Count));
    Scene early(Diver::Sable);
    early.add({4,0},30);early.add({-8,0});
    early.p.boons=bit(Boon::Teeth)|bit(Boon::Adrenaline);
    early.p.castCd=early.p.dashCd=3;
    early.press(Action::Attack);
    assert(early.p.kills==1 && near(early.p.castCd,3-.08f-early.s.tick*TickDt));
    assert(early.p.dashCd==early.p.castCd);
    Scene arc(Diver::Sable);
    arc.p.boons=bit(Boon::Longwave)|bit(Boon::LightningRod);
    auto& first=arc.add({5,0});
    arc.add({5,3});
    arc.press(Action::Attack);
    assert(near(first.hp,1200-28-28*.49f*.84f));
    Scene pulse;
    pulse.p.boons=bit(Boon::Aftershock)|bit(Boon::HighVoltage);
    auto& behind=pulse.add({-3,0});
    pulse.press(Action::Cast);
    assert(near(behind.hp,1200-85*.22f));
    Scene dash;
    dash.p.boons=bit(Boon::GhostBlade)|bit(Boon::Slipmine)|bit(Boon::Purge)|bit(Boon::BloodRoot);
    dash.p.afflictions[1]=2;dash.p.hp=40;
    dash.add({-6,0});
    dash.press(Action::Dash);
    assert(dash.s.hazardCount==2 && dash.cue(Reaction::Slipmine)==2 && dash.p.hp==45);
    assert(dist(dash.s.hazards[0].pos,dash.s.hazards[1].pos)>3.f);
    Scene armour;
    armour.p.boons=bit(Boon::HeatSink)|bit(Boon::FluxShield);
    armour.p.castCd=7;armour.p.shield=9;armour.attacker(Affix::None);
    armour.contact();
    assert(armour.p.shield==0 && near(armour.p.castCd,(7-armour.s.tick*TickDt)*.5f));
    Scene rescue;
    rescue.p.boons=bit(Boon::Carapace)|bit(Boon::Lifeline);
    rescue.p.hp=1;rescue.attacker(Affix::Snare);rescue.contact();
    assert(rescue.cue(Reaction::Lifeline)==1 && rescue.s.enemies[0].hp==1400-72);
    Scene gravity;
    gravity.p.boons=bit(Boon::OpenCircuit)|bit(Boon::GravityWell);
    auto& hound=gravity.add({2,4},1000,EnemyKind::Hound);
    gravity.press(Action::Cast);
    assert(hound.corrupted>0 && near(hound.hp,1000-69*1.16f*1.10f));
    Scene bomb;
    bomb.p.boons=bit(Boon::Brushfire)|bit(Boon::Detonator);
    bomb.p.kills=4;bomb.add({2,0},1);bomb.add({-7,0});
    bomb.press(Action::Attack);
    assert(bomb.s.hazardCount==1 && bomb.s.hazards[0].kind==HazardKind::Fire && !bomb.s.hazards[0].hostile);
    Scene echo(Diver::Sable);
    echo.p.boons=bit(Boon::Echo)|bit(Boon::Counterpulse);
    echo.add({8,0},500);
    echo.press(Action::Dash);echo.press(Action::Attack);
    assert(echo.cue(Reaction::Echo)==1);
    Scene finish(Diver::Sable);
    finish.p.boons=bit(Boon::Execute)|bit(Boon::Reclaim);
    finish.add({6,0},1000).hp=80;
    // A dense previous sector has filled the budget, including a cache.
    finish.s.pickupCount=MaxPickups;
    for(int i=0;i<MaxPickups;++i)finish.s.pickups[i]={unsigned(i+100),i?PickupKind::Heal:PickupKind::Cache,{10,10}};
    finish.press(Action::Attack);
    assert(finish.s.pickupCount==MaxPickups && finish.s.pickups[0].kind==PickupKind::Cache);
    assert(finish.s.pickups[1].kind==PickupKind::Energy);
}
void afflictions(){
    for(Affix a:{Affix::Snare,Affix::Siphon,Affix::Static,Affix::Rupture}){
        Scene t;
        t.attacker(a);t.contact();
        assert(afflicted(t.p,a) && t.cue(Reaction(int(Reaction::Snare)+int(a)-1))==1);
        Player p=t.p;p.energy=50;p.dashCd=p.castCd=2;
        assert(near(movementScale(p),a==Affix::Snare?.7f:1.f));
        for(int i=0;i<60;++i)advanceStatus(p);
        assert(near(p.energy,a==Affix::Siphon?44.f:54.f));
        assert(near(p.castCd,a==Affix::Static?1.5f:1.f) && p.castCd==p.dashCd);
        for(int i=0;i<180;++i)advanceStatus(p);
        assert(!afflicted(p,a));
        if(a==Affix::Rupture){
            const float old=t.p.hp;
            t.contact();
            for(auto it=t.log.rbegin();it!=t.log.rend();++it)if(it->kind==EventKind::Hurt){
                assert(near(old-t.p.hp,it->value) && it->value>24);break;
            }
        }
    }
    for(bool pair:{false,true})for(int rank:{1,2}){
        Scene feedback;
        feedback.p.boons=bit(Boon::Feedback)|(pair?bit(Boon::Slipstream):0);
        feedback.p.bonusRanks[unsigned(Boon::Feedback)]=std::uint8_t(rank-1);
        feedback.attacker(Affix::Rupture);
        while(feedback.s.hazards[0].phase<.935f)feedback.step();
        feedback.p.castCd=3;
        const auto start=feedback.s.tick;
        feedback.step({.dash=true});
        while(feedback.p.action==Action::Dash && !feedback.cue(Reaction::Feedback))feedback.step();
        assert(feedback.cue(Reaction::Feedback)==1 && !afflicted(feedback.p,Affix::Rupture));
        assert(feedback.p.hp==100 && feedback.p.ultimate==(rank==1?7.f:10.f));
        const auto ticks=feedback.s.tick-start;
        const float dash=diverDashCd(feedback.p.diver)*(pair?.88f:1.f);
        assert(near(feedback.p.castCd,(3.f-ticks*TickDt-1.2f)*.5f));
        assert(near(feedback.p.dashCd,(dash-(ticks-1)*TickDt-.42f)*(pair?.5f:1.f)));
    }
    Scene ward;
    ward.p.boons=bit(Boon::Lifeline);
    ward.p.hp=1;ward.attacker(Affix::Snare);
    ward.contact();assert(near(ward.p.hp,25) && ward.p.procMask==1 && !afflicted(ward.p,Affix::Snare));
    ward.p.hp=1;ward.contact();assert(ward.p.hp==0 && ward.cue(Reaction::Lifeline)==1);
    Scene hex;
    hex.attacker(Affix::None,EnemyKind::Hexer);
    hex.contact();assert(afflicted(hex.p,Affix::Static));
    Scene blackout;
    blackout.add({6,0});
    blackout.p.risk=5;blackout.p.energy=30;
    blackout.run(120);assert(blackout.p.energy==30);
    for(bool front:{false,true}) {
        Scene w(Diver::Sable);
        Enemy& shield=w.add({5,0},1000,EnemyKind::Warden);
        shield.yaw=front?3.14159265f:0.f;
        w.press(Action::Attack);
        assert(near(shield.hp,1000-28*(front?.32f:1.f)) && w.cue(Reaction::Block)==int(front));
    }
}
// Observe the same telegraph with a local hero, a LAN link, and a
// transcontinental link. Only a dash accepted by Sim can rescind damage.
void recovery(){
    auto populate=[](Scene& t,int ping,bool local=false){
        if(!local)t.sim.setRemoteRoster(1);
        t.sim.setLinkRtt(0,ping);
        t.p.invuln=0;
        t.p.boons=bit(Boon::Feedback);
        t.attacker(Affix::Rupture);
        for(int i=0;i<100 && t.p.hp==100 && !t.sim.dodgeStats().held;++i)t.step();
    };
    Scene local;populate(local,500,true);
    assert(local.p.hp<100 && local.sim.dodgeStats().held==0);
    Scene lan;populate(lan,35);
    assert(lan.p.hp==local.p.hp && lan.sim.dodgeStats().held==0);
    Scene delayed;populate(delayed,350);
    assert(delayed.p.hp==100 && delayed.sim.dodgeStats().held==1);
    delayed.run(8);
    delayed.press(Action::Dash);
    assert(delayed.p.hp==100 && delayed.sim.dodgeStats().saved==1 &&
           delayed.cue(Reaction::Feedback)==1 && !afflicted(delayed.p,Affix::Rupture));
    Scene road;
    road.s.phase=RunPhase::Travel;road.s.room=1;road.s.wave=0;
    road.p.level=2;
    populate(road,350);
    assert(road.s.phase==RunPhase::Travel && road.p.hp==100 && road.sim.dodgeStats().held==1);
    road.run(8);road.press(Action::Dash);
    assert(road.p.hp==100 && road.sim.dodgeStats().saved==1 && road.cue(Reaction::Feedback)==1);
    Scene expired;populate(expired,350);
    expired.run(9);
    assert(expired.p.hp==local.p.hp && afflicted(expired.p,Affix::Rupture));
    assert(near(expired.p.invuln,local.p.invuln-9*TickDt));
    expired.press(Action::Dash);
    assert(!expired.sim.dodgeStats().saved);
    Scene saturated;populate(saturated,60000);
    saturated.run(9);assert(saturated.p.hp==100);
    saturated.run(1);assert(saturated.p.hp==local.p.hp);
    Scene rejoin;populate(rejoin,350);
    rejoin.sim.setRemoteRoster(0);
    rejoin.sim.setRemoteRoster(1,1);
    assert(rejoin.p.hp==local.p.hp && !rejoin.sim.dodgeStats().saved);
    rejoin.sim.setRemoteRoster(0);rejoin.sim.setRemoteRoster(1);
    assert(rejoin.p.hp==100 && !afflicted(rejoin.p,Affix::Rupture));
}
void elitePatterns() {
    for(auto d:{Difficulty::Cataclysm,Difficulty::Insane})
    for(Affix a:{Affix::Snare,Affix::Siphon,Affix::Static,Affix::Rupture}) {
        Scene t(Diver::Rook,false,d);
        t.attacker(a);
        const auto count=[&](HazardKind kind){
            return int(std::count_if(t.s.hazards.begin(),t.s.hazards.begin()+t.s.hazardCount,
                [&](const auto& h){return h.kind==kind && h.hostile;}));
        };
        const int zones=a==Affix::Snare?3:a==Affix::Static?2:1;
        assert(count(HazardKind::Slam)==zones);
        t.contact();
        if(a==Affix::Siphon)assert(count(HazardKind::Pool)==1);
        if(a==Affix::Rupture)assert(count(HazardKind::Shockwave)==1);
        if(zones>1)assert(count(HazardKind::Slam)==zones-1);
        Scene story(Diver::Rook,false,Difficulty::Story);
        story.attacker(a);
        assert(story.s.hazardCount==1);story.contact();
        assert(story.s.hazardCount==0);
    }
}
void simultaneousUltimates() {
    Scene t(Diver::Sable,true);
    Party party{};party.fill(Diver::Sable);
    t.sim.setRoster(15,0,party,15);
    // Four full radial releases fit only if the first shooter's chain of
    // death explosions cannot starve the others of their launch cues.
    for(int i=0;i<MaxEnemies;++i)t.add({.3f,.02f*(i%3)},5,EnemyKind::Hound);
    std::array<Input,MaxPlayers> inputs{};
    for(int i=0;i<MaxPlayers;++i) {
        auto& p=t.s.players[i];
        p.pos=t.map.spawn;p.ultimate=100;p.boons=bit(Boon::Detonator);
        inputs[i].ultimate=true;
    }
    std::array<int,MaxPlayers> shots{},ults{};
    int deaths=0;
    for(int n=0;n<60;++n) {
        t.sim.step(inputs);inputs={};
        for(int i=0;i<t.s.eventCount;++i) {
            const auto& e=t.s.events[i];
            if(e.kind==EventKind::Ultimate)++ults[e.slot];
            if(e.kind==EventKind::Rail)++shots[e.slot];
            if(e.kind==EventKind::Kill)++deaths;
        }
    }
    assert(t.s.kills==MaxEnemies && deaths==MaxEnemies);
    for(int slot=0;slot<4;++slot)assert(ults[slot]==1 && shots[slot]==12);
}
void repeatBoundary() {
    for(Diver d:{Diver::Vesper,Diver::Rook,Diver::Sable})for(int age:{1,2,3}){
        Scene t(d);
        t.add({-7,0});
        t.p.boons=bit(Boon::Echo);
        Input held{};held.attack=true;
        t.step(held);
        for(int i=0;i<90 && t.p.combo==0;++i)t.step(held);
        assert(t.p.combo==1 && t.p.action==Action::Attack);
        t.run(age-1);
        Input dash{};dash.dash=true;t.step(dash);
        if(age<=2){
            assert(t.p.action==Action::Dash && t.p.combo==0 && t.p.procMask==2);
            while(t.p.action==Action::Dash)t.step();
            t.step(held);
            assert(t.p.combo==1 && t.p.procMask==4);
        }else assert(t.p.action==Action::Attack && t.p.combo==1 && t.p.procMask==4);

        Scene tap(d);tap.add({-7,0});tap.step(held);tap.step(dash);
        assert(tap.p.action==Action::Attack);
    }
}
void continuity(){
    for(Difficulty d:{Difficulty::Story,Difficulty::Standard,Difficulty::Onslaught,Difficulty::Cataclysm,Difficulty::Insane}){
        Scene t(Diver::Vesper,false,d);
        assert(t.s.difficulty==d);
        t.p.boons=bit(Boon::Lifeline)|bit(Boon::Echo);
        t.p.procMask=5;t.p.shield=19;t.p.afflictions[3]=2;
        t.p.renown=70;t.p.risk=5;
        t.s.phase=RunPhase::Victory;
        assert(t.sim.nextDistrict(t.map));
        assert(t.s.difficulty==d && t.p.procMask==0 && t.p.shield==0 && !t.p.afflictions[3]);
        assert(t.p.risk==-1 && t.p.renown==70 && t.p.boons==(bit(Boon::Lifeline)|bit(Boon::Echo)));
        assert(t.s.bossForm==districtBoss(24017,2));
    }
}
}
int main(){
    identities();triggers();rankedReactions();stackingLimits();pairs();afflictions();
    recovery();elitePatterns();simultaneousUltimates();repeatBoundary();continuity();
    std::puts("Hero identities, reactions, affliction timings, contracts, survival, crossings passed.");
}
