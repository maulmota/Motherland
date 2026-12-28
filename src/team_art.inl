#pragma once
#include "hero.hpp"
#include <algorithm>
#include <array>
#include <cmath>

// Team cues share the FX clock and fresh-event gate. Stored points are the
// reported locations. No event list, enemy lookup or input is needed in draw.
namespace ml {
class TeamArtRig {
    static constexpr float tau=6.28318530718f;
    static constexpr float linkLife=.49f,shotLife=.165f,aimLife=.39f;
    static constexpr float level=.139f; // above the raised sand mesh
    static constexpr Vector3 up{0,1,0};
    static constexpr Color pearl{255,245,213,255},ice{165,236,240,255},spark{77,211,231,255};
    static constexpr Color amber{255,158,58,255};
    static constexpr Mat enamel{{216,214,189,255},.13f,Surface::Metal};
    static constexpr Mat rubber{{25,26,35,255},.035f,Surface::Default};
    static constexpr Mat slate{{70,84,93,255},.087f,Surface::Metal};
    static constexpr Mat stripe{{242,96,25,255},.23f,Surface::Metal};
    static constexpr Mat sensor{ice,2.05f,Surface::Unlit};

    // An owner can contribute one link and one burst. The shot cooldown
    // exceeds the scanner's return time. A packet burst cannot grow a pool.
    struct Cue {
        Vec2 from{},to{};
        double age=1;
        float start{};
        bool active(float lifetime) const {return age+1.e-7<lifetime;}
    };
    std::array<Cue,MaxPlayers> links{},shots{};

    static float sat(float x) {return std::clamp(x,0.f,1.f);}
    static float ease(float x) {x=sat(x);return x*x*(3-2*x);}
    static Vector3 lift(Vec2 p,float h=level) {return {p.x,h,p.z};}
    static Vector3 mix(Vector3 a,Vector3 b,float u) {return a+(b-a)*u;}
    static Vector3 unit(Vector3 v,Vector3 fallback) {
        const float d=Vector3LengthSqr(v);
        return d>.000001f?v*(1.f/std::sqrt(d)):fallback;
    }
    static Mat light(Color c,float power,float opacity) {
        c.a=static_cast<unsigned char>(255.f*sat(opacity)+.5f);
        return {c,power,Surface::Unlit};
    }

    struct Frame {
        Geo& bodies;
        Geo& glow;
        std::vector<Light>& lights;
        Vector3 view,right,vertical;
        bool high;
        Frame(Geo& opaque,Geo& additive,std::vector<Light>& lamps,Vector3 axis,bool detail)
            :bodies(opaque),glow(additive),lights(lamps),view(unit(axis,{-.483f,-.731f,-.483f})),
             right(unit(Vector3CrossProduct(view,up),{1,0,0})),
             vertical(Vector3CrossProduct(right,view)),high(detail) {}
        // The inner seam follows the exact reported centre. Ground strips
        // use a horizontal width even when the camera is almost edge-on.
        void stroke(Vector3 a,Vector3 b,float width,Mat core,bool ground=false,float tail=1.f) const {
            if(Vector3LengthSqr(b-a)<1.e-8f || !core.color.a)return;
            const auto r=unit(Vector3CrossProduct(b-a,ground?up:view),right)*width;
            Mat edge=core;edge.color.a=0;
            for(float sign:{-1.f,1.f}) {
                const auto v=r*sign;
                glow.quad(a,b,b+v*tail,a+v,core,core,edge,edge);
            }
        }
        void point(Vector3 p,float size,Mat core) const {
            const auto w=right*size,h=vertical*size;
            Mat fade=core;fade.color.a=0;
            for(float s:{-1.f,1.f})for(float k:{-1.f,1.f})
                glow.tri(p,p+w*s,p+h*k,core,fade,fade);
        }
    };

    struct Scout {
        Vector3 hub,fwd,roof,side,bore;
        Scout(Vec2 at,int owner,float seconds,const Cue& shot) {
            const float clock=seconds+owner*1.679f;
            const float age=float(shot.age);
            const float aim=1.f-ease((age-shotLife)/(aimLife-shotLife));
            const float recoil=1.f-ease(age/.113f);
            const Vec2 ray=shot.to-shot.from;
            const float scan=.74f+.54f*std::sin(clock*1.71f);
            const float turn=lengthSq(ray)>.0001f?std::remainder(yaw(ray)-scan,tau):0.f;
            const auto facing=lift(dir(scan+turn*aim),0.f);
            const auto lateral=Vector3CrossProduct(facing,up);
            const float tilt=.053f*std::sin(2.3f*clock)+.079f*recoil;
            side=lateral*std::cos(tilt)+up*std::sin(tilt);
            const auto top=Vector3CrossProduct(side,facing);
            const float dive=.059f*std::sin(2.1f*clock)-.116f*aim+.119f*recoil;
            fwd=facing*std::cos(dive)+top*std::sin(dive);
            roof=Vector3CrossProduct(side,fwd);
            // Leave clear space above drawDown's 1.25 m rescue cross.
            hub=lift(at,2.398f+.078f*std::sin(3.32f*clock))+
                lateral*(.083f*std::sin(clock*1.852f))-facing*(.06f*recoil);
            bore=hub+fwd*.411f-roof*.063f;
        }
    };

    static void fan(Frame& f,const Scout& q,float s,float seconds) {
        auto& g=f.bodies;
        const auto x=q.fwd,y=q.roof,z=q.side;
        const auto center=q.hub+z*(s*.424f)-x*.052f+y*.064f;
        const int n=f.high?12:8;
        // A hollow duct, a stationary alternating safety band and three
        // blades. The opposing rotors keep their own spin as the body banks.
        auto radial=[&](float angle){return x*std::cos(angle)+z*std::sin(angle);};
        auto prev=x;
        for(int i=1;i<=n;++i){
            const auto next=radial(tau*i/n);
            const auto a=center+prev*.237f,b=center+next*.237f;
            const auto c=center+next*.17f,d=center+prev*.17f;
            const auto depth=y*.093f;
            g.quad(a,b,b-depth,a-depth,i%4?slate:stripe);
            g.quad(a,d,c,b,i==1||i==n?stripe:i==n/2?sensor:enamel);
            if(f.high) {
                g.quad(c,d,d-depth,c-depth,rubber);
                g.quad(a-depth,b-depth,c-depth,d-depth,slate);
            }
            prev=next;
        }
        const auto axle=center-y*.033f;
        g.tube(axle-y*.049f,axle+y*.052f,.061f,.048f,slate,6);
        g.tube(axle+y*.052f,axle+y*.069f,.036f,.025f,sensor,5);
        for(int i=0;i<3;++i){
            const float angle=s*seconds*14.1f+i*tau/3;
            const auto start=radial(angle),end=radial(angle+.33f*s);
            g.quad(axle+start*.026f,axle+start*.157f,axle+end*.164f,axle+end*.027f,slate);
        }
        g.obox(q.hub+z*(.239f*s)-x*.051f,x*.09f,y*.047f,z*.151f,slate);
        const auto tail=q.hub+z*(.152f*s)-x*.213f;
        g.tube(tail,tail-y*.14f-x*.036f,.036f,.021f,rubber,5);
        g.obox(tail-y*.146f+x*.098f,x*.174f,y*.021f,z*.026f,slate);
        if(f.high) {
            const auto exhaust=axle-y*.066f;
            const float puff=.197f+.077f*std::sin(seconds*8+s);
            f.stroke(exhaust,exhaust-y*puff,.054f,light(spark,.69f,.42f),false,.08f);
        }
    }

    static void scout(Frame& f,const Scout& q,float seconds,float hit,bool local) {
        auto& g=f.bodies;
        const auto x=q.fwd,y=q.roof,z=q.side,h=q.hub;
        g.obox(h,x*.258f,y*.117f,z*.172f,rubber);
        g.obox(h+y*.086f-x*.025f,x*.23f,y*.068f,z*.156f,enamel);
        g.obox(h+y*.162f-x*.069f,x*.061f,y*.015f,z*.16f,stripe);
        g.obox(h+y*.164f+x*.081f,x*.035f,y*.014f,z*.118f,sensor);
        // The brass override plug and mismatched aerial belong to the
        // diver. Keep the friendly optic separate from hostile red drones.
        const auto aerial=h-x*.209f+y*.114f+z*.101f;
        const auto cap=aerial+y*.236f-x*.094f;
        g.tube(aerial,cap,.021f,.017f,slate,5);
        g.tube(cap,cap+y*.056f,.031f,.024f,{amber,1.43f,Surface::Unlit},5);
        g.obox(h-x*.253f+y*.05f,x*.053f,y*.073f,z*.122f,stripe);
        g.tube(h+x*.166f,q.bore-x*.05f,.141f,.117f,slate,8);
        g.tube(q.bore-x*.092f,q.bore-x*.015f,.129f,.12f,rubber,8);
        g.tube(q.bore-x*.018f,q.bore,.093f,.082f,{ice,2.23f+2.f*hit,Surface::Unlit},8);
        for(float s:{-1.f,1.f})fan(f,q,s,seconds);
        f.point(q.bore,.177f+.132f*hit,light(ice,1.45f,.29f+.37f*hit));
        if(local||hit>.01f)f.lights.push_back({q.bore,ice,1.73f,.34f+.73f*hit});
    }

    static void tracer(Frame& f,const Scout& q,const Cue& shot,float strength) {
        const float t=sat(float(shot.age)/shotLife);
        const auto target=lift(shot.to);
        const float travel=ease(t*3.3f),tail=ease((t-.10f)*1.24f);
        const auto start=mix(q.bore,target,tail),end=mix(q.bore,target,travel);
        // A thin, instant contact under the moving packet. The event has
        // already dealt damage and the target may no longer be in the scene.
        f.stroke(q.bore,target,.024f,light(spark,1.7f,strength*.71f));
        f.stroke(start,end,.044f,light(pearl,3.2f,strength),false,.5f);
        f.point(end,.115f,light(ice,2.36f,strength));
        f.point(target,.235f,light(pearl,3.1f,strength));
        const auto p=target+up*(.136f+.104f*t);
        for(float s:{-1.f,1.f})
            f.stroke(target,p+f.right*(s*(.095f+.19f*t)),.039f,light(ice,1.73f,strength),false,.05f);
        if(f.high)f.lights.push_back({target+up*.38f,ice,1.54f,strength*.71f});
    }

    static void alignment(Frame& f,const Player& p,float seconds,float gain) {
        const auto blade=heroBlade(p,seconds);
        const float remaining=sat(float(p.linkTicks)/float(linkWindowTicks));
        const float elapsed=(1-remaining)*linkWindowTicks*TickDt;
        const float cycle=std::fmod(elapsed*2.66f,1.f);
        const float pulse=.5f+.5f*std::cos(cycle*tau);
        const float strength=gain*(.52f+.48f*pulse)*(.46f+.54f*sat(remaining*6));
        const auto tip=blade.tip;
        // Paired brackets close over the actual tool socket, independent of
        // diver, livery, camera yaw or any other player's selected element.
        const float gap=.16f+.102f*(1-pulse);
        for(float sign:{-1.f,1.f}) {
            const auto inside=tip+f.right*(sign*gap);
            const auto bar=f.vertical*.103f;
            const auto hook=f.right*(sign*.083f);
            f.stroke(inside-bar,inside+bar,.036f,light(ice,2.51f,strength));
            for(float end:{-1.f,1.f}){
                const auto corner=inside+bar*end;
                f.stroke(corner,corner-hook+f.vertical*(end*.051f),.033f,light(pearl,2.19f,strength));
            }
        }
        const auto packet=mix(blade.rightHand,tip,ease(cycle));
        f.point(tip,.144f,light(pearl,2.08f,strength));
        f.point(packet,.087f,light(ice,2.11f,strength));
        if(f.high) {
            const auto tail=mix(blade.rightHand,tip,ease(cycle-.24f));
            f.stroke(tail,packet,.027f,light(ice,1.77f,strength),false,.28f);
            f.stroke(blade.rightHand,tip,.016f,light(ice,.91f,strength*.53f));
            f.lights.push_back({tip,ice,1.18f,.47f*strength});
        }
    }

    static void flare(Frame& f,Vector3 center,Vector3 other,float strength,float t,float angle) {
        constexpr float radius=2.4f;
        const int count=f.high?8:6;
        const float phase=ease(t*2.61f);
        for(int i=0;i<count;++i) {
            const float a=angle+tau*i/count;
            const auto arm=lift(dir(a),0);
            const auto tip=center+arm*radius;
            // Clip the interior spokes where two close end flares overlap.
            if(Vector3DistanceSqr(tip,other)<(radius-.01f)*(radius-.01f))continue;
            const auto stem=center+arm*(radius*(.41f+.45f*phase));
            const auto tangent=Vector3CrossProduct(arm,up);
            const float spread=.129f+.137f*phase;
            const Mat core=light(ice,1.76f,strength*.74f);
            f.stroke(stem,tip,.07f,core,true,.24f);
            for(float sign:{-1.f,1.f}){
                const auto prong=tip-arm*.13f+tangent*(sign*spread);
                f.stroke(prong,tip,.047f,light(pearl,2.03f,strength),true,.46f);
            }
            if(f.high&&i%2==0){
                const auto pin=tip-arm*.38f;
                f.stroke(pin,pin+up*(.57f*(1-t)+.11f)+arm*.23f,.063f,core,false,.09f);
            }
        }
        f.point(center+up*.11f,.48f,light(ice,1.52f,strength));
        if(f.high)f.lights.push_back({center+up*.58f,ice,3.23f,1.23f*strength});
    }

    static void corridor(Frame& f,const Cue& cue,float gain) {
        const float t=sat(float(cue.age)/linkLife);
        const float strength=(1-ease((t-.18f)/.82f))*gain;
        const auto a=lift(cue.from),b=lift(cue.to);
        const float length=Vector3Distance(a,b);
        const float angle=std::fmod(cue.start,tau)+.25f*t;
        flare(f,a,b,strength,t,angle);
        if(length<.01f)return;
        flare(f,b,a,strength,t,angle+.36f);
        if(length<.23f)return;
        const auto along=(b-a)*(1.f/length);
        const auto side=Vector3CrossProduct(along,up);
        constexpr float half=1.25f;
        const int steps=std::clamp(int(length*.92f),3,f.high?22:11);
        const float travel=ease(t*2.36f);
        // Thin edges mark the footprint. Leave the interior dark for active
        // warnings, with just one bright line joining the two floor points.
        f.stroke(a,b,.063f,light(pearl,2.31f,strength*.96f),true);
        for(float s:{-1.f,1.f}) {
            const auto edge=side*(s*half);
            const auto inner=edge*.953f;
            const auto glow=light(ice,1.56f,strength*.71f);
            for(int i=0;i<steps;++i){
                const float u=float(i)/steps,v=(i+.76f)/steps;
                const auto first=mix(a,b,u),last=mix(a,b,v);
                const float lit=sat(1-std::abs(travel-u)*4.1f);
                const Mat low=light(spark,.32f,strength*.18f);
                f.glow.quad(first+edge,last+edge,last+inner,first+inner,glow,glow,low,low);
                if(f.high||lit>.28f) {
                    const auto nose=mix(first,last,.81f)+side*(.14f*s);
                    const auto tail=first+side*((.79f-.31f*lit)*s);
                    f.stroke(tail,nose,.042f,light(ice,1.53f,strength*(.24f+.76f*lit)),true,.45f);
                }
            }
            const auto front=mix(a,b,travel);
            const auto trail=mix(a,b,ease((t-.134f)*2.36f));
            f.stroke(trail+side*(.332f*s),front,.106f,light(ice,1.83f,strength),true,.24f);
            if(f.high) {
                const auto w=side*(s*.46f);
                const Mat fade=light(spark,.18f,0),charge=light(ice,.62f,strength*.32f);
                f.glow.quad(a,b,b+w,a+w,charge,charge,fade,fade);
            }
        }
        f.point(mix(a,b,travel)+up*.036f,.27f,light(pearl,2.7f,strength));
    }

public:
    void advance(float dt) {
        if(!(dt>0.f))return;
        for(auto& arc:links)if(arc.active(linkLife))arc.age+=dt;
        for(auto& shot:shots)if(shot.active(aimLife))shot.age+=dt;
    }
    void receive(const Event& event,float seconds) {
        if(event.kind!=EventKind::Trigger||event.slot<0||event.slot>=MaxPlayers)return;
        const bool link=event.value==float(Reaction::Link);
        if(!link&&event.value!=float(Reaction::Drone))return;
        const float distanceSq=lengthSq(event.to-event.from);
        const auto valid=[](Vec2 v) {
            return std::abs(v.x)<=MapSize+2.f&&std::abs(v.z)<=MapSize+2.f;
        };
        // Allow a little room for independent quantization of both points.
        if(!valid(event.from)||!valid(event.to)||!std::isfinite(seconds)||
           distanceSq>(link?2.f*MapSize*MapSize:(droneRange+.1f)*(droneRange+.1f)))return;
        auto& cue=link?links[event.slot]:shots[event.slot];
        cue={event.from,event.to,0.,seconds};
    }
    void draw(Geo& bodies,Geo& glow,std::vector<Light>& lights,const State& state,
              float seconds,int local,bool high,Vector3 view={-.483f,-.731f,-.483f}) const {
        Frame f(bodies,glow,lights,view,high&&state.enemyCount<64&&state.hazardCount<=24);
        for(int i=0;i<MaxPlayers;++i) {
            const auto& p=state.players[i];
            if(links[i].active(linkLife))corridor(f,links[i],local==i?1.f:.86f);
            if(state.phase!=RunPhase::Combat||!p.active)continue;
            if(p.linkTicks&&p.hp>0&&p.action!=Action::Down)alignment(f,p,seconds,local==i?1.f:.86f);
            if(!droneActive(state,i))continue;
            const auto& shot=shots[i];
            const bool firing=shot.active(shotLife);
            const float hit=firing?1.f-ease(float(shot.age)/shotLife):0.f;
            const Scout q(firing?shot.from:p.pos,i,seconds,shot);
            scout(f,q,seconds,hit,i==local);
            if(firing)tracer(f,q,shot,hit);
        }
    }
};
} // namespace ml
