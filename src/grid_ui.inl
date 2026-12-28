#include "overdrive_ui.inl"

// The same cut-steel symbols travel from the station to its offer, the
// district survey and the crew's equipment. One extra row in the HUD atlas.
namespace gridUi {
constexpr Color jade{134,253,200,255}, copper{255,143,80,255}, mint{101,239,178,255};
constexpr Color relay{117,235,255,255};

constexpr bool blackoutRoad(const State& s,int road) {
    return road==RoomCount-2 && circuitEnd(s);
}
constexpr int severed(const State& s) { return std::popcount(unsigned(s.grid.relays)&3u); }
std::string blackoutGoal(const State& s) {
    const auto bonus=blackoutReward(s.depth,s.difficulty);
    if(beamCircuit(s) && severed(s)<2)
        return severed(s)?"Lure the boss beam through the last ring.":"Line up its beam with a cyan ring, then dodge.";
    switch(severed(s)) {
    case 0:return format("Dash through both cyan rings for +%u Renown on victory.",bonus);
    case 1:return format("Dash through the last cyan ring for +%u Renown on victory.",bonus);
    default:return format("Defeat the boss to claim +%u Renown.",bonus);
    }
}
void blackoutPrompt(const Canvas& c,const State& s,const Map& map) {
    const float x=c.w*.5f;
    const bool locked=relayThreatened(s,map,0) || relayThreatened(s,map,1);
    const auto color=locked?ivory:severed(s)==2?amber:relay;
    c.shard(x-276,90,552,36,9,locked?Color{131,49,20,248}:tint(ink,.9f));
    c.text(locked?"BEAM ALIGNED    /    DODGE NOW":blackoutGoal(s),x,108,24,color,.2f,.5f,false,521);
}
void blackoutResult(const Canvas& c,const State& s,float x,float y) {
    const bool won=blackoutWon(s);
    const auto color=won?relay:silver;
    c.fadeH(x-23,y-26,505,86,tint(ink,.91f),tint(ink,0));
    for(int i=0;i<2;++i) {
        const auto center=c.xy(x+12+18*i,y+19-17*i);
        const auto hue=(s.grid.relays&(1u<<i))?relay:dim;
        DrawRing(center,11*c.s,15*c.s,0,360,31,hue);
    }
    c.tag(format("BLACKOUT   /   %d OF 2 RELAYS CUT",severed(s)),x+58,y-8,20,color,.5f);
    c.text(won?format("+%u Renown earned",blackoutReward(s.depth,s.difficulty)):"Bonus missed",
           x+58,y+26,30,won?amber:ivory,.4f,0,false,407);
}

constexpr Rectangle region(Drive d) {
    return {float(22+int(d)*118),1160,106,106};
}
static_assert(region(Drive::Vortex).x+106<=2048 && region(Drive::Wire).y+106<=1280);

void paint(Pen p,Drive d) {
    switch(d) {
    case Drive::Wire:
        for(float x:{12.f,88.f}) {
            p.rect(x-6,28,x+6,81);
            p.diamond(x,27,10,11);
        }
        p.quad(49,6,70,6,47,45,25,55);
        p.quad(25,55,39,40,75,40,61,55);
        p.tri(48,52,68,50,34,95);break;
    case Drive::Mortar:
        p.rect(38,9,62,48);
        p.tri(38,48,62,48,50,70);
        for(float sign:{-1.f,1.f}) {
            p.line(50+sign*27,10,50+sign*27,31,9);
            p.line(50+sign*22,71,50+sign*41,57,10);
        }
        p.rect(13,83,87,94);break;
    case Drive::Graft:
        p.path({{6,47},{6,28},{23,12},{36,12},{50,27},{64,12},{77,12},{94,28},{94,47}},11);
        p.path({{15,60},{50,91},{85,60}},11);
        p.path({{19,48},{36,48},{44,37},{54,64},{62,48},{81,48}},9);break;
    case Drive::Lens:
        p.path({{7,85},{50,9},{93,85},{7,85}},11);
        p.line(2,48,52,48,9);
        p.line(50,48,96,31,9);p.line(50,48,96,65,9);break;
    case Drive::Hunter:
        p.quad(14,76,39,44,61,44,86,76);
        p.quad(14,76,86,76,74,91,26,91);
        for(float x:{11.f,36.f,64.f,89.f}) {
            const float y=x==11||x==89?37.f:19.f;
            p.diamond(x,y,11,17);
        }
        break;
    case Drive::Vortex:
        for(int i=0;i<3;++i) {
            auto arm=[i](float angle,float radius) {
                const auto v=dir(i*PI*2.f/3.f+angle)*radius;
                return Vector2{50+v.x,50-v.z};
            };
            p.path({arm(0,44),arm(.48f,41),arm(1,34),arm(1.58f,24),arm(1.86f,19)},12);
        }
        p.diamond(50,50,9,9);break;
    default: break;
    }
}
void mark(const Canvas& c,Drive d,float x,float y,float size,Color pigment) {
    if(unsigned(d)<driveCount)
        c.stampRegion(region(d),x-size*.5f,y-size*.5f,size,size,pigment);
}

enum class Site { Ahead, Open, Raid, Taken, Replaced, Passed };
constexpr Site status(const State& s,int road) {
    if(s.grid.taken&(1u<<road))return hasDrive(s,routeDrive(s,road))?Site::Taken:Site::Replaced;
    if(road==s.room-1) {
        if(siteOpen(s))return Site::Open;
        if(s.grid.raid)return Site::Raid;
    }
    return road<s.room?Site::Passed:Site::Ahead;
}
constexpr Color siteInk(Site site) {
    switch(site) {
    case Site::Open: return jade;
    case Site::Raid: return copper;
    case Site::Taken:return mint;
    case Site::Replaced:
    case Site::Passed:return dim;
    default:return silver;
    }
}
constexpr Drive lastDrive(const State& s) {
    for(int i=RoomCount-2;i>=0;--i) if(s.grid.taken&(1u<<i)) return routeDrive(s,i);
    return Drive::None;
}

// The live clock runs on the road, but Trace only accumulates in combat
// with everyone standing. A clear adds a tier without resetting progress.
constexpr unsigned nextTrace(const State& s) {
    const unsigned span=heatInterval(s.difficulty);
    if(!span || heatLevel(s)>=maxHeat)return 0;
    return (span-s.grid.traceTicks%span+59u)/60u;
}
constexpr const char* cost(const State& s) {
    return !heatInterval(s.difficulty)?"NO TRACE":heatLevel(s)>=maxHeat?"MAX TRACE":"+1 TRACE";
}
void clock(const Canvas& c,const State& s,float x,float y,bool stopped) {
    const int level=heatLevel(s);
    const unsigned span=heatInterval(s.difficulty),next=nextTrace(s);
    const bool paused=stopped || !tracing(s);
    const Color color=!span?jade:level>=5?life:level>=3?copper:amber;
    c.tag(clockTime(s.runTicks),x+73,y-8,26,ivory,.2f,1,83);
    c.tag(format("THREAT %u",clockRank(s)),x+74,y+15,17,amber,.2f,1,83);
    c.box(x-7,y+28,81,2,tint(silver,.38f));
    c.box(x-7,y+28,81*float(s.runTicks%clockRankTicks)/clockRankTicks,2,amber);
    c.line(x+92,y-12,x+86,y+12,2,dim);
    c.tag(span?format("TRACE %d/%d",level,maxHeat):"TRACE OFF",x+103,y-9,21,color,.4f);
    const auto readout=!span?"STORY":!next?"MAX":paused?"PAUSED":format("+1 IN %us",next);
    c.tag(readout,x+309,y-9,20,paused||!span?silver:next<=5?color:ivory,.1f,1,95);
    for(int i=0;i<maxHeat;++i) {
        const float u=x+103+35*i;
        const bool pending=span && i==level && (siteOpen(s) || s.grid.raid);
        if(pending) {
            c.shard(u-1,y+4,34,12,5,copper);
            c.shard(u+1,y+6,29,8,4,ink);
        } else c.shard(u,y+6,32,8,4,tint(silver,.32f));
        const float t=i<level?1.f:i==level&&span?float(s.grid.traceTicks%span)/span:0.f;
        if(t>0)c.shard(u,y+6,t*32,8,std::min(4.f,t*32),i==level?tint(color,.68f):color);
        if(span && (i+1==eliteTrace || i+1==laneTrace))
            c.diamond(u+14,y+21,5,i<level?color:silver);
    }
}

// The shared query resolves competing actions. Only the label placement
// needs a seat mask or cache index. A teammate holding can be assisted.
struct UseHint {
    Interaction target{};
    unsigned rescues{};
    int cache{-1},remote{};
    bool stop{};
    bool showHold()const{return target==Interaction::Terminal;}
};
UseHint interaction(const UiFrame& f) {
    UseHint hint;
    const auto& s=f.world;
    if(siteOpen(s) && s.grid.hold && int(s.grid.operatorSlot)!=f.localSlot+1)
        hint.remote=s.grid.operatorSlot;
    const auto* p=player(f);
    if(!p || !p->active || p->hp<=0 || p->action==Action::Down)return hint;
    hint.target=interactionTarget(s,f.map,f.localSlot);
    if(hint.target==Interaction::Rescue) {
        for(int i=0;i<MaxPlayers;++i) {
            const auto& q=s.players[i];
            if(q.active && q.action==Action::Down && lengthSq(q.pos-p->pos)<2.5f*2.5f && f.map.clearSegment(p->pos,q.pos))
                hint.rescues|=1u<<i;
        }
    } else if(hint.target==Interaction::Cache) {
        float best=2.35f*2.35f;
        for(int i=0;i<s.pickupCount;++i) {
            const auto& item=s.pickups[i];
            if(item.kind!=PickupKind::Cache)continue;
            const float gap=lengthSq(p->pos-item.pos);
            if(gap<=best && f.map.clearSegment(p->pos,item.pos)){hint.cache=i;best=gap;}
        }
    } else if(hint.target==Interaction::None && siteOpen(s)) {
        const auto& site=f.map.sites[s.room-1];
        hint.stop=site.radius>=4 && lengthSq(site.center-p->pos)<=terminalReach*terminalReach &&
                  f.map.clearSegment(p->pos,site.center);
    }
    return hint;
}

// A guest can see its key press before the first host update. The faint
// part of the bar leads by at most one round trip and a snapshot period.
// Only the bright, authoritative part can reach the end.
struct GuestHold {
    float estimate{};
    int previous{};
    bool spent{};
    void update(const UiFrame& f,bool held,float elapsed) {
        const auto& s=f.world;
        if(!held || !f.multiplayer || f.host || !siteOpen(s) || waitingForHost(f)) {
            *this={};return;
        }
        const auto target=interactionTarget(s,f.map,f.localSlot);
        if(spent || previous>s.grid.hold || target!=Interaction::Terminal) {
            // A running approach can still become a hold. A press spent
            // on a rescue, cache or interrupted hold needs a fresh edge.
            spent=spent || estimate>0 || target!=Interaction::None;
            estimate=0;return;
        }
        previous=s.grid.hold;
        const float rate=s.grid.operatorSlot && s.grid.operatorSlot!=f.localSlot+1?3.f:1.f;
        const float lead=(std::clamp(f.ping,0,350)*.001f+.05f)*rate/TickDt;
        estimate=std::clamp(estimate+std::clamp(elapsed,0.f,.1f)*rate/TickDt,
                            float(previous),float(previous)+lead);
    }
};
constexpr const char* guards(int road) {
    return road==RoomCount-2?"Guards join the boss.":"Guards open the next fight.";
}
// Use the same zero-based road across the draft, travel offer and survey.
// A Vault replaces the objective. Blackout changes the subsequent boss.
std::string raidGoal(const State& s,int road) {
    switch(raidKind(s,road)) {
    case RaidKind::Survival: {
        const int ticks=s.grid.raid && s.room==road+1?s.grid.raidTicks:raidDuration;
        return format("Survive %ds near the pad",(ticks+59)/60);
    }
    case RaidKind::Bounty:return "Hunt the captain";
    case RaidKind::Sweep:return overdriveUi::vault(s,road)?"Kill Static elite + guards":"Clear all guards";
    }
    return {};
}
std::string raidPrize(const State& s,int road) {
    return format(overdriveUi::vault(s,road)?"+%u RENOWN  +2 SCRAP":"+%u RENOWN",raidReward(s.depth,s.difficulty));
}
std::string replaceLabel(const State& s) {
    const auto lost=displacedDrive(s.grid,s.seed);
    return lost==Drive::None?"":std::string("Replaces ")+driveSpec(lost).name;
}

// State the marginal cost of the clear. Time spent fighting can still
// raise Trace separately, so this describes the next tier, never a total.
std::string consequence(const State& s,int road) {
    const int level=heatLevel(s),next=std::min(level+1,maxHeat);
    const bool finalRoad=road==RoomCount-2;
    const int bonus=traceWaveBonus(s.difficulty);
    if(!bonus)return finalRoad?"No Trace on Story.":"Same wave size on Story.";
    if(next==level)return "Trace is already full.";
    std::string line;
    if(!finalRoad)line=format(roster(s)>1?"+%d base foes per wave. ":"+%d foes per wave. ",bonus);
    if(!traceLanes(clockRank(s),level,s.difficulty) && traceLanes(clockRank(s),next,s.difficulty))
        line+="Boss can fire beams.";
    else if((!traceCross(clockRank(s),level,1) && traceCross(clockRank(s),next,1)) ||
            (!traceCross(clockRank(s),level,2) && traceCross(clockRank(s),next,2)))
        line+="Boss can cross beams.";
    else if(finalRoad)line="Guards can enter in phase 2.";
    else if(level<eliteTrace && next==eliteTrace)line+="One more elite possible.";
    return line;
}

// The draft names the cleared sector. Travel names the destination, so
// the same branch is then one index earlier. Keep rewards, costs and the
// bypass in separate columns while there is time to read all three.
void preview(const Canvas& c,const State& s,float x,float y) {
    const int road=s.room;
    if(road<0 || road>=RoomCount-1)return;
    const bool treasure=overdriveUi::vault(s,road);
    const bool blackout=blackoutRoad(s,road);
    const auto d=routeDrive(s,road);
    const auto& spec=driveSpec(d);
    const auto lost=displacedDrive(s.grid,s.seed);
    const auto rack=driveRack(s.grid,s.seed);
    c.box(x,y,1290,89,tint(ink,.96f));
    c.fadeH(x,y,553,89,tint(jade,.13f),tint(jade,0));
    c.box(x,y,4,89,jade);
    mark(c,d,x+41,y+44,46,jade);
    c.tag(format(blackout?"BLACKOUT RAID %c":treasure?"VAULT RAID %c":"OPTIONAL RAID %c",'A'+road),
          x+80,y+19,21,blackout?relay:jade,.8f);
    c.tag(raidPrize(s,road),x+535,y+19,21,amber,.5f,1,266);
    c.text(capitals(spec.name),x+80,y+45,26,ivory,.6f,0,false,196);
    const auto slot=lost!=Drive::None?capitals(replaceLabel(s)):
        format("TEAM SLOT %d OF 2",rack[0]==Drive::None?1:2);
    c.tag(slot,x+535,y+45,20,lost!=Drive::None?copper:silver,.4f,1,245);
    c.text(spec.effect,x+80,y+70,22,ivory,0,0,false,456);

    const auto hazard=blackout?relay:copper;
    c.fadeH(x+559,y,435,89,tint(hazard,.11f),tint(hazard,0));
    c.box(x+559,y+7,2,75,tint(hazard,.65f));
    c.text(raidGoal(s,road),x+584,y+19,24,blackout?relay:jade,.2f,0,false,268);
    c.tag(cost(s),x+969,y+19,21,heatInterval(s.difficulty)?copper:jade,.5f,1,105);
    const char* opening=blackout?"Guards join. Boss blocks 50% of damage.":road<RoomCount-2 && heatInterval(s.difficulty)?
        "Guards return in a larger first wave.":guards(road);
    c.text(opening,x+584,y+45,23,ivory,0,0,false,390);
    const auto risk=blackout?format(beamCircuit(s)?"Bait its beam through both rings. +%u R.":"Dash both rings. Win for +%u Renown.",
                                      blackoutReward(s.depth,s.difficulty)):consequence(s,road);
    c.text(risk,x+584,y+70,22,blackout?relay:ivory,0,0,false,390);

    c.fadeH(x+996,y,294,89,tint(amber,.12f),tint(amber,0));
    c.box(x+996,y+7,2,75,tint(amber,.65f));
    c.tag(format("DIRECT    /    %02d",road+2),x+1022,y+19,21,amber,.8f);
    c.text(capitals(sectorName(themeFor(s.seed),road+1)),x+1022,y+45,25,ivory,.5f,0,false,252);
    c.text(blackout?"No boss shield.":treasure?"Skip the vault.":lost!=Drive::None?"Keep both drives.":"Skip the guards.",
           x+1022,y+70,22,ivory,0,0,false,252);
}

void progress(const Canvas& c,float x,float y,float width,const State& s,float estimate) {
    const float required=float(terminalHoldTicks(s));
    c.box(x,y,width,5,tint(jade,.2f));
    if(estimate>0)c.box(x,y,width*std::min(.94f,estimate/required),5,tint(jade,.43f));
    if(s.grid.hold)c.box(x,y,width*fraction(s.grid.hold,required),5,jade);
}

Rectangle panelHint(const Canvas& c,const State& s,UseHint hint,Vector2 at,bool pad,float estimate) {
    if(!hint.showHold() && !hint.stop)return {};
    const int required=terminalHoldTicks(s);
    const float width=hint.stop?276.f:required==crewHoldTicks?330.f:235.f;
    const float x=std::clamp(at.x,width*.5f+23,c.w-width*.5f-23);
    const float y=std::clamp(at.y+115.f,221.f,c.h-271.f);
    const float left=x-width*.5f;
    c.shard(left,y-23,width,46,8,tint(ink,.95f));
    if(hint.stop)c.tag(overdriveUi::vault(s,s.room-1)?"STOP ON VAULT PAD":"STOP ON PAD TO RAID",
                       x,y,22,jade,.6f,.5f,width-27);
    else {
        c.tag("HOLD",left+15,y-2,22,ivory,.4f);
        c.key(pad?"B":"E",left+82,y-2,jade);
        const auto text=hint.remote?format("HELP P%d   /   3x",hint.remote):
            required==crewHoldTicks?format("%.1fs   /   3x TOGETHER",required*TickDt):format("%.1fs TO RAID",required*TickDt);
        c.tag(text,left+108,y-2,22,jade,.2f,0,width-123);
        progress(c,left,y+19,width-8,s,estimate);
    }
    return {left-7,y-30,width+14,60};
}

// A signal names an intention. The operator still has to reach the hatch.
// Player numbers match the roster. Never substitute colour for a label.
void calls(const Canvas& c,const UiFrame& f,bool pad) {
    const auto& g=f.world.grid;
    const float x=c.w*.5f-240, y=110;
    c.shard(x,y-19,480,38,9,tint(ink,.90f));
    const auto local=roadCall(g,f.localSlot);
    const auto next=nextCall(local);
    c.key(pad?"LS":"G",x+26,y,ivory);
    c.tag(next==RoadCall::Raid?"CALL RAID":next==RoadCall::Direct?"CALL DIRECT":"CLEAR CALL",
          x+53,y,20,ivory,.3f,0,131);
    c.line(x+189,y-11,x+189,y+11,1,tint(silver,.40f));
    if(!g.calls){
        c.tag("SIGNAL YOUR ROUTE",x+332,y,19,silver,.8f,.5f);
        return;
    }
    float at=x+204;
    for(auto option:{RoadCall::Raid,RoadCall::Direct}){
        const bool raid=option==RoadCall::Raid;
        const auto tone=raid?jade:amber;
        bool found=false;
        for(int i=0;i<MaxPlayers;++i)if(roadCall(g,i)==option) {
            if(!found) {
                c.tag(raid?"RAID":"DIRECT",at,y,19,tone,.3f);
                at+=raid?52.f:72.f;
                found=true;
            }
            c.tag(format("P%d",i+1),at,y,19,ivory,.2f);
            if(i==f.localSlot)c.box(at,y+12,21,2,tone);
            at+=31;
        }
        if(found)at+=13;
    }
}
void offer(const Canvas& c,const State& s,UseHint hint) {
    if(s.phase!=RunPhase::Travel || s.room<1 || s.room>=RoomCount)return;
    const int road=s.room-1;
    const bool earned=status(s,road)==Site::Taken;
    const bool treasure=overdriveUi::vault(s,road);
    const bool blackout=blackoutRoad(s,road);
    const auto d=routeDrive(s,road);
    const auto& spec=driveSpec(d);
    // Stay inside the ally-plate exclusion and above the crew's route calls.
    constexpr float width=548;
    const float x=(c.w-width)*.5f,left=x+68,right=x+width-24;
    const auto tone=earned?mint:blackout?relay:jade;
    c.shard(x,18,width,71,12,tint(ink,.92f));
    c.box(x,18,4,71,tone);
    mark(c,d,x+35,53,41,tone);
    const auto title=earned?"INSTALLED":format(blackout?"BLACKOUT %c":treasure?"VAULT %c":"RAID %c",'A'+road);
    c.tag(title+"  /  "+capitals(spec.name),left,earned?41.f:31.f,21,tone,.5f,0,treasure?223.f:300.f);
    c.tag(raidPrize(s,road),right,earned?41.f:31.f,20,amber,.3f,1,treasure?223.f:144.f);
    if(earned) {
        const auto detail=blackout?format(beamCircuit(s)?"Bait beams through both rings for +%u Renown":
            "Blackout   /   Dash both rings for +%u Renown",blackoutReward(s.depth,s.difficulty)):std::string(guards(road));
        c.text(detail,left,68,22,blackout?relay:ivory,0,0,false,right-left);
        return;
    }
    auto goal=raidGoal(s,road);
    if(hint.remote && !hint.showHold()) {
        goal=format("P%d starting  /  ",hint.remote)+goal;
        progress(c,x+4,84,width-20,s,0);
    }
    c.text(goal,left,52,23,ivory,0,0,false,351);
    c.tag(cost(s),right,52,20,heatInterval(s.difficulty)?copper:silver,.3f,1,94);
    const auto lost=replaceLabel(s);
    std::string warning=blackout?"Boss blocks 50%  /  Guards join":guards(road);
    if(!lost.empty())warning+="  /  "+lost;
    c.text(warning,left,73,20,blackout?relay:silver,0,0,false,right-left);
}
// Sample the same event stream as the sound and particle systems, before
// a guest restores its snapshot or another simulation step clears a hit.
// Tick-based decay stays in sync across render rates and freezes on pause.
struct DriveLights {
    static constexpr std::array<Reaction,driveCount> signals{
        Reaction::Wire,Reaction::Mortar,Reaction::Graft,Reaction::Lens,Reaction::Hunter,Reaction::Vortex
    };
    std::array<std::uint32_t,driveCount> lit{};
    std::array<overdriveUi::Lights,MaxPlayers> gear{};
    std::uint32_t district{},depth{};
    void events(const State& s) {
        // District transitions restart the tick counter. Retire old flashes
        // before this district reaches the same tick as a previous purchase.
        if(s.seed!=district || s.depth!=depth) {
            lit={};gear={};district=s.seed;depth=s.depth;
        }
        for(int i=0;i<s.eventCount;++i) {
            const auto& e=s.events[i];
            if(e.kind!=EventKind::Trigger || unsigned(e.slot)>=MaxPlayers || !s.players[e.slot].active)continue;
            gear[e.slot].sample(e,s.tick);
            for(int j=0;j<driveCount;++j) {
                if((e.value==float(signals[j]) || (e.value==float(Reaction::DriveWon) && e.id==unsigned(j))) &&
                   hasDrive(s,Drive(j)))lit[j]=s.tick+1;
            }
        }
    }
    float pulse(Drive d,std::uint32_t tick) const {
        if(unsigned(d)>=driveCount || !lit[unsigned(d)])return 0;
        const auto age=tick+1-lit[unsigned(d)];
        return age<27?std::min(1.f,(27-age)/22.f):0.f;
    }
};
void installed(const Canvas& c,const UiFrame& f,const DriveLights& lights) {
    const auto& s=f.world;
    if(const auto* p=player(f);p && p->active)
        overdriveUi::equipment(c,f,*p,lights.gear[f.localSlot]);
    const auto rack=driveRack(s.grid,s.seed);
    if(rack[0]==Drive::None)return;
    const float x=486,y=c.h-96;
    c.tag("CREW DRIVES",x,y-24,19,silver,.6f);
    for(int i=0;i<2;++i) {
        const auto d=rack[i];
        const float u=x+i*186;
        const float flare=lights.pulse(d,s.tick);
        const Color hue=d==Drive::None?dim:d==s.grid.legacy?amber:ivory;
        c.fadeH(u,y-12,171,37,tint(ink,.91f),tint(ink,.22f));
        if(flare>0)c.fadeH(u,y-12,171,37,tint(jade,.47f*flare),tint(jade,0));
        c.box(u,y-12,37,37,tint(ink,.84f));
        if(flare>0)c.box(u,y-12,37,37,tint(jade,flare));
        mark(c,d,u+18,y+6,30,flare>.43f?ink:hue);
        c.text(capitals(driveSpec(d).name),u+47,y+6,21,d==Drive::None?dim:ivory,.25f,0,false,124);
    }
}

// The beacon targets the first reachable bend when a wall hides the station.
// Its inset is deeper than the gold road chevron so both bearings can coexist.
void guide(const Canvas& c,const UiFrame& f,UseHint hint) {
    const auto* p=player(f);
    if(!siteOpen(f.world) || !p || !p->active || p->hp<=0 || hint.stop || hint.target!=Interaction::None)return;
    const int road=f.world.room-1;
    if(f.map.sites[road].radius<4)return;
    const auto target=f.map.sites[road].center;
    const auto next=f.map.pathWaypoint(p->pos,target);
    const bool direct=next==target;
    auto a=GetWorldToScreen({next.x,direct?1.3f:.32f,next.z},f.camera);
    float dx=a.x/c.s-c.w*.5f,dy=a.y/c.s-c.mid;
    float scale=std::max({1.f,std::abs(dx)/(c.w*.5f-128),std::abs(dy)/(c.mid-241)});
    const auto axis=normalized(Vec2{dx,dy});
    const float x=c.w*.5f+dx/scale,y=c.mid+dy/scale;
    const bool pin=direct && scale==1;
    const float ux=pin?0:axis.x,uy=pin?1:axis.z;
    const float bx=x-ux*37,by=y-uy*37;
    // A dark disc holds the same letter that keys the map and offer.
    DrawCircleV(c.xy(bx,by),18*c.s,tint(ink,.94f));
    DrawRing(c.xy(bx,by),16*c.s,18*c.s,0,360,32,jade);
    c.tag(format("%c",'A'+road),bx,by,24,jade,0,.5f);
    for(float sign:{1.f,-1.f}) {
        const float u=x-13*(ux+sign*uy*.7f),v=y-13*(uy-sign*ux*.7f);
        c.line(x,y,u,v,7,ink);
        c.line(x,y,u,v,3.5f,jade);
    }
    const float label=by+(uy>.25f?-32.f:32.f);
    c.box(bx-35,label-12,70,24,tint(ink,.82f));
    c.tag(format("%.0f m",std::ceil(dist(p->pos,target))),bx,label,20,jade,.4f,.5f,65);
}

// Mark the detours with a broken stroke and round terminals. The solid main
// road still follows the precise generated polyline through all five sectors.
void dashed(const Canvas& c,Vector2 a,Vector2 b,Color color,bool active) {
    const float dx=b.x-a.x,dy=b.y-a.y;
    const int steps=std::max(1,int(std::hypot(dx,dy)/11.f));
    for(int j=0;j<steps;++j) {
        const float u=float(j)/steps,v=(j+.62f)/steps;
        c.line(a.x+dx*u,a.y+dy*u,a.x+dx*v,a.y+dy*v,active?3.5f:2.2f,color);
    }
}
void terminal(const Canvas& c,Vector2 a,int road,Site site,bool treasure=false) {
    const auto color=siteInk(site);
    const bool active=site==Site::Open || site==Site::Raid;
    const float r=active?17.f:14.f;
    DrawCircleV(c.xy(a.x,a.y),r*c.s,ink);
    DrawRing(c.xy(a.x,a.y),(r-2)*c.s,r*c.s,0,360,28,color);
    c.tag(format("%c",'A'+road),a.x,a.y,active?23.f:20.f,color,0,.5f);
    if(treasure) {
        for(float sign:{-1.f,1.f})for(float vertical:{-1.f,1.f}) {
            c.line(a.x+20*sign,a.y+20*vertical,a.x+10*sign,a.y+20*vertical,3,jade);
            c.line(a.x+20*sign,a.y+20*vertical,a.x+20*sign,a.y+10*vertical,3,jade);
        }
    } else if(active)DrawRing(c.xy(a.x,a.y),(r+3)*c.s,(r+5)*c.s,0,360,28,tint(color,.65f));
}
void legend(const Canvas& c,const State& s,float x,float y) {
    c.line(x-289,y,x-252,y,3,amber);
    c.diamond(x-270,y,11,amber);
    c.tag("DIRECT",x-241,y,20,ivory,.5f);
    dashed(c,{x-159,y},{x-119,y},jade,true);
    c.tag("BLACKSITE",x-108,y,20,jade,.5f);
    c.tag(format("+%u RENOWN",raidReward(s.depth,s.difficulty)),x+114,y,19,amber,.2f,1,124);
    c.tag(heatInterval(s.difficulty) && heatLevel(s)<maxHeat?"+1 TRACE ON CLEAR":cost(s),
          x+289,y,19,heatInterval(s.difficulty)?copper:jade,.2f,1,158);
}
void table(const Canvas& c,const UiFrame& f,float x,float y,bool pad) {
    overdriveUi::surveyAction(c,f,pad);
    const auto& s=f.world;
    const auto hint=interaction(f);
    const float left=x-289,right=x+289;
    auto row=[&](Drive d,Color tone,std::string_view label,int road=-1) {
        const auto& spec=driveSpec(d);
        mark(c,d,left+63,y+10,36,tone);
        c.text(capitals(spec.name),left+92,y,23,tone,.4f,0,false,122);
        // Keep the action and the input hint in separate columns. A hold
        // starts the raid, while a Survival clock runs inside it.
        const bool treasure=overdriveUi::vault(s,road),blackout=blackoutRoad(s,road);
        if(road>=0) {
            const float statusWidth=std::min(170.f,c.measure(label,19,.2f,true));
            c.text(raidGoal(s,road),left+226,y,21,blackout?relay:jade,0,0,false,340-statusWidth);
        }
        c.tag(label,right,y,19,tone,.2f,1,170);
        const char* modifier=treasure?"Vault / +2 scrap":blackout?"Blackout / 50% boss shield":"";
        const float badge=treasure?134.f:blackout?177.f:0.f;
        const float effectWidth=right-(left+92)-(badge>0?badge+8:0);
        c.text(spec.effect,left+92,y+24,22,ivory,0,0,false,effectWidth);
        if(badge>0)c.text(modifier,right,y+24,20,blackout?relay:amber,0,1,false,badge);
        y+=57;
    };
    for(int i=0;i<RoomCount-1;++i) {
        const auto site=status(s,i);
        const bool treasure=overdriveUi::vault(s,i);
        if(site==Site::Open || site==Site::Raid)
            c.fadeH(left-11,y-14,594,53,tint(siteInk(site),.16f),tint(siteInk(site),0));
        terminal(c,{left+14,y+10},i,site,treasure);
        std::string state=site==Site::Passed?"BYPASSED":site==Site::Open?"OPEN":site==Site::Taken?"EQUIPPED":
            site==Site::Raid?"IN COMBAT":site==Site::Replaced?"REPLACED":"AHEAD";
        if(site==Site::Open) {
            const int required=terminalHoldTicks(s);
            if(hint.showHold())state=hint.remote?format("HOLD %s TO HELP P%d",pad?"B":"E",hint.remote):
                format("HOLD %s %.1fs",pad?"B":"E",required*TickDt);
            else if(hint.stop)state="STOP ON THE PAD";
            else if(hint.remote)state=format("P%d STARTING RAID",hint.remote);
            else if(displacedDrive(s.grid,s.seed)!=Drive::None)state=capitals(replaceLabel(s));
            if(s.grid.hold)c.box(left+95,y+41,479*fraction(s.grid.hold,float(required)),3,jade);
        }
        const bool showGoal=site==Site::Ahead || site==Site::Open || site==Site::Raid;
        row(routeDrive(s,i),siteInk(site),state,showGoal?i:-1);
    }
    if(hasDrive(s,s.grid.legacy)) {
        c.icon(Mark::Check,left+14,y+10,21,amber);
        row(s.grid.legacy,amber,"CARRIED IN");
    }
}
} // namespace gridUi

void paintDriveMarks() {
    for(int i=0;i<driveCount;++i) {
        const auto r=gridUi::region(Drive(i));
        gridUi::paint({r.x,r.y,r.width*.01f},Drive(i));
    }
}
