#include "session.hpp"
#ifdef _WIN32
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement=1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance=1;
}
#endif

namespace ml {
int entry(int argc,char** argv) {
    Options opts(argc,argv);
    sessionLog.open(opts.log);
    SetTraceLogCallback(logOutput);
    SetTraceLogLevel(LOG_INFO);
    std::error_code ec;
    fs::current_path(fs::path(GetApplicationDirectory()),ec);
    if(ec||!fs::is_regular_file("assets/shaders/world.frag"))throw std::runtime_error("Game assets missing beside application");
    unsigned flags=FLAG_WINDOW_RESIZABLE|FLAG_WINDOW_ALWAYS_RUN;
    if(opts.hidden)flags|=FLAG_WINDOW_HIDDEN|FLAG_WINDOW_UNFOCUSED;
    SetConfigFlags(flags);
    SetExitKey(KEY_NULL);
    const int w=opts.width?opts.width:1440;
    const int h=opts.height?opts.height:810;
    InitWindow(w,h,"MOTHERLAND   /   Overdrive " ML_APP_VERSION);
    if(!IsWindowReady())throw std::runtime_error("Native display unavailable");
    SetExitKey(KEY_NULL);
    SetWindowMinSize(960,540);
    if(!opts.hidden&&!opts.width) {
        int monitor=GetCurrentMonitor();
        int mw=GetMonitorWidth(monitor),mh=GetMonitorHeight(monitor);
        float fit=std::min({1.f,mw*.95f/w,mh*.88f/h});
        if(mw>0&&mh>0&&fit<1.f){
            SetWindowSize(std::max(960,int(w*fit)),std::max(540,int(h*fit)));
            SetWindowPosition((mw-GetScreenWidth())/2,(mh-GetScreenHeight())/2);
        }
    }
    if(FileExists("assets/ui/Motherland.png")){
        Image mark=LoadImage("assets/ui/Motherland.png");
        if(mark.data){
#ifndef __APPLE__
            SetWindowIcon(mark);
#endif
            UnloadImage(mark);
        }
    }
    SetTargetFPS(opts.fixed?0:opts.maxFps);
    {
        auto session=std::make_unique<runtime::Session>(opts);
        session->run();
    }
    CloseWindow();
    sessionLog.flush();
    return 0;
}
} // namespace ml
int main(int argc,char** argv){
    try{return ml::entry(argc,argv);}
    catch(const std::exception& e){
        std::fprintf(stderr,"Motherland: %s\n",e.what());
        if(ml::sessionLog.is_open()){ml::sessionLog<<"Startup or runtime error: "<<e.what()<<'\n';ml::sessionLog.flush();}
        if(IsWindowReady())CloseWindow();
        return 1;
    }
}
