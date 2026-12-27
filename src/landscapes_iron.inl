// Iron Wake. Salvage tongs, stripped engine housings, furnace trenches
// and the skeletons of walking haulers abandoned at the shipbreaking line.
namespace iron {
constexpr C oxide=ink(0x783e31), oxideHigh=ink(0xca5c31), enamel=ink(0xa69978);
constexpr C lime=ink(0xafa840), coal=ink(0x281f20), torch=ink(0xff9e41);

void cleats(Shop& a,const Frame& q,float sign,int joint) {
    for(float s:{-1.f,1.f}) {
        for(int j=0;j<3;++j) {
            float y=j*.327f-.337f;
            a.bar(q.shift({0,0,.008f}),{0,y-.061f},{s*.176f,y+.073f},.083f,alloy(steelBlue));
        }
    }
    if(joint%3==1) {
        a.plaque(q,{sign*.489f,0,.003f},.14f,.79f,alloy(lime));
        a.plaque(q,{0,.242f,.011f},.65f,.197f,alloy(tar));
        a.plaque(q,{0,.229f,.012f},.52f,.04f,glow(acid,.61f));
    }
}

void track(Shop& a,const Frame& q,float sign,int joint) {
    a.plaque(q,{0,0,0},.64f,.999f,alloy(coal));
    a.plaque(q,{0,0,.002f},.459f,.996f,alloy(welding));
    for(float s:{-1.f,1.f})a.plaque(q,{s*.227f,0,.005f},.053f,.998f,alloy(zinc));
    cleats(a,q,sign,joint);
}

void deck(Shop& a,const Frame& f,int x,int z,Tile k) {
    if(k==Tile::Sand) {
        if(a.n.rolls(.048f))fracture(a,f);
        return;
    }
    auto q=f.pitch(-quarter);
    if(z%4==0) {
        a.plaque(q,{0,.461f,.003f},.998f,.086f,alloy(tar));
        a.plaque(q,{0,.419f,.005f},.991f,.023f,alloy(rust));
        a.plaque(q,{0,.497f,.006f},.991f,.021f,alloy(zinc));
    }
    if(x%3==0) {
        a.plaque(q,{-.435f,0,.003f},.115f,.995f,alloy(coal));
        a.plaque(q,{-.41f,0,.006f},.039f,.98f,alloy(steel));
        if(z%2==0) {
            a.plaque(q,{-.437f,.131f,.007f},.231f,.337f,alloy(oxide));
            a.plaque(q,{-.437f,.13f,.012f},.13f,.078f,alloy(zinc));
        }
    }
    if(a.n.rolls(.063f)) {
        auto g=q.roll(a.n.range(-.58f,.25f));
        float len=a.n.range(.49f,1.09f);
        for(int j=0;j<4;++j) {
            float y=j*.061f;
            a.bar(g.shift({0,0,.008f}),{-.46f*len,y},{(.5f-.071f*j)*len,y-.071f},
                  .031f,alloy(j%2?oxide:coal));
        }
    }
    if(a.n.rolls(.097f)) {
        Frame g=f.shift({a.n.range(-.25f,.26f),0,a.n.range(-.23f,.21f)});
        spillScrap(a,g,.41f,.35f,4);
    }
}

void shore(Shop& a,const Frame& f,const Map& m,int x,int z,float y,float distance) {
    if(distance>8.2f)return;
    bool front=false;
    constexpr int neighbors[][2]={{0,1},{1,0},{0,-1},{-1,0}};
    for(int i=0;i<4;++i) {
        if(!isFloor(m.tile(x+neighbors[i][0],z+neighbors[i][1])))continue;
        front=true;
        Frame q=f.yawed(i*quarter);
        a.box(q,{0,.063f,.397f},{.99f,.236f,.171f},alloy(oxide));
        a.plaque(q.pitch(-quarter),{0,-.416f,.197f},.957f,.113f,alloy(graphite));
        if(a.n.rolls(.183f)) {
            a.slash(q.shift({0,.26f,.209f}).pitch(-.76f),.87f,.269f,4,lime);
            a.box(q,{0,.228f,.26f},{.888f,.127f,.243f},alloy(steelBlue));
        }
        if(a.n.rolls(.103f)) {
            a.box(q,{0,.291f,.437f},{.561f,.224f,.16f},alloy(oxideHigh));
            a.box(q,{0,.398f,.478f},{.412f,.091f,.107f},glow(acid,1.63f));
            if(a.n.rolls(.43f))a.spill(q,{0,.61f,.48f},acid,2.84f,2.18f);
        }
    }
    auto g=f.shift({0,y+.013f,0}).yawed(a.n.u()*tau);
    const float heap=grainAt(x*.149f,z*.149f,m.seed^0xb5c4u);
    if(front && heap<.38f) {
        sheet(a,g.roll(.27f),.81f,.56f,heap<.25f?steelBlue:oxide);
    } else if(front || a.n.rolls(heap>.56f?.139f:.039f)) {
        // Broken plating above smaller e-waste. Vary stack heights to
        // interrupt the sharp outline of the collision grid.
        float r=a.n.range(.217f,.48f);
        float rise=a.n.range(.17f,.461f);
        spall(a,g.shift({0,.023f,0}),r*2,r*1.71f,rise,tint(oxide,a.n.range(.54f,.92f)),false);
        spillScrap(a,g,r*1.85f,r*1.47f,3);
        if(a.n.rolls(.42f)) {
            Frame hood=g.shift({0,rise*.741f,0}).roll(a.n.range(-.52f,.62f)).pitch(a.n.range(-.47f,.71f));
            sheet(a,hood,r*2.31f,1.7f*r,a.n.rolls(.57f)?oxideHigh:steelBlue);
        } else if(a.n.rolls(.53f)) {
            // A steering joint or terminal with its open side turned up.
            auto joint=g.shift({0,rise*.671f,0}).roll(.32f).pitch(-.981f);
            a.rod(joint,{0,0,-.19f},{0,0,.061f},r*.768f,alloy(rubber),9);
            a.disc(joint.shift({0,0,.083f}),r*.486f,alloy(steel),9);
            a.disc(joint.shift({0,0,.091f}),r*.33f,alloy(coal),8);
        } else if(a.n.rolls(.33f)) {
            auto chip=g.shift({0,rise*.794f,0}).roll(.61f).pitch(-1.17f);
            a.box(chip,{0,0,0},{.526f,.367f,.053f},alloy(kelp));
            for(int j=-1;j<=1;++j)
                a.plaque(chip,{.138f*j,0,.03f},.08f,.206f,alloy(tar));
            a.plaque(chip,{0,-.158f,.036f},.389f,.043f,alloy(brass));
        }
    }
}

void court(Shop& a,const Frame& f,int room,int plan) {
    const auto base=f.roll((room==2?quarter:room==3?-.438f:0.f)+(plan==1?.486f:plan==2?-.271f:0.f));
    float offset=room==4?5.91f:room==3?3.381f:4.57f;
    for(float sign:{-1.f,1.f}) {
        const float gauge=room==4?offset:plan==2?3.36f+.651f*sign:offset;
        auto q=base.shift({sign*gauge,0,0});
        for(int k=-5;k<=5;++k) {
            auto g=q.shift({0,float(k),0});
            track(a,g,sign,k+5);
            if(plan==2 && std::abs(k)<4) {
                // Casting bed. Heavy teeth interlock on the *outside* of
                // the running rails. Nothing raised interrupts the lane.
                auto jaw=g.shift({sign*.406f,0,.005f});
                const float x=sign*(k%2?.879f:1.416f);
                a.geo.quad(jaw.at({0,-.41f,0}),jaw.at({x,-.21f,0}),jaw.at({x,.24f,0}),
                           jaw.at({0,.41f,0}),alloy(k%2?coal:welding));
                a.bar(jaw.shift({0,0,.004f}),{.14f*x,-.283f},{.91f*x,-.182f},.046f,alloy(oxideHigh));
                a.plaque(jaw,{.895f*x,0,.004f},.093f,.327f,alloy(lime));
            }
            if(plan==1 && std::abs(k)<4 && k%2==0) {
                auto lock=g.shift({-.61f*sign,0,.007f});
                a.plaque(lock,{0,0,0},.53f,.557f,alloy(graphite));
                a.slash(lock.shift({0,0,.003f}),.463f,.442f,4,oxideHigh);
            }
            if(k%4==1) {
                a.slash(g.shift({sign*.741f,0,.012f}).roll(quarter),.913f,.42f,4,lime);
                a.plaque(g,{0,.036f,.014f},.37f,.062f,glow(acid,.71f));
            }
        }
        for(int k=-3;k<=3;++k) {
            const auto bay=base.shift({k*.827f,sign*4.68f,.004f});
            a.plaque(bay,{0,0,0},.779f,.093f,alloy(tint(enamel,.75f)));
            if(k%2==0)a.plaque(bay,{0,-.21f*sign,0},.081f,.381f,alloy(lime));
        }
        a.line(base.shift({sign*2.88f,-4.18f,.004f}),{{0,.66f},{0,0},{-.763f*sign,0}},.143f,alloy(oxideHigh));
    }
    if(room==1||room==4) {
        float r=room==4?5.07f:3.21f;
        for(int j=0;j<18;++j) {
            Frame ring=f.roll(tau*j/18.f);
            a.arc(ring,r,.328f,0,.336f,alloy(coal),4);
            a.arc(ring.shift({0,0,.004f}),r-.059f,.062f,.028f,.252f,alloy(oxide),4);
            a.plaque(ring,{r,0,.005f},.621f,.17f,alloy(welding));
            if(j%3==0)a.plaque(ring,{r-.031f,0,.008f},.252f,.041f,glow(torch,.641f));
        }
    } else {
        skid(a,base.shift({-1.8f,.6f,.004f}).roll(-1.3f),3.37f,-.77f,1.17f);
    }
    auto q=base.shift({-1.52f,-3.37f,.006f});
    a.number(q,0,1.09f,alloy(tint(enamel,.681f)));
    a.number(q.shift({.78f,0,0}),room+1,1.09f,alloy(tint(enamel,.681f)));
    a.slash(q.shift({2.297f,.2f,0}),1.391f,.197f,5,lime);
    a.bar(q,{1.67f,.543f},{2.422f,.543f},.072f,alloy(oxideHigh));
    mark(a,q.shift({2.763f,.783f,0}),Theme::Graveyard,.283f,alloy(enamel));
}

void hinge(Shop& a,const Frame& f,float r,C c) {
    a.rod(f,{0,0,-.084f},{0,0,.036f},r,alloy(coal),9);
    a.disc(f.shift({0,0,.043f}),r*.8f,alloy(c),9);
    a.disc(f.shift({0,0,.051f}),r*.36f,alloy(steelBlue),6);
    for(int j=0;j<5;++j)a.plaque(f.roll(j*tau/5),{r*.59f,0,.068f},.026f,.024f,alloy(zinc));
}

// A stripped walking hauler, collapsed along the length of the lot. The
// dorsal rail survives and the ribs still carry hydraulic rams and cabling.
void ribs(Shop& a,const Frame& f,float w,float d,float h,int count,bool broken) {
    const float span=.41f*d;
    a.hull(f,{0,.148f,0},{.973f*w,.281f,d*.863f},.16f,alloy(welding));
    a.rod(f,{-.45f*w,.327f,0},{.46f*w,.327f,0},.113f,alloy(steel),8);
    for(float s:{-1.f,1.f})a.rod(f,{-.43f*w,.264f,s*.249f},{.43f*w,.264f,s*.249f},.079f,alloy(oxideHigh));
    for(int j=0;j<count;++j) {
        const float step=float(j)/float(count-1);
        const float x=w*(step-.5f)*.824f;
        const float up=h*(.682f+.221f*std::sin(step*3.14f));
        const float padW=.639f*w/float(count);
        auto q=f.shift({x,0,0}).yawed(.231f*(.5f-step));
        a.hull(q,{0,.346f,0},{padW*.721f,.301f,d*.7f},.051f,alloy(graphite));
        for(float s:{-1.f,1.f}) {
            const bool cut=broken&&((j==1&&s<0)||(j==count-1&&s>0));
            const float height=cut?up*.391f:up;
            const float tilt=s*(.22f+.136f*step);
            const auto rib=q.shift({0,.236f,s*span*.69f}).pitch(tilt);
            a.box(rib,{0,.382f*height,0},{padW,.764f*height,.211f},alloy(j%2?oxide:steelBlue));
            a.box(rib,{0,.382f*height,.117f*s},{.54f*padW,.64f*height,.043f},alloy(j==2?oxideHigh:enamel));
            a.rod(rib,{-.33f*padW,.07f,-.197f*s},{-.33f*padW,.692f*height,-.197f*s},.039f,alloy(zinc),5);
            if(cut) {
                for(int k=0;k<3;++k)a.rod(rib,{float(k-1)*.073f,height*.72f,0},
                    {float(k-1)*.109f,height*.86f+.117f,.072f*s},.018f,alloy(rust),4);
                continue;
            }
            const auto tip=rib.shift({0,.701f*height,0}).pitch(-s*.966f);
            a.hull(tip,{0,.184f*height,0},{.77f*padW,.361f*height,.192f},.053f,alloy(steel));
            a.box(tip,{0,.357f*height,0},{.643f*padW,.064f,.151f},glow(j%3?torch:acid,.77f));
            if(s>0)hinge(a,rib.shift({0,.674f*height,.128f}),std::min(.169f,.367f*padW),oxideHigh);
        }
    }
    if(count>3) loop(a,f,{-.39f*w,.753f*h,.38f*d},{.326f*w,.802f*h,.371f*d},h*.44f,oxideHigh);
    beacon(a,f.shift({.076f*w,.319f,d*.42f}),w*.241f,cutBlue);
    a.spill(f,{0,.584f,.48f*d},cutBlue,3.47f,3.36f);
}

// A two-finger shear hangs from the travelling block. All cable spans sit
// within the stand. The jaw tips lead toward the dismantled engine below.
void crane(Shop& a,const Frame& f,float w,float h,bool loaded,bool magnet=false) {
    const float x=.39f*w;
    const float top=h*.87f;
    for(float s:{-1.f,1.f}) {
        auto leg=f.shift({s*x,0,0});
        a.hull(leg,{0,.17f,0},{.731f,.349f,.89f},.16f,alloy(coal));
        for(float z:{-.27f,.27f})
            a.rod(leg,{s*.169f,.215f,z},{0,top,z*.48f},.086f,alloy(oxideHigh),5);
        for(int j=0;j<4;++j) {
            auto brace=leg.shift({0,j*top*.231f,.118f});
            a.box(brace,{0,.111f*top,0},{.14f,.22f*top,.124f},alloy(j%2?welding:oxide));
            a.box(brace,{0,.219f*top,0},{.256f,.051f,.332f},alloy(enamel));
        }
    }
    auto beam=f.shift({0,top,0});
    for(float y:{-.157f,.157f})a.box(beam,{0,y,0},{w,.093f,.447f},alloy(oxideHigh));
    for(int j=0;j<12;++j) {
        const float x0=w*(j/12.f-.5f),x1=w*((j+1)/12.f-.5f);
        const float y0=j%2?.15f:-.15f;
        a.rod(beam,{x0,y0,.139f},{x1,-y0,.139f},.043f,alloy(steel),4,false);
    }
    float offset=w*(magnet?.037f:loaded?-.089f:.19f);
    auto block=beam.shift({offset,-.079f,0});
    a.hull(block,{0,0,0},{.94f,.54f,.611f},.07f,alloy(oxideHigh));
    a.slash(block.shift({0,0,.312f}),.778f,.36f,5,acid);
    loop(a,beam,{-x,.11f,.21f},{offset,0,.25f},h*.24f,brass);
    const float drop=h*(loaded?.263f:.419f);
    for(float s:{-1.f,1.f}) {
        if(magnet) {
            a.rod(block,{s*.124f,-.104f,0},{s*.386f,-drop,0},.033f,alloy(zinc),5,false);
            continue;
        }
        a.rod(block,{s*.16f,0,0},{s*.15f,-drop,.017f},.023f,alloy(zinc),4);
        auto jaw=block.shift({0,-drop,0});
        a.rod(jaw,{s*.144f,0,0},{s*.326f,-.361f,0},.073f,alloy(rust),6);
        a.cone(jaw,{s*.326f,-.361f,0},{s*.119f,-.651f,0},.074f,.017f,alloy(enamel),6);
    }
    if(magnet) {
        auto bell=block.shift({0,-drop,0});
        a.cone(bell,{0,.063f,0},{0,-.42f,0},.461f,.81f,alloy(oxide),12);
        for(int j=0;j<6;++j) {
            float y=-.394f-.041f*j;
            a.rod(bell,{0,y,0},{0,y-.038f,0},.773f,alloy(j%2?brass:oxideHigh),12,false);
        }
        a.rod(bell,{0,-.64f,0},{0,-.821f,0},.822f,alloy(steelBlue),12);
        for(int j=0;j<9;++j) {
            auto tooth=bell.yawed(j*tau/9.f);
            a.box(tooth,{0,-.819f,.641f},{.306f,.253f,.242f},alloy(enamel));
            a.plaque(tooth,{0,-.833f,.771f},.233f,.054f,glow(cutBlue,1.47f));
        }
    } else hinge(a,block.shift({0,-drop,.111f}),.19f,enamel);
    beacon(a,beam.shift({-x,0,.246f}),.47f,torch);
    beacon(a,beam.shift({x,0,.246f}),.47f,acid);
    a.spill(beam,{x,-.247f,.623f},acid,4.65f,4.31f);
}

void engine(Shop& a,const Frame& f,float r,bool active) {
    // Layered transmission with an eccentric pulley and a torn air intake.
    a.rod(f,{0,0,-.43f*r},{0,0,.024f},.961f*r,alloy(oxide),12);
    a.rod(f,{0,0,.025f},{0,0,.043f},.89f*r,alloy(coal),18);
    rim(a,f.shift({0,0,.057f}),.903f*r,12,enamel,acid);
    for(int j=0;j<10;++j) {
        auto q=f.roll(j*tau/10);
        a.box(q,{r*.573f,0,.093f},{.476f*r,.176f*r,.155f},alloy(j==3?vermilion:steel));
        a.box(q,{r*.793f,0,.113f},{.121f*r,.133f*r,.179f},alloy(brass));
        if(j%2==0)a.plaque(q,{r*.573f,0,.176f},r*.295f,.046f,glow(active?cutBlue:torch,.79f));
    }
    a.rod(f,{0,0,.071f},{0,0,.182f},r*.39f,alloy(steelBlue),10);
    a.rod(f,{0,0,.183f},{0,0,.194f},r*.316f,glow(active?cutBlue:torch,2.16f),12);
    a.rod(f,{0,0,.196f},{0,0,.247f},r*.246f,alloy(cavity),12);
    a.slash(f.shift({0,0,.251f}),r*.294f,.131f,3,lime);
}

// The old tug has no cab glass, only a visor, a hydraulic cage and one
// surviving headlight. Its chain track has two dissimilar bogie sizes.
void tug(Shop& a,const Frame& f,float w,float d,float h,bool dead) {
    float y=std::min(h*.5f,.701f);
    a.hull(f,{0,y*.64f,0},{w*.913f,y,d*.813f},.158f,alloy(dead?oxide:steelBlue));
    for(float s:{-1.f,1.f}) {
        auto axis=f.shift({0,.34f,d*.406f*s}).yawed(s>0?0.f:2*quarter);
        a.hull(axis,{0,0,0},{.936f*w,.581f,.247f},.112f,alloy(rubber));
        for(int k=0;k<5;++k) {
            const float x=w*.175f*(k-2);
            hinge(a,axis.shift({x,0,.187f}),k==0||k==4?.263f:.172f,steel);
            a.box(axis,{x,.317f,0},{.13f*w,.05f,.268f},alloy(graphite));
        }
    }
    const auto cab=f.shift({w*.137f,y*.96f,0}).roll(dead?-.079f:0.f);
    a.hull(cab,{0,.287f*y,0},{w*.463f,y*.661f,d*.537f},.139f,alloy(oxideHigh));
    a.plaque(cab,{0,y*.385f,d*.272f},w*.387f,y*.277f,glass(vitrified));
    a.hull(cab,{0,.643f*y,0},{w*.45f,.109f,d*.58f},.127f,alloy(dead?oxide:enamel));
    a.vents(cab.shift({0,.643f*y+.061f,0}).pitch(-quarter),w*.281f,d*.379f,5);
    for(float s:{-1.f,1.f})a.rod(cab,{s*w*.19f,0,d*.286f},{s*w*.177f,.646f*y,d*.27f},.039f,alloy(steel));
    const auto hood=f.shift({-.253f*w,y*1.147f,0}).pitch(-quarter);
    if(dead) {
        // A torn-off hood exposes the battery and split copper lines.
        a.plaque(hood,{0,0,0},w*.314f,d*.66f,alloy(rubber));
        for(int j=-1;j<=1;++j) {
            auto battery=hood.shift({j*.094f*w,0,.077f}).roll(j*.088f);
            a.hull(battery,{0,0,0},{.082f*w,.493f*d,.143f},.042f,alloy(steelBlue));
            for(float s:{-1.f,1.f}) {
                a.box(battery,{0,s*.173f*d,.084f},{.054f*w,.114f,.034f},alloy(s<0?oxideHigh:brass));
                a.rod(battery,{0,s*.176f*d,.089f},{-.05f*w,s*.271f*d,.117f},.026f,alloy(brass),5);
            }
        }
        a.rod(hood,{-.101f*w,.23f*d,.146f},{.132f*w,.11f*d,.186f},.044f,alloy(rust),5);
    } else {
        a.slash(hood,w*.272f,d*.595f,5,lime);
        a.plaque(cab,{0,y*.381f,d*.278f},w*.303f,.04f,glow(cutBlue,.93f));
    }
    beacon(a,f.shift({-.369f*w,y*.996f,.411f*d}),.416f,dead?torch:cutBlue);
    a.spill(f,{-.366f*w,y*1.18f,d*.561f},dead?torch:cutBlue,3.67f,3.97f);
}

void weldingSet(Shop& a,const Frame& f) {
    // Arc welder with an insulated hose, two pressure bottles and a
    // shuttered eye. Kept below the height of a forecourt sign.
    a.hull(f,{0,.117f,0},{1.72f,.231f,.947f},.104f,alloy(graphite));
    for(int j:{0,1}) {
        Frame q=f.shift({.31f+.363f*j,0,-.024f});
        const float y=j?.649f:.823f;
        a.rod(q,{0,.217f,0},{0,y,0},.147f,alloy(j?steelBlue:oxideHigh),9);
        a.cone(q,{0,y,0},{0,y+.107f,0},.146f,.062f,alloy(enamel),9);
        a.rod(q,{0,y+.104f,0},{0,y+.211f,0},.054f,alloy(brass),7);
        a.rod(q,{0,y*.827f,0},{0,y*.934f,0},.149f,alloy(tar),10);
        a.rod(q,{-.092f,y+.179f,0},{.091f,y+.179f,0},.029f,alloy(oxideHigh),5);
    }
    auto body=f.shift({-.324f,.489f,0});
    a.hull(body,{0,0,0},{.85f,.539f,.782f},.118f,alloy(oxide));
    auto cover=body.shift({0,.271f,0}).pitch(-quarter);
    a.vents(cover,.521f,.391f,6);
    a.plaque(cover,{0,-.272f,.008f},.552f,.051f,glow(cutBlue,2.21f));
    beacon(a,body.shift({0,.113f,.397f}),.463f,cutBlue);
    loop(a,f,{.312f,.968f,.02f},{-.382f,.451f,.419f},.386f,brass);
    a.spill(body,{0,.341f,.432f},cutBlue,3.729f,4.741f);
}

// A severed knuckle block. Hinged phalanges fold in two axes toward a
// broad thumb so this reads as a hand even from a steep camera.
void hand(Shop& a,const Frame& f,float w,float d,float h) {
    auto palm=f.shift({-.061f*w,.336f,0}).roll(.142f);
    a.hull(f,{0,.114f,0},{.9f*w,.29f,.86f*d},.183f,alloy(coal));
    a.rod(palm,{-.368f*w,0,0},{-.083f*w,0,0},.316f,alloy(oxide),10);
    a.rod(palm,{-.399f*w,0,0},{-.341f*w,0,0},.401f,alloy(enamel),10);
    for(int i=0;i<5;++i) {
        auto q=palm.pitch(i*tau/5.f);
        a.rod(q,{-.456f*w,.141f,0},{-.363f*w,.164f,0},.035f,alloy(i%2?rust:zinc),4);
    }
    a.hull(palm,{0,0,0},{w*.346f,.496f,d*.661f},.116f,alloy(steelBlue));
    auto plate=palm.shift({.01f,.272f,.169f}).pitch(-quarter);
    a.hull(plate,{-.076f,.071f,0},{.811f,.941f,.085f},.076f,alloy(enamel));
    mark(a,plate.shift({-.059f,.093f,.053f}),Theme::Graveyard,.289f,alloy(tar));
    for(int j=0;j<4;++j) {
        const float rise=std::min(h,.91f)*(.481f+.141f*j);
        const float length=(j==0||j==3?.131f:.166f)*w;
        auto joint=palm.shift({w*.142f,.027f,(j-1.5f)*.151f*d}).yawed((j-1.5f)*.128f);
        a.rod(joint,{0,0,-.138f},{0,0,.138f},.139f,alloy(rust),8);
        auto finger=joint.roll(rise);
        a.hull(finger,{.5f*length,0,0},{length,.177f,.241f},.051f,alloy(oxideHigh));
        a.rod(finger,{0,-.127f,0},{length,-.127f,0},.039f,alloy(zinc),5);
        auto knuckle=finger.shift({length,0,0});
        a.rod(knuckle,{0,0,-.107f},{0,0,.107f},.115f,alloy(rubber),7);
        auto tip=knuckle.roll(.41f+.257f*j);
        a.hull(tip,{.136f,0,0},{.288f,.162f,.198f},.048f,alloy(enamel));
        a.box(tip,{.264f,0,0},{.059f,.12f,.145f},glow(torch,.95f));
    }
    auto thumb=palm.shift({-.174f,.007f,.311f*d}).yawed(-.581f).roll(.52f);
    a.hull(thumb,{.235f,0,0},{.534f,.238f,.241f},.061f,alloy(oxideHigh));
    a.rod(thumb,{.48f,0,0},{.728f,.197f,-.104f},.109f,alloy(zinc),7);
    hinge(a,thumb.shift({.45f,.017f,.147f}),.15f,brass);
    a.spill(palm,{.29f,.396f,.411f},torch,3.88f,2.47f);
}

void breaker(Shop& a,const Frame& f,float w,float d,float h) {
    // The other chassis was left with the cab removed and its cable winch
    // exposed under a half-collapsed safety cage.
    a.hull(f,{0,.198f,0},{w*.927f,.405f,d*.926f},.216f,alloy(welding));
    auto spool=f.shift({-.134f*w,.58f,0});
    for(float s:{-1.f,1.f}) {
        auto q=spool.shift({0,0,s*.319f*d}).yawed(s>0?0.f:quarter*2);
        a.rod(q,{0,0,-.116f},{0,0,.038f},.436f,alloy(oxideHigh),11);
        hinge(a,q.shift({0,0,.101f}),.281f,lime);
    }
    for(int j=0;j<13;++j) {
        const float z=d*(j-6.f)*.041f;
        a.rod(spool,{0,0,z-.039f},{0,0,z+.04f},.317f,alloy(j%2?rubber:steelBlue),10,false);
    }
    float y=std::min(h*.74f,1.21f);
    auto cab=f.shift({.241f*w,.184f,0});
    a.hull(cab,{0,.381f*y,0},{.28f*w,.74f*y,.76f*d},.091f,alloy(oxide));
    auto lid=cab.shift({0,.751f*y,0}).pitch(-quarter);
    a.vents(lid,.231f*w,.571f*d,9,true);
    beacon(a,cab.shift({0,.533f*y,.398f*d}),.193f*w,acid);
    loop(a,f,{.33f*w,.811f*y,.293f*d},{-.131f*w,.779f,.161f*d},.319f,oxideHigh);
    a.spill(cab,{0,.558f*y,.552f*d},acid,3.86f,2.66f);
}

// Alternating carbide tips, a torn segment and a crescent guard on the
// stationary saw. The cutting edge itself is cool, non-emissive metal.
void saw(Shop& a,const Frame& f,float r,bool broken) {
    a.rod(f,{0,0,-.06f},{0,0,.021f},.819f*r,alloy(steel),18);
    a.arc(f.shift({0,0,.026f}),.72f*r,.062f*r,0,tau,alloy(zinc),24);
    for(int i=0;i<18;++i) {
        if(broken && i>=2 && i<=4)continue;
        auto q=f.roll(i*tau/18);
        auto p=[&](float x,float y){return q.at({x*r,y*r,.012f});};
        a.geo.quad(p(.791f,-.142f),p(.98f,.073f),p(.991f,.154f),p(.774f,.151f),alloy(i%2?enamel:zinc));
        a.geo.tri(p(.98f,.073f),p(1.019f,.151f),p(.991f,.154f),alloy(brass));
        if(i%3==0)a.plaque(q,{.592f*r,0,.031f},.147f*r,.071f*r,alloy(coal));
    }
    a.arc(f.shift({0,0,.087f}),.873f*r,.362f*r,2.78f,2.51f,alloy(oxideHigh),16);
    a.arc(f.shift({0,0,.093f}),.982f*r,.052f*r,2.79f,2.46f,alloy(lime),16);
    hinge(a,f.shift({0,0,.09f}),.323f*r,oxideHigh);
}

void mill(Shop& a,const Frame& f,bool broken) {
    salvagers::padCorners(a,f,oxideHigh);
    for(float s:{-1.f,1.f}) {
        auto skid=f.shift({s*.803f,.21f,0});
        a.hull(skid,{0,.118f,0},{.315f,.256f,2.46f},.067f,alloy(oxide));
        for(int j=0;j<4;++j)
            a.box(skid,{0,.242f,-.9f+.607f*j},{.41f,.084f,.197f},alloy(j==2?enamel:welding));
    }
    a.rod(f,{0,.192f,0},{0,.792f,0},.276f,alloy(rust),9);
    auto face=f.shift({0,.741f,0}).pitch(-1.181f).roll(broken?.143f:-.694f);
    saw(a,face,1.091f,broken);
    beacon(a,f.shift({-.039f,.294f,1.231f}),.686f,cutBlue,false);
    a.spill(f,{.218f,.774f,.958f},cutBlue,3.46f,2.69f);
}

// A press mid-stroke. Sloping jaws support the cross slide, with a
// pneumatic ram on either side of the partially stripped circular saw.
void cutter(Shop& a,const Frame& f,float w,float d,float h,bool broken) {
    const float top=std::min(h-.21f,4.73f);
    const float r=std::min({.335f*w,.43f*d,.391f*top});
    const float y=.28f+1.03f*r;
    a.hull(f,{0,.131f,0},{w*.961f,.317f,d*.922f},.23f,alloy(welding));
    for(float s:{-1.f,1.f}) {
        const float x=.392f*w*s;
        auto g=f.shift({x,0,-.116f*d});
        a.hull(g,{0,.34f,0},{.538f,.54f,.519f*d},.073f,alloy(oxide));
        a.rod(g,{0,.369f,0},{-.147f*s,top,0},.139f,alloy(steelBlue),7);
        a.rod(g,{0,.41f,.286f},{-.067f*s,.68f*top,.286f},.107f,alloy(oxideHigh),7);
        a.rod(g,{-.067f*s,.681f*top,.286f},{-.129f*s,top,.286f},.069f,alloy(zinc),7);
        a.rod(f,{x,.41f,.27f*d},{s*.239f*w,.68f*top,0},.128f,alloy(rust),6);
        a.hull(g,{-.147f*s,top,0},{.367f,.327f,.896f},.057f,alloy(oxideHigh));
    }
    a.box(f,{0,top,-.096f*d},{.761f*w,.243f,.443f},alloy(steel));
    a.slash(f.shift({0,top,.236f-.096f*d}),.544f*w,.213f,7,lime);
    a.rod(f,{0,top,-.084f*d},{0,y,-.084f*d},.232f,alloy(zinc),8);
    a.rod(f,{0,y,-.186f*d},{0,y,.091f*d},.191f,alloy(steel),8);
    auto head=f.shift({0,y,.081f*d}).pitch(-.47f);
    saw(a,head,r,broken);
    a.spill(head,{0,-.297f,.497f},torch,4.94f,4.79f);
    beacon(a,f.shift({0,.258f,.42f*d}),.38f*w,torch);
}

void object(Shop& a,const Frame& f,const Prop& p,float w,float d,float h,int room,bool landmark,int plan) {
    const Frame face=towardsCamera(p.center);
    if(landmark) {
        float cap=std::min(h,w*1.371f);
        if(plan==1) {
            cutter(a,f,w,d,cap,room==2||room==3);
        } else if(plan==2 || room==0 || room==3) {
            if(plan==2) {
                a.hull(f,{0,.107f,0},{.969f*w,.251f,.951f*d},.123f,alloy(coal));
                crane(a,f,w*.934f,cap,true,true);
                for(float s:{-1.f,1.f}) {
                    auto q=f.shift({0,.247f,s*.361f*d}).pitch(-quarter);
                    a.slash(q,w*.529f,.237f,9,lime);
                }
                return;
            }
            crane(a,f.shift({0,0,-.211f*d}),w*.934f,cap,room==0);
            ribs(a,f.shift({0,0,.147f*d}),w*.767f,d*.611f,1.026f,5,true);
        } else {
            const float r=std::min({.441f*d,.381f*w,.385f*cap});
            a.hull(f,{0,.309f,0},{w*.93f,.59f,d*.853f},.24f,alloy(welding));
            auto q=face.shift({0,.348f+r,0}).pitch(room==1?-.91f:-.541f);
            engine(a,q,r,room==4||room==1);
            for(float s:{-1.f,1.f}) {
                const float top=std::min(.76f*cap,room==4?3.47f:2.24f);
                auto g=f.shift({s*.419f*w,0,-.247f*d});
                a.rod(g,{0,0,0},{0,top,0},.163f,alloy(oxideHigh),7);
                a.rod(g,{0,top,0},{0,top+.27f,0},.182f,alloy(steel),7);
                a.rod(g,{0,top+.074f,0},{0,top+.153f,0},.188f,glow(acid,1.7f),7);
                loop(a,f,{s*.419f*w,top,-.247f*d},{0,.35f+r,0},.519f,brass);
            }
            a.spill(q,{0,0,.741f},room==4?cutBlue:torch,5.92f,5.94f);
        }
    } else if(p.kind==PropKind::Vehicle) {
        // The route generator pairs a four-metre tug with a shorter
        // three-metre salvage winch, including across room boundaries.
        if(w<3.5f)breaker(a,f,w,d,h);
        else tug(a,f,w,d,h,p.seed%2==0);
    } else if(p.kind==PropKind::Overpass) {
        if(h>2.f && (p.seed%3)==1) {
            cutter(a,f,w,d,std::min(h,2.91f),true);
        } else ribs(a,f,w,d,std::min(h,2.77f),w>5?7:5,p.seed%3!=0);
    } else if(p.kind==PropKind::Rubble||p.kind==PropKind::Rock) {
        a.hull(f,{0,.151f,0},{w*.849f,.289f,d*.82f},.18f,alloy(oxide));
        auto q=f.shift({w*.133f,.36f,0}).pitch(-1.197f);
        engine(a,q,d*.334f,false);
        for(int j=0;j<3;++j) {
            auto block=f.shift({-.268f*w,.28f+j*.127f,0}).yawed(a.n.range(-.33f,.38f)).roll(.123f);
            a.hull(block,{0,0,0},{.24f*w,.135f,d*.623f},.071f,alloy(j==2?steel:graphite));
            if(j==2)a.slash(block.shift({0,.073f,0}).pitch(-quarter),.141f*w,d*.47f,4,lime);
        }
        a.spill(f,{.118f*w,.455f,d*.434f},torch,3.169f,2.84f);
    } else {
        ribs(a,f,w,d,std::min(h*.83f,1.54f),4,true);
    }
}

void horizon(Shop& a,const Frame& f,float w,float h) {
    if(h>3.11f&&a.n.rolls(.52f)) {
        const bool magnet=a.n.rolls(.46f);
        crane(a,f,w,h,magnet,magnet);
        if(h>4.f && !magnet)ribs(a,f,w*.762f,w*.419f,.91f,4,true);
    } else if(a.n.rolls(.57f)) {
        ribs(a,f.yawed(.542f),w,w*.58f,h*.69f,5,true);
    } else {
        // Shipping modules crushed out of square in alternating stacks.
        int count=std::min(4,std::max(1,int(h/1.04f)));
        for(int j=0;j<count;++j) {
            float y=j*.966f;
            auto q=f.shift({0,y,0}).yawed(a.n.range(-.51f,.477f));
            const C c=j%2?steelBlue:oxide;
            a.hull(q,{0,.464f,0},{w,.931f,1.616f},.07f,alloy(c));
            for(int k=-6;k<=6;++k)a.plaque(q,{k*.066f*w,.466f,.815f},.067f,.853f,alloy(tint(c,1.31f)));
            a.box(q,{0,.948f,0},{w,.084f,1.621f},alloy(graphite));
            a.slash(q.shift({-.241f*w,.471f,.871f}),w*.366f,.34f,6,lime);
            if(j==0)beacon(a,q.shift({w*.291f,.767f,.848f}),.56f,torch);
        }
    }
}
} // namespace iron
