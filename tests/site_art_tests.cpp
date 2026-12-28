#include "blacksite.inl"
#include "atmosphere.hpp"
#include "fx.hpp"
#include <rlgl.h>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

using namespace ml;
namespace {
namespace art=ml::blacksite;

crowd::View viewOf(Vec2 p){
    auto camera=isometricCamera(p,12.55f,1.07f);
    const auto axis=Vector3Normalize(camera.position-camera.target);
    return {camera,16.f/9,art::right,Vector3CrossProduct(axis,art::right),atmosphereFor(Theme::Salt).sun};
}

// A taller mast alone cannot advertise a detour outside the regular view.
// Fit the entire entrance switch at the turn and three metres down the road.
void approaches(){
    for(unsigned seed=24017;seed<=24032;seed++){
        const auto map=generateMap(seed);
        for(int i=0;i<RoomCount-1;i++){
            const auto site=art::locate(map,i);
            const auto p=map.rooms[i].center;
            const auto forward=normalized(map.roads[i][1]-p);
            assert(site.enter.span>0&&site.exit.span>0);
            assert(art::visible(viewOf(p),site.enter.key,-1.34f));
            assert(art::visible(viewOf(p+forward*3.f),site.enter.key,-1.34f));
            assert(map.walkable(site.enter.key,1.25f)&&map.walkable(site.exit.key,1.25f));
            assert(map.walkable(site.mast,1.25f));
            assert(art::circuit(map,site.enter.key)==-1&&art::circuit(map,site.exit.key)==-1);
            assert(art::circuit(map,site.pad)==2*i);
            auto route=site.direct;
            assert(route.count>=4);
            const auto plate=route.lamps.front().pos;
            for(auto socket:route.spare){
                assert(dist(socket,site.enter.key)>2.7f&&map.walkable(socket,1.32f));
                assert(art::visible(viewOf(p),socket,-1.34f));
                assert(map.clearSegment(socket,route.lamps[1].pos,.38f));
            }
            for(int j=1;j<route.count;j++){
                const auto& before=route.lamps[j-1];
                const auto& lamp=route.lamps[j];
                assert(dist(before.pos,lamp.pos)>1.57f&&map.walkable(lamp.pos,.67f));
                assert(map.clearSegment(before.pos,lamp.pos,.38f));
                assert(lengthSq(lamp.along)>.99f);
            }
            State drops{};
            drops.pickupCount=1;drops.pickups[0].kind=PickupKind::Heal;drops.pickups[0].pos=plate;
            art::placePlate(route,drops);
            const Vec2 spare=route.lamps.front().pos;
            assert(spare!=plate);
            drops.pickupCount=0;
            art::placePlate(route,drops);
            assert(route.lamps.front().pos==spare);
        }
    }
}

void signals(){
    const auto m=generateMap(24017);
    const auto site=art::locate(m,0);
    Geo mesh;
    std::vector<Light> lamps;
    auto glowing=[&](Color c){
        return std::any_of(mesh.vertices.begin(),mesh.vertices.end(),[=](const Vertex& v){
            return v.emission>1.f&&v.color.r==c.r&&v.color.g==c.g&&v.color.b==c.b;
        });
    };
    art::highway(mesh,viewOf(m.rooms[0].center),site.direct,2);
    assert(glowing(art::gold)&&!glowing(art::jade));
    for(const auto& v:mesh.vertices)assert(v.pos.y<.12f);
    State s{};
    s.room=1;s.phase=RunPhase::Travel;
    auto test=[&](bool entry){
        mesh.clear();
        art::cable(mesh,lamps,viewOf(site.pad),entry?site.enter:site.exit,art::power(s,0,m,0),entry);
    };
    test(true);
    assert(glowing(art::jade)&&!glowing(art::gold));
    s.phase=RunPhase::Combat;s.grid.raid=true;
    test(true);
    assert(!glowing(art::jade)&&!glowing(art::gold)&&!glowing(art::copper));
    s.phase=RunPhase::Travel;s.grid.raid=false;s.grid.taken=1;
    test(false);
    assert(glowing(art::gold)&&!glowing(art::jade)&&lamps.empty());
    test(true);
    assert(!glowing(art::gold)&&!glowing(art::jade));
}

void shutdown(){
    GridState grid{};
    grid.ticks=400;
    art::Outage power{};
    power.observe(grid);
    assert(!power.dark(-1)&&!power.dark(0));
    grid.taken=1;
    power.observe(grid);
    assert(power.age[0]==0&&!power.dark(0));
    grid.ticks+=11;
    power.observe(grid);
    assert(power.dark(0)&&!power.dark(1));
    grid.ticks+=12;
    power.observe(grid);
    assert(power.dark(0)&&power.dark(1)&&!power.dark(2));
    const auto age=power.age;
    power.observe(grid);
    assert(power.age==age); // paused and repeated frames
    grid.taken=7;
    grid.ticks+=40;
    power.observe(grid);
    assert(power.dark(0)&&power.dark(5)&&!power.dark(6)); // first drive ejected
    art::Outage guest{};
    guest.observe(grid);
    assert(guest.dark(0)&&guest.dark(5)&&guest.age[2]==60);
    grid={};
    power.observe(grid);
    assert(!power.dark(0)&&!power.dark(5));

    // The same two banks drive mesh emission, reflected panels, and bulbs.
    const auto map=generateMap(24017);
    const auto left=art::fixtureCircuit(map,relayPoint(map,0));
    const auto right=art::fixtureCircuit(map,relayPoint(map,1));
    assert(left==art::arenaFeed&&right==left+1);
    grid.relays=1;power.observe(grid,true);
    assert(!power.dark(left)&&!power.dark(right));
    grid.ticks+=12;power.observe(grid,true);
    assert(power.dark(left)&&!power.dark(right));
    grid.relays=3;power.observe(grid,true);
    assert(power.dark(left)&&!power.dark(right));
    art::Outage late{};
    late.observe(grid,true);
    assert(late.dark(left)&&late.dark(right));
    power.observe(grid,true,true); // victory can stop the simulation clock
    assert(power.dark(left)&&power.dark(right));
    power.observe(grid,false);
    assert(!power.dark(left)&&!power.dark(right));
}

void headless(){
    Map m{};
    m.tiles.fill(Tile::Concrete);
    m.rooms[0]={{13,45},8};
    m.rooms[1]={{43,45},8};
    m.sites[0]={{28,26},6};
    art::Sites sites{};
    sites[0]=art::locate(m,0);
    const auto& site=sites[0];
    const auto view=viewOf(site.pad),street=viewOf(m.rooms[0].center);
    assert(art::visible(street,site.enter.key,0)&&!art::visible(street,site.pad,0));
    assert(dist(site.pad,site.mast)>terminalReach);
    State s{};
    s.phase=RunPhase::Travel;s.room=1;
    auto& p=s.players[0];p.active=true;p.pos=site.pad;
    Geo mesh;
    std::vector<Light> lamps;
    std::size_t largest=0;
    unsigned seen=0;
    for(unsigned seed=1;seed<=128&&seen!=0x3fu;seed++){
        s.seed=seed;
        const auto on=art::power(s,0,m,1.f);
        if(seen&driveBit(on.drive))continue;
        seen|=driveBit(on.drive);
        assert(on.open&&on.nearby&&on.hold==0);
        mesh.clear();lamps.clear();
        art::draw(sites,m,mesh,lamps,s,view,1.f);
        assert(lamps.size()==2&&!mesh.vertices.empty());
        const auto triangles=mesh.vertices.size()/3;
        largest=std::max(largest,triangles);
        assert(triangles<2600);
        for(const auto& v:mesh.vertices){
            assert(std::isfinite(Vector3LengthSqr(v.pos))&&std::isfinite(v.emission));
            if(dist(art::plane(v.pos),site.pad)<2.1f)assert(v.pos.y<.12f);
        }
        Geo a,b;
        art::mechanism(a,{},on);
        art::mechanism(b,{},art::power(s,0,m,1.24f));
        assert(!a.vertices.empty()&&!b.vertices.empty());
        assert(!std::equal(a.vertices.begin(),a.vertices.end(),b.vertices.begin(),b.vertices.end(),
            [](const Vertex& i,const Vertex& j){return Vector3LengthSqr(i.pos-j.pos)<1e-8f;}));
    }
    assert(seen==0x3fu);
    mesh.clear();lamps.clear();
    art::draw(sites,m,mesh,lamps,s,viewOf({100,100}),1.f);
    assert(mesh.vertices.empty()&&lamps.empty());
    art::draw(sites,m,mesh,lamps,s,street,1.f);
    assert(!mesh.vertices.empty()&&lamps.empty());
    assert(art::clearance(s,view,site.mast)==1.f);
    s.players[2].active=true;s.players[2].pos=site.mast-art::plane(art::front)*2.f;
    assert(art::clearance(s,view,site.mast)==0.f);
    s.players[2].active=false;
    p.pos=site.enter.key;
    assert(!art::power(s,0,m,0).nearby);
    p.pos=site.pad+Vec2{terminalReach+.02f,0};
    assert(!art::power(s,0,m,0).nearby);
    p.pos=site.pad+Vec2{terminalReach-.02f,0};
    assert(art::power(s,0,m,0).nearby);
    p.vel={terminalSpeed+.01f,0};
    assert(!art::power(s,0,m,0).nearby);
    p.vel={};p.action=Action::Dash;
    assert(!art::power(s,0,m,0).nearby);
    p.action=Action::Idle;
    s.pickupCount=1;s.pickups[0].kind=PickupKind::Cache;s.pickups[0].pos=p.pos;
    assert(!art::power(s,0,m,0).nearby);
    s.pickupCount=0;
    s.players[1].active=true;s.players[1].action=Action::Down;s.players[1].pos=p.pos;
    assert(!art::power(s,0,m,0).nearby);
    s.players[1]={};
    p.pos=site.pad;
    s.grid.hold=std::uint8_t(terminalHoldTicks(s)/2);s.grid.operatorSlot=1;
    assert(art::power(s,0,m,0).hold==.5f);
    s.players[1].active=true;
    assert(art::power(s,0,m,0).hold<.5f);
    s.grid.hold=std::uint8_t(terminalHoldTicks(s)/2);
    assert(art::power(s,0,m,0).hold==.5f);
    s.phase=RunPhase::Combat;s.grid.raid=true;
    s.remaining=8;s.reinforcements=4;
    const auto raid=art::power(s,0,m,0);
    assert(raid.raid&&!raid.open&&!raid.nearby&&raid.hold==0&&raid.guards==10);
    s.remaining=1;
    assert(art::power(s,0,m,0).guards==5);
    s.remaining=s.reinforcements=0;
    s.phase=RunPhase::Travel;s.grid.raid=false;s.grid.taken=1;
    assert(art::power(s,0,m,0).returning&&!art::power(s,0,m,0).open);
    art::Outage power{};
    power.observe({});
    power.observe(s.grid);
    mesh.clear();lamps.clear();
    art::draw(sites,m,mesh,lamps,s,view,1.f,power);
    assert(lamps.size()==2);
    s.grid.ticks=60;
    power.observe(s.grid);
    mesh.clear();lamps.clear();
    art::draw(sites,m,mesh,lamps,s,view,2.f,power);
    assert(lamps.empty()); // the check and onward path have independent LEDs
    assert(std::any_of(mesh.vertices.begin(),mesh.vertices.end(),[](const Vertex& v){
        return v.emission>1.f&&v.color.g>200;
    }));
    s.room++;
    assert(!art::power(s,0,m,0).returning&&art::power(s,0,m,0).taken);
    std::printf("Six station mechanisms, %zu triangles at most in the fixture.\n",largest);
}

// Optional graphics fixture. No window, profile or driver is needed for CTest.
// This is a sequence of presentation states, independent of combat timing.
void capture(const std::filesystem::path& dest,unsigned seed,int road,bool blackout){
    if(road<0||road>=RoomCount-1)throw std::runtime_error("Road must be 0 through 3");
    const auto map=generateMap(seed);
    const auto site=art::locate(map,road);
    if(site.enter.span<=0)throw std::runtime_error("No generated site");
    std::filesystem::create_directories(dest);
    if(!DirectoryExists("assets"))ChangeDirectory(GetApplicationDirectory());
    Renderer renderer;
    renderer.rebuild(map);
    State s{};
    s.seed=seed;s.phase=RunPhase::Travel;s.room=road+1;
    s.objective=map.rooms[road+1].center;
    auto& p=s.players[0];p.active=true;p.yaw=-1.22f;
    auto frame=[&](const char* stage,float seconds,Vec2 aim,float zoom=12.55f,bool high=true){
        s.grid.ticks=std::uint32_t(std::round(seconds*60.f));
        Fx effects;
        effects.update(s,TickDt,0);
        BeginDrawing();ClearBackground(BLACK);
        renderer.render(s,effects,isometricCamera(aim,zoom,1.07f),
                        {seconds,0,0,1,1,0,high&&!blackout,blackout?.75f:1.f});
        rlDrawRenderBatchActive();
        const int w=GetRenderWidth(),h=GetRenderHeight();
        Image img{rlReadScreenPixels(w,h),w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        char name[96];
        std::snprintf(name,sizeof name,"%u-R%d-%s.png",seed,road,stage);
        const bool ok=img.data&&ExportImage(img,(dest/name).string().c_str());
        if(img.data)UnloadImage(img);
        EndDrawing();
        if(!ok)throw std::runtime_error("Station image readback failed");
    };
    std::printf("%u / road %d / %s\n",seed,road,driveSpec(routeDrive(s,road)).name);
    const float side=dot(site.mast-site.pad,art::plane(art::right))<0?2.1f:-2.1f;
    const Vec2 nearPad=site.pad+art::plane(art::right)*side+art::plane(art::front)*.31f;
    if(blackout){
        p.pos=nearPad;
        auto& second=s.players[1];
        second.active=true;second.pos=site.pad-art::plane(art::front)*.65f;
        second.diver=Diver::Rook;
        s.grid.hold=std::uint8_t(terminalHoldTicks(s)/2);s.grid.operatorSlot=2;
        frame("crew",.5f,site.pad);
        s.grid.hold=s.grid.operatorSlot=0;s.grid.raid=true;s.phase=RunPhase::Combat;
        s.remaining=6;frame("before",1.f,site.pad);s.remaining=0;
        s.grid.taken=std::uint8_t(1u<<road);s.grid.raid=false;s.phase=RunPhase::Travel;
        frame("surge",1.06f,site.pad);
        frame("trip",1.25f,site.pad);
        frame("street",1.48f,site.pad);
        frame("after",2.15f,site.pad);
        if(road+2<RoomCount){
            s.room++;s.objective=map.rooms[s.room].center;
            p.pos=map.rooms[road+1].center;
            frame("next",5.f,p.pos);
        }
        return;
    }
    const Vec2 close=site.pad-art::plane(art::front)*2.36f;
    p.pos=map.rooms[road].center;
    frame("fork",.45f,p.pos);
    p.pos=site.enter.key+site.enter.along*4.1f;
    frame("approach",1.f,p.pos);
    p.pos=nearPad;
    frame("ready",1.45f,p.pos);
    s.phase=RunPhase::Combat;s.room=road;
    frame("offline",1.55f,close,9.1f);
    s.phase=RunPhase::Travel;s.room=road+1;
    frame("device",1.55f,close,9.1f);
    frame("low",1.7f,close,9.1f,false);
    p.pos=site.pad+art::plane(art::right)*(side*.5f)-art::plane(art::front)*.96f;
    s.grid.hold=19;s.grid.operatorSlot=1;
    frame("hold",1.86f,close,9.1f);
    p.pos=nearPad;
    s.phase=RunPhase::Combat;s.grid.raid=true;s.grid.hold=s.grid.operatorSlot=0;
    s.hazardCount=1;
    auto& h=s.hazards[0];h.kind=HazardKind::Slam;h.pos=site.pad;h.radius=2.72f;h.phase=.69f;h.duration=1.2f;
    s.remaining=6;frame("raid",2.06f,close,9.1f);s.remaining=0;
    s.hazardCount=0;
    p.pos=site.mast-art::plane(art::front)*1.5f;
    frame("behind",2.26f,close,9.1f);
    s.phase=RunPhase::Travel;s.grid.taken=1u<<road;s.grid.raid=false;
    p.pos=nearPad;
    frame("taken",2.75f,close,9.1f);
}
}

int main(int argc,char** argv){
    if(argc==1){headless();approaches();signals();shutdown();return 0;}
    const bool blackout=std::string(argv[1])=="--blackout";
    if(argc!=5||(!blackout&&std::string(argv[1])!="--capture"))return 2;
    SetConfigFlags(FLAG_WINDOW_HIDDEN|FLAG_WINDOW_ALWAYS_RUN|FLAG_WINDOW_UNFOCUSED);
    InitWindow(blackout?960:1280,blackout?540:720,"Motherland | Blacksite study");
    if(!IsWindowReady())return 3;
    int status=0;
    try{capture(std::filesystem::absolute(argv[2]),unsigned(std::stoul(argv[3])),std::stoi(argv[4]),blackout);}
    catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());status=1;}
    CloseWindow();return status;
}
