#pragma once
#include "renderer.hpp"
#include "crowd.inl"
#include <initializer_list>

namespace ml::blacksite {
using V=Vector3;
constexpr V up{0,1,0}, right{.70710678f,0,-.70710678f}, front{.70710678f,0,.70710678f};
constexpr Color jade{134,253,200,255}, copper{255,143,80,255}, mint{101,239,178,255};
constexpr Color gold{255,188,66,255}, discharge{231,255,248,255};
constexpr Mat steel({77,91,94,255},0,Surface::Metal), seam({20,29,37,255},0,Surface::Metal);
constexpr Mat brass({189,115,58,255},0,Surface::Metal), ivory({214,198,156,255},0,Surface::Metal);
constexpr Mat rubber({28,31,34,255},0,Surface::Cloth);
inline Mat lit(Color c,float power){return {c,power,Surface::Unlit};}
inline V at(Vec2 p,float h=0){return {p.x,h,p.z};}
inline Vec2 plane(V v){return {v.x,v.z};}
inline float unit(float x){return std::clamp(x,0.f,1.f);}
inline float ease(float x){x=unit(x);return x*x*(3-2*x);}
inline float beat(float t){return .5f+.5f*std::sin(t);}

struct Leg {
    Vec2 key{},along{};
    float span{};
};
struct Beacon { Vec2 pos{},along{}; };
struct Road {
    std::array<Beacon,18> lamps{};
    std::array<Vec2,3> spare{};
    int count{};
    bool set{};
};
struct Station {
    Vec2 pad{},mast{};
    Leg enter{},exit{};
    Road direct{};
};
using Sites=std::array<Station,RoomCount-1>;

// Each site feeds the near fixtures and a second bank of street lights.
// Record this once per static emitter. Exclude the main arena and its fork.
constexpr int arenaFeed=2*(RoomCount-1);
constexpr int circuitCount=arenaFeed+2;
inline int circuit(const Map& map,Vec2 pos){
    int owner=-1;
    float nearest=14.f*14.f;
    for(int i=0;i<RoomCount-1;i++){
        const float d=lengthSq(pos-map.sites[i].center);
        if(map.sites[i].radius>=4.f&&d<nearest){nearest=d;owner=i;}
    }
    if(owner<0)return -1;
    for(const auto& room:map.rooms)if(lengthSq(pos-room.center)<7.f*7.f)return -1;
    return 2*owner+int(nearest>10.f*10.f);
}

// The final court has two independent contactors. Keep the street bank
// assigned to the detour even where the outer edges touch.
inline int fixtureCircuit(const Map& map,Vec2 pos){
    const int street=circuit(map,pos);
    if(street>=0)return street;
    const auto& last=map.rooms.back();
    const Vec2 delta=pos-last.center;
    const float reach=last.radius+1.5f;
    if(last.radius<=0 || lengthSq(delta)>reach*reach)return -1;
    return arenaFeed+int(dot(delta,relayPoint(map,1)-last.center)>0.f);
}

// Power loss persists with the captured-site bits, even after the drive is
// ejected. Only a live transition gets the outgoing flash. Rebuilding, a
// first guest snapshot or a time discontinuity shows the settled street.
struct Outage {
    std::array<unsigned,RoomCount-1> age{};
    std::array<unsigned,2> trip{};
    unsigned ticks{},taken{},cuts{};
    bool ready{};
    void observe(const GridState& grid,bool contract=false,bool won=false){
        const unsigned dt=grid.ticks-ticks;
        for(int i=0;i<RoomCount-1;i++){
            const unsigned bit=1u<<i;
            if(!ready||dt>15||!(grid.taken&bit))age[i]=60;
            else age[i]=(taken&bit)?std::min(60u,age[i]+dt):0;
        }
        const unsigned next=contract?grid.relays:0u;
        for(unsigned i=0;i<2;i++){
            const unsigned bit=1u<<i;
            if(!ready||won||dt>15||!(next&bit))trip[i]=60;
            else trip[i]=(cuts&bit)?std::min(60u,trip[i]+dt):0;
        }
        ready=true;ticks=grid.ticks;taken=grid.taken;cuts=next;
    }
    bool dark(int feed)const{
        if(feed>=arenaFeed)
            return feed<circuitCount&&(cuts&(1u<<(feed-arenaFeed)))&&trip[feed-arenaFeed]>=12;
        return feed>=0&&(taken&(1u<<(feed/2)))&&age[feed/2]>=(feed%2?23u:11u);
    }
};

// Follow the paved centreline, including the right-angle bends at the docks.
// The two exits can initially be almost parallel. Keep their plates on the
// same radius and splay the first few lights into the width of the junction.
inline Road guide(const Map& map,int index,const Leg& spur){
    Road road{};
    const auto& path=map.roads[index];
    if(path.size()<2)return road;
    const Vec2 start=path.front(),toSite=spur.along,side{-toSite.z,toSite.x};
    const float sign=dot(path.back()-start,side)<0?-1.f:1.f;
    const Vec2 first=normalized(path[1]-start);
    const Vec2 heading=dot(first,toSite)>.8f?toSite*.8f+side*(sign*.6f):first;
    road.lamps[road.count++].pos=start+heading*dist(spur.key,start);
    float next=7.f;
    for(std::size_t j=1;j<path.size();j++){
        const Vec2 delta=path[j]-path[j-1];
        const float span=length(delta);
        while(next<span&&road.count<int(road.lamps.size())){
            Vec2 p=path[j-1]+delta*(next/span);
            const float gap=sign*dot(p-start,side);
            if(gap<1.7f){
                const auto shifted=p+side*(sign*(1.7f-gap));
                if(map.walkable(shifted,.85f))p=shifted;
            }
            const float spacing=road.count==1?1.98f:1.58f;
            if(dist(p,path.back())>6.f&&dist(p,road.lamps[road.count-1].pos)>spacing)
                road.lamps[road.count++].pos=p;
            next+=road.count<7?2.f:3.1f;
        }
        next-=span;
    }
    for(int i=0;i<road.count;i++){
        const Vec2 target=i+1<road.count?road.lamps[i+1].pos:path.back();
        road.lamps[i].along=normalized(target-road.lamps[i].pos);
    }
    const Vec2 cross{-heading.z,heading.x};
    road.spare={start+heading*4.6f+cross*1.69f,start+heading*4.6f-cross*1.69f,start+heading*2.86f};
    for(auto& socket:road.spare){
        if(dist(socket,spur.key)<2.8f||!map.walkable(socket,1.32f)||
           (road.count>1&&!map.clearSegment(socket,road.lamps[1].pos,.38f)))
            socket=road.lamps.front().pos;
    }
    return road;
}

// Choose a free socket inside the fork just once as the exit opens
// so collecting a drop cannot slide a sign out from under the player.
inline void placePlate(Road& road,const State& scene){
    if(road.set||!road.count)return;
    road.set=true;
    auto clear=[&](Vec2 where){
        for(int i=0;i<std::clamp(scene.pickupCount,0,MaxPickups);i++){
            const auto& drop=scene.pickups[i];
            const float pad=drop.kind==PickupKind::Cache?.56f:.26f;
            const Vec2 delta=drop.pos-plane(front)*(.12f+pad)-where;
            if(std::abs(dot(delta,plane(right)))<.63f+pad&&std::abs(dot(delta,plane(front)))<.59f+pad)
                return false;
        }
        return true;
    };
    auto& plate=road.lamps.front().pos;
    if(!clear(plate))for(auto socket:road.spare)if(clear(socket)){plate=socket;break;}
}

// The map generator clears both straight service lanes. Put the first switch
// inside the default view of the room centre, even when the tower is far away.
inline Station locate(const Map& map,int road){
    const auto room=map.sites[road];
    if(room.radius<4.f)return {};
    const Vec2 pad=room.center;
    auto leg=[&](Vec2 start){
        const Vec2 along=normalized(pad-start);
        const Vec2 key=start+along*std::min(4.9f,dist(start,pad)*.36f);
        return Leg{key,along,dist(key,pad)};
    };
    Station site{pad,{},leg(map.rooms[road].center),leg(map.rooms[road+1].center)};
    site.direct=guide(map,road,site.enter);
    // Keep the mast to the back of the pad. Prefer the side with space for
    // its footings, leaving both walking lines and existing salvage clear.
    float best=-1;
    for(float x:{1.85f,-1.85f,3.1f,-3.1f,0.f}){
        const Vec2 offset=plane(right)*x-plane(front)*std::sqrt(13.32f-x*x);
        float clearance=5;
        for(const auto& l:{site.enter,site.exit})
            clearance=std::min(clearance,length(offset+l.along*std::max(0.f,-dot(offset,l.along))));
        for(const auto& stash:map.stashes)clearance=std::min(clearance,dist(pad+offset,stash));
        if(clearance>best){best=clearance;site.mast=pad+offset;}
    }
    return site;
}

// All road paint, shutters and power lines stay under boot marks (.121 m)
// and danger borders (.123 m). No warning-coloured circles around a terminal.
struct Face {
    Geo& mesh;
    V o,x=right,y=front*-1.f;
    V p(float a,float b) const {return o+x*a+y*b;}
    void tile(float u,float v,float w,float h,Mat m)const{
        mesh.quad(p(u-w,v-h),p(u+w,v-h),p(u+w,v+h),p(u-w,v+h),m);
    }
    void line(Vec2 a,Vec2 b,float width,Mat m)const{
        const Vec2 t=normalized(b-a)*(width*.5f),s{-t.z,t.x};
        a-=t;b+=t;
        mesh.quad(p(a.x-s.x,a.z-s.z),p(b.x-s.x,b.z-s.z),p(b.x+s.x,b.z+s.z),p(a.x+s.x,a.z+s.z),m);
    }
    void streak(std::initializer_list<Vec2> pts,float width,Mat m)const{
        // Share the bevel between successive strokes. Overlapping square
        // ends would leave barbs on the bolt and the three turbine vanes.
        auto normal=[](Vec2 d){return normalized(Vec2{-d.z,d.x});};
        auto joint=[&](Vec2 n,Vec2 next){
            const auto bisect=normalized(n+next);
            return bisect*(width*.5f/std::max(.48f,dot(n,bisect)));
        };
        auto a=pts.begin();
        const bool loop=pts.end()[-1]==*a;
        const Vec2 first=normal(a[1]-a[0]);
        Vec2 side=loop?joint(first,normal(*a-pts.end()[-2])):first*(width*.5f);
        for(auto b=a+1;b!=pts.end();++b){
            const auto n=normal(*b-*a);
            const auto end=joint(n,b+1!=pts.end()?normal(b[1]-b[0]):loop?first:n);
            mesh.quad(p(a->x-side.x,a->z-side.z),p(b->x-end.x,b->z-end.z),
                      p(b->x+end.x,b->z+end.z),p(a->x+side.x,a->z+side.z),m);
            a=b;side=end;
        }
    }
    void disc(float u,float v,float w,float h,Mat m)const{
        V a=p(u+w,v);
        for(int i=1;i<=10;i++){
            const float t=i*PI*.2f;
            const auto b=p(u+w*std::cos(t),v+h*std::sin(t));
            mesh.tri(p(u,v),a,b,m);a=b;
        }
    }
};

inline void emblem(Face f,Drive d,Mat m){
    switch(d){
    case Drive::Wire:
        for(float s:{-1.f,1.f})f.tile(.75f*s,0,.084f,.48f,m);
        f.streak({{.24f,.83f},{-.32f,.03f},{.32f,.03f},{-.24f,-.83f}},.195f,m);
        break;
    case Drive::Mortar:
        for(float s:{-1.f,1.f}){
            f.line({.45f*s,.39f},{.45f*s,.71f},.128f,m);
            f.line({.34f*s,-.49f},{.68f*s,-.26f},.135f,m);
        }
        f.tile(0,.34f,.192f,.35f,m);
        f.mesh.tri(f.p(-.192f,0),f.p(.192f,0),f.p(0,-.33f),m);
        f.tile(0,-.73f,.66f,.078f,m);
        break;
    case Drive::Graft:
        f.streak({{0,-.72f},{-.74f,.08f},{-.74f,.44f},{-.5f,.69f},{-.24f,.69f},{0,.43f},
                  {.24f,.69f},{.5f,.69f},{.74f,.44f},{.74f,.08f},{0,-.72f}},.16f,m);
        f.streak({{-.93f,0},{-.27f,0},{-.13f,.16f},{.06f,-.21f},{.21f,0},{.93f,0}},.098f,m);
        break;
    case Drive::Lens:
        f.streak({{-.78f,-.58f},{0,.8f},{.78f,-.58f},{-.78f,-.58f}},.158f,m);
        f.line({-.95f,.08f},{-.07f,.08f},.14f,m);
        for(float s:{-1.f,1.f})f.line({0,.08f},{.88f,.08f+s*.29f},.12f,m);
        break;
    case Drive::Hunter:
        for(float s:{-1.f,1.f}){
            f.disc(.235f*s,.54f,.166f,.239f,m);
            f.disc(.653f*s,.24f,.157f,.208f,m);
            f.disc(.28f*s,-.451f,.263f,.215f,m);
        }
        f.disc(0,-.27f,.36f,.33f,m);
        break;
    case Drive::Vortex:
        for(int i=0;i<3;i++){
            auto q=[&](float step,float r){return dir(i*PI*2.f/3.f+step)*r;};
            f.streak({q(0,.83f),q(.48f,.77f),q(1,.63f),q(1.58f,.43f),q(1.86f,.27f)},.165f,m);
        }
        f.disc(0,0,.14f,.14f,m);break;
    case Drive::None:
        f.streak({{-.61f,0},{-.16f,-.44f},{.66f,.51f}},.22f,m);break;
    }
}

struct Power {
    Drive drive;
    bool open,raid,taken,returning,nearby;
    float hold,time;
    unsigned age=60;
    int guards{};
    Color hue()const{return raid?copper:taken?mint:jade;}
    float live()const{return open?1.f:raid?.54f:0;}
    Mat lamp(float strength=1)const{return lit(hue(),taken?.014f:.075f+live()*strength);}
    float frontEdge()const{return 2.f+.55f*age;}
    float surge(float distance)const{
        if(!taken||age>=32)return 0;
        return ease(1.f-std::abs(distance-frontEdge())/2.1f)*ease((32.f-age)/7.f);
    }
};
inline Power power(const State& s,int road,const Map& map,float seconds,unsigned age=60){
    const bool current=road==s.room-1;
    const bool taken=(s.grid.taken&(1u<<road))!=0;
    const bool raid=current&&s.grid.raid&&s.phase==RunPhase::Combat&&!taken;
    const bool open=current&&siteOpen(s);
    bool nearby=false;
    if(open)for(int slot=0;slot<MaxPlayers;slot++){
        const auto& p=s.players[slot];
        if(!p.active||lengthSq(p.pos-map.sites[road].center)>terminalReach*terminalReach)continue;
        if(interactionTarget(s,map,slot)==Interaction::Terminal){nearby=true;break;}
    }
    const bool returning=current&&taken&&s.phase==RunPhase::Travel;
    return {routeDrive(s,road),open,raid,taken,returning,nearby,
            open?unit(float(s.grid.hold)/terminalHoldTicks(s)):0.f,seconds,age,
            raid?std::min(10,s.remaining+s.reinforcements):0};
}

inline bool visible(const crowd::View& view,Vec2 point,float extent){
    const auto delta=at(point)-view.center;
    return std::abs(Vector3DotProduct(delta,view.right))<view.halfX+extent
        && std::abs(Vector3DotProduct(delta,view.up))<view.halfY+extent;
}

// Bolt the number to the floor in the same orientation as the sector
// stencils. Direction belongs to the arrows, never to rotated lettering.
inline void sector(Geo& g,Vec2 pos,int number){
    Face f{g,at(pos,.099f)};
    auto plate=[&](float w,float h,Mat m){
        constexpr float trim=.19f;
        f.tile(0,0,w-trim,h,m);
        for(float s:{-1.f,1.f})g.quad(f.p(s*(w-trim),-h),f.p(s*w,trim-h),
            f.p(s*w,h-trim),f.p(s*(w-trim),h),m);
    };
    plate(.964f,.848f,brass);
    f.o.y+=.005f;plate(.896f,.78f,seam);
    f.o.y+=.008f;
    const Mat ink=lit(gold,1.78f);
    for(float s:{-1.f,1.f})f.tile(.812f*s,0,.042f,.383f,lit(gold,.89f));
    f.streak({{-.57f,-.39f},{-.57f,.39f},{-.47f,.5f},{-.24f,.5f},{-.14f,.39f},
              {-.14f,-.39f},{-.24f,-.5f},{-.47f,-.5f},{-.57f,-.39f}},.132f,ink);
    switch(number){
    case 2:f.streak({{.086f,.5f},{.59f,.5f},{.59f,0},{.15f,0},{.15f,-.5f},{.658f,-.5f}},.136f,ink);break;
    case 3:f.streak({{.086f,.5f},{.59f,.5f},{.59f,-.5f},{.086f,-.5f}},.136f,ink);
           f.tile(.361f,0,.19f,.068f,ink);break;
    case 4:f.streak({{.15f,.568f},{.15f,-.078f},{.61f,-.078f}},.136f,ink);
           f.tile(.59f,0,.068f,.568f,ink);break;
    case 5:f.streak({{.658f,.5f},{.15f,.5f},{.15f,0},{.59f,0},{.59f,-.5f},{.086f,-.5f}},.136f,ink);break;
    }
}
inline void chevrons(Face f,Mat signal){
    for(float v:{-.221f,.221f}){
        const std::initializer_list<Vec2> points{{-.53f,v-.205f},{0,v+.155f},{.53f,v-.205f}};
        f.streak(points,.298f,seam);
        f.o.y+=.006f;f.streak(points,.151f,signal);
        f.o.y-=.006f;
    }
}
inline void highway(Geo& g,const crowd::View& view,const Road& road,int sectorNumber){
    for(int i=0;i<road.count;i++){
        const auto& bulb=road.lamps[i];
        if(!visible(view,bulb.pos,1.31f))continue;
        if(!i){sector(g,bulb.pos,sectorNumber);continue;}
        const auto along=at(bulb.along);
        Face f{g,at(bulb.pos,.107f),{-along.z,0,along.x},along};
        if(i%3==1)chevrons(f,lit(gold,1.64f));
        else {
            f.tile(0,0,.174f,.664f,seam);
            f.o.y+=.006f;f.tile(0,0,.079f,.566f,lit(gold,1.47f));
        }
    }
}

// A pair of ceramic blades brackets the road switch. The second pair is
// farther down the actual spur. Only the active direction chases with light.
inline void cable(Geo& g,std::vector<Light>& lamps,const crowd::View& view,const Leg& l,const Power& on,bool entry){
    const V a=at(l.key),along=at(l.along),across{-along.z,0,along.x};
    const bool forward=entry&&on.open,back=!entry&&on.returning&&on.age>=23;
    const Mat signal=back?lit(gold,1.64f):lit(on.hue(),forward?1.93f:.047f);
    // Discharge along the actual conductors. Once both banks are dark, an
    // independent battery keeps the return markers available to the crew.
    const float edge=on.frontEdge();
    if(on.taken&&on.age<32&&edge<l.span){
        const V spot=a+along*(l.span-edge)+up*.9f;
        if(visible(view,plane(spot),4.f))
            lamps.push_back({spot,discharge,4.8f,5.9f*on.surge(edge)*ease((l.span-edge)*.5f)});
    }
    // A continuous insulated bed joins the switch and the hatch even when
    // the generator changes the spur length or throws sand across the lane.
    const float span=l.span-.74f-1.54f;
    const int links=std::max(1,int(std::round(span/1.25f)));
    const float half=.5f*span/links;
    for(int i=0;i<links;i++){
        const float k=.74f+(2*i+1)*half;
        const V origin=a+along*k;
        if(!visible(view,plane(origin),1.6f)||half<=.02f)continue;
        const float wave=forward?beat(-k*1.39f+on.time*5.8f):0;
        const float pulse=wave*wave*wave*wave;
        // Dip below the two sockets. In particular, the lamp must not cut
        // through a moving jaw on a spur arriving from either side.
        const float aHeight=i==0?.059f:.098f,bHeight=i==links-1?.046f:.098f;
        Face rail{g,origin+up*((aHeight+bHeight)*.5f),across,along+up*((bHeight-aHeight)/(2.f*half))};
        rail.tile(0,0,.139f,half,seam);
        for(float s:{-1.f,1.f}){
            const V a0=rail.p(.139f*s,-half),a1=rail.p(.139f*s,half);
            g.quad(a0,a1,a1-up*.1f,a0-up*.1f,rubber);
        }
        rail.o.y+=.004f;
        for(float s:{-1.f,1.f})rail.tile(.103f*s,0,.023f,half,brass);
        rail.o.y+=.004f;
        const float flash=on.surge(l.span-k);
        const float level=forward?.37f+1.81f*pulse:back?1.49f:on.taken?.009f:.04f;
        rail.tile(0,0,(back?.067f:.043f)+.056f*flash,half,
                  flash>.01f?lit(discharge,level+6.8f*flash):lit(back?gold:on.hue(),level));
        rail.o.y+=.003f;
        if(i)rail.tile(0,-half,.158f,.052f,steel);
        if(back&&(links-i)%5==2&&i>1)
            chevrons({g,at(plane(origin),.112f),across,along*-1.f},signal);
    }
    if(!forward&&!back)return;
    for(int i=0;i<2;i++){
        const V pos=a+along*(i*3.72f);
        if(!visible(view,plane(pos),1.64f))continue;
        Face bars{g,pos+up*.095f,across,along};
        const float r=i?.41f:1.f;
        for(float s:{-1.f,1.f}){
            bars.tile(s*r,0,.146f,.61f,seam);
            bars.o.y+=.004f;bars.tile(s*r,0,.11f,.55f,ivory);
            bars.o.y+=.004f;bars.tile(s*r,.06f,.074f,.324f,signal);
            bars.o.y-=.008f;
        }
        if(!i){
            Face badge{g,pos+up*.103f};
            badge.disc(0,0,.82f,.82f,steel);
            badge.o.y+=.006f;badge.disc(0,0,.746f,.746f,seam);
            badge.o.y+=.008f;
            if(entry)emblem({g,badge.o,right*.64f,front*-.69f},on.taken?Drive::None:on.drive,signal);
            else for(float v:{-.24f,.18f})Face{g,badge.o,across,along}.streak(
                {{-.32f,v+.15f},{0,v-.12f},{.32f,v+.15f}},.105f,signal);
        }
    }
}

inline void hatch(Geo& g,std::vector<Light>& lamps,const Station& site,const Power& on){
    const V pad=at(site.pad);
    const float wave=beat(on.time*3.8f);
    const float f=on.hold;
    const Mat key=on.taken?lit(mint,1.07f+2.9f*on.surge(2.f)):
        on.raid?lit(copper,.11f):on.lamp(1.29f+.31f*wave+f*.91f);
    const V to=Vector3Normalize(at(site.mast)-pad),side{-to.z,0,to.x};
    for(float s:{-1.f,1.f}){
        Face pipe{g,pad+to*2.46f+side*(s*.147f)+up*.054f,side,to};
        pipe.tile(0,0,.12f,1.29f,rubber);
        pipe.o.y+=.008f;pipe.tile(0,0,.084f,1.29f,brass);
        const float trip=on.surge(3.f);
        pipe.o.y+=.008f;pipe.tile(0,0,.042f+.036f*trip,1.29f,trip>.01f?lit(discharge,5.f*trip):on.lamp(.32f+.9f*f));
    }
    g.tube(pad-up*.01f,pad+up*.076f,1.62f,1.55f,seam,12);
    g.tube(pad+up*.076f,pad+up*.083f,1.37f,1.32f,brass,12);
    g.tube(pad+up*.083f,pad+up*.09f,1.21f,1.18f,seam,12);
    emblem({g,pad+up*.101f,right*.98f,front*-1.1f},on.taken?Drive::None:on.drive,key);

    for(float s:{-1.f,1.f}){
        // Long jaws retract as the drive is unlocked. Both bands follow
        // the host's charge fraction for solo and assisted holds.
        const float gap=1.31f+(on.taken?.39f*ease(on.age/9.f):on.nearby?.11f+.27f*ease(f):0.f);
        Face jaw{g,pad+up*.092f+right*(s*gap)};
        jaw.tile(0,0,.245f,.84f,rubber);
        jaw.o.y+=.005f;jaw.tile(0,0,.19f,.805f,ivory);
        jaw.o.y+=.005f;jaw.tile(0,0,.137f,.604f,seam);
        jaw.o.y+=.006f;
        for(int i=0;i<5;i++){
            float progress=unit(5*f-i);
            const float y=(i-2)*.239f;
            const float trip=on.surge(2.f+std::abs(i-2));
            // The final ten guards each own one live contact. Reinforcements
            // already in the queue count until they too have been cleared.
            const Mat indicator=trip>.04f?lit(discharge,4.f*trip):
                on.raid?lit(copper,2*i+int(s>0)<on.guards?.57f:.008f):
                f>0?lit(jade,.048f):on.lamp(.34f+(on.nearby?.97f:.35f)*wave);
            jaw.tile(0,y,.094f,.084f,indicator);
            // Fill by length. Bloom would make a half-charged cell look full.
            if(progress>0){
                jaw.o.y+=.003f;
                jaw.tile(0,y-.084f*(1-progress),.094f,.084f*progress,lit(jade,3.1f));
                jaw.o.y-=.003f;
            }
        }
        for(float v:{-1.f,1.f})jaw.tile(0,.71f*v,.057f,.045f,steel);
        Face sill{g,pad+front*(s*1.349f)+up*.093f};
        sill.tile(0,0,.68f,.139f,steel);
        sill.o.y+=.004f;
        for(int k=-3;k<=3;k++)sill.line({.17f*k-.031f,-.063f},{.17f*k+.031f,.063f},.072f,seam);
        if(on.open){
            // End caps sit between the sliding side jaws. Full brightness
            // means someone can use the terminal at this instant.
            Face corner{g,pad+front*(s*(terminalReach-.066f))+up*.116f};
            corner.streak({{-.55f,.15f*s},{-.37f,0},{.37f,0},{.55f,.15f*s}},.077f,
                          on.lamp(on.nearby?1.8f:.3f+.21f*wave));
        }
    }
    if(on.live()>0)lamps.push_back({pad+up*.88f,on.hue(),3.9f,on.live()*(1.65f+.61f*wave+2.1f*f)});
}

// Each mast carries the mechanism described by its drive. The socket stays
// in the world after extraction, with its two empty forks still visible.
inline void mechanism(Geo& g,V socket,const Power& on){
    const float t=on.time;
    const float run=on.open||on.raid?1.f:0.f;
    const float phase=on.raid?2.f*t:t;
    const Mat core=on.lamp(1.96f+.51f*beat(phase*3.f)+on.hold*1.54f);
    const Mat shell=on.lamp(.47f);
    auto p=[&](float x,float y,float z=0){return socket+right*x+up*y+front*z;};
    auto box=[&](V v,float w,float h,float d,Mat m){g.obox(v,right*w,up*h,front*d,m);};
    switch(on.drive){
    case Drive::Wire: {
        // Porcelain bushings, opposing electrodes and a jumping filament.
        box(p(0,.17f),.91f,.12f,.26f,steel);
        for(float s:{-1.f,1.f}){
            const float x=.73f*s;
            g.tube(p(x,.19f),p(x,1.53f),.125f,.096f,brass);
            for(int i=0;i<4;i++){
                const float y=.25f+i*.24f;
                g.tube(p(x,y),p(x,y+.137f),.264f,.145f,ivory,7);
            }
            g.tube(p(.94f*s,.19f),p(1.09f*s,.89f),.034f,.034f,rubber,5);
            g.tube(p(1.09f*s,.89f),p(x,1.25f),.034f,.036f,rubber,5);
            g.tube(p(x,1.23f),p(x,1.44f),.21f,.21f,shell);
            g.sphere(p(x,1.58f),.239f,steel,8,4);
            g.tube(p(x,1.74f),p(x,1.81f),.178f,.079f,brass,7);
            g.tube(p(x,1.56f),p(.39f*s,1.56f),.137f,.058f,core,6);
        }
        for(int i=-2;i<=2;i++)box(p(i*.15f,.18f,.27f),.052f,.068f,.026f,brass);
        if(run){
            Face wire{g,p(0,1.55f,.065f),right,up};
            float flicker=.12f*std::sin(t*22.f);
            wire.streak({{-.4f,0},{-.15f,.12f+flicker},{.05f,-.21f},{.18f,.066f-flicker},{.4f,0}},.049f,core);
        }
        break;
    }
    case Drive::Mortar: {
        // A three-barrel salvo rack with recessed bores and sliding collars.
        g.tube(p(-.96f,.35f),p(.96f,.35f),.285f,.285f,brass);
        for(int i=-1;i<=1;i++){
            const V axis=Vector3Normalize(up+right*(.26f*i)-front*.08f);
            const V base=p(.61f*i,.26f);
            const V rim=base+axis*(1.43f-.23f*std::abs(i)+run*.16f*beat(3.f*t+i*2.f));
            g.tube(base,rim,.29f,.279f,steel);
            g.tube(base+axis*.31f,base+axis*.77f,.327f,.312f,ivory);
            g.tube(base+axis*.53f,base+axis*.62f,.334f,.332f,brass);
            g.tube(rim-axis*.18f,rim,.34f,.34f,brass);
            g.tube(rim,rim+axis*.091f,.32f,.318f,core);
            g.tube(rim+axis*.091f,rim+axis*.124f,.245f,.214f,rubber);
        }
        break;
    }
    case Drive::Graft: {
        // Two pump chambers alternately squeeze into a common intake.
        const float stroke=run*std::pow(beat(phase*5.4f),3.f);
        const Mat tank({39,77,91,255},.21f*run,Surface::Glass);
        for(float s:{-1.f,1.f}){
            const V tube=p(s*.768f,.31f,-.1f),elbow=p(s*.768f,1.48f,-.1f);
            g.tube(p(0,.24f),tube,.09f,.09f,brass);
            g.tube(tube,elbow,.112f,.112f,steel);
            g.tube(elbow,p(s*.31f,1.7f),.12f,.14f,brass);
            g.tube(p(s*.31f,1.7f),p(s*.31f,1.1f),.14f,.14f,ivory);
            const float radius=.41f+.09f*stroke*s;
            g.ellipsoid(p(.297f*s,1.07f,.09f),{radius,.52f,radius},tank,9,5);
            g.tube(p(.768f*s,.65f,-.1f),p(.768f*s,.82f,-.1f),.14f,.14f,brass);
            g.tube(p(.768f*s,1.15f,-.1f),p(.768f*s,1.26f,-.1f),.14f,.14f,ivory);
            g.tube(p(.86f*s,.51f),p(.86f*s,.51f+.67f*stroke),.048f,.048f,core,5);
        }
        g.tube(p(0,.19f,.12f),p(0,.94f,.12f),.1f,.585f,tank,9);
        box(p(0,1.15f,.61f),.697f,.24f,.041f,seam);
        Face{g,p(0,1.15f,.66f),right,up}.streak(
            {{-.61f,0},{-.31f,0},{-.12f,.24f},{.08f,-.2f},{.26f,0},{.61f,0}},.066f,core);
        break;
    }
    case Drive::Lens: {
        // A suspended cut prism. One incoming ray resolves into three.
        const V a=p(0,1.98f),b=p(-.91f,.37f),c=p(.91f,.37f);
        const V apex=p(run*.27f*std::sin(phase*2.5f),.92f,.61f);
        const Mat glass({158,212,228,255},.34f*run,Surface::Glass);
        g.tri(a,b,apex,glass,steel,shell);g.tri(b,c,apex,seam,glass,shell);
        g.tri(c,a,apex,glass,seam,glass);
        for(const V v:{a,b,c})g.tube(v,apex,.035f,.021f,shell,5);
        for(const V v:{b,c}){
            g.tube(v,a,.074f,.036f,ivory,5);
            g.tube(v,socket,.134f,.19f,brass,5);
        }
        g.tube(b,c,.048f,.048f,shell,5);
        if(run){
            const V emitter=p(-1.16f,.97f,.63f);
            g.tube(p(-1.16f,.42f,.39f),emitter,.059f,.09f,steel,5);
            g.tube(emitter,apex,.048f,.04f,lit(discharge,2.12f),5);
            constexpr Color spectrum[]{{125,173,255,255},jade,{255,143,163,255}};
            for(int i=0;i<3;i++){
                const V end=p(1.22f,.92f+(i-1)*.48f,.65f);
                g.tube(apex,end,.029f,.04f,lit(spectrum[i],2.18f),5);
            }
        }
        g.sphere(apex,.12f,core,6,4);break;
    }
    case Drive::Hunter: {
        // Directional receivers above a ridged ceramic skull and moving nose.
        const float pan=run*.27f*std::sin(phase*2.1f);
        const V nose=p(pan,.57f,.74f);
        const V brow=p(pan*.33f,1.49f,.11f),ridge=p(pan*.67f,1.22f,.58f);
        for(float s:{-1.f,1.f}){
            const V cheek=p(.49f*s,.83f);
            const V ear=p(.87f*s,1.77f+.15f*s*pan,-.24f);
            g.tube(cheek,ear,.302f,.058f,ivory,5);
            g.tube(cheek+front*.279f,ear+front*.031f,.103f,.021f,shell,4);
            g.tube(cheek,nose,.367f,.183f,steel,5);
            const V temple=p(.59f*s,1.16f,.19f);
            g.tri(brow,temple,ridge,ivory,steel,ivory);
            g.tri(ridge,temple,nose,ivory,ivory,brass);
            g.tube(p(.56f*s,.98f,.369f),p(.14f*s+pan,.77f,.692f),.074f,.059f,core,5);
            g.tube(p(.24f*s+pan,.62f,.65f),p(.19f*s+pan,.25f,.772f),.075f,.021f,ivory,5);
        }
        g.tube(p(0,.55f),p(0,1.1f),.54f,.43f,seam,6);
        g.tube(ridge,nose,.083f,.058f,ivory,5);
        box(nose,.217f,.129f,.18f,seam);
        g.tube(p(0,.17f),nose-up*.19f,.278f,.143f,ivory,6);break;
    }
    case Drive::Vortex: {
        // Forward-canted turbine. The vanes wind into a dark central throat.
        const V axis=Vector3Normalize(front+up*.77f),sky=Vector3CrossProduct(axis,right);
        const V hub=p(0,.99f);
        g.tube(hub-axis*.205f,hub,.827f,.94f,brass,14);
        g.tube(hub,hub+axis*.042f,.83f,.83f,seam,14);
        for(int i=0;i<7;i++){
            const float a=i*2*PI/7+run*phase*.83f;
            auto tip=[&](float b,float r){return hub+(right*std::cos(a+b)+sky*std::sin(a+b))*r;};
            const V root=tip(0,.271f)+axis*.16f,lead=tip(.43f,.94f)+axis*.23f,tail=tip(.83f,.871f)+axis*.064f;
            g.quad(root,lead,tail,tip(.37f,.29f)+axis*.065f,brass,ivory,ivory,steel);
            g.tube(lead,tail,.04f,.04f,ivory,4);
            g.tube(root,lead,.044f,.039f,core,4);
        }
        g.tube(hub,hub+axis*.28f,.31f,.392f,shell,10);
        g.tube(hub+axis*.28f,hub+axis*.305f,.316f,.294f,seam,10);
        break;
    }
    case Drive::None:break;
    }
}


// These are retractable lifts, never additional collision. Slide a mast
// underground if it would cover any diver from boots to helmet. Use the
// camera's ground direction so this works in rotated and close-up views.
inline float clearance(const State& state,const crowd::View& view,Vec2 base){
    const Vec2 back=normalized(plane(view.up));
    const float shadow=4.f*view.up.y/std::max(.1f,view.floorScale);
    float gap=4.f;
    for(const auto& actor:state.players)if(actor.active){
        const Vec2 delta=actor.pos-base;
        const Vec2 side=delta-back*std::clamp(dot(delta,back),0.f,shadow);
        gap=std::min(gap,length(side));
    }
    return ease((gap-1.64f)/1.19f);
}

inline void tower(Geo& g,std::vector<Light>& lamps,Vec2 base,const Power& on,float lift){
    const V foot=at(base);
    g.tube(foot,foot+up*.086f,1.02f,.953f,steel,10);
    g.tube(foot+up*.086f,foot+up*.098f,.791f,.791f,seam,10);
    if(lift<=0)return;
    const float drop=(1.f-lift)*4.17f;
    const V seat=foot-up*drop;
    const V socket=seat+up*(on.taken?1.16f-.48f*ease(on.age/12.f):on.raid?1.16f:on.open?1.73f+.22f*on.hold:1.29f);
    auto box=[&](V v,float w,float h,float d,Mat m){g.obox(v,right*w,up*h,front*d,m);};
    for(float s:{-1.f,1.f}){
        const V rest=seat+right*(.59f*s),tip=socket+right*(.45f*s);
        g.tube(rest,tip,.169f,.101f,steel,6);
        g.tube(rest+front*.21f,tip+front*.173f,.051f,.04f,on.lamp(1.54f),5);
        g.tube(rest+up*.04f,rest+up*.49f,.286f,.223f,brass,6);
        box(tip,.134f,.219f,.331f,ivory);
        box(tip+front*.336f,.089f,.061f,.026f,on.lamp(2.f));
        const V lug=rest+up*.337f+front*.23f;
        box(lug,.145f,.18f,.049f,steel);
        for(float h:{-.08f,.08f})box(lug+up*h+front*.053f,.104f,.025f,.008f,brass);
        const V bend=rest+up*.22f+right*(s*.31f)-front*.14f;
        g.tube(lug,bend,.044f,.046f,rubber,5);
        g.tube(bend,tip-front*.23f,.045f,.045f,rubber,5);
    }
    g.tube(seat,socket,.36f,.31f,seam,8);
    for(int i=0;i<3;i++)box(seat+up*(.17f+.148f*i)+front*.331f,.295f,.045f,.058f,steel);
    if(!on.taken){
        box(socket,.661f,.114f,.33f,brass);
        box(socket+front*.337f,.33f,.061f,.035f,on.lamp(1.71f));
    }
    // The charge tears free of the two bus bars. Keep the small ballistic
    // fragments above the socket, well away from floor attack shapes.
    if(on.taken&&on.age<23&&lift>.85f){
        for(int i=0;i<16;i++){
            const float t=(float(on.age)-float(i%5))/60.f;
            if(t<=0)continue;
            const float side=i%2?1.f:-1.f;
            const V speed=right*(side*(1.7f+.64f*(i%4)))+up*(3.1f+.6f*(i%6))+front*(float(i%7)-3.f)*.39f;
            const V emitter=seat+up*1.16f+right*(side*.39f);
            auto pos=[&](float u){return emitter+speed*u-up*(15.5f*u*u);};
            const V tail=pos(std::max(0.f,t-.037f)),head=pos(t);
            const V w=Vector3Normalize(Vector3CrossProduct(head-tail,front+up))*.02f;
            g.quad(tail-w,head-w,head+w,tail+w,lit(i%3?discharge:copper,5.4f*ease((.38f-t)*6.f)));
        }
    }
    if(!on.taken&&drop<4.f)mechanism(g,socket,on);
    if(on.live()>0&&lift>.5f)
        lamps.push_back({foot+up*1.15f+front*.55f,on.hue(),3.34f,ease((lift-.5f)*2.f)*on.live()*1.84f});
}

inline void draw(Sites& sites,const Map& map,Geo& g,std::vector<Light>& lamps,const State& scene,
                 const crowd::View& view,float seconds,const Outage& outage={}){
    for(int i=0;i<RoomCount-1;i++){
        auto& site=sites[i];
        if(site.enter.span<=0)continue;
        const auto on=power(scene,i,map,seconds,outage.ready?outage.age[i]:60u);
        if(on.open||on.returning){
            placePlate(site.direct,scene);
            highway(g,view,site.direct,i+2);
        }
        for(const auto& leg:{site.enter,site.exit}){
            const Vec2 mid=(site.pad+leg.key)*.5f;
            if(visible(view,mid,leg.span*.5f+4.8f))cable(g,lamps,view,leg,on,leg.key==site.enter.key);
        }
        if(visible(view,site.pad,4.f))hatch(g,lamps,site,on);
        const float pad=2.f+4.f*std::max({1.f,std::abs(view.sunX),std::abs(view.sunY)});
        if(visible(view,site.mast,pad))tower(g,lamps,site.mast,on,clearance(scene,view,site.mast));
    }
}
} // namespace ml::blacksite
