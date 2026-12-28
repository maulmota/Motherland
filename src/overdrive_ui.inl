// Live objectives, equipment and survey marks all read the same host snapshot.
// No local clock or event queue is needed to restore an objective on rejoin.
namespace overdriveUi {
std::string bossTitle(const State& s) {
    return s.tyrant!=Tyrant::None?capitals(tyrantName(s.tyrant)):bossName(themeFor(s.seed),s.bossForm);
}
constexpr const char* sectorTitle(const State& s,int room) {
    return s.siege?"Arcology Siege":sectorName(themeFor(s.seed),room);
}
constexpr bool onStreet(const State& s) {
    return s.phase==RunPhase::Combat && !s.grid.raid && !s.siege && !bossFight(s) &&
           s.street.kind!=StreetKind::None && s.street.phase!=StreetPhase::Quiet;
}
constexpr bool pursuing(const StreetState& e) {
    return e.phase==StreetPhase::Warning || e.phase==StreetPhase::Active;
}
constexpr bool cargo(const StreetState& e) {
    return e.kind==StreetKind::Convoy && !e.target && pursuing(e);
}
constexpr bool centerBusy(const State& s) {
    return onStreet(s) || (s.phase==RunPhase::Combat && s.call.phase!=CallPhase::Quiet);
}
constexpr bool vault(const State& s,int road) {
    return road>=0 && road<RoomCount-1 && s.vaultRoad==road+1;
}
constexpr bool standing(const Player& p) {
    return p.active && p.hp>0 && p.action!=Action::Down;
}
bool droneReady(const UiFrame& f) {
    return droneActive(f.world,f.localSlot) && !waitingForHost(f);
}
// Anchor above the equipment strip so the drone can aim below the body.
// The ally-plate allocator and the prompt use the very same exclusion.
Rectangle rescueArea(const Canvas& c) {return {c.w*.5f-292,c.h-282,584,104};}
void downedPrompt(const Canvas& c,const UiFrame& f,bool pad) {
    const float x=c.w*.5f,y=rescueArea(c).y+65;
    const bool helper=aiRescuer(f.world);
    if(!droneReady(f)) {
        c.tag(helper?"AI CREW CAN REVIVE YOU":"WAIT FOR A REVIVE",x,y,22,ivory,1,.5f);
        return;
    }
    c.shard(x-288,y-19,576,37,8,tint(ink,.93f));
    c.key(pad?"RT":"LMB",x-249,y,aqua);
    c.text(format("Fire hacked drone   /   %.0f m",droneRange),x-209,y,23,ivory,.1f,0,false,245);
    c.line(x+52,y-10,x+52,y+10,2,tint(silver,.55f));
    c.tag(helper?"AI CAN REVIVE YOU":"ALLY CAN REVIVE YOU",x+69,y,20,amber,.2f,0,189);
}

// The pulse matches on release. Subtract this diver's windup from the
// window so the number counts down to the last useful button press.
int pressTicks(const Player& p,int ticks) {
    const int windup=int(std::ceil(diverCastTime(p.diver)*diverCastPhase(p.diver)/TickDt));
    return std::max(0,ticks-windup+1);
}
// The freshest visible setup wins. Keep the lower slot on an exact tie.
int linkSeat(const UiFrame& f) {
    const auto& s=f.world;
    const auto* p=player(f);
    if(!p || !standing(*p) || aiSeat(s,f.localSlot) || s.phase!=RunPhase::Combat ||
       s.remaining<=0 || p->ultimate<100 || p->castingUltimate || waitingForHost(f))return -1;
    // Normal attacks and casts can chain an ultimate part-way through
    // recovery. A queued tap has to survive until that first legal frame.
    const float ready=p->action==Action::Attack?diverAttackEnd(p->diver,p->combo):
                      p->action==Action::Cast?.55f:p->action==Action::Dash?1.f:0.f;
    const int busy=int(std::ceil(p->duration*std::max(0.f,ready-p->phase)/TickDt));
    if(busy*TickDt>=ultimateBuffer)return -1;
    int best=-1;
    for(int i=0;i<MaxPlayers;++i) {
        const auto& q=s.players[i];
        if(i==f.localSlot || !q.linkTicks || q.linkTicks>linkWindowTicks || !standing(q) ||
           (best>=0 && q.linkTicks<=s.players[best].linkTicks))continue;
        if(pressTicks(*p,q.linkTicks)>busy && f.map.clearSegment(q.pos,p->pos))best=i;
    }
    return best;
}

// Match the six fixtures on the ground. Retain shape, name and verb as
// independent cues on dusty floors or with reduced colour discrimination.
constexpr Color pigment(StreetKind kind) {
    switch(kind) {
    case StreetKind::Convoy:return ivory;
    case StreetKind::Storm:return {112,255,212,255}; // Shelter rim, not the surrounding sand.
    case StreetKind::Invasion:return {71,235,255,255};
    case StreetKind::Vault:return {112,255,212,255};
    case StreetKind::Bloom:return {206,121,255,255};
    case StreetKind::Hunter:return {255,88,130,255};
    default:return ivory;
    }
}
void sigil(const Canvas& c,const StreetState& e,float x,float y,float r,Color color) {
    auto cut=[&](float a,float b,float u,float v) {
        c.line(x+a*r,y+b*r,x+u*r,y+v*r,std::max(2.f,r*.19f),color);
    };
    switch(e.kind) {
    case StreetKind::Convoy:
        if(cargo(e)) {
            c.icon(Mark::Cache,x,y,1.87f*r,color);
            break;
        }
        // Box body and three axles. Reserve chevrons for the road.
        c.box(x-r,y-.64f*r,1.09f*r,.81f*r,color);
        c.box(x+.23f*r,y-.16f*r,.76f*r,.38f*r,color);
        cut(.3f,-.06f,.3f,-.49f);cut(.22f,-.46f,.65f,-.46f);
        cut(.59f,-.49f,.87f,-.12f);
        for(float wheel:{-.76f,-.19f,.63f}) {
            auto at=c.xy(x+wheel*r,y+.37f*r);
            DrawCircleV(at,.3f*r*c.s,ink);
            DrawCircleV(at,.2f*r*c.s,color);
        }
        break;
    case StreetKind::Storm:
        for(int i=-1;i<=1;++i) {
            const float u=i*.17f,v=i*.56f;
            cut(u-.83f,v,u+.38f,v);cut(u+.38f,v,u+.68f,v-.25f);
        }
        break;
    case StreetKind::Invasion:
        cut(-.8f,-.56f,0,.14f);cut(0,.14f,.8f,-.56f);
        cut(0,-.95f,0,.1f);cut(-.83f,.03f,0,.76f);cut(0,.76f,.83f,.03f);
        break;
    case StreetKind::Vault:
        DrawRing(c.xy(x,y),r*.68f*c.s,r*.89f*c.s,0,360,28,color);
        c.diamond(x,y,.55f*r,color);
        cut(-1,0,-.63f,0);cut(1,0,.63f,0);
        break;
    case StreetKind::Bloom:
        for(int i=0;i<6;++i) {
            const Vec2 v=dir(i*PI/3);
            cut(v.x*.4f,v.z*.4f,v.x*.93f,v.z*.93f);
        }
        c.diamond(x,y,.45f*r,color);
        break;
    case StreetKind::Hunter:
        for(float k:{-1.f,1.f}) {
            cut(k*.86f,-.3f,k*.86f,-.83f);cut(k*.86f,-.83f,k*.33f,-.83f);
            cut(k*.86f,.3f,k*.86f,.83f);cut(k*.86f,.83f,k*.33f,.83f);
        }
        c.diamond(x,y,.65f*r,color);
        break;
    default:break;
    }
}

// On the map a lit underline distinguishes an earned trophy without
// relying on colour. The same six symbols go on the end-of-run ledger.
void trophies(const Canvas& c,const State& s,float x,float y,float width=524.f) {
    const float left=x-width*.5f,label=width*.37f;
    const int count=std::popcount(unsigned(s.trophies)&63u);
    c.tag(format("TROPHIES  %d/6",count),left,y,21,count==6?amber:ivory,.55f,0,label-10);
    const float pitch=(width-label)/6;
    for(int i=0;i<6;++i) {
        StreetState event{};
        event.kind=StreetKind(i+1);
        const bool won=(s.trophies&(1u<<i))!=0;
        const float u=left+label+pitch*(i+.5f);
        const auto color=won?pigment(event.kind):tint(silver,.46f);
        sigil(c,event,u,y-2,11,color);
        if(won)c.box(u-11,y+11,22,3,color);
    }
}

constexpr bool twoTargets(const StreetState& e) {
    return (e.kind==StreetKind::Invasion || e.kind==StreetKind::Bloom) && e.pos!=e.to;
}
template<class Project>
void surveyTargets(const Canvas& c,const State& s,Project project) {
    const auto& e=s.street;
    if(!onStreet(s) || !pursuing(e))return;
    auto pin=[&](Vec2 pos) {
        auto a=project(pos);
        DrawRing(c.xy(a.x,a.y),10*c.s,17*c.s,0,360,24,tint(ink,.92f));
        DrawRing(c.xy(a.x,a.y),12*c.s,15*c.s,0,360,24,pigment(e.kind));
        if(cargo(e))c.icon(Mark::Cache,a.x,a.y,17,ivory);
    };
    pin(e.pos);
    if(twoTargets(e))pin(e.to);
}

// The floor art is the marker in view. When neither objective is visible
// give a single bearing to the closer one. The deeper inset leaves the
// existing off-screen crew arrows and the radio operator readable.
void bearing(const Canvas& c,const UiFrame& f,const Player& p,bool linking) {
    const auto& e=f.world.street;
    if(p.hp<=0 || f.camera.fovy<=0 || !pursuing(e))return;
    auto delta=[&](Vec2 pos) {
        const auto v=GetWorldToScreen({pos.x,.36f,pos.z},f.camera);
        return Vec2{v.x/c.s-c.w*.5f,v.y/c.s-c.mid};
    };
    auto visible=[&](Vec2 v) {
        const float x=c.w*.5f+v.x,y=c.mid+v.z;
        return x>74 && x<c.w-74 && y>177 && y<c.h-181 &&
               !(x<477 && y<254) && !(x>c.w-366 && y<250) &&
               !(linking && x>c.w-453 && y>c.h-292 && y<c.h-209);
    };
    auto v=delta(e.pos);
    if(visible(v))return;
    if(twoTargets(e)) {
        const auto b=delta(e.to);
        if(visible(b))return;
        if(lengthSq(e.to-p.pos)<lengthSq(e.pos-p.pos))v=b;
    }
    const float inset=linking && v.x>0 && v.z>0?307.f:282.f;
    const float scale=std::max(std::abs(v.x)/(c.w*.5f-143),std::abs(v.z)/(c.mid-inset));
    if(scale<=1.f)return;
    const auto u=normalized(v);
    const auto tone=pigment(e.kind);
    const float x=c.w*.5f+v.x/scale,y=c.mid+v.z/scale;
    DrawCircleV(c.xy(x,y),17*c.s,tint(ink,.91f));
    sigil(c,e,x,y,12,tone);
    for(float k:{-1.f,1.f}) {
        const float a=x+17*u.x+10*k*u.z,b=y+17*u.z-10*k*u.x;
        c.line(x+28*u.x,y+28*u.z,a,b,7,ink);
        c.line(x+28*u.x,y+28*u.z,a,b,3.5f,tone);
    }
}

// One living diver is enough. Prefer a local confirmation, then identify
// the ally whose presence lets this seat keep fighting outside the circle.
std::string circleOrder(const UiFrame& f,bool shelter) {
    const auto& s=f.world;
    const auto radius=shelter?streetShelterRadius:streetVaultRadius;
    for(int j=0;j<MaxPlayers;++j) {
        const int i=(std::max(0,f.localSlot)+j)%MaxPlayers;
        const auto& p=s.players[i];
        if(!standing(p) ||
           lengthSq(p.pos-s.street.pos)>radius*radius || !f.map.clearSegment(p.pos,s.street.pos))continue;
        if(i==f.localSlot)return shelter?"Stay here until the gust":"Keep holding the vault";
        return seatLabel(i,aiSeat(s,i))+(shelter?" is in shelter":" holds the vault");
    }
    return shelter?"Shelter in the solid ring":"Hold the vault circle for 2s";
}
std::string instruction(const UiFrame& f) {
    const auto& e=f.world.street;
    switch(e.kind) {
    case StreetKind::Convoy:return cargo(e)?"Reach the dropped cargo":"Destroy the carrier";
    case StreetKind::Storm:return circleOrder(f,true);
    case StreetKind::Invasion:return e.progress?"Kill the last gunner":"Kill both drop gunners";
    case StreetKind::Vault:return circleOrder(f,false);
    case StreetKind::Bloom:return e.progress?"Dash through the last spore":"Dash through both spores";
    case StreetKind::Hunter:return f.world.grudge?"Kill the hunter. Traps fire faster.":"Kill the hunter. Dodge its traps.";
    default:return "";
    }
}
constexpr bool health(StreetKind kind) {
    return kind==StreetKind::Convoy || kind==StreetKind::Hunter;
}
std::string progress(const StreetState& e) {
    const int percent=e.goal?std::min(100,int(e.progress)*100/e.goal):0;
    if(health(e.kind))return format("%d%% HP",100-percent);
    if(e.kind==StreetKind::Vault)return format("%d%%",percent);
    return format("%d / %d",int(e.progress),int(e.goal));
}
constexpr int remaining(const StreetState& e) {
    return e.kind==StreetKind::Storm && e.phase==StreetPhase::Active && e.ticks?
        1+(e.ticks-1)%streetGustTicks:e.ticks;
}
std::string deadline(const StreetState& e) {
    if(e.phase==StreetPhase::Won)return "SECURED";
    if(e.phase==StreetPhase::Lost)return "MISSED";
    const bool ready=e.phase==StreetPhase::Warning;
    const bool gust=!ready && e.kind==StreetKind::Storm;
    return format("%s%.1fs",ready?"IN ":gust?"GUST ":"",((remaining(e)+5)/6)*.1f);
}
// Tab places the map on the right and moves the Trace clock below
// the mission. The narrow variant fits between that heading and the map.
Rectangle strip(const Canvas& c,bool survey) {
    if(!survey)return {c.w*.5f-253,18,506,67};
    const float w=std::min(506.f,c.w-1260);
    return {std::min((c.w-w)*.5f,c.w-808-w),18,w,67};
}
void linkPrompt(const Canvas& c,const UiFrame& f,bool pad,bool survey,int seat) {
    if(seat<0)return;
    const auto& s=f.world;
    const auto& p=s.players[f.localSlot];
    const auto ticks=pressTicks(p,s.players[seat].linkTicks);
    const auto room=strip(c,survey);
    const float width=std::min(382.f,room.width);
    const float x=survey?room.x+(room.width-width)*.5f:c.w-425;
    const float y=survey?185.f:c.h-251;
    const auto color=diverMark(f.localSlot,seat);
    c.shard(x,y-20,width,40,9,tint(ink,.96f));
    c.fadeH(x,y-20,width*.8f,40,tint(amber,.19f),tint(amber,0));
    c.key(pad?"DOWN":"R",x+(pad?39:25),y-1,amber);
    const float start=pad?77.f:51.f;
    c.tag("LINK ULTS WITH "+seatLabel(seat,aiSeat(s,seat)),
          x+start,y-1,22,ivory,.35f,0,width-start-91);
    c.tag(format("%.1fs",((ticks+5)/6)*.1f),x+width-20,y-1,23,amber,.4f,1,63);
    c.box(x,y+16,(width-10)*fraction(float(ticks),float(pressTicks(p,linkWindowTicks))),4,color);
}
// The downed banner would cross the map's blacksite list. Its action
// fits in the same space as a link because those states are exclusive.
void surveyAction(const Canvas& c,const UiFrame& f,bool pad) {
    if(!droneReady(f)) {
        linkPrompt(c,f,pad,true,linkSeat(f));
        return;
    }
    const auto room=strip(c,true);
    const float width=std::min(382.f,room.width),x=room.x+(room.width-width)*.5f;
    c.shard(x,165,width,40,9,tint(ink,.96f));
    c.key(pad?"RT":"LMB",x+33,184,aqua);
    c.text(format("Fire hacked drone   /   %.0f m",droneRange),x+71,184,23,ivory,.1f,0,false,width-91);
}
void street(const Canvas& c,const UiFrame& f,const Player& p,bool survey,bool linking) {
    const auto& e=f.world.street;
    const auto r=strip(c,survey);
    const bool live=pursuing(e),won=e.phase==StreetPhase::Won;
    const bool icon=r.width>416;
    const Color tone=live?pigment(e.kind):won?aqua:silver;
    const float left=r.x+(icon?60:14),right=r.x+r.width-20;
    c.shard(r.x,r.y,r.width,r.height,11,tint(ink,.93f));
    c.fadeH(r.x,r.y,r.width*.64f,r.height,tint(tone,.13f),tint(tone,0));
    c.box(r.x,r.y,4,r.height,tone);
    if(icon)sigil(c,e,r.x+31,r.y+31,17,tone);
    const bool revenge=e.kind==StreetKind::Hunter && f.world.grudge && live;
    const auto title=revenge?format("REVENGE HUNTER  %d",int(f.world.grudge)):capitals(streetName(e.kind));
    c.text(title,left,r.y+19,24,tone,1,0,false,right-left-107);
    const auto due=e.phase==StreetPhase::Active && remaining(e)<=(e.kind==StreetKind::Storm?60:120)?orange:ivory;
    c.tag(deadline(e),right,r.y+19,22,live?due:tone,.3f,1,100);
    if(live) {
        c.text(instruction(f),left,r.y+46,23,ivory,0,0,false,right-left-81);
        if(cargo(e)) {
            // A wreck has no remaining HP. Keep the live deadline and
            // give each player their own approach distance instead.
            c.tag(format("%.1f m",dist(p.pos,e.pos)),right,r.y+46,21,tone,.2f,1,76);
        } else {
            c.tag(progress(e),right,r.y+46,21,ivory,.2f,1,76);
            const float width=r.width-15;
            c.box(r.x+4,r.y+63,width,4,tint(silver,.22f));
            const float ratio=fraction(e.progress,e.goal);
            const float fill=health(e.kind)?1-ratio:ratio;
            if(fill>0)c.box(r.x+4,r.y+63,width*fill,4,tone);
        }
        if(!survey)bearing(c,f,p,linking);
    } else {
        const auto scrap=p.scrap>=99?"Scrap full":"+1 scrap";
        auto result=won?format("%s   /   Reactor %d   %s",scrap,int(p.reactor),reactorName(p.reactor)):
            "No salvage. Continue the sweep.";
        if(won && e.kind==StreetKind::Vault && f.world.vaultRoad)
            result=format("%s   /   Reactor %d   /   Vault %c unlocked",scrap,int(p.reactor),'A'+f.world.vaultRoad-1);
        if(!won && e.kind==StreetKind::Hunter && f.world.grudge)
            result="No salvage. The hunter returns stronger.";
        c.text(result,left,r.y+46,23,ivory,0,0,false,right-left);
    }
}

// Light only the implant which fired on this seat. A Hunter drive, a
// bounty hunter and a crew member's kill are distinct from this reactor.
struct Lights {
    std::uint32_t weapon{},core{},purchase{},deal{};
    void sample(const Event& e,std::uint32_t tick) {
        if(e.value>=float(Reaction::Scissor) && e.value<=float(Reaction::Ricochet))weapon=tick+1;
        if(e.value>=float(Reaction::SparkRun) && e.value<=float(Reaction::GravityRift))core=tick+1;
        if(e.value==float(Reaction::Market)) { purchase=tick+1;deal=e.id; }
    }
    static float glow(std::uint32_t fired,std::uint32_t tick) {
        const auto age=tick+1-fired;
        return fired && age<24?(24-age)/24.f:0.f;
    }
};
constexpr const char* marketReceipt(std::uint32_t deal) {
    switch(deal) {
    case 1:return "REACTOR UPGRADED";
    case 2:return "SURGE   /   ULT + SHIELD";
    case 4:return "WEAPON REWIRED";
    case 5:return "TWIN CORE   /   BOTH MODS";
    case 6:return "BLIND BOX   /   EMPTY";
    case 7:return "BLIND BOX   /   TWIN CORE";
    case 8:return "BLIND BOX   /   SURGE";
    default:return "";
    }
}
void equipment(const Canvas& c,const UiFrame& f,const Player& p,const Lights& lights) {
    if(p.mutation==Mutation::None && !p.reactor && !p.scrap && !p.pact)return;
    const float x=479,y=c.h-151;
    const auto accent=kit(p.diver).accent;
    const auto ice=Color{111,228,255,255};
    c.shard(x,y-16,417,32,8,tint(ink,.82f));
    if(f.motion) {
        const auto shot=Lights::glow(lights.weapon,f.world.tick),arc=Lights::glow(lights.core,f.world.tick);
        if(shot)c.fadeH(x,y-16,175,32,tint(accent,shot*.43f),tint(accent,0));
        if(arc)c.fadeH(x+173,y-16,138,32,tint(ice,arc*.46f),tint(ice,0));
    }
    c.icon(kit(p.diver).weapon,x+18,y,25,accent);
    if(!p.pinTicks)c.text(p.fused?"TWIN CORE":capitals(modSpec(p.mutation).name),
                         x+36,y,21,p.fused?amber:ivory,.35f,0,false,131);
    for(int i=0;i<3;++i) {
        const float u=x+180+8*i;
        c.line(u,y+7,u+5,y-7,5,i<p.reactor?ice:tint(silver,.3f));
    }
    c.text(capitals(reactorName(p.reactor)),x+212,y,20,p.reactor?ice:silver,.3f,0,false,103);
    c.tag(format("%d SCRAP",int(p.scrap)),x+399,y,20,amber,.1f,1,76);
    // Pins are short-lived. Use the weapon slot itself as the fuse so the
    // prompt and the district-long pact never compete with the drive icons.
    if(p.pinTicks) {
        const auto hint=installed(p,Mutation::Recall)?"RELEASE FIRE":installed(p,Mutation::Scissor)?"CUT NOW":"BLAST SET";
        const float total=installed(p,Mutation::Scissor)?30.f:36.f;
        c.tag(hint,x+36,y,20,accent,.2f,0,131);
        c.box(x+34,y+13,134*fraction(p.pinTicks,total),3,accent);
    }
    if(p.pact)c.tag("PACT  +25% DAMAGE",x+399,y+31,19,Color{255,132,117,255},.3f,1,202);
    else if(lights.purchase && f.world.tick+1-lights.purchase<180 && *marketReceipt(lights.deal))
        c.tag(marketReceipt(lights.deal),x+399,y+31,19,lights.deal==6?orange:ice,.3f,1,229);
    else if(f.world.grid.raid && vault(f.world,f.world.room-1))
        c.tag("VAULT   +2 BONUS SCRAP",x+399,y+31,19,aqua,.3f,1,229);
    else if(f.world.phase==RunPhase::Travel && f.world.room==3 && p.mutation!=Mutation::None)
        c.tag("MARKET AFTER SECTOR 4",x+399,y+31,19,amber,.3f,1,229);
    else if(f.world.siege)
        c.tag(format("SIEGE CLEAR   +%u RENOWN",arcologyReward),x+399,y+31,19,amber,.3f,1,229);
}

void tyrantCue(const Canvas& c,const State& s) {
    if(s.phase!=RunPhase::Combat || s.tyrant==Tyrant::None || !bossFight(s) || blackoutLive(s))return;
    for(int i=0;i<s.enemyCount;++i) {
        const auto& e=s.enemies[i];
        if(e.kind!=EnemyKind::Boss || e.hp<=0 || e.action!=EnemyAction::Windup)continue;
        const char* line=nullptr;
        switch(s.tyrant) {
        case Tyrant::Engine:line="Hit the glowing flank to break a leg";break;
        case Tyrant::Prophet:if(e.pattern==3)line="Kill the pups before he feeds";break;
        case Tyrant::Queen:line=e.pattern==2?"Get clear of the blast":"Step behind the sweep";break;
        case Tyrant::Mimic:
            line=e.pattern==2?"Copied hammer   /   Leave the circles":
                 e.pattern==3?"Copied rail   /   Sidestep the shot":"Copied blade   /   Dodge the cuts";
            break;
        default:break;
        }
        if(!line)return;
        const float w=std::min(506.f,c.measure(line,23,.2f)+42);
        c.shard((c.w-w)*.5f,90,w,35,9,tint(ink,.92f));
        c.text(line,c.w*.5f,107,23,ivory,.2f,.5f,false,w-30);
        return;
    }
}
} // namespace overdriveUi
