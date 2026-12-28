#pragma once
#include "map.hpp"
#include "boons.hpp"
#include "divers.hpp"
#include "themes.hpp"
#include "difficulty.hpp"
#include "items.hpp"
#include "grid.hpp"
#include "overdrive.hpp"
#include <algorithm>
#include <memory>
#include <limits>
#include <type_traits>
// Public simulation contract. Metres, radians (+X toward +Z), seconds.
namespace ml {
inline constexpr int MaxPlayers=4, MaxEnemies=128, MaxHazards=96, MaxPickups=32, MaxEvents=192;
inline constexpr float TickDt=1.0f/60.0f;
inline constexpr std::uint32_t guestReservationTicks=60u*60u; // simulation cap in addition to the ticket deadline
// Optional admission receipt. Distinguishes delayed earnings from a clear
// the party earned while this seat was away. Never part of a world snapshot.
struct MissedClears { bool current{}, previous{}; };
using Party = std::array<Diver,MaxPlayers>;
// Three four-bit planes. The first is the weapon kit, the others swap
// mobility and ultimate relative to that kit without changing the weapon.
using PartyKits = std::uint16_t;
constexpr PartyKits seatKits(int seat,bool alternate,std::uint8_t tune) {
    return seat>=0 && seat<MaxPlayers ? static_cast<PartyKits>(
        (unsigned(alternate) | ((tune&1u)<<4u) | ((tune&2u)<<7u)) << seat) : 0;
}
inline constexpr const char* RoomNames[RoomCount]={"Silt Gate","The Kilns","Jackal Row","The Cut","Motherwell"};
enum class Element : uint8_t { Arc, Fire, Corruption };
enum class Action : uint8_t { Idle, Run, Attack, Dash, Cast, Down };
enum class EnemyKind : uint8_t { Hound, Spitter, Brute, Elite, Boss, Raider, Gunner, Drone, Breaker, Warden, Hexer, Skater, Howitzer, Leech, Conduit };
inline constexpr int enemyKindCount=int(EnemyKind::Conduit)+1;
enum class Affix : uint8_t { None, Snare, Siphon, Static, Rupture };
enum class EnemyAction : uint8_t { Idle, Chase, Windup, Strike, Recover, Stagger, Dead };
enum class HazardKind : uint8_t { Bolt, Slam, Beam, Pool, Fire, Corruption, Shockwave };
enum class PickupKind : uint8_t { Heal, Energy, Cache };
enum class EventKind : uint8_t { Swing, Dash, Cast, Hit, Kill, Hurt, Chain, Ignite, Corrupt, Blast,
    EnemyAttack, Spawn, Pickup, Down, Revive, Clear, Boon, Victory, Defeat, Rail, Quake, Ultimate, Trigger, Spell, Salvage };
inline constexpr int eventKindCount=int(EventKind::Salvage)+1;
// Trigger events carry the reaction in value. The simulation resolves damage
// separately, so these presentation cues can be safely dropped or replayed.
enum class Reaction : uint8_t { Cadence, Bastion, LockOn, Detonator, Slipmine,
    Lifeline, FluxShield, Feedback, GravityWell, Execute, Purge, Echo,
    Snare, Siphon, Static, Rupture, Block, Backfire,
    Wire, Mortar, Graft, Lens, Hunter, Vortex, RaidStart, DriveWon, Overload, Unhook, Brace, Sidestep, Sever, Blackout,
    Scissor, Guillotine, Scrap, Foundry, Recall, Ricochet,
    SparkRun, Fireburst, GravityRift, Assist, StreetStart, StreetWon, StreetLost, Tyrant, Market, Link, Drone, Count };
static_assert(unsigned(Reaction::Count)<=64);
enum class RunPhase : uint8_t { Combat, Choice, Travel, Victory, Defeat };
inline constexpr std::int8_t redrawChoice=6; // one new hand per district, per diver
struct Input {
    Vec2 move{}; float aim{}; // yaw
    bool attack{}, cast{}, dash{}, interact{}, cycle{};
    int8_t element{-1}, choice{-1}; // choices 3..5 accept the corresponding risk
    bool ultimate{}, proceed{}, callRoute{}; // one crew signal, never a terminal hold
    std::uint8_t deal{}; // accompanies the choice or the victory confirm
    bool summon{}; // held input, not a one-shot event
    std::int8_t lootFocus{-1}; // -1 leaves the current signal untouched
};
// Visual source for a short handoff between interrupted poses. Only Impact
// populates this on a displayed copy. The simulation and network ignore it.
struct PoseSource {
    Vec2 vel{};
    float stride{}, phase{}, chain{}, begin{}, end{};
    Action action{};
    Element element{};
    int combo{};
};
struct Player {
    bool active{};
    Vec2 pos{}, vel{}; float yaw{}, stride{};
    float hp{100}, maxHp{100}, energy{100}, maxEnergy{100};
    Element element{Element::Arc};
    Action action{Action::Idle}; int combo{};
    float phase{}, duration{}, chain{}; // phase 0..1, duration seconds, chain grace seconds
    float dashCd{}, castCd{}, invuln{}, hurt{}, revive{};
    bool choosing{}, redrawn{}; std::array<Boon,3> choices{};
    std::array<std::uint8_t,boonCount> bonusRanks{}; // copies after the first, indexed by Boon
    int level{1}, kills{}; float reach{3.3f}; uint32_t boons{}; // acquired boon bitmask
    PoseSource from{};
    Diver diver{Diver::Vesper};
    std::uint8_t charge{}; // Pressure or rail capacitor segments, 0..3
    bool alternate{};
    std::uint8_t tune{};
    bool castingUltimate{};
    [[nodiscard]] constexpr bool altMobility()const{return alternate!=bool(tune&1);}
    [[nodiscard]] constexpr bool altUltimate()const{return alternate!=bool(tune&2);}
    int risk{-1};
    float ultimate{};
    std::uint32_t renown{};
    std::array<float,4> afflictions{}; // Affix minus one, seconds of exposure.
    float trait{}, shield{}, tempo{};    // Mechanic progress, barrier, combo window.
    std::uint32_t focus{};             // Marked enemy, never an array index.
    std::uint8_t procMask{};           // Per-district passive state.
    Mutation mutation{};
    std::uint8_t reactor{}, scrap{};
    bool pact{}, fused{};
    std::uint8_t linkTicks{};
    Vec2 pin{};
    std::uint16_t pinTicks{};
    Inventory items{};
    bool showcase{}; // Local menu pose only. Never enters packets or the simulation.
};
constexpr int itemStacks(const Player& p,ItemId id) {
    return validItem(id)?p.items.copies[unsigned(id)]:0;
}
constexpr int itemTotal(const Player& p) { return inventoryCount(p.items); }
// Large stacks keep growing, with softer gains after the first copy.
constexpr float itemPower(const Player& p,ItemId id) {
    const int n=itemStacks(p,id);
    return n ? 1.f+float(n-1)/(1.f+.10f*float(n-1)) : 0.f;
}
constexpr int huskPercent(const Player& p) {
    return std::min(65,20+5*itemStacks(p,ItemId::Husk));
}
constexpr int boonRank(const Player& p,Boon b) {
    if(b>=Boon::Count || !(p.boons & (1u<<unsigned(b))))return 0;
    return 1+p.bonusRanks[unsigned(b)];
}
constexpr int boonPower(const Player& p,Boon b){return boonValue(b,boonRank(p,b));}
constexpr int boonTotal(const Player& p) {
    int n=0;
    for(int i=0;i<boonCount;++i)n+=boonRank(p,Boon(i));
    return n;
}
constexpr bool boonMaxed(const Player& p,Boon b){return boonRank(p,b)>=boonCap(b);}
constexpr bool installed(const Player& p,Mutation m){
    return p.mutation==m || (p.fused && p.mutation!=Mutation::None &&
                            (diverMod(p.diver,false)==m || diverMod(p.diver,true)==m));
}

struct Enemy {
    uint32_t id{};
    EnemyKind kind{}; EnemyAction action{};
    Vec2 pos{}, vel{}, target{};
    float yaw{}, hp{}, maxHp{}, radius{}, stride{};
    float phase{}, duration{}, hurt{}, burning{}, corrupted{};
    Affix affix{};
    BossForm bossForm{};
    int pattern{}, stage{}; // attack variation (-1 for gate idle), boss stage
};
struct Hazard {
    uint32_t id{}; HazardKind kind{}; Element element{};
    Vec2 pos{}, to{}, vel{};
    float radius{}, phase{}, duration{};
    bool hostile{true};
    bool relayShot{}; // Only the dedicated guardian tell can light a tower.
};
struct Pickup {
    uint32_t id{}; PickupKind kind{};
    Vec2 pos{};
};
struct Event {
    EventKind kind{}; Element element{};
    Vec2 from{}, to{};
    float value{}; // damage, intensity or radius
    int slot{-1}; uint32_t id{}; // player owner / target entity
};
enum class CallPhase : std::uint8_t { Quiet, Calling, Jammed, Answered };
struct BanditCall {
    static constexpr int duration=330; // ticks from first emergence
    static constexpr int bonus=12;     // percentage points of ultimate charge
    CallPhase phase{};
    std::uint32_t target{};
    int ticks{}, strength{};
    constexpr bool marks(std::uint32_t id) const {
        return phase==CallPhase::Calling && target==id;
    }
};
inline constexpr int patrolGrace=8*60;
struct State {
    uint32_t seed{}, tick{};
    std::uint32_t runTicks{}; // Gameplay time, carried across districts.
    int patrolTicks{patrolGrace}; // Time to the next arrival while on a road.
    std::uint16_t summonTicks{}; // Consecutive ticks of the captain's signal.
    std::uint8_t skipped{}; // No draft or catch-up rewards for skipped streets.
    std::uint8_t arsenal{}; // Highest personal item count so far, capped for pressure.
    uint32_t depth{1}, runSeed{};
    RunPhase phase{RunPhase::Combat};
    Difficulty difficulty{Difficulty::Standard};
    BossForm bossForm{};
    int waveTotal{2}, reinforcements{};
    BanditCall call{};
    GridState grid{};
    std::uint8_t bots{}; // active AI seats, always simulated on the authority
    StreetState street{};
    FocusOrder focusOrder{};
    // Hunter escapes, the one-based elective vault road, and the run's
    // collection of street trophies. Carried by the host across crossings.
    std::uint8_t grudge{}, vaultRoad{}, trophies{};
    Tyrant tyrant{};
    bool siege{};
    int room{}, wave{}, remaining{}, kills{};
    Vec2 objective{}; // next reachable waypoint
    std::array<Player,MaxPlayers> players{};
    int enemyCount{}, hazardCount{}, pickupCount{}, eventCount{};
    std::array<Enemy,MaxEnemies> enemies{};
    std::array<Hazard,MaxHazards> hazards{};
    std::array<Pickup,MaxPickups> pickups{};
    std::array<Event,MaxEvents> events{}; // THIS tick only. Counts indicate active prefix.
};
static_assert(std::is_trivially_copyable_v<State>);

// A road remains open during a patrol. Include the last falling body so
// the killing hit can finish its drive and reactor effects before cleanup.
// Room zero never has a road leading to it.
constexpr bool combatActive(const State& s) {
    return s.phase==RunPhase::Combat ||
           (s.phase==RunPhase::Travel && s.room>0 && (s.remaining>0 || s.enemyCount>0));
}

inline constexpr float droneRange=12.f;
inline bool droneActive(const State& s,int slot) {
    if(!combatActive(s) || !s.remaining || unsigned(slot)>=MaxPlayers ||
       (s.bots&(1u<<slot)) || !s.players[slot].active || s.players[slot].action!=Action::Down)return false;
    for(const auto& p:s.players)if(p.active && p.hp>0 && p.action!=Action::Down)return true;
    return false;
}
inline int droneAim(const State& s,const Map& map,Vec2 origin,float aim) {
    if (!std::isfinite(aim)) return -1;
    const Vec2 axis=dir(aim);
    int best=-1;
    float score=std::numeric_limits<float>::max();
    for (int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if (e.hp<=0 || e.action==EnemyAction::Dead) continue;
        const Vec2 delta=e.pos-origin;
        const float along=dot(delta,axis);
        if (along<=0 || lengthSq(delta)>droneRange*droneRange) continue;
        const float side=std::abs(delta.x*axis.z-delta.z*axis.x);
        const float miss=std::max(0.f,side-e.radius)/along;
        if (miss>.32f) continue;
        // Favour a body under the reticle, with a small bias for nearer
        // threats. Stable IDs keep ties independent of compaction order.
        const float rank=miss+.0075f*along;
        if (rank>score || (rank==score && best>=0 && e.id>=s.enemies[best].id)) continue;
        if (!map.clearSegment(origin,e.pos)) continue;
        best=i;
        score=rank;
    }
    return best;
}

constexpr Drive routeDrive(const State& s,int road){return siteDrive(s.seed,road,s.grid.legacy);}
// Roll separately from loot and terrain. Only the middle roads can reveal a
// Vault, so an optional Vault can never remove a district's Survival site.
constexpr RaidKind raidKind(const State& s,int road) {
    if(road<0 || road>=RoomCount-1 || s.siege || s.vaultRoad==road+1)return RaidKind::Sweep;
    std::uint32_t key=s.seed^(s.depth*0x9e3779b9u);
    key=(key^(key>>16))*0x7feb352du;
    key^=key>>15;
    if(road==((key&1u) ? 0 : 3))return RaidKind::Survival;
    if(road==((key&2u) ? 1 : 2))return RaidKind::Bounty;
    return RaidKind::Sweep;
}
constexpr float raidReach(const Room& site){return site.radius+3.5f;}
inline bool raidOccupied(const State& s,const Map& map) {
    if(!s.grid.raid || s.room<1 || s.room>=RoomCount)return false;
    const Room& site=map.sites[s.room-1];
    const float reach=raidReach(site);
    for(int i=0;i<MaxPlayers;++i){
        const auto& p=s.players[i];
        if(p.active && p.hp>0 && p.action!=Action::Down && !(s.bots&(1u<<i)) &&
           lengthSq(p.pos-site.center)<=reach*reach)return true;
    }
    return false;
}
constexpr bool hasDrive(const State& s,Drive d){return (installedDrives(s.grid,s.seed)&driveBit(d))!=0;}
constexpr bool siteOpen(const State& s){
    return s.phase==RunPhase::Travel && s.room>=1 && s.room<RoomCount && !(s.grid.taken & (1u<<(s.room-1)));
}
constexpr bool bossFight(const State& s){return s.room==RoomCount-1 && !s.grid.raid;}
// A phase break can cancel the attack. Only a completed strike opens
// this window, using the same action and health visible to guests.
inline constexpr int guardianRecoveryBonus=50; // percent
inline constexpr bool guardianVulnerable(const State& s,const Enemy& e){
    return s.phase==RunPhase::Combat && bossFight(s) && s.depth>=3 &&
           s.difficulty!=Difficulty::Story && e.kind==EnemyKind::Boss &&
           e.hp>0 && e.action==EnemyAction::Recover;
}

// A full circuit spans four districts. The last detour opts the
// team into a shielded guardian with two physical breakers at its flanks.
constexpr bool circuitEnd(const State& s){return s.depth>0 && s.depth%4u==0;}
// Can be previewed before taking the last road. Only a live Blackout
// switches the actual relays from dash contact to the guardian's beam.
inline constexpr bool beamCircuit(const State& s){
    return s.difficulty!=Difficulty::Story && s.depth>0 && s.depth%8u==0;
}
constexpr bool blackoutContract(const State& s){
    return circuitEnd(s) && bossFight(s) && (s.grid.taken & 8u);
}
constexpr bool blackoutLive(const State& s){
    return blackoutContract(s) && s.phase==RunPhase::Combat && s.remaining>0;
}
constexpr bool blackoutWon(const State& s){
    return blackoutContract(s) && s.grid.relays==3 && s.phase==RunPhase::Victory;
}
inline constexpr float relayRadius=1.36f;
inline Vec2 relayPoint(const Map& map,int index){
    const auto& room=map.rooms.back();
    const auto delta=room.center-map.rooms[RoomCount-2].center;
    const auto axis=lengthSq(delta)>.01f?normalized(delta):Vec2{1,0};
    const auto perpendicular=Vec2{-axis.z,axis.x};
    return room.center+perpendicular*((index==0?-1.f:1.f)*std::min(4.75f,room.radius*.52f));
}
// These dimensions are exact on the snapshot grid, distinct from the
// drone, roaming bosses and ordinary breaker lines. The host additionally
// verifies the identity and owner of the specific shot at impact.
inline constexpr float relayBeamRadius=.8125f;
inline constexpr bool isRelayBeam(const Hazard& h){
    return h.relayShot && h.hostile && h.kind==HazardKind::Beam && h.element==Element::Arc &&
           h.radius==relayBeamRadius && h.duration==1.f;
}
inline bool relayBeamHits(const Hazard& h,const Map& map,int index){
    if(unsigned(index)>=2 || !isRelayBeam(h))return false;
    const Vec2 node=relayPoint(map,index), span=h.to-h.pos;
    const float size=lengthSq(span);
    if(size<1.e-6f)return false;
    const float t=std::clamp(dot(node-h.pos,span)/size,0.f,1.f);
    constexpr float reach=relayBeamRadius+.20f;
    return lengthSq(node-(h.pos+span*t))<=reach*reach && map.clearSegment(h.pos,node);
}
inline bool relayThreatened(const State& s,const Map& map,int index){
    if(unsigned(index)>=2 || !beamCircuit(s) || !blackoutLive(s) || (s.grid.relays&(1u<<index)))return false;
    for(int i=0;i<s.hazardCount;++i)
        if(s.hazards[i].phase<1.f && relayBeamHits(s.hazards[i],map,index))return true;
    return false;
}
constexpr float guardianDamageScale(const State& s){
    return !blackoutContract(s)||s.grid.relays==3?1.f:s.grid.relays?.75f:.50f;
}

// Display and simulation share one interaction test. A diver running
// through the station to reach a cache has to brake to operate the panel.
enum class Interaction : std::uint8_t { None, Rescue, Terminal, Cache };
inline Interaction interactionTarget(const State& s,const Map& map,int slot){
    if(slot<0 || slot>=MaxPlayers)return Interaction::None;
    const auto& p=s.players[slot];
    if(!p.active || p.hp<=0 || p.action==Action::Down)return Interaction::None;
    for(const auto& q:s.players)if(q.active && q.action==Action::Down &&
        lengthSq(p.pos-q.pos)<2.5f*2.5f && map.clearSegment(p.pos,q.pos))
        return Interaction::Rescue;
    bool terminal=false;
    float range=0;
    if(siteOpen(s) && p.action!=Action::Dash && lengthSq(p.vel)<=terminalSpeed*terminalSpeed){
        const auto& site=map.sites[s.room-1];
        range=lengthSq(site.center-p.pos);
        terminal=site.radius>=4.f && range<=terminalReach*terminalReach && map.clearSegment(p.pos,site.center);
    }
    for(int j=0;j<s.pickupCount;++j) {
        const auto& item=s.pickups[j];
        if(item.kind!=PickupKind::Cache)continue;
        const float d=lengthSq(p.pos-item.pos);
        if(d<=2.35f*2.35f && (!terminal || d<range) && map.clearSegment(p.pos,item.pos))
            return Interaction::Cache;
    }
    return terminal?Interaction::Terminal:Interaction::None;
}
constexpr int terminalHoldTicks(const State& s) {
    int count=0;
    for(int i=0;i<MaxPlayers;++i)if(s.players[i].active && !(s.bots&(1u<<i)))++count;
    return count>1?crewHoldTicks:raidHoldTicks;
}
constexpr bool tracing(const State& s) {
    if(s.phase!=RunPhase::Combat || !heatInterval(s.difficulty))return false;
    for(int i=0;i<MaxPlayers;++i)
        if(!(s.bots&(1u<<i)) && s.players[i].active && s.players[i].action==Action::Down)return false;
    return true;
}
constexpr int heatLevel(const State& s){return heatLevel(s.grid,s.difficulty);}

// A dash can pass through the Choir. Ordinary footwork slides along its
// carapace. Limit the correction per step so a dash that finishes inside
// the boss can recover without a one-frame relocation.
inline Vec2 separateFromChoir(const Map& map,const State& scene,Vec2 at,float maxPush) {
    if(scene.room!=RoomCount-1 || maxPush<=0.f)return at;
    for(int i=0;i<scene.enemyCount;i++){
        const auto& e=scene.enemies[i];
        if(e.kind!=EnemyKind::Boss || e.hp<=0.f)continue;
        const float clearance=e.radius+.52f;
        Vec2 delta=at-e.pos;
        const float d=length(delta);
        if(d<clearance) {
            const auto axis=d>.001f?delta/d:Vec2{1.f,0.f};
            at=map.move(at,axis*std::min(maxPush,clearance-d));
        }
    }
    return at;
}
class Sim {
public:
    State state{};
    explicit Sim(const Map& map, Diver local=Diver::Vesper, bool alternate=false, std::uint32_t depth=1, std::uint32_t runSeed=0, std::uint8_t tune=0, Difficulty difficulty=Difficulty::Standard); // borrowed for the lifetime of the simulation
    ~Sim();
    Sim(const Sim&)=delete; Sim& operator=(const Sim&)=delete;
    // Host only. Set a resume bit only when transport matches a returning
    // guest to their vacated seat. Unmarked arrivals always start fresh.
    // On departure identify transport losses separately from clean exits.
    void setRoster(uint8_t mask, uint8_t resumeMask=0, Party party={}, PartyKits alternates=0,
                   uint8_t dropped=0);
    // A dedicated server has no local diver. Slot zero may leave like any
    // other, and no simulation ticks elapse while the roster is empty.
    void setRemoteRoster(uint8_t mask, uint8_t resumeMask=0, Party party={}, PartyKits alternates=0,
                         uint8_t dropped=0);
    // Only runs at a victory boundary. Storage is borrowed until the next
    // crossing or destruction. It can reuse the current map allocation.
    bool nextDistrict(Map& storage);
    // When hiring a single ally, allow any complementary role. Veteran
    // helpers keep their current health and loadout on every roster refresh.
    void setBots(int count,int partnerIndex=0);
    bool enterArcology(Map& storage);
    // Host-observed link measurements only. Never populated from player input.
    struct DodgeStats { std::uint32_t held{}, saved{}; };
    void setLinkRtt(int slot,int milliseconds);
    [[nodiscard]] DodgeStats dodgeStats() const;
    void step(const std::array<Input,MaxPlayers>& inputs);
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace ml
