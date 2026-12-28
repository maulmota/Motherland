// Preview one kit at a time, including locked weapons. Only the explicit
// confirmation commits a primary and its two independent skill choices.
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
    // play.cfg keeps the original five planes of three divers intact. Mote's
    // primary and its two pairs of independent swaps occupy bits 15 to 19.
    static constexpr unsigned presetBit(Diver d,unsigned choice) {
        return 1u<<(d==Diver::Mote ? 15u+choice : unsigned(d)+3u*choice);
    }
    bool alternate(const UiFrame& f,Diver d)const{
        return profileFor(f).unlocked(d) && (equipped&presetBit(d,0));
    }
    static Rectangle row(const Canvas& c,int i){
        const auto g=GalleryLayout(c);
        return {g.x+766+387*i,g.y+163,373,98};
    }
    static Rectangle back(const Canvas& c) {
        const auto g=GalleryLayout(c);
        return {g.x+74,g.y+767,207,69};
    }
    static Rectangle shortcut(const Canvas& c){return GalleryLayout(c).kit();}
    std::array<std::uint8_t,2> draft{};
    std::uint8_t saved(const UiFrame& f,Diver d,bool alt)const {
        const unsigned first=alt?3u:1u;
        const unsigned dash=equipped&presetBit(d,first)?1u:0u;
        const unsigned ult=equipped&presetBit(d,first+1)?2u:0u;
        return std::uint8_t((dash|ult)&profileFor(f).swapMask(d));
    }
    std::uint8_t tuning(const UiFrame& f,Diver d)const{return saved(f,d,alternate(f,d));}
    static Rectangle applyArea(const Canvas& c) {
        const auto g=GalleryLayout(c);
        return {g.x+1084,g.y+767,442,69};
    }
    static Rectangle swapArea(const Canvas& c,int j) {
        const auto g=GalleryLayout(c);
        return {g.x+1309,g.y+516+108*j,217,71};
    }
    static const char* powerName(Diver d) {
        if(d==Diver::Mote)return "Starfall";
        return d==Diver::Vesper?"Elemental power":d==Diver::Rook?"Rupture":"Lance";
    }
    struct Moves {const char *weapon,*power,*mobility,*ultimate;};
    static Moves moves(Diver d,bool primary,bool dash,bool ult) {
        switch(d) {
            case Diver::Rook:
                return {primary?"Ignite enemies with each hit.":"Sweep, then slam to build pressure.",
                        "Spend pressure to widen the blast.",
                        dash?"Leave fire along your path.":"Crash through a crowd.",
                        ult?"Ignite the area around you.":"Fracture the ground in a line."};
            case Diver::Sable:
                return {primary?"Fire three shots in a close spread.":"Pierce targets with every third shot.",
                        "Spend charge on a piercing beam.",
                        dash?"Leave an Arc trap behind.":"Slide out of danger.",
                        ult?"Fire rails in every direction.":"Fire three parallel beams."};
            case Diver::Mote:
                return {primary?"Fan three bolts over 7.25 m.":"Fire a single bolt up to 9.25 m.",
                        "3 stars + 3 hits trigger linked blasts.",
                        dash?"Blink and blast foes on arrival.":"Teleport out of danger.",
                        ult?"Pulse five times. Link on the fifth.":"Steer five pulses. Link on the fifth."};
            default:
                return {primary?"Steal life with your cuts.":"Chain three elements for a burst.",
                        "Release your current element.",
                        dash?"Slash through enemies.":"Dodge through incoming hits.",
                        ult?"Pull enemies into a vortex.":"Call down a lightning storm."};
        }
    }
    static std::pair<const char*,const char*> technique(Diver d) {
        if(d==Diver::Rook)return {"BRACE","Use charged Rupture inside a Brute's warning circle to cancel its slam."};
        if(d==Diver::Sable)return {"SIDESTEP","After two hits, strafe 1.5 m. Take one shot at a new target and keep your mark."};
        if(d==Diver::Mote)return {"SPELL SCHOOLS","Gravity pulls foes together. Frost freezes them. Prism splits bolts between nearby foes."};
        return {"UNHOOK","Hit a Warden's shield. Switch elements on the second cut to stop its bash."};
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
        if(k.dx || k.dy || k.tab || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_S) ||
           IsKeyPressed(KEY_A) || IsKeyPressed(KEY_D))focus^=1;
        const auto& profile=profileFor(f);
        // A pointer crossing a different tab on the way to Swap is inert.
        for(int i=0;i<2;++i)if(k.click && CheckCollisionPointRec(c.mouse(),row(c,i))){
            focus=i;
            return true;
        }
        const bool selected=k.ok || (k.click && CheckCollisionPointRec(c.mouse(),applyArea(c)));
        for(int j=0;j<2;++j) {
            const bool change=j==0?(IsKeyPressed(KEY_Q)||k.x):(IsKeyPressed(KEY_E)||k.y);
            if(change || (k.click&&CheckCollisionPointRec(c.mouse(),swapArea(c,j)))) {
                if(profile.swapMask(d)&(1<<j))draft[focus]^=std::uint8_t(1u<<j);
                return true;
            }
        }
        if(selected && (!focus||profile.unlocked(d))){
            const unsigned bit=presetBit(d,0);
            const unsigned first=focus?3u:1u;
            const unsigned dash=presetBit(d,first),ult=presetBit(d,first+1);
            equipped&=~(bit|dash|ult);
            if(focus)equipped|=bit;
            if(draft[focus]&1)equipped|=dash;
            if(draft[focus]&2)equipped|=ult;
            open=false;
        }
        return true;
    }
    void draw(const Canvas& c,const UiFrame& f,Diver d,bool pad,const Backdrop& bg)const {
        const GalleryLayout g(c);
        const auto& stats=profileFor(f);
        const auto accent=kit(d).accent;
        const bool alt=focus!=0,locked=alt && !stats.unlocked(d);
        const bool dash=alt!=bool(draft[focus]&1),ult=alt!=bool(draft[focus]&2);
        const bool unchanged=alt==alternate(f,d) && draft[focus]==tuning(f,d);
        const float x=g.x+74,y=g.y,left=row(c,0).x,right=g.x+1526;
        const auto hover=[&](Rectangle r){return !pad && CheckCollisionPointRec(c.mouse(),r);};
        bg.draw(c,false,true);
        c.box(0,0,c.w,c.h,tint(ink,.55f));
        c.fadeH(g.x+384,0,408,c.h,tint(ink,0),tint(ink,.96f));
        c.box(g.x+792,0,c.w-g.x-792,c.h,tint(ink,.96f));
        c.fadeV(0,y+537,c.w,c.h-y-537,tint(ink,0),tint(ink,.95f));
        if(c.a.clarity.id)EndShaderMode();
        // A single, larger live model always shows the previewed primary.
        drawDiverPreview(d,{(g.x+(d==Diver::Sable?60:16))*c.s,(y+149)*c.s,728*c.s,
                             (d==Diver::Rook?524:503)*c.s},float(GetTime()),c.a.root,alt);
        if(c.a.clarity.id)BeginShaderMode(c.a.clarity);
        drawInsignia(c,d,stats.rank(d),x+35,y+103,67);
        c.text(capitals(diverName(d)),x+89,y+89,58,ivory,1);
        c.tag("RANK "+std::to_string(stats.rank(d))+"   /   "+capitals(stats.title(d)),
              x+91,y+137,21,accent,1,0,485);
        const auto tip=technique(d);
        c.tag(tip.first,x,y+655,21,accent,1.7f);
        c.paragraph(tip.second,x,y+690,597,25,silver);

        c.text("Loadout",left,y+103,57,ivory);
        c.tag(pad?"D-PAD   SELECT KIT":"ARROWS   SELECT KIT",right,y+104,21,silver,.8f,1);
        for(int i=0;i<2;++i) {
            const auto a=row(c,i);
            const bool hot=i==focus,wearing=bool(i)==alternate(f,d),restricted=i && !stats.unlocked(d);
            const bool edited=draft[i]!=saved(f,d,i!=0);
            const auto tone=hot?accent:hover(a)?ivory:silver;
            const float cy=a.y+a.height*.5f;
            c.box(a.x,a.y,a.width,a.height,tint(tone,hot?.16f:hover(a)?.13f:.055f));
            if(hot)c.box(a.x,a.y+a.height-4,a.width,4,accent);
            kitMark(c,d,i!=0,0,a.x+47,cy,53,tone);
            c.text(kitFor(d,i!=0).name,a.x+92,cy-(wearing||restricted||edited?13:0),36,hot?ivory:tone,.2f);
            if(wearing || restricted || edited) {
                c.tag(restricted?"LOCKED":edited?"PREVIEW":"EQUIPPED",a.x+93,cy+23,20,restricted||edited?amber:tone,1);
                if(wearing && !edited)c.icon(Mark::Check,a.x+a.width-32,cy,24,accent);
            }
        }
        const auto notes=moves(d,alt,dash,ult);
        struct Ability {const char *binding,*name,*tip;int mark;bool variant;};
        const Ability slots[]{
            {pad?"RT":"LMB",kitFor(d,alt).primary,notes.weapon,0,alt},
            {pad?"LT":"RMB",powerName(d),notes.power,-1,false},
            {pad?"A":"SPACE",kitFor(d,dash).mobility,notes.mobility,1,dash},
            {pad?"DOWN":"R",kitFor(d,ult).ultimate,notes.ultimate,2,ult}
        };
        for(int i=0;i<4;++i) {
            const auto& slot=slots[i];
            const float cy=y+335.5f+i*108;
            if(i)c.line(left,cy-54,right,cy-54,1,tint(silver,.18f));
            const bool changed=i>=2 && slot.variant!=alt;
            const auto tone=changed?amber:accent;
            if(slot.mark<0)c.icon(kit(d).cast,left+29,cy,42,tone);
            else kitMark(c,d,slot.variant,slot.mark,left+29,cy,47,tone);
            const float name=left+81;
            c.text(slot.name,name,cy-17,32,changed?amber:ivory);
            c.key(slot.binding,name+c.measure(slot.name,32)+44,cy-17,silver);
            c.text(slot.tip,name,cy+21,25,silver,0,0,false,444);
            if(i<2 || !(stats.swapMask(d)&(1<<(i-2))))continue;
            const auto cell=swapArea(c,i-2);
            const auto swap=hover(cell)?ivory:changed?amber:silver;
            c.box(cell.x,cell.y,cell.width,cell.height,tint(swap,hover(cell)?.17f:.075f));
            c.key(pad?(i==2?"X":"Y"):(i==2?"Q":"E"),cell.x+33,cy,swap);
            c.tag("SWAP TO",cell.x+64,cy-14,18,swap,.75f);
            const auto other=kitFor(d,!slot.variant);
            c.text(i==2?other.mobility:other.ultimate,cell.x+64,cy+15,24,ivory,0,0,false,cell.width-77);
        }
        c.line(x,y+746,right,y+746,1,tint(silver,.24f));
        const auto exit=back(c),apply=applyArea(c);
        c.shard(exit.x,exit.y,exit.width,exit.height,19,tint(silver,hover(exit)?.18f:.08f));
        c.key(pad?"B":"ESC",exit.x+45,exit.y+35);
        c.text("Back",exit.x+90,exit.y+35,29,ivory);
        const auto next=!stats.unlocked(d)?"Second kit at 100 Renown":
                        !stats.swapMask(d)?"Mobility swaps at 250 Renown":
                        stats.swapMask(d)==1?"Ultimate swaps at 500 Renown":"";
        if(*next && !locked)c.text(next,apply.x-32,apply.y+35,24,silver,0,1,false,492);
        if(locked) {
            c.shard(apply.x,apply.y,apply.width,apply.height,20,tint(silver,.09f));
            c.text(std::to_string(Career::Unlock-stats.earned(d))+" Renown to unlock",
                   apply.x+apply.width*.5f,apply.y+35,28,amber,0,.5f);
        } else {
            c.shard(apply.x,apply.y,apply.width,apply.height,20,hover(apply)?ivory:amber);
            c.key(pad?"A":"ENTER",apply.x+60,apply.y+35);
            const auto label=unchanged?std::string("Done"):alt==alternate(f,d)?"Save changes":
                             std::string("Equip ")+kitFor(d,alt).name;
            c.text(label,apply.x+apply.width*.57f,apply.y+35,33,ink,.2f,.5f,false,apply.width-137);
        }
    }
};
