#include "targeting.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdio>

// Headless. Use the real raylib camera transforms, pose solver and combat
// releases. No device polling, graphics context, save data or render target.
namespace {
using namespace ml;
using namespace ml::targeting;
constexpr Vec2 origin{38.5f,42.5f};
Map range() {
    Map m;
    m.seed=24017;m.spawn=origin;
    m.tiles.fill(Tile::Asphalt);
    for(int i=0;i<RoomCount;++i)m.rooms[i]={origin+Vec2{14.f*i,0},11.f};
    return m;
}
void wall(Map& map,int x){
    for(int z=0;z<MapSize;++z)map.tiles[z*MapSize+x]=Tile::Block;
}
void target(State& s,Vec2 offset,float radius=.48f) {
    auto& e=s.enemies[s.enemyCount++];
    e={};e.id=100u+unsigned(s.enemyCount);e.pos=origin+offset;
    e.kind=EnemyKind::Elite;e.hp=e.maxHp=1000;e.duration=300;e.radius=radius;
    s.remaining=s.enemyCount;
}
State scene(Diver diver){
    State s;
    auto& p=s.players[0];
    p.pos=origin;p.diver=diver;p.active=true;p.reach=diverReach(diver);
    return s;
}
bool near(Vec2 a,Vec2 b) { return dist(a,b)<.001f; }

void supportDrone(){
    auto map=range();
    for(auto hero:{Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Mote}){
        auto s=scene(hero);
        s.players[0].action=Action::Down;s.players[0].hp=0;
        target(s,{8,.1f});target(s,{-3,0});
        assert(!visible(s,0));
        auto& ally=s.players[1];
        ally.active=true;ally.hp=100;s.bots=2;
        assert(visible(s,0));
        const auto g=guide(s,map,0,0,0,{});
        assert(g.count==1 && g.marked==1 && g.contacts[0]==0);
        assert(near(g.lanes[0].to,s.enemies[0].pos) && g.reach==droneRange);
        auto blocked=map;wall(blocked,41);
        const auto lane=guide(s,blocked,0,0,0,{});
        assert(lane.count==1 && lane.lanes[0].wall && !lane.marked);
        s.bots=1;
        assert(!visible(s,0));
        s.bots=0;
        ally.hp=0;
        assert(!visible(s,0));
        ally.hp=100;s.phase=RunPhase::Travel;
        assert(!visible(s,0));
    }
}

void projection(){
    const auto map=range();
    auto s=scene(Diver::Sable);
    // Off-centre look-ahead, boss lift, portrait, laptop, wide and Retina
    // logical sizes. Reverse-projecting the pad ring must preserve azimuth.
    for(auto [w,h]:std::array<std::array<int,2>,5>{{{960,540},{960,1080},{1512,982},{3440,1440},{3840,2160}}})
    for(float height:{4.35f,12.55f,18.3f})for(float turn:{.18f,.785398f,2.41f}){
        const View view{isometricCamera(origin+Vec2{.42f,-.29f},height,turn<1.f?1.07f:1.82f,turn),w,h};
        for(Vector2 mouse:{Vector2{.25f,.5f},Vector2{w-.6f,h-.4f},Vector2{w*.37f,h*.59f}}){
            const Vec2 point=view.pointer(mouse,origin);
            assert(Vector2Distance(mouse,view.floor(point))<.06f);
            const float aim=yaw(point-origin);
            const auto g=guide(s,map,0,aim,0,{});
            const auto c=cursor(view,g,origin,aim,false,mouse);
            assert(c.at.x==mouse.x&&c.at.y==mouse.y);
        }
        for(int i=0;i<48;++i){
            const float aim=i*(2.f*PI/48.f);
            const auto g=guide(s,map,0,aim,0,{});
            const auto c=cursor(view,g,origin,aim,true,{-300,-200});
            assert(c.at.x>=18*view.scale()&&c.at.x<=w-18*view.scale());
            assert(c.at.y>=18*view.scale()&&c.at.y<=h-18*view.scale());
            const Vec2 delta=view.pointer(c.at,origin)-origin;
            assert(near(normalized(delta),dir(aim))&&length(delta)<=g.reach+.001f);
        }
    }
}

void coverAndBodies(){
    auto map=range();
    auto s=scene(Diver::Vesper);
    const View view{isometricCamera(origin,12.55f),1440,900};
    const Vector2 far=view.floor(origin+Vec2{5,0});
    auto g=guide(s,map,0,0,0,{});
    const WeaponMask weapon(view,g);
    assert(!weapon.clear(view.project(g.tip)));
    assert(!weapon.clear(view.project((g.tip+g.base)*.5f)));
    assert(weapon.clear(view.project(g.tip)+Vector2{100.f,120.f}));
    assert(cursor(view,g,origin,0,false,far).out);
    assert(cursor(view,g,origin,0,false,view.floor(origin)).held);
    wall(map,40);
    for(auto d:{Diver::Vesper,Diver::Rook,Diver::Sable,Diver::Mote}){
        s=scene(d);target(s,{3,0});
        g=guide(s,map,0,0,0,{});
        assert(g.count==1&&g.lanes[0].wall&&!g.marked);
        assert(near(g.lanes[0].to,{40.f,origin.z}));
        assert(cursor(view,g,origin,0,false,far).blocked);
        assert(cursor(view,g,origin,0,true,{}).blocked);
        const auto close=cursor(view,g,origin,0,false,view.floor(origin+Vec2{1,0}));
        assert(!close.blocked&&!close.out&&!close.held);
    }
    s.players[1].active=true;s.players[1].pos=origin+Vec2{0,3};
    Masks masks(view,s);
    assert(!masks.clear(view.floor(origin,1.65f),2));
    assert(!masks.clear(view.floor(s.players[1].pos),2));
    assert(!masks.clear(view.floor(s.enemies[0].pos),2));
    assert(masks.clear(view.floor(origin-Vec2{3,0}),2));
    // Vesper can pick a reachable target near the desired centre even
    // when the unassisted ground slide runs into cover.
    s=scene(Diver::Vesper);
    s.players[0].action=Action::Cast;
    target(s,{3.9f,0});
    g=guide(s,map,0,0,0,{});
    assert(g.lanes[0].wall&&g.lanes[0].to.x<40.f);
    target(s,{1.45f,.1f},.04f);
    g=guide(s,map,0,0,0,{});
    assert(!g.lanes[0].wall&&g.lanes[0].to==s.enemies[1].pos);
}

void melee(){
    const auto map=range();
    for(auto d:{Diver::Vesper,Diver::Rook}){
        auto s=scene(d);
        auto& p=s.players[0];
        p.reach+=.9f;p.action=Action::Run;p.vel={4,0};p.yaw=0;
        const float aim=1.83f;
        auto g=guide(s,map,0,aim,0,{});
        assert(!g.committed&&near(g.lanes[0].to,origin+dir(aim)*p.reach));
        for(int combo=0;combo<(d==Diver::Rook?1:3);++combo){
            Feedback fx;
            p.action=Action::Attack;p.combo=combo;p.duration=diverAttackTime(d,combo);
            p.yaw=aim;p.phase=.08f;
            fx.update(s,0,TickDt);
            p.yaw=-.1f; // displayed pivot is still catching up
            g=guide(s,map,0,-1.f,0,fx);
            assert(g.committed&&!g.sweeping&&near(g.lanes[0].to,p.pos+dir(aim)*p.reach));
            p.yaw=aim;
            const float start=diverAttackPhase(d,combo),end=diverAttackEnd(d,combo);
            for(int i=0;i<12;++i){
                p.phase=start+(end-start)*(i/12.f);p.pos.x+=.035f;
                g=guide(s,map,0,-1.f,.13f,fx);
                const auto tip=heroBlade(p,.13f).tip;
                assert(g.sweeping&&Vector3Distance(g.tip,tip)<.0001f);
                assert(near(g.lanes[0].to,{tip.x,tip.z}));
            }
            p.phase=end;
            g=guide(s,map,0,-1.f,0,fx);
            assert(!g.committed&&near(g.lanes[0].to,p.pos+dir(-1.f)*g.reach));
        }
        p.action=Action::Cast;p.phase=.25f;p.pos=origin;p.yaw=0;
        target(s,{4.f,.8f});
        g=guide(s,map,0,PI,0,{});
        const auto centre=d==Diver::Rook?origin+Vec2{2.05f,0}:s.enemies[0].pos;
        assert(g.committed&&near(g.lanes[0].to,centre));
        if(d==Diver::Rook){
            p.action=Action::Attack;p.combo=1;
            g=guide(s,map,0,PI,0,{});
            assert(near(g.lanes[0].to,centre)&&g.tether==p.reach);
        }
    }
}

void sight(){
    auto s=scene(Diver::Sable);
    auto& p=s.players[0];
    p.yaw=PI;
    auto map=range();
    target(s,{7.f,0});target(s,{3.7f,0},1.1f);target(s,{3.3f,0},.34f);
    auto g=guide(s,map,0,0,0,{});
    assert(g.marked==1&&g.contacts[0]==1&&g.lanes[0].body&&!g.lanes[0].wall);
    assert(near(g.lanes[0].to,s.enemies[1].pos));
    p.chain=.25f;p.combo=1;
    g=guide(s,map,0,0,0,{});
    assert(g.marked==3&&!g.lanes[0].body&&g.contacts[2]==0);
    p.action=Action::Cast;p.phase=.1f;p.charge=3;p.alternate=true;
    target(s,{5.f,1.25f});
    g=guide(s,map,0,0,0,{});
    assert(g.power&&g.count==1&&g.marked==4&&p.charge==3);
    assert(near(g.lanes[0].to,origin+Vec2{p.reach+2.f,0}));
    p.action=Action::Idle;p.chain=0;s.enemyCount=0;
    target(s,dir(.32f)*3.5f,1.1f);
    g=guide(s,map,0,0,0,{});
    assert(!g.power&&g.count==3&&g.marked==1&&g.reach==p.reach-4.f);
    assert(near(g.lanes[0].to,s.enemies[0].pos));
    wall(map,40);
    g=guide(s,map,0,0,0,{});
    assert(!g.marked&&near(g.lanes[0].to,{40.f,origin.z}));
    for(int i=0;i<3;++i)assert(g.lanes[i].wall);
}

void releases(){
    // Compare the last pre-release projection with actual simulation events.
    // Stationary targets let the comparison isolate the targeting rules.
    const auto map=range();
    for(bool alternate:{false,true})for(bool power:{false,true})for(bool third:{false,true}){
        Sim sim(map,Diver::Sable,alternate);
        auto& s=sim.state;
        auto& p=s.players[0];
        s.enemyCount=s.hazardCount=s.pickupCount=s.eventCount=0;
        target(s,dir(.28f)*3.6f);target(s,{6.4f,.4f});target(s,{8.4f,0});
        if(third){p.combo=1;p.chain=.3f;}
        p.charge=3;
        Feedback fx;
        bool released=false;
        for(int i=0;i<25&&!released;++i){
            const auto before=guide(s,map,0,0,0,fx);
            sim.step({Input{.attack=!power,.cast=power&&i==0}});
            fx.update(s,0,TickDt);
            int count=0;
            for(int j=0;j<s.eventCount;++j){
                const auto& e=s.events[j];
                if(e.kind!=EventKind::Rail)continue;
                ++count;
                bool found=false;
                for(int k=0;k<before.count;++k)
                    found|=near(before.lanes[k].from,e.from)&&near(before.lanes[k].to,e.to);
                assert(found);
            }
            if(count){
                assert(count==before.count&&count==(alternate&&!power?3:1));
                p.pos.x+=1.f;s.enemyCount=0;
                auto after=guide(s,map,0,PI,0,fx);
                assert(after.released&&after.count==count&&near(before.lanes[0].to,after.lanes[0].to));
                assert(after.lanes[0].from==origin);
                released=true;
            }
        }
        assert(released);
    }
}

void spells(){
    const auto map=range();
    const View view{isometricCamera(origin,12.55f),1440,900};
    for(bool alternate:{false,true})for(bool power:{false,true})for(bool third:{false,true}){
        Sim sim(map,Diver::Mote,alternate);
        auto& s=sim.state;
        auto& p=s.players[0];
        s.enemyCount=s.eventCount=s.pickupCount=s.hazardCount=0;
        p.charge=3;
        if(third){p.combo=1;p.chain=.3f;}
        target(s,{4,.2f});target(s,{6,0});
        target(s,dir(moteHeading(0,-1))*4);target(s,dir(moteHeading(0,1))*4);
        Feedback fx;
        const int wanted=alternate&&!power?3:1;
        bool fired=false;
        for(int tick=0;tick<26&&!fired;++tick){
            const Guide before=guide(s,map,0,0,0,fx);
            sim.step({Input{.attack=!power,.cast=power&&tick==0,.element=2}});
            fx.update(s,0,TickDt);
            int count=0;
            for(int i=0;i<s.eventCount;++i){
                const auto& e=s.events[i];
                assert(e.kind!=EventKind::Swing&&e.kind!=EventKind::Rail);
                if(power?e.kind!=EventKind::Cast:e.kind!=EventKind::Spell||e.value>1)continue;
                assert(count<before.count&&near(before.lanes[count].to,e.to));
                if(power)assert(before.fieldRadius==moteCastRadius(3)&&e.value==before.fieldRadius);
                else assert(e.value==float(third));
                ++count;
            }
            if(!count)continue;
            assert(count==wanted&&before.count==wanted&&before.power==power);
            assert(!before.committed&&!before.sweeping&&before.reach==moteReach(p.reach,alternate&&!power));
            assert(before.lanes[0].body&&before.contacts[0]==0);
            assert(before.marked==(power?4:wanted));
            const auto held=guide(s,map,0,PI,0,fx);
            assert(held.released&&held.count==wanted&&near(held.lanes[0].to,before.lanes[0].to));
            assert(cursor(view,held,p.pos,PI,true,{}).held);
            fired=true;
        }
        assert(fired);
    }
    auto s=scene(Diver::Mote);
    auto& p=s.players[0];
    p.alternate=true;
    assert(cursor(view,guide(s,map,0,0,0,{}),origin,0,false,view.floor(origin+Vec2{8,0})).out);
    p.action=Action::Cast;p.phase=.2f;
    auto g=guide(s,map,0,0,0,{});
    assert(!g.lanes[0].wall&&near(g.lanes[0].to,origin+Vec2{5,0}));
    assert(g.fieldRadius==moteCastRadius(0));
    auto blocked=map;wall(blocked,41);
    g=guide(s,blocked,0,0,0,{});
    assert(g.lanes[0].wall&&near(g.lanes[0].to,{41.f,origin.z}));
    for(bool radial:{false,true}){
        Sim sim(map,Diver::Mote,radial);
        auto& world=sim.state;
        auto& caster=world.players[0];
        caster.ultimate=100;
        world.enemyCount=world.eventCount=world.pickupCount=world.hazardCount=0;
        target(world,{5,0});target(world,{0,5});
        Feedback fx;
        int pulses=0;
        for(int i=0;i<44;++i){
            const float aim=i<27?0.f:PI*.5f;
            sim.step({Input{.aim=aim,.ultimate=i==0}});
            fx.update(world,0,TickDt);
            auto sight=guide(world,map,0,aim,0,fx);
            if(channeling(caster)){
                assert(fx.ultimate&&sight.power&&!sight.released&&sight.count==int(!radial));
                if(!radial)assert(sight.marked==1&&sight.contacts[0]==int(i>=27));
            }
            for(int j=0;j<world.eventCount;++j){
                const auto& beam=world.events[j];
                if(beam.kind!=EventKind::Spell||beam.value!=4)continue;
                assert(radial ? beam.from==beam.to : near(beam.to,sight.lanes[0].to));
                ++pulses;
            }
        }
        assert(pulses==5&&!fx.ultimate);
    }
    // The pose layer must leave a strafing staff mobile through a hit.
    Impact impact;
    p.action=Action::Attack;p.vel={0,3};p.duration=diverAttackTime(p.diver,0);
    s.events[0]={EventKind::Hit,Element::Arc,origin,origin+Vec2{5,0},40,0,71};
    s.eventCount=1;
    impact.update(s,0,TickDt,true);
    assert(!impact.pause&&p.vel.x==0&&p.vel.z>0);
}

void overdrive(){
    const auto map=range();
    for(auto d:{Diver::Vesper,Diver::Rook,Diver::Sable})for(bool alternate:{false,true})for(std::uint8_t tune=0;tune<4;++tune){
        Sim sim(map,d,alternate,1,0,tune);
        auto& s=sim.state;
        auto& p=s.players[0];
        s.enemyCount=s.hazardCount=s.pickupCount=s.eventCount=0;
        target(s,{10,0});p.ultimate=100;
        Feedback fx;
        fx.update(s,0,0);
        sim.step({Input{.ultimate=true}});
        fx.update(s,0,TickDt);
        auto g=guide(s,map,0,0,0,fx);
        assert(fx.ultimate&&g.power);
        Feedback joining;joining.update(s,0,TickDt);
        assert(joining.ultimate && guide(s,map,0,0,0,joining).count==g.count);
        const bool radial=d==Diver::Vesper?!p.altUltimate():p.altUltimate();
        if(radial)assert(g.count==0);
        else if(d==Diver::Sable)assert(g.count==3&&g.reach==16.f);
        else assert(g.count==1&&g.reach==(d==Diver::Vesper?2.6f:8.f));
        bool announced=false;
        for(int i=0;i<35&&!announced;++i){
            sim.step({});fx.update(s,0,TickDt);
            for(int j=0;j<s.eventCount;++j){
                const Event& e=s.events[j];
                if(e.kind!=EventKind::Ultimate)continue;
                announced=true;
                if(!radial)assert(near(g.lanes[0].to,e.to));
                const auto fired=guide(s,map,0,PI,0,fx);
                assert(fired.released&&(!radial||!fired.count));
            }
        }
        assert(announced&&!fx.ultimate);
        // Buffer a regular power as the ultimate recovers. These casts can
        // touch with no neutral frame, even when meter remains exactly zero.
        for(int i=0;i<24&&p.castCd<=0;++i){
            sim.step({Input{.cast=true}});fx.update(s,0,TickDt);
        }
        g=guide(s,map,0,0,0,fx);
        assert(p.castCd>0&&!fx.ultimate&&g.power&&g.count==1&&!g.released);
        assert(g.reach==(d==Diver::Vesper?3.8f:d==Diver::Rook?2.05f:p.reach+2.f));
    }
}

void corrections(){
    auto map=range();
    auto s=scene(Diver::Sable);
    auto& p=s.players[0];
    Feedback fx;
    // A full meter followed by a lost stretch of guest samples is not
    // enough to identify the cast when a fresh power cooldown is visible.
    p.ultimate=100;fx.update(s,0,0);
    p.action=Action::Cast;p.phase=.17f;p.ultimate=0;p.castCd=4.f;
    fx.update(s,0,.1f);assert(!fx.ultimate);
    p.action=Action::Idle;p.ultimate=100;fx.update(s,0,TickDt);
    p.action=Action::Cast;p.phase=.04f;p.ultimate=0;p.castCd-=TickDt;p.castingUltimate=true;
    fx.update(s,0,TickDt);assert(fx.ultimate);
    // Losing the release event still ends the windup at the release phase.
    p.phase=diverCastPhase(p.diver);
    fx.update(s,0,.1f);assert(!fx.ultimate);
    p.phase=.01f;p.castCd=4.25f;p.castingUltimate=false;
    fx.update(s,0,TickDt);assert(!fx.ultimate);
    assert(guide(s,map,0,0,0,fx).count==1);
    // A fresh player or a join halfway through a cast has no observed spend.
    s.players[1]=p;
    fx.update(s,1,TickDt);assert(!fx.ultimate&&fx.owner==1);

    // One of the parallel storm lanes has no clear path to its origin.
    fx={};p.action=Action::Idle;p.ultimate=100;
    fx.update(s,0,0);
    p.action=Action::Cast;p.phase=.1f;p.ultimate=0;p.castingUltimate=true;
    fx.update(s,0,TickDt);assert(fx.ultimate);
    map.tiles[41*MapSize+38]=Tile::Block;
    auto g=guide(s,map,0,0,0,fx);
    assert(g.count==2&&g.lanes[0].from==origin&&g.lanes[1].from.z>origin.z);
}

void lifecycle(){
    auto s=scene(Diver::Rook);
    Targeting t;
    // With no pending ring the post-HUD pass must also be safe headless.
    t.aperture();
    t.draw({},s,range(),-1,0,false,{},0,true,true);
    t.aperture();
    assert(!visible(s,-1)&&!visible(s,MaxPlayers)&&!visible(s,1));
    s.events[0]={EventKind::Hit,Element::Arc,origin,origin,40,1,99};
    s.eventCount=1;
    t.update(s,0,TickDt);assert(!t.feedback.hit);
    s.events[0].slot=0;t.update(s,0,TickDt);assert(t.feedback.hit==1);
    s.eventCount=0;
    t.update(s,0,.07f);assert(std::abs(t.feedback.hit-.5f)<.001f);
    t.update(s,0,.08f);assert(!t.feedback.hit);
    auto& p=s.players[0];
    p.action=Action::Dash;assert(visible(s,0)&&!guide(s,range(),0,0,0,{}).count);
    p.action=Action::Down;assert(!visible(s,0));
    p.action=Action::Idle;p.hp=0;assert(!visible(s,0));
    p.hp=10;p.choosing=true;assert(!visible(s,0));
    p.choosing=false;s.phase=RunPhase::Travel;assert(visible(s,0)&&!guide(s,range(),0,0,0,{}).count);
    for(auto phase:{RunPhase::Choice,RunPhase::Victory,RunPhase::Defeat}){
        s.phase=phase;t.update(s,0,TickDt);assert(!visible(s,0)&&t.feedback.owner<0);
    }
    t.clear();assert(!t.feedback.release&&t.feedback.owner<0);
}
} // namespace

int main(){
    supportDrone();projection();coverAndBodies();melee();sight();releases();spells();overdrive();corrections();lifecycle();
    std::puts("Targeting camera, cover, weapons, releases, powers and feedback passed.");
}
