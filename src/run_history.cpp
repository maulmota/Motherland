#include "run_history.hpp"
#include "expedition.hpp"
#include "run_clock.hpp"
#include <bit>
#include <cmath>
#include <ctime>
#include <iomanip>
#include <locale>
#include <random>
#include <sstream>
#include <string>

namespace ml {
namespace {
using Tick=std::uint32_t;

bool localHuman(const State& s,int seat) {
    return unsigned(seat)<MaxPlayers && s.players[seat].active && !(s.bots&(1u<<seat));
}

std::string runKey() {
    // Deliberately unrelated to the map RNG, profile, network ID or machine.
    std::random_device fresh;
    std::uniform_int_distribution<Tick> next;
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out<<std::hex<<std::setfill('0');
    for(int i=0;i<4;++i)out<<std::setw(8)<<next(fresh);
    return out.str();
}

std::string utcNow() {
    const auto now=std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    if(gmtime_s(&utc,&now))return {};
#else
    if(!gmtime_r(&now,&utc))return {};
#endif
    char buffer[32]{};
    std::strftime(buffer,sizeof(buffer),"%Y-%m-%dT%H:%M:%SZ",&utc);
    return buffer;
}

struct Crowd {
    int humans{},bots{};
    void update(const State& s) {
        int occupied=0;
        for(const Player& p:s.players)occupied+=p.active;
        const int crew=std::popcount(unsigned(s.bots));
        humans=std::max(humans,occupied-crew);
        bots=std::max(bots,crew);
    }
    void write(std::ostream& o) const {
        o<<",\"humans\":"<<humans<<",\"bots\":"<<bots;
    }
};

const char* battleName(const State& s) {
    if(!s.grid.raid)return s.room==RoomCount-1?"boss":"street";
    switch(raidKind(s,s.room-1)){
        case RaidKind::Bounty:return "bounty";
        case RaidKind::Survival:return "survival";
        default:return "sweep";
    }
}

struct Encounter {
    Crowd party;
    int sector{},peak{},peakBosses{},peakElites{},kills{},teamKills{};
    int downs{},revives{},heals{},cells{},caches{},hitsTaken{};
    int swings{},dashes{},casts{},ultimates{},sparks{},firebursts{},rifts{},assists{},lifelines{};
    int peakPing{},reactor{},ranks{},itemsIn{},itemsOut{};
    unsigned threat{};
    int lastElement{-1};
    float hpIn{},hpOut{},minHp{},maxHp{},lostHp{},gainedHp{},lastHit{};
    Tick ticks{},lowTicks{},pingTicks{},readyTicks{};
    std::uint64_t pingWeight{};
    bool raid{};
    const char *kind="",*boss="",*result="incomplete",*drive="",*job="",*jobResult="";

    void begin(const State& s,const Player& p) {
        sector=s.room+1;
        raid=s.grid.raid;
        kind=battleName(s);
        if(raid)drive=driveSpec(routeDrive(s,s.room-1)).name;
        else if(sector==RoomCount)boss=s.tyrant==Tyrant::None?bossName(themeFor(s.seed),s.bossForm):tyrantName(s.tyrant);
        hpIn=hpOut=minHp=p.hp;maxHp=p.maxHp;
        reactor=p.reactor;ranks=boonTotal(p);
        itemsIn=itemsOut=itemTotal(p);
        threat=clockRank(s);
        pressure(s);
    }
    void pressure(const State& s) {
        party.update(s);
        peak=std::max(peak,s.remaining);
        int bosses=0,elites=0;
        for(int i=0;i<s.enemyCount;++i){
            const Enemy& e=s.enemies[i];
            if(e.hp<=0 || e.action==EnemyAction::Dead)continue;
            bosses+=int(e.kind==EnemyKind::Boss);
            elites+=int(e.kind==EnemyKind::Elite);
        }
        peakBosses=std::max(peakBosses,bosses);
        peakElites=std::max(peakElites,elites);
        if(!raid && s.street.kind!=StreetKind::None){
            job=streetName(s.street.kind);
            if(s.street.phase==StreetPhase::Won)jobResult="won";
            if(s.street.phase==StreetPhase::Lost)jobResult="lost";
        }
    }
    void cue(const Event& e) {
        switch(e.kind){
        case EventKind::Dash:++dashes;break;
        case EventKind::Ultimate:++ultimates;break;
        case EventKind::Hurt:
            if(e.value>0){++hitsTaken;lastElement=int(e.element);lastHit=e.value;}
            break;
        case EventKind::Pickup:
            if(e.value==float(PickupKind::Heal))++heals;
            if(e.value==float(PickupKind::Energy))++cells;
            if(e.value==float(PickupKind::Cache))++caches;
            break;
        case EventKind::Trigger:
            // SparkRun is emitted per hop, not once per four-kill chain.
            if(e.value==float(Reaction::SparkRun))++sparks;
            if(e.value==float(Reaction::Fireburst))++firebursts;
            if(e.value==float(Reaction::GravityRift))++rifts;
            if(e.value==float(Reaction::Assist))++assists;
            if(e.value==float(Reaction::Lifeline))++lifelines;
            break;
        default:break;
        }
    }
    void sample(const State& s,int seat,const Player& before,int priorKills,Tick elapsed,int ping) {
        const auto& p=s.players[seat];
        ticks+=elapsed;
        if(before.hp>0 && before.hp<before.maxHp*.25f)lowTicks+=elapsed;
        if(before.hp>0 && before.ultimate>=100.f)readyTicks+=elapsed;
        if(ping>0){
            peakPing=std::max(peakPing,ping);
            pingWeight+=std::uint64_t(ping)*elapsed;
            pingTicks+=elapsed;
        }
        // These are net changes between authoritative samples. Never add
        // damage text to HP loss or count a revived teammate's kills.
        kills+=std::max(0,p.kills-before.kills);
        teamKills+=std::max(0,s.kills-priorKills);
        hpOut=p.hp;maxHp=p.maxHp;itemsOut=itemTotal(p);
        minHp=std::min(minHp,p.hp);
        lostHp+=std::max(0.f,before.hp-p.hp);
        gainedHp+=std::max(0.f,p.hp-before.hp);
        downs+=int(before.hp>0 && p.hp<=0);
        revives+=int(before.hp<=0 && p.hp>0);
        // Attack entry works for a melee swing and a multi-projectile rail shot.
        if(p.action==Action::Attack && (before.action!=p.action || p.phase<before.phase || p.combo!=before.combo))++swings;
        if(p.action==Action::Cast && !p.castingUltimate && (before.action!=p.action || p.phase<before.phase))++casts;
        if(s.phase==RunPhase::Combat)pressure(s);
        for(int i=0;i<s.eventCount;++i)if(s.events[i].slot==seat)cue(s.events[i]);
    }
    void write(std::ostream& o) const {
        const char* element=lastElement==0?"Arc":lastElement==1?"Fire":lastElement==2?"Corruption":"";
        o<<"{\"sector\":"<<sector<<",\"kind\":"<<std::quoted(kind)<<",\"boss\":"<<std::quoted(boss)
         <<",\"drive\":"<<std::quoted(drive)<<",\"job\":"<<std::quoted(job)<<",\"jobResult\":"<<std::quoted(jobResult)
         <<",\"result\":"<<std::quoted(result)<<",\"ticks\":"<<ticks<<",\"kills\":"<<kills<<",\"teamKills\":"<<teamKills
         <<",\"peak\":"<<peak<<",\"peakBosses\":"<<peakBosses<<",\"peakElites\":"<<peakElites;
        party.write(o);
        o<<",\"hpIn\":"<<hpIn<<",\"hpOut\":"<<hpOut<<",\"maxHp\":"<<maxHp<<",\"minHp\":"<<minHp
         <<",\"lowTicks\":"<<lowTicks<<",\"lostHp\":"<<lostHp<<",\"gainedHp\":"<<gainedHp
         <<",\"heals\":"<<heals<<",\"cells\":"<<cells<<",\"caches\":"<<caches
         <<",\"downs\":"<<downs<<",\"revives\":"<<revives<<",\"hitsTaken\":"<<hitsTaken
         <<",\"lastHit\":"<<lastHit<<",\"lastElement\":"<<std::quoted(element)
         <<",\"swings\":"<<swings<<",\"dashes\":"<<dashes<<",\"casts\":"<<casts<<",\"ultimates\":"<<ultimates
         <<",\"ultimateReadyTicks\":"<<readyTicks<<",\"ranksAtStart\":"<<ranks<<",\"reactorAtStart\":"<<reactor
         <<",\"sparks\":"<<sparks<<",\"firebursts\":"<<firebursts<<",\"rifts\":"<<rifts
         <<",\"itemsIn\":"<<itemsIn<<",\"itemsOut\":"<<itemsOut<<",\"threat\":"<<threat
         <<",\"assists\":"<<assists<<",\"lifelines\":"<<lifelines
         <<",\"avgPingMs\":"<<(pingTicks?(pingWeight+pingTicks/2)/pingTicks:0)<<",\"peakPingMs\":"<<peakPing<<"}";
    }
};

struct Draft {
    int sector{},rank{},risk{-1},market{};
    std::array<Boon,3> offers{};
    std::array<int,3> next{};
    Boon picked{Boon::Count};
    bool redrawn{},salvaged{},automatic{};
    void write(std::ostream& o) const {
        o<<"{\"sector\":"<<sector<<",\"offers\":[";
        for(int i=0;i<3;++i){
            if(i)o<<',';
            o<<std::quoted(next[i]?boonName(offers[i]):"Salvage");
        }
        o<<"],\"offerRanks\":["<<next[0]<<','<<next[1]<<','<<next[2]<<']'
         <<",\"picked\":"<<std::quoted(salvaged?"Salvage":picked==Boon::Count?"":boonName(picked))
         <<",\"rank\":"<<rank<<",\"redrawn\":"<<redrawn<<",\"automatic\":"<<automatic
         <<",\"risk\":"<<std::quoted(riskName(risk))<<",\"market\":"<<std::quoted(market?tradeSpec(unsigned(market)).name:"")<<'}';
    }
};

bool ended(RunPhase phase){return phase==RunPhase::Victory || phase==RunPhase::Defeat;}
} // namespace

struct RunHistory::District {
    std::string run,started;
    RunRole role;
    Crowd party;
    Tick depth{},seed{},runSeed{},lastTick{},lastLive{},elapsed{},savedAt{};
    Difficulty difficulty{};
    bool siege{},partial{},sealed{},fighting{};
    int resumes{},entryKills{},entryTeamKills{},lastKills{},room{};
    Tick runTicks{},roadTicks{};
    int entryItems{},roadKills{},roadPeak{},skipped{};
    bool onRoad{},roadDefeat{};
    Player prior{};
    std::array<Encounter,2*RoomCount-1> segments{};
    // One hand per non-boss sector plus a single redraw in this district.
    std::array<Draft,RoomCount> drafts{};
    int fights{},hands{};
    std::uint8_t raids{};
    std::uint16_t choiceTicks{};

    District(const State& s,int slot,RunRole kind,const District* previous,bool resume):
        run(previous?previous->run:runKey()),started(utcNow()),role(kind),depth(s.depth),
        seed(s.seed),runSeed(s.runSeed),difficulty(s.difficulty),siege(s.siege),
        partial(s.grid.ticks>0 || resume || (depth>1 && !previous)),resumes(resume?1:0),
        entryKills(s.players[slot].kills),entryTeamKills(s.kills) {
        entryItems=itemTotal(s.players[slot]);
        baseline(s,slot);
        if(s.phase==RunPhase::Combat)beginFight(s,slot);
        // Spectating an already completed run is not a playtest.
        sealed=ended(s.phase);
    }

    void baseline(const State& s,int slot) {
        party.update(s);
        prior=s.players[slot];room=s.room;
        runTicks=s.runTicks;skipped=int(s.skipped);onRoad=s.phase==RunPhase::Travel;
        if(onRoad)roadPeak=std::max(roadPeak,s.remaining);
        lastTick=s.tick;lastLive=s.grid.ticks;lastKills=s.kills;
        raids=s.grid.taken;choiceTicks=s.grid.choiceTicks;
    }
    void beginFight(const State& s,int slot){
        if(fights>=int(segments.size())){partial=true;return;}
        segments[fights++].begin(s,s.players[slot]);
        fighting=true;
    }
    void resume(const State& s,int slot) {
        if(sealed)return;
        ++resumes;partial=true;
        // A rejoin can cross several encounters. Never attribute the missing
        // time, catch-up cards or the host's old events to the returning seat.
        if(fighting && (room!=s.room || s.phase!=RunPhase::Combat || segments[fights-1].raid!=s.grid.raid))
            fighting=false;
        baseline(s,slot);
        if(!fighting && s.phase==RunPhase::Combat)beginFight(s,slot);
    }
    bool settleDraft(const State& s,int slot){
        if(!prior.choosing || hands>=int(drafts.size()))return false;
        const Player& p=s.players[slot];
        const bool redraw=!prior.redrawn && p.redrawn && p.choosing;
        if(!redraw && p.choosing)return false;
        auto& hand=drafts[hands++];
        hand.sector=room+1;hand.offers=prior.choices;hand.redrawn=redraw;
        for(int i=0;i<3;++i){
            const auto b=hand.offers[i];
            hand.next[i]=boonMaxed(prior,b)?0:boonRank(prior,b)+1;
        }
        if(redraw)return true;
        if(prior.risk<0)hand.risk=p.risk;
        for(auto b:hand.offers){
            if(boonRank(p,b)>boonRank(prior,b)){
                hand.picked=b;hand.rank=boonRank(p,b);break;
            }
        }
        for(int i=0;i<s.eventCount;++i){
            const auto& e=s.events[i];
            if(e.slot!=slot)continue;
            if(e.kind==EventKind::Trigger && e.value==float(Reaction::Market))
                hand.market=e.id<=maxDeal?int(e.id):6;
            if(e.kind==EventKind::Boon && e.value>=0 && e.value<boonCount && boonMaxed(prior,Boon(int(e.value))))
                hand.salvaged=true;
        }
        // The co-op deadline can grant the first offer. Flag choices that
        // may be timeouts so they don't masquerade as human preferences.
        hand.automatic=choiceTicks>0 && s.tick-lastTick>=choiceTicks && party.humans>1;
        return true;
    }
    bool step(const State& s,int slot,int ping){
        if(sealed || s.tick<lastTick || s.grid.ticks<lastLive)return false;
        if(s.tick==lastTick){
            // Roster changes can arrive during a pause at this same tick.
            party.update(s);
            return false;
        }
        const Tick dt=s.grid.ticks-lastLive;
        elapsed+=dt;
        if(onRoad) {
            roadTicks+=dt;
            roadKills+=std::max(0,s.kills-lastKills);
            roadDefeat=s.phase==RunPhase::Defeat;
        }
        bool changed=settleDraft(s,slot);
        if(fighting){
            auto& fight=segments[fights-1];
            const bool same=s.phase==RunPhase::Combat && s.room==room && fight.raid==s.grid.raid;
            if(same || s.phase!=RunPhase::Combat)
                fight.sample(s,slot,prior,lastKills,dt,ping);
            if(!same){
                if(s.phase==RunPhase::Defeat)fight.result="defeat";
                else if(s.skipped && room!=s.room && !fight.raid)fight.result="skipped";
                else if(!fight.raid || (s.grid.taken & ~raids))fight.result="cleared";
                fighting=false;changed=true;
            }
        }
        if(!fighting && s.phase==RunPhase::Combat)beginFight(s,slot);
        baseline(s,slot);
        return changed || elapsed-savedAt>=1800u;
    }

    std::string snapshot(const char* outcome) const {
        // All labels come from fixed game data. No player-entered text,
        // network handles, raw input, absolute paths, or world coordinates.
        const auto& p=prior;
        std::ostringstream o;
        o.imbue(std::locale::classic());
        o<<std::boolalpha<<std::fixed<<std::setprecision(2)
         <<"{\"schema\":1,\"run\":\""<<run<<"\",\"build\":\"" ML_HISTORY_VERSION "\",\"compat\":\""
         <<std::hex<<std::setfill('0')<<std::setw(8)<<unsigned(ML_GAME_BUILD)<<std::dec
         <<"\",\"startedUTC\":"<<std::quoted(started)<<",\"source\":\"human\",\"role\":"
         <<std::quoted(role==RunRole::Host?"host":role==RunRole::Guest?"guest":"solo");
        party.write(o);
        o<<",\"resumes\":"<<resumes<<",\"partial\":"<<partial<<",\"depth\":"<<depth
         <<",\"seed\":"<<seed<<",\"runSeed\":"<<runSeed<<",\"district\":"<<std::quoted(themeName(themeFor(seed)))
         <<",\"difficulty\":"<<std::quoted(difficultyName(difficulty))<<",\"hero\":"<<std::quoted(diverName(p.diver))
         <<",\"weapon\":"<<std::quoted(kitFor(p.diver,p.alternate).name)
         <<",\"primary\":"<<std::quoted(kitFor(p.diver,p.alternate).primary)
         <<",\"altMobility\":"<<p.altMobility()<<",\"altUltimate\":"<<p.altUltimate()
         <<",\"outcome\":"<<std::quoted(outcome)<<",\"siege\":"<<siege<<",\"ticks\":"<<elapsed
         <<",\"kills\":"<<std::max(0,p.kills-entryKills)<<",\"teamKills\":"<<std::max(0,lastKills-entryTeamKills)
         <<",\"ranks\":{";
        bool first=true;
        for(int i=0;i<boonCount;++i)if(const int rank=boonRank(p,Boon(i))){
            if(!first)o<<',';
            first=false;
            o<<std::quoted(boonName(Boon(i)))<<':'<<rank;
        }
        constexpr const char* focus[]{"Any","Hunt","Tempo","Brawl"};
        o<<"},\"lootFocus\":"<<std::quoted(focus[std::min(3u,unsigned(p.items.focus))])
         <<",\"runTicks\":"<<runTicks<<",\"entryItems\":"<<entryItems<<",\"skippedSectors\":"<<skipped
         <<",\"roadTicks\":"<<roadTicks<<",\"roadKills\":"<<roadKills<<",\"roadPeak\":"<<roadPeak
         <<",\"roadDefeat\":"<<roadDefeat<<",\"items\":{";
        first=true;
        for(int i=0;i<itemCount;++i)if(const int n=itemStacks(p,ItemId(i))){
            if(!first)o<<',';
            first=false;
            o<<std::quoted(itemSpec(ItemId(i)).name)<<':'<<n;
        }
        o<<"},\"reactor\":"<<unsigned(p.reactor)<<",\"risk\":"<<std::quoted(riskName(p.risk))
         <<",\"mutation\":"<<std::quoted(modSpec(p.mutation).name)<<",\"fused\":"<<p.fused
         <<",\"pact\":"<<p.pact<<",\"scrap\":"<<unsigned(p.scrap)<<",\"raids\":"<<std::popcount(unsigned(raids))
         <<",\"segments\":[";
        for(int i=0;i<fights;++i){if(i)o<<',';segments[i].write(o);}
        o<<"],\"drafts\":[";
        for(int i=0;i<hands;++i){if(i)o<<',';drafts[i].write(o);}
        o<<"]}\n";
        return o.str();
    }
    bool save(HistoryStore& store,const char* outcome,bool final) {
        if(sealed || !elapsed)return true;
        if(!store.submit(run,depth,snapshot(outcome)))return false;
        savedAt=elapsed;
        sealed=final;
        return true;
    }
};

RunHistory::RunHistory()=default;
RunHistory::~RunHistory(){finish();}

void RunHistory::configure(const std::filesystem::path& profile) noexcept {
    if(configured)return;
    store.configure(profile);configured=true;
}
bool RunHistory::enabled() const noexcept {return configured && store.enabled();}
bool RunHistory::setEnabled(bool value) noexcept {
    if(!configured)return false;
    if(!value)current.reset();
    return store.setEnabled(value);
}
bool RunHistory::takeFailure() noexcept {
    const bool problem=store.takeFailure() || failed;
    failed=false;
    return problem;
}
void RunHistory::flush() noexcept {store.flush();}

void RunHistory::enter(const State& s,int slot,RunRole role,bool crossing,bool resumed) noexcept {
    if(!enabled() || !localHuman(s,slot))return;
    try{
        const bool same=current && current->role==role && current->runSeed==s.runSeed;
        if(same && resumed && s.depth==current->depth && current->seed==s.seed){
            current->resume(s,slot);
            return;
        }
        const bool continuing=same && (crossing || resumed) && current->depth+1u==s.depth;
        if(current && !current->sealed && !current->save(store,continuing?"disconnected":"restarted",true))failed=true;
        current=std::make_unique<District>(s,slot,role,continuing?current.get():nullptr,resumed);
    }catch(...){failed=true;current.reset();}
}
void RunHistory::observe(const State& s,int slot,int pingMs) noexcept {
    if(current && !enabled())current.reset();
    if(!current || current->sealed || !localHuman(s,slot) || current->depth!=s.depth ||
       current->seed!=s.seed || current->runSeed!=s.runSeed || s.tick<current->lastTick ||
       s.grid.ticks<current->lastLive)return;
    try{
        auto& d=*current;
        const bool changed=d.step(s,slot,std::clamp(pingMs,0,60000));
        if(ended(s.phase)){
            if(!d.save(store,s.phase==RunPhase::Victory?"cleared":"defeat",true))failed=true;
            d.sealed=true;
        }else if(changed && !d.save(store,"in_progress",false)){
            d.savedAt=d.elapsed;
            failed=true;
        }
    }catch(...){failed=true;current.reset();}
}
void RunHistory::finish(RunExit reason) noexcept {
    if(!current)return;
    try{
        const char* label=reason==RunExit::Restarted?"restarted":reason==RunExit::Disconnected?"disconnected":"abandoned";
        if(!current->save(store,label,true))failed=true;
    }catch(...){failed=true;}
    current.reset();
}
} // namespace ml
