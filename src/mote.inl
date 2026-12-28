// Mote, the little municipal orrery that dressed itself for the expedition.
// Included inside hero.cpp's private namespace. The two hands gesture at
// the instruments. Neither is a rigid grip on the staff.
namespace mote {

constexpr float shaftLength=1.49f;
constexpr Mat wool=paint(0x303261,.193f,Surface::Cloth);
constexpr Mat fold=paint(0x1c203c,.141f,Surface::Cloth);
constexpr Mat blue=paint(0x515699,.209f,Surface::Cloth);
constexpr Mat dusk=paint(0x71649d,.225f,Surface::Cloth);
constexpr Mat braid=paint(0xe8ae56,.231f,Surface::Cloth);
constexpr Mat lining=paint(0x973448,.185f,Surface::Cloth);
constexpr Mat leather=paint(0x562f33,.105f,Surface::Cloth);
constexpr Mat bronze=paint(0x986044,.105f,Surface::Metal);
constexpr Mat brass=paint(0xe4ab62,.157f,Surface::Metal);
constexpr Mat gilt=paint(0xffda8f,.177f,Surface::Metal);
constexpr Mat ocean=paint(0x245163,.103f,Surface::Metal);
constexpr Mat porcelain=paint(0xffebc8);
constexpr Mat glaze=paint(0xd2b693);
// The brim shades the entire face from the gallery key. A low, warm
// return from inside the shell keeps the expression clear beneath it.
constexpr Mat faceplate=paint(0xffe9c6,.228f);
constexpr Mat jaw=paint(0xe5c59f,.151f);
constexpr Mat socket=paint(0x080e20,.034f,Surface::Glass);

Spectrum school(const Player& p,const Rig& s,float seconds) {
    // These three lamps are local to the instrument. The other crews'
    // Arc, Fire and Corruption hardware keeps its familiar colours.
    struct Glass { int shadow, light, glint, lens; };
    constexpr Glass schools[]{
        {0x2678ed,0x8ceaff,0xf6ffff,0x80fcff}, // Frost
        {0x4715ce,0xa06aff,0xf0dcff,0xca8aff}, // Gravity
        {0xff7f19,0xffce58,0xffffe9,0xffe29a}  // Prism
    };
    const auto& t=schools[std::min(int(p.element),2)];
    const float wake=p.action==Action::Down?.059f:1.f+.06f*std::sin(seconds*6.3f)+s.blade.power;
    return {paint(t.shadow,.79f*wake),paint(t.light,1.98f*wake),
            paint(t.glint,4.07f*wake),paint(t.lens,1.58f*wake)};
}

// Keep the attack, counterweight and settling motions separate. In
// particular the staff must hold still through the bolt's release, even
// as the coat and the counterweight are catching up to the leading hand.
struct Gesture {
    float draw{}, throwBolt{}, twist{}, recoil{}, lift{}, cast{}, channel{};
    float blink{}, brake{}, power{};
};

Gesture gesture(const Player& p,float t) {
    Gesture a;
    if(p.action==Action::Attack) {
        const float hit=diverAttackPhase(p.diver,p.combo);
        const bool heavy=p.combo==2;
        const float strength=heavy?1.f:p.combo==1?.71f:.58f;
        a.draw=strength*pulse(0,hit*.45f,hit*.51f,hit,t);
        a.throwBolt=pulse(hit*.34f,hit,hit+.049f,.975f,t);
        a.twist=(p.combo==1?-1.f:1.f)*(a.draw-.54f*strength*a.throwBolt);
        a.recoil=strength*(pulse(hit+.049f,hit+.178f,hit+.197f,.913f,t)
                          -.153f*pulse(.762f,.886f,.905f,1,t));
        a.power=std::max(.59f*a.draw,pulse(.47f*hit,hit,hit+.051f,hit+.343f,t));
    } else if(p.action==Action::Cast) {
        const float hit=diverCastPhase(p.diver);
        if(p.castingUltimate) {
            // Five steering samples. The core settles on the aim ray at
            // each pulse, then bucks independently of the raised left arm.
            const float u=4.f*sat((t-hit)/(moteChannelEnd-hit));
            const float beat=std::sin(.5f*tau*u);
            a.lift=pulse(0,.39f*hit,.52f*hit,hit,t);
            a.channel=pulse(hit*.3f,hit,moteChannelEnd,1,t);
            a.recoil=.247f*beat*beat;
            a.power=a.channel*(1.f-.292f*beat*beat);
        } else {
            a.lift=pulse(0,.53f*hit,.61f*hit,hit,t);
            a.cast=pulse(.61f*hit,hit,hit+.076f,.992f,t);
            a.recoil=.78f*pulse(hit+.041f,hit+.168f,.742f,1,t);
            a.power=pulse(0,hit,hit+.075f,.95f,t);
        }
    } else if(p.action==Action::Dash) {
        a.blink=pulse(0,.61f*moteBlinkPhase,moteBlinkPhase+.232f,.91f,t);
        a.brake=pulse(.51f,.794f,.818f,1,t);
        a.power=.87f*a.blink;
    }
    return a;
}

// Preserve the interrupted pose through a run-to-bolt or bolt-to-cast
// transition. Blend controls before deriving the instrument frame and IK.
void handover(Gesture& a,const Player& p,float t,Vec2& speed,float& stride) {
    const auto& f=p.from;
    if(f.end<=f.begin || t>=f.end || (p.action!=Action::Attack&&p.action!=Action::Cast))return;
    Player old{};
    old.diver=p.diver;old.action=f.action;old.combo=f.combo;
    const Gesture b=gesture(old,f.phase);
    const float x=ramp(f.begin,f.end,t);
    a={mix(b.draw,a.draw,x),mix(b.throwBolt,a.throwBolt,x),mix(b.twist,a.twist,x),
       mix(b.recoil,a.recoil,x),mix(b.lift,a.lift,x),mix(b.cast,a.cast,x),
       mix(b.channel,a.channel,x),mix(b.blink,a.blink,x),mix(b.brake,a.brake,x),
       mix(b.power,a.power,x)};
    speed=f.vel+(speed-f.vel)*x;
    stride+=std::remainder(f.stride-stride,3.2f)*(1.f-x);
}

void stance(Rig& s,const Player& p,const Gesture& a,V root,V f,V r,V travel,float breath) {
    const float run=s.run,cycle=s.gait/tau;
    const float lateral=dp(r,travel),forward=dp(f,travel);
    const float step=std::sin(s.gait-.15f*tau),bob=std::cos(2.f*(s.gait-.15f*tau));
    const bool down=p.action==Action::Down;
    const float hop=a.channel*.134f+a.blink*.167f;
    const float yaw=p.yaw-.094f+.125f*a.twist+.135f*a.lift-.18f*a.cast
                   +run*(.087f*step+.764f*lateral*(1.f+.71f*forward));
    float y=.887f+.011f*breath-.049f*run*bob-.052f*a.draw-.072f*a.throwBolt
            +.067f*a.lift-.191f*a.cast-.049f*a.recoil-.194f*a.blink-.246f*a.brake+hop;
    if(down)y=.433f;
    s.hips=facing(root+f*(.065f*a.throwBolt-.081f*a.draw+.073f*a.cast-.045f*a.recoil)
                      +r*(.041f*run*step+.046f*a.twist-.04f*a.cast),yaw,0);
    for(int i=0;i<2;i++) {
        const float side=i?1.f:-1.f;
        Step foot=runningStep(cycle+.5f*i);
        // The little servos snap the toe up on the return stroke. Keep
        // the centre .64 m of ground contact at exactly the root speed.
        const float crossStep=ramp(.22f,.91f,std::abs(lateral))*(1.f-ramp(.0f,.72f,forward));
        const float extra=std::max(0.f,std::abs(foot.travel)-.32f);
        const float trim=extra*extra/(.103f+extra)*crossStep;
        foot.travel-=std::copysign(trim,foot.travel);
        const V track=(r*(.173f+.038f*lateral*lateral)-f*(.18f*lateral))*side+travel*foot.travel;
        V offset=(r*.203f-f*(p.showcase?.234f:.16f))*side;
        offset=mix(offset,track,run);
        offset=mix(offset,r*(.204f*side)-f*(i?.415f:-.281f),a.blink+.28f*a.brake*(1-a.blink));
        float tilt=run*foot.roll*.91f+(i?.88f:.31f)*a.blink+(i?.52f:0.f)*a.brake;
        float heel=run*(foot.height*.86f+.34f*trim)+hop+(i?.184f:.082f)*a.blink;
        if(down) {
            offset=r*(.214f*side)+f*(i?-.222f:.501f);
            tilt=i?.93f:0.f;
            heel=i?.179f:0.f;
        }
        const float clearance=.126f*std::cos(tilt)+(tilt<0?-.118f:.226f)*std::sin(tilt);
        const float turn=p.yaw+side*.228f+run*(.692f*lateral*(1+.6f*forward)-.18f*side);
        s.boots[i]=facing(root+offset+up*(.001f+std::max(.126f+heel,clearance)),turn,tilt);
    }
    // Move the passing foot around its partner on diagonal back-steps.
    const V gap=s.boots[1].p-s.boots[0].p;
    const float overlap=.316f-Vector3Length(gap);
    if(overlap>0) {
        const float w=ramp(-.066f,.066f,gap.y);
        const V push=unit(gap,r)*overlap;
        s.boots[0].p-=planar(push)*(1.f-w);
        s.boots[1].p+=planar(push)*w;
        s.boots[gap.y>0?1:0].p.y+=std::abs(push.y);
    }
    for(int i=0;i<2;i++) {
        const V dx=planar(s.boots[i].p-s.hips.p)-s.hips.r*(i?.119f:-.119f);
        constexpr float reach=thigh+shin-.007f;
        const float bound=s.boots[i].p.y+std::sqrt(std::max(.001f,reach*reach-dp(dx,dx)));
        const float taper=std::max(0.f,.039f-std::abs(bound-y));
        y=std::min(y,bound)-taper*taper/.156f;
    }
    s.hips.p+=up*y;
}

Rig solve(const Player& p,float seconds,float phase,bool full) {
    const float t=sat(phase<0?p.phase:phase);
    Gesture a=gesture(p,t);
    Vec2 speed=p.vel;
    float stride=p.stride;
    handover(a,p,t,speed,stride);
    const bool down=p.action==Action::Down;
    const V root{p.pos.x,0,p.pos.z},f=direction(p.yaw),r=rightOf(f);
    const V travel=unit({speed.x,0,speed.z},f);
    const float breath=std::sin(2.29f*seconds),sway=std::sin(1.83f*seconds+.74f);
    const float run=down||p.action==Action::Dash?0.f:ramp(.07f,3.36f,length(speed));
    Rig s{};
    s.gait=stride/3.2f*tau;
    s.run=run;
    stance(s,p,a,root,f,r,travel,breath);
    const float beat=run*std::sin(s.gait-.15f*tau);
    const float hurt=sat(6.3f*p.hurt);
    const float lean=.112f+.014f*breath+.177f*run-.159f*a.draw+.212f*a.throwBolt
                     -.183f*a.recoil-.193f*a.lift+.387f*a.cast+.64f*a.blink+.29f*a.brake
                     -.192f*hurt+(down?.63f:0.f);
    const float turn=-.081f-.129f*beat+.39f*a.twist-.193f*a.throwBolt+.245f*a.cast
                     -.431f*a.blink+.17f*a.brake;
    const float bank=.031f*sway+.074f*beat-.097f*a.twist+.087f*a.recoil+.14f*a.blink
                     -.128f*a.cast+(down?.216f:0.f);
    s.chest=facing(s.hips.p,p.yaw+turn,lean,bank);
    s.chest.p=s.chest.at(0,.484f+.005f*breath,0);
    const Frame& c=s.chest;
    s.shoulders={c.at(-.216f,0,0),c.at(.216f,0,0)};

    // The staff is an independent, constant-length pendulum. Its crystal
    // sweeps onto the simulation's centre ray and stays there through the
    // flash. Recoil and the hand's catch only begin once the bolt has left.
    auto& b=s.blade;
    b.power=a.power;
    const float bob=.042f*std::sin(2.57f*seconds+.91f);
    V local{.383f+.037f*sway+.12f*run-.251f*a.draw,
            1.861f+bob-.088f*run+.165f*a.draw+.33f*a.lift,
            .83f+.029f*breath+.087f*a.twist+.095f*a.lift};
    V axis{.08f+.026f*sway+.437f*run-.263f*a.draw,.98f,.178f+.041f*breath+.097f*a.twist};
    local=mix(local,{1.523f,1.39f+.061f*a.twist,0},a.throwBolt);
    axis=mix(axis,{.847f,.377f,-.513f},a.throwBolt);
    local=mix(local,{1.21f,1.009f,.378f},a.cast);
    axis=mix(axis,{.933f,.34f,-.257f},a.cast);
    const bool nova=p.altUltimate();
    local=mix(local,nova?V{.681f,2.159f,.576f}:V{1.516f,1.598f,0},a.channel);
    axis=mix(axis,nova?V{.192f,.954f,-.066f}:V{.831f,.279f,-.457f},a.channel);
    local+=V{-.252f,.22f,.108f}*a.recoil;
    axis.y+=.21f*a.recoil;
    local=mix(local,{1.071f,.927f,.549f},a.blink);
    axis=mix(axis,{1.f,.162f,-.18f},a.blink);
    if(down){local={1.161f,.269f,.621f};axis={1.f,.113f,.068f};}
    const V pole=unit(f*axis.x+up*axis.y+r*axis.z);
    local.y=std::max(local.y,.083f+shaftLength*pole.y);
    b.tip=root+f*local.x+up*local.y+r*local.z;
    b.base=b.tip-pole*shaftLength;
    b.edge=unit(project(r,pole),f);
    const auto reach=[&](int i,V target) {
        const V v=target-s.shoulders[i];
        return s.shoulders[i]+unit(v)*std::clamp(Vector3Length(v),.15f,upperArm+forearm-.011f);
    };
    const float guide=std::max(a.throwBolt,a.channel);
    V right=b.tip-pole*(.744f+.038f*sway)-r*(.177f+.047f*guide)-up*(.063f+.063f*guide);
    V left=c.at(-.597f-.051f*sway,-.203f+.041f*breath+.046f*beat,.253f-.157f*beat);
    left+=f*(.244f*a.draw-.136f*a.throwBolt)+up*(.13f*a.draw-.136f*a.throwBolt);
    left=mix(left,c.at(-.469f,.206f,.362f),a.lift);
    left=mix(left,nova?c.at(-.63f,.296f,.218f):c.at(-.346f,.079f,.603f),a.channel);
    left=mix(left,c.at(-.512f,-.217f,.508f),a.cast);
    left=mix(left,c.at(-.383f,-.484f,-.29f),a.blink);
    if(down) {
        left=root-r*.422f+f*.697f+up*.148f;
        right=b.tip-pole*.54f-r*.221f+up*.054f;
    }
    b.rightHand=reach(1,right);
    b.leftHand=reach(0,left);
    if(!full)return s;

    // A delayed, slightly over-corrected inspection of its own palm. The
    // brass neck locks straight ahead as soon as the staff comes to bear.
    const float idle=down?0.f:(1-run)*(1-std::max({a.throwBolt,a.draw,a.cast,a.lift,a.channel,a.blink,a.brake}));
    const float glance=idle*pulse(.31f,.69f,.82f,.994f,std::sin(seconds*1.19f-.45f));
    const float look=p.yaw-(p.showcase?.198f:.046f)-.171f*glance+.041f*beat;
    const float nod=down?.878f:.026f+.149f*glance+.139f*run-.171f*a.lift+.187f*a.cast
                    +.288f*a.blink-.157f*hurt+.019f*breath;
    s.head=facing(c.at(.009f,.262f,.034f),look,nod,
                  .51f*bank+idle*(.084f+.034f*sway-.165f*glance)-.145f*a.recoil);
    for(int i=0;i<2;i++) {
        const float side=i?1.f:-1.f;
        const V out=s.hips.r*side;
        s.joints[i]=s.hips.p+out*.119f;
        s.knees[i]=sable::kneePole(s.joints[i],s.boots[i].p,unit(planar(s.boots[i].f),f),out);
        const V hint=c.r*(side*.76f)-up*(.84f-.35f*a.cast)-c.f*.58f
                    -r*(i?.419f*guide+.173f*a.channel:0.f);
        s.elbows[i]=hinge(s.shoulders[i],i?b.rightHand:b.leftHand,hint,upperArm,forearm);
    }
    s.wind=std::max({run*.72f,a.blink,.69f*a.brake,.73f*a.cast,.91f*a.channel,.47f*a.throwBolt});
    const V flow=travel-f*std::min(0.f,dp(f,travel));
    s.trail=unit(mix(f,flow,run*.61f)+r*(.108f*sway+.24f*a.twist),f)*-1.f;
    return s;
}

// Rivets and embroidery share a four-point survey mark. Raise its centre
// off the backing so the metal facets catch light from either side.
void star(Geo& g,V p,V across,V high,V normal,Mat body,Mat light) {
    const V axis[]{high,across,high*-1.f,across*-1.f};
    const V centre=p+normal;
    for(int j=0;j<4;j++) {
        const V corner=p+(axis[j]+axis[(j+1)%4])*.226f;
        g.tri(centre,p+axis[j],corner,light,body,body);
        g.tri(centre,corner,p+axis[(j+1)%4],body);
    }
}

// A mismatched pair of apertures. A sticking shutter closes a fraction
// later than its partner and leaves a little horizontal bar of light.
void eye(Geo& g,const Frame& h,float side,float seconds,const Spectrum& e,bool down) {
    const bool left=side<0;
    const float radius=left?.061f:.052f;
    const V p=h.at(side*.079f,left?.024f:.014f,.204f);
    g.tube(p-h.f*.012f,p+h.f*.006f,radius+.009f,radius+.004f,black,12);
    g.tube(p+h.f*.006f,p+h.f*.012f,radius+.004f,radius,left?brass:bronze,12);
    g.tube(p+h.f*.012f,p+h.f*.017f,radius*.863f,radius*.797f,socket,12);
    const float clock=std::fmod(seconds+(left?.097f:0.f),5.18f);
    const float blink=down?1.f:pulse(3.37f,3.435f,3.471f,3.59f,clock);
    const float iris=radius*(left?.485f:.534f);
    const V focus=p+h.f*.019f+h.r*(.006f*std::sin(1.19f*seconds)-.004f*side);
    const V x=h.r*(iris*.79f),y=h.u*(iris*(1-.899f*blink));
    V prev=focus+x;
    for(int j=1;j<=12;j++) {
        const float a=j*tau/12.f;
        const V next=focus+x*std::cos(a)+y*std::sin(a);
        g.tri(focus+h.f*.004f,prev,next,e.peak,e.iris,e.iris);
        prev=next;
    }
    if(!down) {
        const V glint=focus-x*.42f+y*.64f+h.f*.005f;
        g.quad(glint-x*.22f,glint+y*.21f,glint+x*.22f,glint-y*.21f,e.peak);
    }
    const V brow=h.at(.082f*side,left?.113f:.095f,.208f);
    g.tube(brow-h.r*(side*.032f)+h.u*(left?-.004f:.013f),
           brow+h.r*(side*.033f)+h.u*(left?.01f:-.006f),.009f,.006f,leather,5);
}

void mask(Geo& g,const Rig& s,const Player& p,float seconds,const Spectrum& e,const Livery& crew) {
    const auto& h=s.head;
    const auto& c=s.chest;
    const bool down=p.action==Action::Down;
    g.tube(c.at(0,-.061f,0),h.at(0,-.072f,0),.083f,.072f,black,9,false);
    for(int j=0;j<3;j++) {
        const V a=mix(c.p,h.p,.206f+.11f*j);
        g.tube(a,a+unit(h.p-c.p)*.018f,.088f,.087f,j==1?brass:iron,9,false);
    }
    loft(g,h,{{-.153f,.114f,.111f},{-.071f,.188f,.156f},{.081f,.197f,.176f},
              {.159f,.15f,.14f},{.189f,.106f,.121f}},ocean);
    // A pressed porcelain faceplate sits proud of the round boiler head.
    // The chin is a separate part, slightly off centre, with an enamelled
    // smile that didn't quite line up when the jaw was screwed back on.
    plate(g,h,{{-.192f,.092f},{-.142f,.155f},{.122f,.155f},{.19f,.113f},{.193f,-.033f},
               {.101f,-.151f},{-.087f,-.158f},{-.19f,-.048f}},.057f,.172f,
               crew.locator?signalInk:bronze,.143f);
    plate(g,h,{{-.178f,.098f},{-.127f,.148f},{.132f,.148f},{.182f,.086f},{.168f,-.048f},
               {.113f,-.092f},{-.117f,-.097f},{-.165f,-.057f}},.133f,.2f,
               crew.locator?signalIvory:faceplate,.106f);
    plate(g,h,{{-.096f,-.099f},{.111f,-.094f},{.081f,-.145f},{.037f,-.162f},
               {-.06f,-.157f}},.128f,.192f,jaw,.115f);
    for(float side:{-1.f,1.f}) {
        eye(g,h,side,seconds,e,down);
        // Dabs of rouge and a pair of slotted screws in place of dimples.
        const V cheek=h.at(.113f*side,-.048f,.201f);
        g.tube(cheek,cheek+h.f*.003f,.021f,.018f,paint(0xd57159,.243f),9);
        const V bolt=h.at(.141f*side,.088f,.199f);
        g.tube(bolt-h.f*.006f,bolt+h.f*.007f,.01f,.009f,bronze,6);
        g.tube(bolt+h.f*.008f-h.r*.007f,bolt+h.f*.008f+h.r*.007f,.002f,.002f,black,4,false);
        const V out=h.r*side;
        const V ear=h.at(side*.207f,-.006f,-.014f);
        bearing(g,ear,out,.083f,brass,e.iris);
        conduit(g,ear+up*-.047f,ear+out*.042f-up*.172f,c.at(side*.135f,.014f,-.13f),
                c.at(side*.077f,.024f,-.088f),h.f,.012f,bronze);
        g.tube(h.at(side*.083f,-.104f,-.064f),c.at(side*.084f,.016f,.034f),.025f,.021f,nickel,6,false);
    }
    const V lip=h.at(.008f,-.074f,.204f);
    g.tube(lip-h.r*.046f+h.u*.011f,lip,.006f,.006f,black,5);
    g.tube(lip,lip+h.r*.039f+h.u*.004f,.006f,.005f,black,5);
    g.tube(lip+h.r*.039f+h.u*.004f,lip+h.r*.057f+h.u*.023f,.005f,.004f,black,5);
    for(int j=-1;j<=1;j++)box(g,h,h.at(.013f+j*.022f,-.125f,.194f),.009f,.022f,.007f,bronze);
    plate(g,h,{{-.012f,-.027f},{.001f,-.004f},{.016f,-.029f},{.002f,-.036f}},.201f,.217f,brass);
    // The recessed service port stays under the hat. The winding key
    // itself comes through the cape where the gameplay camera can see it.
    bearing(g,h.at(0,-.018f,-.183f),h.f*-1.f,.097f,bronze,e.core);
}

// Each missing piece of the brim is cut out of both plies. The worn
// binding follows the torn edge and breaks where the two deep rents are.
void brim(Geo& g,const Rig& s,float seconds,bool locator) {
    const auto& h=s.head;
    constexpr int n=36;
    struct Rim { V root,crease,cord,edge; };
    const auto sample=[&](int i) {
        const float a=tau*float(i)/n,x=std::sin(a),z=std::cos(a);
        const float notch=i==5?.146f:i==14?.088f:i==17?.162f:i==23?.064f:i==29?.108f:0;
        const float curl=.039f*std::sin(2*a+.33f)+.018f*std::cos(5*a-.8f);
        const float flap=.017f*std::sin(seconds*3.42f+a*3.f)+s.wind*(.072f-.123f*z);
        const float lip=.174f+.061f*z+curl+flap+.048f*std::max(0.f,-x)-.39f*notch;
        const V root=h.at(x*.206f,.17f+.013f*z,z*.193f);
        const V edge=h.at(x*(.561f+.034f*z-notch)+.019f*std::sin(3*a),lip,
                          z*(.457f-.021f*x-notch)-.024f);
        const V crease=mix(root,edge,.49f)-h.u*(.032f+.012f*std::sin(3*a));
        return Rim{root,crease,mix(crease,edge,.86f)+h.u*.006f,edge};
    };
    const V layer=h.u*.021f;
    // Use the outer fold itself as the locator. It stays continuous
    // through the curl and narrows naturally at each tear. Keep the dark
    // piping so the ivory also has an edge against sunlit snow.
    const Mat inner=locator?tone(signalIvory,.882f):wool;
    const Mat outer=locator?signalIvory:blue;
    Rim a=sample(0);
    for(int j=1;j<=n;j++) {
        const auto b=sample(j%n);
        const bool torn=j==5||j==6||j==17||j==18||j==29;
        const Mat border=locator?signalInk:torn?leather:braid;
        g.quad(a.root,b.root,b.crease,a.crease,fold,fold,wool,wool);
        g.quad(a.crease,b.crease,b.cord,a.cord,inner,inner,outer,outer);
        const Mat lip=locator?signalInk:torn?fold:bronze;
        g.quad(a.cord,b.cord,b.edge,a.edge,border,border,lip,lip);
        g.quad(a.edge,b.edge,b.edge-layer,a.edge-layer,torn?bronze:leather);
        g.quad(a.edge-layer,b.edge-layer,b.crease-layer,a.crease-layer,lining,lining,fold,fold);
        g.quad(a.crease-layer,b.crease-layer,b.root-layer,a.root-layer,fold);
        // The high gameplay camera can see the survey marks on the
        // upper face of the brim even when the mask is in silhouette.
        if(j==3||j==12||j==26||j==32) {
            const V p=(a.crease+b.crease+a.cord+b.cord)*.25f;
            const V radial=(a.cord+b.cord-a.crease-b.crease)*.185f;
            star(g,p+h.u*.005f,(b.cord-a.cord)*.39f,radial,h.u*.005f,
                 locator?signalInk:braid,locator?bronze:gilt);
        }
        if(!torn && j%3!=0) {
            const V v=h.u*.003f;
            const V l=mix(a.cord,b.cord,.19f)+v,r=mix(a.cord,b.cord,.71f)+v;
            g.quad(l,r,r+unit(b.crease-b.cord)*.008f,l+unit(a.crease-a.cord)*.008f,braid);
        }
        a=b;
    }
}

void hat(Geo& g,const Rig& s,float seconds,const Spectrum& e,const Livery& crew) {
    const Frame& h=s.head;
    brim(g,s,seconds,crew.locator);
    // Successive sections turn right around the crook of the point. That
    // gives a full underside to the fold, including when viewed from behind.
    struct Row {float x,y,z,width,depth,bend;};
    constexpr Row rows[]{
        { .0f,.149f, .0f,.242f,.216f,.00f},
        { .0f,.183f, .0f,.282f,.247f,.00f},
        { .0f,.216f,-.003f,.271f,.239f,.04f},
        { .0f,.284f,-.009f,.249f,.222f,.066f},
        {-.008f,.304f,-.013f,.252f,.225f,.053f},
        {-.026f,.355f,-.017f,.203f,.191f,.147f},
        {-.021f,.382f,-.028f,.211f,.182f,.171f},
        {-.044f,.473f,-.046f,.16f,.141f,.25f},
        {-.104f,.527f,-.072f,.152f,.123f,.47f},
        {-.132f,.581f,-.102f,.114f,.102f,.68f},
        {-.212f,.635f,-.126f,.091f,.076f,1.10f},
        {-.314f,.648f,-.146f,.068f,.057f,1.68f},
        {-.398f,.604f,-.148f,.044f,.04f,2.05f},
        {-.451f,.524f,-.15f,.011f,.012f,2.49f}
    };
    constexpr int n=16;
    std::array<V,n> last{},ring{};
    V tip{};
    for(int j=0;j<int(std::size(rows));j++) {
        const auto& q=rows[j];
        const float lag=std::sin(2.81f*seconds-.29f*j);
        const float w=ramp(.28f,1.f,float(j)/(std::size(rows)-1));
        const V centre=h.at(q.x-w*.027f*lag,q.y+w*(.023f*lag+.047f*s.wind),q.z)
                      +s.trail*(w*.234f*s.wind);
        const V across=h.r*std::cos(q.bend)+h.u*std::sin(q.bend);
        for(int i=0;i<n;i++) {
            const float a=tau*float(i)/n;
            const float pleat=1.f+.061f*std::sin(5*a+.59f*j);
            const float tuck=q.width*(.057f*std::sin(3*a+.51f*j)+.042f*std::cos(a));
            ring[i]=centre+across*(std::sin(a)*q.width*pleat)+h.f*(std::cos(a)*q.depth*pleat)+h.u*tuck;
        }
        for(int i=0;i<n;i++) {
            const int k=(i+1)%n;
            if(!j){g.tri(centre,ring[i],ring[k],fold);continue;}
            // A weathered leather hatband, bright salvage webbing and a
            // three-panel darn in visibly different cloth on the near side.
            const bool patch=(i==12||i==13)&&(j==7||j==8);
            Mat cloth=j==2?leather:j==3?crew.cloth:j==4?braid:j==5?fold:
                      j==6?blue:patch?dusk:j==13?bronze:wool;
            const float fade=.91f+.067f*float((i*5+j*3)%4);
            const Mat brighter=tone(cloth,fade);
            g.quad(last[i],ring[i],ring[k],last[k],cloth,brighter,brighter,cloth);
            if(j>4 && (i==2||i==10||i==14)) {
                const V width=(ring[k]-ring[i])*.082f;
                const V seam=unit(ring[i]-centre)*.002f;
                g.quad(last[i]+seam,ring[i]+seam,ring[i]+seam+width,
                       last[i]+seam+(last[k]-last[i])*.082f,i==2?bronze:blue);
            }
            if(patch) {
                const auto stitch=[&](V a,V b) {
                    const V v=unit(a-centre)*.003f;
                    g.tube(mix(a,b,.2f)+v,mix(a,b,.71f)+v,.004f,.004f,braid,4,false);
                };
                stitch(last[i],last[k]);stitch(last[i],ring[i]);
            }
        }
        last=ring;tip=centre;
    }
    // A brass survey pin where a plume would be. The lead falls under
    // gravity rather than rotating with the hat's bend.
    const V pin=h.at(-.048f,.253f,.239f);
    bearing(g,pin,h.f,.068f,bronze,black);
    star(g,pin+h.f*.012f,h.r*.061f,h.u*.094f,h.f*.016f,brass,gilt);
    g.sphere(pin+h.f*.029f,.019f,e.core,7,4);
    const V hang=unit(s.trail*(s.wind*.82f)+h.r*(.25f*std::sin(seconds*3.7f))-up);
    const V end=tip+hang*.12f;
    g.tube(tip-hang*.01f,tip+hang*.034f,.024f,.016f,brass,7);
    g.tube(tip+hang*.026f,end,.006f,.006f,bronze,5,false);
    g.tube(end-hang*.04f,end,.014f,.043f,brass,8);
    g.tube(end,end+hang*.012f,.045f,.043f,gilt,8);
    g.sphere(end+hang*.019f,.019f,e.iris,7,4);
}

// Keep the hem off the forward knee and the passing shin. The support
// point is sampled at the height of the cloth, so the folds settle back
// onto the leg as soon as it passes, including when backing away.
V roundLegs(const Rig& s,V p,V radial,float weight) {
    const V tangent=cross(radial,up);
    for(int i=0;i<2;i++) {
        const auto knee=s.knees[i];
        const V end=p.y>knee.y?s.joints[i]:s.boots[i].p;
        const float height=end.y-knee.y;
        const float t=std::abs(height)>.001f?sat((p.y-knee.y)/height):0.f;
        const V delta=mix(knee,end,t)-p;
        const float side=dp(delta,tangent);
        const float push=dp(delta,radial)+.128f-1.81f*side*side;
        if(push>0)p+=radial*(push*weight);
    }
    return p;
}

void robe(Geo& g,const Rig& s,float seconds,const Livery& crew) {
    const auto& h=s.hips;
    constexpr int strips=24;
    constexpr float length[]{0,.209f,.427f,.655f,.83f,.859f,.925f,.947f,1};
    std::array<V,strips+1> prev{},next{};
    const float drop=std::min(h.p.y-.012f,.687f);
    const float swing=.073f*s.run*std::cos(s.gait)+.019f*std::sin(2.36f*seconds);
    for(int j=0;j<int(std::size(length));j++) {
        const float v=length[j],w=v*v;
        const float slit=.058f+.397f*v+.123f*s.wind*w;
        for(int i=0;i<=strips;i++) {
            const float u=float(i)/strips;
            const float angle=slit+(tau-2*slit)*u+swing*v;
            const float x=std::sin(angle),z=std::cos(angle);
            const float tuck=(i%3==1?-.026f:.014f)*v;
            const float billow=.022f*std::sin(i*1.62f-3*v+seconds*3.2f)*w*(.36f+s.wind);
            const float nick=i==1||i==7||i==17?.099f:i==4||i==14||i==21?.048f:.0f;
            const float rip=ramp(.54f,1,v)*nick+w*.034f*std::sin(i*1.49f);
            const float y=.075f-v*drop+w*(.042f+.065f*z+.053f*x+.094f*s.wind)+rip;
            V p=h.at(x*(.218f+.213f*v+.044f*w+tuck+billow),y,
                     z*(.169f+.212f*v+tuck+billow)+.041f*v);
            p+=s.trail*(w*(.072f+.184f*s.wind)) + h.r*(w*swing);
            p.y=std::max(.071f,p.y);
            next[i]=roundLegs(s,p,h.r*x+h.f*z,ramp(.02f,.37f,v));
        }
        if(j)for(int i=0;i<strips;i++) {
            const bool border=i==0||i==strips-1;
            const Mat main=border?blue:i%3==1?wool:i%3==0?fold:blue;
            const Mat hem=j==5||j==7?braid:j==6?leather:j==8?fold:main;
            const Mat light=tone(hem,i%3==1?1.105f:.893f);
            g.quad(prev[i],prev[i+1],next[i+1],next[i],hem,light,light,hem);
            if(border) {
                const int k=i==0?0:strips;
                g.tube(prev[k],next[k],.012f,.011f,j==6?crew.cloth:braid,5,false);
            }
            if(j==6 && i%3==2) {
                const V a=prev[i],b=prev[i+1],d=next[i],c=next[i+1];
                const V out=unit(planar((a+b+c+d)*.25f-h.p))*.003f;
                g.quad(mix(a,b,.5f)+out,mix(b,c,.5f)+out,mix(d,c,.5f)+out,
                       mix(a,d,.5f)+out,crew.hem);
            }
        }
        prev=next;
    }
}

void windingKey(Geo& g,const Rig& s,V socketCentre,float seconds);

void cape(Geo& g,const Rig& s,const Player& player,float seconds,const Livery& crew) {
    const auto& c=s.chest;
    const auto& h=s.hips;
    constexpr int width=20;
    constexpr float span[]{0,.187f,.353f,.477f,.59f,.736f,.848f,.875f,.953f,1.f};
    const float wind=s.wind;
    const float sway=.059f*std::sin(2.13f*seconds)+.073f*s.run*std::cos(s.gait-.62f);
    // The local cape keeps its dye when the locator switches off on a
    // downed diver. The portrait and the three ally kits keep their silks.
    const auto dye=crew.cloth.color,localDye=rescue[0].cloth.color;
    const bool local=!player.showcase && dye.r==localDye.r && dye.g==localDye.g && dye.b==localDye.b;
    const Mat ground=local?paint(0x12736e,.37f,Surface::Cloth):crew.shade;
    const Mat edge=local?paint(0x6be5bb,.35f,Surface::Cloth):crew.cloth;
    std::array<V,width+1> last{},row{};
    for(int j=0;j<int(std::size(span));j++) {
        const float v=span[j],tail=ramp(.31f,1,v);
        for(int i=0;i<=width;i++) {
            const float x=2.f*i/width-1.f;
            const float gather=std::cos(tau*i/4.f+.93f*v);
            const float wave=std::sin(seconds*(3.24f+1.47f*wind)+x*4.f-v*5.21f);
            const float split=i==6?.245f:i==14?.338f:i==8||i==18?.135f:0.f;
            const float fray=tail*tail*(split+.028f*float((i*7)%4));
            const V shoulder=c.at(.309f*x,.046f-.065f*x*x,-.191f+.122f*x*x+.013f*gather);
            const V back=h.at(.434f*x-.029f,.045f,-.345f+.089f*x*x+.036f*gather);
            const float u=sat(v*2.32f);
            V p=mix(shoulder,back,u);
            p-=c.f*(.059f*std::sin(u*.5f*tau));
            const float stretch=sat((v-.431f)/.569f);
            p+=s.trail*(stretch*(.315f+wind*.575f)+wind*(.138f*u-fray)+.048f*wave*v);
            p+=h.r*(stretch*(x*(.248f+.149f*wind)-.122f+sway+.053f*wave));
            const float fall=std::min(.622f,h.p.y-.091f)*(.969f-.644f*wind);
            p.y+=stretch*(-fall+.095f*x*x+.092f*x+.047f*gather+.075f*wave)+fray*(1-.62f*wind);
            p.y=std::max(.044f,p.y);
            row[i]=p;
        }
        if(j)for(int i=0;i<width;i++) {
            const bool binding=i==0||i==width-1||j==7;
            const Mat base=binding?braid:(i==1||i==width-2||j==8)?edge:ground;
            const Mat a=tone(base,i%4==0?1.19f:.89f),b=tone(base,i%4==2?.623f:1.03f);
            g.quad(last[i],row[i],row[i+1],last[i+1],a,a,b,b);
            if(j>=2 && j<=5 && (i==7||i==12)) {
                // The two pennant seams run over the folds, not through
                // the middle of a flat decoration behind the shoulders.
                const V d=s.trail*.004f;
                const float q=i==7?.85f:.03f;
                g.quad(mix(last[i],last[i+1],q)+d,mix(row[i],row[i+1],q)+d,
                       mix(row[i],row[i+1],q+.12f)+d,mix(last[i],last[i+1],q+.12f)+d,braid);
            }
        }
        if(j==2 && !player.showcase) {
            // The centre seam follows the body above the free ends of
            // the cape, including during a strafe or a blink.
            windingKey(g,s,mix(last[10],row[10],.61f),player.action==Action::Down?0.f:seconds);
        }
        if(j==3 && player.showcase) {
            const V d=s.trail*.011f;
            const V centre=mix(last[10],row[10],.52f)+d;
            const V longArm=(last[10]-row[10])*1.06f;
            const V shortArm=(row[12]-row[8])*.423f;
            star(g,centre,shortArm,longArm,s.trail*.031f,braid,crew.hem);
        }
        last=row;
    }
}

void coat(Geo& g,const Rig& s,const Spectrum& e,const Livery& crew) {
    const auto& c=s.chest;
    const auto& h=s.hips;
    loft(g,c,{{-.52f,.19f,.136f},{-.383f,.18f,.129f},{-.241f,.205f,.145f},
              {-.083f,.247f,.172f},{.032f,.221f,.136f}},wool);
    // Overlapping lapels cover the battery but leave its escapement in
    // sight. The two hems run down to opposite sides of the belt.
    for(float side:{-1.f,1.f}) {
        plate(g,c,{{.018f*side,-.301f},{.017f*side,-.058f},{.127f*side,.011f},
                   {.229f*side,-.041f},{.192f*side,-.163f},{.092f*side,-.327f}},
              .075f,.161f,side>0?blue:fold,.18f);
        const V a=c.at(.15f*side,-.064f,.158f),b=c.at(.039f*side,-.162f,.178f);
        const V d=h.at(-.103f*side,.139f,.158f);
        const V across=c.r*(side*.041f);
        g.quad(a,b,b+across,a+across,braid);
        g.quad(b,d,d+across,b+across,braid,leather,leather,braid);
        g.tube(a,b,.009f,.012f,braid,5,false);
        g.tube(b,d,.012f,.008f,braid,5,false);
    }
    // The turned cowl is cut low at the chin and high behind the neck.
    loft(g,c,{{-.102f,.241f,.177f,.01f,0,-.046f},{-.054f,.288f,.205f,0,0,-.037f},
              {.007f,.262f,.193f,0,0,-.052f},{.064f,.191f,.162f,0,0,-.054f}},crew.shade);
    loft(g,c,{{-.076f,.277f,.207f,0,0,-.032f},{-.052f,.295f,.218f,0,0,-.042f},
              {-.022f,.274f,.213f,0,0,-.038f}},crew.cloth);
    loft(g,c,{{.007f,.263f,.195f,0,0,-.052f},{.027f,.25f,.183f,0,0,-.052f},
              {.073f,.199f,.152f,-.015f,0,-.048f}},lining);
    const V pin=c.at(0,-.119f,.218f);
    bearing(g,pin,c.f,.085f,brass,ocean);
    star(g,pin+c.f*.014f,c.r*.058f,c.u*.075f,c.f*.013f,gilt,braid);
    g.sphere(pin+c.f*.03f,.026f,e.iris,8,5);
    g.tube(pin-c.u*.051f,c.at(0,-.229f,.18f),.009f,.009f,brass,5);
    g.tube(c.at(0,-.204f,.181f),c.at(0,-.251f,.181f),.029f,.003f,gilt,5);
    // Salvaged tool belt. Two different buckles and a spare glass fuse
    // on the hip hint at what is underneath the costume.
    loft(g,h,{{.012f,.228f,.18f,0,0,.019f},{.049f,.235f,.182f,0,0,.021f},
              {.136f,.214f,.166f,0,0,-.005f}},leather);
    loft(g,h,{{.044f,.238f,.185f,0,0,.019f},{.066f,.231f,.186f,0,0,.013f}},bronze);
    box(g,h,h.at(-.007f,.09f,.179f),.142f,.085f,.033f,brass);
    box(g,h,h.at(-.007f,.09f,.198f),.103f,.049f,.012f,leather);
    box(g,h,h.at(-.029f,.09f,.207f),.071f,.012f,.011f,gilt);
    box(g,h,h.at(.176f,.056f,.113f),.123f,.161f,.102f,leather);
    box(g,h,h.at(.176f,.101f,.126f),.132f,.071f,.101f,bronze);
    box(g,h,h.at(.176f,.075f,.18f),.033f,.047f,.023f,gilt);
    const V vial=h.at(-.202f,.036f,.141f);
    g.tube(vial-up*.081f,vial+up*.043f,.042f,.036f,e.aura,8);
    for(float d:{-.071f,.039f})
        g.tube(vial+up*d,vial+up*(d+.025f),.049f,.043f,brass,8);
    g.tube(vial+up*.055f,vial+up*.085f,.024f,.029f,leather,7);
}

void feet(Geo& g,const Rig& s,const Spectrum& e,const Livery& crew) {
    for(int i=0;i<2;i++) {
        const float side=i?1.f:-1.f;
        const auto& boot=s.boots[i];
        const V hip=s.joints[i],knee=s.knees[i],ankle=boot.p;
        const auto leg=along(knee,hip-knee,s.hips.f);
        const auto tibia=along(ankle,knee-ankle,boot.f);
        const auto cap=along(knee,tibia.u+leg.u,boot.f);
        g.tube(hip,knee,.079f,.069f,iron,8,false);
        g.tube(leg.at(0,.123f,0),leg.at(0,.32f,0),.081f,.092f,ocean,8);
        g.sphere(knee,.09f,black,8,5);
        bearing(g,knee+cap.r*(side*.083f),cap.r*side,.066f,bronze,e.iris);
        plate(g,cap,{{-.069f,.019f},{-.043f,.074f},{.059f,.061f},{.071f,.002f},
                     {.026f,-.087f},{-.047f,-.056f}},.049f,.109f,glaze,.24f);
        // Two exposed pistons and an interrupted back rail. The thin gaps
        // between the shafts stay open as the knee folds on a blink.
        for(float x:{-.054f,.054f}) {
            const auto point=[&](float y){return tibia.at(x,y,-.004f);};
            g.tube(point(.055f),point(.413f),.022f,.021f,nickel,7,false);
            g.tube(point(.092f),point(.244f),.035f,.035f,side*x>0?bronze:ocean,7);
            g.tube(point(.215f),point(.247f),.039f,.037f,brass,7);
        }
        loft(g,tibia,{{.271f,.078f,.06f},{.315f,.092f,.073f},{.393f,.09f,.082f}},ocean);
        loft(g,tibia,{{.294f,.088f,.073f},{.321f,.096f,.081f}},crew.mark);
        plate(g,tibia,{{-.046f,.104f},{-.078f,.213f},{-.051f,.318f},{.056f,.31f},
                       {.069f,.203f},{.038f,.154f}},.034f,.081f,ivory,.194f);
        box(g,tibia,tibia.at(0,.245f,.082f),.019f,.072f,.008f,bronze);
        // The sole matches the heroSkeleton contact samples exactly.
        loft(g,boot,{{-.126f,.094f,.172f,.054f},{-.094f,.114f,.174f,.053f},
                     {-.066f,.113f,.169f,.052f}},rubber);
        loft(g,boot,{{-.071f,.112f,.17f,.052f},{-.023f,.111f,.159f,.048f},
                     {.047f,.097f,.109f,.003f},{.103f,.08f,.088f}},ocean);
        loft(g,boot,{{-.063f,.104f,.086f,.139f},{-.022f,.098f,.08f,.136f},
                     {.017f,.088f,.058f,.125f},{.041f,.049f,.039f,.104f}},porcelain);
        loft(g,boot,{{.046f,.109f,.113f},{.078f,.105f,.101f}},brass);
        bearing(g,boot.at(side*.103f,.009f,-.019f),boot.r*side,.058f,bronze,crew.mark);
        for(float x:{-.043f,.043f})
            box(g,boot,boot.at(x,-.02f,.211f),.014f,.026f,.011f,bronze);
    }
}

void hand(Geo& g,const Frame& palm,float side,float curl,const Spectrum& e) {
    // Three salvage pincers and an opposable thumb. Each has a hinge at
    // the palm and another at the knuckle. The inner pads face the focus.
    box(g,palm,palm.p,.146f,.071f,.142f,iron);
    box(g,palm,palm.at(0,-.033f,-.004f),.128f,.033f,.132f,glaze);
    bearing(g,palm.at(0,.036f,0),palm.u,.047f,bronze,e.core);
    for(int j=-1;j<=1;j++) {
        const float length=j==0?.078f:.064f;
        const V root=palm.at(.053f*j,0,.06f);
        const V mid=root+palm.r*(j*.018f*(1.f-curl))+palm.f*length+palm.u*(.034f*curl);
        const V tip=mid+palm.f*(.052f-.047f*curl)+palm.u*(.011f+.052f*curl);
        g.tube(root,mid,.019f,.016f,j?glaze:brass,6);
        g.tube(mid-palm.r*.02f,mid+palm.r*.02f,.019f,.019f,black,6);
        g.tube(mid,tip,.017f,.011f,porcelain,6);
    }
    const V knuckle=palm.at(-side*.113f,.041f,.018f);
    g.tube(palm.at(-side*.044f,-.003f,-.019f),knuckle,.026f,.021f,bronze,6);
    g.tube(knuckle,palm.at(-side*(.113f-.025f*curl),.082f,.068f),.022f,.013f,porcelain,6);
}

void sleeves(Geo& g,const Rig& s,const Player& p,float seconds,const Spectrum& e,const Livery& crew) {
    const auto& b=s.blade;
    const auto& c=s.chest;
    const V front=direction(p.yaw),right=rightOf(front);
    for(int i=0;i<2;i++) {
        const float side=i?1.f:-1.f;
        const V out=c.r*side;
        const V shoulder=s.shoulders[i],elbow=s.elbows[i],wrist=i?b.rightHand:b.leftHand;
        const Frame upper=along(elbow,shoulder-elbow,c.f);
        const Frame lower=along(wrist,elbow-wrist,up+out*.56f);
        const Frame cover=along(shoulder,upper.u+c.u*.91f+out*.42f,c.f);
        g.tube(elbow,shoulder,.063f,.086f,black,8,false);
        // Turned-back, gold-bound bell sleeves. The lacquer shoulder
        // plates sit above their folds and carry the local rescue marks.
        loft(g,upper,{{.039f,.146f,.142f,-.013f,0,.036f},{.075f,.154f,.151f,-.014f,0,.036f},
                      {.171f,.119f,.12f,0,0,.018f},{.243f,.126f,.133f},{.319f,.112f,.107f}},wool);
        loft(g,upper,{{.023f,.149f,.146f,-.014f,0,.036f},{.041f,.153f,.15f,-.014f,0,.036f}},lining);
        loft(g,upper,{{.042f,.153f,.151f,-.014f,0,.036f},{.063f,.156f,.153f,-.014f,0,.036f}},braid);
        loft(g,upper,{{.065f,.157f,.155f,-.014f,0,.036f},{.097f,.15f,.15f,-.013f,0,.035f}},blue);
        loft(g,cover,{{-.109f,.144f,.157f},{-.049f,.153f,.164f,0,0,.016f},
                      {.04f,.141f,.131f},{.079f,.097f,.099f}},crew.shade);
        loft(g,cover,{{-.091f,.15f,.169f},{-.064f,.159f,.17f}},crew.cloth);
        loft(g,cover,{{-.017f,.155f,.158f},{.04f,.148f,.149f},{.091f,.106f,.094f},
                      {.111f,.064f,.059f}},crew.locator?signalIvory:glaze,crew.locator?&signalInk:&bronze);
        const V badge=cover.at(side*.141f,.016f,.011f);
        bearing(g,badge,cover.r*side,.053f,brass,crew.mark);
        g.sphere(elbow,.076f,black,8,5);
        bearing(g,elbow+out*.071f,out,.052f,bronze,gilt);
        // The open linkage and its bright return tendon are visible in
        // the gap between the loose sleeve and the porcelain wrist.
        for(float x:{-.047f,.047f}) {
            const auto at=[&](float y){return lower.at(x,y,0);};
            g.tube(at(.053f),at(.345f),.019f,.021f,nickel,6,false);
            g.tube(at(.142f),at(.287f),.029f,.035f,side*x>0?bronze:ocean,7);
            g.tube(at(.163f),at(.184f),.031f,.032f,brass,6,false);
        }
        conduit(g,lower.at(0,.303f,.031f),lower.at(.017f,.234f,.101f),
                lower.at(-.027f,.152f,.065f),lower.at(0,.104f,.024f),lower.r, .013f,crew.mark);
        loft(g,lower,{{.018f,.069f,.059f},{.072f,.087f,.076f},{.118f,.092f,.081f},
                      {.142f,.073f,.069f}},porcelain);
        loft(g,lower,{{.047f,.084f,.075f},{.065f,.09f,.081f}},brass);
        box(g,lower,lower.at(0,.096f,.078f),.033f,.023f,.009f,e.iris);
        const float power=b.power;
        const float curl=p.action==Action::Down?.94f:
            (i?.72f:.44f)-.323f*power+.087f*std::sin(seconds*2.57f+.74f*i);
        const V normal=i?right*.84f+up*.37f+front*.19f:up-right*.21f+front*(.13f+.4f*power);
        const Frame palm=along(wrist,normal,front+right*(side*.224f));
        hand(g,palm,side,curl,e);
    }
}

// An open, rectangular-section instrument ring. The near and far faces
// keep their own colour when the gimbal rotates edge-on to the viewer.
void arc(Geo& g,V centre,V horizontal,V vertical,float radius,float width,
         float start,float sweep,Mat metal,Mat rim,int segments) {
    const V depth=unit(cross(horizontal,vertical))*(.39f*width);
    const auto section=[&](float angle) {
        const V ray=horizontal*std::cos(angle)+vertical*std::sin(angle);
        const V outside=centre+ray*(radius+width*.5f),inside=centre+ray*(radius-width*.5f);
        return std::array<V,4>{inside-depth,outside-depth,outside+depth,inside+depth};
    };
    auto last=section(start);
    if(sweep<tau)g.quad(last[0],last[1],last[2],last[3],rim);
    for(int i=1;i<=segments;i++) {
        const auto row=section(start+sweep*float(i)/segments);
        for(int k=0;k<4;k++) {
            const int j=(k+1)%4;
            g.quad(last[k],last[j],row[j],row[k],k%2?metal:rim);
        }
        last=row;
    }
    if(sweep<tau)g.quad(last[3],last[2],last[1],last[0],rim);
}

void windingKey(Geo& g,const Rig& s,V socketCentre,float seconds) {
    // Tip the axle up as the cape streams out. Both holes in the bow
    // remain open to the high rear view and clear of the flapping cloth.
    const V back=unit(planar(s.trail*.6f-s.chest.f*.4f),s.trail);
    const V axle=unit(back+up*(.575f+.28f*s.wind));
    const V across=unit(cross(up,axle)),rise=cross(axle,across);
    const V mount=socketCentre+axle*.038f;
    const V hub=mount+axle*.278f;
    constexpr Mat edge=paint(0xffc34c,.625f,Surface::Metal);
    constexpr Mat side=paint(0xac6828,.213f,Surface::Metal);
    bearing(g,mount,axle,.118f,bronze,black);
    g.tube(socketCentre-axle*.034f,hub,.049f,.038f,side,8,false);
    g.tube(mount+axle*.021f,mount+axle*.071f,.077f,.062f,brass,8);
    // A quarter turn, a little catch, and another quarter turn. The
    // escapement keeps ticking at rest and kicks with each spell.
    const float tick=seconds*1.23f;
    const float angle=tick+.229f*std::sin(4.f*tick)+.28f*s.blade.power+.08f*s.run*std::sin(s.gait);
    const V x=across*std::cos(angle)+rise*std::sin(angle);
    const V y=cross(axle,x);
    for(float sign:{-1.f,1.f})
        arc(g,hub+x*(.129f*sign),x,y,.106f,.056f,0,tau,side,edge,12);
    g.tube(hub-axle*.047f,hub+axle*.038f,.068f,.056f,edge,8);
    g.tube(hub+axle*.038f,hub+axle*.049f,.032f,.026f,black,6);
    g.obox(hub+axle*.051f,x*.022f,y*.006f,axle*.004f,gilt);
}

// The same cut appears in both the palm-sized focus and the much larger
// staff. The number of facets, the orbit and the silhouette identify the
// school in a still frame, including with bloom disabled.
void jewel(Geo& g,const Frame& q,Element school,float size,float turn,const Spectrum& e) {
    const V x=q.r*std::cos(turn)+q.f*std::sin(turn);
    const V z=cross(q.u,x);
    if(school==Element::Fire) {
        g.sphere(q.p,.632f*size,socket,10,6);
        const V y=unit(q.u*.63f+z*.73f);
        for(float sign:{-1.f,1.f}) {
            arc(g,q.p,x*sign,y*sign,size*.83f,size*.23f,.061f,.405f*tau,e.aura,e.core,9);
            const V a=q.p+x*(sign*.846f*size);
            g.sphere(a,.139f*size,e.peak,6,4);
        }
        return;
    }
    if(school==Element::Corruption) {
        V last=q.p+q.u*size;
        const V front=q.p+z*(size*.74f),rear=q.p-z*(size*.74f);
        for(int j=1;j<=3;j++) {
            const float a=tau*j/3.f;
            const V point=q.p+(q.u*std::cos(a)+x*std::sin(a))*size;
            g.tri(last,point,front,j==2?e.aura:e.core,e.iris,e.peak);
            g.tri(point,last,rear,e.core,j==2?e.peak:e.aura,e.iris);
            g.tube(last,point,.054f*size,.061f*size,e.peak,4,false);
            last=point;
        }
        return;
    }
    const V top=q.p+q.u*(1.226f*size),bottom=q.p-q.u*size;
    V last=q.p+x*(.548f*size);
    for(int i=1;i<=6;i++) {
        const float a=tau*i/6.f;
        const V next=q.p+(x*std::cos(a)+z*std::sin(a))*(size*.548f);
        g.tri(last,next,top,i%2?e.aura:e.core,e.iris,e.peak);
        g.tri(next,last,bottom,e.core,i%2?e.aura:e.iris,e.aura);
        const V p=q.p+(next-q.p)*1.39f;
        g.tri(p+q.u*(size*.38f),mix(last,p,.82f),p-q.u*(size*.364f),e.peak,e.core,e.aura);
        last=next;
    }
}

void focus(Geo& g,const Rig& s,const Player& p,float seconds,const Spectrum& e) {
    const V f=direction(p.yaw),r=rightOf(f);
    const bool down=p.action==Action::Down;
    const float spin=down?0.f:1.69f*seconds+.632f*s.blade.power;
    const float lift=down?.094f:.225f+.024f*std::sin(2.84f*seconds)+.042f*s.blade.power;
    const V centre=s.blade.leftHand+up*lift+(f*.09f-r*.076f)*(down?.25f:1.f);
    const Frame q=along(centre,up+f*(.186f*std::sin(spin))+r*.145f,f);
    const V orbit=unit(q.f*.722f+q.u*.69f);
    arc(g,centre,q.r,orbit,.108f,.014f,spin,.79f*tau,bronze,brass,13);
    jewel(g,q,p.element,.078f,spin,e);
}

void trident(Geo& g,const Frame& q,const Spectrum& e,const Livery& crew,float power) {
    // Three independently readable tines on a single central socket. The
    // two outside vanes open as the three lanes discharge.
    for(float side:{-1.f,1.f}) {
        const float a=.122f*power;
        const V out=q.r*side;
        const Frame tine{q.at(0,-.358f,0),out*std::cos(a)-q.u*std::sin(a),
                         q.u*std::cos(a)+out*std::sin(a),q.f*side};
        billet(g,tine,{{.009f,-.031f},{.137f,.014f},{.256f,.135f},{.161f,.154f},
                       {.034f,.098f}},.044f,.012f,ocean,brass);
        billet(g,tine,{{.159f,.12f},{.242f,.092f},{.271f,.211f},{.248f,.401f},
                       {.205f,.527f},{.163f,.299f}},.045f,.012f,brass,gilt);
        plate(g,tine,{{.178f,.151f},{.226f,.129f},{.248f,.228f},
                      {.218f,.365f},{.174f,.302f}},.042f,.055f,porcelain,.13f);
        plate(g,tine,{{.182f,.174f},{.235f,.206f},{.222f,.252f},{.182f,.236f}},
              .054f,.059f,crew.mark);
        g.tube(tine.at(.186f,.248f,0),tine.at(.202f,.488f,0),.053f,.029f,black,6);
        g.tube(tine.at(.202f,.424f,0),tine.at(.212f,.595f,0),.049f,0,e.core,5);
        bearing(g,tine.at(.144f,.091f,.049f),tine.f,.046f,bronze,e.iris);
    }
    arc(g,q.p,q.r,q.u,.136f,.018f,0,tau,bronze,gilt,16);
    g.tube(q.at(0,.116f,0),q.at(0,.296f,0),.052f,0,e.core,6);
}

void orrery(Geo& g,const Frame& q,float spin,const Spectrum& e,const Livery& crew) {
    const V inner=unit(q.r*std::cos(spin)+q.f*std::sin(spin));
    arc(g,q.p,inner,q.u,.154f,.019f,0,tau,bronze,gilt,20);
    // Missing upper quadrant, calibrated arch and two opposed swivel pins.
    arc(g,q.p,q.r,q.u,.226f,.043f,.318f*tau,.864f*tau,bronze,brass,26);
    for(float side:{-1.f,1.f}) {
        const V pivot=q.at(side*.221f,0,0);
        g.tube(pivot-q.f*.049f,pivot+q.f*.049f,.049f,.049f,ocean,8);
        bearing(g,pivot+q.f*.05f,q.f,.046f,brass,e.core);
        const V end=q.at(.093f*side,.207f,0);
        g.tube(end-q.u*.031f,end+q.u*.066f,.043f,.011f,gilt,6);
        g.tube(end+q.u*.023f,end+q.u*.064f,.032f,.009f,crew.mark,6);
        const V foot=q.at(.027f*side,-.349f,0);
        g.tube(foot,q.at(.169f*side,-.147f,0),.038f,.024f,bronze,6);
        for(int j=0;j<3;j++) {
            const float a=.34f+j*.197f;
            const V v=q.r*(side*std::cos(a))-q.u*std::sin(a);
            g.tube(q.p+v*.226f,q.p+v*(j==1?.282f:.264f),.015f,.01f,j==1?crew.mark:gilt,5);
        }
    }
    g.tube(q.at(0,-.248f,0),q.at(0,-.147f,0),.026f,.021f,brass,8);
    star(g,q.at(0,.246f,.009f),q.r*.048f,q.u*.067f,q.f*.025f,gilt,e.core);
}

void staff(Geo& g,const Rig& s,const Player& p,float seconds,const Spectrum& e,const Livery& crew) {
    const auto& b=s.blade;
    const V axis=unit(b.tip-b.base);
    const Frame q{b.tip,b.edge,axis,cross(axis,b.edge)};
    const float spin=p.action==Action::Down?0.f:seconds*1.876f+b.power*1.342f;
    const auto collar=[&](float y,float h,float bottom,float top,Mat m) {
        g.tube(q.at(0,y,0),q.at(0,y+h,0),bottom,top,m,9);
    };
    g.tube(b.base,q.at(0,-1.34f,0),.009f,.065f,brass,7);
    collar(-1.386f,.046f,.064f,.067f,crew.mark);
    collar(-1.34f,1.077f,.034f,.039f,ocean);
    collar(-1.311f,.037f,.053f,.05f,gilt);
    collar(-1.281f,.293f,.051f,.042f,leather);
    collar(-1.023f,.043f,.061f,.058f,bronze);
    collar(-.955f,.316f,.047f,.046f,wool);
    for(int i=0;i<6;i++)collar(-.923f+.048f*i,.013f,.051f,.051f,i%3?bronze:brass);
    collar(-.666f,.077f,.062f,.064f,crew.mark);
    collar(-.593f,.326f,.067f,.061f,bronze);
    collar(-.372f,.038f,.087f,.083f,brass);
    collar(-.326f,.045f,.082f,.072f,e.core);
    for(float side:{-1.f,1.f}) {
        g.tube(q.at(.052f*side,-1.293f,0),q.at(.063f*side,-1.008f,0),.009f,.014f,brass,6);
        g.tube(q.at(.056f*side,-1.006f,0),q.at(.069f*side,-.61f,0),.01f,.009f,e.aura,5);
        box(g,q,q.at(0,-.488f,side*.06f),.101f,.218f,.024f,black);
        for(int j=0;j<3;j++) {
            const V pip=q.at(0,-.553f+j*.061f,side*.076f);
            box(g,q,pip,.069f,.034f,.015f,j<p.charge?e.core:recess);
        }
    }
    if(p.alternate)trident(g,q,e,crew,b.power);
    else orrery(g,q,spin,e,crew);
    jewel(g,q,p.element,.098f+.007f*b.power,spin*1.41f,e);
    if(installed(p,Mutation::Satellite)) {
        const V orbit=unit(q.f*.506f+q.r*.862f);
        const V pos=q.p+orbit*(.263f*std::cos(spin))+q.u*(.263f*std::sin(spin));
        arc(g,q.p,orbit,q.u,.263f,.012f,spin-1.41f,1.41f,bronze,gilt,8);
        g.sphere(pos,.048f,brass,8,5);
        g.sphere(pos+q.f*.029f,.027f,e.iris,7,4);
    }
    if(installed(p,Mutation::Eclipse)) {
        const V hub=q.p-q.f*.069f;
        arc(g,hub,q.r,q.u,.292f,.039f,.588f*tau,.43f*tau,black,ocean,13);
        arc(g,hub,q.r,q.u,.31f,.012f,.588f*tau,.43f*tau,gilt,brass,13);
    }
    if(p.fused)twinKeys(g,q.at(0,-.772f,.074f),q.r,q.u,q.f);
}

void draw(Geo& g,const Rig& s,const Player& p,float seconds,const Livery& crew) {
    const auto e=school(p,s,seconds);
    feet(g,s,e,crew);
    coat(g,s,e,crew);
    sleeves(g,s,p,seconds,e,crew);
    robe(g,s,seconds,crew);
    cape(g,s,p,seconds,crew);
    mask(g,s,p,seconds,e,crew);
    hat(g,s,seconds,e,crew);
    focus(g,s,p,seconds,e);
    staff(g,s,p,seconds,e,crew);
}

} // namespace mote
