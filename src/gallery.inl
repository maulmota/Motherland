// Hero selection is deliberately separate from mode selection. Gallery owns
// only menu state. The launch command remains the single simulation boundary.
struct GalleryPortraits {
    std::array<RenderTexture2D,diverCount> pictures{};
    bool ready{};
    ~GalleryPortraits() {
        if(IsWindowReady()) for(auto& p:pictures) if(p.id)UnloadRenderTexture(p);
    }
    void build(const Canvas& c) {
        // Render each face once, using the same camera, armour and shader as
        // the live preview. A cropped viewport avoids readback and extra assets.
        if(ready)return;
        ready=true;
        constexpr float side=288;
        constexpr Vector2 eye[]={{.307f,.238f},{.302f,.238f},{.537f,.224f},{.550f,.337f}};
        static_assert(std::size(eye)==diverCount);
        for(int i=0;i<diverCount;++i) {
            auto& target=pictures[i];
            target=LoadRenderTexture(int(side),int(side));
            if(!IsRenderTextureValid(target))continue;
            const auto d=Diver(i);
            const float full=d==Diver::Mote?865.f:1034.f;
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
            c.icon(kit(d).weapon,r.x+r.height*.5f,r.y+r.height*.5f,r.height*.58f,kit(d).accent);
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
    int partnerIndex{};
    double switchedAt{-1};
    bool pick(Diver& d,Diver next) {
        if(d!=next) {
            d=next;
            partnerIndex=0;
            switchedAt=GetTime();
        }
        return true;
    }
    float entrance(bool motion)const {
        if(!motion)return 0;
        const auto t=float(std::clamp((GetTime()-switchedAt)/.130,0.,1.));
        return 1-t*t*(3-2*t);
    }
    GalleryPortraits portraits;
    struct Brief {
        const char *role,*mechanic,*strength,*effect,*tradeoff;
    };
    static constexpr Brief brief(Diver d) {
        switch(d) {
            case Diver::Rook:return {"BRAWLER","BASTION","Fight up close to build guard.",
                                     "A broken shield fires a counterblast.",
                                     "Struggles to close long distances."};
            case Diver::Sable:return {"SNIPER","LOCK-ON","Focus fire to mark a target.",
                                      "The fourth hit detonates the mark.",
                                      "Marks fade after 2.15 s."};
            case Diver::Mote:return {"MAGE","STARLIGHT","Hits build stars for a wider, stronger Starfall.",
                                     "Land a 3-star cast to gain 14 shield.",
                                     "Casting slows your movement."};
            default:return {"SKIRMISHER","CADENCE","Cut through groups to build tempo.",
                            "At full tempo, your third hit fires a shockwave.",
                            "Single targets give no tempo."};
        }
    }
    static constexpr Diver step(Diver d,int delta) {return Diver((int(d)+diverCount+delta)%diverCount);}
    void crewSize(int count) {
        if(count!=bots)partnerIndex=0;
        bots=count;
    }
    static Rectangle partnerArea(const GalleryLayout& g) {return {g.x+1042,g.y+666,484,65};}
    Diver partner(Diver current)const {return diverPartner(current,partnerIndex);}
    const char* allyTip(Diver current)const {
        if(bots!=1)return "AI allies can fight and revive you.";
        switch(partner(current)) {
            case Diver::Rook:return "Rook can hold the front line and revive you.";
            case Diver::Sable:return "Sable can snipe targets and revive you.";
            case Diver::Mote:return "Mote can freeze foes and revive you.";
            default:return "Vesper can clear crowds and revive you.";
        }
    }
    bool withAlly(Diver current,Diver role)const {
        // Show the initial formation. A human joining later can take an AI
        // seat, and the host then fills missing roles around the new party.
        if(mode==Item::Join || !bots || role==current)return false;
        if(bots==1)return partner(current)==role;
        return bots==MaxPlayers-1 || role==diverPartner(current,false) || role==diverPartner(current,true);
    }
    bool update(const Canvas& c,const Controls& k,const std::string& seed,Diver& d) {
        const GalleryLayout g(c);
        auto tapped=[&](Rectangle rect){return k.click && CheckCollisionPointRec(c.mouse(),rect);};
        for(int i=0;i<diverCount;++i)if(tapped(g.diver(i)))return pick(d,Diver(i));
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
            partnerIndex=(partnerIndex+1)%(diverCount-1);
            return true;
        }
        for(int i=0;i<difficultyCount;++i) {
            if(IsKeyPressed(KEY_ONE+i)||IsKeyPressed(KEY_KP_1+i)||tapped(g.level(i))) {
                difficulty=Difficulty(i);
                return true;
            }
        }
        if(k.y){difficulty=Difficulty((int(difficulty)+1)%difficultyCount);return true;}
        if(!seed.empty())return false;
        dir=IsKeyPressed(KEY_RIGHT_BRACKET)-IsKeyPressed(KEY_LEFT_BRACKET);
        if(pad && IsGamepadButtonPressed(0,GAMEPAD_BUTTON_LEFT_THUMB))dir=1;
        if(tapped(g.district()))dir=c.mouse().x<g.district().x+49?-1:1;
        if(dir) {
            constexpr int choices=int(themeCount)+1; // The first choice is "Any district".
            opener=(opener+1+dir+choices)%choices-1;
            return true;
        }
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
            c.icon(Mark::Host,x+19,y+465,37,amber);
            c.tag("HOST SETTINGS",x+57,y+465,23,amber,1.4f);
            c.paragraph("Your host sets the district, difficulty and AI crew.",x,y+517,442,29,ivory);
            return;
        }
        auto segment=[&](Rectangle r,bool active,const std::string& text){
            const bool hot=!editing && !pad && CheckCollisionPointRec(c.mouse(),r);
            c.box(r.x,r.y,r.width,r.height,tint(active?amber:silver,active?.15f:hot?.14f:.065f));
            if(active)c.box(r.x,r.y+r.height-4,r.width,4,amber);
            c.text(text,r.x+r.width*.5f,r.y+r.height*.5f,25,active?amber:hot?ivory:silver,.15f,.5f,false,r.width-10);
        };
        c.tag("DIFFICULTY",x,y+422,22,silver,1.2f);
        c.key(pad?"Y":"1-7",x+183,y+422,amber);
        c.tag(format("%u%% RENOWN",renownPercent(1,difficulty)),x+484,y+422,21,silver,.6f,1);
        for(int i=0;i<difficultyCount;++i)segment(g.level(i),i==int(difficulty),difficultyName(Difficulty(i)));
        const int guardians=waveMultiplier(difficulty);
        const auto preview=openingRange(1,difficulty,1+bots,bots);
        c.text("Wave 1   "+preview+format(" foes   /   %d%% damage",attackPercent(1,difficulty)),
               x,y+568,24,silver,0,0,false,guardians>1?337.f:484.f);
        if(guardians>1)c.tag(format("%d BOSSES",guardians),x+484,y+568,23,life,1,1,136);
        c.tag("AI CREW",x,y+627,22,silver,1.2f);
        c.key(pad?"VIEW":"G",x+143,y+627,amber);
        for(int i=0;i<MaxPlayers;++i)segment(g.crew(i),i==bots,std::to_string(i));
        if(bots==1) {
            const auto r=partnerArea(g);
            const bool hover=!editing && !pad && CheckCollisionPointRec(c.mouse(),r);
            c.box(r.x,r.y,r.width,r.height,tint(aqua,hover?.15f:.055f));
            c.text(allyTip(current),r.x+12,r.y+19,23,ivory,0,0,false,349);
            c.text("Best times off with AI.",r.x+12,r.y+47,21,silver);
            c.key(pad?"RT":"F",r.x+384,r.y+33,aqua);
            c.text("Swap",r.x+407,r.y+33,25,hover?ivory:aqua);
        } else if(bots>1) {
            aiVisor(c,x+15,y+697,aqua);
            c.text(allyTip(current),x+45,y+682,25,ivory);
            c.text("Best times off with AI.",x+45,y+713,23,silver);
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
        c.text("SELECT DIVER",x,y+153,48,ivory,.4f);
        for(int side:{-1,1}) {
            const auto r=g.cycle(side);
            bool hot=!pad && !editing && CheckCollisionPointRec(c.mouse(),r);
            c.key(side<0?(pad?"LB":"W/A"):(pad?"RB":"S/D"),r.x+r.width*.5f,y+153,hot?amber:ivory);
        }
        for(int i=0;i<diverCount;++i) {
            const Diver d=Diver(i);
            bool active=d==current;
            auto a=g.diver(i);
            const bool hover=!pad && !editing && CheckCollisionPointRec(c.mouse(),a);
            const auto accent=kit(d).accent;
            c.box(x,a.y,a.width,a.height,tint(ink,.67f));
            c.fadeH(x+a.height,a.y,a.width-a.height,a.height,tint(accent,active?.45f:hover?.28f:.11f),
                    tint(accent,active?.12f:0.f));
            portraits.stamp(c,d,a);
            c.fadeH(x+a.height*.67f,a.y,a.height*.33f,a.height,tint(ink,0),tint(ink,.51f));
            const float tx=x+a.height+17,cy=a.y+a.height*.5f;
            c.text(capitals(diverName(d)),tx,cy-13,36,active||hover?ivory:silver,.65f);
            c.tag(brief(d).role,tx,cy+19,21,active||hover?accent:silver,1.6f);
            if(withAlly(current,d)) {
                c.shard(x+a.width-52,cy+4,45,29,7,tint(aqua,.21f));
                c.tag("AI",x+a.width-32,cy+19,20,aqua,.8f,.5f);
            }
            c.box(x,a.y,active?5.f:2.f,a.height,tint(accent,active?1.f:.57f));
            if(active) {
                c.box(x,a.y+a.height-3,a.width,3,accent);
                c.icon(Mark::Check,x+a.width-24,cy-13,23,accent);
            }
        }
        const auto& stats=profileFor(f);
        const auto tone=kit(current).accent;
        drawInsignia(c,current,stats.rank(current),x+21,y+629,42);
        c.tag("RANK "+std::to_string(stats.rank(current)),x+57,y+625,20,tone,1,0,107);
        c.text(std::to_string(stats.earned(current))+" / "+std::to_string(stats.nextGoal(current))+" Renown",
               x+333,y+625,22,silver,.1f,1,false,183);
        c.box(x+57,y+645,276,4,tint(silver,.21f));
        c.box(x+57,y+645,276*rankProgress(stats,current),4,tone);
    }
    static void loadout(const Canvas& c,const GalleryLayout& g,const UiFrame& f,Diver d,
                        const LoadoutPanel& panel,bool pad,bool editing) {
        const auto r=g.kit();
        const float x=r.x,y=g.y,w=r.width;
        const auto accent=kit(d).accent;
        const auto notes=brief(d);
        c.tag(notes.mechanic,x,y+73,22,accent,2.6f);
        c.icon(Mark::Heart,x+w-112,y+73,25,life);
        c.tag(format("%.0f HP",diverHp(d)),x+w,y+73,23,ivory,.6f,1);
        c.text(capitals(diverName(d)),x,y+141,88,ivory,1);
        c.text(notes.strength,x,y+203,27,ivory,0,0,false,w);
        c.text(notes.effect,x,y+234,27,ivory,0,0,false,w);
        c.text(notes.tradeoff,x,y+271,24,silver,.1f,0,false,w);
        const bool hover=!pad && !editing && CheckCollisionPointRec(c.mouse(),r);
        const bool alt=panel.alternate(f,d);
        const auto data=kitFor(d,alt);
        c.fadeH(x,r.y,w,r.height,tint(accent,hover?.24f:.14f),tint(accent,hover?.12f:.045f));
        c.box(x,r.y,3,r.height,accent);
        kitMark(c,d,alt,0,x+44,r.y+45,47,accent);
        c.text(data.name,x+86,r.y+31,31,ivory,.3f);
        c.text(data.primary,x+86,r.y+63,23,silver,.1f,0,false,212);
        c.key(pad?"RS":"T",x+w-150,r.y+46,amber);
        c.text("Loadout",x+w-119,r.y+46,26,hover?ivory:amber);
        c.line(x+w-29,r.y+39,x+w-22,r.y+46,2,amber);
        c.line(x+w-22,r.y+46,x+w-29,r.y+53,2,amber);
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
        runSettings(c,g,d,pad,editing,seed);
    }
};
