// Personal salvage uses the same 100-unit drawing surface as the imprint
// seals. Keep the silhouette readable before adding highlights and cutouts.
namespace salvageUi {
constexpr Color hue(Rarity tier) {
    return tier==Rarity::Relic ? amber : tier==Rarity::Rare ? violet : imprint::cyan;
}

void glyph(const Canvas& c,ItemId id,float x,float y,float size,Color color) {
    if(!validItem(id) || size<=0 || !color.a)return;
    const imprint::Etch z{c,x+size*.5f,y+size*.5f,size*.01f};
    const Color light{ivory.r,ivory.g,ivory.b,color.a},cut{ink.r,ink.g,ink.b,color.a};
    const Color steel{static_cast<unsigned char>(color.r*5/9),static_cast<unsigned char>(color.g*5/9),
                      static_cast<unsigned char>(color.b*5/9),color.a};
    using I=ItemId;
    switch(id) {
        case I::Foil:
            z.face(color,{{6,84},{52,18},{95,6},{50,73}});
            z.face(light,{{6,84},{52,18},{95,6},{45,33}});
            z.face(steel,{{6,84},{95,6},{50,73}});
            z.line(cut,8,40,63,61,33);
            z.disk(cut,50,48,8);
            break;
        case I::Spikes:
            z.face(steel,{{5,36},{37,70},{32,84},{16,79}});
            z.face(color,{{95,24},{83,79},{57,83}});
            z.face(light,{{50,3},{68,55},{50,80},{32,55}});
            z.face(color,{{50,3},{68,55},{50,80}});
            z.line(color,9,14,90,86,90);
            break;
        case I::Lens:
            z.arc(color,12,45,45,31);
            z.line(color,17,67,67,91,91);
            z.line(light,8,5,45,29,45);
            z.line(light,8,45,5,45,29);
            z.disk(light,45,45,8);
            z.arc(steel,6,45,45,18,10,80);
            break;
        case I::Fuse:
            z.line(color,25,22,78,67,33);
            z.line(cut,8,30,70,59,41);
            z.line(light,12,11,69,31,89);
            z.line(light,12,58,22,78,42);
            z.line(light,7,68,32,79,21);
            z.glint(color,80,20,16);
            break;
        case I::Rewind:
            z.arc(color,11,49,51,37,186,479);
            z.arc(steel,8,49,51,21,225,446);
            z.face(light,{{3,20},{34,37},{8,55}});
            z.face(light,{{55,33},{33,51},{55,69}});
            break;
        case I::Cell:
            z.line(light,10,38,10,62,10);
            z.face(color,{{22,20},{78,20},{78,81},{67,92},{22,92}});
            z.face(steel,{{63,20},{78,20},{78,81},{67,92},{63,92}});
            z.face(cut,{{54,25},{31,59},{53,59}});
            z.face(cut,{{47,44},{69,44},{45,84}});
            break;
        case I::Primer:
            z.linework(steel,10,{{25,89},{25,13},{77,13},{77,89}});
            z.face(color,{{4,42},{58,42},{58,62},{4,62}});
            z.face(light,{{50,26},{91,52},{50,78}});
            z.line(color,8,84,31,95,20);
            z.line(color,8,84,72,95,83);
            break;
        case I::Mantle:
            z.face(steel,{{5,78},{20,22},{49,8},{37,61}});
            z.face(color,{{22,92},{40,15},{67,8},{93,76},{54,66}});
            z.face(light,{{33,44},{40,15},{67,8},{59,22}});
            z.face(steel,{{54,66},{67,24},{93,76}});
            z.face(cut,{{40,37},{59,28},{48,47}});
            break;
        case I::Reverb:
            for(float r:{26.f,41.f}) {
                z.arc(color,8,50,49,r,-45,45);
                z.arc(color,8,50,49,r,135,225);
            }
            z.line(light,9,50,32,50,90);
            z.disk(light,50,32,13);
            z.disk(cut,50,32,5);
            break;
        case I::Flywheel:
            z.arc(steel,11,50,50,37);
            for(int i=0;i<3;++i) {
                z.arc(color,13,50,50,37,120.f*i,120.f*i+75);
                const float t=2.0943951f*i;
                z.line(color,10,50,50,50+37*std::cos(t),50+37*std::sin(t));
            }
            z.disk(light,50,50,14);
            z.disk(cut,50,50,6);
            break;
        case I::Kevlar:
            z.face(color,{{9,21},{50,7},{91,21},{79,66},{50,93},{21,66}});
            z.face(steel,{{50,7},{91,21},{79,66},{50,93}});
            for(float v:{29.f,49.f})
                z.linework(cut,9,{{20,v},{50,v+17},{80,v}});
            z.linework(light,7,{{10,21},{50,7},{90,21}});
            break;
        case I::Warrant:
            z.face(color,{{18,9},{69,9},{83,23},{83,91},{18,91}});
            z.face(light,{{66,9},{83,26},{66,26}});
            z.line(cut,9,33,27,67,61);
            z.line(cut,9,67,27,33,61);
            z.line(cut,7,32,76,68,76);
            break;
        case I::Bell:
            z.disk(light,50,12,9);
            z.disk(light,50,81,12);
            z.face(color,{{13,75},{30,29},{50,16},{70,29},{87,75}});
            z.face(steel,{{50,16},{70,29},{87,75},{60,75}});
            z.line(light,8,11,74,89,74);
            z.line(cut,7,24,59,76,59);
            z.face(light,{{3,24},{19,37},{3,49}});
            z.face(light,{{97,24},{81,37},{97,49}});
            break;
        case I::Fork:
            z.arc(color,12,50,43,23,0,180);
            for(float u:{27.f,73.f})z.line(color,12,u,8,u,44);
            z.line(light,12,50,65,50,94);
            z.face(light,{{50,6},{58,28},{50,48},{42,28}});
            break;
        case I::Saw:
            for(int i=0;i<8;++i) {
                const float t=.78539816f*i;
                const auto tooth=[&](float u,float v)->Vector2 {
                    return {50+u*std::cos(t)-v*std::sin(t),50+u*std::sin(t)+v*std::cos(t)};
                };
                z.face(i%2?color:light,{tooth(24,-14),tooth(47,-5),tooth(24,12)});
            }
            z.arc(color,15,50,50,23);
            z.arc(steel,6,50,50,15);
            break;
        case I::Mine:
            z.line(steel,10,5,80,95,80);
            z.face(color,{{12,70},{23,42},{38,34},{62,34},{77,42},{88,70}});
            z.face(light,{{36,34},{64,34},{61,44},{39,44}});
            z.disk(cut,50,57,10);
            z.disk(light,50,57,5);
            z.line(color,8,50,6,50,25);
            z.line(color,8,16,16,29,30);
            z.line(color,8,84,16,71,30);
            break;
        case I::Capacitor:
            z.linework(color,11,{{17,18},{17,61},{38,85},{62,85},{83,61},{83,18}});
            z.line(light,11,17,12,17,30);
            z.line(light,11,83,12,83,30);
            z.face(light,{{54,6},{32,48},{51,48}});
            z.face(light,{{48,34},{68,34},{45,73}});
            break;
        case I::Afterimage:
            for(int i=0;i<2;++i) {
                const float u=i*22.f;
                z.linework(i?color:steel,10,{{5+u,22},{26+u,50},{5+u,78}});
            }
            z.face(light,{{45,17},{96,50},{65,50}});
            z.face(color,{{45,83},{96,50},{65,50}});
            break;
        case I::Marrow:
            z.line(color,22,26,74,74,26);
            for(float t:{20.f,65.f}) {
                z.disk(color,t,86-t,13);
                z.disk(color,t+14,100-t,13);
            }
            z.line(light,8,27,73,73,27);
            z.linework(cut,7,{{34,56},{46,56},{50,45},{56,45},{64,35}});
            break;
        case I::Counter:
            for(int i=0;i<9;++i) {
                const float t=.6981317f*i;
                const float u=std::cos(t),v=std::sin(t);
                z.face(color,{{50+u*47,50+v*47},{50+u*20-v*7,50+v*20+u*7},
                              {50+u*20+v*7,50+v*20-u*7}});
            }
            z.arc(light,8,50,50,18);
            z.disk(steel,50,50,8);
            break;
        case I::Kestrel:
            z.face(light,{{4,15},{50,40},{50,61},{26,61}});
            z.face(light,{{96,15},{50,40},{50,61},{74,61}});
            z.face(steel,{{4,15},{37,47},{26,61}});
            z.face(steel,{{96,15},{63,47},{74,61}});
            z.face(color,{{50,15},{68,43},{50,92},{32,43}});
            z.face(cut,{{39,38},{61,38},{50,55}});
            z.line(light,7,50,62,50,90);
            break;
        case I::Silence:
            z.disk(steel,50,50,29);
            z.arc(color,10,50,50,29);
            z.arc(light,8,50,50,29,120,270);
            z.disk(cut,58,44,21);
            for(float a:{0.f,90.f,180.f,270.f})z.arc(color,6,50,50,43,a-19,a+19);
            break;
        case I::Husk:
            z.face(color,{{12,56},{19,23},{49,6},{82,23},{88,56},{65,87},{36,87}});
            z.face(steel,{{49,6},{82,23},{88,56},{65,87},{49,87}});
            z.face(cut,{{19,43},{81,43},{65,66},{35,66}});
            z.face(light,{{27,47},{63,47},{37,55}});
            z.face(cut,{{36,74},{65,74},{58,95},{43,95}});
            z.line(light,7,50,32,50,13);
            z.line(light,7,40,22,60,22);
            break;
        case I::Spectrum:
            z.face(color,{{50,4},{95,81},{5,81}});
            z.face(light,{{50,4},{50,33},{5,81}});
            z.face(steel,{{50,4},{95,81},{50,33}});
            z.face(cut,{{50,33},{70,68},{30,68}});
            z.line({imprint::cyan.r,imprint::cyan.g,imprint::cyan.b,color.a},6,7,90,32,90);
            z.line({orange.r,orange.g,orange.b,color.a},6,37,90,62,90);
            z.line({violet.r,violet.g,violet.b,color.a},6,67,90,92,90);
            break;
        case I::Count:break;
    }
}

// Match the marks below each stamp to its label in the footer. The number
// of marks stays legible even when two rarity colours look alike.
void rank(const Canvas& c,Rarity tier,float cx,float cy,float alpha=1.f) {
    const int n=1+int(tier);
    for(int i=0;i<n;++i)c.diamond(cx+14*(i-(n-1)*.5f),cy,8,tint(hue(tier),alpha));
}

// Show the combined stack, before enemy defences or the diver's current
// resources. Values and caps match the authority, including partial stacks.
std::string effect(const Player& p,ItemId id) {
    using I=ItemId;
    const float v=itemPower(p,id);
    switch(id) {
        case I::Foil:return format("+%.1f%% direct damage.",9*v);
        case I::Spikes:return format("+%.1f%% damage inside 3.5 m.",18*v);
        case I::Lens:return format("+%.1f%% damage from 5 m.",18*v);
        case I::Fuse:return format("Kills cool power by %.2f s.",.18f*v);
        case I::Rewind:return format("Power cools dash by %.2f s.",.65f*v);
        case I::Cell:return format("Every 3rd kill gives %.1f energy.",6*v);
        case I::Primer:return format("+%.1f%% damage vs. 90%%+ HP.",32*v);
        case I::Mantle:return format("Dash grants %.1f shield.",std::min(32.f,4*v));
        case I::Reverb:return format("Every 5th hit adds %.1f damage.",33*v);
        case I::Flywheel:return format("Every 4th kill adds %.1f%% ult.",3*v);
        case I::Kevlar:return format("Take %.1f%% less damage.",std::min(46.f,6*v));
        case I::Warrant:return format("+%.1f%% vs. elites and bosses.",14*v);
        case I::Bell:return format("Powers pull foes within %.1f m.",4.6f+.85f*v);
        case I::Fork:return format("Hits arc for %.1f damage.",31*v);
        case I::Saw:return format("Deal %.1f damage in a 3.3 m ring.",23*v);
        case I::Mine:return format("Every 6th kill explodes for %.1f.",39*v);
        case I::Capacitor:return format("Perfect dodge gives %.1f%% ult.",std::min(100.f,12*v));
        case I::Afterimage:return format("Dash pierces for %.1f damage.",35*v);
        case I::Marrow:return format("+%.1f%% damage below half HP.",40*v);
        case I::Counter:return format("When hurt, retaliate for %.1f.",35*v);
        case I::Kestrel:return format("Auto-cannon fires for %.1f.",44*v);
        case I::Silence:return format("Ult clears bolts, +%.1f shield.",std::min(32.f,18*v));
        case I::Husk:return format("Revive at %d%% HP once per district.",huskPercent(p));
        case I::Spectrum:return format(p.diver==Diver::Mote?"Change school for a %.1f burst.":"Switch element for a %.1f burst.",58*v);
        default:return {};
    }
}

void tile(const Canvas& c,const Player& p,ItemId id,Rectangle r) {
    const auto& spec=itemSpec(id);
    const Color tone=hue(spec.rarity);
    const bool latest=id==p.items.last;
    const float mid=r.y+r.height*.5f;
    const float side=std::min(96.f,r.height),cx=r.x+side*.5f;
    c.shard(r.x,r.y,r.width,r.height,13,tint(silver,.058f));
    c.fadeH(r.x,r.y,r.width-14,r.height,tint(tone,latest?.18f:.08f),tint(tone,0));
    c.box(r.x,r.y,side,r.height,tint(ink,.43f));
    c.box(r.x,r.y,latest?5.f:3.f,r.height,latest?tone:tint(tone,.48f));
    const float size=side*.71f;
    glyph(c,id,cx-size*.5f+1,mid-size*.5f-6,size,tone);
    rank(c,spec.rarity,cx,mid+side*.36f);

    const float u=r.x+side+14,edge=r.x+r.width-15;
    const float gap=std::min(21.f,r.height*.203f);
    const auto copies=format("x%d",itemStacks(p,id));
    const float badge=std::max(55.f,c.measure(copies,26,0,true)+25);
    c.shard(edge-badge,mid-gap-16,badge,32,7,latest?tone:tint(tone,.14f));
    c.tag(copies,edge-badge*.5f-1,mid-gap,26,latest?ink:tone,0,.5f);
    const bool husk=id==ItemId::Husk;
    if(husk)c.tag(p.items.spent?"SPENT":"READY",edge-badge-12,mid-gap,21,
                  p.items.spent?imprint::red:aqua,.4f,1);
    c.text(spec.name,u,mid-gap,std::min(38.f,r.height*.425f),ivory,.25f,0,false,
           edge-u-badge-(husk?100:14));
    const auto hint=effect(p,id);
    c.text(hint,u,mid+gap,std::min(30.f,r.height*.337f),silver,0,0,false,edge-u-6);
}

void inventory(const Canvas& c,const UiFrame& f,bool pad) {
    const auto* p=player(f);
    if(!p)return;
    std::array<ItemId,itemCount> list{};
    int kinds=0;
    for(int i=0;i<itemCount;++i)if(itemStacks(*p,ItemId(i)))list[kinds++]=ItemId(i);
    const int total=itemTotal(*p);
    // At capacity the 24 stamps, descriptions and controls fit a single
    // 1600 x 900 logical canvas. Short inventories expand each row instead.
    const int cols=kinds>12?3:kinds>5?2:1;
    const int rows=std::max(1,(kinds+cols-1)/cols);
    const bool canFocus=f.world.phase==RunPhase::Combat || f.world.phase==RunPhase::Travel;
    const int focus=f.lootFocus<0?int(p->items.focus):std::clamp(int(f.lootFocus),0,3);
    const float pitch=std::min(kinds?133.f:176.f,(canFocus?646.f:672.f)/rows);
    const float width=cols==3?1488.f:cols==2?1240.f:850.f;
    const float head=canFocus?157.f:104.f;
    const float height=head+rows*pitch+64;
    const float x=(c.w-width)*.5f,y=c.mid-height*.5f,edge=x+width;
    const float top=y+head,base=top+rows*pitch;
    const auto tone=kit(p->diver).accent;
    c.box(0,0,c.w,c.h,tint(ink,.74f));
    c.box(x-24,y,width+48,height,tint(ink,.94f));
    c.fadeH(x-24,y,width+48,96,tint(tone,.10f),tint(tone,0));
    c.box(x-24,y,width+48,2,tint(tone,.45f));
    c.shard(x-24,y,119,6,6,tone);
    c.icon(Mark::Cache,x+25,y+43,50,tone);
    c.text("SALVAGE",x+65,y+43,48,ivory,1);
    c.tag(capitals(diverName(p->diver)),x+305,y+45,25,tone,1.5f);
    if(canFocus) {
        constexpr const char* descriptions[]{
            "All drops random. Pick a focus to steer future rolls.",
            "2 in 3 rolls favor long shots, bursts and boss damage.",
            "2 in 3 rolls favor cooldowns, movement and energy.",
            "2 in 3 rolls favor close combat, shields and counters."
        };
        c.text(descriptions[focus],x,y+80,25,silver,0,0,false,width-153);
        c.tag("DROP FOCUS",x,y+124,21,ivory,.7f,0,135);
        constexpr const char* keys[]{"Q","1","2","3"};
        constexpr const char* pads[]{"DN","L","UP","R"};
        constexpr const char* labels[]{"ANY","HUNT","TEMPO","BRAWL"};
        const float step=std::min(178.f,(width-143)/4.f);
        for(int i=0;i<4;++i) {
            const auto u=x+143+step*i;
            const bool on=focus==i;
            c.shard(u,y+105,step-9,38,7,tint(on?tone:silver,on?.22f:.095f));
            if(on)c.box(u,y+141,step-13,2,tone);
            c.tag(pad?pads[i]:keys[i],u+21,y+124,22,on?tone:ivory,0,.5f);
            c.box(u+42,y+113,1,21,tint(silver,.4f));
            c.tag(labels[i],u+55,y+124,22,on?ivory:silver,.6f);
        }
        if(width>1120)c.tag("RARITY UNCHANGED",edge,y+124,20,silver,.5f,1);
    } else {
        c.text("Final gear for this district.",x,y+81,25,silver);
    }
    c.tag(format(total==1?"%d ITEM":"%d ITEMS",total),edge,y+41,32,ivory,.5f,1);
    c.tag(format(kinds==1?"%d TYPE":"%d TYPES",kinds),edge,y+77,21,silver,.7f,1);

    if(!kinds) {
        const float mid=top+pitch*.5f-4;
        c.shard(x,top,width,pitch-8,21,tint(silver,.057f));
        c.icon(Mark::Strike,x+74,mid,72,amber);
        c.text("No salvage yet",x+143,mid-20,38,ivory);
        c.text("Defeat enemies and guardians to earn gear.",x+143,mid+25,28,silver);
    }
    const float stride=(width+16)/cols;
    for(int i=0;i<kinds;++i) {
        const Rectangle r{x+(i%cols)*stride,top+(i/cols)*pitch,stride-16,pitch-7};
        tile(c,*p,list[i],r);
        if(canFocus && focus && int(itemFocus(list[i]))==focus) {
            c.box(r.x,r.y,42,2,tone);
            c.diamond(r.x+9,r.y+9,7,tone);
        }
    }

    const float line=base+31;
    c.line(x,base+4,edge,base+4,1.5f,tint(silver,.28f));
    constexpr const char* names[]{"COMMON","RARE","RELIC"};
    for(int i=0;i<3;++i) {
        const float u=x+14+155*i;
        rank(c,Rarity(i),u,line);
        c.tag(names[i],u+31,line,22,hue(Rarity(i)),.7f);
    }
    if(width>1120)c.tag("STACK TOTALS   /   DIMINISHING RETURNS",x+460,line,19,silver,.35f,0,width-760);
    c.tag("RELEASE",edge-163,line,21,silver,.7f,1);
    c.key(pad?"RS":"I",edge-130,line,ivory);
    c.tag("TO CLOSE",edge,line,21,silver,.7f,1);
}

// Anchor below the objective, optional contract and live affliction rows.
void drop(const Canvas& canvas,const UiFrame& f,bool /*pad*/) {
    const auto* p=player(f);
    if(!p || !p->active || p->hp<=0 || inLobby(f) || waitingForHost(f))return;
    const auto& s=f.world;
    if(s.phase!=RunPhase::Combat && s.phase!=RunPhase::Travel)return;
    const auto id=p->items.last;
    const auto age=s.runTicks-p->items.received;
    if(!validItem(id) || !itemStacks(*p,id) || age>=180)return;

    Canvas c=canvas;
    c.shadowText=false;
    int effects=0;
    for(float left:p->afflictions)if(left>0)++effects;
    const float y=166+(p->risk<0?0.f:38.f)+42*((effects+1)/2);
    const float flare=f.motion?std::max(0.f,1.f-float(age)/14):0.f;
    const float x=46-14*flare*flare,width=388;
    const float alpha=std::min(1.f,(180-age)/20.f);
    const auto& spec=itemSpec(id);
    const auto tone=hue(spec.rarity);
    c.shard(x,y,width,76,11,tint(ink,.94f*alpha));
    c.fadeH(x,y,width-12,76,tint(tone,(.16f+.28f*flare)*alpha),tint(tone,0));
    c.box(x,y,4,76,tint(tone,alpha));
    glyph(c,id,x+12,y+5,50,tint(tone,alpha));
    rank(c,spec.rarity,x+37,y+62,alpha);
    const auto stacks=format("x%d",itemStacks(*p,id));
    const float tagWidth=c.measure(stacks,24,0,true);
    c.tag(stacks,x+width-16,y+22,24,tint(tone,alpha),0,1);
    c.text(spec.name,x+75,y+22,28,tint(ivory,alpha),.2f,0,false,width-106-tagWidth);
    c.text(effect(*p,id),x+75,y+51,23,tint(ivory,alpha),0,0,false,width-94);
    c.box(x+4,y+73,(width-16)*(1-age/180.f),3,tint(tone,.88f*alpha));
}
} // namespace salvageUi
