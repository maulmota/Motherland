// The roster is a shortcut. This panel explains the two complete kits,
// including the locked one, without making newcomers page through a tutorial.
const Career& profileFor(const UiFrame& f) {
    static const Career empty{};
    return f.career?*f.career:empty;
}
float rankProgress(const Career& profile,Diver d) {
    const auto goal=profile.nextGoal(d);
    return goal?std::clamp(static_cast<float>(profile.earned(d))/float(goal),0.f,1.f):1.f;
}
struct LoadoutPanel {
    bool open{};
    int focus{};
    unsigned equipped{};
    bool alternate(const UiFrame& f,Diver d)const{
        return profileFor(f).unlocked(d) && (equipped&(1u<<unsigned(d)));
    }
    static Rectangle row(const Canvas& c,int i){return {c.w*.5f-83,c.mid-265+float(i)*273,771,250};}
    static Rectangle back(const Canvas& c){return {c.w*.5f-688,c.mid+277,185,62};}
    static Rectangle shortcut(const Canvas& c){return GalleryLayout(c).kit();}
    std::array<std::uint8_t,2> draft{};
    std::uint8_t saved(const UiFrame& f,Diver d,bool alt)const {
        const auto bits=equipped>>(unsigned(d)+(alt?6u:0u));
        return std::uint8_t(((bits>>3&1u)|(bits>>5&2u)) & profileFor(f).swapMask(d));
    }
    std::uint8_t tuning(const UiFrame& f,Diver d)const{return saved(f,d,alternate(f,d));}
    static Rectangle applyArea(const Canvas& c,int i){
        const auto card=row(c,i);
        return {card.x+card.width-179,card.y+9,166,58};
    }
    static Rectangle swapArea(const Canvas& c,int j) {
        return {row(c,0).x+396*j,c.mid+273,375,60};
    }
    static std::string description(Diver d,bool primary,bool dash,bool ult) {
        if(primary==dash && dash==ult)return kitFor(d,primary).detail;
        switch(d) {
        case Diver::Rook:return std::string(primary?"Ignite on impact. ":"Build pressure on impact. ")+
             (dash?"Leave fire behind. ":"Ram through a crowd. ")+(ult?"Burn nearby enemies.":"Fracture a line ahead.");
        case Diver::Sable:return std::string(primary?"Fire a tight spread. ":"Pierce on shot three. ")+
             (dash?"Plant a trap. ":"Slide clear. ")+(ult?"Fire in every direction.":"Fire three piercing beams.");
        default:return std::string(primary?"Leech life on contact. ":"Chain three elements. ")+
             (dash?"Cut through enemies. ":"Dash to evade. ")+(ult?"Pull the pack into a vortex.":"Call a lightning storm.");
        }
    }
    bool update(const Canvas& c,const UiFrame& f,Diver d,const Controls& k) {
        bool toggle=IsKeyPressed(KEY_T) || (IsGamepadAvailable(0) && IsGamepadButtonPressed(0,GAMEPAD_BUTTON_RIGHT_THUMB));
        if(!open){
            if(!toggle && !(k.click && CheckCollisionPointRec(c.mouse(),shortcut(c))))return false;
            focus=int(alternate(f,d));
            draft={saved(f,d,false),saved(f,d,true)};
            open=true;
            return true;
        }
        if(k.cancel||toggle||(k.click&&CheckCollisionPointRec(c.mouse(),back(c)))){open=false;return true;}
        if(k.dx || k.dy || k.tab || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_S))focus^=1;
        bool selected=k.ok;
        const auto& profile=profileFor(f);
        const bool editable=profile.swapMask(d)!=0;
        // Once mixing is available, walking the mouse from the top row to
        // the swap buttons must not select the weapon crossed on the way.
        for(int i=0;i<2;++i){
            if((k.click || (!editable && k.moved)) && CheckCollisionPointRec(c.mouse(),row(c,i))){
                if(k.click)selected=!editable || CheckCollisionPointRec(c.mouse(),applyArea(c,i));
                focus=i;
            }
        }
        for(int j=0;j<2;++j) {
            const bool change=j==0?(IsKeyPressed(KEY_Q)||k.x):(IsKeyPressed(KEY_E)||k.y);
            if(change || (k.click&&CheckCollisionPointRec(c.mouse(),swapArea(c,j)))) {
                if(profile.swapMask(d)&(1<<j))draft[focus]^=std::uint8_t(1u<<j);
                return true;
            }
        }
        if(selected && (!focus||profile.unlocked(d))){
            const unsigned bit=1u<<unsigned(d);
            const unsigned shift=focus?6:0;
            const unsigned dash=bit<<(3+shift),ult=bit<<(6+shift);
            equipped&=~(bit|dash|ult);
            if(focus)equipped|=bit;
            if(draft[focus]&1)equipped|=dash;
            if(draft[focus]&2)equipped|=ult;
            open=false;
        }
        return true;
    }
    void draw(const Canvas& c,const UiFrame& f,Diver d,bool pad,const Backdrop& bg)const {
        const auto& stats=profileFor(f);
        const auto info=kit(d);
        float x=c.w*.5f-688,y=c.mid;
        bg.draw(c,true);
        c.box(0,0,c.w,c.h,tint(ink,.58f));
        c.tag("DIVER LOADOUT",x,y-347,23,amber,3);
        drawInsignia(c,d,stats.rank(d),x+37,y-274,74);
        c.text(capitals(diverName(d)),x+89,y-279,83,ivory,1,0,false,414);
        auto title=capitals(stats.title(d));
        c.tag("RANK "+std::to_string(stats.rank(d))+"    /    "+title,x,y-217,22,info.accent,1.3f);
        if(c.a.clarity.id)EndShaderMode();
        drawDiverPreview(d,{(x-47)*c.s,(y-201)*c.s,600*c.s,409*c.s},static_cast<float>(GetTime()),c.a.root,focus==1);
        if(c.a.clarity.id)BeginShaderMode(c.a.clarity);
        const std::string next=stats.rank(d)<5?capitals(stats.nextTitle(d)):"RANK "+std::to_string(stats.rank(d)+1);
        c.tag("NEXT   /   "+next,x,y+207,21,amber,.5f,0,284);
        c.tag(std::to_string(stats.earned(d))+" / "+std::to_string(stats.nextGoal(d))+" RENOWN",x+512,y+207,21,ivory,.3f,1,245);
        c.box(x,y+229,512,6,tint(silver,.26f));
        c.box(x,y+229,512*rankProgress(stats,d),6,amber);
        if(stats.previousGoal(d))c.box(x+512*float(stats.previousGoal(d))/float(stats.nextGoal(d))-1,y+227,2,10,ivory);
        auto r=back(c);
        c.box(x,r.y,r.width,r.height,tint(ink,.9f));
        c.key(pad?"B":"ESC",x+34,r.y+31);
        c.tag("BACK",x+75,r.y+31,23,ivory,1.1f);
        c.tag("BEST DEPTH  "+std::to_string(stats.bestDepth(d)),x+513,r.y+17,20,silver,.25f,1,280);
        c.tag("CLEARS  "+std::to_string(stats.clears(d)),x+513,r.y+45,20,silver,.25f,1,280);
        float left=row(c,0).x;
        c.tag("CHOOSE A KIT",left,y-329,24,ivory,2);
        c.tag(stats.unlocked(d)?"2 / 2 UNLOCKED":"1 / 2 UNLOCKED",left+771,y-329,21,amber,.5f,1);
        for(int i=0;i<2;++i){
            const bool primary=i==1;
            const bool dash=primary!=bool(draft[i]&1),ult=primary!=bool(draft[i]&2);
            const auto data=kitFor(d,primary);
            auto a=row(c,i);
            bool hot=i==focus,locked=i==1 && !stats.unlocked(d),active=i==int(alternate(f,d)) && draft[i]==tuning(f,d);
            Color tone=hot?amber:active?info.accent:dim;
            c.box(a.x,a.y,a.width,a.height,tint(ink,.94f));
            c.fadeV(a.x,a.y,a.width,125,tint(tone,hot?.18f:.075f),tint(tone,0));
            c.box(a.x,a.y,hot?5.f:3.f,a.height,tone);
            c.box(a.x,a.y,a.width,2,tint(tone,.65f));
            float l=a.x+29,t=a.y;
            c.text(capitals(data.name),l,t+40,42,ivory,1.3f);
            const bool applyHover=!pad && CheckCollisionPointRec(c.mouse(),applyArea(c,i));
            if(!locked && !active && (hot||applyHover)){
                c.box(a.x+a.width-158,t+16,130,46,tint(amber,applyHover?1.f:.2f));
                c.tag("EQUIP",a.x+a.width-93,t+39,21,applyHover?ink:amber,.45f,.5f);
            } else c.tag(locked?"LOCKED  /  100 RENOWN":active?"EQUIPPED":"AVAILABLE",
                         a.x+a.width-28,t+39,21,tone,.45f,1);
            c.line(l,t+74,a.x+a.width-28,t+74,1,tint(silver,.28f));
            const char* names[]{data.primary,kitFor(d,dash).mobility,kitFor(d,ult).ultimate};
            const char* keys[]{pad?"RT  PRIMARY":"LMB  PRIMARY",pad?"A  MOBILITY":"SPACE  MOBILITY",pad?"DOWN  ULTIMATE":"R  ULTIMATE"};
            const bool alts[]{primary,dash,ult};
            for(int j=0;j<3;++j){
                float u=l+j*242;
                c.tag(keys[j],u,t+104,19,silver,.38f,0,221);
                kitMark(c,d,alts[j],j,u+14,t+144,33,j==2?amber:info.accent);
                c.text(names[j],u+38,t+144,25,alts[j]!=primary?info.accent:ivory,0,0,false,179);
            }
            c.paragraph(description(d,primary,dash,ult),l,t+193,a.width-54,23,silver);
        }
        for(int j=0;j<2;++j){
            const auto cell=swapArea(c,j);
            const bool enabled=(stats.swapMask(d)&(1<<j))!=0;
            const bool swapped=(draft[focus]&(1<<j))!=0;
            const bool hover=enabled && !pad && CheckCollisionPointRec(c.mouse(),cell);
            const auto tone=swapped?info.accent:enabled?amber:silver;
            c.box(cell.x,cell.y,cell.width,cell.height,tint(ink,.9f));
            c.box(cell.x,cell.y,3,cell.height,tone);
            c.fadeH(cell.x,cell.y,cell.width,cell.height,tint(tone,hover?.21f:swapped?.15f:.05f),tint(tone,0));
            const auto stem=j?"ULTIMATE":"MOBILITY";
            if(enabled) {
                c.key(pad?(j?"Y":"X"):(j?"E":"Q"),cell.x+33,cell.y+30,tone);
                const bool slotAlt=(focus!=0)!=swapped;
                const auto from=kitFor(d,slotAlt),to=kitFor(d,!slotAlt);
                c.tag(capitals(kitFor(d,focus!=0).name)+"  /  "+stem,cell.x+64,cell.y+18,17,tone,.45f,0,247);
                const auto change=std::string(j?from.ultimate:from.mobility)+"  >  "+(j?to.ultimate:to.mobility);
                c.text(change,cell.x+64,cell.y+41,22,ivory,0,0,false,246);
                const float u=cell.x+331,v=cell.y+30;
                for(float sign:{-1.f,1.f}){
                    c.line(u-sign*11,v-sign*5,u+sign*11,v-sign*5,2,tone);
                    c.line(u+sign*5,v-sign*11,u+sign*11,v-sign*5,2,tone);
                }
            } else {
                c.tag(std::string(stem)+" SWAP",cell.x+19,cell.y+30,19,silver,.3f,0,176);
                c.tag(j?"500 RENOWN":"250 RENOWN",cell.x+354,cell.y+30,19,amber,.3f,1,151);
            }
        }
        c.fadeH(left-8,y+343,822,39,tint(ink,.89f),tint(ink,.23f));
        if(focus && !stats.unlocked(d))
            c.text("Clear sectors as "+std::string(diverName(d))+" to unlock "+kitFor(d,true).name+" at 100 Renown.",
                   left+7,y+363,23,amber,.25f,0,false,756);
        else c.tag(pad?"D-PAD   SELECT        A   EQUIP        B   CANCEL":"UP / DOWN   SELECT     ENTER   EQUIP     ESC   CANCEL",
                   left+7,y+363,20,ivory,.5f,0,756);
    }
};
