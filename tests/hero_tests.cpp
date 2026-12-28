#include "hero.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace ml;
using V = Vector3;

[[noreturn]] void fail(const char* expression, int line) {
    std::fprintf(stderr,"hero_tests.cpp(%d) %s\n",line,expression);
    std::exit(1);
}
#define CHECK(x) do { if (!(x)) fail(#x,__LINE__); } while (false)

constexpr float eps = .00008f; // world-space tolerance including large level coordinates
float distance(V a,V b) { return Vector3Distance(a,b); }
bool near(float a,float b) { return std::abs(a-b)<eps; }
bool near(V a,V b) { return distance(a,b)<eps; }
bool finite(V p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); }
V flat(V p) { return {p.x,0,p.z}; }

void sameBlade(const BladePose& a,const BladePose& b) {
    CHECK(near(a.base,b.base) && near(a.tip,b.tip));
    CHECK(near(a.leftHand,b.leftHand) && near(a.rightHand,b.rightHand));
    CHECK(near(a.edge,b.edge) && near(a.power,b.power));
}

void checkRig(const Player& p,const HeroSkeleton& s,float time) {
    const auto& b=s.blade;
    sameBlade(b,heroBlade(p,time));
    CHECK(finite(b.tip) && b.tip.y>=.0999f);
    CHECK(b.power>=0 && b.power<=1);
    CHECK(distance(b.base,b.tip)>2.194f); // projected edge always clears the physical spine
    CHECK(near(Vector3Length(b.edge),1));
    CHECK(near(Vector3Length(s.look),1));
    const V axis=Vector3Normalize(b.tip-b.base);
    CHECK(near(Vector3DotProduct(axis,b.edge),0));
    CHECK(near(b.leftHand,b.base-axis*.131f));
    CHECK(near(b.rightHand,b.base-axis*.367f));
    CHECK(near(distance(b.leftHand,b.rightHand),.236f));
    for (int i=0;i<2;i++) {
        CHECK(near(distance(s.shoulder[i],s.elbow[i]),.35f));
        CHECK(near(distance(s.elbow[i],i ? b.rightHand : b.leftHand),.367f));
        CHECK(near(distance(s.hip[i],s.knee[i]),.462f));
        CHECK(near(distance(s.knee[i],s.ankle[i]),.458f));
        CHECK(s.toe[i].y>=-.0001f && s.heel[i].y>=-.0001f);
    }
}

void checkSwing() {
    struct Cut { float a,b,from,to,travel; };
    constexpr Cut cuts[]{
        {.19f,.55f,-100,95,.94f}, {.19f,.55f,108,-102,.77f}, {.22f,.69f,-166,166,1.12f}
    };
    for (Element circuit : {Element::Arc,Element::Fire,Element::Corruption})
    for (int combo=0;combo<3;combo++) {
        Player p{};
        p.active=true;
        p.action=Action::Attack;
        p.combo=combo;
        p.element=circuit;
        const auto cut=cuts[combo];
        for (float reach : {3.3f,4.2f}) for (float angle : {-3.11f,-.44f,0.f,1.91f,3.13f}) {
            p.yaw=angle;
            p.reach=reach;
            HeroSkeleton previous{};
            HeroSkeleton atStart{};
            HeroSkeleton atEnd{};
            for (int j=0;j<=400;j++) {
                const float phase=j/400.f;
                p.phase=phase;
                const float q=std::clamp((phase-.07f)/(cut.b-.07f),0.f,1.f);
                p.pos=Vec2{89.6f,76.32f}+dir(angle)*(cut.travel*q*q*(3-2*q));
                const float time=5.f+.56f*phase;
                const auto s=heroSkeleton(p,time);
                const auto& b=s.blade;
                checkRig(p,s,time);
                Player forTrail=p;
                forTrail.phase=.01f;
                sameBlade(b,heroBlade(forTrail,time,phase));
                if (j==0) atStart=s;
                if (j>0) {
                    CHECK(distance(s.look,previous.look)<.15f);
                    for (int i=0;i<2;i++) {
                        CHECK(distance(s.knee[i],previous.knee[i])<.08f);
                        CHECK(distance(s.elbow[i],previous.elbow[i])<.08f);
                    }
                }
                if (phase>=cut.a && phase<=cut.b) {
                    const float x=(phase-cut.a)/(cut.b-cut.a);
                    const float sweep=.55f*x+.45f*x*x*(3-2*x);
                    const float yawAngle=angle+(cut.from+(cut.to-cut.from)*sweep)*DEG2RAD;
                    const Vec2 tip=p.pos+dir(yawAngle)*reach;
                    CHECK(near(b.power,1));
                    CHECK(near(flat(b.tip),V{tip.x,0,tip.z}));
                }
                if (combo!=2) {
                    const int rear=combo==0 ? 1 : 0;
                    if (phase<=.28f) {
                        CHECK(near(atStart.toe[rear],s.toe[rear]));
                        CHECK(near(atStart.heel[rear],s.heel[rear]));
                    }
                    // Heel pivots around the planted toe until the other
                    // boot accepts the load. There is no airborne frame.
                    CHECK(near(std::min(s.toe[0].y,s.toe[1].y),.001f));
                    if (phase<=.37f) CHECK(near(atStart.toe[rear],s.toe[rear]));
                    if (j==146) atEnd=s;
                    if (j>=146) {
                        CHECK(near(atEnd.toe[1-rear],s.toe[1-rear]));
                        CHECK(near(atEnd.heel[1-rear],s.heel[1-rear]));
                        CHECK(near(s.heel[1-rear].y,.001f));
                    }
                    CHECK(s.hip[rear].y>.63f);
                } else {
                    if (phase<=.235f) {
                        CHECK(near(atStart.toe[1],s.toe[1]));
                        CHECK(near(atStart.heel[1],s.heel[1]));
                    }
                    if (phase>=.42f && phase<=.68f) {
                        CHECK(std::min(s.toe[0].y,s.toe[1].y)>.08f);
                    }
                    if (j==354) atEnd=s;
                    if (j>=354) {
                        CHECK(near(atEnd.toe[1],s.toe[1]));
                        CHECK(near(atEnd.heel[1],s.heel[1]));
                        CHECK(near(s.toe[1].y,.001f));
                    }
                }
                previous=s;
            }
            // The attack end, one neutral buffer frame, and the next windup
            // must agree even if all three are sampled on the same tick.
            const auto end=heroBlade(p,5.56f,1);
            Player hold=p;
            hold.action=Action::Idle; hold.chain=.34f; hold.phase=0;
            sameBlade(end,heroBlade(hold,5.56f));
            Player next=p;
            next.combo=(p.combo+1)%3;
            next.element=Element((int(circuit)+1)%3);
            next.phase=0;
            const auto start=heroSkeleton(next,5.56f);
            sameBlade(end,start.blade);
            for (int i=0;i<2;i++) {
                CHECK(near(start.toe[i],previous.toe[i]));
                CHECK(near(start.heel[i],previous.heel[i]));
                CHECK(near(start.hip[i],previous.hip[i]));
                CHECK(near(start.shoulder[i],previous.shoulder[i]));
            }
        }
    }
}

void checkWeightTransfer() {
    Player p{};
    p.action=Action::Attack;
    const auto sample=[&](Element circuit, float phase) {
        p.element=circuit;
        p.phase=phase;
        return heroSkeleton(p,0);
    };
    const auto centre=[](const auto& pair) { return (pair[0]+pair[1])*.5f; };
    const auto grip=[](const HeroSkeleton& s) {
        return (s.blade.leftHand+s.blade.rightHand)*.5f;
    };
    for (int cut=0;cut<2;cut++) {
        p.combo=cut;
        const auto arc=sample(Element::Arc,.16f);
        const auto fire=sample(Element::Fire,.16f);
        const auto impact=sample(Element::Fire,.37f);
        const auto recoil=sample(Element::Arc,.65f);
        const auto twist=sample(Element::Corruption,.65f);
        const V push=centre(impact.hip)-centre(fire.hip);
        CHECK(push.x>.16f && (cut==1 ? push.z : -push.z)>.12f);
        CHECK(impact.hip[0].y<sample(Element::Arc,.37f).hip[0].y-.04f);
        CHECK(grip(fire).y>grip(arc).y+.03f);
        CHECK(distance(flat(grip(arc)),flat(centre(arc.shoulder)))+.05f
              <distance(flat(grip(fire)),flat(centre(fire.shoulder))));
        CHECK(distance(recoil.blade.edge,twist.blade.edge)>.12f);
        CHECK(distance(recoil.shoulder[0],twist.shoulder[0])>.08f);
    }
}

void checkRun() {
    Player p{};
    p.action=Action::Run;
    p.yaw=.48f;
    for (int direction=0;direction<24;direction++) {
        const Vec2 move=dir(direction*2*PI/24.f);
        p.vel=move*6.8f;
        std::array<V,2> plantedToe{}, plantedHeel{};
        HeroSkeleton previous{};
        for (int j=0;j<=200;j++) {
            const float t=j/200.f;
            p.stride=3.2f*t;
            p.pos=Vec2{74,8}+move*p.stride;
            const float time=p.stride/6.8f;
            const auto s=heroSkeleton(p,time);
            checkRig(p,s,time);
            for (int side=0;side<2;side++) {
                if (j) CHECK(distance(previous.knee[side],s.knee[side])<.12f);
                const int contactTick=j-100*side;
                if (contactTick==0) {
                    plantedToe[side]=s.toe[side];
                    plantedHeel[side]=s.heel[side];
                }
                if (contactTick>=0 && contactTick<=60) {
                    CHECK(near(plantedToe[side],s.toe[side]));
                    CHECK(near(plantedHeel[side],s.heel[side]));
                }
            }
            previous=s;
        }
    }
}


void checkSlide() {
    // A wall can constrain the travelled distance independently of the
    // current facing, especially during the previous swing's chain window.
    Player p{};
    p.action=Action::Run;
    p.pos={103,86};
    p.yaw=-.24f;
    for (int j=0;j<7200;j++) {
        p.combo=j%3;
        p.chain=.34f*((j*17)%79)/78.f;
        p.stride=3.2f*((j*31)%149)/149.f;
        const float direction=p.yaw+2*PI*((j*83)%181)/181.f;
        p.vel=dir(direction)*(.11f+((j*43)%469)*.01f);
        const float time=j*.013f;
        const auto body=heroSkeleton(p,time);
        checkRig(p,body,time);
        CHECK(distance(body.ankle[0],body.ankle[1])>=.2999f);
    }
}

// Check the cutter in its own right/up plane. A backing plate can look
// like a channel from one direction while closing all three vents.
void checkCutter() {
    Player p{};
    p.showcase=true;
    Geo g;
    const auto blade=drawHero(g,p,0);
    const V axis=Vector3Normalize(blade.tip-blade.base);
    const auto project=[&](V point) {
        const auto delta=point-blade.base;
        return Vector2{Vector3DotProduct(delta,blade.edge),Vector3DotProduct(delta,axis)};
    };
    const auto covers=[&](Vector2 at) {
        const auto cross=[](Vector2 a,Vector2 b) { return a.x*b.y-a.y*b.x; };
        for (size_t i=0;i<g.vertices.size();i+=3) {
            const auto a=project(g.vertices[i].pos)-at;
            const auto b=project(g.vertices[i+1].pos)-at;
            const auto c=project(g.vertices[i+2].pos)-at;
            const float x=cross(a,b), y=cross(b,c), z=cross(c,a);
            if ((x>0 && y>0 && z>0) || (x<0 && y<0 && z<0)) return true;
        }
        return false;
    };
    CHECK(!covers({-.47f,1.26f}));
    for (int i=0;i<3;i++) {
        const float strap=.399f+i*.494f;
        CHECK(covers({-.021f,strap+.049f}));
        CHECK(!covers({-.021f,strap+.159f}));
        CHECK(covers({-.147f,strap+.159f}));
        CHECK(covers({.093f,strap+.159f}));
    }

    // The barbed head reaches above the cutter's rails. Look through
    // the open throat between the claw and the return line.
    p.alternate=true;
    g.clear();
    sameBlade(blade,drawHero(g,p,0));
    CHECK(covers({-.47f,1.26f}));
    CHECK(!covers({-.315f,1.19f}));
    CHECK(covers({-.06f,1.19f}));
    CHECK(covers({-.157f,.45f}));
    CHECK(!covers({.106f,1.19f}));
}

void checkRescueSuits(bool alternate) {
    constexpr Color swatches[]{{255,98,27,255},{64,194,250,255},
                                {255,103,156,255},{183,237,85,255}};
    Geo g;
    g.reserve(39000);
    Player p{};
    p.active=true;
    p.alternate=alternate;
    for (int circuit=0;circuit<3;circuit++) {
        p.action=Action::Attack;
        p.combo=circuit;
        p.element=Element(circuit);
        p.phase=.418f;
        const BladePose sampled=heroBlade(p,.77f);
        size_t triangles=0;
        for (int slot=0;slot<4;slot++) {
            g.clear();
            sameBlade(sampled,drawHero(g,p,.77f,slot));
            triangles+=g.vertices.size()/3;
            const Color mark=swatches[slot];
            int dyed=0;
            for (const auto& v : g.vertices) {
                CHECK(finite(v.pos) && finite(v.normal));
                CHECK(near(Vector3Length(v.normal),1) && v.pos.y>=-.0001f);
                if (v.color.r==mark.r && v.color.g==mark.g && v.color.b==mark.b &&
                    v.surface==uint8_t(Surface::Cloth)) ++dyed;
            }
            CHECK(dyed>100);
        }
        CHECK(triangles<=52000);
    }
}

void checkLocalPaint(bool alternate) {
    Geo g;
    g.reserve(48000);
    for (Diver diver : {Diver::Vesper,Diver::Rook,Diver::Sable}) {
        Player p{};
        p.active=true;
        p.diver=diver;
        p.reach=diverReach(diver);
        p.alternate=alternate;
        p.element=Element::Fire;
        p.yaw=2.1f;
        const auto check=[&](int slot,bool marked) {
            constexpr float time=.77f;
            const auto rig=heroSkeleton(p,time);
            g.clear();
            sameBlade(rig.blade,drawHero(g,p,time,slot));
            int ivory=0,ink=0,shoulder=0;
            for (const auto& v : g.vertices) {
                if (v.surface!=uint8_t(Surface::Unlit)) continue;
                CHECK(marked && v.emission>0 && v.emission<.89f);
                // Only the crown and shoulder shells carry the paint. A
                // bright tool, pressure gauge or scarf cannot pass for it.
                if (distance(v.pos,rig.head)<.34f) { // includes the point of Sable's hood
                    if (v.color.g>165) ++ivory;
                    if (v.color.g<50) ++ink;
                } else {
                    CHECK(std::min(distance(v.pos,rig.shoulder[0]),distance(v.pos,rig.shoulder[1]))<.45f);
                    if (v.color.g>165) ++shoulder;
                }
            }
            if (marked) CHECK(ivory>=30 && ink>=30 && shoulder>=12);
        };
        for (int slot=0;slot<4;slot++) check(slot,slot==0);
        p.active=false;
        check(0,false);
        p.active=true;
        p.showcase=true;
        check(0,false);
        p.showcase=false;
        p.action=Action::Attack;
        p.phase=diverAttackPhase(diver,0);
        check(0,true);
        p.hp=0;
        check(0,false);
        p.action=Action::Down;
        p.hp=1;
        check(0,false);
    }
}

// Sample the outline in each moving weapon frame. A livery swap or an
// extra lamp inside the stock housing cannot satisfy these checks.
void checkWeaponArt(bool alternate) {
    Geo g;
    g.reserve(48000);
    for (Diver d : {Diver::Vesper,Diver::Rook,Diver::Sable}) {
        Player p{};
        p.active=true;
        p.diver=d;
        p.reach=diverReach(d);
        p.alternate=alternate;
        p.charge=2;
        p.shield=21;
        p.pos={103,86};
        const auto primary=diverMod(d,false),secondary=diverMod(d,true);
        struct Variant { Mutation mod; bool fused; };
        const Variant tools[]{{Mutation::None,false},{primary,false},{primary,true},
                              {secondary,false},{secondary,true}};
        for (Action action : {Action::Idle,Action::Attack,Action::Cast,Action::Dash}) {
            p.action=action;
            p.combo=d==Diver::Rook?1:2;
            p.phase=action==Action::Attack?diverAttackPhase(d,p.combo):diverCastPhase(d);
            p.yaw=action==Action::Dash?-2.67f:.41f;
            p.mutation=Mutation::None;
            p.fused=false;
            const auto b=heroBlade(p,.42f);
            const V axis=Vector3Normalize(d==Diver::Rook?b.leftHand-b.rightHand:b.tip-b.base);
            const V lateral=Vector3CrossProduct(axis,b.edge);
            const V head=b.tip-b.edge*Vector3DotProduct(b.tip-b.base,b.edge);
            size_t original=0;
            for (auto [mod,fused] : tools) {
                p.mutation=mod;
                p.fused=fused;
                g.clear();
                sameBlade(b,drawHero(g,p,.42f,action==Action::Dash?2:0));
                CHECK(g.vertices.size()<=(d==Diver::Rook?48000u:39000u));
                if (p.fused) CHECK(g.vertices.size()>original);
                else original=g.vertices.size();
                int first=0,second=0;
                for (const auto& v : g.vertices) {
                    CHECK(finite(v.pos) && v.pos.y>=-.0001f && near(Vector3Length(v.normal),1));
                    CHECK(std::isfinite(v.emission) && v.emission>=0);
                    const V delta=v.pos-(d==Diver::Rook?head:b.base);
                    const float reach=Vector3DotProduct(delta,axis);
                    const float edge=Vector3DotProduct(delta,b.edge);
                    const float side=std::abs(Vector3DotProduct(delta,lateral));
                    if (d==Diver::Rook) {
                        if (std::abs(reach)<.54f && side<.39f)
                            CHECK(Vector3DotProduct(v.pos-b.tip,b.edge)<.00025f);
                    } else CHECK(Vector3DotProduct(v.pos-b.tip,axis)<.0001f);
                    if (action!=Action::Idle) continue;
                    if (d==Diver::Vesper) {
                        // Outboard scissor jaw or the low point of the beak.
                        if (reach>.84f && reach<.97f && edge<(alternate?-.65f:-.4f)) ++first;
                        if (reach>1.24f && reach<1.31f && edge<-.72f) ++second;
                    } else if (d==Diver::Rook) {
                        // Open horizontal bore or the lip of the furnace cup.
                        if (reach>.41f && edge<-.28f && side<.23f) {
                            CHECK(std::hypot(edge+.493f,side)>.11f);
                            ++first;
                        }
                        if (edge<-.71f && std::abs(reach)<.4f && side>.25f && side<.4f) ++second;
                    } else {
                        // Bowed return path or swept rear corner of the vane.
                        const float mount=alternate?.283f:.15f;
                        if (reach>.92f && side>mount+.245f) ++first;
                        if (reach>.5f && reach<.7f && side>mount+.35f) ++second;
                    }
                }
                if (action==Action::Idle) {
                    CHECK((first>0)==(mod==primary));
                    CHECK((second>0)==(mod==secondary));
                }
            }
        }
    }
}

void checkMesh(bool alternate) {
    Geo g;
    g.reserve(39000);
    Player p{};
    p.active=true;
    p.pos={105,96};
    p.alternate=alternate;
    constexpr Action actions[]{Action::Idle,Action::Run,Action::Attack,Action::Attack,
                              Action::Attack,Action::Dash,Action::Cast,Action::Down};
    for (int a=0;a<8;a++) {
        p.action=actions[a];
        p.combo=std::clamp(a-2,0,2);
        for (int i=0;i<=31;i++) {
            p.phase=i/31.f;
            p.yaw=-2.6f+6.f*p.phase;
            p.stride=p.phase*3.2f;
            p.vel=dir(1.7f*p.yaw)*6.8f;
            p.reach=i%2 ? 4.2f : 3.3f;
            p.element=Element(i%3);
            p.hurt=i%7==0 ? .12f : 0;
            const float time=.813f+p.phase*2.513f;
            const auto s=heroSkeleton(p,time);
            checkRig(p,s,time);
            g.clear();
            const BladePose drawn=drawHero(g,p,time);
            sameBlade(drawn,s.blade);
            if (alternate) {
                Player stock=p;
                stock.alternate=false;
                sameBlade(drawn,heroBlade(stock,time));
            }
            CHECK(!g.vertices.empty() && g.vertices.size()%3==0 && g.vertices.size()<=39000);
            const auto axis=Vector3Normalize(drawn.tip-drawn.base);
            bool tipPresent=false, leftPresent=false, rightPresent=false;
            float yMax=0;
            for (const auto& v : g.vertices) {
                CHECK(finite(v.pos) && finite(v.normal));
                CHECK(v.pos.y>=-.0001f);
                CHECK(near(Vector3Length(v.normal),1));
                CHECK(std::isfinite(v.emission) && v.emission>=0);
                CHECK(Vector3DotProduct(v.pos-drawn.tip,axis)<=eps);
                if (near(v.pos,drawn.tip)) tipPresent=true;
                if (near(v.pos,s.toe[0])) leftPresent=true;
                if (near(v.pos,s.toe[1])) rightPresent=true;
                yMax=std::max(yMax,v.pos.y);
            }
            CHECK(tipPresent && leftPresent && rightPresent);
            if (a==0) CHECK(yMax>1.86f && yMax<2.02f);
        }
    }
    p={};
    p.alternate=alternate;
    std::array<Color,3> core{};
    for (int i=0;i<3;i++) {
        g.clear(); p.element=Element(i);
        drawHero(g,p,.3f);
        const auto peak=std::max_element(g.vertices.begin(),g.vertices.end(),
                         [](const Vertex& a,const Vertex& b){return a.emission<b.emission;});
        CHECK(peak!=g.vertices.end() && peak->emission>=3.f);
        core[i]=peak->color;
    }
    CHECK(core[0].b>core[0].r && core[1].r>core[1].b && core[2].b>core[2].g);
}
} // namespace

int main() {
    checkSwing();
    checkWeightTransfer();
    checkRun();
    checkSlide();
    checkCutter();
    for (bool alternate : {false,true}) {
        checkRescueSuits(alternate);
        checkLocalPaint(alternate);
        checkWeaponArt(alternate);
        checkMesh(alternate);
    }
    std::puts("Hero rig, contact timing, foot planting, local paint and six weapon modifications passed.");
    return 0;
}
