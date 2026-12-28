
// An optional contract can end an expedition on the player's terms.
void circuitLedger(const Canvas& c,const UiFrame& f,const ImprintAtlas& atlas) {
    const auto* p=player(f);
    if(!p)return;
    const auto& s=f.world;
    const auto& diver=*p;
    const float x=c.w-558,y=c.mid-364,w=471;
    const FinishingRack rack(diver.boons);
    const int team=roster(s);
    const bool archive=f.records && !f.simulated;
    const auto deepest=archive?f.records->deepest(diver.diver,s.difficulty,team):0;
    const auto fastest=archive?f.records->fastest(diver.diver,s.difficulty,team):0;
    const auto collected=archive?f.records->pairs(diver.diver,diver.alternate):std::uint16_t{};
    // Three rows fit above the separate Blackout reward and drive banners.
    const float rows=float(std::max(1,(rack.count+9)/10));
    const float height=47*rows,footer=y+height+47;
    c.fadeH(x-24,y-28,w+66,height+144,tint(ink,.96f),tint(ink,.79f));
    c.box(x-24,y-28,4,height+144,gridUi::relay);
    c.tag(capitals(kitFor(diver.diver,diver.alternate).name),x,y,21,ivory,1,0,179);
    c.tag(format("%d RANK%s   /   %d %s",boonTotal(diver),boonTotal(diver)==1?"":"S",rack.links,rack.links==1?"LINK":"LINKS"),
          x+w,y,20,imprint::mint,.5f,1,278);
    if(rack.count)imprint::rackGrid(c,atlas,diver,{x,y+22,w,height});
    else c.tag("NO IMPRINTS",x,y+45,19,dim,.5f);
    if(archive) {
        c.tag(format("BLACKOUT PAIRS   %d / %d",std::popcount(collected),int(std::size(imprintPairs))),
              x,footer,20,imprint::mint,.6f,0,337);
        c.tag(team>1?format("%d CREW",team):"SOLO",x+w,footer,20,silver,.7f,1,111);
        c.line(x,footer+22,x+w,footer+22,1,tint(silver,.25f));
        c.tag("BEST D4   "+(fastest?clockTime(fastest):std::string("--:--")),x,footer+47,21,ivory,.4f,0,240);
        c.tag(deepest?format("DEEPEST   %u",deepest):"DEEPEST   --",x+w,footer+47,21,ivory,.4f,1,210);
    }else if(rack.links>0) {
        const auto* recipe=pairFor(rack.cards[0]);
        c.tag(capitals(boonName(recipe->effect))+"   +   "+capitals(boonName(recipe->partner)),
              x,footer,20,imprint::mint,.5f,0,w);
        c.text(recipe->benefit,x,footer+42,23,ivory,0,0,false,w);
    }else{
        c.tag("FINAL LOADOUT",x,footer,20,silver,.5f);
        c.text("Collect two matching imprints to form a link.",x,footer+42,23,ivory,0,0,false,w);
    }
}
