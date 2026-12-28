// Floodline. The express tram still counts departures above a drowned
// shopping street. Gold paint, water-level ticks and floating rescue gear
// show how the concession stands became an evacuation platform.
namespace flood {
constexpr C tileBlue=ink(0x40577e), raincoat=ink(0xc77b32), porcelain=ink(0xc4c8bc);
constexpr C indigo=ink(0x292946), plum=ink(0x673c72), magenta=ink(0xff70ae);
constexpr C sea=ink(0x15305a), algae=ink(0x425b54), traffic=ink(0xb48a4c);

void deck(Shop& a,const Frame& f,int x,int z,Tile k) {
    const auto q=f.pitch(-quarter);
    if(k==Tile::Metal && (x+2*z)%4==0) {
        // The drain slot darkens the otherwise continuous sheet of water.
        a.plaque(q,{0,0,.008f},.969f,.364f,alloy(indigo));
        for(int j=-3;j<=3;++j) {
            const auto g=q.shift({.13f*j,0,.009f});
            a.bar(g,{-.033f,-.117f},{.033f,.117f},.051f,alloy(tar));
        }
        a.plaque(q,{0,.161f,.011f},.933f,.024f,alloy(zinc));
    } else if(k==Tile::Concrete) {
        if(x%2==0) {
            a.plaque(q,{-.478f,0,.008f},.033f,1,alloy(tar));
            if(z%3==0) {
                a.plaque(q,{-.34f,.324f,.009f},.142f,.143f,alloy(steelBlue));
                a.plaque(q,{-.34f,.324f,.011f},.098f,.031f,alloy(traffic));
            }
        }
        if(z%3==0)a.plaque(q,{0,.487f,.009f},.99f,.02f,alloy(indigo));
    } else if(k==Tile::Asphalt && a.n.rolls(.021f)) {
        auto seam=q.roll(.31f);
        a.line(seam.shift({0,0,.009f}),{{-.45f,-.12f},{-.17f,.07f},{.04f,.016f},{.284f,.307f}},
               .057f,alloy(tar));
        a.bar(seam.shift({0,0,.011f}),{.04f,.016f},{.194f,-.097f},.023f,alloy(steelBlue));
    }
    if(k==Tile::Sand && a.n.rolls(.123f)) {
        // Waterlogged tickets and a few strips of foil at the high-water line.
        for(int j=0;j<3;++j) {
            const auto leaf=q.shift({a.n.range(-.31f,.31f),a.n.range(-.37f,.37f),.009f+.001f*j}).roll(a.n.u()*tau);
            a.plaque(leaf,{0,0,0},.116f,.063f,stone(j?algae:ink(0x89817e)));
            if(!j)a.plaque(leaf,{.033f,0,.001f},.024f,.063f,stone(plum));
        }
    }
}

// Four retroreflective bands around a hollow ring. The loop is repeated on
// ferries, platform pillars and the dry benches above the lower district.
void lifeRing(Shop& a,const Frame& f,float r) {
    a.arc(f,r,.388f*r,0,tau,alloy(ink(0xe4612c)),20);
    a.arc(f.shift({0,0,.009f}),1.217f*r,.063f*r,0,tau,alloy(bone),20);
    for(int i=0;i<4;++i) {
        const Frame q=f.roll(quarter*i+.33f);
        a.arc(q.shift({0,0,.012f}),r,.413f*r,0,.349f,alloy(porcelain),3);
    }
}

void shore(Shop& a,const Frame& f,const Map& m,int x,int z,Tile k,float distance) {
    if(k==Tile::Block) {
        a.plaque(f.pitch(-quarter),{0,0,0},1,1,alloy(indigo));
        return;
    }
    // A single level surface per non-walkable square. The shader shifts the
    // existing scene mirror to the lower street without another scene pass.
    const float x0=float(x),z0=float(z);
    const float y=FloodWaterY;
    a.geo.quad({x0,y,z0},{x0,y,z0+1},{x0+1,y,z0+1},{x0+1,y,z0},glass(sea));
    if(distance>8.5f)return;
    constexpr int adjacent[][2]={{0,1},{1,0},{0,-1},{-1,0}};
    bool edge=false;
    for(int j=0;j<4;++j) {
        const auto next=m.tile(x+adjacent[j][0],z+adjacent[j][1]);
        if(!(isFloor(next) || next==Tile::Block))continue;
        edge=true;
        auto kerb=f.yawed(j*quarter);
        a.bank(kerb,-.136f,.461f,.356f,.079f,alloy(indigo));
        a.bank(kerb,.063f,.402f,.098f,.192f,alloy(steelBlue));
        a.plaque(kerb.pitch(-quarter),{0,-.417f,.116f},.924f,.065f,
                 (x+z)%3?alloy(traffic):alloy(porcelain));
        if(next==Tile::Block)continue;
        if((x+z+2*j)%7==0) {
            // Open scupper, its outlet cut through the retaining wall.
            a.plaque(kerb,{0,-.119f,.409f},.657f,.189f,alloy(cavity));
            for(int i=-2;i<=2;++i)
                a.plaque(kerb,{.114f*i,-.117f,.402f},.029f,.186f,alloy(zinc));
            a.plaque(kerb,{0,.062f,.302f},.59f,.052f,glow(floodLamp,1.14f));
            for(int i=0;i<3;++i) {
                const float u=-.203f+i*.149f;
                const float d=a.n.range(.12f,.253f);
                a.geo.quad(kerb.at({u,-.133f,.394f}),kerb.at({u+.097f,-.12f,.394f}),
                           kerb.at({u+.079f,y-.018f,d}),kerb.at({u-.012f,y-.018f,d}),
                           glass(ink(0x42718e)),glass(sea),glass(tileBlue),glass(ink(0x649cbe)));
            }
        } else if(a.n.rolls(.085f)) {
            const Frame bollard=kerb.shift({0,0,.168f});
            a.rod(bollard,{0,y-.067f,0},{0,.473f,0},.109f,alloy(tar),6);
            a.rod(bollard,{0,.197f,0},{0,.289f,0},.114f,alloy(ferryPaint),6,false);
            a.rod(bollard,{0,.423f,0},{0,.509f,0},.137f,glow(floodLamp,1.14f),6);
            if((x+z+j)%4==0)a.spill(bollard,{0,.527f,.09f},floodLamp,3.41f,2.46f);
        } else if((x+2*z+j)%5==0) {
            a.box(kerb,{0,-.064f,.319f},{.716f,.09f,.21f},alloy(rubber));
        }
    }
    if(edge || distance>5.5f)return;
    if(a.n.rolls(.038f)) {
        // Reeds growing through old ticket rails, with litter caught among
        // the stems. Kept within a single non-playable cell.
        for(int j=0;j<9;++j) {
            const float u=a.n.range(-.29f,.29f),v=a.n.range(-.26f,.26f);
            const float rise=a.n.range(.163f,.557f);
            const Frame blade=f.shift({u,y-.023f,v}).yawed(a.n.u()*tau);
            a.geo.tri(blade.at({-.046f,0,0}),blade.at({.047f,0,0}),blade.at({.13f,rise,.079f}),
                      alloy(algae),alloy(ink(0x213a47)),alloy(ink(0x86a471)));
        }
        a.plaque(f.shift({-.23f,y+.009f,.162f}).pitch(-quarter).roll(.71f),{},.27f,.131f,alloy(bone));
    } else if(a.n.rolls(.012f)) {
        const auto post=f.shift({0,y,0}).yawed(.59f).roll(-.31f);
        a.rod(post,{0,-.13f,0},{0,.537f,0},.044f,alloy(zinc),5);
        a.box(post,{0,.58f,0},{.543f,.267f,.091f},alloy(raincoat));
        a.slash(post.shift({0,.58f,.048f}),.491f,.217f,4,traffic);
    }
}

// Flood-calibration ticks run alongside each crossing. The central gap
// leaves a continuous reflective path through the fight instead of a decal
// under every actor.
void court(Shop& a,const Frame& f,int room,int plan) {
    const Frame axis=f.roll((plan-1)*.253f+(room==3?-.435f:room==2?.51f:0.f));
    const float span=room==4?5.94f:3.91f+.301f*(room%3);
    for(float s:{-1.f,1.f}) {
        const auto lane=axis.shift({s*span,0,0});
        for(int i=-4;i<=4;++i) {
            const auto k=lane.shift({0,i*1.045f,0});
            if((i+plan+room)%4!=0)a.plaque(k,{0,0,0},.118f,.899f,alloy(traffic));
            if((i+plan)%3==0) {
                grating(a,k.shift({s*.434f,0,.003f}),.379f,.926f);
                a.plaque(k,{.129f*s,0,.006f},.055f,.247f,glow(floodLamp,.87f));
            }
            for(int j=-1;j<=1;++j) {
                const float wide=j==0?.271f:.11f;
                a.plaque(k,{s*(-.183f-.5f*wide),.267f*j,.002f},wide,.042f,alloy(tileBlue));
            }
        }
        // Raised rumble strips and a painted stop line at the tram bay.
        if(room==0 || room==2 || room==3) {
            const auto stop=axis.shift({0,4.08f*s,.003f});
            for(int j=-4;j<=4;++j) {
                if((j+room+plan)%7==0)continue;
                const auto stripe=stop.shift({j*.668f,0,0});
                a.plaque(stripe,{0,0,0},.341f,.99f,stone(ink(0x777982)));
                a.plaque(stripe,{0,.362f*s,.003f},.351f,.041f,alloy(indigo));
            }
            a.plaque(stop,{0,.777f*s,.002f},6.31f,.094f,stone(traffic));
        }
        if(room==1 || room==4) {
            const auto grid=axis.shift({0,4.21f*s,.005f});
            for(int j=-3;j<=3;++j) {
                const auto bay=grid.shift({j*.922f,0,0});
                a.plaque(bay,{0,0,0},.847f,.552f,alloy(indigo));
                for(int l=-2;l<=2;++l)
                    a.bar(bay.shift({0,0,.004f}),{.139f*l-.048f,-.19f},{.139f*l+.048f,.19f},.071f,alloy(tileBlue));
            }
        }
    }
    if(room==4) {
        for(int j=0;j<6;++j) {
            const Frame sector=axis.roll(j*tau/6.f);
            a.arc(sector,7.29f,.391f,.047f,.821f,alloy(indigo),9);
            a.arc(sector.shift({0,0,.006f}),7.379f,.077f,.057f,.774f,alloy(traffic),9);
            a.arc(sector.shift({0,0,.008f}),7.166f,.051f,.51f,.271f,glow(floodLamp,.68f),5);
        }
    }
    if(room==0 || room==2) {
        // A last pair of working platform lamps. Offset the colour on the
        // shuttered side and let the wet open asphalt carry the light.
        for(float s:{-1.f,1.f}) {
            const auto light=f.shift({s*3.47f,-5.67f,.012f});
            const C hue=s>0?neonLilac:floodLamp;
            a.box(light,{0,0,.012f},{.232f,1.563f,.064f},alloy(indigo));
            for(int j=0;j<3;++j) {
                a.plaque(light,{0,.493f*(j-1),.049f},.101f,.421f,
                         j==1 && s>0?glass(tileBlue):glow(hue,1.79f));
            }
            a.spill(light,{0,0,.557f},hue,4.49f,3.71f);
        }
    }
    auto station=f.shift({-2.48f,-5.76f,.009f});
    mark(a,station,Theme::Rain,.637f,stone(tileBlue));
    a.number(station.shift({.791f,-.336f,0}),room==1?9:room+1,.746f,stone(traffic));
}

// A curved storm canopy with raised seams and a folded drip lip. Each rib
// gets an individual end instead of stretching one texture around the eave.
void canopy(Shop& a,const Frame& f,float w,float d,float arch,C paint,bool torn) {
    constexpr int bays=8;
    auto p=[&](int i,int j) {
        const float x=float(i)/bays-.5f,v=.25f*j;
        const float sag=.044f*(1.f-4.f*x*x);
        const float loose=torn && i==6 && j==4?.149f:0.f;
        return f.at({x*w,arch*(1.f-v*v)-sag-loose,(v-.5f)*d-.41f*loose});
    };
    for(int i=0;i<bays;++i) {
        for(int j=0;j<4;++j) {
            if(torn && i==5 && j==3)continue;
            auto v=p(i,j),u=p(i+1,j),b=p(i,j+1),c=p(i+1,j+1);
            const Mat coat=alloy(i==1 || i==7?tileBlue:tint(paint,i%2?.83f:1.f));
            a.geo.quad(v,b,c,u,coat);
            if(i%2==0)a.geo.tube(v,b,.024f,.024f,alloy(zinc),4,false);
        }
        const auto l=p(i,4),r=p(i+1,4);
        const V hem{0,-.139f,0};
        if(!(torn && i==5)) {
            a.geo.quad(l+hem,r+hem,r,l,alloy(indigo));
            a.geo.tube(l+hem,r+hem,.023f,.023f,i%4?glow(floodLamp,.94f):alloy(zinc),4,false);
        } else {
            a.geo.tri(p(i,3),r+hem,p(i+1,3),salvagers::fabric(paint));
        }
    }
}

void turnstile(Shop& a,const Frame& f) {
    a.hull(f,{0,.071f,0},{1.939f,.207f,.968f},.127f,alloy(indigo));
    for(float s:{-1.f,1.f}) {
        const auto post=f.shift({s*.569f,0,0});
        a.hull(post,{0,.491f,0},{.47f,.711f,.697f},.133f,alloy(s>0?tileBlue:raincoat));
        a.hull(post,{0,.838f,0},{.487f,.154f,.738f},.107f,alloy(tar));
        const auto cover=post.shift({0,.919f,0}).pitch(-quarter);
        a.plaque(cover,{0,-.171f,0},.282f,.113f,glow(s>0?floodLamp:neonLilac,1.51f));
        a.vents(cover.shift({0,.123f,0}),.28f,.207f,4);
    }
    a.rod(f,{-.39f,.571f,.191f},{.31f,.571f,.191f},.048f,alloy(zinc),7);
    a.rod(f,{-.25f,.571f,.191f},{-.08f,.571f,.191f},.057f,alloy(ferryPaint),7,false);
    a.spill(f,{.329f,.964f,.341f},floodLamp,3.17f,2.34f);
}

// A rescue boat winched onto the island. The bow rises, the stern is cut
// square for the outboard, and the ribs frame an open bilge between seats.
void skiff(Shop& a,const Frame& f,float w,float d,bool stripped) {
    a.hull(f,{0,.067f,0},{w-.054f,.201f,d-.044f},.193f,alloy(indigo));
    const float beam=std::min(.324f*d,.262f*w);
    constexpr Vec2 footprint[]={{-.397f,-.76f},{-.426f,.71f},{-.286f,1.f},{.173f,1.f},
                                {.37f,.59f},{.477f,0},{.37f,-.59f},{.173f,-1.f},{-.286f,-1.f}};
    V keel[9],gunwale[9],inner[9];
    for(int i=0;i<9;++i) {
        const auto c=footprint[i];
        const float rise=std::max(0.f,c.x-.21f);
        keel[i]=f.at({.837f*w*c.x,.207f+.44f*rise,.723f*beam*c.z});
        gunwale[i]=f.at({w*c.x,.679f+rise,beam*c.z});
        inner[i]=f.at({.91f*w*c.x,.667f+rise,.793f*beam*c.z});
    }
    for(int i=0;i<9;++i) {
        const int j=(i+1)%9;
        a.geo.quad(keel[i],keel[j],gunwale[j],gunwale[i],alloy(i==3 || i==6?porcelain:raincoat));
        a.geo.quad(gunwale[i],gunwale[j],inner[j],inner[i],alloy(ferryPaint));
        a.geo.quad(inner[i],inner[j],keel[j],keel[i],alloy(tileBlue));
        a.geo.tube(gunwale[i],gunwale[j],.041f,.041f,alloy(rubber),5,false);
    }
    a.hull(f,{-.041f*w,.273f,0},{.585f*w,.137f,beam*1.407f},.119f,alloy(tar));
    for(int i=-1;i<=(stripped?0:1);++i) {
        auto bench=f.shift({w*(.17f*i-.034f),.534f,0});
        a.box(bench,{0,0,0},{.264f,.079f,1.626f*beam},alloy(porcelain));
        a.box(bench,{0,.047f,0},{.201f,.031f,1.209f*beam},alloy(steelBlue));
    }
    const auto motor=f.shift({-.408f*w,.745f,0});
    a.hull(motor,{0,0,0},{.37f,.294f,.413f},.073f,alloy(indigo));
    a.vents(motor.shift({0,.151f,0}).pitch(-quarter),.249f,.284f,4);
    a.rod(motor,{0,0,0},{.384f,.192f,.197f},.039f,alloy(steel),5);
    const auto life=f.shift({-.112f*w,.71f,.206f*beam}).pitch(-1.26f).roll(.47f);
    lifeRing(a,life,.281f);
    a.lead(f,{-.371f*w,.638f,beam*.79f},{.263f*w,.781f,beam*.851f},.267f,.026f,alloy(bone),8);
    beacon(a,f.shift({-.071f*w,.267f,.449f*d}),.617f,floodLamp,false);
    a.spill(f,{-.071f*w,.331f,.491f*d},floodLamp,3.11f,1.87f);
}

// A drowned line car. Side glazing, luggage straps and a canted destination
// box tell the same story at both the small roadside and full platform scale.
void tram(Shop& a,const Frame& f,float w,float d,float h,int plan,bool platform) {
    const float rise=std::min(h-.137f,platform?2.17f+.285f*plan:1.37f);
    const float glassLine=.508f*rise;
    const C body=platform?tileBlue:raincoat;
    const float wheel=.389f*d;
    for(float s:{-1.f,1.f}) {
        const auto rail=f.shift({0,.206f,wheel*s});
        for(float x:{-.303f*w,.303f*w}) {
            a.rod(rail,{x,0,-.092f},{x,0,.092f},.226f,alloy(tar),9);
            a.rod(rail,{x,0,s*.091f},{x,0,s*.117f},.147f,alloy(steel),8);
        }
    }
    a.hull(f,{0,.5f*glassLine+.114f,0},{.951f*w,glassLine-.043f,.859f*d},.198f,alloy(body));
    a.hull(f,{-.021f*w,.722f*rise,0},{.831f*w,.424f*rise,.764f*d},.17f,glass(ink(0x192644),.036f));
    const int count=platform?6:3;
    for(int j=0;j<count;++j) {
        const float x=w*(.733f*((j+.5f)/count-.5f)-.021f);
        const Frame window=f.shift({x,.728f*rise,.383f*d});
        a.plaque(window,{},.631f*w/count,.292f*rise,
                 j==plan?glass(ink(0x996049),.398f):glass(ink(0x3a5476),.173f));
        a.plaque(window,{.339f*w/count,0,.011f},.061f,.399f*rise,alloy(steelBlue));
        if(j==plan || j==0) a.plaque(window,{0,.129f*rise,.012f},.553f*w/count,.033f,glow(heater,1.04f));
        if(platform)
            a.plaque(window,{.014f,-.359f*rise,.051f*d},.641f*w/count,.031f,alloy(porcelain));
    }
    a.hull(f,{-.021f*w,.936f*rise,0},{.859f*w,.124f,.823f*d},.187f,alloy(porcelain));
    const auto roof=f.shift({-.021f*w,.936f*rise+.066f,0});
    if(!platform) {
        a.box(roof,{0,.097f,0},{.463f,.186f,.543f},alloy(indigo));
        a.plaque(roof,{0,.193f,0},.341f,.039f,glow(floodLamp,1.57f));
        a.plaque(roof.pitch(-quarter),{0,0,.194f},.382f,.381f,glow(floodLamp,1.21f));
    } else {
        for(float s:{-1.f,1.f}) {
            auto condenser=roof.shift({s*.191f*w,.039f,0});
            a.hull(condenser,{0,0,0},{.31f*w,.172f,.519f*d},.09f,alloy(indigo));
            a.vents(condenser.shift({0,.09f,0}).pitch(-quarter),.251f*w,.421f*d,9,true);
        }
        const auto door=f.shift({-.212f*w,.529f*rise,.439f*d});
        a.box(door,{0,0,0},{.15f*w,.731f*rise,.097f},alloy(indigo));
        for(float s:{-1.f,1.f}) {
            a.plaque(door,{s*.036f*w,.147f*rise,.052f},.057f*w,.318f*rise,glass(sea,.21f));
            a.plaque(door,{s*.011f*w,-.099f*rise,.053f},.024f,.247f*rise,glow(ferryPaint,.872f));
        }
        lifeRing(a,f.shift({.237f*w,.34f*rise,.446f*d}),.255f);
    }
    const auto front=f.shift({.473f*w,.397f*rise,0}).yawed(quarter);
    for(float s:{-1.f,1.f})a.plaque(front,{s*.238f*d,0,.017f},.279f,.089f,
                                    s<0 && plan==2?glass(cavity):glow(heater,1.99f));
    a.spill(front,{0,.126f,.289f},heater,4.3f,3.33f);
}

// A hanging route board, glass ticket machines and the half-lowered storm
// shutters of the market stalls. Their plexiglass is brightest at the eave.
void stall(Shop& a,const Frame& f,float w,float d,float h,int plan,bool market) {
    const float top=std::min(h*.773f,market?2.51f+.33f*plan:2.21f);
    const C paint=plan==2?plum:plan==1?raincoat:tileBlue;
    const C lamp=plan==2?magenta:plan==1?heater:floodLamp;
    const Frame back=f.shift({0,0,-.158f*d});
    a.hull(back,{0,.49f*top,0},{.882f*w,top,.516f*d},.11f,alloy(indigo));
    const auto window=back.shift({0,.571f*top,.264f*d});
    const int count=w>3.2f?4:3;
    for(int j=0;j<count;++j) {
        const float x=.778f*w*((j+.5f)/count-.5f);
        const auto pane=window.shift({x,0,0});
        a.plaque(pane,{},.73f*w/count,.61f*top,glass(ink(0x26385b),.047f));
        for(int i=-1;i<=1;++i) {
            const Frame shelf=pane.shift({0,.172f*i*top,.011f});
            a.plaque(shelf,{0,-.063f*top,0},.708f*w/count,.039f,alloy(zinc));
            for(int k=-1;k<=1;++k) {
                if((k+2*i+j+plan)%5==0)continue;
                const float height=(.069f+.018f*(k+i+2))*top;
                const C item=k?j%2?tileBlue:raincoat:porcelain;
                a.plaque(shelf,{.198f*w*k/count,-.058f*top+.5f*height,.004f},.124f*w/count,height,
                         glass(item,.14f));
            }
        }
        const int shutter=j==plan?5:1;
        for(int i=0;i<shutter;++i)
            a.plaque(pane,{0,top*(.298f-.067f*i),.031f},.734f*w/count,.056f*top,alloy(i==4?paint:steelBlue));
    }
    const auto counter=f.shift({0,.281f*top,.181f*d});
    a.hull(counter,{0,0,0},{.891f*w,.149f,.377f*d},.073f,alloy(paint));
    a.box(counter,{0,-.089f,.186f*d},{.777f*w,.047f,.032f},glow(lamp,.823f));
    for(float s:{-1.f,1.f}) {
        a.rod(f,{s*.427f*w,.119f,.342f*d},{s*.427f*w,top,.342f*d},.059f,alloy(zinc),6);
        a.rod(f,{s*.427f*w,.29f,.342f*d},{s*.427f*w,.49f,.342f*d},.066f,alloy(raincoat),6,false);
    }
    canopy(a,f.shift({0,top,0}),.942f*w,.889f*d,.211f+.079f*plan,paint,plan==2);
    if(market) {
        auto board=f.shift({.086f*w,top+.401f,-.067f*d}).pitch(-.24f);
        a.hull(board,{0,0,0},{.698f*w,.681f,.167f},.06f,alloy(indigo));
        mark(a,board.shift({-.226f*w,0,.093f}),Theme::Rain,.276f,glow(lamp,2.18f));
        for(int j=0;j<3;++j) {
            auto sign=board.shift({(-.079f+.136f*j)*w,0,.097f});
            a.line(sign,{{-.141f,-.187f},{.083f,-.187f},{.166f,.052f},{-.073f,.052f},{-.114f,.223f}},
                   .058f,glow(j==1?neonLilac:floodLamp,1.44f));
        }
    }
    a.spill(window,{0,.149f,.486f*d},lamp,4.49f,3.81f);
}

// Rain Gate and Sluice Nine share an emergency lift. At the entrance the
// central panel is a departure board. Downstream it seals the overflow gate.
void sluice(Shop& a,const Frame& f,float w,float d,float h,int plan,bool gate) {
    const float top=std::min(h,gate?4.41f:5.12f)*(.71f+.079f*plan);
    const auto wall=f.shift({0,0,-.138f*d});
    a.hull(wall,{0,.41f*top,0},{.878f*w,.793f*top,.528f*d},.188f,alloy(indigo));
    const Frame screen=wall.shift({0,.476f*top,.271f*d});
    a.plaque(screen,{},.678f*w,.583f*top,glass(ink(0x0f182a)));
    if(gate) {
        const auto board=screen.shift({-.194f*w,.027f*top,.012f});
        mark(a,board,Theme::Rain,.121f*w,glow(floodLamp,2.36f));
        a.bar(board.shift({0,0,.01f}),{-.39f,-.559f},{.39f,-.559f},.066f,glow(neonLilac,1.32f));
        for(int i=-2;i<=2;++i) {
            const auto row=screen.shift({.094f*w,i*.084f*top,.015f});
            a.plaque(row,{0,0,0},.313f*w,.062f*top,glass(tileBlue,.097f));
            for(int j=-2;j<=1;++j)
                a.plaque(row,{.062f*w*j,0,.004f},w*(.036f+.008f*(j%2)),.023f*top,
                         i==plan-1?glow(ferryPaint,1.37f):alloy(zinc));
            a.plaque(row,{.116f*w,0,.006f},.057f*w,.037f*top,
                     i>0?glow(floodLamp,.9f):glow(magenta,.92f));
        }
        canopy(a,f.shift({0,.868f*top,0}),.961f*w,.927f*d,.418f,tileBlue,plan==2);
        turnstile(a,f.shift({0,0,.301f*d}));
    } else {
        for(int j=-3;j<=3;++j) {
            auto slat=screen.shift({0,j*.076f*top,.059f}).pitch(-.29f);
            a.box(slat,{0,0,0},{.659f*w,.063f*top,.098f},alloy(j==1?raincoat:tileBlue));
            a.plaque(slat,{0,.019f*top,.052f},.637f*w,.023f,alloy(zinc));
        }
        const auto lock=screen.shift({0,-.041f,.23f});
        a.rod(lock,{0,0,-.139f},{0,0,.052f},.427f,alloy(indigo),12);
        a.arc(lock.shift({0,0,.061f}),.36f,.056f,0,tau,glow(floodLamp,1.24f),20);
        a.number(lock.shift({-.119f,-.19f,.072f}),9,.389f,glow(heater,1.74f));
        for(float s:{-1.f,1.f})
            a.rod(screen,{s*.26f*w,-.261f*top,.12f},{s*.26f*w,.363f*top,.12f},.065f,alloy(zinc),6);
    }
    for(float s:{-1.f,1.f}) {
        const float y=top*(s<0?.951f:1.f);
        const auto tower=f.shift({s*.395f*w,0,.053f*d});
        a.hull(tower,{0,.5f*y,0},{.148f*w,y,.54f*d},.113f,alloy(tileBlue));
        const auto scale=tower.shift({0,.54f*y,.274f*d});
        a.plaque(scale,{},.094f*w,.684f*y,alloy(tar));
        for(int j=-5;j<=5;++j) {
            const int level=plan+1;
            a.plaque(scale,{-.009f*w,j*y*.056f,.006f},j%3?.033f*w:.06f*w,.021f*y,
                     j>level?alloy(steel):glow(j==level?heater:floodLamp,1.26f));
        }
        a.box(tower,{0,y,0},{.173f*w,.149f,.57f*d},alloy(raincoat));
        if(!gate) {
            a.rod(tower,{0,y+.057f,0},{0,y+.221f,0},.209f,alloy(indigo),8);
            a.rod(tower,{0,y+.221f,0},{0,y+.288f,0},.181f,glow(neonLilac,1.39f),8);
        }
        if(s>0)lifeRing(a,tower.shift({0,.497f,.293f*d}),.216f);
    }
    if(!gate) {
        a.box(wall,{0,.859f*top,0},{.871f*w,.299f,.368f*d},alloy(raincoat));
        a.slash(wall.shift({0,.859f*top,.187f*d}),.557f*w,.173f,8,traffic);
        loop(a,wall,{-.336f*w,top*.906f,.249f*d},{.331f*w,top*.921f,.249f*d},.431f,steel);
    }
    a.spill(screen,{0,.063f,.742f},floodLamp,5.46f,4.22f);
}

// The Cistern. The exposed drain rotor curves continuously between two
// annuli. An open wedge and collapsed vanes reveal a second, deeper lining.
void cistern(Shop& a,const Frame& f,float w,float d,float h,int plan) {
    const float r=std::min({w*.292f,d*.444f,h*.408f});
    const float y=std::min(h-1.09f*r,(1.19f+.16f*plan)*r+.512f);
    const Frame rotor=f.shift({0,y,0}).pitch(-.49f-.127f*plan);
    a.hull(f,{0,.348f,0},{.787f*w,.538f,.783f*d},.29f,alloy(indigo));
    a.rod(f,{0,.134f,-.211f*d},{0,y,-.07f*d},.473f*r,alloy(tileBlue),9);
    a.cone(rotor,{0,0,-.411f*r},{0,0,-.036f*r},.791f*r,r,alloy(tileBlue),24);
    a.disc(rotor,r,glass(ink(0x0d182a)),32);
    a.arc(rotor.shift({0,0,.009f}),r*.799f,r*.092f,0,tau,glow(floodLamp,.814f),36);
    for(int i=0;i<11;++i) {
        auto vane=rotor.roll(i*tau/11.f+.226f*plan);
        if(i==plan+1)continue;
        auto point=[&](int j,float angle) {
            const float t=j/4.f;
            const Vec2 radial=dir(angle+.717f*t*t)*(.18f+.664f*t);
            return vane.at({r*radial.x,r*radial.z,r*(.044f+.107f*angle+.054f*t)});
        };
        for(int j=0;j<4;++j) {
            if(i==plan+2 && j>1)continue;
            a.geo.quad(point(j,0),point(j+1,0),point(j+1,.354f),point(j,.354f),
                       alloy(indigo),alloy(tileBlue),alloy(zinc),alloy(steelBlue));
            a.geo.tube(point(j,.354f),point(j+1,.354f),.013f*r,.013f*r,
                       i%3?alloy(zinc):glow(neonLilac,1.14f),4,false);
        }
    }
    a.cone(rotor,{0,0,.031f},{0,0,.241f*r},.273f*r,.18f*r,alloy(raincoat),12);
    const auto eye=rotor.shift({0,0,.245f*r});
    a.disc(eye,.167f*r,glass(cavity),12);
    mark(a,eye.shift({0,0,.011f}),Theme::Rain,.139f*r,glow(floodLamp,2.34f));
    rim(a,rotor.shift({0,0,.131f*r}),r*.942f,12,raincoat,floodLamp);
    for(float s:{-1.f,1.f}) {
        const float x=.393f*w*s;
        const float height=std::min(h-.17f,y+(s<0?.717f:.389f)*r);
        auto line=f.shift({x,0,-.141f*d});
        a.rod(line,{0,.154f,0},{0,height,0},.077f*w,alloy(indigo),11);
        for(int j=0;j<4;++j) {
            float level=(.207f*j+.211f)*height;
            a.rod(line,{0,level,0},{0,level+.096f,0},.087f*w,alloy(j==2?raincoat:steel),11);
        }
        a.rod(line,{0,height,0},{0,height+.099f,0},.081f*w,glow(neonLilac,1.31f),11,false);
        a.rod(line,{0,height+.099f,0},{0,height+.137f,0},.087f*w,alloy(tileBlue),11);
        a.rod(line,{0,.298f*height,0},{0,.298f*height,.418f*d},.246f,alloy(raincoat),8);
        a.rod(line,{0,.298f*height,.418f*d},{0,.142f,.418f*d},.246f,alloy(indigo),8);
    }
    a.spill(eye,{0,0,.551f},floodLamp,6.31f,4.62f);
    a.spill(f,{-.39f*w,.728f,.314f*d},neonLilac,4.71f,2.99f);
}

void object(Shop& a,const Frame& f,const Prop& p,float w,float d,float h,int room,bool landmark,int plan) {
    a.hull(f,{0,.061f,0},{w-.041f,.189f,d-.044f},.173f,alloy(indigo));
    if(landmark) {
        if(room<2)sluice(a,f,w,d,h,plan,room==0);
        else if(room==2)stall(a,f,w,d,h,plan,true);
        else if(room==3)tram(a,f,w,d,h,plan,true);
        else cistern(a,f,w,d,h,plan);
        return;
    }
    if(p.kind==PropKind::Kiosk || p.kind==PropKind::Overpass) {
        stall(a,f,w,d,h,(plan+int(p.seed%3u))%3,p.kind==PropKind::Overpass && h>1.88f);
    } else if(p.kind==PropKind::Vehicle) {
        tram(a,f,w,d,h,plan,false);
    } else if(p.kind==PropKind::Pylon) {
        // A pole on the drowned platform still displays an evacuation
        // beacon above the last measured high-water level.
        const float top=std::min(3.72f,h-.079f);
        const auto column=towardsCamera(p.center);
        a.cone(column,{0,.061f,0},{0,top,0},.447f,.211f,alloy(tileBlue),8);
        for(int j=0;j<4;++j) {
            const float y=(.203f+.137f*j)*top;
            a.rod(column,{0,y,0},{0,y+.071f,0},.434f-.039f*j,alloy(j==3?raincoat:steelBlue),8,false);
        }
        const Frame board=column.shift({0,.741f*top,.226f}).pitch(-.41f);
        const float size=std::min(.913f,.451f*top);
        a.hull(board,{0,0,0},{1.241f*size,size,.219f},.079f,alloy(indigo));
        mark(a,board.shift({0,0,.114f}),Theme::Rain,.413f*size,glow(neonLilac,2.14f));
        if(top>1.71f)lifeRing(a,column.shift({0,.581f,.448f}),.319f);
        a.spill(board,{0,0,.432f},neonLilac,3.91f,3.21f);
    } else {
        // A stack of evacuation lockers, one padlock torn away, a life
        // jacket and a loose strap left across the lid.
        for(int j=-1;j<=1;++j) {
            const float y=.49f+.17f*((j+plan+1)%3);
            auto bin=f.shift({j*.291f*w,.166f,-.071f*d}).yawed(.08f*j);
            a.hull(bin,{0,.5f*y,0},{.273f*w,y,.597f*d},.081f,alloy(j?tileBlue:raincoat));
            a.hull(bin,{0,y,0},{.287f*w,.093f,.623f*d},.071f,alloy(indigo));
            a.box(bin,{0,.769f*y,.306f*d},{.193f,.14f,.067f},alloy(zinc));
            if(j+1==plan)lifeRing(a,bin.shift({0,y+.059f,0}).pitch(-quarter),.247f);
            else a.slash(bin.shift({0,y+.056f,0}).pitch(-quarter),.211f*w,.146f,5,traffic);
        }
        salvagers::bedroll(a,f.shift({-.19f*w,.311f,.36f*d}),.139f,salvagers::aramid);
        a.lead(f,{-.174f*w,.823f,.192f*d},{.31f*w,.41f,.386f*d},.284f,.023f,alloy(bone));
    }
}

void horizon(Shop& a,const Frame& f,float w,float h) {
    // Sunken tenements emerge at different floors. A few strips of lit
    // windows survive on the wet facade, above a dark drowned shop floor.
    const int plan=a.n.index(3);
    const C paint=plan==0?indigo:plan==1?tileBlue:ink(0x39314b);
    const C lamp=plan==0?floodLamp:plan==1?heater:neonLilac;
    const float top=.862f*h;
    a.hull(f,{0,top*.5f-.189f,0},{w*.913f,top+.379f,.677f*w},.217f,alloy(paint));
    const int floors=std::clamp(int(top/1.14f),1,6);
    for(int j=0;j<floors;++j) {
        const float level=top*(j+.56f)/floors;
        const auto row=f.shift({0,level,.342f*w});
        a.plaque(row,{},.761f*w,.497f,glass(cavity));
        for(int k=-2;k<=2;++k) {
            const bool lit=a.n.rolls(.38f);
            a.plaque(row,{k*.143f*w,0,.009f},w*.113f,.347f,
                     lit?glass(lamp,.37f):glass(ink(0x304264),.051f));
            if(lit && k%2)a.plaque(row,{k*.143f*w,.133f,.017f},w*.111f,.036f,glow(lamp,.96f));
        }
        if(j%2==plan%2)a.box(row,{0,.281f,.049f},{.873f*w,.104f,.211f},alloy(steelBlue));
    }
    a.hull(f,{0,top,0},{.971f*w,.199f,.721f*w},.131f,alloy(steelBlue));
    if(plan==1) {
        a.box(f,{.144f*w,top+.068f*h,-.071f*w},{.432f*w,.129f*h,.419f*w},alloy(indigo));
        a.vents(f.shift({.144f*w,top+.134f*h,-.071f*w}).pitch(-quarter),.317f*w,.286f*w,5);
    } else {
        const auto sign=f.shift({-.33f*w,top*.632f,.397f*w});
        a.hull(sign,{0,0,0},{.209f*w,.568f*top,.151f},.052f,alloy(indigo));
        a.plaque(sign,{-.077f*w,0,.079f},.038f,.499f*top,glow(lamp,1.16f));
        for(int i=-1;i<=1;++i) {
            const auto cell=sign.shift({.017f*w,i*.164f*top,.086f});
            const float r=std::min(.065f*w,.071f*top);
            mark(a,cell,Theme::Rain,r,glow(i?lamp:magenta,1.17f));
        }
    }
}
} // namespace flood
