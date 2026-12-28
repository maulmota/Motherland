// A read-only record for the equipped primary. Row order is the bit order
// persisted by ExpeditionRecords, including when a kit borrows other skills.
struct PairCollection {
    static constexpr int count=int(std::size(imprintPairs)),rows=count/2;
    static_assert(count==12);
    bool open{};
    int focus{};
    static unsigned cleared(const UiFrame& f,Diver d,bool alternate) {
        return f.records ? f.records->pairs(d,alternate)&((1u<<count)-1u) : 0u;
    }
    static Rectangle shortcut(const Canvas& c) {
        const GalleryLayout g(c);
        return {g.x+313,g.y+53,259,50};
    }
    static Rectangle back(const Canvas& c) {
        const GalleryLayout g(c);
        return {g.x+74,g.y+767,191,69};
    }
    static Rectangle card(const Canvas& c,int i) {
        const GalleryLayout g(c);
        return {g.x+74+(i/rows)*738,g.y+166+(i%rows)*95,714,87};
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
            focus=focus%rows+(side>0?rows:0);
        else if(const int step=k.dy?k.dy:keyHeld(KEY_S)-keyHeld(KEY_W))
            focus=focus/rows*rows+(focus+rows+step)%rows;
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
        c.icon(Mark::Seal,x+22,y+81,47,amber);
        c.text("IMPRINT PAIRS",x+63,y+81,52,ivory,.6f);
        c.key(pad?"D-PAD":"WASD",x+430,y+81,amber);
        c.tag("INSPECT",x+481,y+81,21,silver,1.2f);
        c.text("Clear a Blackout with both imprints installed. Each primary has its own record.",x,y+130,26,silver);
        kitMark(c,d,alternate,0,right-481,y+89,62,accent);
        c.tag(capitals(diverName(d)),right-430,y+70,24,accent,2);
        c.text(kitFor(d,alternate).primary,right-430,y+111,33,ivory);
        c.line(right-148,y+53,right-148,y+134,1,tint(silver,.39f));
        c.text(format("%d / %d",std::popcount(mask),count),right,y+79,40,imprint::mint,.4f,1);
        c.tag("CLEARED",right,y+122,21,silver,1.6f,1);

        auto emblem=[&](Boon b,float cx,float cy,float size) {
            if(IsRenderTextureValid(atlas.sheet))
                atlas.stamp(c,ImprintAtlas::region(int(b)),cx,cy,size,WHITE);
            else imprint::emblem(c,b,cx,cy,size,imprint::prints[int(b)].pigment);
        };
        for(int i=0;i<count;++i) {
            const auto r=card(c,i);
            const auto& pair=imprintPairs[i];
            const bool won=(mask&(1u<<i))!=0,hot=i==focus;
            const float cy=r.y+r.height*.5f;
            const Color tone=hot?amber:won?imprint::mint:silver;
            c.box(r.x,r.y,r.width,r.height,tint(ink,.59f));
            c.fadeH(r.x,r.y,r.width,r.height,tint(tone,hot?.22f:won?.13f:.085f),tint(tone,hot?.11f:.032f));
            if(hot)c.box(r.x,r.y,5,r.height,amber);
            emblem(pair.effect,r.x+41,cy,57);
            emblem(pair.partner,r.x+100,cy,57);
            const float left=r.x+147;
            c.text(format("%s  +  %s",boonName(pair.effect),boonName(pair.partner)),
                   left,cy-15,29,hot?amber:ivory,.15f,0,false,496);
            c.text(pair.benefit,left,cy+19,25,won?ivory:silver,0,0,false,505);
            const float seal=r.x+r.width-33;
            c.diamond(seal,cy,26,won?imprint::mint:tint(silver,.58f));
            if(won)c.icon(Mark::Check,seal,cy,22,ink);
            else c.diamond(seal,cy,20,ink);
        }
        c.line(x,y+746,right,y+746,1,tint(silver,.35f));
        const auto close=back(c);
        const bool hover=!pad && CheckCollisionPointRec(c.mouse(),close);
        c.shard(close.x,close.y,close.width,close.height,21,tint(hover?amber:silver,hover?.25f:.1f));
        c.key(pad?"B":"ESC",x+42,y+801,hover?amber:ivory);
        c.text("BACK",x+86,y+801,27,hover?amber:ivory,1.1f);
        // Focus reveals the individual effects without hiding the pair bonus.
        const auto& choice=imprintPairs[focus];
        for(int j=0;j<2;++j) {
            const Boon b=j?choice.partner:choice.effect;
            const float start=x+229+j*624;
            emblem(b,start+26,y+800,56);
            c.text(boonName(b),start+69,y+785,25,imprint::prints[int(b)].pigment,.3f);
            const auto effect=(b==Boon::Longwave && d==Diver::Rook)
                ?"Sweep +0.9 m. Slam radius +0.45 m.":boonDescription(b);
            c.text(effect,start+69,y+820,24,ivory,.1f,0,false,510);
        }
    }
};
