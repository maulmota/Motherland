#include "hero.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace ml;
using V=Vector3;

void require(bool ok,const char* reason) {
    if(!ok){
        std::fprintf(stderr,"Sable regression: %s\n",reason);
        std::exit(EXIT_FAILURE);
    }
}
bool near(V a,V b) { return Vector3Distance(a,b)<.0001f; }
bool finite(V a) { return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z); }
void lengthOf(V a,V b,float expected) {
    require(std::abs(Vector3Distance(a,b)-expected)<.0001f,"rig or gun changed length");
}

void posture(const Player& p,float seconds){
    const auto sk=heroSkeleton(p,seconds);
    const auto& b=sk.blade;
    const auto fast=heroBlade(p,seconds);
    require(near(fast.tip,b.tip)&&near(fast.base,b.base)&&near(fast.edge,b.edge),
            "trail sampler diverged from rendered rig");
    const V front=Vector3Normalize(b.tip-b.base);
    const V r=Vector3CrossProduct(front,b.edge);
    lengthOf(b.tip,b.base,1.413f);
    lengthOf(b.edge,{},1.f);
    require(std::abs(Vector3DotProduct(front,b.edge))<.0001f,"rail up slipped");
    require(near(b.rightHand,b.base+r*.003f-b.edge*.137f-front*.006f),"trigger hand drift");
    require(near(b.leftHand,b.base-r*.023f-b.edge*.104f+front*.358f),"foregrip drift");
    const float gap=Vector3Distance(sk.shoulder[1],b.base-front*.31f);
    require(gap>.039f&&gap<.147f,"recoil pad outside shoulder");
    require(b.tip.y>.25f&&b.power>=0&&b.power<=1.00001f,"invalid muzzle position or power");
    for(int j=0;j<2;j++){
        lengthOf(sk.shoulder[j],sk.elbow[j],.35f);
        lengthOf(sk.elbow[j],j?b.rightHand:b.leftHand,.367f);
        lengthOf(sk.hip[j],sk.knee[j],.462f);
        lengthOf(sk.knee[j],sk.ankle[j],.458f);
        require(sk.toe[j].y>=0&&sk.heel[j].y>=0&&sk.knee[j].y>.13f,"floor contact");
    }
    require(Vector3Distance(sk.knee[0],sk.knee[1])>.2f,"knees intersect");
    require(Vector3Distance(sk.ankle[0],sk.ankle[1])>.304f,"ankles intersect");
}

void motion(Player p) {
    // The simulation controls speed and direction independently of p.yaw.
    for(Action action:{Action::Idle,Action::Run,Action::Dash,Action::Down,Action::Cast,Action::Attack}){
        p.action=action;
        for(int c=0;c<(action==Action::Attack?3:1);c++){
            p.combo=c;
            for(int i=0;i<12;i++){
                p.yaw=.49f*i-.31f;
                for(float speed:{0.f,1.72f,3.496f,6.536f,7.6f}){
                    p.vel=dir(p.yaw+i*PI/6)*speed;
                    for(int t=0;t<=64;t++){
                        p.phase=t/64.f;
                        p.stride=3.2f*p.phase;
                        posture(p,1.5f+p.phase);
                    }
                    if(action==Action::Attack||action==Action::Cast){
                        const auto t=action==Action::Cast?diverCastPhase(p.diver):
                                                         diverAttackPhase(p.diver,c);
                        const auto b=heroBlade(p,1.f,t);
                        const V aim{std::cos(p.yaw),0,std::sin(p.yaw)};
                        require(near(Vector3Normalize(b.tip-b.base),aim)&&b.power>.999f,
                                "gun misaligned at fire event");
                        const auto aligned=heroBlade(p,1.f,t+.036f);
                        require(near(Vector3Normalize(aligned.tip-aligned.base),aim),
                                "muzzle climbed during flash");
                        const auto kick=heroBlade(p,1.f,t+.176f);
                        require(kick.tip.y-kick.base.y>.08f,"missing post-shot recoil");
                    }
                }
            }
        }
    }
    // The boot in contact stays planted for the central .64 m of its stride,
    // including lateral movement while the upper body aims and fires.
    p.yaw=.45f;p.action=Action::Attack;
    for(int j=0;j<2;j++)for(int i=0;i<8;i++){
        const auto move=dir(p.yaw+i*PI/4);
        p.vel=move*6.536f;
        const auto start=p.pos;
        V toe{},heel{};
        for(int t=0;t<=32;t++){
            const float d=.02f*t;
            p.pos=start+move*d;
            p.stride=j*1.6f+d+.16f;
            p.phase=t/32.f;
            const auto s=heroSkeleton(p,2.f);
            if(!t){toe=s.toe[j];heel=s.heel[j];}
            require(near(toe,s.toe[j])&&near(heel,s.heel[j]),"planted foot skated");
        }
    }
}

void scope(Player p) {
    // The monocle sits at the right eye. Its optical axis should line up
    // with the scope during release, with room for rearward travel.
    for(int i=0;i<5;i++){
        p.showcase=i==4;
        p.action=i==4?Action::Idle:i==3?Action::Cast:Action::Attack;
        p.combo=i%3;
        p.phase=i==3?diverCastPhase(p.diver):diverAttackPhase(p.diver,p.combo);
        p.yaw=.857f;
        posture(p,.54f);
        const auto sk=heroSkeleton(p,.54f);
        const auto& b=sk.blade;
        const V f=Vector3Normalize(b.tip-b.base);
        const V right=Vector3Normalize(Vector3CrossProduct(sk.look,{0,1,0}));
        const V up=Vector3CrossProduct(right,sk.look);
        const V eye=sk.head+sk.look*.215f+right*.058f+up*.027f;
        const V delta=b.base+f*.053f+b.edge*.176f-eye;
        const float gap=Vector3DotProduct(delta,f);
        require(gap>.06f&&gap<.15f,"eyepiece clearance");
        require(Vector3Length(delta-f*gap)<.021f,"eyepiece aim");
    }
}

// Inspect the actual mesh in the moving rifle frame. A painted stripe or a
// shutter over one of the apertures must not pass as a third barrel.
void scatterSockets(const Geo& g,const BladePose& b,const Player& p,float seconds) {
    const V forward=Vector3Normalize(b.tip-b.base);
    const V right=Vector3CrossProduct(forward,b.edge);
    Player marksman=p;marksman.alternate=false;
    const auto base=heroBlade(marksman,seconds);
    require(near(b.tip,base.tip)&&near(b.base,base.base)&&near(b.edge,base.edge)&&
            near(b.leftHand,base.leftHand)&&near(b.rightHand,base.rightHand),"ambush changed a shared socket");
    std::array<unsigned,3> rims{},lights{};
    std::array<bool,3> recess{};
    constexpr Color core[]{{23,207,255,255},{255,89,21,255},{180,76,255,255}};
    const auto tint=core[int(p.element)];
    for(const auto& v:g.vertices){
        const V delta=v.pos-b.tip;
        const float z=Vector3DotProduct(delta,forward);
        if(z<-.12f)continue;
        const float side=Vector3DotProduct(delta,right);
        const int lane=side<-.104f?-1:side>.104f?1:0;
        const int index=lane+1;
        const float x=side-.208f*lane;
        const float y=Vector3DotProduct(delta,b.edge)+(lane?.107f:0.f);
        const float r=std::hypot(x,y);
        const float depth=(lane?-.041f:0.f)-z;
        require(depth>=-.0001f,"scatter barrel protrudes beyond its muzzle");
        const unsigned quadrant=1u<<((x>0)+2*(y>0));
        if(depth<.001f&&r>.06f)rims[index]|=quadrant;
        if(depth<.035f){
            require(r>.04f,"scatter bore is capped");
            if(v.emission>0&&v.color.r==tint.r&&v.color.g==tint.g&&v.color.b==tint.b)
                lights[index]|=quadrant;
        }
        if(depth>.05f&&r<.003f)recess[index]=true;
    }
    for(int i=0;i<3;i++){
        require(rims[i]==15&&recess[i],"missing scatter muzzle or socket");
        require(lights[i]==15,"muzzle lost its circuit colour");
    }
}

// Look forward of the support hand. A bright lamp on the belt, or a stripe
// on the coat, cannot compensate for missing information on the weapon.
void scatterSignals(Geo& g,Player p) {
    constexpr unsigned marks[]{0xa064f4,0x40c2fa,0xff679c,0xb7ed55};
    for(int slot=0;slot<4;slot++)for(int cells=0;cells<=3;cells++){
        p.charge=static_cast<unsigned char>(cells);
        g.clear();
        const auto b=drawHero(g,p,.27f,slot);
        const V forward=Vector3Normalize(b.tip-b.base);
        const V right=Vector3CrossProduct(forward,b.edge);
        int stripes=0;
        unsigned lamps=0;
        for(const auto& v:g.vertices){
            const V delta=v.pos-b.base;
            const float z=Vector3DotProduct(delta,forward);
            if(z<.5f)continue;
            const unsigned rgb=(unsigned(v.color.r)<<16)|(unsigned(v.color.g)<<8)|v.color.b;
            if(rgb==marks[slot])++stripes;
            const float x=Vector3DotProduct(delta,right);
            const float y=Vector3DotProduct(delta,b.edge);
            if(z<.68f&&std::abs(x)<.05f&&y>.137f&&y<.15f&&v.emission>1.f)
                lamps|=1u<<(x<-.014f?0:x>.014f?2:1);
        }
        require(stripes>30,"crew marks missing from scatter housing");
        require(lamps==(1u<<cells)-1u,"incorrect scatter charge display");
    }
}

void geometry(Player p) {
    Geo g;
    g.reserve(39000);
    if(p.alternate)scatterSignals(g,p);
    float previous=0;
    for(int i=0;i<=3;i++){
        p.charge=static_cast<unsigned char>(i);
        g.clear();
        drawHero(g,p,.27f);
        float energy=0;
        for(const auto& v:g.vertices) energy+=v.emission;
        require(energy>previous,"charge cell did not light");
        previous=energy;
    }
    p.showcase=true;
    g.clear();
    const auto preview=drawHero(g,p,.27f);
    if(p.alternate)scatterSockets(g,preview,p,.27f);
    p.showcase=false;
    for(Action a:{Action::Idle,Action::Dash,Action::Attack,Action::Cast,Action::Run,Action::Down}){
        p.action=a;
        for(int i=0;i<=20;i++){
            p.phase=.05f*i;p.combo=i%3;p.stride=3.2f*p.phase;p.element=Element(i%3);
            p.vel=dir(i*.48f)*6.53f;
            g.clear();
            const auto b=drawHero(g,p,.1f*i,i%4);
            require(near(b.tip,heroBlade(p,.1f*i).tip),"rendered muzzle disagrees with effects");
            if(p.alternate)scatterSockets(g,b,p,.1f*i);
            require(!g.vertices.empty()&&g.vertices.size()<=39000,"triangle budget exceeded");
            for(const auto& v:g.vertices){
                require(finite(v.pos)&&finite(v.normal)&&std::isfinite(v.emission),"bad vertex");
                require(v.pos.y>=-.0001f,"geometry under the floor");
            }
        }
    }
    std::printf("Sable %s passed, %zu triangles\n",p.alternate?"Ambush":"Marksman",g.vertices.size()/3);
}
}
int main(){
    ml::Player p;
    p.diver=ml::Diver::Sable;p.pos={93.21f,60.11f};p.active=true;p.reach=ml::diverReach(p.diver);
    for(bool alternate:{false,true}){
        p.alternate=alternate;
        motion(p);
        scope(p);
        geometry(p);
    }
}
