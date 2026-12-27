// Render the real gameplay loop from reproducible inputs, on a hidden native window.
// Usage: motherland_look OUTPUT-DIR SEED WIDTH HEIGHT TICK TICK ... [--clean] [--low] [--zoom=12]
#include "camera.hpp"
#include "fx.hpp"
#include "aftermath.hpp"
#include "ui.hpp"
#include "pilot.hpp"
#include <rlgl.h>
#include <array>
#include <filesystem>
#include <cstdio>
#include <set>
#include <string>
#include <stdexcept>
#include <utility>
namespace fs=std::filesystem;
int main(int argc,char** argv){
    using namespace ml;
    if(argc<6)return 2;
    const fs::path dest=fs::absolute(argv[1]); fs::create_directories(dest);
    const uint32_t seed=uint32_t(std::stoul(argv[2]));
    int w=std::stoi(argv[3]),h=std::stoi(argv[4]);
    std::set<int> ticks;
    bool clean=false,low=false;
    FollowCamera follow;
    for(int i=5;i<argc;++i){
        std::string a=argv[i];
        if(a=="--clean")clean=true;
        else if(a=="--low")low=true;
        else if(a.find("--zoom=")==0)follow.goal=std::stof(a.substr(7));
        else ticks.insert(std::stoi(a));
    }
    if(ticks.empty())return 2;
    SetConfigFlags(FLAG_WINDOW_HIDDEN|FLAG_WINDOW_ALWAYS_RUN|FLAG_WINDOW_UNFOCUSED);
    InitWindow(w,h,"Motherland | Look development");
    SetExitKey(KEY_NULL);
    if(!IsWindowReady())return 3;
    if(!DirectoryExists("assets"))ChangeDirectory(GetApplicationDirectory());
    int status=0;
    try{
        Map map=generateMap(seed);Sim sim(map);
        Renderer render;Fx fx;Aftermath aftermath;Ui ui;
        render.rebuild(map);ui.startPlay();
        State& s=sim.state;
        std::array<Input,MaxPlayers> in{};
        int i=0;
        for(;i<=*ticks.rbegin();i++){
            if(i>0){in[0]=autopilot(s,map,0);sim.step(in);}
            fx.update(s,TickDt,0);aftermath.update(s,map,TickDt);
            const float t=i*TickDt;
            auto camera=follow.update(s.players[0],TickDt,fx.kick(),t);
            if(!ticks.count(i))continue;
            BeginDrawing();
            ClearBackground(BLACK);
            render.render(s,fx,camera,{t,fx.kick(),s.players[0].hurt/.18f,1.f,1.f,0,!low},&aftermath);
            if(!clean)ui.draw(UiFrame{s,map,camera});
            rlDrawRenderBatchActive();
            const int rw=GetRenderWidth(),rh=GetRenderHeight();
            Image img{rlReadScreenPixels(rw,rh),rw,rh,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            char filename[96];
            std::snprintf(filename,sizeof(filename),"%u-%05d.png",seed,i);
            if(!img.data||!ExportImage(img,(dest/filename).string().c_str()))throw std::runtime_error("Image readback failed");
            UnloadImage(img);
            EndDrawing();
            const auto m=render.metrics();
            std::printf("%d ROOM %d wave %d action %d phase %.2f mobs %d tris %d+%d+%d\n",i,s.room,s.wave,
                int(s.players[0].action),s.players[0].phase,s.enemyCount,m.staticTris,m.dynamicTris,m.fxTris);
        }
    }catch(const std::exception& e){std::fprintf(stderr,"Render failed: %s\n",e.what());status=1;}
    CloseWindow();return status;
}
