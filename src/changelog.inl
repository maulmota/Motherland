// The title menu is offline. Prepend an entry for each playable version.
// Keep every description to two lines at the minimum supported window size.
struct ReleaseNote { Mark icon; const char *topic,*text; };
struct GameUpdate {
    const char *version,*title;
    ReleaseNote notes[4];
};
constexpr GameUpdate updates[]{
    {"0.6.5","Critical Mass",{
        {Mark::Orrery,"Mote","A machine in a wizard hat. Freeze and shatter, pull a crowd together or split a bolt between targets."},
        {Mark::Cache,"24 stackable items","Hold I to inspect gear and steer new drops. Every boss gives everyone loot. Patrols can drop items too."},
        {Mark::Again,"Race the clock","Hunt across bigger maps or hold B after a kill to call the boss. New enemies grow stronger over time."},
        {Mark::Frost,"Rime Array and Floodline","Fight new bosses in snow and rain. INSANE II and III bring four or five bosses and 4x or 5x packs."}
    }},
    {"0.6.4","Breaking Point",{
        {Mark::Strike,"INSANE","Fight three bosses at once. The fifth difficulty sends three times as many enemies as Cataclysm."},
        {Mark::Teeth,"Stack your build","Keep every imprint. Repeat picks add smaller upgrades across 30 cards, 88 ranks and 15 pairs."},
        {Mark::Aftershock,"Six new imprints","Prime Rivet with Slipguard. Split Shrapnel with Isolation. Rearm Backlash with Capacitor."},
        {Mark::Edit,"Private run history","Press F8 on the title or pause screen to save your fights and card picks. Reports stay on this device."}
    }},
    {"0.6.3","Last Stand",{
        {Mark::Again,"Survival","Hold the ring for 30 seconds. Packs arrive faster as the timer runs down. Leave the ring and the clock stops."},
        {Mark::Aim,"Bounty and Sweep","Hunt the gold captain to scatter its escorts, or clear every last guard on a Sweep. Check the map before committing."},
        {Mark::Power,"Harder openings","Higher difficulties bring larger packs and harder hits from the first sector. Both climb as you push deeper."},
        {Mark::Heart,"Fewer medpacks","Elites can die without dropping a heal. A green pack restores up to 15 HP. Save a cache for a close call."}
    }},
    {"0.6.2","Internet Invites",{
        {Mark::Host,"Host a run","Choose Host Co-op and start an internet game. Your computer runs the fight and decides what lands."},
        {Mark::Paste,"Invite a friend","Copy the invite and send it privately. Your friend can paste the whole line from Join Co-op."},
        {Mark::Join,"Connect from home","The game looks for a direct connection and can use a relay when needed. No VPN or router setup required."},
        {Mark::Again,"Reconnect","The game tries to recover your seat after a dropped connection. You can also paste the same invite again."}
    }},
    {"0.6.1","Overdrive",{
        {Mark::Host,"Smaller co-op updates","A new wave can reuse enemy positions already sent to guests. The first rush takes less space on the network."},
        {Mark::Aim,"Follow the hit","If a target moves or dies, the host keeps the original position of its arrival effect."},
        {Mark::Join,"Choose your partner","Swap Ally sits beside the AI crew count in the gallery. Check your partner before launching."},
        {Mark::Dash,"Clearer prompts","Mint circles mark Outbreak spores. The drone prompt sits lower so you can keep sight of the fight."}
    }},
    {"0.6.0","Overdrive",{
        {Mark::Host,"Build a crew","Bring up to three AI allies and mark a target for them. Friends can take an open seat or replace a companion."},
        {Mark::Hammer,"Weapon mods","Choose a free modification with your first imprint. Spend scrap on a new deal before the boss."},
        {Mark::Arc,"Street jobs","Stop a convoy, dodge a sandstorm or hunt a marked enemy. A successful job gives the crew scrap and a Reactor level."},
        {Mark::Power,"Assault Motherland","Finish a Blackout and take the fight into the buried city. A ruler waits at the end of the siege."}
    }},
    {"0.5.0","Livewire",{
        {Mark::Cache,"Blacksite raids","Take the green road to steal hardware for the crew, or stay on the gold road to reach the next sector sooner."},
        {Mark::Arc,"Crew drives","Carry two stolen drives. A third pushes out the oldest. Your last haul follows you into the next district."},
        {Mark::Dash,"Counterattacks","Each diver can turn a warning into an opening. Try a shield break with Vesper or brace against a slam with Rook."},
        {Mark::Power,"Blackout","Raid the last site in every fourth district. Cut both relays and finish the boss to claim the bonus."}
    }},
    {"0.4.1","Overrun",{
        {Mark::Join,"Missed effects","Guests recover more of the hits that would otherwise disappear during a short burst of packet loss."},
        {Mark::Again,"A longer window","The host keeps unconfirmed effects for up to 450 milliseconds so they can reach a guest on the next update."},
        {Mark::Dash,"Keep moving","Movement updates continue while the game recovers those missing combat effects."},
        {Mark::Check,"Check your version","The game window and title screen show the build number. Match versions with your friends before joining."}
    }},
    {"0.4.0","Overrun",{
        {Mark::Seed,"Four difficulties","Pick a mode, then a diver and a difficulty. Story gives you room to experiment. Cataclysm fills the street."},
        {Mark::Aim,"Cut the call","Look for a gold radio above a bandit. Kill the operator before the call finishes to stop reinforcements."},
        {Mark::Corrupt,"Elite attacks","An elite can slow you, drain energy or make the next hit hurt more. Watch its warning before you commit."},
        {Mark::Strike,"New hunts","Fight the Harvester, the Glass Widow and the Obelisk. Pair imprints to unlock an extra effect in combat."}
    }},
    {"0.3.0","Expeditions",{
        {Mark::Again,"Push deeper","After a boss falls, take your build into a fresh district. Later enemies hit harder and pay more Renown."},
        {Mark::Seed,"Four districts","Travel from the Salt Divide to Brineworks, Glass Reach and Iron Wake. A seed lets you revisit a layout."},
        {Mark::Aftershock,"Redline","Choose a penalty on an imprint card to earn more Renown from the remaining sector clears."},
        {Mark::Carbine,"Second kits","Earn Renown for your diver to unlock a new weapon kit, then mix mobility skills and ultimates."}
    }},
    {"0.2.0","Rook and Sable",{
        {Mark::Hammer,"Rook","Bring the piston hammer into a pack and spend pressure on a heavy slam."},
        {Mark::Carbine,"Sable","Keep your distance with a rail carbine. Line up a shot through several enemies."},
        {Mark::Join,"Mixed crews","Hammer, carbine and cutter can fight side by side in the same party."},
        {Mark::Strike,"Weapon movement","Each diver brings a different stance, attack rhythm and follow-through."}
    }},
    {"0.1.0","The Salt Divide",{
        {Mark::Strike,"First playable run","Take Vesper through five sectors of desert ruins and face the Choir of Rust."},
        {Mark::Arc,"Switch circuits","Jump lightning between enemies, leave a pack burning or steal health through Corruption."},
        {Mark::Seed,"Seeded streets","Return to a familiar route with a seed or start fresh to find a different path through the district."},
        {Mark::Host,"Four divers","Host a party from a desktop or connect to a dedicated server with space for four players."}
    }}
};
#ifdef ML_APP_VERSION
static_assert(std::string_view(updates[0].version)==ML_APP_VERSION,"Add the new version to the main menu changelog.");
#endif

struct Changelog {
    static constexpr int count=int(std::size(updates)),visible=11;
    bool open{};
    int index{},first{};
    double blockClickUntil{};
    static float x(const Canvas& c){return (c.w-1416)*.5f;}
    static float y(const Canvas& c){return c.mid-393;}
    static Rectangle row(const Canvas& c,int line){return {x(c)+21,y(c)+119+560.f*line/visible,392,47};}
    static Rectangle back(const Canvas& c){return {x(c)+21,y(c)+705,226,59};}
    void select(int n){
        index=std::clamp(n,0,count-1);
        first=std::clamp(first,std::max(0,index-visible+1),index);
    }
    void show(){open=true;first=index=0;}
    void update(const Canvas& c,const Controls& k){
        const auto mouse=c.mouse();
        if(k.cancel || k.pause || IsKeyPressed(KEY_N) || (k.click && CheckCollisionPointRec(mouse,back(c)))){
            open=false;
            if(k.click)blockClickUntil=GetTime()+.23;
            return;
        }
        if(k.click){
            for(int line=0;line<visible && line+first<count;++line)
                if(CheckCollisionPointRec(mouse,row(c,line))){select(first+line);break;}
            return;
        }
        const float wheel=GetMouseWheelMove();
        if(IsKeyPressed(KEY_HOME))select(0);
        else if(IsKeyPressed(KEY_END))select(count-1);
        else if(k.lb || keyHeld(KEY_PAGE_UP))select(index-visible);
        else if(k.rb || keyHeld(KEY_PAGE_DOWN))select(index+visible);
        else if(k.dy || k.dx)select(index+(k.dy?k.dy:k.dx));
        else if(wheel!=0.f)select(index+(wheel>0?-1:1));
        else if(k.tab)select((index+1)%count);
    }

    void draw(const Canvas& c,bool pad) const {
        const float left=x(c),top=y(c),right=left+1416,info=left+478;
        const auto& page=updates[index];
        const auto mouse=c.mouse();
        // Preserve a sliver of the title illustration through the header.
        c.box(0,0,c.w,c.h,tint(ink,.48f));
        c.box(left,top,434,786,tint(ink,.96f));
        c.fadeH(left+434,top,982,173,tint(ink,.97f),tint(ink,.39f));
        c.box(left+434,top+173,982,613,tint(ink,.91f));
        c.box(left+434,top,1,786,tint(silver,.22f));
        c.box(left,top,434,4,amber);
        c.box(left+434,top,982,1,tint(silver,.29f));
        c.icon(Mark::Seal,left+47,top+57,41,amber);
        c.text("CHANGELOG",left+85,top+58,41,ivory,1);
        c.tag(format("%02d / %02d",index+1,count),left+408,top+58,19,dim,.4f,1,92);
        c.box(left+23,top+99,388,1,tint(dim,.33f));
        for(int i=0;i<visible && i+first<count;++i) {
            const auto& item=updates[i+first];
            const auto r=row(c,i);
            const float cy=r.y+r.height*.5f;
            const bool active=i+first==index;
            if(active)c.shard(r.x,r.y,r.width,r.height,17,amber);
            else if(!pad && CheckCollisionPointRec(mouse,r))c.box(r.x,r.y,r.width,r.height,tint(silver,.13f));
            c.tag(item.version,r.x+17,cy,24,active?ink:!i&&!first?amber:silver,.6f);
            c.text(item.title,r.x+125,cy,25,active?ink:ivory,0,0,false,r.width-152);
        }
        if constexpr(count>visible){
            const float ht=556.f*visible/count;
            c.box(left+419,top+119,3,556,tint(dim,.35f));
            c.box(left+419,top+119+556.f*first/count,3,ht,amber);
        }
        c.box(left+23,top+691,388,1,tint(dim,.33f));
        const auto close=back(c);
        const bool hot=!pad && CheckCollisionPointRec(mouse,close);
        if(hot)c.shard(close.x,close.y,close.width,close.height,17,tint(amber,.13f));
        c.key(pad?"B":"ESC",close.x+40,close.y+30,hot?amber:ivory);
        c.tag("BACK",close.x+87,close.y+30,24,hot?amber:ivory,1.5f);
        c.tag("VERSION "+std::string(page.version),info,top+46,25,amber,2);
        if(index==0){
            c.diamond(info+235,top+45,9,aqua);
            c.tag("INSTALLED",info+254,top+46,21,aqua,1.4f);
        }
        c.text(capitals(page.title),info-2,top+112,70,ivory,.6f,0,false,841);
        c.box(info,top+173,right-info-46,1,tint(silver,.32f));
        for(int i=0;i<4;++i){
            const auto& note=page.notes[i];
            const float yy=top+214+130*i;
            const float textLeft=info+74;
            c.icon(note.icon,info+25,yy+13,43,amber);
            c.text(note.topic,textLeft,yy,32,ivory,.3f);
            c.paragraph(note.text,textLeft,yy+40,right-textLeft-43,25,silver);
            if(i<3)c.box(textLeft,yy+94,right-textLeft-47,1,tint(dim,.18f));
        }
        c.box(info,top+691,right-info-46,1,tint(dim,.33f));
        c.tag(pad?"D-PAD   CHANGE VERSION":"ARROWS OR WHEEL   CHANGE VERSION",info,top+735,21,dim,.9f);
        c.tag(pad?"LB / RB   PAGE":"HOME   LATEST",right-46,top+735,21,silver,1,1);
    }
};
