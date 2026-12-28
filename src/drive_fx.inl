// Included in fx_detail. The simulation has already resolved each contact.
// The street stays clear between strokes, including during a four-way release.
namespace drive {
constexpr Palette Hail{
    pigment(0xfffbd9),pigment(0xffce58),pigment(0xe79531),pigment(0x9feaff)
};
constexpr Palette Glass{
    pigment(0xfffafd),pigment(0x94ecff),pigment(0x607bff),pigment(0xff83dc)
};
constexpr Palette Fang{
    pigment(0xffe9ea),pigment(0xff55b5),pigment(0xaf36c9),pigment(0xffca75)
};
constexpr Palette Sink{
    pigment(0xe3e7ff),pigment(0xa184ff),pigment(0x514bff),pigment(0x56e8fa)
};
constexpr Palette ink(Drive d) {
    switch (d) {
        case Drive::Wire: return Arc;
        case Drive::Mortar: return Hail;
        case Drive::Graft: return Mend;
        case Drive::Lens: return Glass;
        case Drive::Hunter: return Fang;
        case Drive::Vortex: return Sink;
        default: return Guard;
    }
}

// Short ivory skirts, dark gaps and a blue contact shoe at each clipped
// endpoint. Keep their silhouette broad even looking along the dash.
P insulator(Canvas& c,P foot,float gain) {
    const Mat ivory=plasma(pigment(0xffedbe),1.68f,gain);
    const Mat edge=plasma(pigment(0xfffbe2),2.17f,gain);
    const Mat bevel=plasma(pigment(0x89adcb),1.19f,gain);
    const Mat blue=plasma(Arc.rim,1.58f,gain);
    const P pin=foot+Up*.78f;
    c.strip(foot,foot+Up*.17f,.181f,.11f,blue,bevel);
    c.line(foot+Up*.17f,pin,.046f,plasma(Arc.wake,.98f,gain));
    for (float y:{.24f,.44f,.64f}) {
        const P lip=foot+Up*y,top=lip+Up*.124f;
        const P wide=c.right*.164f, narrow=c.right*.087f;
        c.glow.quad(lip-wide,top-narrow,top+narrow,lip+wide,ivory,edge,ivory,bevel);
        c.glow.tri(lip-wide,lip+wide,lip-Up*.043f,bevel,bevel,blue);
    }
    c.strip(pin+Up*.061f,pin+Up*.15f,.113f,.084f,edge,ivory);
    c.halo(pin,.17f,blue,.62f,6);
    return pin;
}

struct Fence {
    P from,to;
    int owner{};
    double age{},tripped{-1.};
    float contact{};

    // Count the placement tick. Allow for round-off at 50 and 60 Hz.
    bool active() const { return age+1.e-7<1.2; }

    // Only a confirmed trip bends the wire. The host sends a 24-point
    // Arc chain from the closest point on this diver's line to the victim.
    // Leave room for independent 1/128 m quantization of all three points.
    void trip(const Event& e) {
        if (e.slot!=owner || e.element!=Element::Arc || e.value!=24.f || !e.id) return;
        const P span=to-from;
        const float u=sat(dot3(lift(e.to)-from,span)/std::max(.0001f,len2(span)));
        if (len2(lift(e.from)-between(from,to,u))<sq(.035f)) {
            contact=u;
            tripped=age;
        }
    }

    void draw(Canvas& c,float share) const {
        // No idle forks or traveling zigzag. The single filament kinks
        // around the reported trip, then pulls straight in one stroke.
        const float t=float(age/1.2), gain=share*(1.f-.32f*smooth((t-.85f)/.15f));
        const P a=insulator(c,from,gain),b=insulator(c,to,gain);
        const float tension=1.f-smooth(float(age-tripped)/.18f);
        const P bend=unit(cross3(b-a,c.view),c.up)*std::min(.155f,mag(b-a)*.09f);
        const Mat haze=plasma(Arc.wake,1.26f,gain*.79f);
        const Mat live=plasma(Arc.rim,2.49f,gain);
        P prev=a;
        // A few intermediate points keep the mask local when the diver
        // crosses a resting wire. Double the sampling only during a trip.
        const int steps=tension>0.f?12:6;
        for (int i=1;i<=steps;++i) {
            const float u=float(i)/float(steps);
            const float snap=tension*(1.f-smooth(std::abs(u-contact)*2.13f));
            const float offset=i==steps?0.f:(i%2?1.f:-.61f)*snap;
            const P next=between(a,b,u)+bend*offset;
            const Mat core=snap>.01f?plasma(mix(Arc.rim,Arc.core,snap),2.49f,gain):live;
            c.streak(prev,next,.093f,haze,haze,1.f);
            c.line(prev,next,.028f,core);
            prev=next;
        }
        c.light(between(a,b,.5f),Arc.rim,2.56f,gain*(.46f+.34f*sq(1.f-t)+.23f*tension));
    }
};

// The trailing ends of three falling rods burn away into the street.
// Skip sectors of the shock front so it never reads as a countdown dial.
void mortar(Canvas& c,P from,P foot,float t,float gain,U key) {
    constexpr float radius=2.5f;
    const P d=unit(foot-from), side=cross3(d,Up);
    const float flash=1.f-smooth(t/.57f), front=out(t*2.8f);
    const Mat hot=plasma(Hail.core,3.24f,gain), cold=plasma(Hail.wake,.74f,0.f);
    if (flash>.002f) {
        for (int i=-1;i<=1;++i) {
            const P p=foot+side*(float(i)*.46f)-d*(i==0?0.f:.19f);
            const P tail=p+(Up*(i==0?5.29f:4.08f)-d*1.53f)*(.72f+.28f*flash);
            const P knee=between(p,tail,.59f);
            const Mat line=plasma(i==0?Hail.core:Hail.rim,2.76f,flash*gain);
            // Leave some heat above a Warden or Brute's shoulder, even
            // when its body hides the ground contact and the first sparks.
            c.streak(p,knee,i==0?.17f:.094f,line,line,.55f);
            c.strip(p,knee,.028f,.034f,line,line);
            c.streak(knee,tail,.11f,line,cold);
            c.strip(knee,tail,.034f,.006f,line,cold);
        }
        c.halo(foot+Up*.27f,.63f,plasma(Hail.rim,2.19f,flash*gain),.69f);
    }
    const float a0=std::atan2(d.z,d.x);
    Random rnd{key};
    for (int i=0;i<7;++i) {
        const float a=a0+Tau*float(i)/7.f+rnd.range(-.19f,.19f);
        const P dir=radial(a), across=cross3(dir,Up);
        const P lip=foot+dir*radius;
        const Mat edge=plasma(Hail.rim,2.06f,gain*(1.f-.47f*front));
        const P notch=lip-dir*rnd.range(.19f,.39f)+across*.13f;
        c.glow.tri(lip,notch,notch-dir*.11f-across*.08f,edge,hot,cold);
        const float r=lerp(.35f,rnd.range(1.86f,2.32f),front), span=rnd.range(.24f,.69f);
        const P tip=foot+dir*r;
        const P left=foot+radial(a-span*.42f)*(r-.13f);
        const P right=foot+radial(a+span*.58f)*(r-.21f);
        c.strip(tip,left,.042f,.009f,edge,cold);
        c.strip(tip,right,.042f,.007f,edge,cold);
        for (int j=0;j<3;++j) {
            const float speed=rnd.range(1.13f,2.32f);
            const P drift=dir*speed+across*rnd.range(-.54f,.54f);
            const float h=rnd.range(.46f,1.84f), u=sat(t*rnd.range(1.f,1.41f));
            if (u>=1.f) continue;
            // Fast initial throw, then drag. Use the derivative for the tail
            // so the fan turns down as gravity catches up with the fragments.
            const P p=foot+drift*(u*(1.83f-.83f*u))+Up*(4.f*h*u*(1.f-u));
            const P v=drift*(1.83f-1.66f*u)+Up*(4.f*h*(1.f-2.f*u));
            const Mat coal=plasma(j?Hail.rim:Hail.mote,2.62f,gain*(1.f-smooth((u-.67f)/.33f)));
            const P tail=p-v*std::min(.14f,u);
            c.streak(p,tail,j?.064f:.044f,coal,cold);
            if (j==1) c.glow.tri(p+across*.048f,p-across*.048f,tail,coal,coal,cold);
        }
    }
    c.light(foot+Up*(.36f+.49f*flash),Hail.rim,3.1f,gain*(.58f+.74f*flash));
}

// A double return line carries a pulse from the drained body to the caster.
// The four low intake notches describe reach, never extra hits.
void graft(Canvas& c,P source,P foot,float t,float gain) {
    const P heart=foot+Up*1.04f, side=unit(cross3(heart-source,Up),c.right);
    const float pulse=smooth(t/.69f), tail=smooth((t-.32f)/.54f);
    const auto vein=[&](float u,float s) {
        const float h=4.f*u*(1.f-u);
        return between(source,heart,u)+(Up*(.88f+s*.14f*std::sin(Tau*u))+
            side*(s*.21f*std::cos(Tau*u)+.19f))*h;
    };
    for (float sign:{-1.f,1.f}) {
        P prev=vein(tail,sign);
        for (int i=1;i<=15;++i) {
            const float u=lerp(tail,1.f,float(i)/15.f);
            const float near=1.f-smooth(std::abs(u-pulse)*4.6f);
            const P p=vein(u,sign);
            const Mat m=plasma(mix(Mend.wake,Mend.core,near),1.72f,gain*(.68f+.32f*near));
            c.strip(prev,p,.018f+.023f*near,.021f+.026f*near,m,m);
            prev=p;
        }
        c.halo(vein(pulse,sign),.18f,plasma(Mend.rim,2.38f,gain),1.16f,7);
    }
    const float beat=smooth((t-.32f)/.31f);
    if (beat>0.f) {
        // Echo the pump on the hatch. A plain green cross reads as a pickup.
        const P mark=heart+Up*(.98f+.72f*beat);
        const float size=.24f+.16f*beat;
        blacksite::emblem({c.glow,mark,c.right*size,c.up*size},Drive::Graft,
                          plasma(Mend.rim,2.38f,gain*beat));
    }
    if (beat<1.f) for (int i=0;i<4;++i) {
        const P d=radial(.35f+float(i)*Pi*.5f), wing=cross3(d,Up);
        const P tip=foot+d*(4.66f-2.21f*pulse)+Up*(.36f*pulse);
        for (float s:{-1.f,1.f}) {
            const P end=foot+d*4.99f+wing*(s*.16f);
            c.strip(tip,end,.027f,.009f,plasma(Mend.rim,1.48f,.67f*gain*(1.f-beat)),plasma(Mend.wake,.73f,0));
        }
    }
    c.light(vein(pulse,0.f),Mend.rim,2.17f,gain*(.71f+.32f*beat));
}

// Three spectral paths split at the intercepted bolt. A target recombines
// the rays. A blind deflection fans out and never marks an imaginary victim.
void prism(Canvas& c,P bolt,P target,float height,bool hit,float t,float gain) {
    bolt.y=.77f;
    target.y=hit?height:bolt.y;
    const P side=unit(cross3(target-bolt,c.view),c.right);
    const float spread=std::min(1.f,mag(target-bolt)*.73f);
    const float radius=.33f+.32f*out(t);
    for (int i=0;i<3;++i) {
        const float a=.5f*Pi+Tau*float(i)/3.f-.31f+t*.69f;
        const auto rim=[&](float angle) {
            return bolt+(c.right*std::cos(angle)+c.up*std::sin(angle))*radius;
        };
        const P l=rim(a), r=rim(a+Tau/3.f);
        const Color channel=i==0?Glass.rim:i==1?Glass.mote:Glass.wake;
        const Mat ink=plasma(channel,2.62f,gain);
        c.glow.tri(l,r,bolt,plasma(channel,1.07f,gain*.52f),plasma(channel,.6f,0),plasma(channel,.6f,0));
        c.strip(l,r,.046f,.013f,plasma(Glass.core,2.52f,gain),ink);
        const P split=between(bolt,target,.37f)+side*(float(i-1)*(.12f+.19f*out(t))*spread);
        const P end=hit ? target : target+side*(float(i-1)*.58f*spread);
        const Mat fade=plasma(channel,1.33f,0);
        c.strip(bolt,split,.017f,.028f,ink,ink);
        c.strip(split,end,.028f,.012f,ink,hit?plasma(Glass.core,2.18f,gain):fade);
        const float f=out(t*1.58f);
        const P head=f<.37f ? between(bolt,split,f/.37f) : between(split,end,(f-.37f)/.63f);
        c.halo(head,.106f,plasma(channel,2.33f,gain*(hit?1.f:1.f-f)),.85f,6);
    }
    c.halo(bolt,.26f,plasma(Glass.rim,1.77f,gain));
    c.light(bolt,Glass.rim,1.83f,.91f*gain);
}

// Five fletchings chase the hooked head. Both jaws are already on the
// victim at contact, so the curved afterimage never promises a later hit.
void hunt(Canvas& c,P kill,P prey,float t,float gain) {
    kill.y=.84f;
    const P axis=unit(prey-kill), side=unit(cross3(axis,c.view),c.up);
    const P forward=unit(cross3(c.view,side),c.right);
    const float bend=std::clamp(mag(prey-kill)*.19f,.41f,1.27f);
    const auto track=[&](float u) {
        return between(kill,prey,u)+side*(bend*std::sin(Pi*u)*(.66f+1.12f*(.5f-u)))+
               Up*(1.45f*u*(1.f-u));
    };
    const Mat pink=plasma(Fang.rim,2.31f,gain), pearl=plasma(Fang.core,2.63f,gain);
    const Mat tail=plasma(Fang.wake,1.11f,0);
    const float head=out(1.82f*t), start=smooth((t-.20f)/.65f);
    P prev=track(start);
    for (int i=1;i<=18;++i) {
        const float u=lerp(start,1.f,float(i)/18.f);
        const float light=1.f-smooth(std::abs(u-head)*3.7f);
        const P p=track(u);
        const Mat edge=plasma(mix(Fang.wake,Fang.rim,light),2.09f,gain*(.48f+.5f*light));
        c.strip(prev,p,.019f+.039f*light,.019f+.041f*light,edge,edge);
        prev=p;
    }
    for (int i=0;i<5;++i) {
        const float u=head-.082f*float(i);
        if (u<=start) continue;
        const P p=track(u), dir=unit(p-track(u-.018f),forward);
        const P wing=unit(cross3(dir,c.view),side);
        const float size=.23f-.027f*float(i);
        for (float s:{-1.f,1.f}) {
            const P barb=p+(wing*s-dir*1.42f)*size;
            c.glow.tri(p,barb,p-dir*size,pink,i?pink:pearl,tail);
        }
    }
    const float close=1.f-out(t*1.81f);
    for (float s:{-1.f,1.f}) {
        const P jaw=prey+side*(s*(.46f+.45f*close));
        const P fang=prey+forward*.34f+side*(s*.19f);
        c.strip(jaw,fang,.079f,.009f,pink,pearl);
        c.streak(jaw,jaw-forward*(.41f+.47f*close),.103f,plasma(Fang.mote,2.24f,gain),tail);
    }
    c.halo(track(head),.21f,pearl,.74f,7);
    c.light(track(head),Fang.rim,1.98f,.93f*gain);
}

// A three-bladed intake, cut from broad curved vanes. Their leading edges
// lift off the road and tuck down together. The outer toes stay at 4.5 m.
void vortex(Canvas& c,P from,P foot,float t,float gain) {
    constexpr float radius=4.5f;
    const P axis=unit(foot-from);
    const float phase=std::atan2(axis.z,axis.x), pull=smooth(t/.63f);
    const float descent=1.f-smooth((t-.31f)/.32f);
    const Mat clear=plasma(Sink.wake,.63f,0);
    for (int i=0;i<3;++i) {
        const float a=phase+Tau*float(i)/3.f;
        for (int j=0;j<2;++j) {
            const float theta=a+float(j)*.34f;
            const P tip=foot+radial(theta)*radius;
            const P knee=foot+radial(theta+.11f)*4.07f;
            c.strip(tip,knee,.013f,.054f,plasma(Sink.mote,1.61f,gain),plasma(Sink.rim,2.12f,gain));
            c.strip(knee,foot+radial(theta+.13f)*3.8f,.054f,.007f,plasma(Sink.rim,2.12f,gain),clear);
        }
        P edge{},inset{};
        Mat prev=clear;
        for (int k=0;k<=15;++k) {
            const float f=float(k)/15.f;
            const float u=lerp(.81f*smooth((t-.28f)/.61f),.41f+.59f*pull,f);
            const P d=radial(a+.25f+u*2.02f);
            const float lift=std::sin(Pi*f)*descent;
            const P p=foot+d*(4.36f-4.12f*u)+Up*(.055f+.89f*lift*pull);
            const P q=p+(Up*.21f-d*.48f)*std::sin(Pi*f);
            const Mat m=plasma(mix(Sink.rim,Sink.mote,sq(f)),1.91f,gain*(.3f+.7f*f));
            if (k) {
                c.glow.quad(edge,inset,q,p,prev,clear,clear,m);
                c.strip(edge,p,.017f+.023f*f,.019f+.023f*f,prev,m);
            }
            edge=p; inset=q; prev=m;
        }
        const P chip=foot+radial(a+1.83f*pull)*(3.21f-2.9f*pull)+Up*(1.13f*4.f*pull*(1.f-pull));
        c.streak(chip,chip+radial(a+1.49f*pull)*.63f+Up*.32f,.11f,plasma(Sink.core,2.32f,gain),clear);
    }
    const P core=foot+Up*(.17f+.65f*descent);
    c.halo(core,.39f+.36f*pull,plasma(Sink.wake,1.65f,gain),.52f);
    c.halo(core,.14f,plasma(Sink.core,2.44f,gain),.77f,7);
    c.light(core,Sink.rim,2.86f,gain*(.73f+.39f*pull));
}

void transfer(Canvas& c,P from,P to,Drive drive,bool won,float t,float gain) {
    const Palette col=ink(drive);
    const P station=won?from:to;
    const float flight=smooth(t/(won?.63f:.51f));
    // On entry, four corner clamps snap shut. On extraction they spring
    // apart and send the drive above the operator's head, clear of the rig.
    const float spread=won ? out(t*2.1f) : 1.f-smooth(t/.58f);
    const Mat live=plasma(col.rim,2.12f,gain), hot=plasma(col.core,2.48f,gain);
    const Mat dark=plasma(col.wake,.69f,0);
    for (int i=0;i<4;++i) {
        const P d=radial(Pi*.25f+Pi*.5f*float(i)), side=cross3(d,Up);
        const P p=station+d*(1.06f+1.12f*spread);
        for (float s:{-1.f,1.f}) {
            const P wing=p+(side*s-d)*.38f;
            c.strip(p,wing,.053f,.025f,hot,live);
            c.streak(wing,wing+Up*(.29f+.87f*(1.f-spread)),.116f,live,dark);
        }
    }
    const auto path=[&](float u) {
        return between(from,to,u)+Up*(lerp(won?1.94f:1.13f,won?2.63f:2.31f,u)+
                                     (won?4.33f:1.87f)*u*(1.f-u));
    };
    const P chip=path(flight);
    const float size=won?.29f:.21f;
    const float trail=1.f-smooth((t-(won?.57f:.46f))/.24f);
    for (float sign:{-1.f,1.f}) {
        const P offset=c.right*(sign*size*.87f);
        for (int i=0;i<6;++i) {
            const float f=float(i)/6.f;
            const float u=flight-.41f*f;
            if (u<=0.f || trail<=0.f) break;
            c.strip(path(u)+offset,path(std::max(0.f,u-.049f))+offset,.03f,.017f,
                    plasma(col.rim,1.68f,gain*(1.f-f)*trail),dark);
        }
        for (float s:{-1.f,1.f}) {
            const P x=c.right*(sign*size*1.49f), y=c.up*(s*size*1.49f);
            const P corner=chip+x+y;
            c.strip(corner,corner-x*.69f,.034f,.016f,live,live);
            c.strip(corner,corner-y*.69f,.034f,.016f,live,live);
        }
    }
    // Use the actual hatch engraving, turned face-on to travel with the chip.
    const float scale=size*1.26f;
    blacksite::emblem({c.glow,chip,c.right*scale,c.up*scale},drive,hot);
    c.halo(chip,size*2.57f,plasma(col.rim,.86f,gain*.48f));
    if (won) {
        const float f=out((t-.53f)/.47f);
        for (int i=0;i<9;++i) {
            const float a=Tau*float(i)/9.f;
            const P v=c.right*std::cos(a)+c.up*std::sin(a);
            const P p=chip+v*(.61f+f*(i%2?.61f:1.07f));
            c.streak(p,p-v*(.49f*f),.054f,i%2?hot:live,dark);
        }
    }
    c.light(chip-Up*.62f,col.rim,2.89f,(won?1.24f:.89f)*gain);
}
} // namespace drive
