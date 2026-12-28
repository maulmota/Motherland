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
Rectangle cycleControl(const Canvas& c,Offer kind,bool reverse=false) {
    const auto r=HandLayout(c).strip();
    if(kind==Offer::Market)return {r.x+(reverse?245:564),r.y,69,r.height};
    return {r.x,r.y,223,r.height};
}
Rectangle option(const Canvas& c,Offer kind,int index) {
    const HandLayout h(c);
    if(kind==Offer::Market)return {h.x,h.y+166+83*index,646,77};
    const auto r=h.strip();
    return {r.x+227+226*index,r.y,219,r.height};
}
Rectangle browse(const Canvas& c) {
    const auto r=HandLayout(c).strip();
    return {r.x+1076,r.y,214,r.height};
}
int cycle(const Player& p,Offer kind,int current,int dir) {
    const int n=count(kind);
    if(!n)return 0;
    // Keep scrap is always available, even with an empty wallet.
    do {current=(current+dir+n)%n;}while(!available(p,kind,current));
    return current;
}

enum class Page { Cards, Market, Details };
struct Extras {
    Page page{Page::Cards};
    int cursor{};
    double clickAfter{};

    // Browsing never sends a command. The choice becomes part of the card
    // only after the player returns to the hand and confirms an imprint.
    bool update(const Canvas& c,const UiFrame& f,const Controls& k,std::uint8_t& deal) {
        const auto* p=player(f);
        if(!p)return false;
        const HandLayout h(c);
        const auto kind=offer(f.world,*p);
        const bool market=kind==Offer::Market;
        const auto mouse=c.mouse();
        auto hit=[&](Rectangle r){return k.click && CheckCollisionPointRec(mouse,r);};
        const bool pad=IsGamepadAvailable(0);
        const bool info=IsKeyPressed(KEY_I)||(pad && IsGamepadButtonPressed(0,GAMEPAD_BUTTON_MIDDLE_LEFT));
        const bool shop=IsKeyPressed(KEY_SPACE)||(pad && IsGamepadButtonPressed(0,GAMEPAD_BUTTON_RIGHT_THUMB));
        if(!available(*p,kind,deal))deal=0;
        if(page!=Page::Cards) {
            if(k.cancel || hit(h.details()) || (page==Page::Details && (info||k.ok)) ||
               (page==Page::Market && (!market||shop))) {
                page=Page::Cards;
                return true;
            }
            if(page==Page::Details)return true;
            const bool prev=k.dx<0 || k.dy<0 || k.lb || IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_W);
            const bool next=k.dx>0 || k.dy>0 || k.rb || IsKeyPressed(KEY_E) || IsKeyPressed(KEY_S) || k.tab;
            // The full list can inspect a locked price. The quick controls
            // on the hand skip anything the player cannot buy.
            if(prev || next)cursor=(cursor+count(kind)+(prev?-1:1))%count(kind);
            bool choose=k.ok || hit(h.confirm());
            if(k.moved || k.click)for(int i=0;i<count(kind);++i) {
                if(!CheckCollisionPointRec(mouse,option(c,kind,i)))continue;
                cursor=i;
                choose=k.click;
            }
            if(choose && available(*p,kind,cursor)) {
                deal=std::uint8_t(cursor);
                page=Page::Cards;
            }
            return true;
        }
        if(info || hit(h.details())) {
            page=Page::Details;
            return true;
        }
        if(kind==Offer::Installed)return false;
        if(market && (shop || hit(browse(c)))) {
            page=Page::Market;
            cursor=deal;
            return true;
        }
        if(!market)for(int i=0;i<count(kind);++i) {
            if(hit(option(c,kind,i))) {deal=std::uint8_t(i);return true;}
        }
        const bool left=IsKeyPressed(KEY_Q) || k.lb || hit(cycleControl(c,kind,true));
        const bool right=market && (IsKeyPressed(KEY_E) || k.rb || hit(cycleControl(c,kind)));
        if(left || right) {
            deal=std::uint8_t(cycle(*p,kind,deal,left?-1:1));
            return true;
        }
        // The named offer is itself a shortcut to the catalogue.
        if(market && hit(h.strip())) {
            page=Page::Market;
            cursor=deal;
            return true;
        }
        return false;
    }
};

constexpr Color ice{107,229,255,255},orchid{218,158,255,255};
constexpr Color pigment(int i){
    return i==3?imprint::red:i==5?ice:i==6?orchid:imprint::gold;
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

std::string price(int i) {
    if(i==3)return "-30% current life";
    return i?format("%d scrap",tradeSpec(i).cost):"Free";
}
std::string reason(const Player& p,int i) {
    if(i==1 && p.reactor>=3)return "Reactor at maximum";
    if(p.fused && i>=4)return "Twin core active";
    if(!available(p,Offer::Market,i))return format("Need %d more scrap",tradeSpec(i).cost-int(p.scrap));
    return {};
}
std::string summary(const Player& p,int i) {
    if(i==1 && p.reactor>=3)return std::string(reactorName(p.reactor))+" is already active.";
    if(p.fused && i>=4)return "Both weapon mods are already active.";
    if(i==1)return reactorEffect(p.reactor+1);
    if(i==3)return "+25% damage until district exit.";
    if(i==4)return std::string("Switch to ")+modSpec(otherMod(p)).name+".";
    return tradeSpec(i).hint;
}
void market(const Canvas& c,const Player& p,bool pad,int deal,int cursor) {
    const HandLayout h(c);
    const float x=h.x,y=h.y,right=x+1290;
    c.tag("SECTOR 04",x,y+54,22,orchid,2);
    c.text("Black market",x,y+106,57,ivory);
    c.tag(format("%d SCRAP",int(p.scrap)),x+625,y+105,29,imprint::gold,.6f,1);
    for(int i=0;i<count(Offer::Market);++i){
        const auto r=option(c,Offer::Market,i);
        const float cy=r.y+r.height*.5f;
        const bool focus=i==cursor,chosen=i==deal,enabled=available(p,Offer::Market,i);
        const Color hue=enabled?(i==3?imprint::red:orchid):dim;
        c.fadeH(r.x,r.y,r.width,r.height,tint(hue,focus?.20f:.04f),tint(hue,focus?.09f:.018f));
        if(focus)c.box(r.x,r.y,4,r.height,hue);
        if(chosen)c.icon(Mark::Check,r.x+34,cy,26,ice);
        c.text(tradeSpec(i).name,r.x+65,cy,32,enabled?ivory:dim);
        c.text(price(i),r.x+r.width-23,cy,25,enabled?(i==3?imprint::red:imprint::gold):dim,0,1,false,270);
    }
    const float left=x+724,mid=(left+right)*.5f;
    const Color hue=pigment(cursor);
    broker(c,mid,y+246);
    c.text(tradeSpec(cursor).name,mid,y+378,48,ivory,0,.5f);
    c.paragraph(summary(p,cursor),mid,y+435,524,28,silver,.5f);
    if(cursor==4 || cursor==5 || (p.fused && (!cursor || cursor==6))) {
        const bool swap=cursor==4 && !p.fused;
        for(int i=0;i<(swap?1:2);++i) {
            const auto& mod=modSpec(swap?otherMod(p):diverMod(p.diver,i==1));
            const float top=y+521+i*76;
            c.text(mod.name,mid,top,28,ice,.2f,.5f);
            c.text(mod.hint,mid,top+32,24,ivory,0,.5f,false,562);
        }
    } else if(cursor==1) {
        c.tag(p.reactor>=3?"LEVEL 3 / 3":format("LEVEL %d  TO  %d / 3",int(p.reactor),int(p.reactor)+1),
              mid,y+544,25,ice,.8f,.5f);
        c.text("Every fourth kill can start a chain.",mid,y+592,26,ivory,0,.5f,false,530);
        c.text("Passive   /   2.5 s cooldown   /   Lasts this run",mid,y+634,23,silver,0,.5f,false,540);
    }
    const bool enabled=available(p,Offer::Market,cursor);
    auto cost=enabled?(cursor==3?std::string("Costs 30% of current life"):
        format("%d scrap left",int(p.scrap)-tradeSpec(cursor).cost)):reason(p,cursor);
    c.tag(capitals(cost),mid,y+709,25,enabled?hue:silver,.8f,.5f,540);
    const auto button=h.confirm();
    c.shard(button.x,button.y,button.width,button.height,19,enabled?amber:tint(silver,.12f));
    if(enabled)c.key(pad?"A":"ENTER",button.x+59,button.y+36,ivory);
    c.text(enabled?(cursor?"Select offer":"Keep scrap"):"Unavailable",button.x+button.width*.55f,
           button.y+36,32,enabled?ink:silver,.2f,.5f);
    c.text("Pay only when you choose a card.",x+284,y+816,25,silver,0,0,false,502);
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
// This strip is the only secondary decision on a hand. On ordinary
// sectors the weapon and wallet are available in Run details instead.
void draw(const Canvas& c,const State& s,const Player& p,bool pad,bool pending,int deal) {
    const auto kind=offer(s,p);
    const auto r=HandLayout(c).strip();
    const float x=r.x,cy=r.y+r.height*.5f;
    if(kind==Offer::Installed) {
        const auto result=recap(s,p);
        if(result==StreetPhase::Quiet)return;
        const bool won=result==StreetPhase::Won;
        const bool bonus=won && p.scrap>=2 && p.reactor>0;
        const auto label=won?"Street secured":"Street missed";
        c.text(label,x,cy,28,won?imprint::mint:imprint::red);
        const auto gains=bonus?(p.reactor==3?"Reactor max":"Reactor +1"):reactorName(p.reactor);
        c.text(format("%s    /    %d scrap",gains,int(p.scrap)),x+1290,cy,26,ivory,.1f,1);
        return;
    }
    if(!available(p,kind,deal))deal=0;
    if(pending)return;
    const bool pointer=!pad;
    const auto hover=[&](Rectangle box){return pointer && CheckCollisionPointRec(c.mouse(),box);};
    c.box(x,r.y,r.width,r.height,tint(ink,.66f));
    if(kind==Offer::Weapon) {
        const auto key=cycleControl(c,kind);
        c.key(pad?"LB":"Q",x+30,cy,hover(key)?ivory:ice);
        c.text("Free mod",x+63,cy,29,ivory,.1f);
        for(int i=0;i<count(kind);++i) {
            const auto cell=option(c,kind,i);
            const bool chosen=i==deal;
            const auto& mod=modSpec(diverMod(p.diver,i==1));
            const Color tone=chosen?ice:hover(cell)?ivory:silver;
            c.box(cell.x,cell.y+7,cell.width,cell.height-14,tint(tone,chosen?.14f:hover(cell)?.12f:.05f));
            if(chosen){
                c.box(cell.x,cell.y+cell.height-10,cell.width,3,ice);
                c.icon(Mark::Check,cell.x+24,cy,22,ice);
            }
            c.text(mod.name,cell.x+cell.width*.5f+(chosen?13:0),cy,27,tone,.1f,.5f,false,cell.width-(chosen?50:22));
        }
        const auto& mod=modSpec(diverMod(p.diver,deal==1));
        c.text(mod.hint,x+700,cy,25,silver,0,0,false,573);
        return;
    }
    c.text("Black market",x+18,cy-14,29,orchid);
    c.tag(format("%d SCRAP",int(p.scrap)),x+18,cy+17,22,imprint::gold,.7f);
    for(bool reverse:{true,false}){
        const auto box=cycleControl(c,kind,reverse);
        const auto tone=hover(box)?ivory:orchid;
        const float dir=reverse?-1.f:1.f;
        const float tip=box.x+34+dir*26;
        c.line(tip-dir*7,cy-7,tip,cy,2,tone);
        c.line(tip-dir*7,cy+7,tip,cy,2,tone);
        c.key(pad?(reverse?"LB":"RB"):(reverse?"Q":"E"),box.x+34-dir*8,cy,tone);
    }
    c.text(tradeSpec(deal).name,x+439,cy-(deal?15:0),30,ivory,.1f,.5f,false,232);
    if(deal)c.tag(capitals(price(deal)),x+439,cy+18,21,pigment(deal),.4f,.5f);
    const auto copy=summary(p,deal);
    c.paragraph(copy,x+648,cy-(c.measure(copy,24)>392?14:0),392,24,silver);
    const auto button=browse(c);
    c.box(button.x,button.y+7,button.width,button.height-14,tint(orchid,hover(button)?.23f:.11f));
    c.key(pad?"RS":"SPACE",button.x+52,cy,orchid);
    c.text("Browse",button.x+101,cy,27,ivory);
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
