#include "relays.inl"
#include "atmosphere.hpp"
#include "fx.hpp"
#include "renderer.hpp"
#include <rlgl.h>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

using namespace ml;
namespace {
constexpr Vec2 front{.70710678f,.70710678f};
State encounter(const Map& map){
    State s{};
    s.depth=4;s.seed=map.seed;s.room=RoomCount-1;
    s.grid.taken=8;s.grid.ticks=960;s.phase=RunPhase::Combat;
    s.enemyCount=s.remaining=1;
    auto& boss=s.enemies[0];
    boss.kind=EnemyKind::Boss;boss.id=19;
    boss.bossForm=s.bossForm=districtBoss(map.seed,s.depth);
    boss.hp=boss.maxHp=1390.f;boss.radius=1.72f;boss.action=EnemyAction::Chase;
    boss.pos=s.objective=map.rooms.back().center;
    auto& p=s.players[0];p.active=true;p.pos=boss.pos+front*3.02f;
    p.yaw=yaw(boss.pos-p.pos);
    boss.target=p.pos;boss.yaw=yaw(p.pos-boss.pos);
    return s;
}
crowd::View viewOf(Vec2 target,float zoom=12.55f,float angle=PI*.25f){
    const auto camera=isometricCamera(target,zoom,1.07f,angle);
    const auto axis=Vector3Normalize(camera.position-camera.target);
    const auto right=Vector3Normalize(Vector3CrossProduct(camera.up,axis));
    return {camera,16.f/9,right,Vector3CrossProduct(axis,right),atmosphereFor(Theme::Salt).sun};
}

struct Fixture {
    const Map& floor;
    relays::Rig rig{};
    Geo solid,glow;
    std::vector<Light> lamps;
    explicit Fixture(const Map& map):floor(map){rig.rebuild(map);}
    void draw(const State& s,const crowd::View& view,float t=1.f){
        solid.clear();glow.clear();lamps.clear();
        rig.draw(solid,glow,lamps,s,floor,view,t);
    }
    bool empty()const{return solid.vertices.empty()&&glow.vertices.empty()&&lamps.empty();}
    std::size_t cost()const{return (solid.vertices.size()+glow.vertices.size())/3;}
    float height(Vec2 pad)const{
        float h=0;
        for(const auto& v:solid.vertices)
            if(dist(relays::ground(v.pos),pad)<2.4f)h=std::max(h,v.pos.y);
        return h;
    }
    void validate(bool lined=false)const{
        assert(lamps.size()<=2&&cost()<=2000);
        for(const Geo* mesh:{&solid,&glow}){
            assert(mesh->vertices.size()%3==0);
            for(const auto& v:mesh->vertices){
                assert(std::isfinite(Vector3LengthSqr(v.pos))&&std::isfinite(v.emission));
                assert(std::abs(Vector3LengthSqr(v.normal)-1)<.001f);
                assert(v.pos.y>=-.02f&&v.pos.y<(mesh==&solid?.7f:3.1f));
                if(v.emission>0){
                    const bool warm=lined&&v.color.r==255&&v.color.g>v.color.b;
                    assert(warm||(v.color.b>=v.color.g&&v.color.g>v.color.r));
                }
            }
        }
    }
    void padState(Vec2 pad,bool live)const{
        std::array<bool,48> samples{};
        bool arrow=false;
        for(const auto& v:solid.vertices){
            const auto d=relays::ground(v.pos)-pad;
            const float r=length(d);
            if(r>=2.4f||v.emission==0)continue;
            assert(live);
            if(r<1&&v.pos.y<.12f)arrow=true;
            if(std::abs(r-relayRadius)<.0001f&&v.pos.y<.12f){
                const int sector=int(std::lround(yaw(d)*48.f/(2*PI)));
                samples[(sector+48)%48]=true;
            }
        }
        for(bool hit:samples)assert(hit==live);
        assert(arrow==live);
        assert(std::count_if(lamps.begin(),lamps.end(),[&](const Light& lamp){
            return relays::ground(lamp.pos)==pad&&lamp.intensity>0&&lamp.color.g>lamp.color.r;
        })==int(live));
    }
};

void transitions(const Map& map){
    State s=encounter(map);
    const auto a=relayPoint(map,0),b=relayPoint(map,1);
    const auto v=viewOf(map.rooms.back().center);
    Fixture f(map);
    f.draw(s,v);
    f.padState(a,true);f.padState(b,true);
    for(Vec2 pad:{a,b})assert(std::any_of(f.glow.vertices.begin(),f.glow.vertices.end(),[&](const Vertex& x){
        return x.color.a&&Vector3LengthSqr(x.pos-relays::at(pad,relays::socketY))<.04f*.04f;
    }));
    const float up=f.height(a);
    assert(up>.58f&&f.height(b)>.58f);
    const auto first=f.glow.vertices;
    f.draw(s,v,1.24f);
    assert(!std::equal(first.begin(),first.end(),f.glow.vertices.begin(),f.glow.vertices.end(),
        [](const Vertex& x,const Vertex& y){return Vector3LengthSqr(x.pos-y.pos)<1.e-8f;}));
    s.grid.relays=1;s.grid.ticks+=7;
    f.draw(s,v);
    f.padState(a,false);f.padState(b,true);
    const float half=f.height(a);
    assert(half<up&&half>.12f);
    f.draw(s,v);
    assert(f.height(a)==half);
    s.grid.ticks+=8;
    f.draw(s,v);
    assert(f.height(a)<.121f&&f.height(b)==up);
    s.grid.relays=3;s.grid.ticks++;
    f.draw(s,v);
    assert(f.lamps.empty()&&f.glow.vertices.empty());
    f.padState(a,false);f.padState(b,false);
    const auto count=f.solid.vertices.size();
    assert(count>0);
    f.rig.rebuild(map);
    f.draw(s,v);
    assert(f.height(a)<.121f&&f.height(b)<.121f);
    s.phase=RunPhase::Victory;s.remaining=s.enemyCount=0;
    assert(blackoutWon(s));
    f.draw(s,v);
    assert(f.solid.vertices.size()==count&&f.glow.vertices.empty()&&f.lamps.empty());
    s=encounter(map);s.grid.relays=2;
    f.draw(s,v);
    f.padState(a,true);f.padState(b,false);
    s.grid.relays=3;s.grid.ticks-=10;
    f.draw(s,v);
    assert(f.height(a)<.121f&&f.height(b)<.121f);
}

void visibility(const Map& map){
    const State base=encounter(map);
    const auto center=map.rooms.back().center;
    const auto v=viewOf(center);
    Fixture f(map);
    auto absent=[&](auto change){
        State s=base;
        change(s);f.draw(s,v);assert(f.empty());
    };
    absent([](State& s){s.depth=3;});
    absent([](State& s){s.room--;});
    absent([](State& s){s.grid.taken=7;});
    absent([](State& s){s.grid.raid=true;});
    absent([](State& s){s.phase=RunPhase::Travel;});
    absent([](State& s){s.remaining=0;});
    absent([](State& s){s.enemies[0].hp=0;});
    absent([](State& s){s.enemies[0].kind=EnemyKind::Elite;});
    f.draw(base,viewOf(center+front*50));
    assert(f.empty());
    const auto a=relayPoint(map,0),b=relayPoint(map,1);
    // The first enemy can be a dead guardian with a live boss further down
    // the active prefix. Follow the latter even as it crosses the socket.
    State s=base;s.grid.relays=2;s.enemyCount=2;
    s.enemies[1]=s.enemies[0];s.enemies[0].hp=0;s.enemies[0].action=EnemyAction::Dead;
    for(auto pos:{center+Vec2{3,1},center-Vec2{2,3},a}){
        s.enemies[1].pos=pos;
        f.draw(s,v);f.validate();
        f.padState(a,true);f.padState(b,false);
        if(pos!=a)assert(std::any_of(f.glow.vertices.begin(),f.glow.vertices.end(),[&](const Vertex& x){
            return Vector3LengthSqr(x.pos-relays::at(pos,relays::crownY))<.04f*.04f;
        }));
    }
    s.enemies[1].hp=0;f.draw(s,v);
    assert(f.lamps.empty()&&f.glow.vertices.empty());
    s=base;
    auto& h=s.hazards[0];s.hazardCount=1;h.kind=HazardKind::Slam;h.pos=a;h.radius=2.5f;
    f.draw(s,v);
    assert(f.height(a)<.121f&&f.height(b)>.58f);
    h.hostile=false;
    f.draw(s,v);assert(f.height(a)>.58f);
    h.hostile=true;h.kind=HazardKind::Beam;h.radius=.82f;
    h.pos=center;h.to=a+(a-center);
    f.draw(s,v);assert(f.height(a)<.121f);
    s.hazardCount=0;
    for(Diver diver:{Diver::Vesper,Diver::Rook,Diver::Sable}){
        auto& p=s.players.back();p.active=true;p.pos=a;p.diver=diver;
        p.action=Action::Attack;p.phase=.38f;
        f.draw(s,v);
        assert(f.height(a)<.121f);
        f.padState(a,true);
    }
    // The tip reaches the jaw while the suit is still well clear of it.
    const auto axis=normalized(a-b);
    const auto hinge=a+Vec2{-axis.z,axis.x}*(relayRadius+.34f);
    Player& sword=s.players.back();
    sword.diver=Diver::Vesper;sword.pos={};sword.phase=.48f;
    sword.pos=hinge-relays::ground(heroBlade(sword,1.f).tip);
    assert(dist(hinge,sword.pos)>2.35f);
    f.draw(s,v);
    assert(f.height(hinge)<.121f);
    // The airborne conductor's mask follows the camera around the arena.
    for(float yaw:{.24f,1.93f,4.f}){
        const auto rotated=viewOf(center,12.55f,yaw);
        relays::Sight sight{rotated};sight.sample(s,1.f);
        const auto blade=heroBlade(sword,1.f);
        assert(sight.transmission((blade.base+blade.tip)*.5f)==0);
        assert(sight.transmission(relays::at(sword.pos,1.6f))==0);
        assert(sight.transmission(relays::at(center+Vec2{15,0}))==1);
    }
}

void beamSight(const Map& map){
    const auto center=map.rooms.back().center;
    const auto view=viewOf(center);
    Fixture f(map);
    for(int i=0;i<2;i++){
        State s=encounter(map);
        const Vec2 node=relayPoint(map,i),side=normalized(node-center);
        auto& h=s.hazards[0];
        h.kind=HazardKind::Beam;h.hostile=true;h.element=Element::Arc;
        h.radius=relayBeamRadius;h.duration=1.f;h.phase=.52f;h.relayShot=true;
        h.pos=center;h.to=center+side*10.f;s.hazardCount=1;
        auto check=[&](bool aimed){
            f.draw(s,view);f.validate(aimed);
            int ring=0;
            for(const auto& v:f.solid.vertices)if(v.emission>0&&v.color.r==255){
                assert(dist(relays::ground(v.pos),node)<2.4f);
                if(std::abs(dist(relays::ground(v.pos),node)-relayRadius)<.001f){
                    assert(v.pos.y<.12f);++ring;
                }
            }
            assert(aimed==(ring>0));
            const bool warm=std::any_of(f.lamps.begin(),f.lamps.end(),[&](const Light& l){
                return relays::ground(l.pos)==node&&l.color.r>l.color.g;
            });
            assert(aimed==warm);
        };
        check(false); // district four keeps the dash
        s.depth=8;s.difficulty=Difficulty::Story;check(false);
        s.difficulty=Difficulty::Standard;check(true);
        assert(std::any_of(f.glow.vertices.begin(),f.glow.vertices.end(),[](const Vertex& v){
            return v.color.r==255&&v.color.a>0&&v.pos.y>relays::socketY;
        }));
        s.players[0].pos=node;check(true);assert(f.height(node)<.121f);
        s.grid.relays=std::uint8_t(1u<<i);check(false);s.grid.relays=0;
        h.phase=1.f;check(false);h.phase=.31f;
        h.radius=.82f;check(false);h.radius=relayBeamRadius;
        h.to=center+Vec2{-side.z,side.x}*10.f;check(false);
    }
    State s=encounter(map);
    Geo court;
    auto bank=[&](unsigned mask,unsigned tick){
        s.grid.relays=std::uint8_t(mask);court.clear();
        f.rig.court(court,s,view,{tick,tick});
        assert(court.vertices.size()<=3*192);
        int lit=0;
        for(const auto& v:court.vertices){
            assert(v.pos.y<.12f);
            if(v.emission>0)++lit;
        }
        return lit;
    };
    const auto all=bank(0,60);
    assert(all>0&&bank(1,60)*2==all&&bank(2,60)*2==all);
    assert(bank(3,7)>0&&bank(3,12)==0);
    s.phase=RunPhase::Victory;
    assert(bank(3,60)==0);
    s.grid.taken=0;
    assert(bank(0,60)==0&&court.vertices.empty());
}

// Use the simulation's own swept dash test for each pictured cut. Only the
// initial arena and the long idle pose are staged. Both seats move on input.
template<class Sample>
void crossing(const Map& map,Sample sample){
    Sim game(map,Diver::Vesper,false,4);
    game.setRoster(3,0,Party{Diver::Vesper,Diver::Rook});
    auto& s=game.state;
    const auto party=s.players;
    s=encounter(map);s.players=party;
    s.wave=s.waveTotal=1;
    auto& boss=s.enemies[0];
    boss.action=EnemyAction::Idle;boss.duration=10;boss.pattern=-1;
    std::array<Input,MaxPlayers> input{};
    for(int i=0;i<2;i++){
        const auto pad=relayPoint(map,i),out=normalized(pad-boss.pos);
        auto& p=s.players[i];
        p.pos=pad-out*2.17f;
        p.yaw=input[i].aim=yaw(out);
    }
    for(int tick=0;tick<76;tick++){
        const unsigned before=s.grid.relays;
        input[0].dash=tick==10;input[1].dash=tick==42;
        game.step(input);
        sample(s,tick,before!=s.grid.relays);
        if(tick==36)assert(s.grid.relays==1);
    }
    assert(s.grid.relays==3);
}

void headless(){
    const auto map=generateMap(24017);
    transitions(map);visibility(map);beamSight(map);
    const auto center=map.rooms.back().center;
    Fixture pair(map);
    crossing(map,[&](const State& s,int,bool cut){
        pair.draw(s,viewOf(center),s.grid.ticks*TickDt);pair.validate();
        for(int i=0;i<2;i++)pair.padState(relayPoint(map,i),!(s.grid.relays&(1u<<i)));
        if(cut)std::printf("Cut mask %u at simulation tick %u.\n",unsigned(s.grid.relays),s.tick);
    });
    auto longLink=encounter(map);
    longLink.enemies[0].pos=center+front*22.f;
    pair.draw(longLink,viewOf(center));pair.validate();
    std::printf("Long tether stress, %zu triangles.\n",pair.cost());
    std::size_t largest=0;
    for(unsigned seed=24017;seed<24033;seed++){
        const auto m=generateMap(seed);
        auto s=encounter(m);
        const auto v=viewOf(m.rooms.back().center);
        Fixture f(m);
        for(int i=0;i<2;i++){
            const auto pad=relayPoint(m,i);
            assert(m.walkable(pad,relayRadius));
            // The complete ring fits the ordinary 16:9 view of the arena.
            assert(relays::visible(v,pad,-relayRadius));
        }
        for(unsigned mask:{0u,1u,2u,3u}){
            s.grid.relays=std::uint8_t(mask);
            f.draw(s,v);f.validate();
            for(int i=0;i<2;i++)f.padState(relayPoint(m,i),!(mask&(1u<<i)));
            largest=std::max(largest,f.cost());
        }
    }
    std::printf("Blackout relay gates, radius, tethers, clipping and fold passed. Centered boss peak %zu triangles.\n",largest);
}

// Native presentation fixture. No window or graphics context in CTest.
void capture(const std::filesystem::path& dest,unsigned seed){
    std::filesystem::create_directories(dest);
    if(!DirectoryExists("assets"))ChangeDirectory(GetApplicationDirectory());
    const auto map=generateMap(seed);
    Renderer renderer;
    renderer.rebuild(map);
    State s=encounter(map);
    auto& p=s.players[0];auto& boss=s.enemies[0];
    const auto center=map.rooms.back().center;
    const auto a=relayPoint(map,0),b=relayPoint(map,1);
    std::printf("Seed %u %s %s center %.2f/%.2f pads %.2f/%.2f %.2f/%.2f\n",seed,
        themeName(themeFor(seed)),bossName(themeFor(seed),s.bossForm),center.x,center.z,a.x,a.z,b.x,b.z);
    auto render=[&](const State& scene,const Fx& fx,const char* stage,Vec2 aim,float zoom,bool high){
        const auto tick=scene.grid.ticks;
        BeginDrawing();ClearBackground(BLACK);
        renderer.render(scene,fx,isometricCamera(aim,zoom,1.07f),{tick*TickDt,0,0,1,1,0,high,high?1.f:.75f});
        if(!stage){EndDrawing();return;}
        rlDrawRenderBatchActive();
        const int w=GetRenderWidth(),h=GetRenderHeight();
        Image image{rlReadScreenPixels(w,h),w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        char name[96];
        std::snprintf(name,sizeof name,"%u-%s.png",seed,stage);
        const bool ok=image.data&&ExportImage(image,(dest/name).string().c_str());
        if(image.data)UnloadImage(image);
        EndDrawing();
        if(!ok)throw std::runtime_error("Relay frame readback failed");
        const auto m=renderer.metrics();
        std::printf("%s @ %d x %d. Dynamic %d, FX %d, lamps %d\n",name,m.sceneWidth,m.sceneHeight,m.dynamicTris,m.fxTris,m.lights);
    };
    auto frame=[&](const char* stage,unsigned tick,Vec2 aim,float zoom=12.55f,bool high=true){
        s.tick=s.grid.ticks=tick;
        Fx fx;fx.update(s,TickDt,0);
        render(s,fx,stage,aim,zoom,high);
    };
    frame("live",960,center);
    frame("low",960,center,12.55f,false);
    frame("follow",960,p.pos);
    frame("detail",968,a,6.75f);
    frame("pulse",984,a,6.75f);
    s.hazardCount=2;
    Hazard& slam=s.hazards[0];slam.kind=HazardKind::Slam;slam.pos=a;slam.radius=2.5f;
    slam.duration=1.27f;slam.phase=.69f;
    Hazard& beam=s.hazards[1];beam.kind=HazardKind::Beam;beam.pos=boss.pos;beam.to=b+(b-center)*.97f;
    beam.radius=.82f;beam.duration=1;beam.phase=.57f;
    frame("danger",986,center,12.55f,false);
    s.hazardCount=0;
    const Player original=p;
    p.pos=a;p.action=Action::Attack;p.phase=.36f;
    frame("overlap",990,a,8.8f);
    p=original;
    frame("raised",991,a,6.75f);
    s.grid.relays=1;
    frame("fold",997,a,6.75f);
    frame("single",1010,center);
    s.grid.relays=3;
    frame("both",1030,center);
    s.phase=RunPhase::Victory;s.remaining=s.enemyCount=0;
    frame("won",1031,center);
    // Same warning, lighting and framing for ordinary beams and the
    // contract shot. Hold the hero off the line after baiting the shot.
    s=encounter(map);
    s.depth=8; s.difficulty=Difficulty::Standard;
    boss.stage=1;boss.bossForm=s.bossForm=districtBoss(map.seed,s.depth);
    boss.hp=.6f*boss.maxHp;
    s.hazardCount=1;
    auto& lane=s.hazards[0];
    lane.kind=HazardKind::Beam;lane.element=Element::Arc;
    lane.pos=boss.pos;lane.to=b+(b-center)*.97f;
    lane.radius=relayBeamRadius;lane.duration=1.f;lane.phase=.57f;lane.relayShot=true;
    const Vec2 across=normalized(b-a);
    p.pos=center+across*2.72f+Vec2{-across.z,across.x}*1.91f;
    p.yaw=yaw(boss.pos-p.pos);boss.yaw=yaw(lane.to-lane.pos);
    frame("lock",1100,center);
    frame("lock-low",1100,center,12.55f,false);
    frame("lock-close",1100,b,7.5f);
    p.pos=b;
    frame("lock-overlap",1100,b,8.f);
    p.pos=center+front*3.02f;
    lane.to=center+Vec2{-across.z,across.x}*9.4f;
    frame("miss",1100,center);
    s.hazardCount=0;
    frame("powered",1101,center);
    s.grid.relays=2;
    frame("cut",1102,center);
    frame("drain",1109,center);
    frame("half",1124,center);
    s.grid.relays=3;
    frame("last",1125,center);
    frame("off",1150,center);
    s.phase=RunPhase::Victory;s.remaining=s.enemyCount=0;
    frame("finale",1151,center);
    Fx motion;
    crossing(map,[&](const State& scene,int tick,bool cut){
        motion.update(scene,TickDt,0);
        const char* stage=tick==9?"ready":tick==36?"recover":tick==75?"clear":
            cut?(scene.grid.relays==1?"sever":"blackout"):nullptr;
        render(scene,motion,stage,center,12.55f,true);
    });
}
} // namespace

int main(int argc,char** argv){
    if(argc==1){headless();return 0;}
    if((argc!=3&&argc!=4)||std::string(argv[1])!="--capture")return 2;
    SetConfigFlags(FLAG_WINDOW_HIDDEN|FLAG_WINDOW_ALWAYS_RUN|FLAG_WINDOW_UNFOCUSED);
    InitWindow(960,540,"Motherland | Blackout relay study");
    if(!IsWindowReady())return 3;
    // The backing buffer can be twice the window size on Retina.
    if(GetRenderWidth()<=0||GetRenderHeight()<=0){CloseWindow();return 4;}
    if(GetRenderWidth()!=960||GetRenderHeight()!=540){
        SetWindowSize(GetScreenWidth()*960/GetRenderWidth(),GetScreenHeight()*540/GetRenderHeight());
        PollInputEvents();
    }
    if(GetRenderWidth()!=960||GetRenderHeight()!=540){CloseWindow();return 4;}
    int result=0;
    try{capture(std::filesystem::absolute(argv[2]),argc==4?unsigned(std::stoul(argv[3])):24017);}
    catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());result=1;}
    CloseWindow();
    return result;
}
