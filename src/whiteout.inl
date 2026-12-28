// WHITEOUT ENGINE. A shaft borer on two caterpillar tracks. The outriggers
// are both snow hammers and smaller, counter-rotating cutters. Their last
// stage extends the cooling combs, leaving the lane down the middle open.
struct Whiteout {
    P hull,drive,bit,gun,press,socket;
    float spin,load,spread,slip,raise,smash,fracture;
    Whiteout(const Pose& p,const Enemy& e) {
        const Act a(e,p.pattern==0?.52f:.76f);
        const float t=strikeProgress(e);
        const float drill=p.pattern==0?a.fire:0;
        const float shot=p.pattern==1?a.fire:0;
        const float lift=p.pattern==2?a.wind-a.fire:0;
        const float twins=p.pattern==3?a.fire:0;
        // .55/.65, .60/.70 and .70/.80 are the late marks in regional combat.
        const float at=p.pattern==0?.55f/.65f:p.pattern==1?.60f/.70f:.70f/.80f;
        fracture=p.pattern==2||(p.pattern==0&&!p.stage)?0:storm::pulse(t,at-.246f,at,1.f);
        load=a.wind-a.fire;
        spread=p.pattern==3?a.brace:0;
        slip=p.pattern==1?a.wind:0;
        raise=lift+.31f*load+.12f*a.open;
        smash=p.pattern==2?a.fire:fracture*(p.pattern==3?.89f:.36f);
        const float roll=.047f*p.move*std::sin(4*tau*p.cycles)+.027f*p.breath;
        hull={-.174f-.216f*load-.148f*p.flinch+.107f*drill-.119f*shot,
              1.246f+roll+.185f*lift-.126f*smash-.121f*p.entry.land-.098f*p.flinch,
              .081f*p.flinch*p.parts.handed};
        drive=hull+P{1.151f+.182f*drill,.032f-.156f*drill,0};
        bit={2.491f+.509f*drill-.301f*load-.273f*shot-.23f*spread-.126f*p.flinch,
             drive.y-.211f+.298f*lift-.134f*drill+.106f*fracture,0};
        gun=hull+P{1.396f+.334f*slip-.237f*a.recoil,1.028f+.339f*slip+.278f*load,0};
        press={1.636f+.081f*drill,.29f+.321f*raise-.272f*smash,0};
        socket=p.pattern==1?gun:p.pattern==2?press:bit;
        // Whole turns across each action preserve angular continuity when
        // a new snapshot replaces Windup with Strike or Strike with Recover.
        const float q=sat(e.phase);
        const float turns=e.action==EnemyAction::Windup?q*q:e.action==EnemyAction::Strike?q*(2-q):0;
        spin=p.clock*1.706f+tau*(turns<1.f?turns:0.f)*(p.pattern==0?2.f:1.f);
        spin+=.19f*twins;
    }
};

// Several Engines can share the arena. Keep small points on the tool tips
// and tail lights, then energise the entire cutting edge early in the tell.
struct WhiteoutLights {
    Ink lamp,tip,ice;
    explicit WhiteoutLights(const Pose& p) {
        const float standby=1-ramp(0,.34f,p.charge);
        lamp=storm::dimLight(storm::pilot,{0xaf552c,.36f},standby);
        tip=storm::dimLight(storm::pilot,{0xb24820,1.92f},standby);
        ice=storm::dimLight(storm::edge,{0x639bb1,.241f},standby);
    }
    WhiteoutLights charged(const Pose& p,float gain) const {
        auto out=*this;
        out.lamp=p.hot(lamp,gain);
        out.tip=p.hot(tip,gain);
        return out;
    }
};

// Each bore has a continuous core beneath two helical flights. The bevel
// changes colour on the lip, so rotation reads even looking down the axis.
void auger(Sculpt& m,P start,P end,float radius,float spin,int steps,const WhiteoutLights& lights) {
    const auto along=unit(end-start);
    const auto up=cross3(Z,along);
    const auto hub=start+along*(radius*.157f);
    m.rod(start-along*(radius*.472f),hub,radius*.908f,radius,storm::midnight,10);
    m.rod(start,hub,radius*1.026f,radius*.993f,storm::blueIce,10);
    m.rod(hub,end,radius*.744f,0,storm::glacier,10);
    const auto cap=end-along*(radius*.229f);
    m.barb(cap,end,radius*.161f,radius*.144f,lights.tip);
    const float stepAngle=tau*1.32f/steps;
    const float c=std::cos(stepAngle),s=std::sin(stepAngle);
    const auto first=up*std::cos(spin)+Z*std::sin(spin);
    for(float sign:{-1.f,1.f}) {
        auto ray=first*sign;
        auto root=hub+ray*(radius*.667f);
        auto outer=hub+ray*radius;
        for(int i=1;i<=steps;++i) {
            ray=ray*c+cross3(along,ray)*s;
            const float f=float(i)/steps;
            const auto station=mix(hub,cap,f);
            const float width=radius*(1-.836f*f);
            const auto next=station+ray*(width*.637f);
            const auto lip=station+ray*width;
            m.wedge(root,outer,lip,next,width*.123f,storm::midnight,
                    sign>0?storm::snow:storm::blueIce);
            m.line(outer,lip,(.057f-.033f*f)*radius,sign>0?lights.ice:lights.lamp);
            root=next;
            outer=lip;
        }
    }
}

void snowTrack(Sculpt& m,const Pose& p,const WhiteoutLights& lights,const Enemy& e,float s) {
    // Three full belt revolutions per odometer wrap. On the underside a
    // cleat moves back exactly as far as the chassis travelled that tick.
    constexpr float belt=25.6f/3.f,straight=2.524f,r=(belt-straight*2)/tau;
    constexpr int pads=24;
    const auto side=Z*s;
    const P axle{-.25f,r+.083f,s*1.219f};
    casting(m,axle-X*1.486f,axle+X*1.486f,Y*.448f,Z*.278f,storm::midnight);
    const float advance=e.stride-belt*std::floor(e.stride/belt);
    for(int i=0;i<pads;++i) {
        float d=advance+belt*(float(i)/pads);
        if(d>=belt)d-=belt;
        P center,radial;
        const float sign=d<belt*.5f?1.f:-1.f;
        if(sign<0)d-=belt*.5f;
        if(d<straight) {
            radial=Y*(-sign);
            center=axle+X*((straight*.5f-d)*sign)+radial*r;
        } else {
            const float arc=(d-straight)/r;
            radial=P{-std::sin(arc),-std::cos(arc),0}*sign;
            center=axle-X*(sign*straight*.5f)+radial*r;
        }
        const auto tangent=cross3(radial,Z);
        const auto up=radial*.045f,half=tangent*.16f;
        const auto inner=m.section(center-Z*.337f,up+half,up-half,4);
        const auto outer=m.section(center+Z*.337f,up+half,up-half,4);
        if(m.dying)m.fall.nextPart();
        m.cap(inner,tread,true); m.link(inner,outer,i%3?tread:steel); m.cap(outer,tread);
        if(i%3==0)m.line(center+side*.292f+up,center-side*.28f+up+half*.46f,.027f,storm::glacier);
    }
    // Three recessed road wheels. A bearing stripe follows the odometer
    // independently of the sprung, recoiling body above.
    for(int i=-1;i<=1;++i) {
        const auto center=axle+X*(straight*.5f*i);
        const auto hub=center+side*.362f;
        m.rod(center-side*.308f,hub,.484f,.482f,rubber,10);
        m.rod(hub,hub+side*.045f,.419f,.37f,storm::glacier,10);
        m.rod(hub+side*.045f,hub+side*.096f,.273f,.246f,storm::midnight,8);
        m.rod(hub+side*.093f,hub+side*.137f,.173f,.137f,i?steel:lights.lamp,6);
        const float a=-tau*(e.stride*8.f/25.6f)+i*1.83f;
        const P ray{std::cos(a),std::sin(a),0};
        for(float sign:{-1.f,1.f}) {
            m.line(hub+side*.117f+ray*(sign*.131f),hub+side*.069f+ray*(sign*.342f),
                   .041f,sign<0?rimSteel:storm::blueIce);
        }
    }
    const auto skirt=axle+Y*.668f;
    casting(m,skirt-X*1.655f,skirt+X*1.579f,Y*.131f,Z*.401f,storm::glacier);
    const auto skirtSeam=skirt+side*.404f;
    m.line(skirtSeam-X*1.443f,skirtSeam+X*1.461f,.053f,storm::snow);
    // Repeated direction marks on the broad guards show where the bit
    // will travel even when it points away from the camera.
    for(int i=0;i<3;++i) {
        const auto mark=skirt+X*(.598f+.289f*i)+Y*.135f;
        for(float k:{-1.f,1.f}) {
            const auto wing=mark+Z*(k*.254f)-X*.151f;
            flap(m,mark,wing,wing-X*.131f,mark-X*.131f,i==2?storm::snow:storm::midnight);
        }
        const auto louver=skirt-X*(.688f+.276f*i)+Y*.142f;
        m.line(louver-Z*.236f,louver+Z*.236f,.065f,storm::midnight);
    }
    const auto heel=axle-X*1.828f;
    m.line(heel+Y*.054f,heel+Y*.311f,.079f,p.hot(lights.tip,.36f));
}

void outrigger(Sculpt& m,const Whiteout& b,const WhiteoutLights& lights,float s) {
    const auto side=Z*s;
    const auto pivot=b.hull+side*.819f+Y*.643f-X*.217f;
    const auto socket=P{.034f-.319f*b.load,1.826f+.236f*b.raise-.245f*b.smash,
                        s*(1.984f+.966f*b.spread)};
    const auto rail=mix(pivot,socket,.61f)+Y*.141f;
    const auto sole=P{socket.x,.043f+.571f*(1-b.smash)+.917f*b.raise,socket.z};
    const auto stem=sole+Y*.78f;
    const auto warning=lights.lamp;
    m.rod(pivot,rail,.277f,.243f,storm::midnight,7);
    m.rod(rail,socket,.213f,.192f,chrome,7);
    m.rod(pivot-X*.244f,socket-X*.239f,.117f,.094f,steel,6);
    m.hose(pivot,pivot+Y*.595f+side*.311f,socket+Y*.383f-side*.139f,socket,.069f,tyre);
    m.rod(socket-Y*.398f,socket+Y*.293f,.319f,.362f,storm::glacier,8);
    m.rod(socket+Y*.293f,socket+Y*.387f,.383f,.315f,storm::snow,8);
    m.rod(socket+Y*.371f,socket+Y*.419f,.216f,.193f,warning,7);
    // Paired hydraulic pistons stay attached even as the hammer rises
    // past the shoulder. A lower collar comes down flat on the ice.
    for(float k:{-1.f,1.f}) {
        const auto link=X*(k*.226f);
        const auto a=socket+link+Y*.251f;
        const auto c=sole+link+Y*.245f;
        m.rod(a,c,.089f,.082f,worn,6);
        m.rod(a,mix(a,c,.52f),.135f,.124f,storm::midnight,6);
    }
    m.rod(sole,sole+Y*.169f,.394f,.411f,storm::midnight,8);
    m.rod(sole+Y*.17f,sole+Y*.242f,.404f,.389f,warning,8);
    m.rod(sole+Y*.242f,stem,.385f,.261f,storm::snow,8);
    const auto bit=stem+P{1.315f+.468f*b.spread,-.348f-.137f*b.spread+.604f*b.raise,0};
    const auto start=stem+X*.376f;
    casting(m,stem-X*.511f,start,Y*.313f,Z*.362f,storm::midnight,.914f);
    m.line(stem-X*.339f+side*.359f,start+side*.344f,.053f,lights.ice);
    auger(m,start,bit,.334f,-s*b.spin,9,lights);
    const auto wing=stem+side*.274f;
    const auto knuckle=wing+P{-.338f,.138f,s*.24f};
    const auto wingTooth=knuckle+P{-.34f,.312f+.146f*b.spread,s*.111f};
    m.wedge(wing+X*.378f,knuckle,wingTooth,wing+Y*.263f,.116f,storm::glacier,storm::snow);
    m.line(knuckle,wingTooth,.046f,lights.ice);
}

void whiteout(Sculpt& m,const Pose& p,const Enemy& e) {
    const Whiteout b(p,e);
    const WhiteoutLights baseLights(p);
    const auto lights=baseLights.charged(p,.92f),flank=baseLights.charged(p,.71f);
    const auto signal=lights.lamp;
    const auto hullShell=b.hull-X*.368f;
    const auto brow=hullShell+P{-.181f,1.065f,0};
    const auto deck=brow+P{-.062f,.277f,0};
    casting(m,b.hull-X*1.618f,b.drive,Y*.494f,Z*.931f,storm::midnight,.883f);
    casting(m,hullShell-Y*.034f,brow,Z*.974f,X*.942f,storm::glacier,.829f);
    casting(m,brow-Y*.264f,brow,Z*.879f,X*.849f,oil,.927f);
    casting(m,brow-Y*.111f,brow+Y*.042f,Z*.858f,X*.839f,signal,.951f);
    casting(m,brow+Y*.026f,deck,Z*.948f,X*.907f,storm::snow,.782f);
    // Rectangular intake between the radiator rows. A bright band travels
    // toward the drill, independent of the rotating helical flights.
    casting(m,deck-X*.564f,deck+X*.536f,Y*.063f,Z*.242f,storm::midnight);
    for(int i=-2;i<=2;++i) {
        const auto at=deck+X*(.197f*i)+Y*.079f;
        const float pulse=.5f+.5f*std::cos(10.f*p.clock-1.257f*i);
        auto vent=storm::blueIce;
        vent.heat+=pulse*p.charge*.971f;
        m.line(at-Z*.194f,at+Z*.194f,.052f,vent);
    }
    // The high split-fault projector sits clear of the spinning cutter.
    const auto breech=b.gun-X*.913f-Y*(.297f*b.slip);
    m.rod(hullShell+Y*.409f,breech,.441f,.352f,storm::midnight,8);
    m.rod(breech,b.gun-X*.201f,.413f,.329f,storm::glacier,8);
    m.rod(b.gun-X*.258f,b.gun-X*.092f,.386f,.424f,storm::snow,8);
    storm::lens(m,b.gun,X,.297f,lights.tip,10);
    m.rod(b.drive-X*.524f,b.drive,.698f,.782f,steel,10);
    auger(m,b.drive,b.bit,.814f,b.spin,19,lights);
    // Ground socket between the tracks. Both flank hammers follow this
    // stroke, but the wave is generated from the centre of the machine.
    m.rod(b.press+Y*.078f,b.press+Y*.571f,.288f,.19f,storm::midnight,7);
    m.rod(b.press+Y*.018f,b.press+Y*.16f,.372f,.341f,steel,8);
    m.tip(m.section(b.press+Y*.024f,X*.31f,Z*.31f,8),b.press,lights.tip);
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        snowTrack(m,p,baseLights,e,s);
        outrigger(m,b,flank,s);
        const auto root=b.drive+side*.664f;
        const auto guard=root+P{.856f,.426f,s*.212f};
        const auto plow=root+P{.556f,-.49f,s*.389f};
        const auto pick=plow+P{.387f,-.166f,s*.061f};
        m.wedge(root-X*.448f,plow,pick,guard,.211f,storm::glacier,storm::snow);
        m.line(guard,pick,.067f,storm::blueIce);
        m.line(root+Y*.344f,guard,.07f,lights.ice);
        m.rod(guard-X*.46f,guard,.116f,.078f,storm::midnight,5);
        const auto brace=brow+side*.814f;
        m.line(brace-X*.537f,brace+X*.642f,.113f,storm::midnight);
        m.line(guard,brace+X*.471f,.091f,steel);
        m.line(guard+Y*.103f,brace+X*.46f+Y*.134f,.069f,storm::snow);
        const auto fin=b.gun+side*.296f-X*.268f;
        const auto horn=fin+P{-.557f,.248f+.326f*b.slip,s*(.328f+.286f*b.slip)};
        m.wedge(fin+X*.136f,fin-Y*.223f,horn,fin+Y*.192f,.114f,storm::glacier,storm::snow);
        m.line(fin+Y*.184f,horn,.046f,signal);
        // Fold-out radiator banks. Successive phase breaks expose the
        // orange coil and then the second, longer row of ice-encrusted fins.
        const auto bank=hullShell-X*.889f+side*.772f;
        const auto bankCrown=bank+P{-.248f,1.274f+.191f*b.raise,s*.284f};
        m.rod(bank,bankCrown,.283f,.212f,storm::midnight,7);
        m.rod(bankCrown-Y*.203f,bankCrown+Y*.058f,.305f,.316f,storm::glacier,8);
        m.rod(bankCrown+Y*.058f,bankCrown+Y*.121f,.239f,.251f,signal,8);
        m.hose(bank-X*.176f,bank-X*.579f+Y*.25f,brace-X*.499f+Y*.48f,brace,.078f,steel);
        for(int i=0;i<4;++i) {
            const float open=i<2?sat(p.opening):sat(p.opening-1.f);
            const auto base=deck+X*(-.58f+.334f*i)+side*.406f;
            const auto toe=base+P{-.36f-.251f*open,.513f+.253f*(1.f-i/3.f)+.454f*open,
                                 s*(.219f+.348f*open+.107f*b.load)};
            const auto tip=toe+P{-.173f,.144f+.037f*(i%2),s*.119f};
            m.wedge(base+X*.144f,base-X*.16f,toe,tip+X*.087f,.14f,storm::midnight,storm::blueIce);
            m.line(base+side*.12f,toe+side*.077f,.058f,i%2?storm::snow:lights.ice);
            if(open>.01f) {
                const auto back=base+side*.191f;
                m.barb(back,mix(back,tip+side*.307f,open),.114f*open,.103f*open,storm::snow,X);
                m.line(back-X*.069f,mix(back,toe,open),.051f*open,signal);
            }
        }
    }
    const auto rear=hullShell-X*1.192f;
    casting(m,rear-X*.236f,rear+X*.183f,Y*.418f,Z*.891f,storm::midnight);
    for(int i=-3;i<=3;++i) {
        const auto at=rear-X*.251f+Z*(i*.218f);
        m.line(at-Y*.221f,at+Y*.29f,.066f,i%3?steel:signal);
    }
}
