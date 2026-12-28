// A read-only record for the equipped primary. Row order is the bit order
// persisted by ExpeditionRecords, including when a kit borrows other skills.
struct PairCollection {
    static constexpr int count=int(std::size(imprintPairs)),rows=(count+1)/2;
    static_assert(count==15);
    bool open{};
    int focus{};
    static unsigned cleared(const UiFrame& f,Diver d,bool alternate) {
        return f.records ? f.records->pairs(d,alternate)&((1u<<count)-1u) : 0u;
    }
    static Rectangle shortcut(const Canvas& c) {
        const GalleryLayout g(c);
        return {g.x+74,g.y+676,333,58};
    }
    static Rectangle back(const Canvas& c) {
        const GalleryLayout g(c);
        return {g.x+74,g.y+767,191,69};
    }
    static Rectangle card(const Canvas& c,int i) {
        const GalleryLayout g(c);
        return {g.x+74+(i/rows)*432,g.y+178+(i%rows)*70,417,64};
    }
    bool update(const Canvas& c,const Controls& k,bool toggle) {
        auto tap=[&](Rectangle area){return k.click && CheckCollisionPointRec(c.mouse(),area);};
        if(!open) {
            if(!toggle && !tap(shortcut(c)))return false;
            open=true;
            focus=0;
            return true;
        }
        if(k.cancel || toggle || tap(back(c))) {
            open=false;
            return true;
        }
        // A held stick should settle in its column, never bounce between them.
        if(const int side=k.dx?k.dx:keyHeld(KEY_D)-keyHeld(KEY_A))
            focus=std::min(count-1,focus%rows+(side>0?rows:0));
        else if(const int step=k.dy?k.dy:keyHeld(KEY_S)-keyHeld(KEY_W)) {
            const int start=focus/rows*rows, size=std::min(rows,count-start);
            focus=start+(focus-start+size+step)%size;
        }
        else if(k.tab) {
            const bool reverse=IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            focus=(focus+count+(reverse?-1:1))%count;
        } else if(k.moved || k.click) {
            for(int i=0;i<count;++i)if(CheckCollisionPointRec(c.mouse(),card(c,i)))focus=i;
        }
        // The underlying seed field, loadout and launch buttons stay inert,
        // including on the frame the player opens or dismisses this panel.
        return true;
    }
    static void hint(const Canvas& c,const UiFrame& f,Diver d,bool alternate,bool pad,bool editing) {
        const auto r=shortcut(c);
        const bool hover=!editing && !pad && CheckCollisionPointRec(c.mouse(),r);
        const auto total=std::popcount(cleared(f,d,alternate));
        const float cy=r.y+r.height*.5f;
        c.shard(r.x,r.y,r.width,r.height,13,tint(hover?amber:silver,hover?.22f:.11f));
        c.key(pad?"X":"C",r.x+25,cy,amber);
        c.tag("COLLECTION",r.x+51,cy,22,hover?ivory:amber,1.1f);
        c.tag(format("%d/%d",total,count),r.x+r.width-24,cy,21,total?imprint::mint:silver,.3f,1);
    }
    void draw(const Canvas& c,const UiFrame& f,Diver d,bool alternate,bool pad,
              const Backdrop& bg,const ImprintAtlas& atlas)const {
        const GalleryLayout g(c);
        const float x=g.x+74,y=g.y,right=g.x+1526;
        const unsigned mask=cleared(f,d,alternate);
        const auto accent=kit(d).accent;
        bg.draw(c,false,true);
        c.box(0,0,c.w,c.h,tint(ink,.83f));
        c.text("Imprint pairs",x,y+84,57,ivory);
        c.text("Clear a Blackout with both imprints to record a pair.",x,y+136,26,silver);
        kitMark(c,d,alternate,0,right-484,y+94,55,accent);
        c.tag(capitals(diverName(d)),right-439,y+75,21,accent,1.6f);
        c.text(kitFor(d,alternate).primary,right-439,y+112,30,ivory);
        c.text(format("%d / %d",std::popcount(mask),count),right,y+81,37,imprint::mint,.3f,1);
        c.tag("CLEARED",right,y+119,20,silver,1,1);

        // Keep the index quiet. Only the inspected pair expands to show
        // both individual effects and the bonus they unlock together.
        for(int i=0;i<count;++i) {
            const auto r=card(c,i);
            const auto& pair=imprintPairs[i];
            const bool won=(mask&(1u<<i))!=0,hot=i==focus;
            const float cy=r.y+r.height*.5f;
            const Color tone=hot?amber:won?imprint::mint:silver;
            c.fadeH(r.x,r.y,r.width,r.height,tint(tone,hot?.20f:.048f),tint(tone,hot?.105f:.017f));
            if(hot)c.box(r.x,r.y,4,r.height,amber);
            imprint::seal(c,&atlas,pair.effect,r.x+41,cy,46);
            imprint::seal(c,&atlas,pair.partner,r.x+87,cy,46);
            c.text(boonName(pair.effect),r.x+130,cy-15,26,hot?amber:ivory,.1f,0,false,235);
            c.text(boonName(pair.partner),r.x+130,cy+16,26,hot?amber:silver,.1f,0,false,235);
            if(won)c.icon(Mark::Check,r.x+r.width-34,cy,25,imprint::mint);
        }

        Player profile{};
        profile.diver=d;profile.alternate=alternate;
        const auto& choice=imprintPairs[focus];
        const float at=x+910;
        const bool won=(mask&(1u<<focus))!=0;
        for(int j=0;j<2;++j) {
            const Boon b=j?choice.partner:choice.effect;
            const float top=y+241+j*162;
            const Color hue=imprint::prints[int(b)].pigment;
            const auto light=c.xy(at+57,top+12);
            DrawCircleGradient(int(light.x),int(light.y),78*c.s,tint(hue,.20f),tint(hue,0));
            imprint::seal(c,&atlas,b,at+57,top+12,106);
            c.text(boonName(b),at+142,top-23,37,hue,0,0,false,395);
            c.text(imprint::installedEffect(b,profile),at+142,top+11,25,ivory,.15f,0,false,392);
            c.tag(format("RANK CAP    %d",boonCap(b)),at+142,top+45,21,silver,.8f);
            c.paragraph(boonDescription(b),at+142,top+75,395,21,silver);
        }
        c.line(at,y+515,right,y+515,1,tint(silver,.24f));
        c.tag("LINK BONUS",at,y+565,23,amber,1.5f);
        if(won)c.tag("CLEARED",right,y+565,21,imprint::mint,1,1);
        c.paragraph(choice.benefit,at,y+624,518,34,ivory);
        c.line(x,y+746,right,y+746,1,tint(silver,.27f));
        const auto close=back(c);
        const bool hover=!pad && CheckCollisionPointRec(c.mouse(),close);
        c.shard(close.x,close.y,close.width,close.height,19,tint(silver,hover?.19f:.08f));
        c.key(pad?"B":"ESC",x+42,y+801,ivory);
        c.text("Back",x+86,y+801,29,ivory);
        c.tag(pad?"D-PAD   INSPECT":"WASD   INSPECT",x+237,y+801,21,silver,1);
        const auto& stats=profileFor(f);
        c.tag("BEST DEPTH  "+std::to_string(stats.bestDepth(d))+"     CLEARS  "+std::to_string(stats.clears(d)),
              right,y+801,21,silver,.7f,1,540);
    }
};
