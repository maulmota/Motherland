// ROOK — the maintenance crew's mobile punch press.
// Included in hero.cpp for access to its skeleton, geometry and livery tools.
namespace rook {

constexpr float upper=.402f, lower=.413f;
constexpr float femur=.485f, calf=.481f;
constexpr float hipWidth=.144f, shoulderWidth=.306f;

// face = azimuth, radius, elevation and roll of the contact disc. This
// controls the business end of the hammer, independently of the hilt. A
// telescoping mandrel and a sliding forward grip absorb the difference.
struct Form {
    float azimuth, radius, elevation, roll;
    float chest, pelvis, lean, bank;
    float height, push, side;
    float extend, lift, across, spread;
    float power{};
};
Form blend(Form a,Form b,float u) {
    return {mix(a.azimuth,b.azimuth,u),mix(a.radius,b.radius,u),
            mix(a.elevation,b.elevation,u),mix(a.roll,b.roll,u),
            mix(a.chest,b.chest,u),mix(a.pelvis,b.pelvis,u),mix(a.lean,b.lean,u),mix(a.bank,b.bank,u),
            mix(a.height,b.height,u),mix(a.push,b.push,u),mix(a.side,b.side,u),
            mix(a.extend,b.extend,u),mix(a.lift,b.lift,u),mix(a.across,b.across,u),
            mix(a.spread,b.spread,u),mix(a.power,b.power,u)};
}
constexpr Form carry{-68,2.10f,.48f,42, -17,-9,13,-4, .879f,0,0,.451f,-.288f,-.038f,.269f};
// In the selection bay the press supports its own weight. The operator
// rests both palms on its shaft, while the shoulder harness still breathes.
constexpr Form parked{-81,1.82f,.012f,90,-14,-9,14,-2,.845f,-.038f,.018f,
                      .432f,-.443f,-.063f,.301f};
constexpr Form high{76,2.02f,1.07f,31, 54,18,13,1, .872f,.012f,-.03f, .537f,-.168f,-.013f,.173f};
constexpr Form wind{-96,3.15f,1.42f,12, -69,-26,6,-7, .841f,-.102f,.09f,.51f,-.158f,.013f,.175f,1};
constexpr Form crossbow{4,3.15f,.89f,5, 16,19,28,4,.729f,.109f,-.081f,.548f,-.121f,0,.124f,1};
constexpr Form out{104,3.15f,.87f,11,83,34,19,7,.789f,.098f,-.072f,.511f,-.174f,.026f,.14f,1};
constexpr Form crown{5,1.10f,3.74f,87, 2,4,-10,-5,.975f,-.05f,.021f,.435f,.322f,-.114f,.181f,.89f};
constexpr Form stamp{0,2.05f,.012f,90,7,-4,37,5,.661f,.119f,-.047f,.419f,-.162f,-.04f,.155f,1};
constexpr Form rubble{0,2.05f,.012f,90,5,-4,40,6,.638f,.135f,-.058f,.429f,-.167f,-.044f,.154f,1};
constexpr Form kneel{-39,1.83f,.043f,90,-11,-6,42,-7,.534f,.033f,.028f,.419f,.032f,-.025f,.194f};

Form sweep(const Player& p,float t) {
    constexpr Form load{-112,2.36f,1.71f,27,-76,-35,5,-11,.864f,-.087f,.112f,
                        .444f,-.106f,.015f,.229f,.49f};
    constexpr Form catchWeight{118,2.78f,.77f,19,94,43,17,11,.751f,.102f,-.093f,
                              .511f,-.183f,.028f,.155f,.86f};
    Form k;
    if(t<.208f)k=blend(carry,load,ramp(0,.208f,t));
    else if(t<.29f)k=blend(load,wind,ramp(.208f,.29f,t));
    else if(t<=.61f) {
        const float x=(t-.29f)/.32f, u=.55f*x+.45f*smooth(x);
        k=u<.5f?blend(wind,crossbow,smooth(u*2)):blend(crossbow,out,smooth(u*2-1));
        // Same swept sector as the host. Hips and shoulders start earlier.
        k.azimuth=mix(-96,104,u);
        k.chest=mix(wind.chest,out.chest,u)+8.f*std::sin(.5f*tau*x);
        k.pelvis=mix(wind.pelvis,out.pelvis,u)+13.f*std::sin(.5f*tau*x);
    } else if(t<.713f) {
        const float u=(t-.61f)/.103f;
        k=blend(out,catchWeight,u*(2-u));
    } else k=blend(catchWeight,high,ramp(.713f,1,t));
    k.radius+=(p.reach-3.15f)*pulse(.209f,.29f,.61f,.812f,t);
    const float coil=pulse(0,.14f,.21f,.4f,t);
    const float stop=pulse(.5f,.666f,.74f,1,t);
    if(p.element==Element::Fire) {
        k.elevation+=.186f*coil;
        k.lean+=5.f*stop;
        k.height-=.059f*stop;
    } else if(p.element==Element::Corruption) {
        k.bank-=6*coil;
        k.roll+=14.f*stop;
        k.side+=.044f*coil;
    } else k.lift+=.041f*coil;
    return k;
}

// The rear leg drives the rebound. The press head stays against the
// pavement for several frames as the shaft rocks inside the trunnion.
Form plunge(const Player& p,float t,bool power) {
    constexpr Form gather{-67,1.79f,1.27f,39,-50,-22,31,-12,.696f,-.017f,
                          .084f,.47f,.108f,-.066f,.204f,.42f};
    constexpr Form arc{1,2.67f,2.77f,89,3,-1,9,2,.841f,.056f,-.012f,
                       .493f,.177f,-.088f,.156f,1};
    constexpr Form lift{-12,2.19f,.517f,81,-2,-6,31,3,.721f,.087f,-.037f,
                        .487f,-.176f,-.042f,.171f,.33f};
    const float hit=power?.46f:.47f, peak=hit-.191f;
    Form top=crown;
    if(power) {
        top.elevation+=.326f; top.lean-=4; top.lift+=.027f;
        top.chest=-9;top.azimuth=-6;top.pelvis=-9;
    }
    if(p.element==Element::Corruption)top.bank-=6;
    if(p.element==Element::Fire)top.push-=.066f;
    if(p.element==Element::Arc)top.radius+=.14f;
    if(t<peak) {
        if(power && t<.093f)return blend(carry,gather,ramp(0,.093f,t));
        return blend(power?gather:high,top,ramp(power?.093f:0,peak,t));
    }
    if(t<hit) {
        // Centripetal acceleration into the stroke. The last third of
        // the fall covers more vertical distance than the first two.
        const float u=(t-peak)/(hit-peak);
        const float x=u*u*(1.52f-.52f*u);
        Form k=x<.51f?blend(top,arc,smooth(x/.51f)):blend(arc,stamp,(x-.51f)/.49f);
        const float h=1-x;
        k.azimuth=top.azimuth*h*h;
        k.elevation=top.elevation*h*h+2*h*x*3.73f+stamp.elevation*x*x;
        k.radius=top.radius*h*h+2*h*x*3.72f+stamp.radius*x*x;
        k.power=mix(top.power,1.f,ramp(peak,hit-.06f,t));
        return k;
    }
    const float release=power?.698f:.629f;
    if(t<release){
        const float buckle=pulse(hit,hit+.046f,hit+.055f,release,t);
        return blend(stamp,rubble,buckle);
    }
    const float u=(t-release)/(1-release);
    if(u<.37f)return blend(stamp,lift,ramp(0,.37f,u));
    return blend(lift,carry,ramp(.37f,1,u));
}

Form key(const Player& p,float t,float run,float gait) {
    if(p.showcase && p.action==Action::Idle)return parked;
    if(p.action==Action::Attack)return p.combo==0?sweep(p,t):plunge(p,t,false);
    if(p.action==Action::Cast)return plunge(p,t,true);
    if(p.action==Action::Down)return kneel;
    if(p.action==Action::Dash) {
        constexpr Form shoulder{-108,2.03f,.942f,43,-43,-13,43,-15,.643f,.075f,
                                  .052f,.424f,.202f,-.266f,.19f,.36f};
        constexpr Form skid{-126,2.32f,.737f,48,-58,-23,32,-8,.684f,-.028f,
                             .044f,.366f,.065f,-.287f,.194f,.43f};
        const float leave=ramp(0,.235f,t), stop=ramp(.23f,.64f,t);
        const float held=p.combo==0 ? ramp(0,.285f,p.chain-(1-t)*p.duration):0.f;
        return blend(blend(carry,blend(shoulder,skid,stop),leave),blend(carry,high,held),ramp(.64f,1,t));
    }
    Form jog{-87,1.96f,.863f,49,-25,-9,24,-6,.893f,.026f,0,.44f,.036f,-.083f,.217f};
    jog.chest+=6*std::sin(gait);
    jog.lift+=.035f*std::cos(2*gait);
    jog.elevation+=.060f*std::sin(2*gait-.7f);
    jog.radius+=.057f*std::cos(gait);
    return blend(blend(carry,jog,run),high,p.combo==0?ramp(0,.285f,p.chain):0.f);
}

// A short first stride in the sweep, then a mirrored stride in the slam.
// Both stance endpoints agree exactly with the combo grace pose.
struct Weight {
    Form pose{};
    V hip{};
    float turn{},lean{},run{},bob{};
    std::array<FootTarget,2> boots{};
};

Weight weight(const Player& p,float t,float seconds) {
    Weight w;
    const float cycle=p.stride/3.2f, gait=cycle*tau;
    const V v{p.vel.x,0,p.vel.z}, f=direction(p.yaw), r=rightOf(f), travel=unit(v,f);
    const float run=p.action==Action::Run?ramp(0,4.5f,Vector3Length(v)):0.f;
    const float turn=dp(travel,r);
    const float shift=std::sin(gait-.93f), bob=std::cos(2*gait-1.86f);
    const float breath=std::sin(seconds*2.02f);
    const Form k=key(p,t,run,gait);
    const bool sweepHit=p.combo==0;
    w.pose=k; w.run=run; w.bob=bob;
    w.turn=p.yaw+k.pelvis*radians+run*(.106f*shift+.76f*turn*dp(f,travel));
    w.lean=k.bank*radians+.054f*run*shift;
    w.hip=f*k.push+r*k.side+up*(k.height-.056f*run*bob+.009f*breath*(1-run));
    for(int i=0;i<2;i++) {
        const float sign=i?1.f:-1.f;
        const auto standing=[&](float highGuard) {
            const float yard=p.showcase&&p.action==Action::Idle?1.f:0.f;
            const V foot=f*(-.219f+.425f*highGuard)+r*(.304f-.022f*highGuard+.041f*yard);
            return foot*sign;
        };
        const float hold=sweepHit?ramp(0,.285f,p.chain):0.f;
        const auto stride=runningStep(cycle+.5f*i);
        float heel=run*stride.height,tilt=run*stride.roll;
        float angle=mix(w.turn+sign*.22f,w.turn-.106f*shift+sign*.09f,run);
        V stance=mix(standing(hold), (r*.189f-f*(turn*.195f))*sign+travel*stride.travel,run);
        if(p.action==Action::Attack) {
            const bool movingFirst=sweepHit?i==1:i==0;
            const float land=movingFirst?(sweepHit?.431f:.352f):(sweepHit?.812f:.702f);
            const float start=movingFirst?.07f:(sweepHit?.438f:.363f);
            const float q=sat((t-start)/(land-start)), advance=smooth(q);
            const float h=std::sin(.5f*tau*q), air=h*h;
            float travelLength=sweepHit?.74f:.58f;
            const float roll=(movingFirst?0.f:.87f)*pulse(sweepHit?.267f:.21f,start,start+.026f,land-.021f,t);
            // Raise the heel around a toe that stays on the same paving stone.
            angle=p.yaw+mix(sweepHit?-9.f:18.f,sweepHit?18.f:-9.f,advance)*radians+sign*.22f;
            const V pivot=direction(angle)*(.126f*std::sin(roll)+.226f*(1-std::cos(roll)));
            heel=.226f*std::sin(roll)-.126f*(1-std::cos(roll))+air*(movingFirst?.149f:.092f);
            tilt=roll+air*(.31f-.52f*q);
            const float guard=sweepHit?advance:1-advance;
            stance=standing(guard)+r*(sign*air*.084f)+pivot
                 + f*(travelLength*(advance-ramp(.07f,sweepHit?.61f:.47f,t)));
        } else if(p.action==Action::Cast) {
            const float place=pulse(.099f,.31f,.684f,.943f,t);
            stance=standing(0);
            angle=p.yaw-9*radians+sign*.22f;
            if(!i) {
                stance+=(f*.269f-r*.072f)*place;
                heel=.182f*std::sin(.5f*tau*place);
                tilt=.22f*std::sin(tau*place);
            }
        } else if(p.action==Action::Dash) {
            const float slide=pulse(0,.206f,.581f,1,t);
            const float end=sweepHit?ramp(0,.285f,p.chain-(1-t)*p.duration):0.f;
            stance=standing(end*ramp(.64f,1,t))-f*(sign*.268f*slide);
            if(i){ heel=.158f*slide; tilt=.797f*slide; }
        } else if(p.action==Action::Down) {
            stance=(i?f*(-.054f):f*.497f)+r*(sign*.233f);
            if(i)tilt=.934f;
        }
        w.boots[i]={stance,heel,tilt,angle};
    }
    return w;
}
Weight source(const Player& p,float t,float seconds) {
    Weight w=weight(p,t,seconds);
    const auto& old=p.from;
    if((p.action!=Action::Attack && p.action!=Action::Cast)||old.end<=t||old.end<=old.begin)return w;
    Player prior=p;
    prior.vel=old.vel;prior.stride=old.stride;prior.phase=old.phase;
    prior.chain=old.chain;prior.element=old.element;prior.combo=old.combo;prior.action=old.action;
    const Weight prev=weight(prior,old.phase,seconds);
    const float a=sat((t-old.begin)/(old.end-old.begin));
    const float mixIn=mix(a,smooth(a),.52f);
    // On a reversal the press retracts and rises over the operator's
    // chest. Spinning a deployed mandrel through an idle-to-slam blend
    // would add a phantom low sweep across the entire attack radius.
    const float arc=std::abs(prev.pose.azimuth-w.pose.azimuth);
    const float reverse=ramp(86,151,arc);
    const float fold=reverse*std::sin(.5f*tau*mixIn);
    const float turn=mix(mixIn,smooth(mixIn),reverse);
    w.pose=blend(prev.pose,w.pose,turn);
    w.pose.radius=mix(w.pose.radius,1.72f,fold);
    w.pose.elevation+=.868f*fold;
    w.pose.lift+=.046f*fold;
    w.hip=mix(prev.hip,w.hip,mixIn);
    w.turn=mix(prev.turn,w.turn,mixIn);
    w.lean=mix(prev.lean,w.lean,mixIn);
    w.run=mix(prev.run,w.run,mixIn);
    w.bob=mix(prev.bob,w.bob,mixIn);
    for(int i=0;i<2;i++){
        auto& b=w.boots[i];
        const auto& a0=prev.boots[i];
        b={mix(a0.stance,b.stance,mixIn),mix(a0.heel,b.heel,mixIn),
           mix(a0.tilt,b.tilt,mixIn),mix(a0.yaw,b.yaw,mixIn)};
    }
    return w;
}

// The two contacts lie on the mandrel, but the hammer face is offset
// perpendicular to it. Solve the right triangle between fists, pivot and
// striking face before projecting the wrists onto the arm reach spheres.
struct Drive {
    V axis,normal,tip;
};
Drive ram(V centre,V impact,const Form& k,V forward,float seat) {
    V delta=impact-centre;
    float length=std::sqrt(dp(delta,delta));
    const V radial=unit(delta,forward);
    const V right=rightOf(unit(planar(delta),forward));
    const V around=right*std::cos(k.roll*radians)+cross(radial,right)*std::sin(k.roll*radians);
    const float bottom=ramp(84,90,k.roll)*(1-ramp(.02f,.34f,k.elevation));
    const float face=mix(.583f+.118f*k.power,centre.y-seat,bottom);
    const float s=std::clamp(face/std::max(.1f,length),.045f,.92f);
    const float c=std::sqrt(1-s*s);
    return {radial*c-around*s,radial*s+around*c,impact};
}

void grip(Rig& s,const Form& k,const Player& p,V root) {
    const Frame& c=s.chest;
    s.shoulders={c.at(-shoulderWidth,0,0),c.at(shoulderWidth,0,0)};
    const V f=direction(p.yaw+k.azimuth*radians);
    V centre=c.p+c.f*k.extend+c.r*k.across+up*k.lift;
    V tip=root+f*k.radius+up*k.elevation;
    // Keep the counterweight above ground when the handle is tilted.
    constexpr float maxArm=upper+lower-.006f;
    const float seat=p.action==Action::Down?kneel.elevation:stamp.elevation;
    for(int n=0;n<6;n++){
        const Drive d=ram(centre,tip,k,f,seat);
        const float span=.333f*std::sqrt(std::max(0.f,1-d.normal.y*d.normal.y));
        tip.y=std::max(k.elevation,.009f+span+1.21f*std::max(0.f,d.normal.y));
        for(int i=0;i<2;i++){
            const V h=centre+d.axis*(i?-k.spread:k.spread)-s.shoulders[i];
            if (dp(h,h)>maxArm*maxArm)centre+=unit(h)*maxArm-h;
        }
    }
    const Drive d=ram(centre,tip,k,f,seat);
    auto& b=s.blade;
    b.leftHand=centre+d.axis*k.spread;
    b.rightHand=centre-d.axis*k.spread;
    b.base=b.leftHand+d.axis*.123f;
    b.tip=d.tip; b.edge=d.normal; b.power=k.power;
}

} // namespace rook

Rig rookPose(const Player& p,float seconds,float phase,bool full) {
    const float t=sat(phase<0?p.phase:phase);
    const V root{p.pos.x,0,p.pos.z}, forward=direction(p.yaw), right=rightOf(forward);
    const auto w=rook::source(p,t,seconds);
    const auto k=w.pose;
    Rig s{};
    s.run=w.run;s.gait=p.stride/3.2f*tau;
    s.hips=facing(planar(w.hip),w.turn,0);
    for(int i=0;i<2;i++){
        auto [stance,heel,tilt,angle]=w.boots[i];
        const float floor=.126f*std::cos(tilt)+(tilt<0?-.118f:.226f)*std::sin(tilt);
        const float h=std::max(.126f+heel,floor);
        s.boots[i]=facing(stance+up*(h+.002f),angle,tilt);
    }
    const V d=s.boots[1].p-s.boots[0].p;
    if(dp(d,d)<.35f*.35f){
        const V x=planar(d);
        const float span=std::sqrt(std::max(0.f,.35f*.35f-d.y*d.y));
        const V correction=unit(x,right)*(.5f*(span-Vector3Length(x)));
        s.boots[0].p-=correction;s.boots[1].p+=correction;
    }
    float y=w.hip.y;
    for(int i=0;i<2;i++) {
        constexpr float reach=rook::femur+rook::calf-.004f;
        V base=s.hips.p+s.hips.r*(i?rook::hipWidth:-rook::hipWidth);
        const auto span=planar(s.boots[i].p-base);
        y=std::min(y,s.boots[i].p.y+std::sqrt(std::max(.001f,reach*reach-dp(span,span))));
    }
    s.hips.p+=root+up*y;
    const float yawAngle=p.yaw+k.chest*radians;
    const float lean=(k.lean-4*sat(p.hurt*6.5f))*radians+.006f*std::sin(2.02f*seconds);
    s.chest=facing(s.hips.p,yawAngle,lean,w.lean);
    s.chest.p=s.chest.at(0,.588f,.018f);
    rook::grip(s,k,p,root);
    if(!full)return s;
    const float look=yawAngle-.892f*std::sin(yawAngle-p.yaw);
    const bool inBay=p.showcase&&p.action==Action::Idle;
    const float nod=p.action==Action::Down?.94f:inBay?.05f:.154f+.34f*lean+.042f*w.run*w.bob;
    s.head=facing(s.chest.at(0,.236f,.065f),look,nod,w.lean*.5f);
    for(int i=0;i<2;i++) {
        const float sign=i?1.f:-1.f;
        s.boots[i].p+=root;
        s.joints[i]=s.hips.p+s.hips.r*(sign*rook::hipWidth);
        const V kneePole=unit(planar(s.boots[i].f))+s.hips.r*(sign*.153f);
        s.knees[i]=hinge(s.joints[i],s.boots[i].p,kneePole,rook::femur,rook::calf);
        const V hand=i?s.blade.rightHand:s.blade.leftHand;
        const V pole=s.chest.r*(sign*.94f)-s.chest.u*.853f-s.chest.f*.347f;
        s.elbows[i]=hinge(s.shoulders[i],hand,pole,rook::upper,rook::lower);
    }
    const float dash=p.action==Action::Dash?pulse(0,.2f,.7f,1,t):0;
    s.wind=std::max({w.run*.57f,dash,s.blade.power*.81f});
    s.trail=unit(mix(unit(planar(s.chest.f)),unit({p.vel.x,0,p.vel.z},forward),s.run*.58f+dash))*(-1.f);
    return s;
}

namespace rook {
// Kiln-red enamel, brass crimping and blackened steel. The three
// sight glasses on the back are the same pressure readout as the HUD.
constexpr Mat scale=paint(0x294050,.029f,Surface::Metal);
constexpr Mat basalt=paint(0x172530,.041f,Surface::Metal);
constexpr Mat brass=paint(0xde963b,.069f,Surface::Metal);
constexpr Mat umber=paint(0x684635,.064f,Surface::Cloth);
constexpr Mat oxide=paint(0xb12a1b);
constexpr Mat scarlet=paint(0xdb4327);
constexpr Mat rust=paint(0x76291f,.028f,Surface::Metal);
constexpr Mat warning=paint(0xffb344);
constexpr Mat sand=paint(0xe6dac1);
constexpr Mat carbon=paint(0x090e14,.022f,Surface::Cloth);
constexpr Mat metal=paint(0x506673,.013f,Surface::Metal);
constexpr Mat bloom=paint(0xf2e7c3);
constexpr Mat bronze=paint(0x886049,.04f,Surface::Metal);
constexpr Mat soot=paint(0x271d19,.021f,Surface::Cloth);
constexpr Mat hide=paint(0x5d3120,.022f,Surface::Cloth);

// Tapered pressure blocks and the square cutouts between their cast ribs.
void block(Geo& g,Frame a,float w,float h,float z,float bevel,Mat shell,Mat lip) {
    const float cut=std::min(w,h)*.37f;
    billet(g,a,{{-w+cut,-h},{w-cut,-h},{w,-h+cut},{w,h-cut},{w-cut,h},{-w+cut,h},{-w,h-cut},{-w,-h+cut}},
           z,bevel,shell,lip);
}
Frame atPoint(Frame a,V p){ a.p=p;return a; }

void mask(Geo& g,const Rig& s,const Spectrum& e,const Livery& dye) {
    const Frame& h=s.head;
    g.tube(s.chest.at(0,-.066f,.022f),h.at(0,0,-.041f),.153f,.115f,carbon,10,false);
    // A shallow hood rolls back into an inset, high-contrast welding shield.
    loft(g,h,{{-.171f,.085f,.127f,.024f},{-.137f,.154f,.166f,.01f},
              {-.004f,.176f,.195f},{.093f,.162f,.181f,-.016f},{.137f,.119f,.13f,-.024f}},basalt);
    plate(g,h,{{-.109f,.09f},{-.158f,.035f},{-.137f,-.061f},{-.071f,-.132f},
               {.071f,-.132f},{.137f,-.061f},{.158f,.035f},{.109f,.09f}},.076f,.212f,carbon,.112f);
    loft(g,h,{{-.009f,.192f,.224f,-.006f,0,.067f},{.036f,.191f,.236f,-.016f,0,.041f},
              {.105f,.177f,.211f,-.024f,0,.027f},{.151f,.145f,.165f,-.046f},
              {.18f,.103f,.111f,-.057f}},dye.locator?signalIvory:sand,dye.locator?&signalInk:nullptr);
    loft(g,h,{{.003f,.195f,.241f,-.006f,0,.053f},{.031f,.194f,.24f,-.006f,0,.041f}},
         dye.locator?signalInk:oxide);
    loft(g,h,{{.022f,.196f,.243f,-.006f,0,.046f},{.042f,.19f,.239f,-.01f,0,.043f}},dye.mark);
    const Frame rail{h.p,h.f,h.u,h.r*-1.f};
    billet(g,rail,{{-.224f,.101f},{-.101f,.142f},{.18f,.096f},{.142f,.149f},
                    {.069f,.19f},{-.108f,.204f},{-.179f,.171f}},.043f,.011f,dye.locator?signalInk:basalt,brass);
    g.tube(h.at(0,.209f,-.118f),h.at(0,.193f,.049f),.018f,.017f,sand,6);
    // A rolled-steel visor cuts across the helmet beneath the brow. Two
    // stencilled guide stripes survive where the crown has been abraded.
    plate(g,h,{{-.167f,.013f},{-.178f,.063f},{-.112f,.113f},
               {.095f,.113f},{.175f,.056f},{.17f,.018f}},
          .124f,.231f,rust,.172f,true);
    plate(g,h,{{-.152f,.023f},{-.17f,.057f},{-.085f,.091f},{.102f,.084f},
               {.16f,.049f},{.132f,.026f}},.22f,.244f,scarlet,.157f);
    box(g,h,h.at(.072f,.061f,.244f),.056f,.027f,.006f,sand);
    box(g,h,h.at(-.008f,.061f,.244f),.061f,.027f,.006f,sand);
    plate(g,h,{{-.143f,.028f},{-.128f,-.031f},{.128f,-.031f},{.143f,.028f},
               {.12f,.05f},{-.12f,.05f}},.193f,.223f,brass);
    plate(g,h,{{-.138f,.032f},{-.122f,-.018f},{.122f,-.018f},{.138f,.032f}},
          .222f,.231f,carbon,.045f);
    for(float side:{-1.f,1.f}){
        const float d=side;
        const V a=h.at(.119f*d,.022f,.234f),b=h.at(.025f*d,.011f,.234f);
        g.quad(a,b,b-h.u*.022f,a-h.u*.017f,e.core,e.peak,e.peak,e.core);
        g.tube(h.at(.019f*d,.039f,.233f),h.at(.127f*d,.039f,.23f),.006f,.006f,brass,4);
        g.tube(h.at(.136f*d,.011f,.21f),h.at(.177f*d,.017f,.092f),.015f,.009f,e.iris,5);
        // Thick rebreather valves beside the louvered filter.
        plate(g,h,{{.06f*d,-.141f},{.093f*d,-.016f},{.158f*d,.005f},{.144f*d,-.11f}},
              .093f,.202f,oxide,.19f,true);
        const auto valve=h.at(.106f*d,-.087f,.201f);
        bearing(g,valve,h.f,.044f,bronze,carbon);
        const auto ear=h.at(.179f*d,-.034f,-.037f);
        bearing(g,ear,h.r*d,.081f,basalt,brass);
        bearing(g,ear+h.r*(.026f*d),h.r*d,.051f,metal,dye.mark);
        conduit(g,h.at(.123f*d,-.108f,.178f),h.at(.195f*d,-.144f,.138f),
                s.chest.at(.204f*d,.031f,.144f),s.chest.at(.19f*d,-.049f,.15f),h.u,.027f,bronze);
        g.tube(h.at(.092f*d,.178f,-.121f),h.at(.122f*d,.141f,.063f),.011f,.009f,scale,5);
    }
    // Offset survey lens and armored intercom, on the operator's right.
    const Frame sight=along(h.at(.163f,.051f,.091f),h.u,h.f);
    block(g,sight,.043f,.056f,.082f,.014f,basalt,brass);
    bearing(g,sight.at(0,0,.084f),h.f,.037f,black,e.iris);
    g.tube(h.at(.17f,.048f,.046f),h.at(.179f,.096f,-.099f),.018f,.023f,metal,6);
    plate(g,h,{{-.058f,-.161f},{-.084f,-.068f},{-.052f,-.029f},{.052f,-.029f},
                {.084f,-.068f},{.058f,-.161f}},.105f,.23f,metal,.18f);
    for(int j=-2;j<=2;j++){
        const float t=std::abs(float(j));
        box(g,h,h.at(.021f*j,-.091f,.234f),.012f,.085f-.011f*t,.008f,carbon);
    }
    box(g,h,h.at(0,.01f,.236f),.011f,.058f,.015f,e.peak);
    // The rear counterweight is visible when charging up-screen.
    plate(g,h,{{-.114f,.046f},{-.125f,-.055f},{0,-.103f},{.125f,-.055f},{.114f,.046f},
              {.065f,.093f},{-.065f,.093f}},-.109f,-.217f,basalt,.21f);
    box(g,h,h.at(0,-.011f,-.219f),.165f,.049f,.018f,brass);
    for(int j=-1;j<=1;j++)
        box(g,h,h.at(.049f*j,-.01f,-.231f),.028f,.018f,.012f,e.iris);
}

void torso(Geo& g,const Rig& s,const Player& p,const Spectrum& e,const Livery& dye,float seconds) {
    const Frame& c=s.chest;
    const Frame& b=s.hips;
    // Pressure vessel sits inside a deep articulated collar. Scale plates
    // overlap on the compression side as he folds into the ram.
    loft(g,b,{{-.155f,.172f,.118f},{-.031f,.239f,.176f},{.145f,.19f,.14f}},suit);
    loft(g,c,{{-.609f,.21f,.15f},{-.39f,.219f,.153f},{-.227f,.305f,.192f},
              {-.076f,.353f,.219f},{.059f,.293f,.194f}},carbon);
    for(int i=0;i<3;i++){
        const float y=-.486f+i*.078f;
        loft(g,c,{{y,.218f+i*.013f,.157f+i*.014f,-.002f,0,-.029f},
                  {y+.039f,.234f+i*.013f,.175f+i*.014f,0,0,-.034f},
                  {y+.07f,.237f+i*.014f,.175f+i*.014f,0,0,-.038f}},i==2?bronze:scale);
    }
    loft(g,c,{{-.301f,.221f,.182f,0,0,-.064f},{-.187f,.31f,.215f,0,0,-.051f},
              {-.079f,.332f,.234f},{.059f,.318f,.215f}},metal);
    loft(g,c,{{.036f,.285f,.208f,0,0,-.06f},{.068f,.284f,.218f,0,0,-.065f},
              {.099f,.226f,.183f,0,0,-.064f}},bronze);
    for(float d:{-1.f,1.f}){
        plate(g,c,{{.009f*d,-.218f},{.115f*d,-.267f},{.258f*d,-.179f},
                   {.284f*d,-.036f},{.221f*d,.04f},{.059f*d,-.02f}},.075f,.233f,oxide,.21f);
        plate(g,c,{{.048f*d,-.117f},{.147f*d,-.151f},{.218f*d,-.087f},
                   {.197f*d,-.021f},{.073f*d,-.058f}},.224f,.245f,basalt);
        for(int j=0;j<3;j++) {
            const float x=.105f+.038f*j;
            g.tube(c.at(x*d,-.105f,.245f),c.at((x-.024f)*d,-.062f,.245f),.009f,.011f,j?black:dye.mark,4);
        }
        plate(g,c,{{.067f*d,-.247f},{.154f*d,-.206f},{.109f*d,-.16f},
                   {.058f*d,-.177f}},.232f,.239f,dye.mark);
        box(g,b,b.at(.223f*d,-.017f,.055f),.125f,.155f,.134f,umber);
        box(g,b,b.at(.223f*d,.033f,.055f),.132f,.062f,.145f,bronze);
        box(g,b,b.at(.223f*d,-.006f,.126f),.029f,.073f,.013f,brass);
        g.tube(b.at(.202f*d,.039f,-.111f),b.at(.213f*d,-.076f,-.111f),.061f,.059f,metal,8);
    }
    // A deep octagonal inspection window, protected by the two raised
    // flanges. The lamp and the pressure glass share a circuit colour.
    bearing(g,c.at(0,-.166f,.25f),c.f,.116f,metal,brass);
    bearing(g,c.at(0,-.166f,.284f),c.f,.088f,basalt,e.core);
    for(float d:{-1.f,1.f}) {
        const V bottom=c.at(.126f*d,-.238f,.246f),top=c.at(.081f*d,-.066f,.243f);
        g.tube(bottom,top,.019f,.015f,nickel,6);
        g.tube(mix(bottom,top,.21f),mix(bottom,top,.76f),.023f,.02f,brass,7);
    }
    loft(g,b,{{.018f,.248f,.179f},{.047f,.262f,.184f},{.103f,.243f,.178f}},carbon);
    box(g,b,b.at(0,.054f,.186f),.177f,.112f,.03f,brass);
    box(g,b,b.at(0,.054f,.204f),.133f,.077f,.015f,black);
    box(g,b,b.at(0,.054f,.217f),.092f,.041f,.012f,dye.mark);

    // Three vertically exposed pressure accumulators. Windows remain dark
    // until a chamber fills. The cap travels as the spring takes the load.
    block(g,atPoint(c,c.at(0,-.13f,-.248f)),.237f,.278f,.105f,.031f,oxide,metal);
    for(int j=0;j<3;j++){
        const float x=(j-1)*.139f;
        const V origin=c.at(x,-.078f,-.348f);
        const bool lit=p.charge>j;
        const float lift=lit?.042f+.005f*std::sin(seconds*5+j):0.f;
        const float top=.182f+lift;
        const auto rod=[&](float low,float endpoint,float r,Mat m){
            g.tube(origin+c.u*low,origin+c.u*endpoint,r,r,m,9);
        };
        rod(-.213f,.147f,.064f,metal);
        rod(-.179f,.104f,.067f,carbon);
        rod(-.151f,.072f,.068f,lit?e.aura:scale);
        rod(.099f,top,.053f,nickel);
        rod(top-.034f,top,.065f,brass);
        for(float d:{-1.f,1.f}) {
            const V v=origin+c.r*(d*.049f)-c.f*.052f;
            g.tube(v-c.u*.177f,v+c.u*.108f,.01f,.01f,brass,5);
        }
        box(g,c,origin-c.f*.068f-c.u*.038f,.029f,.197f,.009f,lit?e.core:metal);
        bearing(g,origin+c.u*top,c.u,.055f,black,lit?e.peak:brass);
    }
    for(float d:{-1.f,1.f}){
        const auto port=c.at(.207f*d,-.317f,-.255f);
        conduit(g,port,c.at(.338f*d,-.233f,-.331f),c.at(.326f*d,.014f,-.288f),
                c.at(.312f*d,.032f,-.153f),c.f,.031f,bronze);
        bearing(g,port,c.f*-1.f,.053f,knife,carbon);
        // Vertical exhausts behind the collar, with offset lengths.
        const V base=c.at(.216f*d,.055f,-.241f);
        const V flue=unit(c.u-c.f*.26f+c.r*(.143f*d));
        const float h=d>0?.257f:.185f;
        g.tube(base,base+flue*h,.05f,.043f,metal,10);
        g.tube(base+flue*.039f,base+flue*.106f,.057f,.057f,bronze,10);
        g.tube(base+flue*(h-.065f),base+flue*(h-.045f),.049f,.05f,dye.mark,10);
        g.tube(base+flue*(h-.025f),base+flue*h,.055f,.055f,brass,10);
        g.tube(base+flue*h,base+flue*(h+.005f),.045f,.044f,carbon,10);
    }
}

// Welders' split leathers. The fronts are strapped to the thigh plates.
// The back is free, with shorter scorched hems on the exhaust side.
void apron(Geo& g,const Rig& s,const Livery& dye,float seconds) {
    const auto& belt=s.hips;
    for(int i=0;i<2;i++) {
        const float d=i?1.f:-1.f;
        const Frame lap=along(s.knees[i],s.joints[i]-s.knees[i],belt.f);
        const float length=i?.419f:.354f;
        const float sway=.054f*s.wind*std::sin(2*s.gait+seconds*6.8f+d);
        const V drag=unit(belt.f*(-.86f)+s.trail*.14f);
        const auto back=[&](float u,float v) {
            const float flare=v*(.05f+.122f*s.wind);
            const float torn=(u<.35f?.018f:u>.82f?.026f:0.f)*v*v;
            const V point=belt.at(d*(.018f+.248f*u+.047f*u*v)+sway*v*v,
                      .045f-v*(length-torn-.101f*s.wind*v),-.184f+.096f*u*u);
            return point+drag*(flare+v*v*(.024f+.059f*s.wind)+.009f*std::sin(seconds*3.f+u*7.f)*v);
        };
        for(int n=0;n<3;n++) {
            const float u=n/3.f,v=(n+1)/3.f;
            const auto band=[&](float a,float b,Mat m) {
                g.quad(back(u,a),back(v,a),back(v,b),back(u,b),m);
            };
            const Mat panel=n==2?soot:n==1?hide:umber;
            band(0,.33f,panel);band(.33f,.78f,panel);
            band(.78f,.889f,n==1?dye.mark:dye.shade);band(.889f,1,soot);
        }
        const auto hingeA=back(.073f,.06f),hingeB=back(.96f,.06f);
        g.tube(hingeA,hingeB,.037f,.04f,bronze,7);
        // The front buckles sit on top of the leg armour so the apron
        // flexes with a high step instead of stretching across both knees.
        plate(g,lap,{{-.093f,.178f},{.084f,.169f},{.127f,.22f},{.12f,.401f},
                 {.09f,.46f},{-.105f,.449f},{-.128f,.352f}},.122f,.187f,
                 i?hide:soot,.097f,true);
        const V l=belt.at(.039f*d,.061f,.174f),r=belt.at(.247f*d,.056f,.144f);
        g.quad(l,r,lap.at(.111f*d,.383f,.186f),lap.at(-.097f*d,.395f,.186f),i?hide:soot);
        box(g,lap,lap.at(0,.25f,.193f),.21f,.032f,.017f,i?oxide:bronze);
        box(g,lap,lap.at(.031f*d,.313f,.194f),.11f,.119f,.018f,basalt);
        box(g,lap,lap.at(.031f*d,.326f,.204f),.089f,.043f,.009f,nickel);
        box(g,lap,lap.at(.031f*d,.324f,.211f),.056f,.018f,.007f,carbon);
        // Spare igniters and a slung tow cable behind the thigh.
        const V beltClip=belt.at(.232f*d,.063f,-.093f);
        const V clip=lap.at(.164f*d,.219f,-.035f);
        conduit(g,beltClip,belt.at(.314f*d,-.126f,-.098f),
                clip+lap.r*(.082f*d)-lap.u*.061f,clip,belt.r,.018f,i?bronze:brass);
        for(int j=0;j<2;j++) {
            const V pin=belt.at(.261f*d,.036f,-.036f-.068f*j);
            g.tube(pin-belt.u*.147f,pin,.036f,.036f,basalt,7);
            g.tube(pin-belt.u*.102f,pin-belt.u*.076f,.038f,.038f,dye.shade,7);
            g.tube(pin,pin+belt.u*.021f,.037f,.029f,brass,7);
        }
    }
}

// Layered square-toed magnetic boots. The heel and toe on the bottom
// ring coincide with the two supports in rookPose's rolling foot solver.
void greaves(Geo& g,const Rig& s,const Spectrum& e,const Livery& dye) {
    for(int i=0;i<2;i++) {
        const float d=i?1.f:-1.f;
        const Frame& foot=s.boots[i];
        const V a=foot.p,k=s.knees[i],hip=s.joints[i];
        const Frame femurFrame=along(k,hip-k,s.hips.f);
        const Frame calfFrame=along(a,k-a,foot.f);
        loft(g,foot,{{-.126f,.108f,.172f,.054f},{-.084f,.131f,.188f,.062f},
                     {-.052f,.13f,.179f,.059f}},carbon);
        loft(g,foot,{{-.067f,.132f,.181f,.06f},{-.043f,.133f,.179f,.06f},
                     {.019f,.114f,.17f,.052f},{.08f,.099f,.11f}},basalt);
        loft(g,foot,{{-.045f,.133f,.102f,.147f},{-.007f,.126f,.106f,.143f},
                     {.033f,.103f,.074f,.145f}},oxide);
        box(g,foot,foot.at(0,-.015f,-.106f),.174f,.104f,.054f,bronze);
        box(g,foot,foot.at(0,.033f,.121f),.211f,.034f,.05f,umber);
        box(g,foot,foot.at(0,.053f,.122f),.114f,.016f,.043f,nickel);
        loft(g,calfFrame,{{-.025f,.107f,.099f},{.165f,.122f,.102f},{.322f,.122f,.11f,-.033f},
                     {.424f,.083f,.096f}},rubber);
        loft(g,calfFrame,{{.045f,.109f,.119f},{.107f,.136f,.131f},{.196f,.12f,.121f}},metal);
        loft(g,calfFrame,{{.112f,.129f,.135f},{.133f,.13f,.134f}},dye.shade);
        plate(g,calfFrame,{{-.067f,.079f},{.065f,.079f},{.112f,.305f},{.088f,.366f},
                      {-.109f,.334f}},.031f,.135f,scale,.119f);
        box(g,calfFrame,calfFrame.at(0,.217f,.137f),.023f,.18f,.018f,bronze);
        const V x=calfFrame.at(.097f*d,.071f,-.072f), y=calfFrame.at(.124f*d,.409f,-.084f);
        g.tube(x,y,.026f,.027f,nickel,7);
        g.tube(mix(x,y,.36f),y,.042f,.04f,brass,8);
        g.tube(mix(x,y,.29f),mix(x,y,.396f),.042f,.043f,carbon,8);
        loft(g,femurFrame,{{-.052f,.091f,.089f},{.107f,.141f,.144f},{.307f,.164f,.177f},
                      {.496f,.12f,.144f}},fabric);
        loft(g,femurFrame,{{.148f,.151f,.161f},{.193f,.158f,.167f}},umber);
        const Frame side=along(femurFrame.p,femurFrame.u,femurFrame.r*d);
        plate(g,side,{{-.1f,.131f},{.072f,.103f},{.117f,.151f},{.126f,.342f},
                     {.093f,.377f},{-.105f,.389f},{-.15f,.311f}},.058f,.178f,
                     i?rust:bronze,.15f);
        box(g,side,side.at(0,.279f,.18f),.165f,.044f,.02f,dye.mark);
        box(g,side,side.at(.017f,.238f,.18f),.119f,.011f,.02f,carbon);
        const Frame cap=along(k,unit(femurFrame.u+calfFrame.u),foot.f);
        g.tube(k-cap.r*.119f,k+cap.r*.119f,.093f,.093f,basalt,9);
        bearing(g,k+cap.r*(.12f*d),cap.r*d,.073f,metal,brass);
        block(g,atPoint(cap,cap.at(0,.002f,.087f)),.128f,.133f,.064f,.027f,
              i?scale:oxide,i?metal:brass);
        box(g,cap,cap.at(0,.039f,.153f),.168f,.041f,.023f,carbon);
        box(g,cap,cap.at(0,.039f,.166f),.093f,.012f,.007f,i?e.core:dye.mark);
        const Frame stripe=along(cap.at(-.029f*d,-.037f,.153f),cap.u+cap.r*(.52f*d),cap.f);
        box(g,stripe,stripe.p,.043f,.113f,.008f,i?dye.mark:sand);
        box(g,stripe,stripe.at(.047f*d,0,0),.013f,.096f,.007f,brass);
    }
}

void sleeves(Geo& g,const Rig& s,const Spectrum& e,const Livery& dye) {
    const auto& c=s.chest;
    const V axis=unit(s.blade.leftHand-s.blade.rightHand);
    for(int i=0;i<2;i++){
        const float d=i?1.f:-1.f;
        const V side=c.r*d,a=s.shoulders[i],b=s.elbows[i];
        const V hand=i?s.blade.rightHand:s.blade.leftHand;
        const Frame arm=along(b,a-b,c.f);
        const Frame cuff=along(hand,b-hand,side*.84f+c.u*.59f);
        loft(g,arm,{{-.049f,.064f,.079f},{.082f,.112f,.107f},
                    {.192f,.106f,.115f},{.34f,.122f,.129f},{.4f,.119f,.111f}},fabric);
        loft(g,arm,{{.046f,.116f,.109f},{.083f,.123f,.116f}},bronze);
        const V jack=arm.at(.097f*d,.063f,-.057f);
        const V rod=arm.at(.112f*d,.31f,-.054f);
        g.tube(jack,rod,.029f,.03f,nickel,7);
        g.tube(mix(jack,rod,.31f),rod,.045f,.043f,metal,7);
        g.tube(b-cuff.f*.096f,b+cuff.f*.116f,.081f,.081f,basalt,9);
        bearing(g,b+cuff.f*.116f,cuff.f,.075f,knife,carbon);

        // Spaced shoulder anvils with replaceable tile roofs. A forward
        // impact cage guards the left arm. The right carries cooling fins.
        const Frame pauldron=along(a+side*.066f, c.u*.683f+side*(i?.226f:.301f)+(a-b)*.79f-c.f*.069f,c.f);
        const Frame guard=along(pauldron.p,pauldron.u,pauldron.r*d);
        const float w=i?.157f:.204f, z=i?.199f:.225f;
        block(g,atPoint(guard,guard.at(0,-.027f,.005f)),z,.158f,w,.038f,
              basalt,metal);
        // The left tile rises into a reinforced prow, the other pauldron
        // is cut down to clear the return lines for the press.
        billet(g,atPoint(guard,guard.at(0,0,.022f)),
               {{-z-.015f,.036f},{z-.019f,.014f},{z+.021f,.045f},{z+.017f,.12f},
                {z-.045f,.18f},{-z+.051f,.18f},{-z-.016f,.136f}},
               w+.016f,.024f,i?rust:sand,i?metal:brass);
        // A hollow ribbed bumper covers the vulnerable lower front edge.
        const Frame bumper=along(guard.at(-z*d,-.068f,.006f),guard.u,guard.r*(-d));
        plate(g,bumper,{{-.158f,.07f},{-.138f,-.049f},{-.097f,-.102f},
                 {.086f,-.113f},{.149f,-.067f},{.159f,.061f}},
                 -.028f,.024f,i?bronze:oxide,.132f,true);
        const Frame vent=atPoint(bumper,bumper.at(0,-.005f,.025f));
        if(i) {
            box(g,vent,vent.p,.195f,.09f,.008f,carbon);
            for(int n=-2;n<=2;n++) {
                const V slat=vent.at(n*.036f,.028f,.007f);
                g.tube(slat,slat-vent.u*.06f-vent.r*.012f,.01f,.015f,n?metal:brass,4);
            }
        } else {
            // White punch-and-die insignia, interrupted by exposed rivets.
            g.quad(vent.at(-.072f,.027f,.002f),vent.at(-.05f,-.037f,.002f),
                   vent.at(.052f,-.037f,.002f),vent.at(.071f,.027f,.002f),sand);
            g.quad(vent.at(-.026f,.029f,.003f),vent.at(-.021f,-.021f,.003f),
                   vent.at(.017f,-.021f,.003f),vent.at(.03f,.029f,.003f),rust);
            box(g,vent,vent.at(0,-.059f,.002f),.124f,.015f,.004f,sand);
        }
        for(float sign:{-1.f,1.f}) {
            const V bolt=vent.at(sign*.116f,.012f,.001f);
            g.tube(bolt,bolt+vent.f*.015f,.016f,.013f,nickel,6);
        }
        const Frame flap=atPoint(guard,guard.at(.011f,.008f,w+.015f));
        plate(g,flap,{{-.203f,-.011f},{-.142f,-.148f},{.088f,-.159f},
                     {.161f,-.121f},{.184f,.045f},{.113f,.144f},{-.162f,.112f}},
                     -.069f,.032f,i?metal:scarlet,.14f,true);
        bearing(g,flap.at(-.031f,-.001f,.037f),flap.f,.109f,basalt,dye.mark);
        bearing(g,flap.at(-.031f,-.001f,.061f),flap.f,.058f,metal,i?carbon:e.core);
        // Broad paint stripe crosses the roof and both visible ends.
        const Mat stripe=dye.locator?signalIvory:i?warning:dye.mark;
        const Frame tile=atPoint(guard,guard.at(0,.18f,.019f));
        block(g,tile,z-.044f,.026f,w+.01f,.008f,dye.locator?signalInk:i?warning:sand,i?brass:warning);
        box(g,guard,guard.at(0,.207f,.053f),z*1.53f,.014f,.109f,stripe);
        for(float sign:{-1.f,1.f}) {
            const Frame band=along(guard.at((z+.021f)*sign,.086f,.042f),
                                   guard.u,guard.r*sign);
            box(g,band,band.p,.163f,.074f,.015f,basalt);
            for(int lane=-1;lane<=1;lane++){
                const V p0=band.at(lane*.044f-.029f,-.032f,.009f);
                const V p1=p0+band.r*.032f+band.u*.064f;
                g.quad(p0,p0+band.r*.019f,p1+band.r*.019f,p1,lane==0?sand:dye.mark);
            }
            const V start=guard.at(.146f*sign,.212f,.152f);
            g.tube(start,guard.at(.146f*sign,.211f,-.093f),.013f,.013f,nickel,6);
            g.tube(start,guard.at(.222f*sign,.085f,.164f),.013f,.013f,bronze,6);
        }
        for(int n=-1;n<=1;n++) {
            const float x=n*.071f;
            box(g,guard,guard.at(x,.206f,-.064f),.046f,.016f,.107f,carbon);
            if(i) {
                // Three pipes equalise in the rear shoulder manifold.
                const V pipe=guard.at(x,.206f,-.048f);
                const V end=guard.at(x,.059f,.174f);
                conduit(g,pipe,pipe+guard.u*.097f,end+guard.u*.183f,end,guard.r,.025f,
                        n==0?brass:metal);
                g.tube(pipe,pipe+guard.u*.042f,.033f,.032f,bronze,7);
            }
            else box(g,guard,guard.at(x,.215f,-.067f),.022f,.008f,.083f,n==0?e.iris:brass);
        }

        if(!i) {
            const Frame edge=along(guard.at(.015f,-.032f,w+.017f),guard.u,guard.f);
            plate(g,edge,{{-.233f,.127f},{-.182f,-.193f},{-.128f,-.233f},
                    {-.065f,-.231f},{-.075f,-.105f},{-.158f,.131f}},
                    -.071f,.031f,oxide,.117f,true);
            for(int n=0;n<3;n++) {
                const float y=-.17f+n*.069f;
                const Frame fin=along(guard.at(y,.231f,.097f),
                        guard.u-guard.r*.654f,guard.f);
                block(g,fin,.024f,.071f,.066f,.009f,n==0?scarlet:oxide,metal);
                box(g,fin,fin.at(0,.067f,0),.038f,.007f,.135f,brass);
            }
            const auto corner=guard.at(.116f,.173f,.205f);
            g.tube(corner,guard.at(-.183f,.204f,.203f),.018f,.019f,bronze,7);
            g.tube(corner,guard.at(.193f,.045f,.242f),.018f,.021f,brass,7);
        }
        loft(g,cuff,{{.054f,.069f,.079f},{.138f,.103f,.093f},
                     {.256f,.121f,.122f},{.342f,.096f,.101f}},rubber);
        loft(g,cuff,{{.096f,.101f,.097f},{.154f,.142f,.129f},
                     {.29f,.152f,.142f},{.327f,.132f,.123f}},scale);
        loft(g,cuff,{{.119f,.128f,.121f},{.151f,.149f,.137f}},i?dye.mark:scarlet);
        block(g,atPoint(cuff,cuff.at(0,.226f,.127f)),.112f,.127f,.037f,.016f,
              i?bronze:oxide,i?brass:metal);
        box(g,cuff,cuff.at(0,.233f,.165f),.098f,.163f,.016f,basalt);
        for(int n=-1;n<=1;n++)
            box(g,cuff,cuff.at(0,.233f+n*.037f,.174f),.076f,.014f,.009f,n?metal:e.core);
        // Each glove is constructed in the handle frame. The palm tracks
        // the wrist and the individual fingers round over the far side.
        const Frame fist=along(hand,axis,b-hand);
        block(g,atPoint(fist,fist.at(0,0,.049f)),.077f,.094f,.056f,.023f,umber,carbon);
        for(int j=0;j<4;j++) {
            const float u=(j-1.5f)*.039f;
            g.tube(fist.at(.058f*d,u,.036f),fist.at(.046f*d,u,-.047f),.026f,.022f,
                   carbon,6);
            box(g,fist,fist.at(.009f*d,u,-.054f),.10f,.035f,.043f,j==0?bronze:basalt);
        }
        g.tube(fist.at(-.061f*d,.04f*d,.074f),fist.at(-.052f*d,.061f*d,-.025f),
               .034f,.026f,umber,7);
    }
}

// Successive rings can turn back inside a casting. The resulting bore is
// open and the flats remain registered to the hammer through a full swing.
struct Ring { float axial, radius; Mat wall; };
void casting(Geo& g,const Frame& frame,std::initializer_list<Ring> rings) {
    constexpr float c=.70710678f;
    constexpr Vector2 octagon[]{{1,0},{c,c},{0,1},{-c,c},{-1,0},{-c,-c},{0,-1},{c,-c}};
    std::array<V,8> last{};
    for (const auto& ring : rings) {
        std::array<V,8> next{};
        for (int i=0;i<8;i++) {
            const auto [x,z]=octagon[i];
            next[i]=frame.at(x*ring.radius,ring.axial,z*ring.radius);
        }
        if (&ring!=rings.begin()) for (int i=0;i<8;i++) {
            const int j=(i+1)%8;
            g.quad(last[i],last[j],next[j],next[i],ring.wall);
        }
        last=next;
    }
}

// Both heads accept the same fitting above the trunnion. The piston and
// the refractory shoe below it keep their original stroke and contact.
bool upperTool(Geo& g,const Frame& h,const Player& p,const Spectrum& e,const Livery& dye) {
    if (p.mutation==Mutation::Scrap) {
        // At impact the barrel points along the haft, out through the pack.
        // A charged shield draws back the bright piston behind the breech.
        const bool loaded=p.shield>0 && p.charge>0;
        const float rear=loaded?-.526f:-.424f;
        const Frame gun{h.at(0,-.493f,0),h.u,h.r,h.f*-1.f};
        casting(g,gun,{{rear,0,carbon},{rear,.128f,metal},{rear+.037f,.155f,brass},
                        {rear+.097f,.155f,basalt},{rear+.109f,.091f,knife},
                        {-.207f,.091f,loaded?e.iris:nickel},{-.184f,.179f,brass},
                        {.021f,.198f,oxide},{.058f,.157f,metal},{.295f,.157f,basalt},
                        {.316f,.207f,knife},{.418f,.207f,dye.mark},{.454f,.179f,nickel},
                        {.454f,.135f,basalt},{.435f,.118f,brass},{.284f,.118f,carbon},
                        {.279f,.082f,e.core},{.274f,0,carbon}});
        for (float side : {-1.f,1.f}) {
            const V a=gun.at(0,-.202f,.154f*side);
            g.tube(a,gun.at(0,.348f,.185f*side),.032f,.03f,brass,6);
            box(g,gun,gun.at(.087f,-.075f,.155f*side),.184f,.208f,.076f,metal);
        }
        if (p.fused) for (float x : {.116f,.218f})
            casting(g,gun,{{x-.031f,.153f,black},{x-.023f,.184f,nickel},
                           {x+.023f,.184f,keyMetal},{x+.031f,.153f,brass}});
        return true;
    }
    if (p.mutation!=Mutation::Foundry) return false;
    // A single broad, flared cup replaces the anvil or the Kiln's two
    // chimneys. Only the recessed melt and the gaps between ribs glow.
    const Frame cup{h.p,h.r,h.u*-1.f,h.f*-1.f};
    const float fuse=p.pinTicks?1.f-sat(float(p.pinTicks)/36.f):0.f;
    const Mat coal=paint(0xf5440d,.54f+.45f*fuse);
    const Mat melt=paint(0xff902d,.96f+1.26f*fuse);
    casting(g,cup,{{.342f,.163f,black},{.413f,.234f,bronze},{.479f,.245f,basalt},
                   {.549f,.294f,coal},{.636f,.344f,rust},{.656f,.372f,brass},
                   {.724f,.372f,basalt},{.741f,.335f,metal},{.741f,.276f,nickel},
                   {.705f,.257f,carbon},{.628f,.207f,coal},{.608f,.172f,melt},
                   {.621f+.044f*fuse,0,melt}});
    for (int i=0;i<8;i++) {
        const float a=tau*i/8;
        const V radial=cup.r*std::cos(a)+cup.f*std::sin(a);
        const auto rib=along(cup.at(0,.525f,0)+radial*.286f,cup.u+radial*.53f,radial);
        const bool keyed=p.fused && i%2==0;
        box(g,rib,rib.p,keyed?.152f:.086f,.296f,.05f,i%2?bronze:metal);
        if (keyed) twinKeys(g,rib.at(0,.021f,.032f),rib.r,rib.u,rib.f);
    }
    return true;
}

// The Kiln swaps the round press for a refractory firebox and a square
// stamping shoe. Local +Y follows the strike. The fixed casting sits on
// the shaft, while the moving shoe is measured back from the live tip.
void kiln(Geo& g,const Frame& h,const BladePose& b,float stroke,const Player& p,
          const Spectrum& e,const Livery& dye) {
    constexpr Mat clinker=paint(0x2e2525,.025f,Surface::Metal);
    constexpr Mat firebrick=paint(0x9e3720,.04f,Surface::Metal);
    constexpr Mat tempered=paint(0x43424c,.02f,Surface::Metal);
    const float heat=e.aura.emission*(1.f+.086f*std::min(3,int(p.charge)));
    const Mat ember=paint(0xff3507,1.32f*heat);
    const Mat molten=paint(0xff830e,2.24f*heat);
    const Mat whiteHot=paint(0xffec91,3.75f*heat);

    // Offset the shoulder towards the outside of the haft. The thick
    // corner castings leave a dark rim around the open furnace door.
    billet(g,h,{{-.274f,-.236f},{-.144f,-.344f},{.227f,-.344f},{.384f,-.177f},
                {.344f,.095f},{.238f,.211f},{-.202f,.211f},{-.294f,.085f}},
           .208f,.036f,clinker,metal);
    block(g,atPoint(h,h.at(.034f,-.317f,0)),.311f,.072f,.244f,.021f,firebrick,bronze);
    block(g,atPoint(h,h.at(.042f,-.391f,0)),.277f,.037f,.202f,.017f,tempered,knife);

    // A staggered pair of chimney pots above a shared brick manifold.
    // The darker second rim keeps the throat visible from overhead.
    if (!upperTool(g,h,p,e,dye)) for(float sign:{-1.f,1.f}) {
        const auto stack=atPoint(h,h.at(.045f+.141f*sign,-.392f,0));
        const float height=sign>0?.258f:.153f;
        const auto flue=[&](float a,float z,float r,float end,Mat m) {
            g.tube(stack.at(0,-a,0),stack.at(0,-z,0),r,end,m,8);
        };
        flue(0,height-.043f,.128f,.101f,tempered);
        flue(.042f,.073f,.124f,.124f,brass);
        flue(height-.073f,height-.036f,.108f,.107f,ember);
        flue(height-.038f,height,.127f,.118f,clinker);
        flue(height-.006f,height+.006f,.095f,.091f,ember);
        flue(height+.004f,height+.008f,.059f,.047f,molten);
    }

    for(float sign:{-1.f,1.f}) {
        // Both doors have the same lean in shaft space. The black bars
        // stand proud of the light, so the slot depth reads on a turn.
        const Frame door=along(h.at(.036f,-.028f,.206f*sign),h.u,h.f*sign);
        const auto panel=[&](float x,float y,float z,float w,float l,float d,Mat m) {
            box(g,door,door.at(x,y,z),w,l,d,m);
        };
        block(g,atPoint(door,door.at(0,0,.009f)),.297f,.217f,.036f,.021f,firebrick,bronze);
        block(g,atPoint(door,door.at(0,0,.047f)),.237f,.173f,.017f,.012f,black,tempered);
        panel(0,0,.067f,.358f,.284f,.011f,ember);
        panel(0,.022f,.074f,.331f,.196f,.008f,molten);
        panel(0,.035f,.079f,.321f,.076f,.005f,whiteHot);
        for(int i=-2;i<=2;++i) {
            const Frame rib=along(door.at(i*.085f,0,.097f),h.u-h.r*.287f,door.f);
            box(g,rib,rib.p,.041f,.34f,.043f,clinker);
            box(g,rib,rib.at(0,0,.022f),.013f,.318f,.004f,metal);
        }
        // Three distinct inspection panes retain the crew's Pressure
        // readout when Fire is already the active circuit.
        panel(0,-.289f,.047f,.362f,.101f,.026f,black);
        for(int i=0;i<3;++i)
            panel(.105f*(i-1),-.289f,.064f,.071f,.058f,.015f,p.charge>i?e.iris:bronze);
        for(float s:{-1.f,1.f}) {
            panel(s*.269f,0,.054f,.031f,.209f,.019f,dye.mark);
            for(float edge:{-1.f,1.f}) {
                const V pin=door.at(s*.245f,edge*.14f,.041f);
                g.tube(pin,pin+door.f*.027f,.026f,.022f,nickel,6);
            }
        }
        const V inlet=h.at(-.376f,-.053f,.101f*sign);
        const V outlet=h.at(-.239f,-.311f,.147f*sign);
        conduit(g,inlet,inlet-h.u*.212f-h.r*.063f,outlet-h.r*.109f,outlet,h.f,.029f,bronze);
    }

    // The outboard side is visible while Rook carries the tool across
    // the body. A sloped plate bears a painted ingot and crew chevron.
    const Frame seal=along(h.at(.364f,-.041f,0),h.u-h.r*.147f,h.r);
    block(g,atPoint(seal,seal.at(0,0,.008f)),.171f,.126f,.021f,.011f,basalt,bronze);
    plate(g,seal,{{-.089f,-.077f},{.089f,-.077f},{.059f,-.019f},{-.059f,-.019f}},
          .028f,.036f,bloom);
    for(float sign:{-1.f,1.f}) {
        const Frame arm=along(seal.at(sign*.063f,.041f,.038f),
                              seal.r*(sign*.118f)-seal.u*.062f,seal.f);
        box(g,arm,arm.p,.038f,.145f,.018f,dye.mark);
        const auto pin=seal.at(sign*.134f,-.058f,.029f);
        g.tube(pin,pin+seal.f*.014f,.019f,.017f,nickel,6);
    }

    // Retracting guides on either side of an armoured heat exchanger.
    // The fixed collar and the travelling one never extend beyond the die.
    auto collar=[&](float y,float w,float d,float depth,Mat shell,Mat lip) {
        const Frame ring{h.at(0,y,0),h.r,h.f,h.u*-1.f};
        block(g,ring,w,d,depth,std::min(.014f,depth*.54f),shell,lip);
    };
    collar(.197f,.289f,.222f,.049f,tempered,brass);
    collar(.241f,.251f,.193f,.019f,dye.mark,clinker);
    const float seat=stroke-.112f;
    const float travel=seat-.234f;
    const Frame core=atPoint(h,h.at(0,(.234f+seat)*.5f,0));
    box(g,h,core.p,.34f,travel,.278f,clinker);
    for(float sign:{-1.f,1.f}) {
        const auto side=along(core.at(0,0,.14f*sign),h.u,h.f*sign);
        box(g,side,side.p,.291f,travel,.017f,ember);
        for(int i=-1;i<=1;++i) {
            const float x=.091f*i;
            box(g,side,side.at(x,0,.01f),.047f,travel,.009f,molten);
        }
        for(float rail:{-1.f,1.f}) {
            box(g,side,side.at(.046f*rail,0,.017f),.033f,travel,.028f,tempered);
            box(g,side,side.at(.138f*rail,0,.015f),.025f,travel,.029f,bronze);
        }
        for(float end:{-1.f,1.f}) {
            const auto axle=atPoint(h,h.at(sign*.205f,0,end*.124f));
            g.tube(axle.at(0,.226f,0),axle.at(0,seat,0),.048f,.048f,nickel,7);
            g.tube(axle.at(0,.229f,0),axle.at(0,.31f,0),.067f,.066f,bronze,7);
        }
    }
    collar((seat+.234f)*.5f,.254f,.19f,.032f,tempered,bronze);
    for(float sign:{-1.f,1.f}) {
        box(g,core,core.at(0,0,.193f*sign),.151f,.047f,.016f,clinker);
        box(g,core,core.at(0,0,.202f*sign),.103f,.024f,.011f,dye.mark);
    }
    collar(stroke-.158f,.275f,.197f,.063f,tempered,brass);
    collar(stroke-.1f,.32f,.228f,.029f,e.core,e.iris);
    collar(stroke-.057f,.331f,.235f,.033f,clinker,knife);
    for(float sign:{-1.f,1.f})for(int i=-2;i<=2;++i) {
        const auto tooth=atPoint(h,h.at(i*.115f,stroke-.053f,.235f*sign));
        box(g,tooth,tooth.p,.072f,.044f,.013f,tempered);
    }
    // Build the final cap in the attachment frame. Its centre is the
    // same vertex used by contact flashes and the ground decal.
    const Frame shoe{b.tip-h.u*.015f,h.r,h.f,h.u*-1.f};
    block(g,shoe,.277f,.206f,.015f,.009f,metal,nickel);
}

// The iron at the end of the telescoping staff is a small hydraulic
// pile driver. Its round die, trunnion and return piston are all drawn
// in the same frame used for contact, light placement and trails.
void press(Geo& g,const BladePose& b,const Player& p,const Spectrum& e,const Livery& dye) {
    const V axis=unit(b.leftHand-b.rightHand), hit=b.edge;
    const float stroke=dp(b.tip-b.base,hit);
    const V centre=b.tip-hit*stroke;
    const V crossAxis=cross(hit,axis);
    const Frame head{centre,axis,hit,crossAxis};
    const V gripEnd=b.rightHand-axis*.151f;
    const auto band=[&](V a,V z,float r,Mat m) {
        g.tube(a,z,r,r,m,10);
    };
    const auto shaft=[&](float t) { return mix(b.base,centre,t); };
    band(gripEnd,b.base,.046f,rubber);
    band(gripEnd-axis*.015f,gripEnd+axis*.035f,.071f,brass);
    band(gripEnd+axis*.034f,gripEnd+axis*.055f,.057f,e.iris);
    band(b.rightHand+axis*.092f,b.leftHand-axis*.092f,.05f,umber);
    band(b.base-axis*.027f,b.base+axis*.092f,.081f,bronze);
    band(b.base+axis*.051f,b.base+axis*.078f,.084f,dye.mark);
    band(b.base+axis*.089f,shaft(.773f),.06f,metal);
    band(shaft(.14f),shaft(.47f),.074f,basalt);
    band(shaft(.46f),shaft(.491f),.082f,nickel);
    band(shaft(.653f),centre,.097f,basalt);
    band(shaft(.632f),shaft(.704f),.106f,brass);
    band(shaft(.61f),shaft(.635f),.092f,e.core);
    band(centre-axis*.433f,centre-axis*.218f,.136f,metal);
    band(centre-axis*.376f,centre-axis*.352f,.142f,dye.mark);
    for(float sign:{-1.f,1.f}) {
        const V channel=crossAxis*sign;
        band(shaft(.151f)+channel*.071f,shaft(.752f)+channel*.071f,.019f,knife);
        band(shaft(.164f)+channel*.084f,shaft(.425f)+channel*.084f,.015f,e.core);
        band(shaft(.497f)+channel*.061f,shaft(.616f)+channel*.061f,.011f,e.peak);
    }

    if(p.alternate) {
        kiln(g,head,b,stroke,p,e,dye);
        return;
    }

    // Two cast cheeks straddle the carriage. A separate anvil at the
    // back and the telescoping press at the front give it a clear axis.
    block(g,head,.282f,.239f,.191f,.048f,scale,metal);
    block(g,atPoint(head,head.at(0,-.237f,0)),.24f,.092f,.156f,.028f,basalt,bronze);
    block(g,atPoint(head,head.at(0,-.366f,0)),.266f,.074f,.181f,.031f,oxide,metal);
    if (!upperTool(g,head,p,e,dye)) {
        block(g,atPoint(head,head.at(0,-.446f,0)),.225f,.034f,.15f,.017f,basalt,knife);
        for(int slot=-1;slot<=1;slot++) {
            const Frame vent=along(head.at(.117f*slot,-.484f,0),axis*.287f+crossAxis,hit*-1.f);
            box(g,vent,vent.p,.081f,.205f,.022f,metal);
            box(g,vent,vent.at(0,0,.013f),.059f,.172f,.008f,carbon);
            box(g,vent,vent.at(0,-.004f,.018f),.024f,.131f,.006f,slot?brass:e.iris);
        }
    }
    for(float sign:{-1.f,1.f}) {
        const Frame cheek=along(centre+crossAxis*(.187f*sign),hit,crossAxis*sign);
        plate(g,cheek,{{-.218f,-.175f},{.078f,-.202f},{.209f,-.153f},
                       {.224f,.145f},{.116f,.227f},{-.197f,.189f}},
                       -.042f,.044f,scarlet,.16f,true);
        bearing(g,cheek.at(0,0,.045f),cheek.f,.151f,carbon,brass);
        bearing(g,cheek.at(0,0,.074f),cheek.f,.115f,metal,e.core);
        bearing(g,cheek.at(0,0,.096f),cheek.f,.07f,basalt,e.peak);
        for(int i=-1;i<2;i++){
            const float x=.104f*i;
            box(g,cheek,cheek.at(x,-.357f,.002f),.077f,.065f,.018f,carbon);
            box(g,cheek,cheek.at(x,-.355f,.014f),.049f,.039f,.012f,
                int(p.charge)>i+1?e.iris:bronze);
        }
        box(g,cheek,cheek.at(0,-.275f,-.026f),.269f,.04f,.022f,dye.mark);
        for(float side:{-1.f,1.f}) {
            const auto boss=cheek.at(.148f*side,.129f,.048f);
            g.tube(boss,boss+cheek.f*.018f,.023f,.019f,nickel,6);
        }
        const V a=head.at(-.373f,-.051f,.101f*sign);
        const V b1=head.at(-.143f,-.317f,.172f*sign);
        conduit(g,a,a-hit*.275f,b1-axis*.126f,b1,crossAxis,.026f,bronze);
    }
    const Frame crownFrame=along(centre,hit,axis);
    box(g,crownFrame,crownFrame.at(0,.008f,.282f),.244f,.326f,.028f,carbon);
    for(int j=-1;j<=1;j++) {
        const float y=.091f*j;
        const Frame slash=along(crownFrame.at(0,y,.302f),hit-crossAxis*.373f,axis);
        box(g,slash,slash.p,.223f,.056f,.028f,j==0?bloom:dye.mark);
    }
    auto bore=[&](float from,float to,float r,float endR,Mat m){
        g.tube(centre+hit*from,centre+hit*to,r,endR,m,16);
    };
    bore(.128f,.227f,.215f,.266f,basalt);
    bore(.225f,.258f,.267f,.261f,brass);
    bore(.249f,stroke-.094f,.163f,.163f,metal);
    bore(.265f,stroke-.155f,.179f,.179f,e.aura);
    for(int n=0;n<8;n++) {
        const float t=.125f*tau*(n+.5f);
        const V rod=(axis*std::cos(t)+crossAxis*std::sin(t))*.209f;
        band(centre+hit*.241f+rod,b.tip-hit*.128f+rod,.027f,nickel);
        band(centre+hit*.248f+rod,centre+hit*.308f+rod,.039f,bronze);
    }
    // Travelling gland follows the press, leaving the live core visible
    // on both sides when the ram is extended during a slam.
    const float seal=(.25f+stroke-.175f)*.5f;
    bore(seal-.036f,seal-.014f,.215f,.246f,metal);
    bore(seal-.014f,seal+.012f,.246f,.246f,brass);
    bore(seal+.012f,seal+.031f,.246f,.212f,basalt);
    bore(stroke-.175f,stroke-.121f,.24f,.293f,scale);
    bore(stroke-.121f,stroke-.078f,.305f,.31f,e.core);
    bore(stroke-.078f,stroke-.023f,.31f,.31f,oxide);
    bore(stroke-.023f,stroke-.011f,.31f,.286f,knife);
    bore(stroke-.014f,stroke-.009f,.259f,.259f,basalt);
    bore(stroke-.011f,stroke-.005f,.188f,.188f,e.iris);
    bore(stroke-.006f,stroke,.129f,.11f,metal);
}

} // namespace rook

void rookDraw(Geo& g,const Rig& s,const Player& p,float seconds,const Livery& dye) {
    const auto e=energy(p,s,seconds);
    rook::greaves(g,s,e,dye);
    rook::torso(g,s,p,e,dye,seconds);
    rook::apron(g,s,dye,seconds);
    rook::sleeves(g,s,e,dye);
    rook::mask(g,s,e,dye);
    rook::press(g,s.blade,p,e,dye);
}
