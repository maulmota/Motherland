// Riot gear and pulse ordnance share the outlaw skeleton. All weapon and
// hand positions can be sampled independently from a single network pose.
struct RiotShield {
    P center,normal,up,right,grip,contact,hand,baton;
    explicit RiotShield(const Bandit& b) {
        const auto a=b.a;
        // Keep the plate between the attacker and the shield arm. The whole
        // left shoulder follows the bash into the centre of the telegraph.
        const float tilt=.093f-.29f*a.wind+.197f*a.fire+.188f*a.follow+.183f*a.open;
        // The guard opens to expose the chest in recovery and stagger.
        right=turn(1.570796327f-.26f+.26f*a.brace-1.01f*a.open);
        const auto facing=P{right.z,0,-right.x};
        normal=facing*std::cos(tilt)+Y*std::sin(tilt);
        up=cross3(right,normal);
        center=b.sternum+P{.616f-.126f*a.wind+.386f*a.fire-.115f*a.follow,
                           -.385f-.062f*a.wind+.062f*a.fire-.156f*a.open,
                           -.179f+.219f*a.fire-.442f*a.open};
        grip=at(-.188f,.109f,-.132f);
        contact=at(.151f,0,0);
        hand=b.shoulder(1)+P{.207f-.189f*a.wind+.131f*a.fire-.137f*b.stride,
                              -.392f+.25f*a.wind-.169f*a.fire,.203f+.159f*a.brace};
        baton=unit(P{.642f-.934f*a.wind+.554f*a.fire+.158f*a.follow,
                      .18f+.79f*a.wind-.18f*a.fire,.359f-.276f*a.wind});
    }
    P at(float n,float y,float z) const { return center+normal*n+up*y+right*z; }
};

void warden(Sculpt& m,const Pose& p,const Enemy& e) {
    const Bandit b(p,e);
    const RiotShield shield(b);
    const auto q=[&](float n,float y,float z){ return shield.at(n,y,z); };
    const auto c=b.sternum,h=b.skull,f=b.front,r=b.right;
    auto glow=p.hot(crewLight,.66f);
    glow.heat-=1.28f*b.a.open;
    const auto panel=p.parts.cuts==0?steel:riot;
    outlawBody(m,p,b);
    outlawArm(m,b,shield.grip,-1,riot);
    outlawArm(m,b,shield.hand,1,riot);
    // Raised notch helmet, a strip of exposed cheek and two dropped pauldrons.
    casing(m,h-X*.186f+Y*.13f,h+X*.154f+Y*.159f,.138f,.205f,panel,.93f);
    m.line(h+P{.183f,.114f,-.202f},h+P{.183f,.114f,.202f},.043f,enamel);
    m.line(h+P{-.176f,.249f,0},h+P{.129f,.283f,0},.047f,p.parts.cuts==2?rescue:b.trim);
    const auto skirt=b.pelvis;
    for(float s:{-1.f,1.f}) {
        const auto hem=skirt+P{-.249f-.17f*p.move,-.386f+.116f*b.stride*s,.313f*s};
        flap(m,skirt-f*.211f,skirt-f*.137f+Z*(.223f*s),hem,hem-Z*(.296f*s),b.coat);
        flap(m,hem+Y*.107f,hem-Z*(.282f*s)+Y*.107f,hem-Z*(.29f*s),hem,b.trim);
    }
    const auto pack=c-f*.253f;
    casing(m,pack-Y*.393f,pack+Y*.16f,.143f,.27f,diesel,.91f,f);
    for(float s:{-1.f,1.f}) {
        const auto shoulder=b.shoulder(s)+Y*.048f;
        m.pod(shoulder-f*.261f,shoulder+f*.234f,.223f,.217f,b.coat,6);
        m.line(shoulder-f*.182f+Y*.188f,shoulder+f*.114f+Y*.186f,.053f,enamel);
        m.line(shoulder+r*(s*.183f)-f*.139f,shoulder+r*(s*.175f)+f*.121f,.049f,rescue);
        m.line(pack-f*.13f+r*(.129f*s)+Y*.04f,pack-f*.155f-Y*.159f,.033f,crewLight);
    }
    // Reclaimed unit patches, clipped to one or both sleeve guards.
    for(int i=0;i<=p.parts.cuts;++i) {
        const auto mark=b.shoulder(p.parts.handed)+f*(.084f-.08f*i)+r*(.211f*p.parts.handed);
        m.line(mark-Y*.034f,mark+Y*.093f,.022f,b.trim);
    }
    // Two celled sections leave a genuine sight gap. Raised crash rails
    // bracket the gap and make the blocking side readable in profile.
    casing(m,q(-.089f,-.173f,0),q(.06f,-.173f,0),.479f,.546f,riot,.929f,shield.up);
    casing(m,q(-.079f,.532f,0),q(.068f,.532f,0),.12f,.536f,panel,.9f,shield.up);
    m.line(q(.083f,.56f,-.334f),q(.083f,.56f,.334f),.038f,alarm);
    m.line(q(-.186f,-.142f,-.132f),q(-.186f,.24f,-.132f),.039f,chassis);
    m.line(q(-.19f,.225f,-.132f),q(0,.225f,-.132f),.047f,rimSteel);
    for(float s:{-1.f,1.f}) {
        casing(m,q(-.068f,.345f,.41f*s),q(.087f,.345f,.41f*s),.217f,.106f,enamel,.87f,shield.up);
        m.line(q(.067f,-.475f,.433f*s),q(.067f,.34f,.476f*s),.072f,enamel);
        m.line(q(.121f,-.38f,.445f*s),q(.121f,.211f,.473f*s),.032f,arcLamp);
        m.line(q(.085f,.179f,.333f*s),q(.085f,-.044f,0),.064f,chrome);
        m.line(q(.124f,.173f,.321f*s),shield.contact,.058f,glow);
        m.line(q(.064f,-.14f,.299f*s),q(.064f,-.299f,0),.062f,enamel);
        m.line(q(-.087f,.192f,.352f*s),q(-.087f,-.519f,.293f*s),.048f,steel);
    }
    m.rod(q(.118f,0,0),shield.contact,.093f,0,glow,6);
    // Twin insulated prongs and a gap-spanning arc on the right-hand baton.
    const auto d=shield.baton,hand=shield.hand;
    const auto across=unit(cross3(d,Z));
    m.rod(hand-d*.243f,hand+d*.407f,.044f,.067f,tyre,6);
    m.rod(hand+d*.126f,hand+d*.221f,.143f,.104f,brass,6);
    m.rod(hand+d*.268f,hand+d*.723f,.099f,.109f,steel,6);
    for(float s:{-1.f,1.f}) {
        m.line(hand+d*.33f+across*(.082f*s),hand+d*.697f+across*(.093f*s),.033f,p.hot(arcLamp,.25f));
        const auto tip=hand+d*.876f+across*(.083f*s);
        m.rod(hand+d*.641f+across*(.089f*s),tip,.051f,.037f,enamel);
        m.line(tip,hand+d*(.865f+.031f*std::sin(31*p.clock)),.024f,glow);
    }
}

// The grenade shell sits high on the foregrip. The spotter lifts the tube
// through the tell, then absorbs the kick with both hands on the receiver.
struct PulseLauncher {
    P grip,f,u,r,nozzle;
    explicit PulseLauncher(const Bandit& b) {
        const auto a=b.a;
        const float tilt=-.349f+.825f*a.wind-.35f*a.fire+.263f*a.recoil-.061f*b.stride;
        const auto axis=turn(-.21f*(1-a.brace));
        f=axis*std::cos(tilt)+Y*std::sin(tilt);
        r={-axis.z,0,axis.x};
        u=cross3(r,f);
        grip=b.sternum+P{.276f+.061f*a.brace+.091f*a.fire-.125f*a.recoil,
                         -.323f+.239f*a.brace-.064f*a.recoil+.042f*b.stride,.14f-.108f*a.brace};
        nozzle=at(.875f,.155f);
    }
    P at(float x,float y,float z=0) const { return grip+f*x+u*y+r*z; }
};

void hexer(Sculpt& m,const Pose& p,const Enemy& e) {
    const Bandit b(p,e);
    const PulseLauncher tube(b);
    const auto q=[&](float x,float y,float z=0){ return tube.at(x,y,z); };
    const auto c=b.sternum,h=b.skull,f=b.front,r=b.right;
    const auto glow=p.hot(crewLight,.78f);
    outlawBody(m,p,b);
    outlawArm(m,b,tube.grip,1,steel);
    outlawArm(m,b,q(.182f,.005f,-.128f),-1,enamel);
    // Silver knot, tied braids and folded hood. The ends stream behind a
    // strafing body without bringing a second emitter near the muzzle.
    const auto knot=h+P{-.16f,.226f,0};
    m.pod(h+P{-.224f,.018f,0},h+P{.166f,.126f,0},.163f,.194f,b.trim,8);
    m.rod(knot+P{.021f,-.076f,0},knot+P{-.043f,.039f,0},.117f,.108f,bronze,6);
    m.pod(knot+P{.03f,-.026f,0},knot+P{-.19f,.114f,0},.118f,.123f,ash,7);
    for(int i=0;i<=p.parts.cuts+2;++i) {
        const auto flareOut=-1.f+2.f*i/(2.f+p.parts.cuts);
        const auto tail=knot+P{-.42f-.104f*p.move,-.09f-.092f*flareOut*flareOut+
                               .054f*std::sin(p.clock*4.9f+i),.224f*flareOut-.119f*b.stride};
        m.barb(knot+P{-.089f,.089f,.051f*flareOut},tail,.083f,.071f,i%2?b.trim:ash);
    }
    m.pod(c-X*.197f+Y*.181f,c-X*.234f-Y*.177f,.155f,.347f,b.coat,7,X);
    for(float s:{-1.f,1.f}) {
        const auto end=h+P{-.414f-.171f*p.move,-.201f+.121f*b.a.fire+.064f*std::sin(6*p.clock+s),
                            .205f*s-.119f*b.stride};
        const auto loop=knot+P{-.156f,.027f,s*.163f};
        m.hose(knot,loop,loop-Y*.17f,end,.043f,b.trim,4);
        m.line(end,end+P{-.044f,-.113f,.027f*s},.046f,p.parts.cuts==0?brass:violetCell);
        auto cell=c-f*.277f+r*(.266f*s)-Y*.085f;
        m.rod(cell-Y*.227f,cell+Y*.244f,.118f,.125f,steel,6);
        m.rod(cell+Y*.182f,cell+Y*.269f,.118f,.105f,enamel,6);
        m.line(cell-f*.107f-Y*.149f,cell-f*.116f+Y*.104f,.037f,violetCell);
        m.line(cell+Y*.265f,cell+Y*.289f,.068f,crewLight);
        m.line(b.shoulder(s)+Y*.07f-f*.105f,b.shoulder(s)+Y*.089f+f*.113f,.058f,b.trim);
    }
    // Pivoting drum, exposed charge rings and one emissive bore. The
    // white-hot core marks the exact point used to cast the EMP shot.
    m.rod(q(-.046f,-.142f),q(.026f,.158f),.059f,.068f,tyre,6);
    casing(m,q(-.265f,.155f),q(.173f,.155f),.129f,.124f,diesel,1.1f,tube.u);
    m.rod(q(.074f,.155f),q(.793f,.155f),.144f,.156f,oil,8);
    const auto hub=q(.186f,.161f);
    m.rod(hub-tube.r*.17f,hub+tube.r*.188f,.202f,.192f,b.coat,8);
    for(float s:{-1.f,1.f}) {
        const auto out=tube.r*s;
        m.rod(hub+out*.162f,hub+out*.212f,.17f,.158f,enamel,7);
        m.rod(hub+out*.211f,hub+out*.235f,.122f,.117f,oil,6);
        m.rod(hub+out*.234f,hub+out*.247f,.083f,.058f,glow,6);
        m.line(q(.368f,.189f,s*.136f),q(.796f,.189f,s*.136f),.037f,chrome);
    }
    for(int i=0;i<3;++i) {
        float x=.398f+.109f*i-.034f*b.a.wind+.084f*b.a.recoil;
        m.rod(q(x,.155f),q(x+.043f,.155f),.165f,.171f,i==1?glow:violetCell,8);
    }
    m.rod(q(.723f,.155f),q(.821f,.155f),.208f,.203f,enamel,8);
    m.rod(q(.821f,.155f),q(.851f,.155f),.169f,.174f,tyre,8);
    m.rod(q(.85f,.155f),q(.864f,.155f),.123f,.118f,glow,8);
    m.rod(q(.864f,.155f),tube.nozzle,.077f,0,p.hot(pearl,1.27f),8);
}
