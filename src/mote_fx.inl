// Included in fx_detail. A spell has two clocks. The staff follows the pose,
// while each released shape keeps its authoritative contact in world space.
namespace mote {

constexpr Palette Frost{
    pigment(0xf6ffff),pigment(0x8ceaff),pigment(0x2678ed),pigment(0xd7fbff)
};
constexpr Palette Gravity{
    pigment(0xf0dcff),pigment(0xa06aff),pigment(0x4715ce),pigment(0xe885ff)
};
constexpr Palette Prism{
    pigment(0xffffe9),pigment(0xffce58),pigment(0xff7f19),pigment(0xffefa8)
};
constexpr Palette ink(Element school) {
    return school==Element::Arc ? Frost : school==Element::Fire ? Gravity : Prism;
}
P orbit(P x,P y,float a) { return x*std::cos(a)+y*std::sin(a); }

// A pointed, cut crystal with a short dark heel. Large pieces have genuine
// glass faces. Small ones use the same ridge with just two luminous facets.
void crystal(Canvas& c,P center,P axis,float size,float width,float turn,Palette col,float gain,bool solid=false) {
    if (gain<.01f || size<.008f) return;
    const P d=unit(axis,Up);
    const P u=unit(cross3(d,std::abs(d.y)>.9f ? North : Up));
    const P v=cross3(d,u);
    const P across=orbit(u,v,turn)*width, ridge=orbit(u,v,turn+Pi*.5f)*width;
    const P tip=center+d*size, heel=center-d*(size*.71f);
    const P a=center+across, b=center-across, r=center+ridge, back=center-ridge;
    if (solid && !c.reduced && c.overlap(center)<.3f) {
        const Mat dark(mix(col.wake,pigment(0x15122d),.69f),.09f,Surface::Glass);
        const Mat mid(mix(col.wake,col.rim,.41f),.31f*gain,Surface::Glass);
        const Mat lit(mix(col.rim,col.core,.37f),.75f*gain,Surface::Glass);
        c.opaque.tri(a,r,tip,mid,lit,lit); c.opaque.tri(r,b,tip,dark,mid,lit);
        c.opaque.tri(b,back,tip,mid,dark,mid); c.opaque.tri(back,a,tip,dark,mid,lit);
        c.opaque.tri(r,a,heel,mid,mid,dark); c.opaque.tri(b,r,heel,mid,lit,dark);
        c.opaque.tri(back,b,heel,dark); c.opaque.tri(a,back,heel,dark);
    }
    const Mat hot=plasma(col.core,2.94f,gain), cold=plasma(col.wake,.86f,0);
    const Mat edge=plasma(col.rim,1.73f,.79f*gain);
    c.glow.tri(a,tip,b,edge,hot,cold);
    c.glow.tri(a,b,heel,edge,cold,cold);
    c.glow.tri(r,back,tip,edge,cold,hot);
    c.strip(r,tip,width*.17f,.002f,hot,edge);
}

// The same three silhouettes appear on the staff, the floor and the
// cross-section of the channel. No colour cue is essential to tell them apart.
void glyph(Canvas& c,Element school,P center,P x,P y,float radius,float yaw,float width,float gain) {
    if (radius<.006f || gain<.01f) return;
    const auto col=ink(school);
    const Mat bright=plasma(col.core,2.58f,gain), edge=plasma(col.rim,1.71f,gain);
    const Mat fadeOut=plasma(col.wake,.87f,0);
    if (school==Element::Arc) {
        for (int i=0;i<6;++i) {
            const float a=yaw+Tau*float(i)/6.f;
            const P d=orbit(x,y,a)*radius, side=orbit(x,y,a+Pi*.5f)*radius;
            const P fork=center+d*.67f;
            c.strip(center+d*.27f,center+d,width*.67f,width,fadeOut,bright);
            for (float s:{-1.f,1.f})
                c.strip(fork,fork+d*.18f+side*(s*.17f),width,width*.37f,bright,edge);
        }
    } else if (school==Element::Fire) {
        const int n=c.reduced ? 7 : 12;
        for (float sign:{-1.f,1.f}) {
            P last=center+orbit(x,y,yaw)*(radius*sign);
            for (int i=1;i<=n;++i) {
                const float f=float(i)/float(n);
                const P q=center+orbit(x,y,yaw+2.55f*f)*(radius*sign*(1.f-.37f*f));
                c.strip(last,q,width*(2.f-1.7f*f),width*(1.83f-1.72f*f),
                        i==1 ? bright : edge,i==n ? fadeOut : edge);
                last=q;
            }
        }
    } else {
        for (int i=0;i<3;++i) {
            const float a=yaw+Tau*float(i)/3.f;
            const P tip=orbit(x,y,a)*radius;
            const P side=orbit(x,y,a+Pi*.5f)*radius;
            for (float sign:{-1.f,1.f}) {
                const P next=orbit(x,y,a+sign*Tau/3.f)*radius;
                c.strip(center+tip,center+between(tip,next,.49f),width,width*.43f,bright,edge);
                c.glow.tri(center+tip,center+tip*.57f,center+tip*.71f+side*(sign*.128f),bright,fadeOut,edge);
            }
        }
    }
}

void staff(Canvas& c,const BladePose& pose,const Player& p) {
    if (p.action==Action::Down) return;
    const auto col=ink(p.element);
    const P tip=pose.tip;
    const bool cast=p.action==Action::Cast, attack=p.action==Action::Attack;
    const float release=cast ? diverCastPhase(p.diver) : diverAttackPhase(p.diver,p.combo);
    const float hold=cast || attack ? smooth(p.phase/release)*(1.f-smooth((p.phase-release)/.23f)) : 0.f;
    const float pulse=.5f+.5f*std::sin(c.now*4.7f);
    const float charge=std::min(1.f,float(p.charge)/3.f);
    const float spark=std::max(hold,pose.power);
    c.light(tip,col.rim,1.63f+1.42f*spark,.19f+.06f*pulse+.16f*charge+.59f*spark);
    c.halo(tip,.21f+.043f*pulse+.13f*spark,plasma(col.rim,1.32f,.52f+.21f*spark));
    c.halo(tip,.071f+.041f*spark,plasma(col.core,3.58f,.79f));
    const float turn=c.now*2.16f+hold*1.04f;
    if (hold>.008f)
        glyph(c,p.element,tip,c.right,c.up,(cast?.98f:.67f)-.31f*hold,turn,.016f+.008f*hold,.71f*hold);
    // One lit satellite for each banked star. The orbit is tilted so the
    // rear stones visibly pass behind the crystal, even in the overview.
    for (int i=0;i<std::min(3,int(p.charge));++i) {
        const float a=turn+Tau*float(i)/3.f;
        const P arm=orbit(c.right,c.up*.58f+c.view*.815f,a);
        const P center=tip+arm*(.398f+.079f*spark);
        crystal(c,center,c.up,.103f,.062f,a,col,.9f);
        c.halo(center,.127f,plasma(col.rim,1.18f,.65f),1.f,6);
    }
    if (p.action==Action::Dash && p.phase<moteBlinkPhase)
        glyph(c,p.element,lift(p.pos),East,North,1.19f-.51f*sat(p.phase/moteBlinkPhase),turn,.031f,.78f);
}

// A bolt is instantaneous. Leave a complete filament on the contact frame,
// then shorten the afterimage from the caster end. A fork shares the parent
// filament's impact and never flashes the staff again.
void ray(Canvas& c,P a,P b,Element school,float width,float gain,float t,U key,bool channel=false) {
    if (gain<.008f || len2(b-a)<.001f) return;
    const auto col=ink(school);
    const P axis=unit(b-a), side=unit(cross3(axis,c.view),c.right), normal=cross3(axis,side);
    const float seed=Tau*noise(key);
    const int n=channel ? (c.reduced?16:28) : (c.reduced?6:12);
    const float l=std::min(mag(b-a)*.23f,1.f);
    const float start=channel ? 0.f : .78f*smooth((t-.29f)/.71f);
    const float spin=seed+6.f*t;
    const float h=channel ? .069f : .021f;
    // Keep the hot spine narrow. Only the cool penumbra fills the beam.
    const Mat core=plasma(col.core,3.67f,gain*.83f), haze=plasma(col.rim,1.43f,gain*.58f);
    const Mat edge=plasma(col.wake,.89f,gain*.45f);
    P last=between(a,b,start);
    P prev[2]{last,last};
    for (int i=1;i<=n;++i) {
        const float u=lerp(start,1.f,float(i)/float(n));
        const float wave=std::sin(u*Pi);
        const P center=between(a,b,u);
        const float w=h*width*(.77f+.35f*wave);
        c.streak(last,center,w*(channel?7.f:5.3f),haze,haze,1.f);
        c.line(last,center,w,core);
        for (int j=0;j<2;++j) {
            const float sign=j ? -1.f : 1.f;
            const float reach=channel ? .69f : .21f*width*l;
            P offset;
            if (school==Element::Fire)
                offset=orbit(side,normal,spin+u*Tau*(channel?2.31f:1.38f))*(reach*wave*sign);
            else if (school==Element::Arc)
                offset=side*(reach*wave*sign*(.37f+.69f*noise(key+47U*U(i)+U(j))));
            else {
                const float fold=1.f-std::abs(2.f*u-1.f);
                offset=side*(reach*sign*fold)+normal*(.36f*reach*wave);
            }
            const P q=center+offset;
            const Mat m=plasma(j?col.rim:col.mote,1.86f,gain*(.33f+.42f*wave));
            c.strip(prev[j],q,w*.45f,w*.63f,i==1?edge:m,m);
            if (school==Element::Arc && i<n && (i+j)%3==0 && !c.reduced) {
                const P tangent=axis+side*(sign*(.33f+t));
                crystal(c,q+offset*t,tangent,.18f*width,.052f*width,spin+float(i),col,gain);
            }
            prev[j]=q;
        }
        last=center;
    }
    if (school==Element::Corruption || channel) {
        const int count=channel ? 3 : 1;
        for (int j=0;j<count;++j) {
            const float u=lerp(start,1.f,(float(j)+.57f)/float(count));
            const P center=between(a,b,u);
            const float r=channel ? .59f+.19f*std::sin(spin+float(j)) : .19f*width*l;
            glyph(c,school,center,side,normal,r,spin+.62f*float(j),h*.71f,gain*.84f);
        }
    }
}

// A dark lens is composited below the bright accretion arcs, so overlapping
// wells keep a violet core without turning the street into white light.
void lens(Canvas& c,P center,float radius,float gain,float turn) {
    if (radius<.018f || gain<.008f) return;
    if (c.smoke) {
        const Mat dark=plasma(pigment(0x140725),.52f,.87f*gain);
        const Mat rim=plasma(pigment(0x431279),.91f,.46f*gain);
        P prev=center+c.right*radius;
        for (int i=1;i<=16;++i) {
            const P q=center+orbit(c.right,c.up,Tau*float(i)/16.f)*radius;
            c.smoke->tri(center,prev,q,dark,rim,rim);
            prev=q;
        }
    }
    glyph(c,Element::Fire,center,c.right,c.up,1.33f*radius,turn,.041f,gain);
    collar(c,center,c.right,c.up*.37f+c.view*.93f,radius*1.62f,-turn,.026f,Gravity,gain);
}

// Six ice branches burst out, a violet spiral winds in, and a three-sided
// solar seal unfolds. Broken arcs mark the spell limit at contact. They
// never enter drawDangerRims or alter a hostile countdown.
void nova(Canvas& c,P center,Element school,float radius,float t,float gain,U key,bool major) {
    if (gain<.008f || radius<.01f) return;
    const auto col=ink(school);
    const float theta=noise(key)*Tau, wave=out(t*1.63f);
    const bool pull=school==Element::Fire, frost=school==Element::Arc;
    const float spin=theta+(pull?-3.62f:frost?.09f:.64f)*out(t);
    const int arms=frost ? 6 : 3;
    const float size=major ? 1.f : .67f;
    const float crest=pull ? 1.f-.7f*out(t) : .48f+.52f*wave;
    const P core=center+Up*(.59f+.46f*wave)*size;
    const Mat edge=plasma(col.rim,1.31f,.69f*gain);
    const Mat clear=plasma(col.wake,.49f,0);
    glyph(c,school,center+Up*.036f,East,North,radius*crest,spin,.032f*size,gain*.83f);
    for (int i=0;i<arms;++i) {
        const float a=theta+Tau*float(i)/float(arms);
        const float span=frost ? .64f : 1.24f;
        c.arc(center,radius-.026f,.031f*size,a-span*.5f,span,edge,c.reduced?4:8,true);
        const P d=radial(a),side=cross3(d,Up);
        if (frost) {
            const float h=(.71f+.48f*noise(key+U(i)))*size*gain;
            const P axis=unit(Up+d*.54f);
            const P root=center+d*(radius*.81f*crest);
            const P head=root+axis*(h*(.43f+.41f*wave));
            crystal(c,head,axis,h,.23f*h,a,col,gain,major);
            if (major && !c.reduced)
                crystal(c,head+side*.26f-axis*(.28f*h),axis+side*.43f,h*.67f,.13f*h,-a,col,gain,true);
            c.streak(head,head-axis*(.63f*h),.18f*gain,edge,clear);
        } else if (pull) {
            const int n=c.reduced ? 6 : 13;
            P q=center+radial(a)*radius;
            for (int j=1;j<=n;++j) {
                const float u=float(j)/float(n);
                const P dir=radial(a-1.61f*u-2.13f*u*wave);
                const P next=between(center,core,u)+dir*(radius*(1.f-u));
                const Mat trail=plasma(j+2<n ? col.rim : col.mote,1.58f,gain*(.23f+.49f*u));
                c.strip(q,next,.032f*size,.036f*size,j==1 ? clear : trail,trail);
                q=next;
            }
        } else {
            const P end=center+radial(spin+Tau*float(i)/3.f)*(radius*crest);
            const float h=size*(1.13f+1.41f*wave);
            c.glow.tri(end-side*.43f*size,end+side*.43f*size,end+Up*h,edge,edge,clear);
            c.streak(end,end+Up*h,.084f*size,plasma(col.core,3.21f,gain),clear);
            crystal(c,end+Up*(h*.61f),Up,.47f*size*gain,.15f*size*gain,a+t*6.f,col,gain,major);
        }
    }
    if (pull) lens(c,core,(.72f-.37f*wave)*size,gain,spin);
    else c.star(core,size*(.93f-.62f*t),col,.67f*gain,spin);
    if (major) c.light(core,col.rim,2.17f+radius*.53f,1.39f*gain);
    if (c.reduced && !major) return;
    Random rand{key};
    const int count=major && !c.reduced ? 20 : 7;
    for (int i=0;i<count;++i) {
        const float u=out((t+.21f)*rand.range(.69f,1.13f));
        const float a=rand.range(0.f,Tau)+(pull?-3.55f*u:.11f*u);
        const P d=radial(a);
        const float h=rand.range(.47f,2.23f)*size;
        const P q=center+d*(radius*rand.range(.34f,.99f)*(pull?1.f-u:u))+Up*(h*4.f*u*(1.f-u)+.11f);
        const P motion=pull ? -d+cross3(d,Up)*.6f : d+Up*(1.f-2.f*u);
        c.streak(q,q-motion*(.26f*size),.032f*size,
                 plasma(i%3 ? col.mote : col.core,2.62f,gain*(1.f-u)),clear);
    }
}

// Values 0..6 are transmitted in EventKind::Spell. Cast and Dash are
// local discriminators only. Pulses update the signature slot directly.
enum class Cue : U { Bolt, Finisher, Fork, Shatter, Pulse, Nova, Freeze, Cast, Blink };
bool plausible(const Event& event) {
    const float limit=sq(float(MapSize));
    return unsigned(event.slot)<MaxPlayers && event.element<=Element::Corruption &&
           lengthSq(event.from)<limit*4.f && lengthSq(event.to)<limit*4.f &&
           lengthSq(event.to-event.from)<=limit;
}

struct Release {
    Cue cue{};
    Element school{};
    int owner{};
    U key{},id{};
    P a{},b{};
    float age{},life{},radius{};
    bool wing{},eclipse{};

    void draw(Canvas& c,float share) const {
        const float t=sat(age/life);
        const auto col=ink(school);
        const float decay=1.f-smooth((t-.19f)/.81f);
        const float f=share*decay;
        const float spin=noise(key)*Tau;
        if (cue==Cue::Blink) {
            // The dash event is sent at takeoff. Do not flash the destination
            // before the body actually crosses its authored blink frame.
            const float travel=moteBlinkPhase*diverDashTime(Diver::Mote);
            const float after=sat((age-travel)/(life-travel));
            const P axis=unit(b-a), side=cross3(axis,Up);
            const P from=a+Up*.89f, to=b+Up*.89f;
            const float open=out(age/travel);
            const float r=.41f+.41f*open;
            glyph(c,school,from,side,Up,r,spin+open,.03f,f);
            c.halo(from,r*.98f,plasma(col.rim,.95f,f),1.27f);
            if (age<travel) return;
            const float collapse=1.f-smooth(after);
            glyph(c,school,to,side,Up,.96f-.43f*after,spin+after*2.f,.034f,f);
            c.halo(to-Up*.54f,.49f*collapse,plasma(col.mote,1.44f,.67f*f),.58f);
            c.light(to,col.rim,2.34f,.79f*f);
            if (len2(to-from)<.025f) return;
            for (int i=0;i<7;++i) {
                const float u=float(i)/6.f;
                const P offset=Up*((u-.5f)*1.53f)+side*(.33f*std::sin(spin+u*Tau));
                const P left=between(from,to,after)+offset*collapse;
                const P end=to+offset*.81f;
                c.streak(end,left,i==3?.091f:.047f,plasma(i==3?col.core:col.rim,2.f,f),
                         plasma(col.wake,1.f,0));
                crystal(c,left,axis,.21f*collapse,.048f,spin+u*Tau,col,.72f*f);
            }
        } else if (cue==Cue::Freeze) {
            const float lock=share*(1.f-smooth((t-.78f)/.22f));
            const float h=(.43f+.57f*out(t*7.f))*lock;
            const int n=c.reduced ? 4 : 6;
            for (int i=0;i<n;++i) {
                const float angle=spin+Tau*float(i)/float(n);
                const P d=radial(angle);
                const float size=h*(.54f+.27f*noise(key+U(i)));
                const P center=b+d*(radius*.87f)+Up*(.64f*size);
                crystal(c,center,Up+d*.19f,size,.174f*size,angle,Frost,lock,true);
            }
            glyph(c,Element::Arc,b,East,North,radius+.41f,spin,.022f,lock);
        } else if (cue==Cue::Cast || cue==Cue::Nova || cue==Cue::Shatter) {
            const bool major=cue==Cue::Cast;
            if (eclipse) {
                // Eclipse pulls from outside the spell. Keep the actual
                // damage perimeter on the original Starfall only.
                for (int i=0;i<8;++i) {
                    const P d=radial(spin+Tau*float(i)/8.f);
                    const P q=b+d*(radius-2.5f*out(t))+Up*.31f;
                    c.streak(q,q+d*.91f+Up*.73f,.053f,plasma(col.mote,2.17f,f),plasma(col.wake,.69f,0));
                }
                return;
            }
            nova(c,b,school,radius,t,f,key,major);
            if (major) {
                const float flash=1.f-smooth(t/.31f);
                const P core=b+Up*.49f;
                c.star(a,.83f,col,flash*.84f,spin);
                // A descending, faceted column lands on the exact target.
                // Keep the diagonal staff lead thin so it cannot read as
                // an additional damaging lane between player and impact.
                c.streak(core,a,.071f,plasma(col.rim,1.57f,flash),plasma(col.core,2.21f,flash*.41f),.29f);
                const P apex=core+Up*(4.61f-1.28f*t);
                c.streak(core,apex,.47f,plasma(col.rim,1.51f,f),plasma(col.wake,.17f,0));
                c.streak(core,apex,.083f,plasma(col.core,3.11f,f),plasma(col.rim,1.f,0));
                if (!c.reduced) for (int i=0;i<5;++i) {
                    const float u=sat(t*2.31f-.13f*float(i));
                    const P d=radial(spin+Tau*float(i)/5.f);
                    const P q=between(apex,core,u)+d*(radius*(.29f+.23f*u));
                    c.streak(q,q+Up*1.02f,.057f,plasma(col.mote,1.72f,(1.f-u)*f),plasma(col.wake,.23f,0));
                    crystal(c,q,-Up,.32f*(1.f-u),.093f,spin+float(i),col,f);
                }
            }
        } else {
            const bool fork=cue==Cue::Fork, heavy=cue==Cue::Finisher;
            const float width=(heavy?1.56f:fork?.71f:1.f)*(wing?.72f:1.f);
            ray(c,a,b,school,width,f,t,key);
            if (!fork && !wing) c.star(a,width*.49f,col,f,spin);
            if (id) {
                if (school==Element::Fire && !wing && !fork) {
                    lens(c,b,.35f*width*(1.f-.71f*t),f,spin-t*5.f);
                    const float distance=(heavy ? 4.25f : 3.25f)*sq(1.f-t);
                    for (int i=0;i<(c.reduced ? 4 : 8);++i) {
                        const P d=radial(spin+Tau*float(i)/(c.reduced ? 4.f : 8.f)-1.38f*t);
                        const P q=b+d*(distance*.76f);
                        c.streak(q,q+d*(distance*.24f)+cross3(d,Up)*.47f,.041f,
                                 plasma(col.rim,1.93f,f),plasma(col.wake,.79f,0));
                    }
                } else glyph(c,school,b,c.right,c.up,(.29f+.24f*out(t))*width,spin+t,.021f,f);
                c.halo(b,.32f*width,plasma(col.rim,1.26f,f));
                if (!fork && !wing) c.light(b,col.rim,width*2.17f,.81f*f);
            } else c.halo(b,.111f*width,plasma(col.rim,1.14f,f*.73f));
        }
    }
};

struct Spells {
    // A Starfall into a frozen crowd can shatter many bodies on one tick.
    // Reserve room for the staff, movement and floor footprint independently.
    Pool<Release,MaxPlayers*4> primary;
    Pool<Release,MaxPlayers*2> area;
    Pool<Release,20> contacts;
    Pool<Release,20> ice;

    void advance(const State& frame,float dt) {
        auto move=[dt](Release& r) { r.age+=dt; return r.age<r.life; };
        primary.step(move); area.step(move); contacts.step(move);
        ice.step([&](Release& r) {
            if (!move(r)) return false;
            for (int i=0;i<frame.enemyCount;++i) {
                const auto& e=frame.enemies[i];
                if (e.id!=r.id) continue;
                if (e.hp<=0.f || e.action==EnemyAction::Dead) return false;
                r.b=lift(e.pos);
                return true;
            }
            return false;
        });
    }
    void thaw(U id) {
        if (ice.count) ice.step([id](const Release& r) { return r.id!=id; });
    }

    float begin(const Event& e,const Player& p,const Enemy* body,float height,U key,float seconds) {
        Release r{};
        r.owner=e.slot; r.id=e.id; r.key=key; r.school=e.element;
        r.a=lift(e.from); r.b=lift(e.to);
        if (e.kind==EventKind::Dash) {
            r.cue=Cue::Blink; r.life=.36f; area.add()=r;
            return .09f;
        }
        if (e.kind==EventKind::Cast) {
            if (!(e.value>0.f && e.value<=float(MapSize))) return 0.f;
            r.cue=Cue::Cast; r.life=.65f; r.radius=e.value;
            r.a=emitter(p,e.from,seconds,true);
            area.add()=r;
            return .51f;
        }
        r.cue=Cue(U(e.value));
        switch (r.cue) {
            case Cue::Bolt: case Cue::Finisher:
                r.a=emitter(p,e.from,seconds,false);
                r.b.y=height;
                r.life=r.cue==Cue::Finisher ? .36f : .255f;
                if (p.alternate) for (const auto& shot:primary)
                    if (shot.owner==r.owner && shot.age==0.f) r.wing=true;
                // A point-blank obstruction can be inside the staff.
                if (!e.id && dot3(r.b-r.a,lift(e.to-e.from,0.f))<=0.f) r.b=r.a;
                primary.add()=r;
                return r.cue==Cue::Finisher ? .237f : .119f;
            case Cue::Fork:
                r.a.y=.89f; r.b.y=height; r.life=.237f;
                for (const auto& shot:primary)
                    if (shot.owner==r.owner && shot.age==0.f && len2(lift(e.from)-P{shot.b.x,Ground,shot.b.z})<.01f)
                        r.a=shot.b;
                contacts.add()=r;
                break;
            case Cue::Shatter:
                thaw(e.id);
                r.radius=2.4f; r.life=.41f; contacts.add()=r;
                return .24f;
            case Cue::Nova:
                r.radius=p.action==Action::Attack && installed(p,Mutation::Satellite) ? 2.65f : 2.15f;
                if (installed(p,Mutation::Eclipse)) for (const auto& cast:area)
                    if (cast.owner==r.owner && cast.cue==Cue::Cast && cast.age==0.f && len2(cast.b-r.b)<.01f) {
                        r.radius=cast.radius+2.5f;
                        r.eclipse=true;
                    }
                r.life=.42f; contacts.add()=r;
                break;
            case Cue::Freeze:
                if (body && body->hp>0.f && body->action!=EnemyAction::Dead) {
                    thaw(e.id);
                    r.radius=std::clamp(body->radius,.39f,1.48f);
                    r.life=.95f; ice.add()=r;
                }
                break;
            default: break;
        }
        return 0.f;
    }

    static P emitter(const Player& p,Vec2 from,float seconds,bool cast) {
        if (!p.active || p.diver!=Diver::Mote || p.action==Action::Down)
            return lift(from,1.21f);
        // A coalesced snapshot can be past the release, or already in
        // recovery. Sample the staff at launch and restore the event root.
        Player sample=p;
        sample.pos=from;
        sample.action=cast ? Action::Cast : Action::Attack;
        const float phase=cast ? diverCastPhase(p.diver) : diverAttackPhase(p.diver,p.combo);
        return heroBlade(sample,seconds,phase).tip;
    }
};

// Only the last confirmed pulse carries the damaging lane. Replacing its
// endpoints instead of accumulating five strokes also makes a sharply turned
// beam readable through walls, against which the simulation clips every tick.
void channel(Canvas& c,bool radial,Element school,P source,P target,P staffTip,float radius,
             float age,float sincePulse,U key) {
    const auto col=ink(school);
    const float fresh=1.f-smooth(sincePulse/.102f);
    const float gain=1.f-smooth((sincePulse-.106f)/.34f);
    const float spin=Tau*noise(key)+age*4.36f;
    const float wave=.56f+.44f*fresh;
    if (gain<.007f) return;
    const P post{source.x,1.06f,source.z};
    c.star(staffTip,.62f+.39f*wave,col,.77f*gain,spin*.37f);
    c.light(staffTip,col.rim,3.48f,gain*(.88f+.76f*wave));
    if (radial) {
        nova(c,source,school,radius,sat(age/.85f),gain*(.63f+.34f*wave),key,true);
        const P crown=post+Up*(1.73f+.41f*wave);
        c.streak(staffTip,crown,.117f,plasma(col.core,2.24f,gain),plasma(col.rim,.91f,.33f*gain));
        glyph(c,school,crown,East,North,1.69f+.37f*wave,spin,.048f,gain);
        for (int i=0;i<6;++i) {
            const float a=spin+Tau*float(i)/6.f;
            const P arm=orbit(East,North,a);
            const P stone=crown+arm*1.44f+Up*(.22f*std::sin(2.f*a));
            crystal(c,stone,Up+arm*.49f,.41f*gain,.16f*gain,a,col,gain,true);
            const float r=radius*(.71f+.29f*(1.f-fresh));
            c.arc(source+Up*.09f,r,.051f,a,.75f,plasma(col.mote,1.62f,wave*gain),6,true);
        }
        return;
    }
    const P axis=unit(target-source);
    const P side=cross3(axis,Up);
    const P end{target.x,1.06f,target.z};
    if (len2(target-source)<.0001f || dot3(end-staffTip,axis)<=0.f) return;
    ray(c,staffTip,end,school,1.f+.33f*wave,gain,age,key,true);
    const float width=moteBeamWidth;
    glyph(c,school,staffTip,side,Up,.69f+.21f*wave,spin,.031f,gain);
    glyph(c,school,end,side,Up,width,spin*.73f,.036f,gain);
    if (school==Element::Fire) lens(c,end,.49f*gain,gain,spin);
    else c.star(end,1.27f,col,wave*gain,spin);
    c.light(end,col.rim,3.85f,(1.11f+wave)*gain);
    for (float sign:{-1.f,1.f}) {
        const P dir=side*(width*sign);
        const P start=source+dir, stop=target+dir;
        const int n=c.reduced ? 5 : 9;
        for (int i=0;i<n;++i) {
            const float t=float(i)/float(n), u=(float(i)+.72f)/float(n);
            const P p=between(start,stop,t), q=between(start,stop,u);
            c.streak(q,p,.041f,plasma(col.rim,1.91f,gain*.74f),plasma(col.wake,.61f,.19f*gain));
            if (i%2 || c.reduced) continue;
            const float h=.35f+.47f*sq(std::sin(spin+float(i)*1.73f));
            crystal(c,q+Up*h,axis+Up*(sign*.37f),.31f*gain,.093f*gain,spin+float(i),col,gain,true);
        }
    }
}
} // namespace mote

// Salvage is credited immediately by the host. This short flight is a
// receipt, so it never occupies a pickup, collision or camera-kick slot.
struct Salvage {
    static constexpr int maxRolls=bossLoot(lastDifficulty,~0u);
    static constexpr int capacity=MaxPlayers*maxGuardians*maxRolls;
    int owner{};
    Diver diver{};
    Rarity grade{};
    U key{};
    P source{},target{},side{};
    bool tracking{};
    float age{},travel{};

    void begin(const Event& e,const Player& player,U seed,int index) {
        owner=e.slot; diver=player.diver; key=seed;
        grade=itemSpec(ItemId(int(e.value))).rarity;
        source=lift(e.from,.62f);
        target=lift(e.to,1.04f);
        // One guardian can award seven items to each seat. Alternate banks
        // and stagger releases so each piece can be seen leaving the wreck.
        const float bank=(index%2 ? -1.f : 1.f)*(noise(e.id+U(owner)*61U)>.5f ? 1.f : -1.f);
        side=unit(cross3(target-source,Up),East)*(bank*(1.f-.21f*float(index/2)));
        age=-.044f*float(index);
        travel=.41f+std::min(.33f,mag(target-source)*.026f);
        tracking=player.active && player.action!=Action::Down && lengthSq(player.pos-e.to)<sq(2.f);
    }
    bool advance(const State& frame,float dt) {
        age+=dt;
        if (age>=travel+.19f) return false;
        if (tracking) {
            const auto& p=frame.players[owner];
            const P next=lift(p.pos,1.04f);
            tracking=p.active && p.diver==diver && p.action!=Action::Down &&
                     len2(next-target)<sq(diverDashDistance(diver)+1.f);
            if (tracking) target=next;
        }
        return true;
    }
    void draw(Canvas& c,float share,int count) const {
        if (age<0.f) return;
        const bool trail=!c.reduced && count<=6;
        constexpr Palette cyan{pigment(0xeaffff),pigment(0x41eaff),pigment(0x177cda),pigment(0x79ffdf)};
        constexpr Palette violet{pigment(0xffefff),pigment(0xcb79ff),pigment(0x7934ed),pigment(0xff91ed)};
        constexpr Palette amber{pigment(0xffffcc),pigment(0xffb431),pigment(0xf05f09),pigment(0xffe79b)};
        const auto col=grade==Rarity::Relic ? amber : grade==Rarity::Rare ? violet : cyan;
        const float rank=float(grade), turn=Tau*noise(key), u=sat(age/travel);
        const float scale=.91f+.19f*rank;
        const float capture=sat((age-travel)/.19f);
        const float f=share*(1.f-smooth(capture));
        const P delta=target-source;
        const float distance=mag(delta);
        const float rise=1.21f+std::min(1.f,distance*.136f);
        const float curl=.49f+std::min(1.31f,distance*.17f);
        auto flight=[&](float t) {
            // Spring free vertically, then accelerate along a banked curve.
            const float liftOff=4.f*t*(1.f-t);
            return source+delta*sq(t)+Up*(rise*liftOff)+side*(curl*liftOff);
        };
        const P head=flight(u);
        const float spin=turn+age*6.42f;
        if (count>MaxPlayers*maxRolls) {
            // Several guardians can go down in the same tick. Keep every
            // path and colour visible without stacking their full halos.
            mote::crystal(c,head,Up,.19f*scale,.116f*scale,spin,col,f);
            c.streak(head,flight(std::max(0.f,u-.12f)),.048f*scale,
                     plasma(col.rim,2.63f,f),plasma(col.wake,.78f,0));
            return;
        }
        if (u<1.f) {
            const int n=c.reduced || !trail ? 4 : 9;
            P prev=head;
            for (int i=1;i<=n;++i) {
                const float s=float(i)/float(n);
                const P q=flight(std::max(0.f,u-s*.25f));
                const float w=.044f*scale*(1.07f-s);
                c.streak(prev,q,w*2.13f,plasma(col.rim,1.79f,f*(1.f-s)),
                         plasma(col.wake,1.14f,f*(1.f-s)),.81f);
                c.line(prev,q,w*.41f,plasma(col.core,2.41f,f*(1.f-s)));
                prev=q;
            }
            mote::crystal(c,head,Up,.19f*scale,.116f*scale,spin,col,f,trail);
            for (int j=0;j<int(grade);++j) {
                const P d=mote::orbit(c.right,c.up,spin+Pi*float(j));
                mote::crystal(c,head+d*.28f,d,.094f,.048f,spin,col,f);
            }
            c.halo(head,.42f*scale,plasma(col.rim,1.41f,.69f*f));
        } else {
            c.star(target,.56f*scale,col,f*.87f,spin);
            const float r=.27f+.44f*out(capture);
            for (int i=0;i<4;++i) {
                const P d=mote::orbit(c.right,c.up,turn+Pi*.5f*float(i));
                c.streak(target+d*r,target+d*(r+.28f),.033f,plasma(col.mote,2.1f,f),plasma(col.rim,.73f,0));
            }
        }
        if (trail) c.light(head,col.rim,1.39f*scale,.59f*scale*f);
    }
};
