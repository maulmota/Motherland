// Included inside fx_detail. Only the three planted markers look at a live
// player. Every release keeps its own endpoints, including clipped returns.
namespace overdrive_fx {

constexpr Palette Echo{
    pigment(0xedfff2),pigment(0x62ffcf),pigment(0x1667db),pigment(0xb8ffc9)
};
constexpr Palette Brass{
    pigment(0xfff8cc),pigment(0xffb337),pigment(0xe45a17),pigment(0x69ffeb)
};

bool usable(Vec2 p) {
    // Also rejects NaNs. Leave room for an edge cell and quantized contacts.
    return std::abs(p.x)<=MapSize+1.f && std::abs(p.z)<=MapSize+1.f;
}
bool pinned(const Player& p) {
    if (!p.active || p.hp<=0.f || p.action==Action::Down || !p.pinTicks || !usable(p.pin)) return false;
    return (p.diver==Diver::Vesper && installed(p,Mutation::Scissor)) ||
           (p.diver==Diver::Rook && installed(p,Mutation::Foundry)) ||
           (p.diver==Diver::Sable && installed(p,Mutation::Recall));
}

// Leave the cutter and a pair of evaporating gauntlets at the dash
// origin. A second helmet and scarf would compete with the live diver.
void ghost(Canvas& c,Vec2 at,Vec2 aim,float gain,bool detail,float cut=0.f) {
    Player echo{};
    echo.active=true;
    echo.pos=at;
    echo.yaw=yaw(aim);
    echo.action=Action::Attack;
    echo.combo=2;
    echo.phase=lerp(.372f,.508f,cut);
    const BladePose blade=heroBlade(echo,0.f);
    const P hilt=blade.base,sword=blade.tip;
    const P axis=unit(sword-hilt),edge=blade.edge,across=unit(cross3(axis,c.view),c.right);
    const Mat pale=plasma(Brass.core,2.23f,gain),mint=plasma(Echo.rim,1.69f,gain);
    const Mat shade=plasma(Echo.wake,.83f,gain*.49f),deep=plasma(Echo.wake,.69f,0);
    const P bevel=edge*.17f;
    c.glow.quad(hilt-bevel,hilt+bevel,sword+bevel*.52f,sword-bevel*.17f,shade,deep,mint,pale);
    c.strip(hilt-bevel,sword,.037f,.018f,mint,pale);
    c.strip(blade.leftHand,hilt,.036f,.051f,shade,pale);
    for (float s:{-1.f,1.f}) {
        const P palm=s>0.f?blade.rightHand:blade.leftHand;
        const P guard=hilt+across*(s*.28f)-axis*.07f;
        const P heel=palm-axis*.34f+across*(s*.09f);
        c.strip(hilt,guard,.071f,.023f,pale,mint);
        c.glow.tri(guard,palm,heel,mint,pale,shade);
        c.streak(heel,lift(at)+across*(.21f*s),.126f,mint,deep);
        if (detail) {
            const P seam=sword-axis*(.59f+.21f*s)+across*(.15f*s);
            c.strip(seam,seam-axis*.93f,.023f,.009f,mint,deep);
        }
    }
    c.halo(hilt,.28f,plasma(Echo.rim,1.17f,gain),.74f,7);
    if (detail) c.streak(sword,hilt,.137f,mint,deep);
}

// A double flight and a short pearl tip. These travel with the returning
// round, so its direction stays legible without a continuous aim guide.
void slug(Canvas& c,P tip,P axis,float size,Palette col,float gain) {
    const P wing=unit(cross3(axis,c.view),c.up)*size;
    const Mat edge=plasma(col.rim,2.6f,gain),core=plasma(col.core,3.2f,gain);
    const Mat clear=plasma(col.wake,.83f,0);
    axis*=size;
    c.strip(tip,tip-axis*.49f,.032f*size,.091f*size,core,edge);
    for (float s:{-1.f,1.f}) {
        const P barb=tip-axis*.53f+wing*(.23f*s);
        c.glow.tri(tip-axis*.1f,barb,tip-axis*.85f,core,edge,clear);
        c.strip(barb,tip-axis*.23f,.028f*size,.012f*size,edge,core);
    }
    c.halo(tip,.19f*size,edge,1.f,6);
}

void pin(Canvas& c,const Player& p,float gain,bool detail,bool own) {
    const P foot=lift(p.pin);
    const float ticks=std::min(36.f,float(p.pinTicks));
    if (installed(p,Mutation::Scissor)) {
        ghost(c,p.pin,p.pos-p.pin,gain*(.4f+.23f*sat(ticks/10.f)),detail);
    } else if (installed(p,Mutation::Recall)) {
        const P direction=unit(lift(p.pos-p.pin,0.f));
        const P point=foot+Up*.96f;
        slug(c,point+direction*.23f,direction,.97f,Brass,gain);
        // Only the owner sees the changing bearing. This dim, depth-tested
        // thread carries no target marker. The release has a clipped stop.
        if (own && lengthSq(p.pos-p.pin)>sq(.68f)) {
            const P end=lift(p.pos,1.01f);
            const int steps=detail?16:10;
            for (int i=0;i<steps;++i) {
                const float u=float(i)/float(steps),v=float(i+1)/float(steps);
                const float front=1.f-smooth(std::abs(u-(1.f-ticks/36.f))*5.f);
                const auto m=plasma(Brass.core,1.71f,gain*(.49f+.38f*front));
                c.strip(between(point,end,u),between(point,end,v),.014f+.01f*front,.014f,m,m);
            }
        }
        for (float s:{-1.f,1.f}) {
            const P a=point+c.right*s*(.32f+ticks*.005f);
            c.strip(a,a+c.up*.22f,.043f,.021f,plasma(Arc.rim,2.31f,gain),plasma(Arc.core,2.7f,gain));
            if (detail) c.strip(a,a-c.up*.34f,.043f,.012f,plasma(Arc.rim,1.84f,gain),plasma(Arc.wake,.6f,0));
        }
    } else {
        // The four jaws close as the fuse burns. A disc would promise
        // exact reach even when a guest missed the pressure sample.
        const float heat=1.f-ticks/36.f;
        const Mat amber=plasma(Brass.rim,1.96f,gain),hot=plasma(Brass.core,2.72f,gain);
        const Mat dim=plasma(Ember.wake,1.07f,0);
        for (int i=0;i<4;++i) {
            const P d=radial(Pi*.5f*float(i)), wing=cross3(d,Up)*.18f;
            const P shoe=foot+d*(.82f-.5f*heat),top=shoe+Up*(.33f+.42f*heat);
            c.glow.quad(shoe-wing,top-wing,top+wing,shoe+wing,dim,amber,amber,dim);
            c.strip(top-wing,top+wing,.036f,.036f,hot,hot);
            if (detail) c.strip(top,top-d*.19f+Up*.16f,.12f,.044f,amber,hot);
        }
        c.halo(foot+Up*.31f,.37f,plasma(Ember.rim,1.63f,gain),1.f+heat);
    }
}

// A hot cut with a translucent fold. Width and colour share samples so a
// silhouette survives low bloom and a shallow camera. Keep the tip sharp.
template<class Path>
void ribbon(Canvas& c,Path path,P fold,int steps,float width,Palette col,float gain,bool detail) {
    P edge=path(0.f),hem=edge;
    Mat prev=plasma(col.wake,.71f,0);
    const Mat cold=prev;
    float half=0.f;
    for (int k=1;k<=steps;++k) {
        const float f=float(k)/float(steps);
        const float belly=4.f*f*(1.f-f);
        const float thickness=width*belly*(.35f+f);
        const P next=path(f),back=next+fold*belly;
        const Mat m=plasma(mix(col.rim,col.core,sq(f)),2.45f,gain*sat(f*2.36f));
        c.strip(edge,next,half,thickness,prev,m);
        c.glow.quad(edge,hem,back,next,prev,cold,cold,m);
        if (detail && k>steps/3 && k<steps)
            c.strip(between(edge,hem,.72f),between(next,back,.72f),.011f,.011f,
                    plasma(col.rim,1.45f,gain*.71f),plasma(col.mote,1.71f,gain*.61f));
        edge=next; hem=back; half=thickness; prev=m;
    }
}

// Hot scale peels into two differently lit faces as it turns. Reconstruct
// the flight analytically from age, including the tangent of its short tail.
void chips(Canvas& c,P root,P axis,float spread,float reach,Palette col,U key,
           float t,float gain,int count) {
    const float heading=std::atan2(axis.z,axis.x);
    for (int i=0;i<count;++i) {
        Random rnd{key+U(i)*757U};
        const float a=heading+spread*(2.f*((float(i)+rnd.sample())/float(count))-1.f);
        const P dir=radial(a),side=cross3(dir,Up);
        const float u=sat((.034f+t)*rnd.range(.93f,1.31f));
        if (u>=1.f) continue;
        const float speed=rnd.range(.48f,1.f)*reach, h=rnd.range(.41f,1.36f);
        const float spin=rnd.range(3.f,8.f),roll=rnd.range(-1.f,1.f)+u*spin;
        const P p=root+dir*(speed*u*(1.75f-.75f*u))+Up*(4.f*h*u*(1.f-u));
        const P vel=dir*(speed*(1.75f-1.5f*u))+Up*(4.f*h*(1.f-2.f*u));
        const float r=rnd.range(.055f,.146f)*(1.f-.55f*u);
        const P wing=(side*std::cos(roll)+Up*std::sin(roll))*r;
        const P point=p+dir*r,heel=p-dir*(r*1.32f);
        const Mat lip=plasma(i%3?col.rim:col.mote,2.53f,gain*(1.f-sq(u)));
        const Mat tip=plasma(col.core,3.14f,gain*(1.f-sq(u))),cold=plasma(col.wake,.89f,0);
        c.glow.tri(point,p+wing,heel,tip,lip,cold);
        c.glow.tri(point,heel,p-wing*.57f,lip,cold,lip);
        c.strip(p,p-vel*std::min(.112f,u),r*.44f,.002f,lip,cold);
    }
}

struct Stroke {
    Canvas& c;
    const P a,b; // floor samples at the time of release
    const Palette col;
    const U key;
    const float t,gain,height,sourceHeight;
    const bool detail,lit;

    void lamp(P p,Color hue,float radius,float power) const {
        if (lit) c.light(p,hue,radius,gain*power);
    }

    // The two mirrored edges run in opposite directions. Their bulges
    // trade sides at centre, inside the .95 m half-width of the dash.
    void scissor() const {
        const P side=cross3(unit(b-a),Up),mid=between(a,b,.5f)+Up*.83f;
        const float close=out(t/.47f),withdraw=smooth((t-.27f)/.69f);
        const float echo=1.f-smooth(t/.48f);
        if (echo>.01f) ghost(c,{a.x,a.z},{b.x-a.x,b.z-a.z},.68f*gain*echo,detail,close);
        for (float s:{-1.f,1.f}) {
            Palette ink=s>0.f?col:Echo;
            ink.core=Brass.core;
            ink.rim=mix(ink.rim,Brass.core,.47f);
            const auto path=[&](float u) {
                const float f=lerp(.39f*withdraw,1.f-.25f*withdraw,u);
                const float x=s>0.f?f:1.f-f;
                const float w=4.f*f*(1.f-f);
                return between(a,b,x)+side*(s*(.71f-1.22f*close+.24f*(2.f*x-1.f))*w)+
                       Up*(.48f+.31f*w+.39f*f+.16f*s);
            };
            ribbon(c,path,(side*s-Up*.42f)*(.29f-.11f*withdraw),detail?17:9,.058f,ink,gain,detail);
            const P p=path(.76f);
            c.streak(p,path(.51f),.15f,plasma(ink.rim,1.52f,gain),plasma(ink.wake,.62f,0));
        }
        const float flash=1.f-smooth(t/.53f);
        c.halo(mid,.47f,plasma(Echo.core,1.68f,flash*gain),.51f);
        chips(c,mid,side,Pi,1.28f,col,key,t,gain,detail?10:4);
        lamp(mid,Echo.rim,2.87f,.63f+1.06f*flash);
    }

    // One cleaver passes through the prey's shoulder. A single slanted
    // bevel, no circular shock or secondary lane on the road.
    void guillotine() const {
        const P mark={b.x,height,b.z};
        const P x=c.right*(dot3(b-a,c.right)<0?-1.f:1.f);
        const float descent=out(t/.42f),rise=smooth((t-.42f)/.58f);
        const P hit=mark-c.view*.39f;
        const P point=hit+x*(.34f+.34f*descent)-c.up*(.08f+.78f*descent);
        const P heel=point-x*1.52f+c.up*.97f;
        const P drop=(Up*1.87f+c.up*.96f-x*.39f)*(1.f-.72f*rise);
        const auto path=[&](float f) {
            return between(heel,point,f)-c.up*(f*(1.f-f)*.54f);
        };
        ribbon(c,path,drop*.42f,detail?12:6,.076f,col,gain,detail);
        const Mat hot=plasma(Brass.core,3.34f,gain),cold=plasma(col.wake,.69f,0);
        for (float f:{.08f,.71f,.91f}) {
            const P p=path(f);
            c.strip(p,p+drop*(.76f+.34f*f),f<.5f?.073f:.039f,.01f,hot,cold);
        }
        c.streak(point,point+drop,.19f,plasma(col.rim,2.37f,gain),cold);
        chips(c,hit,unit(b-a),1.36f,1.21f,Brass,key,t,gain,detail?10:4);
        lamp(mark,col.rim,2.16f,1.93f*(1.f-.71f*descent));
    }

    // Match the 13-tick throw. The pressure wake retains the original,
    // wall-clipped route even when the first blow launches only debris.
    void scrap(float age) const {
        const P axis=unit(b-a),side=cross3(axis,Up);
        constexpr float flight=13.f*TickDt;
        const float run=out(age/flight),start=.79f*smooth((t-.22f)/.72f);
        const P end=b+Up*height;
        for (float sign:{-1.f,1.f}) {
            const P s=side*sign;
            const auto path=[&](float f) {
                const float u=lerp(start,1.f,f);
                return between(a,b,u)+s*(.62f-.34f*u)+Up*((.32f+.19f*sign)+.36f*u);
            };
            ribbon(c,path,s*.22f+Up*.17f,detail?10:6,.046f,Brass,gain,detail);
            for (int i=0;i<(detail?4:2);++i) {
                const float u=.23f+.76f*run-.163f*float(i);
                if (u<start || u<.08f) continue;
                const P knuckle=between(a,b,u)+Up*.68f+s*.38f;
                const P wing=s*(.62f-.07f*float(i))-axis*std::min(.42f,u*mag(b-a));
                const Mat live=plasma(col.rim,2.26f,gain),hot=plasma(Brass.core,2.89f,gain);
                c.strip(knuckle,knuckle+wing,.063f,.019f,hot,live);
                c.glow.tri(knuckle,knuckle+wing,knuckle+wing*.58f+Up*.33f,live,hot,plasma(Brass.wake,.92f,0));
            }
        }
        // Reuse the barrier's six broken bevels. They travel with the
        // thrown mass, then split on landing without drawing a second body.
        const float arc=4.f*run*(1.f-run),open=out((t-.39f)/.52f);
        const P load=between(a+Up*.93f,end,run)+Up*(.57f*arc);
        const Mat plate=plasma(Guard.rim,1.91f,gain*(1.f-open));
        const Mat clear=plasma(Guard.wake,.81f,0);
        if (open<1.f) for (int i=0;i<6;++i) {
            const float theta=Tau*float(i)/6.f+run*1.19f;
            const P radial=side*std::cos(theta)+Up*std::sin(theta);
            const P wing=cross3(axis,radial)*(.24f-.081f*open);
            const P edge=load+radial*(.63f+.47f*open-.19f*arc);
            const P nose=edge+axis*(.14f+.17f*arc)-radial*.18f;
            const P heel=edge-axis*(.61f+.29f*arc)+radial*.18f;
            c.glow.quad(nose,edge+wing,heel,edge-wing,plate,plate,clear,plate);
            c.strip(edge+wing,nose,.028f,.041f,plate,plasma(Guard.core,2.43f,gain*(1.f-open)));
            if (detail) c.strip(edge-wing,heel,.021f,.009f,plate,clear);
        }
        const float landing=sat((age-flight)/flight);
        if (age+1.e-6f>=flight) chips(c,b,axis,1.52f,1.97f,Brass,key,landing,gain,detail?15:6);
        c.halo(load,.59f,plasma(Brass.rim,1.73f,gain*(.53f+.47f*run)),.63f);
        lamp(load,Brass.rim,3.2f,1.24f+.46f*run);
    }

    // Four heated dies from the planted pin peel outwards. The quenched
    // faces stay open, with a flash of the selected circuit on the seam.
    void foundry() const {
        const float liftOff=4.f*t*(1.f-t),travel=out(t*1.68f);
        const Mat hot=plasma(Brass.core,3.19f,gain),edge=plasma(Ember.rim,2.31f,gain);
        const Mat cold=plasma(Ember.wake,.71f,0);
        for (int i=0;i<4;++i) {
            const P d=radial(Pi*.5f*float(i)),side=cross3(d,Up);
            const P front=b+d*(.38f+3.03f*travel);
            const P root=front-d*(.21f+1.21f*liftOff)+Up*(.36f+liftOff*(i%2?.68f:1.21f));
            const P rim=side*(.32f+.28f*liftOff);
            const P back=(Up*std::cos(3.8f*t)-d*std::sin(3.8f*t))*.71f;
            c.glow.quad(root-rim,root+rim,root+rim+back,root-rim+back,edge,edge,cold,cold);
            c.line(root-rim,root+rim,.037f,hot);
            const P gap=between(b,front,.53f)+side*(.77f*travel)+Up*.21f;
            c.billow(gap,.47f,.62f,.27f,.66f,gain*.77f,key+U(i)*59U);
            if (detail) {
                const P jet=gap+d*(.37f+.83f*travel)+Up*(1.21f*liftOff);
                c.streak(gap,jet,.161f,edge,cold);
                c.strip(gap,jet,.041f,.006f,hot,cold);
            }
            for (float sign:{-1.f,1.f}) {
                const P corner=root+rim*sign;
                c.strip(corner,corner+back,.038f,.012f,hot,cold);
                c.strip(front,front+side*(.83f*sign)-d*.18f,.061f,.012f,edge,cold);
                if (detail) c.streak(corner,corner-d*.91f+Up*.37f,.17f,plasma(col.rim,1.88f,gain),cold);
            }
        }
        c.halo(b+Up*.55f,.93f,plasma(Ember.rim,2.19f,gain*(1.f-travel)),1.53f);
        chips(c,b,East,Pi,3.4f,Brass,key,t,gain,detail?24:9);
        lamp(b+Up*(.58f+.79f*liftOff),Ember.rim,3.68f,1.86f-.97f*travel);
    }

    // The rail already drew the outgoing shot. Return exactly to the
    // published stop, including an obstruction between the slug and Sable.
    void recall() const {
        const P axis=unit(b-a),side=cross3(axis,Up);
        const P from=a+Up*.96f,to=b+Up*.96f;
        const float slide=out(t/.72f),tail=smooth((t-.28f)/.72f);
        const P shot=between(from,to,slide);
        const float bend=std::min(.33f,.16f*mag(b-a));
        for (float s:{-1.f,1.f}) {
            const auto path=[&](float f) {
                const float u=lerp(tail,1.f,f);
                const float angle=Tau*(u-.61f*slide);
                const float flare=1.f-smooth(std::abs(u-slide)*3.2f);
                return between(from,to,u)+(side*std::cos(angle)+Up*std::sin(angle))*
                       (4.f*u*(1.f-u)*s*bend*(.33f+.67f*flare));
            };
            ribbon(c,path,-side*(s*.09f),detail?15:8,.031f,s>0.f?col:Brass,gain*.84f,detail);
        }
        slug(c,shot+axis*(std::min(.23f,mag(to-from))*(1.f-slide)),axis,1.07f,Brass,gain);
        if (detail) chips(c,from,axis,.74f,1.25f,col,key,t,gain,6);
        lamp(shot,col.rim,2.08f,1.18f);
    }

    void ricochet() const {
        const P origin=a+Up*.83f,target={b.x,height,b.z};
        const P axis=unit(target-origin),wing=unit(cross3(axis,c.view),c.up);
        const float f=out(t/.58f),tail=smooth((t-.2f)/.79f);
        const auto path=[&](float u) {return between(origin,target,lerp(tail,1.f,u));};
        ribbon(c,path,wing*.13f,detail?10:6,.049f,col,gain,detail);
        const Mat hot=plasma(Brass.core,3.61f,gain),edge=plasma(Brass.rim,2.26f,gain);
        for (float s:{-1.f,1.f}) {
            const P tip=origin+wing*(s*(.46f+.28f*f));
            c.glow.tri(origin,tip,tip-axis*.28f,hot,edge,plasma(col.rim,1.4f,0));
            c.strip(origin,tip,.059f,.013f,hot,edge);
            const P p=between(origin,target,f);
            c.streak(p,p-axis*.48f+wing*(s*.19f),.078f,hot,plasma(col.wake,.67f,0));
        }
        chips(c,target,unit(b-a),1.17f,1.46f,Brass,key,t,gain,detail?9:4);
        lamp(between(origin,target,f),col.rim,2.32f,1.29f);
    }

    // Each dogleg kinks at the same world point throughout the hop.
    // Hairline barbs peel off the leader and die without touching a prey.
    void spark() const {
        // Keep short, foreshortened hops on the visible face of a large
        // pack. Move along the orthographic sight line only, preserving
        // both projected contacts and the world position of the lamp.
        const P contact{b.x,height,b.z};
        const auto surface=[&](P p) {
            return p-c.view*std::clamp(.44f+.77f*p.y,.79f,1.92f);
        };
        const P start=surface({a.x,sourceHeight,a.z}),end=surface(contact);
        const P across=unit(cross3(end-start,c.view),c.right);
        const float spread=std::min(.38f,.15f*mag(end-start)),pulse=out(t/.69f);
        const int n=detail?18:9;
        P prev=start;
        const Mat fade=plasma(Arc.wake,.53f,0);
        for (int i=1;i<=n;++i) {
            const float u=float(i)/float(n),body=4.f*u*(1.f-u);
            const U seed=key+U(i*18/n);
            const float amp=spread*(noise(seed)*1.58f-.79f+.48f*std::sin(13.7f*u))*body;
            const P p=between(start,end,u)+across*amp+Up*(body*spread*.49f);
            const float f=1.f-smooth(std::abs(pulse-u)*4.51f);
            const Mat wire=plasma(mix(Arc.mote,Arc.core,.63f+.37f*f),3.46f,gain*(.86f-.51f*t+.22f*f));
            const Mat blue=plasma(Arc.rim,1.75f,gain*(.31f+.53f*f));
            const float w=(.012f+.009f*noise(seed+51U))*(1.f+.53f*f);
            c.strip(prev,p,w,w*.71f,wire,wire);
            if (detail || f>.41f) c.streak(prev,p,.068f+.047f*f,blue,blue,.78f);
            if ((i*18/n)%6==4 && spread>.09f) {
                const P barb=across*((amp<0?-1.f:1.f)*spread);
                const P bend=p+barb*.68f+(end-start)*.035f;
                c.strip(p,bend,.016f,.011f,wire,blue);
                c.strip(bend,bend+barb*.33f-(end-start)*.057f,.012f,.003f,blue,fade);
            }
            prev=p;
        }
        c.halo(end,.43f,plasma(Arc.rim,2.05f,gain),.65f,6);
        for (float s:{-1.f,1.f})
            c.streak(end,end+across*(s*(.64f+.29f*t)),.044f-.019f*t,plasma(Arc.core,3.37f,gain),fade);
        lamp(contact,Arc.rim,2.71f,1.52f*(1.f-.71f*t));
    }

    // Outward sheets roll over their hot leading tips. The next beat
    // pulls inward above them, with clear ground between the spouts.
    void fire() const {
        const float sweep=out(t*2.36f),rise=4.f*t*(1.f-t);
        const Mat coal=plasma(Ember.wake,.61f,0),hot=plasma(Ember.core,2.93f,gain);
        const Mat heat=plasma(Ember.rim,1.78f,gain);
        for (int i=0;i<7;++i) {
            const U seed=key+U(i)*71U;
            const float angle=Tau*(float(i)/7.f+noise(key))+.26f*noise(seed);
            const P d=radial(angle),side=cross3(d,Up);
            const float r=.48f+2.72f*sweep;
            const P front=b+d*r;
            const P root=b+d*(r*(.37f+.31f*noise(seed+11U)))+Up*(.14f+.36f*rise);
            const P tip=front+Up*((.59f+.93f*noise(seed+1U))*rise)+side*(.29f*rise);
            const P curl=between(root,tip,.57f)+side*(.26f*rise);
            c.billow(root,.41f+.19f*rise,.48f+.37f*rise,dot3(d,c.right)*.57f,.71f,gain*.87f,seed);
            c.streak(curl,root,.19f,heat,coal,1.36f);
            c.streak(curl,tip,.19f,heat,coal);
            c.strip(curl,tip,.039f,.007f,hot,coal);
            c.strip(front,front-side*.51f-d*.21f,.036f,.008f,heat,coal);
            if (detail) {
                c.billow(curl,.34f,.49f,.64f*dot3(d,c.right),.38f,gain*.68f,seed+2U);
                c.streak(tip,tip-side*.46f-Up*.27f,.055f,hot,coal);
            }
        }
        chips(c,b,East,Pi,3.07f,Ember,key,t,gain,detail?15:6);
        c.billow(b+Up*.42f,.89f,.74f,.13f,.94f,gain*(1.f-t),key+347U);
        lamp(b+Up*.74f,Ember.rim,3.68f,2.21f-1.26f*t);
    }

    // Four torn streamers fall into a narrow, tilted split. The outside
    // ends start at the real 5.4 m reach, then peel up off the floor.
    void rift() const {
        const float pull=out(t/.76f),tail=smooth((t-.14f)/.86f);
        const P throat=b+Up*(.63f+.42f*pull);
        for (int i=0;i<4;++i) {
            const float a0=Pi*.5f*float(i)+noise(key)*Tau;
            const auto path=[&](float f) {
                const float u=lerp(.82f*tail,.48f+.52f*pull,f);
                return b+radial(a0+2.25f*u)*(5.4f-5.16f*u)+Up*(sq(u)*(.57f+.45f*pull));
            };
            ribbon(c,path,Up*(i%2?.22f:.39f),detail?13:7,.041f,Blight,gain*.91f,detail);
            const P tip=path(.93f);
            c.streak(tip,path(.63f),.095f,plasma(Blight.mote,2.21f,gain),plasma(Blight.wake,.67f,0));
            if (detail) for (int j=0;j<3;++j) {
                const float f=.28f+.22f*float(j);
                const P bead=path(f)+Up*(.49f*(1.f-pull)+.084f*float(j));
                c.streak(bead,bead+path(f-.13f)-path(f),.059f,plasma(Blight.mote,2.07f,gain),
                         plasma(Blight.wake,.69f,0));
            }
        }
        const float radius=.89f-.48f*pull;
        for (float s:{-1.f,1.f}) {
            const P spine=(c.up+c.right*.47f)*radius;
            const P tilt=(c.right-c.up*.47f)*(.34f*s*radius);
            const auto path=[&](float u) {
                return throat+spine*(s*(2.f*u-1.f))+tilt*(4.f*u*(1.f-u));
            };
            ribbon(c,path,tilt*.58f,detail?8:4,.039f,Blight,gain,false);
        }
        lamp(throat,Blight.rim,3.27f,.87f+.59f*pull);
    }

    void assist() const {
        const P prey={b.x,height,b.z};
        const float join=out(t/.53f);
        const Mat fade=plasma(Echo.wake,.67f,0);
        if (len2(b-a)>.09f) {
            const P source=a+Up*.95f;
            const auto path=[&](float f) {
                const float u=lerp(.94f*smooth(t/.83f),1.f,f);
                return between(source,prey,u)+Up*(1.77f*u*(1.f-u));
            };
            ribbon(c,path,Up*.083f,detail?12:7,.024f,Echo,gain*.77f,false);
        }
        // Two offset links lock together just above the contact. The
        // centre stays empty for the finisher's own confirmation flash.
        for (float s:{-1.f,1.f}) {
            const P x=c.right*s,y=c.up*s;
            const P joint=prey+c.up*.68f+x*(.82f-.59f*join)+y*.083f;
            const Mat m=plasma(s>0?Brass.rim:Echo.rim,2.39f,gain);
            for (float k:{-1.f,1.f}) {
                const P end=joint+x*.22f+y*(.23f*k);
                c.strip(joint,end,.041f,.058f,plasma(Echo.core,2.43f,gain),m);
                c.strip(end,end-x*.43f,.055f,.021f,m,m);
                if (detail) c.streak(end,end+x*.49f,.081f,m,fade);
            }
        }
        lamp(prey,Echo.rim,1.89f,.81f);
    }

    // These are brief acknowledgements, without a lane or any persistent
    // objective art. The active job owns its own progress and target.
    void street(Reaction kind) const {
        const bool start=kind==Reaction::StreetStart,won=kind==Reaction::StreetWon;
        const Palette ink=start?col:won?Echo:Wound;
        const float move=out(t),split=start?1.f-move:won?.18f*move:move;
        const P root=a+Up*(height+(start?.36f:won?.83f:-.48f)*move);
        const Mat tip=plasma(ink.core,2.07f,gain),edge=plasma(ink.rim,1.71f,gain);
        for (float s:{-1.f,1.f}) {
            const P d=c.right*s;
            const P p=root+d*(.24f+.47f*split);
            if (start) {
                for (float k:{-1.f,1.f}) {
                    const P elbow=p+c.up*(k*.19f);
                    c.strip(p,elbow,.024f,.041f,edge,tip);
                    c.strip(elbow,elbow-d*.11f,.041f,.018f,tip,edge);
                }
            } else {
                const P end=p+c.up*(won?.43f:-.42f)+d*(won?.16f:.23f);
                c.glow.tri(p,end,p-d*.19f,edge,tip,plasma(ink.wake,.69f,0));
                c.strip(p,end,.041f,.016f,edge,tip);
                if (won) c.strip(p-d*.18f,end-d*.25f,.039f,.009f,tip,edge);
            }
        }
    }

    void market(bool empty) const {
        const float rise=out(t);
        for (int i=0;i<3;++i) {
            const float side=float(i-1);
            const P p=b+Up*((empty?3.06f-.47f*rise:2.7f+.73f*rise)-.14f*std::abs(side))+
                      c.right*(side*(.44f-.13f*rise));
            const P x=c.right*(.13f*std::cos(4.44f*t+side)),y=c.up*.19f;
            const Mat soft=plasma(col.wake,1.15f,.48f*gain);
            const Mat edge=plasma(col.rim,2.03f,gain),hot=plasma(col.core,2.52f,gain);
            c.glow.quad(p-x,p+y,p+x,p-y,edge,hot,edge,soft);
            c.strip(p+y,p-x,.017f,.033f,hot,edge);
            c.strip(p-y,p-y-c.up*(.23f+.36f*rise),.041f,.008f,edge,plasma(col.wake,.52f,0));
        }
    }

    void offering() const {
        const float f=out(t/.71f);
        const auto path=[&](float u) {
            return between(a+Up*.6f,b+Up*height,u)+Up*(3.96f*u*(1.f-u));
        };
        ribbon(c,[&](float u){return path(lerp(.91f*smooth(t),1.f,u));},
               -Up*.156f,detail?13:7,.031f,Rupture,gain,false);
        c.halo(path(f),.19f,plasma(Rupture.core,2.1f,gain),1.25f,6);
    }

    void brokenLeg() const {
        const P joint=b+Up*1.61f;
        for (float s:{-1.f,1.f}) {
            const P p=joint+c.right*(s*(.18f+.54f*out(t)));
            c.strip(p+c.up*.26f,p-c.up*.26f,.076f,.021f,plasma(Echo.core,2.41f,gain),plasma(Echo.rim,2.f,gain));
            c.streak(p,p-c.right*(s*.54f),.12f,plasma(Echo.rim,1.93f,gain),plasma(Echo.wake,.83f,0));
        }
        chips(c,joint,unit(b-a),1.72f,1.77f,Echo,key,t,gain,detail?14:5);
        lamp(joint,Echo.rim,2.52f,1.42f);
    }

    void tyrant() const {
        // A broken crown at the origin. The warning pass remains
        // the only source of lanes, radii and imminent edges.
        const float spread=out(t);
        const P crest=a+Up*(height+.51f+.72f*spread);
        const Mat blood=plasma(col.rim,2.03f,gain),bone=plasma(col.core,2.34f,gain);
        const Mat clear=plasma(col.wake,.83f,0);
        for (int i=-2;i<=2;++i) {
            const float n=float(i);
            const P p=crest+c.right*(n*(.28f+.21f*spread))+c.up*(.047f*n*n);
            const P spike=p+c.up*(i%2?.36f:.69f)+c.right*(.17f*n);
            c.glow.tri(p-c.right*.13f,spike,p+c.right*.13f,blood,bone,clear);
            c.strip(p,spike,.056f,.012f,blood,bone);
            c.streak(p,p-c.up*(.37f+.63f*spread),.096f,blood,clear);
        }
        lamp(crest,col.rim,2.54f,1.04f);
    }
};

enum class Beat { Standard, Offering, Break, Empty };
struct Cue {
    Reaction kind{};
    int owner{};
    U key{};
    P a,b;
    Palette col{};
    float height{.89f},sourceHeight{Ground+.79f};
    Beat beat{};
    double age{},life{};
    bool spent{};
    bool active() const { return age+1.e-7<life; }

    void draw(Canvas& c,float share,bool detail,bool lit) const {
        const float t=sat(float(age/life)),gain=share*(spent?.28f:1.f)*(1.f-smooth((t-.36f)/.64f));
        if (gain<.005f) return;
        const Stroke shot{c,a,b,col,key,t,gain,height,sourceHeight,detail&&!spent,lit&&!spent};
        switch (kind) {
            case Reaction::Scissor: shot.scissor(); break;
            case Reaction::Guillotine: shot.guillotine(); break;
            case Reaction::Scrap: shot.scrap(float(age)); break;
            case Reaction::Foundry: shot.foundry(); break;
            case Reaction::Recall: shot.recall(); break;
            case Reaction::Ricochet: shot.ricochet(); break;
            case Reaction::SparkRun: shot.spark(); break;
            case Reaction::Fireburst: shot.fire(); break;
            case Reaction::GravityRift: shot.rift(); break;
            case Reaction::Assist: shot.assist(); break;
            case Reaction::StreetStart:
            case Reaction::StreetWon:
            case Reaction::StreetLost: shot.street(kind); break;
            case Reaction::Market: shot.market(beat==Beat::Empty); break;
            case Reaction::Tyrant:
                if (beat==Beat::Offering) shot.offering();
                else if (beat==Beat::Break) shot.brokenLeg();
                else shot.tyrant();
                break;
            default: break;
        }
    }
};

struct Releases {
    // Keep the complete 4-tick hop cadence, each mutation and each reactor
    // stage separate. A busy teammate cannot evict the local diver's cue.
    enum { Weapon, Twin, Flame, Rift, Assist, Trade, Spark, Stride=Spark+3,
           Street=Stride*MaxPlayers, Crown, Capacity=Crown+4 };
    std::array<Cue,Capacity> cues{};
    int count{};

    void advance(float dt) {
        if (!count) return;
        count=0;
        for (auto& q:cues) if (q.active()) {
            q.age+=dt;
            count+=q.active();
        }
    }
    bool active(const State& s) const {
        return count || (s.phase==RunPhase::Combat && std::any_of(s.players.begin(),s.players.end(),pinned));
    }

    void begin(const State& frame,const Event& event,Reaction kind,U seed,float seconds) {
        if (!usable(event.from) || !usable(event.to) || event.element>Element::Corruption ||
            lengthSq(event.to-event.from)>sq(float(MapSize))) return;
        const bool targeted=kind==Reaction::Guillotine || kind==Reaction::Scrap ||
            kind==Reaction::Ricochet || kind==Reaction::SparkRun || kind==Reaction::Assist ||
            kind==Reaction::Tyrant || (kind>=Reaction::StreetStart && kind<=Reaction::StreetLost);
        const Enemy* body=targeted && event.id ? findEnemy(frame,event.id) : nullptr;
        Cue q{kind,event.slot,seed,lift(event.from),lift(event.to),energy(event.element)};
        if (body) q.height=std::clamp(monsterHeight(*body,frame.tyrant)*.57f,.51f,2.87f);
        const int base=event.slot*Stride;
        int dest=base+Weapon,n=1;
        switch (kind) {
            case Reaction::Scissor: q.life=.39; break;
            case Reaction::Guillotine: dest=base+Twin; q.life=.34; break;
            case Reaction::Scrap: q.life=.43; break;
            case Reaction::Foundry: dest=base+Twin; q.life=.49; break;
            case Reaction::Recall: q.life=.33; break;
            case Reaction::Ricochet: dest=base+Twin; q.life=.26; break;
            case Reaction::SparkRun:
                dest=base+Spark;
                n=3; q.life=.18;
                // A short hop out of a tall enemy leaves at the same
                // shoulder as the incoming one, even after compaction.
                for (int i=0;i<n;++i) {
                    const auto& prev=cues[dest+i];
                    if (prev.active() && !prev.spent && len2(prev.b-q.a)<sq(.08f))
                        q.sourceHeight=prev.height;
                }
                break;
            case Reaction::Fireburst: dest=base+Flame; q.life=.33; break;
            case Reaction::GravityRift: dest=base+Rift; q.life=.42; break;
            case Reaction::Assist: dest=base+Assist; q.life=.35; break;
            case Reaction::StreetStart:
            case Reaction::StreetWon:
            case Reaction::StreetLost:
                dest=Street;
                // Match the living fixture and HUD. Leave amber arrows for roads.
                q.col.core=Echo.core;
                switch (frame.street.kind) {
                    case StreetKind::Storm:
                    case StreetKind::Vault: q.col.rim=pigment(0x70ffd4); break;
                    case StreetKind::Bloom: q.col.rim=pigment(0xce79ff); break;
                    case StreetKind::Hunter: q.col.rim=pigment(0xff5882); break;
                    case StreetKind::Invasion: q.col.rim=pigment(0x47ebff); break;
                    default: q.col.rim=pigment(0xfff4cf); break;
                }
                q.height=body?std::clamp(monsterHeight(*body)+.62f,2.56f,4.13f):2.79f;
                q.life=.54;
                break;
            case Reaction::Market:
                // Blind box receipts are 6 (empty), 7 (Twin Core) or 8
                // (Surge). Only the host knows the outcome of that purchase.
                dest=base+Trade;
                switch (event.id) {
                    case 1: q.col=Brass; break;
                    case 2: case 8: q.col=Echo; break;
                    case 3: q.col=Wound; break;
                    case 4: q.col=Arc; break;
                    case 5: case 7: q.col=Blight; break;
                    case 6:
                        q.beat=Beat::Empty;
                        q.col={pigment(0xb7bfd0),pigment(0x778397),pigment(0x47556f),WHITE};
                        break;
                    default: return;
                }
                q.life=.52;
                break;
            case Reaction::Tyrant: {
                dest=Crown;
                q.life=.48;
                q.col=Rupture;
                if (frame.tyrant!=Tyrant::None) q.col.rim=tyrantAura(frame.tyrant);
                const bool boss=body && body->kind==EnemyKind::Boss;
                if (frame.tyrant==Tyrant::Engine && boss && body->action==EnemyAction::Recover &&
                    body->duration>=1.7f) q.beat=Beat::Break;
                if (frame.tyrant==Tyrant::Prophet) {
                    // Up to four sacrifices may arrive together. The earlier
                    // preview can have no boss object in the snapshot.
                    for (int i=0;i<frame.enemyCount;++i) {
                        const auto& pup=frame.enemies[i];
                        if (pup.kind==EnemyKind::Hound && pup.action==EnemyAction::Dead &&
                            lengthSq(pup.pos-event.from)<sq(.12f) && lengthSq(pup.target-event.to)<sq(.12f))
                            q.beat=Beat::Offering;
                    }
                    if (boss && lengthSq(body->pos-event.to)<sq(.58f)) q.beat=Beat::Offering;
                    if (q.beat==Beat::Offering) {
                        n=4;
                        if (boss) {
                            const P bore=monsterMuzzle(*body,seconds,frame.tyrant);
                            q.b+=P{bore.x-body->pos.x,0.f,bore.z-body->pos.z};
                            q.height=bore.y-Ground;
                        }
                    }
                }
                if (boss && q.beat==Beat::Standard)
                    q.height=monsterHeight(*body,frame.tyrant)*.84f;
                break;
            }
            default: return;
        }
        auto* slot=&cues[dest];
        for (int i=0;i<n;++i) {
            auto& old=cues[dest+i];
            if (old.active() && old.kind==kind && old.age<.042 &&
                len2(old.a-q.a)+len2(old.b-q.b)<sq(.08f)) return;
            if (!old.active() || (slot->active() && old.age>slot->age)) slot=&old;
        }
        // Only the newest link of this seat's reactor lights the street.
        // The displaced strokes finish their motion as dim afterimages.
        if (kind>=Reaction::SparkRun && kind<=Reaction::GravityRift) {
            for (int i=Flame;i<Stride;++i) {
                auto& r=cues[base+i];
                if (r.kind>=Reaction::SparkRun && r.kind<=Reaction::GravityRift) r.spent=true;
            }
        }
        count+=!slot->active();
        *slot=q;
    }

    template<class Layer>
    void draw(Canvas& c,const State& frame,int local,bool high,Layer layer) const {
        const bool busy=frame.enemyCount>=64 || frame.hazardCount>24 || count>8;
        const auto lightLimit=c.lights.size()+(high&&!busy?6u:3u);
        const float share=std::sqrt(4.f/float(std::max(4,count)));
        const auto emit=[&](const Cue& q,bool primary=false) {
            if (!q.active()) return;
            const bool shared=q.kind==Reaction::Tyrant || (q.kind>=Reaction::StreetStart && q.kind<=Reaction::StreetLost);
            const bool own=q.owner==local;
            const bool bot=(frame.bots&(1u<<q.owner))!=0;
            const float seatGain=own?.9f:bot?1.f:.64f;
            const float weight=shared || (primary && own) ? 1.f : seatGain*std::max(primary?.73f:.43f,share);
            const bool detail=high && (!busy || (primary && own));
            layer(shared?local:q.owner,[&] { q.draw(c,weight,detail,c.lights.size()<lightLimit); });
        };
        // Spend practical lights on the observer's attack first. All other
        // strokes remain self-luminous when the renderer drops a light.
        // A fused pair can release in the same snapshot, in either order.
        const auto weapons=[&](int seat) {
            emit(cues[seat*Stride+Weapon],true);
            emit(cues[seat*Stride+Twin],true);
        };
        weapons(local);
        for (int i=Crown;i<Capacity;++i) emit(cues[i],true);
        for (int n=0;n<MaxPlayers;++n) {
            const int seat=(local+n)%MaxPlayers;
            const auto& p=frame.players[seat];
            if (frame.phase==RunPhase::Combat && pinned(p))
                layer(seat,[&]{pin(c,p,seat==local?.96f:.53f,high&&!busy,seat==local);});
            if (n) weapons(seat);
            for (int i=Flame;i<Stride;++i) emit(cues[seat*Stride+i]);
        }
        emit(cues[Street]);
    }
};
} // namespace overdrive_fx

