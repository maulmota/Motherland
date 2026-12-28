// Hero selection is deliberately separate from mode selection. Gallery owns
// only menu state. The launch command remains the single simulation boundary.
struct GalleryPortraits {
    std::array<RenderTexture2D,3> pictures{};
    bool ready{};
    ~GalleryPortraits() {
        if(IsWindowReady()) for(auto& p:pictures) if(p.id)UnloadRenderTexture(p);
    }
    void build(const Canvas& c) {
        // Render each face once, using the same camera, armour and shader as
        // the live preview. A cropped viewport avoids readback and extra assets.
        if(ready)return;
        ready=true;
        constexpr float side=288, full=1034;
        constexpr Vector2 eye[]={{.307f,.238f},{.302f,.238f},{.537f,.224f}};
        for(int i=0;i<3;++i) {
            auto& target=pictures[i];
            target=LoadRenderTexture(int(side),int(side));
            if(!IsRenderTextureValid(target))continue;
            const auto d=Diver(i);
            const auto tone=kit(d).accent;
            BeginTextureMode(target);
            ClearBackground({13,22,30,255});
            DrawCircleGradient(144,126,200,tint(tone,.37f),tint(tone,0));
            // drawDiverPreview accepts logical window coordinates, even when
            // its active framebuffer is smaller than the window's framebuffer.
            const float h=float(GetRenderHeight());
            const float sx=float(GetScreenWidth())/GetRenderWidth(),sy=float(GetScreenHeight())/h;
            const Rectangle crop{(side*.5f-eye[i].x*full)*sx,
                                 (h-side*.5f-eye[i].y*full)*sy,full*sx,full*sy};
            drawDiverPreview(d,crop,1.2f,c.a.root,false);
            EndTextureMode();
            SetTextureFilter(target.texture,TEXTURE_FILTER_BILINEAR);
        }
    }
    void stamp(const Canvas& c,Diver d,const Rectangle& r)const {
        const auto& texture=pictures[int(d)].texture;
        if(!texture.id) {
            c.icon(kit(d).weapon,r.x+57,r.y+57,66,kit(d).accent);
            return;
        }
        DrawTexturePro(texture,{0,0,float(texture.width),-float(texture.height)},
                       {r.x*c.s,r.y*c.s,r.height*c.s,r.height*c.s},{},0,WHITE);
    }
};

#include "collection.inl"

struct Gallery {
    PairCollection collection;
    Item mode{Item::Solo};
    Difficulty difficulty{Difficulty::Standard};
    int opener{-1};
    int bots{};
    bool otherCompanion{};
    double switchedAt{-1};
    bool pick(Diver& d,Diver next) {
        if(d!=next) {
            d=next;
            otherCompanion=false;
            switchedAt=GetTime();
        }
        return true;
    }
    float entrance(bool motion)const {
        if(!motion)return 0;
        const auto t=float(std::clamp((GetTime()-switchedAt)/.130,0.,1.));
        return 1-t*t*(3-2*t);
    }
    static std::string powerName(Diver d) {
        std::string name=kit(d).power;
        for(auto& ch:name)if(ch>='A' && ch<='Z')ch+='a'-'A';
        if(d==Diver::Vesper)return "Elemental "+name;
        name[0]+='A'-'a';
        return name;
    }
    GalleryPortraits portraits;
    struct Brief {
        const char *role,*mechanic,*strength,*effect,*tradeoff,*move,*technique;
    };
    static constexpr Brief brief(Diver d) {
        switch(d) {
            case Diver::Rook:return {"BRAWLER","BASTION","Build guard by fighting up close.",
                                     "When your shield breaks, fire a counterblast.",
                                     "Slow to close on ranged enemies.",
                                     "BRACE","Cancel a Brute's slam. Use charged Rupture inside its warning circle."};
            case Diver::Sable:return {"SNIPER","LOCK-ON","Mark a priority target with repeated hits.",
                                      "The fourth hit detonates the mark.",
                                      "Your mark fades after 2.15 s.",
                                      "SIDESTEP","After two hits, strafe 1.5 m. Take one shot at a new target and keep your mark."};
            default:return {"SKIRMISHER","CADENCE","Cleave through groups to build tempo.",
                            "At full tempo, your third cut sends out a shockwave.",
                            "A lone target builds no Cadence.",
                            "UNHOOK","Hit a Warden's shield. Switch elements on the second cut to stop its bash."};
        }
    }
    static constexpr Diver step(Diver d,int delta) {return Diver((int(d)+3+delta)%3);}
    void crewSize(int count) {
        if(count!=bots)otherCompanion=false;
        bots=count;
    }
    // Below the idle hammer, alongside the AI crew count.
    static Rectangle partnerArea(const GalleryLayout& g) {return {g.x+816,g.y+664,208,70};}
    Diver partner(Diver current)const {return step(current,otherCompanion?2:1);}
    const char* allyTip(Diver current)const {
        if(bots!=1)return "AI allies can fight and revive you.";
        switch(partner(current)) {
            case Diver::Rook:return "Rook can hold the front line and revive you.";
            case Diver::Sable:return "Sable can snipe targets and revive you.";
            default:return "Vesper can clear crowds and revive you.";
        }
    }
    bool withAlly(Diver current,Diver role)const {
        // Show the initial formation. A human joining later can take an AI
        // seat, and the host then fills missing roles around the new party.
        if(mode==Item::Join)return false;
        if(bots==1)return partner(current)==role;
        for(int i=1;i<=bots;++i)if(step(current,i)==role)return true;
        return false;
    }
    bool update(const Canvas& c,const Controls& k,const std::string& seed,Diver& d) {
        const GalleryLayout g(c);
        auto tapped=[&](Rectangle rect){return k.click && CheckCollisionPointRec(c.mouse(),rect);};
        for(int i=0;i<3;++i)if(tapped(g.diver(i)))return pick(d,Diver(i));
        const bool pad=IsGamepadAvailable(0);
        int dir=tapped(g.cycle(-1))?-1:tapped(g.cycle(1))?1:k.dx;
        // Arrow keys follow the vertical portraits. Read the keys explicitly
        // because k.dy also carries D-pad/stick navigation for the footer.
        if(!dir)dir=keyHeld(KEY_DOWN)-keyHeld(KEY_UP);
        if(!dir)dir=keyHeld(KEY_S)-keyHeld(KEY_W);
        if(!dir)dir=IsKeyPressed(KEY_D)-IsKeyPressed(KEY_A);
        if(!dir && pad)dir=k.rb-k.lb;
        if(dir)return pick(d,step(d,dir));
        if(mode==Item::Join)return false;
        if(IsKeyPressed(KEY_G) || (pad && IsGamepadButtonPressed(0,GAMEPAD_BUTTON_MIDDLE_LEFT))) {
            crewSize((bots+1)%MaxPlayers);
            return true;
        }
        for(int i=0;i<MaxPlayers;++i)if(tapped(g.crew(i))) {
            crewSize(i);
            return true;
        }
        if(bots==1 && (tapped(partnerArea(g)) || IsKeyPressed(KEY_F) ||
                       (pad && IsGamepadButtonPressed(0,GAMEPAD_BUTTON_RIGHT_TRIGGER_2)))) {
            otherCompanion=!otherCompanion;
            return true;
        }
        for(int i=0;i<4;++i) {
            if(IsKeyPressed(KEY_ONE+i)||IsKeyPressed(KEY_KP_1+i)||tapped(g.level(i))) {
                difficulty=Difficulty(i);
                return true;
            }
        }
        if(k.y){difficulty=Difficulty((int(difficulty)+1)%4);return true;}
        if(!seed.empty())return false;
        dir=IsKeyPressed(KEY_RIGHT_BRACKET)-IsKeyPressed(KEY_LEFT_BRACKET);
        if(pad && IsGamepadButtonPressed(0,GAMEPAD_BUTTON_LEFT_THUMB))dir=1;
        if(tapped(g.district()))dir=c.mouse().x<g.district().x+49?-1:1;
        if(dir){opener=(opener+dir+6)%5-1;return true;}
        return false;
    }
    std::string districtName(const std::string& seed)const {
        uint32_t n{};
        if(!seed.empty())return parseNumber(seed,n)?capitals(themeName(themeFor(n))):"INVALID SEED";
        return opener<0?"ANY DISTRICT":capitals(themeName(Theme(opener)));
    }
    void summary(const Canvas& c,Diver d,bool host,const std::string& seed)const {
        const float x=c.left,y=c.mid-(host?123.f:197.f);
        c.box(x,y-31,541,62,tint(ink,.68f));
        c.icon(kit(d).weapon,x+29,y,34,kit(d).accent);
        c.text(capitals(diverName(d)),x+57,y,31,ivory,.3f);
        const auto setup=host?districtName(seed)+"  /  "+capitals(difficultyName(difficulty)):"HOST CHOOSES RUN SETTINGS";
        c.tag(setup,x+521,y,20,amber,.6f,1,307);
        if(host && bots) {
            const auto allies=bots==1?"AI "+capitals(diverName(partner(d))):format("%d AI",bots);
            c.tag(allies+"   /   GUESTS TAKE PRIORITY",x,y-62,21,aqua,1,0,541);
        }
    }
    static void button(const Canvas& c,const Row& row,bool hot,bool pad) {
        const auto& r=row.r;
        const bool launch=row.id==Item::Launch;
        const float cy=r.y+r.height*.5f;
        Color fg=hot?ink:launch?amber:ivory;
        c.shard(r.x,r.y,r.width-8,r.height,21,hot?amber:tint(launch?amber:silver,launch?.19f:.06f));
        c.key(launch?(pad?"A":"ENTER"):(pad?"B":"ESC"),r.x+(launch?60:42),cy,hot?ivory:fg);
        c.text(row.caption,r.x+(launch?126:91),cy,launch?36.f:27.f,fg,1.1f);
        if(launch)for(int i=0;i<2;++i) {
            float end=r.x+r.width-80+i*13+(hot?4*pulse():0);
            c.line(end,cy-10,end+10,cy,3,fg);
            c.line(end,cy+10,end+10,cy,3,fg);
        }
    }
    void runSettings(const Canvas& c,const GalleryLayout& g,Diver current,bool pad,bool editing,const std::string& seed)const {
        const float x=g.x+1042,y=g.y;
        if(mode==Item::Join) {
            c.icon(Mark::Host,x+18,y+580,34,amber);
            c.tag("HOST SETTINGS",x+51,y+580,23,amber,2);
            c.paragraph("The host chooses the district, seed, difficulty and AI crew.",x,y+626,458,27,ivory);
            return;
        }
        c.tag("DIFFICULTY",x,y+556,22,silver,1.4f);
        c.key(pad?"Y":"1-4",x+186,y+556,amber);
        c.tag(format("%u%% RENOWN",renownPercent(1,difficulty)),x+484,y+556,21,amber,.6f,1);
        for(int i=0;i<4;++i) {
            const auto rect=g.level(i);
            bool active=i==int(difficulty),hot=!editing && !pad && CheckCollisionPointRec(c.mouse(),rect);
            c.box(rect.x,rect.y,rect.width,rect.height,active?amber:tint(silver,hot?.26f:.11f));
            if(active) {
                // A two-pixel outline at 960x540. Keep the filled amber
                // treatment for the action that will actually start a run.
                constexpr float edge=3.4f;
                c.box(rect.x+edge,rect.y+edge,rect.width-2*edge,rect.height-2*edge,Color{37,30,17,255});
            }
            c.text(difficultyName(Difficulty(i)),rect.x+rect.width*.5f,rect.y+27,25,active||hot?amber:ivory,
                   .15f,.5f,false,rect.width-10);
        }
        c.text("Wave 1    "+openingRange(1,difficulty,1+bots,bots)+format(" foes    /    %d%% enemy damage",attackPercent(1,difficulty)),
               x,y+665,23,silver,0,0,false,484);
        if(bots==1) {
            const auto r=partnerArea(g);
            const bool hover=!editing && !pad && CheckCollisionPointRec(c.mouse(),r);
            c.shard(r.x,r.y,r.width,r.height,13,tint(ink,.91f));
            c.shard(r.x,r.y,r.width,r.height,13,tint(hover?amber:aqua,hover?.23f:.14f));
            aiVisor(c,r.x+27,r.y+19,aqua);
            c.text("AI "+capitals(diverName(partner(current))),r.x+54,r.y+19,26,ivory,.6f,0,false,136);
            c.key(pad?"RT":"F",r.x+27,r.y+49,amber);
            c.tag("SWAP ALLY",r.x+54,r.y+49,21,hover?ivory:amber,.7f,0,127);
        }
        c.tag("AI CREW",x,y+711,22,bots?aqua:silver,1.4f);
        c.key(pad?"VIEW":"G",x+144,y+711,amber);
        for(int i=0;i<MaxPlayers;++i) {
            const auto box=g.crew(i);
            const bool active=i==bots, hover=!pad && !editing && CheckCollisionPointRec(c.mouse(),box);
            const auto tone=active?aqua:hover?amber:silver;
            c.box(box.x,box.y,box.width,box.height,tint(tone,active?.18f:hover?.21f:.08f));
            if(active)c.box(box.x,box.y+box.height-3,box.width,3,tone);
            c.tag(std::to_string(i),box.x+box.width*.5f,box.y+22,25,active||hover?tone:ivory,.1f,.5f);
        }
        const auto r=g.district();
        bool fixed=!seed.empty(),hot=!fixed && !editing && !pad && CheckCollisionPointRec(c.mouse(),r);
        float cy=r.y+r.height*.5f;
        c.box(r.x,r.y,r.width,r.height,tint(silver,hot?.16f:.065f));
        if(fixed || pad) {
            c.icon(Mark::Seed,r.x+29,cy,29,amber);
            if(!fixed)c.key("LS",r.x+r.width-30,cy,amber);
        } else {
            c.key("[",r.x+26,cy,amber);
            c.key("]",r.x+r.width-26,cy,amber);
        }
        c.text(districtName(seed),r.x+r.width*.5f,cy,26,hot?amber:ivory,.7f,.5f,false,r.width-101);
    }
    void roster(const Canvas& c,const GalleryLayout& g,const UiFrame& f,Diver current,bool pad,bool editing)const {
        const float x=g.x+74,y=g.y;
        c.icon(Mark::Seal,x+21,y+78,47,amber);
        c.tag(mode==Item::Solo?"SOLO RUN":mode==Item::Host?"HOST CO-OP":"JOIN CO-OP",x+60,y+78,24,amber,2.6f);
        if(mode!=Item::Join) {
            c.fadeH(g.x+592,y+45,432,66,tint(ink,.89f),tint(ink,.46f));
            if(bots==1)c.icon(kit(partner(current)).weapon,g.x+614,y+65,26,kit(partner(current)).accent);
            else aiVisor(c,g.x+614,y+65,aqua);
            c.text(allyTip(current),g.x+639,y+65,23,ivory,.1f,0,false,378);
            c.text("Best times require 0 AI allies.",g.x+639,y+93,22,bots?amber:aqua,.2f,0,false,378);
        }
        c.text("SELECT DIVER",x,y+153,48,ivory,.4f);
        for(int side:{-1,1}) {
            const auto r=g.cycle(side);
            bool hot=!pad && !editing && CheckCollisionPointRec(c.mouse(),r);
            c.key(side<0?(pad?"LB":"W/A"):(pad?"RB":"S/D"),r.x+r.width*.5f,y+153,hot?amber:ivory);
        }
        for(int i=0;i<3;++i) {
            const Diver d=Diver(i);
            bool active=d==current;
            auto a=g.diver(i);
            const bool hover=!pad && !editing && CheckCollisionPointRec(c.mouse(),a);
            const auto accent=kit(d).accent;
            c.box(x,a.y,a.width,a.height,tint(ink,.67f));
            c.fadeH(x+110,a.y,a.width-110,a.height,tint(accent,active?.45f:hover?.28f:.11f),
                    tint(accent,active?.12f:0.f));
            portraits.stamp(c,d,a);
            c.fadeH(x+75,a.y,39,a.height,tint(ink,0),tint(ink,.51f));
            const float tx=x+133;
            c.text(capitals(diverName(d)),tx,a.y+41,40,active||hover?ivory:silver,.65f);
            c.tag(brief(d).role,tx,a.y+80,21,active||hover?accent:silver,1.6f);
            if(withAlly(current,d)) {
                const float w=active?62.f:45.f;
                c.shard(x+a.width-w-7,a.y+65,w,29,7,tint(aqua,.21f));
                c.tag(active?"+ AI":"AI",x+a.width-w*.5f-10,a.y+80,20,aqua,.8f,.5f);
            }
            c.box(x,a.y,active?5.f:2.f,a.height,tint(accent,active?1.f:.57f));
            if(active) {
                c.box(x,a.y+a.height-3,a.width,3,accent);
                c.icon(Mark::Check,x+a.width-24,a.y+40,23,accent);
            }
        }
        const auto& stats=profileFor(f);
        const auto tone=kit(current).accent;
        drawInsignia(c,current,stats.rank(current),x+30,y+643,62);
        c.text(capitals(stats.title(current)),x+79,y+631,26,ivory,.6f,0,false,248);
        c.tag(format("RANK %d",int(stats.rank(current))),x+79,y+661,20,tone,1.5f);
        c.box(x,y+689,333,4,tint(silver,.23f));
        c.box(x,y+689,333*rankProgress(stats,current),4,tone);
        c.tag("RENOWN",x,y+714,20,silver,1.1f);
        c.tag(std::to_string(stats.earned(current))+" / "+std::to_string(stats.nextGoal(current)),
              x+333,y+714,20,ivory,.2f,1,220);
    }
    static void loadout(const Canvas& c,const GalleryLayout& g,const UiFrame& f,Diver d,
                        const LoadoutPanel& panel,bool pad,bool editing) {
        const auto r=g.kit();
        const float x=r.x,y=g.y,w=r.width;
        const auto accent=kit(d).accent;
        const auto notes=brief(d);
        c.tag(notes.mechanic,x,y+78,24,accent,3);
        c.icon(Mark::Heart,x+w-112,y+78,25,life);
        c.tag(format("%.0f HP",diverHp(d)),x+w,y+78,23,ivory,.6f,1);
        c.text(capitals(diverName(d)),x,y+147,94,ivory,1.4f);
        const float longest=std::max(c.measure(notes.strength,26),c.measure(notes.effect,26));
        const float size=26*std::min(1.f,w/longest);
        c.text(notes.strength,x,y+213,size,ivory);
        c.text(notes.effect,x,y+243,size,ivory);
        c.text(notes.tradeoff,x,y+279,24,amber,.1f,0,false,w);
        const bool hover=!pad && !editing && CheckCollisionPointRec(c.mouse(),r);
        c.line(x,r.y,x+w,r.y,1,tint(silver,.42f));
        c.line(x,r.y+r.height,x+w,r.y+r.height,1,tint(silver,.42f));
        if(hover)c.box(r.x,r.y,r.width,r.height,tint(accent,.08f));
        const bool alt=panel.alternate(f,d);
        const auto tune=panel.tuning(f,d);
        c.tag(capitals(kitFor(d,alt).name)+(tune?"  +":""),x,y+335,23,accent,2);
        c.key(pad?"RS":"T",x+w-159,y+335,amber);
        c.tag("LOADOUT",x+w-119,y+335,22,hover?ivory:amber,1.3f);
        c.icon(Mark::Edit,x+w-12,y+335,24,amber);

        // The right-click cast stays with the diver when kit slots are mixed.
        const bool dash=alt!=bool(tune&1),ult=alt!=bool(tune&2);
        const auto power=powerName(d);
        struct Slot {const char *label,*binding,*name;int mark;bool variant;};
        const Slot slots[]{
            {"PRIMARY", pad?"RT":"LMB",    kitFor(d,alt).primary,   0,alt},
            {"POWER",   pad?"LT":"RMB",    power.c_str(),          -1,false},
            {"MOBILITY",pad?"A":"SPACE",   kitFor(d,dash).mobility, 1,dash},
            {"ULTIMATE",pad?"DOWN":"R",    kitFor(d,ult).ultimate,  2,ult}
        };
        float pos=y+378;
        for(auto& slot:slots) {
            if(slot.mark<0)c.icon(kit(d).cast,x+18,pos,34,accent);
            else kitMark(c,d,slot.variant,slot.mark,x+18,pos,35,accent);
            c.tag(slot.label,x+52,pos,20,silver,1.1f);
            c.key(slot.binding,x+199,pos,silver);
            c.text(slot.name,x+w-3,pos,27,ivory,.2f,1,false,234);
            pos+=39;
        }
    }
    void draw(const Canvas& c,const UiFrame& f,Diver d,const LoadoutPanel& panel,const Backdrop& bg,
              bool pad,bool editing,const std::string& seed) {
        const GalleryLayout g(c);
        auto a=g.preview(d);
        const bool alt=panel.alternate(f,d);
        // The twin barrels are wider than the rail. Hold the lens farther
        // right for that kit, with room for the full idle sway and the glow.
        if(d==Diver::Sable && alt)a.x+=30;
        const float settle=entrance(f.motion);
        // The trailing scarf sweeps left while the blade swings right.
        // Bring Vesper in vertically so neither edge gets closer to text.
        if(d==Diver::Vesper) {a.x+=15;a.y+=settle*12;}
        else a.x+=settle*(d==Diver::Sable?14.f:-11.f);
        const auto tone=kit(d).accent;
        if(c.a.clarity.id)EndShaderMode();
        portraits.build(c);
        bg.draw(c,false,true);
        c.box(0,0,c.w,c.h,tint(ink,.36f));
        c.fadeH(0,0,g.x+633,c.h,tint(ink,.96f),tint(ink,.08f));
        c.fadeH(g.x+761,0,365,c.h,tint(ink,0),tint(ink,.95f));
        c.box(g.x+1126,0,c.w-g.x-1126,c.h,tint(ink,.95f));
        c.fadeV(0,g.y+474,c.w,254,tint(ink,0),tint(ink,.92f));
        c.box(0,g.y+728,c.w,c.h-g.y-728,tint(ink,.92f));
        // A soft pool of reflected weapon light keeps the live model grounded.
        BeginBlendMode(BLEND_ADDITIVE);
        DrawCircleGradient(int((g.x+705)*c.s),int((g.y+399)*c.s),404*c.s,
                           tint(tone,.21f+.045f*pulse(1.7f)+settle*.09f),tint(tone,0));
        EndBlendMode();
        drawDiverPreview(d,{a.x*c.s,a.y*c.s,a.width*c.s,a.height*c.s},float(GetTime()),c.a.root,alt);
        if(c.a.clarity.id)BeginShaderMode(c.a.clarity);
        c.line(g.x+74,g.y+746,g.x+1526,g.y+746,1,tint(silver,.25f));
        roster(c,g,f,d,pad,editing);
        collection.hint(c,f,d,alt,pad,editing);
        loadout(c,g,f,d,panel,pad,editing);
        // The technique sits in the shadow under the current weapon, clear
        // of the selectable kit and the launch controls at minimum width.
        const auto tip=brief(d);
        const float left=g.x+457,top=g.y+632;
        c.fadeV(left-19,top-32,550,140,tint(ink,0),tint(ink,.77f));
        c.line(left,top,left+27,top,3,tone);
        c.tag(tip.move,left+40,top,22,tone,2);
        const bool swap=mode!=Item::Join && bots==1;
        const float tipWidth=swap?partnerArea(g).x-left-18:d==Diver::Rook?388.f:526.f;
        c.paragraph(tip.technique,left,top+41,tipWidth,23,ivory);
        runSettings(c,g,d,pad,editing,seed);
    }
};
