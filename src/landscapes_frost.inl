// Rime Array. The observatory kept sweeping the sky long after the last
// crawler stopped. Paired tracks, de-icing elements and signal orange mark
// the usable hardstand. The snow has a separate, shaded blue underside.
namespace rime {
constexpr C snow=ink(0xe3f3ff), shadowSnow=ink(0x86a9bf), firn=ink(0xbcd6e9);
constexpr C navy=ink(0x20334d), enamel=ink(0x58728b), iceFace=ink(0x4283a2);
constexpr C flint=ink(0x293d57), furnace=ink(0x9b3c23);
Mat powder(C c=snow) {return {c,0,Surface::Sand};}

// The top of a drift is set back from its lip, slightly off centre. Varying
// the rim height leaves a ragged, overhanging edge on cabinet roofs.
void cap(Shop& a,const Frame& f,float w,float d,float h) {
    constexpr Vec2 outline[]={{-.33f,-.5f},{-.5f,-.32f},{-.5f,.29f},{-.36f,.5f},
                              {.31f,.5f},{.5f,.33f},{.5f,-.34f},{.32f,-.5f}};
    V lip[8],ridge[8];
    const auto crown=f.at({.084f*w,h,-.039f*d});
    for(int j=0;j<8;++j) {
        const auto c=outline[j];
        const float thick=a.n.range(.41f,.81f);
        lip[j]=f.at({c.x*w,-h*a.n.range(.048f,.31f),c.z*d});
        ridge[j]=f.at({(.85f*c.x+.034f)*w,thick*h,.84f*c.z*d});
    }
    const Mat edge=powder(shadowSnow),top=powder(snow),rimSnow=powder(firn);
    for(int i=0;i<8;++i) {
        const int j=(i+1)%8;
        a.geo.quad(lip[i],lip[j],ridge[j],ridge[i],edge,edge,rimSnow,rimSnow);
        a.geo.tri(ridge[i],ridge[j],crown,rimSnow,top,top);
    }
}

void icicles(Shop& a,const Frame& f,float span,int count,float fall) {
    for(int j=0;j<count;++j) {
        const float x=span*((j+a.n.range(.15f,.86f))/count-.5f);
        const float len=fall*a.n.range(.23f,1.f);
        const float r=std::min(span*.424f/count,len*.139f+.013f);
        const V tip=f.at({x+.044f*len,-len,.041f*len});
        const V left=f.at({x-r,0,0}),right=f.at({x+r,0,0});
        const V edge=f.at({x-.32f*r,-.02f,r});
        a.geo.tri(left,tip,edge,glass(firn),glass(iceFace),glass(snow));
        a.geo.tri(edge,tip,right,glass(signalIce),glass(iceFace),glass(iceFace));
        a.geo.tri(right,tip,left,glass(shadowSnow));
    }
}

// Glacier fragments split along a sloping face. White strata crown a dark
// translucent-looking core. No actual transparency or depth sorting needed.
void slab(Shop& a,const Frame& f,float w,float d,float h) {
    constexpr Vec2 edge[]={{-.48f,-.29f},{-.44f,.44f},{.045f,.5f},
                           {.5f,.19f},{.37f,-.45f},{-.091f,-.5f}};
    V base[6],ice[6],peak[6];
    const float shear=a.n.range(-.12f,.13f);
    for(int i=0;i<6;++i) {
        const Vec2 p=edge[i];
        const float level=h*(.792f+.383f*p.x+a.n.range(-.079f,.054f));
        base[i]=f.at({w*p.x,-.11f,d*p.z});
        ice[i]=f.at({w*(.763f*p.x+shear),level-.051f,.877f*d*p.z});
        peak[i]=f.at({w*(.661f*p.x+shear),level+.022f,.741f*d*p.z});
    }
    for(int i=0;i<6;++i) {
        int j=(i+1)%6;
        const auto foot=glass(flint),cut=glass(i%2?iceFace:ink(0x629abb));
        a.geo.quad(base[i],base[j],ice[j],ice[i],foot,foot,cut,glass(shadowSnow));
        a.geo.quad(ice[i],ice[j],peak[j],peak[i],powder(shadowSnow),powder(firn),powder(),powder());
        if(i%2==0) {
            const auto v=lerp3(base[i],ice[i],.53f);
            const auto top=lerp3(ice[i],ice[j],.62f);
            const auto facet=lerp3(lerp3(base[i],base[j],.51f),top,.66f);
            const auto normal=Vector3Normalize(Vector3CrossProduct(base[j]-base[i],ice[j]-base[i]));
            a.geo.tri(v+normal*.006f,facet+normal*.016f,top+normal*.006f,glass(iceFace),glass(firn),glass(signalIce));
        }
    }
    for(int j=1;j<5;++j)a.geo.tri(peak[0],peak[j],peak[j+1],powder());
}

void deck(Shop& a,const Frame& f,int x,int z,Tile k) {
    const auto q=f.pitch(-quarter);
    if(k==Tile::Sand) return;
    if(x%3==0) {
        a.plaque(q,{-.476f,0,.004f},.045f,1,alloy(navy));
        a.plaque(q,{-.441f,0,.005f},.017f,1,alloy(enamel));
    }
    if(z%3==0) {
        a.plaque(q,{0,.477f,.006f},1,.035f,alloy(flint));
        if(x%3==0) {
            a.plaque(q,{-.27f,.43f,.009f},.345f,.044f,alloy(polarPaint));
            a.plaque(q,{-.424f,.28f,.009f},.044f,.281f,alloy(polarPaint));
        }
    }
    if(k==Tile::Metal && (x+2*z)%7==2) {
        a.plaque(q,{0,0,.008f},.72f,.38f,alloy(navy));
        for(int j=-2;j<=2;++j)
            a.plaque(q,{j*.126f,0,.009f},.061f,.289f,alloy(j==1?polarPaint:enamel));
    } else if(a.n.rolls(.041f)) {
        const auto crack=q.roll(a.n.u()*tau).shift({0,0,.009f});
        a.line(crack,{{-.48f,-.18f},{-.17f,.02f},{.087f,-.033f},{.41f,.228f}},.024f,stone(navy));
        a.line(crack,{{.087f,-.033f},{.15f,-.159f},{.052f,-.33f}},.016f,stone(flint));
        a.bar(crack,{-.13f,.041f},{.061f,.008f},.016f,stone(shadowSnow));
    }
}

constexpr int adjacent[][2]={{0,1},{1,0},{0,-1},{-1,0}};

void crevasse(Shop& a,const Frame& f,const Map& m,int x,int z) {
    a.plaque(f.pitch(-quarter),{0,0,-2.69f},1,1,glass(ink(0x08172b)));
    for(int i=0;i<4;++i) {
        const auto k=m.tile(x+adjacent[i][0],z+adjacent[i][1]);
        if(k==Tile::Pit)continue;
        const Frame wall=f.yawed(i*quarter);
        const Mat deep=glass(ink(0x0c2c49)),ice=glass(iceFace);
        a.geo.quad(wall.at({-.5f,-2.7f,.5f}),wall.at({.5f,-2.7f,.5f}),
                   wall.at({.5f,0,.5f}),wall.at({-.5f,0,.5f}),deep,deep,ice,ice);
        a.bank(wall,-.096f,.429f,.206f,.142f,powder(firn));
        a.bank(wall,-.326f,.444f,.143f,.077f,glass(shadowSnow));
        icicles(a,wall.shift({0,-.146f,.338f}),.93f,6,.62f);
        if(isFloor(k)) {
            a.box(wall,{0,.032f,.443f},{1,.092f,.117f},alloy(navy));
            a.plaque(wall.pitch(-quarter),{0,-.443f,.083f},.71f,.062f,
                     (x+z)%4?alloy(polarPaint):glow(heater,1.05f));
        }
        if(a.n.rolls(.29f))slab(a,wall.shift({0,-2.59f,0}),.86f,.91f,a.n.range(1.17f,2.25f));
    }
}

void shore(Shop& a,const Frame& f,const Map& m,int x,int z,float y,float distance) {
    if(distance<1.1f) {
        // A dark kerb survives under the plough bank. Every exposed side
        // follows the collision edge, including thin returns around a bend.
        for(int j=0;j<4;++j) {
            if(!isFloor(m.tile(x+adjacent[j][0],z+adjacent[j][1])))continue;
            const auto q=f.yawed(j*quarter);
            a.bank(q,.044f,.427f,.109f,.143f,alloy(navy));
            a.plaque(q.pitch(-quarter),{0,-.434f,.102f},1,.057f,alloy(enamel));
            if(a.n.rolls(.71f))cap(a,q.shift({0,.076f,.201f}),.979f,.51f,a.n.range(.093f,.28f));
            if((x+3*z+j)%9==0) {
                a.rod(q,{0,.031f,.126f},{0,.77f,.126f},.047f,alloy(polarPaint),5);
                a.rod(q,{0,.52f,.126f},{0,.649f,.126f},.052f,powder(firn),5,false);
                a.box(q,{0,.773f,.126f},{.12f,.119f,.12f},glow(heater,1.6f));
                if((x+3*z+j)%36==0)a.spill(q,{0,.773f,.188f},heater,3.67f,2.41f);
            }
        }
        return;
    }
    if(distance>8.f)return;
    const Frame bank=f.shift({0,y-.089f,0});
    if(a.n.rolls(.102f)) {
        const float h=std::min(.46f*distance,a.n.range(.46f,1.62f));
        slab(a,bank.yawed(.47f),.87f,.68f,h);
        slab(a,bank.shift({-.39f,0,.23f}).yawed(.79f),.52f,.48f,h*.53f);
    } else if(a.n.rolls(.11f)) {
        cap(a,bank.yawed(.44f),1.75f,.67f,a.n.range(.17f,.41f));
    }
}

// Survey calibrations and broken azimuth tracks. A large gap on each side
// keeps the instrument scale visually distinct from a combat warning rim.
void court(Shop& a,const Frame& f,int room,int plan) {
    const auto axis=f.roll(.173f*(plan-1)+(room%2?.424f:0.f));
    const float radius=room==4?6.73f:room==0?4.63f:4.07f+.38f*room;
    const int arms=room==2?6:room==4?8:4;
    for(int i=0;i<arms;++i) {
        const Frame q=axis.roll(i*tau/arms);
        const float sweep=.68f*tau/arms;
        a.arc(q,radius,.268f,-sweep*.5f,sweep,alloy(navy),12);
        a.arc(q.shift({0,0,.003f}),radius-.078f,.041f,-sweep*.5f,sweep,alloy(enamel),12);
        for(int j=-3;j<=3;++j) {
            const auto tick=q.roll(sweep*j*.121f);
            a.plaque(tick,{radius+.064f,0,.005f},j%3?.11f:.27f,.037f,alloy(j?zinc:polarPaint));
        }
        a.line(q.shift({0,0,.004f}),{{radius-.38f,-.197f},{radius-.62f,0},{radius-.38f,.197f}},
               .077f,alloy(polarPaint));
        if(room==4 || i%2==0) {
            a.plaque(q,{radius+.59f,0,.003f},.48f,.316f,alloy(navy));
            for(int j=-1;j<=1;++j)
                a.plaque(q,{radius+.591f+j*.12f,0,.006f},.056f,.212f,
                         j==0?glow(heater,.73f):alloy(polarPaint));
        }
        if(room==1 || room==3) {
            for(float s:{-1.f,1.f})
                a.plaque(q,{radius-1.32f,s*.271f,.003f},1.29f,.081f,alloy(enamel));
        }
    }
    // Sleet Line has a parking stand for the missing snowcat, just behind
    // the landing point. Offset the bay number from the player's boots.
    if(room==0 || room==1) {
        for(float s:{-1.f,1.f}) {
            Frame rail=f.shift({1.61f*s,-5.31f,.007f});
            a.line(rail,{{-.4f*s,-1.92f},{0,-1.92f},{0,1.89f},{-.39f*s,1.89f}},.084f,stone(polarPaint));
            for(int i=-4;i<=4;++i)
                a.bar(rail,{.13f*s,.381f*i},{.42f*s,.381f*i+.14f},.093f,alloy(navy));
            // Recessed induction heaters flank the empty docking cradle.
            const auto trough=rail.shift({.61f*s,-.28f,.004f});
            a.plaque(trough,{},.262f,1.54f,alloy(navy));
            for(int j=-3;j<=3;++j) {
                const bool lit=s<0 || j%3==0;
                a.plaque(trough,{0,.191f*j,.006f},.167f,.087f,lit?glow(heater,1.37f):alloy(furnace));
            }
            a.spill(trough,{0,0,.415f},heater,3.53f,s<0?3.06f:1.61f);
        }
    }
    const Frame stamp=f.shift({room==0?-3.16f:-1.4f,-4.19f,.009f});
    mark(a,stamp,Theme::Frost,.724f,stone(enamel));
    a.number(stamp.shift({.916f,-.39f,0}),room+1,.81f,stone(furnace));
}

// The reflector is a true dished surface with a separate rear skirt, radial
// supports and a receiver suspended at the focus. A jammed lower petal has
// accumulated snow while the heaters keep the rest of the aperture clear.
void reflector(Shop& a,const Frame& f,float r,int plan,bool close) {
    const int segments=close?24:12;
    const int rings=close?3:2;
    const float pitch=tau/segments;
    const float depth=.29f+.058f*plan;
    auto point=[&](int i,float radius,float offset=0.f) {
        const auto v=dir(pitch*i)*radius;
        return f.at({r*v.x,r*v.z,r*(depth*radius*radius+offset)});
    };
    for(int i=0;i<segments;++i) {
        const bool frozen=i>=segments*2/3 && i<=segments*5/6;
        const bool missing=plan==2 && (i==1 || i+2==segments);
        const C paint=i%3==0?enamel:navy;
        for(int j=0;j<rings;++j) {
            if(missing && j+1==rings)continue;
            const float inner=.137f+.863f*j/rings,outer=.137f+.863f*(j+1)/rings;
            const Mat inside=glass(i%3?ink(0x365974):ink(0x417697),.024f);
            const Mat m=frozen && j+1==rings?powder():j==0?inside:alloy(paint);
            a.geo.quad(point(i,inner),point(i,outer),point(i+1,outer),point(i+1,inner),m);
        }
        if(missing)continue;
        const Mat edge=frozen?powder(firn):alloy(i%4?steelBlue:polarPaint);
        a.geo.quad(point(i,1.f,-.088f),point(i+1,1.f,-.088f),point(i+1,1.f),point(i,1.f),edge);
        if(i%2==0) {
            const Mat band=frozen?powder():glow(signalIce,close?1.21f:.69f);
            a.geo.quad(point(i,.964f,.008f),point(i,1.01f,.008f),
                       point(i+1,1.01f,.008f),point(i+1,.964f,.008f),band);
        }
        if(close && i%2==0) {
            for(int j=0;j<rings;++j) {
                const float lo=.137f+.863f*j/rings,hi=.137f+.863f*(j+1)/rings;
                a.geo.tube(point(i,lo,.003f),point(i,hi,.003f),.011f*r,.013f*r,alloy(zinc),4,false);
            }
            a.geo.tube(point(i,.137f,-.18f),point(i,.99f,-.072f),.028f*r,.017f*r,alloy(navy),4,false);
        }
    }
    a.cone(f,{0,0,-.243f*r},{0,0,.023f*r},.207f*r,.152f*r,alloy(polarPaint),10);
    a.arc(f.shift({0,0,.027f*r}),.136f*r,.043f*r,0,tau,glow(heater,1.63f),12);
    for(int k=0;k<3;++k) {
        const auto q=f.roll(quarter+k*tau/3);
        a.rod(q,{.841f*r,0,.724f*depth*r},{.049f*r,0,.687f*r},.021f*r,alloy(firn),5,false);
    }
    a.cone(f,{0,0,.614f*r},{0,0,.776f*r},.128f*r,.089f*r,alloy(polarPaint),8);
    a.disc(f.shift({0,0,.781f*r}),.072f*r,glow(heater,2.53f),8);
}

void dish(Shop& a,const Frame& f,float r,float top,int plan,bool close) {
    const float y=top-r*(1.03f+.063f*plan);
    const auto instrument=f.shift({0,y,-.067f*r}).yawed(.193f*(plan-1)).pitch(-.52f-.19f*plan);
    a.cone(f,{0,-.19f,0},{0,y,-.14f*r},.296f*r,.147f*r,alloy(navy),8);
    for(float s:{-1.f,1.f}) {
        const float x=.414f*s*r;
        a.rod(f,{x,0,-.23f*r},{x*.57f,y*.92f,-.121f*r},.059f*r,alloy(polarPaint),5,false);
        if(close)a.rod(f,{x,.145f,.234f*r},{x*.57f,y*.69f,-.112f*r},.043f*r,alloy(zinc),5,false);
    }
    a.rod(f,{-.34f*r,y,-.14f*r},{.34f*r,y,-.14f*r},.141f*r,alloy(steelBlue),8);
    if(close) {
        a.rod(f,{0,.32f*y,-.045f*r},{0,.32f*y+.12f,-.045f*r},.268f*r,alloy(polarPaint),9);
        a.lead(f,{-.423f*r,.239f,0},{-.28f*r,y,-.117f*r},.16f*y,.026f,alloy(tar));
        a.spill(instrument,{0,0,.66f*r},signalIce,2.71f*r,2.79f);
    }
    reflector(a,instrument,r,plan,close);
}

// The vane-shaped heat exchanger can be read from overhead even where its
// housing is cut down beside an escape route. Insulation has iced over, but
// each return tube is still orange at the root.
void heaterBank(Shop& a,const Frame& f,float w,float d,float h) {
    const float height=std::min(h,1.51f);
    a.hull(f,{0,.081f,0},{w-.043f,.209f,d-.041f},.136f,alloy(navy));
    a.hull(f,{0,height*.43f,0},{w*.856f,height*.72f,d*.756f},.117f,alloy(furnace));
    a.box(f,{0,height*.55f,.372f*d},{w*.711f,.368f*height,.093f},alloy(tar));
    const int ribs=w>2.f?8:6;
    for(int j=0;j<ribs;++j) {
        const float x=w*.657f*((j+.5f)/ribs-.5f);
        a.plaque(f,{x,height*.54f,.372f*d+.051f},.038f,height*.273f,
                 j==ribs-2?alloy(steel):glow(heater,1.32f));
    }
    const Frame top=f.shift({0,.802f*height,0});
    a.hull(top,{0,0,0},{w*.916f,.132f,d*.79f},.129f,alloy(enamel));
    cap(a,top.shift({-.116f*w,.064f,0}),w*.687f,d*.795f,.141f);
    const auto cover=top.shift({.295f*w,.069f,.01f}).pitch(-quarter);
    a.vents(cover,.209f*w,.49f*d,5);
    for(float s:{-1.f,1.f})
        a.rod(f,{.424f*w*s,.132f,.354f*d},{.424f*w*s,height*.81f,.354f*d},.045f,alloy(zinc),5);
    a.spill(f,{0,height*.46f,d*.549f},heater,3.71f,3.92f);
}

void sled(Shop& a,const Frame& f,float w,float d,bool stripped) {
    const float track=.332f*d;
    a.hull(f,{0,.067f,0},{w-.049f,.187f,d-.045f},.167f,alloy(navy));
    for(float s:{-1.f,1.f}) {
        const auto bogie=f.shift({0,.329f,track*s});
        a.hull(bogie,{0,0,0},{.846f*w,.39f,.181f*d},.16f,alloy(rubber));
        for(int j=-4;j<=4;++j) {
            const auto t=bogie.shift({.083f*w*j,0,0});
            a.box(t,{0,.194f,0},{.038f,.057f,.175f*d},alloy(steel));
            if(j%2==0) {
                a.rod(t,{0,0,.081f*s*d},{0,0,.1f*s*d},.144f,alloy(enamel),7);
                a.rod(t,{0,0,.1f*s*d},{0,0,.105f*s*d},.073f,alloy(navy),7);
            }
        }
    }
    a.hull(f,{0,.538f,0},{.811f*w,.337f,.574f*d},.177f,alloy(polarPaint));
    a.hull(f,{.129f*w,.814f,0},{.349f*w,.499f,.517f*d},.136f,glass(ink(0x284566)));
    for(float s:{-1.f,1.f}) {
        const float z=.237f*d*s;
        a.rod(f,{.335f*w,.632f,z},{.246f*w,1.058f,z},.044f,alloy(navy),6);
        a.rod(f,{-.063f*w,.653f,z},{-.031f*w,1.071f,z},.047f,alloy(polarPaint),6);
        a.box(f,{.404f*w,.562f,z},{.082f,.132f,.252f},s<0 && stripped?glass(tar):glow(heater,1.63f));
    }
    a.hull(f,{.104f*w,1.071f,0},{.381f*w,.089f,.573f*d},.113f,alloy(navy));
    cap(a,f.shift({.104f*w,1.112f,0}),.397f*w,.585f*d,.184f);
    if(stripped) {
        salvagers::bedroll(a,f.shift({-.248f*w,.859f,0}).yawed(quarter),.179f,salvagers::oilskin);
        a.lead(f,{-.289f*w,.787f,.236f*d},{-.39f*w,.322f,.396f*d},.203f,.027f,alloy(rubber));
    } else {
        a.hull(f,{-.226f*w,.819f,0},{.273f*w,.31f,.446f*d},.079f,alloy(steelBlue));
        cap(a,f.shift({-.225f*w,.963f,0}),.273f*w,.449f*d,.096f);
        for(float s:{-1.f,1.f})
            a.box(f,{-.213f*w,.863f,.119f*d*s},{.289f*w,.361f,.061f},alloy(furnace));
    }
    // The curved plough is still down.
    for(float s:{-1.f,1.f}) {
        a.rod(f,{.31f*w,.31f,.17f*d*s},{.447f*w,.386f,.236f*d*s},.049f,alloy(zinc),6,false);
        const auto lo=f.at({.472f*w,.172f,0}),hi=f.at({.456f*w,.57f,0});
        const auto end=f.at({.427f*w,.17f,.443f*d*s}),lip=f.at({.394f*w,.59f,.443f*d*s});
        a.geo.quad(lo,end,lip,hi,alloy(furnace));
        a.geo.tube(lip,hi,.048f,.048f,powder(firn),5,false);
    }
    a.spill(f,{.501f*w,.61f,.19f*d},heater,3.47f,2.73f);
}

// Sleet Line. The sealed pressure door is recessed between two heated
// jambs. Split the snow load around the still-live route display.
void airlock(Shop& a,const Frame& f,float w,float d,float h,int plan) {
    const float top=std::min(h,4.91f)*(.747f+.068f*plan);
    const auto gate=f.shift({0,0,-.077f*d});
    a.hull(gate,{0,top*.5f,0},{w*.916f,top,.661f*d},.217f,alloy(navy));
    const auto face=gate.shift({0,0,.337f*d});
    a.plaque(face,{0,.444f*top,0},.611f*w,.769f*top,alloy(cavity));
    for(float s:{-1.f,1.f}) {
        const auto leaf=face.shift({s*.149f*w,0,.011f});
        a.plaque(leaf,{0,.444f*top,0},.291f*w,.721f*top,alloy(enamel));
        for(int j=0;j<5;++j)
            a.plaque(leaf,{0,(.231f+.091f*j)*top,.006f},.289f*w,.026f,alloy(navy));
        a.plaque(leaf,{0,.693f*top,.008f},.211f*w,.098f*top,glass(vitrified,.054f));
        a.plaque(leaf,{-.129f*s*w,.43f*top,.013f},.046f,.594f*top,glow(heater,.91f));
        const Frame jamb=face.shift({s*.378f*w,0,.021f});
        a.hull(jamb,{0,top*.47f,0},{.135f*w,.93f*top,.264f*d},.085f,alloy(polarPaint));
        for(int j=0;j<4;++j) {
            const float level=(.202f+.155f*j)*top;
            a.box(jamb,{0,level,.136f*d},{.126f*w,.074f,.115f},alloy(navy));
            a.plaque(jamb,{0,level,.136f*d+.062f},.071f*w,.041f,j==plan?glow(heater,1.82f):alloy(zinc));
        }
        cap(a,jamb.shift({0,.925f*top,0}),.141f*w,.268f*d,.143f);
    }
    const Frame arch=face.shift({0,.871f*top,.09f*d});
    a.hull(arch,{0,0,0},{.73f*w,.461f,.113f*d},.081f,alloy(flint));
    const Frame readout=arch.shift({0,0,.058f*d});
    mark(a,readout.shift({-.245f*w,0,.011f}),Theme::Frost,.184f,glow(heater,1.8f));
    for(int j=0;j<7;++j)
        a.plaque(readout,{(.068f*j-.127f)*w,0,.011f},.039f*w,.067f+.037f*(j%3),
                 j<3+plan?glow(signalIce,1.12f):alloy(steel));
    a.hull(gate,{0,top,0},{.96f*w,.198f,.824f*d},.183f,alloy(steelBlue));
    cap(a,gate.shift({0,top+.091f,0}),.961f*w,.829f*d,.228f);
    icicles(a,gate.shift({-.18f*w,top,.418f*d}),.51f*w,10,.461f);
    a.spill(readout,{0,-.54f,.32f},heater,4.81f,4.23f);
    const float radius=.16f*w;
    const float x=(plan-1)*.234f*w;
    dish(a,gate.shift({x,top+.18f,0}),radius,1.44f+.13f*plan,plan,false);
}

// White Docks. Rows of evacuated cryogenic flasks, their remaining pressure
// visible through narrow illuminated sight glasses and an exposed manifold.
void flasks(Shop& a,const Frame& f,float w,float d,float h,int plan) {
    const int count=plan==2?3:2;
    const float r=.397f*w/count;
    const float high=std::min(h*.84f,3.61f+.32f*plan);
    for(int j=0;j<count;++j) {
        const float x=w*.879f*((j+.5f)/count-.5f);
        const auto q=f.shift({x,.113f,-.081f*d});
        const float y=high*(j==plan%count?1.f:.68f);
        a.rod(q,{0,0,0},{0,y,0},r,alloy(enamel),12);
        for(float band:{.097f,.713f,.947f})
            a.rod(q,{0,y*band,0},{0,y*band+.119f,0},r*1.084f,alloy(band>.87f?polarPaint:navy),12);
        a.cone(q,{0,y,0},{0,y+.213f,0},r,.691f*r,alloy(zinc),12);
        cap(a,q.shift({0,y+.198f,0}),r*1.47f,r*1.46f,.151f);
        auto gauge=q.shift({0,.436f*y,r});
        a.box(gauge,{0,0,0},{.436f*r,.477f*y,.089f},alloy(navy));
        for(int k=0;k<8;++k)
            a.plaque(gauge,{0,(k-3.5f)*y*.052f,.047f},.261f*r,.025f*y,
                     k<3+j?glow(signalIce,1.45f):alloy(steel));
        a.rod(q,{0,.126f*y,.85f*r},{0,.126f*y,.319f*d},.071f,alloy(brass),6);
        icicles(a,q.shift({-.384f*r,.743f*y,.906f*r}),.644f*r,4,.56f);
    }
    const Frame manifold=f.shift({0,.351f,.323f*d});
    a.rod(manifold,{-.39f*w,0,0},{.39f*w,0,0},.121f,alloy(polarPaint),8);
    for(float s:{-1.f,1.f})
        a.rod(manifold,{s*.361f*w,-.196f,0},{s*.361f*w,.244f,0},.106f,alloy(navy),7);
    a.spill(manifold,{0,.91f,-.13f},signalIce,4.19f,3.17f);
}

void windbreak(Shop& a,const Frame& f,float w,float d,float h,int plan) {
    const float high=std::min(h*.812f,4.28f);
    const float pitch=.91f*w/5;
    for(int j=-2;j<=2;++j) {
        const bool broken=j+1==plan;
        const float height=high*(broken?.49f:.901f+.039f*j);
        const Frame hinge=f.shift({pitch*j,.122f,-.123f*d});
        const auto leaf=hinge.pitch(broken?.39f:-.079f);
        a.hull(leaf,{0,.5f*height,0},{.901f*pitch,height,.261f*d},.093f,alloy(navy));
        for(int k=0;k<6;++k) {
            auto louvre=leaf.shift({0,(.147f*k+.123f)*height,.153f*d}).pitch(-.191f);
            a.box(louvre,{0,0,0},{.883f*pitch,.126f*height,.092f},alloy(k==3?polarPaint:enamel));
            a.box(louvre,{0,.052f*height,.047f},{.882f*pitch,.037f,.036f},powder(firn));
        }
        cap(a,leaf.shift({0,height,0}),pitch*.96f,d*.349f,.144f);
        if(!broken)icicles(a,leaf.shift({0,height,.179f*d}),.73f*pitch,5,.52f);
        a.rod(hinge,{0,0,.472f*d},{0,height*.666f,.084f*d},.066f,alloy(steel),5,false);
        a.rod(hinge,{0,0,.47f*d},{0,.248f,.412f*d},.109f,alloy(polarPaint),6);
    }
    for(float s:{-1.f,1.f}) {
        auto mast=f.shift({.46f*w*s,0,.232f*d});
        a.rod(mast,{0,.129f,0},{0,high,0},.079f,alloy(polarPaint),6);
        beacon(a,mast.shift({0,high,.071f}),.243f,heater);
    }
    a.spill(f,{0,1.11f,.533f*d},heater,4.12f,2.9f);
}

void object(Shop& a,const Frame& f,const Prop& p,float w,float d,float h,int room,bool landmark,int plan) {
    if(!landmark && p.kind==PropKind::Vehicle) {sled(a,f,w,d,false);return;}
    if(!landmark && p.kind==PropKind::Kiosk) {heaterBank(a,f,w,d,h);return;}
    a.hull(f,{0,.061f,0},{w-.036f,.217f,d-.036f},.177f,alloy(navy));
    cap(a,f.shift({-.061f*w,.164f,.203f*d}),w*.828f,.541f*d,.147f);
    if(landmark) {
        if(room==0) {airlock(a,f,w,d,h,plan);return;}
        if(room==1) {flasks(a,f,w,d,h,plan);return;}
        if(room==3) {windbreak(a,f,w,d,h,plan);return;}
        // Lens Bank's twin apertures become a single monumental dish in the
        // Polar Eye. The outboard antennae fit the long axis of the plinth.
        const bool polar=room==4;
        const int n=polar?1:2;
        for(int j=0;j<n;++j) {
            const float x=polar?0:(j?1.f:-1.f)*.238f*w;
            const float r=std::min(polar?.438f*d:.209f*w,.416f*h);
            const float height=std::min(h-.19f,polar?5.19f+.57f*plan:2.71f+.37f*((plan+j)%3));
            const auto receiver=f.shift({x,.165f,0}).yawed(polar?0.f:j?.24f:-.24f);
            dish(a,receiver,r,height,(plan+j)%3,true);
        }
        if(polar) {
            for(float s:{-1.f,1.f}) {
                auto leg=f.shift({s*.392f*w,0,-.207f*d});
                const float y=std::min(h-.29f,(s<0?4.76f:3.61f)+.251f*plan);
                a.cone(leg,{0,.11f,0},{0,y,0},.27f,.079f,alloy(navy),7);
                for(int k=0;k<5;++k) {
                    const float t=(.17f*k+.167f)*y;
                    a.box(leg,{0,t,0},{.614f-.058f*k,.079f,.224f},alloy(polarPaint));
                }
                beacon(a,leg.shift({0,y,.045f}),.31f,heater);
                loop(a,f,{s*.392f*w,y,-.207f*d},{0,.61f*y,-.23f},.39f*y,enamel);
            }
        }
        return;
    }
    if(p.kind==PropKind::Pylon) {
        const auto foot=towardsCamera(p.center,.139f);
        const float top=std::min(h-.156f,2.96f+.21f*plan);
        const float r=std::min(.386f*d,top*.411f);
        dish(a,foot,r,top,plan,false);
        beacon(a,foot.shift({0,.253f,.247f*d}),.472f,heater);
        a.spill(foot,{0,.461f,.349f*d},heater,3.47f,2.84f);
        return;
    }
    const float level=std::min(h*.808f,1.35f);
    for(int j=0;j<4;++j) {
        const float x=w*(j-1.5f)*.216f;
        auto q=f.shift({x,.169f,(j%2?.121f:-.113f)*d}).yawed(a.n.range(-.21f,.17f));
        slab(a,q,w*.259f,.573f*d,level*a.n.range(.58f,1.f));
    }
    // The exposed end of an abandoned survey stake identifies the scale of
    // the ice pile and gives the player a warm edge to navigate around.
    auto stake=f.shift({-.303f*w,.23f,.319f*d}).roll(.261f);
    a.rod(stake,{0,0,0},{0,.663f,0},.053f,alloy(polarPaint),5);
    a.rod(stake,{0,.581f,0},{0,.679f,0},.064f,glow(heater,1.29f),5);
}

void horizon(Shop& a,const Frame& f,float w,float h) {
    const int plan=a.n.index(3);
    if(plan==0) {
        slab(a,f.shift({-.162f*w,-.221f,-.082f*w}),.57f*w,.646f*w,h*.82f);
        slab(a,f.shift({.231f*w,-.163f,.091f*w}),.441f*w,.47f*w,h*.59f);
    } else if(plan==1) {
        const float r=std::min(.435f*w,.371f*h);
        dish(a,f,r,h,a.n.index(3),false);
    } else {
        // A dark-sided, snow-loaded relay hall, with only one occupied tier.
        const float roof=.679f*h;
        a.hull(f,{0,.5f*roof-.419f,0},{.888f*w,roof+.839f,.638f*w},.293f,alloy(flint));
        cap(a,f.shift({0,roof,0}),.927f*w,.688f*w,.241f);
        a.plaque(f,{0,roof*.718f,.321f*w},.741f*w,.289f,glass(cavity));
        for(int j=-3;j<=3;++j) {
            a.plaque(f,{.101f*w*j,roof*.718f,.325f*w},.074f*w,.191f,
                     j==1 || j==-2?glow(heater,.96f):glass(iceFace,.17f));
        }
        auto tower=f.shift({-.26f*w,roof,0});
        a.rod(tower,{0,0,0},{0,h-roof,0},.053f,alloy(polarPaint),5);
        a.box(tower,{0,h-roof,0},{.102f,.113f,.121f},glow(heater,1.28f));
    }
}
} // namespace rime
