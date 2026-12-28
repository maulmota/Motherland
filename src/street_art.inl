#pragma once
#include "relays.inl"

namespace ml::streetArt {
using V=Vector3;
using relays::at;
using relays::ground;
using relays::ease;
using relays::beat;
using relays::lit;
using relays::visible;

constexpr V up{0,1,0}, east{.70710678f,0,-.70710678f}, south{.70710678f,0,.70710678f};
constexpr Color amber{255,186,67,255}, flare{255,89,44,255}, ice{71,235,255,255},
    mint{112,255,212,255}, violet{206,121,255,255}, thorn{166,255,72,255},
    rose{255,66,116,255}, pearl{255,244,207,255};
constexpr Mat tyre({18,21,27,255},0,Surface::Cloth), basalt({34,38,56,255},0,Surface::Metal),
    blue({65,94,115,255},0,Surface::Metal), tarnish({158,91,53,255},0,Surface::Metal),
    brass({223,163,77,255},0,Surface::Metal), ivory({228,218,180,255},0,Surface::Metal);
constexpr float turn=2*PI;
inline V side(V x){return {-x.z,0,x.x};}
inline V radial(float a){return at(dir(a));}
inline float fraction(float t){return t-std::floor(t);}
inline Mat haze(Color color,float power,float opacity){
    color.a=static_cast<unsigned char>(255.f*std::clamp(opacity,0.f,1.f));
    return lit(color,power);
}
inline void band(Geo& g,V o,V a,V b,float inner,float outer,Mat mat){
    g.quad(o+a*inner,o+b*inner,o+b*outer,o+a*outer,mat);
}
inline void panel(Geo& g,V o,V dx,V dy,Mat m){
    g.quad(o-dx-dy,o+dx-dy,o+dx+dy,o-dx+dy,m);
}

struct Scene {
    Geo& solid;
    Geo& glow;
    Geo& mist;
    std::vector<Light>& lamps;
    const State& s;
    const Map& floor;
    const crowd::View& view;
    float time;
    bool high;
    relays::Sight sight;
    // Retract non-colliding street furniture into the road in the path
    // of boots, blades, telegraphs and the camera's line of sight.
    float lift(Vec2 base,float r,float height)const{
        const Vec2 back=normalized(ground(view.up));
        const Vec2 tip=base+back*(height*view.up.y/std::max(.1f,view.floorScale));
        float gap=relays::danger(s,base);
        for(int i=0;i<sight.count;++i){
            const auto& p=sight.masks[i];
            gap=std::min({gap,relays::gap(p.pos,base,tip)-.61f,relays::gap(base,p.base,p.tip)-.38f});
        }
        for(int i=0;i<s.enemyCount;++i){
            const auto& e=s.enemies[i];
            if(e.hp>0)gap=std::min(gap,relays::gap(e.pos,base,tip)-e.radius);
        }
        return ease((gap-r)*1.34f);
    }
    void light(V o,Color hue,float radius,float power)const{
        if(power>.01f)lamps.push_back({o,hue,radius,power});
    }
};

// During the first two thirds of the drop, bypass only the two gunners'
// pavement entrance. Once grounded they return to ordinary crowd batching.
inline bool passenger(const StreetState& a,const Enemy& e){
    return a.kind==StreetKind::Invasion&&a.phase==StreetPhase::Warning&&a.ticks>20&&
        e.kind==EnemyKind::Gunner&&e.hp>0&&e.action==EnemyAction::Idle&&
        (e.id==a.target||(a.to!=a.pos&&dist(e.pos,a.to)<.065f));
}
inline float altitude(const StreetState& a){
    if(a.phase!=StreetPhase::Warning)return 0.f;
    const float q=std::clamp((float(a.ticks)-20.f)/40.f,0.f,1.f);
    return q*(.61f+1.02f*q);
}
inline void lowerGunner(Geo& solid,const State& s,const Enemy& e,float seconds){
    Enemy rider=e;
    rider.pattern=-1; // standing variant of the actual gunner rig
    const auto first=solid.vertices.size();
    drawMonster(solid,rider,seconds,themeFor(s.seed));
    const float rise=altitude(s.street);
    for(size_t k=first;k<solid.vertices.size();++k)solid.vertices[k].pos.y+=rise;
}

// Use the same predicate for removal from the crowd and insertion of the
// carrier. A lost convoy returns its Breaker to ordinary combat immediately.
inline bool replaces(const State& s,const Enemy& e,const Map& floor){
    const auto& a=s.street;
    if(s.grid.raid)return false;
    if(!s.siege&&passenger(a,e))return true;
    if(s.siege||a.kind!=StreetKind::Convoy||e.kind!=EnemyKind::Breaker||!floor.walkable(e.pos,0.f))return false;
    // The cargo has no live target. Its wreck must never change back into
    // a humanoid during death, including an immediate pickup on the kill.
    if(!a.target)return e.action==EnemyAction::Dead&&dist(e.pos,a.pos)<.04f&&
        (a.phase==StreetPhase::Active||a.phase==StreetPhase::Won||a.phase==StreetPhase::Lost);
    return a.target==e.id&&
        (a.phase==StreetPhase::Warning||a.phase==StreetPhase::Active||
         (a.phase==StreetPhase::Won&&e.action==EnemyAction::Dead));
}

// A six-wheel armoured courier. The cab slopes back into a battery of
// removable bullion cassettes. Stride drives the hubs even on a guest.
inline void convoy(const Scene& c,const Enemy& e){
    if(!c.view.visible(e))return;
    const auto& a=c.s.street;
    const bool wreck=e.action==EnemyAction::Dead;
    const float collapse=wreck?ease(e.phase):0.f;
    if(collapse>=1.f)return;
    const float hit=std::clamp(e.hurt*6.f,0.f,1.f);
    const float loss=std::clamp(a.progress*.01f,0.f,1.f);
    const V origin=at(e.pos,.014f);
    const Vec2 route=a.to-e.pos;
    const V x=at(lengthSq(route)>.001f?normalized(route):dir(e.yaw)),z=side(x);
    const float scale=(c.floor.walkable(e.pos,1.04f)?1.f:.82f)*(1.f-.45f*collapse);
    const V X=x*scale,Z=z*scale,Y=up*(1.f-.93f*collapse);
    auto p=[&](float f,float h,float w){return origin+X*f+Y*h+Z*w;};
    Geo& g=c.solid;
    auto block=[&](float f,float h,float w,float l,float b,float d,Mat m){
        g.obox(p(f,h,w),X*(.5f*l),Y*(.5f*b),Z*(.5f*d),m);
    };
    const Mat shell({219,225,208,255},.065f+hit*.74f,Surface::Metal);
    const Mat lamp=lit(wreck?flare:pearl,1.61f+hit+.51f*beat(c.time*5.f));
    block(-.016f,.324f,0,1.68f,.23f,.74f,basalt);
    block(-.047f,.504f,0,1.63f,.129f,1.f,blue);
    block(.47f,.625f,0,.76f,.199f,.877f,shell);
    block(.882f,.412f,0,.13f,.162f,.82f,basalt);
    for(int k=-1;k<=1;++k)
        panel(g,p(.855f,.61f+.049f*k,0),Z*.209f,Y*.014f,tyre);
    // Raked windscreen, split by a single steel pillar.
    auto wind=[&](float h,float w){return p(.809f-h*.259f,.716f+h*.33f,w*(.41f-.04f*h));};
    g.quad(wind(0,-1),wind(1,-1),wind(1,1),wind(0,1),{Color{29,118,159,255},.42f,Surface::Glass});
    g.tube(wind(0,0),wind(1,0),.029f,.023f,basalt,5,false);
    block(.322f,1.043f,0,.533f,.081f,.81f,ivory);
    block(.319f,1.108f,0,.117f,.061f,.55f,lamp);
    block(-.408f,.819f,0,.888f,.504f,.795f,basalt);
    for(int i=0;i<3;++i){
        const float f=-.7f+.281f*i;
        const bool breached=loss*3.f>i+.71f;
        block(f,.867f,0,.238f,.479f,.852f,breached?tarnish:shell);
        block(f,1.118f,0,.197f,.045f,.609f,breached?tyre:brass);
        panel(g,p(f,1.146f,0),X*.048f,Z*.235f,breached?lit(flare,.83f):lamp);
    }
    for(float s:{-1.f,1.f}){
        const V out=Z*s;
        g.quad(wind(0,s),wind(1,s),p(.077f,1.05f,s*.37f),p(.077f,.716f,s*.41f),
               {Color{18,57,79,255},.13f,Surface::Glass});
        g.tube(wind(0,s),wind(1,s),.04f,.036f,ivory,5,false);
        block(.11f,.854f,s*.395f,.086f,.429f,.086f,shell);
        block(-.401f,.673f,s*.463f,.843f,.141f,.122f,ivory);
        block(-.394f,.671f,s*.528f,.636f,.059f,.026f,lamp);
        for(int j=0;j<3;++j){
            const V seam=p(-.694f+.28f*j,.921f,s*.431f);
            panel(g,seam,X*.037f,Y*.114f+X*.043f,basalt);
        }
        block(.858f,.621f,s*.329f,.046f,.118f,.166f,lit(WHITE,4.25f));
        block(-.864f,.614f,s*.314f,.046f,.12f,.165f,lit(flare,2.5f));
        for(float f:{-.589f,-.106f,.574f}){
            const V axle=p(f,.235f,0);
            const float r=.228f*std::min(scale,Y.y);
            g.tube(axle+out*.318f,axle+out*.578f,r,r,tyre,c.high?12:8);
            g.tube(axle+out*.579f,axle+out*.594f,r*.78f,r*.62f,blue,8);
            const V spoke=x*std::cos(e.stride/.228f)-up*std::sin(e.stride/.228f);
            panel(g,axle+out*.601f,spoke*(r*.56f),Vector3CrossProduct(z,spoke)*(r*.143f),brass);
        }
        if(wreck||a.phase!=StreetPhase::Active)continue;
        const V start=p(-.81f,.21f,.38f*s);
        const V end=start-x*(.8f+.39f*beat(8.f*c.time+s))+up*.21f;
        const auto nearDust=haze(amber,.65f,.27f),farDust=haze(tarnish.color,.41f,0.f);
        c.mist.quad(start-Z*.07f,start+Z*.07f,end+Z*.28f,end-Z*.28f,nearDust,nearDust,farDust,farDust);
    }
    if(wreck)return;
    c.light(p(.94f,.71f,0),pearl,3.64f,.97f+hit);
    // Two bands of tyre prints. A passing axle sweeps along the lane.
    for(float d=1.29f;d<std::min(5.4f,length(route)-.25f);d+=.49f){
        const V center=at(e.pos,.093f)+x*d;
        if(!c.floor.walkable(ground(center),.59f))break;
        const float pulse=beat(6*c.time-d*2.34f);
        const Mat strip=haze(pearl,1.42f,.21f+.57f*pulse);
        for(float s:{-1.f,1.f})
            panel(c.glow,center+z*(.397f*s),x*.146f,z*.091f,strip);
        panel(c.glow,center,z*.306f,x*.031f,haze(pearl,1.32f,.43f*pulse*pulse*pulse));
    }
}

// The same three bullion cassettes land in the wreck. Under a visiting
// diver the raised parts retract, leaving the pickup radius intact.
inline void salvage(const Scene& c){
    const auto& a=c.s.street;
    if(a.phase!=StreetPhase::Active||!visible(c.view,a.pos,3.2f))return;
    const V o=at(a.pos,.097f);
    const float jump=std::clamp((180.f-a.ticks)/31.f,0.f,1.f);
    const float lift=c.lift(a.pos,.92f,1.22f);
    const float pulse=beat(c.time*5.34f);
    const Mat live=lit(amber,1.78f+.56f*pulse);
    for(int j=0;j<24;++j){
        const float angle=j*turn/24;
        band(c.glow,o,radial(angle-.114f),radial(angle+.114f),
            streetVaultRadius-.103f,streetVaultRadius,lit(pearl,1.46f+.43f*pulse));
    }
    const V y=up*lift;
    for(int i=-1;i<=1;++i){
        const V center=o+east*(i*(.31f+.127f*jump))+y*(.19f+(1.34f-.197f*i)*jump*(1.f-jump));
        panel(c.solid,o+east*(i*.417f),east*.182f,south*.37f,basalt);
        if(lift>.02f){
            c.solid.obox(center,east*.186f,y*.189f,south*.386f,tarnish);
            c.solid.obox(center+y*.223f,east*.172f,y*.039f,south*.367f,brass);
            for(float s:{-1.f,1.f})
                c.solid.obox(center+south*(s*.214f),east*.192f,y*.278f,south*.032f,basalt);
        }
        panel(c.solid,center+up*.008f+y*.266f,east*.068f,south*.138f,live);
    }
    c.light(o+up*.93f,amber,3.41f,1.24f+.41f*pulse);
}

// The shelter is safe all the way out to its mint lip. The sand wall
// lives outside it. At the gust the inner metre stays quiet and clear.
inline void storm(const Scene& c){
    const auto& a=c.s.street;
    const float radius=streetShelterRadius;
    constexpr Color sand{205,177,142,255},ash{147,142,141,255};
    const bool warning=a.phase==StreetPhase::Warning;
    const int gustLeft=1+(std::max(1,int(a.ticks))-1)%streetGustTicks;
    const float arrival=warning?0.f:1.f-float(gustLeft)/streetGustTicks;
    const float pressure=arrival*arrival;
    const V o=at(a.pos,.098f);
    if(a.pos!=a.to&&visible(c.view,a.to,3.f)){
        const V next=at(a.to,.088f);
        for(int i=0;i<24;++i){
            const float angle=i*(turn/24);
            band(c.glow,next,radial(angle),radial(angle+.154f),radius-.075f,radius,
                haze(mint,1.31f,.34f+.32f*pressure));
        }
    }
    if(!visible(c.view,a.pos,5.5f))return;
    c.light(o+up*.79f,mint,3.32f,.68f+.56f*pressure);
    for(int i=0;i<48;++i){
        const V u=radial(i*(turn/48)),v=radial((i+1)*(turn/48));
        band(c.glow,o,u,v,radius-.101f,radius,lit(mint,1.36f+1.28f*pressure));
        const auto dim=haze(basalt.color,.37f,.21f+.28f*pressure),clear=haze(basalt.color,.37f,0);
        c.mist.quad(o+u*radius,o+v*radius,o+v*(radius+1.44f),o+u*(radius+1.44f),dim,dim,clear,clear);
        if(i<arrival*48.f)band(c.glow,o,u,v,radius-.214f,radius-.166f,lit(pearl,1.5f));
        if(i%6==0){
            const V tip=o+u*(radius-.54f);
            for(float s:{-1.f,1.f}){
                const V edge=tip+u*.21f+side(u)*(.26f*s);
                c.glow.quad(tip,edge,edge+u*.1f,tip+u*.1f,lit(mint,1.7f));
            }
        }
    }
    // An open bank of grey sand beyond the safe lip. The ceiling
    // dissolves over the projected suit, weapon and hostile markers.
    const int sheets=c.high?36:24;
    for(int i=0;i<sheets;++i){
        auto edge=[&](int k,V& base,V& crown){
            const float angle=turn*k/sheets;
            const float curl=beat(5.f*angle-c.time*2.31f);
            const float roll=beat(3.f*angle+c.time*.83f);
            const V x=radial(angle);
            base=o+x*(radius+.39f+.53f*roll);
            crown=base+x*.51f+side(x)*.57f+up*((.86f+pressure)*(.62f+.78f*curl));
            const float mask=std::min(c.sight.transmission(base),c.sight.transmission((base+crown)*.5f));
            const float guard=ease(relays::danger(c.s,ground(base))*2.f);
            return haze(sand,.35f,(.11f+.14f*pressure)*mask*guard*(.41f+.59f*roll));
        };
        V left{},right{},top{},tip{};
        const Mat m0=edge(i,left,top),m1=edge(i+1,right,tip),fade=haze(ash,.64f,0);
        c.mist.quad(left,right,tip,top,m0,m1,fade,fade);
    }
    // Retain the vortex on low. Sand sheets are thin, open ribbons whose
    // opacity drops across each projected diver and weapon.
    const int count=c.high?9:5;
    const int steps=c.high?15:10;
    for(int i=0;i<count;++i){
        const float bank=fraction(i*.618034f);
        const float start=turn*bank+c.time*1.71f+arrival*.91f;
        const float radius0=radius+.28f+bank*.81f;
        V prev{},prevTop{};
        Mat prevMat{};
        for(int j=0;j<=steps;++j){
            const float q=float(j)/steps;
            const float swell=4.f*q*(1.f-q);
            const V out=radial(start+1.84f*q);
            const float rise=(.41f+1.46f*pressure)*q+.236f*bank;
            const V base=o+out*(radius0+.32f*q)+up*rise;
            const V top=base+out*.18f+up*(.17f+.38f*swell);
            const float strength=swell*(.21f+.29f*pressure)*c.sight.transmission((top+base)*.5f);
            const Mat dust=haze(i%2?sand:ash,.72f,strength);
            if(j){
                const auto fade=haze(ash,.54f,0.f);
                c.mist.quad(prev,base,top,prevTop,prevMat,dust,fade,fade);
                if((i+j)%3&&j>1){
                    const auto line=haze(pearl,1.92f,strength);
                    c.glow.tri(prev,base,base+up*.051f,fade,line,line);
                }
            }
            prev=base;prevTop=top;prevMat=dust;
        }
    }
    const int grit=c.high?64:26;
    for(int i=0;i<grit;++i){
        const float life=fraction(i*.2865f+c.time*.66f),seed=fraction(i*.617f);
        const V x=radial(i*2.148f+c.time*(1.59f+.45f*seed)+arrival*.91f);
        const V grain=o+x*(radius+.24f+1.4f*seed+.27f*life)+up*(.1f+life*(.93f+pressure));
        const float alpha=4.f*life*(1.f-life)*c.sight.transmission(grain);
        const V tail=grain-side(x)*(.091f+.245f*seed)-up*.061f;
        const auto hot=haze(i%3?sand:pearl,1.61f,alpha);
        c.glow.tri(tail,grain,grain+up*(.026f+seed*.027f),haze(ash,.37f,0),hot,hot);
    }
}

// A ribbed parafoil takes the load through four risers. Its rigid end
// cells reef inwards after touchdown, taking the fabric up and away.
inline void chute(const Scene& c,Vec2 p){
    const StreetState& a=c.s.street;
    if(a.phase!=StreetPhase::Warning)return;
    const float release=ease((21.f-a.ticks)/17.f);
    const float rise=altitude(a);
    const float sway=std::sin(c.time*4.1f+p.z);
    const V boot=at(p,rise);
    V shoulder=east,back=south*-1.f;
    for(int i=0;i<c.s.enemyCount;++i){
        const auto& e=c.s.enemies[i];
        if(e.kind!=EnemyKind::Gunner||e.hp<=0||dist(e.pos,p)>.1f)continue;
        back=radial(e.yaw)*-1.f;
        shoulder=side(back);
        if(Vector3DotProduct(shoulder,east)<0)shoulder=shoulder*-1.f;
        break;
    }
    const V head=boot+up*(3.04f+.074f*sway+release*.87f)-south*.54f+east*(.22f*sway);
    const float spread=(1.f-release)*c.sight.transmission(head);
    if(spread>.035f){
        const V span=east*(1.39f*spread),chord=south*(.57f*spread);
        const V crown=head+up*(.63f*spread);
        auto sail=[&](float u,float v){
            const float camber=.17f*(1.f-v*v)-.57f*u*u+.073f*sway*u;
            return crown+span*u+chord*(v+.315f*u*u)+up*(camber*spread);
        };
        constexpr Mat canvas({42,151,176,255},.24f,Surface::Cloth);
        constexpr Mat stripe({239,239,208,255},.09f,Surface::Cloth);
        const Mat pilot=lit(ice,1.92f);
        for(int j=0;j<8;++j){
            const float u=-1.f+.25f*j,v=u+.25f;
            const V l=sail(u,1),r=sail(v,1);
            const Mat fabric=j==0||j==7?basalt:j==1||j==6?stripe:canvas;
            c.solid.quad(sail(u,-1),sail(v,-1),sail(v,0),sail(u,0),fabric);
            c.solid.quad(sail(u,0),sail(v,0),r,l,fabric);
            const V hem=(up*.213f+south*.067f)*spread;
            c.solid.quad(l,r,r-hem,l-hem,tyre);
            c.solid.quad(l-hem,r-hem,r-hem*.72f,l-hem*.72f,j%3?pilot:blue);
            if(j>=2&&j<=5){
                // A rigid folded air dam and reflective company bars.
                const V gap=up*.017f;
                const V trim=sail(u,.61f)+gap,tip=sail(v,.61f)+gap;
                c.solid.quad(trim,tip,r+gap,l+gap,blue);
                const V a0=sail(u+.055f,.69f)+gap*2.f,b0=sail(v-.055f,.69f)+gap*2.f;
                c.solid.quad(a0,b0,b0+chord*.172f-up*(.044f*spread),
                    a0+chord*.172f-up*(.044f*spread),j%2?stripe:pilot);
            }
            if(c.high){
                const V seam=east*(.017f*spread),lip=up*.009f;
                c.solid.quad(l+lip,l+seam+lip,sail(u,0)+seam+lip,sail(u,0)+lip,blue);
                c.solid.quad(sail(u,0)+lip,sail(u,0)+seam+lip,sail(u,-1)+seam+lip,sail(u,-1)+lip,blue);
            }
        }
        for(float s:{-1.f,1.f}){
            const V end=sail(s,0);
            c.solid.obox(end-up*(.09f*spread),span*.059f,up*(.131f*spread),chord*.87f,basalt);
            c.solid.obox(end+up*(.062f*spread),span*.055f,up*(.026f*spread),chord*.72f,pilot);
            const V nacelle=end-up*(.119f*spread)+span*(s*.087f);
            const V unit=up*spread;
            c.solid.obox(nacelle,span*.063f,unit*.191f,chord*.55f,blue);
            c.solid.obox(nacelle+unit*.21f,span*.061f,unit*.027f,chord*.54f,ivory);
            c.solid.obox(nacelle-unit*.211f,span*.056f,unit*.036f,chord*.43f,pilot);
            c.solid.tri(nacelle+unit*.104f,nacelle-unit*.16f,
                nacelle+span*(s*.176f)+unit*.278f,ivory);
            for(float d:{-1.f,1.f}){
                const V top=sail(s,.62f*d)-up*(.13f*spread);
                const V anchor=boot+shoulder*(s*.257f)+back*.069f+up*1.534f;
                const V foot=anchor+(top-anchor)*release;
                const V elbow=top*.37f+foot*.63f+east*(s*.14f*spread);
                const V w=c.view.right*.021f;
                c.solid.quad(top-w,top+w,elbow+w,elbow-w,ivory);
                c.solid.quad(foot-w,foot+w,elbow+w,elbow-w,blue);
                c.solid.tube(top,top+(elbow-top)*.25f,.041f,.026f,blue,4,false);
            }
            const V jet=nacelle-unit*.251f;
            const V tail=jet+east*(.19f*sway)-up*(.44f+.22f*sway);
            const auto hot=haze(ice,2.31f,.76f*spread),cold=haze(ice,1.f,0.f);
            c.glow.tri(jet-c.view.right*.078f,jet+c.view.right*.078f,tail,hot,hot,cold);
        }
    }
    // A single contact wave of grit and hot slivers. The landing zone
    // clears before the first committed gunshot.
    const float t=(23.f-a.ticks)/22.f;
    if(t>0&&t<1)for(int i=0;i<(c.high?19:10);++i){
        const float seed=fraction(i*.618f);
        const V across=radial(i*2.4f+p.x);
        const V grain=at(p,.103f)+across*(.36f+(1.12f+.71f*seed)*t)+up*(2.5f*t*(1-t)*seed);
        const float alpha=(1.f-t)*c.sight.transmission(grain);
        const V tail=grain-across*.24f-up*(.23f*(1.f-2.f*t)*seed);
        const auto hot=haze(i%3?ice:pearl,1.46f,alpha);
        c.glow.tri(grain,grain+up*.076f,tail,hot,hot,haze(ice,.42f,0.f));
    }
}

inline void drop(const Scene& c,Vec2 p){
    if(!visible(c.view,p,5.9f))return;
    const V o=at(p,.097f);
    chute(c,p);
    const float landing=c.s.street.phase==StreetPhase::Warning?ease((33.f-c.s.street.ticks)/12.f):1.f;
    c.light(o+up*1.22f,ice,2.74f,.61f+.36f*landing);
    for(int i=0;i<3;++i){
        const V x=radial(i*(turn/3)+c.time*.64f),z=side(x);
        const V foot=o+x*(1.18f-.34f*landing);
        const V jaw=foot+up*(.31f+.06f*std::sin(3.7f*c.time));
        const auto metal=haze(ice,1.86f,.86f*c.sight.transmission(jaw)*landing);
        for(float s:{-1.f,1.f}){
            const V out=z*s;
            const auto toe=foot+out*.361f-x*.163f;
            c.glow.quad(foot,toe,toe+x*.102f,foot+x*.102f,lit(ice,1.79f));
            if(landing<.02f)continue;
            const V tip=jaw+out*.27f+up*.32f;
            c.glow.quad(jaw,tip,tip+up*.153f,jaw+up*.151f,metal);
        }
    }
}

// Two opposed leaves move under the jamb. The cutout reveals a lit
// service shaft. All 24 tumblers are driven by the shared hold timer.
inline void vault(const Scene& c){
    const auto& a=c.s.street;
    if(!visible(c.view,a.pos,3.1f))return;
    const bool won=a.phase==StreetPhase::Won,lost=a.phase==StreetPhase::Lost;
    const float fractionOpen=won?1.f:std::clamp(float(a.progress)/std::max(1,int(a.goal)),0.f,1.f);
    const float open=won?ease((120.f-a.ticks)/23.f):0.f;
    const V o=at(a.pos,.077f);
    const float radius=streetVaultRadius;
    const Mat live=lit(mint,1.65f+beat(c.time*3.f)*.61f);
    const float gain=lost?.12f:1.f;
    Geo& g=c.solid;
    g.tube(o-up*.065f,o,1.77f,1.65f,basalt,24);
    for(int i=0;i<24;++i){
        const float angle=i*(turn/24);
        const V x=radial(angle),z=side(x);
        const bool charged=(i+.5f)/24<=fractionOpen;
        const V u=radial(angle-.125f),v=radial(angle+.125f);
        band(g,o+up*.011f,u,v,1.34f,1.62f,i%3==0?brass:blue);
        band(g,o+up*.017f,u,v,1.43f,1.56f,charged?live:tyre);
        band(g,o+up*.014f,radial(angle-.12f),radial(angle+.12f),radius-.085f,radius,
            lost?blue:charged?lit(pearl,2.45f):live);
        if(i%3==0){
            panel(g,o+x*1.813f+up*.016f,x*.177f,z*.124f,tarnish);
            panel(g,o+x*1.79f+up*.022f,x*.071f,z*.084f,ivory);
        }
        // Segmented digit wheel winds counter to the clock.
        const float twist=angle-fractionOpen*(turn/3);
        band(g,o+up*.024f,radial(twist-.109f),radial(twist+.109f),.99f,1.253f,i%6==0?ivory:blue);
    }
    g.tube(o,o+up*.011f,.964f,.959f,lit(mint,(.32f+open*2.4f)*gain),20);
    for(float s:{-1.f,1.f}){
        const V x=east*s;
        const V seat=o+x*(.028f+open*.619f)+up*.029f;
        auto p=[&](float w,float h){return seat+x*(w*(1.f-.62f*open))+south*h;};
        g.quad(p(0,-.95f),p(.66f,-.71f),p(.66f,.71f),p(0,.95f),tarnish);
        g.quad(p(.66f,-.71f),p(.94f,-.36f),p(.94f,.36f),p(.66f,.71f),brass);
        const V axle=p(.328f,0)+up*.007f;
        panel(g,axle,x*.082f,south*.443f,basalt);
        for(float h:{-.31f,0.f,.31f})
            panel(g,axle+up*.006f+south*h,x*.071f,south*.059f,won?live:ivory);
    }
    c.light(o+up*.78f,mint,3.65f,gain*(.56f+.71f*fractionOpen+open));
    if(open>0)for(int i=0;i<(c.high?12:6);++i){
        const float life=fraction(i*.38197f+c.time*.83f);
        const V k=o+radial(i*2.4f)*(.46f*open)+up*(.08f+life*1.54f);
        panel(c.glow,k,c.view.right*.026f,up*.147f,haze(mint,2.14f,(1.f-life)*open*c.sight.transmission(k)));
    }
}

// Living cables advance in uneven waves, leaving an open cut at the
// exact dash radius. Shallow folded ridges keep the paving visible.
inline void tendrils(const Scene& c,Vec2 p){
    const auto& a=c.s.street;
    const float grow=a.phase==StreetPhase::Warning?ease((60.f-a.ticks)/60.f):1.f;
    const int branches=c.high?7:5;
    const int pieces=c.high?9:6;
    constexpr Mat hide({59,22,66,255},.11f,Surface::Skin);
    constexpr Mat vessel({139,43,161,255},.42f,Surface::Skin);
    for(int i=0;i<branches;++i){
        const float seed=fraction(i*.61803f+p.z*.17f);
        const V out=radial(i*turn/branches+seed*.18f+p.x),cross=side(out);
        const float reach=(2.06f+seed*1.17f)*(.28f+.72f*grow);
        const float cycle=c.time*2.13f+seed*9.f;
        auto node=[&](float t){
            const float drift=std::sin(t*8.16f+seed*6.4f)+.19f*std::sin(11.f*t+cycle);
            return at(p,.065f)+out*(.19f+t*reach)+cross*(drift*(.09f+.36f*t));
        };
        V u=node(0.f);
        for(int j=1;j<=pieces;++j){
            const float t=float(j)/pieces;
            const V v=node(t);
            if(!c.floor.walkable(ground(v),.14f))break;
            // Continue underneath the brighter dash indicator. Let the
            // hostile warning pass own any point in the path of an attack.
            if(relays::danger(c.s,ground(v))>.18f){
                const float beatAt=beat(cycle-t*8.7f);
                const V across=side(Vector3Normalize(v-u));
                const float w=(.084f+.061f*beatAt)*(1.14f-t);
                const V lo=u+up*.013f,hi=v+up*.014f;
                const V l=across*w,r=l*.84f;
                const auto pulse=lit(violet,.34f+.43f*beatAt);
                c.solid.quad(u-l,v-r,hi,lo,hide,hide,pulse,vessel);
                c.solid.quad(lo,hi,v+r,u+l,vessel,pulse,hide,hide);
                if(j%3==1){
                    const float sign=i%2?1.f:-1.f;
                    const V spur=v+(across*(sign*(.34f+.26f*seed))+out*.22f)*(.21f+.79f*grow);
                    if(c.floor.walkable(ground(spur),.13f)){
                        c.solid.tri(lo,hi,spur,vessel,hide,pulse);
                        if(c.high){
                            const V knot=hi+up*.007f;
                            const V bud=spur+(out*.17f-across*(sign*.11f))*(.21f+.79f*grow);
                            c.solid.tri(knot,spur+across*.068f,bud,hide,pulse,vessel);
                            c.solid.tri(knot-out*.092f,knot+out*.074f,knot+across*.137f,
                                vessel,pulse,lit(violet,.94f));
                        }
                    }
                }
            }
            u=v;
        }
    }
}

// Folded, fluted petals split along one luminous nerve. The material
// changes from bruised tissue to a translucent violet edge at the tips.
inline void bloom(const Scene& c,Vec2 p){
    if(!visible(c.view,p,3.5f))return;
    tendrils(c,p);
    const V o=at(p,.088f);
    const float r=streetSporeRadius;
    const float phase=c.time*3.3f+p.x;
    const float lift=c.lift(p,1.11f,1.68f);
    constexpr Mat root({94,28,89,255},.14f,Surface::Skin),skin({142,43,157,255},.19f,Surface::Skin);
    for(int i=0;i<8;++i){
        const float angle=i*(turn/8);
        const V x=radial(angle),z=side(x);
        const float unfurl=beat(phase+.88f*i);
        if(c.high&&lift>.2f&&i%2){
            const V pod=o+x*.533f+up*(.165f*lift);
            const float w=.111f+.052f*unfurl;
            c.solid.ellipsoid(pod,{w,.18f*lift,w},skin,5,3);
            c.solid.tube(pod+up*(.096f*lift),pod+x*.178f+up*(.328f*lift),.073f,0,lit(violet,.98f),4,false);
        }
        const float h=lift*((i%2?.61f:1.01f)+.27f*unfurl);
        const float reach=(.83f+.17f*unfurl)*(i%2?1.f:.69f);
        const V base=o+x*.145f;
        const V tip=o+x*reach+up*h+z*.179f;
        const V bend=o+x*(reach*.8f)+up*(h*.43f);
        const V mid=bend+up*(h*.22f)-x*.13f;
        const V left=bend-z*.244f,right=bend+z*.244f;
        c.solid.tri(base,left,mid,root,skin,skin);
        c.solid.tri(base,mid,right,root,skin,root);
        c.solid.tri(left,tip,mid,skin,lit(violet,2.26f),skin);
        c.solid.tri(mid,tip,right,root,lit(violet,1.67f),root);
        c.solid.tri(mid-z*.028f,mid+z*.028f,tip+up*.015f,lit(thorn,1.47f));
        // Reserve violet for the plant. The shelter's mint edge meets
        // exactly at all 24 seams, with four inward darts inside it.
        const Mat guide=lit(mint,1.54f);
        for(int j=0;j<3;++j){
            const int k=3*i+j;
            band(c.glow,o,radial(k*(turn/24)),radial(((k+1)%24)*(turn/24)),r-.111f,r,guide);
        }
        if(i%2)for(float s:{-1.f,1.f}){
            const V point=o+x*(r-.556f);
            const V wing=o+x*(r-.203f)+z*(s*.288f);
            c.glow.tri(point,wing,o+x*(r-.354f),guide);
        }
        if(c.high&&lift>.1f){
            const float q=fraction(i*.393f+c.time*.67f);
            const V mote=tip+x*(.4f*q)+up*(.86f*q);
            const float w=.045f+.026f*unfurl;
            const V dx=c.view.right*w,dy=c.view.up*(w*1.63f);
            c.glow.quad(mote-dx,mote-dy,mote+dx,mote+dy,haze(thorn,2.26f,
                4*q*(1-q)*lift*c.sight.transmission(mote)));
        }
    }
    if(lift>.015f){
        const V heart=o+up*(.826f*lift);
        c.solid.ellipsoid(heart,{.258f,.534f*lift,.258f},lit(violet,1.45f+.68f*beat(phase)),7,4);
        c.solid.tube(heart,heart+up*(.759f*lift),.114f,0,lit(thorn,2.f),6,false);
    }
    c.light(o+up*.754f,violet,2.72f,.59f+.68f*lift);
}

// A hunter carries a broken, hooded eye above the crest. Its lower fangs
// stay out of the sightline to the victim and leave the attack lane clear.
inline void hunter(const Scene& c,const Enemy& e){
    if(!c.view.visible(e)||e.hp<=0)return;
    const float pulse=beat(c.time*4.82f);
    const V r=c.view.right,u=c.view.up;
    const V eye=at(e.pos,monsterHeight(e)+.45f+.088f*pulse);
    const float mask=c.sight.transmission(eye);
    const float hurt=std::clamp(c.s.street.progress*.01f,0.f,1.f);
    const Mat rim=haze(rose,2.68f+.68f*hurt,mask),white=haze(pearl,2.69f,mask);
    const V o=at(e.pos,.097f);
    for(float s:{-1.f,1.f}){
        const V x=r*s;
        auto p=[&](float w,float h){return eye+x*w+u*h;};
        c.glow.quad(p(.121f,.19f),p(.495f,.116f),p(.372f,.011f),p(.094f,.094f),rim);
        c.glow.tri(p(.145f,-.137f),p(.464f,.021f),p(.176f,-.235f),rim);
        c.glow.tri(p(.346f,.185f),p(.772f,.433f+.079f*pulse),p(.563f,.091f),rim,white,rim);
        c.glow.tri(p(.503f,-.04f),p(.702f,.052f),p(.645f,-.35f),rim,rim,haze(rose,1.f,0));
        const V rail=o+x*(e.radius+.339f);
        for(float d:{-1.f,1.f}){
            const V end=rail+side(x)*(.543f*d)-x*.271f;
            c.glow.quad(rail,end,end-x*.151f,rail-x*.09f,lit(rose,2.04f));
        }
    }
    c.glow.quad(eye-r*.083f,eye-u*.178f,eye+r*.083f,eye+u*.178f,white);
    // One scar in the brow for each time the hunter escaped.
    const int scars=std::min(3,int(c.s.grudge));
    for(int i=0;i<scars;++i){
        const V tally=eye+u*.349f+r*(.132f*(i-.5f*(scars-1)));
        panel(c.glow,tally,r*.031f,u*.118f+r*.032f,white);
    }
    c.light(o+up*1.28f,rose,3.1f,.92f+.42f*pulse);
}

// The raid keeps its real terminal and guard-count jaws. Around it a
// cutaway shows a lift well, interrupted by four steel access bridges.
// Project the bottom of each bay toward the eye as the camera turns.
// All painted depth stays below the boot outlines on the walkable deck.
inline void shaft(const Scene& c){
    const auto& site=c.floor.sites[c.s.room-1];
    if(site.radius<4.52f)return;
    const V hub=at(site.center,.078f);
    const V toward=at(normalized(ground(c.view.up)))*-1.f;
    const V parallax=toward*1.11f;
    constexpr Mat pit({4,7,15,255},.29f,Surface::Unlit);
    constexpr Mat concrete({56,56,71,255},.38f,Surface::Metal);
    constexpr Mat wall({22,31,47,255},.2f,Surface::Metal);
    const float pulse=beat(1.74f*c.time);
    if(visible(c.view,site.center,4.55f)){
        constexpr int bays=40;
        for(int i=0;i<bays;++i){
            const float a=(i+.5f)*turn/bays+PI*.25f;
            const V x=radial(a),t=side(x);
            const V l=radial(a-PI/bays),r=radial(a+PI/bays);
            if(!c.floor.walkable(ground(hub+x*3.57f),.87f))continue;
            const V far=hub+x*4.11f;
            const bool bridge=(i+1)%10<=1;
            band(c.solid,hub,l,r,1.64f,4.08f,bridge?blue:pit);
            band(c.solid,hub+up*.007f,l,r,4.08f,4.28f,concrete);
            panel(c.solid,far+up*.014f,x*.04f,t*.264f,i%5?brass:lit(ice,1.32f));
            if(bridge){
                for(int k=0;k<6;++k){
                    const float f=1.89f+k*.373f;
                    panel(c.solid,hub+x*f+up*.014f,x*.081f,t*(f*.069f),k%2?wall:concrete);
                }
                continue;
            }
            const bool farWall=Vector3DotProduct(x,toward)<0;
            const float radius=farWall?4.058f:1.65f;
            const V a0=hub+l*radius+up*.007f,b0=hub+r*radius+up*.007f;
            const V fall=parallax*(.47f+.53f*std::abs(Vector3DotProduct(x,toward)));
            const V bottom=a0+fall,base=b0+fall;
            const auto shade=farWall?Mat({74,110,124,255},.34f,Surface::Metal):tarnish;
            c.solid.quad(a0,b0,base,bottom,shade,shade,wall,wall);
            const V lip=up*.005f;
            const V left=a0+lip,right=b0+lip;
            c.solid.quad(left,right,right+fall*.11f,left+fall*.11f,farWall?ivory:brass);
            const auto rail=(right-left)*.5f;
            const auto middle=(left+right)*.5f+lip;
            for(int k=0;k<3;++k){
                const V sill=middle+fall*(.24f+.28f*k);
                const bool lamp=(i+k)%3==0;
                const Mat tint=lamp?lit(k%2?amber:ice,.61f+.64f*beat(c.time-i-k)):pit;
                panel(c.solid,sill,rail*.83f,fall*.072f,tint);
            }
            c.solid.quad(left-rail*.12f,left+rail*.11f,left+rail*.061f+fall,
                left-rail*.063f+fall,blue,blue,pit,pit);
            if(i%5==2){
                const V post=hub+x*(farWall?3.051f:2.69f)+up*.028f;
                panel(c.solid,post,x*.92f,t*.093f,basalt);
                panel(c.solid,post+up*.009f,x*.86f,t*.024f,lit(amber,1.03f));
            }
            if(i%3==0){
                panel(c.solid,hub+x*2.93f+up*.024f,x*1.11f,t*.072f,concrete);
                panel(c.solid,hub+x*2.93f+up*.03f,x*1.03f,t*.023f,brass);
            }
            if(c.high){
                const V bar=hub+x*2.031f+up*.018f;
                panel(c.solid,bar,t*.131f,x*.081f,wall);
                panel(c.solid,bar+up*.006f,t*.108f,x*.027f,lit(mint,.71f+.63f*pulse));
            }
        }
        // Recessed bank of lift motors and cable pulleys. Keep the back
        // edge open whenever a diver, a foe or an attack crosses it.
        for(float sign:{-1.f,1.f}){
            const V rim=hub+east*(sign*4.24f)-south*.72f;
            const float lift=c.lift(ground(rim),.63f,1.58f);
            if(lift<.05f||!c.floor.walkable(ground(rim),.81f))continue;
            const V y=up*lift;
            c.solid.obox(rim+y*.221f,east*.491f,y*.207f,south*.271f,basalt);
            for(float sideSign:{-1.f,1.f}){
                const V block=rim+east*(sideSign*.35f);
                c.solid.obox(block+y*.527f,east*.103f,y*.513f,south*.261f,blue);
                panel(c.solid,block+y*.68f+south*.267f,east*.059f,y*.264f,brass);
            }
            const V winch=rim+y*.665f;
            c.solid.tube(winch-east*.267f,winch+east*.267f,.207f*lift,.207f*lift,tyre,8);
            for(float x:{-.147f,.147f}){
                const V pulley=winch+east*x+south*.188f;
                c.solid.tube(pulley,pulley+south*.79f-y*.647f,.036f,.022f,brass,5,false);
            }
            c.solid.obox(rim+y*1.09f,east*.479f,y*.061f,south*.216f,ivory);
            panel(c.solid,rim+y*1.091f+south*.224f,east*.377f,y*.048f,lit(ice,1.61f));
        }
        c.light(hub+up*.71f,ice,4.56f,.41f+.17f*pulse);
    }
    for(int i=0;i<c.s.enemyCount;++i){
        const Enemy& e=c.s.enemies[i];
        if(e.kind!=EnemyKind::Elite||e.affix!=Affix::Static||e.hp<=0)continue;
        if(!c.view.visible(e))break;
        const V coin=at(e.pos,monsterHeight(e)+.48f+.059f*pulse);
        const V x=c.view.right,y=c.view.up;
        const float mask=c.sight.transmission(coin);
        const auto rim=haze(ice,2.31f,mask),key=haze(pearl,2.23f,mask);
        for(float sign:{-1.f,1.f}){
            const V u=x*sign;
            c.glow.quad(coin+u*.32f,coin+y*.36f,coin+y*.22f,coin+u*.21f,rim);
            c.glow.quad(coin+u*.32f,coin-y*.31f,coin-y*.19f,coin+u*.21f,rim);
            panel(c.glow,coin+u*.47f-y*.032f,u*.041f,y*.212f,key);
        }
        panel(c.glow,coin,x*.049f,y*.118f,key);
        c.light(at(e.pos,1.29f),ice,2.62f,.74f);
        break;
    }
}

// Arcology shutter towers. A bronze socket stays in the paving as each
// bank of apartments telescopes into it. Vertical streets, broken cornices
// and asymmetrical roof antennas keep the silhouette at play distance.
inline void spire(const Scene& c,Vec2 p,float h,float scale,float sign,bool crown,Color neon){
    if(!visible(c.view,p,h+1.f)||!c.floor.walkable(p,scale*1.04f))return;
    const V origin=at(p,.082f);
    const float extension=c.lift(p,1.04f*scale,h);
    const float tilt=.29f+.08f*sign;
    const V x=(east*(sign*std::cos(tilt))+south*std::sin(tilt))*scale;
    const V z=(south*std::cos(tilt)-east*(sign*std::sin(tilt)))*scale,y=up*(h*extension);
    auto point=[&](float a,float b,float d){return origin+x*a+y*b+z*d;};
    auto tower=[&](float a,float d,float w,float depth,float height,Mat m){
        c.solid.obox(point(a,height*.5f,d),x*(w*.5f),y*(height*.5f),z*(depth*.5f),m);
    };
    panel(c.solid,origin,x*.705f,z*.527f,tarnish);
    panel(c.solid,origin+up*.008f,x*.653f,z*.48f,basalt);
    if(extension<.025f)return;
    tower(0,0,.616f,.69f,.804f,basalt);
    tower(.42f,-.04f,.316f,.517f,.616f,blue);
    tower(-.413f,.047f,.294f,.467f,.47f,tarnish);
    tower(-.056f,0,.351f,.45f,.893f,blue);
    tower(-.17f,-.047f,.075f,.083f,1.f,brass);
    tower(.195f,-.102f,.051f,.082f,.93f,tarnish);
    const Mat line=lit(neon,1.73f);
    panel(c.solid,point(-.17f,.982f,.004f),x*.036f,y*.019f,lit(pearl,2.66f));
    panel(c.solid,point(-.108f,.46f,.35f),x*.041f,y*.341f,line);
    panel(c.solid,point(.23f,.45f,.35f),x*.038f,y*.361f,brass);
    for(int j=0;j<10;++j){
        const float b=.127f+.063f*j;
        const Mat window=j%3?lit(amber,.41f+.84f*beat(.9f*c.time-j)):tyre;
        panel(c.solid,point(.062f,b,.351f),x*.08f,y*.016f,window);
        if(j<7)panel(c.solid,point(.429f,b,.225f),x*(j%2?.126f:.089f),y*.021f,j%3?line:ivory);
        if(j<5)panel(c.solid,point(-.414f,b,.286f),x*.094f,y*.018f,j%2?ivory:tyre);
    }
    for(int j=0;j<5;++j){
        const auto q=point(.581f,.152f+j*.082f,-.052f);
        panel(c.solid,q,z*.201f,y*.022f,j==2?line:brass);
    }
    // Leaning antenna pair and the stranded service lift.
    const V dish=point(.411f,.81f,-.042f);
    c.solid.tube(point(.43f,.61f,-.042f),dish,.024f,.014f,tarnish,4,false);
    c.solid.tube(dish-x*.101f,dish+x*.101f,.021f,.021f,ivory,4,false);
    c.solid.obox(point(.427f,.635f,.007f),x*.154f,y*.027f,z*.16f,basalt);
    panel(c.solid,point(.427f,.636f,.176f),x*.093f,y*.011f,lit(amber,1.6f));
    for(float b:{.069f,.727f,.803f}){
        c.solid.obox(point(0,b,0),x*.353f,y*.013f,z*.39f,b==.727f?brass:blue);
        panel(c.solid,point(0,b,.398f),x*.34f,y*.009f,b==.069f?line:ivory);
    }
    // A forked civic pennant hanging from the damaged skybridge.
    const V hook=point(-.923f,.648f,.191f);
    c.solid.tube(point(-.24f,.65f,.191f),hook,.038f,.027f,brass,5);
    const V a=point(-.42f,.638f,.19f),b=hook-y*.011f;
    const V wind=z*(.14f+.065f*std::sin(2.f*c.time+p.z));
    const V l=a-y*.326f+wind,r=b-y*.372f+wind;
    const Mat silk({137,24,46,255},.21f,Surface::Cloth);
    c.solid.quad(a,b,r,l,silk);
    c.solid.tri(l,r,r+x*.089f-y*.092f,silk);
    panel(c.solid,(a+b+l+r)*.25f+z*.015f,x*.042f,(l-a)*.315f,lit(pearl,.86f));
    if(crown)c.light(origin+up*1.6f+z*.61f,neon,4.44f,.94f*extension);
}

// A projected split sun over the last district. Its crown is cut from
// the same stepped skyline as the real towers on either side.
inline void sun(const Scene& c,Vec2 p,Color neon){
    const V o=at(p,2.24f);
    if(!visible(c.view,p,4.7f))return;
    const V x=east,y=up;
    auto point=[&](float a,float b){return o+x*a+y*b;};
    auto ink=[&](V v,Color color,float power){return haze(color,power,c.sight.transmission(v));};
    const float sweep=c.time*.27f;
    constexpr int count=48;
    for(int i=0;i<count;++i){
        const float a=i*turn/count;
        const V d=x*std::cos(a)+y*std::sin(a),u=x*(-std::sin(a))+y*std::cos(a);
        const float beatAt=.5f+.5f*std::cos(3.f*a-sweep*5.f);
        const V center=o+d*1.6f;
        if(i%6)panel(c.glow,center,d*.056f,u*.094f,ink(center,neon,.99f+.93f*beatAt));
        if(i%3==0){
            const V tooth=o+d*1.887f;
            panel(c.glow,tooth,d*(i%12?.135f:.245f),u*.037f,ink(tooth,amber,1.46f));
        }
    }
    for(float sign:{-1.f,1.f}){
        auto v=[&](float w,float h){return point(w*sign,h);};
        for(int j=0;j<4;++j){
            const float w=.22f+j*.21f;
            const V col=v(w,-.19f);
            panel(c.glow,col,x*.074f,y*(.361f+.143f*j),ink(col,neon,1.75f));
        }
        const V a=v(.80f,.92f),b=v(.063f,.351f);
        c.glow.quad(a,b,b-y*.245f,a-y*.234f,ink(a,amber,2.f),ink(b,neon,2.45f),
                    ink(b,neon,2.45f),ink(a,amber,2.f));
        const V lip=v(.52f,-1.047f);
        panel(c.glow,lip,x*.46f,y*.042f,ink(lip,amber,1.85f));
        for(int i=0;i<7;++i){
            const V streak=v(2.21f+i*.35f,.23f*std::sin(i*1.8f));
            panel(c.glow,streak,x*.051f,y*(.21f+.61f*beat(i*3.7f)),ink(streak,neon,.73f));
        }
    }
}

inline void siege(const Scene& c){
    const bool won=c.s.phase==RunPhase::Victory;
    for(int i=0;i<RoomCount;++i){
        const Room& room=c.floor.rooms[i];
        const Vec2 center=room.center;
        if(room.radius<7.5f||!visible(c.view,center,12.f))continue;
        const bool crown=i==RoomCount-1;
        const bool dark=won||i<c.s.room;
        const Color neon=dark?mint:rose;
        const V o=at(center,.068f);
        // Each pair rises a storey closer to the final court.
        const float h=crown?5.76f:3.57f+.39f*i;
        for(float sign:{-1.f,1.f}){
            const V seat=o+east*(sign*(crown?5.46f:4.53f))-south*(crown?3.24f:3.76f);
            spire(c,ground(seat),h,crown?1.36f:1.08f,sign,crown,neon);
            if(crown)spire(c,ground(seat+east*(sign*1.95f)+south*1.31f),3.91f,.89f,sign,false,neon);
        }
        if(crown)sun(c,ground(o-south*4.07f),neon);
        const float r=crown?6.98f:5.93f;
        for(int j=0;j<40;++j){
            const float angle=turn*j/40;
            const V x=radial(angle),z=side(x);
            const V rail=o+x*r;
            const float pulse=dark?.17f:.48f+.41f*beat(c.time*1.77f-j*.68f);
            panel(c.solid,rail,x*.121f,z*(.067f*r),basalt);
            panel(c.solid,rail+up*.009f,x*.047f,z*(.062f*r),lit(neon,pulse));
            if(j%5==0){
                panel(c.solid,rail-x*.46f,x*.27f,z*.081f,brass);
                for(float sign:{-1.f,1.f})panel(c.solid,rail-x*.34f+z*(sign*.23f),
                    x*.20f,z*.036f,lit(amber,pulse));
            }
        }
    }
}

inline void draw(Geo& solid,Geo& glow,Geo& mist,std::vector<Light>& lamps,
                 const State& s,const Map& floor,const crowd::View& view,float seconds,bool high){
    const auto& a=s.street;
    const bool raid=s.grid.raid&&s.room>0&&s.room<RoomCount&&s.room==s.vaultRoad;
    if(s.grid.raid&&!raid)return;
    if(!s.siege&&!raid&&(a.kind==StreetKind::None||a.phase==StreetPhase::Quiet))return;
    Scene c{solid,glow,mist,lamps,s,floor,view,seconds,high,{view}};
    c.sight.sample(s,seconds);
    if(raid){shaft(c);return;}
    if(s.siege){siege(c);return;}
    if(a.kind==StreetKind::Convoy){
        if(!a.target){salvage(c);return;}
        for(int i=0;i<s.enemyCount;++i)if(replaces(s,s.enemies[i],floor)){
            convoy(c,s.enemies[i]);break;
        }
        return;
    }
    if(a.kind==StreetKind::Vault){vault(c);return;}
    if(a.phase==StreetPhase::Won||a.phase==StreetPhase::Lost)return;
    if(a.kind==StreetKind::Storm)storm(c);
    if(a.kind==StreetKind::Hunter){
        for(int i=0;i<s.enemyCount;++i){
            const auto& e=s.enemies[i];
            if(e.id==a.target&&a.target&&e.kind==EnemyKind::Elite){hunter(c,e);break;}
        }
    }
    if(a.kind==StreetKind::Bloom&&(s.phase!=RunPhase::Combat||(a.goal&&a.progress>=a.goal)))return;
    if(a.kind==StreetKind::Invasion||a.kind==StreetKind::Bloom){
        if(a.kind==StreetKind::Invasion&&a.phase==StreetPhase::Warning){
            for(int i=0;i<s.enemyCount;++i){
                const auto& e=s.enemies[i];
                if(passenger(a,e)&&visible(view,e.pos,5.9f))lowerGunner(solid,s,e,seconds);
            }
        }
        auto marker=[&](Vec2 p){
            if(a.kind==StreetKind::Bloom)bloom(c,p);
            else drop(c,p);
        };
        marker(a.pos);
        if(a.to!=a.pos)marker(a.to);
    }
}
} // namespace ml::streetArt
