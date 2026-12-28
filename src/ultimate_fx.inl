// Included inside fx_detail, after the ordinary weapon effects. All motion
// is sampled at release-relative time. No extra simulation ticks, fragment
// pool entries or random state are needed to reconstruct a storm mid-frame.
enum class Signature : U { Tempest, Undertow, FaultLine, Meltdown, Skywire, Crossfire, Beam, Nova };

// A chipped, two-tone sliver. The raised spine catches stage lights and casts
// a real shadow. The hot edge also survives in the wet-street reflection.
void splinter(Canvas& c, P p, P axis, float length, float spin, Palette col, float heat) {
    length*=1.f-.93f*c.overlap(p);
    if (length<.014f) return;
    const P along=unit(axis);
    const P u=unit(cross3(along,std::abs(along.y)<.95f ? Up : North));
    const P across=(u*std::cos(spin)+cross3(along,u)*std::sin(spin))*length;
    const P tip=p+along*length, heel=p-along*(.82f*length);
    const P left=p-across*.34f, right=p+across*.24f, ridge=p+cross3(along,across)*.27f;
    const Mat back(pigment(0x1a1524),.016f,Surface::Metal);
    const Mat cut(mix(pigment(0x47354c),col.rim,.42f),.24f*heat,Surface::Metal);
    const Mat lip(mix(pigment(0x958687),col.mote,.61f),.62f*heat,Surface::Metal);
    c.opaque.tri(heel,left,ridge,back,cut,lip);
    c.opaque.tri(ridge,left,tip,lip,cut,cut);
    c.opaque.tri(right,heel,ridge,back);
    c.opaque.tri(right,ridge,tip,back,cut,lip);
    c.opaque.quad(heel,right,tip,left,back);
    c.strip(ridge,tip,length*.086f,.001f,plasma(col.core,3.6f,heat),plasma(col.rim,1.f,heat));
}

// A short spray has a ballistic head, a tapered shutter trace and occasional
// solid fragments. Each fragment has its own takeoff, apex and landing.
void ejecta(Canvas& c, P root, P push, Palette col, float seconds, U key, float size, int count) {
    if (seconds<0.f || seconds>.61f) return;
    for (int i=0;i<count;++i) {
        Random rnd{key+U(i)*1723U};
        const float life=rnd.range(.24f,.55f);
        const float t=(seconds-rnd.range(0.f,.047f))/life;
        if (t<=0.f || t>=1.f) continue;
        const P side=radial(Tau*rnd.sample());
        const float height=size*rnd.range(.33f,1.92f);
        const P drift=(side*rnd.range(.24f,1.43f)+push*.8f)*size;
        const P p=root+drift*(t*(1.6f-.6f*t))+Up*(4.f*height*t*(1.f-t));
        const P v=drift*(1.6f-1.2f*t)+Up*(4.f*height*(1.f-2.f*t));
        const float heat=1.f-smooth((t-.41f)/.59f);
        const float w=rnd.range(.012f,.032f)*size;
        c.streak(p,p-v*std::min(.092f,t),w,plasma(i%3?col.core:col.mote,4.1f,heat),
                 plasma(col.rim,1.f,0.f));
        if (i%4==0) {
            const float spin=rnd.range(-4.f,4.f)+t*8.f;
            splinter(c,p,side*std::cos(spin)+Up*std::sin(spin),w*4.3f*heat,spin,col,heat);
        }
    }
}

// Bent ribbons share cross sections. Separate camera-facing quads at each
// bend would leave a row of square ends in the vortex and the rolling fire.
struct Ribbon {
    P point,wing;
    Mat hot;
    void join(Canvas& c, const Ribbon& b) const {
        Mat clear=hot, end=b.hot;
        clear.color.a=end.color.a=0;
        c.glow.quad(point,point+wing,b.point+b.wing,b.point,hot,clear,end,b.hot);
        c.glow.quad(point,b.point,b.point-b.wing,point-wing,hot,b.hot,end,clear);
    }
};

struct UltimateFx {
    Signature kind{};
    U key{};
    P origin{},target{},emitter{},forward{};
    Palette circuit{};
    struct Ray { P from,to; };
    std::array<Ray,12> rays{};
    int count{};
    float radius{},age{},duration{};
    Element school{};
    float lastPulse{};

    bool active() const { return age<duration; }

    int begin(const State& frame, int at, const BladePose& weapon, U seed) {
        const auto& event=frame.events[at];
        const auto& player=frame.players[event.slot];
        constexpr float seconds[]{.96f,1.10f,.91f,1.03f,.76f,.72f,.446f,.446f};
        kind=Signature(event.id);
        key=seed;
        origin=lift(event.from);
        target=lift(event.to);
        forward=unit(target-origin,radial(player.yaw));
        emitter=player.active && player.action!=Action::Down ? P(weapon.tip) : origin+Up;
        circuit=energy(event.element);
        radius=event.value;
        school=event.element;
        lastPulse=0.f;
        age=0.f;
        duration=seconds[event.id];
        count=0;
        // Consume only contiguous rails from this exact release. The
        // server clips each ray independently, including the two wings.
        // All share one flash and leave the normal release pool available.
        if (kind!=Signature::Skywire && kind!=Signature::Crossfire) return 0;
        const int limit=kind==Signature::Skywire ? 3 : int(rays.size());
        for (int i=at+1;i<frame.eventCount && count<limit;++i) {
            const Event& e=frame.events[i];
            if (e.kind!=EventKind::Rail || e.slot!=event.slot || e.element!=event.element ||
                e.value!=(kind==Signature::Skywire?5.f:3.f)) break;
            rays[count++]={lift(e.from,1.03f),lift(e.to,1.03f)};
        }
        if (count) return count;
        // A stand-alone announcement still supplies the central endpoint
        // or the radial reach. Never extrapolate a blocked centre forward.
        const P root=lift(event.from,1.03f);
        if (kind==Signature::Skywire) rays[count++]={root,lift(event.to,1.03f)};
        else for (int i=0;i<limit;++i)
            rays[count++]={root,root+radial(player.yaw+Tau*float(i)/float(limit))*radius};
        return 0;
    }

    void pulse(const Event& event,const Player& p,const BladePose& weapon,U seed) {
        const bool radial=event.to==event.from && (!p.active || p.altUltimate());
        const auto next=radial ? Signature::Nova : Signature::Beam;
        if (!active() || kind!=next || school!=event.element) {
            kind=next; key=seed; school=event.element; age=0.f;
        }
        origin=lift(event.from); target=lift(event.to);
        radius=radial ? moteNovaRadius : mag(target-origin);
        emitter=p.active && p.diver==Diver::Mote && p.action!=Action::Down ?
            P(weapon.tip)+lift(event.from-p.pos,0.f) : origin+Up;
        lastPulse=age;
        duration=age+.446f;
    }

    void draw(Canvas& c) const {
        switch (kind) {
            case Signature::Tempest: tempest(c); break;
            case Signature::Undertow: undertow(c); break;
            case Signature::FaultLine: faultLine(c); break;
            case Signature::Meltdown: meltdown(c); break;
            case Signature::Skywire: skywire(c); break;
            case Signature::Crossfire: crossfire(c); break;
            case Signature::Beam:
            case Signature::Nova:
                mote::channel(c,kind==Signature::Nova,school,origin,target,emitter,radius,age,age-lastPulse,key);
                break;
        }
    }

    // A rising leader at the blade, then alternating banks of forks.
    // Positions stay fixed through both flashes of each return stroke.
    void tempest(Canvas& c) const {
        const float first=1.f-smooth(age/.165f);
        const P apex=origin+Up*4.85f+forward*.56f;
        c.bolt(emitter,apex,Arc,2.2f,first,key,2);
        c.star(emitter,.97f,Arc,first,.33f);
        c.light(emitter,Arc.rim,4.4f,2.6f*first);
        constexpr int strikes=11;
        const float start=noise(key)*Tau;
        for (int i=0;i<strikes;++i) {
            const float s=age-.095f*float(i/2);
            if (s<0.f || s>.49f) continue;
            const U seed=key+U(i)*193U;
            const float angle=start+Tau*float((i*5)%strikes)/float(strikes)+.19f*noise(seed);
            const P axis=radial(angle);
            const float r=radius*((i%3==1?.42f:.70f)+.24f*noise(seed+3U));
            const P foot=origin+axis*r;
            const P sky=foot-axis*(.24f*r)+Up*(4.6f+2.9f*noise(seed+5U));
            const float hit=1.f-smooth(s/.085f);
            const float echo=.58f*(1.f-smooth(std::abs(s-.115f)/.055f));
            const float flash=hit+echo;
            const float glow=1.f-smooth(s/.32f);
            if (flash>.01f) {
                c.bolt(sky,foot,Arc,1.68f+flash,flash,seed+(s>.09f?751U:0U),2);
                c.streak(foot,sky,.32f,plasma(Arc.rim,1.52f,.78f*flash),plasma(Arc.wake,.42f,0));
                c.star(foot+Up*.13f,1.44f,Arc,flash,.17f);
                c.light(foot+Up*.78f,Arc.rim,4.14f,3.22f*flash);
            }
            const P end=foot-axis*(std::min(r*.82f,3.2f)*out(s/.17f));
            c.groundArc(foot,end,glow,seed+13U,i%3==0);
            c.halo(foot+Up*.11f,.88f,plasma(Arc.wake,1.25f,glow),.46f);
            c.soot(foot+Up*(.14f+1.32f*s),.53f+s,.26f+s,.31f,.47f*glow,seed,Canvas::Ash);
            ejecta(c,foot,axis*.39f,Arc,s*1.26f,seed,.93f,11);
        }
    }

    // At first the rift is a vertical hairline. Its torn lips part, draw
    // in coils of dark matter and close onto a single mint-coloured spark.
    void undertow(Canvas& c) const {
        const float open=(.13f+.87f*out(age/.23f))*(1.f-smooth((age-.63f)/.34f));
        const float power=1.f-smooth((age-.74f)/.35f);
        const float pinch=1.f-smooth(std::abs(age-.89f)/.18f);
        const float span=std::min(radius*.26f,1.38f);
        const P eye=target+Up*(.54f+1.08f*open);
        const P axis=radial(-.95f+.53f*age);
        const P normal=cross3(axis,Up);
        const P lean=Up+axis*.24f;
        const float width=span*open;
        const float height=.34f+1.38f*open;
        const Mat voidInk=plasma(pigment(0x080311),1.f,.99f*power);
        const Mat bruised=plasma(pigment(0x360e50),1.f,.88f*power);
        const Mat clear=plasma(Blight.wake,.21f,0);
        const float flash=1.f-smooth(age/.16f);
        c.bolt(emitter,eye,Blight,1.61f,flash,key,1);
        c.light(eye,Blight.rim,4.96f,(2.46f+flash)*power);
        c.star(eye,1.93f,Blight,pinch,.47f);
        c.halo(eye,.24f+.62f*open,plasma(Blight.mote,1.4f,pinch),.29f);
        // A dark splinter of glass occludes the field behind the tear.
        // Keep it narrow and let it fold away as the observer crosses it.
        const float cover=std::max({c.overlap(eye),c.overlap(eye+lean*.77f),c.overlap(eye-lean*.77f)});
        const float heart=width*(1.f-cover);
        if (heart>.04f) {
            const P up=eye+lean*(heart*.81f), down=eye-lean*(heart*.89f);
            const P ridge=eye+normal*(heart*.39f);
            const Mat voidFace(pigment(0x0f061e),.03f,Surface::Glass);
            const Mat obsidian(pigment(0x240e39),.26f,Surface::Glass);
            for (float sign : {-1.f,1.f}) {
                const P lip=eye+axis*(heart*sign*.44f)+Up*(sign*.32f*heart);
                c.opaque.tri(ridge,up,lip,voidFace,obsidian,voidFace);
                c.opaque.tri(ridge,lip,down,voidFace,voidFace,obsidian);
                c.opaque.tri(up,down,lip,voidFace);
            }
            c.streak(ridge+normal*.04f,ridge+lean*(heart*.51f),.068f,plasma(Blight.mote,4.f,open),clear);
            c.streak(ridge+normal*.04f,ridge-lean*(heart*.48f),.068f,plasma(Blight.mote,4.f,open),clear);
        }
        for (float sign : {-1.f,1.f}) {
            P last{}, center{};
            for (int j=0;j<=23;++j) {
                const float t=float(j)/23.f;
                const float curve=std::sin(Pi*t);
                const float blade=std::sin(9.6f*t+age*5.f);
                const float jag=noise(key+U(j)*79U)*.32f;
                const P spine=eye+lean*(height*(2.f*t-1.f))+axis*(.12f*width*blade);
                const P edge=spine+axis*(sign*width*curve*(.44f+jag+.08f*blade))+
                             normal*(.18f*width*curve*blade);
                if (j) {
                    if (c.smoke) c.smoke->quad(center,last,edge,spine,voidInk,bruised,bruised,voidInk);
                    const float pulse=sq(sat(1.f-std::abs(t-.5f-.45f*std::sin(age*8.f+sign))*9.f));
                    const Color tint=mix(Blight.rim,Blight.mote,pulse);
                    const Mat rim=plasma(tint,2.73f,power);
                    c.streak(last,edge,.175f*power,rim,rim,.87f);
                    c.strip(last,edge,.024f*power,.017f*power,plasma(Blight.core,4.3f,power),rim);
                    if (j%3==1) c.streak(edge,edge+axis*(sign*curve*width*.72f)+Up*.13f,
                                        .072f*power,rim,clear);
                }
                center=spine;
                last=edge;
            }
        }
        // The outer radius starts at full reach. Packets of light run down
        // the spirals, and each shard spins in 3D as it falls into the eye.
        constexpr int arms=5;
        for (int i=0;i<arms;++i) {
            const U seed=key+U(i)*367U;
            const float yaw=Tau*float(i)/float(arms)+.34f*noise(seed)+1.73f*age;
            const float reach=radius*(.78f+.22f*noise(seed+11U))*(1.f-smooth((age-.29f)/.64f));
            const float liftOff=.75f+1.92f*noise(seed+59U);
            auto inlet=[&](float t) {
                const float roll=yaw+t*(2.94f+.84f*open);
                const P stream=target+radial(roll)*(reach*(1.f-t));
                return stream+Up*((eye.y-Ground)*t+open*std::sin(Pi*t)*(.11f+liftOff*t));
            };
            const float travel=std::fmod(age*1.94f+.24f*float(i),1.f);
            P prev=inlet(0.f),rib=prev;
            Ribbon edge{prev,{},clear};
            for (int j=1;j<=26 && reach>.02f;++j) {
                const float t=float(j)/26.f;
                const P p=inlet(t);
                const float bell=std::sin(Pi*t);
                const P lip=p+(Up*.32f+radial(yaw+4.f*t)*.24f)*(bell*open);
                const float pulse=sq(sat(1.f-std::abs(t-travel)*7.f));
                const float f=power*bell;
                const Mat violet=plasma(Blight.rim,1.8f,f*.78f);
                const Mat hot=plasma(mix(Blight.wake,Blight.mote,pulse),1.51f+pulse,f);
                if (c.smoke) c.smoke->quad(prev,rib,lip,p,plasma(pigment(0x170622),1.f,.81f*f));
                const Ribbon next{p,(Up+radial(yaw+4.f*t)*.46f)*.143f,hot};
                edge.join(c,next);
                edge=next;
                c.strip(rib,lip,.019f,.011f,violet,hot);
                prev=p;
                rib=lip;
            }
            const P bead=inlet(travel);
            const float shine=power*std::sin(Pi*travel);
            c.halo(bead,.16f,plasma(Blight.mote,2.9f,shine),.67f);
            if (i%2) c.light(bead,Blight.mote,2.27f,1.06f*shine);
            for (int j=0;j<11;++j) {
                const U chip=seed+U(j)*13U;
                const float t=(age+.12f-.38f*noise(chip))/(.52f+.22f*noise(chip+1U));
                if (t<=0.f || t>=1.f) continue;
                const float a=noise(chip+7U)*Tau+7.f*t;
                const float f=std::sin(Pi*t);
                const P spin=radial(a)+Up*std::cos(a*1.7f);
                const P p=inlet(t)+spin*(.46f*f);
                const P tail=inlet(std::max(0.f,t-.048f))+spin*(.46f*f);
                c.streak(p,tail,.037f,plasma(j%3?Blight.rim:Blight.mote,3.4f,power*f),clear);
                if (j%2==0) splinter(c,p,spin,(.06f+.25f*noise(chip+2U))*f,a,Blight,power*f);
            }
        }
    }

    // A fast pilot crack marks the resolved lane on frame zero. Opposed
    // pavement lips then buckle in sequence behind a moving row of hammers.
    void faultLine(Canvas& c) const {
        const float distance=mag(target-origin);
        const P side=cross3(forward,Up);
        const float front=sat((2.f+30.f*age)/std::max(.01f,distance));
        const float flash=1.f-smooth(age/.15f);
        const float glow=1.f-smooth((age-.22f)/.58f);
        constexpr Palette seam{pigment(0xfffad6),pigment(0xffab26),pigment(0xff4409),pigment(0x8befff)};
        c.star(emitter,1.04f,seam,flash,.22f);
        c.light(emitter,seam.rim,3.73f,2.71f*flash);
        if (distance<.05f) return;
        const int steps=std::clamp(int(distance*2.75f),4,26);
        P last=origin;
        for (int i=1;i<=steps;++i) {
            const float t=float(i)/float(steps);
            const U seed=key+267U*U(i);
            const P p=between(origin,target,t)+side*((noise(seed)-.5f)*.65f*std::sin(Pi*t));
            const float crest=1.f-smooth(std::abs(t-front)*4.2f);
            const float intensity=glow*(.35f+.65f*crest);
            c.streak(last,p,.29f,plasma(seam.wake,1.22f,intensity),plasma(seam.rim,1.76f,intensity),.7f);
            c.line(last,p,.025f+.05f*crest,plasma(seam.core,3.27f,intensity));
            last=p;
            const float arrival=std::max(0.f,(distance*t-2.f)/30.f);
            const float u=(age-arrival)/(.34f+.18f*noise(seed+47U));
            if (u<=0.f || u>=1.f) continue;
            const float wave=4.f*u*(1.f-u);
            for (float sign : {-1.f,1.f}) {
                const U chip=sign<0.f ? seed : seed+113U;
                const P shove=side*sign;
                const float h=(.39f+1.14f*noise(chip+17U))*wave;
                const P block=p+shove*(.45f+.56f*wave+.27f*noise(chip));
                const float scale=1.f-.94f*c.overlap(block+Up*h);
                const float width=(.17f+.27f*noise(chip+7U))*sat(wave*2.7f);
                streetSlab(c,block,shove,scale*width,scale*h,seam,chip);
                if (i%3==1)
                    c.groundArc(p,p+shove*(.44f+wave*1.72f),intensity,chip,false,seam);
            }
        }
        for (int i=0;i<3;++i) {
            const float along=std::min(distance,2.f+3.f*float(i));
            const float t=along/distance;
            const float s=age-.1f*float(i);
            if (s<0.f) continue;
            const U seed=key+U(i)*157U;
            const P p=between(origin,target,t);
            const float hit=1.f-smooth(s/.20f);
            const float pulse=1.f-smooth(s/.44f);
            c.light(p+Up*.78f,seam.rim,3.68f,1.01f*pulse+2.27f*hit);
            c.star(p+Up*.19f,1.53f,seam,hit,-.32f);
            c.soot(p+Up*(.17f+2.4f*s),.96f+s,.45f+1.64f*s,.24f,.55f*pulse,seed,Canvas::Sand);
            for (int j=0;j<5;++j) {
                const float offset=float(j-2);
                const P tip=p+side*(offset*.48f)+Up*(hit*(2.86f-.45f*std::abs(offset)))+forward*(.54f*hit);
                c.streak(p,tip,.24f,plasma(seam.core,3.08f,hit),plasma(seam.mote,1.3f,0.f));
            }
            ejecta(c,p,forward*.39f,seam,s,seed,1.26f,19);
            // quakeStep stops when the leading edge of the 2.25 m blow
            // reaches cover, even if its centre is still short of the wall.
            if (along+2.25f>=distance) break;
        }
    }

    // Separate rolling tongues curl back against the pressure wave. Their
    // outer fronts finish at the reported radius and leave only floating ash.
    void meltdown(Canvas& c) const {
        const float flash=1.f-smooth(age/.18f);
        c.star(emitter,1.22f,Ember,flash,.54f);
        c.light(emitter,Ember.rim,4.03f,2.64f*flash);
        constexpr int vents=15;
        const float start=noise(key)*Tau;
        for (int i=0;i<vents;++i) {
            const U seed=key+U(i)*431U;
            const float angle=start+Tau*(float(i)+.37f*noise(seed))/float(vents);
            const P axis=radial(angle);
            const P side=cross3(axis,Up);
            const float t=sat(age/(.35f+.15f*noise(seed+7U)));
            const float front=.19f+.81f*out(t);
            const float breath=.29f+.71f*std::sin(Pi*t);
            const float f=1.f-smooth((age-.29f)/(.42f+.29f*noise(seed+3U)));
            const float h=(.74f+1.93f*noise(seed+47U))*breath;
            const float w=(.24f+.22f*noise(seed+49U))*(.54f+front*.72f);
            const float radiusAt=radius*(.84f+.16f*noise(seed+13U))*front;
            const P foot=target+axis*radiusAt;
            const P root=foot+Up*.13f;
            const P crest=root+Up*h-axis*(.83f*h)+side*(.51f*t);
            flameJet(c,root,crest,w,age,f,seed);
            // A low sheet rolls up into the hot crest, exposing a cool
            // hollow between the curling wave and the lasting burn field.
            Ribbon last{root,side*w,plasma(Ember.mote,1.94f,f)};
            for (int j=1;j<=11;++j) {
                const float s=float(j)/11.f;
                const float roll=s*(3.5f+.83f*noise(seed+3U)+.52f*std::sin(age*8.f));
                const float eddy=std::sin(16.f*s+13.f*age+angle*3.f);
                const P p=root+Up*(h*.53f*(1.f-std::cos(roll)))+
                          axis*(h*(.37f*std::sin(roll)-.43f*s))+side*(.51f*t*s+.11f*eddy);
                const float power=f*(1.f-sq(s));
                const Mat gas=plasma(mix(Ember.mote,Ember.wake,s),1.61f,power*.85f);
                const P wing=(side+axis*(.37f*eddy)+Up*(.18f*eddy))*
                             (w*(1.71f+.47f*eddy)*(1.f-.71f*sq(s)));
                const Ribbon next{p,wing,gas};
                last.join(c,next);
                last=next;
                if (j%2==1) c.billow(p,w*1.54f,w*1.73f,.4f*eddy,.73f*(1.f-s),.64f*power,seed+U(j));
            }
            c.streak(root,root-axis*(radiusAt*.32f),w*.83f,plasma(Ember.rim,1.34f,f),
                     plasma(Ember.wake,.56f,0),.39f);
            const float smoke=smooth(age/.18f)*(1.f-smooth((age-.36f)/.64f));
            c.soot(crest+Up*age,w*2.3f,w*2.76f,.31f,.55f*smoke,seed,Canvas::Soot);
            if (i%4==0) c.light(root+Up*.69f,Ember.rim,4.7f,f*(1.14f+1.56f*breath));
            const float s=age-.095f-.32f*noise(seed+801U);
            const P launch=target+axis*(radius*(.39f+.36f*noise(seed+17U)));
            ejecta(c,launch,axis,Ember,s,seed,.86f,9);
        }
    }

    // Subdivide long traces so the local silhouette mask also works when
    // a beam crosses a player far from either endpoint. The first frame is
    // full-length. A compression pulse chases out the cooling filament.
    void filament(Canvas& c, P a, P b, float t, float width, Palette col) const {
        const float range=mag(b-a);
        if (range<.05f || t>=1.f) return;
        const float power=1.f-smooth(t), hot=1.f-smooth(t*2.97f);
        const float head=out(t*1.29f);
        const int steps=std::clamp(int(range*1.55f)+1,3,34);
        P last=a;
        for (int j=1;j<=steps;++j) {
            const float u=float(j)/float(steps);
            const P p=between(a,b,u);
            const float peak=sq(sat(1.f-std::abs(head-u)*6.7f));
            const float f=power*(1.f-smooth((t-.16f-u*.59f)/.25f));
            const Mat skin=plasma(col.rim,2.16f,(.48f+peak*.52f)*f);
            const Mat hotWire=plasma(col.core,4.72f,(hot+peak)*f);
            c.streak(last,p,width*(.18f+.11f*peak),skin,skin,1.f);
            c.line(last,p,width*(.022f+.016f*peak),hotWire);
            last=p;
        }
        const P spark=between(a,b,head);
        c.halo(spark,width*.24f,plasma(col.core,3.22f,power));
        c.halo(b,.21f*width,plasma(col.mote,1.31f,hot));
    }

    // Three conductors and two banks of swept accelerator fins. Their raised
    // cables bow under tension, unzipping from the carbine towards the target.
    void skywire(Canvas& c) const {
        const float flash=1.f-smooth(age/.093f);
        const float open=out(age/.19f);
        const float power=1.f-smooth((age-.11f)/.56f);
        const float head=out(age/.39f);
        const P side=cross3(forward,Up);
        const Palette ice{pigment(0xf3ffff),pigment(0x3cf9ff),pigment(0x4b48ff),circuit.rim};
        c.star(emitter,1.49f,ice,flash,.12f);
        c.light(emitter,ice.rim,4.1f,2.28f*flash);
        c.soot(emitter+Up*age,.36f+age,.31f+age,.26f,.53f*power,key,Canvas::Ash);
        for (int i=0;i<count;++i) {
            const auto [root,end]=rays[i];
            const P dir=unit(end-root,forward);
            const float lateral=dot3(root-origin,side);
            const bool center=std::abs(lateral)<.1f;
            const P from=center ? emitter : root;
            const float range=dot3(end-from,dir);
            if (range<=.04f || len2(end-root)<.001f) continue;
            const float sign=lateral<0.f ? -1.f : 1.f;
            const P normal=cross3(dir,Up);
            const float scale=sat(range*.29f);
            const U seed=key+151U*U(i);
            const Palette wire=center ? ice : Palette{ice.core,mix(ice.wake,circuit.rim,.52f),ice.wake,ice.rim};
            filament(c,from,end,age/.48f,center?1.23f:.73f,wire);
            const P pulse=between(from,end,head);
            c.light(pulse,wire.rim,center?4.27f:3.1f,(center?2.79f:1.47f)*power);
            if (center) {
                c.bolt(emitter,end,ice,.89f,flash*.81f,seed,2);
                c.streak(emitter,emitter+Up*(.92f*scale),.17f,plasma(ice.core,2.2f,flash),
                         plasma(ice.wake,.67f,0));
            } else {
                // Remote inductors launch on the two offset centre lines.
                // A late obstruction may remove either one independently.
                const P elbow=from+Up*(.92f*open+.31f)+normal*(.21f*sign);
                c.bolt(emitter,elbow,wire,.81f,flash,seed);
                c.streak(elbow,from,.11f,plasma(wire.rim,2.1f,power),plasma(wire.core,3.1f,power));
                c.star(from,.69f,wire,flash,.24f);
                splinter(c,elbow,dir,.31f*power,sign*open*4.f,wire,power);
                ejecta(c,from,dir,wire,age*1.3f,seed,.66f,12);
            }
            // Raked fins leave dark gaps. The high cable and its chromatic
            // underwire connect only to this ray, even against a close wall.
            const int fins=std::clamp(int(range*.59f),2,9);
            for (float bank : {-1.f,1.f}) {
                if (!center && bank!=sign) continue;
                P prev=from;
                for (int j=1;j<=fins+1;++j) {
                    const U spur=seed+U(j)*71U;
                    const float t=(float(j)+(j<=fins?.62f*(noise(spur)-.5f):0.f))/float(fins+1);
                    const float active=power*(1.f-smooth((age-.13f-.31f*t)/.23f));
                    const float surge=sq(sat(1.f-std::abs(t-head)*4.8f));
                    const float lift=scale*(center?.66f:1.06f)*std::sin(Pi*t)*
                                     (.17f+.78f*open+.78f*surge)*(.6f+.59f*noise(spur+13U));
                    const P base=between(from,end,t);
                    const P ridge=base+(normal*(bank*(center?.27f:.72f))+Up)*lift;
                    const Mat tint=plasma(center?ice.rim:wire.rim,2.14f,active);
                    c.strip(prev,ridge,.018f,.026f,tint,tint);
                    c.streak(prev,ridge,.092f,plasma(ice.wake,1.52f,active),tint,.98f);
                    prev=ridge;
                    if (j>fins || active<.01f) continue;
                    const P rake=dir*std::min(.42f+.79f*noise(spur+7U),range*.105f);
                    const P tip=ridge-rake*(.42f+open)+normal*(bank*.27f*lift);
                    const P keel=between(base,ridge,.37f)-rake*.28f;
                    const Mat dark=plasma(ice.wake,.37f,0.f);
                    const Mat bright=plasma(ice.core,2.23f,(.13f+surge)*active);
                    c.glow.tri(keel,ridge,tip,dark,tint,dark);
                    c.streak(ridge,tip,.082f,bright,dark);
                    c.strip(keel,ridge,.002f,.018f,dark,tint);
                    if (j%3==1) c.bolt(ridge,base,wire,.47f,surge*active,spur);
                    splinter(c,ridge,tip-ridge,lift*(.18f+.19f*surge)*active,t*Tau+age*8.f,wire,active);
                }
            }
            ejecta(c,end,-dir*.45f,wire,age*1.05f-.13f,seed,.83f,13);
        }
    }

    // An iris of individually clipped shots. Opposite shutters open
    // together and spit brass as the burning heads race away from Sable.
    void crossfire(Canvas& c) const {
        const float flash=1.f-smooth(age/.12f);
        const float power=1.f-smooth(age/.61f);
        const Palette gold{pigment(0xfffbd7),pigment(0xffbd43),pigment(0xf06523),circuit.rim};
        c.star(emitter,1.39f,gold,flash,.47f);
        c.light(emitter,gold.rim,4.86f,2.74f*flash);
        for (int i=0;i<count;++i) {
            const auto [root,end]=rays[i];
            const float range=mag(end-root);
            if (range<.05f) continue;
            const P axis=unit(end-root), side=cross3(axis,Up);
            const float delay=.019f*float(i%6);
            const float s=std::max(0.f,age-delay);
            const float sweep=out(s/.29f);
            const float open=std::sin(Pi*sat(s/.42f));
            const float scale=sat(range*.5f);
            const P socket=root+axis*(.71f*scale)+Up*(open*(i%2?.51f:-.27f));
            const Palette col=i%2 ? gold : Palette{circuit.core,circuit.rim,circuit.wake,gold.rim};
            const U seed=key+U(i)*389U;
            // Thin, simultaneous traces describe the hit. Only the outward
            // pulse and the mechanical debris are offset between shot pairs.
            filament(c,socket,end,s/.36f,.63f,col);
            const P p=between(socket,end,sweep);
            if (i%3==0) c.light(p,col.rim,2.91f,1.82f*power);
            const P tip=socket+axis*(.59f*scale)+side*(open*.41f*scale);
            const P heel=socket-side*((.39f+.45f*open)*scale)+Up*(open*.48f);
            c.glow.tri(socket,tip,heel,plasma(col.core,3.32f,power),plasma(col.rim,1.8f,power),
                       plasma(col.wake,.51f,0));
            c.streak(tip,heel,.076f,plasma(col.core,3.43f,power),plasma(col.rim,1.17f,0));
            splinter(c,heel,tip-heel,.21f*power*scale,s*14.f,col,power);
            ejecta(c,socket,side*.74f,col,s,seed,.72f,7);
            c.streak(p,between(socket,p,.77f),.076f,plasma(col.core,2.04f,power),plasma(col.rim,.81f,0));
            const P bar=side*(.17f+.34f*open);
            for (float sign:{-1.f,1.f}) {
                const P back=between(socket,p,.83f)+bar*sign;
                c.streak(p,back,.069f,plasma(col.core,2.66f,power),plasma(col.rim,1.26f,0));
            }
        }
    }
};
