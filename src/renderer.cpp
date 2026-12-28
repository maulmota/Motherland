#include "renderer.hpp"
#include "atmosphere.hpp"
#include "district.hpp"
#include "fx.hpp"
#include "aftermath.hpp"
#include "hero.hpp"
#include "crowd.inl"
#include "blacksite.inl"
#include "relays.inl"
#include "street_art.inl"
#include "render_backend.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ml {
using namespace gpu;
namespace {
constexpr int LightLimit=24;
constexpr Vector3 Up={0,1,0};
struct StaticPart{Vector3 center;float radius;int first,count,feed=-1;};

// Lift only glowing panels out of the ordinary chunks. Their powered and
// unpowered materials will sit side by side in the same static vertex buffer.
// The rest of the city retains its original order and culling boundaries.
using Circuits=std::array<Geo,blacksite::circuitCount>;
void collectFixtures(const Map& map,Geo& g,Circuits& fixtures){
    auto& v=g.vertices;
    size_t kept=0;
    for(size_t i=0;i<v.size();){
        const bool pair=v[i].quad&&i+5<v.size()&&v[i+3].quad&&v[i+2].u==255&&v[i+5].u==0;
        const size_t n=pair?6:3;
        int feed=-1;
        if(v[i].emission>.06f){
            const auto at=n==6?(v[i].pos+v[i+2].pos)*.5f:(v[i].pos+v[i+1].pos+v[i+2].pos)/3.f;
            // The final court has flush floor lamps on the turbine rail.
            // Outside it, leave the low traffic studs on the road powered.
            const Vec2 pos{at.x,at.z};
            if(at.y>.04f||lengthSq(pos-map.rooms.back().center)<9.f*9.f)
                feed=blacksite::fixtureCircuit(map,pos);
        }
        if(feed>=0){
            auto& out=fixtures[feed].vertices;
            out.insert(out.end(),v.data()+i,v.data()+i+n);
        }else{
            if(i!=kept)for(size_t j=0;j<n;j++)v[kept+j]=v[i+j];
            kept+=n;
        }
        i+=n;
    }
    v.resize(kept);
}
using crowd::Range;
struct Lamp{float score; int index;};
Color spectrum(Element e){
    return e==Element::Fire?Color{255,87,14,255}:e==Element::Corruption?Color{164,61,255,255}:Color{23,197,255,255};
}
Vector3 point(Vec2 p,float h){return {p.x,h,p.z};}
float sq(float f){return f*f;}
// Two broken suit-colour arcs pin the boots to the road. The local pair is
// larger and ivory so a fire circuit cannot be mistaken for a party colour.
// Draw these before the danger borders, never over a hostile warning.
void bootMarks(Geo& out,const State& state,int local,float bossOverlap){
    if(local<0||local>=MaxPlayers || !state.players[local].active)return;
    constexpr std::array<Color,4> dye{{{232,255,246,255},{64,194,250,255},{255,103,156,255},{183,237,85,255}}};
    int present=0;
    for(const auto& p:state.players)present+=p.active;
    const auto here=state.players[local].pos;
    // The local arc goes last, above a teammate in the same footprint.
    for(int index=0;index<MaxPlayers;index++){
        const int i=index==MaxPlayers-1?local:index+int(index>=local);
        const auto& p=state.players[i];
        if(!p.active || p.hp<=0.f)continue;
        const bool self=i==local;
        float weight=self?std::max(present>1?.76f:.63f,bossOverlap):
            std::clamp((dist(p.pos,here)-.28f)*1.56f,.12f,1.f);
        if(weight<.01f)continue;
        const auto center=point(p.pos,.121f);
        const auto shade=self?0:1+i-int(i>local);
        auto hue=dye[shade];
        hue.a=static_cast<unsigned char>((self?222:178)*weight);
        const Mat core(hue,self?1.08f:.94f,Surface::Cloth);
        const Mat under({8,16,24,static_cast<unsigned char>((self?158:120)*weight)},.12f,Surface::Cloth);
        const float radius=self?.58f:.49f;
        const float edge=self?.037f:.032f;
        auto along=[&](float a){return Vector3{std::cos(a),0,std::sin(a)};};
        for(int side=0;side<2;side++){
            const float heading=p.yaw+PI*(.5f+float(side));
            const float span=self?.97f:.80f;
            for(int k=0;k<12;k++){
                const auto a=along(heading+span*(float(k)/6.f-1.f));
                const auto b=along(heading+span*(float(k+1)/6.f-1.f));
                auto segment=[&](float inner,float outer,Mat m){
                    out.quad(center+a*inner,center+a*outer,center+b*outer,center+b*inner,m);
                };
                segment(radius-edge-.021f,radius+.019f,under);
                segment(radius-edge,radius,core);
            }
        }
    }
}

}
Camera3D isometricCamera(Vec2 floorTarget,float height,float rise,float rotation){
    const Vector3 p=point(floorTarget,.62f);
    const Vector3 axis=Vector3Normalize({std::cos(rotation),rise,std::sin(rotation)});
    return {p+axis*46.f,p,Up,height,CAMERA_ORTHOGRAPHIC};
}

struct Renderer::Impl {
    Program city,sun,blur,finish,air;
    GeometryBuffer scenery;
    std::array<GeometryBuffer,3> dynamic,plasma,cloud,warnings;
    std::array<Vector4,36> silhouettes{};
    int frame{};
    unsigned screen{};
    Texture2D asphalt{};
    SurfaceTarget scene,shadow,reflection,playerDepth,salt,choirDepth;
    std::array<SurfaceTarget,3> glow,intermediate;
    std::vector<StaticPart> parts;
    std::vector<Range> ranges;
    std::vector<Light> practicals,lights;
    std::vector<Vector3> vents;
    std::vector<Lamp> rank;
    std::array<Vector4,LightLimit> lampPos{},lampColor{};
    blacksite::Sites sites{};
    Map terminalFloor{};
    blacksite::Outage outage;
    relays::Rig relayRig{};
    std::vector<int> feeds;
    Geo bodies,traces,smoke,rims;
    std::array<Enemy,MaxEnemies> inShot{};
    std::array<crowd::Batch,4> batch;
    const int concurrency=std::min(4,int(std::thread::hardware_concurrency()/2));
    RenderMetrics stats{};
    Atmosphere weather=atmosphereFor(Theme::Salt);
    explicit Impl(const std::string& root):
        city(root,"world","world"),sun(root,"shadow","shadow"),
        blur(root,"screen","glow"),finish(root,"screen","finish"),air(root,"screen","salt"){
        screen=rlLoadVertexArray();
        asphalt=LoadTexture((root+"/materials/asphalt.png").c_str());
        if(!asphalt.id)throw std::runtime_error("Missing road material");
        GenTextureMipmaps(&asphalt);
        SetTextureFilter(asphalt,TEXTURE_FILTER_TRILINEAR);
        SetTextureWrap(asphalt,TEXTURE_WRAP_REPEAT);
        bodies.reserve(120000);traces.reserve(56000);
    }
    ~Impl(){
        if(asphalt.id)UnloadTexture(asphalt);
        if(screen)rlUnloadVertexArray(screen);
    }
    void rebuild(const Map& map){
        std::vector<DistrictChunk> chunks;
        parts.clear();practicals.clear();
        weather=atmosphereFor(themeFor(map.seed));
        buildDistrict(map,chunks,practicals);
        vents=districtVents(map);
        for(int i=0;i<RoomCount-1;i++)sites[i]=blacksite::locate(map,i);
        relayRig.rebuild(map);
        // Keep the clearance grid and centres for interaction and relay
        // sightlines without borrowing the generator's map or its props.
        terminalFloor.tiles=map.tiles;
        terminalFloor.rooms=map.rooms;
        terminalFloor.sites=map.sites;
        outage={};feeds.clear();
        for(auto& l:practicals) {
            l.intensity=std::min(l.intensity*.56f,2.9f);
            l.radius=std::max(1.3f,l.radius*.85f);
            feeds.push_back(blacksite::fixtureCircuit(map,{l.pos.x,l.pos.z}));
        }
        Circuits fixtures;
        size_t total=0,alternate=0;
        for(auto& c:chunks){
            total+=c.geo.vertices.size();
            collectFixtures(map,c.geo,fixtures);
        }
        for(const auto& g:fixtures)alternate+=g.vertices.size();
        if(total+alternate>size_t(std::numeric_limits<int>::max())/sizeof(Vertex))
            throw std::runtime_error("District exceeded addressable buffer size");
        scenery.allocate(int(total+alternate),false);
        for(const auto& c:chunks)if(!c.geo.vertices.empty()){
            int offset=scenery.count;
            parts.push_back({c.center,c.radius,offset,int(c.geo.vertices.size())});
            scenery.write(c.geo,offset);
        }
        for(int feed=0;feed<blacksite::circuitCount;feed++){
            auto& g=fixtures[feed];
            if(g.vertices.empty())continue;
            const int start=scenery.count;
            scenery.write(g,start);
            const auto center=point(feed>=blacksite::arenaFeed?map.rooms.back().center:sites[feed/2].pad,2.4f);
            float extent=0.f;
            for(auto& v:g.vertices){
                extent=std::max(extent,Vector3LengthSqr(v.pos-center));
                v.emission=0;v.surface=uint8_t(Surface::Default);
                v.color={32,42,48,255};
            }
            scenery.write(g,scenery.count);
            parts.push_back({center,std::sqrt(extent),start,int(g.vertices.size()),feed});
        }
        TraceLog(LOG_INFO,"Motherland: district %u, %d chunks, %d triangles, %d lights, %d switched triangles",
            map.seed,int(parts.size()),int(total/3),int(practicals.size()),int(alternate/3));
    }
    void selectChunks(Camera3D cam,float aspect){
        const auto back=Vector3Normalize(cam.position-cam.target);
        const auto right=Vector3Normalize(Vector3CrossProduct(cam.up,back));
        const auto up=Vector3CrossProduct(back,right);
        const float half=cam.fovy*.5f;
        ranges.clear();
        for(const auto& c:parts) {
            auto to=c.center-cam.target;
            const float pad=c.radius+3.8f;
            if(std::abs(Vector3DotProduct(to,right))>half*aspect+pad)continue;
            if(std::abs(Vector3DotProduct(to,up))>half+pad+std::abs(c.center.y)*1.55f)continue;
            stats.staticTris+=c.count/3; stats.visibleChunks++;
            const int first=c.first+(outage.dark(c.feed)?c.count:0);
            if(!ranges.empty() && ranges.back().first+ranges.back().count==first)ranges.back().count+=c.count;
            else ranges.push_back({first,c.count});
        }
    }
    void drawCity()const{
        if(!scenery.count)return;
        rlEnableVertexArray(scenery.vao);
        for(auto r:ranges)rlDrawVertexArray(r.first,r.count);
    }
    void packLights(const std::vector<Light>& all,Vector3 focus,int maxLights,std::span<const int> circuits={}){
        rank.clear();
        for(int i=0;i<int(all.size());i++){
            if(!circuits.empty()&&outage.dark(circuits[i]))continue;
            auto& light=all[i];
            if(light.radius<=.01f || light.intensity<=.001f)continue;
            float d2=Vector3LengthSqr(light.pos-focus);
            if(d2>sq(21.f+light.radius))continue;
            rank.push_back({light.intensity*light.radius/(2.f+d2),i});
        }
        const int n=std::min({int(rank.size()),maxLights,LightLimit-stats.lights});
        std::partial_sort(rank.begin(),rank.begin()+n,rank.end(),[](Lamp a,Lamp b){
            return a.score!=b.score?a.score>b.score:a.index<b.index;
        });
        for(int i=0;i<n;i++){
            const Light& l=all[rank[i].index];
            const int j=stats.lights++;
            lampPos[j]={l.pos.x,l.pos.y,l.pos.z,1.f/sq(l.radius)};
            float k=l.intensity/(255.f*255.f);
            lampColor[j]={k*sq(float(l.color.r)),k*sq(float(l.color.g)),k*sq(float(l.color.b)),1};
        }
    }
    void full()const{
        rlEnableVertexArray(screen);rlDrawVertexArray(0,3);
    }
    void streak(const SurfaceTarget& dest,const SurfaceTarget& source,Vector2 delta,float threshold){
        dest.begin(false);
        blur.use();blur.texture("source",0,source.color);
        blur.set("spacing",delta);blur.set("threshold",threshold);
        full();
    }
    void render(const State& state,const Fx& fx,const Camera3D& cam,const FrameLook& look, const Aftermath* aftermath){
        const int outputW=std::max(GetRenderWidth(),1),outputH=std::max(GetRenderHeight(),1);
        const auto scale=std::min(std::clamp(look.resolution,.45f,1.5f),4096.f/std::max(outputW,outputH));
        const int w=std::max(8,int(outputW*scale)),h=std::max(8,int(outputH*scale));
        const float aspect=float(outputW)/outputH;
        stats={}; stats.sceneWidth=w;stats.sceneHeight=h;
        rlDrawRenderBatchActive();
        rlActiveTextureSlot(0);
        scene.fit(w,h,true);
        salt.fit(look.high?w/3:4,look.high?h/3:4,false);
        playerDepth.fit(w,h,true,RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        reflection.fit(look.high?w/2:8,look.high?h/2:8,true);
        const int res=look.high?2048:1024;
        shadow.fit(res,res,true,RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
        for(int i=0;i<3;i++){
            const int k=2<<(i*2);
            glow[i].fit(w/k,h/k,false);
            intermediate[i].fit(w/k,h/k,false);
        }
        const Matrix view=ortho(cam,aspect);
        const Vector3 axis=Vector3Normalize(cam.position-cam.target);
        Vector3 focus=cam.target;
        if(look.localSlot>=0&&look.localSlot<MaxPlayers&&state.players[look.localSlot].active)
            focus=point(state.players[look.localSlot].pos,1.05f);
        const float extent=std::max(30.f,cam.fovy*aspect+7.f);
        const auto sunDir=Vector3Normalize(weather.sun);
        auto sRight=Vector3Normalize(Vector3CrossProduct(Up,sunDir));
        auto sUp=Vector3CrossProduct(sunDir,sRight);
        auto quant=[&](float n){float texel=extent/res;return std::round(n/texel)*texel-n;};
        const Vector3 anchor=cam.target+sRight*quant(Vector3DotProduct(sRight,cam.target))
            +sUp*quant(Vector3DotProduct(sUp,cam.target));
        const Matrix sunView=ortho({anchor+sunDir*52.f,anchor,Up,extent,CAMERA_ORTHOGRAPHIC},1);
        bodies.clear();traces.clear();smoke.clear();lights.clear();rims.clear();
        int bodyCount=0;
        Vector3 edgeOrigin=focus;
        float edgeFlux=0;
        const Player* self=look.localSlot>=0 && look.localSlot<MaxPlayers ? &state.players[look.localSlot]:nullptr;
        const bool standing=self && self->active && self->hp>0.f;
        const bool marksman=standing && self->diver==Diver::Sable;
        const auto right=Vector3Normalize(Vector3CrossProduct(Up,axis)),up=Vector3CrossProduct(axis,right);
        const crowd::View crowdView(cam,aspect,right,up,sunDir);
        int visibleCount=0;
        Range localBody{},choir{};
        float behindChoir=0;
        for(int i=0;i<state.enemyCount;i++){
            auto& e=state.enemies[i];
            if(bodyCount<32 && dist(e.pos,{focus.x,focus.z})<10.f && e.hp>0){
                silhouettes[bodyCount++]={e.pos.x,e.pos.z,e.radius*.79f,monsterHeight(e,state.tyrant)*.76f};
            }
            if(streetArt::replaces(state,e,terminalFloor))continue;
            if(!crowdView.visible(e))continue;
            inShot[visibleCount++]=e;
            if(e.kind==EnemyKind::Boss){
                // Only show a solo locator if the camera can actually put
                // the live crown over the local fighter.
                if(e.hp>0){
                    const auto delta=point(e.pos,1.55f)-focus;
                    const float toward=Vector3DotProduct(axis,delta);
                    const float radius=Vector3Length(delta-axis*toward);
                    behindChoir=std::clamp((3.15f-radius)*.94f,0.f,1.f)*std::clamp(toward+.17f,0.f,1.f);
                }
                const Color aura=e.bossForm==BossForm::Whiteout ? Color{72,181,255,255} :
                                 e.bossForm==BossForm::Maelstrom ? Color{31,224,168,255} :
                                 e.bossForm==BossForm::Harvester ? Color{255,90,12,255} :
                                 e.bossForm==BossForm::Widow ? Color{127,255,45,255} :
                                 e.bossForm==BossForm::Obelisk ? Color{138,80,255,255} : tyrantAura(state.tyrant);
                lights.push_back({point(e.pos,2.55f),aura,6.0f,1.6f});
            }
        }
        // Keep short lists inline. Dense frames build contiguous slices
        // alongside hero poses and effects, then upload in original order.
        const auto theme=themeFor(state.seed);
        const int jobs=std::min(concurrency,visibleCount/11);
        const std::span<const Enemy> actors(inShot.data(),visibleCount);
        const auto operatorId=state.call.phase==CallPhase::Calling?state.call.target:0u;
        const float press=std::clamp((state.remaining-18.f)/46.f,0.f,1.f);
        if(jobs<2)choir=crowd::append(bodies,actors,look.seconds,theme,press,operatorId,state.tyrant);
        else for(int j=0;j<jobs;++j) {
            const int begin=j*visibleCount/jobs,end=(j+1)*visibleCount/jobs;
            batch[j].start(actors.subspan(begin,end-begin),look.seconds,theme,press,operatorId,state.tyrant);
        }
        int enemyVertices=int(bodies.vertices.size());
        for(int i=0;i<MaxPlayers;i++){
            auto& p=state.players[i]; if(!p.active)continue;
            const int first=int(bodies.vertices.size());
            const int livery=i==look.localSlot?0:1+i-int(i>look.localSlot);
            auto blade=drawHero(bodies,p,look.seconds,livery);
            if(i==look.localSlot)localBody={first,int(bodies.vertices.size())-first};
            silhouettes[bodyCount++]={p.pos.x,p.pos.z,.31f,p.hp>0?1.69f:.52f};
            const Color edge=p.diver!=Diver::Mote?spectrum(p.element):
                p.element==Element::Arc?Color{139,231,255,255}:
                p.element==Element::Fire?Color{172,91,255,255}:Color{255,214,115,255};
            const float emitter=p.diver==Diver::Mote?1.f:p.diver==Diver::Rook?.90f:p.diver==Diver::Sable?.96f:.61f;
            const auto pos=blade.base+(blade.tip-blade.base)*emitter;
            if(i==look.localSlot){
                edgeOrigin=pos;edgeOrigin.y=std::max(edgeOrigin.y,.63f);
                edgeFlux=std::clamp(blade.power,0.f,1.f);
                float bright=.35f+.12f*p.charge+11.65f*edgeFlux;
                lampPos[0]={edgeOrigin.x,edgeOrigin.y,edgeOrigin.z,1.f/sq(3.36f+4.72f*edgeFlux)};
                const float scaleLight=bright/(255.f*255.f);
                lampColor[0]={sq(float(edge.r))*scaleLight,sq(float(edge.g))*scaleLight,sq(float(edge.b))*scaleLight,1};
                stats.lights=1;
            }else lights.push_back({pos,edge,4.8f,.34f+4.f*blade.power});
            lights.push_back({point(p.pos,2.34f)+axis*.5f,{255,175,109,255},3.6f,.25f});
        }
        outage.observe(state.grid,blackoutContract(state),blackoutWon(state));
        blacksite::draw(sites,terminalFloor,bodies,lights,state,crowdView,look.seconds,outage);
        relayRig.draw(bodies,traces,lights,state,terminalFloor,crowdView,look.seconds);
        relayRig.court(bodies,state,crowdView,outage.trip);
        streetArt::draw(bodies,traces,smoke,lights,state,terminalFloor,crowdView,look.seconds,look.high);
        if(aftermath)aftermath->draw(bodies,traces,smoke,cam.target,look.seconds);
        fx.draw(bodies,traces,lights,axis*-1.f,&smoke,look.high);
        bootMarks(rims,state,look.localSlot,behindChoir);
        const int firstUrgent=drawDangerRims(rims,state);
        drawDistrictAir(traces,vents,cam.target,axis,look.seconds);
        drawWeather(traces,smoke,weather,cam.target,right,up,look.seconds,&terminalFloor,look.high);
        stats.fxTris=int((traces.vertices.size()+rims.vertices.size()+smoke.vertices.size())/3);
        packLights(lights,focus,look.high?13:8);
        packLights(practicals,focus,look.high?LightLimit:9,feeds);
        selectChunks(cam,aspect);
        frame=(frame+1)%3;
        auto& solid=dynamic[frame];auto& add=plasma[frame];
        auto& vapor=cloud[frame];auto& ink=warnings[frame];
        if(jobs>=2) {
            int total=0;
            for(int j=0;j<jobs;++j){
                batch[j].wait();
                const auto& part=batch[j];
                if(part.boss.count)choir={total+part.boss.first,part.boss.count};
                total+=int(part.mesh.vertices.size());
            }
            enemyVertices=total;
            localBody.first+=total;
            total+=int(bodies.vertices.size());
            solid.count=0;
            if(total>solid.capacity)solid.allocate(std::max(total+total/2,16384),true);
            for(int j=0;j<jobs;++j)solid.write(batch[j].mesh,solid.count);
            solid.write(bodies,solid.count);
        } else solid.stream(bodies);
        stats.dynamicTris=solid.count/3;
        add.stream(traces);vapor.stream(smoke);ink.stream(rims);
        rlDisableBackfaceCulling();rlDisableColorBlend();
        rlEnableDepthMask();rlEnableDepthTest();
        shadow.begin();
        sun.use();sun.set("viewProjection",sunView);
        drawCity();solid.draw();

        // A separate depth prepass lets a translucent, multi-layered boss
        // composite just its nearest surface. Keep the uncropped silhouette
        // for the moon shadow and the mirror. It also masks the danger rims.
        // Reuse the foreground mask for a packed fight. It holds only
        // enemies, never a wall or friendly suit. The final pass samples
        // the local suit depth separately to keep the diver uninterrupted.
        const bool screenCrowd=!choir.count && enemyVertices>0 &&
            visibleCount>=12 && firstUrgent<ink.count;
        if(choir.count || screenCrowd){
            choirDepth.fit(w,h,true,RL_PIXELFORMAT_UNCOMPRESSED_GRAYSCALE);
            choirDepth.begin();
            sun.use();sun.set("viewProjection",view);
            rlEnableVertexArray(solid.vao);
            if(screenCrowd)rlDrawVertexArray(0,enemyVertices);
            else rlDrawVertexArray(choir.first,choir.count);
        }
        // Compare the local player's exact animated surface with scene depth,
        // so a larger enemy can cross the camera without concealing the player.
        playerDepth.begin();
        if(localBody.count) {
            city.use();city.set("viewProjection",view);city.set("sunProjection",sunView);
            // Apple GL validates all active samplers at draw, including those
            // inside a conditional skipped by the suit-only fragment path.
            city.texture("sunMap",0,shadow.depth);
            city.texture("reflected",1,asphalt.id);
            city.texture("gritMap",2,asphalt.id);
            city.texture("crownDepth",3,shadow.depth);
            city.texture("diverDepth",4,shadow.depth);
            city.set("mirror",1.f);city.set("viewAxis",axis);city.set("mode",4);
            rlEnableVertexArray(solid.vao);
            rlDrawVertexArray(localBody.first,localBody.count);
        }
        auto scenePass=[&](bool mirror){
            (mirror?reflection:scene).begin();
            city.use();
            city.set("viewProjection",view);city.set("sunProjection",sunView);
            city.set("sunlight",sunDir);city.set("center",cam.target);
            city.set("climate",int(weather.theme));city.set("keyLight",weather.key);
            city.set("skyLight",weather.sky);city.set("bounceLight",weather.bounce);
            city.set("farColor",weather.farDust);
            city.set("focus",focus);city.set("viewAxis",axis);
            city.set("seconds",look.seconds);city.set("high",int(look.high));
            city.set("mirror",mirror?-1.f:1.f);
            city.set("lightCount",stats.lights);
            city.set("gunner",int(marksman));city.set("edgeFlux",edgeFlux);city.set("edgeOrigin",edgeOrigin);
            city.set("bodyCount",bodyCount);city.list("blocker[0]",silhouettes.data(),bodyCount);
            city.list("lightPos[0]",lampPos.data(),stats.lights);
            city.list("lightRGB[0]",lampColor.data(),stats.lights);
            city.texture("sunMap",0,shadow.depth);
            city.texture("reflected",1,mirror?asphalt.id:reflection.color);
            city.texture("gritMap",2,asphalt.id);
            city.texture("crownDepth",3,choir.count||screenCrowd?choirDepth.depth:shadow.depth);
            city.texture("diverDepth",4,playerDepth.depth);
            city.set("veil",0);city.set("mode",0);
            drawCity();
            city.set("mode",1);
            if(!mirror && choir.count){
                // Draw the street, party and all other enemies behind the Choir
                // before fading the area on the diver's actual line of sight.
                rlEnableVertexArray(solid.vao);
                if(choir.first>0)rlDrawVertexArray(0,choir.first);
                const int rest=choir.first+choir.count;
                if(rest<solid.count)rlDrawVertexArray(rest,solid.count-rest);
                rlEnableColorBlend();city.set("veil",1);
                rlDrawVertexArray(choir.first,choir.count);
                city.set("veil",0);
            }else solid.draw();
            rlEnableColorBlend();rlDisableDepthMask();
            if(!mirror && vapor.count){
                city.set("mode",3);vapor.draw();
            }
            rlSetBlendMode(RL_BLEND_ADDITIVE);
            // A blend-mode change can flush raylib's batch, restoring its default shader.
            city.use();city.set("mode",2);
            add.draw();
            rlSetBlendMode(RL_BLEND_ALPHA);
            if(!mirror && ink.count){
                // Restore warm edges after additive plasma so a violet cast
                // cannot tint every danger cue. Hidden sections are fainter.
                city.use();city.set("mode",3);ink.draw();
                if(choir.count || screenCrowd){
                    rlDisableDepthTest();
                    city.set("mode",5);
                    if(screenCrowd){
                        rlEnableVertexArray(ink.vao);
                        rlDrawVertexArray(firstUrgent,ink.count-firstUrgent);
                    }else ink.draw();
                    rlEnableDepthTest();
                }
            }
            rlEnableDepthMask();rlDisableColorBlend();
        };
        if(look.high)scenePass(true);
        scenePass(false);

        rlDisableDepthTest();rlDisableDepthMask();
        if(look.high){
            salt.begin(false);air.use();
            air.texture("depthTex",0,scene.depth);
            air.texture("sunMap",1,shadow.depth);
            air.set("eye",cam.position);
            air.set("viewAxis",axis);
            air.set("horizontal",right*(cam.fovy*aspect));
            air.set("vertical",up*cam.fovy);
            air.set("sunProjection",sunView);
            air.set("seconds",look.seconds);
            air.set("climate",int(weather.theme));air.set("wind",weather.wind);
            air.set("shade",weather.airShadow);air.set("sunTint",weather.airLight);
            air.set("lightCount",stats.lights);
            air.list("lightPos[0]",lampPos.data(),stats.lights);
            air.list("lightRGB[0]",lampColor.data(),stats.lights);
            full();
        }
        const SurfaceTarget* last=&scene;
        for(int i=0;i<3;i++){
            auto& t=intermediate[i];auto& g=glow[i];
            streak(t,*last,{1.12f/t.w,0},i==0?.89f:0.f);
            streak(g,t,{0,1.12f/t.h},0);
            last=&g;
        }
        rlDisableFramebuffer();
        rlViewport(0,0,outputW,outputH);
        finish.use();finish.texture("scene",0,scene.color);finish.texture("depthTex",1,scene.depth);
        finish.texture("nearGlow",2,glow[0].color); finish.texture("haze",3,glow[1].color);
        finish.texture("halation",4,glow[2].color);
        finish.texture("playerDepth",5,playerDepth.depth);
        finish.texture("salt",6,salt.color);
        finish.texture("suit",7,playerDepth.color);
        finish.set("pixel",Vector2{1.f/w,1.f/h});
        finish.set("art",Vector4{look.seconds,look.impact,look.hurt,look.fringe});
        // The local cutter can disappear inside her own vortex. Reuse the
        // animated suit depth, keeping the rest of each strike fully lit.
        const bool breacher=standing && self->diver==Diver::Rook;
        const float hot=std::clamp(std::max(look.impact,edgeFlux),0.f,1.f);
        const float edge=breacher?.23f+.39f*hot:marksman?.10f+.29f*hot:.16f+.43f*hot;
        finish.set("suitEdge",standing?edge:0.f);
        finish.set("suitTint",marksman?Vector3{.93f,.77f,1.f}:
                              breacher?Vector3{1.f,.867f,.535f}:Vector3{1.f,.966f,.81f});
        finish.set("cameraHeight",cam.fovy);finish.set("exposure",look.exposure);
        finish.set("high",int(look.high));finish.set("duel",int(choir.count!=0));full();

        rlDisableVertexArray();rlDisableVertexBuffer();rlDisableShader();
        for(int i=7;i>=0;i--){rlActiveTextureSlot(i);rlDisableTexture();}
        rlEnableDepthMask();rlEnableColorBlend();rlEnableBackfaceCulling();
    }
};
Renderer::Renderer(const std::string& root):impl(std::make_unique<Impl>(root)){}
Renderer::~Renderer()=default;
void Renderer::rebuild(const Map& map){impl->rebuild(map);}
void Renderer::render(const State& state,const Fx& fx,const Camera3D& view,const FrameLook& look, const Aftermath* aftermath){
    impl->render(state,fx,view,look,aftermath);
}
RenderMetrics Renderer::metrics()const{return impl->stats;}
} // namespace ml
