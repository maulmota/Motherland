// Rime Array service machines still wear their polar enamel. Floodline's
// pumps have grown a mantle over the metal. Both keep a warm warning light
// separate from the cold, much dimmer running lights.
namespace storm {
constexpr Ink midnight{0x162339,.039f,Surface::Metal}, glacier{0x30638b,.093f,Surface::Metal};
constexpr Ink snow{0xc7dee3,.112f,Surface::Metal}, blueIce{0x79bbd3,.156f,Surface::Metal};
constexpr Ink edge{0x77eeff,1.04f}, pilot{0xff531a,2.41f}, spark{0xffb62f,2.11f};
constexpr Ink kelp{0x124143,.066f,Surface::Metal}, patina{0x31928c,.139f,Surface::Metal};
constexpr Ink bronzeRim{0xcb8242,.139f,Surface::Metal}, mantle{0x53304a,.065f,Surface::Skin};
constexpr Ink gill{0x9e3854,.108f,Surface::Skin}, brine{0x45efc6,1.19f}, coral{0xff3347,2.38f};

// Blend at the source once per rig. Even with low emission a saturated
// strip picks up the hero's lights, so cool the pigment as well.
Ink dimLight(Ink full,Ink low,float quiet) {
    if(quiet<=0.f)return full;
    if(quiet>=1.f)return low;
    const auto channel=[&](int shift) {
        const int a=(full.rgb>>shift)&255,b=(low.rgb>>shift)&255;
        return unsigned(a+(b-a)*quiet+.5f)<<shift;
    };
    return {channel(16)|channel(8)|channel(0),full.heat+(low.heat-full.heat)*quiet,full.surface};
}

float pulse(float t,float start,float peak,float end) {
    return ramp(start,peak,t)*(1.f-ramp(peak,end,t));
}

// A recessed lamp with a raised optical centre. The same vertex is exposed
// to the FX pass even when the surrounding barrel has pitched or recoiled.
void lens(Sculpt& m,P center,P axis,float radius,Ink light,int n=8) {
    P u,v;
    Sculpt::frame(axis,Y,u,v);
    const auto seat=center-axis*(radius*.26f);
    m.rod(seat-axis*(radius*.38f),seat,radius*1.31f,radius*1.21f,tyre,n);
    m.tip(m.section(seat,u*radius,v*radius,n),center,light);
}

// SKATER. The back arm balances a hooked forearm blade. The leading hand
// opens away from the lane, cuts across the nose and runs past the hip.
struct Skater {
    Act a;
    P pelvis,spine,head,wrist,tip;
    float stroke,draw;
    Skater(const Pose& p,const Enemy& e):a(e,.62f) {
        const float lead=p.parts.handed;
        stroke=p.move*std::sin(tau*p.cycles);
        draw=a.wind-a.fire;
        const float dip=.14f*a.brace+.123f*p.entry.land+.058f*stroke*stroke;
        pelvis={-.116f-.126f*draw+.175f*a.fire,.94f-dip+.017f*p.breath,-.123f*stroke};
        spine=pelvis+P{.293f+.114f*p.move-.206f*p.flinch+.144f*a.fire,
                       .418f-.093f*p.move-.147f*draw-.086f*a.fire-.067f*p.flinch,
                       -.085f*stroke+lead*(.112f*draw-.172f*a.follow)};
        head=spine+P{.183f+.048f*p.move,.242f+.066f*p.flinch,-.044f*lead*a.fire};
        wrist=P{.018f-.26f*draw+.148f*a.fire+.071f*a.follow-.122f*lead*stroke,
                spine.y-.321f+.538f*draw+.026f*a.fire+.181f*a.follow,
                lead*(.51f+.21f*draw-.248f*a.fire-.344f*a.follow)};
        const float arc=2.47f-.63f*a.wind-2.159f*a.fire-1.04f*a.follow;
        tip=wrist+P{.832f*std::cos(arc),.149f+.245f*draw-.199f*a.fire,lead*.832f*std::sin(arc)};
    }
};

void skater(Sculpt& m,const Pose& p,const Enemy& e) {
    const Skater b(p,e);
    const Ink paint=p.parts.cuts==2?blueIce:snow;
    const auto strip=dimLight(edge,{0x649eb6,.216f},m.quiet);
    const auto visor=p.hot(pilot,.83f);
    const auto cowl=b.head-X*.115f+Y*.075f;
    const auto peak=cowl+P{-.517f*p.parts.crest,.174f+.086f*b.draw,0};
    m.pod(b.pelvis-Y*.211f,b.spine+Y*.122f,.179f,.203f,p.parts.hide,7,X);
    m.pod(b.pelvis-X*.119f,b.spine+X*.139f,.191f,.248f,midnight,6,Z);
    m.pod(b.spine-X*.083f,b.head+X*.219f,.194f,.159f,oil,6,Z);
    m.pod(cowl-X*.217f,b.head+P{.234f,.089f,0},.131f,.178f,paint,6);
    m.wedge(cowl-X*.11f,peak,cowl+Y*.124f,cowl+X*.186f,.062f,glacier,strip);
    m.line(b.head+P{.184f,.028f,-.111f},b.head+P{.184f,.028f,.111f},.059f,visor);
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        const bool lead=s==p.parts.handed;
        const auto hip=b.pelvis+side*.132f;
        // During a push the returning skate kicks out and rolls onto its
        // front pick. Both blades set parallel to the attack lane on launch.
        const P slide=p.foot(p.cycles+(s>0?.5f:0.f),.205f,.56f);
        const P sole=P{(lead?.136f:-.136f)*(1.f-p.move)*(1.f+b.a.brace),
                       .013f,s*(.247f+.118f*b.draw)}+slide+side*(slide.y*.92f);
        const auto ankle=sole+Y*.186f;
        const auto knee=joint(hip,ankle,X+side*(.41f+.279f*b.draw),.492f,.466f);
        m.pod(hip+Y*.071f,knee-X*.021f,.143f,.112f,glacier,5,side);
        m.rod(knee,ankle,.098f,.076f,midnight,5);
        m.pod(knee+X*.063f+Y*.091f,ankle+X*.069f,.095f,.113f,paint,5,side);
        m.rod(knee,knee+side*.121f,.089f,.062f,steel,5);
        m.line(knee+side*.119f,knee+side*.145f,.046f,lead?visor:strip);
        m.pod(ankle-X*.203f,sole+X*.285f+Y*.111f,.092f,.116f,midnight,5);
        const auto toe=sole+X*.36f+Y*.106f;
        const auto heel=sole-X*.38f+Y*(.068f+.47f*slide.y);
        m.wedge(heel,sole-X*.233f,sole+X*.244f,toe,.044f,glacier,strip);
        m.wedge(heel,ankle-X*.104f,ankle+X*.138f,toe,.052f,steel,blueIce);
        m.line(heel+side*.023f,sole-X*.233f+side*.023f+Y*.024f,.022f,strip);

        const auto shoulder=b.spine+side*.241f;
        const auto hand=lead?b.wrist:shoulder+P{-.34f-.31f*b.a.fire+.183f*s*b.stroke,
                                             -.26f+.241f*b.a.fire,s*(.213f+.193f*b.draw)};
        const auto elbow=joint(shoulder,hand,side*.611f-X-Y*.33f,.37f,.414f);
        m.rod(shoulder,elbow,.09f,.061f,tyre,5);
        m.pod(shoulder+X*.206f,shoulder-X*.312f+Y*.113f,.143f,.14f,lead?paint:glacier,5);
        m.rod(elbow,hand,.092f,.067f,glacier,5);
        m.pod(elbow+side*.051f,hand+side*.072f,.093f,.071f,paint,5);
        m.line(shoulder+side*.121f,shoulder+side*.139f-X*.228f+Y*.088f,.032f,lead?visor:strip);
        // The long tapered edge retains a dark spine against bright snow.
        const auto point=lead?b.tip:hand-X*.596f+side*.151f+Y*.192f;
        const auto ridge=mix(hand,point,.42f)+Y*(lead?.212f:.133f);
        const auto heelGuard=hand+Y*.123f;
        m.wedge(heelGuard,hand-Y*.077f,point,ridge,.068f,midnight,blueIce);
        const auto hook=mix(hand,point,.61f)-Y*.093f;
        m.wedge(hand-Y*.077f,hook,point,ridge-Y*.109f,.047f,glacier,lead?strip:blueIce);
        m.line(hand-Y*.063f,hook,.032f,strip);
        m.barb(hook,point,.057f,.049f,lead?visor:strip);
        const auto fin=b.spine+side*.113f+Y*.099f;
        const auto tail=fin+P{-.601f-.132f*b.a.fire,.21f+.137f*b.draw,s*(.133f+.073f*b.draw)};
        m.wedge(fin,tail,fin-X*.089f+Y*.169f,fin+X*.113f,.063f,midnight,paint);
        if(lead||p.parts.cuts==1)m.line(fin+Y*.119f,tail,.029f,strip);
    }
}

// HOWITZER. Four broad snowshoes lower the socket between them. Elevation
// and recoil happen on the trunnion, so the rim, feed rails and tell share
// one axis, even while the carriage is buckling under the shot.
struct Howitzer {
    Act a;
    P cradle,pin,axis,up,bore;
    Howitzer(const Pose& p,const Enemy& e):a(e,.18f) {
        // The shells leave before impact. The first matches empThrow's
        // launch sample, the second lands .55 s later on the far mark.
        const float t=e.action==EnemyAction::Windup?sat(e.phase):0;
        const float second=.18f+.55f/(e.duration>0?e.duration:1.35f);
        const float kick=pulse(t,.18f,.236f,.415f)
                        +pulse(t,second,second+.059f,second+.247f)*(1-ramp(.9f,1.f,t));
        const float bounce=.049f*p.move*std::cos(2*tau*p.cycles)+.024f*p.breath;
        cradle={-.061f-.119f*p.flinch-.117f*kick,
                .893f+bounce-.151f*a.brace-.143f*kick-.12f*p.entry.land,0};
        pin=cradle+P{-.214f,.324f+.113f*a.wind,0};
        const float muzzlePitch=.662f+.464f*a.wind-.211f*a.fire+.109f*kick+.147f*p.flinch;
        axis={std::cos(muzzlePitch),std::sin(muzzlePitch),0};
        up={-axis.y,axis.x,0};
        bore=pin+axis*(1.17f+.163f*a.wind-.274f*kick);
    }
};

void howitzer(Sculpt& m,const Pose& p,const Enemy& e) {
    const Howitzer b(p,e);
    const auto light=p.hot(pilot,1.14f);
    const Ink shell=p.parts.cuts?glacier:midnight;
    const auto prow=b.cradle+X*.613f;
    casing(m,b.cradle-X*.556f,prow,.231f,.435f,midnight,.83f);
    m.pod(b.cradle-X*.417f,prow+X*.111f,.26f,.376f,p.parts.hide,6);
    casing(m,b.cradle+Y*.098f,prow+Y*.089f,.156f,.384f,shell,.774f);
    casing(m,prow-X*.121f,prow+X*.101f,.131f,.269f,tyre,.78f);
    m.line(prow+X*.092f-Z*.167f,prow+X*.092f+Z*.167f,.063f,light);
    const auto rail=b.bore-b.axis*.263f;
    const auto block=b.pin-b.axis*.356f;
    m.rod(block,rail,.282f,.255f,midnight,8);
    m.rod(block,block+b.axis*.173f,.313f,.342f,steel,8);
    m.rod(b.pin+b.axis*.148f,rail-b.axis*.269f,.343f,.296f,snow,8);
    m.rod(rail-b.axis*.142f,rail,.264f,.267f,p.hot(edge,.48f),8);
    m.rod(rail,b.bore-b.axis*.082f,.343f,.409f,shell,10);
    m.rod(b.bore-b.axis*.108f,b.bore-b.axis*.077f,.415f,.398f,blueIce,10);
    lens(m,b.bore,b.axis,.249f,light,10);
    for(int i=0;i<6;++i) {
        const auto n=circle(6)[i];
        const auto radial=b.up*n.u+Z*n.v;
        const auto key=b.bore+radial*.368f-b.axis*.067f;
        m.line(key-b.axis*.156f,key,.045f,i%3?midnight:snow);
    }
    // The black rim opens into two banks of vent covers. An exposed stripe
    // on the back of the barrel remains visible to a player circling it.
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        const auto bearing=b.pin+side*.441f;
        const auto mount=b.cradle+side*.337f+X*.158f;
        m.rod(b.pin,bearing,.228f,.197f,midnight,7);
        m.pod(mount-X*.432f,bearing+Y*.182f,.17f,.11f,snow,5,X);
        m.rod(bearing,bearing+side*.064f,.174f,.147f,steel,7);
        m.rod(bearing+side*.064f,bearing+side*.083f,.097f,.091f,p.hot(spark,.57f),6);
        const auto claw=rail+side*(.323f+.144f*b.a.wind)+b.axis*.091f;
        m.wedge(bearing,bearing+b.axis*.352f+b.up*.123f,claw,claw-b.up*.227f,
                .071f,shell,snow);
        m.line(bearing+b.up*.074f,claw,.034f,blueIce);
        m.rod(mount,rail+side*.246f-b.up*.105f,.053f,.041f,steel,4);
        const auto rack=b.cradle-X*.503f+side*.33f;
        for(int i=0;i<2+(s==p.parts.handed);++i) {
            const auto at=rack+X*(.152f*i);
            const auto round=at+Y*(.485f+.049f*(i%2))-X*.163f;
            m.rod(at,round,.079f,.087f,oxide,5);
            m.barb(round,round+Y*.143f-X*.052f,.077f,.079f,i?bronzeRim:spark,X);
        }
        for(float front:{-1.f,1.f}) {
            const auto out=side*.79f+X*(.61f*front);
            const auto hip=b.cradle+side*.275f+X*(.337f*front);
            const auto stepOffset=p.foot(p.cycles+(s==front?.5f:0.f),.196f,.62f);
            const P sole=P{.564f*front,.014f,.541f*s}+out*(.143f*b.a.brace)+stepOffset;
            const auto ankle=sole+Y*.164f;
            const auto knee=joint(hip,ankle,out+Y*.35f,.493f,.627f);
            m.rod(hip,knee,.11f,.119f,steel,5);
            m.rod(knee,ankle,.096f,.079f,midnight,5);
            m.pod(knee+Y*.143f,ankle+Y*.033f,.146f,.137f,front>0?snow:shell,5,out);
            m.line(knee+side*.11f,mix(knee,ankle,.54f)+side*.137f,.037f,glacier);
            const auto toe=sole+X*.314f+Y*.122f;
            m.wedge(sole-X*.276f+Y*.07f,sole-X*.198f,sole+X*.201f,toe,.147f,tyre,steel);
            m.pod(ankle-X*.214f,toe,.091f,.134f,blueIce,5);
        }
    }
    m.line(b.pin+b.up*.321f,rail+b.up*.32f,.064f,midnight);
    m.line(b.pin+b.up*.379f,rail+b.up*.384f,.042f,light);
}

// LEECH. A wave travels from the rigid feeding disc to the rudder. The
// three pairs of small belly hooks anchor independently of that wave.
struct Leech {
    Act a;
    P tongue,axis,up,lip,neck;
    float draw,gape;
    Leech(const Pose& p,const Enemy& e):a(e,.67f) {
        draw=a.wind-a.fire;
        gape=.294f+.124f*draw-.043f*a.fire+.012f*p.breath;
        tongue={.812f+.238f*a.fire-.311f*draw-.12f*a.follow-.116f*p.flinch,
                .491f+.26f*draw-.037f*a.fire+.021f*p.breath+.152f*p.flinch-.073f*p.entry.land,0};
        axis=unit(X+Y*(.421f+.446f*draw-.249f*a.fire));
        up=cross3(Z,axis);
        lip=tongue-axis*(.061f+.123f*a.fire-.048f*draw);
        neck=lip-axis*.219f;
    }
};

void leech(Sculpt& m,const Pose& p,const Enemy& e) {
    const Leech b(p,e);
    const auto lamp=p.hot(coral,.94f);
    const auto stripe=dimLight(brine,{0x419d8b,.254f},m.quiet);
    const auto shell=p.parts.cuts==1?patina:kelp;
    const float phase=tau*p.cycles+.431f*std::sin(2.21f*p.clock);
    const float swing=.144f+.193f*p.move+.186f*b.draw;
    constexpr int segments=8;
    std::array<P,segments+1> spine{};
    auto ring=m.section(b.neck,b.up*.259f,Z*.278f,7);
    spine[0]=b.neck;
    for(int i=1;i<=segments;++i) {
        const float t=float(i)/segments;
        const float wave=phase-6.58f*t;
        const auto center=mix(b.neck,{-1.146f+.281f*b.a.fire,.208f,0},t)
                         +P{0,(.133f+.152f*b.draw)*4*t*(1-t)+.063f*t*std::sin(wave),
                            swing*t*std::cos(wave)};
        spine[i]=center;
        const float radius=.317f-.26f*t;
        const auto next=m.section(center,Y*(radius*.866f),Z*radius,7);
        m.link(next,ring,i==2||i==5?gill:mantle);
        ring=next;
    }
    const auto tail=spine.back();
    m.tip(ring,tail-X*.181f,mantle,true);
    const auto rudder=tail+P{-.246f,.267f,.162f*std::sin(phase)};
    m.wedge(spine[6],rudder,tail-X*.234f,tail,.048f,shell,patina);
    m.line(spine[6]+Y*.075f,rudder,.036f,stripe);
    for(int i=1;i<7;++i) {
        const float size=.28f-.031f*i;
        const auto scalePlate=spine[i]+Y*(size*.668f);
        const auto point=spine[i+1]+Y*(size*1.17f)-X*.11f;
        m.wedge(scalePlate+X*.148f,scalePlate+Z*size,point,scalePlate-Z*size,size*.49f,shell,i%2?patina:steel);
        if(i<=2+p.parts.cuts)m.line(scalePlate+Y*(size*.44f),point,.031f,i==1?lamp:stripe);
    }
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        for(int i=0;i<3;++i) {
            const auto start=spine[1+i*2]+side*(.202f-i*.032f);
            const auto toe=P{.294f-.371f*i,.012f,s*(.369f-.037f*i)}+
                p.foot(p.cycles+(s>0?.5f:0)+i/3.f,.126f,.64f);
            const auto knuckle=mix(start,toe,.52f)+side*.137f-X*.16f;
            m.rod(start,knuckle,.076f,.051f,i==1?bronzeRim:kelp,4);
            m.barb(knuckle,toe,.057f,.059f,blueIce,side);
        }
        const auto flange=b.neck+side*.219f;
        const auto fork=flange+P{-.364f,.177f+.061f*b.draw,s*(.206f+.134f*b.draw)};
        m.wedge(flange+Y*.14f,fork,flange-X*.211f-Y*.058f,flange-Y*.171f,.079f,gill,bronzeRim);
        m.line(flange+Y*.117f,fork,.039f,lamp);
    }
    // Exposed steel iris, dark red throat and opposing pale cutting teeth.
    const auto jaw=m.section(b.lip,b.up*b.gape,Z*b.gape,10);
    const auto collar=m.section(b.neck,b.up*.277f,Z*.284f,10);
    const auto gumline=m.section(b.lip+b.axis*.021f,b.up*(b.gape*.76f),Z*(b.gape*.76f),10);
    m.cap(collar,kelp,true);
    m.link(collar,jaw,kelp);
    m.link(jaw,gumline,bronzeRim);
    m.tip(gumline,b.neck,gill);
    for(int i=0;i<10;++i) {
        const auto at=circle(10)[i];
        const auto ray=b.up*at.u+Z*at.v;
        const auto root=b.lip+ray*(b.gape*.858f);
        const auto fang=b.lip+ray*(b.gape*(i%2?.416f:.539f))+b.axis*(.082f+.059f*b.a.fire);
        m.barb(root,fang,.058f,.053f,i%2?tooth:snow,b.axis);
    }
    m.rod(b.neck,b.tongue-b.axis*.085f,.117f,.07f,wine,6);
    m.barb(b.tongue-b.axis*.104f,b.tongue,.094f,.088f,lamp);
}

// CONDUIT. Three narrow wader legs support an inverted rain collector.
// Its vanes unfold before the centre electrode drives down like a plunger.
struct Conduit {
    Act a;
    P hub,stem,terminal;
    float spread;
    Conduit(const Pose& p,const Enemy& e):a(e,.79f) {
        const float kick=e.action==EnemyAction::Windup?pulse(sat(e.phase),.18f,.26f,.51f):0.f;
        const float sway=.067f*p.move*std::sin(tau*p.cycles);
        const float rise=.038f*p.breath+.029f*p.move*std::cos(3*tau*p.cycles);
        spread=a.wind-.793f*a.fire;
        hub=P{-.113f*a.wind+.17f*a.fire-.106f*p.flinch,
              1.154f+rise+.088f*a.wind-.295f*a.fire-.122f*p.flinch-.14f*p.entry.land,sway}
              -p.travel*(.088f*p.move);
        stem=hub+P{.027f+.176f*a.fire,.632f+.111f*spread-.076f*a.recoil,-sway*.48f};
        terminal=stem+P{.119f+.285f*a.fire-.084f*kick,.777f+.083f*spread-.366f*a.fire-.211f*kick,-stem.z};
    }
};

void conduit(Sculpt& m,const Pose& p,const Enemy& e) {
    const Conduit b(p,e);
    const auto lamp=p.hot(spark,1.1f);
    const Ink shell=p.parts.cuts?patina:bronzeRim;
    for(int i=0;i<3;++i) {
        const auto out=turn(tau*(i/3.f+.5f)),side=cross3(Y,out);
        const auto pad=out*(.776f+.129f*b.a.brace)+Y*.012f+
                       p.foot(p.cycles+i/3.f,.278f,.665f);
        const auto hip=b.hub+out*.209f;
        const auto heel=pad+Y*.212f+out*.09f;
        const auto knee=joint(hip,heel,out+Y*.592f,.608f,1.128f);
        m.rod(hip,knee,.085f,.063f,kelp,5);
        m.rod(knee,heel,.054f,.037f,steel,5);
        m.rod(knee-side*.101f,knee+side*.101f,.093f,.086f,bronzeRim,6);
        m.pod(knee+Y*.083f+out*.054f,mix(knee,heel,.616f)+out*.01f,.097f,.082f,shell,5,out);
        m.line(knee+out*.121f,mix(knee,heel,.391f)+out*.091f,.029f,brine);
        m.rod(heel+Y*.061f,heel-Y*.062f,.064f,.074f,kelp,5);
        m.wedge(heel+out*.044f,pad+out*.097f,pad-out*.167f,heel-out*.081f,.081f,kelp,bronzeRim);
    }
    // A wet pressure bladder shows between three stays. The line below
    // swings with the body, clear of the independently planted feet.
    const auto valve=b.hub+P{-.083f,-.477f,.074f*std::sin(3*p.clock)};
    m.pod(valve,b.stem,.226f,.24f,mantle,7,X);
    m.rod(valve,valve+Y*.148f,.074f,.112f,bronzeRim,6);
    m.barb(valve,valve-Y*.161f,.066f,.066f,brine);
    m.rod(b.hub-Y*.114f,b.hub+Y*.107f,.221f,.322f,kelp,7);
    m.rod(b.hub+Y*.107f,b.hub+Y*.159f,.313f,.276f,p.hot(brine,.349f),7);
    m.rod(b.stem-Y*.126f,b.stem+Y*.061f,.296f,.371f,shell,7);
    const auto pole=unit(b.terminal-b.stem);
    m.rod(b.stem,b.terminal-pole*.073f,.117f,.063f,midnight,6);
    for(int i=0;i<3;++i) {
        const auto base=b.stem+pole*(.109f+.106f*i);
        m.rod(base,base+pole*.063f,.153f,.137f,i==1?patina:bronzeRim,6);
    }
    lens(m,b.terminal,pole,.121f,lamp,7);
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        const auto lower=b.hub+side*.228f;
        const auto shoulder=b.stem+side*.248f;
        m.line(lower,shoulder,.064f,kelp);
        m.line(lower+side*.066f,shoulder+side*.066f,.032f,bronzeRim);
        const auto loop=shoulder+side*(.182f+.191f*b.spread);
        m.hose(loop,loop+side*.169f-Y*.519f,lower+side*.16f-Y*.36f,lower,.034f,gill,4);
        const auto fork=loop+P{-.172f,.436f-.206f*b.spread,s*(.137f+.228f*b.spread)};
        const auto tip=fork+P{.04f,(.342f+.104f*(s==p.parts.handed))*p.parts.crest,s*.062f};
        const auto back=fork-X*.244f-Y*.105f;
        m.wedge(b.stem,loop+X*.139f,fork+X*.171f,back,.065f,kelp,shell);
        m.wedge(b.stem-X*.061f,back,back-X*.314f-Y*.128f,b.stem-X*.318f,.062f,patina,kelp);
        m.rod(shoulder,loop,.084f,.067f,bronzeRim,5);
        m.rod(loop,fork,.063f,.057f,steel,5);
        m.barb(fork,tip,.086f,.078f,bronzeRim,X);
        m.line(loop+X*.086f,fork+X*.139f,.035f,brine);
        m.line(back,back-X*.286f-Y*.116f,.031f,brine);
        m.line(fork+X*.082f,tip,.035f,lamp);
        if(s==p.parts.handed||p.parts.cuts==2)
            m.barb(fork+Y*.076f,tip+P{-.125f,-.071f,.143f*s},.044f,.041f,steel,X);
        m.line(b.stem+X*.266f+side*.187f,b.hub+X*.219f+Y*.173f,.042f,lamp);
    }
}
} // namespace storm
