// Included in fx_detail. All four cues acknowledge a completed action.
// Leave the weapon trace, damage flash and live danger geometry to their owners.
namespace mastery {

// The Warden's two crash rails shear apart at the actual shield socket.
// A serrated inner edge and a brass pin identify the break even on a fire cut.
void unhook(Canvas& c,P face,float heading,float t,float gain,U key) {
    const P normal=radial(heading), across=cross3(normal,Up);
    const float split=out(t*1.47f), rise=4.f*t*(1.f-t);
    // Turn the torn edges towards the camera as they fly. A shield seen
    // edge-on would otherwise throw two thin, overlapping vertical lines.
    const P rim=unit(across-c.view*dot3(across,c.view),c.right);
    const P spine=cross3(rim,c.view);
    const Mat edge=plasma(pigment(0x24fbc1),1.94f,gain), hot=plasma(Guard.core,2.37f,gain);
    const Mat cold=plasma(Guard.wake,.78f,0.f);
    const Mat brass=plasma(Optic.rim,2.41f,gain);
    const Mat tint=plasma(Guard.rim,1.18f,.48f*gain);
    Random rnd{key};
    for (float s:{-1.f,1.f}) {
        const P side=across*s;
        const float roll=split*(s>0.f?.97f:.67f);
        const P up=spine*std::cos(roll)+rim*(s*std::sin(roll));
        const P outwards=rim*(s*std::cos(roll))-spine*std::sin(roll);
        const P joint=face+side*(.16f+1.36f*split)+normal*(.08f+.21f*split)
                      +Up*((.89f+.12f*s)*rise-.18f*t);
        const P top=joint+up*.72f, heel=joint-up*.62f;
        const P lip=top+outwards*.43f-up*.14f, toe=heel+outwards*.43f+up*.29f;
        const P crack=joint+up*.17f+outwards*.19f;
        c.glow.quad(lip,toe,heel,top,tint,tint,cold,cold);
        c.strip(top,lip,.018f,.052f,hot,edge);
        c.strip(lip,toe,.061f,.047f,edge,edge);
        c.streak(lip,lip+side*.28f,.08f,edge,cold);
        c.strip(toe,heel,.038f,.009f,edge,hot);
        c.strip(top,crack,.013f,.046f,edge,hot);
        c.strip(crack,joint,.046f,.016f,hot,edge);
        c.strip(joint,heel,.024f,.007f,edge,cold);
        c.streak(lip,lip-side*(.72f*split)-Up*(.29f*rise),.13f,edge,cold);
        c.streak(toe,toe-side*(.48f*split),.073f,edge,cold);
        for (int i=0;i<4;++i) {
            const float speed=rnd.range(.96f,2.13f);
            const P v=side*speed+normal*rnd.range(-.6f,.6f);
            const float lift=rnd.range(.22f,1.39f);
            const P pin=face+v*split+Up*(lift*rise-.42f*t);
            const P tail=pin-(v*(1.f-t)+Up*(lift*(1.f-2.f*t)-.21f))*.32f;
            c.streak(pin,tail,.047f,brass,cold);
            c.glow.tri(pin+up*.052f,pin-up*.037f,tail,hot,brass,cold);
        }
    }
    c.light(face,Guard.rim,1.93f,.87f*gain*(1.f-t));
}

// Two striped steel dies bite down across the cancelled mark. Their short
// inward stroke runs against the much larger, expanding Rupture wave.
void brace(Canvas& c,P from,P foot,float heading,float t,float gain) {
    const P axis=unit(foot-from,radial(heading)), across=cross3(axis,Up);
    const float close=smooth((t-.08f)/.38f), recoil=out((t-.46f)/.54f);
    const float crush=1.f-smooth(std::abs(t-.46f)/.23f);
    const Mat gold=plasma(Optic.rim,1.89f,gain), hot=plasma(Guard.rim,2.18f,gain);
    const Mat clear=plasma(Optic.wake,.68f,0.f);
    const Mat bevel=plasma(Guard.rim,1.22f,.39f*gain);
    for (float s:{-1.f,1.f}) {
        const P side=across*s;
        const P jaw=foot+side*(1.83f-1.05f*close+.37f*recoil)+Up*(.74f-.49f*close);
        const P back=side*.45f+Up*.11f;
        const P a=jaw-axis*.72f, b=jaw+axis*.72f;
        c.strip(a,b,.048f,.048f,hot,hot);
        c.glow.quad(a,b,b+back,a+back,bevel,bevel,clear,clear);
        for (int i=-1;i<=1;++i) {
            const P tooth=jaw+axis*(float(i)*.37f);
            c.strip(tooth+side*.09f,tooth+back+axis*.19f,.072f,.048f,gold,gold);
        }
        for (float sign:{-1.f,1.f}) {
            const P end=jaw+axis*(sign*.72f);
            const P knuckle=end+axis*(sign*.18f)+side*.32f;
            c.strip(knuckle,knuckle+Up*(.36f+.51f*crush),.061f,.019f,hot,clear);
            c.strip(end,knuckle,.059f,.034f,hot,gold);
            c.streak(knuckle,knuckle+side*.58f+Up*.28f,.12f,gold,clear);
            if (crush>0.f) {
                const P spark=end+axis*(sign*.56f*crush)+Up*(.53f*crush);
                c.streak(end,spark,.091f,plasma(Guard.rim,2.26f,crush*gain),clear);
            }
        }
    }
    c.light(foot+Up*.39f,Optic.rim,1.86f,(.36f+.65f*crush)*gain);
}

// The side round already has its own rail and contact. Fit a spring clip
// into each gap in the retained sight, leaving its real pip count untouched.
void sidestep(Canvas& c,P point,float radius,float t,float gain) {
    point=point-c.view*(.39f*radius);
    const float close=out(t/.39f), release=smooth((t-.56f)/.44f);
    const float r=radius*(1.25f-.34f*close+.14f*release);
    const Mat edge=plasma(Optic.rim,2.26f,gain), hot=plasma(Optic.core,2.63f,gain);
    const Mat mint=plasma(Guard.rim,2.23f,gain), clear=plasma(Guard.wake,.72f,0);
    for (float s:{-1.f,1.f}) {
        const P side=c.right*s;
        const P seat=point+side*r;
        const P pin=seat+side*.19f;
        for (float sign:{-1.f,1.f}) {
            const P rise=c.up*(sign*radius);
            const P elbow=seat+rise*.23f;
            const P tip=elbow+rise*.16f-side*(.15f*radius);
            c.strip(seat,elbow,.043f,.033f,edge,hot);
            c.strip(elbow,tip,.033f,.009f,hot,edge);
            c.strip(pin,pin+side*.18f+rise*.13f,.049f,.012f,mint,mint);
        }
        c.streak(pin,pin+side*(.31f+.47f*(1.f-close)),.104f,mint,clear);
    }
}

// One quiet impression of the district's six slanted trace segments.
// The new tooth rises into place over the carrier of this district cue.
void overload(Canvas& c,P foot,U level,float t,float gain) {
    const P rail=foot+Up*(2.56f+.62f*out(t));
    const float latch=out(t/.38f);
    const Color ink=level>=5 ? Wound.rim : level>=3 ? pigment(0xff9754) : Optic.rim;
    for (U i=1;i<=maxHeat;++i) {
        const bool fresh=i==level;
        const P p=rail+c.right*((float(i)-.5f*float(maxHeat+1))*.157f);
        if (i>level) {
            c.line(p-c.up*.054f-c.right*.024f,p+c.up*.054f+c.right*.024f,.026f,
                   plasma(Optic.core,.74f,gain*.28f));
            continue;
        }
        const P end=p+c.up*(fresh?.11f:.079f)+c.right*.036f;
        const P low=p-c.up*(fresh?.11f:.079f)-c.right*.036f;
        const P drop=c.up*(fresh?.24f*(1.f-latch):0.f);
        c.strip(low-drop,end-drop,.043f,.043f,plasma(ink,1.62f,gain*(fresh?.95f:.53f)),
                plasma(fresh?Optic.core:ink,1.81f,gain*(fresh?.96f:.53f)));
        if (fresh) {
            const P tip=end-drop+c.up*.13f;
            for (float s:{-1.f,1.f}) c.strip(tip,tip+c.right*(s*.115f)-c.up*.087f,
                .032f,.013f,plasma(ink,1.87f,gain),plasma(ink,1.39f,gain));
        }
    }
}
} // namespace mastery
