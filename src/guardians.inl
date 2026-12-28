// Included after the district Guardian in the model builder's private namespace.
// Moving sockets and the projectile source use the same local-space poses.
namespace guardians {
float height(BossForm form) {
    switch(form) {
        case BossForm::Harvester: return 3.55f;
        case BossForm::Widow: return 3.8f;
        case BossForm::Obelisk: return 5.86f;
        case BossForm::Whiteout: return 4.26f;
        case BossForm::Maelstrom: return 5.86f;
        default: return 5.86f;
    }
}

// Long, flat faces with clipped corners. Keeping both profiles in local
// coordinates lets the same pieces shear, taper or bank with the rig.
Section octagon(const Sculpt& m,P center,P u,P v,float bevel=.31f) {
    Section a{};
    a.count=8;
    a.center=m.world(center);
    const float h=1.f-bevel;
    a.p={m.world(center+u+v*h),m.world(center+u*h+v),m.world(center-u*h+v),m.world(center-u+v*h),
         m.world(center-u-v*h),m.world(center-u*h-v),m.world(center+u*h-v),m.world(center+u-v*h)};
    return a;
}
void casting(Sculpt& m,P a,P b,P u,P v,Ink paint,float taper=1.f) {
    if(m.dying)m.fall.nextPart();
    const auto start=octagon(m,a,u,v),end=octagon(m,b,u*taper,v*taper);
    m.cap(start,paint,true); m.link(start,end,paint); m.cap(end,paint);
    if(dp(u,u)+dp(v,v)>.11f)m.abrade(start,end,paint);
}

// A ribbon of trapezoids with a metal outer rim and an illuminated inner
// aperture. Sharing the four corners of adjacent segments avoids pinholes.
void hoop(Sculpt& m,P center,P u,P v,float radius,float width,float depth,
          float phase,float arc,int segments,Ink frame,Ink inside) {
    if(m.dying)m.fall.nextPart();
    const auto n=unit(cross3(u,v))*depth;
    Section prev{};
    const auto& sweep=circle(segments<=12?segments:12);
    const bool table=segments<=12&&arc==tau&&phase==0;
    for(int i=0;i<=segments;++i) {
        const float t=phase+arc*i/segments;
        const auto r=table?u*sweep[i%segments].u+v*sweep[i%segments].v:u*std::cos(t)+v*std::sin(t);
        const auto outer=center+r*radius,inner=center+r*(radius-width);
        Section cur{};
        cur.count=4;
        cur.p={m.world(inner-n),m.world(outer-n),m.world(outer+n),m.world(inner+n)};
        if(i==0) {
            if(arc<tau)m.cap(cur,frame);
        } else {
            for(int j=0,k=3;j<4;k=j++) {
                const auto material=j==0?inside:frame;
                m.face(prev.p[k],cur.p[k],cur.p[j],material);
                m.face(cur.p[j],prev.p[j],prev.p[k],material);
            }
            if(i==segments&&arc<tau)m.cap(cur,frame,true);
        }
        prev=cur;
    }
}

// Extra beats use the replicated action fraction. A join in the middle of
// a sting or a beam sequence sees the same pose without replaying events.
float strikeProgress(const Enemy& e) {
    if(e.action==EnemyAction::Strike)return sat(e.phase);
    return e.action==EnemyAction::Recover?1.f:0.f;
}
float impactBeat(const Enemy& e,int intervals) {
    const float pulse=.5f+.5f*std::cos(strikeProgress(e)*intervals*tau);
    return pulse*pulse;
}

// HARVESTER. A recovery vehicle built around a shipyard shear.
// Wheel rotations use whole turns in the simulation's 25.6 m odometer.
constexpr Ink rust{0xbb4419,.038f,Surface::Metal}, enamel{0xe7842a,.045f,Surface::Metal};
constexpr Ink rubber{0x15151b}, tread{0x242328}, furnace{0xff4708,1.96f}, amber{0xffa012,2.6f};
constexpr Ink sandPaint{0xe2c395,.19f,Surface::Metal};
struct Harvester {
    P hull,bore;
    float feed,spread,drive,blast,raise,drop,swing;
    Harvester(const Pose& p,const Enemy& e) {
        const float ram=p.pattern==0?p.hit:0,shot=p.pattern==1?p.hit:0;
        const float clamp=p.pattern==2?p.hit:0;
        const float plow=p.pattern==3?sat(p.hit/.82f):0;
        // At the first contact the jaws meet in the lane. The long plow
        // then carries them high and out to the two final slam marks.
        const float progress=strikeProgress(e);
        const float part=ramp(.03f,.32f,progress);
        drop=ram+clamp+plow*(1.f-part+ramp(.58f,1.f,progress));
        swing=plow*ramp(.21f,.94f,progress);
        raise=plow*(1.f-drop);
        drive=p.pattern==3?std::max(p.charge,plow):ram;
        const float bounce=.047f*p.move*std::sin(tau*p.cycles*2)+.018f*std::sin(p.clock*19);
        hull={-.04f-.24f*p.coil+.126f*ram-.178f*shot-.166f*p.flinch,
              1.143f+bounce+.107f*p.coil-.125f*drop-.154f*p.entry.land-.11f*p.flinch,
              .064f*p.parts.handed*p.flinch};
        feed=.048f*ram-.23f*p.coil+.08f*p.hit;
        spread=.61f+(p.pattern==2?.826f:.47f)*p.coil-.52f*(ram+clamp+plow)
              +1.61f*plow*part+.091f*p.opening+.2f*p.entry.reach;
        blast=p.pattern==1?p.coil:0;
        bore=hull+P{1.612f+.323f*blast-.235f*shot,.624f+.24f*blast+.14f*shot,0};
    }
};

void roadWheel(Sculpt& m,const Pose& p,const Enemy& e,float s,bool rear) {
    const P side=Z*s;
    const float turns=rear?5.f:6.f;
    const float radius=25.6f/(tau*turns);
    const float spin=-e.stride*(tau*turns/25.6f);
    const float cosine=std::cos(spin),sine=std::sin(spin);
    const P axle{rear?-.94f:.89f,radius,s*1.156f};
    // The tyre floor stays planted as tread blocks rotate through it.
    m.rod(axle-side*.433f,axle+side*.243f,radius*.904f,radius*.904f,rubber,12);
    for(int i=0;i<12;++i) {
        const auto d=circle(12)[i];
        const float c=cosine*d.u-sine*d.v;
        const float h=sine*d.u+cosine*d.v;
        const P r{c,h,0},along{-h,c,0};
        const auto at=axle+r*(.932f*radius);
        const auto tilt=along*(i%2?.048f:-.048f);
        casting(m,at-Z*.32f-tilt,at+Z*.32f+tilt,r*(.045f*radius),along*(.182f*radius),i%3?tread:scaleMail);
    }
    const auto hub=axle+side*.295f;
    m.rod(axle,hub,radius*.732f,radius*.731f,steel,10);
    m.rod(hub,hub+side*.041f,radius*.675f,radius*.619f,oxide,10);
    hoop(m,hub+side*.048f,X,Y,.546f*radius,.098f*radius,.032f,0,tau,12,
         p.hot(furnace,.38f),p.hot(amber,.38f));
    for(int i=0;i<5;++i) {
        const float angle=spin+tau*i/5;
        const P ray{std::cos(angle),std::sin(angle),0};
        const auto tip=hub+ray*(radius*.575f)+side*.10f;
        m.pod(hub+side*.171f,tip,.085f,.091f,i?chassis:brittle,4,Z);
    }
    m.rod(hub+side*.071f,hub+side*.23f,.248f,.195f,rust,8);
    m.rod(hub+side*.213f,hub+side*.296f,.15f,.129f,oil,6);
    m.barb(hub+side*.274f,hub+side*(.462f+.062f*p.opening),.114f,.114f,worn);
}

void shear(Sculpt& m,const Pose& p,const Harvester& b,float s) {
    const P side=Z*s;
    const auto pivot=b.hull+X*1.21f+side*.67f;
    // The outer teeth swing clear of the tyres, then descend beside the
    // axle at the two marks placed by markHunt (1.7 m either side).
    const float arc=4.f*b.swing*(1.f-b.swing);
    const float flareWidth=b.spread+.612f*arc-.091f*p.opening*b.swing;
    const auto hinge=P{1.684f+b.feed-.642f*b.swing,.811f+.356f*p.coil+.217f*b.raise+.21f*p.entry.reach,
                       s*(.853f+b.spread*.44f+.336f*b.swing+.372f*arc)};
    const auto corner=hinge+P{.36f-.32f*b.swing,-.32f,s*(.54f+.117f*p.opening+.441f*arc)};
    const auto point=P{2.337f+b.feed-2.275f*b.swing,.064f+.124f*(1-b.drop)+.56f*p.coil+.571f*b.raise,s*flareWidth};
    const auto top=hinge+P{-.165f,.607f,s*.15f};
    m.rod(pivot-X*.52f,hinge,.184f,.11f,steel,7);
    m.rod(pivot-Y*.462f,mix(hinge,corner,.62f),.128f,.139f,chassis);
    m.rod(hinge-Y*.299f,hinge+Y*.306f,.237f,.208f,ochre,8);
    m.rod(hinge+Y*.306f,hinge+Y*.394f,.192f,.181f,chrome,7);
    // Closing piston and braided return line reach the same turning pin.
    const auto jack=b.hull+X*.48f+Y*.223f+side*.681f;
    const auto pin=mix(hinge,top,.46f);
    m.rod(jack,mix(jack,pin,.65f),.117f,.134f,scarlet,6);
    m.rod(mix(jack,pin,.56f),pin,.084f,.084f,worn,6);
    m.hose(jack,jack+Y*.393f,pin+Y*.204f,pin,.045f,tyre);
    m.wedge(corner,point,point+P{-.274f+.492f*b.swing,.501f,s*.026f},top,.193f,rust,chrome);
    const auto edge=hinge+side*(.637f+.441f*arc)+Y*.319f;
    m.wedge(top,edge,corner,hinge,.179f,sandPaint,oxide);
    m.line(top,corner,.069f,chassis);
    m.line(corner,point,.052f,p.hot(amber,.8f));
    m.line(edge,top,.048f,worn);
    m.barb(edge-Y*.081f,edge+P{.182f,.371f,s*.099f},.105f,.119f,worn,Z);
    m.rod(hinge-X*.164f+Y*.334f,hinge+X*.195f+Y*.334f,.068f,.061f,steel,6);
    for(int i=0;i<4;++i) {
        const float t=.16f+i*.204f;
        const auto root=mix(corner,point,t);
        const auto nose=root+X*((.21f+.11f*t)*(1.f-1.78f*b.swing))+side*(.193f*arc-.072f)-Y*.073f;
        m.barb(root,nose,.093f,.114f,i%2?steel:ivory);
    }
    const auto blade=b.hull+side*(.683f+.034f*p.opening);
    const auto fang=blade+P{1.729f+.283f*p.coil,.982f+.41f*p.coil+.083f*p.opening,0};
    m.wedge(blade+P{1.36f,.12f,0},fang,fang-X*.328f-Y*.088f,blade+P{.667f,.31f,0},.149f,oxide,worn);
    m.line(fang-X*.079f-Y*.184f,blade+P{1.217f,.263f,0},.035f,p.hot(furnace));
}

void harvester(Sculpt& m,const Pose& p,const Enemy& e) {
    const Harvester b(p,e);
    const P cab=b.hull-X*.336f;
    // Exposed axles, high V8, armoured cab with a single slit lens.
    casting(m,b.hull-X*1.49f-Y*.22f,b.hull+X*1.514f-Y*.245f,Y*.341f,Z*.823f,chassis);
    casting(m,b.hull-X*1.43f,b.hull+X*1.247f,Y*.51f,Z*.993f,rust,.81f);
    casting(m,cab-Y*.036f,cab+P{-.238f,1.086f,0},Z*.806f,X*.758f,chassis,.684f);
    casting(m,cab+Y*.656f,cab+P{-.207f,1.115f,0},Z*.815f,X*.642f,oil,.786f);
    casting(m,cab+P{-.123f,.826f,0},cab+P{-.152f,.947f,0},Z*.738f,X*.648f,p.hot(amber,.71f),.95f);
    casting(m,cab+P{-.182f,.952f,0},cab+P{-.353f,1.302f,0},Z*.868f,X*.728f,sandPaint,.712f);
    const auto roof=cab+P{-.358f,1.299f,0};
    casting(m,roof-X*.398f,roof+X*.419f,Y*.097f,Z*.482f,oxide);
    for(int i=-2;i<=2;++i) {
        auto spine=roof+X*(.171f*i)+Y*.111f;
        m.line(spine-Z*.415f,spine+Z*.415f,.062f,i==2?worn:chassis);
    }

    m.rod(b.hull+P{.37f,.51f,0},b.bore-X*.128f,.47f,.337f,chassis,8);
    m.rod(b.bore-X*.378f,b.bore-X*.084f,.392f,.411f,enamel,8);
    m.rod(b.bore-X*.086f,b.bore-X*.043f,.38f,.358f,steel,8);
    m.rod(b.bore-X*.043f,b.bore-X*.027f,.319f,.319f,tyre,8);
    const auto aperture=m.section(b.bore-X*.024f,Y*.193f,Z*.193f,8);
    m.tip(aperture,b.bore,p.hot(amber,1.13f));
    // Recessed radiator with a welded-on row of scavenged steel teeth.
    const auto jaw=b.hull+X*1.51f-Y*.167f;
    casting(m,jaw-X*.342f,jaw,Y*.286f,Z*.766f,oil,.897f);
    for(int i=-3;i<=3;++i) {
        const auto plateTop=jaw+Y*.216f+Z*(.173f*i);
        m.line(plateTop,plateTop+P{.036f,-.367f,0},.05f,brittle);
        m.barb(plateTop+P{.038f,-.168f,0},plateTop+P{.195f,-.411f,0},.063f,.077f,worn);
    }
    for(int i=0;i<6;++i) {
        const auto ray=Y*circle(6)[i].u+Z*circle(6)[i].v;
        const auto at=b.bore+ray*(.281f+.061f*b.blast);
        m.rod(at-X*.39f,at+X*.119f,.091f,.068f,oil);
        m.rod(at+X*.119f,at+X*.126f,.048f,.048f,p.hot(furnace,.83f));
    }

    for(float s:{-1.f,1.f}) {
        const P side=Z*s;
        for(bool rear:{true,false}) {
            const auto spring=b.hull+X*(rear?-.944f:.85f)+side*.72f;
            m.rod(spring+Y*.267f,spring-Y*.414f,.174f,.227f,oil);
            roadWheel(m,p,e,s,rear);
            const auto fender=spring+Y*(rear?.612f:.394f)+side*.29f;
            casting(m,fender-X*.664f,fender+X*.587f-Y*.087f,Y*.156f,Z*.349f,rear?rust:ochre,.811f);
            for(int i=-1;i<=1;++i) {
                const auto at=fender+X*(.19f*i)+Y*(.105f-.017f*i);
                m.line(at+side*.222f,at-side*.206f+X*.117f,.073f,i?chassis:sandPaint);
            }
            m.line(fender-X*.519f+side*.317f,fender+X*.437f+side*.298f-Y*.065f,.054f,steel);
        }
        shear(m,p,b,s);
        const auto tail=b.hull-X*1.528f+side*.559f;
        m.rod(tail+X*.144f,tail,.205f,.213f,steel,7);
        m.rod(tail,tail-X*.028f,.178f,.168f,danger,7);
        const auto brace=roof+side*.407f+X*.293f;
        m.line(brace,brace+P{.412f,-.488f,s*.145f},.066f,oil);
        const auto stripe=cab+P{-.296f,1.318f,s*.246f};
        m.line(stripe+X*.483f,stripe+P{.813f,-.358f,s*.033f},.069f,oxide);
        m.line(brace,brace+P{-.674f,0,0},.066f,chrome);
        m.hose(tail-X*.051f,tail-X*.286f-Y*.336f,tail-X*.232f-Y*.633f,tail+X*.474f-Y*.371f,.046f,steel);

        const auto pipe=cab-X*.873f+side*.841f;
        const auto outlet=pipe+P{-.496f-.274f*b.drive,1.662f-.17f*b.drive,s*.318f};
        const auto axis=unit(outlet-pipe);
        m.rod(pipe,outlet,.158f,.184f,chassis,8);
        m.rod(mix(pipe,outlet,.34f),mix(pipe,outlet,.82f),.248f,.236f,steel,8);
        for(int k=0;k<3;++k) {
            const auto line=mix(pipe,outlet,.39f+.146f*k);
            m.rod(line,line+axis*.071f,.268f,.254f,k==1?oxide:chassis,8);
        }
        m.rod(outlet-axis*.172f,outlet,.242f,.288f,bronze,9);
        m.rod(outlet,outlet+axis*.025f,.236f,.238f,p.hot(furnace),8);
        for(int i=0;i<3;++i) {
            const auto ray=axis+P{-.462f-.048f*p.opening,-.248f,i*.127f-.127f};
            const float gap=.145f+.065f*p.move+.207f*p.charge+.573f*b.drive+.072f*std::sin(31*p.clock+2*i+s);
            const auto base=outlet+Z*((i-1)*.116f)+axis*.015f;
            m.barb(base,base+ray*gap,.088f,.069f,p.hot(i==1?amber:furnace));
        }
        // A second ram-air scoop and a cage of teeth unlock in succession.
        const float lift=sat(p.opening);
        const auto root=cab+side*.772f+Y*.278f-X*.236f;
        const auto thrust=root+P{-.083f-.374f*b.drive,.46f+.753f*lift,s*(.21f+.324f*lift)};
        m.rod(root,thrust,.19f,.14f,steel,7);
        casting(m,thrust-X*.52f,thrust+X*.219f,Y*.198f,Z*.192f,rust,1.26f);
        const auto intake=thrust+X*.233f;
        m.rod(intake-X*.052f,intake,.192f,.198f,chassis,8);
        m.rod(intake,intake+X*.016f,.116f,.127f,p.hot(furnace,.57f),8);
        const float rack=sat(p.opening-1.f);
        for(int j=0;j<3;++j) {
            const auto start=cab-X*(.76f-j*.288f)+Y*.873f+side*.583f;
            const auto end=start+P{-(.427f-.084f*j)*rack,.164f+(.779f-j*.124f)*rack,s*.202f*rack};
            m.barb(start,end,.147f,.125f,j?ivory:rust,Z);
        }
    }
}


// GLASS WIDOW. The abdomen and coxae cradle translucent venom bulbs.
// Eight telescoping knees solve from the hip to a planted foot, including
// when stalking sideways. Only the raised forelegs leave their stance for
// an attack. All four pairs alternate between two supporting tetrads.
constexpr Ink shell{0x24354a,.061f,Surface::Metal}, petrol{0x155254,.086f,Surface::Metal};
constexpr Ink mirror{0x639494,.122f,Surface::Metal}, sac{0x6eac30,.203f,Surface::Skin};
constexpr Ink bile{0xc3fe25,1.78f}, toxin{0xa3ff29,2.174f}, nerve{0x2b7253,.165f,Surface::Skin};
constexpr Ink vermilion{0xff4124,2.91f}, optic{0xff9e46,3.45f};
struct Widow {
    P thorax,head,abdomen,eye;
    float plunge,spit,brood,arch,flareOut,sting;
    Widow(const Pose& p,const Enemy& e) {
        plunge=p.pattern==0?p.hit:0;
        spit=p.pattern==1?p.hit:0;
        // The signature hits at release and again after 0.30 and 0.60 s.
        sting=p.pattern==3?sat(p.hit/.82f)*impactBeat(e,2):0;
        brood=p.pattern==3?std::max(p.charge,sting):0;
        const float lift=p.pattern==0?.46f:p.pattern==3?-.18f:.238f;
        const float scuttle=p.move*std::sin(tau*p.cycles*4);
        arch=lift*p.coil-.419f*plunge-.167f*sting-.143f*p.entry.land-.236f*p.flinch+.11f*p.entry.reach;
        const float sway=.072f*p.move*std::cos(tau*p.cycles*2)+.143f*p.parts.handed*p.flinch;
        thorax={.28f-.282f*p.coil+.319f*plunge-.169f*p.flinch,
                1.39f+.085f*scuttle+.057f*p.breath+arch,sway};
        head=thorax+P{.652f+.312f*spit,.019f+.253f*p.coil-.238f*plunge,sway*.14f};
        eye=head+P{.656f-.052f*p.coil,.269f+.081f*p.coil+.119f*spit,-head.z};
        abdomen=thorax+P{-1.156f-.179f*brood,.506f+.376f*brood+.119f*p.breath-.35f*arch,-sway*2};
        flareOut=.28f*p.opening+.427f*brood+.282f*(p.pattern==2?p.charge:0);
    }
};

// Smooth egg profile with harder facets on the black glass around it.
void bulb(Sculpt& m,P base,P top,P guide,float h,float w,Ink body) {
    if(m.dying)m.fall.nextPart();
    P u,v;
    Sculpt::frame(top-base,guide,u,v);
    auto a=m.section(mix(base,top,.176f),u*(h*.77f),v*(w*.77f),9);
    auto b=m.section(mix(base,top,.41f),u*h,v*w,9);
    auto c=m.section(mix(base,top,.686f),u*(h*.911f),v*(w*.911f),9);
    auto d=m.section(mix(base,top,.88f),u*(h*.591f),v*(w*.591f),9);
    m.tip(a,base,body,true); m.link(a,b,body); m.link(b,c,body);
    m.link(c,d,body); m.tip(d,top,body);
}

void widowLeg(Sculpt& m,const Pose& p,const Widow& b,float s,int i) {
    const P side=Z*s;
    constexpr P stance[]={{2.346f,.013f,1.072f},{1.218f,.013f,2.473f},
                          {-.891f,.013f,2.594f},{-2.291f,.013f,1.694f}};
    const auto base=stance[i];
    const P out=unit({base.x,0,base.z*s});
    const P axis=unit(cross3(Y,out));
    const float cycle=p.cycles*2.f+float((i+(s>0?1:0))&1)*.5f+.021f*i;
    const auto arc=step(cycle,1.6f*.607f,.473f,.607f);
    const float claw=i?0.f:p.coil;
    const auto plant=P{base.x,base.y,base.z*s}+(p.travel*arc.x+Y*arc.y)*p.move;
    const auto toe=plant+out*(.182f*claw-.55f*p.entry.reach)+Y*(1.178f*claw+.36f*p.entry.reach);
    const auto coxa=b.thorax+P{.44f-.272f*i,-.126f+.041f*i,s*.393f};
    const auto hip=coxa+out*.525f+Y*(.038f+.075f*i);
    const auto heel=toe+out*.213f+Y*.533f;
    const auto knee=joint(hip,heel,Y+out*.32f,(i?.97f:1.136f)+.038f*float(i),
                          (i?2.132f:2.246f)+.101f*claw);
    const auto high=unit(knee-hip);
    const auto low=unit(heel-knee);
    const float wide=(i==0||i==3)?1.11f:1.f;

    m.rod(coxa,hip,.203f,.169f,chassis,6);
    m.rod(hip-axis*.17f,hip+axis*.17f,.206f,.213f,steel,6);
    m.pod(hip-high*.192f,knee+high*.163f,.224f*wide,.198f*wide,shell,7,out);
    m.rod(hip+out*.144f,knee+out*.096f,.068f,.093f,mirror);
    m.line(hip+out*.175f,mix(hip,knee,.628f)+out*.176f,.041f,p.hot(bile,.31f));
    m.hose(coxa,hip-out*.37f+Y*.36f,knee-out*.335f-Y*.194f,knee,.053f,nerve,4);
    const auto pin=knee+Y*.031f;
    m.rod(pin-axis*.191f,pin+axis*.191f,.214f,.206f,petrol,8);
    for(float sign:{-1.f,1.f}) {
        const auto end=pin+axis*(sign*.201f);
        m.rod(end-axis*(sign*.022f),end+axis*(sign*.043f),.111f,.095f,p.hot(toxin,.21f),6);
    }
    const auto back=pin+(Y*.83f-out*.42f)*(.213f+.317f*sat(p.opening)+.227f*claw);
    m.barb(pin,back,.174f,.146f,mirror,axis);
    // Blade shaped greaves leave the polished telescoping piston exposed.
    const auto shield=knee+out*(.157f*wide)+Y*.056f;
    const auto shin=mix(heel,knee,.372f);
    m.rod(knee,heel,.114f,.087f,chrome,6);
    m.pod(knee-low*.111f,shin+low*.287f,.201f*wide,.15f*wide,oil,7,out);
    m.wedge(shield,shield+out*.169f+low*.417f,shin+out*.11f+low*.166f,
            knee+low*.341f,.171f*wide,petrol,shell);
    m.line(shield,shield+out*.155f+low*.393f,.041f,mirror);
    m.line(shield+out*.157f+low*.419f,shin+out*.126f,.034f,p.hot(bile,.37f));
    m.rod(heel-low*.153f,heel+low*.043f,.106f,.131f,steel,6);
    m.rod(heel-low*.054f,heel+low*.015f,.14f,.14f,p.hot(toxin,.44f),6);
    m.wedge(heel+out*.129f,heel+out*.058f-Y*.264f,toe,heel-out*.146f,.078f,shell,mirror);
}

void widow(Sculpt& m,const Pose& p,const Enemy& e) {
    const Widow b(p,e);
    const auto glow=p.hot(toxin,.83f);
    const auto gland=p.hot(sac,.296f);
    const auto back=b.abdomen-X*.962f-Y*.162f;
    bulb(m,back,b.thorax+Y*.223f,Y,.791f,.874f,shell);
    bulb(m,b.thorax-X*.467f,b.head,Y,.531f,.674f,oil);
    // A pale axial stripe diverges into two armoured valve covers above
    // the nest. Each cover rolls open to expose a bank of living emitters.
    const auto valve=b.abdomen+Y*.372f;
    bulb(m,back+Y*.356f,b.thorax+Y*.643f,Y,.458f,.613f,gland);
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        for(int i=0;i<4;++i)widowLeg(m,p,b,s,i);
        for(int i=0;i<3;++i) {
            const auto root=valve+X*(.466f-.436f*i);
            const auto outside=root+side*(.47f+.358f*b.flareOut)+Y*(.183f+.152f*b.flareOut);
            const auto toward=outside+X*.368f-side*.113f;
            const auto tip=outside-X*.451f-Y*.103f+side*.043f;
            const auto neck=outside+side*.146f-Y*.351f;
            const auto bulbBase=root+side*(.458f+.131f*b.flareOut)-Y*.743f;
            bulb(m,bulbBase,neck+Y*.366f,side,.258f,.237f,gland);
            m.line(bulbBase+side*.164f+Y*.141f,neck+side*.169f,.042f,glow);
            m.pod(toward,tip,.207f,.346f,petrol,7,Y);
            m.wedge(toward,neck,tip,root+Y*.412f+side*.084f,.163f,shell,oil);
            m.line(toward+Y*.012f,neck+Y*.018f,.038f,mirror);
            const auto rib=root+Y*.402f+side*.078f;
            m.line(rib,tip,.034f,bile);
            m.hose(root-Y*.173f,rib+X*.107f+Y*.116f,rib+side*.416f+Y*.107f,tip,.057f,oil);
            m.barb(tip+X*.127f,tip+P{-.233f,.211f+.081f*b.flareOut,s*.117f},.091f,.086f,mirror,Z);
        }
        // Hooked feeding claws, independent of the walking limbs.
        const auto socket=b.head+side*.393f-Y*.143f;
        const auto elbow=socket+X*.362f+side*(.214f+.287f*p.coil)-Y*.121f;
        const auto tip=P{b.eye.x+.211f+.217f*b.plunge,.092f+.476f*(1-b.plunge)+.391f*p.coil,
                         s*(.128f+.154f*b.spit+.097f*p.coil)};
        m.rod(socket,elbow,.177f,.137f,petrol,7);
        const auto hook=mix(elbow,tip,.59f)+P{.287f,.088f,s*.092f};
        m.pod(elbow-X*.142f,hook,.162f,.153f,shell,7,Z);
        m.wedge(elbow,hook+X*.103f,tip,hook-X*.199f,.12f,mirror,worn);
        m.line(elbow+Y*.119f,hook+X*.071f,.053f,p.hot(vermilion,.48f));
        m.barb(hook,tip,.114f,.074f,p.hot(pearl,.3f),Z);
    }
    // Curved injector points down even while the abdomen pitches up.
    const auto injector=back+X*.274f-Y*.284f;
    const P needle{injector.x+.206f,std::max(.25f,injector.y-.701f-.409f*b.sting),injector.z};
    m.hose(valve-X*.634f+Y*.289f,back-X*.406f+Y*.691f,
           back-X*.189f-Y*.492f,injector,.108f,nerve);
    m.rod(injector,needle,.236f,.133f,steel,8);
    m.rod(needle+Y*.31f,needle,.191f,.155f,glow,8);
    const float tipHeight=std::min(needle.y-.17f,.051f+.36f*(1-b.sting));
    m.barb(needle,{needle.x+.206f,tipHeight,0},.141f,.117f,mirror,Z);
    const auto mask=b.head+Y*.031f;
    bulb(m,b.thorax+Y*.273f,b.eye-X*.031f,Y,.491f,.589f,petrol);
    // Cant the sight upwards so the orange pupil remains visible from
    // above even when the head has dropped into its attack posture.
    const auto forward=unit(X+Y*.48f),up=unit(Y-X*.48f);
    const auto focus=b.eye-forward*.235f;
    m.rod(mask,focus,.432f,.396f,oil,9);
    m.rod(focus,focus+forward*.075f,.403f,.387f,mirror,9);
    m.rod(focus+forward*.075f,b.eye-forward*.079f,.358f,.31f,tyre,10);
    m.tip(m.section(b.eye-forward*.079f,up*.212f,Z*.288f,10),b.eye,p.hot(vermilion,.81f));
    m.tip(m.section(b.eye-forward*.018f,up*.119f,Z*.176f,8),b.eye,p.hot(optic,1.15f));
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        const auto lid=b.eye-X*.354f+side*.359f;
        m.wedge(lid+side*.218f,lid+X*.229f,lid-side*.135f+Y*.243f,
                mask-X*.264f+Y*.411f+side*.252f,.095f,shell,oil);
        for(int i=0;i<3;++i) {
            const auto dot=lid+P{.121f-.137f*i,.127f+.087f*i,s*(.072f-.036f*i)};
            const auto ray=unit(P{.762f,.613f,.419f*s});
            m.rod(dot-ray*.179f,dot,.115f,.096f,chassis,6);
            m.rod(dot,dot+ray*.054f,.081f,.066f,p.hot(vermilion,.56f),6);
        }
        const auto start=mask-X*.235f+Y*.228f+side*.292f;
        m.line(lid+Y*.106f+side*.144f,start+Y*.111f,.044f,mirror);
        const auto crest=mask+Y*.448f+side*.191f;
        m.wedge(crest-X*.317f,crest+X*.258f-side*.15f,crest+side*.163f-Y*.191f,
                start-X*.13f,.106f,oil,shell);
        m.line(crest-X*.294f,crest+X*.218f-side*.133f,.042f,mirror);
        const auto brow=b.eye-forward*.158f+up*.341f;
        m.line(brow+side*.031f,brow+side*.336f-X*.285f,.061f,p.hot(vermilion,.39f));
        m.barb(start,start+P{-.36f,.311f+.33f*sat(p.opening-1.f),s*.142f},.138f,.108f,mirror,Z);
    }
}


// The one-cut brood uses the swarm's existing distance counter and scale.
// Eight small V-shaped legs carry a single exposed clutch. Keep each knee
// and blade as one part so large broods can fracture together affordably.
void brood(Sculpt& m,const Pose& p) {
    const float lean=.177f*p.hit-.146f*p.coil-.102f*p.flinch;
    const float rise=.038f*p.breath+.056f*p.move*std::sin(4*tau*p.cycles)
                    +.159f*p.coil-.08f*p.hit-.101f*p.flinch-.073f*p.entry.land;
    const P trunk{.023f+lean,.464f+rise,0};
    const P eye=trunk+P{.507f+.161f*p.hit,.037f+.141f*p.coil,0};
    const auto egg=trunk+P{-.316f,.232f+.099f*p.charge,0};
    const auto lamp=p.hot(toxin,.64f);
    m.pod(egg-X*.46f,trunk+X*.269f,.341f,.332f,sac,8);
    m.pod(trunk-X*.31f,eye,.276f,.312f,shell,7);
    m.rod(eye-X*.135f,eye,.193f,.118f,oil,6);
    m.tip(m.section(eye,Y*.077f,Z*.121f,6),eye+X*.049f,p.hot(vermilion,.82f));
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        const auto crest=egg+Y*.262f+side*.172f;
        m.wedge(egg+X*.417f,crest,egg-X*.468f,egg+side*.338f,.074f,oil,petrol);
        m.line(crest,egg-X*.284f+side*.172f,.043f,lamp);
        const auto fang=eye+side*.132f-X*.095f;
        m.wedge(fang,fang+side*.121f+X*.107f,eye+X*(.192f+.119f*p.hit)-Y*.206f+side*.06f,
                fang-Y*.106f,.043f,mirror,vermilion);
        for(int i=0;i<4;++i) {
            constexpr P stance[]={{.751f,.012f,.403f},{.267f,.012f,.829f},
                                  {-.252f,.012f,.817f},{-.728f,.012f,.491f}};
            const auto home=stance[i];
            const float phase=p.cycles*2+.5f*float((i+(s>0?1:0))&1);
            const auto stepArc=step(phase,p.strideSpan*.31f,.207f,.62f);
            const auto toe=P{home.x,home.y,s*home.z}+(p.travel*stepArc.x+Y*stepArc.y)*p.move
                        +Y*((i==0?.39f:0.f)*p.coil+.219f*p.entry.reach);
            const auto hip=trunk+P{.19f-.125f*i,0,.151f*s};
            const auto knee=mix(hip,toe,.624f)+Y*(.592f+.132f*p.coil)+side*.126f;
            const auto hook=toe+Y*.133f+side*.054f;
            m.pod(hip,knee,.079f,.064f,petrol,4,Z);
            m.rod(knee,hook,.083f,.039f,steel,4);
            m.line(knee,mix(knee,hook,.186f),.094f,i%2?oil:lamp);
            m.barb(hook,toe,.063f,.052f,mirror,X);
        }
    }
}

// OBELISK. A levitating lens between two fractured basalt spires. Two
// broken gimbals counter-rotate around the polar axis. The dark gap in
// front of the lens keeps its firing direction legible through the rings.
constexpr Ink basalt{0x232238,.039f,Surface::Metal}, obsidian{0x19162c,.06f,Surface::Glass};
constexpr Ink slate{0x4a4267,.091f,Surface::Metal}, brass{0xb38758,.113f,Surface::Metal};
constexpr Ink moonstone{0xb3adcf,.176f,Surface::Metal}, ash{0x706d93,.135f,Surface::Metal};
constexpr Ink aurum{0xddbb80,.195f,Surface::Metal}, plasma{0x7641ff,2.19f};
constexpr Ink lavender{0xc490ff,2.42f}, ion{0x67e9ff,2.34f};
struct Obelisk {
    P core,lens,bore;
    float crownY,footY,spin,split,crush,focus,ring,storm,pulse;
    Obelisk(const Pose& p,const Enemy& e) {
        // Advanced forms repeat the crush on the last strike frame. Their
        // beam sequence locks another set of spokes at the halfway mark.
        pulse=p.pattern==3?sat(p.hit/.82f)*impactBeat(e,p.stage?2:1):0;
        crush=p.pattern==0?p.hit:p.pattern==2?sat(p.hit/.82f)*(p.stage?impactBeat(e,1):1.f):0;
        focus=p.pattern==1?p.charge:0;
        ring=p.pattern==2?std::max(crush,p.charge):0;
        storm=p.pattern==3?std::max(pulse,p.charge):0;
        const float drift=std::sin(p.clock*1.92f)*.128f+.047f*p.move*std::cos(tau*p.cycles);
        const float level=drift+.159f*p.coil-.137f*p.entry.land-.215f*p.flinch;
        core=P{.236f*focus-.173f*p.flinch-.207f*p.coil,2.79f+level-.473f*crush,
               .105f*p.parts.handed*p.flinch}-p.travel*(.139f*p.move);
        lens=core+P{.671f+.289f*focus-.13f*crush+.184f*pulse,0,-core.z};
        bore=lens+X*(.215f+.176f*focus);
        footY=.643f+level+.199f*p.coil;
        footY+=(.021f-footY)*crush;
        crownY=5.075f+level+.145f*p.opening-.417f*crush;
        spin=p.clock*.613f+p.charge*1.79f+p.hit*1.746f+.45f*p.move*std::sin(tau*p.cycles);
        split=.114f*p.opening+.279f*storm+.231f*ring+.091f*p.entry.reach;
    }
};

// The two spires use the same fracture planes. Different rotation rates
// and a lateral offset keep the stacked stones visibly discontinuous.
void spire(Sculpt& m,const Pose& p,const Obelisk& b,float s) {
    const auto up=Y*s;
    const bool upper=s>0;
    const auto base=b.core+up*(.715f+.129f*b.split);
    const float end=upper?b.crownY:b.footY;
    const auto tip=P{b.core.x*.324f,end,b.core.z*.456f};
    const auto outer=p.hot(plasma,.41f);
    const auto inner=p.hot(lavender,.72f);
    const auto a=mix(base,tip,.29f),c=mix(base,tip,.338f),d=mix(base,tip,.68f);
    const auto belt=mix(base,tip,.643f);
    const auto ray=turn(b.spin*s*.641f),side=cross3(up,ray);
    const auto kink=side*(.061f+.14f*p.charge)+ray*.038f;
    // Suspended collars and the illuminated bearing in each break.
    casting(m,base-up*.121f,a,ray*.676f,side*.676f,basalt,.867f);
    casting(m,base,base+up*.104f,ray*.707f,side*.707f,brass,.973f);
    casting(m,a-up*.071f,a,ray*.619f,side*.619f,moonstone,.953f);
    m.rod(a-up*.095f,c+kink+up*.121f,.38f,.344f,outer,8);
    const auto dir=turn(-b.spin*s*.81f+.34f),across=cross3(up,dir);
    casting(m,c+kink,belt+kink,dir*.563f,across*.563f,ash,.716f);
    casting(m,c+kink,c+kink+up*.072f,dir*.586f,across*.586f,aurum,.949f);
    for(int i=0;i<4;++i) {
        const auto face=i==0?dir:i==1?across:i==2?dir*(-1):across*(-1);
        const auto tangent=cross3(up,face);
        const auto mark=mix(c,belt,.282f)+kink+face*.535f;
        const auto bottom=belt+kink+face*.431f;
        m.wedge(mark-up*.104f,mark+tangent*.185f,bottom,mark-tangent*.185f,.038f,basalt,obsidian);
        m.line(mark,bottom-up*.052f,.046f,i%2?moonstone:outer);
    }
    m.rod(belt+kink-up*.084f,d+up*.062f,.292f,.222f,inner,7);
    m.rod(d-up*.019f,d+up*.053f,.439f,.391f,brass,8);
    const auto root=m.section(d+up*.05f,ray*.401f,side*.401f,6);
    m.tip(root,tip,upper?plasma:obsidian);
    for(int i=0;i<3;++i) {
        const auto t=turn(tau*i/3.f+b.spin*s*.641f);
        const auto rib=d+t*.427f+up*.04f;
        m.barb(rib,tip,.069f,.063f,i?brass:outer,side);
        if(upper) {
            const auto start=base+t*.59f;
            const auto point=mix(base,tip,.849f+.159f*sat(p.opening-1.f))+t*(.86f+.781f*b.split);
            const auto knee=mix(start,point,.41f)+t*.169f;
            m.wedge(start,knee,point,mix(start,point,.69f)-t*.24f,.164f,ash,moonstone);
            m.line(start+t*.032f,knee,.051f,brass);
            m.line(knee,point,.043f,aurum);
            m.line(knee-t*.105f,mix(knee,point,.759f)-t*.063f,.037f,outer);
        }
    }
    if(upper) {
        // An eclipsed crown reads above the aperture from the game camera,
        // even when a pursuing target turns the optic away from the player.
        const auto hub=mix(d,tip,.36f);
        const float radius=.92f+.296f*b.split;
        const P crownAxis=unit(cross3(ray,Y)+Y*.143f);
        for(int i=0;i<3;++i) {
            const float start=-s*b.spin+.191f+tau*i/3;
            hoop(m,hub,ray,crownAxis,radius,.104f,.05f,start,1.884f,8,brass,outer);
            hoop(m,hub+Y*.058f,ray,crownAxis,radius-.034f,.049f,.018f,start,1.713f,8,outer,inner);
            const auto mark=hub+(ray*std::cos(start)+crownAxis*std::sin(start))*radius;
            m.rod(mark-Y*.078f,mark+Y*.115f,.093f,.058f,inner,5);
        }
    }
}

void satellite(Sculpt& m,const Pose& p,const Obelisk& b,int i,float rise) {
    const float a=-b.spin+tau*i/3.f+(i>=3?tau/6.f:0);
    const auto ray=turn(a),tangent=cross3(Y,ray);
    const auto anchor=b.core+ray*((1.844f+.433f*b.ring+.24f*b.storm)*rise)
                        +Y*(std::sin(a*2.f)*.479f+(i>=3?.884f:-.53f));
    const auto shaft=(Y*(.68f+.156f*std::sin(a*3.f))+tangent*(.242f+.553f*b.ring)+ray*.18f)*rise;
    const auto point=anchor+shaft*.943f;
    const auto foot=anchor-shaft;
    const auto split=anchor-shaft*.241f;
    m.barb(anchor,point,.242f*rise,.213f*rise,ash,ray);
    m.barb(split,foot,.261f*rise,.231f*rise,basalt,ray);
    m.rod(split,anchor,.15f*rise,.183f*rise,p.hot(ion,.41f),5);
    m.wedge(foot,split+ray*(.238f*rise),point,anchor+ray*(.108f*rise),.058f*rise,brass,moonstone);
}

void obelisk(Sculpt& m,const Pose& p,const Enemy& e) {
    const Obelisk b(p,e);
    // Lose magnetic lift before the common fracture pass gathers the
    // rubble. Otherwise the floor clamp would snap a hovering body down.
    if(m.dying)m.fall.drop=.729f*ramp(.19f,.482f,m.fall.t);
    const auto charge=p.hot(lavender,.83f);
    const auto arc=p.hot(plasma,.69f);
    auto eye=p.hot(ion,.91f);
    eye.heat+=b.pulse*2.27f;
    spire(m,p,b,1); spire(m,p,b,-1);
    const auto polar=turn(b.spin);
    m.rod(b.core-Y*.862f,b.core+Y*.862f,.413f,.413f,arc,8);
    casting(m,b.core-X*.684f,b.lens-X*.193f,Y*.739f,Z*.739f,basalt,1.07f);
    // Broken pale cheeks keep the dark centre legible over deep shadow.
    for(float s:{-1.f,1.f}) {
        const auto edge=b.core+Z*(.829f*s);
        const auto prow=b.lens-X*.116f+Z*(.712f*s);
        const auto fin=edge-X*.526f;
        m.wedge(fin,edge+Y*.506f,prow,edge-Y*.506f,.094f,ash,moonstone);
        m.line(fin,edge+Y*.498f,.051f,aurum);
        m.line(edge+Y*.498f,prow,.048f,aurum);
        m.line(edge-Y*.493f,prow,.039f,plasma);
        m.line(edge-Y*.493f,fin,.046f,moonstone);
        const auto inset=edge+Z*(.112f*s);
        m.wedge(inset-X*.351f,inset+Y*.306f,inset+X*.146f,inset-Y*.306f,.043f,obsidian,slate);
        m.line(inset-X*.223f+Z*(s*.055f),inset+X*.111f+Z*(s*.055f),.052f,charge);
        const auto rim=b.lens-X*.206f+Z*(.573f*s);
        m.line(rim-Y*.538f,rim+Y*.538f,.076f,moonstone);
    }
    hoop(m,b.core-X*.469f,Y,Z,.874f,.091f,.135f,0,tau,12,brass,arc);
    m.rod(b.core-X*.769f,b.core-X*.712f,.463f,.631f,slate,8);
    m.tip(m.section(b.core-X*.771f,Y*.383f,Z*.383f,8),b.core-X*.914f,arc,true);

    // Aperture, lens break and floating iris. Radial shutters retract
    // under charge, exposing the core in the last part of the windup.
    m.rod(b.core,b.lens-X*.05f,.473f,.618f,basalt,10);
    m.rod(b.lens-X*.053f,b.lens,.666f,.591f,moonstone,12);
    hoop(m,b.lens,Y,Z,.644f,.087f,.033f,0,tau,12,aurum,charge);
    hoop(m,b.lens+X*.047f,Y,Z,.498f,.046f,.041f,0,tau,12,arc,charge);
    const auto center=b.lens+X*.097f;
    m.rod(b.lens,center,.417f,.353f,obsidian,12);
    m.tip(m.section(center,Y*.237f,Z*.237f,10),b.bore,eye);
    for(int i=0;i<6;++i) {
        const float a=tau*i/6.f+b.spin*.417f;
        const auto r=Y*std::cos(a)+Z*std::sin(a),v=cross3(X,r);
        const auto edge=center+r*(.214f+.146f*p.charge);
        const auto rim=center+r*.629f;
        m.wedge(edge,rim-v*.121f,rim+v*.203f,edge+v*.076f,.047f,basalt,brass);
        m.line(edge+X*.039f,edge+X*.039f+v*.071f,.022f,charge);
    }
    // Broken brass armillary around the optical axis.
    for(float s:{-1.f,1.f}) {
        const float start=(s>0?0.f:tau*.5f)+.499f+.228f*std::sin(b.spin*.817f);
        // The vertical fork retracts as the horizontal ring expands on
        // contact. Preserve clearance for its longest tooth, even on hit.
        const float radius=std::min(1.764f+b.split*.521f,b.core.y-.36f-.11f*b.storm);
        const auto gimbal=b.core+X*(.124f+.213f*b.focus);
        hoop(m,gimbal,Y,Z,radius,.188f,.109f,start,2.143f,13,brass,arc);
        hoop(m,gimbal+X*.118f,Y,Z,radius-.066f,.045f,.016f,start,2.143f,13,arc,arc);
        for(int j=0;j<5;++j) {
            const auto t=start+.073f+j*.498f;
            const auto r=Y*std::cos(t)+Z*std::sin(t),v=cross3(X,r);
            const auto stop=gimbal+r*(radius-.063f);
            const auto tip=gimbal+r*(radius+(j%2?.126f:.286f)+.11f*b.storm);
            casting(m,stop,tip,v*.137f,X*.171f,j%2?aurum:ash,.691f);
            if(!(j%2))m.line(stop+X*.178f,tip+X*.119f,.034f,eye);
        }
    }
    // The secondary band tilts as the crush wave descends. The forks
    // rise independently of the long spindle, preserving the halo gap.
    const auto orbit=unit(cross3(Y,polar)+Y*(.288f+.454f*b.storm));
    auto axis=b.core-Y*(.451f+.922f*b.crush);
    const float span=1.754f+.477f*b.ring+.33f*b.crush;
    axis.y=std::max(axis.y,(span+.016f)*std::abs(orbit.y)+.093f);
    for(int i=0;i<3;++i) {
        const float angle=b.spin+tau*i/3.f;
        hoop(m,axis,polar,orbit,span,.092f,.053f,angle,1.783f,9,slate,arc);
        hoop(m,axis,polar,orbit,span+.016f,.037f,.067f,angle,1.359f,8,arc,charge);
        satellite(m,p,b,i,1.f);
        const float rise=sat(p.opening-(i==1?1.f:0.f));
        if(rise>.019f)satellite(m,p,b,i+3,rise);
    }
}

#include "whiteout.inl"
#include "maelstrom.inl"

P muzzle(const Pose& p,const Enemy& e) {
    switch(e.bossForm) {
        case BossForm::Harvester: return Harvester(p,e).bore;
        case BossForm::Widow: return Widow(p,e).eye;
        case BossForm::Obelisk: return Obelisk(p,e).bore;
        case BossForm::Whiteout: return Whiteout(p,e).socket;
        case BossForm::Maelstrom: return Maelstrom(p,e).eye;
        default: return Matriarch(p).nozzle;
    }
}
void draw(Sculpt& m,const Pose& p,const Enemy& e) {
    switch(e.bossForm) {
        case BossForm::Harvester: harvester(m,p,e); break;
        case BossForm::Widow: widow(m,p,e); break;
        case BossForm::Obelisk: obelisk(m,p,e); break;
        case BossForm::Whiteout: whiteout(m,p,e); break;
        case BossForm::Maelstrom: maelstrom(m,p,e); break;
        default: break;
    }
}
} // namespace guardians
