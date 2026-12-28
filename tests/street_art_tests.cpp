#include "street_art.inl"
#include "atmosphere.hpp"
#include "renderer.hpp"
#include "fx.hpp"
#include <rlgl.h>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <stdexcept>
#include <string>

using namespace ml;
namespace {
constexpr Vec2 right{.70710678f,-.70710678f},front{.70710678f,.70710678f};
constexpr StreetKind jobs[]={StreetKind::Convoy,StreetKind::Storm,StreetKind::Invasion,
    StreetKind::Vault,StreetKind::Bloom,StreetKind::Hunter};

crowd::View viewOf(Vec2 p,float angle=PI*.25f,float height=12.55f){
    const auto cam=isometricCamera(p,height,1.07f,angle);
    const auto axis=Vector3Normalize(cam.position-cam.target);
    const auto across=Vector3Normalize(Vector3CrossProduct(cam.up,axis));
    return {cam,16.f/9,across,Vector3CrossProduct(axis,across),atmosphereFor(Theme::Salt).sun};
}

State scene(const Map& map,StreetKind job){
    State s{};
    s.seed=map.seed;s.tick=s.grid.ticks=705;s.room=1;s.wave=1;
    const Vec2 o=map.rooms[s.room].center;
    auto& p=s.players[0];p.active=true;p.pos=o+front*2.21f;p.yaw=yaw(o-p.pos);
    s.street={job,StreetPhase::Active,269,100,32,35,o,o};
    auto& a=s.street;
    const auto actor=[&](EnemyKind kind,Vec2 pos,float radius){
        auto& e=s.enemies[s.enemyCount++];
        e.pos=pos;e.radius=radius;e.id=34+s.enemyCount;e.target=p.pos;e.yaw=yaw(p.pos-pos);
        e.kind=kind;e.hp=68.f;e.maxHp=100.f;e.action=EnemyAction::Chase;
    };
    switch(job){
    case StreetKind::Convoy:
        a.to=o+right*5.f+front*2.7f;
        actor(EnemyKind::Breaker,o,1.04f);
        break;
    case StreetKind::Storm:
        a.pos=o-right*2.82f;a.to=o+right*2.82f;a.target=0;a.goal=3;a.progress=1;a.ticks=159;
        break;
    case StreetKind::Invasion:
        a.pos=o-right*2.3f;a.to=o+right*2.3f;a.goal=2;a.progress=0;
        actor(EnemyKind::Gunner,a.pos,.61f);actor(EnemyKind::Gunner,a.to,.61f);
        break;
    case StreetKind::Vault:
        a.target=0;a.goal=120;a.progress=81;
        break;
    case StreetKind::Bloom:
        a.pos=o-right*2.41f;a.to=o+right*2.41f;a.goal=2;a.progress=0;a.target=0;
        break;
    case StreetKind::Hunter:
        actor(EnemyKind::Elite,o,.94f);a.to=p.pos;
        break;
    case StreetKind::None:
        s.street={};break;
    }
    s.remaining=s.enemyCount;
    return s;
}

struct Sample {
    Geo solid,trace,mist;
    std::vector<Light> lights;
    const Map& map;
    explicit Sample(const Map& floor):map(floor){}
    size_t draw(const State& s,const crowd::View& view,bool high=true,float time=1.f){
        solid.clear();trace.clear();mist.clear();lights.clear();
        streetArt::draw(solid,trace,mist,lights,s,map,view,time,high);
        size_t cost=0;
        for(auto g:{&solid,&trace,&mist}){
            assert(g->vertices.size()%3==0);
            cost+=g->vertices.size()/3;
            for(const auto& v:g->vertices){
                assert(std::isfinite(Vector3LengthSqr(v.pos))&&std::abs(Vector3LengthSqr(v.normal)-1)<.001f);
                assert(v.pos.y>=0&&v.pos.y<6.2f);
                assert(v.emission>=0&&v.emission<=5);
            }
        }
        for(auto& l:lights)assert(l.radius>0&&l.radius<5&&l.intensity>0&&l.intensity<4);
        // The two live gunner rigs replace their ordinary crowd draws.
        // Count the actual rig vertices separately from new dressing.
        if(s.street.kind==StreetKind::Invasion&&s.street.phase==StreetPhase::Warning){
            Geo riders;
            for(int i=0;i<s.enemyCount;++i){
                const auto& e=s.enemies[i];
                if(streetArt::replaces(s,e,map)&&relays::visible(view,e.pos,5.9f))
                    streetArt::lowerGunner(riders,s,e,time);
            }
            assert(solid.vertices.size()>=riders.vertices.size());
            for(size_t j=0;j<riders.vertices.size();++j)
                assert(Vector3LengthSqr(solid.vertices[j].pos-riders.vertices[j].pos)<1.e-9f);
            cost-=riders.vertices.size()/3;
        }
        assert(lights.size()<=2&&cost<=(s.siege?3600u:1250u));
        return cost;
    }
    float height(const Vec2 p,float radius)const{
        float out=0;
        for(const auto& v:solid.vertices)
            if(dist(p,relays::ground(v.pos))<radius)out=std::max(out,v.pos.y);
        return out;
    }
    int edge(const Vec2 p,float r)const{
        int n=0;
        for(const auto* g:{&trace,&solid})for(const auto& v:g->vertices)
            if(v.pos.y<.13f&&std::abs(dist(p,relays::ground(v.pos))-r)<.0001f&&v.emission>0)++n;
        return n;
    }
};

void arrivals(const Map& map){
    Sample f(map);
    const auto view=viewOf(map.rooms[1].center);
    State s=scene(map,StreetKind::Invasion);
    auto& a=s.street;
    a.phase=StreetPhase::Warning;
    auto& rival=s.enemies[s.enemyCount++];
    rival=s.enemies[0];rival.action=EnemyAction::Idle;rival.id=170;rival.pos+=front*3.82f;
    float prior=2.f;
    size_t peak=0;
    for(int ticks=60;ticks>=1;--ticks){
        a.ticks=std::uint16_t(ticks);
        const float altitude=streetArt::altitude(a);
        assert(altitude<=prior&&altitude>=0);
        prior=altitude;
        for(int i=0;i<2;++i){
            auto& e=s.enemies[i];
            e.action=EnemyAction::Idle;e.duration=1.09f;e.phase=(60-ticks)*TickDt/e.duration;
            assert(streetArt::replaces(s,e,map)==(ticks>20));
        }
        assert(!streetArt::replaces(s,rival,map));
        const auto cost=f.draw(s,view,ticks%2==0,(60-ticks)*TickDt);
        assert(cost>0);
        peak=std::max(cost,peak);
        if(ticks==60)assert(f.height(a.pos,2.25f)>4.4f);
        if(ticks==18)assert(!f.trace.vertices.empty());
        if(ticks==1)assert(f.solid.vertices.empty()&&altitude==0);
    }
    a.ticks=45;s.enemies[1].action=EnemyAction::Windup;
    assert(!streetArt::replaces(s,s.enemies[1],map));
    s.enemies[0].action=EnemyAction::Dead;s.enemies[0].hp=0;
    a.target=s.enemies[1].id;a.pos=a.to;s.enemies[1].action=EnemyAction::Idle;
    assert(!streetArt::replaces(s,s.enemies[0],map)&&streetArt::replaces(s,s.enemies[1],map));
    assert(f.draw(s,view)>0&&f.lights.size()==1);
    std::printf("Drop peak %zu triangles beyond the two existing gunner rigs.\n",peak);
}

void setting(const Map& map){
    Sample f(map);
    State s=scene(map,StreetKind::Bloom);
    const auto view=viewOf(map.rooms[1].center);
    s.street.phase=StreetPhase::Warning;
    auto spread=[&](unsigned ticks){
        s.street.ticks=std::uint16_t(ticks);
        f.draw(s,view);
        float range=0.f;
        for(const auto& v:f.solid.vertices){
            const auto p=relays::ground(v.pos);
            const float d=std::min(dist(p,s.street.pos),dist(p,s.street.to));
            if(d>streetSporeRadius+.1f)assert(v.pos.y<.1f&&map.walkable(p,0));
            range=std::max(range,d);
        }
        return range;
    };
    const float seed=spread(60),grown=spread(1);
    assert(seed<1.6f&&grown>2.26f);
    auto& a=s.street;
    for(bool high:{true,false}){
        a.phase=StreetPhase::Active;
        f.draw(s,view,high);
        for(Vec2 p:{a.pos,a.to}){
            std::array<int,24> seams{};
            int tips=0,mintVertices=0;
            for(const auto& v:f.trace.vertices){
                const auto d=relays::ground(v.pos)-p;
                if(length(d)>streetSporeRadius+.01f||v.pos.y>.11f)continue;
                if(v.color.r!=streetArt::mint.r||v.color.g!=streetArt::mint.g||v.color.b!=streetArt::mint.b)continue;
                ++mintVertices;
                if(std::abs(length(d)-streetSporeRadius)<.0001f)
                    ++seams[(int(std::lround(yaw(d)*24.f/(2*PI)))+24)%24];
                if(length(d)<1.f)++tips;
            }
            assert(mintVertices==56*3&&tips==8);
            for(int hits:seams)assert(hits==3);
        }
    }
    const auto spent=a.pos;
    a.progress=1;a.pos=a.to;
    f.draw(s,view);
    assert(!f.edge(spent,streetSporeRadius)&&f.edge(a.pos,streetSporeRadius));
    a.progress=a.goal;assert(f.draw(s,view)==0);
    for(auto phase:{StreetPhase::Won,StreetPhase::Lost,StreetPhase::Quiet}){
        a.phase=phase;a.progress=0;assert(f.draw(s,view)==0&&f.lights.empty());
    }
    s=scene(map,StreetKind::Hunter);
    const auto first=f.draw(s,view);
    for(int i=1;i<=3;++i){s.grudge=std::uint8_t(i);assert(f.draw(s,view)==first+size_t(2*i));}
    s=scene(map,StreetKind::None);
    const auto center=map.sites[0].center;
    const auto raid=viewOf(center);
    s.grid.raid=true;s.players[0].pos=center;
    assert(f.draw(s,raid)==0);
    s.vaultRoad=2;assert(f.draw(s,raid)==0);
    s.vaultRoad=1;
    const auto bare=f.draw(s,raid);
    assert(bare>0&&f.height(center,3.36f)<.13f&&f.lights.size()==1);
    for(const auto& v:f.solid.vertices){
        const auto p=relays::ground(v.pos);
        assert(dist(p,center)>1.61f&&dist(p,center)<5.12f&&map.walkable(p,0));
    }
    auto& e=s.enemies[0];s.enemyCount=1;
    e.kind=EnemyKind::Elite;e.pos=center+right*2.93f;e.hp=e.maxHp=80;e.affix=Affix::Snare;
    assert(f.draw(s,raid)==bare&&f.lights.size()==1);
    e.affix=Affix::Static;
    const auto marked=f.draw(s,raid);
    assert(marked>bare&&f.lights.size()==2&&!f.trace.vertices.empty());
    assert(f.draw(s,raid,false)<marked);
    // Both winches retract for an overlapping double beam. The terminal
    // and the marker remain, with no raised part left in the attack lanes.
    for(int i=0;i<2;++i){
        auto& h=s.hazards[i];
        h.kind=HazardKind::Beam;h.element=Element::Arc;h.hostile=true;h.radius=.86f;
        h.pos=center+right*(i?4.24f:-4.24f)-front*2.f;h.to=h.pos+front*4.f;
    }
    s.hazardCount=2;
    assert(f.draw(s,raid)<marked&&f.height(center,5.1f)<.12f);
    s.hazardCount=0;
    e.hp=0;assert(f.draw(s,raid)==bare);
    s.grid.raid=false;assert(f.draw(s,raid)==0);
    std::printf("Underground raid %zu triangles including the live Static mark.\n",marked);
}

void validate(){
    const auto map=generateMap(24017);
    arrivals(map);setting(map);
    Sample f(map);
    const Vec2 o=map.rooms[1].center;
    const auto view=viewOf(o);
    auto quiet=scene(map,StreetKind::None);
    assert(f.draw(quiet,view)==0&&f.lights.empty());
    for(auto kind:jobs){
        State s=scene(map,kind);
        auto& a=s.street;
        a.phase=StreetPhase::Quiet;assert(f.draw(s,view)==0);
        a.phase=StreetPhase::Warning;a.ticks=60;
        const auto warning=f.draw(s,view);
        assert(warning&&warning==f.draw(s,view));
        a.phase=StreetPhase::Active;
        const auto high=f.draw(s,view);
        const auto low=f.draw(s,view,false);
        assert(high>=low&&low>0&&!f.lights.empty());
        if(kind==StreetKind::Invasion)assert(warning>high);
        std::printf("%s high %zu, low %zu triangles.\n",streetName(kind),high,low);
        if(kind==StreetKind::Convoy){
            auto& e=s.enemies[0];
            assert(streetArt::replaces(s,e,map));
            for(const auto& v:f.solid.vertices)assert(dist(e.pos,relays::ground(v.pos))<=e.radius+.001f);
            e.id++;assert(!streetArt::replaces(s,e,map)&&f.draw(s,view)==0);e.id--;
            a.phase=StreetPhase::Lost;assert(!streetArt::replaces(s,e,map)&&f.draw(s,view)==0);
            e.action=EnemyAction::Dead;e.hp=0;a.phase=StreetPhase::Won;
            assert(streetArt::replaces(s,e,map));
            e.phase=.34f;assert(f.draw(s,view)>0);
            e.phase=1.f;assert(f.draw(s,view)==0);
            a.target=0;a.phase=StreetPhase::Active;a.to=a.pos;a.ticks=180;
            assert(streetArt::replaces(s,e,map));
            s.players[0].pos=o+front*4.f;
            for(int tick=180;tick>0;tick-=5){
                a.ticks=std::uint16_t(tick);
                assert(f.draw(s,view)>0&&f.edge(o,streetVaultRadius)>=24);
                assert(f.height(o,1.f)>.49f);
            }
            s.players[0].pos=o;
            f.draw(s,view);assert(f.height(o,1.f)<.13f);
            a.phase=StreetPhase::Won;
            assert(streetArt::replaces(s,e,map)&&f.draw(s,view)==0);
            a.target=e.id;a.phase=StreetPhase::Active;e.hp=100;e.action=EnemyAction::Chase;
            for(int i=0;i<16;++i){
                a.to=e.pos+dir(i*.41f)*4.11f;
                assert(f.draw(s,viewOf(e.pos,i*.57f),true,i*.26f)>0);
                for(const auto& v:f.solid.vertices)assert(dist(e.pos,relays::ground(v.pos))<=e.radius+.001f);
            }
        }
        if(kind==StreetKind::Storm){
            assert(f.edge(a.pos,streetShelterRadius)>=48&&f.edge(a.to,streetShelterRadius)>=24);
            a.to=a.pos;a.ticks=0;assert(f.draw(s,view)>0);
        }
        if(kind==StreetKind::Bloom||kind==StreetKind::Invasion){
            assert(f.lights.size()==2);
            if(kind==StreetKind::Bloom){
                assert(f.edge(a.pos,streetSporeRadius)>=24&&f.edge(a.to,streetSporeRadius)>=24);
                s.players[0].pos=o+front*6.f;
                f.draw(s,view);assert(f.height(a.pos,1.4f)>1.f);
                auto& p=s.players[3];p.active=true;p.pos=a.pos;
                f.draw(s,view);assert(f.height(a.pos,1.4f)<.13f);
                p.active=false;
                auto& h=s.hazards[0];h.kind=HazardKind::Beam;h.pos=a.pos-front*3;h.to=a.pos+front*3;
                h.radius=.62f;s.hazardCount=1;
                f.draw(s,view);assert(f.height(a.pos,1.4f)<.13f);
            }
            a.progress=1;a.pos=a.to;
            assert(f.draw(s,view)>0&&f.lights.size()==1);
        }
        if(kind==StreetKind::Vault){
            assert(f.edge(a.pos,streetVaultRadius)>=24&&f.height(a.pos,2.2f)<.13f);
            a.phase=StreetPhase::Won;a.ticks=80;
            f.draw(s,view);assert(!f.trace.vertices.empty()&&f.height(a.pos,2.2f)<.13f);
            a.phase=StreetPhase::Active;
        }
        if(kind==StreetKind::Hunter){
            s.enemies[0].id++;assert(f.draw(s,view)==0);s.enemies[0].id--;
        }
        assert(f.draw(s,viewOf(o+front*60.f))==0&&f.lights.empty());
        a.phase=StreetPhase::Warning;
        for(int tick=60;tick>0;tick-=3){
            a.ticks=std::uint16_t(tick);
            assert(f.draw(s,view,tick%2==0,tick*TickDt)>0);
        }
        a.phase=StreetPhase::Lost;
        if(kind!=StreetKind::Vault)assert(f.draw(s,view)==0);
    }
    auto state=scene(map,StreetKind::None);
    state.siege=true;state.tyrant=Tyrant::Engine;
    size_t peak=0;
    for(unsigned seed=24017;seed<24025;++seed){
        const auto stage=generateMap(seed);
        Sample room(stage);
        for(int i=0;i<RoomCount;++i){
            const Vec2 anchor=stage.rooms[i].center;
            state.room=i;state.players[0].pos=anchor;state.players[1].active=false;
            for(float angle:{PI*.25f,1.89f,3.82f}){
                const auto cost=room.draw(state,viewOf(anchor,angle));
                assert(cost>0);
                peak=std::max(peak,cost);
            }
            if(i==RoomCount-1){
                const auto across=anchor+right*5.46f-front*3.24f;
                room.draw(state,viewOf(anchor));
                assert(room.height(across,1.41f)>5.f);
                state.players[1].active=true;state.players[1].pos=across;
                room.draw(state,viewOf(anchor),false);
                assert(room.height(across,1.41f)<.13f);
            }
        }
    }
    std::printf("Eight siege layouts, maximum %zu triangles. Street art passed.\n",peak);
}

// Optional native plates for art review. CTest uses the headless path.
void capture(const std::filesystem::path& dest){
    std::filesystem::create_directories(dest);
    if(!DirectoryExists("assets"))ChangeDirectory(GetApplicationDirectory());
    const auto map=generateMap(24017);
    Renderer renderer;
    renderer.rebuild(map);
    auto frame=[&](State& s,const char* name,Vec2 center,float size=12.55f,bool high=true){
        Fx fx;fx.update(s,TickDt,0);
        BeginDrawing();
        ClearBackground(BLACK);
        renderer.render(s,fx,isometricCamera(center,size,1.07f),{s.tick*TickDt,0,0,1,1,0,high,high?1.f:.75f});
        rlDrawRenderBatchActive();
        const int w=GetRenderWidth(),h=GetRenderHeight();
        Image img{rlReadScreenPixels(w,h),w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        const bool ok=img.data&&ExportImage(img,(dest/(std::string(name)+".png")).string().c_str());
        if(img.data)UnloadImage(img);
        EndDrawing();
        if(!ok)throw std::runtime_error("Street plate readback failed");
    };
    const auto center=map.rooms[1].center;
    auto s=scene(map,StreetKind::Convoy);
    frame(s,"convoy",center,7.35f);
    s.tick+=12;s.enemies[0].stride+=.4f;s.enemies[0].hurt=.138f;s.street.progress=77;
    frame(s,"convoy-hit",center,7.35f);
    s.street.target=0;s.street.ticks=168;s.street.to=center;s.players[0].pos=center+front*3.19f;
    s.enemies[0].hp=0;s.enemies[0].action=EnemyAction::Dead;s.enemies[0].phase=.27f;
    frame(s,"cargo",center,8.85f);
    s=scene(map,StreetKind::Storm);frame(s,"shelter",center);
    s.players[0].pos=s.street.pos;frame(s,"shelter-low",center,12.55f,false);
    s=scene(map,StreetKind::Invasion);
    for(int i=0;i<2;++i){
        s.enemies[i].action=EnemyAction::Idle;
        s.enemies[i].duration=1.05f;s.enemies[i].phase=.31f;
    }
    s.street.phase=StreetPhase::Warning;s.street.ticks=41;
    frame(s,"drop",center,10.95f);
    s.street.ticks=14;s.tick+=27;
    for(int i=0;i<2;++i)s.enemies[i].phase=.731f;
    frame(s,"touchdown",center,10.95f);
    s.street.phase=StreetPhase::Active;s.street.ticks=552;
    for(int i=0;i<2;++i)s.enemies[i].action=EnemyAction::Chase;
    frame(s,"landed",center,10.95f);
    s=scene(map,StreetKind::Vault);s.players[0].pos=center+front*1.73f;
    frame(s,"vault",center,8.f);
    s.street.phase=StreetPhase::Won;s.street.ticks=85;frame(s,"unlocked",center,8.f);
    s=scene(map,StreetKind::Bloom);frame(s,"outbreak",center,8.4f);
    s.players[0].pos=s.street.pos;frame(s,"outbreak-low",center,8.4f,false);
    s=scene(map,StreetKind::Hunter);s.grudge=3;frame(s,"hunter",center,8.f);
    s=scene(map,StreetKind::None);
    s.grid.raid=true;s.vaultRoad=1;s.enemyCount=s.remaining=1;
    const auto shaft=map.sites[0].center;
    auto& guard=s.enemies[0];
    guard.id=38;guard.pos=shaft+right*1.93f-front*.49f;guard.radius=.94f;
    guard.kind=EnemyKind::Elite;guard.affix=Affix::Static;guard.hp=guard.maxHp=580;
    guard.action=EnemyAction::Chase;
    s.players[0].pos=shaft-right*1.95f+front*1.22f;
    guard.target=s.players[0].pos;guard.yaw=yaw(guard.target-guard.pos);
    frame(s,"vault-raid",shaft,11.28f);
    s.hazardCount=2;
    for(int i=0;i<2;++i){
        auto& h=s.hazards[i];
        const Vec2 v=i?right:front;
        h.kind=HazardKind::Beam;h.element=Element::Arc;h.hostile=true;
        h.radius=.48f;h.phase=.6f;h.duration=1.3f;
        h.pos=shaft-v*5.f;h.to=shaft+v*5.f;
    }
    frame(s,"vault-beams",shaft,11.28f,false);
    s=scene(map,StreetKind::None);s.siege=true;s.tyrant=Tyrant::Engine;
    frame(s,"gate",center);
    s.room=RoomCount-1;s.players[0].pos=map.rooms.back().center+front*1.41f;
    frame(s,"siege",map.rooms.back().center);
    frame(s,"siege-low",s.players[0].pos,12.55f,false);
    auto& boss=s.enemies[0];s.enemyCount=s.remaining=1;
    boss.id=96;boss.kind=EnemyKind::Boss;boss.pos=map.rooms.back().center;
    boss.radius=1.72f;boss.hp=boss.maxHp=1330.f;boss.action=EnemyAction::Chase;
    s.players[0].pos=boss.pos+front*3.25f;
    boss.yaw=yaw(front);boss.target=s.players[0].pos;
    frame(s,"siege-live",boss.pos);
    frame(s,"siege-follow",s.players[0].pos);
}
} // namespace

int main(int argc,char** argv){
    if(argc==1){validate();return 0;}
    if(argc!=3||std::string(argv[1])!="--capture")return 2;
    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_HIDDEN|FLAG_WINDOW_ALWAYS_RUN|FLAG_WINDOW_UNFOCUSED);
    InitWindow(960,540,"Motherland | Street study");
    if(!IsWindowReady())return 3;
    int result=0;
    try{capture(std::filesystem::absolute(argv[2]));}
    catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());result=4;}
    CloseWindow();
    return result;
}
