// THE MAELSTROM. A vertical storm drain walking on six suction lines.
// The crown takes in water, the face is a counter-rotating pressure pump,
// and the two free hoses end in the actual paired jet outlets.
struct Maelstrom {
    P waist,head,crown,eye;
    float spin,second,draw,lash,fan,flood,jets,lock,quarter,flareOut,aim;
    Maelstrom(const Pose& p,const Enemy& e) {
        const Act a(e,.76f);
        const float t=strikeProgress(e);
        // Late stamps in the four attacks occur .60, .65, .55 and .65 s
        // after contact. Pose from the replicated fraction, without timers.
        const float at=p.pattern==0?.60f/.75f:p.pattern==2?.55f/.65f:.65f/.80f;
        second=storm::pulse(t,at-.243f,at,1.f);
        draw=a.wind-a.fire;
        lash=p.pattern==0?a.fire:0;
        fan=p.pattern==1?a.wind:0;
        flood=p.pattern==2?a.fire:0;
        jets=p.pattern==3?a.fire:0;
        lock=p.pattern==3?a.wind:0;
        quarter=p.pattern==1?ramp(.046f,at,t)*a.fire:0;
        aim=std::max(1.f,dist(e.pos,e.target));
        flareOut=.171f*p.opening+.29f*a.wind+.273f*second+.079f*p.entry.reach;
        const float rock=.074f*p.breath+.057f*p.move*std::cos(4*tau*p.cycles);
        const float roll=.085f*p.move*std::sin(2*tau*p.cycles)+.134f*p.parts.handed*p.flinch;
        waist=P{-.07f-.142f*draw+.154f*lash,1.56f+rock+.139f*draw-.561f*flood
                -.14f*p.entry.land-.151f*p.flinch,roll}-p.travel*(p.move*.121f);
        head=waist+P{.182f-.194f*p.flinch+.183f*lash-.171f*jets,
                     1.15f+.193f*draw-.243f*lash-.123f*second,-roll*.471f};
        eye=head+P{1.018f+.231f*a.wind-.213f*a.recoil+.194f*second,
                   .109f-.264f*flood+.097f*fan,-head.z};
        crown=head+P{-.437f-.073f*draw,1.61f+.106f*p.opening+.104f*fan,-1.32f*roll};
        spin=1.846f*p.clock+1.371f*a.brace+.512f*second;
    }
    P nozzle(float s) const {
        const auto at=head+P{.713f-.297f*draw, -.351f+.641f*draw,s*(1.891f+.193f*draw)};
        // Both hoses pull back from a lash. The locked hazard marks carry
        // the choice of flank for the return stroke, which is not on Enemy.
        const auto whip=P{2.547f-1.832f*second,.441f+.621f*second,s*(.686f+1.785f*second)};
        const auto fall=P{.891f+.337f*second,.709f+.162f*second,s*(1.951f+.462f*second)};
        const auto jet=P{-.372f*(1-jets),1.583f+.408f*(1-jets)+.216f*second,1.5f*s};
        return mix(mix(mix(at,whip,lash),fall,flood),jet,lock);
    }
};

// Parallel-transport the section up the bent hose. Ridges and the line of
// suckers use the same guide as the skin so they cannot skate around a bend.
void siphon(Sculpt& m,P a,P b,P c,P d,P guide,float radius,float time,Ink signal,bool weapon) {
    if(m.dying)m.fall.nextPart();
    const int segments=weapon?12:8;
    Section previous{};
    P priorMark{};
    for(int i=0;i<=segments;++i) {
        const float t=float(i)/segments;
        const auto q=mix(b,c,t);
        const auto first=mix(mix(a,b,t),q,t),last=mix(q,mix(c,d,t),t);
        const auto center=mix(first,last,t);
        const auto tangent=unit(last-first);
        P u,v;
        Sculpt::frame(tangent,guide,u,v);
        guide=u;
        const float swell=1+.074f*std::sin(4*time-12*t);
        const float r=radius*(1-.556f*t)*swell;
        const auto next=m.section(center,u*r,v*(r*.963f),6);
        if(i)m.link(previous,next,i%4==2?storm::kelp:i%4==3?storm::gill:storm::mantle);
        const auto mark=center+u*r;
        if(i) {
            m.line(priorMark,mark,r*.147f,i%4==2?storm::bronzeRim:signal);
            if(i%3==2) {
                const auto cup=center+v*(r*1.151f);
                m.rod(center+v*(r*.69f),cup,r*.49f,r*.541f,storm::bronzeRim,5);
                m.rod(cup,cup+v*(r*.117f),r*.326f,r*.292f,tyre,5);
                m.barb(mark-tangent*(r*.391f),mark+u*(r*.553f)+tangent*(r*.879f),
                       r*.456f,r*.497f,storm::patina,v);
            }
        }
        priorMark=mark;
        previous=next;
    }
}

void suctionFoot(Sculpt& m,const Pose& p,const Maelstrom& b,int i) {
    const auto out=turn(tau*(i+.5f)/6),side=cross3(Y,out);
    const float phase=p.clock*2.146f+i*1.791f;
    const float sway=std::sin(phase);
    const float cycle=p.cycles*2.f+(i%2?.5f:0.f);
    const auto arc=step(cycle,.626f*1.6f,.446f,.626f);
    const auto foot=out*(1.936f+.263f*(i%2)+.211f*b.flood)+Y*.015f+
                    (p.travel*arc.x+Y*arc.y)*p.move;
    const auto heel=foot+Y*.299f+out*.163f;
    const auto base=b.waist+out*.481f;
    const auto elbow=base+out*(1.308f+.331f*sway)+Y*(.596f+.242f*b.draw)+side*.592f;
    const auto crook=heel+out*(.553f+.159f*b.flareOut)+Y*(.633f+.266f*sway)-side*.377f;
    siphon(m,base,elbow,crook,heel,Y,.244f,phase,storm::brine,false);
    const auto cuff=foot+Y*.126f;
    m.rod(foot,cuff,.236f,.213f,storm::kelp,7);
    m.rod(cuff,heel,.192f,.116f,storm::bronzeRim,7);
    m.line(heel-side*.104f,heel+side*.104f,.084f,storm::patina);
    m.wedge(heel+out*.125f,foot+out*.291f,foot+out*.115f,heel-out*.145f,
            .083f,storm::kelp,steel);
}

void pressureHose(Sculpt& m,const Pose& p,const Maelstrom& b,float s) {
    const auto side=Z*s;
    const float phase=2.081f*p.clock+s*1.844f;
    const auto socket=b.head+side*.631f-X*.416f;
    const auto nozzle=b.nozzle(s);
    const auto bent=unit(P{1,.191f-.429f*b.lash-.386f*b.flood,-s*.18f});
    const auto axis=unit(mix(bent,unit(P{b.aim,0,-s*1.5f}),b.lock));
    const auto elbow=socket+P{-1.542f+.128f*std::cos(phase),1.722f+.412f*b.draw+.331f*std::sin(phase),
                               s*(1.756f+.669f*b.fan)};
    const auto bend=nozzle+P{-.961f,.791f+.604f*b.lash+.146f*std::cos(phase),
                              s*(1.022f+.431f*b.lock)};
    const auto joint=nozzle-axis*.646f;
    siphon(m,socket,elbow,bend,joint,side,.348f,phase,p.hot(storm::brine,.28f),true);
    const auto collar=nozzle-axis*.184f;
    m.rod(joint-axis*.167f,collar,.261f,.319f,storm::kelp,8);
    m.rod(collar-axis*.146f,collar,.377f,.331f,storm::bronzeRim,8);
    m.rod(collar,nozzle-axis*.064f,.319f,.268f,storm::patina,8);
    storm::lens(m,nozzle,axis,.219f,p.hot(storm::spark,.97f));
    for(float k:{-1.f,1.f}) {
        const auto claw=collar+Y*(k*.291f);
        const auto point=nozzle+axis*.157f+Y*(k*(.169f+.182f*b.lock));
        m.wedge(joint+Y*(k*.171f),claw+Y*(k*.131f),point,claw-Y*(k*.049f),
                .082f,storm::kelp,storm::bronzeRim);
        m.line(claw+Y*(k*.128f),point,.042f,p.hot(storm::coral,.36f));
    }
}

// Both pumps have an open throat below the swept blades. The crown lies
// nearly horizontal, while the smaller pressure stage faces the target.
void impeller(Sculpt& m,P center,P u,P v,float radius,float spin,Ink light,bool intake) {
    const auto axis=cross3(u,v);
    const auto back=center-axis*(.283f*radius);
    const auto rim=center-axis*(.072f*radius);
    const auto housing=intake?storm::patina:storm::bronzeRim;
    m.rod(back-axis*(radius*.216f),back,radius*.642f,radius*.976f,storm::kelp,12);
    m.rod(back,back+axis*(.05f*radius),radius*.936f,radius*.914f,oil,12);
    hoop(m,rim,u,v,radius,.123f*radius,.144f*radius,0,tau,16,housing,storm::kelp);
    hoop(m,rim+axis*(.147f*radius),u,v,radius*.942f,.046f*radius,.019f*radius,
         0,tau,16,storm::bronzeRim,light);
    const int count=intake?8:6;
    const auto blade=u*std::cos(spin)+v*std::sin(spin);
    const auto tangent=cross3(axis,blade);
    for(int i=0;i<count;++i) {
        const auto angle=circle(count)[i];
        const auto ray=blade*angle.u+tangent*angle.v;
        const auto across=cross3(axis,ray);
        const auto root=center+(ray*.201f-across*.108f)*radius;
        const auto tip=center+(ray*.796f+across*.311f-axis*.029f)*radius;
        const auto lip=center+(ray*.814f-across*.058f+axis*.048f)*radius;
        const auto heel=center+(ray*.431f+across*.121f-axis*.17f)*radius;
        m.wedge(root,lip,tip,heel,.081f*radius,storm::kelp,i%2?storm::patina:storm::blueIce);
        m.line(root+axis*(.044f*radius),lip,.031f*radius,i%2?light:storm::bronzeRim);
    }
    m.rod(back,center+axis*(.091f*radius),radius*.341f,radius*.231f,storm::bronzeRim,9);
    storm::lens(m,center+axis*(.197f*radius),axis,radius*.179f,light,9);
}

void maelstrom(Sculpt& m,const Pose& p,const Enemy& e) {
    const Maelstrom b(p,e);
    auto warning=p.hot(storm::spark,.81f);
    warning.heat+=b.second*2.27f;
    const auto flow=p.hot(storm::brine,.381f);
    for(int i=0;i<6;++i)suctionFoot(m,p,b,i);
    const auto bell=b.waist-Y*(.796f+.047f*b.flood);
    const auto bottom=P{bell.x,std::max(.091f,bell.y),bell.z};
    const auto rim=bottom+Y*.143f;
    m.rod(bottom,rim,.918f,.982f,storm::bronzeRim,12);
    m.rod(rim,b.waist,.986f,.531f,storm::kelp,12);
    hoop(m,rim,Z,X,.991f,.09f,.059f,0,tau,12,flow,storm::patina);
    // The narrow waist opens into the thick living mantle. Vertical brass
    // ribs break its silhouette around a bright stack of pressure seals.
    const auto cap=b.head+Y*.563f;
    bulb(m,b.waist-Y*.211f,cap+Y*.66f,X,.791f,.761f,storm::mantle);
    m.rod(b.waist-Y*.173f,cap,.41f,.679f,storm::kelp,9);
    for(int i=0;i<3;++i) {
        const auto at=mix(b.waist,b.head,.143f+i*.205f);
        const float r=.736f+.048f*i;
        m.rod(at,at+Y*.09f,r,r*.989f,i==1?flow:storm::bronzeRim,10);
    }
    m.rod(cap-Y*.196f,b.crown-Y*.187f,.756f,1.04f,storm::kelp,10);
    const auto face=unit(X+Y*(.293f-.246f*b.flood));
    const auto up=cross3(Z,face);
    const float radius=.829f+.166f*b.fan;
    const auto pump=b.eye-face*(radius*.197f);
    m.rod(b.head-X*.462f,pump-face*.201f,.822f,.723f,storm::kelp,10);
    impeller(m,pump,up,Z,radius,-b.spin*1.384f,warning,false);
    const auto across=unit(X-Y*.167f);
    const auto axis=cross3(Z,across);
    const float span=1.286f+.231f*b.flareOut;
    impeller(m,b.crown,Z,across,span,b.spin,flow,true);
    // The two visible gates over the intake index through exactly a quarter
    // turn between beam strikes. The rotor underneath keeps running.
    const float angle=b.quarter*tau*.25f;
    const auto gate=Z*std::cos(angle)+across*std::sin(angle);
    const auto lateral=cross3(axis,gate);
    for(float s:{-1.f,1.f}) {
        const auto side=Z*s;
        const auto blade=gate*s;
        const auto outside=b.crown+blade*(span+.311f+.411f*b.fan)+axis*.216f;
        const auto inside=b.crown+blade*.389f+axis*.158f;
        const auto fin=mix(inside,outside,.67f)+lateral*(s*.277f);
        m.wedge(inside-lateral*(s*.063f),outside-lateral*(s*.174f),outside,fin,
                .079f,storm::kelp,storm::bronzeRim);
        m.line(inside,outside,.049f,p.hot(storm::brine,.821f*b.fan));
        const auto catchPin=b.crown+blade*(span-.058f);
        m.rod(catchPin,catchPin+axis*.216f,.115f,.117f,storm::bronzeRim,6);
        const auto cheek=b.head+side*.677f;
        const auto lip=pump+side*(radius*.898f);
        m.pod(cheek-Y*.407f,lip+Y*.504f,.184f,.203f,storm::patina,7,side);
        m.line(cheek+Y*.397f,lip+Y*.416f,.063f,storm::bronzeRim);
        const auto intake=b.crown+side*.828f-Y*.467f;
        const auto lower=b.waist+side*.572f;
        m.hose(intake,intake+side*.433f-Y*.338f,lower+side*.677f+Y*.237f,lower,.102f,steel);
        m.hose(intake-X*.132f,intake-X*.28f+side*.373f-Y*.482f,
               lower-X*.319f+side*.813f,lower-X*.167f,.075f,flow);
        for(int i=0;i<4;++i) {
            const auto gill=cheek-X*.053f+Y*(.723f-.285f*i);
            const auto point=gill+P{-1.116f-.136f*i,.437f-.165f*i,s*(.427f+b.flareOut)};
            const auto ridge=mix(gill,point,.573f)+Y*.198f+side*.187f;
            m.wedge(gill,ridge,point,gill-Y*.257f,.139f,storm::kelp,storm::patina);
            m.line(ridge,point,.049f,i==0?warning:storm::bronzeRim);
        }
        pressureHose(m,p,b,s);
        // Additional pressure lines uncurl from the rear manifold at the
        // stage breaks. The open ends remain lower than the main intake.
        for(int j=0;j<2;++j) {
            const float open=sat(p.opening-j);
            if(open<.01f)continue;
            const float t=1.843f*p.clock+s+j*2.34f;
            const auto anchor=b.head-X*.38f+side*.485f-Y*(j*.467f);
            const auto elbow=anchor+P{-1.401f,.117f,s*(1.425f+.159f*j)}*open;
            const auto curl=anchor+P{-2.677f,.821f-1.162f*j+.313f*std::cos(t),s*1.976f}*open;
            const auto point=anchor+P{-2.013f,.963f-1.772f*j+.362f*std::sin(t),
                                     s*(.649f+.336f*std::cos(t))}*open;
            siphon(m,anchor,elbow,curl,point,Y,.197f*open,t,storm::brine,false);
            m.barb(point,point+P{.346f,.18f-.229f*j,-s*.294f}*open,.115f*open,.091f*open,warning);
        }
    }
}
