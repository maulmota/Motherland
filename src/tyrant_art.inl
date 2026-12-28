// The four tyrants share the monster coordinate frame and ground clipping.
// Everything, including a broken joint, is derived from the current snapshot.
namespace tyrantArt {
using guardians::casting;
using guardians::hoop;
constexpr Ink gold{0xe6ad65,.09f,Surface::Metal}, ash{0xc9bca4,.07f,Surface::Metal};
constexpr Ink salt{0xffe7ba,.16f}, gunmetal{0x24313c,.028f,Surface::Metal};
constexpr Ink black{0x13111b,.012f,Surface::Metal}, brass{0xa46531,.05f,Surface::Metal};

float height(Tyrant tyrant) {
    switch(tyrant) {
        case Tyrant::Engine: return 5.86f;
        case Tyrant::Prophet: return 5.7f;
        case Tyrant::Queen: return 4.1f;
        case Tyrant::Mimic: return 4.65f;
        default: return monsterHeight(EnemyKind::Boss);
    }
}

// A convex lens with a real vertex at the point sampled by monsterMuzzle.
void lens(Sculpt& m,P tip,P normalAxis,P up,float radius,Ink pigment) {
    const P across=unit(cross3(normalAxis,up));
    const P vertical=cross3(across,normalAxis);
    const P base=tip-normalAxis*(radius*.31f);
    m.rod(base-normalAxis*.095f,base,radius*1.31f,radius*1.13f,black,10);
    auto rim=m.section(base,vertical*radius,across*radius,10);
    m.tip(rim,tip,pigment);
}

// CATHEDRAL ENGINE. A four-legged blast furnace. Its radial window is pitched
// up to the street camera, leaving the two leg locks clear below the nave.
constexpr Ink basalt{0x39383a,.03f,Surface::Metal}, clay{0xad4830,.06f,Surface::Metal};
constexpr Ink kiln{0xff6614,1.4f}, honey{0xffb431,2.14f}, keyLight{0x4dffdb,2.7f};
struct Engine {
    float sign,broken,lift,slam,vent,unlock,replant,opposite;
    P nave,bore,normal,up;
    Engine(const Pose& p,const Enemy& e) {
        sign=p.pattern==3?-1.f:1.f;
        // The host replaces the stomp with a long recovery on a direct
        // flank hit. Take the load off the leg before dropping the nave.
        const bool snapped=e.action==EnemyAction::Recover&&e.duration>=1.70f;
        const float t=sat(e.phase);
        broken=snapped?ramp(0,.12f,t)*(1-ramp(.68f,1,t)):0.f;
        lift=snapped?.81f*(1-ramp(0,.16f,t)):p.coil;
        slam=snapped?0:p.hit;
        // Teal means the host can still cancel this attack. Later beats
        // alternate the feet without presenting another vulnerable lock.
        unlock=e.action==EnemyAction::Windup?ramp(0,.14f,t)*(1-ramp(.968f,1.f,t)):0.f;
        const float stepTime=e.action==EnemyAction::Strike?e.duration*t:0.f;
        const float count=stepTime/.30f;
        const int stepIndex=int(count);
        const float fraction=count-stepIndex;
        replant=stepTime+.151f<e.duration?4*fraction*(1-fraction):0.f;
        opposite=(stepIndex&1)?0.f:1.f;
        slam*=1-.68f*replant;
        vent=sat(.5f*p.opening+.53f*p.charge);
        const float rock=.055f*p.move*std::sin(p.cycles*2*tau);
        nave={-.23f+.17f*slam-.15f*lift-.26f*p.flinch,
              2.32f+.043f*p.breath+rock+.18f*lift-.34f*slam-.68f*broken-.25f*p.flinch-.28f*p.entry.land,
              sign*(.32f*broken-.17f*lift)};
        const float tilt=.56f+.2f*lift-.28f*slam-.16f*broken;
        normal={std::cos(tilt),std::sin(tilt),0};
        up={-normal.y,normal.x,0};
        bore=nave+Y*.29f+normal*1.53f;
    }
};

void engineLeg(Sculpt& m,const Pose& p,const Engine& a,float s,bool rear) {
    const P side=Z*s;
    const bool lead=!rear && s==a.sign;
    const float next=lead?1-a.opposite:a.opposite;
    const float lifted=rear?0.f:(lead?a.lift:0.f)+next*a.replant*.74f,snap=lead?a.broken:0.f;
    const float winding=lead?a.unlock:0.f;
    const P stepOffset=p.foot(p.cycles+((s>0)==rear?.5f:0),.38f,.63f);
    const P pad=P{rear?-1.3f:.55f,.18f,s*(rear?1.38f:1.62f)}+stepOffset+
                P{.24f*lifted+.12f*snap,.74f*lifted,.24f*s*snap};
    const P hip=a.nave+P{rear?-.74f:.22f,-.27f,s*.77f};
    const P knee=mix(P{rear?-1.73f:.55f,1.44f+.63f*lifted-.21f*a.slam,s*(rear?1.8f:1.62f)}
                     +stepOffset*.44f+Y*(.09f*p.breath),pad+P{.5f,.27f,.29f*s},snap);
    const P socket=knee+P{-.16f,.42f,-s*.43f}*snap;
    m.rod(hip,socket,.29f,.247f,gunmetal,8);
    m.pod(hip+Y*.21f,socket+Y*.04f,.29f,.31f,rear?basalt:clay);
    m.line(hip+side*.17f,socket+side*.19f,.057f,gold);
    const auto beam=hip+Y*.287f-X*.113f,cap=socket+Y*.223f;
    m.rod(beam,cap,.118f,.104f,ash,6);
    m.rod(beam,mix(beam,cap,.61f),.156f,.142f,brass,6);
    m.hose(hip-Y*.16f,hip-Y*.83f+side*.39f,knee-X*.56f-Y*.37f,knee,.079f,black);
    m.rod(pad+Y*.082f,knee,.246f,.167f,steel,7);
    m.pod(pad+X*.11f+Y*.083f,mix(pad,knee,.82f)+X*.11f+Y*.047f,.21f,.31f,ash,6,X);
    for(float i:{-1.f,1.f}) {
        const P rail=side*(i*.214f);
        m.line(pad+rail,knee+rail,.052f,brass);
        m.rod(pad+rail,mix(pad,knee,.48f)+rail,.083f,.093f,black);
    }
    // The ankle stays flat through leg recoil. A split sole leaves a visible
    // gap under the raised foot and a blocky two-toed imprint on landing.
    casting(m,pad-Y*.18f,pad+Y*.15f,Z*.405f,X*.397f,basalt,.88f);
    for(float z:{-1.f,1.f}){
        const P toe=pad+Z*(.204f*z)+X*.26f;
        casting(m,toe-X*.24f,toe+X*.42f-Y*.056f,Y*.164f,Z*.167f,clay,.69f);
        m.line(toe+Y*.171f-X*.1f,toe+Y*.064f+X*.41f,.04f,gold);
    }
    m.rod(knee-side*.28f,knee+side*.28f,.388f,.384f,black,9);
    const P pivot=knee+side*.29f;
    const P facing=unit(side+X*.44f+Y*.67f);
    const P axis=cross3(facing,unit(cross3(Y,facing)));
    const P lateral=cross3(facing,axis);
    const P shutter=pivot+facing*.084f;
    m.rod(pivot-facing*.15f,shutter,.39f,.36f,brass,10);
    const Ink lock=lead&&winding>.035f?p.hot(keyLight,1.24f):snap>.23f?ember:gold;
    hoop(m,shutter,axis,lateral,.346f,.058f,.035f,0,tau,10,lock,black);
    lens(m,shutter+facing*.099f,facing,axis,.236f,lock);
    for(float k:{-1.f,1.f}) {
        const P d=axis*k;
        const P start=shutter+d*(.061f+.259f*winding)+facing*.104f;
        m.wedge(start+lateral*.29f,start+d*.405f,start-lateral*.29f,start-facing*.061f,.081f,ash,gold);
        if(snap>.01f) {
            const auto torn=socket+side*.09f+d*.1f;
            m.barb(torn,torn+P{.22f*k,-.38f,.24f*s}*snap,.08f,.08f,ember);
        }
    }
    if(winding>.04f) {
        // Additional top-facing marks keep the far-side lock visible in
        // quarter view without painting an extra damage circle on the road.
        const auto hinge=knee+side*.32f+Y*.415f;
        for(float k:{-1.f,1.f})
            m.line(hinge+X*(k*.28f),hinge+side*.21f,.067f*winding,lock);
    }
}

void spire(Sculpt& m,P base,float height,float radius,Ink wall,Ink lamp) {
    const auto beam=base+Y*(height*.57f),peak=base+Y*height;
    casting(m,base,beam,Z*radius,X*radius,wall,.85f);
    casting(m,beam-Y*.086f,beam+Y*.06f,Z*(radius*1.09f),X*(radius*1.09f),gold);
    m.rod(beam,peak,radius*1.27f,0,basalt,4);
    for(int i=0;i<4;++i) {
        const P radial=turn(tau*.25f*i);
        const P sill=base+Y*(height*.16f)+radial*(radius*.99f);
        const P lintel=beam+radial*(radius*.86f)-Y*.08f;
        m.rod(sill,lintel,radius*.227f,radius*.148f,lamp,4);
        m.line(beam+radial*radius*1.29f,peak,radius*.069f,gold);
    }
    m.rod(mix(beam,peak,.61f),peak,radius*.46f,.021f,gold,5);
}

void cathedral(Sculpt& m,const Pose& p,const Enemy& e) {
    const Engine a(p,e);
    const P hub=a.nave;
    const Ink heat=p.hot(honey,.84f);
    const P furnace=a.bore-a.normal*.142f;
    for(float s:{-1.f,1.f}) {
        engineLeg(m,p,a,s,true);
        engineLeg(m,p,a,s,false);
    }
    casting(m,hub-Y*.68f,hub+Y*.54f,Z*1.16f,X*1.19f,basalt,.87f);
    casting(m,hub-Y*.61f,hub-Y*.48f,Z*1.17f,X*1.23f,brass);
    casting(m,hub+Y*.47f,hub+Y*.72f,Z*1.09f,X*1.08f,ash,.89f);
    spire(m,hub+P{-.78f,.51f,0},2.38f+.29f*a.vent,.487f,clay,heat);
    for(float s:{-1.f,1.f}) {
        const P z=Z*s;
        const P flank=hub+P{-.19f,.16f,s*(.978f+.183f*a.vent)};
        spire(m,flank,1.87f+.44f*sat(p.opening),.327f,ash,kiln);
        // A semaphore on the same side of the roof repeats the knee's
        // signal above the stacks, even when the nave hides the far leg.
        const auto flag=hub+P{.145f,1.09f,s*(1.478f+.104f*a.vent)};
        const float open=s==a.sign?a.unlock:0.f;
        const auto pole=flag+P{.091f,.577f+.61f*open,s*(.083f+.228f*open)};
        m.rod(flank+Y*.537f,flag,.099f,.062f,brass,6);
        m.line(flag,pole,.053f,gold);
        m.rod(pole,pole+Y*.088f,.079f,.065f,open>.033f?keyLight:gold,6);
        if(open>.033f) {
            for(float i:{-1.f,1.f}) {
                const auto end=pole+X*(i*.216f*open)+Y*.091f;
                m.line(end,pole+z*(.304f*open),.066f*open,keyLight);
            }
        }
        for(int i=0;i<3;++i) {
            const auto root=hub+P{-.98f-.16f*i,-.18f,s*(.62f+.27f*i)};
            const auto chimney=root+P{-.31f,1.53f-.197f*i+.48f*sat(p.opening-1),s*.22f};
            m.rod(root,chimney,.126f,.148f,black,7);
            m.rod(chimney-Y*.24f,chimney,.18f,.172f,brass,7);
            m.rod(chimney,chimney+Y*.024f,.126f,.116f,heat,7);
        }
        // Flying buttresses bridge the gap between the outer towers and
        // the tall rear furnace. The centre stays open for the rose window.
        const auto apex=hub+P{-.73f,1.69f,0};
        m.pod(apex,flank+Y*.79f,.14f,.152f,gold);
        const P footing=hub+P{.55f,-.37f,1.09f*s};
        const P arch=flank+Y*1.f+z*.094f;
        m.hose(footing,footing+Y*.98f,arch+X*.53f,arch,.114f,ash);
        m.hose(footing+z*.14f,footing+Y*.94f+z*.14f,arch+X*.62f+z*.14f,arch+z*.14f,.054f,brass);
        m.rod(footing,footing+Y*.23f,.217f,.163f,clay,6);
        const auto root=hub+P{-.68f,.12f,s};
        m.hose(root,root-X*.77f-Y*.71f,root-X*1.2f+Y*.76f,apex,.10f,black);
        for(int i=0;i<4;++i) {
            const auto edge=hub+P{.34f-.39f*i,-.36f,s*1.134f};
            m.line(edge,edge+Y*.63f,.081f,brass);
            m.line(edge-X*.14f,edge-X*.14f+Y*.48f,.044f,kiln);
        }
    }
    m.rod(hub+Y*.29f,furnace,1.1f,.917f,black,12);
    hoop(m,furnace,a.up,Z,1.02f,.125f,.166f,0,tau,16,brass,ash);
    hoop(m,furnace+a.normal*.103f,a.up,Z,.895f,.056f,.064f,0,tau,16,kiln,honey);
    const float spin=.14f*std::sin(p.clock*.72f)+a.vent*.52f;
    for(int i=0;i<8;++i) {
        const float alpha=tau*i/8+spin;
        const P d=a.up*std::cos(alpha)+Z*std::sin(alpha);
        const P tangent=cross3(a.normal,d);
        const P petal=furnace+d*.545f+a.normal*.037f;
        m.wedge(petal-d*.257f,petal+tangent*.176f,petal+d*.255f,petal-tangent*.176f,
                .068f,i%2?clay:kiln,i%2?kiln:heat);
        m.line(furnace+(d+tangent*.414f)*.198f,furnace+(d+tangent*.414f)*.808f,.035f,gold);
        m.pod(furnace+d*.9f+a.normal*.166f,furnace+d*1.08f+a.normal*.166f,.064f,.072f,ash,4);
    }
    hoop(m,furnace+a.normal*.072f,a.up,Z,.318f,.07f,.069f,0,tau,10,gold,clay);
    lens(m,a.bore,a.normal,a.up,.226f,heat);
}

// RED PROPHET. The mask is a blank ceramic altar above a hinged feeding
// cavity. The hands conduct the ritual, drawing the two intake hoses inward.
constexpr Ink cassock{0x780f32,.066f,Surface::Cloth}, scarletCloth{0xc31b38,.096f,Surface::Cloth};
constexpr Ink folds{0x3a1024,.045f,Surface::Cloth}, velvet{0x991231,.057f,Surface::Cloth};
constexpr Ink pulse{0xff163e,2.15f}, syrup{0xc22244,.22f,Surface::Skin}, pale{0xffbaa4,2.94f};

struct Prophet {
    P pelvis,chest,mask,bore,normal,halo;
    float feed,swallow,cast,sway;
    Prophet(const Pose& p,const Enemy& e) {
        const bool call=p.pattern==3;
        const bool starved=call&&e.action==EnemyAction::Recover&&e.duration>=1.70f;
        const float recoil=starved?1-ramp(.52f,1.f,e.phase):0.f;
        feed=call?p.coil:0.f;
        swallow=call&&!starved?p.hit:0.f;
        cast=call?0:p.hit;
        sway=.1f*std::sin(p.clock*1.32f);
        pelvis={-.19f,1.56f+.056f*p.breath-.16f*p.flinch-.23f*p.entry.land,
                .105f*p.move*std::sin(tau*p.cycles)};
        chest=pelvis+P{.16f-.34f*feed+.35f*swallow+.27f*cast-.19f*p.flinch-.331f*recoil,
                       1.027f+.163f*feed-.272f*swallow-.19f*cast-.404f*recoil,.56f*sway};
        mask=chest+P{.29f+.16f*swallow,.81f+.05f*p.breath-.15f*swallow-.08f*cast,0};
        normal=unit(X+Y*(.42f+.51f*feed-.17f*swallow));
        bore=chest+normal*(.681f+.136f*feed)-Y*.14f;
        halo=chest+P{-.54f,.79f+.056f*p.breath,0};
    }
};

// A common two-bone suit under the diver's plates and the cleric's robes.
// The raised heel follows the ankle. The sole is level at both contacts.
void suitLeg(Sculpt& m,const Pose& p,P pelvis,float s,Ink shell,Ink inset) {
    const P side=Z*s;
    const P hip=pelvis+side*.291f;
    const P ankle=P{.31f*s,.214f,.52f*s}+p.foot(p.cycles+(s>0?.5f:0),.31f,.62f);
    const P knee=joint(hip,ankle,X+side*.43f,.887f,.795f);
    const auto toe=ankle+X*.256f-Y*.045f;
    casting(m,toe-Y*.168f,toe+Y*.057f,Z*.228f,X*.43f,black,.89f);
    m.pod(ankle-X*.21f,toe+X*.432f,.205f,.242f,shell,7);
    m.rod(hip,knee,.238f,.164f,black,7);
    m.pod(hip+side*.091f,knee+side*.117f,.191f,.246f,shell,6,X);
    m.rod(ankle,knee,.177f,.16f,gunmetal,7);
    m.pod(ankle+X*.02f,knee+X*.16f,.185f,.254f,shell,6,X);
    m.pod(knee-X*.117f,knee+X*.278f,.251f,.208f,shell);
    m.line(knee+side*.182f+X*.153f,ankle+side*.183f+X*.127f,.039f,inset);
    m.rod(knee+side*.157f,knee+side*.238f,.135f,.106f,inset,6);
}

void robes(Sculpt& m,const Pose& p,const Prophet& a) {
    // Individually pleated panels taper into uneven tails. An open split
    // shows the strides and keeps the centre of the silhouette dark.
    for(int i=0;i<12;++i) {
        const float angle=tau*(float(i)+.5f)/12.f;
        const P radial=turn(angle),tangent=cross3(radial,Y);
        const float pleat=i%2?.075f:-.075f;
        const float wave=std::sin(p.clock*2.06f+angle*2.13f);
        const P start=a.pelvis+radial*.461f+Y*.31f;
        const P fold=a.pelvis+radial*(.78f+pleat)-Y*.42f-X*.117f;
        const float flareOut=1.06f+.19f*a.feed+.081f*wave+pleat;
        const float front=std::max(radial.x,0.f);
        P hem=radial*flareOut-X*(.52f+.34f*p.move+.21f*front)+Z*(a.sway+.102f*wave);
        hem.y=.16f+front*.58f+.076f*wave+.28f*a.feed+.13f*float(i%3);
        const P shift=radial*(.083f+pleat*.37f);
        const auto face=[&](P b,P c,float w,float r,Ink dye) {
            m.wedge(b-tangent*w,b+tangent*w,c+tangent*r,c-tangent*r,.087f,dye,i%3?velvet:folds);
        };
        face(start,fold,.152f,.235f,cassock);
        face(fold,hem,.235f,.357f,i%3?scarletCloth:cassock);
        if(i%3==1) {
            m.line(fold+shift,hem+shift,.032f,gold);
            m.line(hem+shift-tangent*.31f,hem+shift+tangent*.3f,.035f,brass);
        }
    }
}

void prophetArm(Sculpt& m,const Pose& p,const Prophet& a,float s) {
    const P side=Z*s;
    const float prayer=a.feed,reach=a.cast;
    const P root=a.chest+side*.626f+Y*.094f;
    const P palm=a.chest+P{.68f+.558f*prayer+1.08f*reach+.24f*a.swallow,
                          -.37f+1.4f*prayer-.45f*reach+.36f*a.swallow+.109f*std::sin(p.clock*2.37f+s),
                          s*(1.863f+.281f*prayer-1.24f*a.swallow-.83f*reach)};
    const P elbow=joint(root,palm,side-X*.72f-Y,1.117f,1.064f);
    const P sleeve=mix(elbow,palm,.72f);
    const P fore=unit(palm-elbow);
    m.pod(root,elbow,.37f,.375f,cassock,7);
    m.rod(root+Y*.244f,elbow,.226f,.164f,velvet,7);
    m.rod(elbow,palm,.14f,.116f,gunmetal,7);
    m.rod(elbow,sleeve,.31f,.404f,scarletCloth,8);
    m.rod(sleeve-fore*.104f,sleeve,.421f,.442f,gold,8);
    m.rod(sleeve,sleeve+fore*.064f,.397f,.421f,folds,8);
    m.wedge(elbow+side*.18f,sleeve+side*.292f,sleeve-Y*.91f-X*.35f,
            elbow-Y*1.19f-X*.521f,.091f,cassock,scarletCloth);
    // Exposed flexible conduit, with the intake pulse running back up the
    // sleeve only during a summon. It ends at the host, never at a dead pup.
    const P collar=a.chest+P{.37f,-.21f,s*.37f};
    const P middle=mix(collar,palm,.5f)-Y*(.83f-.42f*prayer)+X*.33f;
    m.hose(collar,middle-side*.39f,middle+side*.394f,palm,.084f,black,7);
    m.hose(collar+side*.115f,middle+Y*.14f-side*.34f,middle+Y*.14f+side*.31f,palm,.044f,
           prayer>.03f?p.hot(pulse,.53f):syrup,7);
    if(prayer>.036f) {
        const P b=middle-side*.39f,c=middle+side*.394f;
        for(int i=0;i<3;++i) {
            const float cycle=p.clock*1.13f+i/3.f;
            const float t=1.f-(cycle-std::floor(cycle));
            const P u=mix(mix(collar,b,t),mix(b,c,t),t);
            const P v=mix(mix(b,c,t),mix(c,palm,t),t);
            const P dotPos=mix(u,v,t);
            m.rod(dotPos, dotPos+unit(v-u)*.106f,.111f*prayer,.103f*prayer,pale);
        }
    }
    const P aim=unit(X+Y*(.96f*prayer-.77f*reach)+side*(.51f-.91f*a.swallow));
    m.pod(palm-fore*.15f,palm+aim*.246f,.164f,.206f,ash);
    lens(m,palm+aim*.269f,aim,Y,.103f,p.hot(pulse));
    for(int i=-1;i<=1;++i) {
        const P rootDigit=palm+Y*(float(i)*.123f)-side*.04f;
        const P knuckle=rootDigit+aim*.29f+side*(.193f+.17f*prayer)+Y*(.109f*i);
        m.rod(rootDigit,knuckle,.064f,.047f,gold);
        m.barb(knuckle,knuckle+aim*.224f-side*(.12f+.14f*a.swallow),.051f,.057f,salt);
    }
    m.rod(palm-side*.106f,palm+aim*.237f-side*.245f,.093f,.019f,ash);
    // Oversized epaulette and retrousse choir collar.
    m.pod(root-side*.323f,root+side*.616f-Y*.135f,.304f,.393f,scarletCloth,7);
    m.barb(root+side*.048f,root+side*.56f-X*.313f+Y*.531f,.211f,.224f,brass);
    m.line(root+X*.309f,root+X*.292f+side*.425f-Y*.17f,.046f,gold);
}

void redProphet(Sculpt& m,const Pose& p,const Enemy& e) {
    const Prophet a(p,e);
    const P chest=a.chest,mask=a.mask;
    for(float s:{-1.f,1.f}) suitLeg(m,p,a.pelvis,s,black,brass);
    robes(m,p,a);
    m.rod(a.pelvis-Y*.159f,chest,.44f,.666f,folds,9);
    m.rod(a.pelvis+Y*.082f,a.pelvis+Y*.26f,.573f,.551f,black,10);
    m.rod(a.pelvis+Y*.216f,a.pelvis+Y*.277f,.561f,.567f,gold,10);
    m.pod(chest-Y*.55f,chest+Y*.6f,.71f,.511f,cassock,9,Z);
    m.rod(chest,mask,.306f,.237f,black,8);
    // A clockwork halo sits behind the mitre. Its spokes rise in successive
    // rings while the hanging weights retain a vertical silhouette.
    const P u=unit(Y-X*.46f);
    const float spin=.131f*std::sin(p.clock*1.32f)+a.feed*.27f;
    const float r=1.31f+.11f*a.feed;
    hoop(m,a.halo,u,Z,r,.111f,.086f,0,tau,20,brass,black);
    hoop(m,a.halo,u,Z,r-.153f,.046f,.046f,0,tau,20,p.hot(pulse,.29f),gold);
    for(int i=0;i<16;++i) {
        const float angle=spin+i*tau/16;
        const P d=u*std::cos(angle)+Z*std::sin(angle);
        const P tangent=Z*std::cos(angle)-u*std::sin(angle);
        const P base=a.halo+d*(r-.042f);
        const float grow=i%2?sat(p.opening-1.f):sat(p.opening);
        const float len=i%2?.157f+.239f*grow:.313f+.163f*grow+.117f*a.feed;
        m.wedge(base-d*.091f,base+tangent*.114f,base+d*len,base-tangent*.114f,
                .068f,i%2?clay:gold,i%2?brass:p.hot(pulse,.45f));
        if(i%4==0)m.rod(base,base-d*.242f,.079f,.027f,salt,5);
    }
    m.pod(mask-X*.58f-Y*.21f,mask+X*.32f,.46f,.41f,folds,8);
    m.barb(mask-X*.12f,mask+P{-.36f,.974f,0},.476f,.498f,scarletCloth,X);
    m.barb(mask+X*.195f,mask+P{-.27f,.887f,0},.184f,.286f,gold,X);
    m.rod(mask-Y*.414f+X*.194f,mask+Y*.246f+X*.125f,.115f,.332f,ash,7);
    const P brow=mask+X*.423f+Y*.103f;
    m.line(brow-Z*.227f,brow+Z*.227f,.059f,black);
    m.line(brow+X*.053f-Z*.181f,brow+X*.053f+Z*.181f,.037f,p.hot(pulse));
    m.barb(brow+X*.054f,brow+X*.086f-Y*.376f,.058f,.052f,salt,X);
    const P maw=a.bore;
    const float gape=.22f+.29f*a.feed+.05f*p.breath;
    m.rod(chest-Y*.12f,maw-a.normal*.104f,.43f,gape+.11f,black,9);
    hoop(m,maw-a.normal*.096f,unit(Y-X*(a.normal.y/a.normal.x)),Z,gape+.079f,.09f,.087f,0,tau,12,brass,syrup);
    lens(m,maw,a.normal,Y,gape*.77f,p.hot(pulse));
    for(float s:{-1.f,1.f}) {
        const P side=Z*s;
        prophetArm(m,p,a,s);
        // A pair of weighted stoles hang from the belt and trail the
        // exposed shins. The cloth parts as the intake opens.
        const auto belt=a.pelvis+P{.51f,.18f,.173f*s};
        const auto tassel=P{.634f+.115f*std::cos(p.clock*2+s),.43f+.071f*p.breath,
                            s*(.327f+.261f*a.feed)+a.sway};
        const auto crease=mix(belt,tassel,.55f)+X*(.192f+.137f*a.feed);
        m.wedge(belt-side*.158f,belt+side*.159f,crease+side*.173f,crease-side*.155f,.061f,velvet,cassock);
        m.wedge(crease-side*.155f,crease+side*.173f,tassel+side*.143f,tassel-side*.144f,.052f,cassock,scarletCloth);
        m.line(belt+side*.157f,crease+side*.17f,.027f,brass);
        m.line(crease+side*.17f,tassel+side*.139f,.027f,gold);
        m.barb(tassel,tassel-Y*.172f,.074f,.089f,gold);
        for(int i=0;i<2;++i) {
            const float grow=sat(p.opening-float(i));
            if(grow<.02f)continue;
            const auto arch=a.halo+side*(.83f+.212f*i)+u*(.846f-.256f*i);
            const auto hook=arch+side*(.661f*grow)+Y*((.36f-.291f*i)*grow);
            m.barb(arch,hook,.117f*grow,.094f*grow,gold);
            m.line(hook,hook-Y*(.332f*grow),.026f*grow,brass);
            m.pod(hook-Y*(.269f*grow),hook-Y*((.782f-.172f*i)*grow),.094f*grow,.081f*grow,
                  i?scarletCloth:p.hot(pulse,.33f),6,X);
        }
        m.hose(mask+side*.29f,mask+side*.44f+X*.433f-Y*.24f,
               chest+side*.711f+Y*.57f,chest+side*.521f,.071f,brass);
        m.pod(chest+side*.262f+X*.467f-Y*.552f,
              chest+side*(.543f+.18f*a.feed)+X*.47f+Y*.312f,.18f,.226f,scarletCloth);
        for(int i=-1;i<=1;++i) {
            const P root=maw+side*gape+Y*(i*.147f);
            m.barb(root,root-side*(.157f-.04f*a.feed)+a.normal*.111f,.077f,.063f,salt);
        }
        const P clasp=a.halo+side*r;
        const P weight=clasp-Y*(.79f+.14f*s)+X*(.12f+.07f*p.breath);
        m.line(clasp,weight,.031f,gold);
        m.rod(weight,weight-Y*.25f,.069f,.131f,brass);
        m.rod(weight-Y*.244f,weight-Y*.33f,.087f,.031f,pulse);
    }
}

// CONVOY QUEEN. Six driven wheels, two armoured escorts on outriggers and
// a traversing rail cannon. The gun runs through the host's timed lanes.
constexpr Ink cobalt{0x234675,.095f,Surface::Metal}, navy{0x152c42,.048f,Surface::Metal};
constexpr Ink taxicab{0xffb51e,.164f,Surface::Metal}, lemon{0xffdc5c,.16f,Surface::Metal};
constexpr Ink blue{0x11c8ff,2.13f}, whiteArc{0xa0faff,2.6f};

struct Queen {
    P deck,carriage,bore;
    float open,recoil,mine,sweep;
    Queen(const Pose& p,const Enemy& e) {
        const float sign=e.pattern==3?-1.f:1.f;
        const bool laying=p.pattern==2;
        mine=laying?sat(p.coil+p.hit):0.f;
        const float t=e.action==EnemyAction::Strike?e.duration*sat(e.phase):0.f;
        const float end=e.duration-.15f;
        const int intervals=std::clamp(int(end/.30f+.5f),0,5);
        // Covers a shorter sweep when the host drops blocked lanes. Recoil
        // happens once per .30 second beat, including on a mid-strike join.
        const float lanes=std::min(t/.30f,float(intervals));
        const float u=lanes-std::floor(lanes);
        float traverse=e.action==EnemyAction::Recover?1.f:0.f;
        if(e.action==EnemyAction::Strike)
            traverse=intervals>0?(std::floor(lanes)+ramp(.28f,.96f,u))/float(intervals):ramp(.14f,1,e.phase);
        const float live=e.action==EnemyAction::Strike?1.f:
                         e.action==EnemyAction::Recover?1-ramp(.03f,.86f,e.phase):p.coil+p.hit;
        sweep=laying?0.f:sign*sat(live)*(1-2*traverse);
        const float last=t-std::floor(lanes)*.30f;
        recoil=(e.action==EnemyAction::Strike?1-ramp(.003f,.146f,last):
                e.action==EnemyAction::Windup?p.hit:0.f);
        open=.44f*sat(p.opening)+.26f*sat(p.opening-1)+.30f*sat(live);
        deck={-.07f-.107f*recoil-.142f*p.flinch,
              1.04f+.019f*std::sin(p.clock*16)+.041f*p.move*std::sin(p.cycles*tau*2)
                    -.12f*p.flinch-.136f*p.entry.land,0};
        carriage=deck+P{-.29f,1.326f+.16f*open-.08f*mine,1.076f*sweep};
        bore=carriage+P{2.18f-.384f*recoil-.47f*mine,.102f+.36f*mine,0};
    }
};

void convoyWheel(Sculpt& m,const Enemy& e,float s,int axle) {
    constexpr float radius=25.6f/(tau*7.f);
    const P side=Z*s;
    const P center={axle*1.247f,radius,s*1.387f};
    const float spin=-e.stride/radius;
    m.rod(center-side*.392f,center+side*.292f,radius*.91f,radius*.91f,tyre,10);
    for(int i=0;i<10;++i) {
        const float angle=spin+tau*i/10;
        const P radial={std::cos(angle),std::sin(angle),0};
        const P tangent={-radial.y,radial.x,0};
        const P at=center+radial*(radius*.921f);
        const P shift=tangent*(i%2?.037f:-.037f);
        // Alternate the tread angle. Keeping the contact ring inside a
        // 25.6 / 7 m circumference avoids a wheel jump on odometer wrap.
        m.pod(at-Z*.417f-shift,at+Z*.372f+shift,.039f,.151f,i%2?chassis:gunmetal,4,radial);
    }
    const P cap=center+side*.337f;
    m.rod(center,cap,.393f,.369f,cobalt,10);
    hoop(m,cap,X,Y,.349f,.071f,.038f,0,tau,10,taxicab,black);
    m.rod(cap,cap+side*.131f,.249f,.146f,black,6);
    m.rod(cap+side*.116f,cap+side*.152f,.133f,.113f,blue,6);
    for(int i=0;i<3;++i) {
        const float angle=spin+tau*i/3;
        const P radial={std::cos(angle),std::sin(angle),0};
        const P base=cap+side*.067f;
        m.barb(base+radial*.134f,base+side*.08f+radial*.284f,.059f,.074f,ash,side);
    }
}

// Each outrigger has its own cab, headlamps and double barrel. Joined at
// the axles, the three cabs form a compact motorcade at street scale.
void escort(Sculpt& m,const Pose& p,const Queen& a,const Enemy& e,float s) {
    const P side=Z*s;
    const P bay=a.deck+side*(1.36f+.19f*a.open);
    const Ink warning=p.hot(blue,.63f);
    for(int i=-1;i<=1;++i) convoyWheel(m,e,s,i);
    casting(m,bay-X*1.85f,bay+X*1.761f,Y*.214f,Z*.487f,navy,.93f);
    casting(m,bay-X*1.75f+Y*.266f,bay+X*1.89f+Y*.162f,Y*.148f,Z*.472f,taxicab,.92f);
    casting(m,bay-X*1.54f+Y*.419f,bay+X*.324f+Y*.514f,Y*.223f,Z*.456f,cobalt,.93f);
    const P prow=bay+X*1.824f+Y*.113f;
    casting(m,prow-X*.19f,prow+X*.135f,Y*.163f,Z*.377f,black);
    m.line(prow+X*.152f-side*.271f,prow+X*.152f+side*.271f,.071f,whiteArc);
    m.line(prow+side*.394f,prow-X*.94f+side*.453f,.042f,blue);
    // A stepped row of black chevrons across the yellow bonnet separates
    // each escort from the centre gun when their colours overlap.
    for(int i=0;i<3;++i){
        const P stripe=bay+P{1.516f-.24f*i,.321f+.007f*i,0};
        m.line(stripe-side*.317f,stripe+side*.318f-X*.147f,.052f,black);
    }
    for(int i=0;i<3;++i){
        const P panel=bay+X*(1.26f-i*1.221f)+side*.459f;
        casting(m,panel-side*.053f,panel+side*.082f,Y*.146f,X*.445f,i==1?taxicab:navy,.9f);
        const P border=panel+side*.092f;
        m.line(border-X*.097f+Y*.117f,border+X*.097f-Y*.117f,.04f,i==1?black:ash);
    }
    const P turret=bay+P{-.48f,.76f,0};
    m.rod(turret-Y*.167f,turret+Y*.12f,.432f,.364f,black,8);
    casting(m,turret-X*.56f+Y*.187f,turret+X*.381f+Y*.193f,Y*.232f,Z*.389f,taxicab,.83f);
    const float fire=sat(s*a.sweep);
    for(float i:{-1.f,1.f}) {
        const P base=turret+P{.134f,.239f,i*.152f};
        const P muzzle=base+X*(1.436f-.32f*fire*a.recoil)+Y*(.063f+.114f*fire);
        m.rod(base,muzzle,.122f,.085f,black,7);
        m.rod(muzzle-X*.242f,muzzle,.153f,.146f,steel,7);
        m.rod(muzzle,muzzle+X*.018f,.106f,.086f,fire>.41f?warning:gunmetal,7);
        m.line(base+Y*.128f,muzzle-X*.321f+Y*.105f,.037f,fire>.36f?whiteArc:cobalt);
    }
    const P tail=bay-X*1.56f+Y*.467f;
    for(int i=0;i<2;++i) {
        const P exhaust=tail+side*(.243f-i*.302f);
        const P tip=exhaust-X*(.355f+.15f*i)+Y*(.62f+.272f*a.open-.17f*i);
        m.rod(exhaust,tip,.119f,.112f,black,7);
        m.rod(tip+X*.113f-Y*.137f,tip,.145f,.154f,steel,7);
        m.rod(tip,tip-X*.028f+Y*.012f,.103f,.099f,kiln,6);
        // Shield leaves unfold in pairs behind the gun ports as the
        // second and third salvos come online.
        const float grow=sat(p.opening-i);
        if(grow>.02f){
            const P hinge=bay+P{.213f-.816f*i,.424f,s*.334f};
            const P fin=hinge+P{-.257f,.487f,s*.611f}*grow;
            m.wedge(hinge+X*.277f,hinge-X*.298f,fin-X*.382f*grow,fin+X*.316f*grow,
                    .086f*grow,cobalt,taxicab);
            m.line(fin-X*.366f*grow,fin+X*.319f*grow,.041f*grow,i?lemon:blue);
            m.rod(hinge,fin,.066f*grow,.092f*grow,steel);
        }
    }
    // Signal pennants stream behind a forked command mast.
    const P mast=a.deck+P{-1.272f,1.312f,.802f*s};
    const P peak=mast+P{-.241f,1.243f+.317f*a.open,.232f*s};
    m.line(mast,peak,.042f,ash);
    m.rod(peak,peak+Y*.122f,.077f,.044f,whiteArc);
    const float snap=.19f*std::sin(4.f*p.clock+1.85f*s);
    const P end=peak+P{-.93f,-.14f+.12f*p.breath,snap+.19f*s};
    m.wedge(peak,peak-Y*.418f,end-Y*.234f,end,.064f,taxicab,black);
}

void convoy(Sculpt& m,const Pose& p,const Enemy& e) {
    const Queen a(p,e);
    const auto hub=a.deck;
    casting(m,hub-X*1.79f,hub+X*1.973f-Y*.048f,Y*.493f,Z*1.137f,navy,.83f);
    casting(m,hub-X*1.441f+Y*.675f,hub+X*.493f+Y*.49f,Y*.422f,Z*.99f,cobalt,.8f);
    // Wedge-shaped push plate. The alternating teeth and bright upper rail
    // give the bow an unambiguous forward edge in silhouette.
    const P bow=hub+X*2.04f-Y*.096f;
    for(float s:{-1.f,1.f}) {
        escort(m,p,a,e,s);
        const P side=Z*s;
        const P edge=bow-X*.395f+side*.969f;
        m.wedge(bow+Y*.288f,bow+X*.207f-Y*.468f,edge-Y*.499f,edge+Y*.306f,.189f,navy,taxicab);
        m.line(bow+Y*.285f,edge+Y*.296f,.068f,lemon);
        for(int i=0;i<3;++i) {
            const P toothBase=mix(bow,edge,.145f+i*.298f);
            m.barb(toothBase+X*.084f,toothBase+X*.247f-Y*.507f,.107f,.136f,ash,side);
        }
        const P glass=hub+P{.656f,.704f,.441f*s};
        casting(m,glass-X*.339f+Y*.068f,glass+X*.42f-Y*.23f,Y*.147f,Z*.407f,black,.89f);
        m.line(glass-X*.16f+Y*.175f,glass+X*.364f-Y*.039f,.053f,blue);
        m.line(glass+side*.391f+Y*.06f,glass+side*.391f+X*.399f-Y*.138f,.097f,taxicab);
    }
    // The centre magazine raises a round orange charger for the mine drop.
    const P hatch=hub+P{1.324f,.361f,0};
    const P charge=hatch+Y*(.14f+.566f*a.mine);
    m.rod(hatch-Y*.175f,charge,.459f,.376f,black,10);
    hoop(m,charge,X,Z,.412f,.088f,.066f,0,tau,10,a.mine>.08f?p.hot(kiln):steel,gold);
    m.rod(charge,charge+Y*.088f,.287f,.219f,a.mine>.08f?p.hot(honey):navy,8);
    const P track=hub+P{-.311f,1.128f,0};
    casting(m,track-Z*1.35f,track+Z*1.35f,X*.412f,Y*.137f,steel);
    for(int i=-3;i<=3;++i) {
        const P notch=track+Z*(i*.397f)+X*.332f;
        m.line(notch,notch+Y*.132f+X*.069f,.053f,std::abs(i*.397f-a.carriage.z)<.237f?whiteArc:blue);
    }
    const P base=a.carriage;
    const P forward=unit(a.bore-base);
    casting(m,base-X*1.047f,base+X*.407f,Y*.408f,Z*.491f,navy,.84f);
    casting(m,base-X*1.08f+Y*.332f,base+X*.297f+Y*.291f,Y*.172f,Z*.499f,taxicab,.77f);
    m.rod(base,a.bore-forward*.112f,.245f,.217f,gunmetal,10);
    for(float s:{-1.f,1.f}) {
        const P root=base+Z*(s*.247f)+Y*.073f;
        const P tip=a.bore+Z*(s*.231f)-forward*.264f+Y*.073f;
        casting(m,root,tip,Y*.128f,Z*.101f,cobalt,.77f);
        m.line(root+Y*.132f,tip+Y*.11f,.046f,p.hot(blue,.81f));
        m.hose(root-X*.744f,base-X*1.21f-Y*.364f+Z*(s*.49f),track-X*.971f+Z*s,track+Z*s,.078f,black);
    }
    const P crownRoot=base-X*.677f+Y*.433f;
    for(int i=-2;i<=2;++i) {
        const P bottom=crownRoot+Z*(i*.152f);
        const P top=bottom+P{-.197f,.43f+.18f*a.open+(i==0?.16f:0),i*.129f};
        m.barb(bottom,top,.089f,.142f,lemon,X);
        m.rod(top-Y*.079f,top,.055f,.052f,whiteArc);
    }
    m.rod(a.bore-forward*.437f,a.bore-forward*.058f,.291f,.311f,taxicab,8);
    lens(m,a.bore,forward,Y,.224f,p.hot(whiteArc));
}

// THE MIMIC. One distorted rescue suit, one right-hand grip. The borrowed
// kit crystallises from that grip during the windup, then melts away so a
// new attacker can change the next weapon without changing the rest pose.
constexpr Ink oilskin{0x392447,.061f,Surface::Skin}, violet{0x7653a6,.122f,Surface::Metal};
constexpr Ink obsidian{0x322846,.085f,Surface::Glass}, irisGlow{0xad45ff,1.84f};
constexpr Ink amethyst{0x9274bb,.144f,Surface::Metal}, glint{0xb9a7da,.18f,Surface::Metal};
constexpr Ink radio{0xaaff58,2.63f}, mist{0xdfafff,2.23f};
struct Mimic {
    P pelvis,chest,helmet,grip,helper,direction,edge,bore;
    float growth,sledge,rifle,cut,kick;
    Mimic(const Pose& p,const Enemy& e) {
        const bool firing=e.action==EnemyAction::Strike;
        growth=e.action==EnemyAction::Windup?ramp(.016f,.46f,e.phase):
               firing?1.f:e.action==EnemyAction::Recover?1-ramp(.21f,.9f,e.phase):0.f;
        sledge=p.pattern==2?growth:0.f;
        rifle=p.pattern==3?growth:0.f;
        cut=growth-rifle-sledge;
        // Re-articulate only on the host's additional .30 s beats. Tuck
        // the wrist between contacts, leaving the mark locked in the world.
        const float t=firing?e.duration*sat(e.phase):0.f;
        const float beat=t/.3f;
        const float handoff=std::max(0.f,std::round((e.duration-.15f)/.30f));
        const float fraction=beat-std::floor(beat);
        const float swing=beat<handoff?4.f*fraction*(1.f-fraction):0.f;
        kick=(firing?1-ramp(.01f,.4f,fraction):e.action==EnemyAction::Windup?p.hit:0.f)*rifle;
        const float strike=p.hit-.51f*swing;
        const float stagger=p.flinch+.82f*p.entry.land;
        pelvis={-.15f-.16f*p.coil+.104f*strike,1.411f+.033f*p.breath-.13f*stagger-.11f*p.coil,
                .116f*std::sin(p.cycles*tau)*p.move};
        chest=pelvis+P{.277f+.156f*strike-.24f*stagger-.231f*p.coil-.114f*kick,
                        .886f+.141f*p.coil-.19f*strike-.117f*stagger,.136f*cut*(p.coil-strike)};
        helmet=chest+P{.415f+.11f*strike,.673f+.038f*p.breath-.079f*rifle-.114f*stagger,-.127f*rifle};
        const P rest=chest+P{.73f,-.73f,.993f};
        const P idle=unit(P{.45f,.083f,.84f});
        P hand=rest,axis=idle;
        float reach=.773f;
        const float swingAngle=1.38f+.637f*p.coil-2.29f*strike;
        const P blade=unit(turn(swingAngle)+Y*(.14f+.27f*p.coil-.25f*strike));
        if(sledge>0) {
            const float tilt=.117f+1.23f*p.coil-.731f*strike;
            axis=unit(P{std::cos(tilt),std::sin(tilt),.365f*p.coil});
            hand=chest+P{.882f+.126f*strike,.079f+.227f*p.coil-.57f*strike,.33f+.801f*p.coil};
            hand.y=std::max(1.67f,hand.y);
            reach=1.544f;
        } else if(rifle>0) {
            hand=chest+P{.72f-.237f*kick,.115f,.47f};
            axis=unit(X+Y*(.098f*p.coil-.129f*strike));
            reach=2.327f;
        } else {
            hand=chest+P{.659f,-.558f+.38f*p.coil,.37f}+turn(swingAngle)*.817f;
            axis=blade;
            reach=2.399f;
        }
        grip=mix(rest,hand,growth);
        direction=unit(mix(idle,axis,growth));
        edge=unit(mix(unit(cross3(direction,Y)),P{-direction.y,direction.x,0},sledge+rifle));
        helper=chest+P{.277f-.49f*strike,-.447f+.38f*p.coil,-1.379f-.33f*cut};
        helper=mix(helper,grip+direction*(.443f+.229f*rifle)-Y*(.088f*rifle),sledge+rifle);
        bore=grip+direction*(.773f+(reach-.773f)*growth);
    }
};

void mimicArm(Sculpt& m,const Pose& p,const Mimic& a,float s) {
    const P side=Z*s;
    const float heavy=a.sledge;
    const P shoulder=a.chest+side*(.582f+.128f*heavy)+Y*.08f;
    const P hand=s>0?a.grip:a.helper;
    const P elbow=joint(shoulder,hand,side-X-Y*(.68f+.45f*a.rifle),.858f,.903f);
    const P wrist=mix(elbow,hand,.84f);
    m.rod(shoulder,elbow,.214f,.166f,oilskin,7);
    m.pod(shoulder,elbow,.236f,.249f,obsidian,7);
    m.pod(elbow-X*.087f,wrist,.221f,.264f,amethyst,6);
    m.rod(elbow,hand,.177f,.124f,black,6);
    m.rod(wrist,hand,.184f,.179f,steel,6);
    for(float i:{-1.f,1.f}) {
        const P channel=side*(.158f*i);
        m.line(elbow+channel+Y*.108f,wrist+channel+Y*.088f,.027f,irisGlow);
    }
    const P cap=shoulder+side*.14f;
    m.pod(cap-side*.406f+Y*.118f,cap+side*(.43f+.16f*heavy)-Y*.13f,.327f+.12f*heavy,.379f,obsidian,7);
    m.wedge(cap-X*.244f+Y*.25f,cap-side*.274f+Y*.396f,cap+X*.336f+Y*.082f,
            cap+side*.394f+Y*.044f,.118f,amethyst,glint);
    if(heavy>.023f) {
        casting(m,cap-side*.286f,cap+side*(.375f+.191f*heavy),
                X*(.423f*heavy),Y*(.416f*heavy),violet,.92f);
        m.line(cap+Y*(.43f*heavy)+side*.412f-X*.32f,cap+Y*(.43f*heavy)+side*.412f+X*.32f,.044f*heavy,mist);
    }
    m.barb(shoulder+Y*.154f,shoulder+P{-.78f,.494f+.16f*heavy,s*.496f},.163f,.254f,violet);
    m.pod(hand-X*.192f,hand+X*.218f,.192f,.191f,oilskin);
    const float opened=(s<0)?1-a.rifle-a.sledge:0.f;
    for(int i=-1;i<=1;++i) {
        const P base=hand+Y*(i*.113f);
        const P nail=base+X*(.18f+.129f*opened)+side*(.069f+.171f*opened)+Y*(.083f*i*opened);
        m.line(base+Y*.011f,nail,.061f,gunmetal);
        m.barb(nail,nail-side*.18f+X*(.139f*opened)-Y*.066f,.064f,.056f,i?ash:radio);
    }
    const P socket=shoulder+P{-.256f,.087f,.211f*s};
    for(int i=0;i<3;++i) {
        const float growth=i==0?1.f:sat(p.opening-(i-1.f));
        if(growth<.02f)continue;
        const float curl=std::sin(p.clock*2.13f+s*2.32f+i);
        const P spur=socket+P{-.914f-.228f*i,.68f-.51f*i+.168f*curl,s*(.621f+.314f*i+.11f*curl)}*growth;
        const P hinge=mix(socket,spur,.48f)+Y*(.17f*growth);
        m.barb(hinge,spur,.137f*growth,.234f*growth,amethyst);
        m.rod(socket,hinge,.133f*growth,.155f*growth,violet);
        m.line(hinge+side*(.081f*growth),spur,.037f*growth,irisGlow);
        const auto shard=spur+P{-.133f,.077f*curl,.13f*s}*growth;
        m.barb(shard,shard+P{-.248f,.077f,.144f*s}*growth,.074f*growth,.093f*growth,i?amethyst:irisGlow);
    }
}

void stolenTool(Sculpt& m,const Pose& p,const Mimic& a) {
    const P shaft=a.direction,cutAxis=a.edge;
    const P side=unit(cross3(shaft,cutAxis));
    const P grip=a.grip,tip=a.bore;
    const Ink seamGlow=p.hot(irisGlow,.79f);
    m.rod(grip-shaft*.313f,tip-shaft*.08f,.085f,.095f,gunmetal,7);
    m.rod(grip-shaft*.368f,grip-shaft*.303f,.126f,.133f,radio);
    m.rod(grip+shaft*.205f,grip+shaft*.375f,.224f,.168f,violet,6);
    // All three tools grow from the same sleeve of faceted dark glass.
    if(a.sledge>.003f) {
        const float k=a.sledge;
        const P center=tip-shaft*(.336f*k);
        casting(m,center-cutAxis*(.498f*k),center+cutAxis*(.477f*k),
                side*(.359f*k),shaft*(.363f*k),amethyst,.91f);
        for(float s:{-1.f,1.f}) {
            const P block=center+cutAxis*(s*.404f*k);
            casting(m,block,block+cutAxis*(s*.198f*k),side*(.431f*k),shaft*(.341f*k),black);
            m.rod(block+cutAxis*(s*.189f*k),block+cutAxis*(s*.224f*k),.303f*k,.287f*k,seamGlow,8);
            m.line(block+side*(s*.337f*k),center-cutAxis*(s*.29f*k)+side*(s*.342f*k),.055f*k,radio);
            m.rod(block,block+cutAxis*(.046f*s*k),.439f*k,.441f*k,glint,8);
        }
        m.rod(center-shaft*(.48f*k),center-shaft*(.33f*k),.282f*k,.274f*k,steel,8);
    } else if(a.rifle>.003f) {
        const float k=a.rifle;
        casting(m,grip-shaft*(.657f*k),grip+shaft*(.977f*k),
                cutAxis*(.238f*k),side*(.182f*k),obsidian,.78f);
        const P scope=grip+cutAxis*(.267f*k);
        m.rod(scope,scope+shaft*(.618f*k),.09f*k,.116f*k,violet,7);
        m.rod(scope+shaft*(.61f*k),scope+shaft*(.642f*k),.093f*k,.11f*k,radio,7);
        for(float s:{-1.f,1.f}) {
            const P rail=side*(.201f*s*k);
            const P base=grip+shaft*(.7f*k)+rail;
            const P end=tip+rail-shaft*.091f;
            casting(m,base,end,cutAxis*(.127f*k),side*(.077f*k),violet,.83f);
            m.line(base+cutAxis*(.136f*k),end+cutAxis*(.102f*k),.046f*k,seamGlow);
            m.line(base-side*(s*.078f*k),end-side*(s*.058f*k),.028f*k,radio);
        }
    } else {
        const float k=.32f+.68f*a.cut;
        const P guard=grip+shaft*.334f;
        m.rod(guard-cutAxis*(.437f*k),guard+cutAxis*(.364f*k),.059f*k,.088f*k,steel);
        const P heel=guard+cutAxis*(.246f*k);
        const P point=tip-shaft*.084f;
        const P belly=mix(heel,point,.63f)+cutAxis*(.203f*k);
        m.wedge(heel,belly,point,guard-cutAxis*(.19f*k),.123f*k,amethyst,seamGlow);
        m.line(heel,belly,.044f*k,radio);
        m.line(belly,point,.037f*k,radio);
        for(int i=0;i<4;++i) {
            const P base=mix(guard,point,.089f+.189f*i);
            m.barb(base,base+shaft*(.182f*k)-cutAxis*((.399f-.061f*i)*k),
                   .096f*k,.071f*k,i%2?obsidian:violet);
        }
    }
    lens(m,tip,shaft,cutAxis,.088f+.071f*a.sledge,p.hot(radio));
}

void mimic(Sculpt& m,const Pose& p,const Enemy& e) {
    const Mimic a(p,e);
    const P hip=a.pelvis,body=a.chest,head=a.helmet;
    m.rod(hip,body,.352f,.51f,oilskin,8);
    m.rod(hip-Y*.125f,hip+Y*.218f,.477f,.442f,gunmetal,9);
    m.rod(hip+Y*.091f,hip+Y*.143f,.493f,.476f,violet,9);
    m.pod(hip+Y*.14f,body+Y*.451f,.666f,.449f,obsidian,8,Z);
    m.rod(body,head,.243f,.176f,black,7);
    for(float s:{-1.f,1.f}) {
        const P side=Z*s;
        suitLeg(m,p,hip,s,obsidian,amethyst);
        mimicArm(m,p,a,s);
        const P collar=body+side*.432f+Y*.26f;
        const P ribs=body+X*.42f+side*.052f-Y*.317f;
        m.pod(collar,ribs,.194f,.267f,amethyst,6);
        m.line(collar+X*.159f,ribs+X*.096f,.039f,irisGlow);
        m.hose(head-side*.074f-X*.204f,body-X*.487f+side*.424f+Y*.793f,
               hip-X*.94f+side*.39f,hip+side*.396f,.07f,oilskin);
        for(int i=0;i<3;++i) {
            const P rivet=body+side*.346f-X*.26f-Y*(i*.238f);
            m.barb(rivet,rivet-X*.45f+side*(.311f-.049f*i)+Y*.134f,.158f,.139f,obsidian);
        }
        // The split rescue cloth frays into a moving tail and two suspended
        // scales. It lengthens behind the rail stance, clear of the muzzle.
        const P start=hip+side*.293f;
        const float wave=std::sin(p.clock*3+s);
        const P bend=start+P{-.732f,-.213f,s*(.386f+.18f*wave)};
        const P end=bend+P{-1.067f-.512f*a.rifle,-.326f+.249f*wave,s*.348f};
        m.wedge(start+Y*.14f,bend+Y*.19f,end,bend-Y*.39f,.124f,obsidian,violet);
        m.line(bend+Y*.186f,end,.041f,irisGlow);
        for(int j=0;j<2;++j) {
            const P q=mix(bend,end,.51f+.319f*j)-Y*(.356f-.138f*j);
            m.barb(q,q-X*.321f+Y*.087f,.113f,.077f,j?violet:irisGlow);
        }
    }
    const P nape=head+P{-.239f,.268f,0};
    m.pod(head-X*.49f-Y*.115f,head+X*.38f,.496f,.418f,obsidian,9);
    m.barb(nape,nape-X*(.573f+.496f*a.rifle)+Y*(.245f+.282f*a.rifle),.227f,.379f,violet);
    m.pod(head+X*.27f-Y*.352f,head+X*.358f+Y*.23f,.257f,.318f,black,7,Z);
    for(float s:{-1.f,1.f}) {
        const P side=Z*s;
        const P ridge=head+P{.442f,.135f,.041f*s};
        const P temple=head+side*.337f+Y*.177f;
        m.wedge(ridge,temple,nape,head+Y*.428f,.109f,s>0?ash:amethyst,violet);
        m.barb(temple,temple-X*.513f+Y*.398f+side*.18f,.129f,.147f,s>0?ash:violet);
        const P cheek=head+P{.422f,-.098f,s*.189f};
        m.barb(cheek,head+X*.326f-Y*.477f+side*.092f,.132f,.097f,violet);
        m.line(ridge-Y*.093f+X*.072f,temple+X*.284f-Y*.085f,.064f,p.hot(radio,.66f));
    }
    m.line(head+X*.545f+Y*.01f,head+X*.481f-Y*.23f,.026f,mist);
    lens(m,body+X*.56f,X,Y,.131f,p.hot(irisGlow));
    stolenTool(m,p,a);
}

void draw(Sculpt& m,const Pose& p,const Enemy& e,Tyrant tyrant) {
    if(tyrant==Tyrant::Mimic) return mimic(m,p,e);
    if(tyrant==Tyrant::Queen) return convoy(m,p,e);
    if(tyrant==Tyrant::Prophet) return redProphet(m,p,e);
    if(tyrant==Tyrant::Engine) return cathedral(m,p,e);
    boss(m,p,Theme::Salt);
}
P muzzle(const Pose& p,const Enemy& e,Tyrant tyrant) {
    if(tyrant==Tyrant::Mimic) return Mimic(p,e).bore;
    if(tyrant==Tyrant::Queen) return Queen(p,e).bore;
    if(tyrant==Tyrant::Prophet) return Prophet(p,e).bore;
    if(tyrant==Tyrant::Engine) return Engine(p,e).bore;
    return Matriarch(p).nozzle;
}
} // namespace tyrantArt
