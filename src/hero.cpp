#include "hero.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <iterator>

namespace ml {
namespace {

using V = Vector3;
constexpr V up{0,1,0};
constexpr float radians = 0.01745329251994329577f;
constexpr float tau = 6.28318530717958648f;
constexpr float thigh = .462f, shin = .458f, upperArm = .35f, forearm = .367f;
constexpr float gripHalf = .118f, guardOffset = .249f;

float sat(float x) { return std::clamp(x, 0.f, 1.f); }
float mix(float a, float b, float t) { return a + (b-a)*t; }
V mix(V a, V b, float t) { return a + (b-a)*t; }
float smooth(float x) { x = sat(x); return x*x*(3.f-2.f*x); }
float ramp(float a, float b, float t) { return smooth((t-a)/(b-a)); }
float pulse(float a, float b, float c, float d, float t) {
    return ramp(a,b,t)*(1.f-ramp(c,d,t));
}
V direction(float angle) { return {std::cos(angle),0,std::sin(angle)}; }
V rightOf(V front) { return {-front.z,0,front.x}; }
V cross(V a, V b) { return Vector3CrossProduct(a,b); }
float dp(V a, V b) { return Vector3DotProduct(a,b); }
V planar(V v) { return {v.x,0,v.z}; }
V project(V v, V normal) { return v - normal*dp(v,normal); }
V unit(V a, V fallback = up) {
    const float d = dp(a,a);
    return d > 1.e-10f ? a/std::sqrt(d) : fallback;
}

// All dimensions are in metres. A part's local axes are right, up, forward.
struct Frame {
    V p{}, r{}, u{}, f{};
    V at(float side, float height, float front) const {
        return p+r*side+u*height+f*front;
    }
};

Frame along(V p, V axis, V front) {
    const V u = unit(axis);
    const V fallback = std::abs(u.y) < .88f ? up : V{1,0,0};
    const V r = unit(cross(front,u),unit(cross(fallback,u)));
    return {p,r,u,cross(u,r)};
}

Frame facing(V p, float yawAngle, float lean, float bank = 0) {
    const V aim = direction(yawAngle);
    const V r = rightOf(aim);
    const V f = aim*std::cos(lean)-up*std::sin(lean);
    const V y = up*std::cos(lean)+aim*std::sin(lean);
    return {p,r*std::cos(bank)-y*std::sin(bank),y*std::cos(bank)+r*std::sin(bank),f};
}

// A guard, a wind-up, contact and a follow-through are whole-body targets.
// Keeping shoulders, hips and the blade independent gives the strike its whip.
struct Key {
    float yaw, pitch, roll, chest, hips;                 // degrees
    float extension, height, lateral, lean, crouch, step; // metres, lean in degrees
    float drive{}, shift{}, bank{}; // pelvis offsets along aim and right, shoulder bank in radians
};

Key lerpKey(Key a, Key b, float x) {
    return {mix(a.yaw,b.yaw,x),mix(a.pitch,b.pitch,x),mix(a.roll,b.roll,x),
            mix(a.chest,b.chest,x),mix(a.hips,b.hips,x),mix(a.extension,b.extension,x),
            mix(a.height,b.height,x),mix(a.lateral,b.lateral,x),mix(a.lean,b.lean,x),
            mix(a.crouch,b.crouch,x),mix(a.step,b.step,x)};
}

constexpr Key rest{-69,-12,33,-17,-8, .36f,-.337f,-.10f,9,0,0};
constexpr Key guardA{83,-11,30,51,19, .36f,-.302f, .05f,13,.065f,.35f};
constexpr Key guardB{-97,15,155,-54,-24, .37f,-.224f,-.04f,11,.05f,-.65f};

// Angles and normalized contact windows match the authoritative sword sectors.
Key swordKey(int cut, float t, float& power) {
    constexpr Key wind[3]{
        {-100,24, 28,-66,-25, .355f,-.11f, -.077f, 5,.093f,-.12f},
        { 108,-13,150,68, 29, .372f,-.29f,  .035f,14,.12f,  .32f},
        {-166,12, 28,-127,-78,.376f,-.18f, -.058f,18,.16f, -.45f}
    };
    constexpr Key mid[3]{
        {  0, 1, 20,  7, 17, .54f,-.156f,  .02f,24,.203f, 1.f},
        {  0, 5,155, -8,-15, .55f,-.114f, -.02f,18,.144f,-1.f},
        {  0, 0, 23, 11, 24, .55f,-.122f,  .01f,28,.216f, .8f}
    };
    constexpr Key end[3]{
        { 95,-14, 25, 78, 40, .421f,-.32f, .051f,17,.15f,  .85f},
        {-102,29,158,-79,-39, .392f,-.093f,-.03f,10,.067f,-.62f},
        {166,-12, 19,142,117, .452f,-.261f,.03f, 24,.18f,  .65f}
    };
    constexpr Key follow[2]{
        {110,-13,34, 87, 43, .394f,-.323f,.058f,16,.134f,.79f},
        {-117,33,156,-87,-45,.361f,-.067f,-.04f,11,.06f,-.68f}
    };
    constexpr Key unwrappedRest{rest.yaw+360,rest.pitch,rest.roll,rest.chest+360,
                                rest.hips+360,rest.extension,rest.height,rest.lateral,
                                rest.lean,rest.crouch,rest.step};
    constexpr Key start[3]{rest,guardA,guardB}, settle[3]{guardA,guardB,unwrappedRest};
    const float a = cut == 2 ? .22f : .19f;
    const float b = cut == 2 ? .69f : .55f;
    const float c = cut == 2 ? .815f : .683f;
    power = pulse(.015f,a,b,c+.108f,t);
    if (t<a) return lerpKey(start[cut],wind[cut],smooth(t/a));
    if (t>b) {
        if (cut==2) {
            // Match the terminal angular velocity of the live arc, then
            // unwind into the guard across the 360-degree seam.
            const float q=(t-b)/(1-b), brake=q*(1-q)*(1-q);
            Key k=lerpKey(end[cut],settle[cut],smooth(q));
            k.yaw += (settle[cut].yaw-end[cut].yaw)*.96f*brake;
            k.chest += (settle[cut].chest-end[cut].chest)*.39f*brake;
            k.hips += (settle[cut].hips-end[cut].hips)*.2f*brake;
            return k;
        }
        if (t>c) return lerpKey(follow[cut],settle[cut],ramp(c,1,t));
        const float q = (t-b)/(c-b);
        return lerpKey(end[cut],follow[cut],q*(2.f-q));
    }
    const float x = (t-a)/(b-a), sweep = .55f*x+.45f*smooth(x);
    Key k = sweep<.5f ? lerpKey(wind[cut],mid[cut],smooth(2*sweep))
                      : lerpKey(mid[cut],end[cut],smooth(2*sweep-1));
    k.yaw = mix(wind[cut].yaw,end[cut].yaw,sweep);
    k.chest = mix(wind[cut].chest,end[cut].chest,sweep) + 9*std::sin(x*.5f*tau)*(cut==1?-1.f:1.f);
    k.hips = mix(wind[cut].hips,end[cut].hips,sweep) + 11*std::sin(x*.5f*tau)*(cut==1?-1.f:1.f);
    return k;
}


// Move the centre of mass from the loaded leg to the striking leg, then
// recover into the shared guard. Circuit accents vanish at both seams.
// They never retime the sweep, change its angle or move a planted foot.
Key strikeKey(const Player& p, float t, float& power) {
    const int cut=std::clamp(p.combo,0,2);
    const bool turn=cut==2;
    const float sign=cut==1 ? -1.f : 1.f;
    Key k=swordKey(cut,t,power);
    const float coil=pulse(0,.144f,turn?.21f:.173f,turn?.391f:.33f,t);
    const float push=turn ? pulse(.21f,.43f,.56f,.81f,t) : pulse(.163f,.364f,.47f,.741f,t);
    const float settle=turn ? pulse(.7f,.868f,.9f,1,t) : pulse(.43f,.627f,.698f,1,t);
    k.drive = -.077f*coil + (turn?.042f:.092f)*push;
    k.shift = sign*(.067f*coil - (turn?.026f:.077f)*push);
    k.bank = sign*(.087f*coil-.103f*push);
    if (turn) {
        k.crouch += .088f*settle;
        // Start the landing rotation in the air. The shoulders follow the
        // pelvis only after contact so the elbows stay behind the edge.
        k.hips = mix(k.hips,rest.hips+360,ramp(.595f,.922f,t));
        k.chest += 27*pulse(.69f,.805f,.843f,1,t);
    }
    switch (p.element) {
        case Element::Arc:
            // Fold the grip close under the chin, then snap the elbows back.
            k.extension -= .104f*coil+.066f*settle;
            k.height += .037f*coil+.026f*settle;
            k.chest -= sign*(13*coil+6*settle);
            k.roll += sign*(18*coil-11*settle);
            k.crouch += .037f*coil-.027f*settle;
            break;
        case Element::Fire:
            // Shoulder the weight high and drive through a bent landing knee.
            k.height += .102f*coil;
            k.pitch += (cut==1 ? 4.f : 9.f)*coil;
            k.bank += sign*(.064f*coil-.057f*settle);
            k.drive += .021f*push+.052f*settle;
            k.lean += 3*push+4*settle;
            k.crouch += .054f*push+.061f*settle;
            break;
        case Element::Corruption:
            // Counterwind the belt and shoulders. The torso keeps turning
            // after the blade has left the sector and pulls the cloth along.
            k.hips += sign*(9*coil-8*settle);
            k.chest += sign*(10*coil+15*settle);
            k.roll -= sign*(21*coil+23*settle);
            k.bank -= sign*(.113f*coil-.114f*settle);
            k.lateral += sign*(.044f*coil+.056f*settle);
            break;
    }
    return k;
}

Key actionKey(const Player& p, float t, float run, float gait, float& power) {
    switch (p.action) {
        case Action::Attack: return strikeKey(p,t,power);
        case Action::Dash: {
            constexpr Key low{-133,-7,14,-42,-12, .245f,-.302f,-.304f,52,.278f,1.01f};
            constexpr Key skid{-114,-11,23,-36,-18,.322f,-.298f,-.169f,36,.265f,-.58f};
            power = .56f*pulse(0,.12f,.52f,.94f,t);
            if (t<.14f) return lerpKey(rest,low,ramp(0,.14f,t));
            // A recovery-cancelled slide can land in a partially released
            // guard. Forecast its weight at touchdown from the grace clock.
            const float grace=std::max(0.f,p.chain-(1-t)*p.duration);
            const float hold=p.combo==2 ? 0.f : ramp(0,.285f,grace);
            const float brake=mix(.69f,.34f,hold);
            if (t<brake) return lerpKey(low,skid,ramp(.14f,brake,t));
            const Key landing=lerpKey(rest,p.combo==0 ? guardA : guardB,hold);
            return lerpKey(skid,landing,ramp(brake,1,t));
        }
        case Action::Cast: {
            constexpr Key overhead{-8,82,90,-11,-20,.336f,.317f,-.053f,-13,.025f,-.14f};
            constexpr Key slam{0,-16,90,1,9,.465f,-.232f,.01f,37,.305f,1.f};
            constexpr Key recoil{13,-13,73,11,13,.391f,-.271f,.038f,28,.215f,.92f};
            power = pulse(.025f,.284f,.49f,.93f,t);
            if (t<.262f) return lerpKey(rest,overhead,ramp(0,.262f,t));
            if (t<.39f) return lerpKey(overhead,slam,ramp(.262f,.39f,t));
            if (t<.57f) return lerpKey(slam,recoil,ramp(.39f,.57f,t));
            return lerpKey(recoil,rest,ramp(.57f,1,t));
        }
        case Action::Down: return {-56,-25,68,-22,-11,.269f,-.189f,-.085f,41,.504f,.69f};
        case Action::Run:
        case Action::Idle:
            break;
    }

    Key jog{-103,-5,48,-32,-8,.293f,-.29f,-.182f,23,.059f,0};
    jog.chest += 6*std::sin(gait);
    jog.height += .046f*std::cos(2*gait);
    jog.pitch += 3*std::cos(gait);
    const Key ground = lerpKey(rest,jog,run);
    if (p.chain>0 && (p.combo==0 || p.combo==1)) {
        return lerpKey(ground,p.combo==0 ? guardA : guardB,ramp(0,.285f,p.chain));
    }
    return ground;
}

struct Rig {
    Frame hips, chest, head;
    std::array<Frame,2> boots;
    std::array<V,2> knees, elbows, shoulders, joints;
    BladePose blade;
    float run{}, wind{}, gait{};
    V trail{};
};

// Position the grounded ankle on a straight path at negative root speed.
// A Hermite return stroke matches velocity at toe-off and heel-strike.
struct Step { float travel, height, roll; };
Step runningStep(float cycle) {
    const float t = cycle - std::floor(cycle);
    constexpr float stride = 3.2f, contact = .30f;
    constexpr float extent = .5f*stride*contact;
    if (t<contact) return {extent-stride*t,0,0};
    const float q = (t-contact)/(1.f-contact), h = std::sin(q*.5f*tau);
    const float travel = mix(-extent,extent,smooth(q)) - stride*(1-contact)*q*(1-q)*(1-2*q);
    return {travel,.353f*h*h*(1.34f-.68f*q),h*(1.22f-1.66f*q)};
}

V hinge(V a, V b, V hint, float len1, float len2) {
    const V link = b-a;
    const float d = std::max(.0001f,Vector3Length(link));
    const V axis = link/d;
    const float dist = (len1*len1-len2*len2+d*d)*.5f/d;
    const float radial = std::sqrt(std::max(0.f,len1*len1-dist*dist));
    const V pole = unit(project(hint,axis),unit(cross(axis,up),V{1,0,0}));
    return a + axis*dist + pole*radial;
}

// Compute a point on the *actual* attack ray, compensating for the offset
// between the hilt, the leaning torso and the centre used by hit detection.
V swordDirection(V grip, V root, V aim, float tipDistance, float pitch) {
    const V r = rightOf(aim);
    const float dy = std::max(.10f-grip.y,tipDistance*std::sin(pitch));
    const float planeSq = std::max(.0f,tipDistance*tipDistance-dy*dy);
    const float side = std::clamp(dp(root-grip,r),-.945f*std::sqrt(planeSq),.945f*std::sqrt(planeSq));
    return (aim*std::sqrt(std::max(0.f,planeSq-side*side))+r*side+up*dy)/tipDistance;
}

void gripAndBlade(Rig& rig, const Key& k, V origin, const Player& p, float extension) {
    const Frame& c = rig.chest;
    V grip = c.p + c.f*k.extension + up*k.height + c.r*k.lateral;
    const V target = direction(p.yaw+k.yaw*radians);
    const float len = 2.55f + std::max(.0f,p.reach-3.3f);
    const float pitch = k.pitch*radians;
    // The last section of the weapon is plasma. Grow it to the exact
    // gameplay radius while the sweep is live, including the Longwave boon.
    const auto shaft = [&](V centre) {
        const V fixed = swordDirection(centre,origin,target,len,pitch)*len;
        if (extension<=0) return fixed;
        const V extended = target*p.reach - planar(centre-origin) + up*fixed.y;
        return mix(fixed,extended,extension);
    };
    rig.shoulders = {c.at(-.233f,0,0),c.at(.233f,0,0)};
    // Leading left hand and trailing right hand are one rigid fixture.
    // Constrain its centre to the intersection of the two reach spheres.
    for (int i=0;i<3;i++) {
        const V d = unit(shaft(grip));
        for (int side=0;side<2;side++) {
            const V toGrip = grip + d*(side ? -gripHalf : gripHalf) - rig.shoulders[side];
            constexpr float reach = upperArm + forearm - .008f;
            if (dp(toGrip,toGrip) > reach*reach) grip += unit(toGrip)*reach - toGrip;
        }
    }
    const V axis = unit(shaft(grip));
    const V right = unit(cross(axis,up),rightOf(target));
    const V edge = right*std::cos(k.roll*radians) - cross(right,axis)*std::sin(k.roll*radians);
    rig.blade.base = grip+axis*guardOffset;
    rig.blade.tip = grip+shaft(grip);
    rig.blade.edge = edge;
    rig.blade.leftHand = grip+axis*gripHalf;
    rig.blade.rightHand = grip-axis*gripHalf;
}


// Preserve planted contacts in world space through the scripted part of a
// lunge. The travel curve is the same one used by Sim. Player steering,
// knockback and obstacle deflection still take the whole stance with them.
V strikeFoot(const Player& p, float t, float sign, V aim, V right,
             float& heel, float& tilt, float& yawAngle) {
    const bool reverse = p.combo==1;
    const Key before = reverse ? guardA : rest, after = reverse ? guardB : guardA;
    const auto contact = [&](const Key& key) {
        const V f = direction(p.yaw+key.hips*radians);
        const float spread = .193f+std::abs(key.step)*.062f;
        const float lead = .164f + key.step*(key.step<0 ? .64f : .402f);
        return (rightOf(f)*spread - f*lead)*sign;
    };
    const float travel = reverse ? .77f : .94f;
    const float dx = travel*ramp(.07f,.55f,t);
    const bool leading = reverse ? sign>0 : sign<0;
    const float lift = leading ? .037f : (reverse ? .49f : .374f);
    const float land = leading ? .363f : (reverse ? .763f : .655f);
    const float q = sat((t-lift)/(land-lift));
    const float swing = std::sin(.5f*tau*q);
    const float air = swing*swing;
    const float progress = smooth(q);
    yawAngle = p.yaw+mix(before.hips,after.hips,progress)*radians+sign*.245f;
    // Lever the rear heel up around a stationary toe. The lead boot is
    // already flat before the supporting toe can leave the floor.
    const float roll = leading ? 0 : (reverse?.58f:.927f)*pulse(reverse?.36f:.28f,lift,lift+.046f,.647f,t);
    const float sn=std::sin(roll), cs=std::cos(roll);
    const V pivot=direction(yawAngle)*(.126f*sn+.226f*(1-cs));
    heel = air*(leading ? .175f : .126f) + .226f*sn-.126f*(1-cs);
    tilt = air*(leading ? .32f-.76f*q : .32f-.4f*q) + roll;
    return mix(contact(before),contact(after)+aim*travel,progress)
          + right*(sign*air*(leading?.128f:.089f)) - aim*dx + pivot;
}


// Keep the take-off boot in the old guard until release, tuck both feet
// during the turn, then point them into the new guard before touching down.
V turnFoot(const Player& p, const Key& k, float t, float sign, V aim,
           float& heel, float& tilt, float& yawAngle) {
    const bool rear=sign>0;
    const float launch=ramp(rear?.235f:.113f,.388f,t);
    const float land=ramp(.795f,rear?.884f:.923f,t);
    const float angle=mix(mix(guardB.hips,k.hips,launch),rest.hips+360,land);
    const V f=direction(p.yaw+angle*radians);
    const float spread=mix(.193f+std::abs(guardB.step)*.062f,.193f,launch);
    const float lead=mix(mix(.164f+.64f*guardB.step,.12f,launch),.164f,land);
    const float air=launch*(1-land);
    yawAngle=p.yaw+angle*radians+sign*.245f;
    heel=air*(rear?.265f:.185f);
    tilt=2.71f*heel;
    const float dx=1.12f*ramp(.07f,.69f,t);
    return (rightOf(f)*spread-f*lead)*sign - aim*(dx*(1-launch));
}

// Interpolate the animation targets before floor constraints, grip projection
// or joint solves. Never lerp rendered geometry or the two hands separately.
struct FootTarget { V stance; float heel, tilt, yaw; };
struct Stance {
    Key key;
    V hips;
    float hipAngle, bank, run, stepLift, power, extension;
    std::array<FootTarget,2> foot;
};

Stance targets(const Player& p, float time, float t) {
    Stance s{};
    const V root{p.pos.x,0,p.pos.z}, aim = direction(p.yaw), side = rightOf(aim);
    const V velocity{p.vel.x,0,p.vel.z};
    const V travel = unit(velocity,aim);
    const float run = p.action==Action::Run ? ramp(0,4.8f,Vector3Length(velocity)) : 0.f;
    const float cycle = p.stride/3.2f;
    const bool down = p.action==Action::Down;
    s.run = run;
    const Key k = actionKey(p,t,run,cycle*tau,s.power);
    s.key=k;
    s.extension=p.action==Action::Attack ? s.power : 0.f;
    const float stepLean = std::sin((cycle-.15f)*tau);
    const float stepLift = std::cos((cycle-.15f)*2*tau);
    const float facingMove = dp(aim,travel), movingRight = dp(side,travel);
    const float hipAngle = p.yaw+k.hips*radians + run*(.15f*stepLean + .84f*movingRight*facingMove);
    s.hipAngle=hipAngle;
    const V hipForward=direction(hipAngle), hipSide=rightOf(hipForward);
    const float breath = std::sin(2.42f*time);
    float y = .928f - k.crouch - .057f*run*stepLift + breath*.009f*(1-run);
    if (p.action==Action::Attack && p.combo==2) {
        const float flight=sat((t-.235f)/(.884f-.235f));
        y += .227f*4*flight*(1-flight);
    }
    const float lead = .164f+k.step*(k.step<0 ? .64f : .402f);
    s.bank = k.bank+.063f*k.step+.039f*run*stepLean;
    s.hips=root+aim*k.drive+side*k.shift+up*y;
    s.stepLift=stepLift;
    for (int i=0;i<2;i++) {
        const float sign = i ? 1.f : -1.f;
        const Step stride = runningStep(cycle+.5f*i);
        V stance = hipSide*(sign*(.193f+std::abs(k.step)*.062f)) - hipForward*(sign*lead);
        V gait = (side*.156f-aim*(.157f*movingRight))*sign + travel*stride.travel;
        float heel = mix(0,stride.height,run), tilt = run*stride.roll;
        float bootYaw = hipAngle - .15f*run*stepLean + sign*mix(.245f,.085f,run);
        if (p.action==Action::Attack && p.combo!=2) {
            stance = strikeFoot(p,t,sign,aim,side,heel,tilt,bootYaw);
        } else if (down) {
            stance = hipSide*(sign*.19f)+hipForward*(i ? -.085f : .513f);
            if (i) { heel = .151f; tilt = .86f; }
        } else if (p.action==Action::Dash && i==1) {
            heel = .195f*std::sin(t*.5f*tau);
            tilt = .8f*std::sin(t*.5f*tau);
        } else if (p.action==Action::Attack && p.combo==2) {
            stance = turnFoot(p,k,t,sign,aim,heel,tilt,bootYaw);
        } else if (p.action==Action::Cast) {
            if (i) {
                const V plant = direction(p.yaw+rest.hips*radians);
                stance = rightOf(plant)*.193f - plant*.164f;
            } else {
                heel = .128f*(pulse(.105f,.258f,.298f,.39f,t)+pulse(.57f,.72f,.79f,1,t));
            }
        }
        s.foot[i]={mix(stance,gait,run),heel,tilt,bootYaw};
    }
    return s;
}

void handoff(Stance& goal,const Player& p,float time,float t) {
    const auto& a=p.from;
    Player prior=p;
    prior.vel=a.vel;prior.stride=a.stride;prior.phase=a.phase;prior.chain=a.chain;
    prior.action=a.action;prior.element=a.element;prior.combo=a.combo;
    Stance old=targets(prior,time,a.phase);
    // The finisher returns to guard at +360 degrees. Stay on that side of
    // the seam for a spell cancellation, even when the shoulders lag behind.
    const bool turn=a.action==Action::Attack && a.combo==2;
    if(turn){
        old.key.yaw-=360;old.key.chest-=360;old.hipAngle-=tau;
        for(auto& foot:old.foot)foot.yaw-=tau;
    }
    // Limit the speed in the middle of a large reversal while retaining
    // ease into and out of the authored motion.
    const float u=sat((t-a.begin)/(a.end-a.begin));
    const float x=mix(u,smooth(u),.18f);
    goal.key=lerpKey(old.key,goal.key,x);
    // Retire the remaining plasma on a cancelled cut without shortening
    // the blade instantly. The incoming attack envelope remains untouched.
    goal.extension=mix(old.extension,goal.extension,x);
    goal.power=std::max(goal.power,goal.extension);
    goal.hips=mix(old.hips,goal.hips,x);
    goal.hipAngle=mix(old.hipAngle,goal.hipAngle,x);
    goal.bank=mix(old.bank,goal.bank,x);
    goal.run=mix(old.run,goal.run,x);
    goal.stepLift=mix(old.stepLift,goal.stepLift,x);
    for(int i=0;i<2;++i){
        const auto& from=old.foot[i];
        auto& to=goal.foot[i];
        const float angle=mix(from.yaw,to.yaw,x);
        V offset=mix(from.stance,to.stance,x);
        if(turn){
            // When interrupting a spin the boots can face almost opposite
            // their landing direction. Carry them around, not through, the hips.
            const V f=direction(from.yaw),g=direction(to.yaw),h=direction(angle);
            offset=h*mix(dp(from.stance,f),dp(to.stance,g),x)
                + rightOf(h)*mix(dp(from.stance,rightOf(f)),dp(to.stance,rightOf(g)),x);
        }
        to={offset,mix(from.heel,to.heel,x),mix(from.tilt,to.tilt,x),angle};
    }
}

Rig pose(const Player& p, float time, float phase, bool full) {
    Rig s{};
    const float t = sat(phase<0 ? p.phase : phase);
    const V root{p.pos.x,0,p.pos.z}, aim=direction(p.yaw), side=rightOf(aim);
    const V travel=unit({p.vel.x,0,p.vel.z},aim);
    const bool down=p.action==Action::Down;
    Stance goal=targets(p,time,t);
    const bool blend=t<p.from.end && (p.action==Action::Attack || p.action==Action::Cast);
    if(blend)handoff(goal,p,time,t);
    s.gait=p.stride/3.2f*tau;
    s.run=goal.run;
    s.blade.power=goal.power;
    const Key& k=goal.key;
    const float run=goal.run,stepLift=goal.stepLift,bank=goal.bank;
    const float breath=std::sin(2.42f*time);
    s.hips=facing(planar(goal.hips),goal.hipAngle,0);
    const V hipSide=s.hips.r;
    float y=goal.hips.y;
    for (int i=0;i<2;++i){
        auto [stance,heel,tilt,bootYaw]=goal.foot[i];
        // Rock about the toe or heel without burying the sole in the floor.
        const float clearance = .126f*std::cos(tilt)+(tilt<0 ? -.118f : .226f)*std::sin(tilt);
        heel = std::max(heel,clearance-.126f);
        const V ankle = root + stance + up*(.127f+heel);
        s.boots[i] = facing(ankle,bootYaw,tilt);
    }
    if ((run>0 && run<1) || blend) {
        // Steering along a wall can reduce velocity halfway through a
        // lateral step. Keep the blended feet apart before solving the legs.
        const V delta=s.boots[1].p-s.boots[0].p;
        constexpr float clearance=.30f;
        if (dp(delta,delta)<clearance*clearance) {
            const V flat=planar(delta);
            const float need=std::sqrt(std::max(0.f,clearance*clearance-delta.y*delta.y));
            const V inset=unit(flat,side)*(.5f*(need-Vector3Length(flat)));
            s.boots[0].p-=inset;
            s.boots[1].p+=inset;
        }
    }
    // Adjust hip height before IK. A planted foot does not move to
    // compensate for reach, even between nominal 60 Hz samples.
    for (int i=0;i<2;i++) {
        const V ankle=s.boots[i].p;
        const V dx=planar(ankle-s.hips.p)-hipSide*(i ? .119f : -.119f);
        constexpr float len=thigh+shin-.004f;
        y=std::min(y,ankle.y+std::sqrt(std::max(.001f,len*len-dp(dx,dx))));
    }
    s.hips.p += up*y;
    const float flinch = sat(p.hurt*6.5f);
    const float chestYaw = p.yaw + k.chest*radians;
    const float lean = (k.lean-6*flinch)*radians + .009f*breath;
    s.chest = facing(s.hips.p,chestYaw,lean,bank);
    s.chest.p = s.chest.at(0,.563f+.006f*breath,.0f);
    gripAndBlade(s,k,root,p,goal.extension);
    if (!full) return s;

    // Periodic head counter-rotation avoids a neck snap as the spin wraps.
    const float look = chestYaw - .915f*std::sin(chestYaw-p.yaw);
    const float nod = down ? .96f : .078f+.34f*lean+.04f*run*stepLift;
    s.head = facing(s.chest.at(0,.241f,.039f),look,nod,bank*.62f);
    for (int i=0;i<2;i++) {
        const float sign = i ? 1.f : -1.f;
        s.joints[i] = s.hips.p+hipSide*(sign*.119f);
        const V ankle = s.boots[i].p;
        const V kneePole = unit(planar(s.boots[i].f)) + hipSide*(sign*.125f);
        s.knees[i] = hinge(s.joints[i],ankle,kneePole,thigh,shin);
        const V hand = i ? s.blade.rightHand : s.blade.leftHand;
        const V elbowPole = s.chest.r*(sign*.82f)-up*.84f-s.chest.f*.375f;
        s.elbows[i] = hinge(s.shoulders[i],hand,elbowPole,upperArm,forearm);
    }
    const float rush = p.action==Action::Dash ? pulse(0,.12f,.56f,1,t) : 0;
    s.wind = std::max({run*.74f,rush,s.blade.power*.86f});
    // During a sudden direction reversal keep the cloth behind the helmet.
    const V front=unit(planar(s.chest.f),aim);
    const V airflow=travel-front*std::min(0.f,dp(front,travel));
    s.trail=unit(mix(front,airflow,run*.78f+rush*.74f),aim)*-1.f;

    return s;
}


// Material values are authored in sRGB. Narrow emissive inlays expose
// articulation in the darkest rooms without turning the suit into a lamp.
constexpr Mat paint(int rgb, float glow = 0, Surface surface = Surface::Default) {
    return {Color{static_cast<unsigned char>((rgb>>16)&255),
                  static_cast<unsigned char>((rgb>>8)&255),
                  static_cast<unsigned char>(rgb&255),255},glow,surface};
}
constexpr Mat rubber = paint(0x0c111c,.04f,Surface::Cloth);
constexpr Mat suit = paint(0x202335,.085f,Surface::Cloth);
constexpr Mat fabric = paint(0x343947,.11f,Surface::Cloth);
constexpr Mat black = paint(0x141d2b,0,Surface::Metal);
constexpr Mat iron = paint(0x364152,0,Surface::Metal);
constexpr Mat knife = paint(0x8093a0,0,Surface::Metal);
constexpr Mat gold = paint(0xda8841,.025f,Surface::Metal);
constexpr Mat recess = paint(0x51423f,.06f,Surface::Metal);
constexpr Mat shadow = paint(0x757b81);
constexpr Mat ivory = paint(0xc9c3b3);
constexpr Mat chalk = paint(0xe9e0c9);
// A small area of two-tone rescue paint. Both values stay below bloom
// and ignore the colour of the nearest weapon or fire pool.
constexpr Mat signalIvory = paint(0xf6efd9,.72f,Surface::Unlit);
constexpr Mat signalInk = paint(0x172231,.42f,Surface::Unlit);
// Circuit colour belongs to the lamps and cutting edge. Keep crew identity
// on the shell, the two signal tails and the profile of the radio vanes.
struct Livery {
    Mat mark, cloth, hem, shade;
    float leftVane, rightVane, longTail, shortTail, stripe;
    bool locator{};
};

constexpr Livery kit(int colour, int light, int dark, float left, float right,
                     float main, float split, float stripe) {
    return {paint(colour,.095f),paint(colour,.285f,Surface::Cloth),
            paint(light,.311f,Surface::Cloth),paint(dark,.12f,Surface::Cloth),
            left,right,main,split,stripe};
}
constexpr Livery rescue[]{
    kit(0xff621b,0xffae31,0xa32213, 1.f,.84f,1.16f,.82f,.027f),
    kit(0x40c2fa,0x96eeff,0x155a91, .54f,1.f,1.01f,.43f,.014f),
    kit(0xff679c,0xffafad,0x8f2149, .67f,.67f,.82f,1.11f,.036f),
    kit(0xb7ed55,0xeaff91,0x577527, .93f,.51f,.88f,.88f,.019f)
};

constexpr Mat patina = paint(0x674c39,0,Surface::Metal);
constexpr Mat nickel = paint(0xaeb9ba,0,Surface::Metal);

bool ceramic(Mat m) { return m.surface==Surface::Default && m.emission==0; }
Mat tone(Mat m, float v) {
    auto scale = [v](unsigned char x) { return static_cast<unsigned char>(std::min(255.f,v*x)); };
    m.color={scale(m.color.r),scale(m.color.g),scale(m.color.b),m.color.a};
    return m;
}

// Small, irregular breaches in the enamel. The chip coordinates are tied to
// a specific part edge, so they stay put as the armour moves through space.
void wear(Geo& g, V a, V b, V centre, int index) {
    constexpr float position[]{.18f,.42f,.67f,.12f,.74f,.69f,.31f,.21f,.55f,.36f,.83f};
    const float width=Vector3Length(b-a);
    if (width<.032f || index%4==2) return;
    const V normal=unit(cross(b-a,centre-a));
    const V edge=unit(b-a);
    const V shift=normal*.00082f;
    const V p=mix(a,b,position[index%11])+shift;
    const V scratch=edge*std::min(.016f+.004f*(index%5),width*.22f);
    const V cut=(centre+shift-p);
    const V bite=unit(cut)*std::min(.004f+.0025f*(index%4),Vector3Length(cut)*.17f);
    const V nick=p+bite-scratch*.32f;
    const V lip=p+scratch*.51f;
    g.tri(p-scratch,lip,nick,index%3==0?patina:iron);
    g.tri(nick,lip,nick+bite*.47f+scratch*.6f,nickel);
    if (index%3==0) {
        const V hit=nick+bite*1.64f;
        g.tri(nick,hit-scratch*.32f,nick+scratch*.17f,recess);
        g.tri(lip,lip+scratch*.29f,lip+bite*.49f,iron);
    }
}


struct Spectrum { Mat aura, core, peak, iris; };

Spectrum energy(const Player& p, const Rig& s, float time) {
    struct Tints { int aura, core, peak, iris; };
    constexpr Tints colors[]{
        {0x373aff,0x17cfff,0xc5ffff,0x7bffe4},
        {0xd52b11,0xff5915,0xffe898,0xffce44},
        {0x6624d9,0xb44cff,0xf5ccff,0x44ffbf}
    };
    const auto& t = colors[std::min(int(p.element),2)];
    const float bright = p.action==Action::Down ? .07f :
                         .94f+.09f*std::sin(9.2f*time)+1.21f*s.blade.power;
    return {paint(t.aura,.91f*bright),paint(t.core,2.4f*bright),
            paint(t.peak,4.9f*bright),paint(t.iris,2.75f*bright)};
}

void box(Geo& g, const Frame& f, V p, float w, float h, float d, Mat m) {
    g.obox(p,f.r*(w*.5f),f.u*(h*.5f),f.f*(-d*.5f),m);
}

struct Slice {
    float h, width, depth;
    float fore{}, side{}, rake{}; // offset along local F, R and front-edge height
};

void loft(Geo& g, const Frame& f, std::initializer_list<Slice> rings, Mat m, const Mat* cuff=nullptr) {
    // Twelve-sided elliptical cross sections. A raked section lets the
    // shoulder, brow, sabaton and cowl curl over the adjoining layer.
    constexpr float c = .866025404f;
    constexpr Vector2 circle[]{
        {0,1},{.5f,c},{c,.5f},{1,0},{c,-.5f},{.5f,-c},
        {0,-1},{-.5f,-c},{-c,-.5f},{-1,0},{-c,.5f},{-.5f,c}
    };
    V prev[12], next[12];
    Mat before[12], coating[12];
    // Keep the machined edges and chips on the painted helmet and pauldrons.
    const bool glazed=ceramic(m) || m.surface==Surface::Unlit;
    const int seed=int(rings.begin()->width*1000.f)+int(rings.size());
    for (const Slice& q : rings) {
        const V centre = f.at(q.side,q.h,q.fore);
        for (int i=0;i<12;i++) {
            const auto [x,z] = circle[i];
            next[i] = centre + f.r*(q.width*x) + (f.f*q.depth+f.u*q.rake)*z;
        }
        const bool first = &q==rings.begin(), last = &q==rings.end()-1;
        const int ring=int(&q-rings.begin());
        if (glazed) {
            // A contrasting lower course wraps under the crown and grades
            // into the next bevel, keeping a dark edge in the overhead view.
            const Mat coat=cuff && ring<2 ? *cuff : m;
            for (int i=0;i<12;i++) {
                const float salt=.036f*float((i*3+ring*7+seed)%5);
                coating[i]=tone(coat,(first?.817f:1.035f)-salt);
            }
        }
        // Curve the ceramic around each cross section while retaining sharp
        // changes in slope at the machined lips and the plate boundaries.
        V normals[12];
        if (!first && glazed) {
            for (int i=0;i<12;i++) {
                const int j=(i+1)%12,k=(i+11)%12;
                normals[i]=unit(cross(next[i]-prev[i],next[j]-next[k]+prev[j]-prev[k]));
            }
        }
        for (int i=0;i<12;i++) {
            const int j = (i+1)%12;
            if (!first && glazed) {
                const auto start=g.vertices.size();
                g.quad(prev[i],next[i],next[j],prev[j],before[i],coating[i],coating[j],before[j]);
                if (g.vertices.size()==start+6) {
                    auto* v=g.vertices.data()+start;
                    v[0].normal=v[1].normal=v[3].normal=normals[i];
                    v[2].normal=v[4].normal=v[5].normal=normals[j];
                }
                if ((ring+2*i+seed)%3==0) wear(g,next[i],next[j],prev[i],seed+ring*17+i);
            } else if (!first) {
                g.quad(prev[i],next[i],next[j],prev[j],m);
            }
            if (first) g.tri(centre,next[i],next[j],m);
            if (last) g.tri(centre,next[j],next[i],m);
        }
        std::copy_n(next,12,prev);
        if (glazed) std::copy_n(coating,12,before);
    }
}

// Convex chamfered hard-surface inset. The back is optional when the inset
// lies directly against another panel.
void plate(Geo& g, const Frame& f, std::initializer_list<Vector2> profile,
           float back, float face, Mat material, float inset = .09f, bool sealed = false) {
    Vector2 centre{};
    float winding = 0;
    const int n = int(profile.size());
    const auto a = profile.begin();
    for (int i=0;i<n;i++) {
        centre.x += a[i].x; centre.y += a[i].y;
        const int j=(i+1)%n;
        winding += a[i].x*a[j].y - a[j].x*a[i].y;
    }
    centre.x/=n; centre.y/=n;
    const V c = f.at(centre.x,centre.y,face);
    auto base = [&](Vector2 v) { return f.at(v.x,v.y,back); };
    auto top = [&](Vector2 v) { return f.at(mix(v.x,centre.x,inset),mix(v.y,centre.y,inset),face); };
    const bool flip = (winding>0)==(face>back);
    for (int i=0;i<n;i++) {
        Vector2 x=a[i], y=a[(i+1)%n];
        if (flip) std::swap(x,y);
        if (ceramic(material)) {
            const Mat lower=tone(material,.647f);
            const Mat rim=tone(material,.914f+.041f*(i%4));
            g.quad(base(x),base(y),top(y),top(x),lower,lower,rim,rim);
            g.tri(c,top(x),top(y),material,rim,tone(material,.89f));
            wear(g,top(x),top(y),c,i+n*3+int(std::abs(face)*1000.f));
        } else {
            g.quad(base(x),base(y),top(y),top(x),material);
            g.tri(c,top(x),top(y),material);
        }
        if (sealed) g.tri(f.at(centre.x,centre.y,back),base(y),base(x),material);
    }
}

// Cut a constant-width bevel into both faces of a solid extrusion. The
// profile is convex and counterclockwise in the part's right/up plane.
void billet(Geo& g, const Frame& f, std::initializer_list<Vector2> profile,
            float halfDepth, float bevel, Mat face, Mat lip) {
    const Vector2* points=profile.begin();
    const int n=int(profile.size());
    const auto inward=[](Vector2 a,Vector2 b) {
        return Vector2Normalize(Vector2{a.y-b.y,b.x-a.x});
    };
    const auto rim=[&](int i) {
        const Vector2 p=points[i];
        const auto left=inward(points[(i+n-1)%n],p), right=inward(p,points[(i+1)%n]);
        const auto v=p+(left+right)*(bevel/std::max(.5f,1+Vector2DotProduct(left,right)));
        return f.at(v.x,v.y,0);
    };
    V centre{};
    for (const auto& p : profile) centre+=f.at(p.x,p.y,0);
    centre=centre/float(n);
    const V full=f.f*halfDepth, shoulder=f.f*(halfDepth-bevel);
    V a=f.at(points[n-1].x,points[n-1].y,0), u=rim(n-1);
    for (int i=0;i<n;i++) {
        const V b=f.at(points[i].x,points[i].y,0), v=rim(i);
        g.quad(a-shoulder,b-shoulder,b+shoulder,a+shoulder,face);
        for (float sign : {-1.f,1.f}) {
            const V inset=full*sign, d=shoulder*sign;
            g.quad(a+d,b+d,v+inset,u+inset,lip);
            g.tri(centre+inset,u+inset,v+inset,face);
        }
        a=b; u=v;
    }
}

// Bearing races step inward to a recessed socket. Connect adjacent rings
// directly so the hidden faces of nested cylinders cost no triangles.
void bearing(Geo& g, V p, V axis, float r, Mat bezel, Mat core) {
    constexpr Vector2 arc[]{
        {1,0},{.809017f,.587785f},{.309017f,.951057f},{-.309017f,.951057f},{-.809017f,.587785f},
        {-1,0},{-.809017f,-.587785f},{-.309017f,-.951057f},{.309017f,-.951057f},{.809017f,-.587785f}
    };
    const V right=unit(cross(axis,std::abs(axis.y)<.94f ? up : V{1,0,0}))*r;
    const V front=cross(axis,right);
    const V top=axis*r;
    V last=right;
    for (int i=1;i<=10;i++) {
        const auto [x,z]=arc[i%10];
        const V next=right*x+front*z;
        const V a=p+last,b=p+next,c=p+next*.81f+top*.09f,d=p+last*.81f+top*.09f;
        const V q=p+last*.59f+top*.09f,t=p+next*.59f+top*.09f;
        const V l=p+last*.41f+top*.028f,m=p+next*.41f+top*.028f;
        g.quad(a-top*.27f,b-top*.27f,b,a,black);
        g.quad(a,b,c,d,bezel);
        g.quad(d,c,t,q,i%5==2 ? recess : bezel);
        g.quad(q,t,m,l,black);
        g.tri(p+top*.094f,l,m,core);
        last=next;
    }
}

// A hose is a swept, tapered section. Each new ring projects the previous
// tangent frame into the bend, avoiding discontinuities as the suit turns.
void conduit(Geo& g,V a,V b,V c,V d,V across,float radius,Mat coating) {
    constexpr float h=.8660254f;
    constexpr Vector2 hex[]{{1,0},{.5f,h},{-.5f,h},{-1,0},{-.5f,-h},{.5f,-h}};
    V before[6], next[6];
    for (int j=0;j<=7;j++) {
        const float u=j/7.f, v=1-u;
        const V p=a*(v*v*v)+b*(3*u*v*v)+c*(3*u*u*v)+d*(u*u*u);
        const V tangent=unit((b-a)*(v*v)+(c-b)*(2*u*v)+(d-c)*(u*u));
        const V normal=unit(cross(tangent,across));
        across=cross(normal,tangent);
        const float r=radius*((j<2||j>5) ? 1.32f : 1.f);
        for (int i=0;i<6;i++) next[i]=p+(across*hex[i].x+normal*hex[i].y)*r;
        if (j) {
            for (int i=0;i<6;i++) {
                const int k=(i+1)%6;
                const Mat m=(j==1||j==7) ? gold : (j==2||j==6) ? black : coating;
                g.quad(before[i],next[i],next[k],before[k],m);
            }
        }
        std::copy_n(next,6,before);
    }
}


void helmet(Geo& g, const Rig& s, const Spectrum& e, const Livery& crew) {
    const Mat enamel=crew.mark;
    const Frame& h = s.head;
    const Frame& c = s.chest;
    g.tube(c.at(0,-.02f,0),h.at(0,-.04f,-.02f),.105f,.079f,rubber,10,false);

    // Dark continuous lens under the forward-projecting ceramic shell.
    loft(g,h,{{-.134f,.083f,.098f,.016f},{-.065f,.127f,.147f,.016f},
              {.041f,.141f,.173f,.004f},{.09f,.122f,.151f}},black);
    loft(g,h,{{.006f,.145f,.185f,-.006f,0,.056f},{.045f,.153f,.195f,-.009f,0,.038f},
              {.107f,.136f,.168f,-.024f,0,.019f},{.156f,.093f,.104f,-.034f},
              {.169f,.051f,.049f,-.038f}},crew.locator?signalIvory:ivory,crew.locator?&signalInk:nullptr);
    loft(g,h,{{-.007f,.148f,.186f,-.005f,0,.057f},{.017f,.155f,.197f,-.006f,0,.051f}},iron);
    loft(g,h,{{.023f,.149f,.19f,-.01f,0,.044f},{.036f,.155f,.196f,-.009f,0,.039f}},
         crew.locator?signalInk:chalk);
    // Fine ochre crest wraps from the brow to the back power socket.
    const V track[]{h.at(0,.062f,.189f),h.at(0,.086f,.193f),h.at(0,.132f,.149f),
                    h.at(0,.162f,.071f),h.at(0,.175f,.012f),h.at(0,.175f,-.087f),
                    h.at(0,.162f,-.141f),h.at(0,.091f,-.198f),h.at(0,.008f,-.211f)};
    for (size_t j=1;j<std::size(track);j++) {
        const V w=h.r*crew.stripe;
        g.quad(track[j-1]-w,track[j-1]+w,track[j]+w,track[j]-w,enamel);
        g.tube(track[j-1]+w,track[j]+w,.004f,.004f,recess,4,false);
        g.tube(track[j-1]-w,track[j]-w,.004f,.004f,recess,4,false);
    }
    box(g,h,h.at(0,.178f,-.054f),.052f,.009f,.024f,black);
    box(g,h,h.at(0,.184f,-.054f),.024f,.005f,.009f,e.core);
    for (float side : {-1.f,1.f}) {
        // Dark expansion joint and paired intakes on the pressure shell.
        const V seam[]{h.at(.097f*side,.067f,.149f),h.at(.083f*side,.124f,.111f),
                       h.at(.062f*side,.159f,.049f),h.at(.054f*side,.168f,-.066f),
                       h.at(.078f*side,.152f,-.115f),h.at(.108f*side,.091f,-.157f)};
        for (size_t j=1;j<std::size(seam);j++) {
            g.tube(seam[j-1],seam[j],.005f,.005f,iron,4,false);
        }
        for (int i=0;i<3;i++) {
            const float z=-.035f-i*.029f;
            g.tube(h.at((.079f-.003f*i)*side,.155f,z),
                   h.at((.107f-.004f*i)*side,.135f,z-.014f),.007f,.006f,
                   i==2?enamel:black,4);
        }
        // Two converging luminous blades of glass, recessed at the temples.
        const V a=h.at(.004f*side,.001f,.184f), b=h.at(.098f*side,.034f,.143f);
        const V d=h.at(.142f*side,.023f,.038f);
        g.quad(a,b,b+h.u*.019f,a+h.u*.033f,e.peak,e.core,e.core,e.peak);
        g.quad(b,d,d+h.u*.013f,b+h.u*.019f,e.core);
        g.tube(h.at(.024f*side,-.003f,.185f),h.at(.087f*side,.013f,.153f),
               .004f,.003f,e.iris,5,false);
        // Swept cheek panels frame a projecting black respirator.
        plate(g,h,{{.042f*side,-.109f},{.05f*side,-.031f},{.117f*side,.011f},
                   {.139f*side,-.016f},{.108f*side,-.088f}},.071f,.141f,shadow,.15f);
        plate(g,h,{{.057f*side,-.089f},{.062f*side,-.031f},{.117f*side,-.002f},
                   {.102f*side,-.058f}},.139f,.147f,ivory);
        g.tube(h.at(.061f*side,-.062f,.148f),h.at(.102f*side,-.032f,.148f),
               .006f,.004f,black,5);
        const V ear=h.at(.155f*side,-.025f,-.035f);
        bearing(g,ear,h.r*side,.066f,iron,e.iris);
        // Pair of swept signal fins, asymmetrical so the player can read yaw.
        const Frame fin{ear,h.f,h.u,h.r*(-1.f)};
        const float size=side<0 ? crew.leftVane : crew.rightVane;
        const float span=.279f*size, height=.055f+.125f*size;
        plate(g,fin,{{.027f,.01f},{.026f,.064f},{-span,height},
                    {-.94f*span,height-.037f},{-.67f*span,.06f}},
              .008f*side,-.017f*side,ivory,.074f,true);
        g.tube(fin.at(.008f,.064f,-.019f*side),fin.at(-span,height,-.019f*side),
               .009f,.004f,enamel,5);
        g.tube(fin.at(-.04f,.051f,-.021f*side),
               fin.at(-span*.615f,.047f+.069f*size,-.021f*side),.007f,.003f,black,4);
        for (int i=0;i<3;i++) {
            const float mark=(.085f+i*.026f)*size;
            g.tube(fin.at(-mark,mark*.51f+.027f,-.021f*side),
                   fin.at(-mark-.021f,mark*.51f+.047f,-.021f*side),.005f,.004f,iron,4);
        }
        // Twin pressure lines leave the cheek filter, clear the collar and
        // feed the chest ports. Both ends track their own moving plate.
        const V valve=c.at(.111f*side,-.115f,.187f);
        conduit(g,h.at(.091f*side,-.057f,.134f),h.at(.158f*side,-.093f,.216f),
                c.at(.201f*side,-.081f,.244f),valve,c.r,.016f,iron);
        bearing(g,valve,c.f,.043f,knife,gold);
    }
    plate(g,h,{{-.047f,-.114f},{-.064f,-.053f},{0,-.009f},{.064f,-.053f},
               {.047f,-.114f},{0,-.133f}},.091f,.185f,iron,.24f);
    for (int i=0;i<3;i++) {
        const float y=-.058f-.017f*i;
        box(g,h,h.at(0,y,.187f),.075f-.012f*i,.009f,.007f,black);
    }
    g.tube(h.at(0,-.022f,.171f),h.at(0,-.117f,.18f),.008f,.006f,knife,5);
    bearing(g,h.at(0,.019f,-.218f),h.f*-1.f,.046f,iron,e.core);
}

void cuirass(Geo& g, const Rig& s, const Spectrum& e, const Livery& crew) {
    const Mat enamel=crew.mark;
    const Frame& c=s.chest;
    const Frame& h=s.hips;
    loft(g,h,{{-.134f,.151f,.102f},{-.059f,.208f,.145f},{.124f,.16f,.111f}},suit);
    loft(g,c,{{-.54f,.174f,.123f},{-.393f,.155f,.112f},{-.24f,.203f,.135f},
              {-.115f,.261f,.162f},{-.026f,.279f,.147f},{.054f,.211f,.109f}},rubber);
    for (int i=0;i<3;i++) {
        const float y=-.428f+.067f*i;
        loft(g,c,{{y,.17f+.012f*i,.123f+.005f*i,0,0,-.017f},
                  {y+.042f,.181f+.012f*i,.134f+.005f*i,0,0,-.017f},
                  {y+.058f,.173f+.012f*i,.129f+.005f*i,0,0,-.019f}},i==1 ? iron : suit);
    }
    loft(g,c,{{-.276f,.175f,.14f,0,0,-.048f},{-.157f,.247f,.164f,.009f},
              {-.052f,.268f,.158f},{.045f,.224f,.121f,0,0,-.013f}},shadow);
    for (float side : {-1.f,1.f}) {
        plate(g,c,{{.012f*side,-.243f},{.168f*side,-.163f},{.239f*side,-.058f},
                   {.206f*side,.022f},{.131f*side,.044f},{.044f*side,-.024f}},
              .057f,.181f,ivory,.25f);
        plate(g,c,{{.024f*side,-.184f},{.051f*side,-.044f},{.149f*side,.009f},
                   {.189f*side,-.015f},{.127f*side,-.117f}},.176f,.19f,chalk);
        g.tube(c.at(.043f*side,-.215f,.161f),c.at(.176f*side,-.14f,.161f),
               .011f,.006f,gold,5);
        g.tube(c.at(.055f*side,-.282f,.149f),c.at(.174f*side,-.209f,.112f),
               .009f,.008f,black,5);
        plate(g,c,{{.11f*side,-.282f},{.196f*side,-.184f},{.231f*side,-.026f},
                   {.151f*side,.019f},{.083f*side,-.015f}},
              -.062f,-.169f,ivory,.21f);
        // Short return line from the lumbar pump to the shoulder manifold.
        const V intake=c.at(.184f*side,-.071f,-.163f);
        conduit(g,c.at(.055f*side,-.224f,-.211f),c.at(.16f*side,-.302f,-.243f),
                c.at(.224f*side,-.14f,-.202f),intake,c.f,.018f,iron);
        bearing(g,intake,c.f*-1.f,.034f,gold,black);
        for (int i=0;i<3;i++) {
            const float y = -.107f-i*.031f;
            box(g,c,c.at(.151f*side,y,-.169f),.071f-i*.008f,.014f,.013f,i==0 ? enamel : iron);
        }
    }
    plate(g,c,{{0,-.271f},{-.046f,-.174f},{-.031f,-.045f},{.031f,-.045f},{.046f,-.174f}},
          .14f,.201f,black,.15f);
    bearing(g,c.at(0,-.119f,.213f),c.f,.052f,gold,e.core);
    // The dorsal battery is a recognisable landmark from the overhead camera.
    plate(g,c,{{-.088f,-.041f},{-.09f,-.222f},{-.047f,-.338f},{.047f,-.338f},
               {.09f,-.222f},{.088f,-.041f},{0,.023f}},-.102f,-.222f,black,.16f);
    bearing(g,c.at(0,-.123f,-.24f),c.f*-1.f,.074f,knife,e.iris);
    for (int i=0;i<3;i++)
        box(g,c,c.at(0,-.227f-.029f*i,-.222f),.081f-.014f*i,.014f,.013f,i==0?e.core:gold);
    for (float side : {-1.f,1.f}) {
        const V p=c.at(.084f*side,-.065f,-.222f);
        g.tube(p,c.at(.076f*side,-.203f,-.221f),.013f,.011f,knife,5);
        g.tube(p,c.at(.042f*side,-.028f,-.207f),.015f,.011f,enamel,5);
    }

    loft(g,h,{{.014f,.205f,.148f},{.063f,.217f,.153f},{.121f,.195f,.146f}},recess);
    loft(g,h,{{.057f,.218f,.16f},{.09f,.212f,.158f}},black);
    box(g,h,h.at(0,.069f,.16f),.125f,.081f,.043f,gold);
    box(g,h,h.at(0,.069f,.186f),.091f,.058f,.021f,iron);
    for (float side : {-1.f,1.f}) {
        for (int i=0;i<2;i++) {
            const V p=h.at(.204f*side,.035f,.047f-.115f*i);
            box(g,h,p,.072f,.131f,.092f,fabric);
            box(g,h,p+h.u*.031f,.082f,.049f,.099f,i ? black : shadow);
        }
    }
}


void arms(Geo& g, const Rig& s, const Spectrum& e, const Livery& crew) {
    const Mat enamel=crew.mark;
    const auto& b=s.blade;
    const V shaft=unit(b.tip-b.base);
    const auto& c=s.chest;
    for (int side=0;side<2;side++) {
        const float d=side ? 1.f : -1.f;
        const V hand=side ? b.rightHand : b.leftHand;
        const V out=c.r*d;
        const V shoulder=s.shoulders[side], elbow=s.elbows[side];
        const Frame arm=along(elbow,shoulder-elbow,c.f);
        const Frame brace=along(hand,elbow-hand,up+out*.64f);
        g.tube(elbow,shoulder,.074f,.107f,suit,9,false);
        loft(g,arm,{{.046f,.075f,.077f},{.087f,.095f,.087f},{.19f,.087f,.093f},
                    {.286f,.11f,.109f}},fabric);
        loft(g,arm,{{.081f,.094f,.09f},{.108f,.097f,.096f}},black);
        // Shingled shoulder plates. The forward shoulder carries the larger
        // white shell, the trailing shoulder a dark counterweight.
        const Frame cap=along(shoulder,(shoulder-elbow)+c.u*.37f+out*.125f,c.f);
        const float scale=side?.875f:1.f;
        loft(g,cap,{{-.173f,.146f*scale,.151f*scale,.01f,0,-.024f},
                    {-.119f,.159f*scale,.157f*scale},{-.042f,.142f*scale,.142f*scale},
                    {.048f,.113f,.12f}},side?iron:shadow);
        loft(g,cap,{{-.114f,.166f*scale,.17f*scale,0,0,-.012f},
                    {-.073f,.172f*scale,.177f*scale},{.014f,.159f*scale,.163f*scale},
                    {.086f,.131f*scale,.137f*scale},{.13f,.081f,.08f}},
             side ? iron : crew.locator ? signalInk : ivory);
        loft(g,cap,{{-.113f,.168f*scale,.172f*scale,0,0,-.009f},
                    {-.098f,.174f*scale,.177f*scale,0,0,-.009f}},side?enamel:recess);
        loft(g,cap,{{.087f,.133f*scale,.138f*scale},{.112f,.12f*scale,.125f*scale},
                    {.139f,.064f,.074f}},crew.locator ? signalIvory : side ? ivory : chalk);
        const Frame wing{cap.p,cap.f,cap.u,cap.r*-1.f};
        if (!side) {
            // The leading pauldron breaks the contour with a swept vent
            // shroud. The top marks stay legible when viewed from above.
            plate(g,wing,{{-.227f,.038f},{-.178f,-.079f},{.097f,-.089f},
                          {.164f,.025f},{.042f,.119f},{-.136f,.132f}},
                  .077f,.164f,shadow,.21f,true);
            plate(g,wing,{{-.214f,.063f},{-.163f,-.005f},{.122f,.019f},
                          {.152f,.044f},{.033f,.138f},{-.133f,.151f}},
                  .095f,.177f,ivory,.105f,true);
            for (int i=0;i<3;i++) {
                const float z=.067f-.059f*i;
                g.tube(cap.at(-.181f,.062f,z),cap.at(-.178f,.11f,z-.058f),
                       .011f,.008f,black,5);
                g.tube(cap.at(-.169f,.126f,z-.077f),cap.at(-.086f,.141f,z-.083f),
                       .014f,.014f,i==2?enamel:iron,5);
            }
            g.tube(cap.at(-.089f,.148f,-.139f),cap.at(-.139f,.059f,-.223f),
                   .014f,.011f,enamel,5);
            g.tube(cap.at(-.138f,-.048f,-.127f),cap.at(-.171f,-.015f,-.061f),
                   .016f,.011f,e.iris,6);
        } else {
            // Replaceable friction pad, keyed into the trailing pauldron.
            plate(g,wing,{{-.16f,.02f},{-.104f,-.086f},{.063f,-.094f},
                          {.134f,.001f},{.101f,.083f},{-.088f,.112f}},
                  -.083f,-.148f,ivory,.203f,true);
            plate(g,wing,{{-.147f,.029f},{-.082f,-.064f},{.08f,-.034f},
                          {.112f,.029f},{-.069f,.093f}},-.145f,-.158f,iron,.09f);
            for (int i=0;i<3;i++) {
                const float z=.062f-.052f*i;
                g.tube(cap.at(.163f,-.022f,z),cap.at(.162f,.045f,z-.046f),
                       .011f,.009f,i==1?enamel:knife,5);
            }
        }
        // Follow the three bends in the shell. Running a straight strap
        // between its buckles would put the middle inside the pauldron.
        const auto strap=[&](float w,float depth,float y,float u) {
            return cap.at(u*w*d*scale,y,depth*(1-.268f*u)*scale+.002f);
        };
        const auto band=[&](float w,float depth,float y) {
            return std::array<V,2>{strap(w,depth,y,.146f),strap(w,depth,y,.45f)};
        };
        const std::array<V,2> web[]{
            band(.172f,.177f,-.083f),band(.172f,.177f,-.073f),
            band(.159f,.163f,.014f),band(.131f,.137f,.086f)
        };
        for (int j=1;j<4;j++)
            g.quad(web[j-1][0],web[j-1][1],web[j][1],web[j][0],enamel);
        g.tube(web[3][0],web[3][1],.01f,.01f,gold,5);
        g.tube(web[0][0],web[0][1],.012f,.012f,iron,5);
        // Distinctive double chevron on the top of the rescue shell.
        for (int i=0;i<2;i++) {
            const float z=.015f-i*.055f;
            const V mid=cap.at(0,.145f,z+.027f);
            for (float sign : {-1.f,1.f}) {
                const V end=cap.at(.057f*sign,.142f,z-.012f);
                g.quad(end,mid,mid-cap.f*.027f,end-cap.f*.027f,i?enamel:black);
            }
        }
        bearing(g,cap.at((side?.164f:.189f)*d*scale,-.019f,-.002f),cap.r*d,
                .061f,black,side?gold:e.core);
        g.sphere(elbow,.087f,black,8,5);
        bearing(g,elbow+out*.075f,out,.061f,iron,gold);
        // Power couplings taper into the wrist, leaving the fist visible.
        g.tube(hand,elbow,.059f,.077f,rubber,8,false);
        loft(g,brace,{{.076f,.064f,.073f},{.119f,.072f,.088f},{.216f,.094f,.103f},
                      {.284f,.106f,.095f,0,0,.014f},{.306f,.087f,.082f}},iron);
        loft(g,brace,{{.093f,.072f,.075f},{.119f,.077f,.093f}},gold);
        loft(g,brace,{{.199f,.097f,.104f},{.246f,.108f,.108f},{.271f,.106f,.101f}},
             side ? ivory : black);
        plate(g,brace,{{-.031f,.114f},{-.065f,.247f},{-.042f,.309f},
                       {.041f,.322f},{.068f,.245f},{.043f,.124f}},
              .068f,.118f,ivory,.146f);
        plate(g,brace,{{-.019f,.167f},{-.022f,.281f},{.017f,.295f},{.017f,.181f}},
              .113f,.123f,black);
        box(g,brace,brace.at(0,.236f,.125f),.013f,.069f,.006f,e.iris);
        // Every finger is built around the live grip axis. No independently
        // keyed sockets to drift from the weapon on a recovery or a crouch.
        const Frame palm=along(hand,shaft,hand-elbow);
        loft(g,palm,{{-.078f,.043f,.05f},{-.049f,.066f,.066f},
                     {.043f,.065f,.073f},{.073f,.048f,.053f}},rubber);
        for (int i=0;i<4;i++) {
            const float t=-.052f+.034f*i;
            plate(g,palm,{{-.047f,t-.014f},{.033f,t-.014f},{.049f,t-.006f},
                          {.036f,t+.014f},{-.042f,t+.014f}},
                  .051f,.081f,i==0?gold:(side?knife:ivory),.244f,true);
            g.tube(palm.at(.042f*d,t,.055f),palm.at(.063f*d,t,.001f),
                   .016f,.014f,iron,5);
        }
        g.tube(palm.at(-.05f*d,-.031f,-.017f),palm.at(-.041f*d,.046f,.049f),
               .024f,.022f,fabric,6);
    }
}

void legs(Geo& g, const Rig& s, const Spectrum& e, const Livery& crew) {
    const Mat enamel=crew.mark;
    for (int side=0;side<2;side++) {
        const float d=side ? 1.f : -1.f;
        const Frame& boot=s.boots[side];
        const V a=boot.p, k=s.knees[side], hip=s.joints[side];
        const Frame thighFrame=along(k,hip-k,s.hips.f);
        const Frame tibia=along(a,k-a,boot.f);
        loft(g,thighFrame,{{.01f,.081f,.094f},{.087f,.117f,.131f},
                           {.17f,.128f,.139f},{.239f,.124f,.135f},{.35f,.148f,.151f},
                           {.465f,.113f,.111f}},suit);
        loft(g,thighFrame,{{.145f,.133f,.14f},{.192f,.131f,.142f}},black);
        loft(g,thighFrame,{{.244f,.13f,.139f},{.291f,.137f,.153f}},recess);
        plate(g,thighFrame,{{-.081f,.205f},{-.073f,.322f},{-.018f,.405f},
                            {.087f,.359f},{.085f,.211f},{.035f,.172f}},
              .091f,.155f,side?fabric:iron,.16f);
        // One ceramic splinter guard sits outside each flexible thigh.
        const Frame guard{k,thighFrame.f,thighFrame.u,thighFrame.r*-1.f};
        plate(g,guard,{{-.096f,.239f},{-.082f,.39f},{.055f,.401f},
                       {.119f,.337f},{.089f,.174f},{.008f,.143f}},
              -.086f*d,-.153f*d,side?ivory:shadow,.172f,true);
        plate(g,guard,{{-.076f,.285f},{-.071f,.33f},{.093f,.287f},{.084f,.241f}},
              -.149f*d,-.157f*d,enamel,.092f);
        g.tube(guard.at(.05f,.209f,-.15f*d),guard.at(.043f,.221f,-.161f*d),
               .023f,.018f,iron,6);
        g.sphere(k,.097f,black,9,6);
        const Frame knee=along(k,tibia.u+thighFrame.u,boot.f);
        bearing(g,k+knee.r*(d*.095f),knee.r*d,.065f,knife,enamel);
        plate(g,knee,{{0,-.096f},{-.091f,-.043f},{-.103f,.041f},{-.069f,.104f},
                      {.08f,.092f},{.106f,.021f},{.075f,-.063f}},.026f,.133f,ivory,.27f);
        box(g,knee,knee.at(0,.023f,.135f),.109f,.015f,.008f,iron);
        plate(g,knee,{{-.061f,-.01f},{.059f,-.014f},{.037f,-.051f},{-.021f,-.071f}},
              .115f,.146f,shadow,.163f);
        for (float pin : {-1.f,1.f})
            g.tube(knee.at(.057f*pin,.054f,.128f),knee.at(.057f*pin,.054f,.14f),
                   .011f,.009f,iron,5);

        // Reverse-taper ceramic greaves over a flexible dark gaiter.
        loft(g,tibia,{{.002f,.073f,.08f},{.111f,.082f,.084f},{.217f,.102f,.108f,-.017f},
                      {.321f,.114f,.122f,-.025f},{.401f,.095f,.093f},{.46f,.079f,.077f}},iron);
        loft(g,tibia,{{.072f,.087f,.099f},{.098f,.089f,.096f}},recess);
        loft(g,tibia,{{.216f,.107f,.112f,-.017f},{.288f,.118f,.126f,-.022f},
                      {.341f,.111f,.124f,-.017f}},side?fabric:shadow);
        plate(g,tibia,{{0,.039f},{-.079f,.143f},{-.103f,.331f},{-.042f,.387f},
                       {.09f,.347f},{.073f,.129f}},
              .048f,.124f,ivory,.185f);
        plate(g,tibia,{{-.023f,.124f},{-.027f,.321f},{.045f,.285f},{.025f,.158f}},
              .12f,.131f,side?iron:shadow);
        g.tube(tibia.at(.003f,.196f,.135f),tibia.at(.01f,.296f,.136f),.007f,.005f,
               side?enamel:e.core,5);

        loft(g,boot,{{-.126f,.092f,.172f,.054f},{-.102f,.1f,.185f,.054f},
                     {-.068f,.099f,.184f,.053f}},black);
        loft(g,boot,{{-.076f,.101f,.18f,.053f},{-.037f,.1f,.172f,.05f},
                     {.013f,.087f,.122f,.009f},{.106f,.082f,.096f}},suit);
        loft(g,boot,{{-.065f,.098f,.09f,.155f},{-.033f,.093f,.092f,.151f},
                     {-.003f,.078f,.057f,.129f,0,-.016f}},knife);
        box(g,boot,boot.at(0,-.045f,-.117f),.126f,.074f,.028f,iron);
        box(g,boot,boot.at(0,-.03f,-.136f),.087f,.019f,.013f,enamel);
        bearing(g,boot.at(.083f*d,.019f,-.026f),boot.r*d,.048f,iron,black);
    }
}


void cloth(Geo& g, const Rig& s, const Player& p, float time, const Livery& crew) {
    const Mat sun=crew.cloth, amber=crew.hem, wine=crew.shade;
    const Frame& c=s.chest;
    const float motion=s.wind;
    const bool down=p.action==Action::Down;
    // A stepped wrap at the neck catches both the rim and the weapon light.
    loft(g,c,{{-.066f,.148f,.157f,.009f,0,-.067f},{.023f,.197f,.195f,.009f,0,-.034f},
              {.082f,.178f,.182f,.008f},{.121f,.162f,.167f,.002f}},wine);
    const Frame collar{c.p,c.r*.984808f+c.u*.173648f,c.u*.984808f-c.r*.173648f,c.f};
    loft(g,collar,{{-.018f,.188f,.182f,.014f,0,-.047f},{.012f,.2f,.206f,.014f,0,-.033f},
                   {.069f,.19f,.199f,.011f,0,-.013f},{.087f,.174f,.181f,.009f}},sun);
    loft(g,c,{{.048f,.198f,.197f,.015f,0,-.029f},{.069f,.202f,.203f,.015f,0,-.021f},
              {.092f,.186f,.187f,.01f,0,.003f}},wine);
    loft(g,c,{{.071f,.205f,.202f,.014f,0,-.019f},{.096f,.199f,.197f,.009f,0,-.008f},
              {.112f,.171f,.178f,.008f,0,.016f}},amber);
    const Frame clasp{collar.at(-.12f,.036f,.171f),
                      collar.r*.819152f+collar.f*.573576f,collar.u,
                      collar.f*.819152f-collar.r*.573576f};
    box(g,clasp,clasp.p,.053f,.069f,.024f,gold);
    box(g,clasp,clasp.at(0,0,.015f),.029f,.042f,.009f,black);

    const float spin=p.action==Action::Attack ? s.blade.power*(p.combo==1 ? 1.f : -1.f) : 0.f;
    const V transverse=rightOf(s.trail);
    const float wake=p.action==Action::Attack && p.element==Element::Corruption
                   ? pulse(.05f,.307f,.713f,1,p.phase) : 0;
    for (int tail=0;tail<2;tail++) {
        const float sign=tail ? -1.f : 1.f;
        const float length=(tail ? crew.shortTail : crew.longTail)*(1+.51f*motion+.229f*wake);
        const V anchor=c.at(-.084f*sign,.086f,-.139f);
        const float phase=time*(3.2f+tail*.74f)+1.8f*tail;
        V previous[5]{}, next[5]{};
        for (int i=0;i<=17;i++) {
            const float t=i/17.f, angle=phase-t*(6.3f+motion*3.f);
            const float sway=.17f*sign+.082f*std::sin(angle)+.135f*std::sin(phase*.49f);
            const float wave=wake*t*std::sin(11*p.phase-7.2f*t+1.7f*tail);
            const float lift=std::sin(t*3.141593f)*(.146f+motion*.16f)+.137f*wave;
            const float lateral=(.46f*sign+spin*.66f*t+sway)*t+.194f*wave;
            const float drop=(down?.355f:.844f)*(1-.81f*motion)*(tail?.82f:1.f);
            const V mid=anchor+s.trail*(t*length*(.736f+.238f*motion))
                    +transverse*lateral+up*(lift-drop*t+(.055f+.086f*motion)*t*std::sin(angle));
            const float twist=.83f*std::sin(angle*.61f)+sign*.29f+.93f*wave;
            const V width=(transverse*std::cos(twist)+up*std::sin(twist))
                         *((tail?.065f:.102f)*(1-.22f*t+.089f*std::sin(angle)));
            for (int j=0;j<5;j++) {
                constexpr float fray[5]{.192f,.009f,.086f,.035f,.139f};
                const float across=(j-2)*.5f;
                const float tear=(j==0||j==4) && i>7 ? .095f*((7*i+3*j+tail)%4) : 0;
                V v=mid+width*(across*(1-tear))+up*(j%2 ? -.018f : .008f);
                if (i==17) v+=s.trail*fray[j];
                if (i==16 && j==1) v-=s.trail*.047f;
                v.y=std::max(v.y,.037f);
                next[j]=v;
                if (i && j) {
                    const Mat border=tail?sun:amber;
                    const Mat centre=tail?wine:sun;
                    Mat dye=j==4 ? border : (j==1 ? wine : centre);
                    if (i==12 || (i==14 && !tail)) dye=tail?amber:ivory;
                    if (i==17) dye=j==1?wine:centre;
                    const Mat fold=i<12 && j==2 ? wine : dye;
                    if (i==17 && (j==1||j==3))
                        g.tri(previous[j-1],next[j-1],previous[j],fold,fold,dye);
                    else if (i==17)
                        g.tri(previous[j-1],next[j],previous[j],fold,dye,dye);
                    else
                        g.quad(previous[j-1],next[j-1],next[j],previous[j],fold,fold,dye,dye);
                }
            }
            std::copy_n(next,5,previous);
        }
    }
    // Split, panelled dust coat. Individual panels follow the running stride
    // instead of cutting straight through the thighs.
    const Frame& h=s.hips;
    for (float side : {-1.f,1.f}) {
        const V root=h.at(.116f*side,.05f,-.111f);
        V a{}, b{}, k{};
        for (int i=0;i<=7;i++) {
            const float t=i/7.f;
            const float curl=.04f*std::sin(time*5.3f-6.8f*t+side*.81f);
            const float drive=.122f*s.run*side*std::sin(s.gait);
            const V tip=root+h.r*(side*t*(.11f+motion*.119f))
                    -h.f*(t*(.152f+.26f*motion+drive)+t*t*curl)
                    -up*(t*(down?.246f:.515f)*(1-.3f*motion)) + s.trail*(.146f*motion*t);
            const V left=tip+h.r*(side*(.083f+.057f*t))+h.f*(.141f+curl);
            const V right=tip-h.r*(side*(.134f+.018f*t))+up*(.063f*t);
            if (i) {
                g.quad(a,b,tip,left,i==6 ? gold : fabric);
                g.quad(b,k,right,tip,i==6 ? recess : suit);
            }
            a=left; b=tip; k=right;
        }
    }
}


// A salvage harpoon fed by a caged accumulator. Two swept sections leave a
// real bite between the heel and the return hook. Only the plasma at the
// point extends on contact. The hook stays fixed in the grip frame.
void leechEdge(Geo& g,const Frame& blade,const BladePose& pose,const Spectrum& e,const Livery& crew) {
    const auto pt=[&](float x,float y,float z=0) { return blade.at(x,y,z); };
    const Mat enamel=crew.mark;
    billet(g,blade,{{-.31f,.079f},{-.155f,-.056f},{.117f,-.062f},{.336f,.018f},
                     {.177f,.171f},{-.209f,.191f}},.084f,.017f,black,knife);
    billet(g,blade,{{-.216f,.169f},{-.172f,.052f},{.11f,.096f},{.157f,.273f},
                     {-.064f,.369f},{-.186f,.324f}},.078f,.013f,iron,patina);

    // Each cross section has a metal shoulder, a recessed fuller and a
    // double bevel. Zero depth pins the final section to the sampled tip.
    struct Rib { float y,back,front,depth; bool inset{}; };
    const auto shell=[&](std::initializer_list<Rib> ribs,bool hook) {
        const auto edge=hook ? e.core : e.peak;
        const auto lip=hook ? nickel : knife;
        for (auto it=ribs.begin()+1;it!=ribs.end();++it) {
            const auto a=it[-1], b=*it;
            for (float s : {-1.f,1.f}) {
                const auto section=[&](Rib r) {
                    const float dz=r.depth*s;
                    const auto on=[&](float t,float z) {
                        return r.depth ? pt(mix(r.back,r.front,t),r.y,z*dz) : pose.tip;
                    };
                    return std::array<V,6>{on(0,0),on(.08f,.81f),on(.39f,1),
                                            on(.68f,.73f),on(.87f,.59f),on(1,0)};
                };
                const auto u=section(a),v=section(b);
                // Short ports keep the spine readable edge-on in recovery.
                const auto rim=a.inset ? e.core : lip;
                g.quad(u[0],u[1],v[1],v[0],rim,lip,lip,rim);
                g.quad(u[1],u[2],v[2],v[1],hook?iron:black);
                g.quad(u[2],u[3],v[3],v[2],hook?black:iron);
                g.quad(u[3],u[4],v[4],v[3],e.aura,e.core,e.core,e.aura);
                g.quad(u[4],u[5],v[5],v[4],e.core,edge,edge,e.core);
            }
        }
    };
    shell({{.098f,-.043f,.127f,.058f},{.37f,-.047f,.207f,.069f},
           {.578f,-.036f,.186f,.073f},{.86f,-.071f,.10f,.062f},
           {1.088f,-.11f,.029f,.054f},{1.286f,-.17f,.019f,.061f},
           {1.535f,-.242f,.066f,.068f},{1.744f,-.233f,.131f,.062f},
           {1.91f,-.195f,.126f,.049f},{2.076f,-.135f,.098f,.042f},
           {2.185f,-.071f,.063f,.029f},{0,0,0,0}},false);
    shell({{.847f,-.507f,-.507f,.001f},{1.041f,-.536f,-.45f,.035f,true},
           {1.253f,-.549f,-.37f,.057f,true},{1.433f,-.507f,-.279f,.073f},
           {1.579f,-.439f,-.16f,.077f,true},{1.738f,-.365f,-.144f,.066f,true},
           {1.951f,-.226f,-.109f,.053f},{2.13f,-.086f,-.059f,.009f}},true);

    // The pump collar retracts toward the hands as the edge powers up.
    const V axis=blade.u;
    const auto sleeve=[&](float y,float h,float radius,Mat m) {
        const auto p=pt(-.165f,y);
        g.tube(p,p+axis*h,radius,radius,m,10);
    };
    sleeve(.233f,.608f,.081f,e.core);
    for (float y : {.264f,.725f}) {
        sleeve(y,.114f,.121f,iron);
        sleeve(y+.028f,.03f,.13f,gold);
        sleeve(y+.076f,.022f,.127f,black);
    }
    const float collar=.592f-.158f*pose.power;
    sleeve(collar,.042f,.098f,black);
    sleeve(collar+.011f,.013f,.103f,gold);
    billet(g,blade,{{-.261f,.733f},{-.058f,.701f},{.021f,.864f},{-.131f,1.091f},
                     {-.225f,1.042f}},.071f,.012f,black,knife);
    conduit(g,pt(-.196f,.92f),pt(-.251f,1.35f),pt(-.34f,1.474f),pt(-.347f,1.59f),
            blade.f,.026f,patina);

    for (float side : {-1.f,1.f}) {
        const V out=blade.f*side;
        const auto cladding=[&](std::initializer_list<Vector2> profile,Mat m,float z) {
            plate(g,blade,profile,(z-.027f)*side,z*side,m,.098f);
        };
        cladding({{-.276f,.071f},{-.132f,-.021f},{.033f,.01f},{-.139f,.171f},
                  {-.226f,.16f}},ivory,.101f);
        cladding({{.08f,.003f},{.292f,.035f},{.167f,.144f},{.042f,.094f}},enamel,.103f);
        const auto cap=pt(-.023f,.147f,.097f*side);
        bearing(g,cap,out,.119f,iron,gold);
        bearing(g,cap+out*.024f,out,.057f,black,e.peak);

        g.tube(pt(-.233f,.302f,.077f*side),pt(-.233f,.811f,.077f*side),
               .023f,.025f,knife,5,false);
        g.tube(pt(-.091f,.302f,.077f*side),pt(-.091f,.811f,.077f*side),
               .024f,.022f,black,5,false);
        cladding({{-.044f,.356f},{.073f,.334f},{.048f,.65f},{-.019f,.791f},
                  {-.038f,.586f}},ivory,.083f);
        cladding({{-.254f,.804f},{-.097f,.728f},{-.04f,.852f},{-.129f,1.035f},
                  {-.22f,.989f}},iron,.09f);
        for (int i=0;i<3;++i) {
            const float y=.813f+i*.059f;
            g.tube(pt(-.175f,y+.031f,.093f*side),pt(-.102f,y,.092f*side),
                   .011f,.011f,i==0?enamel:knife,5,false);
        }
        cladding({{-.499f,1.099f},{-.406f,1.244f},{-.298f,1.522f},
                  {-.36f,1.586f},{-.465f,1.412f}},ivory,.079f);
        cladding({{-.368f,1.584f},{-.275f,1.469f},{-.146f,1.68f},
                  {-.16f,1.877f},{-.262f,1.836f}},iron,.084f);
        cladding({{-.277f,1.526f},{-.221f,1.588f},{-.309f,1.68f},
                  {-.339f,1.628f}},enamel,.091f);
        cladding({{-.254f,1.824f},{-.13f,1.76f},{-.066f,2.067f},
                  {-.133f,2.034f}},ivory,.067f);
        // Gold ferrules separate the return line from the valve.
        conduit(g,pt(-.058f,.915f,.059f*side),pt(-.106f,1.196f,.085f*side),
                pt(-.145f,1.405f,.083f*side),pt(-.228f,1.572f,.088f*side),
                blade.f,.014f,e.core);
        const V valve=pt(-.153f,1.673f,.091f*side);
        bearing(g,valve,out,.089f,knife,e.core);
        g.tube(pt(-.079f,1.765f,.071f*side),pt(-.023f,2.032f,.053f*side),
               .013f,.007f,gold,5);
    }
}

// Each pair of modifications uses the same mounting points. A fused tool
// keeps its first attachment and carries two raised keys on its housing.
constexpr Mat keyMetal=paint(0xffe7ac,.63f);
void twinKeys(Geo& g,V p,V across,V lengthwise,V normal) {
    for (float side : {-1.f,1.f})
        g.obox(p+across*(.048f*side),across*.021f,lengthwise*.077f,normal*.014f,keyMetal);
}

// The drive pin sits on the blunt rail. The second jaw closes toward the
// live edge on cut three. The execution blade instead carries its weight
// at the far end, with a deep undercut behind a single hooked tooth.
void cutterMod(Geo& g,const Frame& blade,const BladePose& b,const Player& p,
               const Spectrum& e,const Livery& crew) {
    const bool fork=p.mutation==Mutation::Scissor;
    if (!fork && p.mutation!=Mutation::Guillotine) return;
    const float pivot=fork?.53f:1.837f;
    const auto pin=blade.at(-.164f,pivot,0);
    const float angle=fork && p.action==Action::Attack && p.combo==2 ? .119f*b.power : 0.f;
    const float c=std::cos(angle),s=std::sin(angle);
    const Frame jaw{pin,blade.r*c-blade.u*s,blade.u*c+blade.r*s,blade.f};
    // Clear the return hook on the harpoon. Neither modification occupies
    // its open throat or changes the reach of the plasma point.
    struct Rib { Vector2 back,cut; float thick; };
    const auto forge=[&](std::initializer_list<Rib> ribs) {
        for (float side : {-1.f,1.f}) {
            std::array<V,5> last{};
            for (const auto& r : ribs) {
                const auto at=[&](float t,float height) {
                    const auto a=r.back+(r.cut-r.back)*t;
                    return jaw.at(a.x+.164f,a.y-pivot,side*height*r.thick);
                };
                const std::array<V,5> next{at(0,0),at(.13f,1),at(.61f,1),at(.84f,.57f),at(1,0)};
                if (&r==ribs.begin()) {
                    g.tri(next[0],next[1],next[2],iron);
                    g.quad(next[0],next[2],next[3],next[4],black);
                } else {
                    g.quad(last[0],next[0],next[1],last[1],knife);
                    g.quad(last[1],next[1],next[2],last[2],fork?black:iron);
                    g.quad(last[2],next[2],next[3],last[3],fork?nickel:ivory);
                    g.quad(last[3],next[3],next[4],last[4],e.core);
                }
                last=next;
            }
        }
    };
    if (fork) {
        const float spread=p.alternate?.826f:.587f;
        const float extension=Vector3Distance(b.tip,b.base);
        forge({{{-.15f,.437f},{-.10f,.566f},.05f},
               {{-.393f,.514f},{-.273f,.69f},.075f},
               {{-spread,.882f},{-spread+.154f,.942f},.062f},
               {{-spread-.031f,1.572f},{-spread+.113f,1.54f},.046f},
               {{-spread+.024f,1.99f},{-spread+.122f,1.94f},.03f},
               {{-spread+.173f,extension-.14f},{-spread+.173f,extension-.14f},0}});
    } else {
        const float hook=p.alternate?.921f:.775f;
        forge({{{-.102f,2.119f},{-.093f,1.672f},.061f},
               {{-.396f,2.115f},{-.331f,1.702f},.091f},
               {{-hook+.123f,1.965f},{-hook+.281f,1.688f},.089f},
               {{-hook+.026f,1.697f},{-hook+.182f,1.58f},.065f},
               {{-hook,1.275f},{-hook,1.275f},0}});
    }
    g.tube(pin-blade.f*.111f,pin+blade.f*.111f,.106f,.106f,black,10);
    for (float side : {-1.f,1.f}) {
        const V axis=blade.f*side;
        g.tube(pin+axis*.11f,pin+axis*.126f,.082f,.071f,crew.mark,8);
        g.tube(pin+axis*.125f,pin+axis*.13f,.041f,.04f,fork && p.pinTicks?e.iris:gold,6);
        if (p.fused) twinKeys(g,pin+axis*.133f,blade.u,blade.r,axis);
    }
}

void greatblade(Geo& g, const BladePose& b, const Spectrum& e, const Livery& crew, const Player& p) {
    const Mat enamel=crew.mark;
    const V axis=unit(b.tip-b.base);
    const Frame blade{b.base,b.edge,axis,cross(axis,b.edge)};
    const float length=Vector3Distance(b.tip,b.base);
    const auto pt=[&](float x,float y,float z=0) { return blade.at(x,y,z); };
    // Stacked ferrules and a wrapped two-hand grip.
    g.tube(pt(0,-.574f),b.base,.036f,.039f,rubber,10,false);
    for (int j=0;j<11;j++) {
        const float y=-.528f+j*.045f;
        g.tube(pt(0,y),pt(0,y+.012f),.041f,.041f,j%5 ? iron : gold,8,false);
    }
    g.tube(pt(0,-.578f),pt(0,-.508f),.072f,.063f,iron,8);
    g.tube(pt(0,-.56f),pt(0,-.541f),.074f,.071f,e.core,8);
    g.tube(pt(0,-.605f),pt(0,-.577f),.047f,.071f,gold,8);
    g.tube(pt(0,-.048f),b.base,.071f,.083f,gold,10);

    cutterMod(g,blade,b,p,e,crew);
    if (p.alternate) {
        leechEdge(g,blade,b,e,crew);
        return;
    }

    // Two solid rails with open cooling slots between the bridges. The beam
    // is fed at the heel and transfers to the bright edge across each strap.
    billet(g,blade,{{-.26f,-.019f},{-.193f,-.073f},{.181f,-.061f},{.286f,.044f},
                    {.172f,.134f},{-.211f,.128f}},.078f,.017f,black,knife);
    billet(g,blade,{{-.226f,.089f},{-.147f,.042f},{-.076f,.31f},{-.067f,1.686f},
                    {-.139f,2.194f},{-.191f,1.897f}},.063f,.014f,black,knife);
    billet(g,blade,{{.032f,.091f},{.122f,.174f},{.115f,1.583f},{.047f,1.844f},
                    {.021f,1.6f}},.041f,.011f,iron,knife);
    billet(g,blade,{{-.18f,1.748f},{.037f,1.563f},{.093f,1.788f},
                    {-.067f,2.077f},{-.133f,2.13f}},.042f,.012f,iron,knife);
    // Distinctive offset lifting eye. The hole through its centre is real.
    const auto eyeA=pt(-.212f,.054f),eyeB=pt(-.324f,.124f);
    const auto eyeC=pt(-.321f,.284f),eyeD=pt(-.219f,.353f);
    g.tube(eyeA,eyeB,.046f,.033f,iron,6);
    g.tube(eyeB,eyeC,.036f,.036f,enamel,6);
    g.tube(eyeC,eyeD,.033f,.047f,iron,6);
    for (int i=0;i<3;i++) {
        const float y=.399f+i*.494f;
        billet(g,blade,{{-.133f,y-.032f},{.075f,y+.043f},{.084f,y+.117f},
                        {-.121f,y+.061f}},.059f,.013f,iron,knife);
    }
    for (float side : {-1.f,1.f}) {
        const V outward=blade.f*side;
        plate(g,blade,{{-.219f,.122f},{-.136f,.312f},{-.123f,.845f},
                       {-.185f,.929f},{-.207f,.719f}},.056f*side,.074f*side,ivory,.062f);
        plate(g,blade,{{-.193f,.984f},{-.123f,.882f},{-.115f,1.411f},
                       {-.171f,1.496f}},.06f*side,.073f*side,shadow,.07f);
        plate(g,blade,{{-.181f,1.559f},{-.104f,1.456f},{-.089f,1.707f},
                       {-.147f,2.054f}},.059f*side,.072f*side,ivory,.069f);
        plate(g,blade,{{-.103f,.326f},{-.081f,.365f},{-.075f,1.673f},
                       {-.099f,1.718f}},.064f*side,.068f*side,e.core,.005f);
        plate(g,blade,{{-.158f,1.795f},{.02f,1.657f},{.051f,1.748f},
                       {-.114f,1.981f}},.042f*side,.055f*side,black,.099f);
        g.tube(pt(-.12f,1.84f,.063f*side),pt(.017f,1.731f,.061f*side),
               .012f,.009f,enamel,4);
        for (int i=0;i<4;i++) {
            const float y=.51f+i*.073f;
            g.tube(pt(-.131f,y,.077f*side),pt(-.193f,y+.059f,.077f*side),
                   .011f,.009f,i==0?enamel:black,4);
        }
        for (int i=0;i<3;i++) {
            const float y=.399f+i*.494f;
            g.tube(pt(-.107f,y+.008f,.072f*side),pt(.064f,y+.077f,.074f*side),
                   .012f,.009f,gold,5);
            g.tube(pt(.057f,y+.077f,.05f*side),pt(.057f,y+.077f,.078f*side),
                   .034f,.027f,black,6);
            g.tube(pt(.057f,y+.077f,.078f*side),pt(.057f,y+.077f,.085f*side),
                   .018f,.014f,e.core,5);
        }
        // The service loop joins the removable drive to its first feed.
        conduit(g,pt(-.141f,.157f,.088f*side),pt(-.244f,.229f,.142f*side),
                pt(-.135f,.359f,.151f*side),pt(-.098f,.412f,.067f*side),
                blade.f,.018f,enamel);
        const V cap=pt(-.031f,.137f,.099f*side);
        bearing(g,cap,outward,.157f,iron,e.core);
        bearing(g,cap+outward*.031f,outward,.052f,gold,e.peak);
        // Square dogs on the drive collar are keyed to the spine.
        for (int i=0;i<8;i++) {
            const float a=i*(tau/8.f);
            const V spoke=blade.r*std::cos(a)+axis*std::sin(a);
            const V tangent=cross(outward,spoke);
            g.obox(cap+spoke*.137f+outward*.009f,tangent*.025f,spoke*.024f,outward*.019f,
                   i==0||i==4 ? enamel : knife);
        }
        g.tube(pt(.186f,-.038f,.079f*side),pt(.257f,.04f,.081f*side),
               .014f,.015f,e.iris,5);
    }

    // The view down the reactor spine should still signal the selected
    // circuit when the cutting edge faces away from the camera.
    const auto rimPoint=[&](float y,float z) {
        const float x=y<1.897f ? -.226f+.035f*(y-.089f)/1.808f
                                : -.191f+.052f*(y-1.897f)/.297f;
        return pt(x-.003f,y,z);
    };
    constexpr float spineY[]{.151f,.293f,.643f,1.217f,1.681f,1.897f,2.161f};
    for (size_t i=1;i<std::size(spineY);i++) {
        const float low=spineY[i-1]+.009f, high=spineY[i]-.009f;
        g.quad(rimPoint(low,-.022f),rimPoint(high,-.022f),
               rimPoint(high,.022f),rimPoint(low,.022f),i==1?gold:e.core);
        for (float side : {-1.f,1.f}) {
            g.tube(rimPoint(low,side*.046f),rimPoint(high,side*.046f),
                   .008f,.008f,i==6 ? e.iris : knife,5,false);
        }
        if (i<6) {
            g.tube(rimPoint(high-.011f,-.061f),rimPoint(high+.015f,.061f),
                   .017f,.016f,i==3?gold:iron,5);
        }
    }
    // Diamond-section cutting edge. All strips terminate on b.tip, also
    // the sample used by the external motion trail and collision tests.
    struct Rail { float y, spine, core, edge, depth; };
    const Rail rails[]{
        {.084f,.061f,.117f,.134f,.034f},
        {.242f,.068f,.144f,.174f,.05f},
        {1.562f,.063f,.151f,.174f,.044f},
        {1.908f,-.039f,.114f,.137f,.043f},
        {2.081f,-.132f,.076f,.103f,.031f},
        {length,-.0f,0,0,0}
    };
    for (float side : {-1.f,1.f}) {
        for (size_t i=1;i<std::size(rails);i++) {
            const auto a=rails[i-1], c=rails[i];
            const V x=pt(a.spine,a.y), y=pt(a.core,a.y,a.depth*side), z=pt(a.edge,a.y);
            const V u=pt(c.spine,c.y), v=pt(c.core,c.y,c.depth*side), w=pt(c.edge,c.y);
            g.quad(x,y,v,u,e.aura,e.core,e.core,e.aura);
            g.quad(y,z,w,v,e.peak);
        }
    }
}

#include "rook.inl"
#include "sable.inl"
#include "mote.inl"

Rig diverPose(const Player& p,float seconds,float phase,bool full) {
    if(p.diver==Diver::Rook)return rookPose(p,seconds,phase,full);
    if(p.diver==Diver::Sable)return sablePose(p,seconds,phase,full);
    if(p.diver==Diver::Mote)return mote::solve(p,seconds,phase,full);
    return pose(p,seconds,phase,full);
}

} // namespace

BladePose heroBlade(const Player& player, float seconds, float phase) {
    return diverPose(player,seconds,phase,false).blade;
}

HeroSkeleton heroSkeleton(const Player& player, float seconds) {
    const Rig s=diverPose(player,seconds,-1,true);
    HeroSkeleton joints{s.shoulders,s.elbows,s.joints,s.knees,{},{},{},s.head.p,s.head.f,s.blade};
    for (int i=0;i<2;i++) {
        joints.ankle[i]=s.boots[i].p;
        joints.toe[i]=s.boots[i].at(0,-.126f,.226f);
        joints.heel[i]=s.boots[i].at(0,-.126f,-.118f);
    }
    return joints;
}

BladePose drawHero(Geo& geometry, const Player& player, float seconds) {
    return drawHero(geometry,player,seconds,0);
}

BladePose drawHero(Geo& geometry, const Player& player, float seconds, int livery) {
    const int slot=std::clamp(livery,0,int(std::size(rescue))-1);
    Livery crew=slot==0 && player.diver==Diver::Sable ? sable::survey : rescue[slot];
    crew.locator=livery==0 && player.active && !player.showcase && player.hp>0 && player.action!=Action::Down;
    const Rig s=diverPose(player,seconds,-1,true);
    if(player.diver==Diver::Rook){
        rookDraw(geometry,s,player,seconds,crew);
        return s.blade;
    }
    if(player.diver==Diver::Sable){
        sableDraw(geometry,s,player,seconds,crew);
        return s.blade;
    }
    if(player.diver==Diver::Mote){
        mote::draw(geometry,s,player,seconds,crew);
        return s.blade;
    }
    const auto spectrum=energy(player,s,seconds);
    cuirass(geometry,s,spectrum,crew);
    legs(geometry,s,spectrum,crew);
    arms(geometry,s,spectrum,crew);
    cloth(geometry,s,player,seconds,crew);
    helmet(geometry,s,spectrum,crew);
    greatblade(geometry,s.blade,spectrum,crew,player);
    return s.blade;
}

} // namespace ml
