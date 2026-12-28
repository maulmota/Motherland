// The extra choice lives on the same hand as the three imprints. Changing the
// selection never spends anything. Only the card command leaves the client.
namespace dealUi {
enum class Offer { Weapon, Market, Installed };
constexpr Offer offer(const State& s,const Player& p) {
    if(p.mutation==Mutation::None)return Offer::Weapon;
    return s.room==3?Offer::Market:Offer::Installed;
}
constexpr int count(Offer kind) {
    return kind==Offer::Weapon?2:kind==Offer::Market?maxDeal+1:0;
}
constexpr bool available(const Player& p,Offer kind,int index) {
    return index>=0 && index<count(kind) &&
           (kind!=Offer::Market || canTrade(unsigned(index),p.scrap,p.reactor,p.fused));
}
std::string bothMods(const Player& p){
    return std::string(modSpec(diverMod(p.diver,false)).name)+"  +  "+modSpec(diverMod(p.diver,true)).name;
}
constexpr Mutation otherMod(const Player& p){return diverMod(p.diver,p.mutation==diverMod(p.diver,false));}
Rectangle strip(const Canvas& c,float shift=0) { return {c.w*.5f-645+shift,c.mid-362,1290,65}; }
Rectangle counter(const Canvas& c){return {c.w*.5f-779,c.mid-439,250,878};}
Rectangle cycleControl(const Canvas& c,Offer kind=Offer::Weapon,bool reverse=false) {
    if(kind==Offer::Market){
        const auto r=counter(c);
        return {r.x+(reverse?6:128),r.y+812,116,56};
    }
    auto r=strip(c);
    r.width=230;
    return r;
}
Rectangle option(const Canvas& c,Offer kind,int index) {
    if(kind==Offer::Market){
        const auto r=counter(c);
        return {r.x+4,r.y+230+82*index,r.width-8,76};
    }
    const auto r=strip(c);
    constexpr float gap=4;
    const float first=cycleControl(c).width+gap;
    const float width=(r.width-first+gap)/std::max(1,count(kind));
    return {r.x+first+index*width,r.y,width-gap,r.height};
}
bool update(const Canvas& c,const UiFrame& f,const Controls& k,std::uint8_t& deal) {
    const auto* p=player(f);
    if(!p)return false;
    const auto kind=offer(f.world,*p);
    if(!available(*p,kind,deal))deal=0;
    if(kind==Offer::Installed)return false;
    const auto mouse=c.mouse();
    const bool market=kind==Offer::Market;
    bool reverse=false;
    if(k.click && CheckCollisionPointRec(mouse,market?counter(c):strip(c))) {
        for(int i=0;i<count(kind);++i) {
            if(!CheckCollisionPointRec(mouse,option(c,kind,i)))continue;
            if(available(*p,kind,i))deal=std::uint8_t(i);
            return true;
        }
        reverse=market && CheckCollisionPointRec(mouse,cycleControl(c,kind,true));
        if(!reverse && !CheckCollisionPointRec(mouse,cycleControl(c,kind)))return true;
    } else {
        const bool left=IsKeyPressed(KEY_Q) || k.lb;
        const bool right=market && (IsKeyPressed(KEY_E) || k.rb);
        if(!left && !right)return false;
        reverse=market && left;
    }
    // Skip unaffordable items. Index zero is always available.
    const int n=count(kind);
    do { deal=std::uint8_t((deal+(reverse?n-1:1))%n); } while(!available(*p,kind,deal));
    return true;
}

constexpr Color ice{107,229,255,255},orchid{218,158,255,255},wine{23,15,34,255};
constexpr Color pigment(int i){
    return i==3?imprint::red:i==5?ice:i==6?orchid:imprint::gold;
}
void selector(const Canvas& c,Rectangle r,Color hue,bool chosen,bool hot,bool enabled) {
    const float x=r.x+22,y=r.y+r.height*.5f;
    const auto edge=hot?ivory:hue;
    c.box(r.x,r.y,r.width,r.height,chosen?edge:imprint::between(imprint::coal,edge,hot?.65f:.23f));
    const float b=chosen || hot?3.f:1.5f;
    c.box(r.x+b,r.y+b,r.width-b*2,r.height-b*2,imprint::coal);
    c.fadeH(r.x+b,r.y+b,r.width-b*2,r.height-b*2,tint(hue,chosen?.24f:hot?.13f:.045f),tint(hue,0));
    if(enabled) {
        c.diamond(x,y,18,chosen?edge:hot?ivory:dim);
        if(chosen) {
            c.line(x-6,y,x-1,y+5,3,ink);
            c.line(x-1,y+5,x+7,y-5,3,ink);
        } else c.diamond(x,y,12,imprint::coal);
    } else {
        c.box(x-8,y-1,16,12,dim);
        c.line(x-5,y,x-5,y-8,3,dim);
        c.line(x+5,y,x+5,y-8,3,dim);
        c.line(x-6,y-8,x+6,y-8,3,dim);
    }
}

void marketItem(const Canvas& c,const Player& p,Rectangle r,int i,bool chosen,bool hot) {
    const auto& item=tradeSpec(i);
    const bool enabled=available(p,Offer::Market,i);
    const bool full=i==1 && p.reactor>=3;
    const Color hue=!enabled?dim:pigment(i);
    selector(c,r,hue,chosen,hot,enabled);
    const float x=r.x+39,y=r.y+23,w=r.width-50;
    const auto cost=i==3?std::string("-30% HP"):item.cost?format("%d SCRAP",item.cost):std::string{};
    c.text(item.name,x,y,26,chosen?hue:enabled?ivory:silver,.1f,0,false,w-(cost.empty()?0:81));
    c.tag(cost,x+w,y,20,enabled?hue:silver,.1f,1,75);
    std::string detail;
    if(full)detail="Max level";
    else if(p.fused && i>=4)detail=i==5?"Already installed":"Twin core active";
    else if(!enabled)detail=format("Need %d more scrap",item.cost-int(p.scrap));
    else if(i==0)detail="Save for later";
    else if(i==1)detail=std::string("+1  /  ")+reactorName(p.reactor+1);
    else if(i==2)detail="Full ult + 45 shield";
    else if(i==3)detail="+25% dmg until exit";
    else if(i==4)detail=std::string("Get ")+modSpec(otherMod(p)).name;
    else if(i==5)detail="Both weapon mods";
    else detail="1 in 3 to fuse";
    c.text(detail,x,r.y+53,23,enabled?ivory:silver,0,0,false,w);
}

// The broker's amber visor and staggered coat plates are built in the same
// coordinate system as the imprints, including at the smallest window size.
void broker(const Canvas& c,float x,float y) {
    const imprint::Etch z{c,x,y,1.42f};
    constexpr Color shade{41,24,60,255},fold{83,45,109,255},edge{166,94,195,255},
                    brass{187,104,51,255},lit{255,205,92,255};
    const auto glow=c.xy(x,y);
    DrawCircleGradient(int(glow.x),int(glow.y),92*c.s,tint(orchid,.33f),tint(orchid,0));
    z.arc(tint(orchid,.62f),1.5f,50,49,44,195,345);
    z.arc(tint(orchid,.28f),4,50,49,49,209,331);
    for(float sign:{-1.f,1.f}){
        const auto u=[&](float a){return 50+sign*a;};
        z.line(tint(orchid,.48f),1,u(48),45,u(77),45);
        z.glint(lit,u(61),45,4.7f);
        z.glint(edge,u(49),22,2.2f);
        z.face(ink,{{50,55},{u(36),53},{u(74),81},{u(80),95},{50,95}});
        z.face(fold,{{u(39),62},{u(72),80},{u(76),88},{u(31),77}});
        z.face(edge,{{u(35),58},{u(70),77},{u(76),84},{u(43),67}});
        z.face(shade,{{50,78},{u(48),64},{u(38),95},{50,95}});
        z.face(brass,{{u(22),81},{u(53),68},{u(28),87}});
        z.face(lit,{{u(32),78},{u(53),68},{u(44),74}});
    }
    z.face(ink,{{16,38},{33,11},{57,3},{82,29},{89,63},{48,84},{11,64}});
    z.face(fold,{{10,62},{18,34},{34,10},{59,3},{48,21}});
    z.face(edge,{{17,35},{34,10},{59,3},{38,16}});
    z.face(shade,{{48,21},{59,3},{79,23},{87,49}});
    z.face(edge,{{59,3},{77,20},{88,52},{78,35}});
    z.face(shade,{{10,62},{48,21},{27,54},{35,71}});
    z.face(fold,{{48,21},{86,46},{91,64},{74,52}});
    z.linework(orchid,1.6f,{{11,62},{48,21},{86,46}});
    z.face(ink,{{25,50},{48,25},{76,45},{65,72},{48,83},{32,69}});
    z.face(brass,{{24,47},{46,49},{42,58},{31,55}});
    z.face(brass,{{52,49},{75,43},{68,54},{56,57}});
    z.face(lit,{{27,46},{47,49},{43,54},{31,52}});
    z.face(lit,{{51,49},{73,43},{68,50},{55,54}});
    z.line(ivory,1.7f,28,47,43,50);
    z.line(ivory,1.7f,54,50,71,45);
    z.face(brass,{{35,62},{48,55},{62,60},{58,74},{48,81},{39,74}});
    z.face(lit,{{35,62},{48,55},{62,60},{48,59}});
    for(float v:{42.f,48.f,54.f})z.line(ink,2.9f,v,64,v,73-std::abs(48.f-v)*.55f);
    z.face(fold,{{12,68},{45,83},{73,77},{38,94}});
    z.face(shade,{{47,85},{85,65},{71,86},{54,95}});
    z.line(lit,1.6f,66,55,70,66);
    z.disk(brass,70,68,3.2f);
    z.glint(lit,70,68,3.7f);
}

void market(const Canvas& c,const Player& p,bool pad,bool pending,int deal) {
    const auto r=counter(c);
    const float x=r.x,y=r.y,cx=x+r.width*.5f;
    c.box(x,y,r.width,r.height,wine);
    c.fadeV(x,y,r.width,222,tint(orchid,.14f),tint(orchid,0));
    c.shard(x,y,72,4,4,orchid);
    c.shard(x+176,y,74,4,4,imprint::gold);
    broker(c,cx,y+75);
    c.text("Black Market",cx,y+165,36,ivory,.6f,.5f,false,229);
    c.diamond(cx-92,y+201,7,imprint::gold);
    c.diamond(cx+92,y+201,7,imprint::gold);
    c.tag(format("%d SCRAP",int(p.scrap)),cx,y+201,26,imprint::gold,1.4f,.5f,165);
    const auto mouse=c.mouse();
    const bool pointer=!pad && !pending;
    for(int i=0;i<count(Offer::Market);++i){
        const auto slot=option(c,Offer::Market,i);
        const bool hover=pointer && available(p,Offer::Market,i) && CheckCollisionPointRec(mouse,slot);
        marketItem(c,p,slot,i,i==deal,hover);
    }
    if(pending) {
        c.tag("WAITING FOR CARDS",cx,y+839,21,silver,.4f,.5f,225);
        return;
    }
    for(bool back:{true,false}){
        const auto button=cycleControl(c,Offer::Market,back);
        const bool hot=pointer && CheckCollisionPointRec(mouse,button);
        const Color tone=hot?ivory:orchid;
        c.box(button.x,button.y,button.width,button.height,tint(tone,hot?.24f:.07f));
        c.key(pad?(back?"LB":"RB"):(back?"Q":"E"),button.x+26,button.y+28,tone);
        c.tag(back?"PREV":"NEXT",button.x+53,button.y+28,22,tone,.2f,0,55);
    }
}

void preview(const Canvas& c,const Player& p,Rectangle r,int deal) {
    const auto& item=tradeSpec(deal);
    const auto tone=pigment(deal);
    const float x=r.x,y=r.y;
    c.box(x,y,r.width,r.height,imprint::coal);
    c.fadeH(x,y,494,r.height,tint(tone,.19f),tint(tone,0));
    c.box(x,y,4,r.height,tone);
    c.text(item.name,x+23,y+20,27,tone);
    const auto price=!deal?std::string("No purchase"):deal==3?std::string("-30% current life"):
        format("%d scrap   /   %d left",item.cost,int(p.scrap)-item.cost);
    c.text(price,x+23,y+47,22,ivory,0,0,false,209);
    auto rule=[&](float offset){c.line(x+offset,y+9,x+offset,y+56,2,tint(tone,.43f));};
    rule(250);
    if(deal==6) {
        constexpr const char* outcomes[]{"TWIN CORE","SURGE","EMPTY"};
        constexpr const char* effects[]{"Keep both weapon mods","Full ultimate + 45 shield","Lose the 3 scrap"};
        constexpr Color colors[]{ice,imprint::gold,imprint::red};
        for(int i=0;i<3;++i) {
            const float col=250+346.f*i;
            if(i)rule(col);
            c.tag(std::string("1 IN 3   /   ")+outcomes[i],x+col+173,y+20,22,colors[i],.3f,.5f,315);
            c.text(effects[i],x+col+173,y+47,23,ivory,.1f,.5f,false,312);
        }
    } else if(deal==5 || (!deal && p.fused)) {
        for(int i=0;i<2;++i) {
            const auto& mod=modSpec(diverMod(p.diver,i==1));
            const float col=270+520.f*i;
            if(i)rule(col-20);
            c.text(mod.name,x+col,y+20,26,ice);
            c.text(mod.hint,x+col,y+47,22,ivory,0,0,false,484);
        }
    } else {
        const bool swap=deal==4;
        const auto& mod=modSpec(swap?otherMod(p):p.mutation);
        const auto current=swap?std::string(modSpec(p.mutation).name)+"  /  Switch to "+mod.name:
            p.fused?std::string("Twin core active"):std::string("Equipped   /   ")+mod.name;
        c.text(current,x+275,y+20,26,ice,0,0,false,625);
        c.text(p.fused?bothMods(p):mod.hint,x+275,y+47,22,ivory,0,0,false,625);
        rule(934);
        c.tag(format("REACTOR   %d / 3",int(p.reactor)),x+963,y+20,21,silver,.4f);
        const auto tier=deal==1?std::string("Upgrade to ")+reactorName(p.reactor+1):reactorName(p.reactor);
        c.text(tier,x+963,y+47,24,ice,0,0,false,309);
    }
}

// A street job can resolve on the last kill. Its short-lived receipt survives
// into this hand only. Never infer a win from the balance or a captured raid.
constexpr StreetPhase recap(const State& s,const Player& p) {
    const auto& job=s.street;
    if(s.phase!=RunPhase::Choice || !p.active || !p.choosing || s.grid.raid || s.siege ||
       (s.room!=1 && s.room!=2) || job.kind==StreetKind::None || !job.ticks ||
       (job.phase!=StreetPhase::Won && job.phase!=StreetPhase::Lost))return StreetPhase::Quiet;
    return job.phase;
}
void installed(const Canvas& c,const State& s,const Player& p) {
    const auto r=strip(c);
    const float x=r.x,y=r.y;
    c.box(x,y,r.width,r.height,tint(imprint::coal,.95f));
    c.fadeH(x,y,680,r.height,tint(ice,.11f),tint(ice,0));
    c.box(x,y,4,r.height,ice);
    kitMark(c,p.diver,p.alternate,0,x+38,y+32,40,ice);
    const auto& mod=modSpec(p.mutation);
    c.text(p.fused?"Twin core":mod.name,x+73,y+20,27,ice);
    c.text(p.fused?bothMods(p):mod.hint,x+73,y+47,22,ivory,0,0,false,618);
    c.line(x+715,y+10,x+715,y+55,2,tint(ice,.32f));
    const auto result=recap(s,p);
    const bool won=result==StreetPhase::Won,missed=result==StreetPhase::Lost;
    // A late guest can see a crew result without the bonus. The street and
    // sector together must have left at least two scrap and one reactor level.
    const bool bonus=won && p.scrap>=2 && p.reactor>0;
    const auto tier=p.reactor==3?std::string("REACTOR   MAX"):format("REACTOR   %d / 3",int(p.reactor));
    c.tag(tier,x+740,y+20,21,silver,.5f,0,157);
    if(bonus && p.reactor<3)c.tag("+1",x+943,y+20,23,imprint::mint,.5f,1);
    c.text(reactorName(p.reactor),x+740,y+47,25,ice);
    c.line(x+967,y+10,x+967,y+55,2,tint(ice,.32f));
    c.tag(format("%d SCRAP",int(p.scrap)),x+992,y+20,23,imprint::gold,.5f);
    if(bonus)c.tag(p.scrap==99?"MAX":"+1",x+1258,y+20,23,imprint::mint,.5f,1);
    c.text(won?"Street secured":missed?"Street missed":"Market after sector 4",
           x+992,y+47,23,won?imprint::mint:missed?imprint::red:ivory,.1f,0,false,277);
}

void draw(const Canvas& c,const UiFrame& f,const Player& p,bool pad,bool pending,std::uint8_t deal) {
    const auto& s=f.world;
    const auto kind=offer(s,p);
    if(kind==Offer::Installed) { installed(c,s,p);return; }
    if(!available(p,kind,deal))deal=0;
    if(kind==Offer::Market){
        market(c,p,pad,pending,deal);
        preview(c,p,strip(c,tradeShift(f)),deal);
        return;
    }
    const auto r=cycleControl(c);
    const auto mouse=c.mouse();
    const bool pointer=!pending && !pad;
    const bool hot=pointer && CheckCollisionPointRec(mouse,r);
    const auto hue=ice;
    c.box(r.x,r.y,r.width,r.height,tint(imprint::coal,.97f));
    c.fadeH(r.x,r.y,r.width,r.height,tint(hue,hot?.25f:.13f),tint(hue,0));
    c.box(r.x,r.y,4,r.height,hue);
    if(!pending) {
        c.box(r.x+13,r.y+12,41,41,hot?ivory:hue);
        c.tag(pad?"LB":"Q",r.x+33,r.y+32,25,ink,.45f,.5f);
    }
    c.tag("WEAPON MOD",r.x+64,r.y+20,22,hue,.3f,0,159);
    c.text("Free with card",r.x+64,r.y+47,22,ivory,0,0,false,158);
    for(int i=0;i<count(kind);++i) {
        const auto slot=option(c,kind,i);
        const bool chosen=i==deal;
        const bool hover=pointer && available(p,kind,i) && CheckCollisionPointRec(mouse,slot);
        selector(c,slot,ice,chosen,hover,true);
        const auto& mod=modSpec(diverMod(p.diver,i==1));
        c.text(mod.name,slot.x+44,slot.y+20,27,chosen?ice:ivory);
        c.text(mod.hint,slot.x+44,slot.y+47,22,ivory,0,0,false,slot.width-57);
    }
}

// The survey keeps the two-line summary even before the first imprint.
void survey(const Canvas& c,const Player& p,float x,float y) {
    const float height=p.pact?94.f:64.f;
    // Keep the scrap count and the optional third line legible over bright ground.
    c.box(0,y-18,x+592,height,tint(ink,.88f));
    c.fadeH(x+592,y-18,116,height,tint(ink,.88f),tint(ink,0));
    const auto& mod=modSpec(p.mutation);
    kitMark(c,p.diver,p.alternate,0,x+15,y,29,ice);
    c.text(p.fused?"Twin core":mod.name,x+39,y,25,ice,0,0,false,158);
    c.tag(format("REACTOR %d",int(p.reactor)),x+213,y,21,ice,.25f,0,106);
    c.text(reactorName(p.reactor),x+332,y,23,ivory,0,0,false,112);
    c.tag(format("%d SCRAP",int(p.scrap)),x+579,y,21,imprint::gold,.3f,1,118);
    c.text(p.fused?bothMods(p):mod.hint,x,y+29,22,ivory,0,0,false,554);
    if(p.pact)c.tag("BLOOD PACT   /   +25% DAMAGE UNTIL EXIT",x,y+60,21,imprint::red,.5f,0,543);
}
} // namespace dealUi
