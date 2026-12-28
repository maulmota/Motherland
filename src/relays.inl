#pragma once
#include "crowd.inl"
#include "hero.hpp"

namespace ml::relays {
using V=Vector3;
constexpr V up{0,1,0};
constexpr Color cyan{24,214,255,255}, ice{151,248,255,255};
constexpr Color arcWhite{255,237,172,255},porcelain{255,253,229,255};
constexpr Mat rubber({14,23,31,255},0,Surface::Cloth);
constexpr Mat iron({57,75,87,255},0,Surface::Metal);
constexpr Mat enamel({191,212,210,255},0,Surface::Metal);
constexpr Mat steel({107,142,150,255},0,Surface::Metal);
inline Mat lit(Color c,float power){return {c,power,Surface::Unlit};}
inline V at(Vec2 p,float h=0){return {p.x,h,p.z};}
inline Vec2 ground(V p){return {p.x,p.z};}
inline float ease(float t){t=std::clamp(t,0.f,1.f);return t*t*(3.f-2.f*t);}
inline float beat(float t){return .5f+.5f*std::sin(t);}
inline bool visible(const crowd::View& v,Vec2 p,float pad){
    const V d=at(p)-v.center;
    return std::abs(Vector3DotProduct(d,v.right))<v.halfX+pad &&
           std::abs(Vector3DotProduct(d,v.up))<v.halfY+pad;
}

inline float gap(Vec2 p,Vec2 a,Vec2 b){
    const auto d=b-a;
    return dist(p,a+d*std::clamp(dot(p-a,d)/std::max(1.e-6f,lengthSq(d)),0.f,1.f));
}

// Signed clearance from the same footprints as the red warning pass.
inline float danger(const State& s,Vec2 p){
    float space=3.f;
    for(int i=0;i<s.hazardCount;++i){
        const auto& h=s.hazards[i];
        if(!h.hostile)continue;
        if(h.kind==HazardKind::Beam)space=std::min(space,gap(p,h.pos,h.to)-h.radius);
        else if(h.kind==HazardKind::Shockwave)
            space=std::min(space,std::abs(dist(p,h.pos)-h.radius*h.phase)-.42f);
        else space=std::min(space,dist(p,h.pos)-h.radius);
    }
    return space;
}

// Use the same weapon samples as the suit. Each jaw folds under a nearby
// body or blade. Airborne power fades across their projected silhouettes.
struct Sight {
    const crowd::View& view;
    struct DiverMask {Vec2 pos,base,tip,boots,head,hilt,edge;};
    std::array<DiverMask,MaxPlayers> masks{};
    int count{};
    Vec2 project(V p)const{
        return {Vector3DotProduct(p,view.right),Vector3DotProduct(p,view.up)};
    }
    void sample(const State& s,float seconds){
        for(const auto& p:s.players)if(p.active){
            const auto blade=heroBlade(p,seconds);
            masks[count++]={p.pos,ground(blade.base),ground(blade.tip),project(at(p.pos)),
                project(at(p.pos,1.92f)),project(blade.base),project(blade.tip)};
        }
    }
    float clearance(const State& s,Vec2 hinge)const{
        float space=danger(s,hinge);
        for(int i=0;i<count;++i){
            const auto& m=masks[i];
            space=std::min(space,dist(hinge,m.pos)-.64f);
            space=std::min(space,gap(hinge,m.base,m.tip)-.43f);
        }
        return std::clamp((space-1.13f)*1.7f,0.f,1.f);
    }
    float transmission(V p)const{
        const Vec2 q=project(p);
        float d=1.f;
        for(int i=0;i<count;++i){
            const auto& m=masks[i];
            d=std::min(d,gap(q,m.boots,m.head)-.55f);
            d=std::min(d,gap(q,m.hilt,m.edge)-.37f);
        }
        return ease(d*2.1f);
    }
};

// Split porcelain fingers on a shared axle. The tip rotates out of its
// recess instead of shrinking. At rest every part is below the boot locator.
inline void jaw(Geo& g,V o,V along,V side,float lift,Mat strip){
    const V pin=o+side*(relayRadius+.223f)+up*.052f;
    const float angle=lift*1.27f;
    const V axis=side*std::cos(angle)+up*std::sin(angle);
    const V face=up*std::cos(angle)-side*std::sin(angle);
    const V tray=pin+side*.188f-up*.012f;
    g.quad(tray-side*.356f-along*.54f,tray+side*.356f-along*.54f,
           tray+side*.356f+along*.54f,tray-side*.356f+along*.54f,rubber);
    g.tube(pin-along*.595f,pin+along*.595f,.061f,.061f,iron,8);
    for(float sign:{-1.f,1.f}){
        const V t=along*sign;
        auto p=[&](float u,float v,float w){return pin+axis*u+t*v+face*w;};
        const V a=p(0,.049f,.041f), b=p(0,.462f,.041f);
        const V c=p(.419f,.419f,.041f), d=p(.633f,.096f,.041f);
        const V h=face*.082f;
        g.quad(a,b,c,d,iron);
        g.quad(a-h,b-h,c-h,d-h,steel);
        g.quad(a,a-h,d-h,d,rubber);
        g.quad(b,b-h,c-h,c,enamel);
        g.quad(c,c-h,d-h,d,enamel);
        g.quad(p(.133f,.25f,.046f),p(.133f,.438f,.046f),
               p(.398f,.395f,.046f),p(.474f,.275f,.046f),enamel);
        g.quad(p(.079f,.084f,.049f),p(.079f,.193f,.049f),
               p(.507f,.221f,.049f),p(.577f,.112f,.049f),strip);
        g.quad(p(.273f,.09f,-.048f),p(.273f,.419f,-.048f),
               p(.376f,.405f,-.048f),p(.376f,.097f,-.048f),strip);
        g.tube(pin+t*.465f,pin+t*.573f,.067f,.067f,steel,6,false);
        const V rail=pin+t*.533f;
        g.obox(rail+side*.16f,side*.318f,up*.045f,t*.073f,steel);
        const V cap=rail+side*.273f+up*.053f;
        g.quad(cap-side*.102f-t*.057f,cap+side*.102f-t*.057f,
               cap+side*.102f+t*.057f,cap-side*.102f+t*.057f,enamel);
    }
}

// The outside edge marks the dash radius. For beam circuits opposing
// wedges close on the receiver when its shot is correctly aligned.
inline void plate(Geo& g,V o,V along,V side,bool live,float phase,float gain,bool beam,bool lined){
    constexpr int steps=48;
    const V hub=o+up*.094f;
    const Mat track=!live?rubber:lined?lit(arcWhite,3.3f+.55f*beat(phase*2)):
                    lit(cyan,(1.52f+.52f*beat(phase))*gain);
    V a=along;
    for(int i=1;i<=steps;++i){
        const float t=i*(2.f*PI/steps);
        const V b=i==steps?along:along*std::cos(t)+side*std::sin(t);
        auto band=[&](float r0,float r1,float y,Mat m){
            const V q=o+up*y;
            g.quad(q+a*r0,q+a*r1,q+b*r1,q+b*r0,m);
        };
        g.tri(hub,hub+b*1.17f,hub+a*1.17f,rubber);
        const V lip=o+up*.099f;
        g.quad(lip+a*(relayRadius+.123f),lip+b*(relayRadius+.123f),
               o+b*(relayRadius+.17f),o+a*(relayRadius+.17f),steel);
        band(1.16f,relayRadius+.123f,.099f,iron);
        if(i%6)band(1.011f,1.139f,.102f,i%6==3?steel:iron);
        band(relayRadius-(lined?.157f:.105f),relayRadius,.115f,track);
        if((i+1)%6<3)band(relayRadius+.028f,relayRadius+.101f,.113f,live?enamel:steel);
        a=b;
    }
    auto p=[&](float f,float s){return o+along*f+side*s+up*.112f;};
    if(live&&beam){
        // The beam aims into the receiver. Keep the central slot dark and
        // leave the moving arrows exclusively on the dash version.
        const float aperture=lined?.16f:.34f+.11f*beat(phase);
        const Mat tip=lined?lit(porcelain,3.8f):lit(ice,1.32f*gain);
        for(float sign:{-1.f,1.f})for(float sideSign:{-1.f,1.f}){
            const float f=aperture*sign;
            g.quad(p(f,0),p(f+.36f*sign,sideSign*.43f),
                   p(f+.55f*sign,sideSign*.43f),p(f+.19f*sign,0),tip);
        }
        for(float sign:{-1.f,1.f})
            g.quad(p(-.053f,sign*.41f),p(.053f,sign*.41f),p(.053f,sign*.86f),p(-.053f,sign*.86f),track);
    }else if(live){
        for(int k=-1;k<=1;k++){
            const float f=.443f*k;
            const Mat lamp=lit(k==0?ice:cyan,(.69f+1.14f*beat(phase-k*1.92f))*gain);
            for(float sign:{-1.f,1.f})
                g.quad(p(f+.275f,0),p(f-.117f,.533f*sign),p(f-.322f,.533f*sign),p(f+.07f,0),lamp);
        }
    }else{
        // The open bus leaves two disconnected contacts in the empty socket.
        for(float sign:{-1.f,1.f}){
            auto q=[&](float u,float v){return p(sign*u,v);};
            g.quad(q(.347f,-.168f),q(1.15f,-.355f),q(1.15f,.355f),q(.347f,.168f),iron);
            g.quad(q(.216f,-.168f),q(.347f,-.168f),q(.347f,.168f),q(.216f,.168f),steel);
            for(float offset:{-.094f,.094f}){
                const V pin=q(.70f,offset)+up*.005f;
                g.quad(pin-along*.26f-side*.027f,pin+along*.26f-side*.027f,
                       pin+along*.26f+side*.027f,pin-along*.26f+side*.027f,rubber);
            }
        }
    }
}

// Each jaw excites a curved curtain. The two ends of the runway stay open.
// A narrow wave climbs the filaments and fades before starting again.
inline void field(Geo& glow,V o,V along,V side,float phase,float lift,Color hue){
    if(lift<.01f)return;
    const float cycle=phase/(2.f*PI)-std::floor(phase/(2.f*PI));
    auto strip=[&](float strength){
        Color c=hue;c.a=static_cast<unsigned char>(255.f*lift*strength);
        return lit(c,1.f);
    };
    const V base=o+up*.117f;
    const float r=relayRadius-.054f;
    const V wave=base+up*(.22f+cycle*1.6f);
    const float radius=r-cycle*.17f;
    const Mat fade=strip(0);
    auto edge=[&](int j){return along*std::sin(j*.097f)+side*std::cos(j*.097f);};
    auto crown=[&](V dir,int j){
        const float h=2.08f-.018f*j*j+.25f*beat(phase-j*.54f);
        return base+up*h+dir*1.11f;
    };
    V a=edge(-8),top=crown(a,-8);
    for(int i=-8;i<8;i++){
        const V b=edge(i+1),next=crown(b,i+1);
        const float w=1.f-std::abs(i+.5f)/8.f;
        const V l=base+a*r,u=base+b*r;
        const Mat root=strip((.14f+.34f*w)*(i%3==0?1.f:.52f));
        glow.quad(l,u,next,top,root,root,fade,fade);
        const Mat band=strip(.87f*std::sin(PI*cycle)*w);
        glow.quad(wave+a*radius,wave+b*radius,wave+b*radius+up*.057f,wave+a*radius+up*.057f,band);
        if(i%3==0){
            const V p=wave+a*radius;
            glow.quad(p,p+along*.033f,p+along*.024f+up*.66f,p+up*.66f,band,band,fade,fade);
        }
        a=b;top=next;
    }
}

// Join the field to the head of the live conductor. These endpoints and
// the bow match the first instant of relay_fx.inl, including the FX plane.
constexpr float socketY=.123f+2.06f, crownY=.123f+2.38f;
inline void shoulder(Geo& g,const Sight& sight,V o,V side,float power,Color hue){
    const V normal=Vector3CrossProduct(sight.view.right,sight.view.up);
    auto point=[&](float t){
        return o+side*(1.24f*(1-t*t))+up*(socketY-1.29f*(1-t)*(1-t));
    };
    V a=point(0);
    Mat ma=lit(hue,0);ma.color.a=0;
    for(int i=1;i<=6;i++){
        const float t=float(i)/6;
        const V b=point(t);
        Color c=hue;c.a=static_cast<unsigned char>(255.f*power*sight.transmission(b));
        const Mat mb=lit(c,.19f+.33f*t*t);
        const V w=Vector3Normalize(Vector3CrossProduct(b-a,normal))*.019f;
        g.quad(a-w,a+w,b+w,b-w,ma,ma,mb,mb);
        a=b;ma=mb;
    }
}

inline void junction(Geo& glow,const Sight& sight,V center,V x,V z,float phase,bool lined){
    const float power=sight.transmission(center);
    if(power<.01f)return;
    const auto alpha=static_cast<unsigned char>(power*255.f);
    const Mat core=lit(lined?Color{255,251,216,alpha}:Color{153,248,255,alpha},lined?2.f:1.08f);
    const Mat edge=lit(lined?Color{255,186,79,alpha}:Color{26,203,255,alpha},lined?.87f:.29f);
    const float r=(lined?.182f:.125f)+.019f*beat(phase);
    if(lined){
        // A slotted ceramic sight floats at the live junction, above the
        // hostile floor pass. Fade each end against the diver and blade.
        const auto& view=sight.view;
        const float reach=.386f+.032f*beat(phase*2.f);
        auto lamp=[&](V p){
            Color c=arcWhite;c.a=static_cast<unsigned char>(255.f*sight.transmission(p));
            return lit(c,1.95f);
        };
        for(float h:{-1.f,1.f})for(float w:{-1.f,1.f}){
            const V a=view.up*(h*reach),b=view.right*(w*reach);
            const V p=center+a*.91f+b*.09f,q=center+b*.91f+a*.09f;
            glow.quad(p,q,center+(q-center)*.77f,center+(p-center)*.77f,
                      lamp(p),lamp(q),lamp(q),lamp(p));
        }
    }
    const V ring[]{x*r,z*r,x*(-r),z*(-r)};
    for(int i=0;i<4;i++){
        const V a=center+ring[i],b=center+ring[(i+1)%4];
        glow.tri(a,b,center+up*.169f,core,edge,edge);
        glow.tri(b,a,center-up*.224f,edge,core,edge);
    }
}

inline void tether(Geo& glow,const Sight& sight,Vec2 p,Vec2 boss,float seconds,Color hue){
    const V start=at(p,socketY),delta=at(boss,crownY)-start;
    const float span=Vector3Length(delta);
    if(span<.4f)return;
    const float bow=std::min(1.f,.32f*span);
    const int steps=std::clamp(int(span*5),12,44);
    const auto& view=sight.view;
    const auto axis=sight.project(delta);
    const V w=Vector3Normalize(view.up*axis.x-view.right*axis.z)*.03f;
    auto point=[&](float t){return start+delta*t+up*(bow*4*t*(1-t)*(.56f-.22f*t));};
    auto charge=[&](V pos,float t){
        const float k=beat(seconds*5.1f-span*t*2.85f);
        // Leave the crown legible as the last metre enters the shell.
        const float weight=ease(((1.f-t)*span-.39f)/1.46f);
        Color c=hue;c.a=static_cast<unsigned char>(255.f*weight*sight.transmission(pos));
        return lit(c,.225f+.82f*k*k*k*k*k*k);
    };
    V a=start;
    Mat ma=charge(a,0);
    for(int i=1;i<=steps;i++){
        const float t=float(i)/steps;
        const V b=point(t);
        const Mat mb=charge(b,t);
        glow.quad(a-w,a+w,b+w,b-w,ma,ma,mb,mb);
        a=b;ma=mb;
    }
}

struct Rig {
    std::array<Vec2,2> pads{};
    using Jaws=std::array<std::array<float,2>,2>;
    Jaws extension{};
    unsigned ticks{};
    void rebuild(const Map& map){
        pads={relayPoint(map,0),relayPoint(map,1)};
        ticks=0;extension={};
    }

    // Sit in the existing 7.88 m turbine rail. Each half trips from the
    // socket out towards the seams in twelve simulation ticks. Fixtures
    // behind it lose their light at the end of the same wave.
    void court(Geo& g,const State& s,const crowd::View& view,const std::array<unsigned,2>& trip)const{
        if(!blackoutContract(s)||(!blackoutLive(s)&&s.phase!=RunPhase::Victory))return;
        const Vec2 center=(pads[0]+pads[1])*.5f;
        if(pads[0]==pads[1]||!visible(view,center,8.2f))return;
        constexpr int sections=16;
        constexpr float step=PI/sections;
        const V hub=at(center,.055f);
        for(int i=0;i<2;i++){
            const V axis=at(normalized(pads[i]-center)),tangent{-axis.z,0,axis.x};
            const bool cut=(s.grid.relays&(1u<<i))!=0;
            for(int j=0;j<sections;j++){
                const float turn=(j+.5f-sections*.5f)*step;
                const float loss=cut?ease((float(trip[i])-std::abs(j+.5f-sections*.5f)*1.3f)*.5f):0.f;
                const float pulse=cut?4.f*loss*(1.f-loss):0.f;
                const V face=axis*std::cos(turn)+tangent*std::sin(turn);
                const V edge=tangent*std::cos(turn)-axis*std::sin(turn);
                auto panel=[&](float offset,float w,float halfSpan,Mat mat){
                    const V c=hub+face*offset;
                    const V x=face*w,z=edge*halfSpan;
                    g.quad(c-x-z,c+x-z,c+x+z,c-x+z,mat);
                };
                const float glow=(1.f-loss)*(j%4==0||j%4==3?1.11f:.64f);
                panel(7.88f,.041f,.667f,loss>=1.f?iron:lit(cyan,glow));
                panel(8.023f,.033f,.402f,loss>=1.f?rubber:lit(ice,.47f*glow));
                if(pulse>0)panel(7.734f,.058f,.533f,lit(porcelain,3.33f*pulse));
            }
        }
    }

    void draw(Geo& bodies,Geo& traces,std::vector<Light>& lights,const State& s,
              const Map& map,const crowd::View& view,float seconds){
        const unsigned dt=s.grid.ticks-ticks;
        ticks=s.grid.ticks;
        if(!blackoutContract(s)||s.phase==RunPhase::Travel||s.phase==RunPhase::Choice||pads[0]==pads[1]){
            extension={};return;
        }
        const Enemy* boss=nullptr;
        if(blackoutLive(s))for(int i=0;i<s.enemyCount;++i){
            const Enemy& e=s.enemies[i];
            if(e.kind==EnemyKind::Boss&&e.hp>0&&e.action!=EnemyAction::Dead){boss=&e;break;}
        }
        if(!boss&&!s.grid.relays){extension={};return;}
        Sight sight{view};
        if(boss&&(s.grid.relays!=3||extension!=Jaws{}))sight.sample(s,seconds);
        const bool beam=beamCircuit(s);
        for(int i=0;i<2;++i){
            const bool live=boss&&!(s.grid.relays&(1u<<i));
            const Vec2 pad=pads[i];
            const bool lined=live&&relayThreatened(s,map,i);
            const Color hue=lined?arcWhite:cyan;
            if(live&&visible(view,(pad+boss->pos)*.5f,dist(pad,boss->pos)*.5f+3.2f))
                tether(traces,sight,pad,boss->pos,seconds,hue);
            if(!visible(view,pad,3.4f)){extension[i]={};continue;}
            const V o=at(pad),along=at(normalized(pad-pads[1-i])),across{-along.z,0,along.x};
            const float phase=seconds*4.83f+i*PI;
            const float gain=live ? .32f+.68f*ease(danger(s,pad)/relayRadius) : 0.f;
            plate(bodies,o,along,across,live,phase,gain,beam,lined);
            if(live)junction(traces,sight,o+up*socketY,along,across,phase,lined);
            for(int jawIndex=0;jawIndex<2;jawIndex++){
                const V side=across*(jawIndex?1.f:-1.f);
                const auto center=pad+ground(side)*(relayRadius+.34f);
                // A joining guest sees the settled pose. A moving diver can
                // push a falling jaw lower, never lift it again after a cut.
                float& open=extension[i][jawIndex];
                constexpr unsigned foldTicks=15;
                if(!boss||(!live&&dt>=foldTicks))open=0;
                else if(live)open=sight.clearance(s,center);
                else if(open>0)open=std::min(sight.clearance(s,center),
                                              std::max(0.f,open-float(dt)/foldTicks));
                const float lift=ease(open);
                jaw(bodies,o,along,side,lift,live?lit(hue,lined?2.94f:1.93f*gain):rubber);
                // Thin the near curtain where it projects over the arrows.
                if(live&&lift>.01f){
                    const float facing=ease(1.f+1.5f*Vector3DotProduct(side,view.up));
                    const float cover=sight.transmission(o+side*1.21f+up*1.28f);
                    const float power=cover*lift*(.18f+.82f*facing);
                    field(traces,o,along,side,phase,power,hue);
                    shoulder(traces,sight,o,side,power,hue);
                }
            }
            if(live)lights.push_back({o+up*.83f,hue,3.21f,lined?1.76f:(.99f+.44f*beat(phase))*gain});
        }
    }
};
} // namespace ml::relays
