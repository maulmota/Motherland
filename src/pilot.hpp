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

inline Input terminal(const State& s,const Map& map,int slot,Vec2 goal) {
    const auto& p=s.players[slot];
    const Vec2 delta=goal-p.pos;
    Input in{};
    in.aim=yaw(delta);
    const auto target=interactionTarget(s,map,slot);
    if(target==Interaction::Rescue)return in;
    if(s.grid.operatorSlot!=slot+1) {
        // Leave room for guest positions rounded to 1/128 m. A press
        // spent on a nearby cache cannot transfer to the terminal.
        constexpr float margin=.02f;
        const float gap=length(delta);
        if(gap>terminalReach-margin) {
            in.move=approach(delta);
            return in;
        }
        for(int i=0;i<s.pickupCount;++i) {
            const auto& item=s.pickups[i];
            if(item.kind!=PickupKind::Cache || item.pos==goal || dist(goal,item.pos)>2*terminalReach)continue;
            if(dist(p.pos,item.pos)<gap+margin) {
                in.move=approach(delta);
                return in;
            }
            if(lengthSq(p.vel)>.01f)return in;
        }
    }
    // Brake before pressing. If delayed movement interrupts a registered
    // hold, release the spent press while slowing down for another try.
    in.interact=target==Interaction::Terminal;
    return in;
}

inline Input travel(const State& s,const Map& map,int slot,std::uint8_t siteMask) {
    const auto& p=s.players[slot];
    const int room=s.room;
    const unsigned roadBit=room>0 ? 1u<<(room-1) : 0;
    const bool open=siteOpen(s) && map.sites[room-1].radius>=4.f;
    const bool visit=open && (siteMask & roadBit);
    const bool nearby=open && lengthSq(p.pos-map.sites[room-1].center)<=terminalReach*terminalReach;
    const Vec2 goal=visit ? map.sites[room-1].center : map.rooms[room].center;
    if(visit && nearby && map.clearSegment(p.pos,goal))return terminal(s,map,slot,goal);
    Vec2 waypoint=goal;
    if(visit || (s.grid.taken & roadBit)) {
        // Both legs of a detour run off the main road. After the fight a
        // visible road marker can lead back to the previous room.
        waypoint=map.pathWaypoint(p.pos,goal);
    } else if(!map.clearSegment(p.pos,goal,.38f)) {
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
    // Keep the usual cache taps away from unrequested terminals.
    in.interact=!visit && !nearby && s.tick%12==0;
    return in;
}

using Sight=std::array<bool,MaxEnemies>;
// A visible captain ends the raid. Lose the preference behind cover or
// outside the crew's normal sight range, never the ability to fight back.
inline int visibleCaptain(const State& s,const Map& map,const Player& p) {
    if(!s.grid.raid || !s.grid.raidTarget)return -1;
    for(int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if(e.id==s.grid.raidTarget && e.hp>0 && e.action!=EnemyAction::Dead &&
           dist(p.pos,e.pos)<=16.f+e.radius && map.clearSegment(p.pos,e.pos))return i;
    }
    return -1;
}

inline bool priority(const Enemy& e) {
    return e.kind==EnemyKind::Boss || (e.kind==EnemyKind::Elite && e.hp>=80.f);
}
inline bool heavy(EnemyKind kind) {
    return kind==EnemyKind::Boss || kind==EnemyKind::Elite ||
           kind==EnemyKind::Breaker || kind==EnemyKind::Brute || kind==EnemyKind::Howitzer;
}
inline bool artillery(EnemyKind kind) {
    return kind==EnemyKind::Gunner || kind==EnemyKind::Drone ||
           kind==EnemyKind::Howitzer || kind==EnemyKind::Conduit;
}
inline bool rushing(EnemyKind kind) {
    return kind==EnemyKind::Raider || kind==EnemyKind::Breaker ||
           kind==EnemyKind::Skater || kind==EnemyKind::Leech;
}
inline bool threateningAlly(const State& s,const Player& p,const Enemy& e) {
    for(const auto& ally:s.players) {
        if(&ally==&p || !ally.active || ally.hp<=0)continue;
        if(e.action==EnemyAction::Windup && dist(e.target,ally.pos)<2.5f)return true;
        if((rushing(e.kind) || ally.hp<.5f*ally.maxHp) && dist(ally.pos,e.pos)<e.radius+2.5f)return true;
    }
    return false;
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
        shot=p.diver==Diver::Mote ? lineOfFire(s,p,visible,forward,moteBeamReach,moteBeamWidth)
             :p.diver==Diver::Rook ? lineOfFire(s,p,visible,forward,8.f,1.8f)
                                  : lineOfFire(s,p,visible,forward,16.f,.8f,1.65f);
    } else {
        // Close before spending a nova. Let the outer rank join the fight.
        const bool pull=p.altUltimate() && p.diver==Diver::Vesper;
        const Vec2 centre=pull ? p.pos+forward*2.6f : p.pos;
        const float reach=p.diver==Diver::Mote ? moteNovaRadius : p.diver==Diver::Rook ? 6.5f : pull ? 6.7f : 8.f;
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

// Spend stars where the spell lands. A pack at the far end of the sight
// matters even when there is nobody near the caster. A threatened partner
// gets Frost to interrupt a pursuit and set up the next shattering hit.
inline void staff(const State& s,const Map& map,const Player& p,const Enemy& target,
                  const Sight& visible,Vec2 axis,bool ready,bool recovery,Input& in) {
    in.attack=in.cast=false;
    if(p.castingUltimate) {
        if(!p.altUltimate())in.aim=yaw(lineOfFire(s,p,visible,axis,moteBeamReach,moteBeamWidth).axis);
        return;
    }
    const float gap=dist(p.pos,target.pos)-target.radius;
    const bool protect=threateningAlly(s,p,target);
    bool nearby=false;
    for(int i=0;i<s.enemyCount && !nearby;++i) {
        const auto& e=s.enemies[i];
        if(&e!=&target && visible[i] && dist(e.pos,target.pos)<=moteCastRadius(p.charge)+e.radius &&
           map.clearSegment(target.pos,e.pos))nearby=true;
    }
    const bool fullVolley=s.remaining>=12 && !protect;
    const bool spend=p.charge==3 || (!fullVolley && p.charge>=2 && (nearby || protect || heavy(target.kind)));
    in.cast=(ready || recovery) && p.castCd<=0 && p.energy>=diverCastCost(p.diver) && spend && gap<=p.reach;
    in.attack=!in.cast && ready && gap<=moteReach(p.reach,p.alternate);
    // Stack chill against isolated targets. Prism splits through a group
    // while building stars, then Gravity collects it in the charged field.
    in.element=std::int8_t(protect || !nearby ? Element::Arc :
                           in.cast ? Element::Fire : Element::Corruption);
}

// A blink has one landing point. A walking caster can still steer through
// a gap. Compare both with the warnings at impact, accounting for movement
// during a spell and for bolts travelling towards the caster.
inline float crossingRisk(const Hazard& h,const Player& p,Vec2 from,Vec2 velocity,bool& danger) {
    if(!h.hostile || h.phase>=1.f || h.duration<=0)return 0;
    float time=(1.f-h.phase)*h.duration;
    const Vec2 d=from-h.pos;
    float margin;
    if(h.kind==HazardKind::Bolt) {
        const Vec2 relative=h.vel-velocity;
        time=std::clamp(dot(d,relative)/std::max(.01f,lengthSq(relative)),0.f,time);
        margin=length(d-relative*time)-h.radius-.44f;
    } else if(h.kind==HazardKind::Shockwave) {
        if(length(d)-h.radius*h.phase<-.8f)return 0;
        time=std::min(.35f,time);
        margin=length(d+velocity*time)-h.radius*(h.phase+time/h.duration)-.8f;
    } else {
        if(h.kind==HazardKind::Pool)time=.25f;
        Vec2 next=d+velocity*time;
        if(h.kind==HazardKind::Beam) {
            const Vec2 line=h.to-h.pos;
            next-=line*std::clamp(dot(next,line)/std::max(.01f,lengthSq(line)),0.f,1.f);
        }
        margin=length(next)-h.radius-.44f;
    }
    if(time>=.58f || time<p.invuln)return 0;
    if(time<.46f && margin<.58f)danger=true;
    return std::max(0.f,.42f-margin)*(time<.32f?36.f:12.f);
}

// In a crowd the nearest pursuer can change every tick. Prefer a continuous
// escape route clear of the whole pack. In large fights a brawler still
// needs a target in reach when the next hit lands. Gunners can pull back.
inline bool needsEscapeRoute(const State& s,const Player& p,int pack) {
    return p.diver==Diver::Mote || (s.difficulty>=Difficulty::Insane && pack>=4);
}
inline void kite(const State& s,const Map& map,const Player& p,const Sight& visible,Input& in,
                 const Player* leader=nullptr) {
    if(s.difficulty<Difficulty::Onslaught || s.grid.raid || blackoutLive(s))return;
    const bool melee=p.diver==Diver::Rook || p.diver==Diver::Vesper;
    float gap=99.f;
    for(int j=0;j<s.enemyCount;++j)if(visible[j]) {
        const auto& e=s.enemies[j];
        gap=std::min(gap,dist(p.pos,e.pos)-e.radius);
    }
    if(gap>=(s.hazardCount?6.5f:5.f) && !in.dash)return;
    const Vec2 prior=normalized(p.vel),start=in.move;
    const float speed=diverWalk(p.diver)*(p.action==Action::Cast ? diverSteerCast(p.diver)
                                         : diverSteerAttack(p.diver,p.combo,p.phase));
    float best=-1e8f;
    bool unsafe=false;
    for(int i=0;i<16;++i) {
        const Vec2 axis=dir(i*.392699f);
        const Vec2 dest=p.pos+axis*(in.dash ? diverDashDistance(p.diver) : 2.35f);
        if(!map.clearSegment(p.pos,dest,.4f))continue;
        float score=dot(prior,axis)+dot(axis,start)*.35f;
        if(leader)score-=std::max(0.f,dist(leader->pos,dest)-7.f)*3.f;
        float nearest=6.f;
        for(int j=0;j<s.enemyCount;++j)if(visible[j]) {
            const auto& e=s.enemies[j];
            const float space=dist(dest,e.pos)-e.radius;
            nearest=std::min(space,nearest);
            score-=std::max(0.f,4.f-space)*.27f;
        }
        bool danger=false;
        for(int j=0;j<s.hazardCount;++j)
            score-=crossingRisk(s.hazards[j],p,in.dash?dest:p.pos,axis*speed,danger);
        score+=nearest*1.6f;
        if(melee)score-=std::max(0.f,nearest-2.3f)*4.f;
        if(score>best){best=score;in.move=axis;unsafe=danger;}
    }
    // Keep moving at full speed through a warning. Once clear, a close
    // Frost burst immobilizes pursuers that survive the blast.
    if(unsafe && p.invuln<.25f && p.shield<12.f)in.cast=in.ultimate=false;
    if(p.diver==Diver::Mote && in.cast && gap<3.f)in.element=std::int8_t(Element::Arc);
}

// Use the displayed warnings. A drone beam and a rush landing have a finite
// footprint. A gunner's fan can be crossed once the bolts are in flight.
inline Vec2 dodge(const State& s,const Player& p,Vec2 tangent,Vec2 path={}) {
    for(int j=0;j<s.hazardCount;++j) {
        const auto& h=s.hazards[j];
        if(!h.hostile || h.phase>=1.f)continue;
        const Vec2 delta=p.pos-h.pos;
        // A relay runner commits to a line across the arena. Look one
        // input delay ahead for impacts and beam crossings on that line.
        const float remaining=(1.f-h.phase)*h.duration;
        const bool crossing=lengthSq(path)>.01f && remaining<.33f;
        if(h.kind==HazardKind::Shockwave) {
            const float gap=length(delta)-h.radius*h.phase;
            if(gap>-.7f && gap<1.65f)return -normalized(delta);
        } else if(h.kind==HazardKind::Bolt) {
            const float t=dot(delta,h.vel)/std::max(.001f,lengthSq(h.vel));
            if(t>0 && t<.18f && length(delta-h.vel*t)<h.radius+.42f)
                return -normalized(h.vel);
        } else if(h.kind==HazardKind::Beam && (h.phase>.78f || crossing)) {
            const auto segment=h.to-h.pos;
            const auto next=crossing ? delta+path*(remaining*diverWalk(p.diver)) : delta;
            const float t=std::clamp(dot(next,segment)/std::max(.001f,lengthSq(segment)),0.f,1.f);
            if(length(next-segment*t)<h.radius+.5f) {
                auto escape=side(normalized(segment));
                return dot(escape,delta)<0 ? -escape : escape;
            }
        } else if(h.kind==HazardKind::Slam && (h.phase>.81f || crossing) && length(delta)<h.radius+.45f) {
            // Save the dash for the expanding ring if we can walk clear
            // of the boss's initial Arc impact.
            if(h.element==Element::Arc && s.depth>1 && p.diver==Diver::Vesper && h.phase<.93f)continue;
            return lengthSq(delta)>.09f ? normalized(delta) : tangent;
        }
    }
    return {};
}

inline void evade(const State& s,const Map& map,const Player& p,Vec2 tangent,Input& in,Vec2 path={}) {
    if(p.invuln<=0 && p.dashCd<=0) {
        auto away=dodge(s,p,tangent,path);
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

// Estimate when each runner can cut each remaining relay. Solve both
// assignments together so even identical approaches split the party.
// A dash already crossing its ring has first claim until the cut lands.
inline int relayAssignment(const State& s,const Map& map,int slot) {
    // Keep the nearest healthy rescuer on the ordinary assist controls.
    bool helping[MaxPlayers]{};
    for(const auto& q:s.players)if(q.active && q.hp<=0) {
        int helper=-1;
        float nearest=8.f;
        for(int i=0;i<MaxPlayers;++i) {
            const auto& p=s.players[i];
            if(!p.active || p.hp<=p.maxHp*.3f)continue;
            const float d=dist(p.pos,q.pos);
            if(d<nearest){helper=i;nearest=d;}
        }
        if(helper>=0)helping[helper]=true;
    }

    float cost[MaxPlayers][2]{};
    int seats[MaxPlayers]{}, count=0;
    for(int i=0;i<MaxPlayers;++i) {
        const auto& p=s.players[i];
        if(!p.active || p.hp<=0 || helping[i])continue;
        seats[count++]=i;
        for(int n=0;n<2;++n) {
            const Vec2 delta=relayPoint(map,n)-p.pos;
            const float gap=length(delta);
            const float reach=diverDashDistance(p.diver);
            cost[i][n]=std::max(p.dashCd,(gap-reach-.8f)/diverWalk(p.diver))+.025f*gap;
            if(p.action==Action::Dash) {
                const Vec2 axis=dir(p.yaw);
                const float remaining=p.diver==Diver::Mote ? (p.phase<moteBlinkPhase?reach:0.f)
                                                            : reach*(1-p.phase)*(1-p.phase);
                const float along=std::clamp(dot(axis,delta),0.f,remaining);
                if(length(delta-axis*along)<relayRadius)cost[i][n]=-1.f;
            }
        }
    }
    int target=-1;
    float best=1.e6f;
    for(int a=0;a<count;++a) {
        const int i=seats[a];
        if(count==1 || s.grid.relays) {
            for(int n=0;n<2;++n)if(!(s.grid.relays&(1u<<n)) && cost[i][n]<best) {
                best=cost[i][n];
                target=i==slot ? n : -1;
            }
        } else for(int b=0;b<count;++b) {
            const int j=seats[b];
            if(i==j || cost[i][0]+cost[j][1]>=best)continue;
            best=cost[i][0]+cost[j][1];
            target=i==slot ? 0 : j==slot ? 1 : -1;
        }
    }
    return target;
}

inline bool runRelay(const State& s,const Map& map,int slot,Input& in) {
    const Enemy* guardian=nullptr;
    for(int i=0;i<s.enemyCount;++i)
        if(s.enemies[i].kind==EnemyKind::Boss && s.enemies[i].hp>0)guardian=&s.enemies[i];
    if(!guardian)return false;
    const int n=relayAssignment(s,map,slot);
    if(n<0)return false;
    const auto& p=s.players[slot];
    const Vec2 node=relayPoint(map,n);
    const Vec2 delta=node-p.pos;
    const float gap=length(delta), reach=diverDashDistance(p.diver);
    const Vec2 axis=normalized(delta);
    // Once inside the ring, dash back towards the other flank. Leave
    // space for input delay at the far edge and check the full landing.
    if(p.action!=Action::Dash && p.dashCd<=0 && gap<=reach+relayRadius-.45f) {
        const auto course=gap<relayRadius-.4f ? normalized(map.rooms.back().center-p.pos) : axis;
        if(map.clearSegment(p.pos,p.pos+course*reach,.38f) && map.clearSegment(p.pos,node)) {
            in.aim=yaw(course);
            in.move=course;
            in.dash=true;
            return true;
        }
    }

    // Walking straight across the Choir stalls against its body. Skirt
    // the nearer flank while recharging, then cut straight through it.
    Vec2 waypoint=map.pathWaypoint(p.pos,node);
    const auto across=side(axis);
    const auto body=guardian->pos-p.pos;
    const float width=guardian->radius+.85f;
    const float lateral=dot(body,across);
    if(waypoint==node && dot(body,axis)>0 && dot(body,axis)<gap && std::abs(lateral)<width) {
        const Vec2 flank=guardian->pos+across*(lateral>0 ? -width : width);
        if(map.clearSegment(p.pos,flank,.38f))waypoint=flank;
    }
    in.move=approach(waypoint-p.pos);
    in.aim=yaw(in.move);
    evade(s,map,p,across,in,in.move);
    if(in.dash && !map.clearSegment(p.pos,p.pos+in.move*reach,.38f)) {
        in.move=approach(waypoint-p.pos);
        in.dash=false;
    }
    return true;
}

// Draw the guardian's phase-break shot through a live relay. Once the
// warning is painted on the floor its direction can no longer change.
inline void bait(const State& s,const Map& map,int slot,Input& in) {
    const auto& p=s.players[slot];
    const Enemy* boss=nullptr;
    for(int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if(e.kind==EnemyKind::Boss && e.hp>0)boss=&e;
    }
    if(!boss || !map.clearSegment(p.pos,boss->pos))return;
    const auto& b=*boss;
    // Let a wounded team use the regular rescue and attack controls.
    // A live shot still warrants a sidestep during the finishing blows.
    int crew=0;
    bool finish=b.hp<=b.maxHp*.10f;
    for(const auto& q:s.players)if(q.active) {
        ++crew;
        if(q.hp<=q.maxHp*.4f)finish=true;
    }
    for(int i=0;i<s.hazardCount;++i) {
        const auto& h=s.hazards[i];
        if(h.phase>=1 || !isRelayBeam(h))continue;
        const Vec2 span=h.to-h.pos, offset=p.pos-h.pos;
        const float t=std::clamp(dot(span,offset)/std::max(.001f,lengthSq(span)),0.f,1.f);
        const float gap=length(offset-span*t);
        if(gap<1.8f) {
            Vec2 exit=side(normalized(span));
            if(dot(exit,offset)<0)exit=-exit;
            if(!map.clearSegment(p.pos,p.pos+exit*2.f,.38f))exit=-exit;
            in.move=exit;
            in.dash=h.phase>.70f && gap<h.radius+.5f && p.dashCd<=0;
            in.attack=in.cast=in.ultimate=false;
        } else if(!finish && (b.stage==2 || relayThreatened(s,map,0) || relayThreatened(s,map,1))) {
            // Don't finish the guardian before the shot makes contact.
            in.move={};
            in.attack=in.cast=in.ultimate=in.dash=false;
        }
        return;
    }
    if(finish || (b.stage==0 && b.hp>b.maxHp*.84f))return;
    if(b.action==EnemyAction::Windup && in.dash)return;

    // Put the diver with the shortest approach just inside the others.
    // Check who the guardian would actually aim at before opening fire.
    int runner=-1,nearest=-1;
    Vec2 mark{},node{};
    float best=1.e5f,close=13.5f;
    for(int i=0;i<MaxPlayers;++i) {
        const auto& q=s.players[i];
        if(!q.active || !map.clearSegment(b.pos,q.pos,.05f))continue;
        const float d=dist(q.pos,b.pos);
        if(d<close){close=d;nearest=i;}
        // A lone ranged diver can keep distance without losing the aim.
        const float offset=crew==1 && diverRanged(q.diver) ? 4.5f : 1.f;
        for(int n=0;n<2;++n) {
            if(s.grid.relays&(1u<<n))continue;
            const Vec2 ring=relayPoint(map,n);
            const Vec2 spot=b.pos+normalized(ring-b.pos)*(b.radius+offset);
            const float cost=dist(spot,q.pos);
            if(cost>=best || dist(ring,b.pos)>14.8f || !map.clearSegment(b.pos,ring))continue;
            best=cost;
            mark=spot;
            node=ring;
            runner=i;
        }
    }
    if(runner<0 || nearest<0)return;
    const Vec2 axis=normalized(s.players[nearest].pos-b.pos);
    const Vec2 ray=node-b.pos;
    const bool lined=length(ray-axis*std::max(0.f,dot(axis,ray)))<.75f;
    // A missed shot gets another chance after the second break. Keep
    // tapping the recovery openings so a bad angle cannot stall combat.
    const bool nearBreak=b.hp<=b.maxHp*((2-b.stage)/3.f+.13f);
    if(b.stage==2 || (nearBreak && !lined)) {
        in.cast=in.ultimate=false;
        if(!guardianVulnerable(s,b) || b.phase<.65f)in.attack=false;
    }
    const Vec2 away=normalized(p.pos-b.pos);
    in.dash=false;
    if(slot==runner) {
        const Vec2 goal=normalized(mark-b.pos);
        const float turn=dot(side(away),goal);
        if(dot(away,goal)<.45f) {
            // Circle the body. On a long approach, close at the same time.
            in.move=side(away)*(turn<0 ? -1.f : 1.f);
            if(dist(p.pos,b.pos)>7.f)in.move=capped(in.move-away);
        } else in.move=capped((mark-p.pos)*.75f);
    } else if(dist(p.pos,b.pos)<b.radius+2.15f)in.move=away;
    evade(s,map,p,side(away),in);
}

inline Input operate(const State& s,const Map& map,int slot,std::uint8_t siteMask) {
    const Player& p=s.players[slot];
    Input in{};
    const bool rifle=p.diver==Diver::Sable, mage=p.diver==Diver::Mote;
    if(s.phase==RunPhase::Choice) {
        if(!p.choosing)return in;
        // The sector heal is already included. Extra life matters most
        // when hurt or before the harder fights in later districts.
        if(p.hp<p.maxHp*.65f || s.depth>=5) {
            for(auto boon:{Boon::Carapace,Boon::Reclaim})
                for(std::int8_t i=0;i<3;++i)if(p.choices[i]==boon && !boonMaxed(p,boon)){in.choice=i;return in;}
        }
        constexpr Boon rail[]{Boon::Adrenaline,Boon::Teeth,Boon::LightningRod,Boon::HighVoltage,Boon::Reclaim};
        constexpr Boon orrery[]{Boon::HighVoltage,Boon::Adrenaline,Boon::HeatSink,Boon::Teeth,Boon::Reclaim};
        constexpr Boon hammer[]{Boon::Aftershock,Boon::Adrenaline,Boon::Teeth,Boon::Counterpulse,Boon::Reclaim};
        constexpr Boon blade[]{Boon::Adrenaline,Boon::Teeth,Boon::Aftershock,Boon::HighVoltage,Boon::Reclaim};
        for(auto boon:mage?orrery:rifle?rail:p.diver==Diver::Rook?hammer:blade)
            for(std::int8_t i=0;i<3;++i)if(p.choices[i]==boon && !boonMaxed(p,boon)){in.choice=i;return in;}
        in.choice=0;
        for(std::int8_t i=0;i<3;++i)
            if(!boonMaxed(p,p.choices[i])){in.choice=i;break;}
        return in;
    }
    if(s.phase==RunPhase::Travel)return travel(s,map,slot,siteMask);
    if(s.phase!=RunPhase::Combat)return in;
    if(blackoutLive(s) && s.grid.relays!=3 && !beamCircuit(s) && runRelay(s,map,slot,in))return in;
    in.interact=s.tick%12==0;
    // Another seat may have started the raid, regardless of our route.
    const bool raid=s.grid.raid && s.room>0;
    const Room& arena=raid ? map.sites[s.room-1] : map.rooms[s.room];
    const bool survival=raid && raidKind(s,s.room-1)==RaidKind::Survival;
    const int captain=visibleCaptain(s,map,p);

    // Nearby melee takes precedence. Interrupt a shooter lining up a burst
    // or a beam when it is almost as close. Use a route for hidden enemies.
    int target=-1,hidden=-1,pack=0;
    float best=1e5f,detour=best;
    Sight visible{};
    for(int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if(e.hp<=0 || e.action==EnemyAction::Dead || (captain>=0 && i!=captain))continue;
        const float d=dist(e.pos,p.pos)-e.radius;
        if(survival && d>p.reach && dist(e.pos,arena.center)>raidReach(arena))continue;
        visible[i]=map.clearSegment(p.pos,e.pos);
        if(!visible[i]) {
            if(!survival && d<detour){hidden=i;detour=d;}
            continue;
        }
        if(d<5.f)++pack;
        float threat=e.action!=EnemyAction::Windup ? 0.f : artillery(e.kind) ? 1.25f : rushing(e.kind) ? .75f : 0.f;
        if(mage && d<=p.reach && threateningAlly(s,p,e))threat+=2.5f;
        if(d-threat<best){target=i;best=d-threat;}
    }
    const bool skywire=rifle && p.castingUltimate && !p.altUltimate();
    if(target<0) {
        if(hidden>=0 || (raid && dist(p.pos,arena.center)>arena.radius)) {
            const Vec2 goal=hidden>=0 ? s.enemies[hidden].pos : arena.center;
            in.move=approach(map.pathWaypoint(p.pos,goal)-p.pos);
            in.aim=skywire || (mage && p.action==Action::Cast) ? p.yaw : yaw(in.move);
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
                          foe.bossForm!=BossForm::Whiteout && foe.bossForm!=BossForm::Maelstrom &&
                          foe.action==EnemyAction::Windup && gap<4.5f;
    if(rifle || mage) {
        const float standoff=mage ? (p.alternate ? 3.9f : 5.35f) : p.alternate ? 2.65f : 5.6f;
        if(mage)staff(s,map,p,foe,visible,to,true,false,in);
        else {
            // Scatter loses four metres on its primary only. Get close enough
            // for the outer pellets to catch the same body, then plant a trap
            // under a pursuing pack as we slide away.
            const float reach=p.reach-(p.alternate?4.f:0.f);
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
        }
        // With a thin sightline around cover, backing up as soon as a
        // target appears can hide it again before the shot leaves the rail.
        const bool sparse=s.remaining<=3 && foe.kind!=EnemyKind::Boss;
        const bool closeIn=gap>standoff+2.4f || (sparse && !map.clearSegment(p.pos,foe.pos,.38f));
        if(closeIn)in.move=approach(map.pathWaypoint(p.pos,foe.pos)-p.pos);
        else {
            const Vec2 leash=arena.center-p.pos;
            const float pull=std::clamp((length(leash)-arena.radius*.72f)*.45f,0.f,.9f);
            const float radial=std::clamp((gap-standoff)*.42f,-.94f,.82f);
            // Brace on the finisher when chasing a straggler with stale aim.
            const bool brace=p.combo==1 || (p.combo==2 && p.phase<.4f);
            const float speed=sparse ? (brace ? .08f : .30f) : .65f;
            const auto orbit=sparse && (s.tick/90)%2 ? -across : across;
            const float strafe=map.clearSegment(p.pos,p.pos+orbit*1.6f,.38f) ? speed : -speed;
            in.move=to*radial+orbit*strafe+normalized(leash)*pull;
        }
        if(!closeIn && p.dashCd<=0 && gap<(p.altMobility()?1.9f:1.55f) && p.action!=Action::Cast && !(mage&&in.cast)) {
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
        if(!hammer && (s.depth>1 || s.room>0 || s.difficulty>=Difficulty::Insane)) {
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

    // Leave room for delayed steering at the edge of the hold. When the
    // clock stops, break off even an in-range attack to run back inside.
    if(survival) {
        const bool paused=!raidOccupied(s,map);
        const float step=in.dash ? diverDashDistance(p.diver) : 1.5f;
        if(paused || dist(p.pos+capped(in.move)*step,arena.center)>raidReach(arena)) {
            in.move=approach(map.pathWaypoint(p.pos,arena.center)-p.pos);
            in.dash=false;
            if(paused)in.attack=in.cast=in.ultimate=false;
        }
    }

    // Give a downed ally a hand without scattering the party at a doorway.
    bool rescuing=false;
    for(int i=0;i<MaxPlayers;++i) {
        if(i==slot || !s.players[i].active)continue;
        const auto& ally=s.players[i];
        const Vec2 delta=p.pos-ally.pos;
        const float d=length(delta);
        if(ally.hp<=0 && d<8.f && p.hp>p.maxHp*.3f) {
            const bool assisting=d<1.75f && map.clearSegment(p.pos,ally.pos);
            in.move=assisting ? Vec2{} : approach(map.pathWaypoint(p.pos,ally.pos)-p.pos);
            in.interact=true;in.dash=false;rescuing=true;
            break;
        }
        if(!in.dash && !in.ultimate && d<1.75f)
            in.move+=(d>.01f?delta/d:across)*(.65f*(1.75f-d));
    }
    evade(s,map,p,across,in);
    if(!rescuing && needsEscapeRoute(s,p,pack))kite(s,map,p,visible,in);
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
// Bits 0..3 request the detours on the roads to rooms 1..4 respectively.
inline Input autopilot(const State& s,const Map& map,int slot,std::uint8_t siteMask=0) {
    if(slot<0 || slot>=MaxPlayers || s.room<0 || s.room>=RoomCount)return {};
    const Player& p=s.players[slot];
    if(!p.active || p.hp<=0)return {};
    auto in=pilot_detail::operate(s,map,slot,siteMask);
    if(blackoutLive(s) && beamCircuit(s) && s.grid.relays!=3)pilot_detail::bait(s,map,slot,in);
    return in;
}

} // namespace ml
