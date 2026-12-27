// Brineworks. Flange bolts, submerged pilings and porcelain tide marks.
namespace brine {
constexpr float water=-.375f;
constexpr C saltGreen=ink(0x549083), orange=ink(0xcd652c), foam=ink(0x91e7dc);

void deck(Shop& a,const Frame& f,int x,int z,Tile k) {
    const auto q=f.pitch(-quarter);
    if(k==Tile::Sand) {
        if(a.n.rolls(.09f))fracture(a,f);
        return;
    }
    if(x%2==0) {
        a.plaque(q,{-.48f,0,.004f},.052f,1,alloy(tar));
        a.plaque(q,{-.444f,0,.005f},.017f,.99f,alloy(steel));
        if(z%3==1)a.plaque(q,{-.47f,-.28f,.007f},.141f,.261f,alloy(kelp));
    }
    if(z%3==0) {
        a.plaque(q,{0,.486f,.004f},1,.039f,alloy(tar));
        a.plaque(q,{0,.454f,.006f},1,.016f,alloy(zinc));
        if(x%2==0) {
            for(int i=0;i<3;++i)a.plaque(q,{-.275f+i*.157f,.313f,.006f},.102f,.065f,alloy(orange));
        }
    }
    if(k==Tile::Metal && (x+2)%6==0 && z%3!=0) {
        grating(a,q,.46f,.985f);
        a.plaque(q,{-.324f,0,.006f},.048f,.77f,alloy(pump));
        if(z%5==1)a.plaque(q,{.32f,.28f,.012f},.045f,.28f,glow(tide,.68f));
    } else if(a.n.rolls(.032f)) {
        a.plaque(q,{0,0,.003f},.37f,.24f,alloy(tar));
        a.plaque(q,{0,0,.004f},.317f,.18f,alloy(pump));
        a.plaque(q,{-.116f,0,.006f},.061f,.17f,alloy(zinc));
    }
}

void shore(Shop& a,const Frame& f,const Map& m,int x,int z,Tile k,float distance) {
    if(k==Tile::Block) {
        // Exposed sides are already built from the adjacent water cells.
        a.plaque(f.pitch(-quarter),{0,0,0},1,1,alloy(kelp));
        return;
    }
    // The shader recognizes level, non-emissive glass under the walkway as
    // sea water. Use exactly one coplanar quad per tile, without edge fades.
    const float x0=float(x),z0=float(z);
    a.geo.quad({x0,water,z0},{x0,water,z0+1},{x0+1,water,z0+1},{x0+1,water,z0},glass(ink(0x143745)));
    if(distance>7.f)return;
    constexpr int neighbors[][2]={{0,1},{1,0},{0,-1},{-1,0}};
    bool edge=false;
    for(int i=0;i<4;++i) {
        const Tile next=m.tile(x+neighbors[i][0],z+neighbors[i][1]);
        if(!isFloor(next) && next!=Tile::Block)continue;
        edge=true;
        auto q=f.yawed(i*quarter);
        a.bank(q,-.217f,.492f,.471f,.085f,alloy(kelp));
        a.box(q,{0,.025f,.461f},{1,.113f,.157f},alloy(steel));
        a.plaque(q.pitch(-quarter),{0,-.441f,.107f},.891f,.08f,alloy(orange));
        // Bolt-on bumpers and intermittent mooring lights, with clear gaps
        // at playable bridge openings.
        if(a.n.rolls(.23f)) {
            a.box(q,{0,-.113f,.362f},{.368f,.55f,.2f},alloy(rubber));
            a.box(q,{0,.18f,.361f},{.331f,.05f,.146f},glow(tide,1.25f));
        }
        if(a.n.rolls(.081f) && next!=Tile::Block) {
            a.rod(q,{0,.09f,.221f},{0,.768f,.221f},.061f,alloy(rust),5);
            a.box(q,{0,.803f,.221f},{.211f,.212f,.198f},alloy(graphite));
            a.box(q,{0,.839f,.221f},{.22f,.095f,.206f},glow(amber,2.08f));
            if(a.n.rolls(.63f))a.spill(q,{0,.88f,.28f},amber,3.97f,4.41f);
        } else if((x+z)%5==0 && next!=Tile::Block) {
            rail(a,q.shift({0,.06f,.391f}),.96f,orange);
        } else if(a.n.rolls(.33f)) {
            a.rod(q,{-.5f,-.153f,.359f},{.49f,-.153f,.359f},.054f,alloy(rust),5,false);
        }
    }
    if(edge||distance<1.8f)return;
    if(a.n.rolls(.048f)) {
        const float h=a.n.range(.06f,.56f);
        Frame buoy=f.yawed(.73f).roll(a.n.range(-.12f,.16f));
        a.cone(buoy,{0,water-.07f,0},{0,h*.35f,0},.215f,.139f,alloy(orange),7);
        a.rod(buoy,{0,h*.35f,0},{0,h,0},.073f,alloy(saltGreen),6);
        a.rod(buoy,{0,h,0},{0,h+.087f,0},.117f,glow(tide,1.58f),8);
        a.arc(f.shift({0,water+.011f,0}).pitch(-quarter),.358f,.021f,.21f,4.23f,glow(ink(0x447b76),.28f),13);
    }
}

void court(Shop& a,const Frame& f,int room,int plan) {
    // Twin service channels with luminous water-level notches. The distance
    // between the two banks opens out at the final intake.
    const Frame base=f.roll((room==2?quarter:room==3?.63f:0.f)+(plan==2?-.61f:plan==1?.294f:0.f));
    const float sep=room==4?5.91f:room==2?3.22f:3.77f;
    for(float sign:{-1.f,1.f}) {
        const float bankWidth=room==4?sep:plan==1?sep+.49f*sign:sep;
        const auto q=base.shift({sign*bankWidth,0,0});
        for(int i=-5;i<=5;++i) {
            Frame g=q.shift({0,float(i),0});
            if(plan==2 && std::abs(i)<=2) {
                // A row of louvres sealing the return channel. Shadowed
                // breaks between the leaves reveal the cooler metal below.
                a.plaque(g,{0,0,0},1.18f,.999f,alloy(kelp));
                for(int j=0;j<4;++j) {
                    auto blade=g.shift({0,.25f*j-.367f,.004f});
                    a.bar(blade,{-.47f,.053f},{.47f,-.053f},.163f,alloy(steelBlue));
                    a.bar(blade.shift({0,.076f,.002f}),{-.47f,.053f},{.47f,-.053f},.031f,alloy(saltGreen));
                }
                a.plaque(g,{sign*.546f,0,.011f},.052f,.819f,alloy(orange));
                continue;
            }
            a.plaque(g,{0,0,0},.67f,.99f,alloy(tar));
            grating(a,g.shift({0,0,.005f}),.45f,.91f);
            a.plaque(g,{sign*.52f,0,.004f},.139f,.878f,alloy(tint(pump,1.53f)));
            a.plaque(g,{-sign*.49f,0,.006f},.059f,.929f,alloy(steel));
            if((i+room)%3==0) {
                a.plaque(g,{-sign*.476f,.052f,.009f},.076f,.56f,glow(tide,.91f));
                a.slash(g.shift({sign*.86f,0,.005f}).roll(quarter),.83f,.224f,4,orange);
            }
            if(i%4==0) {
                a.plaque(g,{0,.341f,.023f},.827f,.12f,alloy(zinc));
                for(float dx:{-.317f,.317f})stud(a,g,dx,.34f,.028f);
            }
        }
        if(plan==1) {
            // Three separate spill slots beside the deck seam.
            for(int i=-1;i<=1;++i) {
                const Frame slot=q.shift({sign*1.18f,1.69f*i,.005f});
                a.plaque(slot,{0,0,0},.83f,1.43f,alloy(kelp));
                a.vents(slot.shift({0,0,.004f}),.63f,1.269f,9);
                a.plaque(slot,{sign*.377f,0,.006f},.038f,1.37f,alloy(saltGreen));
            }
        }
        for(float s:{-1.f,1.f}) {
            Frame q2=base.shift({sign*1.63f,4.17f*s,.001f}).roll(s>0?quarter*2:0.f);
            for(int i=0;i<7;++i) {
                const float ext=i%3?.145f:.37f;
                a.plaque(q2,{.11f*i,.25f*ext,.002f},.049f,ext,alloy(saltGreen));
            }
        }
    }
    if(room==1||room==4) {
        const float r=room==4?6.78f:3.38f;
        for(int i=0;i<8;++i) {
            auto q=base.roll(i*tau/8.f);
            a.arc(q.shift({0,0,.003f}),r,.19f,0,.64f,alloy(kelp),8);
            a.arc(q.shift({0,0,.009f}),r-.172f,.053f,.02f,.49f,alloy(saltGreen),8);
            a.arc(q.shift({0,0,.012f}),r,.033f,.18f,.23f,glow(tide,.41f),6);
            a.plaque(q,{r,0,.006f},.36f,.17f,alloy(rust));
        }
    }
    if(room==2||room==3) {
        for(int i=-2;i<=2;++i) {
            a.plaque(base,{float(i)*.78f,3.4f,.002f},.41f,.96f,alloy(tint(orange,.68f)));
            a.plaque(base,{float(i)*.78f,-3.4f,.003f},.41f,.96f,alloy(saltGreen));
        }
    }
    const auto stamp=f.shift({room==0?-1.38f:0.f,-5.15f,.012f});
    mark(a,stamp.shift({-.68f,0,0}),Theme::Brine,.68f,alloy(saltGreen));
    a.number(stamp.shift({.46f,-.36f,0}),room+1,.77f,alloy(orange));
    a.bar(stamp,{.188f,-.41f},{.188f,.53f},.061f,alloy(saltGreen));
}

// Turbine with a recessed, swept-blade rotor. The outer intake is a
// crescent of exposed copper where its porcelain cowl was torn away.
void intake(Shop& a,Frame f,float r,bool broken) {
    a.cone(f,{0,0,-.29f*r},{0,0,-.049f},r*.82f,r,alloy(pump),20);
    a.disc(f.shift({0,0,.006f}),r*.91f,alloy(cavity),24);
    a.arc(f.shift({0,0,.007f}),.81f*r,.076f*r,0,tau,glow(tide,1.44f),32);
    for(int j=0;j<11;++j) {
        if(broken && j==2) continue;
        auto q=f.shift({0,0,.013f}).roll(j*tau/11.f);
        auto at=[&](float x,float y,float z){return q.at({x*r,y*r,z*r});};
        a.geo.quad(at(-.097f,.15f,.036f),at(.141f,.18f,.012f),at(.25f,.811f,0),at(-.007f,.784f,.06f),alloy(j==4?orange:steel));
        a.geo.tri(at(-.097f,.15f,.036f),at(-.007f,.784f,.06f),at(-.157f,.69f,.047f),alloy(steelBlue));
    }
    a.cone(f,{0,0,.014f},{0,0,.161f*r},.265f*r,.206f*r,alloy(rust),12);
    a.disc(f.shift({0,0,.173f*r}),.113f*r,alloy(zinc),8);
    rim(a,f.shift({0,0,.035f}),r*.944f,15,orange,tide);
    for(int i=0;i<6;++i) {
        auto q=f.roll(i*tau/6);
        const bool missing=broken&&i==3;
        a.arc(q.shift({0,0,.061f}),.903f*r,.049f*r,.043f,.939f,missing?alloy(rust):glow(tide,2.01f),7);
        if(!missing) a.box(q,{.996f*r,0,.037f},{.085f*r,.17f*r,.14f},alloy(saltGreen));
    }
}

void tank(Shop& a,const Frame& f,float r,float height,bool stack) {
    a.rod(f,{0,-.11f,0},{0,height,0},.87f*r,alloy(pump),12);
    for(int i=0;i<4;++i) {
        const float y=(.09f+i*.28f)*height;
        a.rod(f,{0,y,0},{0,y+.093f,0},.986f*r,alloy(i==2?orange:steelBlue),12);
    }
    for(float s:{-1.f,1.f}) {
        const float x=s*.81f*r;
        a.rod(f,{x,.12f,.46f*r},{x,height*.82f,.46f*r},.094f*r,alloy(rust),6);
        a.rod(f,{x,height*.82f,.46f*r},{s*.58f*r,height*.89f,.46f*r},.092f*r,alloy(brass),6);
    }
    if(stack) {
        auto q=f.shift({0,height*.52f,r*.941f});
        a.box(q,{0,0,0},{r*.73f,height*.671f,.127f},alloy(cavity));
        for(int i=0;i<10;++i) {
            float y=height*(i-4.5f)*.059f;
            a.plaque(q,{-.063f*r,y,.067f},r*(i%3?.27f:.49f),height*.027f,i<7?glow(tide,1.36f):alloy(steel));
        }
        a.plaque(q,{.219f*r,0,.068f},.041f,height*.56f,glow(amber,2.f));
    }
    auto top=f.shift({0,height+.014f,0}).pitch(-quarter);
    if(stack && a.n.rolls(.51f)) {
        // A sealed header with a manual bleed valve, distinct from the grilles.
        a.rod(top,{0,0,0},{0,0,.042f},r*.74f,alloy(saltGreen),14);
        a.rod(top,{0,0,.042f},{0,0,.218f},r*.092f,alloy(steel),7);
        const auto valve=top.shift({0,0,.219f});
        a.arc(valve,.439f*r,.072f,0,tau,alloy(orange),18);
        for(int k=0;k<6;++k)a.bar(valve.roll(k*tau/6),{0,0},{r*.417f,0},.046f,alloy(brass));
        a.arc(top.shift({0,0,.057f}),r*.687f,.041f,.071f,tau*.32f,glow(amber,1.74f),11);
    } else intake(a,top,r*.861f,!stack);
    if(stack)a.spill(f,{0,height*.54f,1.07f*r},tide,4.67f,3.36f);
}

void meter(Shop& a,const Frame& f) {
    // A cast pressure housing with three independent return lines.
    a.hull(f,{0,.091f,0},{1.77f,.203f,.923f},.092f,alloy(kelp));
    for(int i=-1;i<=1;++i) {
        auto q=f.shift({0,.291f,i*.249f});
        a.rod(q,{-.764f,0,0},{.735f,0,0},.103f,alloy(i==0?orange:zinc),8);
        for(float s:{-1.f,1.f}) {
            a.rod(q,{s*.716f,0,0},{s*.739f,-.209f,0},.111f,alloy(pump),6);
            a.rod(q,{s*.477f,0,0},{s*.537f,0,0},.132f,alloy(rubber),7);
        }
    }
    a.hull(f,{-.12f,.389f,0},{.887f,.391f,.781f},.084f,alloy(orange));
    const Frame gauge=f.shift({-.106f,.677f,0}).pitch(-1.089f);
    a.rod(gauge,{0,0,-.178f},{0,0,.063f},.351f,alloy(saltGreen),16);
    a.rod(gauge,{0,0,.066f},{0,0,.083f},.303f,alloy(cavity),16);
    a.arc(gauge.shift({0,0,.092f}),.252f,.046f,-.37f,3.89f,glow(amber,2.15f),18);
    for(int j=0;j<9;++j)
        a.plaque(gauge.roll(j*.42f-.31f),{.202f,0,.104f},.049f,.021f,glow(gold,1.19f));
    a.bar(gauge.shift({0,0,.114f}),{-.069f,.05f},{.171f,-.067f},.039f,glow(frost,1.71f));
    a.spill(gauge,{0,0,.336f},amber,3.67f,3.85f);
    beacon(a,f.shift({.544f,.316f,.43f}),.279f,tide);
}

// Mooring gear has a thick lip, open spokes and a hawser running through
// a separate fairlead. A torn drum leaves the line unwound on the plate.
void capstan(Shop& a,const Frame& f,bool torn) {
    salvagers::padCorners(a,f,orange);
    const Frame shaft=f.shift({-.27f,.207f,-.136f}).pitch(-quarter);
    a.rod(shaft,{0,0,0},{0,0,.178f},.943f,alloy(kelp),14);
    a.rod(shaft,{0,0,.163f},{0,0,.727f},.529f,alloy(rust),12);
    for(int j=0;j<(torn?2:5);++j) {
        const float z=.198f+.092f*j;
        a.rod(shaft,{0,0,z},{0,0,z+.074f},.587f,alloy(j%2?bone:brass),14,false);
    }
    const Frame wheel=shaft.shift({0,0,.741f});
    a.arc(wheel,.741f,.173f,.072f,torn?4.76f:tau,alloy(orange),22);
    a.arc(wheel.shift({0,0,.008f}),.698f,.024f,.097f,torn?4.42f:6.03f,alloy(zinc),22);
    for(int j=0;j<(torn?6:8);++j) {
        auto arm=wheel.roll(j*tau/8.f+.176f);
        a.box(arm,{.493f,0,0},{.768f,.094f,.079f},alloy(saltGreen));
        a.rod(arm,{.82f,0,0},{.82f,0,.129f},.058f,alloy(zinc),6);
    }
    a.rod(wheel,{0,0,-.067f},{0,0,.183f},.225f,alloy(steel),8);
    a.arc(wheel.shift({0,0,.192f}),.151f,.052f,0,tau,glow(tide,1.38f),12);
    for(float z:{-.213f,.319f}) {
        a.rod(f,{.946f,.197f,z},{.946f,.681f,z},.143f,alloy(pump),8);
        a.rod(f,{.946f,.681f,z},{.946f,.751f,z},.192f,alloy(orange),8);
    }
    a.lead(f,{-.051f,.617f,.294f},{1.17f,.386f,.049f},.096f,.047f,alloy(bone),7);
    if(torn)a.arc(f.shift({.62f,.271f,.834f}).pitch(-quarter),.357f,.079f,-.56f,5.26f,alloy(bone),16);
    beacon(a,f.shift({-.164f,.293f,1.212f}),.93f,tide,false);
    a.spill(f,{-.052f,.549f,1.26f},tide,3.59f,2.54f);
}

// Pressure bell. The lip hangs clear of the dark sump between two crooked
// davits. Copper hoops follow the changing radius of the bell.
void bell(Shop& a,const Frame& f,float w,float d,float h,int room) {
    const float top=std::min(h-.21f,room==4?5.47f:4.07f);
    const float r=std::min({w*.291f,d*.408f,top*.288f});
    const float axle=.381f*w;
    for(float s:{-1.f,1.f}) {
        auto q=f.shift({s*axle,0,0});
        a.hull(q,{0,.39f,0},{.579f,.70f,.718f},.12f,alloy(kelp));
        for(float z:{-.29f,.29f})
            a.rod(q,{0,.51f,z},{-s*.12f,top,.31f*z},.103f,alloy(saltGreen),6);
        for(int j=1;j<5;++j)
            a.box(q,{-.028f*s*j,.194f*j*top,0},{.317f,.14f,.617f-.089f*j},alloy(j==3?orange:steelBlue));
        beacon(a,q.shift({-.12f*s,top,.211f}),.271f,amber);
    }
    a.rod(f,{-axle,top,0},{axle,top,0},.137f,alloy(rust),8);
    const Frame bowl=f.shift({0,top-.32f,0}).roll(room==3?.193f:-.078f);
    a.rod(f,{0,top-.441f,0},{0,top+.139f,0},.142f,alloy(steel),8);
    a.cone(bowl,{0,0,0},{0,-.47f*r,0},.269f*r,.617f*r,alloy(brass),14);
    a.cone(bowl,{0,-.47f*r,0},{0,-1.31f*r,0},.62f*r,.779f*r,alloy(saltGreen),14);
    a.cone(bowl,{0,-1.31f*r,0},{0,-1.57f*r,0},.777f*r,r,alloy(orange),14);
    for(float y:{.46f,1.22f,1.56f}) {
        float rad=(y>1.4f?1.018f:y>1.f?.79f:.672f)*r;
        a.rod(bowl,{0,-y*r,0},{0,-y*r-.065f,0},rad,alloy(brass),14,false);
    }
    for(int i=0;i<12;++i) {
        Frame flute=bowl.yawed(i*tau/12.f);
        a.rod(flute,{0,-.56f*r,.639f*r},{0,-1.19f*r,.764f*r},.034f*r,
              i%3?alloy(rust):glow(tide,1.73f),5,false);
    }
    a.rod(bowl,{0,-1.59f*r,0},{0,-1.83f*r,0},.161f*r,alloy(steel),8);
    a.rod(bowl,{0,-1.63f*r,0},{0,-1.699f*r,0},.934f*r,glow(tide,1.53f),14,false);
    auto well=f.shift({0,.194f,0}).pitch(-quarter);
    a.disc(well,1.12f*r,alloy(cavity),18);
    rim(a,well.shift({0,0,.005f}),r,12,orange,tide);
    a.spill(bowl,{0,-1.739f*r,.43f},tide,5.63f,5.22f);
}

// A travelling waterwheel. Open spaces separate the folded scoops so it
// reads in silhouette even when both banks are full of intake turbines.
void paddle(Shop& a,const Frame& f,float w,float d,float h,int room) {
    const float r=std::min({w*.36f,d*.419f,(h-.42f)*.46f});
    auto wheel=f.shift({0,.267f+r,0}).pitch(-.356f);
    for(float s:{-1.f,1.f}) {
        const float x=.421f*w*s;
        a.cone(f,{x,.136f,0},{x,r+.483f,0},.216f,.14f,alloy(pump),8);
        a.rod(f,{x,r+.483f,0},{x,r+.622f,0},.161f,glow(amber,1.54f),8);
        a.rod(f,{x,.409f,.157f},{0,r+.269f,0},.104f,alloy(steel),6);
        const auto ring=wheel.shift({0,0,s*r*.212f});
        a.arc(ring,r*.872f,r*.113f,0,tau,alloy(orange),28);
        for(int j=0;j<8;++j)
            a.bar(ring.roll(j*tau/8.f),{0,0},{.88f*r,0},r*.067f,alloy(saltGreen));
    }
    for(int j=0;j<16;++j) {
        if(room==3 && (j==1 || j==2 || j==15))continue;
        auto q=wheel.roll(j*tau/16.f).shift({.879f*r,0,0}).roll(.408f);
        a.box(q,{0,0,0},{.319f*r,.046f*r,.567f*r},alloy(j%4?steel:brass));
        a.box(q,{.134f*r,.069f*r,0},{.055f*r,.118f*r,.583f*r},alloy(pump));
        if(j%2==0)a.plaque(q,{.026f*r,0,.29f*r},.231f*r,.064f*r,glow(tide,1.51f));
    }
    a.rod(wheel,{0,0,-.39f*r},{0,0,.388f*r},.294f*r,alloy(kelp),10);
    a.disc(wheel.shift({0,0,.393f*r}),.227f*r,alloy(orange),10);
    a.arc(wheel.shift({0,0,.406f*r}),.176f*r,.041f*r,0,tau,glow(tide,1.91f),16);
    a.spill(wheel,{0,-.19f,.63f*r},tide,5.13f,4.6f);
}

void object(Shop& a,Frame f,const Prop& p,float w,float d,float h,int room,bool landmark,int plan) {
    const float foot=.5f*d;
    a.hull(f,{0,.085f,0},{w-.046f,.193f,d-.055f},.16f,alloy(steelBlue));
    if(landmark) {
        if(plan==1) {paddle(a,f,w,d,h,room);return;}
        if(plan==2) {bell(a,f,w,d,h,room);return;}
        const Frame face=towardsCamera(p.center);
        const float r=std::min({.458f*d,h*.403f,room==4?2.02f:1.51f});
        const float up=r+.381f;
        const float tilt=-.44f;
        a.hull(f,{0,.254f,0},{.86f*w,.421f,.824f*d},.19f,alloy(kelp));
        a.cone(face,{0,.329f,-.12f},{0,up,-.21f},r*.327f,r*.241f,alloy(steelBlue),9);
        auto housing=face.shift({0,up+.107f,0}).pitch(tilt);
        intake(a,housing,r,room==3||room==4);
        a.spill(housing,{0,0,.71f},tide,r*3.64f,6.3f);
        for(float s:{-1.f,1.f}) {
            float y=std::min(h*.83f,r*(s>0?2.33f:2.96f));
            auto pipe=f.shift({s*.419f*w,0,-d*.27f});
            a.rod(pipe,{0,0,0},{0,y,0},.205f,alloy(orange),8);
            for(float scale:{.19f,.73f,.96f})a.rod(pipe,{0,y*scale,0},{0,y*scale+.096f,0},.238f,alloy(steel),8);
            if(y>1.3f) {
                beacon(a,pipe.shift({0,y+.09f,0}),.39f,amber);
                loop(a,f,{s*.419f*w,y,-.27f*d},{0,up,-.129f*d},y*.31f,steel);
            }
        }
        if(h>2.8f)rail(a,f.shift({0,.234f,.46f*d}),w*.83f,orange);
        return;
    }
    if(p.kind==PropKind::Pylon || p.kind==PropKind::Rock) {
        const bool stack=p.kind==PropKind::Pylon;
        tank(a,towardsCamera(p.center),foot*.927f,std::min(h*.79f,stack?3.61f:1.16f),stack);
    } else if((p.kind==PropKind::Kiosk && (p.seed&1u)) || p.kind==PropKind::Overpass) {
        // Salt-encrusted compressor, with a second bank of piping.
        float y=std::min(h*.67f,1.54f);
        a.hull(f,{0,y*.5f,0},{w*.88f,y,d*.857f},.113f,alloy(orange));
        a.hull(f,{0,y+.037f,0},{w*.93f,.172f,d*.877f},.13f,alloy(steelBlue));
        auto roof=f.shift({0,y+.128f,0}).pitch(-quarter);
        a.vents(roof.shift({w*.144f,0,0}),w*.451f,d*.641f,9,true);
        mark(a,roof.shift({-w*.257f,0,0}),Theme::Brine,.159f*w,alloy(saltGreen));
        a.vents(f.shift({-.195f*w,y*.628f,.438f*d}),w*.414f,y*.249f,5);
        for(int i=0;i<3;++i) {
            const auto line=f.shift({(.084f+.126f*i)*w,.021f,d*.452f});
            a.rod(line,{0,0,0},{0,y*.88f,0},.082f,alloy(i==2?rust:kelp));
            a.rod(line,{0,.41f*y,0},{0,.51f*y,0},.098f,alloy(zinc));
        }
        beacon(a,f.shift({-.26f*w,y*.886f,.426f*d}),w*.277f,amber);
        a.spill(f,{-.26f*w,y*.91f,.696f*d},amber,4.59f,4.68f);
        loop(a,f,{-.416f*w,y,.415f*d},{-.059f*w,y,.463f*d},y*.69f,steel);
    } else if(p.kind==PropKind::Kiosk) {
        const float y=std::min(h*.72f,1.75f);
        a.hull(f,{0,y*.5f,0},{w*.915f,y,d*.814f},.094f,alloy(saltGreen));
        for(int j:{-1,1}) {
            Frame q=f.shift({j*.249f*w,y+.031f,0}).pitch(-quarter);
            intake(a,q,std::min(.195f*w,.369f*d),j<0);
        }
        beacon(a,f.shift({0,y*.65f,.421f*d}),w*.51f,tide);
        a.spill(f,{0,y*.74f,.67f*d},tide,3.51f,3.73f);
        if(h>2.f)rail(a,f.shift({0,y,-.37f*d}),w*.81f,orange);
    } else {
        // Three intake pipes on a low pontoon, cut through at one end.
        for(int j=-1;j<=1;++j) {
            float r=.125f*d;
            Frame q=f.shift({0,.23f+r,.291f*d*j});
            float span=a.n.range(.31f,.434f)*w;
            a.rod(q,{-.44f*w,0,0},{span,0,0},r,alloy(j==1?orange:kelp),9);
            a.rod(q,{span,0,0},{span+.03f,0,0},r*.81f,alloy(cavity),9);
            for(float s:{-1.f,1.f})a.rod(q,{s*.24f*w,0,0},{s*.24f*w+.076f,0,0},r*1.111f,alloy(zinc),9);
        }
        beacon(a,f.shift({0,.19f,d*.49f}),.63f,amber,false);
    }
}

void horizon(Shop& a,Frame f,float w,float h) {
    if(a.n.rolls(.43f)) {
        tank(a,f,w*.36f,h*.79f,true);
        return;
    }
    // Offshore distillation platform on paired legs and cross braces.
    const float level=.45f*h;
    for(float s:{-1.f,1.f}) {
        for(float sideSign:{-1.f,1.f}) {
            const float x=.37f*w*s,z=.245f*w*sideSign;
            a.rod(f,{x,-.27f,z},{x,level,z},.127f,alloy(rust));
            a.rod(f,{x,0,z},{-x,level,z},.059f,alloy(zinc));
        }
    }
    a.hull(f,{0,level,0},{w,.29f,.69f*w},.11f,alloy(kelp));
    a.box(f,{0,level-.127f,.345f*w},{.87f*w,.065f,.061f},glow(tide,.95f));
    rail(a,f.shift({0,level+.12f,w*.29f}),w*.85f,orange);
    tank(a,f.shift({.137f*w,level+.15f,-.07f*w}),.213f*w,h*.37f,false);
    a.rod(f,{-.37f*w,level,0},{-.37f*w,h,0},.061f,alloy(steel));
    beacon(a,f.shift({-.37f*w,h-.136f,0}),.35f,amber);
}
} // namespace brine
