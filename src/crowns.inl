// Each district recovers a different machine from the same six-legged
// chassis. The chest bore, red stage lights and striking fingers stay bare.
namespace crowns {
constexpr Ink verdigris{0x327e77,.141f,Surface::Metal}, cast{0xad7743,.132f,Surface::Metal};
constexpr Ink goldLeaf{0xf0c784,.226f,Surface::Metal}, ocean{0x1a535c,.087f,Surface::Metal};
constexpr Ink nacre{0xd4d8f7,.196f,Surface::Glass}, dusk{0x514471,.086f,Surface::Metal};
constexpr Ink prism{0x9884dd,.21f,Surface::Glass}, graphite{0x282633,.042f,Surface::Metal};
constexpr Ink furnace{0xc95723,.117f,Surface::Metal}, slag{0x783a25,.088f,Surface::Metal};
constexpr Ink amber{0xffad37,.261f,Surface::Metal}, coke{0x383638,.052f,Surface::Metal};

struct Armor { Ink shell,trim,sleeve; };
constexpr Armor armorFor(Theme theme) {
    switch(theme) {
        case Theme::Brine: return {verdigris,cast,ocean};
        case Theme::Glass: return {nacre,goldLeaf,dusk};
        case Theme::Graveyard: return {furnace,slag,coke};
        default: return {plate,oxide,oil};
    }
}

Ink channel(Theme theme,const Matriarch& b) {
    const float light=1.09f+.32f*b.pulse+.18f*b.open;
    if(theme==Theme::Brine)return {0x24eed6,light};
    if(theme==Theme::Glass)return {0xbd72ff,light};
    return {0xff6b13,light};
}

void gauntlet(Sculpt& m,const Pose& p,const Matriarch& b,Theme theme,P elbow,P palm,P side) {
    if(theme==Theme::Salt)return;
    const auto start=mix(elbow,palm,.11f)+side*.273f;
    const auto end=mix(elbow,palm,.77f)+side*.234f;
    const auto core=channel(theme,b);
    if(theme==Theme::Brine) {
        // Paired capillaries bend with the elbow, feeding the piston cuff.
        const auto flow=start+X*.341f;
        const auto stop=end+X*.323f;
        m.hose(flow,flow-X*.12f+side*.18f,stop+side*.183f,stop,.069f,cast,5);
        m.hose(flow,flow+side*.117f,stop+X*.044f+side*.102f,stop,.036f,core,5);
        m.rod(start,flow,.119f,.127f,verdigris,6);
        m.rod(end,stop,.133f,.109f,verdigris,6);
    } else if(theme==Theme::Glass) {
        const auto blade=start+side*(.57f+.153f*p.coil)+Y*.363f+X*.093f;
        m.wedge(start-X*.134f,blade,end+X*.103f,start+X*.217f,.109f,dusk,nacre);
        m.wedge(start,blade-X*.09f-Y*.167f,end,start+X*.094f,.056f,prism,goldLeaf);
        m.line(start+X*.194f,blade,.024f,core);
    } else {
        const auto a=start+X*.098f,c=end+X*.15f;
        casing(m,a,c,.26f,.254f,furnace,.91f,side);
        P u,v;
        Sculpt::frame(c-a,side,u,v);
        // Inset diagonal stripes follow the clipped face of the bracer.
        const auto band=[&](float t,float z) {
            return m.world(mix(a,c,t)+(u*z-v*(.257f*side.z))*(1-.09f*t));
        };
        for(int j=0;j<3;++j) {
            const float t=.063f+j*.296f;
            const auto l=band(t,-.137f),r=band(t+.142f,.137f);
            const auto q=band(t+.253f,.137f),s=band(t+.111f,-.137f);
            const auto ink=j==2?amber:coke;
            m.face(l,r,q,ink); m.face(l,q,s,ink);
        }
        for(int i=0;i<3;++i) {
            const auto bar=mix(start,end,.147f+i*.22f)+side*.216f;
            m.rod(bar-X*.041f,bar+X*.291f+side*.043f,.062f,.039f,i==2?amber:coke,4);
        }
    }
}

// Reinforce the silhouette at the face. All three masks stop above the
// red eye sockets and leave the centerline between mask and muzzle free.
void brow(Sculpt& m,const Matriarch& b,Theme theme) {
    const auto base=b.head;
    const auto front=base+P{.511f,.277f,0};
    const auto high=base+P{.133f,.546f,0};
    const auto signal=channel(theme,b);
    if(theme==Theme::Glass) {
        for(float s:{-1.f,1.f}) {
            const auto side=Z*s;
            const auto corner=base+P{.176f,.32f,s*.527f};
            const auto spur=base+P{-.073f,.724f+.127f*b.open,s*.518f};
            m.wedge(front,corner,spur,high,.069f,goldLeaf,prism);
            m.wedge(corner,base+P{.139f,.226f,s*.472f},base+P{.534f,-.231f,s*.371f},
                    base+P{.29f,.177f,s*.403f},.077f,dusk,nacre);
            m.line(corner,spur,.027f,signal);
        }
        m.wedge(front+X*.106f,high-Z*.165f,high+P{-.207f,.401f,0},
                high+Z*.165f,.074f,prism,nacre);
    } else if(theme==Theme::Brine) {
        const auto axis=unit(P{.68f,1,0});
        const auto pivot=mix(front,high,.548f);
        m.rod(pivot-axis*.198f,pivot+axis*.091f,.413f,.287f,verdigris,10);
        m.rod(pivot+axis*.087f,pivot+axis*.124f,.292f,.259f,cast,10);
        m.rod(pivot+axis*.122f,pivot+axis*.13f,.211f,.207f,ocean,10);
        m.rod(pivot+axis*.13f,pivot+axis*.143f,.129f,.127f,signal,8);
        for(float s:{-1.f,1.f}) {
            const auto cheek=base+P{.229f,-.046f,s*.449f};
            m.rod(cheek,cheek+X*.132f,.148f,.113f,cast,6);
            m.hose(cheek,cheek+P{-.21f,-.48f,.427f*s},base+P{-.576f,.163f,1.077f*s},
                   b.thorax+P{-.527f,.638f,1.163f*s},.086f,ocean,5);
        }
    } else {
        const auto bar=high+P{.129f,-.102f,0};
        casing(m,bar-Z*.47f,bar+Z*.47f,.117f,.239f,slag,1,unit(P{.54f,1,0}));
        casing(m,front-Z*.374f,front+Z*.374f,.066f,.127f,coke);
        for(float s:{-1.f,1.f}) {
            auto temple=base+P{.243f,.141f,s*.456f};
            auto jaw=temple+P{.236f,-.432f,-.149f*s};
            m.wedge(front,temple+Y*.134f,bar+Z*(s*.486f),high,.063f,furnace,amber);
            m.wedge(temple-X*.083f,temple+Y*.183f,jaw,jaw-X*.126f,.09f,coke,furnace);
            m.rod(temple,temple+Z*(.116f*s),.141f,.108f,slag,6);
            m.line(temple+Z*(.112f*s),temple+Z*(.136f*s),.063f,amber);
            const auto shoulder=b.thorax+P{-.284f,.826f,s*.946f};
            m.hose(temple-Z*(.074f*s),temple+P{-.171f,-.467f,.256f*s},
                   shoulder+P{.537f,-.237f,0},shoulder,.073f,coke,5);
        }
        m.line(front-X*.127f+Y*.185f,high+Y*.103f,.051f,signal);
    }
}

// A bronze diving bell swings in a gimbal between two pressure vessels.
// The striker has its own shorter pendulum and lags the shell on release.
void drownedBell(Sculpt& m,const Pose& p,const Matriarch& b) {
    const auto flow=channel(Theme::Brine,b);
    const float pressure=.098f*p.coil+.11f*b.open;
    const auto pivot=b.head+P{-1.567f,1.504f+.058f*b.open,0};
    const auto up=unit(P{-.43f,1,0});
    const auto forward=cross3(up,Z);
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        const auto root=b.thorax-X*.377f+side*1.082f+Y*.168f;
        const auto valve=pivot+side*(1.412f+pressure)+P{.176f,-.168f,0};
        const auto axis=unit(valve-root);
        const auto out=unit(cross3(axis,side))*s;
        auto section=[&](float t,float r) {
            return m.section(mix(root,valve,t),out*r,side*r,10);
        };
        if(m.dying)m.fall.nextPart();
        auto last=section(0,.243f);
        const auto ring=[&](float t,float r,Ink ink) {
            auto next=section(t,r);
            m.link(last,next,ink);
            last=next;
        };
        ring(.136f,.414f,bronze);ring(.25f,.428f,verdigris);
        ring(.294f,.433f,cast);ring(.701f,.407f,ocean);
        ring(.755f,.431f,cast);ring(.82f,.392f,verdigris);
        ring(.88f,.314f,cast);ring(.91f,.276f,flow);
        ring(.974f,.239f,bronze);
        m.cap(last,cast);
        m.rod(valve-axis*.11f,valve+axis*.053f,.195f,.187f,tyre,8);
        const auto cap=valve+axis*(.152f+pressure);
        m.rod(valve+axis*.041f,cap,.152f,.143f,cast,8);
        m.rod(cap,cap+axis*.016f,.102f,.089f,flow,8);
        // A metal cage leaves the two sight glasses exposed. The liquid
        // rises in the gauge while the beast loads its attack.
        const auto base=mix(root,valve,.301f),neck=mix(root,valve,.693f);
        for(float z:{-1.f,1.f}) {
            const auto offset=out*.328f+side*(.249f*z);
            m.line(base+offset,neck+offset,.064f,cast);
        }
        for(float z:{-1.f,1.f}) {
            const auto offset=out*(z*.409f);
            m.rod(base+offset,neck+offset,.109f,.09f,tyre,5);
            m.line(base+offset+out*(z*.059f),
                   mix(base,neck,.53f+.31f*p.charge+.089f*b.pulse)+offset+out*(z*.082f),.064f,flow);
        }
        const auto pin=pivot+side*.266f;
        casing(m,pin,valve,.087f,.13f,cast);
        m.line(pin+forward*.099f,valve+forward*.093f,.029f,flow);
        m.hose(base+side*.377f,base+side*1.26f-X*.287f,
               b.thorax+side*1.45f-Y*.738f,b.hub+side*.632f,.094f,verdigris,6);
        m.hose(neck+side*.289f,neck+side*.964f-Y*.273f,
               b.thorax+side*1.88f-X*.519f,b.thorax+side*1.224f,.046f,flow,6);
    }
    m.rod(pivot-Z*.341f,pivot+Z*.341f,.138f,.138f,verdigris,8);
    const float swing=.194f*std::sin(2.48f*p.clock)+.283f*p.hit-.146f*p.coil;
    const auto drop=unit(P{.38f+.25f*p.coil-.44f*b.slam+.36f*b.summon,-1,swing});
    const auto right=unit(cross3(X,drop)),face=unit(cross3(drop,right));
    auto circleAt=[&](float h,float r) {
        return m.section(pivot+drop*h,face*r,right*r,12);
    };
    if(m.dying)m.fall.nextPart();
    auto last=circleAt(.063f,.165f);
    const auto course=[&](float h,float r,Ink ink) {
        const auto next=circleAt(h,r);
        m.link(last,next,ink);
        last=next;
    };
    course(.193f,.214f,bronze);course(.291f,.391f,cast);
    course(.414f,.488f,verdigris);course(.465f,.491f,flow);
    course(.768f,.54f,cast);course(.989f,.687f,verdigris);
    course(1.055f,.796f,cast);course(1.123f,.803f,flow);
    course(1.172f,.782f,goldLeaf);course(1.156f,.651f,bronze);
    course(.845f,.43f,ocean);m.cap(last,tyre);
    for(int i=0;i<8;++i) {
        const auto radial=face*circle(8)[i].u+right*circle(8)[i].v;
        const auto line=pivot+drop*.513f+radial*.494f;
        m.wedge(line,line+drop*.19f+unit(cross3(radial,drop))*.088f+radial*.057f,
                pivot+drop*.902f+radial*.65f,line+drop*.19f-unit(cross3(radial,drop))*.088f+radial*.057f,
                .023f,bronze,i%2?goldLeaf:flow);
    }
    const auto hammer=pivot+drop*1.45f+Z*(.217f*std::sin(2.48f*p.clock-.861f)-.24f*p.hit);
    m.line(pivot+drop*.819f,hammer,.046f,bronze);
    m.pod(hammer-drop*.206f,hammer+drop*.183f,.154f,.162f,flow,8,X);
}

// A broken heliostat. The mirrors stay on individual radial spindles.
// Roll the panes about those axes so the two facets catch the sun in turn.
void mirrorSaint(Sculpt& m,const Pose& p,const Matriarch& b) {
    const auto violet=channel(Theme::Glass,b);
    const auto center=b.head+P{-.852f,.049f,0};
    const auto up=unit(P{-.997f,1,0});
    const auto face=cross3(up,Z);
    const float tilt=.043f*std::sin(.861f*p.clock)-.046f*p.hit;
    rail(m,center,up,Z,1.067f,.096f,-2.1f,4.2f,25,dusk);
    rail(m,center+face*.055f,up,Z,1.127f,.042f,-2.07f,4.14f,26,goldLeaf);
    for(int i=-2;i<=2;++i) {
        const float a=.806f*i-.306f+tilt*3.f;
        rail(m,center+face*.096f,up,Z,.989f,.032f,a,.573f,5,violet);
    }
    for(int i=-6;i<=6;++i) {
        const int k=std::abs(i);
        const float angle=.313f*i+tilt;
        const P radial=up*std::cos(angle)+Z*std::sin(angle);
        const P tangent=cross3(face,radial);
        const float roll=.393f*std::sin(1.327f*p.clock+.916f*i)+.551f*p.coil-.315f*p.hit;
        const P across=tangent*std::cos(roll)+face*std::sin(roll);
        const P normal=face*std::cos(roll)-tangent*std::sin(roll);
        const auto pin=center+radial*1.067f;
        const float extension=.166f*b.open+.177f*p.coil+.199f*b.summon+.046f*std::sin(p.clock*2.1f+.73f*i);
        const float span=(k==0?1.107f:k%2?.62f:k==4?1.45f:1.194f)+extension;
        const float width=k%2?.154f:.233f;
        const P pivot=pin+radial*(extension*.63f+.139f);
        const auto tip=pin+radial*span+across*(i%3==1?.069f:-.029f);
        const auto middle=mix(pivot,tip,.45f);
        m.rod(pin-face*.104f,pin+face*.147f,.096f,.079f,goldLeaf,6);
        m.line(pin+face*.14f,pin+face*.169f,.051f,violet);
        m.line(pin-radial*.156f,pivot+radial*.161f,.057f,graphite);
        // A missing corner and a staggered inner edge interrupt the
        // reflection. Narrow gold backing is visible between two panes.
        const P heel=pivot-across*(width*.29f);
        const P left=middle-across*width+radial*(width*.409f);
        const P right=middle+across*width-radial*(width*.261f);
        m.wedge(heel,left,tip,right,.101f,k%2?dusk:prism,k%2?goldLeaf:nacre);
        m.line(heel+face*.027f,left,.017f,goldLeaf);
        const P hinge=right+normal*.079f;
        const P knife=mix(tip,right,.19f)+across*(.52f*width)+normal*.064f;
        m.wedge(heel+normal*.043f,hinge,knife,middle+normal*.127f,.038f,
                k%2?nacre:goldLeaf,k%2?prism:dusk);
        m.line(hinge,knife,.018f,violet);
        if(k%2==0) {
            const auto rib=middle+normal*.093f;
            m.wedge(heel+normal*.074f,rib-across*.049f,tip+normal*.021f,
                    rib+across*.041f,.027f,dusk,violet);
            m.line(middle-normal*.103f,tip,.031f,goldLeaf);
        }
    }
}

// One mobile salvage yard. The counterweight is a twin-stack smelter.
// A trussed boom takes the opposite side and pays out on the downstroke.
void shipbreaker(Sculpt& m,const Pose& p,const Matriarch& b) {
    const auto heat=channel(Theme::Graveyard,b);
    const P heel=b.thorax+P{-.968f,1.376f,-1.267f};
    const P peak=heel+P{-.204f,1.136f,.81f};
    const P tip=heel+P{.666f,.747f+.32f*p.coil-.32f*p.hit+.176f*b.open,4.37f};
    const auto foot=b.thorax+P{-.42f,.016f,-.787f};
    const auto forward=unit(cross3(Y,tip-heel));
    const auto top=unit(cross3(tip-heel,forward));
    const auto truss=[&](float t) {
        return mix(heel,tip,t)+top*(.534f-.216f*t);
    };
    casing(m,foot,heel,.346f,.338f,coke,.78f,X);
    casing(m,heel,tip,.116f,.175f,furnace,.677f,top);
    casing(m,truss(0),truss(1),.079f,.131f,slag,.712f,top);
    casing(m,heel,peak,.158f,.149f,furnace,.642f,X);
    m.rod(peak-X*.153f,peak+X*.137f,.16f,.14f,coke,6);
    m.line(peak,truss(.92f),.036f,tyre);
    m.line(peak-X*.076f,truss(.62f)-X*.076f,.021f,steel);
    m.line(foot+P{-.362f,-.082f,1.469f},truss(.467f),.139f,coke);
    m.line(foot+P{-.275f,-.019f,1.616f},mix(heel,tip,.536f),.082f,amber);
    for(int i=0;i<6;++i) {
        const auto a=mix(heel,tip,i/6.f),b0=mix(heel,tip,(i+1)/6.f);
        const auto brace=truss((i+.5f)/6.f);
        m.line(a,brace,.079f,i==0?slag:furnace);
        m.line(brace,b0,.067f,coke);
        const auto lip=a+forward*(.168f-.008f*i);
        m.line(lip,lip+(b0-a)*.466f,.038f,i%2?amber:tyre);
    }
    // Cast ribs hold narrow windows on the burning coke. Their gaps
    // distinguish the counterweight from the open lattice of the jib.
    const auto box=heel+P{.102f,-.172f,-.312f};
    casing(m,box-Y*.527f,box+Y*.393f,.512f,.664f,slag,.922f,X);
    casing(m,box+Y*.341f,box+Y*.506f,.533f,.656f,furnace,.97f,X);
    casing(m,box-Y*.621f,box-Y*.472f,.539f,.681f,coke,.97f,X);
    for(float s:{-1.f,1.f}) {
        const auto front=box+X*(s*.481f)-Y*.092f;
        casing(m,front-Z*.479f,front+Z*.478f,.288f,.051f,coke);
        for(int i=-2;i<=2;++i) {
            const auto grating=front+Z*(.177f*i)+X*(s*.06f);
            m.rod(grating-Y*.177f,grating+Y*.194f,.044f,.056f,heat,4);
        }
        const auto mount=box+Y*.46f+Z*(s*.306f);
        const auto exhaust=mount+P{-.173f,.841f-.19f*s,.061f*s};
        const auto axis=unit(exhaust-mount);
        m.rod(mount,exhaust,.219f,.171f,coke,9);
        m.rod(exhaust-axis*.313f,exhaust-axis*.144f,.221f,.227f,furnace,8);
        m.rod(exhaust-axis*.141f,exhaust-axis*.068f,.19f,.207f,amber,8);
        m.rod(exhaust-axis*.068f,exhaust+axis*.086f,.218f,.236f,coke,9);
        m.rod(exhaust+axis*.086f,exhaust+axis*.094f,.162f,.156f,heat,9);
        m.rod(exhaust+axis*.093f,exhaust+axis*.109f,.102f,.112f,tyre,7);
    }
    m.hose(box-Z*.507f,box-Z*1.101f-Y*.689f,
           b.thorax-Z*1.603f-Y*.445f,b.hub-Z*.508f,.113f,bronze,7);

    const auto axle=tip+top*.103f;
    m.rod(axle-forward*.241f,axle+forward*.241f,.296f,.296f,coke,9);
    m.rod(axle-forward*.278f,axle+forward*.278f,.194f,.194f,furnace,9);
    m.rod(axle-forward*.293f,axle+forward*.293f,.108f,.108f,amber,8);
    const float sway=.132f*std::sin(2.037f*p.clock)+.134f*p.move-.173f*b.slam;
    const P down=unit(P{.12f+.29f*p.hit,-1,sway});
    const P hookTop=axle+down*(1.055f-.391f*p.coil+.417f*p.hit-.099f*b.open);
    for(float s:{-1.f,1.f}) {
        m.line(axle+Z*(s*.223f),hookTop+Z*(s*.107f),.044f,steel);
    }
    casing(m,hookTop-down*.14f,hookTop+down*.126f,.158f,.236f,furnace,.74f,forward);
    const P swivel=hookTop+down*.171f;
    m.rod(swivel-down*.11f,swivel+down*.107f,.154f,.133f,coke,7);
    // One hook with a faceted cross-section, a broad, worn outer bend
    // and a sharply reduced point. The eye stays on the pulley block.
    const auto side=unit(cross3(forward,down))*(-1);
    const auto center=swivel+down*.477f;
    Section prior{};
    if(m.dying)m.fall.nextPart();
    for(int i=0;i<=12;++i) {
        const float t=i/12.f;
        const float a=t*4.878f;
        const auto radial=side*std::sin(a)-down*std::cos(a);
        const float width=.139f+.037f*std::sin(a*.646f)-.112f*ramp(.67f,1.f,t);
        const auto point=center+radial*(.402f-.029f*std::sin(a*2));
        const auto sec=m.section(point,forward*(width*.85f),radial*width,5);
        if(i) {
            for(int j=0;j<5;++j) {
                const int k=(j+1)%5;
                const Ink body=i<3?furnace:i<10?coke:amber;
                const Ink edge=i<4?slag:i<9?furnace:heat;
                m.face(prior.p[j],prior.p[k],sec.p[k],(j==0||j==2)?edge:body);
                m.face(sec.p[k],sec.p[j],prior.p[j],body);
            }
        } else m.cap(sec,slag,true);
        if(i==12)m.tip(sec,point-down*.206f+side*.092f,heat);
        prior=sec;
    }
}

} // namespace crowns
