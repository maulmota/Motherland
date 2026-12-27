#pragma once
#include "game.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace ml {

namespace pilot_detail {

inline Vec2 side(Vec2 v) { return {-v.z,v.x}; }
inline Vec2 capped(Vec2 v) { return lengthSq(v)>1 ? normalized(v) : v; }
// Full stick on the road, progressively less within a couple of metres of a
// turn. Leave enough room for the old input and eased velocity to run out.
inline Vec2 approach(Vec2 delta) { return capped(delta*.45f); }

inline Input travel(const Map& map,const Player& p,int room) {
    const Vec2 goal=map.rooms[room].center;
    Vec2 waypoint=goal;
    if(!map.clearSegment(p.pos,goal,.38f)) {
        // Look ahead along the road, including older links if a teammate
        // already entered the new sector. The grid handles off-road starts.
        bool found=false;
        for(int i=room-1;i>=0 && !found;--i) {
            const auto& road=map.roads[i];
            for(auto it=road.rbegin();it!=road.rend();++it) {
                if(!map.clearSegment(p.pos,*it,.38f))continue;
                waypoint=*it;
                found=true;
                break;
            }
        }
        if(!found || dist(p.pos,waypoint)<.5f)waypoint=map.pathWaypoint(p.pos,goal);
    }
    const Vec2 path=waypoint-p.pos;
    Input in{};
    in.move=approach(path);
    in.aim=yaw(path);
    in.dash=p.dashCd<=0 && length(path)>diverDashDistance(p.diver)+2.6f;
    return in;
}

using Sight=std::array<bool,MaxEnemies>;
inline bool priority(const Enemy& e) {
    return e.kind==EnemyKind::Boss || (e.kind==EnemyKind::Elite && e.hp>=80.f);
}
inline bool heavy(EnemyKind kind) {
    return kind==EnemyKind::Boss || kind==EnemyKind::Elite ||
           kind==EnemyKind::Breaker || kind==EnemyKind::Brute;
}

// Score a line from visible bodies, keeping the current heading on close
// calls. Skywire's three parallel lanes still hit each body only once.
struct Lane { Vec2 axis; int hits{}; bool priority{}; };
inline Lane lineOfFire(const State& s,const Player& p,const Sight& visible,
                       Vec2 forward,float reach,float width,float offset=0) {
    float best=-1.f;
    Lane aim{forward};
    for(int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if(!visible[i] || dist(p.pos,e.pos)>reach+e.radius)continue;
        const Vec2 axis=normalized(e.pos-p.pos);
        if(lengthSq(axis)<.5f)continue;
        float score=.27f*dot(forward,axis)+.24f*dot(dir(p.yaw),axis);
        Lane lane{axis};
        for(int j=0;j<s.enemyCount;++j) {
            if(!visible[j])continue;
            const auto& q=s.enemies[j];
            const Vec2 d=q.pos-p.pos;
            const float along=dot(d,axis);
            const float across=std::abs(dot(d,side(axis)));
            if(along<0 || along>reach+q.radius ||
               std::min(across,std::abs(across-offset))>width+.84f*q.radius)continue;
            score+=1.f+(heavy(q.kind)?.6f:0.f)+(along<3.f?.4f:0.f);
            ++lane.hits;
            lane.priority|=priority(q);
        }
        if(score>best){best=score;aim=lane;}
    }
    return aim;
}

inline void ultimate(const State& s,const Player& p,const Sight& visible,Vec2 forward,Input& in) {
    if(p.ultimate<100 || p.action==Action::Dash || p.action==Action::Cast)return;
    Lane shot{forward};
    if(!p.altUltimate() && p.diver!=Diver::Vesper) {
        shot=p.diver==Diver::Rook ? lineOfFire(s,p,visible,forward,8.f,1.8f)
                                  : lineOfFire(s,p,visible,forward,16.f,.8f,1.65f);
    } else {
        // Close before spending a nova. Let the outer rank join the fight.
        const bool pull=p.altUltimate() && p.diver==Diver::Vesper;
        const Vec2 centre=pull ? p.pos+forward*2.6f : p.pos;
        const float reach=p.diver==Diver::Rook ? 6.5f : pull ? 6.7f : 8.f;
        for(int i=0;i<s.enemyCount;++i) {
            const auto& e=s.enemies[i];
            if(!visible[i] || dist(centre,e.pos)>reach+e.radius)continue;
            ++shot.hits;
            shot.priority|=priority(e);
        }
    }
    if(!shot.priority && shot.hits<3 && !(shot.hits>=2 && p.hp<p.maxHp*.5f))return;
    in.aim=yaw(shot.axis);
    in.ultimate=true;
    in.attack=in.cast=in.dash=false;
    in.move={};
}

// Use the displayed warnings. A drone beam and a rush landing have a finite
// footprint. A gunner's fan can be crossed once the bolts are in flight.
inline Vec2 dodge(const State& s,const Player& p,Vec2 tangent) {
    for(int j=0;j<s.hazardCount;++j) {
        const auto& h=s.hazards[j];
        if(!h.hostile || h.phase>=1.f)continue;
        const Vec2 delta=p.pos-h.pos;
        if(h.kind==HazardKind::Shockwave) {
            const float gap=length(delta)-h.radius*h.phase;
            if(gap>-.7f && gap<1.65f)return -normalized(delta);
        } else if(h.kind==HazardKind::Bolt) {
            const float t=dot(delta,h.vel)/std::max(.001f,lengthSq(h.vel));
            if(t>0 && t<.18f && length(delta-h.vel*t)<h.radius+.42f)
                return -normalized(h.vel);
        } else if(h.kind==HazardKind::Beam && h.phase>.78f) {
            const auto segment=h.to-h.pos;
            const float t=std::clamp(dot(delta,segment)/std::max(.001f,lengthSq(segment)),0.f,1.f);
            if(length(delta-segment*t)<h.radius+.5f) {
                auto escape=side(normalized(segment));
                return dot(escape,delta)<0 ? -escape : escape;
            }
        } else if(h.kind==HazardKind::Slam && h.phase>.81f && length(delta)<h.radius+.45f) {
            // Save the dash for the expanding ring if we can walk clear
            // of the boss's initial Arc impact.
            if(h.element==Element::Arc && s.depth>1 && p.diver==Diver::Vesper && h.phase<.93f)continue;
            return lengthSq(delta)>.09f ? normalized(delta) : tangent;
        }
    }
    return {};
}

inline void evade(const State& s,const Map& map,const Player& p,Vec2 tangent,Input& in) {
    if(p.invuln<=0 && p.dashCd<=0) {
        auto away=dodge(s,p,tangent);
        if(lengthSq(away)>.5f) {
            // A wall can turn a dodge into a stationary roll.
            if(!map.clearSegment(p.pos,p.pos+away*1.65f,.38f)) {
                const auto turn=side(away);
                for(auto option:{-away,turn,-turn})
                    if(map.clearSegment(p.pos,p.pos+option*1.65f,.38f)){away=option;break;}
            }
            in.dash=true;in.move=away;
            in.cast=in.ultimate=false;
            return;
        }
    }
    if(in.dash || in.ultimate)return;
    // Leave persistent hostile ground even when the dash is recharging.
    for(int j=0;j<s.hazardCount;++j) {
        const auto& h=s.hazards[j];
        if(!h.hostile || h.kind!=HazardKind::Pool || h.phase>=1)continue;
        const Vec2 delta=p.pos-h.pos;
        if(length(delta)<h.radius+.45f) {
            in.move=lengthSq(delta)>.09f ? normalized(delta) : tangent;
            return;
        }
    }
}

inline Input operate(const State& s,const Map& map,int slot) {
    const Player& p=s.players[slot];
    Input in{};
    const bool rifle=p.diver==Diver::Sable;
    if(s.phase==RunPhase::Choice) {
        if(!p.choosing)return in;
        // The sector heal is already included. A full refill matters most
        // when hurt or before the harder fights in later districts.
        if(p.hp<p.maxHp*.65f || s.depth>=5) {
            for(auto boon:{Boon::Carapace,Boon::Reclaim})
                for(std::int8_t i=0;i<3;++i)if(p.choices[i]==boon){in.choice=i;return in;}
        }
        constexpr Boon rail[]{Boon::Adrenaline,Boon::Teeth,Boon::LightningRod,Boon::HighVoltage,Boon::Reclaim};
        constexpr Boon hammer[]{Boon::Aftershock,Boon::Adrenaline,Boon::Teeth,Boon::Counterpulse,Boon::Reclaim};
        constexpr Boon blade[]{Boon::Adrenaline,Boon::Teeth,Boon::Aftershock,Boon::HighVoltage,Boon::Reclaim};
        for(auto boon:rifle?rail:p.diver==Diver::Rook?hammer:blade)
            for(std::int8_t i=0;i<3;++i)if(p.choices[i]==boon){in.choice=i;return in;}
        in.choice=0;
        return in;
    }
    if(s.phase==RunPhase::Travel) {
        in=travel(map,p,s.room);
        in.interact=s.tick%12==0;
        return in;
    }
    if(s.phase!=RunPhase::Combat)return in;
    in.interact=s.tick%12==0;
    const Vec2 centre=map.rooms[s.room].center;

    // Nearby melee takes precedence. Interrupt a shooter lining up a burst
    // or a beam when it is almost as close. Use a route for hidden enemies.
    int target=-1,hidden=-1,pack=0;
    float best=1e5f,detour=best;
    Sight visible{};
    for(int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if(e.hp<=0)continue;
        const float d=dist(e.pos,p.pos)-e.radius;
        visible[i]=map.clearSegment(p.pos,e.pos);
        if(!visible[i]) {
            if(d<detour){hidden=i;detour=d;}
            continue;
        }
        if(d<5.f)++pack;
        const bool shooting=e.kind==EnemyKind::Gunner || e.kind==EnemyKind::Drone;
        const bool rushing=e.kind==EnemyKind::Raider || e.kind==EnemyKind::Breaker;
        const float threat=e.action!=EnemyAction::Windup ? 0.f : shooting ? 1.25f : rushing ? .75f : 0.f;
        if(d-threat<best){target=i;best=d-threat;}
    }
    const bool skywire=rifle && p.castingUltimate && !p.altUltimate();
    if(target<0) {
        if(hidden>=0) {
            in.move=approach(map.pathWaypoint(p.pos,s.enemies[hidden].pos)-p.pos);
            in.aim=skywire ? p.yaw : yaw(in.move);
        } else in.aim=p.yaw;
        evade(s,map,p,side(dir(p.yaw)),in);
        return in;
    }
    const auto& foe=s.enemies[target];
    const float gap=dist(foe.pos,p.pos)-foe.radius;
    const Vec2 to=normalized(foe.pos-p.pos);
    const Vec2 across=side(to)*((slot&1)?-1.f:1.f);
    const bool ready=p.castCd<=0 && p.energy>=diverCastCost(p.diver);
    const bool injured=p.hp<p.maxHp*.72f;
    in.aim=yaw(to);
    in.element=injured ? 2 : std::int8_t((s.room+s.wave+slot+int(rifle))%3);
    const bool bossWindup=s.depth>1 && p.diver==Diver::Vesper && foe.kind==EnemyKind::Boss &&
                          foe.action==EnemyAction::Windup && gap<4.5f;
    if(rifle) {
        // Scatter loses four metres on its primary only. Get close enough
        // for the outer pellets to catch the same body, then plant a trap
        // under a pursuing pack as we slide away.
        const float reach=p.reach-(p.alternate?4.f:0.f);
        const float standoff=p.alternate ? 2.65f : 5.6f;
        const bool charge=p.charge==3 || (p.charge>=2 && (pack>=3 || heavy(foe.kind)));
        in.cast=ready && charge && gap<=p.reach+1.35f;
        in.attack=gap<=reach;
        const bool lance=!p.castingUltimate && (in.cast || p.action==Action::Cast);
        const bool pierce=p.action==Action::Attack?p.combo==2:p.chain>0 && p.combo==1;
        // The host marks the windup. An ordinary lance can also start at
        // zero meter. Hold Skywire's chosen lane through its release.
        if(skywire)in.aim=p.yaw;
        else if(lance || pierce)
            in.aim=yaw(lineOfFire(s,p,visible,to,lance?p.reach+2.f:reach,lance?.54f+.15f*p.charge:.38f).axis);
        // With a thin sightline around cover, backing up as soon as a
        // target appears can hide it again before the shot leaves the rail.
        const bool sparse=s.remaining<=3 && foe.kind!=EnemyKind::Boss;
        const bool closeIn=gap>standoff+2.4f || (sparse && !map.clearSegment(p.pos,foe.pos,.38f));
        if(closeIn)in.move=approach(map.pathWaypoint(p.pos,foe.pos)-p.pos);
        else {
            const Vec2 leash=centre-p.pos;
            const float pull=std::clamp((length(leash)-map.rooms[s.room].radius*.72f)*.45f,0.f,.9f);
            const float radial=std::clamp((gap-standoff)*.42f,-.94f,.82f);
            // Brace on the finisher when chasing a straggler with stale aim.
            const bool brace=p.combo==1 || (p.combo==2 && p.phase<.4f);
            const float speed=sparse ? (brace ? .08f : .30f) : .65f;
            const auto orbit=sparse && (s.tick/90)%2 ? -across : across;
            const float strafe=map.clearSegment(p.pos,p.pos+orbit*1.6f,.38f) ? speed : -speed;
            in.move=to*radial+orbit*strafe+normalized(leash)*pull;
        }
        if(!closeIn && p.dashCd<=0 && gap<(p.altMobility()?1.9f:1.55f) && p.action!=Action::Cast) {
            in.dash=true;
            in.move=normalized(across-to*.8f);
        }
    } else {
        const bool hammer=p.diver==Diver::Rook;
        if(gap>2.45f)in.move=approach(map.pathWaypoint(p.pos,foe.pos)-p.pos);
        else if(gap<.85f)in.move=-to*.7f;
        in.attack=gap<=p.reach+.2f;
        if(hammer)in.cast=ready && gap<4.5f && (p.charge==3 || (p.charge>=2 && pack>=2));
        else in.cast=ready && gap<6.5f && (pack>=2 || heavy(foe.kind) || gap>p.reach+1.f);
        // Keep the opening gate's camera timing. Then queue one circuit
        // per cut, even through a dash-cancelled recovery. An ordinary
        // power would reset the chain before the third contact.
        if(!hammer && (s.depth>1 || s.room>0)) {
            constexpr Element weave[]{Element::Corruption,Element::Fire,Element::Arc};
            const bool linking=p.action==Action::Attack || p.chain>TickDt;
            const int next=linking ? (p.combo+1)%3 : 0;
            if(next && in.attack)in.cast=false;
            in.element=std::int8_t(in.cast ? (injured ? Element::Corruption : Element::Arc) : weave[next]);
        }
        // Both Phase Cut and Cinder Step can cross the target. Keep
        // Phase Cut ready for an imminent boss attack.
        const bool cross=p.altMobility() && !bossWindup && gap>1.15f && gap<diverDashDistance(p.diver);
        const bool close=hammer && gap>3.95f && gap<6.2f;
        if((cross || close) && p.dashCd<=0 && !in.cast && p.action!=Action::Attack) {
            const Vec2 dash=cross ? to : normalized(to+across*.22f);
            if(map.clearSegment(p.pos,p.pos+dash*diverDashDistance(p.diver),.38f)) {
                in.move=dash;
                in.dash=true;
            }
        }
    }
    ultimate(s,p,visible,to,in);

    // Vesper's third cut locks out a dash for almost 0.4 seconds. At
    // blade range the fan can hit as soon as its bolts become visible.
    if(bossWindup && p.invuln<=0) {
        const float left=(1.f-foe.phase)*foe.duration;
        if(left<.40f) {
            in.attack=in.cast=in.ultimate=in.dash=false;
            if(foe.pattern==1 && left<.14f && p.dashCd<=0) {
                in.dash=true;
                in.move=to;
            }
            if(foe.pattern==2)in.move=-to;
        }
    }

    // Give a downed ally a hand without scattering the party at a doorway.
    for(int i=0;i<MaxPlayers;++i) {
        if(i==slot || !s.players[i].active)continue;
        const auto& ally=s.players[i];
        const Vec2 delta=p.pos-ally.pos;
        const float d=length(delta);
        if(ally.hp<=0 && d<8.f && p.hp>p.maxHp*.3f) {
            const bool assisting=d<1.75f && map.clearSegment(p.pos,ally.pos);
            in.move=assisting ? Vec2{} : approach(map.pathWaypoint(p.pos,ally.pos)-p.pos);
            in.interact=true;in.dash=false;
            break;
        }
        if(!in.dash && !in.ultimate && d<1.75f)
            in.move+=(d>.01f?delta/d:across)*(.65f*(1.75f-d));
    }
    evade(s,map,p,across,in);
    // Cross behind the boss on its marked attack. This keeps the return
    // to blade range clear of the Salt Divide's lingering pool.
    if(bossWindup && in.dash && foe.pattern==3 && gap<2.f)
        in.move=to;
    in.move=capped(in.move);
    return in;
}

} // namespace pilot_detail

// Playable captures, protocol smoke runs and regressions all use ordinary
// inputs from visible state. The session owns any post-victory transition.
inline Input autopilot(const State& s,const Map& map,int slot) {
    if(slot<0 || slot>=MaxPlayers || s.room<0 || s.room>=RoomCount)return {};
    const Player& p=s.players[slot];
    if(!p.active || p.hp<=0)return {};
    return pilot_detail::operate(s,map,slot);
}

} // namespace ml
