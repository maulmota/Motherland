
// An optional contract can end an expedition on the player's terms.
// Keep linked imprints together on the result strip, in the order used by the gallery.
struct FinishingRack {
    std::array<Boon,imprintCapacity> cards{};
    int count{},links{};
    explicit FinishingRack(std::uint32_t mask) {
        for(auto& link:imprintPairs) {
            if(!link.active(mask) || count+2>int(cards.size()))continue;
            cards[count++]=link.effect;
            cards[count++]=link.partner;
            ++links;
        }
        for(int i=0;i<boonCount && count<int(cards.size());++i)
            if((mask&(1u<<i)) && !linked(mask,Boon(i)))cards[count++]=Boon(i);
    }
};

void circuitLedger(const Canvas& c,const UiFrame& f,const ImprintAtlas& atlas) {
    const auto* p=player(f);
    if(!p)return;
    const auto& s=f.world;
    const auto& diver=*p;
    const float x=c.w-558,y=c.mid-346,w=471;
    const FinishingRack rack(diver.boons);
    const int team=roster(s);
    const bool archive=f.records && !f.simulated;
    const auto deepest=archive?f.records->deepest(diver.diver,s.difficulty,team):0;
    const auto fastest=archive?f.records->fastest(diver.diver,s.difficulty,team):0;
    const auto collected=archive?f.records->pairs(diver.diver,diver.alternate):std::uint16_t{};
    c.fadeH(x-24,y-28,w+66,220,tint(ink,.93f),tint(ink,.74f));
    c.box(x-24,y-28,4,220,gridUi::relay);
    c.tag(capitals(kitFor(diver.diver,diver.alternate).name),x,y,21,ivory,1,0,278);
    c.tag(format("%d %s",rack.links,rack.links==1?"LINK":"LINKS"),x+w,y,20,imprint::mint,.9f,1,160);
    for(int i=0;i<rack.count;++i) {
        const float left=x+float(i)*60;
        const auto b=rack.cards[i];
        const bool paired=i<2*rack.links;
        const Color base=paired?imprint::mint:silver;
        c.box(left,y+25,51,51,tint(base,paired?.14f:.07f));
        if(IsRenderTextureValid(atlas.sheet))atlas.stamp(c,ImprintAtlas::region(int(b)),left+25.5f,y+50.5f,45,WHITE);
        else c.icon(sigil(b),left+25,y+50,34,base);
        if(paired && i%2==0) {
            c.line(left+9,y+77,left+102,y+77,2,base);
            c.shard(left+51,y+73,10,8,3,base);
        }
    }
    if(!rack.count)c.tag("NO IMPRINTS",x,y+50,19,dim,.5f);
    if(archive) {
        c.tag(format("BLACKOUT PAIRS   %d / %d",std::popcount(collected),int(std::size(imprintPairs))),
              x,y+105,20,imprint::mint,.6f,0,337);
        c.tag(team>1?format("%d CREW",team):"SOLO",x+w,y+105,20,silver,.7f,1,111);
        c.line(x,y+127,x+w,y+127,1,tint(silver,.25f));
        c.tag("BEST D4   "+(fastest?clockTime(fastest):std::string("--:--")),x,y+156,21,ivory,.4f,0,240);
        c.tag(deepest?format("DEEPEST   %u",deepest):"DEEPEST   --",x+w,y+156,21,ivory,.4f,1,210);
    }else if(rack.links>0) {
        const auto* recipe=pairFor(rack.cards[0]);
        c.tag(capitals(boonName(recipe->effect))+"   +   "+capitals(boonName(recipe->partner)),
              x,y+115,20,imprint::mint,.5f,0,w);
        c.text(recipe->benefit,x,y+154,23,ivory,0,0,false,w);
    }else{
        c.tag("FINAL LOADOUT",x,y+115,20,silver,.5f);
        c.text("Collect two matching imprints to form a link.",x,y+154,23,ivory,0,0,false,w);
    }
}
