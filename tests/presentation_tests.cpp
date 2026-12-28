#include "presentation.hpp"
#include "hero.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace ml;
namespace {
void impactRecovery(int fps, int combo) {
    const float dt=1.f/fps;
    State truth{};
    truth.phase=RunPhase::Combat;
    auto& p=truth.players[0];p.active=true;
    p.action=Action::Attack;p.combo=combo;p.duration=combo==2?.56f:.40f;
    p.phase=.32f;p.pos={6,6};p.stride=3.18f;
    truth.eventCount=1;
    truth.events[0].kind=EventKind::Hit;truth.events[0].slot=0;
    Impact contact{};
    State copy=truth;
    contact.update(copy,0,dt,true);
    assert(copy.players[0].phase==p.phase);
    assert(contact.pause>0 && contact.accent>0);
    float previous=p.phase,previousX=p.pos.x;
    const float start=p.phase;
    for(int i=1;i*dt<=.21f;++i){
        p.phase=start+i*dt/p.duration;
        p.pos.x=6.f+4.f*i*dt;
        p.stride=std::fmod(3.18f+i*dt*4.f,3.2f);
        truth.eventCount=0;
        copy=truth;
        contact.update(copy,0,dt,true);
        const auto& shown=copy.players[0];
        assert(shown.phase>=previous-1e-5f && shown.phase<=p.phase+1e-5f);
        // The skipped contact time can never all arrive in one frame.
        assert((shown.phase-previous)*p.duration<=1.57f*dt+.0001f);
        assert(shown.stride>=0 && shown.stride<3.2f);
        assert(shown.pos.x>=previousX-.0001f&&shown.pos.x<=p.pos.x+.0001f);
        auto tip=heroBlade(shown,i*dt).tip;
        assert(std::isfinite(tip.x+tip.y+tip.z));
        previous=shown.phase;previousX=shown.pos.x;
    }
    assert(contact.pause==0.f && std::abs(previous-p.phase)<.00001f);
    contact.clear();
    assert(contact.cooldown==0 && !contact.facing[0].ready);
    copy=truth;copy.eventCount=1;
    contact.update(copy,0,dt,false);
    assert(contact.pause==0 && copy.players[0].phase==p.phase);
}
void pivot(int fps) {
    const float dt=1.f/fps;
    State truth{};auto& p=truth.players[0];p.active=true;
    Impact contact{};
    contact.update(truth,0,dt,true);
    p.yaw=PI-.01f;p.action=Action::Attack;p.duration=.40f;
    float previous=0;
    for(int i=1;i<=fps/5;++i){
        p.phase=i*dt/p.duration;
        State copy=truth;
        contact.update(copy,0,dt,true);
        const float angle=copy.players[0].yaw;
        assert(angle>=previous-.0001f && angle<=p.yaw+.0001f);
        if(i==1) assert(angle<p.yaw*.8f);
        if(p.phase>=.19f)assert(std::abs(angle-p.yaw)<.001f);
        previous=angle;
    }
    p.action=Action::Dash;p.yaw=-.15f;
    contact.update(truth,0,dt,true);
    assert(p.yaw==-.15f);
}
// Representative exits from the cast and spin at seed 24017, frames
// 1642 and 1740. Split 60 Hz updates at the actual display boundaries.
void enterRun(int fps,bool spin) {
    State truth{};
    auto& p=truth.players[0];
    p.active=true;
    p.action=spin?Action::Attack:Action::Idle;
    p.combo=spin?2:1;
    p.phase=spin?1.f:0.f;
    p.duration=spin?.56f:0.f;
    const float yaw0=(spin?-37.6f:-58.4f)*DEG2RAD;
    const float stride0=spin?2.636f:2.031f;
    const float turn=(spin?31.f:51.6f)*DEG2RAD;
    p.yaw=yaw0;p.stride=stride0;
    Impact contact{};
    contact.update(truth,0,TickDt,true);
    auto prior=heroSkeleton(p,0);
    float shownYaw=yaw0,previousSpeed=0,time=0;
    p.action=Action::Run;p.duration=p.phase=0;
    p.vel=dir(yaw0-turn)*6.8f;
    int frame=1;
    for(int tick=1;tick<=15;++tick){
        p.yaw=yaw0-std::min(turn,tick*.34f);
        const float end=tick*TickDt;
        while(end-time>1.e-6f){
            const float next=std::min(end,float(frame)/fps);
            const float dt=next-time;
            if(next+1.e-6f>=float(frame)/fps)++frame;
            time=next;
            p.pos=p.vel*time;
            p.stride=std::fmod(stride0+6.8f*time,3.2f);
            State copy=truth;
            contact.update(copy,0,dt,true);
            const auto& q=copy.players[0];
            assert(q.pos==p.pos && q.stride==p.stride && q.action==Action::Run);
            assert(length(q.vel)>=previousSpeed-.0001f && length(q.vel)<=6.801f);
            assert(q.yaw<=shownYaw+.0001f && q.yaw>=p.yaw-.0001f);
            const auto pose=heroSkeleton(q,time);
            if(time<=.10001f){
                assert(Vector3Distance(pose.blade.tip,prior.blade.tip)<57.f*dt+.001f);
                assert(Vector3Distance(pose.blade.leftHand,prior.blade.leftHand)<17.f*dt+.001f);
                for(int k=0;k<2;k++){
                    assert(Vector3Distance(pose.toe[k],prior.toe[k])<24.f*dt+.001f);
                    assert(pose.toe[k].y>=0 && pose.heel[k].y>=0);
                }
            }
            if(tick==2){
                // No residual velocity or turn limit on dash or live contact.
                for(auto action : {Action::Dash,Action::Attack}){
                    auto interrupted=contact;
                    State event=truth;
                    auto& x=event.players[0];
                    x.action=action;x.yaw=1.35f;x.combo=0;x.phase=.19f;x.duration=.4f;
                    interrupted.update(event,0,dt,true);
                    assert(std::abs(x.yaw-1.35f)<.0001f && x.vel==p.vel);
                }
            }
            prior=pose;shownYaw=q.yaw;previousSpeed=length(q.vel);
        }
    }
    assert(std::abs(shownYaw-p.yaw)<.0001f && std::abs(previousSpeed-6.8f)<.0001f);
}
// A full stop or reversal can happen in the middle of a crossover step.
// Sample both feet, not just root position and the facing angle. Split the
// 60 Hz state changes at irregular render boundaries just as the game does.
void runningTurns(int hz) {
    for(Diver d:{Diver::Vesper,Diver::Rook,Diver::Sable})
    for(int corner=-3;corner<=4;++corner)
    for(int step=0;step<14;++step){
        State world{};
        auto& p=world.players[0];
        p.active=true;p.diver=d;p.action=Action::Run;
        constexpr float start=2.21f;
        p.yaw=start;p.stride=step*(3.2f/14);
        Vec2 drive=dir(start);
        p.vel=drive*diverWalk(d);
        const Vec2 requested=corner?dir(start+corner*.25f*PI):Vec2{};
        const float target=corner && d!=Diver::Sable ? yaw(requested) : start;
        Impact impact;
        impact.update(world,0,TickDt,true);
        HeroSkeleton last=heroSkeleton(p,0);
        Player previous=p;
        float time=0;
        int frame=1;
        for(int tick=1;tick<=20;++tick){
            drive=locomotion::steer(drive,requested);
            p.vel=drive*diverWalk(d);
            p.action=lengthSq(drive)>.001f?Action::Run:Action::Idle;
            p.yaw=locomotion::face(p.yaw,target);
            const float end=tick*TickDt;
            while(end-time>1.e-6f){
                const float next=std::min(end,float(frame)/hz);
                const float dt=next-time;
                if(next+1.e-6f>=float(frame)/hz)++frame;
                time=next;
                p.pos+=p.vel*dt;
                p.stride=std::fmod(p.stride+length(p.vel)*dt,3.2f);
                State shown=world;
                impact.update(shown,0,dt,false);
                const auto& q=shown.players[0];
                const auto pose=heroSkeleton(q,time);
                assert(q.pos==p.pos && q.stride==p.stride);
                assert(std::abs(std::remainder(q.yaw-previous.yaw,2.f*PI))<=19.f*dt+.0001f);
                if(d==Diver::Sable)assert(std::abs(q.yaw-start)<.0001f);
                for(int foot=0;foot<2;foot++){
                    assert(Vector3Distance(pose.toe[foot],last.toe[foot])<=42.f*dt+.0005f);
                    assert(Vector3Distance(pose.heel[foot],last.heel[foot])<=42.f*dt+.0005f);
                    assert(pose.toe[foot].y>=0.f && pose.heel[foot].y>=0.f);
                }
                assert(Vector3Distance(pose.head,last.head)<=22.f*dt+.0005f);
                assert(Vector3Distance(pose.blade.leftHand,last.blade.leftHand)<=28.f*dt+.0005f);
                last=pose;previous=q;
            }
        }
        assert(dist(dir(previous.yaw),dir(target))<.0001f);
        assert(previous.action==p.action && dist(previous.vel,p.vel)<.0001f);
    }
}

// Recreate the guard release, interrupt and landing from seed 24017 without
// depending on the pilot, the enemy roster or their exact tick numbers.
void actionHandoff(int fps,Action outgoing,int combo,float rate=1.f) {
    const bool casting=outgoing==Action::Attack;
    State truth{};
    auto& p=truth.players[0];p.active=true;p.action=outgoing;p.combo=combo;
    p.pos={8,12};p.stride=1.004f;p.yaw=2.02f;
    p.element=Element::Fire;
    if(casting) {
        p.phase=combo==2?.7123f:.7083f;p.duration=combo==2?.56f:.4f;
    }else if(outgoing==Action::Run) {
        p.chain=.123f;p.vel=dir(p.yaw)*6.8f;
    }else{
        p.duration=.2f;p.phase=1.f-TickDt/p.duration;p.chain=.34f-p.duration+2*TickDt;
    }
    Impact impact{};
    impact.update(truth,0,TickDt,true);
    auto prior=heroSkeleton(p,0);
    if(outgoing==Action::Dash){
        p.action=Action::Idle;p.phase=p.duration=0;p.chain-=TickDt;
        impact.update(truth,0,TickDt,true);
        const auto landed=heroSkeleton(p,0);
        assert(Vector3Distance(landed.blade.tip,prior.blade.tip)<.65f);
        assert(Vector3Distance(landed.blade.leftHand,prior.blade.leftHand)<.10f);
        for(int i=0;i<2;++i)assert(Vector3Distance(landed.toe[i],prior.toe[i])<.12f);
        prior=landed;
    }
    p.action=casting?Action::Cast:Action::Attack;
    p.combo=casting?combo:1;p.chain=0;p.vel={};p.duration=casting?.62f:.42f/rate;
    p.element=Element::Corruption;
    // Meet an action partway through a simulation tick at high refresh.
    const float dt=std::min(TickDt,1.f/fps);
    const float start=TickDt-dt;
    for(int i=0;;++i){
        const float time=i*dt;
        p.phase=(start+time)/p.duration;
        State shown=truth;
        impact.update(shown,0,i?dt:0.f,true);
        const auto& q=shown.players[0];
        assert(q.phase==p.phase && q.pos==p.pos && q.vel==p.vel && q.yaw==p.yaw);
        const auto body=heroSkeleton(q,time);
        const auto& b=body.blade;
        assert(std::abs(Vector3Distance(b.leftHand,b.rightHand)-.236f)<.0001f);
        assert(Vector3Distance(b.tip,heroBlade(q,time).tip)<.0001f);
        if(i==0)assert(Vector3Distance(b.tip,prior.blade.tip)<.001f);
        if(p.phase<.19f){
            assert(Vector3Distance(b.tip,prior.blade.tip)<210.f*dt+.001f);
            assert(Vector3Distance(b.leftHand,prior.blade.leftHand)<36.f*dt+.001f);
        }
        for(int k=0;k<2;k++){
            assert(body.toe[k].y>=0 && body.heel[k].y>=0);
            assert(std::abs(Vector3Distance(body.hip[k],body.knee[k])-.462f)<.0001f);
            assert(std::abs(Vector3Distance(body.shoulder[k],body.elbow[k])-.35f)<.0001f);
            if(p.phase<.19f)assert(Vector3Distance(body.toe[k],prior.toe[k])<33.f*dt+.001f);
        }
        // FX may supersample the onset of the trail from an earlier state.
        for(float phase : {.162f,.19f,.39f}){
            const auto hit=heroBlade(q,time,phase),authored=heroBlade(p,time,phase);
            assert(Vector3Distance(hit.tip,authored.tip)<.0001f);
            assert(Vector3Distance(hit.leftHand,authored.leftHand)<.0001f);
        }
        prior=body;
        if(p.phase>=.162f){
            assert(q.from.end==0 && Vector3Distance(b.tip,heroBlade(p,time).tip)<.0001f);
            break;
        }
    }
}
void subframeAndEnding(){
    auto map=generateMap(24017);
    State truth{};truth.tick=12;truth.eventCount=3;
    auto& a=truth.players[0];a.active=true;a.pos=map.rooms[0].center;
    a.action=Action::Attack;a.phase=.26f;a.duration=.42f;a.vel={4,0};
    a.stride=3.19f;
    auto& b=truth.enemies[0];truth.enemyCount=1;b.pos=a.pos;
    b.radius=.25f;b.action=EnemyAction::Dead;b.phase=.1f;b.duration=.46f;
    float last=a.phase;
    for(int i=1;i<=8;i++){
        State frame=truth;
        advancePose(frame,map,i*TickDt/8.f);
        const auto& p=frame.players[0];
        assert(frame.tick==12 && frame.eventCount==0 && truth.eventCount==3);
        assert(p.phase>last && std::abs(p.phase-(a.phase+i*TickDt/8.f/a.duration))<.00001f);
        assert(dist(p.pos,a.pos)<.07f && map.walkable(p.pos));
        assert(p.stride>=0 && p.stride<3.2f);
        assert(frame.enemies[0].phase>b.phase && frame.enemies[0].pos==b.pos);
        last=p.phase;
    }
    State frame=truth;advancePose(frame,map,1.f);
    assert(std::abs(frame.players[0].phase-last)<.00001f);
    frame=truth;frame.tick=0;advancePose(frame,map,.01f);
    assert(frame.players[0].pos==a.pos && frame.players[0].phase==a.phase);
    Finale ending{};
    truth.wave=1;truth.remaining=0;
    ending.update(truth,TickDt);
    assert(!ending.hidden());
    truth.room=RoomCount-1;
    truth.grid.raid=true;
    for(int i=0;i<36;++i){ending.update(truth,TickDt);assert(!ending.hidden());}
    truth.grid.raid=false;
    ending.update(truth,TickDt);assert(ending.hidden());
    truth.phase=RunPhase::Victory;
    for(int j=1;j<=70;j++){
        frame=truth;ending.update(frame,TickDt);
        if(j<47)assert(ending.hidden());
        if(j>49)assert(!ending.hidden());
        assert(frame.tick==truth.tick && frame.players[0].pos==a.pos);
    }
    assert(frame.players[0].action==Action::Idle && a.action==Action::Attack);
    Camera3D camera={{7,12,7},{0,0,0},{0,1,0},12,CAMERA_ORTHOGRAPHIC};
    ending.frame(camera,false);assert(camera.fovy==12 && camera.position.x==7);
    ending.frame(camera,true);assert(camera.fovy>8.f && camera.fovy<10.f && camera.target.x<0);
    ending.clear();assert(!ending.hidden());
}
void crowdCamera(int hz){
    State s{};
    s.players[0].active=true;
    s.enemyCount=s.remaining=116;
    for(int i=0;i<s.enemyCount;++i){
        auto& e=s.enemies[i];
        e.hp=40;e.pos={4.f+.1f*(i%14),3.f+.18f*(i/14)};
    }
    CrowdFrame frame;
    const Camera3D origin={{7,12,7},{0,0,0},{0,1,0},12.55f,CAMERA_ORTHOGRAPHIC};
    Camera3D camera=origin;
    auto update=[&](bool motion=true){
        const auto old=frame.lead;
        camera=origin;frame.update(camera,s,0,1.f/hz,motion);
        if(motion)assert(dist(old,frame.lead)<=3.801f/hz);
        assert(std::abs(camera.position.x-camera.target.x-7.f)<.0001f);
        assert(std::abs(camera.position.z-camera.target.z-7.f)<.0001f);
        assert(camera.fovy>=origin.fovy && camera.fovy<15.f);
    };
    for(int i=0;i<hz*2;++i)update();
    assert(camera.target.x>.85f && camera.target.z>.85f && camera.fovy>14.8f);
    s.remaining=0;update();
    assert(camera.fovy>14.55f); // no jump at the last kill
    for(int i=0;i<hz*5;++i)update();
    assert(length(frame.lead)<.002f && camera.fovy<12.56f);
    s.remaining=116;for(int i=0;i<hz;++i)update();
    update(false);
    assert(camera.fovy==origin.fovy && !length(frame.lead));
    s.room=RoomCount-1;update();
    assert(camera.fovy==origin.fovy && !length(frame.lead));
    s.room=0;camera=origin;camera.fovy=4.5f;
    frame.update(camera,s,0,.05f,true);
    assert(camera.fovy==4.5f && !length(frame.lead));
}
void choirCamera(){
    Map map=generateMap(24017);
    State a{};
    auto& p=a.players[0];p.active=true;
    a.room=RoomCount-1;a.phase=RunPhase::Travel;
    p.pos=map.rooms.back().center+Vec2{7.f,7.f};
    const Camera3D origin={{7,12,7},{0,0,0},{0,1,0},12.f,CAMERA_ORTHOGRAPHIC};
    auto camera=origin;DuelFrame approach{};
    for(int i=0;i<25;i++){
        camera=origin;approach.update(camera,a,map,0,TickDt,true);
        assert(length(approach.lead)<=3.61f && camera.fovy<=14.05f);
    }
    assert(camera.target.x<-2.f && camera.fovy>13.5f);
    camera=origin;approach.update(camera,a,map,0,TickDt,false);
    assert(camera.target.x==0 && camera.fovy==12.f);
    a.phase=RunPhase::Combat;a.tick=200;a.remaining=0;a.wave=1;
    auto& e=a.enemies[0];e.id=33;e.kind=EnemyKind::Boss;
    e.hp=0;e.action=EnemyAction::Dead;e.duration=.38f;
    a.enemyCount=1;e.hp=100;e.pos=p.pos+Vec2{1.52f,1.52f};
    for(int i=0;i<70;i++){
        camera=origin;approach.update(camera,a,map,0,TickDt,true);
        const auto arm=camera.position-camera.target;
        assert(std::abs(Vector3Length(arm)-Vector3Length(origin.position))<.001f);
        assert(std::abs(arm.x-arm.z)<.0001f&&arm.x>1.f&&arm.y>12.f);
    }
    assert(approach.lift>.99f);
    e.pos=p.pos-Vec2{1.52f,1.52f};
    for(int i=0;i<90;i++){camera=origin;approach.update(camera,a,map,0,TickDt,true);}
    assert(approach.lift<.02f);
    // At melee distance a high crown can collide with the title strip.
    // Keep both the feet and the aim basis stable through the correction.
    DuelFrame framing{};
    auto close=origin;close.fovy=10.f;close.target={p.pos.x,0,p.pos.z};
    close.position=close.target+Vector3{7,10.6f,7};
    for(int i=0;i<80;i++){
        camera=close;framing.update(camera,a,map,0,TickDt,true);
        const auto arm=camera.position-camera.target;
        assert(std::abs(arm.x-7.f)<.001f && std::abs(arm.y-10.6f)<.001f);
        assert(framing.headroom>=0.f && framing.headroom<1.121f);
    }
    assert(framing.headroom>.94f && camera.target.x<close.target.x-.84f);
    e.hp=0;
    for(int i=0;i<80;i++){camera=close;framing.update(camera,a,map,0,TickDt,true);}
    assert(framing.headroom<.002f);
    camera=origin;approach.update(camera,a,map,0,TickDt,false);
    assert(approach.headroom==0.f);
    assert(approach.lift==0.f && camera.position.y==12.f);
    {
        State pack=a;pack.enemyCount=5;
        for(int i=0;i<5;++i) {
            auto& b=pack.enemies[i];
            b.kind=EnemyKind::Boss;b.hp=300;b.radius=1.4f;
            b.pos=p.pos+dir(1.25664f*i)*7.f;
        }
        auto base=origin;base.fovy=12.55f;
        DuelFrame group{};
        for(int i=0;i<90;++i){camera=base;group.update(camera,pack,map,0,TickDt,true);}
        assert(camera.fovy>17.5f && camera.fovy<=base.fovy*1.75f);
        pack.enemyCount=1;
        const float prior=camera.fovy;
        camera=base;group.update(camera,pack,map,0,TickDt,true);
        assert(camera.fovy<prior && camera.fovy>prior-.6f);
        camera=base;group.update(camera,pack,map,0,TickDt,false);
        assert(group.multi==0 && camera.fovy==base.fovy);
    }
    e.hp=0;
    Finale visual{};float prev=-1;
    for(int i=0;i<82;i++){
        a.enemyCount=i<23?1:0;a.phase=i<31?RunPhase::Combat:RunPhase::Victory;
        e.phase=std::min(i*TickDt/.38f,1.f);
        State display=a;visual.update(display,TickDt);
        if(i<=62){
            assert(display.enemyCount==1&&display.enemies[0].id==33&&display.enemies[0].hp==0);
            float t=display.enemies[0].phase;
            assert(t>prev && t<1.f);prev=t;
            if(i==15)assert(t>.21f && t<.35f);
        }
        if(i>=65)assert(display.enemyCount==0);
        assert(a.enemyCount==(i<23?1:0));
        assert(display.remaining==0 && display.tick==200);
    }
    assert(!visual.hidden());
    visual.clear();assert(!visual.remembered);
}
void shoulders(int hz) {
    auto map=generateMap(24017);
    const Vec2 at=map.rooms[0].center;
    State live{};for(auto& p:live.players){p.active=true;p.pos=at;}
    const float dt=1.f/hz;
    for(int slot=0;slot<MaxPlayers;slot++){
        const int other=(slot+1)%MaxPlayers;
        live.eventCount=3;
        live.events[0]={EventKind::Hit,Element::Fire,at,at+Vec2{2,0},30,other};
        live.events[1]={EventKind::Chain,Element::Arc,at,at+Vec2{2,0},30,other};
        live.events[2]={EventKind::Hit,Element::Fire,at+Vec2{2,0},at+Vec2{3,0},30,other};
        PartySpacing gap;
        State drawn{};
        for(int k=0;k<hz/2;++k){
            auto before=gap.offset;
            drawn=live;gap.update(drawn,map,slot,dt);
            assert(drawn.players[slot].pos==at);
            for(int i=0;i<MaxPlayers;i++){
                assert(length(gap.offset[i])<=.861f);
                assert(dist(gap.offset[i],before[i])<=5.25f*dt+.0001f);
                assert(map.walkable(drawn.players[i].pos));
            }
        }
        for(int i=0;i<MaxPlayers;i++)for(int j=0;j<i;j++)
            assert(dist(drawn.players[i].pos,drawn.players[j].pos)>.75f);
        assert(drawn.events[0].from==drawn.players[other].pos);
        assert(drawn.events[0].to==live.events[0].to);
        assert(drawn.events[1].from==at && drawn.events[2].from==live.events[2].from);
        auto frozen=live;frozen.phase=RunPhase::Victory;gap.update(frozen,map,slot,dt);
        assert(frozen.players[other].pos==drawn.players[other].pos);
        drawn=live;drawn.players[other].hp=0;gap.update(drawn,map,slot,dt);
        assert(drawn.players[other].pos==at);
        gap.clear();drawn=live;drawn.players[other].action=Action::Dash;gap.update(drawn,map,slot,dt);
        assert(drawn.players[other].pos==at);
        drawn=live;for(int i=0;i<MaxPlayers;i++)drawn.players[i].active=i==slot;
        gap.update(drawn,map,slot,dt);for(auto v:gap.offset)assert(v==Vec2{});
    }
    // Opposing players can cross without being trapped, even in a narrow lane.
    Map lane;for(int z=10;z<33;z++)lane.tiles[z*MapSize+12]=Tile::Asphalt;
    PartySpacing narrow;
    for(int n=0;n<2*hz;n++){
        auto display=live;
        for(int i=0;i<MaxPlayers;i++)display.players[i].pos={12.5f,20.f+((i&1)?1.f:-1.f)*(float(n)/hz-1.f)*3.f};
        const auto owner=display.players[2].pos;
        narrow.update(display,lane,2,dt);
        assert(display.players[2].pos==owner);
        for(auto& p:display.players)assert(lane.walkable(p.pos));
    }
}
void gunner(int hz){
    State s{};
    s.phase=RunPhase::Combat;
    auto& p=s.players[0];
    p.active=true;p.diver=Diver::Sable;p.hp=78.f;p.reach=diverReach(p.diver);
    p.action=Action::Cast;p.duration=diverCastTime(p.diver);p.phase=.40f;
    p.vel={1.7f,1.6f};p.pos={12.f,12.f};
    float step=1.f/hz;
    for(int facing=0;facing<8;++facing){
        Impact impact{};
        auto forward=dir(float(facing)*PI/4.f);
        s.eventCount=2;
        s.events[0]={EventKind::Rail,Element::Fire,p.pos,p.pos+forward*10.f,5,0,1};
        s.events[1]={EventKind::Hit,Element::Fire,p.pos,p.pos+forward*3.f,109,0,1};
        p.yaw=yaw(forward)+1.16f;
        auto state=s;
        impact.update(state,0,step,true);
        assert(dot(dir(state.players[0].yaw),forward)>.9999f && impact.pause==0.f);
        assert(impact.accent>.5f);
        for(int tick=1;tick<=int(hz*.23f);++tick){
            state=s;state.eventCount=0;
            auto& q=state.players[0];
            q.pos+=p.vel*(tick*step);
            q.phase+=tick*step/q.duration;
            if(tick*step>.15f)q.action=Action::Run;
            auto expected=q.pos;
            impact.update(state,0,step,true);
            if(tick*step<.12f)assert(dot(dir(q.yaw),forward)>.9999f);
            if(tick*step>.215f)assert(dot(dir(q.yaw),dir(p.yaw))>.9999f);
            assert(q.pos==expected && q.vel==p.vel);
        }
    }
}
void sightLines(){
    Map m;m.tiles.fill(Tile::Asphalt);
    State s{};s.phase=RunPhase::Combat;
    auto& p=s.players[0];p.active=true;p.pos={12.5f,14.5f};p.diver=Diver::Sable;
    p.reach=diverReach(p.diver);p.charge=3;
    s.enemyCount=3;
    for(int i=0;i<3;i++){
        auto& e=s.enemies[i];e.id=1+i;e.hp=65;e.radius=.5f;
        e.pos=p.pos+Vec2{float(8-i*3),i==0?1.25f:0.f};
    }
    auto sight=railSight(s,m,p);
    assert(!sight.pierce && !sight.power && sight.trace.count==2);
    assert(sight.trace.line[0].index==2 && sight.trace.target==s.enemies[2].pos);
    p.combo=1;p.chain=.30f;
    sight=railSight(s,m,p);
    assert(sight.pierce && !sight.power && sight.trace.target.x==p.pos.x+p.reach);
    p.action=Action::Cast;p.phase=.2f;
    sight=railSight(s,m,p);
    assert(sight.pierce && sight.power && sight.trace.count==3 && p.charge==3);
    for(int z=0;z<MapSize;z++)m.tiles[z*MapSize+16]=Tile::Block;
    sight=railSight(s,m,p);
    assert(sight.trace.count==1 && sight.trace.target.x>15.95f && sight.trace.target.x<=16.f);
}
void carapace() {
    auto map=generateMap(24017);
    State s{};s.room=RoomCount-1;s.enemyCount=1;
    auto& e=s.enemies[0];e.pos=map.rooms.back().center;e.kind=EnemyKind::Boss;
    e.hp=90;e.radius=1.72f;
    auto p=e.pos;
    for(int i=0;i<16;i++){
        auto q=separateFromChoir(map,s,p,.225f);
        assert(dist(p,q)<=.2251f && map.walkable(q));
        p=q;
    }
    assert(dist(p,e.pos)>2.20f);
    assert(separateFromChoir(map,s,p,0.f)==p);
    e.hp=0;assert(separateFromChoir(map,s,e.pos,.225f)==e.pos);
}
}
int main(){
    for(int hz : {24,30,60,90,120,144,240}){
        runningTurns(hz);crowdCamera(hz);
        gunner(hz);shoulders(hz);
        impactRecovery(hz,0);impactRecovery(hz,2);pivot(hz);
        enterRun(hz,false);enterRun(hz,true);
        actionHandoff(hz,Action::Run,0);actionHandoff(hz,Action::Run,0,1.15f);
        actionHandoff(hz,Action::Dash,0);
        for(int combo : {0,1,2})actionHandoff(hz,Action::Attack,combo);
    }
    sightLines();carapace();subframeAndEnding();choirCamera();
    std::cout<<"Contact recovery, attack pivots and boss clearance passed.\n";
}
