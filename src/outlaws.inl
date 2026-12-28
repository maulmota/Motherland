// Human scavengers, a refinery drone and a crane operator fused to his rig.
// Included into monsters.cpp so wear, arrival, hit and fracture all use the
// same transforms as the feral pack. The samplers have no per-frame history.
constexpr Ink canvas{0x453c3b,.038f,Surface::Cloth}, seal{0x1c1e25,.025f,Surface::Cloth};
constexpr Ink sandcloth{0xd2bc8c,.087f,Surface::Cloth}, aramid{0xd44a23,.075f,Surface::Cloth};
constexpr Ink diesel{0x2c4047,.047f,Surface::Metal}, brass{0xc68c41,.116f,Surface::Metal};
constexpr Ink enamel{0xd0c4a8,.117f,Surface::Metal}, sulphur{0xe9a42a,.086f,Surface::Metal};
constexpr Ink rescue{0xab3024,.092f,Surface::Metal}, optic{0xff2619,3.35f}, filament{0xff9943,2.12f};
constexpr Ink smokeBlue{0x435861,.062f,Surface::Cloth}, copper{0x9c5840,.058f,Surface::Metal};

// A folded sheet-metal channel along a -> b. Most gun, boot and housing
// profiles share the same clipped corners. The guide sets their local top.
void casing(Sculpt& m,P a,P b,float h,float w,Ink metal,float taper=1.f,P guide=Y) {
    if(m.dying)m.fall.nextPart();
    P u,v;
    Sculpt::frame(b-a,guide,u,v);
    Section front{},back{};
    front.count=back.count=8;
    constexpr std::array<float,8> along{1,.53f,-.53f,-1,-1,-.53f,.53f,1};
    constexpr std::array<float,8> wide{.59f,1,1,.59f,-.59f,-1,-1,-.59f};
    for(int i=0;i<8;++i) {
        const auto offset=u*(along[i]*h)+v*(wide[i]*w);
        front.p[i]=m.world(a+offset);
        back.p[i]=m.world(b+offset*taper);
    }
    m.cap(front,metal,true);
    m.link(front,back,metal);
    m.cap(back,metal);
    if(h+w>.228f)m.abrade(front,back,metal);
}

// Hand-stitched fabric with a crease down its length. Each face is double
// sided, and loose hems can break away separately during a collapse.
void flap(Sculpt& m,P a,P b,P c,P d,Ink ink) {
    if(m.dying)m.fall.nextPart();
    m.face(m.world(a),m.world(b),m.world(c),ink);
    m.face(m.world(c),m.world(d),m.world(a),ink);
}

struct Act {
    float wind,fire,follow,brace,recoil,open;
    Act(const Enemy& e,float at) {
        const float t=sat(e.phase);
        const bool coiling=e.action==EnemyAction::Windup;
        const bool hit=e.action==EnemyAction::Strike;
        const bool rest=e.action==EnemyAction::Recover;
        wind=coiling?ramp(0,at,t):hit?1.f:rest?1-ramp(.12f,.94f,t):0.f;
        fire=coiling?ramp(at,1,t):hit?1.f:rest?1-ramp(0,.88f,t):0.f;
        follow=hit?ramp(.03f,.91f,t):rest?1-ramp(0,.88f,t):0.f;
        brace=coiling?ramp(0,.46f,t):hit?1.f:rest?1-ramp(.17f,1,t):0.f;
        recoil=hit?ramp(0,.26f,t)*(1-ramp(.26f,.89f,t)):0.f;
        const bool vulnerable=rest||e.action==EnemyAction::Stagger;
        open=vulnerable?ramp(0,.21f,t)*(1-ramp(.72f,1,t)):0.f;
    }
};

// Shared human skeleton. The gunner and grenadier shoot two-handed, the
// cutter turns into a slash and the shield carrier leans into a planted boot.
constexpr Ink cobalt{0x295987,.119f,Surface::Cloth}, riot{0x385877,.087f,Surface::Metal};
constexpr Ink plum{0x932d74,.123f,Surface::Cloth}, ash{0xe4d1ad,.139f,Surface::Cloth};
constexpr Ink arcLamp{0x75c6df,.79f}, violetCell{0xd771d9,.73f}, alarm{0xff4831,2.44f};
constexpr Ink crewLight{0xffd442,2.39f};
constexpr Ink saffron{0xed9928,.109f,Surface::Cloth}, hoodRed{0xe43724,.119f,Surface::Cloth};

struct Bandit {
    Act a;
    P pelvis,sternum,skull,front,right;
    Ink skin,coat,trim;
    float stride;
    bool gun,heavy,emp;
    Bandit(const Pose& p,const Enemy& e):a(e,e.kind==EnemyKind::Raider?.68f:
            e.kind==EnemyKind::Warden?.73f:.88f) {
        heavy=e.kind==EnemyKind::Warden;
        emp=e.kind==EnemyKind::Hexer;
        gun=e.kind==EnemyKind::Gunner||emp;
        constexpr Ink tones[]{{0xb56441,.15f,Surface::Skin},{0xf0af77,.147f,Surface::Skin},
                              {0x965039,.162f,Surface::Skin},{0xd58851,.127f,Surface::Skin}};
        skin=tones[(e.id*214013u>>8u)&3u];
        coat=heavy?cobalt:emp?plum:gun?saffron:hoodRed;
        trim=p.parts.handed>0?ash:sandcloth;
        stride=std::sin(p.cycles*tau)*p.move;
        const float bob=.041f*p.move*std::cos(2*tau*p.cycles)+.013f*p.breath-.146f*p.entry.land;
        const float dip=heavy?.176f*a.wind-.074f*a.fire:
                        gun?.106f*a.brace:.121f*a.wind+.061f*a.fire;
        const float twist=heavy?.29f-.45f*a.wind+.72f*a.fire+.087f*stride:
            gun?-.29f-.23f*a.wind+.039f*stride:
            .19f+.78f*a.wind-1.33f*a.fire-.42f*a.follow+.20f*stride;
        front=turn(twist);
        right={-front.z,0,front.x};
        const float stepIn=heavy?-.088f*a.wind+.387f*a.fire-.123f*a.follow:
                           gun?.057f*a.wind:-.12f*a.wind+.29f*a.fire-.063f*a.follow;
        pelvis={stepIn-.038f*p.flinch,.897f+bob-dip+(heavy?.114f:gun?.065f:0.f),.038f*stride};
        const float lean=heavy?.098f-.061f*a.wind+.188f*a.fire:
                         gun?.064f+.075f*a.wind:.134f-.062f*a.wind+.153f*a.fire;
        sternum=pelvis+P{lean+.075f*p.move-.153f*p.flinch-.098f*a.recoil,
                         .502f+(heavy?.093f:0.f)-.042f*p.move+.019f*p.breath-.075f*p.flinch,
                         -.041f*stride+(gun?-.032f:.071f*a.wind-.116f*a.fire)};
        skull=sternum+P{.061f+.035f*p.move-.075f*p.flinch,.314f-.04f*a.fire,-.034f*a.brace};
    }
    P shoulder(float side) const { return sternum+right*(side*(heavy?.311f:.257f))+Y*.043f; }
};

void outlawLegs(Sculpt& m,const Pose& p,const Bandit& b) {
    for(float s:{-1.f,1.f}) {
        const auto out=Z*s;
        const bool graft=b.gun&&!b.emp&&s>0;
        const auto hip=b.pelvis+out*(b.heavy?.163f:.122f);
        const float advance=b.gun?-.16f*s:-.111f*s;
        const auto sole=P{advance*(1-.75f*p.move)-s*(.118f*b.a.brace+.071f*b.a.fire),
                          .06f,(b.heavy?.22f:.182f)*s}
            +out*(.089f*b.a.brace+.041f*p.entry.reach)
            +p.foot(p.cycles+(s<0?.5f:0.f),.219f,.55f);
        const auto ankle=sole+P{-.011f,.103f,0};
        const auto knee=joint(hip,ankle,X+out*.34f,b.heavy?.496f:.438f,b.heavy?.477f:.427f);
        const float bulk=b.heavy?1.23f:1.f;
        m.pod(hip+Y*.10f,knee-Y*.083f,.139f*bulk,.125f*bulk,b.gun?smokeBlue:canvas,6,out);
        m.rod(mix(hip,knee,.49f),mix(hip,knee,.67f),.125f*bulk,.121f*bulk,s>0?b.coat:seal,6);
        if(graft) {
            m.line(knee-X*.038f,ankle-X*.045f,.051f,chrome);
            m.line(knee+X*.056f,ankle+X*.018f,.038f,bronze);
            m.rod(knee+out*.037f,knee+out*.126f,.109f,.095f,diesel,6);
            m.line(knee+out*.128f,knee+out*.14f,.041f,filament);
            m.rod(ankle,mix(ankle,knee,.53f),.091f,.074f,steel);
        } else {
            m.rod(knee,ankle,.105f*bulk,.078f*bulk,tyre,5);
            m.pod(knee+Y*.049f,ankle+X*.045f,.123f*bulk,.114f*bulk,b.heavy?riot:steel,5,X);
        }
        m.pod(knee+X*.078f+Y*.112f,knee+X*.092f-Y*.114f,.077f*bulk,.096f*bulk,
              s>0?(b.emp?b.coat:b.gun?sulphur:rescue):enamel,5,X);
        // The light welt and ankle wrapping separate both boots from wet asphalt.
        casing(m,sole-X*.119f,sole+X*.231f,.055f,.104f*bulk,tyre);
        m.pod(ankle-X*.125f,sole+X*.23f+Y*.049f,.105f,.118f*bulk,graft?steel:canvas);
        m.rod(ankle,ankle+Y*.075f,.11f*bulk,.096f*bulk,b.trim,5);
        m.line(sole+P{.193f,.045f,-.081f},sole+P{.193f,.045f,.081f},.048f,worn);
    }
}

void outlawArm(Sculpt& m,const Bandit& b,P wrist,float s,Ink guard) {
    const auto shoulder=b.shoulder(s);
    const auto elbow=joint(shoulder,wrist,P{-.81f,-1.f,.69f*s},
                           b.heavy?.4f:.345f,b.heavy?.38f:.329f);
    const bool steelArm=b.gun&&!b.emp&&s>0.f;
    if(steelArm) {
        m.rod(shoulder,elbow,.085f,.07f,oil);
        m.line(shoulder+Z*.074f,elbow+Z*.068f,.034f,brass);
        m.rod(elbow,elbow+Z*.114f,.104f,.081f,rimSteel,6);
        m.line(elbow+Z*.11f,elbow+Z*.123f,.034f,optic);
        m.rod(elbow,wrist,.078f,.061f,diesel);
        m.line(elbow+X*.058f,wrist+Y*.06f,.034f,chrome);
    } else {
        const auto axis=unit(elbow-shoulder);
        const float bulk=b.heavy?1.26f:1.f;
        m.pod(shoulder-axis*.114f,elbow+axis*.088f,.122f*bulk,.121f*bulk,
              b.heavy||b.emp?b.coat:b.skin,6);
        m.rod(mix(shoulder,elbow,.29f),mix(shoulder,elbow,.421f),.117f*bulk,.116f*bulk,
              b.gun||b.heavy?b.trim:seal,6);
        m.rod(elbow,wrist,.094f*bulk,.074f*bulk,b.heavy?seal:b.skin,5);
        m.pod(elbow,mix(elbow,wrist,.89f),.125f*bulk,.113f*bulk,guard,6);
        m.rod(mix(elbow,wrist,.74f),wrist,.096f,.071f,seal);
    }
    m.pod(wrist-Y*.139f,wrist+Y*.135f,.097f,.108f,tyre,6,X);
    m.rod(wrist+Z*(s*.063f),wrist+Z*(s*.108f),.065f,.054f,guard,5);
}

// Heads stay aligned with the target as the shoulders turn. The mouth wrap
// leaves the ear implants and shaved temples exposed beneath the visor.
void outlawFace(Sculpt& m,const Pose& p,const Bandit& b) {
    const auto h=b.skull;
    const auto lens=p.hot(crewLight,.43f);
    const auto opticSide=p.parts.handed;
    const bool raider=!b.heavy && !b.gun;
    m.rod(b.sternum,h,.123f,.105f,b.skin,6);
    m.pod(h+P{-.041f,.207f,0},h+P{.061f,-.184f,0},.166f,.163f,b.skin,8,X);
    m.pod(h+P{.071f,.102f,0},h+P{.109f,-.187f,0},.117f,.14f,b.skin,6,X);
    if(!raider)m.barb(h+P{.158f,.052f,0},h+P{.217f,-.047f,0},.046f,.043f,b.skin,Z);
    for(float s:{-1.f,1.f}) {
        const auto ear=h+P{-.013f,-.013f,.15f*s};
        m.rod(ear,ear+Z*(.037f*s),.054f,.042f,s==opticSide?bronze:b.skin,5);
        // A broken yellow brow and a matching nape lamp identify the crew
        // through a hero's blue or magenta effects, even when facing away.
        const float centre=raider?.207f:.191f;
        m.line(h+P{centre,.036f,.014f*s},h+P{.128f,.056f,.132f*s},.043f,seal);
        if(raider)
            m.line(h+P{.225f,.029f,.019f*s},h+P{.169f,.078f,.143f*s},.021f,lens);
        else m.line(h+P{.214f,.045f,.021f*s},h+P{.161f,.067f,.146f*s},.029f,lens);
        m.line(h+P{-.217f,.012f,.137f*s},h+P{-.235f,-.041f,0},.032f,lens);
        if(s==opticSide) {
            m.line(h+P{.162f,.021f,.119f*s},ear+Y*.043f,.029f,steel);
            m.rod(h+P{.144f,.023f,.091f*s},h+P{.197f,.027f,.107f*s},.066f,.048f,tyre,6);
            if(raider)
                m.line(h+P{.197f,.026f,.098f*s},h+P{.208f,.026f,.101f*s},.022f,filament);
            else m.line(h+P{.197f,.026f,.098f*s},h+P{.208f,.026f,.101f*s},.037f,lens);
        }
        if(raider) {
            // Riveted cheek piece below the optic. Keep the temples bare.
            m.wedge(ear-Y*.018f,h+P{.155f,-.023f,.157f*s},h+P{.181f,-.143f,.116f*s},
                    h+P{.014f,-.165f,.131f*s},.024f,chassis,s==opticSide?steel:rescue);
        } else m.line(h+P{.184f,-.079f,0},ear-Y*.038f,.055f,b.coat);
    }
    if(raider) {
        // Five bent intake vanes on a salvaged respirator. Each one is
        // wider at the top. The side canister lives opposite the optics.
        casing(m,h+P{.058f,-.093f,0},h+P{.265f,-.089f,0},.116f,.156f,oil,.76f);
        for(int i=-2;i<=2;++i) {
            const float z=.035f*i;
            m.barb(h+P{.27f,-.046f,z},h+P{.274f,-.172f+.014f*std::abs(i),z*.67f},
                   .015f,.014f,i==0?brass:worn,X);
        }
        const auto lug=h+P{.112f,-.094f,-.112f*opticSide};
        m.rod(lug,lug-Z*(.105f*opticSide),.074f,.071f,diesel,6);
        m.rod(lug-Z*(.097f*opticSide),lug-Z*(.128f*opticSide),.054f,.048f,copper,6);
        m.rod(h-Y*.238f,h-Y*.166f,.219f,.182f,seal,6);
        return;
    }
    m.pod(h+P{.109f,-.169f,0},h+P{.151f,-.022f,0},.134f,.092f,seal,6,Z);
    m.line(h+P{.205f,-.061f,-.078f},h+P{.205f,-.061f,.078f},.021f,b.trim);
    m.rod(h-Y*.24f,h-Y*.151f,.246f,.178f,b.coat,7);
}

// Wind-blown split duster. The short half clears the holster when strafing.
void coatTails(Sculpt& m,const Pose& p,const Bandit& b) {
    const auto c=b.sternum,f=b.front,r=b.right,hip=b.pelvis;
    for(float s:{-1.f,1.f}) {
        const auto out=r*s;
        auto hem=hip-f*(.339f+.175f*p.move+.039f*std::sin(p.clock*5.1f+s))
            +out*(.267f+.062f*s*b.stride)-Y*(s>0?.321f:.52f);
        flap(m,c-f*.155f,hip-f*.16f+out*.234f,hem,hem-out*.216f,b.coat);
        flap(m,hip-f*.16f+out*.234f,hip+f*.103f+out*.201f,hem+X*.206f,hem,smokeBlue);
        flap(m,hem+Y*.082f,hem-out*.203f+Y*.082f,hem-out*.216f,hem,b.trim);
    }
}

void outlawBody(Sculpt& m,const Pose& p,const Bandit& b) {
    const auto f=b.front,r=b.right,hip=b.pelvis,c=b.sternum;
    outlawLegs(m,p,b);
    const float bulk=b.heavy?1.19f:1.f;
    m.pod(hip-Y*.153f,c+Y*.19f,.203f*bulk,.269f*bulk,b.coat,7,f);
    m.rod(hip-Y*.054f,hip+Y*.061f,.207f*bulk,.216f*bulk,chassis,8);
    m.rod(hip+Y*.023f,hip+Y*.069f,.222f*bulk,.214f*bulk,b.gun?brass:bronze,8);
    m.pod(c-f*.209f,c+f*.264f,.205f*bulk,.298f*bulk,b.heavy?riot:b.coat,7);
    m.pod(c-f*.095f-Y*.087f,c+f*.276f-Y*.111f,.156f*bulk,.246f*bulk,b.gun?steel:oxide,6);
    // The webbing and cartridges sit on the outside of the breastplate.
    const auto band=c+f*.221f-r*.067f-Y*.08f;
    m.line(band+Y*.19f-r*.125f,band-Y*.225f+r*.21f,.047f,seal);
    for(int i=0;i<4;++i) {
        auto shell=band+Y*(.097f-.055f*i)+r*(-.05f+.042f*i)+f*.032f;
        m.line(shell-Y*.041f-r*.039f,shell+Y*.039f+r*.044f,.021f,i==1?p.parts.trim:brass);
    }
    outlawFace(m,p,b);
    if(b.gun) coatTails(m,p,b);
}

void gunnerRig(Sculpt& m,const Pose& p,const Bandit& b) {
    const auto f=b.front,r=b.right,c=b.sternum,h=b.skull;
    const auto heat=p.hot(crewLight,.55f);
    // Ballistic kettle brim, asymmetric orange range finder, mast.
    m.pod(h-X*.269f+Y*.108f,h+X*(p.parts.cuts==1?.295f:.246f)+Y*.151f,.042f,
          p.parts.cuts==0?.348f:.281f,enamel,8);
    m.pod(h-X*.213f+Y*.124f,h+X*.163f+Y*.17f,.144f,.193f,p.parts.cuts==2?diesel:sulphur,7);
    m.line(h+P{-.126f,.24f,-.019f},h+P{.055f,.265f,-.018f},.029f,b.trim);
    if(p.parts.cuts==2) {
        const auto brace=h+P{-.111f,.196f,-.082f};
        m.rod(brace,brace-X*.256f+Y*.049f,.053f,.039f,brass,5);
        m.line(brace-X*.237f+Y*.048f,brace-X*.264f+Y*.055f,.039f,danger);
    }
    auto scope=h+P{-.037f,.024f,.164f};
    m.rod(scope-X*.118f,scope+X*.157f,.059f,.077f,bronze,7);
    m.rod(scope+X*.148f,scope+X*.173f,.062f,.057f,heat,7);
    m.line(h-X*.128f+Z*.129f,h+P{-.19f,.359f,.163f},.014f,chrome);
    m.line(h+P{-.19f,.358f,.163f},h+P{-.199f,.403f,.17f},.026f,danger);
    // Cooling cans and matching charge gauges distinguish a rear view.
    for(int i=0;i<2;i++) {
        const auto can=c-f*.194f+r*(.175f*i-.114f);
        m.rod(can-Y*.328f,can+Y*.119f,.099f,.087f,i?copper:diesel,6);
        m.rod(can+Y*.065f,can+Y*.154f,.102f,.083f,sulphur,6);
        m.line(can-f*.09f-Y*.171f,can-f*.093f+Y*.011f,.018f,filament);
    }
    m.hose(c-f*.17f-Y*.21f,c-f*.48f-r*.276f,c+Y*.163f-r*.39f,h-Z*.122f,.027f,tyre);
    m.pod(b.shoulder(-1.f)-f*.215f+Y*.053f,b.shoulder(-1.f)+f*.249f+Y*.006f,
           .15f,.193f,b.coat,6);
}

void raiderRig(Sculpt& m,const Pose& p,const Bandit& b) {
    const auto f=b.front,r=b.right,c=b.sternum,h=b.skull;
    // The comb, long undercut and forked crest all leave
    // the forehead bare. The power pack takes the place of flying cloth.
    constexpr Ink soot{0x241e26,.064f,Surface::Cloth},rust{0xad3824,.091f,Surface::Cloth};
    m.pod(h-X*.225f+Y*.049f,h+X*.096f+Y*.135f,.11f,.129f,soot,7);
    if(p.parts.cuts==1) {
        // Angled locks pulled over one ear. The shorter outer locks reveal
        // the brass anchors immediately behind the shaved side.
        const float side=p.parts.handed;
        for(int i=-2;i<=2;++i) {
            const float k=.5f*i;
            const auto root=h+P{.067f,.189f-.058f*std::abs(k),.092f*k};
            const auto tip=h+P{-.345f+.058f*std::abs(k),.243f-.103f*k*k,.088f*k+.122f*side};
            m.barb(root,tip,.096f,.076f,i==0?aramid:soot);
            if(i*side<0)m.line(mix(root,tip,.26f),mix(root,tip,.4f),.069f,copper);
        }
        for(int i=0;i<3;++i) {
            const auto root=h+P{.051f-.07f*i,.101f,-.13f*side};
            m.barb(root,root+P{-.063f,.108f-.013f*i,-.067f*side},.037f,.032f,brass,X);
        }
    } else {
        const bool split=p.parts.cuts==2;
        for(int i=0;i<6;++i) {
            const float k=i*.2f;
            const float lift=(.27f+.129f*std::sin((.16f+.87f*k)*3.14159f)-.131f*k)*p.parts.crest;
            const auto root=h+P{.121f-.304f*k,.112f-.083f*k,0};
            const auto tip=h+P{.135f-.482f*k,lift,.032f*std::sin(i*2.15f)};
            if(split) {
                for(float s:{-1.f,1.f})
                    m.barb(root+Z*(.052f*s),tip+Z*(.138f*s)-Y*.059f,.077f,.066f,
                           i==2?brass:s==p.parts.handed?rust:soot,X);
            } else {
                m.barb(root,tip,.092f,.108f,i==1||i==4?soot:aramid,X);
                if(i==2||i==5)m.line(mix(root,tip,.56f),mix(root,tip,.78f),.033f,copper);
            }
        }
    }
    m.line(h+P{-.145f,.081f,-.109f},h+P{-.146f,.072f,.122f},.037f,steel);
    auto pauldron=b.shoulder(-1.f)+Y*.068f-r*.041f;
    m.pod(pauldron-f*.211f,pauldron+f*.235f,.154f,.176f,p.parts.cuts==1?rescue:rimSteel,6);
    m.line(pauldron-f*.131f+Y*.094f,pauldron+f*.075f+Y*.131f,.041f,brass);
    m.line(pauldron-f*.095f+Y*.102f-r*.079f,pauldron+f*.084f+Y*.111f-r*.079f,.022f,seal);
    for(int i=0;i<2;++i){
        const auto notch=pauldron+f*(.024f+.063f*i);
        flap(m,notch+Y*.094f-r*.122f,notch+Y*.121f+r*.077f,
             notch+Y*.114f+r*.084f+f*.032f,notch+Y*.087f-r*.128f+f*.028f,sulphur);
    }
    m.barb(pauldron-r*.084f+Y*.027f,pauldron-r*.261f+Y*.227f-f*.051f,
           .078f,.069f,chrome);
    m.barb(pauldron-r*.069f-f*.093f,pauldron-r*.192f+Y*.122f-f*.231f,
           .059f,.065f,brass);
    m.pod(b.shoulder(1.f)-f*.121f,b.shoulder(1.f)+f*.159f,.103f,.13f,seal,5);
    // Stripped ballistic insert riveted to the open left front of the coat.
    const auto band=c+f*.232f-Y*.031f;
    m.wedge(band+Y*.138f-r*.181f,band+Y*.136f-r*.044f,
            band-Y*.164f+r*.21f,band-Y*.118f-r*.181f,.043f,oil,steel);
    const auto pack=c-f*.204f-Y*.175f;
    casing(m,pack-Y*.161f,pack+Y*.122f,.098f,.16f,p.parts.trim,.89f,f);
    m.line(pack-f*.09f-Y*.036f,pack-f*.093f+Y*.082f,.031f,danger);
    for(float sign:{-1.f,1.f}){
        const auto lug=pack-f*.077f+r*(.098f*sign);
        m.line(lug-Y*.071f,lug+Y*.094f,.029f,rimSteel);
    }
    // Braided feed from the stolen cell to the implant. Loose patches
    // hang from the belt and swing with the hip, clear of both wrists.
    m.hose(pack-f*.087f,h-X*.416f+Z*.18f,h-X*.247f-Z*.242f,
           h+P{-.139f,.059f,-.095f},.026f,diesel,4);
    for(float side:{-1.f,1.f}) {
        const P hem=b.pelvis+r*(side*.196f);
        const auto tail=hem-f*(.105f+.07f*p.move)-Y*(side>0?.282f:.386f)+r*(side*.119f);
        flap(m,hem-f*.114f,hem+f*.091f,tail+f*.127f+Y*.098f,tail,side>0?canvas:rust);
        flap(m,hem+f*.091f,hem+f*.156f,tail+f*.232f,tail+f*.127f+Y*.098f,side>0?rust:seal);
    }
}

struct OilKnife {
    P hand,axis,edge,normal,point;
    OilKnife(const Pose& p,const Bandit& b) {
        // Throw the wrist through the centre line, keep turning the torso
        // and let the knife coast across to the off side during Strike.
        const auto a=b.a;
        const float arc=.52f+1.62f*a.wind-2.31f*a.fire-1.29f*a.follow+.071f*b.stride;
        const float elevation=-.345f+.928f*a.wind-.818f*a.fire+.201f*a.follow;
        const auto planar=turn(arc);
        const auto right=P{-planar.z,0,planar.x};
        axis=planar*std::cos(elevation)+Y*std::sin(elevation);
        const auto down=cross3(axis,right);
        edge=unit(down*.64f-right*.79f);
        normal=cross3(axis,edge);
        const float reach=.248f+.102f*a.wind+.015f*a.fire-.125f*a.follow+.096f*b.stride;
        hand=b.shoulder(1.f)+planar*reach+
             P{.027f+.134f*a.follow,-.406f+.639f*a.wind-.467f*a.fire-.033f*a.follow,
               .082f-.152f*a.fire-.156f*a.follow} - X*(p.flinch*.11f);
        point=hand+axis*1.018f-edge*.111f;
    }
    P at(float x,float y,float z=0) const { return hand+axis*x+edge*y+normal*z; }
};

void raider(Sculpt& m,const Pose& p,const Enemy& e) {
    const Bandit b(p,e);
    const OilKnife k(p,b);
    outlawBody(m,p,b);
    raiderRig(m,p,b);
    outlawArm(m,b,k.hand,1.f,steel);
    const auto guard=b.shoulder(-1.f)+P{.263f+.32f*b.a.wind-.614f*b.a.fire-.14f*b.stride,
                            -.341f+.237f*b.a.wind-.151f*b.a.fire,-.094f-.184f*b.a.fire};
    outlawArm(m,b,guard,-1.f,p.parts.trim);
    // The tank cutter's reverse side keeps the indexing teeth of a chain
    // saw. Its forward edge carries a pilot flame from the reservoir.
    const auto glow=p.hot(Ink{0xff4d12,1.29f},.79f);
    m.rod(k.at(-.244f,0),k.at(.235f,0),.045f,.052f,tyre);
    m.rod(k.at(-.265f,0),k.at(-.181f,0),.067f,.062f,brass);
    m.rod(k.at(.13f,-.133f),k.at(.147f,.116f),.053f,.034f,steel);
    m.wedge(k.at(.149f,-.076f),k.at(.192f,.084f),k.at(.797f,.093f),
            k.at(.749f,-.125f),.056f,steel,copper);
    m.wedge(k.at(.703f,-.113f),k.at(.75f,.098f),k.point,k.at(.867f,-.167f),
            .039f,chrome,worn);
    for(float s:{-1.f,1.f}) {
        m.line(k.at(.193f,.077f,.017f*s),k.at(.778f,.086f,.016f*s),.022f,glow);
        m.line(k.at(.757f,.086f,.016f*s),k.at(1.011f,-.108f),.018f,glow);
        m.rod(k.at(.288f,-.017f,.031f*s),k.at(.288f,-.017f,.069f*s),.051f,.047f,brass,6);
    }
    m.rod(k.point-k.axis*.041f,k.point,.029f,0,glow,4);
    m.rod(k.at(.203f,-.082f),k.at(.821f,-.129f),.034f,.029f,chassis);
    for(int i=0;i<6;++i) {
        const float t=.25f+.094f*i;
        m.barb(k.at(t,-.066f-t*.081f),k.at(t-.033f,-.145f-t*.074f),.036f,.043f,
               i%2?enamel:chrome,k.normal);
    }
    // Black grip strap flies out after the wrist plants.
    auto end=k.at(-.224f,0);
    m.hose(end,end+P{-.105f,-.066f,.126f},
           end+P{-.111f,-.171f,.039f+.056f*std::sin(p.clock*6.f)},
           k.hand-Y*.081f,.013f,aramid,4);
}

struct HandCannon {
    P grip,f,u,r,nozzle;
    explicit HandCannon(const Bandit& b) {
        const auto a=b.a;
        const float tilt=-.208f*(1-a.brace)+.116f*a.recoil-.056f*b.stride;
        const auto axis=turn(.069f*(1-a.brace));
        f=axis*std::cos(tilt)+Y*std::sin(tilt);
        r={-axis.z,0,axis.x};
        u=cross3(r,f);
        grip=b.sternum+P{.383f+.106f*a.brace-.073f*a.recoil,
                        -.25f+.241f*a.brace+.035f*b.stride,.106f-.083f*a.brace};
        nozzle=at(.832f,.143f);
    }
    P at(float x,float y,float z=0) const { return grip+f*x+u*y+r*z; }
};

void gunner(Sculpt& m,const Pose& p,const Enemy& e) {
    const Bandit b(p,e);
    const HandCannon gun(b);
    const auto q=[&](float x,float y,float z=0) {return gun.at(x,y,z);};
    const auto amber=p.hot(filament,.86f);
    const auto pilot=p.hot(optic,.97f);
    outlawBody(m,p,b);
    gunnerRig(m,p,b);
    outlawArm(m,b,gun.grip,1.f,diesel);
    outlawArm(m,b,q(.063f,.018f,-.098f),-1.f,steel);
    m.rod(q(-.047f,-.142f),q(.035f,.171f),.062f,.073f,tyre,6);
    casing(m,q(-.183f,.135f),q(.359f,.135f),.114f,.128f,diesel,1.f,gun.u);
    casing(m,q(-.123f,.186f),q(.445f,.186f),.072f,.134f,enamel,.85f,gun.u);
    m.rod(q(.274f,.143f),q(.728f,.143f),.11f,.097f,chassis,8);
    m.rod(q(.484f,.143f),q(.664f,.143f),.151f,.122f,brass,8);
    m.rod(q(.649f,.143f),q(.752f,.143f),.126f,.123f,rescue,8);
    m.rod(q(.736f,.143f),q(.813f,.143f),.143f,.153f,steel,8);
    m.rod(q(.801f,.143f),q(.817f,.143f),.121f,.127f,tyre,8);
    m.rod(q(.815f,.143f),q(.828f,.143f),.086f,.073f,pilot,8);
    m.rod(q(.827f,.143f),gun.nozzle,.065f,0,p.hot(pearl,1.32f),8);
    m.rod(q(.063f,.114f,.085f),q(.063f,.114f,.232f),.136f,.142f,copper,8);
    m.rod(q(.063f,.114f,.202f),q(.063f,.114f,.246f),.099f,.107f,chassis,8);
    m.rod(q(.063f,.114f,.233f),q(.063f,.114f,.253f),.057f,.058f,amber,6);
    m.line(q(.094f,.264f),q(.39f,.264f),.024f,amber);
    for(int i=0;i<3;++i) {
        const float x=.183f+i*.082f;
        m.line(q(x,.186f,.125f),q(x+.029f,.079f,.126f),.019f,steel);
    }
    for(float s:{-1.f,1.f}) {
        m.line(q(.024f,.233f,.112f*s),q(.331f,.233f,.104f*s),.024f,p.parts.trim);
        m.line(q(.581f,.212f,.109f*s),q(.706f,.212f,.093f*s),.018f,amber);
        m.line(q(.181f,.088f,.123f*s),q(.352f,.088f,.116f*s),.018f,amber);
    }
    // Feed hose follows both arm and receiver as the gun bucks.
    m.hose(b.sternum-b.front*.212f+b.right*.124f,
           b.sternum-b.front*.434f+b.right*.487f-Y*.326f,
           gun.grip+P{-.073f,-.352f,.374f},q(.06f,.031f,.186f),.035f,tyre,6);
}

// The sentry has a real air gap. The body points down slightly in motion,
// cancels that pitch to sight along the beam and banks into a strafe.
struct Sentry {
    Act a;
    P center,f,u,r,nozzle;
    Sentry(const Pose& p,const Enemy& e):a(e,.84f) {
        const float hover=.085f*std::sin(3.78f*p.clock)+.028f*std::sin(7.31f*p.clock);
        const float lean=-.047f-.136f*p.move*p.travel.x+.197f*p.flinch
                         +.047f*a.brace+.073f*a.recoil;
        const float bank=.059f*std::sin(p.clock*2.63f)-.26f*p.move*p.travel.z+.159f*p.flinch;
        f={std::cos(lean),std::sin(lean),0};
        const auto localUp=cross3(Z,f);
        r=Z*std::cos(bank)+localUp*std::sin(bank);
        u=cross3(r,f);
        center={-.088f*a.wind+.096f*a.fire-.137f*p.flinch-.084f*a.recoil,
                1.344f+hover*(1-.84f*a.brace)+.191f*a.wind-.16f*a.fire-.135f*p.entry.land,
                .047f*std::sin(p.clock*2.13f)};
        nozzle=at(.672f,-.064f);
    }
    P at(float x,float y,float z=0) const { return center+f*x+u*y+r*z; }
};

void drone(Sculpt& m,const Pose& p,const Enemy& e) {
    const Sentry d(p,e);
    const auto q=[&](float x,float y,float z=0) {return d.at(x,y,z);};
    const auto heat=p.hot(optic,1.13f), amber=p.hot(filament,.59f);
    const auto panel=p.parts.handed>0?sulphur:Ink{0xd07927,.089f,Surface::Metal};
    // Armoured teardrop, an exposed aft cell and a long counterweight.
    m.pod(q(-.669f,0),q(.473f,0),.242f,.266f,oil,8,d.u);
    casing(m,q(-.36f,.059f),q(.267f,.117f),.159f,.243f,panel,.81f,d.u);
    casing(m,q(-.346f,.128f),q(.029f,.223f),.074f,.106f,steel,.84f,d.u);
    m.line(q(-.29f,.218f),q(-.049f,.277f),.025f,heat);
    m.rod(q(-.367f,-.023f),q(-.511f,-.026f),.206f,.128f,chassis,7);
    m.rod(q(-.463f,-.025f),q(-.548f,-.033f),.144f,.116f,amber,7);
    m.line(q(-.367f,.082f),q(-.852f,.163f),.032f,chrome);
    m.line(q(-.79f,.162f),q(-.911f,.173f),.039f,heat);
    m.wedge(q(-.492f,.088f),q(-.717f,.332f),q(-.841f,.372f),q(-.749f,.137f),
            .017f,panel,enamel);
    // Coil and collimator. The iris vertex is also the exact FX origin.
    m.rod(q(.173f,-.064f),q(.43f,-.064f),.244f,.254f,diesel,9);
    m.rod(q(.365f,-.064f),q(.46f,-.064f),.263f,.237f,enamel,9);
    m.rod(q(.442f,-.064f),q(.562f,-.064f),.216f,.206f,tyre,9);
    m.rod(q(.546f,-.064f),q(.595f,-.064f),.198f,.159f,rescue,9);
    m.rod(q(.583f,-.064f),q(.637f,-.064f),.145f,.128f,heat,9);
    m.rod(q(.626f,-.064f),d.nozzle,.094f,0,p.hot(pearl,.89f),9);
    for(float s:{-1.f,1.f}) {
        const auto out=d.r*s;
        const auto spread=.656f+.103f*d.a.wind-.051f*d.a.fire-.126f*p.entry.reach;
        const auto hub=q(-.068f,.015f+.043f*std::sin(6.3f*p.clock+s),spread*s);
        const float fanAngle=s*(.18f+.34f*d.a.wind-.1f*d.a.fire+.05f*std::sin(p.clock*4.f));
        const auto wing=d.r*std::cos(fanAngle)+d.u*std::sin(fanAngle);
        const auto normal=cross3(wing,d.f);
        casing(m,q(-.151f,-.023f,.136f*s),hub,.061f,.076f,chrome,.79f,d.u);
        // A broken safety cage encloses the spinning, pitched rotor blades.
        rail(m,hub,d.f,wing,.361f,.075f,0,tau,14,diesel);
        rail(m,hub+normal*.047f,d.f,wing,.362f,.046f,s*.093f,s*2.04f,6,panel);
        rail(m,hub+normal*.047f,d.f,wing,.354f,.031f,s*2.22f,s*.651f,4,amber);
        rail(m,hub-normal*.043f,d.f,wing,.358f,.038f,.015f,2.19f*s,6,steel);
        m.rod(hub-normal*.122f,hub+normal*.055f,.103f,.126f,steel,7);
        m.rod(hub+normal*.048f,hub+normal*.099f,.126f,.066f,enamel,7);
        m.rod(hub-normal*.109f,hub-normal*.188f,.109f,.143f,tyre,7);
        m.rod(hub-normal*.169f,hub-normal*.209f,.106f,.081f,amber,7);
        for(int i=0;i<5;i++) {
            const float t=s*p.clock*21.77f+tau*i/5.f;
            const auto dir=d.f*std::cos(t)+wing*std::sin(t);
            const auto tangent=cross3(dir,normal);
            m.wedge(hub+dir*.061f,hub+dir*.258f-tangent*.056f+normal*.02f,
                    hub+dir*.319f+tangent*.056f,hub+dir*.094f+tangent*.061f,
                    .014f,steel,chrome);
        }
        const auto fin=hub+wing*(.326f*s);
        m.barb(fin+d.f*.165f,fin-d.f*.414f+normal*.164f,.076f,.086f,panel,normal);
        m.line(fin-d.f*.299f+normal*.115f,fin-d.f*.399f+normal*.159f,.029f,danger);
        // Underbody skids and sensing whiskers stream back at flight speed.
        auto knee=q(-.154f,-.33f,.223f*s);
        auto skid=knee-d.f*(.045f+.242f*p.move)-d.u*(.247f+.035f*std::sin(p.clock*4.1f+s))+
                  out*(.037f+.107f*d.a.wind);
        m.rod(q(.119f,-.066f,s*.162f),knee,.054f,.073f,panel);
        m.rod(knee,skid,.05f,.042f,steel);
        m.line(skid-d.f*.116f,skid+d.f*.163f,.033f,seal);
        m.line(skid+d.f*.134f,skid+d.f*.19f,.036f,danger);
        // Two jaws separate to expose the hot centre of the optic.
        const auto jaw=q(.225f,-.044f,.178f*s)+out*(.088f*d.a.wind);
        m.pod(jaw-d.f*.058f,jaw+d.f*.423f+out*(.074f*d.a.wind),
              .129f,.083f,steel,6,d.u);
        m.line(jaw+d.u*.09f,jaw+d.f*.344f+out*(.072f*d.a.wind)+d.u*.059f,.025f,heat);
    }
}

// The crane pilot still has a head and shoulders inside a split harness.
// The right arm is a winch. Its wrecking drum hangs from six open links.
struct Wrecker {
    Act a;
    P hip,rib,head,front,right,socket,claw,hook,drum;
    float stride;
    Wrecker(const Pose& p,const Enemy& e):a(e,.734f) {
        stride=std::sin(p.cycles*tau)*p.move;
        const float bob=.063f*std::cos(2*tau*p.cycles)*p.move+.021f*p.breath-.153f*p.entry.land;
        const auto twist=.086f+.43f*a.wind-.823f*a.fire+.131f*stride;
        front=turn(twist);
        right={-front.z,0,front.x};
        const auto coil=a.wind-a.fire;
        hip={-.09f-.162f*coil+.033f*a.fire,1.12f+bob-.145f*a.wind-.084f*a.fire,.053f*stride};
        rib=hip+P{.204f-.182f*coil+.229f*a.fire+.123f*p.move-.21f*p.flinch,
                  .724f+.129f*coil-.256f*a.fire-.078f*p.move,
                  .148f*coil-.081f*a.fire-.051f*stride};
        head=rib+P{.197f+.094f*a.fire-.146f*p.flinch,.389f-.086f*a.fire+.029f*p.breath,.041f};
        socket=rib+right*.571f+Y*.066f;
        claw=rib-right*.556f+P{.252f-.238f*stride+.368f*coil-.651f*a.fire,
                               -.666f+.471f*coil+.347f*a.fire,-.294f-.127f*a.fire};
        const float wheel=4.f*a.fire*(1-a.fire);
        hook=mix(P{.504f+.128f*stride,1.586f+bob+.076f*stride,.933f},
                 P{-.25f,2.62f,1.052f},a.wind);
        hook=mix(hook,{.823f,1.218f,.406f},a.fire)+P{.48f,.595f,.111f}*wheel;
        // Rotate the load around the wrist in two long arcs. A linear
        // blend from hanging to overhead would pull the drum into the hook.
        const P impact{1.20f,.421f,0}, plant{.823f,1.218f,.406f};
        const P end=impact-plant;
        const float tether=magnitude(end);
        const float swing=-1.22f+.075f*std::sin(p.clock*2.36f)-.147f*stride;
        const float raised=2.532f;
        const float angle=swing+(raised-tau-swing)*a.wind+(std::atan2(end.y,end.x)-raised)*a.fire;
        const float side=.016f+.099f*a.wind+(end.z-.115f)*a.fire+.298f*a.wind*(1-a.wind);
        const float reach=std::sqrt(tether*tether-side*side);
        drum=hook+P{reach*std::cos(angle),reach*std::sin(angle),side};
        if(e.action==EnemyAction::Recover) {
            // Reel it in along the ground, without a second overhead attack.
            const P idle{.504f,1.586f+bob,.933f};
            hook=mix(idle,plant,a.fire);
            const float hang=std::sqrt(tether*tether-.016f*.016f);
            drum=mix(idle+P{hang*std::cos(swing),hang*std::sin(swing),.016f},impact,a.fire);
        }
        drum.y=std::max(.421f,drum.y+.11f*a.recoil);
    }
};

void craneLegs(Sculpt& m,const Pose& p,const Wrecker& b) {
    for(float s:{-1.f,1.f}) {
        const auto out=Z*s;
        const auto hip=b.hip+out*.276f;
        const auto heel=P{-.134f*s-.145f*b.a.fire*s,.106f,.42f*s}+
            out*(.136f*b.a.brace*(1-p.move))+p.foot(p.cycles+(s<0?.5f:0.f),.276f,.561f);
        const auto ankle=heel+Y*.139f;
        const auto knee=joint(hip,ankle,X+out*.51f,.574f,.536f);
        m.rod(hip,knee,.207f,.171f,oil,6);
        casing(m,hip+out*.079f,knee+out*.076f,.158f,.173f,p.parts.shell,.76f,out);
        m.rod(knee,ankle,.157f,.131f,chassis,6);
        m.pod(knee+X*.116f+Y*.118f,ankle+X*.144f-Y*.079f,.127f,.234f,diesel,6,X);
        m.rod(knee+out*.137f,knee+out*.235f,.119f,.134f,brass,6);
        m.line(knee+out*.229f,knee+out*.248f,.074f,chassis);
        m.line(knee-X*.091f+out*.144f,ankle-X*.041f+out*.132f,.054f,chrome);
        m.line(knee+X*.192f+out*.139f,knee+X*.208f-out*.114f,.037f,sulphur);
        casing(m,heel-X*.236f,heel+X*.359f,.101f,.223f,tyre);
        casing(m,ankle-X*.173f,heel+X*.306f+Y*.031f,.132f,.22f,p.parts.trim,.71f);
    }
}

void chainDrum(Sculpt& m,const Pose& p,const Wrecker& b) {
    const auto hot=p.hot(optic,1.04f), heat=p.hot(filament,.97f);
    const auto axis=unit(b.drum-b.hook);
    const auto lug=b.drum-axis*.275f;
    const float slack=.146f*(1-b.a.fire)+.042f;
    const auto point=[&](float t) {
        return mix(b.hook,lug,t)+P{-.037f,-slack,.046f}*(4.f*t*(1-t));
    };
    // Each oval eye follows the tangent of a loaded catenary. Alternating
    // planes leave small gaps of visible sky between the crosspins.
    for(int i=0;i<6;++i) {
        auto a=point(i/6.f),c=point((i+1)/6.f);
        const auto length=magnitude(c-a);
        const auto f=unit(c-a);
        P u,v;
        Sculpt::frame(f,Z,u,v);
        if(m.dying)m.fall.nextPart();
        rail(m,mix(a,c,.5f),f*(.717f*length/.094f),i%2?u:v,.094f,
             .031f,0,tau,8,i%2?brass:rimSteel);
    }
    const auto d=b.drum;
    m.rod(lug+axis*.09f,lug-axis*.066f,.092f,.131f,bronze,6);
    m.rod(d-Y*.279f,d+Y*.268f,.319f,.287f,oil,8);
    m.rod(d-Y*.092f,d+Y*.071f,.346f,.351f,rescue,8);
    m.rod(d+Y*.048f,d+Y*.163f,.36f,.363f,steel,8);
    m.rod(d-Y*.185f,d-Y*.119f,.384f,.376f,hot,8);
    m.rod(d-Y*.248f,d-Y*.18f,.367f,.382f,sulphur,8);
    m.rod(d+Y*.165f,d+Y*.218f,.274f,.291f,heat,8);
    const float spin=b.a.wind*.78f+.03f*std::sin(p.clock*2.1f);
    for(int i=0;i<6;++i) {
        const auto z=turn(spin+tau*i/6.f);
        m.barb(d+z*.286f+Y*.041f,d+z*.451f-Y*.113f,.116f,.088f,
               i%2?brass:steel,Y);
        m.barb(d+z*.251f-Y*.204f,d+z*.289f-Y*.418f,.106f,.086f,chrome,z);
    }
    m.rod(d-Y*.244f,d-Y*.389f,.19f,.168f,diesel,7);
    m.rod(d-Y*.383f,d-Y*.419f,.154f,0,heat,7);
}

void breaker(Sculpt& m,const Pose& p,const Enemy& e) {
    const Wrecker b(p,e);
    const auto h=b.hip,c=b.rib,f=b.front,r=b.right,head=b.head;
    const auto warning=p.hot(optic,.98f),gold=p.hot(filament,.73f);
    craneLegs(m,p,b);
    // Open belly and retrofitted safety cage, flesh retained beneath the straps.
    m.pod(h-Y*.263f,c+Y*.228f,.373f,.483f,oil,8,f);
    m.rod(h-Y*.164f,h+Y*.156f,.384f,.439f,steel,8);
    m.rod(h+Y*.045f,h+Y*.116f,.439f,.433f,sulphur,8);
    m.pod(c-f*.463f,c+f*.412f,.381f,.638f,diesel,8);
    m.pod(c+f*.173f-Y*.221f,c+f*.061f+Y*.418f,.249f,.367f,p.parts.hide,8,f);
    m.rod(c+f*.131f,head,.197f,.156f,seal,7);
    m.pod(head-X*.225f,head+X*.236f,.234f,.221f,tendon,8);
    m.pod(head+P{.126f,-.184f,0},head+P{.18f,.042f,0},.136f,.154f,chassis,7,Z);
    m.pod(head-X*.145f+Y*.116f,head+X*.264f+Y*.103f,.131f,.253f,sulphur,7);
    m.pod(head+X*.183f-Z*.206f,head+X*.183f+Z*.206f,.081f,.087f,tyre,6);
    m.line(head+X*.246f-Z*.114f,head+X*.246f+Z*.114f,.047f,warning);
    for(float s:{-1.f,1.f}) {
        auto out=r*s;
        const auto strut=h+out*.341f+f*.211f;
        m.rod(strut,c+out*.467f+f*.191f,.056f,.069f,chrome);
        const auto roller=c+out*.29f+f*.325f;
        m.line(roller+Y*.31f,roller-Y*.159f,.073f,bronze);
        m.line(roller+Y*.308f,roller-f*.497f+Y*.494f,.061f,steel);
        m.line(roller-Y*.151f,c+f*.39f-Y*.402f,.071f,sulphur);
        m.hose(head+Z*(.138f*s)-Y*.089f,head+P{.059f,-.127f,s*.45f},
               c+out*.37f-Y*.203f,c+f*.296f-Y*.22f,.042f,tyre);
        // Twin intake banks lean away from the hatch.
        const auto pod=c-f*.311f+out*.263f;
        casing(m,pod-Y*.266f,pod+Y*.442f-f*.141f,.184f,.212f,diesel,.859f,f);
        for(int i=0;i<3;++i) {
            auto vent=pod-f*(.25f+i*.029f)+Y*(.007f+.108f*i);
            m.line(vent-out*.128f,vent+out*.128f,.031f,i==2?warning:bronze);
        }
        m.line(pod+Y*.418f-f*.238f,pod+Y*.46f-f*.019f,.072f,brass);
    }
    // The winch is larger than the off arm and carries a striped hood.
    const auto w=b.socket;
    const auto elbow=joint(w,b.hook,{-.95f,-.45f,.85f},.577f,.51f);
    m.rod(w,elbow,.238f,.161f,steel,6);
    m.rod(elbow,b.hook,.184f,.127f,diesel,6);
    m.line(elbow+Z*.149f,b.hook+Z*.102f,.072f,chrome);
    m.line(elbow+X*.134f,b.hook+X*.096f,.057f,brass);
    m.pod(w-f*.441f+Y*.119f,w+f*.442f+Y*.105f,.399f,.372f,sulphur,7);
    m.rod(w+r*.143f,w+r*.447f,.334f,.338f,oil,9);
    m.rod(w+r*.429f,w+r*.473f,.287f,.296f,brass,9);
    m.rod(w+r*.461f,w+r*.486f,.189f,.183f,rescue,8);
    m.rod(w+r*.475f,w+r*.497f,.112f,.106f,warning,8);
    for(int i=0;i<3;++i) {
        const auto band=w+Y*.447f+f*(.14f*i-.182f);
        m.line(band-r*.092f,band+r*.18f+f*.061f,.047f,chassis);
    }
    m.rod(b.hook-Z*.171f,b.hook+Z*.169f,.164f,.161f,copper,7);
    m.line(b.hook+Z*.153f,b.hook+Z*.181f,.086f,gold);
    m.hose(w+r*.331f-f*.108f,w-f*.684f+r*.424f,elbow-Z*.352f,b.hook-Z*.138f,.049f,tyre,7);
    chainDrum(m,p,b);

    const auto shoulder=c-r*.591f;
    const auto ulna=joint(shoulder,b.claw,{-1,-.53f,-.72f},.528f,.512f);
    m.pod(shoulder+Y*.123f,ulna-Y*.125f,.246f,.21f,p.parts.hide,7,r);
    m.pod(shoulder-f*.332f+Y*.051f,shoulder+f*.364f,.284f,.314f,p.parts.trim,6);
    m.rod(ulna,b.claw,.183f,.114f,steel,6);
    casing(m,mix(ulna,b.claw,.14f),b.claw,.218f,.2f,diesel,.84f,Z);
    m.rod(b.claw-Y*.107f,b.claw+Y*.135f,.198f,.183f,brass,6);
    for(float s:{-1.f,1.f}) {
        const auto knuckle=b.claw+P{.113f,-.021f,s*.121f};
        m.wedge(knuckle-Y*.123f,knuckle+X*.192f-Y*.315f,knuckle+X*.244f-Y*.117f,
                knuckle+Y*.102f,.073f,steel,enamel);
    }
}
