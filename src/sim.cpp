#include "game.hpp"
#include "rail.hpp"
#include "locomotion.hpp"
#include "expedition.hpp"
#include "run_clock.hpp"
#include "modifiers.hpp"
#include "companions.hpp"
#include <bit>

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
struct RankState {
    std::uint32_t target{};
    int contacts{},reclaim{},backlash{},capacitor{};
    bool primed{};
    void advance(int ticks=1) {
        reclaim=std::max(0,reclaim-ticks);
        backlash=std::max(0,backlash-ticks);
        capacitor=std::max(0,capacitor-ticks);
    }
};
struct Motor {
    RankState ranks{};
    Contact pending{};
    int graceTicks{}, focusCredit{24};
    Vec2 drive{};
    bool overdrive{}, waitingAfterRescue{};
    // A full opening burst can fill the meter. Sustained hit/kill income
    // then has a shared limit so proc chains cannot auto-cast every tick.
    float chargeBudget{100.f};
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
struct Reservation {
    Player fighter{};
    Dice offers{};
    std::uint32_t tick{};
    int room{}, clearsPaid{};
    std::uint8_t taken{};
    bool dropped{}, crossed{};
    RankState ranks{};
};
Dice offerDice(std::uint32_t seed,int slot) {
    return Dice{seed^(0x9516adebu*std::uint32_t(slot+1))};
}
int dropInCards(std::uint32_t depth) {
    const auto cleared=std::min(depth ? depth-1u : 0u,unsigned(totalBoonRanks));
    return std::min(totalBoonRanks,int(cleared)*(RoomCount-1));
}
struct Brain {
    std::array<std::uint32_t,MaxPlayers> struck{};
    Vec2 shove{}, waypoint{}, origin{}, lastProbe{};
    float burnCd{}, ready{}, cooldown{}, repath{}, stuck{}, probe{};
    float chill{}, frozen{};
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
    float nextWave{};
    std::array<Motor,MaxPlayers> motor{};
    DodgeStats dodges{};
    std::array<Reservation,MaxPlayers> reservations{};
    std::array<bool,MaxPlayers> returnGuardUsed{};
    std::array<Brain,MaxEnemies> brain{};
    std::array<Payload,MaxHazards> payload{};

    Impl(const Map& m, State& out, Diver local, bool alternate, std::uint32_t depth, std::uint32_t first,std::uint8_t tune,Difficulty difficulty,
         std::uint32_t elapsed=0,unsigned arsenal=0) : map(m), s(out), dice{m.seed ^ 0x935cbdcbu}, joinAnchor(m.spawn) {
        s.seed = m.seed;
        s.runTicks=elapsed;
        s.arsenal=std::uint8_t(arsenal);
        s.depth = std::max(1u,depth);
        s.runSeed = s.depth==1 ? m.seed : first;
        s.difficulty = validDifficulty(difficulty) ? difficulty : Difficulty::Standard;
        s.bossForm = districtBoss(s.runSeed,s.depth);
        s.tyrant = expeditionTyrant(s.runSeed,s.depth);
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
                    return (e.value>=float(Reaction::Wire) && e.value<=float(Reaction::Vortex)) ||
                           e.value==float(Reaction::Detonator) || e.value==float(Reaction::Block) ||
                           e.value==float(Reaction::Execute) || e.value==float(Reaction::Echo) ||
                           (e.value>=float(Reaction::SparkRun) && e.value<=float(Reaction::Assist));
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

#include "crew.inl"

    int firstLiving() const {
        for (int i=0; i<MaxPlayers; ++i) if (living(s.players[i])) return i;
        return -1;
    }
    // Boss stats use the time and gear at the call. Only the number of
    // participants can change during the fight. A dropped human earns the
    // reward and counts toward health until the reconnect ticket expires.
    unsigned guardianRank{};
    int guardianPercent{};
    int fightingSeats() const {
        int seats=people();
        for(const auto& ticket:reservations)
            if(ticket.fighter.active && ticket.dropped && s.tick-ticket.tick<guestReservationTicks)++seats;
        return seats;
    }
    float scaling(bool boss=false) const {
        const bool crown=boss && poweredArena();
        const unsigned rank=guardianRank?guardianRank:clockRank(s);
        const float base=crown && rank>=3 ? 1.12f : 1.f;
        const float extra=crown ? (rank==1 ? 1.10f : 1.35f) : .67f;
        const int hp=boss && guardianPercent ? guardianPercent : threatLife(s);
        const int seats=boss ? fightingSeats() : people();
        return (float(hp)*.01f)*(base+extra*(float(std::max(0,seats-1))+.46f*float(botCount())));
    }
    float guardianLife() const {
        // Give each opening fight time for its signature move. Past the first
        // circuit halve the extra growth until the ordinary curve catches up.
        // A siege is always a deliberate commitment, even on a repeat visit.
        const auto rank=guardianRank ? guardianRank:clockRank(s);
        const float target=s.tyrant!=Tyrant::None ? 2.25f :
            (rank==1 || s.bossForm==BossForm::Guardian) ? 1.85f : 1.60f;
        const float weight=districtHealth(std::min(4u,rank),s.difficulty)/districtHealth(rank,s.difficulty);
        const float opening=target*(s.difficulty==Difficulty::Story ? 1.20f : 1.f);
        const float pace=s.siege ? 2.85f : std::max(1.f,.5f+(opening-.5f)*weight);
        // Cap after applying seats, district and pacing for Wire::number.
        return std::min(1'000'000.f,bodies[unsigned(EnemyKind::Boss)].hp*scaling(true)*pace);
    }

    void resizeGuardian(Enemy& e) const {
        const auto next=guardianLife();
        if(e.maxHp>0 && e.maxHp!=next) {
            e.hp=std::clamp(e.hp/e.maxHp,0.f,1.f)*next;
            e.maxHp=next;
        }
    }

    void offer(int slot, std::uint32_t redrawExclusions=0) {
        // Keep the attack / support / reaction lanes when possible. A reroll
        // excludes the old hand, including any ranks it would have upgraded.
        // Exactly one draw per card keeps reservations in lockstep.
        Player& p = s.players[slot];
        auto& rolls = motor[slot].offers;
        auto seen = redrawExclusions;
        for (int a=0; a<3; ++a) {
            std::array<int,boonCount> weights{};
            int total = 0;
            for (int pass=0; pass<3 && !total; ++pass) {
                for (int b=0; b<boonCount; ++b) {
                    if (seen & (1u << b)) continue;
                    const auto card = Boon(b);
                    // Only pad a depleted pool with salvage when all
                    // remaining choices in this draw have reached their cap.
                    if(boonMaxed(p,card)!=(pass==2))continue;
                    const bool support = card==Boon::Slipguard || card==Boon::Capacitor
                        || card==Boon::BloodRoot || card==Boon::Carapace
                        || card==Boon::Slipstream || card==Boon::HeatSink
                        || card==Boon::Reclaim || card==Boon::Adrenaline
                        || card==Boon::Lifeline || card==Boon::FluxShield || card==Boon::Purge
                        || card==Boon::Feedback || card==Boon::GravityWell;
                    const bool reactive = b>=int(Boon::Detonator);
                    if(!pass && a==2 && !reactive)continue;
                    if(!pass && ((a==0 && support) || (a==1 && !support)))continue;
                    // The final damage slot must work on a guardian even
                    // when the fight has no reinforcements or afflictions.
                    if(!pass && a==0 && p.level==RoomCount-1 &&
                        (card==Boon::Detonator || card==Boon::Execute || card==Boon::Shrapnel ||
                         card==Boon::Brushfire || card==Boon::LightningRod ||
                         card==Boon::Purge || card==Boon::Reclaim || card==Boon::GravityWell))continue;
                    const auto* pair=pairFor(card);
                    const bool partner=pair && has(p,pair->other(card));
                    weights[b]=has(p,card)?7:partner?(reactive?9:16):4;
                    total+=weights[b];
                }
            }
            if(!total)return; // corrupt hand, never modulo zero
            int ticket=rolls.pick(total);
            int pick=0;
            while(ticket>=weights[pick])ticket-=weights[pick++];
            seen|=1u<<pick;
            p.choices[a]=Boon(pick);
        }
        p.choosing = true;
    }

    void awardStreet() {
        if(s.street.kind!=StreetKind::None)
            s.trophies|=std::uint8_t(1u<<(unsigned(s.street.kind)-1u));
        for(auto& p:s.players)if(p.active) {
            if(p.scrap<99)++p.scrap;
            if(p.reactor<3)++p.reactor;
        }
    }

    // A hand settles once on the host. A stale or impossible purchase
    // falls back to keeping the scrap, without costing the player a card.
    void settleDeal(int slot,unsigned deal) {
        auto& p=s.players[slot];
        if(p.mutation==Mutation::None) {
            p.mutation=diverMod(p.diver,deal==1);
            return;
        }
        if(isBot(slot) || s.room!=3 || !deal || !canTrade(deal,p.scrap,p.reactor,p.fused))return;
        p.scrap=std::uint8_t(p.scrap-tradeSpec(deal).cost);
        if(deal==1)++p.reactor;
        // Fixed per seat, independent of enemy and imprint draws. A
        // reconnect, a different card or waiting cannot reroll a box.
        unsigned receipt=deal;
        if(deal==6) {
            Dice box{s.seed ^ (0x632be5abu*unsigned(slot+1)) ^ (s.depth*0x541ee995u)};
            receipt+=unsigned(box.pick(3));
        }
        if(deal==2 || receipt==8) {
            p.ultimate=100.f;
            p.shield=std::max(p.shield,45.f);
            if(p.diver==Diver::Rook)p.trait=100.f;
        }
        if(deal==3) {
            p.pact=true;
            p.hp=std::max(1.f,p.hp*.70f);
        }
        if(deal==4)p.mutation=diverMod(p.diver,p.mutation==diverMod(p.diver,false));
        if(deal==5 || receipt==7)p.fused=true;
        trigger(slot,Reaction::Market,p.pos,p.pos,receipt);
    }

    void acquire(int slot, int index, bool announce = true, unsigned deal=0) {
        Player& p = s.players[slot];
        if (!p.choosing || index < 0 || index > 2) return;
        const Boon b = p.choices[index];
        if(b>=Boon::Count)return;
        if(boonMaxed(p,b)) {
            if(announce && !isBot(slot))p.renown=bankReward(p.renown,salvageReward);
        } else {
            const int old=boonPower(p,b);
            if(has(p,b))++p.bonusRanks[unsigned(b)];
            else p.boons |= 1u << unsigned(b);
            if(b==Boon::Carapace) {
                const float gain=float(boonPower(p,b)-old);
                p.maxHp+=gain;
                if(p.hp>0)p.hp=std::min(p.maxHp,p.hp+gain);
            }
            if(b==Boon::Longwave)p.reach=diverReach(p.diver)+boonFraction(p,b);
        }
        ++p.level;
        settleDeal(slot,announce?deal:0);
        p.choosing = false;
        if (announce) event(EventKind::Boon,p.element,p.pos,p.pos,float(b),slot);
    }

    int clearedRooms() const {
        // On entering Choice the sector heal has already happened, but a
        // particular player may or may not have claimed this card yet.
        return s.room-int(s.skipped)+int(s.phase==RunPhase::Choice);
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
        motor[slot].ranks=saved.ranks;
        motor[slot].ranks.advance(int(std::min(120u,s.tick-saved.tick)));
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
        // A captured site revives the party without advancing the room.
        // Restore the stand-up only. Rewards went to the players present.
        if (!living(p) && (s.grid.taken & ~saved.taken)) {
            p.hp=p.maxHp*.55f;
            p.action=Action::Idle;
            p.afflictions={};p.trait=p.shield=p.tempo=0;p.focus=0;
        }
        if (!living(p)) p.invuln=0;
        else if (saved.dropped && combatActive(s) && !returnGuardUsed[slot]) {
            // One load-in window per seat and district. Clean reconnects,
            // repeated losses and downed bodies never renew protection.
            p.invuln=std::max(p.invuln,1.1f);
            returnGuardUsed[slot]=true;
        }
    }

    void setRoster(std::uint8_t mask, std::uint8_t resumeMask, bool remote, const Party& picks,
                   PartyKits alternates, std::uint8_t dropped=0, std::uint8_t bots=0) {
        mask = (mask | (remote ? 0u : 1u)) & ((1u << MaxPlayers)-1u);
        if (mask==roster && remote==remoteRoster && bots==s.bots) return;
        const int oldLead = firstLiving();
        // Remember a safe point in this run even if an entire party leaves
        // between packets. A replacement shouldn't start back at the gate.
        if (oldLead>=0) joinAnchor = s.players[oldLead].pos;
        const float oldScale = scaling();
        const unsigned swapped=s.bots^bots;
        s.bots=bots;
        party = 0;
        for (int i=0; i<MaxPlayers; ++i) {
            if (mask & (1u<<i)) ++party;
            // The constructor's local hero is never a resumable remote seat.
            const bool handoff = (i==0 && remote!=remoteRoster) || (swapped & (1u<<i));
            if (handoff) reservations[i] = {};
            if (s.players[i].active && (handoff || !(mask & (1u<<i)))) {
                // A disconnect cannot dodge a hit or pass its debt to the next occupant.
                settleContact(i,true);
                resolveBursts();
                resetMutationSeat(i);
                resetTeamSeat(i);
                if (!handoff) reservations[i] = {s.players[i],motor[i].offers,s.tick,s.room,clearedRooms(),
                                                 s.grid.taken,bool(dropped & (1u<<i)),false,motor[i].ranks};
                s.players[i] = {};
                motor[i] = {};
                hardware[i]={};
                resetDriveSeat(i);
                resetCascadeSeat(i);
                resetMasterySeat(i);
                use[i]=Use::Free;
                setRoadCall(s.grid,i,RoadCall::Quiet);
                if(s.grid.operatorSlot==i+1){s.grid.hold=0;s.grid.operatorSlot=0;}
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
            if ((resumeMask & (1u<<i)) && saved.fighter.active && s.tick-saved.tick<guestReservationTicks) {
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
            p.hp = p.maxHp = diverHp(p.diver);
            p.reach = diverReach(p.diver);
            p.pos = anchor < 0 ? joinAnchor :
                map.nearestFree(s.players[anchor].pos + dir(float(i)*2.4f)*1.1f,playerRadius);
            p.yaw = yaw(map.rooms[s.room].center-p.pos);
            p.active = true;
            p.invuln = 1.1f;
            motor[i].offers=offerDice(s.seed,i);
            // A genuine drop-in receives a local build at this depth. No retroactive
            // Renown. A returning seat has already restored its exact copy.
            if(s.depth>1){
                const int carried=dropInCards(s.depth);
                for(int n=0;n<carried;++n){
                    offer(i);
                    const int pick=n%3;
                    acquire(i,boonMaxed(p,p.choices[pick])?0:pick,false);
                }
                p.level=1;
            }
            // Drop-ins are at the current tier, with a seeded catch-up build.
            for (int cleared=0; cleared<s.room-int(s.skipped); ++cleared) {
                offer(i);
                acquire(i,0,false);
            }
            catchUpItems(i);
            if (s.phase==RunPhase::Choice) offer(i);
        }
        const float ratio=scaling()/oldScale;
        for (int i=0; i<s.enemyCount; ++i) {
            Enemy& e = s.enemies[i];
            if (swarm(e)) continue;
            if (e.kind==EnemyKind::Boss && guardianRank) {
                resizeGuardian(e);
                continue;
            }
            e.maxHp *= ratio;
            e.hp *= ratio;
        }
        roster = mask;
        remoteRoster = remote;
        if(people()<2)s.grid.calls=0;
        checkFocus();
        if (people()==0) s.eventCount = 0;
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

#include "salvage.inl"
#include "hunting.inl"
#include "encounters.inl"
#include "street_rules.inl"
#include "blacksite_rules.inl"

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

    void cutRelay(int slot,int index,const Enemy& boss) {
        s.grid.relays|=std::uint8_t(1u<<index);
        const bool cut=s.grid.relays==3;
        trigger(slot,cut?Reaction::Blackout:Reaction::Sever,relayPoint(map,index),boss.pos,unsigned(index+1));
        if(cut) {
            for(auto& q:s.players)if(living(q))q.ultimate=std::min(100.f,q.ultimate+25.f);
        } else if(!beamCircuit(s)) {
            auto& diver=s.players[slot];
            diver.dashCd=std::min(.52f,diver.dashCd);
        }
    }

    void severRelay(int slot,Vec2 from,Vec2 to) {
        dashStreet(slot,from,to);
        if(!blackoutLive(s) || beamCircuit(s) || s.grid.relays==3 || lengthSq(to-from)<1.e-7f)return;
        // Only real swept dash motion can authorize a cut. Ordinary steps,
        // aim, impulses and visual extrapolation on a guest never count.
        for(int n=0;n<2;++n) {
            const auto bit=std::uint8_t(1u<<n);
            if(s.grid.relays&bit)continue;
            const auto node=relayPoint(map,n);
            if(segmentDistanceSq(node,from,to)>squared(relayRadius) ||
                !map.clearSegment(to,node))continue;
            for(int j=0;j<s.enemyCount;++j){
                const auto& boss=s.enemies[j];
                if(boss.kind!=EnemyKind::Boss || boss.hp<=0)continue;
                cutRelay(slot,n,boss);
                break;
            }
        }
    }

    void clearRoom() {
        closeStreet();
        resetDrives();
        resetCascades();
        resetMastery();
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
            if(s.siege)for(auto& p:s.players)if(p.active)p.renown=bankReward(p.renown,arcologyReward);
            if(blackoutWon(s))for(auto& p:s.players)if(p.active)
                p.renown=bankReward(p.renown,blackoutReward(s.depth,s.difficulty));
            event(EventKind::Victory,Element::Arc,center,center,float(s.kills));
            return;
        }
        s.phase = RunPhase::Choice;
        s.grid.choiceTicks = 1800;
        for (int i=0; i<MaxPlayers; ++i) {
            Player& p = s.players[i];
            if (!p.active) continue;
            if (!living(p)) revive(i);
            if(p.scrap<99)++p.scrap;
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
        if (people()>1 && s.grid.choiceTicks) --s.grid.choiceTicks;
        bool pending = false;
        for (int i=0; i<MaxPlayers; ++i) {
            if (!s.players[i].choosing) continue;
            const int selected = inputs[i].choice;
            if (selected>=0 && selected<6) {
                Player& p=s.players[i];
                if(selected>=3 && p.risk<0)p.risk=cardRisk(p.choices,selected-3);
                acquire(i,selected%3,true,inputs[i].deal);
            }
            else if (!s.grid.choiceTicks) acquire(i,0);
            else {
                auto& p=s.players[i];
                if(selected==redrawChoice && !p.redrawn){
                    std::uint32_t retired=0;
                    for(auto b:p.choices)retired|=1u<<unsigned(b);
                    offer(i,retired);
                    p.redrawn=true;
                }
                pending=true;
            }
        }
        if (!pending) {
            s.grid.choiceTicks = 0;
            s.phase = RunPhase::Travel;
            ++s.room;
            s.street={};
            s.wave = 0;
            s.objective = map.rooms[s.room].center;
            updateTravel(true);
        }
    }

    void defeat() {
        closeStreet(true);
        resetMutations();
        resetTeam();
        s.phase=RunPhase::Defeat;
        s.grid.hold=s.grid.operatorSlot=0;
        s.grid.rallyTicks=0;
        s.grid.calls=0;
        s.call={};
        for(const Player& p:s.players)if(p.active){
            event(EventKind::Defeat,Element::Corruption,p.pos,p.pos,float(s.kills));
            break;
        }
    }

    void updateTravel(bool force=false) {
        const Room& room = map.rooms[s.room];
        const int lead = firstLiving();
        if(lead<0){defeat();return;}
        if(!force && connectTerminal())return;
        const Vec2 pos=s.players[lead].pos;
        if (force || s.tick%10==0 || lengthSq(s.objective-pos)<0.25f)
            s.objective = map.pathWaypoint(pos,room.center,playerRadius);

        int ready=0,standing=0;
        for(int i=0;i<MaxPlayers;++i){
            const auto& p=s.players[i];
            if(isBot(i) || !living(p))continue;
            ++standing;
            ready+=lengthSq(room.center-p.pos)<squared(room.radius*.85f);
        }
        auto& clock=s.grid.rallyTicks;
        if(!ready){clock=0;return;}
        if(ready<standing) {
            // An early arrival cannot silently veto a slower runner's detour.
            // A hold at expiry can finish, but cancelling it must not reset
            // the countdown if someone is already waiting at the gate.
            if(!clock){clock=rallyDuration;return;}
            if(clock>1 && --clock>1)return;
            if(s.grid.hold)return;
        }
        clock=0;
        s.grid.hold=s.grid.operatorSlot=0;
        beginWave();
    }

#include "stack_rules.inl"
#include "reactions.inl"
#include "drives.inl"
#include "cascades.inl"
#include "teamplay.inl"
#include "mastery.inl"

    void perfect(int slot,Vec2 from) {
        Player& p=s.players[slot];
        Motor& m=motor[slot];
        if(p.action!=Action::Dash || p.phase>.7501f || m.perfect)return;
        m.perfect=true;
        heal(p,0,18);
        p.castCd=std::max(0.f,p.castCd-1.2f);
        p.dashCd=std::max(0.f,p.dashCd-.42f);
        onPerfect(slot);
        if(!motor[slot].overdrive)p.ultimate=std::min(100.f,p.ultimate+12.f*itemPower(p,ItemId::Capacitor));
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
        // A lone diver has to survive all of the extra attacks without a
        // rescue. Keep ground hazards and bargain costs at full strength.
        if(avoidable && poweredArena() && clockRank(s)<=4 && party==1)damage*=.78f;
        damage*=(float(threatDamage(s))*.01f)*(p.risk==0?1.25f:1.f);
        damage*=1.f-std::min(.46f,.06f*itemPower(p,ItemId::Kevlar));
        if(afflicted(p,Affix::Rupture))damage*=1.30f;
        if(p.diver==Diver::Rook && ((p.action==Action::Attack && p.phase<diverAttackEnd(p.diver,p.combo))
                                || (p.action==Action::Cast && p.phase<diverCastPhase(p.diver)))) {
            // On the hard tiers the shield takes the full impact. Swing
            // armour still saves 30% of the damage that reaches Rook.
            const float protectedPart=directorTier()>=2 ? std::max(0.f,damage-p.shield) : damage;
            damage-=.30f*protectedPart;
        }
        // Freeze the hit at the collision tick. Only a server-accepted dash
        // within a bounded one-way flight can cancel it. Continuous ground
        // damage, self-inflicted risks and uncancellable swings never wait.
        if(avoidable && m.graceTicks && combatActive(s) && dodgeAvailable(p,m)) {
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
        breathe(slot,damage);
        p.hurt = 0.18f;
        // The invulnerability window began on the original collision, not
        // on delivery. High RTT cannot lengthen it or swallow another hit.
        p.invuln = std::max(0.f,.36f-float(age)*TickDt);
        event(EventKind::Hurt,element,from,p.pos,damage,slot);
        if (p.hp<=0 && !preventDeath(slot) && !spendHusk(slot)) {
            resetMutationSeat(slot);
            resetTeamSeat(slot);
            p.action = Action::Down;
            p.duration = p.phase = p.chain = 0;
            p.vel = {};
            motor[slot].requestCast = motor[slot].requestCut = motor[slot].requestDash = 0;
            motor[slot].drive={};motor[slot].requestUltimate=0;motor[slot].overdrive=false;p.castingUltimate=false;
            event(EventKind::Down,element,from,p.pos,damage,slot);
        } else if(damage>0 && living(p)){backlash(slot);itemRetaliation(slot);}
    }

    void pickupAndRevive(const std::array<Input,MaxPlayers>& in) {
        for (int slot=0; slot<MaxPlayers; ++slot) {
            Player& p = s.players[slot];
            if (!living(p) || isBot(slot)) continue;
            for (int j=0; j<s.pickupCount;) {
                const Pickup& item = s.pickups[j];
                const bool cache = item.kind==PickupKind::Cache;
                const float range = cache ? 2.35f : 1.45f;
                if (lengthSq(item.pos-p.pos)>range*range || !map.clearSegment(p.pos,item.pos)
                    || (cache && use[slot]!=Use::Cache)
                    || (item.kind==PickupKind::Heal && p.hp>=p.maxHp)
                    || (item.kind==PickupKind::Energy && p.energy>=p.maxEnergy)) { ++j; continue; }
                if (cache) {
                    use[slot]=Use::Spent;
                    for (Player& member : s.players) {
                        heal(member,36,65);
                        member.castCd = member.dashCd = 0;
                    }
                } else if (item.kind==PickupKind::Heal) heal(p,15);
                else {heal(p,0,26);chargeCell(slot);}
                event(EventKind::Pickup,p.element,item.pos,p.pos,float(item.kind),slot,item.id);
                s.pickups[j] = s.pickups[--s.pickupCount];
            }
        }
        for (int slot=0; slot<MaxPlayers; ++slot) {
            Player& p = s.players[slot];
            if (!p.active || p.action!=Action::Down) continue;
            bool near = false, assist = false, humanHelp=false;
            for (int ally=0; ally<MaxPlayers; ++ally) {
                const Player& q = s.players[ally];
                if (living(q) && lengthSq(q.pos-p.pos)<squared(2.5f) && map.clearSegment(q.pos,p.pos)) {
                    if(isBot(ally) && motor[slot].waitingAfterRescue)continue;
                    near = true;
                    humanHelp|=!isBot(ally);
                    assist |= in[ally].interact && use[ally]==Use::Rescue;
                }
            }
            // A tap helps even on a lossy connection. Holding interact
            // doubles progress, bounded independently of input packet rate.
            float& help = motor[slot].assist;
            help = assist ? 0.52f : countdown(help);
            const float rate = help>0 ? 1.25f : 0.625f;
            p.revive = unit(p.revive + TickDt*(near ? rate : -0.72f));
            if (p.revive>=1.0f-1e-5f) {
                revive(slot);
                motor[slot].waitingAfterRescue=!isBot(slot) && !humanHelp;
            }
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

    void combatCharge(int slot,float amount) {
        auto& m=motor[slot];
        if(m.overdrive || amount<=0)return;
        auto& p=s.players[slot];
        const float gain=std::min({amount,m.chargeBudget,100.f-p.ultimate});
        if(gain<=0)return;
        p.ultimate+=gain;
        m.chargeBudget-=gain;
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
            driveKill(slot,e.pos);
            combatCharge(slot,1.75f);
        }
    }

    void defeatEnemy(int i, int slot, Element element, Vec2 from, float damage) {
        Enemy& e = s.enemies[i];
        fall(i,slot,element,from,damage);
        // A guardian's infinite brood cannot be used as an item printer.
        if(e.kind==EnemyKind::Boss || s.grid.raid || s.phase==RunPhase::Travel || s.room<RoomCount-1)
            salvageDrop(e);
        if (e.kind==EnemyKind::Boss && s.room==RoomCount-1) {
            // On INSANE tiers all living guardians sustain the brood. Never
            // resolve another guardian as a summoned add.
            for(int j=0;j<s.enemyCount;++j)
                if(s.enemies[j].kind==EnemyKind::Boss && s.enemies[j].hp>0)return;
            // The Choir sustains its brood. Let the killing blow end the
            // fight instead of making the party hunt a last stray spitter.
            for (int j=0; j<s.enemyCount; ++j)
                if (s.enemies[j].hp>0) fall(j,slot,Element::Corruption,e.pos,s.enemies[j].hp);
            return;
        }
        if (slot>=0 && s.players[slot].active) {
            Player& p = s.players[slot];
            auto& recovery=motor[slot].ranks.reclaim;
            if(has(p,Boon::Reclaim) && !recovery && p.hp<p.maxHp) {
                heal(p,float(boonPower(p,Boon::Reclaim)));
                recovery=60;
            }
            itemKill(slot,e);
            cascadeKill(slot,e.pos);
            if (has(p,Boon::Detonator) && p.kills%5==0 && burstCount<MaxEnemies)
                bursts[burstCount++]={e.pos,slot};
            if ((e.burning>0 || (p.diver!=Diver::Mote && element==Element::Fire)) && has(p,Boon::Brushfire)) {
                const float radius=boonFraction(p,Boon::Brushfire);
                event(EventKind::Blast,Element::Fire,e.pos,e.pos,radius,slot);
                for (int j=0; j<s.enemyCount; ++j) {
                    const Enemy& nearby = s.enemies[j];
                    if (nearby.hp>0 && lengthSq(nearby.pos-e.pos)<squared(radius+nearby.radius)
                        && map.clearSegment(e.pos,nearby.pos)) ignite(j,slot,e.pos);
                }
            }
        }
        const bool elite = e.kind==EnemyKind::Elite;
        // Even an elite is a chance, not a guaranteed refill. Charge the
        // wave on drop so collecting it cannot restart the loot budget.
        const int roll=dice.pick(difficultyTuning(s.difficulty).waves.healOdds);
        if (roll<(elite ? 3 : 1) && director.healsDropped<healDropLimit(s.difficulty,people())) {
            drop(PickupKind::Heal,e.pos);
            ++director.healsDropped;
        } else if (dice.pick(6)==0) drop(PickupKind::Energy,e.pos);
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
        if(direct)amount*=itemAttack(p,e);
        if(isBot(slot))amount*=companionDamage();
        if(p.pact)amount*=1.25f;
        // A Warden can only brace against an ordinary strike from the front.
        // Powers, dashes, flanks and incapacitation open the shield.
        if(direct && e.kind==EnemyKind::Warden && e.action!=EnemyAction::Stagger &&
           e.action!=EnemyAction::Recover && p.action==Action::Attack &&
           dot(dir(e.yaw),normalized(p.pos-e.pos))>.30f) {
            amount*=.32f;stun=shove=0;
            if(e.hurt<=0)trigger(slot,Reaction::Block,p.pos,e.pos,e.id);
        }
        if(e.kind==EnemyKind::Boss) {
            amount*=guardianDamageScale(s);
            if(guardianVulnerable(s,e))amount*=1.f+.01f*guardianRecoveryBonus;
            if(direct)tyrantHit(e,slot);
        }
        if (e.corrupted>0) amount *= 1.16f;
        if (has(p,Boon::OpenCircuit) && (e.burning>0 || e.corrupted>0)) amount *= 1.f+boonFraction(p,Boon::OpenCircuit);
        if (direct && p.diver!=Diver::Mote && elem==Element::Corruption) {
            if (e.corrupted<=0) event(EventKind::Corrupt,elem,from,e.pos,3,slot,e.id);
            e.corrupted = 3.0f;
            const float stolen = std::min(1.45f,motor[slot].siphon);
            heal(p,stolen * (1.f+boonFraction(p,Boon::BloodRoot)));
            motor[slot].siphon -= stolen;
        }
        if (direct && p.diver!=Diver::Mote && elem==Element::Fire) ignite(i,slot,from);
        e.hurt = direct ? 0.13f : 0.055f;
        if (direct) event(EventKind::Hit,elem,from,e.pos,amount,slot,e.id);
        // Credit health actually removed. Overkill and an ultimate's own
        // impact cannot immediately refill the ability that produced them.
        combatCharge(slot,.068f*std::min(amount,e.hp));
        if(direct)cascadeContact(slot,i,elem);
        e.hp -= amount;
        if(e.hp>0 && e.kind!=EnemyKind::Boss && has(p,Boon::Execute) && e.hp<e.maxHp*boonFraction(p,Boon::Execute)) {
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
        const int count = 2+boonPower(p,Boon::LightningRod);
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
#include "mutations.inl"

#include "tyrants.inl"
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
        if (beam && h.id==relayOrder.shot) landRelayBeam(h,data);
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

#include "site_machines.inl"

    void updateHazards() {
        updateSiteMachine();
        // Newly spawned tells share their first displayed frame with Windup.
        // Cancelled hazards already at phase 1 are removed without detonating.
        for (int i=0; i<s.hazardCount; ++i) {
            Hazard& h = s.hazards[i];
            Payload& data = payload[i];
            if (s.phase==RunPhase::Combat && s.remaining==0 && !reinforcementsPending()) break;
            if (data.born==s.tick || h.phase>=1) continue;
            h.phase = advance(h.phase,h.duration);
            if(s.grid.raid && siteMachineHazard(h,data))continue;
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

    void advanceEnemies() {
        pathsLeft=2;
        const int before = s.enemyCount;
        for (int i=0; i<before; ++i) {
            const auto from=s.enemies[i].pos;
            updateEnemy(i);
            moteChillStep(i,from);
        }
    }
    void compactEnemies() {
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
    }
    void updateCombat() {
        updateTyrants();
        updateRelayOrder();
        advanceEnemies();
        updateHazards();
        updateCascades();
        resolveBursts();
        updateStreet();
        compactEnemies();
        const int lead = firstLiving();
        if(lead<0){defeat();return;}
        if(updateRaidObjective())return;
        updateDirector();
        if (s.remaining==0 && !reinforcementsPending()) {
            if (nextWave<=0) {
                nextWave = s.wave<s.waveTotal ? 1.1f : 0.52f;
                resetMutations();
                resetTeam();
                // No hostile aftermath can kill a party after the last foe.
                s.hazardCount = 0;
            }
            nextWave = countdown(nextWave);
            if (nextWave<=0) {
                if (s.grid.raid) finishRaid();
                else if (s.wave<s.waveTotal) beginWave();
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
        bool seatFreed=false;
        for (auto& saved : reservations)
            if (saved.fighter.active && s.tick-saved.tick>=guestReservationTicks) {
                saved={};
                seatFreed=true;
            }
        if(seatFreed && guardianRank)
            for(int i=0;i<s.enemyCount;++i)
                if(s.enemies[i].kind==EnemyKind::Boss)resizeGuardian(s.enemies[i]);
        if(seatFreed && requestedBots>botCount())refreshCrew();
        if (s.phase==RunPhase::Choice) { choice(inputs); return; }
        if(s.runTicks!=std::numeric_limits<std::uint32_t>::max())++s.runTicks;
        advanceGrid();
        for(int i=0;i<MaxPlayers;++i) {
            const int focus=inputs[i].lootFocus;
            if(s.players[i].active && focus>=0 && focus<=int(LootFocus::Brawl))
                s.players[i].items.focus=LootFocus(focus);
        }
        if(signalBoss(inputs))return;
        masteryStep();
        updateTeam(inputs);
        for (int slot=0; slot<MaxPlayers; ++slot) {
            auto& m=motor[slot];
            m.chargeBudget=std::min(100.f,m.chargeBudget+30.f*TickDt);
            m.ranks.advance();
            itemStep(slot);
            updateHero(slot,inputs[slot]);
            mutationStep(slot,inputs[slot]);
            settleContact(slot);
            resolveBursts();
        }
        readUse(inputs);
        if(!rescueWindow(inputs)){defeat();return;}
        pickupAndRevive(inputs);
        if(combatActive(s)) {
            updateDrives();
            resolveBursts();
        }
        if (s.phase==RunPhase::Travel) {
            if(people()>1 && siteOpen(s)){
                for(int i=0;i<MaxPlayers;++i)
                    if(living(s.players[i]) && inputs[i].callRoute)
                        setRoadCall(s.grid,i,nextCall(roadCall(s.grid,i)));
            }
            huntRoad();
            updateTravel();
        } else updateCombat();
    }
};

Sim::Sim(const Map& map,Diver local,bool alternate,std::uint32_t depth,std::uint32_t first,std::uint8_t tune,Difficulty difficulty)
    // Starting directly at a deep district is a benchmark/practice
    // entry. Real runs always start at zero and carry their exact clock.
    : impl(std::make_unique<Impl>(map,state,local,alternate,depth,first,tune,difficulty,
            std::min(1000u,extraDepth(depth))*clockRankTicks)) {}
Sim::~Sim() = default;
void Sim::setRoster(std::uint8_t mask, std::uint8_t resumeMask, Party picks,PartyKits alternates,std::uint8_t dropped) {
    impl->crewRoster(mask,resumeMask,false,picks,alternates,dropped);
}
void Sim::setRemoteRoster(std::uint8_t mask, std::uint8_t resumeMask, Party picks,PartyKits alternates,std::uint8_t dropped) {
    impl->crewRoster(mask,resumeMask,true,picks,alternates,dropped);
}
void Sim::setBots(int count,int partnerIndex) {
    impl->partnerIndex=count==1?std::clamp(partnerIndex,0,2):0;
    impl->requestedBots=std::clamp(count,0,MaxPlayers-1);
    impl->refreshCrew();
}
bool Sim::enterArcology(Map& storage) {
    if(state.siege || !blackoutWon(state) || !nextDistrict(storage))return false;
    state.siege=true;
    state.bossForm=BossForm::Guardian;
    state.tyrant=expeditionTyrant(state.runSeed,state.depth,true);
    return true;
}
bool Sim::nextDistrict(Map& storage) {
    if(state.phase!=RunPhase::Victory || !impl->roster ||
       state.depth==std::numeric_limits<std::uint32_t>::max())return false;
    // Copy only the carried data before replacing map storage. The caller may
    // reuse the same Map the old Sim borrowed. A new district has no old
    // hazards, AI, buffered input or queued rewards. Only a live transport
    // reservation may follow the party into the very next district.
    const auto old=state.players;
    const auto elapsed=state.runTicks;
    unsigned arsenal=0;
    const auto dryKills=impl->dryKills;
    const auto bots=state.bots;
    const auto grudge=state.grudge, trophies=state.trophies;
    const auto requested=impl->requestedBots;
    const int partnerIndex=impl->partnerIndex;
    const auto held=impl->reservations;
    const auto endTick=state.tick;
    for(int i=0;i<MaxPlayers;++i) {
        const auto& kept=held[i];
        const bool returning=kept.dropped && !kept.crossed && kept.fighter.active &&
                             endTick-kept.tick<guestReservationTicks;
        if(!old[i].active && !returning)continue;
        const auto& survivor=old[i].active?old[i]:kept.fighter;
        arsenal=std::max(arsenal,std::min(255u,unsigned(itemTotal(survivor))));
    }
    // The last captured hardware survives one crossing. An inherited
    // drive never propagates on its own when the crew skips all raids.
    Drive legacy=Drive::None;
    for(int i=0;i<RoomCount-1;++i)
        if(state.grid.taken & (1u<<i))legacy=routeDrive(state,i);
    const Difficulty difficulty=state.difficulty;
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
    impl=std::make_unique<Impl>(storage,state,party[0],old[0].alternate,depth,seed,old[0].tune,difficulty,elapsed,arsenal);
    impl->dryKills=dryKills;
    state.grid.legacy=legacy;
    state.grudge=grudge;
    state.trophies=trophies;
    impl->requestedBots=requested;
    impl->partnerIndex=partnerIndex;
    impl->setRoster(mask,0,remote,party,variants,0,bots);
    for(int i=0;i<MaxPlayers;++i) {
        const auto& saved=held[i];
        const auto age=endTick-saved.tick;
        const bool present=state.players[i].active;
        if(!present && (!saved.dropped || saved.crossed || !saved.fighter.active ||
                        age>=guestReservationTicks))continue;
        const auto& previous=present?old[i]:saved.fighter;
        // Never materialize an absent player in the new room. Rebuild the
        // same carried kit privately, including every earned rank.
        Player& p=present?state.players[i]:impl->reservations[i].fighter;
        p.active=true;
        p.diver=previous.diver;p.alternate=previous.alternate;p.tune=previous.tune;
        p.boons=previous.boons;
        p.mutation=previous.mutation;
        p.fused=previous.fused;
        p.reactor=previous.reactor;
        p.scrap=previous.scrap;
        p.bonusRanks=previous.bonusRanks;
        p.items=previous.items;
        p.items.spent=false;
        p.hp=p.maxHp=diverHp(p.diver)+float(boonPower(p,Boon::Carapace));
        p.reach=diverReach(p.diver)+boonFraction(p,Boon::Longwave);
        p.element=previous.element;
        p.ultimate=previous.ultimate;
        p.renown=previous.renown;
        if(present)impl->motor[i].next=p.element;
        else {
            auto& next=impl->reservations[i];
            next.dropped=next.crossed=true;
            next.tick=0u-age; // charge both districts against one simulation budget
            p.pos=storage.nearestFree(storage.spawn+dir(float(i)*2.4f)*1.1f,playerRadius);
            p.yaw=yaw(storage.rooms[0].center-p.pos);
            // Match the rolls spent preparing an active seat's starting
            // rack. A disconnect cannot reroll the next draft.
            next.offers=offerDice(state.seed,i);
            for(int card=0;card<dropInCards(depth);++card)
                for(std::size_t draw=0;draw<p.choices.size();++draw)next.offers.next();
        }
    }
    if(requested>impl->botCount())impl->refreshCrew();
    return true;
}
void Sim::setLinkRtt(int slot,int milliseconds) {
    if(slot<0 || slot>=MaxPlayers || (!impl->remoteRoster && slot==0))return;
    // Subtract a normal two-frame scheduling margin. A ten-tick maximum
    // (167 ms) applies even on a stalled or deliberately delayed link.
    impl->motor[slot].graceTicks=((std::clamp(milliseconds,40,374)-40)*30+500)/1000;
}
Sim::DodgeStats Sim::dodgeStats() const {return impl->dodges;}
void Sim::step(const std::array<Input,MaxPlayers>& inputs) {
    if(state.bots || impl->party>1)impl->stepCrew(inputs);
    else impl->step(inputs);
}

} // namespace ml
