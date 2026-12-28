// Shared interventions in the works. The salvage crew has moved in
// wherever a roof or a truck bed survived. The cut canvas, paired tusks and
// serrated chopper borrow materials from the Raider, never its glowing eye.
namespace salvagers {
constexpr C aramid=ink(0xcb4628), linen=ink(0xd2bc8c), oilskin=ink(0x475052);
Mat fabric(C c) { return {c,.042f,Surface::Cloth}; }

void bedroll(Shop& a,const Frame& f,float r,C cloth) {
    a.rod(f,{-.42f,0,0},{.42f,0,0},r,fabric(cloth),9);
    for(float s:{-1.f,1.f}) {
        a.rod(f,{s*.21f,0,0},{s*.29f,0,0},r+.015f,alloy(rubber),9,false);
        a.box(f,{s*.25f,r,.04f},{.093f,.046f,.097f},alloy(brass));
    }
    const Frame end=f.shift({.426f,0,0}).yawed(quarter);
    a.arc(end,r*.67f,.033f,0,tau*.89f,fabric(tar),13);
    a.arc(end,r*.32f,.026f,-.92f,4.67f,fabric(linen),10);
}

// The tarp is tensioned at two poles. Alternate gores fold down sharply
// into the valley. Draw the faded fork insignia on the same fabric facets.
void leanTo(Shop& a,const Frame& f,float h,C cloth,bool torn,bool snow) {
    constexpr float x0=-1.28f,x1=.31f;
    const float left=h*.84f,right=h;
    for(float x:{x0,x1}) {
        const float up=x==x0?left:right;
        a.rod(f,{x,.09f,-.26f},{x,up+.063f,-.26f},.037f,alloy(rust),5);
        a.rod(f,{x,up-.072f,-.26f},{x,up-.009f,-.26f},.055f,fabric(linen),6);
        a.rod(f,{x,up,-.26f},{x,.17f,.79f},.014f,fabric(oilskin),4,false);
        a.rod(f,{x,.17f,-.84f},{x,up,-.26f},.017f,alloy(zinc),4,false);
    }
    auto points=[&](int i) {
        const float t=i/8.f,x=x0+(x1-x0)*t;
        const float sag=.32f*t*(1-t);
        const float top=left+(right-left)*t-sag;
        const float hem=(torn && i==6)?.25f:.69f-.22f*sag;
        return std::array<V,4>{f.at({x,.24f,-.84f}),f.at({x,top,-.26f}),
                               f.at({x,top-.21f*h-.31f*sag+(i%2?.031f:0),.18f}),
                               f.at({x,.36f*h-.49f*sag,hem})};
    };
    auto prev=points(0);
    for(int i=1;i<=8;++i) {
        const auto next=points(i);
        const Mat panel=fabric(i==1?oilskin:tint(cloth,i%2?1.f:.84f));
        for(int j=0;j<3;++j) {
            if(torn && i==6 && j==2)continue;
            a.geo.quad(prev[j],prev[j+1],next[j+1],next[j],panel);
        }
        if(snow) {
            // Wind pins a wedge of powder to the back of the shelter and
            // pushes a broken lip over the crest, leaving the insignia free.
            const V seam{0,.034f,0};
            const V snowLeft=lerp3(prev[1],prev[0],.41f+.21f*std::sin(2.f*(i-1)))+seam;
            const V snowRight=lerp3(next[1],next[0],.41f+.21f*std::sin(2.f*i))+seam;
            const Mat light{ink(0xd9effd),0,Surface::Sand},shade{ink(0x92b0c9),0,Surface::Sand};
            a.geo.quad(snowLeft,prev[1]+seam,next[1]+seam,snowRight,shade,light,light,shade);
            a.geo.quad(prev[1]+seam,lerp3(prev[1],prev[2],.13f),lerp3(next[1],next[2],.13f),
                       next[1]+seam,light,shade,shade,light);
        }
        if(i==3 || i==5) {
            // Wrap each fang over the crease. A single triangle bridging
            // the ridge and the hem would disappear inside the folds.
            const V bias{0,.014f,.014f};
            const V toe=add(lerp3(prev[2],next[2],.59f),bias);
            const V leftEdge=add(prev[2],bias);
            a.geo.quad(add(prev[1],bias),leftEdge,toe,add(next[1],bias),fabric(linen));
            a.geo.tri(leftEdge,add(lerp3(prev[2],prev[3],.74f),bias),toe,fabric(linen));
        }
        if(i%3!=0) {
            const V loose=add(lerp3(prev[3],next[3],.21f),{.041f,-.129f,.047f});
            a.geo.tri(prev[3],loose,next[3],panel);
        }
        prev=next;
    }
    bedroll(a,f.shift({-.47f,.334f,.38f}),.169f,oilskin);
}

// An extinguished or warming brazier and a blackened suspended pan.
// The only moving, gold-lit object in a cache bay is still the pickup.
void mess(Shop& a,const Frame& f,bool hot) {
    a.cone(f,{0,0,0},{0,.41f,0},.24f,.318f,alloy(oxblood),10);
    a.rod(f,{0,.384f,0},{0,.437f,0},.339f,alloy(zinc),10);
    Frame grate=f.shift({0,.441f,0}).pitch(-quarter);
    a.disc(grate,.297f,hot?glow(amber,1.15f):alloy(tar),10);
    for(int i=-2;i<=2;++i)
        a.plaque(grate,{i*.109f,0,.009f},.034f,i%2?.52f:.39f,alloy(steelBlue));
    for(int j=0;j<3;++j) {
        auto leg=f.yawed(j*tau/3.f+.57f);
        a.rod(leg,{0,0,.406f},{0,1.04f,-.04f},.03f,alloy(steel),5);
    }
    a.rod(f,{0,.827f,0},{0,.978f,0},.017f,alloy(brass),5,false);
    a.arc(f.shift({0,.676f,0}),.157f,.026f,0,tau*.5f,alloy(zinc),10);
    a.cone(f,{0,.519f,0},{0,.682f,0},.134f,.193f,alloy(tar),8);
    a.arc(f.shift({0,.687f,0}).pitch(-quarter),.179f,.023f,0,tau,alloy(brass),10);
    if(hot)a.spill(f,{0,.49f,.21f},amber,2.93f,3.51f);
}

void butcherBlock(Shop& a,const Frame& f) {
    a.rod(f,{0,0,0},{0,.431f,0},.387f,alloy(petrol),10);
    a.rod(f,{0,.37f,0},{0,.457f,0},.414f,alloy(steel),10);
    const Frame board=f.shift({0,.461f,0}).pitch(-quarter);
    a.disc(board,.383f,alloy(tar),10);
    for(int i=0;i<4;++i) {
        auto scratch=board.shift({.053f*i,0,.003f}).roll(-.51f);
        a.bar(scratch,{-.093f,.102f},{.027f,.202f},.012f,alloy(zinc));
    }
    // A wrapped hilt, hooked cutting edge and a short sawback.
    const Frame knife=board.roll(.97f).shift({-.139f,0,.042f});
    auto at=[&](float x,float y){return knife.at({x,y,0});};
    a.rod(knife,{-.294f,0,0},{.007f,0,0},.042f,fabric(aramid),6);
    a.rod(knife,{0,-.097f,0},{0,.091f,0},.026f,alloy(brass),5);
    a.geo.quad(at(.017f,-.054f),at(.48f,-.112f),at(.598f,.056f),at(.027f,.058f),alloy(steel));
    const V glint{0,.004f,0};
    a.geo.tri(add(at(.017f,-.054f),glint),add(at(.48f,-.112f),glint),add(at(.52f,-.067f),glint),alloy(linen));
    for(int j=0;j<5;++j) {
        float x=.076f*j+.17f;
        a.geo.tri(at(x,.057f),at(x+.056f,.099f),at(x+.056f,.057f),alloy(zinc));
    }
    a.rod(f,{-.29f,.02f,-.48f},{.21f,.13f,-.48f},.09f,alloy(rust),8);
    a.rod(f,{.2f,.13f,-.48f},{.3f,.154f,-.48f},.062f,alloy(brass),7);
}

// Overlapping heel and toe prints lead away from a real cache. Follow
// the local sediment slope and stop at either end of the walkable run.
void bootTrail(Shop& a,const Map& map,Vec2 cache,Vec2 shelter) {
    const Vec2 step=normalized(shelter-cache),sideways{-step.z,step.x};
    for(int i=0;i<7;++i) {
        const float s=i%2?1.f:-1.f;
        const Vec2 p=cache+step*(1.08f+.46f*i)+sideways*(s*.129f+.052f*i);
        if(!map.walkable(p,.23f) || dot(shelter-p,step)<.5f)break;
        auto bed=[&](Vec2 v){return roadPoint(map,v).v;};
        const auto sole=Frame{add(bed(p),{0,.009f,0}),
                              mul(sub(bed(p+sideways*.1f),bed(p-sideways*.1f)),5.f),
                              mul(sub(bed(p+step*.1f),bed(p-step*.1f)),5.f),{0,1,0}}.roll(-s*.14f);
        const Mat ash=stone(i%3?ink(0x191921):ink(0x33292a));
        a.plaque(sole,{0,-.112f,0},.112f,.079f,ash);
        for(int j=0;j<4;++j)a.plaque(sole,{0,.043f*j,0},j==3?.115f:.136f,.031f,ash);
    }
}

// Three-metre square islands on the new flank loops have an all-round
// approach. Keep an unbroken, chamfered foot and a low, legible top. The
// first five skyline anchors are handled separately by the caller.
struct Corners {
    std::array<int,RoomCount> used{};
    int plan(const Map& map,const Prop& p) {
        if(p.room<0 || p.half!=Vec2{1.5f,1.5f} || p.kind==PropKind::Pylon)return -1;
        return (worksPlan(map,p.room)+used[p.room]++)%3;
    }
};

void padCorners(Shop& a,const Frame& base,C coat) {
    a.hull(base,{0,.079f,0},{2.978f,.244f,2.978f},.167f,alloy(steelBlue));
    for(int k=0;k<4;++k) {
        Frame edge=base.yawed(k*quarter);
        a.box(edge,{0,.223f,1.375f},{2.582f,.067f,.071f},alloy(rubber));
        const Frame lip=edge.shift({1.251f,.222f,1.251f}).yawed(quarter*.5f);
        a.box(lip,{0,0,0},{.433f,.121f,.163f},alloy(coat));
        a.plaque(lip.pitch(-quarter),{0,0,.064f},.157f,.112f,alloy(steelBlue));
    }
}

// A kiosk on a detour is a shelter. Selected flanking islands become a
// low bivouac. No new footprint, pickup or enemy spawn.
bool camp(Shop& a,const Map& map,const Prop& p,const Frame& base,float w,float d,int corner) {
    if(w<2.95f || d<1.95f)return false;
    bool cache=false;
    if(p.room<0 && p.kind==PropKind::Kiosk)for(Vec2 q:map.stashes) {
        if(lengthSq(p.center-q)>=64.f)continue;
        cache=true;
        bootTrail(a,map,q,p.center);
        break;
    }
    if(!cache && corner!=1)return false;
    const float h=cache?1.81f:1.23f;
    const bool hot=cache && a.n.rolls(.58f);
    const int plan=cache?a.n.index(3):2;
    const C cloth=plan==1?oilskin:plan==0?ink(0x983b2f):aramid;
    a.hull(base,{0,.066f,0},{w-.06f,.198f,d-.06f},.15f,alloy(steelBlue));
    for(float s:{-1.f,1.f}) {
        a.box(base,{0,.171f,s*(.5f*d-.108f)},{w-.36f,.102f,.113f},alloy(rust));
        a.box(base,{.36f*w*s,.22f,s*(.5f*d-.107f)},{.31f,.049f,.127f},alloy(brass));
    }
    leanTo(a,base,h,cloth,plan==2,themeFor(map.seed)==Theme::Frost);
    if(!cache) {
        // A rack of stolen signal poles on the extra half metre at the back.
        for(int j=0;j<3;++j) {
            const float z=-1.179f+.144f*j;
            a.rod(base,{-1.208f,.236f,z},{1.069f,.236f,z},.067f,alloy(j==1?brass:slate),6);
            a.rod(base,{.93f,.236f,z},{1.13f,.236f,z},.076f,fabric(aramid),6,false);
        }
        for(float s:{-1.f,1.f})
            a.box(base,{s*.667f,.321f,-1.037f},{.085f,.059f,.522f},alloy(rubber));
    }
    const Frame stove=base.shift({.867f,.167f,.181f});
    if(hot || plan==0)mess(a,stove,hot);
    else butcherBlock(a,stove);
    bedroll(a,base.shift({.816f,.327f,-.634f}).yawed(.071f),.15f,plan==1?aramid:linen);
    if(!hot) {
        const auto lamp=base.shift({.316f,h*.72f,-.236f});
        a.rod(lamp,{0,-.103f,0},{0,.108f,0},.083f,alloy(rubber),7);
        a.rod(lamp,{0,-.069f,0},{0,.071f,0},.088f,glow(gold,1.27f),7,false);
        a.spill(lamp,{.21f,0,.26f},amber,2.94f,2.53f);
    }
    return true;
}

// A short axle scavenger buggy, packed into the Salt Divide's square lots.
// Keep the track and wheelbase independent. Stretching a saloon onto the
// same lot puts the open door and spare tyre in the flanking passage.
void buggy(Shop& a,const Frame& base,bool stripped) {
    padCorners(a,base,brass);
    const Frame body=base.shift({0,.21f,0}).yawed(stripped?.083f:-.067f);
    const C coat=stripped?oxblood:ink(0xb06c37);
    a.hull(body,{0,.364f,0},{2.41f,.413f,1.511f},.26f,alloy(rubber));
    for(float sideSign:{-1.f,1.f}) {
        const auto rail=body.shift({0,.404f,sideSign*.85f});
        a.rod(rail,{-1.14f,.046f,0},{1.14f,.04f,0},.085f,alloy(steel),6);
        for(float x:{-.777f,.762f}) {
            Frame wheel=rail.shift({x,-.032f,.163f*sideSign}).yawed(sideSign>0?0:quarter*2);
            a.rod(wheel,{0,0,-.17f},{0,0,.188f},.374f,alloy(rubber),12);
            a.disc(wheel.shift({0,0,.193f}),.229f,alloy(coat),10);
            a.disc(wheel.shift({0,0,.2f}),.139f,alloy(steel),8);
            for(int k=0;k<7;++k) {
                Frame t=wheel.roll(.43f*k+.16f);
                a.box(t,{.371f,0,0},{.038f,.046f,.376f},alloy(slate));
            }
        }
        a.rod(body,{-.85f,.521f,.75f*sideSign},{-.43f,1.041f,.577f*sideSign},.048f,alloy(coat),5);
        a.rod(body,{-.43f,1.041f,.577f*sideSign},{.197f,1.041f,.577f*sideSign},.046f,alloy(steel),5);
        a.rod(body,{.197f,1.041f,.577f*sideSign},{.481f,.541f,.689f*sideSign},.051f,alloy(coat),5);
    }
    a.hull(body,{.754f,.619f,0},{.889f,.302f,1.493f},.148f,alloy(coat));
    a.vents(body.shift({.783f,.774f,0}).pitch(-quarter),.51f,1.03f,6,true);
    a.hull(body,{-.142f,.642f,0},{.644f,.281f,1.035f},.111f,alloy(steelBlue));
    if(stripped) {
        bedroll(a,body.shift({-.821f,.726f,0}).yawed(quarter),.159f,aramid);
        a.lead(body,{-.396f,1.046f,.573f},{.29f,.859f,-.568f},.34f,.021f,alloy(rust));
    } else {
        auto shade=body.shift({-.129f,1.049f,0}).pitch(-quarter);
        a.plaque(shade,{0,0,0},.69f,1.158f,fabric(oilskin));
        a.slash(shade.shift({0,0,.008f}),.53f,.244f,4,brass);
    }
    for(float s:{-1.f,1.f}) {
        Frame lamp=body.shift({1.184f,.551f,s*.493f}).yawed(quarter).pitch(-.559f);
        a.rod(lamp,{0,0,-.11f},{0,0,.047f},.154f,alloy(zinc),7);
        a.disc(lamp.shift({0,0,.052f}),.121f,s>0?glow(amber,1.67f):glass(cavity),7);
    }
    a.spill(body,{1.312f,.524f,.479f},amber,3.45f,3.42f);
}
} // namespace salvagers

// The old utilities run across the travelling lanes. Find the banks from
// the actual tile mask, so a dogleg, twin bridges or a new flank can move
// or suppress a crossing. Each pier fits in one non-walkable metre cell.
namespace utilities {
struct Crossing {
    Vec2 start{},end{};
    float score{-1};
};

bool bank(const Map& map,Vec2 p,Vec2 normal,Vec2& out) {
    for(float d=.5f;d<=9.5f;d+=.25f) {
        const Vec2 test=p+normal*d;
        if(isFloor(surface(map,test)))continue;
        if(surface(map,test)==Tile::Block || d<1.5f)return false;
        out={std::floor(test.x)+.5f,std::floor(test.z)+.5f};
        return true;
    }
    return false;
}

Crossing crossing(const Map& map,int room) {
    const auto& lane=map.roads[room];
    Crossing best;
    Noise n{Noise::hash(map.seed^(0xae375u+unsigned(room)))};
    for(size_t i=1;i<lane.size();++i) {
        const Vec2 delta=lane[i]-lane[i-1],along=normalized(delta),acrossRoad{-along.z,along.x};
        const float span=length(delta);
        for(float t=1.f;t<span-.7f;t+=1.31f) {
            const Vec2 p=lane[i-1]+along*t;
            const float clearance=std::min(dist(p,lane.front()),dist(p,lane.back()));
            if(clearance<11.5f || !isFloor(surface(map,p)))continue;
            Vec2 a,b;
            if(!bank(map,p,-acrossRoad,a) || !bank(map,p,acrossRoad,b))continue;
            // Check a second time after snapping both feet to cell centres.
            // The feed must not shortcut a bend or bridge a channel.
            const float width=dist(a,b);
            if(width<3.6f || width>17.5f)continue;
            const Vec2 axis=(b-a)/width;
            if(!map.clearSegment(a+axis*.94f,b-axis*.94f,.23f))continue;
            const float score=std::min(clearance,18.f)+n.range(0,4.1f)-.18f*width;
            if(score>best.score)best={a,b,score};
        }
    }
    return best;
}

void pier(Shop& a,const Map& m,Vec2 p,Theme t,float h,C lamp,C paint) {
    const auto f=towardsCamera(p);
    const float y=t==Theme::Brine?-.43f:t==Theme::Rain?FloodWaterY-.11f:
                  surface(m,p)==Tile::Pit?-3.18f:-.26f;
    a.cone(f,{0,y,0},{0,.33f,0},.417f,.32f,alloy(steelBlue),8);
    a.rod(f,{0,.292f,0},{0,.444f,0},.337f,alloy(paint),8);
    a.cone(f,{0,.403f,0},{0,h,0},.137f,.064f,alloy(steel),6);
    auto head=f.shift({0,h,0});
    if(t==Theme::Glass) {
        // Split ceramic tuning fork with a dark, suspended solar cell.
        for(float s:{-1.f,1.f}) {
            a.cone(head,{0,-.814f,0},{s*.237f,.249f,0},.087f,.024f,alloy(bone),5);
            a.rod(head,{s*.21f,.113f,0},{s*.237f,.249f,0},.031f,glow(lamp,1.21f),5);
        }
        const Frame facet=head.shift({0,-.086f,.12f}).pitch(-.72f).roll(quarter*.5f);
        a.plaque(facet,{0,0,0},.37f,.37f,alloy(brass));
        a.plaque(facet,{0,0,.009f},.302f,.302f,glass(ink(0x491e59),.43f));
    } else if(t==Theme::Brine) {
        // A float scale and rope fairlead just above high water.
        a.box(f,{0,.75f,.167f},{.304f,.74f,.118f},alloy(petrol));
        for(int j=0;j<6;++j)
            a.plaque(f,{-.017f,.49f+.097f*j,.23f},j%3?.103f:.217f,.039f,glow(lamp,.94f));
        a.rod(head,{-.312f,0,0},{.312f,0,0},.091f,alloy(rust),6);
        for(float s:{-1.f,1.f})a.rod(head,{s*.23f,0,0},{s*.23f,.22f,0},.073f,alloy(zinc),6);
    } else if(t==Theme::Frost) {
        // Heated insulator combs keep the high line out of the ice.
        a.box(head,{0,0,0},{.723f,.159f,.227f},alloy(paint));
        for(float s:{-1.f,1.f}) {
            a.rod(head,{0,-.54f,0},{s*.29f,-.073f,0},.033f,alloy(zinc),4,false);
            for(int j=0;j<3;++j)
                a.rod(head,{s*.23f,.076f*j,0},{s*.23f,.076f*j+.051f,0},.088f,
                      j==2?glow(lamp,1.33f):alloy(steelBlue),6);
        }
        a.hull(head,{0,.098f,0},{.38f,.098f,.242f},.056f,Mat(ink(0xd9ecfa),0,Surface::Sand));
        for(int j=0;j<4;++j) {
            const float x=-.31f+.102f*j;
            a.cone(head,{x,.011f,.114f},{x,-a.n.range(.13f,.39f),.136f},.046f,0,glass(signalIce,.09f),5);
        }
    } else if(t==Theme::Rain) {
        // High-water ruler with an illuminated last-safe-stop bar.
        a.box(f,{0,.53f,.176f},{.229f,1.41f,.128f},alloy(paint));
        for(int j=0;j<12;++j)
            a.plaque(f,{-.024f,.103f*j-.079f,.245f},j%4?.071f:.163f,.041f,alloy(tar));
        a.box(head,{0,-.061f,0},{.55f,.174f,.254f},alloy(steelBlue));
        a.plaque(head,{0,-.061f,.13f},.476f,.076f,glow(lamp,1.57f));
    } else {
        const bool ship=t==Theme::Graveyard;
        a.box(head,{0,-.031f,0},{.669f,.135f,.174f},alloy(paint));
        for(float s:{-1.f,1.f}) {
            a.rod(head,{0,-.56f,0},{s*.302f,-.051f,0},.033f,alloy(zinc),4,false);
            a.rod(head,{s*.211f,0,0},{s*.211f,.16f,0},.063f,alloy(rubber),6);
        }
        if(ship) {
            const Frame winch=f.shift({0,.638f,.159f}).pitch(-.61f);
            a.rod(winch,{0,0,-.09f},{0,0,.107f},.292f,alloy(oxblood),9);
            a.disc(winch.shift({0,0,.111f}),.234f,alloy(cavity),9);
            a.arc(winch.shift({0,0,.119f}),.147f,.043f,0,4.26f,alloy(paint),9);
        } else a.slash(head.shift({0,-.027f,.092f}),.57f,.121f,5,brass);
    }
    a.rod(head,{0,.021f,0},{0,.114f,0},.086f,glow(lamp,1.37f),6);
}

// The crew lashes a scrap of the same two-fanged canvas to the supply
// mast. Both tails stay within the pier cell, away from the fighting lane.
void pennant(Shop& a,Frame f) {
    f=f.shift({0,0,.099f}).pitch(-.23f);
    a.rod(f,{-.323f,0,0},{.321f,0,0},.037f,alloy(zinc),5);
    for(int i=0;i<4;++i) {
        const float left=-.29f+.144f*i,right=left+.144f;
        const float drop=i==1?.56f:i==3?.82f:.97f;
        const V corner=f.at({left,-.41f,.047f}),next=f.at({right,-.41f,.047f});
        const Mat canvas=salvagers::fabric(i%2?oxblood:salvagers::aramid);
        a.geo.quad(f.at({left,0,0}),corner,next,f.at({right,0,0}),canvas);
        a.geo.tri(corner,f.at({left+.013f,-drop,.024f}),next,canvas);
        if(i==0 || i==2)
            a.geo.tri(f.at({left,-.06f,.021f}),f.at({left+.022f,-.4f,.061f}),
                      f.at({right,-.06f,.021f}),salvagers::fabric(salvagers::linen));
    }
}

void connect(Builder& b,Theme t) {
    constexpr C lamps[]{cyan,ink(0x22e6cd),gold,ink(0xd2f642),heater,floodLamp};
    constexpr C coats[]{brass,ink(0xd26c32),ink(0xbf9758),ink(0xb1a74f),polarPaint,ferryPaint};
    static_assert(std::size(lamps)==themeCount && std::size(coats)==themeCount);
    const C lamp=lamps[unsigned(t)],paint=coats[unsigned(t)];
    for(int r=0;r<RoomCount-1;++r) {
        const Crossing link=crossing(b.m,r);
        if(link.score<0)continue;
        const int plan=worksPlan(b.m,r);
        const bool high=plan==2;
        const float h=high?4.53f:plan==1?1.86f:1.28f;
        const Vec2 axis=normalized(link.end-link.start),mid=(link.start+link.end)*.5f;
        const float width=dist(link.start,link.end);
        for(auto p:{link.start,link.end}) {
            auto a=b.at(p,51813u+unsigned(r));
            pier(a,b.m,p,t,h,lamp,paint);
            if(high && p==link.start)pennant(a,towardsCamera(p,h-.879f));
        }
        if(high) {
            // Just the insulated wire over playable ground. No banners or
            // transverse beams in the combat view. Lowest sag is 3.75 m.
            auto a=b.at(mid,201698u+unsigned(r));
            a.lead(Frame{},lifted(link.start,h+.05f),lifted(link.end,h+.05f),.81f,.014f,alloy(rubber),16);
            continue;
        }
        // Buried cable trench. Individual inspection plates follow the
        // substrate and can disappear under blown sand. Leave a clear
        // interval between the two halves on the wider access way.
        const int panels=std::max(3,int(std::round(width-1.f)));
        const float step=(width-1.f)/panels;
        for(int j=0;j<panels;++j) {
            const Vec2 p=link.start+axis*(.5f+(j+.5f)*step);
            if((plan==1 && dist(p,mid)<1.21f) || !b.m.walkable(p,.3f))continue;
            auto a=b.at(p,6523u+13u*unsigned(r)+unsigned(j));
            const float bed=.5f*(roadPoint(b.m,p-axis*(.39f*step)).v.y+roadPoint(b.m,p+axis*(.39f*step)).v.y);
            const Frame g{lifted(p,.012f+bed),lifted(axis),lifted({axis.z,-axis.x}),{0,1,0}};
            a.plaque(g,{0,0,0},step-.025f,.388f,alloy(tar));
            for(float s:{-1.f,1.f}) {
                a.plaque(g,{0,.151f*s,.003f},step-.024f,.034f,alloy(steel));
                a.plaque(g,{0,.063f*s,.004f},step-.018f,.061f,alloy(s>0?steelBlue:tint(paint,.62f)));
            }
            a.plaque(g,{.31f*step,0,.008f},.119f,.363f,alloy(steel));
            if(j==0 || j+1==panels)a.plaque(g,{.31f*step,0,.01f},.053f,.214f,glow(lamp,.71f));
        }
    }
}
} // namespace utilities
