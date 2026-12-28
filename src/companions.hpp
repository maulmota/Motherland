#pragma once
#include "pilot.hpp"

namespace ml {
namespace companion_detail {

using pilot_detail::approach;
using pilot_detail::capped;
using pilot_detail::side;

inline bool bot(const State& s,int seat) {
    return unsigned(seat)<MaxPlayers && (s.bots&(1u<<seat));
}
inline bool up(const Player& p) {
    return p.active && p.hp>0 && p.action!=Action::Down;
}
inline bool human(const State& s,int seat) {
    return unsigned(seat)<MaxPlayers && !bot(s,seat) && up(s.players[seat]);
}
inline bool freeHands(const Player& p) {
    return p.action==Action::Idle || p.action==Action::Run;
}

// Assign one runner per casualty. A teammate across a wall can be closer
// in metres than the one already kneeling beside the diver. All seats make
// the same assignment from the same snapshot, including after a disconnect.
inline int rescueTarget(const State& s,const Map& map,int slot,int lead) {
    unsigned available=s.bots, assigned=0;
    for(int pass=0;pass<MaxPlayers;++pass) {
        int runner=-1,target=-1;
        float best=1.e5f;
        for(int j=0;j<MaxPlayers;++j) {
            const auto& q=s.players[j];
            if(!q.active || q.action!=Action::Down || q.hp>0 || (assigned&(1u<<j)))continue;
            // Only tend a fallen companion within the human's formation.
            const bool ally=bot(s,j);
            if(ally && (lead<0 || dist(q.pos,s.players[lead].pos)>6.f))continue;
            for(int i=0;i<MaxPlayers;++i) {
                const auto& p=s.players[i];
                if(!(available&(1u<<i)) || !up(p))continue;
                const float gap=dist(p.pos,q.pos);
                if(ally && (gap>5.f || p.hp<.35f*p.maxHp))continue;
                const bool clear=map.clearSegment(p.pos,q.pos);
                const float cost=(ally?200.f:0.f)+gap/diverWalk(p.diver)+
                                 (!clear?1.4f:gap<2.5f?-1.f:0.f);
                if(cost<best){best=cost;runner=i;target=j;}
            }
        }
        if(runner<0)break;
        if(runner==slot)return target;
        assigned|=1u<<target;
        available&=~(1u<<runner);
    }
    return -1;
}

inline Input rescue(const State& s,const Map& map,int slot,int target) {
    const auto& p=s.players[slot];
    const auto goal=s.players[target].pos;
    Input in{};
    in.aim=p.action==Action::Cast ? p.yaw : yaw(goal-p.pos);
    // readUse runs after locomotion. Brake before pressing so that a lunge
    // cannot turn a rescue into a cache tap on the far side of the body.
    if(dist(p.pos,goal)<2.05f && map.clearSegment(p.pos,goal)) {
        in.interact=freeHands(p) && interactionTarget(s,map,slot)==Interaction::Rescue;
    } else in.move=approach(map.pathWaypoint(p.pos,goal)-p.pos);
    return in;
}

inline Vec2 spacing(const State& s,int slot,bool standby=false) {
    Vec2 push{};
    for(int i=0;i<MaxPlayers;++i) {
        const auto& q=s.players[i];
        if(i==slot || !q.active || (!standby && !up(q)))continue;
        const Vec2 out=s.players[slot].pos-q.pos;
        const float d=length(out), room=standby?3.5f:bot(s,i)?1.65f:2.f;
        if(d>=room)continue;
        // Exact overlap is common at a join. Give even identical kits
        // distinct exits before they have taken their first step.
        const auto axis=d>.01f ? out/d : dir(slot*2.4f);
        push+=axis*((room-d)*.7f);
    }
    return capped(push);
}

// A road call is a suggestion. Wait for a real operator, then send just
// one extra pair of hands. Leave the final tick to the operator in case
// they change their mind. The host decides the charge rate for this crew.
inline bool assisting(const State& s,const Map& map,int slot) {
    const int owner=int(s.grid.operatorSlot)-1;
    if(!siteOpen(s) || !s.grid.hold || s.grid.hold+1>=terminalHoldTicks(s) ||
       !human(s,owner) || interactionTarget(s,map,owner)!=Interaction::Terminal)return false;
    const auto panel=map.sites[s.room-1].center;
    int helper=-1;
    float best=1.e5f;
    for(int i=0;i<MaxPlayers;++i) {
        const auto& q=s.players[i];
        if(!bot(s,i) || !up(q))continue;
        const float cost=dist(q.pos,panel)+(map.clearSegment(q.pos,panel)?0.f:6.f);
        if(cost<best){best=cost;helper=i;}
    }
    return helper==slot;
}

inline Input escort(const State& s,const Map& map,int slot,int lead) {
    const auto& p=s.players[slot];
    const auto& leader=s.players[lead];
    const bool road=s.phase==RunPhase::Travel;
    const bool help=road && assisting(s,map,slot);
    const bool committed=help && s.grid.hold>=6;
    const auto anchor=help ? map.sites[s.room-1].center : leader.pos;
    const float gap=dist(p.pos,anchor);
    if(help && gap<=terminalReach && map.clearSegment(p.pos,anchor)) {
        auto in=pilot_detail::terminal(s,map,slot,anchor);
        in.interact=in.interact && committed && freeHands(p);
        return in;
    }

    // Trail actual movement, independent of aim or the gold waypoint.
    // When the captain stops, settle on the side we arrived from.
    int rank=0;
    for(int i=0;i<slot;++i)if(bot(s,i) && up(s.players[i]))++rank;
    const Vec2 forward=normalized(leader.vel);
    Vec2 goal=anchor;
    const auto& gate=map.rooms[s.room];
    const float radius=gate.radius*.85f;
    const bool entered=road && dist(leader.pos,gate.center)<radius;
    if(!help && !entered && gap<5.f && map.clearSegment(p.pos,anchor,.38f)) {
        if(lengthSq(leader.vel)>1.f) {
            const float lane=rank==0 ? -1.35f : rank==1 ? 1.35f : 0;
            goal=anchor-forward*(rank==2 ? 3.35f:1.75f)+side(forward)*lane;
        } else goal=anchor+normalized(p.pos-anchor)*std::min(2.45f,gap);
        if(!map.clearSegment(anchor,goal,.38f) || !map.clearSegment(p.pos,goal,.38f))goal=anchor;
    }
    Input in{};
    const auto waypoint=map.pathWaypoint(p.pos,goal);
    const auto path=waypoint-p.pos;
    in.move=help && waypoint==goal ? normalized(path) : approach(path);
    if(!help && !entered && gap<7.f && map.clearSegment(p.pos,anchor,.38f))
        in.move=capped(in.move+spacing(s,slot));
    if(lengthSq(in.move)<.003f)in.move={};
    in.aim=lengthSq(in.move)>0 ? yaw(in.move) : p.yaw;
    const float reach=diverDashDistance(p.diver);
    // Walk on the first registered hold. Commit a dash only after the
    // operator stays, with time to land, brake and contribute a press.
    const bool panelDash=committed && waypoint==goal && gap>reach-.85f && gap<reach+terminalReach-.12f &&
                         s.grid.hold+diverDashTime(p.diver)/TickDt+2.f<terminalHoldTicks(s);
    const bool chasing=dot(leader.vel,normalized(anchor-p.pos))>3.f;
    const bool catchUp=(!help || committed) && gap>reach+(chasing?1.55f:2.5f) && length(path)>reach+1.f;
    if(road && freeHands(p) && p.dashCd<=0 && (panelDash || catchUp) &&
       map.clearSegment(p.pos,p.pos+normalized(path)*reach,.38f)) {
        in.dash=true;in.move=normalized(path);in.aim=yaw(path);
    }

    // A trailing offset can sweep into the next gate when the captain
    // doubles back to a site. Leave braking room outside the rally circle.
    if(road && !entered && radius>0) {
        const Vec2 out=p.pos-gate.center;
        const float d=length(out);
        if(d<radius+reach+.5f)in.dash=false;
        if(d<radius+.48f) {
            const auto axis=d>.01f ? out/d : normalized(anchor-gate.center);
            in.move=capped(in.move+axis*std::max(0.f,radius+.48f-d-dot(in.move,axis)));
        }
    }
    return in;
}

struct Targets {
    pilot_detail::Sight visible{};
    int enemy{-1},pack{};
    bool urgent{};
};

// Orders carry an entity id. The host can compact the enemy list or
// replace the caller between any two decisions.
inline int focusIndex(const State& s) {
    const auto& order=s.focusOrder;
    if(!combatActive(s) || !order.target || !order.ticks ||
       order.ticks>focusTicks || !human(s,int(order.owner)-1))return -1;
    for(int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if(e.id==order.target && e.hp>0 && e.action!=EnemyAction::Dead)return i;
    }
    return -1;
}

// Rook screens the crew, Vesper flanks, Sable interrupts shooters and
// Mote controls attackers closing in on the team.
inline Targets watch(const State& s,const Map& map,int slot,int focus) {
    const auto& p=s.players[slot];
    const bool rook=p.diver==Diver::Rook, ranged=diverRanged(p.diver);
    // Apply the bounty only to target selection. It cannot wake an idle
    // crew, override a human call or extend the formation's leash.
    if(focus<0)focus=pilot_detail::visibleCaptain(s,map,p);
    const bool defend=focus<0 && s.grid.raid && raidKind(s,s.room-1)==RaidKind::Survival;
    Targets t{};
    float best=1.e5f;
    bool peeling=false;
    for(int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if(e.hp<=0 || e.action==EnemyAction::Dead)continue;
        const bool called=i==focus;
        const float gap=dist(e.pos,p.pos)-e.radius;
        if(defend && gap>p.reach) {
            const auto& site=map.sites[s.room-1];
            if(dist(e.pos,site.center)>raidReach(site))continue;
        }
        if(gap>(called?24.f:16.f) || !map.clearSegment(p.pos,e.pos))continue;
        float close=1.e5f;
        bool marked=false,covered=false,danger=false;
        for(int j=0;j<MaxPlayers;++j)if(human(s,j)) {
            const auto& h=s.players[j];
            const float range=dist(e.pos,h.pos);
            close=std::min(close,range-e.radius);
            const bool aimed=e.action==EnemyAction::Windup && dist(e.target,h.pos)<2.5f;
            marked|=aimed;
            // Make an exception for an exposed, badly wounded human
            // inside a committed strike we could actually interrupt.
            if(focus>=0 && h.hp+h.shield<h.maxHp*.30f && h.invuln<=.1f &&
               (aimed || (e.action==EnemyAction::Strike && range<e.radius+2.5f)) &&
               gap<=p.reach+3.2f && map.clearSegment(e.pos,h.pos))danger=true;
            // Leave an ordinary finishing blow in reach of a healthy
            // melee partner. A wall, windup or marked target breaks cover.
            if(ranged && !diverRanged(h.diver) && h.hp>h.maxHp*.5f &&
               range<h.reach+e.radius+.75f && e.hp<(h.diver==Diver::Rook?80.f:42.f) &&
               map.clearSegment(h.pos,e.pos))covered=true;
        }
        // Let the human choose how deep to push. Don't chase a detached
        // enemy across the arena once it has disengaged from the team.
        if(focus>=0 && !called && !danger)continue;
        if(!called && !danger && close>(rook?7.f:ranged?14.f:10.f) && !marked && gap>3.f)continue;
        const bool bounty=s.street.phase==StreetPhase::Active && e.id && e.id==s.street.target;
        const bool urgent=called || danger || marked || s.call.marks(e.id) || pilot_detail::priority(e) || bounty;
        if(covered && !urgent)continue;
        t.visible[i]=true;
        if(gap<=5.f)++t.pack;
        const bool shooter=pilot_detail::artillery(e.kind) || e.kind==EnemyKind::Hexer || e.kind==EnemyKind::Spitter;
        float cost=gap*(ranged?.5f:1.f)+close*(rook?.65f:.16f);
        if(close<3.f)cost-=rook?5.f:3.f;
        if(marked)cost-=rook?5.f:4.f;
        if(bounty)cost-=ranged?4.f:1.5f;
        if(s.call.marks(e.id))cost-=ranged?9.f:rook?1.f:5.f;
        if(p.diver==Diver::Sable && shooter)cost-=2.7f;
        if(p.diver==Diver::Sable && p.focus && p.focus==e.id && p.tempo>0)cost-=2.f;
        if(p.diver==Diver::Vesper && e.kind==EnemyKind::Warden)cost-=1.5f;
        if(p.diver==Diver::Mote && gap<=p.reach && pilot_detail::threateningAlly(s,p,e))cost-=3.f;
        if((danger && !peeling) || (danger==peeling && cost<best)) {
            best=cost;t.enemy=i;t.urgent=urgent;peeling=danger;
        }
    }
    // The rail lane scorer and directional ultimates must also honor
    // the call, even with an attractive cluster off the other shoulder.
    if(focus>=0 && t.enemy>=0){t.visible={};t.visible[t.enemy]=true;}
    return t;
}

struct Burst {
    bool reserved{};
    Input response{};
};

// A human's release invites one answer. Rank in seat order only after
// checking the actual kit, sightline and time to contact. Every companion
// sees the same winner without spending a meter or writing a reservation.
inline Burst teamBurst(const State& s,const Map& map,int slot,int lead,int focus) {
    if(s.players[slot].ultimate<100.f || s.remaining<=0)return {};
    const auto& room=s.grid.raid && s.room>0 ? map.sites[s.room-1] : map.rooms[s.room];
    const auto together=[&](const Player& a,const Player& b) {
        return dist(a.pos,b.pos)<12.f ||
               (dist(a.pos,room.center)<room.radius && dist(b.pos,room.center)<room.radius);
    };
    int owner=-1,ticks=0;
    bool preparing=false,recovering=false;
    for(int i=0;i<MaxPlayers;++i)if(human(s,i)) {
        const auto& h=s.players[i];
        if(together(h,s.players[slot])){
            const bool released=h.action==Action::Cast && h.phase>=diverCastPhase(h.diver);
            preparing|=h.castingUltimate && !released;
            recovering|=released;
        }
        if(h.linkTicks>ticks && h.linkTicks<=linkWindowTicks){owner=i;ticks=h.linkTicks;}
    }
    // A second human already winding up gets first claim on the link.
    // Mote can keep steering after release. Answer that first pulse, then
    // hold any other meters until the human's recovery has finished.
    if(preparing || owner<0 || !together(s.players[owner],s.players[slot]))return {preparing || recovering};
    Burst answer{true};
    for(int i=0;i<MaxPlayers;++i)if(bot(s,i)) {
        const auto& q=s.players[i];
        if(q.active && (q.castingUltimate || q.linkTicks>=ticks))return answer;
    }
    for(int i=0;i<MaxPlayers;++i) {
        const auto& q=s.players[i];
        if(!bot(s,i) || !up(q) || q.ultimate<100.f || !together(s.players[owner],q))continue;
        const bool recovery=q.action==Action::Attack && q.phase>=diverAttackEnd(q.diver,q.combo);
        if((!freeHands(q) && !recovery) || rescueTarget(s,map,i,lead)>=0)continue;
        const float windup=diverCastTime(q.diver)*diverCastPhase(q.diver);
        if(ticks*TickDt<windup || !map.clearSegment(s.players[owner].pos,q.pos))continue;
        const auto t=watch(s,map,i,focus);
        if(t.enemy<0)continue;
        const auto axis=normalized(s.enemies[t.enemy].pos-q.pos);
        Input shot{};
        pilot_detail::ultimate(s,q,t.visible,axis,shot);
        if(!shot.ultimate)continue;
        pilot_detail::evade(s,map,q,side(axis),shot);
        if(i==slot)answer.response=shot;
        if(shot.ultimate)break;
    }
    return answer;
}

inline Input fight(const State& s,const Map& map,int slot,int lead,int focus,bool reserved) {
    const auto& p=s.players[slot];
    const auto& leader=s.players[lead];
    Input in{};
    const bool relays=focus<0 && blackoutLive(s) && s.grid.relays!=3;
    if(relays && !beamCircuit(s) && pilot_detail::runRelay(s,map,slot,in))return in;
    const auto t=watch(s,map,slot,focus);
    if(t.enemy<0 || dist(p.pos,leader.pos)>(focus>=0?19.f:12.f)) {
        in=escort(s,map,slot,lead);
        if(focus>=0 && map.clearSegment(leader.pos,s.enemies[focus].pos))
            in.move=approach(map.pathWaypoint(p.pos,leader.pos)-p.pos);
        if(diverRanged(p.diver) && !freeHands(p))in.aim=p.yaw;
        pilot_detail::evade(s,map,p,side(dir(p.yaw)),in);
        return in;
    }
    const auto& e=s.enemies[t.enemy];
    const float gap=dist(e.pos,p.pos)-e.radius;
    const Vec2 to=lengthSq(e.pos-p.pos)>.001f ? normalized(e.pos-p.pos) : dir(p.yaw);
    const Vec2 flank=side(to)*(slot%2?-1.f:1.f);
    const bool rook=p.diver==Diver::Rook, rifle=p.diver==Diver::Sable, mage=p.diver==Diver::Mote;
    const bool hurt=p.hp<p.maxHp*.62f;
    const bool heavy=pilot_detail::heavy(e.kind);
    const float reach=p.reach-(rifle && p.alternate ? 4.f:0.f);
    const bool charged=p.charge==3 || (p.charge>=2 && (t.pack>=3 || heavy));
    const bool canCast=p.energy>=diverCastCost(p.diver) && p.castCd<=0;
    // Stagger fresh decisions across a 13-tick interval. A confirmed combo
    // or charged release gets its own cadence. Steering, sights, rescues
    // and defensive reactions still sample every simulation tick.
    const bool beat=(s.tick+s.seed+unsigned(slot)*4u)%13u<2u;
    const bool follow=p.chain>TickDt && p.chain<.30f;
    const bool contact=p.action==Action::Attack && p.phase>=diverAttackEnd(p.diver,p.combo);
    const bool ready=freeHands(p) && (beat || follow);
    in.aim=yaw(to);
    in.element=std::int8_t(hurt ? Element::Corruption : rook ? Element::Fire : Element::Arc);
    in.attack=ready && gap<=reach;

    if(rifle || mage) {
        const float keep=mage ? (p.alternate ? 3.9f : 5.35f) : p.alternate?3.f:6.f;
        if(mage)pilot_detail::staff(s,map,p,e,t.visible,to,ready,contact,in);
        else {
            // Curse the next target for the crew and reposition between
            // three-shot bursts. A charged lance and urgent saves take priority.
            if(!s.call.marks(e.id))in.element=std::int8_t(Element::Corruption);
            if(p.combo==2 && p.chain>TickDt && !t.urgent)in.attack=false;
            in.cast=(ready || contact) && canCast && charged && gap<=p.reach+1.4f;
            const bool lance=in.cast || (p.action==Action::Cast && !p.castingUltimate && p.charge);
            const bool pierce=p.action==Action::Attack ? p.combo==2 : p.chain>0 && p.combo==1;
            if(lance || pierce)
                in.aim=yaw(pilot_detail::lineOfFire(s,p,t.visible,to,lance?p.reach+2.f:reach,
                                                     lance?.54f+.15f*p.charge:.38f).axis);
        }
        if(gap>keep+2.2f || !map.clearSegment(p.pos,e.pos,.38f))
            in.move=approach(map.pathWaypoint(p.pos,e.pos)-p.pos);
        else {
            const float strafe=map.clearSegment(p.pos,p.pos+flank*1.4f,.38f)?.41f:-.41f;
            in.move=to*std::clamp((gap-keep)*.43f,-.9f,.75f)+flank*strafe;
        }
        if(ready && gap<(p.altMobility()?1.85f:1.25f) && !in.cast && p.dashCd<=0) {
            const auto exit=normalized(flank-to*.72f);
            if(map.clearSegment(p.pos,p.pos+exit*diverDashDistance(p.diver),.38f)) {
                in.dash=true;in.move=exit;
            }
        }
    } else {
        if(rook)in.cast=(ready || contact) && canCast && charged && gap<4.7f;
        else {
            // Keep the three real contact circuits intact. A power in
            // the middle of the chain would reset Vesper's weave.
            constexpr Element weave[]{Element::Corruption,Element::Fire,Element::Arc};
            const bool linking=p.action==Action::Attack || p.chain>TickDt;
            const int next=linking?(p.combo+1)%3:0;
            in.cast=ready && canCast && next==0 && gap<6.4f && (t.pack>1 || heavy || gap>reach+1.f);
            in.element=std::int8_t(in.cast ? (hurt ? Element::Corruption : Element::Arc) : weave[next]);
        }
        if(gap>2.55f) {
            const auto wing=e.pos+flank*1.4f;
            const auto goal=!rook && map.clearSegment(p.pos,wing,.38f) ? wing : e.pos;
            in.move=approach(map.pathWaypoint(p.pos,goal)-p.pos);
        } else {
            in.move=to*std::clamp((gap-(rook?1.35f:1.9f))*.52f,-.8f,.6f);
            if(!rook && gap>.7f)in.move+=flank*.32f;
        }
        const bool rush=rook && gap>4.f && gap<6.f && dist(leader.pos,e.pos)<4.5f;
        const bool cross=!rook && p.altMobility() && gap>1.4f && gap<3.8f &&
                         (e.kind==EnemyKind::Warden || t.pack>=3);
        // Cut two can cancel into a dash through the pack. The ordinary
        // chain grace then carries cut three across the Scissor pin.
        const bool pinch=!rook && installed(p,Mutation::Scissor) && p.combo==1 &&
                         (contact || (ready && follow)) && gap>1.f && gap<3.6f && t.pack>=2;
        if((pinch || (ready && (rush || cross))) && !in.cast && p.dashCd<=0 &&
           map.clearSegment(p.pos,p.pos+to*diverDashDistance(p.diver),.38f)) {
            in.move=to;in.dash=true;
        }
    }
    if(!reserved && ready && p.ultimate>=100.f)pilot_detail::ultimate(s,p,t.visible,to,in);
    if(!in.dash && !in.ultimate) {
        const auto pull=leader.pos-p.pos;
        const float limit=focus>=0?16.f:rook?5.f:(rifle || mage)?7.f:8.f;
        in.move+=normalized(pull)*std::clamp((length(pull)-limit)*.5f,0.f,1.35f);
        in.move=capped(in.move+spacing(s,slot));
    }
    pilot_detail::evade(s,map,p,flank,in);
    if(pilot_detail::needsEscapeRoute(s,p,t.pack))pilot_detail::kite(s,map,p,t.visible,in,&leader);
    if(relays && beamCircuit(s))pilot_detail::bait(s,map,slot,in);
    if(in.cast || in.dash || in.ultimate)in.attack=false;
    in.move=capped(in.move);
    return in;
}

} // namespace companion_detail

// Host only. No history shared across sessions or seats. The captain is a
// zero-based human seat, with a standing teammate as the drop-out fallback.
inline Input companionInput(const State& s,const Map& map,int slot,int captain) {
    using namespace companion_detail;
    if(!bot(s,slot) || !up(s.players[slot]) || unsigned(s.room)>=RoomCount ||
       s.phase==RunPhase::Victory || s.phase==RunPhase::Defeat)return {};
    const auto& p=s.players[slot];
    int lead=human(s,captain)?captain:-1,engaged=-1;
    for(int i=0;i<MaxPlayers;++i)if(human(s,i)) {
        const auto& h=s.players[i];
        if(lead<0)lead=i;
        if(h.action!=Action::Idle || h.chain>0 || lengthSq(h.vel)>.01f)
            if(engaged<0 || i==captain)engaged=i;
    }
    if(s.phase==RunPhase::Choice) {
        if(lead<0 || !p.choosing)return {};
        // Companions can only choose a card, never spend the party's scrap.
        Input in{};
        in.choice=pilot_detail::operate(s,map,slot,0).choice;
        for(std::int8_t i=0;i<3;++i) {
            const Boon b=p.choices[i];
            const auto* pair=pairFor(b);
            if(pair && !boonRank(p,b) && boonRank(p,pair->other(b))){in.choice=i;break;}
        }
        return in;
    }
    const int focus=focusIndex(s);
    if(focus>=0)engaged=int(s.focusOrder.owner)-1;
    const bool patrol=s.phase==RunPhase::Travel && s.remaining>0;
    if(combatActive(s) && engaged>=0)lead=engaged;
    const bool standby=combatActive(s) && engaged<0;
    const int casualty=rescueTarget(s,map,slot,standby?-1:lead);
    if(casualty>=0)return rescue(s,map,slot,casualty);
    if(lead<0) {
        Input rest{};
        rest.aim=p.yaw;
        return rest;
    }
    // Even under fire, keep a designated helper at a live terminal and
    // follow the crew through the exit instead of chasing stragglers.
    if(s.phase==RunPhase::Travel && (!patrol || s.grid.rallyTicks || assisting(s,map,slot)))
        return escort(s,map,slot,lead);
    if(!combatActive(s))return {};
    const auto burst=teamBurst(s,map,slot,standby?-1:lead,focus);
    if(burst.response.ultimate || burst.response.dash)return burst.response;
    // Standing within 2.5 m revives a diver even without a button press.
    // When everyone puts the controls down, spread out beyond that radius
    // instead of cycling unattended rescues between wounded companions.
    Input in{};
    if(!standby)in=fight(s,map,slot,lead,focus,burst.reserved);
    else if(dist(p.pos,s.players[lead].pos)>5.f)in=escort(s,map,slot,lead);
    else {in.move=spacing(s,slot,true);in.aim=p.yaw;}
    if(patrol && standby)pilot_detail::evade(s,map,p,side(dir(p.yaw)),in);
    if(p.castingUltimate && p.diver==Diver::Sable && !p.altUltimate())in.aim=p.yaw;
    return in;
}

} // namespace ml
