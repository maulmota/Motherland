// Sable | Surveyor, carrying a folding twin-rail induction carbine.
// Included by hero.cpp inside its private namespace to share the IK, livery,
// weathering and hard-surface tools. All local lengths are in metres.
namespace sable {

constexpr float muzzle=1.413f, stock=.31f, support=.358f;
constexpr float halfWaist=.111f;
constexpr Mat basalt=paint(0x11242e,.098f,Surface::Cloth);
constexpr Mat canvas=paint(0x267783,.17f,Surface::Cloth);
constexpr Mat seal=paint(0x1a5266,.085f,Surface::Metal);
constexpr Mat copper=paint(0xc68a4e,.117f,Surface::Metal);
constexpr Mat brass=paint(0xf2be72,.135f,Surface::Metal);
constexpr Mat bone=paint(0xede1c3);
constexpr Mat chalkcloth=paint(0xe7d9ba,.174f,Surface::Cloth);
constexpr Mat carbon=paint(0x17191f,.094f,Surface::Cloth);
constexpr Mat smoke=paint(0x203743,.142f,Surface::Cloth);
constexpr Livery survey=kit(0xa064f4,0xe7aeff,0x46287b,1,1,1,1,.03f);

struct Aim {
    float run{}, sight{}, brace{}, kick{}, thrust{}, power{};
    float slide{}, kneel{}, barrelYaw{}, elevation{}, roll{};
};

Aim target(const Player& p,float t,float seconds) {
    Aim a;
    const bool shot=p.action==Action::Attack;
    const bool cast=p.action==Action::Cast;
    const bool heavy=shot && p.combo==2;
    const bool dash=p.action==Action::Dash;
    const bool down=p.action==Action::Down;
    const float cycle=p.stride/3.2f*tau;
    a.run=(dash||down) ? 0.f:ramp(.05f,3.2f,length(p.vel));
    a.slide=dash?pulse(0,.192f,.692f,1,t):0.f;
    a.kneel=down?1.f:0.f;
    const float release=cast?diverCastPhase(p.diver):diverAttackPhase(p.diver,p.combo);
    if (cast || shot) {
        const float chamber=cast?.266f:heavy?.20f:.143f;
        const float t0=cast?.58f:.54f;
        const float root=pulse(0,chamber,t0,.997f,t);
        a.sight=cast ? root:std::max(root,pulse(0,release,release,.87f,t));
        // Remain shouldered through contact. The muzzle first climbs after
        // the simulation has fired. A small counterstroke settles the cheek.
        const float hold=release+(cast?.038f:heavy?.05f:.071f);
        const float flash=pulse(release-.054f,release,hold,release+.243f,t);
        const float kick=pulse(hold,hold+.104f,hold+.12f,cast?.84f:.76f,t);
        const float rebound=pulse(cast?.68f:.55f,cast?.82f:.72f,.839f,.998f,t);
        const float amount=cast?1.f:heavy?.74f:p.combo==1?.388f:.326f;
        a.kick=(kick-.21f*rebound)*amount;
        a.thrust=kick*amount;
        a.brace=root*(cast?1.f:heavy?.57f:.223f);
        a.power=std::max(flash,root*(cast?.82f:heavy?.416f:.184f));
    }
    if(p.showcase && p.action==Action::Idle) {
        a.sight=1.f;
        a.brace=.73f;
    }
    // The ready posture is a low patrol carry. The gun drops inward as
    // Sable slides under fire, then levels in the last part of recovery.
    const float breathe=std::sin(seconds*2.56f);
    const float carry=1-a.sight;
    a.barrelYaw=carry*(.012f+.018f*a.run*std::sin(cycle))+.018f*a.kick-.338f*a.slide-.128f*a.kneel;
    a.elevation=carry*(-.091f+.016f*breathe-.095f*a.run+.036f*a.run*std::cos(2*cycle))
                +.218f*a.kick-.134f*a.slide-.17f*a.kneel;
    a.roll=carry*(-.079f+.055f*a.run*std::sin(cycle))-.029f*a.kick-.69f*a.slide-.352f*a.kneel;
    return a;
}

void handover(Aim& a,const Player& p,float t,float seconds) {
    const auto& f=p.from;
    if(f.end<=f.begin||t>=f.end||(p.action!=Action::Attack&&p.action!=Action::Cast))return;
    Player old=p;
    old.action=f.action;old.combo=f.combo;old.chain=f.chain;old.vel=f.vel;
    old.stride=f.stride;old.phase=f.phase;
    const Aim b=target(old,f.phase,seconds);
    const float x=ramp(f.begin,std::min(f.end,.18f),t);
    a.run=mix(b.run,a.run,x);
    a.sight=mix(b.sight,a.sight,x);
    a.brace=mix(b.brace,a.brace,x);
    a.kick=mix(b.kick,a.kick,x);
    a.thrust=mix(b.thrust,a.thrust,x);
    a.roll=mix(b.roll,a.roll,x);
    a.barrelYaw=mix(b.barrelYaw,a.barrelYaw,x);
    a.elevation=mix(b.elevation,a.elevation,x);
}

Frame rifleFrame(const Rig& s){
    const auto& b=s.blade;
    const V f=unit(b.tip-b.base);
    return {b.base,cross(f,b.edge),b.edge,f};
}

// Solve the knee on the circle defined by the fixed thigh and shin lengths.
// When retreating diagonally, use the nearest pole that keeps the kneecap
// clear of the other thigh. The ankle and planted sole never move here.
V kneePole(V hip,V ankle,V front,V outward) {
    const V delta=ankle-hip;
    const float d=Vector3Length(delta);
    const V axis=delta/d;
    const float u=(thigh*thigh-shin*shin+d*d)*.5f/d;
    const float radius=std::sqrt(std::max(0.f,thigh*thigh-u*u));
    const V centre=hip+axis*u;
    const V want=unit(project(front+outward*.259f,axis),outward);
    const V lateral=project(outward,axis);
    const float width=radius*Vector3Length(lateral);
    if(width<.0001f)return centre+want*radius;
    const V normal=unit(lateral);
    const float margin=(-.003f-dp(centre-hip,outward))/width;
    const float bend=dp(want,normal);
    if(bend>=margin+.12f)return centre+want*radius;
    const float soft=std::max(0.f,.12f-std::abs(margin-bend));
    const float x=std::clamp(std::max(bend,margin)+soft*soft/.48f,-1.f,1.f);
    const V forward=unit(project(want,normal),project(front,axis));
    return centre+(normal*x+forward*std::sqrt(1-x*x))*radius;
}

Rig solve(const Player& p,float time,float phase,bool full) {
    Rig s{};
    const float t=sat(phase<0?p.phase:phase);
    Aim a=target(p,t,time);
    handover(a,p,t,time);
    s.blade.power=a.power;
    s.run=a.run;
    const V root{p.pos.x,0,p.pos.z};
    const V f=direction(p.yaw),r=rightOf(f);
    const V movement=unit({p.vel.x,0,p.vel.z},f);
    const float lateral=dp(r,movement),forward=dp(f,movement);
    const float cycle=p.stride/3.2f;
    s.gait=cycle*tau;
    const float bob=std::cos((cycle-.15f)*tau*2);
    const float step=std::sin((cycle-.15f)*tau);
    const float breathe=std::sin(time*2.56f);
    const float run=a.run, kneel=a.kneel;
    const float rush=a.slide;
    const float hipAngle=p.yaw+.206f+.063f*a.brace+run*(.087f*step+.82f*lateral*(1.f+.70f*forward)-.192f);
    const float load=1.f-.86f*a.sight;
    float y=.94f-.059f*run*bob-.084f*a.brace-.064f*a.thrust
            -.324f*rush-.507f*kneel+.009f*breathe*(1-run);
    s.hips=facing(root+f*(.05f*a.brace-.046f*a.kick+.071f*rush)
                      +r*(.032f*run*step-.04f*a.brace),hipAngle,0);
    // Feet use distance, independent of the carbine phase. On a lateral
    // strafe the feet run on separate fore/aft tracks, not through each other.
    for(int i=0;i<2;i++){
        const float hand=i?1.f:-1.f;
        Step stride=runningStep(cycle+.5f*i);
        // Shorten the crossover step in a sideways retreat. The middle
        // .64 m of contact keeps the same distance as the root motion.
        const float strideLimit=.32f;
        const float extra=std::max(0.f,std::abs(stride.travel)-strideLimit);
        const float crossStep=ramp(.15f,.856f,std::abs(lateral))*(1-ramp(.0f,.8f,forward));
        const float trim=extra*extra/(.095f+extra)*crossStep;
        stride.travel-=std::copysign(trim,stride.travel);
        stride.height+=trim*.27f;
        V stance=(r*(.178f+.052f*a.brace)-f*(.293f+.051f*a.brace))*hand;
        if(p.showcase&&p.action==Action::Idle)
            stance=(r*.116f-f*.435f)*hand;
        stance=mix(stance,r*(hand*.186f)-f*(.395f*hand),rush);
        if(kneel>0)stance=r*(hand*.194f)+f*(i?-.246f:.492f);
        const V track=(r*(.158f+.034f*lateral*lateral)-f*(.172f*lateral))*hand+movement*stride.travel;
        stance=mix(stance,track,run);
        float tilt=stride.roll*run*.88f+(i?.91f*rush+.81f*kneel:0.f);
        const float clearance=.126f*std::cos(tilt)+(tilt<0?-.118f:.226f)*std::sin(tilt);
        const float heel=std::max(.126f+stride.height*run*.8f+(i?.198f*rush+.157f*kneel:0.f),clearance);
        const float turn=p.yaw+.074f+hand*.194f+run*(.691f*lateral*(1.f+.6f*forward)-.122f*hand);
        s.boots[i]=facing(root+stance+up*(heel+.001f),turn,tilt);
    }
    // A diagonal retreat crosses the two tracks. Lift the passing boot
    // clear of the planted foot. Blend the lateral correction at toe-off.
    const V between=s.boots[1].p-s.boots[0].p;
    const float overlap=.325f-Vector3Length(between);
    if(overlap>0) {
        const float travel=overlap<.04f?12.5f*overlap*overlap:overlap-.02f;
        const V offset=unit(between,r)*travel;
        const float weight=ramp(-.062f,.062f,between.y);
        s.boots[0].p-=planar(offset)*(1-weight);
        s.boots[1].p+=planar(offset)*weight;
        s.boots[between.y>0?1:0].p.y+=std::abs(offset.y);
    }
    for(int i=0;i<2;i++){
        const V shift=planar(s.boots[i].p-s.hips.p)-s.hips.r*(i?halfWaist:-halfWaist);
        constexpr float m=thigh+shin-.003f;
        const float out=dp(shift,s.hips.r)*(i?1.f:-1.f);
        const float forwardDistance=dp(shift,s.hips.f);
        constexpr float clearance=.011f;
        constexpr float boneAllowance=.008f;
        const float maxForward=std::sqrt(thigh*thigh-clearance*clearance)+
               std::sqrt(std::max(.0025f,shin*shin-(clearance-out)*(clearance-out)))-boneAllowance;
        const float strideHeight=m*m-dp(shift,shift);
        const float kneeHeight=maxForward*maxForward-forwardDistance*forwardDistance;
        const float reach=out>0?strideHeight:std::min(kneeHeight,strideHeight);
        const float ceiling=s.boots[i].p.y+std::sqrt(std::max(.01f,reach));
        const float taper=std::max(0.f,.042f-std::abs(ceiling-y));
        y=std::min(y,ceiling)-taper*taper/.168f;
    }
    s.hips.p+=up*y;
    const float twist=.533f+.078f*a.sight-.065f*a.kick+.117f*run*step*load+.185f*rush;
    const float lean=.176f+.073f*a.brace-.118f*a.kick+.073f*run*load
                    +.393f*rush+.502f*kneel-.076f*sat(p.hurt*6.3f);
    const float bank=-.103f*a.sight+.058f*run*step*load+.103f*rush+.136f*kneel;
    s.chest=facing(s.hips.p,p.yaw+twist,lean,bank);
    s.chest.p=s.chest.at(0,.562f+.005f*breathe,-.012f);
    const Frame& c=s.chest;
    s.shoulders={c.at(-.209f,0,.002f),c.at(.209f,0,.002f)};
    // The recoil pad seats against the trailing shoulder. This is one rigid
    // assembly. The very same hand sockets locate the mesh and IK targets.
    Frame rifle=facing({},p.yaw+a.barrelYaw,-a.elevation,a.roll);
    const V pad=s.shoulders[1]+f*(.082f-.027f*a.thrust)-r*(.037f+.035f*a.sight)
               +up*(.006f+.026f*a.sight-.066f*rush-.055f*kneel);
    rifle.p=pad+rifle.f*stock;
    auto& b=s.blade;
    b.base=rifle.p;
    b.edge=rifle.u;
    b.tip=rifle.at(0,0,muzzle);
    b.rightHand=rifle.at(.003f,-.137f,-.006f);
    b.leftHand=rifle.at(-.023f,-.104f,support);
    if(!full)return s;
    // Rotate the sight line before bending the arms. The hood dips into
    // the scope during a braced shot, with a short counter-nod on recoil.
    const float nod=.093f+.074f*a.sight-.108f*a.kick+.15f*rush+.516f*kneel;
    s.head=facing(c.at(.018f+.034f*a.sight,.237f+.004f*a.sight,.043f-.083f*a.sight),
                  p.yaw+.031f+.023f*run*step*load,nod,bank*.43f+.087f*a.sight);
    for(int i=0;i<2;i++){
        const float hand=i?1.f:-1.f;
        s.joints[i]=s.hips.p+s.hips.r*(halfWaist*hand);
        s.knees[i]=kneePole(s.joints[i],s.boots[i].p,unit(planar(s.boots[i].f),f),s.hips.r*hand);
        // The rear elbow lifts away from the pauldron. The forward elbow
        // stays under the support hand even when the muzzle kicks upward.
        const V hint=i ? r*.85f-up*.53f-f*.31f : r*-.49f-up*.97f-f*.13f;
        s.elbows[i]=hinge(s.shoulders[i],i?b.rightHand:b.leftHand,hint,upperArm,forearm);
    }
    s.wind=std::max({run*.79f,rush,.47f*a.thrust});
    const V flow=movement-f*std::min(0.f,forward);
    s.trail=unit(mix(f,flow,.74f*run)+r*(.19f*std::sin(time*2.14f)),f)*-1.f;
    return s;
}


// Route the two existing feed lines through the new fore-end hardware.
// The wider Ambush manifold seats them outside the two low bores. All
// fittings end behind the muzzle brakes, leaving the sight line clear.
void feed(Geo& g,const Frame& q,const Player& p,float side,const Spectrum& e) {
    const auto at=[&](float x,float y,float z){return q.at(x*side,y,z);};
    if (p.mutation!=Mutation::Recall && p.mutation!=Mutation::Ricochet) {
        if (p.alternate)
            conduit(g,at(.107f,-.046f,.19f),at(.194f,-.12f,.246f),
                    at(.267f,-.12f,.377f),at(.255f,-.083f,.521f),q.u,.016f,copper);
        else
            conduit(g,at(.107f,-.046f,.19f),at(.182f,-.121f,.252f),
                    at(.178f,-.111f,.453f),at(.143f,-.04f,.58f),q.u,.011f,copper);
        return;
    }
    const float root=p.alternate?.283f:.15f;
    const float level=p.alternate?.031f:.044f;
    const V lock=at(root,level,.668f);
    box(g,q,lock,.16f,.136f,.16f,iron);
    if (p.fused) twinKeys(g,lock+q.u*.075f,q.f,q.r,q.u);
    if (p.mutation==Mutation::Recall) {
        // A pair of bowed return cables. The front ferrule lights when
        // the third shot is lodged and awaiting release.
        const V socket=at(root,p.alternate?-.064f:.018f,1.21f);
        conduit(g,lock,at(root+.393f,.09f,.491f),at(root+.393f,.108f,1.286f),
                socket,q.u,.038f,paint(0xadcdc8,.28f,Surface::Metal));
        box(g,q,socket,.112f,.108f,.091f,p.pinTicks?e.iris:brass);
    } else {
        // The deflectors sweep out and back. The inclined silver face
        // and the dark return are visible from opposite sides of a roll.
        const V axis=unit(q.r*side+q.u*.24f);
        const Frame vane{lock,axis,q.f,cross(q.f,axis)};
        billet(g,vane,{{-.034f,.012f},{.154f,-.077f},{.406f,-.134f},{.371f,-.012f},
                       {.019f,.462f},{-.035f,.386f}},.041f,.012f,basalt,knife);
        plate(g,vane,{{.02f,.183f},{.344f,-.088f},{.319f,-.002f},{.011f,.391f}},
              -.038f*side,-.054f*side,paint(0xd6ddd8,.16f,Surface::Metal),.06f);
        g.tube(vane.at(.032f,.422f,-.04f*side),vane.at(.363f,-.024f,-.04f*side),
               .022f,.019f,e.core,6,false);
    }
}

// Ambush keeps the shoulder and sight assembly. The centre bore seats on
// the effects socket. Two lower barrels leave the sight line and the support
// hand clear, with daylight between the three shields in the overhead view.
void scatterRail(Geo& g,const Frame& q,float fire,const Player& p,const Spectrum& e,const Livery& crew) {
    constexpr Mat enamel=paint(0xe49238);
    constexpr Mat steel=paint(0x303b46,.043f,Surface::Metal);
    constexpr Mat bore=paint(0x06090f,0,Surface::Metal);
    constexpr float spacing=.208f, drop=.107f;
    auto block=[&](float x,float y,float z,float w,float h,float d,Mat colour) {
        box(g,q,q.at(x,y,z),w,h,d,colour);
    };
    // The thick cast manifold sits just ahead of the hand stop. The two
    // cheek plates flare out to cover the roots of the low barrels.
    const Frame bridge{q.at(0,0,.626f),q.r,q.u,q.f};
    billet(g,bridge,{{-.288f,-.129f},{-.229f,-.206f},{.229f,-.206f},{.288f,-.129f},
                     {.288f,.006f},{.142f,.119f},{-.142f,.119f},{-.288f,.006f}},
                     .148f,.019f,steel,knife);
    block(0,.117f,.595f,.203f,.028f,.186f,crew.mark);
    block(0,.133f,.598f,.103f,.013f,.138f,black);
    for(int n=0;n<3;n++)
        block((n-1)*.028f,.142f,.598f,.016f,.007f,.094f,n<p.charge?e.core:patina);
    for(float side:{-1.f,1.f}) {
        const Frame cheek{q.at(.264f*side,0,0),q.f,q.u,q.r*-1.f};
        billet(g,cheek,{{.478f,-.112f},{.526f,-.185f},{.767f,-.205f},
                        {.853f,-.122f},{.778f,.015f},{.53f,.021f}},
                        .044f,.012f,enamel,brass);
        // Blackened louvers with a raised lip. Leave the edge of the
        // removable side plate in bare metal around the two locking pins.
        for(int j=0;j<3;j++){
            const float z=.525f+.066f*j;
            const float x=.309f*side;
            g.quad(q.at(x,-.031f,z),q.at(x,-.031f,z+.038f),
                   q.at(x,-.142f,z+.095f),q.at(x,-.142f,z+.057f),black);
            g.quad(q.at(x,-.031f,z),q.at(x,-.142f,z+.057f),
                   q.at(x+.011f*side,-.142f,z+.069f),q.at(x+.011f*side,-.031f,z+.012f),brass);
        }
        for(float z:{.534f,.781f}){
            const V lock=q.at(.308f*side,-.097f,z);
            const V out=q.r*side;
            g.tube(lock-out*.003f,lock+out*.013f,.024f,.018f,steel,6);
            g.tube(lock+out*.013f,lock+out*.016f,.011f,.011f,nickel,5,false);
        }
        // Each livery stripe follows the chamfer of the cast housing.
        const V normal=q.r*(.612f*side)+q.u*.791f;
        const V slope=q.r*.791f-q.u*(.612f*side);
        const Frame shield{q.at(.214f*side,.068f,.62f),slope,q.f*-1.f,normal};
        billet(g,shield,{{-.078f,-.077f},{-.046f,-.124f},{.066f,-.124f},
                         {.076f,.074f},{.039f,.124f},{-.076f,.124f}},
                         .024f,.009f,ivory,knife);
        for(float z:{.047f,-.016f})
            g.obox(shield.at(0,z,.025f),slope*.068f,q.f*(z>0?.026f:.011f),normal*.004f,crew.mark);
        feed(g,q,p,side,e);
    }

    // A single connected extrusion per barrel, including the bevel, recessed
    // emitter and open socket. Octagons keep the flats registered with the
    // moving breech as the rifle rolls through a dash.
    constexpr float k=.41421356f;
    constexpr Vector2 octagon[]{{k,1},{-k,1},{-1,k},{-1,-k},{-k,-1},{k,-1},{1,-k},{1,k}};
    for(int lane=-1;lane<=1;lane++) {
        const float x=spacing*lane,y=lane?-drop:0.f;
        const float end=lane?muzzle-.041f:muzzle;
        const float slide=fire*(lane?.061f:.094f);
        const float collar=end-.202f-slide;
        V last[8]{};
        auto ring=[&](float z,float radius,Mat finish,bool first=false){
            V next[8];
            for(int j=0;j<8;j++){
                const auto [a,b]=octagon[j];
                next[j]=q.at(x+a*radius,y+b*radius,z);
            }
            if(!first)for(int j=0;j<8;j++){
                const int n=(j+1)%8;
                g.quad(last[j],next[j],next[n],last[n],finish);
            }
            std::copy_n(next,8,last);
        };
        ring(.737f,.086f,black,true);
        ring(.832f,.086f,seal);
        ring(.857f,.065f,nickel);
        ring(collar-.081f,.065f,black);
        ring(collar-.059f,.087f,copper);
        ring(collar,.087f,lane?enamel:ivory);
        ring(collar+.009f,.07f,knife);
        ring(end-.173f,.07f,e.core);
        ring(end-.142f,.09f,brass);
        ring(end-.053f,.09f,steel);
        ring(end-.031f,.09f,lane?copper:crew.mark);
        ring(end-.018f,.09f,black);
        ring(end,.074f,nickel);
        ring(end,.062f,brass);
        ring(end-.012f,.054f,bore);
        ring(end-.014f,.043f,e.core);
        ring(end-.067f,.039f,bore);
        for(int j=0;j<8;j++)g.tri(q.at(x,y,end-.071f),last[(j+1)%8],last[j],e.aura);
        // Recoil pulls the painted sleeve back, exposing the induction
        // ring. Short light tracks stay well clear of its full travel.
        const float mid=(.822f+collar-.067f)*.5f;
        const float span=collar-.067f-.822f;
        block(x,y+.067f,mid,.056f,.023f,span,e.core);
        block(x,y+.08f,mid,.016f,.006f,span*.88f,e.peak);
        // Machined gas slots in the muzzle brake, visible from overhead.
        for(int i=0;i<3;i++){
            const float z=end-.126f+i*.027f;
            g.quad(q.at(x-.026f,y+.091f,z),q.at(x+.026f,y+.091f,z+.006f),
                   q.at(x+.026f,y+.091f,z+.019f),q.at(x-.026f,y+.091f,z+.013f),bore);
            g.quad(q.at(x-.026f,y+.091f,z+.013f),q.at(x+.026f,y+.091f,z+.019f),
                   q.at(x+.026f,y+.095f,z+.023f),q.at(x-.026f,y+.095f,z+.017f),knife);
        }
        if(lane){
            block(x+.066f*lane,y,mid,.016f,.039f,span,e.core);
            block(x+.092f*lane,y,end-.096f,.009f,.046f,.049f,crew.mark);
        }
    }
}

// Rail extrusion coordinates run from the breech forward. The black cavity
// and the gold ejector share the position used by the casing particle.
void rail(Geo& g,const Rig& s,const Player& p,const Spectrum& e,const Livery& crew) {
    const Frame q=rifleFrame(s);
    const auto at=[&](float x,float y,float ahead){return q.at(x,y,ahead);};
    const float fire=s.blade.power;
    auto cut=[&](float x,std::initializer_list<Vector2> contour,float thick,float lip,Mat a,Mat b) {
        const Frame plateFrame{at(x,0,0),q.f,q.u,q.r*-1.f};
        billet(g,plateFrame,contour,thick,lip,a,b);
    };
    auto block=[&](float x,float y,float f,float w,float h,float d,Mat m) {
        box(g,q,at(x,y,f),w,h,d,m);
    };
    // A rubber cheek riser, sprung butt and folding stock with a triangular
    // negative space sit over the trigger hand. All follow the recoil pad.
    cut(0,{{-stock,-.134f},{-.255f,-.128f},{-.218f,.023f},{-.259f,.057f},
           {-stock,.051f}},.044f,.008f,rubber,iron);
    cut(0,{{-.27f,-.046f},{-.053f,-.06f},{.016f,.018f},{-.061f,.041f},{-.254f,.037f}},
        .042f,.007f,seal,knife);
    block(0,.043f,-.171f,.074f,.032f,.171f,basalt);
    for(float side:{-1.f,1.f}){
        const float u=side*.028f;
        g.tube(at(u,-.109f,-.277f),at(u,-.058f,-.057f),.012f,.009f,brass,6);
        g.tube(at(u,-.109f,-.277f),at(u,-.083f,-.167f),.017f,.016f,iron,7);
    }
    // The pistol grip and hand stop are exactly centred inside the fists.
    g.tube(at(0,-.215f,-.036f),at(0,-.066f,.018f),.034f,.036f,basalt,8);
    block(0,-.212f,-.036f,.071f,.026f,.081f,copper);
    block(0,-.104f,support,.076f,.063f,.217f,rubber);
    block(0,-.145f,support+.096f,.071f,.058f,.032f,seal);
    g.tube(at(.006f,-.133f,.03f),at(.006f,-.121f,.1f),.009f,.009f,copper,5);
    g.tube(at(.006f,-.121f,.1f),at(.006f,-.072f,.125f),.009f,.009f,copper,5);
    // Staggered receiver slabs, side cover, ejector and magazine tongue.
    cut(0,{{-.104f,-.04f},{-.078f,-.075f},{.23f,-.098f},{.486f,-.067f},
            {.508f,.038f},{.399f,.087f},{-.042f,.069f},{-.104f,.037f}},
          .084f,.012f,seal,nickel);
    cut(0,{{.109f,-.207f},{.182f,-.187f},{.209f,-.069f},{.134f,-.061f}},
        .042f,.009f,iron,copper);
    for(float side:{-1.f,1.f}) {
        cut(.083f*side,{{-.084f,-.031f},{-.012f,-.064f},{.191f,-.069f},{.254f,.033f},
                        {.214f,.071f},{-.056f,.055f}},.012f,.006f,ivory,nickel);
        cut(.093f*side,{{.225f,-.059f},{.374f,-.07f},{.494f,-.029f},
                        {.472f,.064f},{.294f,.081f}},.015f,.007f,iron,knife);
        block(.097f*side,.019f,.11f,.009f,.058f,.135f,rubber);
        block(.104f*side,.023f,.106f-.033f*fire,.013f,.023f,.083f,copper);
        block(.107f*side,.029f,.052f,.016f,.009f,.025f,e.core);
        block(.097f*side,-.027f,.05f,.013f,.011f,.102f,crew.mark);
        for(int i=0;i<3;i++){
            const float d=.295f+i*.042f;
            g.tube(at(.111f*side,-.029f,d),at(.111f*side,.038f,d+.029f),
                   .008f,.008f,i<static_cast<int>(p.charge)?e.iris:patina,5);
        }
    }
    // Short-range variable sight. The axle, toothed adjusting ring and
    // lens stand proud of the receiver when seen from a diagonal.
    cut(0,{{.027f,.059f},{.059f,.142f},{.187f,.142f},{.218f,.072f}},
        .041f,.006f,seal,patina);
    block(0,.133f,.123f,.09f,.036f,.152f,black);
    g.tube(at(0,.176f,.075f),at(0,.176f,.22f),.041f,.044f,iron,10);
    g.tube(at(0,.176f,.161f),at(0,.176f,.251f),.045f,.059f,black,10);
    g.tube(at(0,.176f,.218f),at(0,.176f,.246f),.058f,.061f,brass,10);
    g.tube(at(0,.176f,.25f),at(0,.176f,.258f),.046f,.042f,seal,12);
    g.tube(at(0,.176f,.258f),at(0,.176f,.259f),.033f,.032f,tone(e.aura,.79f),12);
    g.tube(at(0,.176f,.259f),at(0,.176f,.262f),.018f,.017f,e.iris,10);
    g.tube(at(0,.176f,.113f),at(0,.176f,.055f),.047f,.052f,seal,10);
    g.tube(at(0,.176f,.071f),at(0,.176f,.061f),.052f,.053f,copper,10);
    g.tube(at(0,.176f,.055f),at(0,.176f,.053f),.038f,.039f,e.aura,10);
    g.tube(at(0,.191f,.132f),at(0,.246f,.132f),.026f,.028f,copper,8);
    for(int i=0;i<3;i++){
        // Three glass capacitors rise out of the ribbed handguard. The
        // ceramic rim remains visible even when the cell is uncharged.
        const float t=.319f+i*.068f;
        block(0,.085f,t,.18f,.046f,.06f,black);
        g.tube(at(-.061f,.108f,t),at(.061f,.108f,t),.026f,.026f,
               i<static_cast<int>(p.charge)?e.core:patina,8);
        for(float side:{-1.f,1.f})
            g.tube(at(side*.054f,.108f,t),at(side*.083f,.108f,t),.032f,.031f,copper,7);
    }
    if(p.alternate){
        scatterRail(g,q,fire,p,e,crew);
        return;
    }
    // Split accelerator rails. Leave a gap through the fork so its shadow
    // reads distinctly from a sword. The middle shroud slides on firing.
    g.tube(at(0,0,.42f),at(0,0,.8f),.056f,.039f,seal,8);
    g.tube(at(0,0,.785f),at(0,0,.808f),.045f,.045f,copper,9);
    for(int i=0;i<3;i++) {
        const float t=.541f+.074f*i;
        block(0,-.019f,t,.276f,.056f,.054f,black);
        block(0,.009f,t,.228f,.022f,.025f,copper);
    }
    for(float side:{-1.f,1.f}){
        const float x=.108f*side;
        const float slide=.094f*fire;
        cut(x,{{.393f,-.038f},{.498f,-.084f},{.714f,-.063f},{1.23f,-.026f},{1.356f,.025f},
              {.688f,.08f},{.486f,.066f}},.039f,.009f,seal,iron);
        cut(x,{{.406f,.031f},{.545f,-.04f},{.715f,-.038f},{.845f,.074f},
               {.521f,.105f}},.058f,.009f,ivory,knife);
        block(x,.099f,.551f,.099f,.015f,.08f,crew.mark);
        block(x*.732f,.031f,.945f,.023f,.039f,.774f,e.core);
        block(x*.67f,.053f,.983f,.012f,.012f,.694f,e.peak);
        g.tube(at(x,.057f,.544f),at(x,.024f,1.35f),.024f,.012f,brass,6);
        for(int i=0;i<3;i++) {
            const float f=.881f+.097f*i-slide;
            block(x,.006f,f,.113f,.105f,.046f,iron);
            block(x,.059f,f,.101f,.014f,.032f,i==1?crew.mark:brass);
            block(x*1.524f,.013f,f,.009f,.073f,.021f,e.core);
        }
        cut(x,{{1.153f,-.041f},{1.217f,-.074f},{muzzle,-.049f},
               {muzzle,.031f},{1.328f,.074f},{1.217f,.053f}},.049f,.009f,seal,knife);
        block(x,.062f,1.302f,.091f,.014f,.078f,copper);
        block(x,-.006f,muzzle-.009f,.077f,.045f,.018f,e.core);
        block(x*.56f,.01f,muzzle-.093f,.016f,.056f,.186f,e.peak);
        block(x,.069f,1.22f,.101f,.016f,.029f,crew.mark);
        feed(g,q,p,side,e);
    }
}


// Layered respirator and a single survey optic under the storm hood.
// The folds follow the head, while the neck seal is attached to the chest.
void mask(Geo& g,const Rig& s,const Spectrum& e,const Livery& crew) {
    const auto& h=s.head;const auto& c=s.chest;
    g.tube(c.at(0,-.03f,.01f),h.at(0,-.037f,-.019f),.107f,.079f,black,9,false);
    loft(g,h,{{-.125f,.063f,.084f,.029f},{-.055f,.118f,.137f,.017f},
              {.051f,.125f,.147f,.002f},{.112f,.093f,.112f,-.024f}},carbon);
    // A hollow cowl with a swept brim. The lower front cutout is deliberately
    // open, so the filter and the two unequal eye sockets read from the front.
    const float slope=.008f*std::sin(s.gait)*s.run;
    constexpr float width[]{.183f,.205f,.197f,.174f,.128f,.039f};
    constexpr float rise[]{-.147f,-.053f,.083f,.157f,.193f,.218f};
    constexpr float forward[]{-.016f,.009f,.034f,.027f,-.024f,-.136f};
    constexpr float depth[]{.196f,.204f,.211f,.205f,.194f,.062f};
    constexpr float opening[]{1.09f,.898f,.737f,0,0,0};
    auto point=[&](int row,int k){
        const float angle=opening[row]+(tau-2*opening[row])*k/16.f;
        const float sn=std::sin(angle),cs=std::cos(angle);
        const float pleat=1.f-(k%2?.043f:.0f)+.026f*std::cos(angle*3);
        const float hem=slope*(1-row*.2f);
        return h.at(sn*width[row]*pleat-.011f*row+hem,rise[row]-.027f*cs+
                    sn*(row>1?.017f:.028f),forward[row]+cs*depth[row]*pleat);
    };
    const V crown=h.at(-.051f,.226f,-.137f);
    const Mat hood=crew.locator?signalIvory:chalkcloth;
    for(int row=0;row<5;row++){
        for(int k=0;k<16;k++){
            const auto a=point(row,k),b=point(row,k+1),d=point(row+1,k),f=point(row+1,k+1);
            Mat m=row==0?smoke:row==1?canvas:hood;
            if(k==5||k==6||k==12)m=row==0?crew.shade:crew.cloth;
            if(k==9||k==2)m=row<2?basalt:tone(hood,.78f);
            const Mat welt=crew.locator && row==2 && m.surface==Surface::Unlit ? signalInk : m;
            g.quad(a,d,f,b,welt,m,m,welt);
            if(row==4)g.tri(d,f,crown,hood);
            if(row==2){
                // The sleeve over the temple is sewn below the outer shell.
                // A rolled welt follows the edge of the folded cloth.
                const V lip=mix(a,h.p,-.066f)-h.u*.009f;
                const V end=mix(b,h.p,-.066f)-h.u*.009f;
                g.quad(lip,end,mix(b,f,.25f),mix(a,d,.25f),crew.locator?signalInk:tone(m,.792f));
                g.quad(a,lip,end,b,crew.locator?signalInk:smoke);
                g.tube(lip,end,.004f,.004f,carbon,4,false);
            }
            if(k==5||k==7||k==12)g.tube(a,d,.005f,.004f,k==5?crew.hem:carbon,4,false);
        }
    }
    for(int k:{0,16}){
        for(int j=0;j<3;j++){
            const V a=point(j,k),b=point(j+1,k);
            const V tuck=h.u*.009f+h.f*.023f;
            g.quad(a,b,b-tuck,a-tuck,carbon);
            g.tube(a,b,.011f,.011f,j==2?brass:crew.cloth,6);
            const V shift=h.f*.009f-h.u*.004f;
            g.tube(a+shift,b+shift,.004f,.004f,j==2?patina:crew.hem,4,false);
            if(j==1){
                const V hook=mix(a,b,.64f)+shift;
                g.tube(hook,hook+h.u*.027f,.014f,.014f,brass,6);
            }
        }
    }
    // A folded dart reinforces the offset crown. The seam splits at a
    // brass clasp instead of running through the visor.
    const V brim=point(3,0),brow=point(4,0)+h.u*.004f;
    for(int k:{1,15}){
        const V seam=point(4,k)+h.u*.007f;
        g.tri(brim+h.u*.003f,brow,seam,k==1?bone:tone(chalkcloth,.82f));
        g.tri(seam,brow,point(5,0)+h.u*.007f,k==1?tone(chalkcloth,.82f):chalkcloth);
        g.tube(brim,seam,.004f,.004f,copper,4,false);
        g.tube(seam,crown,.004f,.004f,canvas,4,false);
    }
    g.tube(brim+h.f*.003f,mix(brim,brow,.275f),.019f,.012f,copper,6);
    g.tube(mix(brim,brow,.189f),mix(brim,brow,.35f),.014f,.011f,brass,6);
    // Visor, ranging monocle and ceramic brow. A gold knurled ring
    // protects a dark objective lens with a narrow floating iris.
    plate(g,h,{{-.123f,.011f},{-.092f,-.033f},{.104f,-.027f},{.131f,.043f},
               {.085f,.086f},{-.11f,.063f}},.084f,.158f,black,.18f,true);
    plate(g,h,{{-.13f,.023f},{-.125f,.052f},{-.023f,.063f},{-.017f,.036f}},
              .151f,.168f,iron,.09f);
    g.tube(h.at(-.112f,.037f,.17f),h.at(-.026f,.027f,.168f),.009f,.012f,e.iris,6);
    const V eye=h.at(.058f,.027f,.189f);
    g.tube(eye-h.f*.039f,eye,.081f,.076f,seal,12,false);
    bearing(g,eye,h.f,.076f,copper,black);
    g.tube(eye+h.f*.005f,eye+h.f*.018f,.042f,.038f,iron,12,false);
    g.tube(eye+h.f*.018f,eye+h.f*.021f,.038f,.036f,brass,12);
    g.tube(eye+h.f*.021f,eye+h.f*.026f,.033f,.033f,black,12);
    g.tube(eye+h.f*.026f,eye+h.f*.03f,.026f,.023f,e.core,12);
    g.tube(eye+h.f*.03f,eye+h.f*.031f,.013f,.012f,e.peak,10);
    for(int j=0;j<8;j++){
        const float a=tau*j/8.f;
        const V stud=eye+(h.r*std::cos(a)+h.u*std::sin(a))*.054f;
        g.tube(stud+h.f*.005f,stud+h.f*.012f,.006f,.005f,j==0?e.iris:brass,5);
    }
    for(float side:{-1.f,1.f}) {
        const V ear=h.at(.223f*side-.014f,-.027f,-.017f);
        const V axis=h.r*side;
        g.tube(ear-axis*.056f,ear,.079f,.072f,basalt,12,false);
        bearing(g,ear,axis,.075f,side>0?brass:ivory,carbon);
        g.tube(ear+axis*.004f,ear+axis*.019f,.039f,.034f,seal,10);
        g.tube(ear+axis*.019f,ear+axis*.022f,.024f,.024f,side>0?crew.mark:copper,10);
        for(int j=0;j<3;j++){
            const V notch=ear+axis*.025f+h.u*(.013f*(j-1));
            box(g,h,notch,.008f,.005f,.028f,j==1?e.iris:black);
        }
        g.tube(ear+h.u*.025f,ear+h.u*.06f-h.f*.051f,.022f,.019f,copper,6);
        const V pin=ear+h.f*.064f;
        g.tube(pin,pin+h.f*.051f+h.u*.032f,.009f,.013f,iron,6);
        g.tube(pin+h.f*.042f+h.u*.029f,pin+h.f*.078f+h.u*.047f,.011f,.008f,brass,6);
        plate(g,h,{{.035f*side,-.12f},{.063f*side,-.024f},{.121f*side,-.003f},
                   {.113f*side,-.087f}},.067f,.143f,iron);
    }
    plate(g,h,{{-.047f,-.137f},{-.082f,-.077f},{-.044f,-.024f},
               {.021f,-.02f},{.075f,-.079f},{.031f,-.133f}},.106f,.183f,seal,.25f,true);
    for(int k=0;k<3;k++){
        const float y=-.064f-k*.019f;
        box(g,h,h.at(0,y,.185f),.098f-k*.015f,.009f,.014f,k==1?copper:knife);
    }
    const V filter=h.at(-.086f,-.078f,.149f);
    bearing(g,filter,h.f,.047f,iron,brass);
    conduit(g,filter,h.at(-.184f,-.099f,.243f),c.at(-.242f,-.035f,.227f),
            c.at(-.155f,-.09f,.135f),h.u,.016f,rubber);
    // Low swept receiver on one side instead of Vesper's paired helmet vanes.
    const V socket=h.at(-.239f,.028f,-.069f),a=h.at(-.237f,.117f,-.155f);
    const V tip=h.at(-.221f,.205f,-.275f);
    g.tube(socket,a,.017f,.012f,copper,6);
    g.tube(a,tip,.013f,.006f,iron,6);
    g.tube(mix(a,tip,.762f),tip,.011f,.006f,e.iris,6);
}


// Left hand cups the handguard just forward of the magazine. The index
// finger of the trailing hand is bent around the trigger guard.
void sleeves(Geo& g,const Rig& s,const Spectrum& e,const Livery& crew) {
    const Frame q=rifleFrame(s);
    const auto& c=s.chest;
    for(int i=0;i<2;i++) {
        const float sign=i?1.f:-1.f;
        const V shoulder=s.shoulders[i],elbow=s.elbows[i];
        const V hand=i?s.blade.rightHand:s.blade.leftHand;
        const V outward=c.r*sign;
        const Frame sleeve=along(elbow,shoulder-elbow,c.f);
        const Frame brace=along(hand,elbow-hand,up+outward*.48f);
        loft(g,sleeve,{{.0f,.064f,.08f},{.047f,.084f,.083f},
                       {.128f,.079f,.076f},{.25f,.091f,.089f},
                       {.303f,.107f,.10f},{.347f,.086f,.084f}},i?smoke:canvas);
        loft(g,sleeve,{{.111f,.084f,.084f},{.159f,.089f,.084f}},crew.shade);
        loft(g,sleeve,{{.181f,.091f,.087f},{.194f,.093f,.088f}},brass);
        g.sphere(elbow,.081f,black,7,5);
        bearing(g,elbow+outward*.073f,outward,.058f,iron,i?brass:crew.mark);
        loft(g,brace,{{.034f,.055f,.057f},{.095f,.064f,.072f},
                      {.207f,.079f,.078f},{.287f,.082f,.09f},
                      {.346f,.067f,.065f}},basalt);
        loft(g,brace,{{.095f,.067f,.071f},{.111f,.077f,.078f}},copper);
        loft(g,brace,{{.153f,.073f,.081f},{.171f,.082f,.084f}},black);
        loft(g,brace,{{.26f,.081f,.092f},{.284f,.084f,.094f}},crew.mark);
        plate(g,brace,{{-.044f,.124f},{.028f,.133f},{.076f,.234f},
                       {.062f,.298f},{-.048f,.282f},{-.071f,.17f}},.042f,.099f,i?seal:ivory);
        box(g,brace,brace.at(0,.216f,.101f),.047f,.116f,.009f,black);
        for(int j=0;j<3;j++)
            box(g,brace,brace.at(0,.189f+j*.024f,.108f),.031f,.012f,.009f,j==1?brass:e.iris);
        // Independent shoulder construction leaves room for the buttstock.
        const Frame pad=along(shoulder,shoulder-elbow+c.u*.24f+outward*.084f,c.f);
        if(!i){
            loft(g,pad,{{-.172f,.112f,.1f},{-.106f,.143f,.13f,-.01f},
                        {.006f,.142f,.141f},{.074f,.113f,.104f},{.093f,.074f,.075f}},
                 crew.locator?signalIvory:ivory,crew.locator?&signalInk:nullptr);
            loft(g,pad,{{-.123f,.146f,.143f,0,0,-.009f},
                         {-.09f,.147f,.146f,0,0,-.009f}},crew.cloth);
            plate(g,pad,{{-.114f,-.118f},{.046f,-.136f},{.101f,-.024f},{.032f,.076f},
                         {-.105f,.045f}},.063f,.145f,iron,.132f,true);
            for(int k=0;k<3;k++){
                const float y=.031f-.042f*k;
                g.tube(pad.at(-.061f,y,.148f),pad.at(.037f,y-.031f,.148f),
                       .01f,.01f,k==1?crew.hem:copper,5);
            }
        }else{
            loft(g,pad,{{-.184f,.088f,.097f},{-.117f,.126f,.116f},
                        {.005f,.126f,.117f},{.069f,.083f,.094f}},smoke);
            loft(g,pad,{{-.143f,.118f,.119f},{-.105f,.129f,.125f}},crew.cloth);
            bearing(g,pad.at(.133f,-.035f,-.027f),pad.r,.055f,copper,seal);
        }
        // Form each glove around the same physical grip as the wrist IK.
        const Frame glove=i?along(hand,q.u+q.f*.355f,q.r):along(hand,q.f,q.u*-1.f);
        loft(g,glove,{{-.068f,.044f,.047f},{-.05f,.059f,.06f},
                      {.047f,.062f,.058f},{.072f,.042f,.045f}},carbon);
        for(int k=0;k<4;k++){
            const float h=-.047f+.031f*k;
            if(i&&k==3){
                g.tube(hand+q.r*.03f+q.u*.052f,hand+q.f*.068f+q.u*.043f+q.r*.033f,
                       .016f,.014f,knife,6);
                g.tube(hand+q.f*.068f+q.u*.043f+q.r*.033f,hand+q.f*.081f+q.u*.015f,
                       .014f,.012f,basalt,5);
            }else{
                const V a=glove.at(-.048f,h,.031f),b=glove.at(.014f,h,.066f);
                g.tube(a,b,.018f,.017f,k==2?copper:knife,6);
                g.tube(b,glove.at(.055f,h+.006f,.015f),.017f,.015f,basalt,6);
            }
        }
        g.tube(glove.at(-.042f,.046f,-.036f),glove.at(-.058f,-.021f,.017f),.022f,.019f,iron,6);
    }
}


void bootsAndKnees(Geo& g,const Rig& s,const Spectrum& e,const Livery& crew) {
    for(int i=0;i<2;i++){
        const float sign=i?1.f:-1.f;
        const Frame& boot=s.boots[i];
        const V hip=s.joints[i],knee=s.knees[i],ankle=boot.p;
        const Frame leg=along(knee,hip-knee,s.hips.f);
        const Frame shinFrame=along(ankle,knee-ankle,boot.f);
        const V out=s.hips.r*sign;
        loft(g,leg,{{.037f,.081f,.084f},{.123f,.101f,.108f},{.249f,.117f,.124f},
                    {.384f,.132f,.141f},{.471f,.113f,.103f}},smoke);
        for(float z:{.141f,.297f})
            loft(g,leg,{{z,.118f,.124f},{z+.034f,.122f,.137f}},black);
        // Leg-mounted range computer on the left and a spare cell carrier
        // on the right. Both remain outside the knee bending envelope.
        const Frame saddle{knee,leg.f*sign,leg.u,leg.r*sign};
        plate(g,saddle,{{-.093f,.136f},{.055f,.128f},{.103f,.189f},
                         {.08f,.361f},{-.086f,.339f}},.084f,.159f,i?iron:seal,.13f,true);
        if(i){
            for(int k=0;k<3;k++){
                const float h=.172f+.048f*k;
                g.tube(saddle.at(-.063f,h,.158f),saddle.at(.043f,h,.158f),.021f,.021f,copper,6);
                g.tube(saddle.at(.026f,h,.158f),saddle.at(.051f,h,.158f),.023f,.024f,crew.mark,6);
            }
        }else{
            box(g,saddle,saddle.at(0,.245f,.164f),.104f,.117f,.021f,black);
            box(g,saddle,saddle.at(-.023f,.24f,.177f),.012f,.081f,.007f,e.iris);
            box(g,saddle,saddle.at(.015f,.263f,.177f),.027f,.035f,.007f,brass);
        }
        g.sphere(knee,.089f,rubber,8,5);
        bearing(g,knee+out*.085f,out,.065f,copper,black);
        const Frame socket=along(knee,leg.u+shinFrame.u,boot.f);
        plate(g,socket,{{-.07f,-.044f},{-.049f,-.086f},{.063f,-.065f},
                         {.084f,.043f},{-.007f,.101f},{-.076f,.047f}},
              .02f,.108f,i?shadow:ivory,.21f,true);
        box(g,socket,socket.at(0,.014f,.111f),.074f,.019f,.009f,crew.mark);
        loft(g,shinFrame,{{.023f,.064f,.062f},{.114f,.069f,.072f},
                          {.259f,.089f,.096f,-.014f},{.327f,.089f,.091f},
                          {.403f,.081f,.073f}},seal);
        loft(g,shinFrame,{{.112f,.075f,.077f},{.15f,.08f,.081f}},crew.shade);
        loft(g,shinFrame,{{.296f,.094f,.101f},{.346f,.092f,.099f}},black);
        plate(g,shinFrame,{{-.059f,.163f},{.019f,.094f},{.072f,.195f},
                            {.061f,.305f},{-.072f,.353f}},.061f,.099f,i?ivory:knife,.178f,true);
        for(float side:{-1.f,1.f}){
            const float q=side*.085f;
            V a=shinFrame.at(q,.067f,-.044f),b=shinFrame.at(q,.358f,-.045f);
            g.tube(a,b,.011f,.011f,nickel,6);
            g.tube(mix(a,b,.43f),b,.019f,.018f,side==sign?copper:iron,6);
        }
        // The entire footprint is contained by the toe and heel samples
        // from heroSkeleton, including ankle sockets and the sole lip.
        loft(g,boot,{{-.126f,.088f,.172f,.054f},{-.087f,.097f,.17f,.054f},
                     {-.053f,.095f,.156f,.052f}},rubber);
        loft(g,boot,{{-.084f,.097f,.169f,.055f},{-.028f,.089f,.14f,.028f},
                     {.017f,.081f,.099f,.002f},{.077f,.079f,.08f}},canvas);
        loft(g,boot,{{-.09f,.089f,.081f,.138f,0,-.009f},{-.059f,.084f,.076f,.132f,0,-.011f},
                     {-.021f,.065f,.037f,.123f,0,-.009f}},ivory);
        loft(g,boot,{{.036f,.091f,.095f},{.072f,.089f,.091f}},copper);
        bearing(g,boot.at(sign*.086f,.002f,-.008f),boot.r*sign,.047f,iron,crew.mark);
    }
}


// The coat's cut is biased toward the left shoulder. Mesh rows follow the
// pelvis and the true trailing leg so the long split behaves on a backpedal.
void tails(Geo& g,const Rig& s,float time,const Livery& crew) {
    const auto& h=s.hips;
    const V back=h.f*-1.f;
    constexpr int n=10,panels=8;
    float wind=s.wind;
    for(int i=0;i<2;i++) {
        const float side=i?1.f:-1.f;
        const float length=i?.759f:.944f;
        const float fall=length*(.96f-.43f*wind);
        const float lift=std::max(0.f,fall+.071f-h.p.y);
        const float offset=i?1.31f:0.f;
        const V leg=s.knees[i]-h.p;
        const V ankle=s.boots[i].p-h.p;
        const float trailing=std::max(0.f,dp(ankle,back));
        const float legBack=std::max({0.f,dp(leg,back),trailing*.84f});
        const float sail=std::max(.0f,dp(s.trail,h.r)*side);
        V previous[panels+1]{};
        for(int j=0;j<=n;j++){
            const float t=j/float(n);
            const float sway=std::sin(4.72f*time-5*t+offset+wind*std::sin(s.gait));
            const float reach=(.085f+.293f*wind+.082f*sail)*t*t;
            const float flutter=(.022f+.04f*wind)*sway*t*t;
            const float sweep=t*(.136f+.207f*wind)+t*t*(.101f+.124f*wind+.86f*lift);
            const float backEdge=std::max(sweep,ramp(.015f,.655f,t)*(legBack+.043f));
            const V base=h.at(0,.103f-fall*t+lift*t*t,.0f)
                        +back*(.155f+backEdge)+s.trail*reach;
            V row[panels+1];
            for(int k=0;k<=panels;k++){
                const float u=k/float(panels);
                const float x=.007f+t*t*(.058f+.044f*wind)+u*(.197f+.179f*t);
                const float fold=(.018f+.025f*t)*std::sin((u*2.13f+t*.51f+offset)*tau);
                const float edge=.161f*t*t*smooth(u)+.079f*t*t*(1-u)*(1-u);
                const float cut=j==n && k==3 ? .056f:0;
                V p=base+h.r*(x*side+flutter)+back*(fold-(.151f+.108f*t)*u*u)
                    +up*(edge+flutter*t+cut);
                p.y=std::max(.094f,p.y);
                row[k]=p;
                if(j&&k){
                    Mat mat=smoke;
                    if(k==1||k==panels)mat=crew.shade;
                    else if(k==2||k==panels-1)mat=crew.cloth;
                    else if(k==3||k==4)mat=i?basalt:canvas;
                    if(j==n)mat=k==2||k==panels-1?crew.hem:carbon;
                    if((j==7||j==8)&&k==3)mat=crew.mark;
                    if(j==n-1)mat=k==1||k==panels?crew.hem:k%2?crew.cloth:crew.shade;
                    g.quad(previous[k-1],row[k-1],row[k],previous[k],mat);
                    if(k==panels||k==2)g.tube(previous[k],row[k],.007f,.006f,
                                              k==2?crew.hem:carbon,4,false);
                }
            }
            std::copy_n(row,panels+1,previous);
        }
    }
}

void wrap(Geo& g,const Rig& s,const Player& p,float time,const Spectrum& e,const Livery& crew) {
    const Frame& c=s.chest;const Frame& h=s.hips;
    loft(g,h,{{-.119f,.146f,.121f},{-.041f,.192f,.139f},
              {.126f,.156f,.124f}},basalt);
    loft(g,c,{{-.537f,.168f,.126f,.012f},{-.38f,.138f,.117f},{-.23f,.176f,.128f},
              {-.089f,.209f,.139f},{.004f,.207f,.109f},{.067f,.156f,.097f}},smoke);
    // Lower gussets continue into a reinforced waist harness.
    for(int k=0;k<3;k++) {
        const float y=-.42f+k*.065f;
        loft(g,c,{{y,.153f+.009f*k,.124f+.005f*k,0,0,-.025f},
                  {y+.032f,.162f+.008f*k,.132f+.005f*k,0,0,-.021f},
                  {y+.051f,.155f+.008f*k,.121f+.005f*k,0,0,-.02f}},
                  k==0?carbon:seal);
    }
    loft(g,h,{{.017f,.198f,.155f},{.041f,.207f,.166f},{.12f,.192f,.15f}},black);
    loft(g,h,{{.094f,.205f,.161f},{.119f,.20f,.159f}},crew.cloth);
    box(g,h,h.at(0,.066f,.162f),.137f,.097f,.044f,brass);
    box(g,h,h.at(0,.062f,.186f),.101f,.072f,.016f,seal);
    for(int k=0;k<3;k++){
        const float x=-.028f+k*.028f;
        box(g,h,h.at(x,.067f,.196f),.013f,.037f,.008f,k<static_cast<int>(p.charge)?e.core:patina);
    }
    tails(g,s,time,crew);
    for(float side:{-1.f,1.f}){
        plate(g,c,{{side*.009f,-.243f},{side*.179f,-.198f},{side*.221f,-.066f},
                   {side*.146f,.017f},{side*.051f,-.005f}},.056f,.156f,side<0?seal:iron,.132f);
        plate(g,c,{{side*.029f,-.216f},{side*.143f,-.188f},{side*.182f,-.07f},
                   {side*.136f,-.011f},{side*.049f,-.034f}},
                   .142f,.172f,side<0?ivory:shadow,.16f);
        for(int k=0;k<2;k++){
            const V pouch=h.at(side*.198f,.012f,.044f-k*.098f);
            box(g,h,pouch,.079f,.134f,.093f,canvas);
            box(g,h,pouch+up*.033f,.086f,.046f,.096f,side>0?carbon:crew.shade);
            box(g,h,pouch+h.r*(side*.044f),.01f,.035f,.025f,brass);
        }
    }
    // Lapped neck wrap with one long angled bandolier.
    loft(g,c,{{-.111f,.207f,.165f,.003f,0,-.064f},{-.067f,.242f,.159f,0,0,-.036f},
              {.025f,.237f,.153f,-.004f,0,-.023f},{.067f,.174f,.132f,-.013f}},crew.shade);
    loft(g,c,{{-.031f,.248f,.172f,0,0,-.051f},{.018f,.251f,.168f,0,0,-.019f},
              {.092f,.177f,.146f,-.023f,0,.015f}},crew.cloth);
    g.quad(c.at(-.152f,-.019f,.169f),c.at(-.208f,-.054f,.152f),
           c.at(.112f,-.451f,.149f),c.at(.148f,-.409f,.152f),carbon);
    for(int k=0;k<4;k++){
        const float w=.04f+k*.048f;
        const V a=c.at(-.189f+w,-.036f-w*1.22f,.169f);
        g.tube(a,a+c.r*.061f+c.u*.044f,.014f,.013f,k==1?brass:copper,7);
    }
    bearing(g,c.at(-.146f,-.081f,.171f),c.f,.044f,copper,e.iris);
    // Raised telemetry pack, a hinged brass receiver and narrow cable runs
    // are visible to the player even when looking away from the camera.
    plate(g,c,{{-.137f,-.03f},{-.17f,-.141f},{-.119f,-.351f},
               {.099f,-.391f},{.161f,-.124f},{.11f,-.02f}},-.095f,-.225f,carbon,.158f,true);
    plate(g,c,{{-.116f,-.069f},{-.119f,-.144f},{-.074f,-.293f},
               {.085f,-.308f},{.133f,-.116f},{.087f,-.051f}},-.207f,-.24f,seal,.125f);
    bearing(g,c.at(.006f,-.145f,-.257f),c.f*-1.f,.092f,copper,e.core);
    for(int k=0;k<3;k++) {
        const float y=-.249f-k*.026f;
        box(g,c,c.at(.003f,y,-.247f),.128f-k*.016f,.013f,.013f,
            k<static_cast<int>(p.charge)?e.iris:recess);
    }
    for(float side:{-1.f,1.f}){
        conduit(g,c.at(side*.11f,-.098f,-.209f),c.at(side*.226f,-.116f,-.261f),
                c.at(side*.205f,-.204f,-.231f),h.at(side*.138f,.094f,-.126f),
                c.f,.013f,side<0?crew.mark:copper);
        box(g,c,c.at(side*.119f,-.16f,-.235f),.036f,.128f,.036f,ivory);
    }
}


} // namespace sable

Rig sablePose(const Player& p,float seconds,float phase,bool full) {
    return sable::solve(p,seconds,phase,full);
}
void sableDraw(Geo& g,const Rig& s,const Player& p,float seconds,const Livery& crew) {
    const auto e=energy(p,s,seconds);
    sable::bootsAndKnees(g,s,e,crew);
    sable::wrap(g,s,p,seconds,e,crew);
    sable::sleeves(g,s,e,crew);
    sable::mask(g,s,e,crew);
    sable::rail(g,s,p,e,crew);
}
