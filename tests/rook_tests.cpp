#include "hero.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace ml;
using V = Vector3;

[[noreturn]] void fail(const char* expression,int line) {
    std::fprintf(stderr,"rook_tests.cpp(%d) %s\n",line,expression);
    std::exit(1);
}
#define CHECK(x) do { if(!(x))fail(#x,__LINE__); } while(false)

constexpr float eps=.00012f;
float dot3(V a,V b){return Vector3DotProduct(a,b);}
bool same(V a,V b){return Vector3Distance(a,b)<eps;}
bool near(float a,float b){return std::abs(a-b)<eps;}
bool finite(V v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
float smooth(float t){t=std::clamp(t,0.f,1.f);return t*t*(3-2*t);}
float clearance(V x,V a,V b) {
    const V ab=b-a;
    return Vector3Distance(x,a+ab*std::clamp(dot3(ab,x-a)/dot3(ab,ab),0.f,1.f));
}

Player rookPlayer(Action action,int combo=0) {
    Player p{};
    p.active=true;p.diver=Diver::Rook;p.reach=diverReach(p.diver);
    p.action=action;p.combo=combo;
    p.yaw=-1.23f;p.pos={81.328f,78.372f};
    return p;
}
void sameHammer(const BladePose& a,const BladePose& b) {
    CHECK(same(a.base,b.base)&&same(a.tip,b.tip)&&same(a.edge,b.edge));
    CHECK(same(a.leftHand,b.leftHand)&&same(a.rightHand,b.rightHand));
    CHECK(near(a.power,b.power));
}

// The contact normal belongs to the die, not the shaft. Reconstruct the
// moving trunnion from the same public attachment data used by trails.
void checkRig(const Player& p,const HeroSkeleton& s,float time) {
    const auto& b=s.blade;
    sameHammer(b,heroBlade(p,time));
    auto swapped=p;swapped.alternate=!p.alternate;
    sameHammer(b,heroBlade(swapped,time));
    const V axis=Vector3Normalize(b.leftHand-b.rightHand);
    CHECK(near(dot3(axis,b.edge),0)&&near(Vector3Length(b.edge),1));
    CHECK(same(b.base,b.leftHand+axis*.123f));
    const float stroke=dot3(b.tip-b.base,b.edge);
    const V centre=b.tip-b.edge*stroke;
    CHECK(stroke>.38f&&stroke<1.f);
    CHECK(dot3(centre-b.base,axis)>.55f);
    CHECK(Vector3Length(Vector3CrossProduct(axis,centre-b.base))<.00035f);
    CHECK(near(Vector3Length(s.look),1));
    CHECK(finite(b.tip)&&b.tip.y>0&&b.power>=0&&b.power<=1);
    const V stop=b.rightHand-axis*.167f;
    CHECK(clearance(s.head,stop,centre)>.28f);
    for(int i=0;i<2;i++){
        const auto hand=i?b.rightHand:b.leftHand;
        CHECK(near(Vector3Distance(s.shoulder[i],s.elbow[i]),.402f));
        CHECK(near(Vector3Distance(s.elbow[i],hand),.413f));
        CHECK(near(Vector3Distance(s.hip[i],s.knee[i]),.485f));
        CHECK(near(Vector3Distance(s.knee[i],s.ankle[i]),.481f));
        CHECK(s.toe[i].y>=0&&s.heel[i].y>=0);
        CHECK(clearance(s.knee[i],stop,centre)>.22f);
    }
}
void checkCombat() {
    for(Action action:{Action::Attack,Action::Cast})for(int combo=0;combo<(action==Action::Cast?1:2);combo++)
    for(Element element:{Element::Arc,Element::Fire,Element::Corruption})
    for(float angle:{-3.13f,.35f,2.68f})for(float extra:{0.f,.9f}) {
        auto p=rookPlayer(action,combo);p.yaw=angle;p.reach+=extra;p.element=element;
        const auto start=p.pos;
        const bool power=action==Action::Cast,sweep=!power&&combo==0;
        const float hit=power?diverCastPhase(p.diver):diverAttackPhase(p.diver,combo);
        const float end=power?hit:diverAttackEnd(p.diver,combo);
        const V f{std::cos(angle),0,std::sin(angle)};
        const float travel=power?0.f:sweep?.74f:.58f;
        HeroSkeleton old{},first{},last{};
        p.phase=1;p.pos=start+dir(angle)*travel;
        last=heroSkeleton(p,.84f);
        for(int n=0;n<=400;n++){
            p.phase=n/400.f;
            const float t=p.phase;
            const float time=.3f+t*.54f;
            p.pos=start+dir(angle)*(travel*smooth((t-.07f)/(end-.07f)));
            const auto s=heroSkeleton(p,time);const auto& b=s.blade;
            const V reach=b.tip-V{p.pos.x,0,p.pos.z};
            checkRig(p,s,time);
            if(n==0)first=s;
            else {
                CHECK(Vector3Distance(b.tip,old.blade.tip)<.19f);
                CHECK(Vector3Distance(b.edge,old.blade.edge)<.14f);
                for(int i=0;i<2;i++){
                    CHECK(Vector3Distance(old.elbow[i],s.elbow[i])<.06f);
                    CHECK(Vector3Distance(old.knee[i],s.knee[i])<.065f);
                }
            }
            if(sweep && t>=hit && t<=end){
                const float x=(t-hit)/(end-hit);
                const float yaw=angle+(-96+200*(.55f*x+.45f*smooth(x)))*DEG2RAD;
                CHECK(same(V{reach.x,0,reach.z},V{std::cos(yaw),0,std::sin(yaw)}*p.reach));
                CHECK(dot3(b.edge,V{-std::sin(yaw),0,std::cos(yaw)})>.73f);
                CHECK(b.power>.999f);
            } else if(!sweep && t>=hit && t<=hit+.14f) {
                CHECK(same(reach,f*2.05f+V{0,.012f,0}));
                CHECK(same(b.edge,V{0,-1,0}));
                CHECK(b.power>.999f);
            }
            // Forward travel from the rules must not drag the supporting
            // toe. On the two-hit chain the load alternates between feet.
            if(power)CHECK(same(s.toe[1],first.toe[1]));
            else {
                if(t<(sweep?.438f:.363f))CHECK(same(s.toe[combo],first.toe[combo]));
                if(t>(sweep?.431f:.352f))CHECK(same(s.toe[1-combo],last.toe[1-combo]));
            }
            old=s;
        }
    }
}

void checkContinuity() {
    auto p=rookPlayer(Action::Attack);p.phase=1;
    for(int combo=0;combo<2;combo++) {
        p.combo=combo;
        auto next=p;next.combo=1-combo;next.phase=0;
        auto rest=p;rest.action=Action::Idle;rest.chain=.34f;rest.phase=0;
        const auto s=heroSkeleton(p,.43f);
        for(const auto& other:{next,rest}) {
            const auto r=heroSkeleton(other,.43f);
            sameHammer(s.blade,r.blade);
            CHECK(same(s.head,r.head));
            for(int i=0;i<2;i++){
                CHECK(same(s.toe[i],r.toe[i]));
                CHECK(same(s.elbow[i],r.elbow[i]));
            }
        }
    }
    for(int heading=0;heading<8;heading++)for(int i=0;i<=150;i++){
        p=rookPlayer(Action::Run);p.stride=3.2f*i/150;p.vel=dir(p.yaw+heading*PI/4)*diverWalk(p.diver);
        const float time=p.stride+.373f;
        checkRig(p,heroSkeleton(p,time),time);
    }
    for(auto act:{Action::Dash,Action::Down,Action::Idle})for(int i=0;i<=150;i++){
        p=rookPlayer(act);p.phase=i/150.f;
        if(act==Action::Idle)p.chain=.34f*p.phase;
        checkRig(p,heroSkeleton(p,.36f),.36f);
    }
}

void checkInterrupt() {
    // A buffered power can interrupt the sweep on the first recovery
    // frame. The operator draws in the shaft before changing shoulders.
    auto old=rookPlayer(Action::Attack);
    old.reach+=.9f;
    old.phase=diverAttackEnd(old.diver,0);
    auto current=old;
    current.action=Action::Cast;
    current.from={old.vel,old.stride,old.phase,0,0,.145f,old.action,old.element,old.combo};
    auto prior=heroSkeleton(old,1.f);
    for(int i=0;i<=80;i++) {
        current.phase=current.from.end*i/80;
        const auto s=heroSkeleton(current,1.f);
        checkRig(current,s,1.f);
        if(i==0)sameHammer(prior.blade,s.blade);
        if(i==40) {
            CHECK(s.blade.tip.y>1.5f);
            CHECK(Vector3Distance(s.blade.base,s.blade.tip)<2.25f);
        }
        CHECK(Vector3Distance(s.blade.tip,prior.blade.tip)<.149f);
        prior=s;
    }
    current.from={};
    sameHammer(prior.blade,heroBlade(current,1.f));
}

void checkShowcase(bool alternate) {
    auto p=rookPlayer(Action::Idle);p.showcase=true;p.alternate=alternate;
    Geo g;g.reserve(60000);
    for(int i=0;i<=50;i++) {
        p.yaw=i*PI/16;p.charge=std::uint8_t(i%4);
        const float time=i*.267f;
        const auto s=heroSkeleton(p,time);
        const auto& b=s.blade;
        checkRig(p,s,time);
        CHECK(same(b.edge,V{0,-1,0})&&near(b.tip.y,.012f));
        CHECK(Vector3Distance(b.leftHand,b.rightHand)>.57f);
        CHECK(Vector3Distance(s.ankle[0],s.ankle[1])>.78f);
        g.clear();
        sameHammer(b,drawHero(g,p,time,i%4));
        for(const auto& v:g.vertices) CHECK(finite(v.pos)&&v.pos.y>=-.0001f);
    }
}
constexpr std::array<unsigned,4> crewPaint{0xff621b,0x40c2fa,0xff679c,0xb7ed55};

// All four players can pick the same circuit. The markings must still
// identify the wearer, and Pressure must light both ends of the suit.
void checkSignals(bool alternate) {
    auto p=rookPlayer(Action::Idle);p.alternate=alternate;
    Geo g;g.reserve(60000);
    for(int crew=0;crew<4;crew++) {
        float tankEnergy=0,toolEnergy=0;
        for(int level=0;level<=3;level++) {
            p.charge=std::uint8_t(level);
            g.clear();
            const auto b=drawHero(g,p,1.4f,crew);
            float tanks=0,tool=0;
            int marked=0;
            for(const auto& v:g.vertices) {
                const unsigned rgb=(unsigned(v.color.r)<<16)|(unsigned(v.color.g)<<8)|v.color.b;
                if(rgb==crewPaint[crew])++marked;
                if(Vector3Distance(v.pos,b.tip)<1.32f)tool+=v.emission;
                else tanks+=v.emission;
            }
            CHECK(marked>30);
            CHECK(tanks>tankEnergy&&tool>toolEnergy);
            tankEnergy=tanks;toolEnergy=tool;
        }
    }
}
void checkMesh(bool alternate) {
    Geo g;g.reserve(60000);
    for(auto act:{Action::Idle,Action::Run,Action::Dash,Action::Attack,Action::Cast,Action::Down})
    for(int i=0;i<=36;i++){
        auto p=rookPlayer(act,i%2);p.phase=i/36.f;p.charge=std::uint8_t(i%4);
        p.alternate=alternate;
        p.element=Element(i%3);
        p.stride=3.2f*p.phase;
        if(act==Action::Run)p.vel=dir(p.yaw+.9f)*diverWalk(p.diver);
        const float time=.89f+p.phase;
        g.clear();
        const auto b=drawHero(g,p,time,i%4);
        sameHammer(b,heroBlade(p,time));
        CHECK(!g.vertices.empty()&&g.vertices.size()%3==0);
        // A centre vertex on the working surface must coincide with the
        // exact attachment used by damage sparks and the ground impact.
        bool hasDie=false;
        for(const auto& v:g.vertices){
            CHECK(finite(v.pos)&&finite(v.normal)&&v.pos.y>=-.0001f);
            CHECK(std::isfinite(v.emission)&&v.emission>=0);
            if(same(v.pos,b.tip))hasDie=true;
        }
        CHECK(hasDie);
    }
}

// A physical change of head must survive a circuit swap. Count only the
// head so the suit, grip and shaft cannot satisfy a missing lamp check.
void checkKiln() {
    constexpr unsigned circuit[]{0x17cfff,0xff5915,0xb44cff};
    constexpr unsigned pressure[]{0x7bffe4,0xffce44,0x44ffbf};
    Geo g;g.reserve(60000);
    for(int crew=0;crew<4;++crew)for(int element=0;element<3;++element) {
        auto p=rookPlayer(Action::Idle);
        p.element=Element(element);p.showcase=true;
        int previous=-1;
        // Start with the Piston hammer as a silhouette reference.
        for(int level=-1;level<=3;++level) {
            p.alternate=level>=0;
            p.charge=std::uint8_t(std::max(0,level));
            g.clear();
            const auto b=drawHero(g,p,.7f,crew);
            const V axis=Vector3Normalize(b.leftHand-b.rightHand);
            const float stroke=dot3(b.tip-b.base,b.edge);
            const V trunnion=b.tip-b.edge*stroke;
            int vents=0,lit=0,marked=0,edge=0;
            float crest=0;
            for(const auto& v:g.vertices) {
                const V d=v.pos-trunnion;
                if(std::abs(dot3(d,axis))>.41f)continue;
                CHECK(dot3(d,b.edge)<=stroke+eps);
                crest=std::max(crest,-dot3(d,b.edge));
                const unsigned rgb=(unsigned(v.color.r)<<16)|(unsigned(v.color.g)<<8)|v.color.b;
                if(rgb==crewPaint[crew])++marked;
                if(v.emission<1.f)continue;
                if(rgb==pressure[element])++lit;
                if(rgb==circuit[element] && dot3(d,b.edge)>stroke-.16f)++edge;
                if(rgb==0xff830e)++vents;
            }
            if(!p.alternate) {
                CHECK(crest<.55f && !vents);
                continue;
            }
            CHECK(crest>.61f && vents>0 && marked>0 && edge>0);
            CHECK(lit>previous);
            previous=lit;
        }
    }
}
} // namespace

int main() {
    checkCombat();
    checkContinuity();
    checkInterrupt();
    for(bool alternate:{false,true}) {
        checkShowcase(alternate);
        checkSignals(alternate);
        checkMesh(alternate);
    }
    checkKiln();
    std::puts("Rook press and Kiln contacts, stance, gait, signals and mesh passed");
}
