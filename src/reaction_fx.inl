// Included in fx_detail. Snapshot cues never depend on a Trigger arriving.
// The timed releases below store their own origins, independent of roster churn.
constexpr Palette Guard{
    pigment(0xfaffef),pigment(0x5cffe2),pigment(0x1588df),pigment(0xffc066)
};
constexpr Palette StaticBolt{
    pigment(0xffefc1),pigment(0xd081ff),pigment(0x9228ff),pigment(0xff6250)
};
Palette hostileBolt(Element elem) {
    return elem==Element::Fire ? Lane : elem==Element::Arc ? StaticBolt : Bile;
}
constexpr Palette Optic{
    pigment(0xfff9ce),pigment(0xffce49),pigment(0xff653e),pigment(0xff8655)
};
constexpr Color curseInk(Affix affix) {
    switch (affix) {
        case Affix::Snare: return pigment(0x5ce5fc);
        case Affix::Siphon: return pigment(0xb3ef5a);
        case Affix::Static: return pigment(0xca80ff);
        case Affix::Rupture: return pigment(0xff6553);
        default: return WHITE;
    }
}

// A planted coil, three pairs of bayonet contacts and empty floor between.
// Charge travels OUT to the contacts. The hostile clock always runs inward.
void mine(Canvas& c, const Hazard& h, bool crowded) {
    const float r=h.radius, f=sat(h.phase), charge=.31f+.69f*f;
    const P foot=lift(h.pos), core=foot+Up*.14f;
    const float spin=Tau*noise(h.id);
    const Mat live=plasma(Arc.rim,1.62f,.45f+.48f*f);
    const Mat hot=plasma(Arc.core,2.46f,charge);
    const Mat casing(pigment(0x233856),.08f,Surface::Metal);
    if (!crowded) {
        c.opaque.tube(foot,core,.25f,.18f,casing,6);
        c.halo(core+Up*.05f,.52f,plasma(Arc.rim,1.61f,charge),.72f);
        c.light(core,Arc.rim,1.4f+r*.31f,.32f+.59f*f);
    }
    c.halo(core+Up*.06f,.18f,hot,1.f,6);
    for (int i=0;i<6;++i) {
        const float angle=spin+Tau*float(i)/6.f;
        const P d=radial(angle), tangent=cross3(d,Up), tip=foot+d*r;
        c.arc(foot,r-.025f,.025f,angle-.36f,.72f,live,crowded?3:6);
        c.glow.tri(tip,tip-d*.29f+tangent*.091f,tip-d*.29f-tangent*.091f,hot,live,live);
        if (i%2 || crowded) continue;
        c.opaque.obox(foot+Up*.07f+d*.30f,d*.15f,Up*.053f,tangent*.066f,casing);
        const P node=foot+d*(r*(.2f+.65f*f))+Up*.04f;
        c.streak(node,node-d*(.31f+f*.61f),.052f,hot,plasma(Arc.rim,1.f,0));
        if (f>.69f) c.groundArc(foot+d*.35f,node,.52f*smooth((f-.69f)/.31f),h.id+U(i),false);
    }
}

constexpr Palette RimeShell{
    pigment(0xfff6e3),pigment(0x7dddff),pigment(0x256cde),pigment(0xff6624)
};
constexpr Palette SurgeShell{
    pigment(0xfff5aa),pigment(0x2af6c3),pigment(0x027b9f),pigment(0xff501b)
};
bool lobber(EnemyKind kind) {
    return kind==EnemyKind::Hexer || kind==EnemyKind::Howitzer || kind==EnemyKind::Conduit;
}
Palette shellInk(EnemyKind kind) {
    return kind==EnemyKind::Howitzer ? RimeShell : kind==EnemyKind::Conduit ? SurgeShell : StaticBolt;
}

// Evaluate the whole arc from the windup clock, including on late snapshots.
// Only published hazards may paint footprints under a shell.
void empThrow(Canvas& c,const Enemy& e) {
    Enemy launch=e;
    launch.phase=std::min(e.phase,.18f);
    const float release=c.now-(e.phase-launch.phase)*e.duration;
    const P hand=monsterMuzzle(launch,release), target=lift(e.target);
    const float t=sat((e.phase-.18f)/.82f);
    const bool mortar=e.kind==EnemyKind::Howitzer, conduit=e.kind==EnemyKind::Conduit;
    const auto col=mortar || conduit ? shellInk(e.kind) : Blight;
    const float peak=std::clamp(mag(target-hand)*(mortar?.33f:conduit?.15f:.23f),1.13f,mortar?3.65f:2.65f);
    const auto flight=[&](float f) { return between(hand,target,f)+Up*(4.f*f*(1.f-f)*peak); };
    const P p=flight(t);
    P prev=p;
    for (int k=1;k<=6;++k) {
        const float f=float(k)/6.f;
        const P next=flight(std::max(0.f,t-.21f*f));
        c.strip(prev,next,.059f*(1.17f-f),.059f*(1.f-f),
                plasma(col.rim,2.29f,1.16f-f),plasma(Lane.rim,1.84f,1.f-f));
        prev=next;
    }
    if (mortar) {
        const P axis=unit(target-hand+Up*(4.f*(1.f-2.f*t)*peak)), side=unit(cross3(axis,Up));
        c.opaque.tube(p-axis*.22f,p+axis*.17f,.146f,.084f,Mat(pigment(0x30485f),.19f,Surface::Metal),6);
        for (float sign:{-1.f,1.f})
            c.streak(p+side*(sign*.12f),p+side*(sign*.26f)-axis*.57f,.061f,
                     plasma(col.core,2.33f),plasma(col.wake,1.f,0));
    } else if (conduit) {
        for (int i=0;i<3;++i) {
            const P u=radial(Tau*float(i)/3.f+t*11.f);
            c.streak(p+u*.17f,p+u*.49f+Up*.38f,.083f,
                     plasma(col.core,2.37f),plasma(col.wake,.93f,0));
        }
    } else c.opaque.obox(p,radial(t*11.f)*.117f,Up*.115f,radial(t*11.f+Pi*.5f)*.117f,
                         Mat(pigment(0x402547),.19f,Surface::Metal));
    c.halo(p,.48f,plasma(col.rim,1.31f,.83f));
    c.halo(p-c.view*.19f,.131f,plasma(Lane.core,4.47f));
    collar(c,p,c.right,c.up,.238f,t*8.f,.027f,Lane,1.f);
    c.light(p,col.rim,1.69f,.79f);
}

// The three original travelling rigs share the Guardian's volley angles.
// The two regional guardians charge only their sockets. Hazards own every
// clipped lane, delayed tooth and follow-up wave.
Palette huntInk(BossForm form) {
    if (form==BossForm::Whiteout) return RimeShell;
    if (form==BossForm::Maelstrom) return SurgeShell;
    return form==BossForm::Harvester ? Lane : form==BossForm::Obelisk ? StaticBolt : Bile;
}
void huntCharge(Canvas& c,const Enemy& e) {
    const P muzzle=monsterMuzzle(e,c.now);
    const P fwd=radial(e.yaw),side=cross3(fwd,Up);
    const Palette col=huntInk(e.bossForm);
    const float t=sat(e.phase), gain=.24f+.76f*smooth(t);
    const Mat hot=plasma(col.core,2.74f,gain), fadeOut=plasma(col.rim,.79f,0);
    if (e.bossForm==BossForm::Whiteout) {
        // Six serrated vanes unfold and close into a single frozen iris.
        const float r=1.26f-.79f*sq(t);
        // The low press strikes vertically. Its iris opens flat above the
        // road instead of clipping half the vanes into the street.
        const bool press=e.pattern==2;
        const P normal=press ? Up : fwd;
        for (int i=0;i<6;++i) {
            const float a=Tau*float(i)/6.f+.68f*t;
            const P d=side*std::cos(a)+(press?fwd:Up)*std::sin(a), tangent=cross3(d,normal);
            const P heel=muzzle+d*r+normal*(press?.21f:-.21f), tip=muzzle+d*(r*.35f)+normal*(t*.51f);
            const Mat ice=plasma(col.rim,1.71f,gain);
            c.glow.tri(heel+tangent*.19f,heel-tangent*.12f,tip,fadeOut,ice,hot);
            c.streak(tip,heel+d*.36f,.057f,hot,fadeOut);
            c.line(heel,heel+d*.19f+tangent*.24f,.026f,ice);
        }
    } else if (e.bossForm==BossForm::Maelstrom) {
        // Three rotating wakes wind into the turbine. The orange leading
        // edge belongs to the weapon, never an extra projected bolt fan.
        for (int j=0;j<3;++j) {
            P prev=muzzle;
            for (int i=1;i<=10;++i) {
                const float u=float(i)*.1f, a=Tau*float(j)/3.f+4.1f*u-7.f*sq(t);
                const P v=side*std::cos(a)+Up*std::sin(a);
                const P q=muzzle+v*((1.42f-.43f*t)*u)-fwd*(.74f*u);
                c.strip(prev,q,.083f*(1.1f-u),.083f*(1.f-u),
                        plasma(i<3?col.core:col.rim,2.f,gain*(1.1f-u)),
                        plasma(col.rim,1.71f,gain*(1.f-u)));
                prev=q;
            }
        }
    } else if (e.bossForm==BossForm::Harvester) {
        // Twin brakes spit hot scale as the plough loads.
        for (float s:{-1.f,1.f}) {
            const P hub=muzzle+side*(s*.72f)-Up*.63f;
            collar(c,hub,fwd,Up,.32f+.17f*t,-7.f*t,.043f,col,gain);
            for (int i=0;i<4;++i) {
                const float u=std::fmod(3.f*t+.25f*float(i),1.f);
                const P p=hub+side*(s*.13f)-fwd*(.21f+u)-Up*(.17f+.24f*sq(u));
                c.streak(p,p+fwd*.44f,.04f,plasma(col.mote,2.82f,gain*std::sin(u*Pi)),fadeOut);
            }
        }
    } else if (e.bossForm==BossForm::Widow) {
        for (int i=0;i<6;++i) {
            const float a=Tau*float(i)/6.f+t;
            const P p=muzzle+(side*std::cos(a)+Up*std::sin(a))*(.76f-.39f*t);
            c.streak(p,p-fwd*.73f+Up*.42f,.069f,hot,fadeOut);
            c.halo(p,.092f,hot,1.23f,6);
        }
    } else {
        for (float s:{-1.f,1.f}) {
            const P tip=muzzle+Up*(s*(1.37f-t));
            c.bolt(tip,muzzle,col,.66f,.71f*gain,e.id+U(t*14.f)+(s>0?73U:0U));
            c.line(tip-side*.31f,tip+side*.31f,.026f,hot);
        }
    }
    if (e.bossForm==BossForm::Whiteout || e.bossForm==BossForm::Maelstrom)
        c.halo(muzzle-fwd*.04f,.21f+.12f*t,plasma(Lane.rim,2.64f,gain));
    c.halo(muzzle,.32f+.42f*t,plasma(col.rim,1.42f,gain));
    c.light(muzzle,col.rim,2.28f,gain);
}

// One small, repeated silhouette per curse. Use the same shapes on a caster,
// at the instant of attachment, and at the victim while the timer is live.
void brand(Canvas& c,Affix affix,P p,P x,P y,float size,float gain) {
    x*=size; y*=size;
    const Color ink=curseInk(affix);
    const Mat edge=plasma(ink,2.31f,gain);
    const Mat tip=plasma(mix(ink,WHITE,.42f),2.79f,gain);
    const auto slash=[&](P a,P b) { c.strip(p+a,p+b,.21f*size,.039f*size,edge,tip); };
    switch (affix) {
        case Affix::Snare:
            for (float s:{-1.f,1.f}) {
                slash(x*s,y*.92f+x*.41f*s);
                slash(x*s,-y*.92f+x*.41f*s);
            }
            break;
        case Affix::Siphon:
            c.glow.tri(p+y*1.36f,p-x*.63f,p+x*.63f,tip,edge,edge);
            c.glow.tri(p-y,p-x*.63f,p+x*.63f,edge,tip,tip);
            break;
        case Affix::Static:
            slash(-x*.51f,y*1.22f+x*.46f);
            slash(x*.57f,-x*.54f);
            slash(x*.51f,-y*1.21f-x*.4f);
            break;
        case Affix::Rupture:
            for (float s:{-.62f,0.f,.62f}) slash(x*(s+.31f)+y*.8f,x*(s-.31f)-y);
            break;
        default: break;
    }
}

void eliteAura(Canvas& c,const Enemy& e) {
    if (e.affix==Affix::None || e.action==EnemyAction::Dead) return;
    const float gain=e.action==EnemyAction::Idle && e.duration>0.f && e.pattern>=0 ?
                     smooth((e.phase-.42f)/.45f) : 1.f;
    if (gain<.01f) return;
    const P foot=lift(e.pos);
    const float spin=noise(e.id)*Tau+.78f*c.now;
    const Color ink=curseInk(e.affix);
    const float r=std::max(.52f,e.radius)+.27f;
    for (int i=0;i<3;++i) {
        const float a=spin+Tau*float(i)/3.f;
        const P node=foot+radial(a)*r+Up*(.39f+.14f*std::sin(2.31f*c.now+a));
        c.arc(foot,r,.034f,a-1.13f,1.29f,plasma(ink,1.76f,.69f*gain),6,true);
        c.streak(node,foot+radial(a)*r,.13f,plasma(ink,1.41f,.49f*gain),plasma(ink,.65f,0));
        brand(c,e.affix,node,c.right,c.up,.168f,gain);
    }
}

// Short laminated facets with open seams. The face is almost clear, with the
// light carried by its bevels. Leave both the head and the boot marks free.
void barrier(Canvas& c,P foot,float radius,float spin,float gain,float rise) {
    for (int i=0;i<6;++i) {
        const float a=spin+Tau*float(i)/6.f;
        const P d=radial(a),side=cross3(d,Up)*radius;
        const P mid=foot+d*(radius*.91f)+Up*rise;
        const P l=mid-side*.395f, r=mid+side*.395f;
        const P top=mid+Up*.18f, low=mid-Up*.46f;
        const Mat clear=plasma(Guard.wake,.47f,0.f), tint=plasma(Guard.rim,.83f,.25f*gain);
        const Mat rim=plasma(Guard.rim,1.76f,gain);
        c.glow.quad(l,top,r,low,tint,tint,tint,clear);
        c.strip(l,top,.013f,.027f,rim,rim);
        c.strip(r,top,.013f,.027f,rim,rim);
        c.strip(l,l-Up*.43f,.016f,.005f,rim,clear);
        c.strip(r,r-Up*.43f,.016f,.005f,rim,clear);
    }
}

// Four open jaws. The empty centre keeps both the target pose and any
// incoming attack visible. The outer ticks count the shots already banked.
void sight(Canvas& c,P p,float radius,float gain,int ticks,float kick) {
    const Mat edge=plasma(Optic.rim,2.24f,gain), point=plasma(Optic.core,3.45f,gain);
    for (int i=0;i<4;++i) {
        const P x=c.right*(i==1 || i==2 ? 1.f : -1.f), y=c.up*(i<2 ? 1.f : -1.f);
        const P axis=(x+y)*.707107f, side=(x-y)*.707107f;
        const P jaw=p+axis*radius;
        for (float s:{-1.f,1.f}) {
            const P end=jaw+(side*s-axis*.32f)*(.29f*radius);
            c.strip(jaw,end,.043f,.016f,point,edge);
            if (kick>0.f) c.streak(jaw,end,.143f,plasma(Optic.wake,2.47f,gain*kick),
                                     plasma(Optic.rim,.86f,0));
        }
        if (i<ticks) c.line(jaw+axis*.12f,jaw+axis*.28f,.034f,point);
    }
}

void playerStatus(Canvas& c,const Player& p,const BladePose& blade,const Enemy* mark,bool local) {
    const P foot=lift(p.pos);
    const float gain=local ? 1.f : .64f;
    if (p.shield>0.f) {
        barrier(c,foot,1.03f,c.now*.37f,(.44f+.22f*sat(p.shield/18.f))*gain,
                .74f+.061f*std::sin(c.now*3.3f));
    }
    for (int i=0;i<4;++i) if (p.afflictions[i]>0.f) {
        const float amount=sat(p.afflictions[i]*5.f)*gain;
        const Affix a=Affix(i+1);
        for (int j=0;j<2;++j) {
            const float angle=c.now*1.61f+.25f*Pi*float(i)+Pi*float(j);
            const P d=radial(angle);
            const P pos=foot+d*.83f+Up*(.28f+.11f*std::sin(c.now*3.f+angle));
            c.arc(foot,.83f,.026f,angle-.62f,.59f,plasma(curseInk(a),1.54f,amount),5,true);
            brand(c,a,pos,c.right,c.up,.134f,amount);
        }
    }
    const int ticks=std::isfinite(p.trait) ? int(sat(p.trait*.01f)*4.f+.01f) : 0;
    if (p.diver==Diver::Vesper && ticks>0) {
        // One pair of brass teeth lights at the heel for each banked quarter.
        const P axis=unit(P(blade.tip)-P(blade.base));
        for (int i=0;i<ticks;++i) {
            const P root=P(blade.base)+axis*(.41f+.26f*float(i));
            const Mat m=plasma(Optic.rim,2.61f,gain);
            for (float s:{-1.f,1.f}) {
                const P d=P(blade.edge)*s;
                c.strip(root+d*.103f,root+d*.28f-axis*.12f,.038f,.009f,m,m);
            }
        }
    }
    if (mark && mark->action!=EnemyAction::Dead && mark->hp>0.f) {
        const float r=std::clamp(mark->radius+.54f,.95f,2.28f);
        const P point=lift(mark->pos,monsterHeight(*mark)*.57f);
        sight(c,point,r,.78f,ticks,0.f);
    }
}

// A second cut runs past the metal edge. Three uneven sails bank into
// the turn, wind up to the same reach and fray into tangential filings.
void cadence(Canvas& c,P foot,float heading,float t,Palette col,float gain) {
    const float radius=lerp(2.84f,4.8f,out(t*2.21f));
    const float turn=heading+3.41f*out(t);
    for (int i=0;i<3;++i) {
        const float head=turn+float(i)*Tau/3.f, span=i==0 ? 2.42f : 1.89f;
        const float rise=i==0 ? .53f : i==1 ? .19f : .86f;
        const Color edge=i==1 ? Guard.rim : i==2 ? Optic.rim : col.rim;
        const float strength=gain*(i==0 ? 1.f : .84f);
        struct Cut { P lip,heel; Mat ink,hot; float width; };
        Cut prev{};
        for (int k=0;k<=24;++k) {
            const float f=float(k)/24.f;
            const float sweep=sat(1.f-f);
            const float body=std::sin(f*Pi)*(.39f+.92f*f);
            const float power=strength*smooth(f*2.f)*sat(sweep*11.f);
            const P d=radial(head-span*sweep);
            const float reach=radius-(.79f+.32f*t)*sq(sweep);
            const P lip=foot+d*reach+Up*(rise+.48f*body+.27f*t);
            const P heel=lip-(d*(i==0?.92f:.65f)+Up*.18f)*body;
            const Mat ink=plasma(edge,1.44f,power*.77f);
            const Mat hot=plasma(mix(edge,col.core,sq(f)),3.18f,power);
            const Mat cold=plasma(col.wake,.63f,0);
            const float width=.006f+.036f*body;
            if (k) {
                c.glow.quad(prev.heel,prev.lip,lip,heel,cold,prev.ink,ink,cold);
                c.strip(prev.lip,lip,prev.width,width,prev.hot,hot);
                if (f>.28f && f<.84f) {
                    const P inset=between(heel,lip,.17f);
                    c.strip(between(prev.heel,prev.lip,.17f),inset,.011f,.013f,prev.ink,ink);
                }
            }
            if (k%5==3) {
                const P tangent=cross3(d,Up);
                const P splinter=lip-d*(.14f*t)+Up*((.26f+.69f*t)*body);
                c.streak(splinter,splinter-tangent*(.19f+.51f*f),.033f,hot,cold);
            }
            prev={lip,heel,ink,hot,width};
        }
        c.light(foot+radial(head-.52f)*(radius-.4f)+Up*.78f,edge,2.83f,strength*1.11f);
    }
}

// When the guard breaks, the bevels themselves peel off. Their blue faces
// tumble behind a low brass impact front. No full-screen white frame.
void bastion(Canvas& c,P foot,float heading,float t,float gain,U key) {
    const float front=lerp(1.03f,4.5f,out(t*1.99f));
    for (int i=0;i<6;++i) {
        Random rnd{key+U(i)*183U};
        const float angle=heading+Tau*float(i)/6.f;
        const P d=radial(angle), side=cross3(d,Up);
        const float rise=4.f*t*(1.f-t);
        const float tumble=t*rnd.range(2.3f,4.89f);
        const P up=(Up*std::cos(tumble)+d*std::sin(tumble))*.39f;
        const P mid=foot+d*(front-.54f*rise)+Up*(.54f+rise*rnd.range(.17f,1.21f));
        const P a=mid+side*.36f,b=mid-side*.36f,top=mid+up,low=mid-up;
        const Mat edge=plasma(Guard.rim,2.35f,gain), tip=plasma(Guard.core,3.53f,gain);
        c.glow.quad(a,top,b,low,plasma(Guard.rim,.93f,.55f*gain),edge,
                    plasma(Guard.wake,1.16f,.39f*gain),plasma(Guard.wake,.64f,0));
        c.strip(a,top,.019f,.041f,edge,tip);
        c.strip(b,top,.019f,.041f,edge,tip);
        c.streak(a,a-d*.57f-Up*(.47f*rise),.087f,edge,plasma(Guard.wake,.6f,0));
        const P rim=foot+d*front;
        const float pressure=gain*(1.f-smooth((t-.37f)/.42f));
        c.arc(foot,front-.041f,.041f,angle-.46f,.92f,plasma(Guard.rim,2.49f,pressure),11,true);
        c.arc(foot,front-.21f,.115f,angle-.42f,.84f,plasma(Guard.wake,.75f,.72f*pressure),9,true);
        c.fracture(foot,front*.89f,.044f,angle-.49f,.98f,Optic,pressure,key+U(i),10);
        // Crack the lower corner into two smaller pieces as the plate tips.
        for (float sign:{-1.f,1.f}) {
            const P chip=mid+side*(sign*(.23f+.52f*t))-d*(.36f*rise)-Up*.31f;
            c.glow.tri(chip,chip+up*.54f,chip+side*(sign*.16f),edge,tip,plasma(Guard.wake,.8f,0));
        }
        for (int j=0;j<3;++j) {
            const P start=rim+side*rnd.range(-.62f,.62f)-d*rnd.range(.02f,.41f);
            const P end=start-d*rnd.range(.18f,.89f)+Up*(rise*rnd.range(.14f,.84f));
            c.streak(start,end,.061f,plasma(Optic.core,2.56f,gain),plasma(Optic.rim,.69f,0));
        }
        if (i%2==0) c.light(rim+Up*.41f,Optic.rim,2.79f,gain*1.12f);
    }
}

// Close four shutters, then drive the pins inward. The weapon already
// supplied the rail, muzzle ignition and recoil on this tick.
void lockOn(Canvas& c,P muzzle,P point,float radius,float t,float gain) {
    const float close=smooth(t/.32f);
    const float r=radius*(1.51f-.83f*close+.47f*smooth((t-.46f)/.54f));
    const float hit=1.f-smooth(std::abs(t-.31f)/.28f);
    sight(c,point,r,gain,4,1.f-t);
    const Mat core=plasma(Optic.core,3.82f,gain);
    const Mat tail=plasma(Optic.wake,1.13f,0);
    for (P axis:{c.right,-c.right,c.up,-c.up}) {
        const P start=point+axis*(r*.63f);
        c.streak(start,start+axis*(.38f+.69f*hit),.081f,core,tail);
        c.line(start,start+axis*.21f,.021f,plasma(Optic.rim,3.16f,gain));
    }
    if (len2(point-muzzle)>.25f && t<.42f) {
        const P axis=unit(point-muzzle);
        const P wing=unit(cross3(axis,c.view),c.right);
        const float f=out(t/.42f);
        for (float s:{-1.f,1.f}) {
            const P head=between(muzzle,point,.43f+.57f*f)+wing*(s*(1.f-f)*.24f);
            c.streak(head,between(muzzle,head,f*.86f),.046f,plasma(Optic.rim,3.1f,gain*(1.f-f)),tail);
        }
    }
    c.star(point-c.view*(.46f*radius),.83f*radius,Optic,.49f*hit*gain,.785f);
    c.light(point,Optic.rim,2.47f,(.37f+hit)*gain);
}

// A hollow inward spiral. Short, converging tails keep the six-metre
// collection range legible even through a lingering Corruption field.
void gravityWell(Canvas& c,P foot,float t,float gain) {
    for (int i=0;i<6;++i) {
        const float spin=Tau*float(i)/6.f;
        const float travel=out(sat(.16f+t*1.04f-.063f*float(i%3)));
        P prev{};
        for (int k=0;k<=13;++k) {
            const float f=float(k)/13.f;
            const float phase=travel*f+sat(2.f*t-1.f)*(1.f-f)*.84f;
            const P pos=foot+radial(spin-phase*1.91f)*(6.f-5.76f*phase)+Up*(.77f*sq(phase));
            const Mat m=plasma(mix(Blight.rim,Blight.mote,sq(f)),1.94f,gain*f);
            if (k) c.strip(prev,pos,.043f*f,.049f*f,m,m);
            prev=pos;
        }
        c.halo(prev,.14f,plasma(Blight.mote,2.12f,gain),.71f,6);
    }
    const P core=foot+Up*.76f;
    collar(c,core,c.right,c.up,.61f-.36f*t,-t*6.f,.046f,Blight,gain);
    c.light(core,Blight.rim,3.37f,1.18f*gain);
}

#include "drive_fx.inl"
#include "mastery_fx.inl"
#include "relay_fx.inl"

// Store only the data needed to reconstruct this release at any age.
// Reactions share neither camera impulses nor the ordinary fragment pool.
struct ReactionFx {
    Reaction kind{};
    Element element{};
    int owner{-1};
    U key{},id{};
    P origin{},center{};
    // Accumulate fractional presentation frames without extending a release.
    double age{},life{};
    float angle{},radius{.98f},height{1.f};
    bool spellEcho{};

    // Account for float dt rounding too (60 x 20 ms is just under 1.2).
    bool active() const { return age+1.e-7<life; }
    bool passive() const { return kind<=Reaction::LockOn; }
    bool hostile() const { return kind>=Reaction::Snare && kind<=Reaction::Backfire; }

    void begin(const Event& e,const Player& p,const BladePose& blade,const Enemy* target,U seed,float seconds) {
        element=e.element; owner=e.slot; key=seed; id=e.id;
        origin=lift(e.from); center=lift(e.to);
        angle=p.yaw;
        if (target) {
            radius=std::clamp(target->radius+.54f,.95f,2.28f);
            height=std::clamp(monsterHeight(*target)*.57f,.49f,3.45f);
        }
        const bool armed=p.active && p.action!=Action::Down;
        switch (kind) {
            case Reaction::Cadence: {
                const P reach=P(blade.tip)-center;
                if (armed && p.diver==Diver::Vesper) angle=std::atan2(reach.z,reach.x);
                life=.41f;
                break;
            }
            case Reaction::Bastion: angle=seconds*.37f; life=.52f; break;
            case Reaction::LockOn:
                origin.y=1.16f;
                if (armed && p.diver==Diver::Sable) origin=blade.tip;
                life=.38f;
                break;
            case Reaction::Lifeline: life=.67f; break;
            case Reaction::GravityWell: life=.48f; break;
            case Reaction::Echo:
                spellEcho=p.diver==Diver::Mote;
                if (e.to!=e.from) angle=yaw(e.to-e.from);
                life=.29f;
                break;
            case Reaction::Feedback:
                if (lengthSq(p.vel)>1.f) angle=yaw(p.vel);
                life=.27f;
                break;
            case Reaction::Sever: life=.43; break;
            case Reaction::Blackout: life=.62; break;
            case Reaction::Mortar: life=.41; break;
            case Reaction::Graft: life=.53; break;
            case Reaction::Lens: life=.28; break;
            case Reaction::Hunter: life=.36; break;
            case Reaction::Vortex: life=.49; break;
            case Reaction::RaidStart: life=.58; break;
            case Reaction::DriveWon: life=.92; break;
            case Reaction::Overload: life=.61; break;
            case Reaction::Brace: life=.39; break;
            case Reaction::Sidestep: life=.28; break;
            case Reaction::Unhook:
            case Reaction::Block:
                if (target && target->kind==EnemyKind::Warden) {
                    angle=target->yaw;
                    origin=monsterMuzzle(*target,seconds);
                    // Recover may already have moved the guard on a guest.
                    if (kind==Reaction::Unhook) origin+=lift(e.to-target->pos,0.f);
                } else {
                    angle=yaw(e.from-e.to);
                    origin=center+radial(angle)*.76f+Up*.93f;
                }
                life=kind==Reaction::Unhook ? .36 : .22;
                break;
            default: life=.34f; break;
        }
    }

    float strength() const {
        if (!active()) return 0.f;
        const float fadeAt=kind==Reaction::DriveWon ? .67f : kind>=Reaction::Wire ? .45f : .23f;
        return 1.f-smooth((float(age/life)-fadeAt)/(1.f-fadeAt));
    }

    void draw(Canvas& c,float share) const {
        const float gain=share*strength();
        if (gain<.005f) return;
        const float t=sat(float(age/life));
        const Palette col=energy(element);
        const P foot=center, chest=foot+Up*.86f;
        const Mat clear=plasma(col.wake,.91f,0);
        Random rnd{key};
        switch (kind) {
            case Reaction::Unhook: mastery::unhook(c,origin,angle,t,gain,key); break;
            case Reaction::Brace: mastery::brace(c,origin,center,angle,t,gain); break;
            case Reaction::Sidestep: mastery::sidestep(c,{foot.x,height,foot.z},radius,t,gain); break;
            case Reaction::Overload: mastery::overload(c,foot,id,t,gain); break;
            case Reaction::Sever:
            case Reaction::Blackout:
                relay::cut(c,origin,center,kind==Reaction::Blackout,float(age),gain,id);
                break;
            case Reaction::Mortar: drive::mortar(c,origin,center,t,gain,key); break;
            case Reaction::Graft: drive::graft(c,{origin.x,height,origin.z},center,t,gain); break;
            case Reaction::Lens: drive::prism(c,origin,center,height,id!=0,t,gain); break;
            case Reaction::Hunter: drive::hunt(c,origin,{center.x,height,center.z},t,gain); break;
            case Reaction::Vortex: drive::vortex(c,origin,center,t,gain); break;
            case Reaction::RaidStart:
            case Reaction::DriveWon:
                drive::transfer(c,origin,center,Drive(id),kind==Reaction::DriveWon,t,gain);
                break;
            case Reaction::Cadence: cadence(c,foot,angle,t,col,gain); break;
            case Reaction::Bastion: bastion(c,foot,angle,t,gain,key); break;
            case Reaction::LockOn: lockOn(c,origin,{foot.x,height,foot.z},radius,t,gain); break;
            case Reaction::GravityWell: gravityWell(c,foot,t,gain); break;
            case Reaction::Detonator: {
                const float reach=3.4f*out(.21f+t);
                const Mat ash=plasma(Ember.wake,.58f,0);
                for (int i=0;i<7;++i) {
                    const float a=float(i)*Tau/7.f;
                    const P d=radial(a);
                    c.fracture(foot,reach,.053f,a-.44f,.83f,Ember,gain,key+U(i),7);
                    const P start=foot+d*(reach*rnd.range(.28f,.65f));
                    const P tip=foot+d*reach+Up*rnd.range(.47f,1.39f);
                    c.streak(start,tip,.21f,plasma(Ember.rim,2.49f,gain),ash);
                    c.strip(start,tip,.032f,.006f,plasma(Ember.core,3.2f,gain),ash);
                    for (int j=0;j<3;++j) {
                        const P v=radial(a+rnd.range(-.36f,.36f))*rnd.range(.46f,.93f);
                        const P spark=foot+v*reach+Up*(rnd.range(.31f,1.53f)*4.f*t*(1.f-t));
                        c.streak(spark,spark-v*.51f,.032f,plasma(Ember.mote,3.76f,gain),ash);
                    }
                }
                c.halo(chest,.97f,plasma(Ember.rim,1.62f,gain),.59f);
                c.light(chest,Ember.rim,3.4f,gain*1.53f);
                break;
            }
            case Reaction::Backfire:
            case Reaction::Slipmine: {
                // These announce placement. Only the later Blast discharges.
                const bool mineSet=kind==Reaction::Slipmine;
                const Palette ink=mineSet ? Arc : Wound;
                const P core=foot+Up*.21f;
                for (int i=0;i<6;++i) {
                    const P d=radial(angle+Tau*float(i)/6.f);
                    const P point=foot+d*(1.48f-1.18f*out(t));
                    if (mineSet) c.groundArc(foot,point,.72f*gain,key+U(i),false);
                    const Mat pin=plasma(ink.core,2.35f,gain);
                    const P a=point+Up*(mineSet?.056f:.35f);
                    c.streak(a,a+d*.36f+Up*.61f,.087f,pin,plasma(ink.rim,.85f,0));
                    if (!mineSet) c.strip(a,a+Up*.33f,.064f,.013f,pin,plasma(ink.rim,1.92f,gain));
                }
                c.halo(core,.51f,plasma(ink.rim,1.52f,gain));
                c.light(core,ink.rim,2.03f,.92f*gain);
                break;
            }
            case Reaction::Lifeline:
            case Reaction::Purge: {
                const bool rescue=kind==Reaction::Lifeline;
                const Palette ink=rescue ? Mend : Guard;
                for (int i=0;i<8;++i) {
                    const P d=radial(angle+float(i)*Tau/8.f);
                    const float f=out(t);
                    const P pos=foot+d*(rescue ? 1.29f-.56f*f : .56f+1.38f*f)
                                +Up*((.19f+t)*rnd.range(1.12f,2.38f));
                    const Mat m=plasma(ink.rim,2.63f,gain);
                    c.streak(pos,pos-Up*.64f,.121f,m,clear);
                    if (rescue) {
                        c.line(pos-c.right*.096f,pos+c.right*.096f,.032f,m);
                        c.line(pos-c.up*.096f,pos+c.up*.096f,.032f,m);
                    } else {
                        const P across=cross3(d,Up)*(.21f*(1.f-t));
                        c.strip(pos-across,pos+across,.043f,.006f,m,clear);
                    }
                }
                if (rescue) {
                    const P p=chest+Up*(1.58f+.69f*out(t));
                    const Mat m=plasma(Mend.core,2.24f,gain);
                    c.line(p-c.right*.29f,p+c.right*.29f,.071f,m);
                    c.line(p-c.up*.29f,p+c.up*.29f,.071f,m);
                    c.halo(p,.67f,plasma(Mend.rim,1.38f,gain));
                }
                c.light(chest,ink.rim,2.16f,gain);
                break;
            }
            case Reaction::FluxShield:
                barrier(c,foot,1.37f-.34f*out(t),angle,gain,.47f+.87f*out(t));
                c.light(chest,Guard.rim,2.13f,.83f*gain);
                break;
            case Reaction::Feedback:
            case Reaction::Echo: {
                if (spellEcho) {
                    for (int i=0;i<2;++i) {
                        const float u=sat(1.22f*t-.22f*float(i));
                        mote::glyph(c,element,chest,c.right,c.up,.47f+.73f*out(u),angle+u*.53f,
                                    .024f,gain*std::sin(Pi*u));
                    }
                    break;
                }
                const bool dodge=kind==Reaction::Feedback;
                const P d=radial(angle),side=cross3(d,Up);
                for (int i=0;i<3;++i) {
                    const float f=out(sat(.2f+t-.085f*float(i)));
                    const P point=chest+d*(.29f+f*1.31f-.33f*float(i));
                    if (dodge) {
                        for (float s:{-1.f,1.f}) {
                            const P tip=point+side*s*.71f;
                            c.streak(tip,tip-(d-side*(s*.54f))*.89f,.12f,
                                     plasma(Guard.rim,2.78f,gain),clear);
                        }
                    } else {
                        // Echo belongs to the first contact, even on a long rail.
                        const float r=.71f+.14f*float(i);
                        const P base=chest-d*(r+.69f+.24f*float(i)-1.51f*f);
                        c.arc(base,r,.035f,angle-1.13f,2.26f,
                              plasma(i==1?col.core:col.rim,2.16f,gain),14,true);
                    }
                }
                break;
            }
            case Reaction::Execute: {
                const P point{center.x,height,center.z};
                for (float sign:{-1.f,1.f}) {
                    const P axis=c.up*.85f+c.right*(sign*.53f);
                    const P head=point-axis*(.38f+.97f*out(t));
                    c.streak(head,point+axis*1.41f,.116f,plasma(Optic.rim,2.73f,gain),clear);
                    c.strip(head,point+axis*1.06f,.02f,.004f,plasma(Optic.core,3.36f,gain),clear);
                }
                c.light(point,Optic.rim,1.75f,gain);
                break;
            }
            case Reaction::Snare:
            case Reaction::Siphon:
            case Reaction::Static:
            case Reaction::Rupture: {
                const Affix affix=Affix(1+int(kind)-int(Reaction::Snare));
                const Color ink=curseInk(affix);
                for (int i=0;i<5;++i) {
                    const P d=radial(angle+Tau*float(i)/5.f+t*.61f);
                    const P p=foot+d*(1.63f-.83f*out(t))+Up*(1.26f-.91f*out(t));
                    c.streak(p,p+(d+Up)*.59f,.11f,plasma(ink,1.87f,gain),clear);
                    brand(c,affix,p,c.right,c.up,.193f,gain);
                }
                c.light(chest,ink,1.92f,.84f*gain);
                break;
            }
            case Reaction::Block: {
                const P d=radial(angle),side=cross3(d,Up);
                const P face=origin+d*(.06f+.11f*out(t));
                for (int i=-1;i<=1;++i) {
                    const P bar=face+side*(float(i)*.33f)-d*(.11f*float(i*i));
                    const Mat m=plasma(Lane.core,2.54f,gain);
                    c.strip(bar,bar+Up*.81f,.037f,.079f,m,clear);
                    c.strip(bar,bar-Up*.69f,.037f,.057f,m,clear);
                }
                for (int i=0;i<7;++i) {
                    const P v=d*rnd.range(.14f,.67f)+side*rnd.range(-1.f,1.f)+Up*rnd.range(-.47f,.91f);
                    c.streak(face+v*out(t),face+v*t*.69f,.048f,plasma(Lane.mote,3.6f,gain),clear);
                }
                c.light(face,Lane.rim,1.4f,.84f*gain);
                break;
            }
            default: break; // Other Trigger codes have no release in this pass.
        }
    }
};
