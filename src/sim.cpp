#include "game.hpp"
#include "rail.hpp"
#include "locomotion.hpp"
#include "expedition.hpp"
#include "modifiers.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <utility>

namespace ml {

namespace combat {
constexpr float pi = std::numbers::pi_v<float>;
constexpr float rad = pi / 180.0f;
constexpr float playerRadius = 0.38f;

inline float squared(float n) { return n*n; }
inline float unit(float x) { return std::clamp(x, 0.0f, 1.0f); }
inline float smooth(float t) { t = unit(t); return t*t*(3.0f - 2.0f*t); }
inline float mix(float a, float b, float t) { return a + (b-a)*t; }
inline float shortTurn(float angle) { return std::remainder(angle, 2.0f*pi); }

inline Vec2 limit(Vec2 v, float cap) {
    const float mag = lengthSq(v);
    if (!std::isfinite(mag)) return {};
    return mag > cap*cap ? v*(cap/std::sqrt(mag)) : v;
}

inline float segmentDistanceSq(Vec2 point, Vec2 start, Vec2 end) {
    const Vec2 axis = end-start;
    const float t = unit(dot(point-start,axis) / std::max(1e-6f,lengthSq(axis)));
    return lengthSq(point-(start+axis*t));
}

// A private stream for encounter decisions. Never feed presentation randomness into it.
struct Dice {
    std::uint32_t cursor;
    std::uint32_t next() {
        std::uint32_t v = cursor += 0x9e3779b9u;
        v ^= v >> 16; v *= 0x7feb352du;
        v ^= v >> 15; v *= 0x846ca68bu;
        return v ^ (v >> 16);
    }
    float sample() { return static_cast<float>(next() >> 8) / 16777216.0f; }
    float range(float a, float b) { return mix(a,b,sample()); }
    int pick(int n) { return static_cast<int>((std::uint64_t(next())*n) >> 32); }
};

inline float countdown(float v) { return v <= TickDt + 1e-5f ? 0.0f : v-TickDt; }
inline float advance(float phase, float duration) {
    const float next = phase + TickDt/duration;
    return next >= 1.0f-1e-5f ? 1.0f : next;
}
inline bool living(const Player& p) { return p.active && p.hp > 0; }
inline bool has(const Player& p, Boon b) { return (p.boons & (1u << unsigned(b))) != 0; }
inline void heal(Player& p, float hp, float energy=0) {
    if (!living(p)) return;
    p.hp = std::min(p.maxHp,p.hp+hp*(p.risk==2?.5f:1.f));
    p.energy = std::min(p.maxEnergy,p.energy+energy);
}

// These windows match the hand and spine choreography in hero.cpp.
// Angles are relative to the facing locked on the first frame of each cut.
struct Cut {
    float from, to, damage, travel;
    float angle(float phase, float start, float end) const {
        const float t = unit((phase-start)/(end-start));
        return mix(from,to,0.55f*t + 0.45f*smooth(t))*rad;
    }
};
constexpr Cut cuts[] = {
    {-100,  95,29,0.94f},
    { 108,-102,34,0.77f},
    {-166, 166,52,1.12f},
};
// Rook catches the pack on a wide opening sweep, then drives the piston
// into the road. Sable's contact is instantaneous at the firing phase.
constexpr Cut hammerSweep{-96,104,58,.74f};
constexpr float grace = 0.34f;

#include "enemy_specs.inl"

struct Contact {
    float damage{};
    Element element{};
    Vec2 from{};
    Affix affix{};
    std::uint32_t tick{};
    int allowance{};
};
struct Motor {
    Contact pending{};
    int graceTicks{};
    Vec2 drive{};
    bool overdrive{};
    float requestUltimate{};
    std::uint32_t cutId{};
    float requestCut{}, requestCast{}, requestDash{}, assist{};
    Element next{};
    Vec2 dashDir{};
    bool linked{}, boosted{}, primed{}, perfect{}, attackHeld{}, pressurized{};
    std::uint8_t weave{};
    float siphon{};
    int contacts{};
    bool echo{}, repeating{};
    std::uint8_t priorProc{};
    Dice offers{};
};
// Per-run, host-only. Never copied into State or sent to another peer.
// fighter.active marks an occupied reserve, never an active participant.
constexpr std::uint32_t resumeTicks = 60*60;
struct Reservation {
    Player fighter{};
    Dice offers{};
    std::uint32_t tick{};
    int room{}, clearsPaid{};
};
struct Brain {
    std::array<std::uint32_t,MaxPlayers> struck{};
    Vec2 shove{}, waypoint{}, origin{}, lastProbe{};
    float burnCd{}, ready{}, cooldown{}, repath{}, stuck{}, probe{};
    int burner{-1}, turns{}, targetSlot{-1};
};
struct Payload {
    std::uint32_t born{}, owner{};
    int slot{-1};
    float damage{}, pulse{};
    std::uint8_t hit{};
    Affix affix{};
    int personal{-1};
};

} // namespace combat

using namespace combat; // TU-local implementation vocabulary

struct Sim::Impl {
    const Map& map;
    State& s;
    Dice dice;
    std::uint32_t sequence{};
    std::uint8_t roster{};
    bool remoteRoster{};
    Vec2 joinAnchor;
    int party{}, pathsLeft{};
    float nextWave{}, choiceTime{};
    std::array<Motor,MaxPlayers> motor{};
    DodgeStats dodges{};
    std::array<Reservation,MaxPlayers> reservations{};
    std::array<std::uint32_t,MaxPlayers> inherited{};
    std::array<Brain,MaxEnemies> brain{};
    std::array<Payload,MaxHazards> payload{};

    Impl(const Map& m, State& out, Diver local, bool alternate, std::uint32_t depth, std::uint32_t first,std::uint8_t tune,Difficulty difficulty) : map(m), s(out), dice{m.seed ^ 0x935cbdcbu}, joinAnchor(m.spawn) {
        s.seed = m.seed;
        s.depth = std::max(1u,depth);
        s.runSeed = s.depth==1 ? m.seed : first;
        s.difficulty = validDifficulty(difficulty) ? difficulty : Difficulty::Standard;
        s.bossForm = districtBoss(s.runSeed,s.depth);
        setRoster(1,0,false,Party{local},seatKits(0,alternate,tune));
        for (Vec2 pos : map.stashes) drop(PickupKind::Cache,pos);
        beginWave();
    }

    void event(EventKind kind, Element elem, Vec2 from, Vec2 to, float value=0, int slot=-1, std::uint32_t id=0) {
        if(s.eventCount==MaxEvents) {
            // A full pack can die in one tick. Preserve every fighter's
            // release (in particular 4 x 12 consecutive Crossfire rays).
            // Evict a secondary visual, in order, rather than raising the
            // worst-case snapshot size or replacing another player's cast.
            const auto secondary=[](const Event& e) {
                switch(e.kind){
                case EventKind::Hit: case EventKind::Ignite: case EventKind::Corrupt:
                case EventKind::Chain: case EventKind::Blast: case EventKind::EnemyAttack:
                case EventKind::Spawn: case EventKind::Pickup:return true;
                case EventKind::Trigger:
                    return e.value==float(Reaction::Detonator) || e.value==float(Reaction::Block) ||
                           e.value==float(Reaction::Execute) || e.value==float(Reaction::Echo);
                default:return false;
                }
            };
            if(secondary({kind,elem,from,to,value,slot,id}))return;
            auto& cues=s.events;
            const auto old=std::find_if(cues.begin(),cues.end(),secondary);
            if(old==cues.end())return;
            std::move(old+1,cues.end(),old);
            --s.eventCount;
        }
        s.events[s.eventCount++] = {kind,elem,from,to,value,slot,id};
    }

    int firstLiving() const {
        for (int i=0; i<MaxPlayers; ++i) if (living(s.players[i])) return i;
        return -1;
    }
    float scaling() const { return districtHealth(s.depth,s.difficulty)*(1.0f + 0.67f*float(std::max(0,party-1))); }

    void offer(int slot) {
        // A new damage option and a new utility option when possible, then
        // one reactive imprint. Each seat's rolls are independent of spawns.
        Player& p = s.players[slot];
        auto& rolls = motor[slot].offers;
        std::uint32_t seen = p.boons;
        for (int a=0; a<3; ++a) {
            // A matching half gets three tickets, with no guaranteed deal.
            // No extra RNG call, and no dependence on another player's picks.
            std::array<int,boonCount*3> pool{};
            int count = 0;
            for (int pass=0; pass<2 && count==0; ++pass) {
                for (int b=0; b<boonCount; ++b) {
                    if (seen & (1u << b)) continue;
                    const bool support = b == int(Boon::BloodRoot) || b == int(Boon::Carapace)
                        || b == int(Boon::Slipstream) || b == int(Boon::HeatSink)
                        || b == int(Boon::Reclaim) || b == int(Boon::Adrenaline)
                        || b == int(Boon::Lifeline) || b == int(Boon::FluxShield) || b == int(Boon::Purge)
                        || b == int(Boon::Feedback) || b == int(Boon::GravityWell);
                    if (!pass && a==2 && b<int(Boon::Detonator)) continue;
                    if (!pass && ((a==0 && support) || (a==1 && !support))) continue;
                    pool[count++] = b;
                    const auto* pair=pairFor(Boon(b));
                    if(pair && has(p,pair->other(Boon(b)))) {
                        pool[count++]=b;pool[count++]=b;
                    }
                }
            }
            const int pick = pool[rolls.pick(count)];
            seen |= 1u << pick;
            p.choices[a] = static_cast<Boon>(pick);
        }
        p.choosing = true;
    }

    void acquire(int slot, int index, bool announce = true) {
        Player& p = s.players[slot];
        if (!p.choosing || index < 0 || index > 2) return;
        const Boon b = p.choices[index];
        p.boons |= 1u << unsigned(b);
        if (b == Boon::Carapace) {
            p.maxHp+=35.f;
            p.hp=p.maxHp;
        }
        if (b == Boon::Longwave) p.reach += 0.9f;
        ++p.level;
        p.choosing = false;
        if (announce) event(EventKind::Boon,p.element,p.pos,p.pos,float(b),slot);
    }

    int clearedRooms() const {
        // On entering Choice the sector heal has already happened, but a
        // particular player may or may not have claimed this card yet.
        return s.room + int(s.phase==RunPhase::Choice);
    }

    Vec2 resumePosition(const Reservation& saved, int slot) const {
        const Player& p = saved.fighter;
        const int lead = firstLiving();
        // A sole return after the crew advanced needs the current sector.
        if (lead<0) return saved.room==s.room ? map.nearestFree(p.pos,playerRadius) : joinAnchor;
        if (saved.room==s.room && map.walkable(p.pos,playerRadius)) {
            for (const Player& ally : s.players) {
                const float range = p.hp>0 ? 9.0f : 2.4f;
                if (living(ally) && lengthSq(ally.pos-p.pos)<=squared(range)
                    && map.clearSegment(ally.pos,p.pos,playerRadius)) return p.pos;
            }
        }
        // Rejoin the moving group on the accessible side of a wall. A
        // returning downed body stays within normal rescue reach.
        const Vec2 base = s.players[lead].pos;
        for (int n=0; n<8; ++n) {
            const Vec2 pos = base + dir(2.4f*float(slot)+float(n)*pi/4)*1.35f;
            if (!map.clearSegment(base,pos,playerRadius)) continue;
            bool free = true;
            for (int j=0; j<s.enemyCount; ++j) {
                const Enemy& e = s.enemies[j];
                if (e.hp>0 && lengthSq(e.pos-pos)<squared(e.radius+playerRadius)) { free=false; break; }
            }
            if (free) return pos;
        }
        return base;
    }

    void resume(int slot, const Reservation& saved) {
        const Vec2 pos = resumePosition(saved,slot);
        const float elapsed = float(s.tick-saved.tick)*TickDt;
        Player& p = s.players[slot];
        p = saved.fighter;
        p.pos = pos;
        p.vel = {};
        p.combo = 0;
        p.phase = p.duration = p.chain = p.revive = p.hurt = 0;
        p.action = p.hp>0 ? Action::Idle : Action::Down;
        p.castingUltimate=false;
        p.dashCd = std::max(0.0f,p.dashCd-elapsed);
        p.castCd = std::max(0.0f,p.castCd-elapsed);
        p.invuln = std::max(0.0f,p.invuln-elapsed);
        for(auto& t:p.afflictions)t=std::max(0.f,t-elapsed);
        p.tempo=std::max(0.f,p.tempo-elapsed);
        if(p.tempo<=0 && p.diver!=Diver::Rook){p.focus=0;p.trait=0;}
        motor[slot].offers = saved.offers;
        motor[slot].next = p.element;

        // Reuse the exact pending hand. Resolve only choices the party has
        // already left, using the same first card as the co-op timeout.
        for (int room=p.level-1; room<clearedRooms(); ++room) {
            if (room>=saved.clearsPaid) {
                if (!living(p)) { p.hp=p.maxHp*0.55f; p.action=Action::Idle; }
                p.afflictions={};
                heal(p,16,40);
                p.dashCd = p.castCd = p.invuln = 0;
            }
            if (!p.choosing) offer(slot);
            if (room<s.room) acquire(slot,0,false);
        }
    }

    void setRoster(std::uint8_t mask, std::uint8_t resumeMask, bool remote, const Party& picks, PartyKits alternates) {
        mask = (mask | (remote ? 0u : 1u)) & ((1u << MaxPlayers)-1u);
        if (mask==roster && remote==remoteRoster) return;
        const int oldLead = firstLiving();
        // Remember a safe point in this run even if an entire party leaves
        // between packets. A replacement shouldn't start back at the gate.
        if (oldLead>=0) joinAnchor = s.players[oldLead].pos;
        const float oldScale = scaling();
        party = 0;
        for (int i=0; i<MaxPlayers; ++i) {
            if (mask & (1u<<i)) ++party;
            // The constructor's local hero is never a resumable remote seat.
            const bool handoff = i==0 && remote!=remoteRoster;
            if (handoff) reservations[i] = {};
            if (s.players[i].active && (handoff || !(mask & (1u<<i)))) {
                // A disconnect cannot dodge a hit or pass its debt to the next occupant.
                settleContact(i,true);
                resolveBursts();
                if (!handoff) reservations[i] = {s.players[i],motor[i].offers,s.tick,s.room,clearedRooms()};
                s.players[i] = {};
                motor[i] = {};
                // Don't let a new occupant inherit damage credit or active
                // fields from the departing player.
                for (int j=0; j<s.enemyCount; ++j) {
                    if (brain[j].targetSlot==i) brain[j].targetSlot = -1;
                    if (brain[j].burner==i) {
                        brain[j].burner = -1;
                        s.enemies[j].burning = 0;
                    }
                    brain[j].struck[i] = 0;
                }
                for (int j=0; j<s.hazardCount; ++j) if (payload[j].slot==i || payload[j].personal==i) {
                    s.hazards[j].phase = 1;
                    payload[j].slot = -1;
                }
            }
        }
        compactHazards();
        for (int i=0; i<MaxPlayers; ++i) {
            Player& p = s.players[i];
            if (!(mask & (1u<<i)) || p.active) continue;
            // Every arrival consumes its reservation, even a fresh occupant.
            const Reservation saved = std::exchange(reservations[i],Reservation{});
            if ((resumeMask & (1u<<i)) && saved.fighter.active && s.tick-saved.tick<resumeTicks) {
                resume(i,saved);
                continue;
            }
            const int anchor = firstLiving();
            p = {};
            // The selection is consumed on a new admission, never on a
            // retransmit, a ticketed return, or another player's join.
            p.diver = validDiver(picks[i]) ? picks[i] : Diver::Vesper;
            p.alternate=(alternates&(1u<<i))!=0;
            p.tune=std::uint8_t(((alternates>>(4+i))&1u)|((alternates>>(7+i))&2u));
            inherited[i]=0;
            p.hp = p.maxHp = diverHp(p.diver);
            p.reach = diverReach(p.diver);
            p.pos = anchor < 0 ? joinAnchor :
                map.nearestFree(s.players[anchor].pos + dir(float(i)*2.4f)*1.1f,playerRadius);
            p.yaw = yaw(map.rooms[s.room].center-p.pos);
            p.active = true;
            p.invuln = 1.1f;
            motor[i].offers.cursor = s.seed ^ (0x9516adebu*std::uint32_t(i+1));
            // A genuine drop-in receives a local build at this depth. No retroactive
            // Renown. A returning seat has already restored its exact copy.
            if(s.depth>1){
                for(int n=0;n<RoomCount-1;++n){offer(i);acquire(i,0,false);}
                inherited[i]=p.boons;
                p.level=1;
            }
            // Drop-ins are at the current tier, with a seeded catch-up build.
            for (int cleared=0; cleared<s.room; ++cleared) {
                offer(i);
                acquire(i,0,false);
            }
            if (s.phase==RunPhase::Choice) offer(i);
        }
        for (int i=0; i<s.enemyCount; ++i) {
            Enemy& e = s.enemies[i];
            if (swarm(e)) continue;
            e.maxHp *= scaling()/oldScale;
            e.hp *= scaling()/oldScale;
        }
        roster = mask;
        remoteRoster = remote;
        if (party==0) s.eventCount = 0;
        const int lead = firstLiving();
        if (lead>=0 && lead!=oldLead) {
            const Vec2 pos = s.players[lead].pos;
            if (s.phase==RunPhase::Travel)
                s.objective = map.pathWaypoint(pos,map.rooms[s.room].center,playerRadius);
            if (s.phase==RunPhase::Combat && s.remaining>0) combatObjective(pos);
        }
    }

    void drop(PickupKind kind, Vec2 pos) {
        // Deep waves can leave the entire pickup budget behind the party.
        // Reuse the consumable farthest from its nearest living teammate.
        // Preserve caches and everything within immediate pickup distance.
        int entry=s.pickupCount;
        if(entry==MaxPickups){
            int farthest=-1;
            float distance=squared(1.6f);
            for(int i=0;i<entry;++i){
                const auto& it=s.pickups[i];
                if(it.kind==PickupKind::Cache)continue;
                float nearest=std::numeric_limits<float>::max();
                for(const Player& p:s.players)
                    if(living(p))nearest=std::min(nearest,lengthSq(p.pos-it.pos));
                if(nearest>distance){farthest=i;distance=nearest;}
            }
            if(farthest<0)return;
            entry=farthest;
        }else ++s.pickupCount;
        s.pickups[entry]={++sequence,kind,map.nearestFree(pos,.22f)};
    }

#include "encounters.inl"

    void revive(int slot) {
        Player& p = s.players[slot];
        p.hp = p.maxHp*0.55f;
        p.afflictions={};p.trait=p.shield=p.tempo=0;p.focus=0;
        p.invuln = 1.75f;
        p.action = Action::Idle;
        p.phase = p.duration = p.revive = 0;
        motor[slot].assist = 0;
        event(EventKind::Revive,p.element,p.pos,p.pos,p.hp,slot);
    }

    void clearRoom() {
        s.hazardCount = 0;
        s.enemyCount = 0;
        s.reinforcements = 0;
        s.call={};
        nextWave = 0;
        const int lead = firstLiving();
        const Vec2 center = lead>=0 ? s.players[lead].pos : s.objective;
        event(EventKind::Clear,Element::Arc,center,center,float(s.room+1));
        for(Player& p:s.players) if(p.active)
            p.renown=bankReward(p.renown,sectorReward(s.depth,s.room==RoomCount-1,p.risk,s.difficulty));
        if (s.room==RoomCount-1) {
            for(int i=0;i<MaxPlayers;++i) {
                // A lingering burn can end the fight during another windup.
                // Terminal frames never keep a queued ultimate or its sight.
                s.players[i].castingUltimate=false;
                motor[i].overdrive=false;
                motor[i].requestUltimate=0;
            }
            s.phase = RunPhase::Victory;
            event(EventKind::Victory,Element::Arc,center,center,float(s.kills));
            return;
        }
        s.phase = RunPhase::Choice;
        choiceTime = 30.0f;
        for (int i=0; i<MaxPlayers; ++i) {
            Player& p = s.players[i];
            if (!p.active) continue;
            if (!living(p)) revive(i);
            heal(p,16,40);
            p.action = Action::Idle;
            p.phase = p.duration = p.chain = p.castCd = p.dashCd = 0;
            p.hurt = p.invuln = 0;
            p.afflictions={};p.focus=0;
            if(p.diver!=Diver::Rook)p.trait=p.tempo=0;
            p.vel = {};
            auto& m = motor[i];
            m.requestCut = m.requestCast = m.requestDash = m.requestUltimate = 0;
            m.drive={};m.overdrive=false;p.castingUltimate=false;
            m.primed = false;
            offer(i);
        }
    }

    void choice(const std::array<Input,MaxPlayers>& inputs) {
        if (party>1) choiceTime = countdown(choiceTime);
        bool pending = false;
        for (int i=0; i<MaxPlayers; ++i) {
            if (!s.players[i].choosing) continue;
            const int selected = inputs[i].choice;
            if (selected>=0 && selected<6) {
                Player& p=s.players[i];
                if(selected>=3 && p.risk<0)p.risk=cardRisk(p.choices,selected-3);
                acquire(i,selected%3);
            }
            else if (choiceTime<=0) acquire(i,0);
            else pending = true;
        }
        if (!pending) {
            s.phase = RunPhase::Travel;
            ++s.room;
            s.wave = 0;
            s.objective = map.rooms[s.room].center;
            updateTravel(true);
        }
    }

    void updateTravel(bool force=false) {
        const Room& room = map.rooms[s.room];
        const int lead = firstLiving();
        if (lead<0) return;
        const Vec2 pos = s.players[lead].pos;
        if (force || s.tick%10==0 || lengthSq(s.objective-pos)<0.25f)
            s.objective = map.pathWaypoint(pos,room.center,playerRadius);
        for (const Player& p : s.players) {
            if (living(p) && lengthSq(room.center-p.pos)<squared(room.radius*0.85f)) {
                beginWave();
                return;
            }
        }
    }

#include "reactions.inl"

    void perfect(int slot,Vec2 from) {
        Player& p=s.players[slot];
        Motor& m=motor[slot];
        if(p.action!=Action::Dash || p.phase>.7501f || m.perfect)return;
        m.perfect=true;
        onPerfect(slot);
        heal(p,0,18);
        p.castCd=std::max(0.f,p.castCd-1.2f);
        p.dashCd=std::max(0.f,p.dashCd-.42f);
        event(EventKind::Blast,p.element,from,p.pos,1.75f,slot);
    }

    bool dodgeAvailable(const Player& p,const Motor& m) const {
        return p.dashCd<=0 && (p.action==Action::Idle || p.action==Action::Run ||
               (m.repeating && canCancelRepeat(p)) ||
               (p.action==Action::Attack && p.phase>=diverAttackEnd(p.diver,p.combo)) ||
               (p.action==Action::Cast && p.phase>=.55f));
    }
    void hurt(int slot,float damage,Element element,Vec2 from,Affix affix,bool avoidable=true) {
        const Player& p=s.players[slot];
        auto& m=motor[slot];
        if(!living(p) || m.pending.allowance)return;
        if(p.invuln>0){perfect(slot,from);return;}
        if(p.diver==Diver::Rook && ((p.action==Action::Attack && p.phase<diverAttackEnd(p.diver,p.combo))
                                || (p.action==Action::Cast && p.phase<diverCastPhase(p.diver))))
            damage*=.70f;
        damage*=districtDamage(s.depth,s.difficulty)*(p.risk==0?1.25f:1.f);
        if(afflicted(p,Affix::Rupture))damage*=1.30f;
        // Freeze the hit at the collision tick. Only a server-accepted dash
        // within a bounded one-way flight can cancel it. Continuous ground
        // damage, self-inflicted risks and uncancellable swings never wait.
        if(avoidable && m.graceTicks && s.phase==RunPhase::Combat && dodgeAvailable(p,m)) {
            m.pending={damage,element,from,affix,s.tick,m.graceTicks};
            ++dodges.held;
            return;
        }
        deliver(slot,damage,element,from,affix,0);
    }

    void settleContact(int slot,bool force=false) {
        Motor& m=motor[slot];
        if(!m.pending.allowance)return;
        const auto c=m.pending;
        const Player& p=s.players[slot];
        const auto age=s.tick-c.tick;
        if(!force && p.action==Action::Dash && age<=unsigned(c.allowance)) {
            m.pending={};
            ++dodges.saved;
            perfect(slot,c.from);
            return;
        }
        if(!force && age<unsigned(c.allowance) && dodgeAvailable(p,m))return;
        m.pending={};
        if(living(p))deliver(slot,c.damage,c.element,c.from,c.affix,age);
    }
    void deliver(int slot,float damage,Element element,Vec2 from,Affix affix,std::uint32_t age) {
        Player& p=s.players[slot];
        damage=absorb(slot,damage);
        if(damage>0)inflict(slot,affix,from);
        p.hp = std::max(0.0f,p.hp-damage);
        p.hurt = 0.18f;
        // The invulnerability window began on the original collision, not
        // on delivery. High RTT cannot lengthen it or swallow another hit.
        p.invuln = std::max(0.f,.36f-float(age)*TickDt);
        event(EventKind::Hurt,element,from,p.pos,damage,slot);
        if (p.hp<=0 && !preventDeath(slot)) {
            p.action = Action::Down;
            p.duration = p.phase = p.chain = 0;
            p.vel = {};
            motor[slot].requestCast = motor[slot].requestCut = motor[slot].requestDash = 0;
            motor[slot].drive={};motor[slot].requestUltimate=0;motor[slot].overdrive=false;p.castingUltimate=false;
            event(EventKind::Down,element,from,p.pos,damage,slot);
        }
    }

    void pickupAndRevive(const std::array<Input,MaxPlayers>& in) {
        for (int slot=0; slot<MaxPlayers; ++slot) {
            Player& p = s.players[slot];
            if (!living(p)) continue;
            for (int j=0; j<s.pickupCount;) {
                const Pickup& item = s.pickups[j];
                const bool cache = item.kind==PickupKind::Cache;
                const float range = cache ? 2.35f : 1.45f;
                if (lengthSq(item.pos-p.pos)>range*range || !map.clearSegment(p.pos,item.pos)
                    || (cache && !in[slot].interact)
                    || (item.kind==PickupKind::Heal && p.hp>=p.maxHp)
                    || (item.kind==PickupKind::Energy && p.energy>=p.maxEnergy)) { ++j; continue; }
                if (cache) {
                    for (Player& member : s.players) {
                        heal(member,36,65);
                        member.castCd = member.dashCd = 0;
                    }
                } else if (item.kind==PickupKind::Heal) heal(p,15);
                else heal(p,0,26);
                event(EventKind::Pickup,p.element,item.pos,p.pos,float(item.kind),slot,item.id);
                s.pickups[j] = s.pickups[--s.pickupCount];
            }
        }
        for (int slot=0; slot<MaxPlayers; ++slot) {
            Player& p = s.players[slot];
            if (!p.active || p.action!=Action::Down) continue;
            bool near = false, assist = false;
            for (int ally=0; ally<MaxPlayers; ++ally) {
                const Player& q = s.players[ally];
                if (living(q) && lengthSq(q.pos-p.pos)<squared(2.5f) && map.clearSegment(q.pos,p.pos)) {
                    near = true;
                    assist |= in[ally].interact;
                }
            }
            // A tap helps even on a lossy connection. Holding interact
            // doubles progress, bounded independently of input packet rate.
            float& help = motor[slot].assist;
            help = assist ? 0.52f : countdown(help);
            const float rate = help>0 ? 1.25f : 0.625f;
            p.revive = unit(p.revive + TickDt*(near ? rate : -0.72f));
            if (p.revive>=1.0f-1e-5f) revive(slot);
        }
    }

    void cancelTelegraph(std::uint32_t owner) {
        for (int i=0; i<s.hazardCount; ++i) {
            if (payload[i].owner==owner && (s.hazards[i].kind==HazardKind::Slam
                                         || s.hazards[i].kind==HazardKind::Beam))
                s.hazards[i].phase = 1.0f;
        }
    }

    void ignite(int i, int slot, Vec2 from) {
        Enemy& e = s.enemies[i];
        if (e.burning<=0) {
            brain[i].burnCd = 0.48f;
            event(EventKind::Ignite,Element::Fire,from,e.pos,2.6f,slot,e.id);
        }
        e.burning = 2.6f;
        brain[i].burner = slot;
    }

    void fall(int i, int slot, Element element, Vec2 from, float damage) {
        Enemy& e = s.enemies[i];
        e.hp = 0;
        e.action = EnemyAction::Dead;
        e.target = from;
        if (e.pattern<0) e.pattern=0;
        e.phase = 0;
        e.duration = 0.38f;
        e.vel = {};
        --s.remaining;
        ++s.kills;
        event(EventKind::Kill,element,from,e.pos,damage,slot,e.id);
        cancelTelegraph(e.id);
        if (slot>=0 && s.players[slot].active) {
            auto& player=s.players[slot];
            ++player.kills;
            if(!motor[slot].overdrive)player.ultimate=std::min(100.f,player.ultimate+1.75f);
        }
    }

    void defeatEnemy(int i, int slot, Element element, Vec2 from, float damage) {
        Enemy& e = s.enemies[i];
        fall(i,slot,element,from,damage);
        if (e.kind==EnemyKind::Boss && s.room==RoomCount-1) {
            // The Choir sustains its brood. Let the killing blow end the
            // fight instead of making the party hunt a last stray spitter.
            for (int j=0; j<s.enemyCount; ++j)
                if (s.enemies[j].hp>0) fall(j,slot,Element::Corruption,e.pos,s.enemies[j].hp);
            return;
        }
        if (slot>=0 && s.players[slot].active) {
            Player& p = s.players[slot];
            if (has(p,Boon::Reclaim)) heal(p,4);
            if (has(p,Boon::Detonator) && p.kills%5==0 && burstCount<MaxEnemies)
                bursts[burstCount++]={e.pos,slot};
            if ((e.burning>0 || element==Element::Fire) && has(p,Boon::Brushfire)) {
                event(EventKind::Blast,Element::Fire,e.pos,e.pos,3.8f,slot);
                for (int j=0; j<s.enemyCount; ++j) {
                    const Enemy& nearby = s.enemies[j];
                    if (nearby.hp>0 && lengthSq(nearby.pos-e.pos)<squared(3.8f+nearby.radius)
                        && map.clearSegment(e.pos,nearby.pos)) ignite(j,slot,e.pos);
                }
            }
        }
        const bool elite = e.kind==EnemyKind::Elite;
        if (elite || dice.pick(8)==0) drop(PickupKind::Heal,e.pos);
        else if (dice.pick(6)==0) drop(PickupKind::Energy,e.pos);
    }

    void stagger(int i, float duration) {
        Enemy& e = s.enemies[i];
        if (e.kind==EnemyKind::Elite || e.kind==EnemyKind::Boss || e.action==EnemyAction::Strike) return;
        if (e.kind==EnemyKind::Brute && (duration<0.22f || e.action==EnemyAction::Windup)) return;
        if (e.action==EnemyAction::Windup) cancelTelegraph(e.id);
        e.action = EnemyAction::Stagger;
        if (e.pattern<0) e.pattern=0;
        e.phase = 0;
        e.duration = duration;
        e.vel = {};
    }

    // Direct hits apply their element once. Burn and field ticks pass direct=false
    // to avoid proccing themselves or inflating the blade's energy budget.
    void hit(int i, int slot, float amount, Element elem, Vec2 from,
             float stun=0, float shove=0, bool direct=true) {
        Enemy& e = s.enemies[i];
        if (e.hp<=0) return;
        Player& p = s.players[slot];
        // A Warden can only brace against an ordinary strike from the front.
        // Powers, dashes, flanks and incapacitation open the shield.
        if(direct && e.kind==EnemyKind::Warden && e.action!=EnemyAction::Stagger &&
           e.action!=EnemyAction::Recover && p.action==Action::Attack &&
           dot(dir(e.yaw),normalized(p.pos-e.pos))>.30f) {
            amount*=.32f;stun=shove=0;
            if(e.hurt<=0)trigger(slot,Reaction::Block,p.pos,e.pos,e.id);
        }
        if (e.corrupted>0) amount *= 1.16f;
        if (has(p,Boon::OpenCircuit) && (e.burning>0 || e.corrupted>0)) amount *= 1.30f;
        if (direct && elem==Element::Corruption) {
            if (e.corrupted<=0) event(EventKind::Corrupt,elem,from,e.pos,3,slot,e.id);
            e.corrupted = 3.0f;
            const float stolen = std::min(1.45f,motor[slot].siphon);
            heal(p,stolen * (has(p,Boon::BloodRoot) ? 2.0f : 1.0f));
            motor[slot].siphon -= stolen;
        }
        if (direct && elem==Element::Fire) ignite(i,slot,from);
        e.hurt = direct ? 0.13f : 0.055f;
        if (direct) event(EventKind::Hit,elem,from,e.pos,amount,slot,e.id);
        // Credit health actually removed. Overkill and an ultimate's own
        // impact cannot immediately refill the ability that produced them.
        if(!motor[slot].overdrive)
            p.ultimate=std::clamp(p.ultimate+.068f*std::min(amount,e.hp),0.f,100.f);
        e.hp -= amount;
        if(e.hp>0 && e.kind!=EnemyKind::Boss && has(p,Boon::Execute) && e.hp<e.maxHp*.15f) {
            trigger(slot,Reaction::Execute,from,e.pos,e.id);
            if(linked(p.boons,Boon::Execute))drop(PickupKind::Energy,e.pos);
            e.hp=0;
        }
        if (e.hp<=0) { defeatEnemy(i,slot,elem,from,amount); return; }
        if (stun>0) stagger(i,stun);
        if (shove>0 && e.radius<1.0f) {
            brain[i].shove = normalized(e.pos-from)*shove;
            // Keep a telegraphed heavy locked to its marked landing point.
            if (e.action==EnemyAction::Windup) brain[i].shove = {};
        }
    }

    void arc(int first, int slot, float damage) {
        Player& p = s.players[slot];
        std::array<bool,MaxEnemies> seen{};
        seen[first] = true;
        Vec2 origin = s.enemies[first].pos;
        bool jumped=false;
        const int count = has(p,Boon::LightningRod) ? 4 : 2;
        for (int n=0; n<count; ++n) {
            int pick = -1;
            float best = squared(4.3f);
            for (int j=0; j<s.enemyCount; ++j) {
                const Enemy& e = s.enemies[j];
                const float d2 = lengthSq(e.pos-origin);
                if (seen[j] || e.hp<=0 || d2>best || !map.clearSegment(origin,e.pos)) continue;
                best = d2;
                pick = j;
            }
            if (pick<0) break;
            seen[pick] = true;
            jumped=true;
            Enemy& e = s.enemies[pick];
            event(EventKind::Chain,Element::Arc,origin,e.pos,damage,slot,e.id);
            hit(pick,slot,damage,Element::Arc,origin,0.13f);
            origin = e.pos;
            damage *= 0.84f;
        }
        const auto& start=s.enemies[first];
        if(jumped && start.hp>0 && linked(p.boons,Boon::LightningRod) && map.clearSegment(origin,start.pos)) {
            event(EventKind::Chain,Element::Arc,origin,start.pos,damage,slot,start.id);
            hit(first,slot,damage,Element::Arc,origin,.13f);
        }
    }

    void field(HazardKind kind, Element elem, Vec2 from, Vec2 to, float radius, float duration,
               float damage, std::uint32_t owner, int slot=-1, Vec2 velocity={}) {
        if (s.hazardCount>=MaxHazards) return;
        const int i = s.hazardCount++;
        s.hazards[i] = {++sequence,kind,elem,from,to,velocity,radius,0,duration,slot<0};
        payload[i] = {s.tick,owner,slot,damage,0.45f,0};
        // Remember the source on creation. A bolt can outlive its shooter
        // and the compacted enemy array can reuse an old index.
        if(owner && slot<0)for(int j=0;j<s.enemyCount;++j) {
            const Enemy& caster=s.enemies[j];
            if(caster.id!=owner)continue;
            payload[i].affix=caster.kind==EnemyKind::Hexer ? Affix::Static : caster.affix;
            break;
        }
    }

    Vec2 castTarget(const Player& p) const {
        const Vec2 facing = dir(p.yaw);
        Vec2 aim = map.move(p.pos,facing*3.8f,0.2f);
        float score = squared(2.4f);
        for (int i=0; i<s.enemyCount; ++i) {
            const Enemy& e = s.enemies[i];
            const float d2 = lengthSq(e.pos-(p.pos+facing*3.8f));
            if (e.hp<=0 || d2>=score || !map.clearSegment(p.pos,e.pos)) continue;
            aim = e.pos;
            score = d2;
        }
        return aim;
    }

#include "skills.inl"

#include "pursuit.inl"

    void detonate(const Hazard& h, const Payload& data) {
        if(data.slot>=0) {
            shock(data.slot,h.pos,h.radius,data.damage,h.element,5.f);
            event(EventKind::Blast,h.element,h.pos,h.to,h.radius,data.slot);
            return;
        }
        const bool beam = h.kind==HazardKind::Beam;
        for (int slot=0; slot<MaxPlayers; ++slot) {
            const Player& p = s.players[slot];
            if (!living(p)) continue;
            if(data.personal>=0 && data.personal!=slot)continue;
            const float d2 = beam ? segmentDistanceSq(p.pos,h.pos,h.to) : lengthSq(p.pos-h.pos);
            if (d2<=squared(h.radius+playerRadius) && map.clearSegment(h.pos,p.pos))
                hurt(slot,data.damage,h.element,h.pos,data.affix,data.personal<0);
        }
        event(EventKind::Blast,h.element,h.pos,h.to,h.radius,-1,data.owner);
        if (!beam && h.element==Element::Corruption && h.radius>2.0f)
            field(HazardKind::Pool,Element::Corruption,h.pos,h.pos,h.radius,3.45f,6.0f,data.owner);
    }

    void projectile(Hazard& h, const Payload& data) {
        const Vec2 start = h.pos;
        const Vec2 end = h.pos+h.vel*TickDt;
        if (!map.clearSegment(start,end,h.radius)) { h.phase=1; return; }
        h.pos = end;
        for (int slot=0; slot<MaxPlayers; ++slot) {
            const Player& p = s.players[slot];
            if (!living(p) || segmentDistanceSq(p.pos,start,end)>squared(playerRadius+h.radius)) continue;
            hurt(slot,data.damage,h.element,start,data.affix);
            event(EventKind::Blast,h.element,start,end,0.74f,-1,data.owner);
            h.phase = 1;
            break;
        }
    }

    void wave(const Hazard& h, Payload& data) {
        const float edge = h.phase*h.radius;
        for (int slot=0; slot<MaxPlayers; ++slot) {
            const Player& p = s.players[slot];
            if (!living(p) || (data.hit & (1u<<slot))) continue;
            if (std::abs(dist(p.pos,h.pos)-edge)>0.42f+playerRadius || !map.clearSegment(h.pos,p.pos)) continue;
            // An invulnerable crossing counts. A successful dodge should
            // never be clipped by the same ring once the guard runs out.
            data.hit |= 1u<<slot;
            hurt(slot,data.damage,h.element,h.pos,data.affix);
        }
    }

    void lingering(const Hazard& h, Payload& data) {
        data.pulse = countdown(data.pulse);
        const bool tick = data.pulse<=0;
        if (tick) data.pulse = h.hostile ? 0.65f : 0.45f;
        if (h.hostile) {
            if (!tick) return;
            for (int slot=0; slot<MaxPlayers; ++slot) {
                const Player& p = s.players[slot];
                if (living(p) && lengthSq(p.pos-h.pos)<squared(h.radius+playerRadius) && map.clearSegment(h.pos,p.pos))
                    hurt(slot,data.damage,h.element,h.pos,data.affix,false);
            }
            return;
        }
        if (data.slot<0) return;
        const bool siphon = h.kind==HazardKind::Corruption;
        for (int i=0; i<s.enemyCount; ++i) {
            Enemy& e = s.enemies[i];
            const Vec2 delta = h.pos-e.pos;
            if (e.hp<=0 || lengthSq(delta)>squared(h.radius+e.radius) || !map.clearSegment(e.pos,h.pos)) continue;
            if (siphon && e.radius<1.0f && e.action!=EnemyAction::Windup && e.action!=EnemyAction::Strike)
                e.pos = map.move(e.pos,limit(delta*2.9f,4.2f)*TickDt,e.radius);
            if (tick) {
                if (siphon) e.corrupted = std::max(e.corrupted,1.4f);
                else ignite(i,data.slot,h.pos);
                hit(i,data.slot,data.damage,h.element,h.pos,0,0,false);
            }
        }
    }

    void updateHazards() {
        // Newly spawned tells share their first displayed frame with Windup.
        // Cancelled hazards already at phase 1 are removed without detonating.
        for (int i=0; i<s.hazardCount; ++i) {
            Hazard& h = s.hazards[i];
            Payload& data = payload[i];
            if (s.phase==RunPhase::Combat && s.remaining==0 && !reinforcementsPending()) break;
            if (data.born==s.tick || h.phase>=1) continue;
            h.phase = advance(h.phase,h.duration);
            switch (h.kind) {
            case HazardKind::Slam:
            case HazardKind::Beam: if (h.phase>=1) detonate(h,data); break;
            case HazardKind::Bolt: projectile(h,data); break;
            case HazardKind::Shockwave: wave(h,data); break;
            default: lingering(h,data); break;
            }
        }
        compactHazards();
    }

    void compactHazards() {
        int kept = 0;
        for (int i=0; i<s.hazardCount; ++i) if (s.hazards[i].phase<1) {
            if (kept!=i) {
                s.hazards[kept] = s.hazards[i];
                payload[kept] = payload[i];
            }
            ++kept;
        }
        s.hazardCount = kept;
    }

    void updateCombat() {
        pathsLeft = 2;
        const int before = s.enemyCount;
        for (int i=0; i<before; ++i) updateEnemy(i);
        updateHazards();
        resolveBursts();
        int kept = 0;
        for (int i=0; i<s.enemyCount; ++i) {
            if (s.enemies[i].hp<=0 && s.enemies[i].phase>=1) continue;
            if (i!=kept) {
                s.enemies[kept] = s.enemies[i];
                brain[kept] = brain[i];
            }
            ++kept;
        }
        s.enemyCount = kept;
        const int lead = firstLiving();
        if (lead<0) {
            s.phase = RunPhase::Defeat;
            s.call={};
            for (const Player& p : s.players) if (p.active) {
                event(EventKind::Defeat,Element::Corruption,p.pos,p.pos,float(s.kills));
                break;
            }
            return;
        }
        updateDirector();
        if (s.remaining==0 && !reinforcementsPending()) {
            if (nextWave<=0) {
                nextWave = s.wave<s.waveTotal ? 1.1f : 0.52f;
                // No hostile aftermath can kill a party after the last foe.
                s.hazardCount = 0;
            }
            nextWave = countdown(nextWave);
            if (nextWave<=0) {
                if (s.wave<s.waveTotal) beginWave();
                else clearRoom();
            }
        } else if (s.tick%12==0) combatObjective(s.players[lead].pos);
    }

    void combatObjective(Vec2 pos) {
        float best = std::numeric_limits<float>::max();
        for (int i=0; i<s.enemyCount; ++i) {
            const Enemy& e = s.enemies[i];
            const float d2 = lengthSq(e.pos-pos);
            if (e.hp>0 && d2<best) { best=d2; s.objective=e.pos; }
        }
        if (best>squared(9.0f)) s.objective = map.pathWaypoint(pos,s.objective,playerRadius);
    }

    void step(const std::array<Input,MaxPlayers>& inputs) {
        s.eventCount = 0;
        if (!party || s.phase==RunPhase::Victory || s.phase==RunPhase::Defeat) return;
        ++s.tick;
        for (auto& saved : reservations)
            if (saved.fighter.active && s.tick-saved.tick>=resumeTicks) saved = {};
        if (s.phase==RunPhase::Choice) { choice(inputs); return; }
        for (int slot=0; slot<MaxPlayers; ++slot) {
            updateHero(slot,inputs[slot]);
            settleContact(slot);
            resolveBursts();
        }
        pickupAndRevive(inputs);
        if (s.phase==RunPhase::Travel) {
            updateHazards();
            updateTravel();
        } else updateCombat();
    }
};

Sim::Sim(const Map& map,Diver local,bool alternate,std::uint32_t depth,std::uint32_t first,std::uint8_t tune,Difficulty difficulty)
    : impl(std::make_unique<Impl>(map,state,local,alternate,depth,first,tune,difficulty)) {}
Sim::~Sim() = default;
void Sim::setRoster(std::uint8_t mask, std::uint8_t resumeMask, Party picks,PartyKits alternates) { impl->setRoster(mask,resumeMask,false,picks,alternates); }
void Sim::setRemoteRoster(std::uint8_t mask, std::uint8_t resumeMask, Party picks,PartyKits alternates) { impl->setRoster(mask,resumeMask,true,picks,alternates); }
bool Sim::nextDistrict(Map& storage) {
    if(state.phase!=RunPhase::Victory || !impl->roster ||
       state.depth==std::numeric_limits<std::uint32_t>::max())return false;
    // Copy only the carried data before replacing map storage. The caller may
    // reuse the same Map the old Sim borrowed. A new district has no old
    // hazards, AI, buffered input, unclaimed seats or queued rewards.
    const auto old=state.players;
    const Difficulty difficulty=state.difficulty;
    const auto inherited=impl->inherited;
    const auto mask=impl->roster;
    const bool remote=impl->remoteRoster;
    const auto depth=state.depth+1u, seed=state.runSeed;
    Party party{};
    PartyKits variants{};
    for(int i=0;i<MaxPlayers;++i){
        party[i]=old[i].diver;
        variants|=seatKits(i,old[i].alternate,old[i].tune);
    }
    storage=generateMap(districtSeed(seed,depth));
    state={};
    impl=std::make_unique<Impl>(storage,state,party[0],old[0].alternate,depth,seed,old[0].tune,difficulty);
    impl->setRoster(mask,0,remote,party,variants);
    for(int i=0;i<MaxPlayers;++i) {
        Player& p=state.players[i];
        if(!p.active)continue;
        // Fresh imprints roll into one more district. The outgoing set is
        // separate so a new pick of an expired imprint can be kept again.
        p.boons=old[i].boons & ~inherited[i];
        impl->inherited[i]=p.boons;
        p.hp=p.maxHp=diverHp(p.diver)+(has(p,Boon::Carapace)?35.f:0.f);
        p.reach=diverReach(p.diver)+(has(p,Boon::Longwave)?.9f:0.f);
        p.element=impl->motor[i].next=old[i].element;
        p.ultimate=old[i].ultimate;
        p.renown=old[i].renown;
    }
    return true;
}
void Sim::setLinkRtt(int slot,int milliseconds) {
    if(slot<0 || slot>=MaxPlayers || (!impl->remoteRoster && slot==0))return;
    // Subtract a normal two-frame scheduling margin. A ten-tick maximum
    // (167 ms) applies even on a stalled or deliberately delayed link.
    impl->motor[slot].graceTicks=((std::clamp(milliseconds,40,374)-40)*30+500)/1000;
}
Sim::DodgeStats Sim::dodgeStats() const {return impl->dodges;}
void Sim::step(const std::array<Input,MaxPlayers>& inputs) { impl->step(inputs); }

} // namespace ml
