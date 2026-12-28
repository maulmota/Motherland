#pragma once
#include "divers.hpp"
#include "difficulty.hpp"
#include "overdrive.hpp"
#include <raylib.h>
#include <rlgl.h>
#include <cstdint>
#include <charconv>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <filesystem>
#include <limits>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace ml {
namespace fs=std::filesystem;
inline fs::path storage() {
#ifdef _WIN32
    wchar_t* base=nullptr;
    size_t length{};
    if(_wdupenv_s(&base,&length,L"LOCALAPPDATA")==0 && base){
        fs::path dir=fs::path(base)/L"Motherland";
        std::free(base);return dir;
    }
#elif defined(__APPLE__)
    if(auto p=std::getenv("HOME"))return fs::path(p)/"Library/Application Support/Motherland";
#else
    if(auto p=std::getenv("XDG_DATA_HOME"))return fs::path(p)/"Motherland";
    if(auto p=std::getenv("HOME"))return fs::path(p)/".local/share/Motherland";
#endif
    return fs::temp_directory_path()/"Motherland";
}
inline std::mutex logGuard;
inline std::ofstream sessionLog;
inline int errors{};
inline void logOutput(int level,const char* format,va_list args){
    char line[8192];
    std::vsnprintf(line,sizeof(line),format,args);
    std::lock_guard lock(logGuard);
    if(level>=LOG_ERROR)++errors;
    if(sessionLog){sessionLog<<line<<'\n';if(level>=LOG_WARNING)sessionLog.flush();}
    if(level>=LOG_WARNING)std::fprintf(stderr,"%s\n",line);
}
struct Options {
    bool alternate{};
    int districts{1},riskCard{-1},bots{};
    bool secondMod{},assault{};
    int partnerIndex{};
    std::uint8_t buy{};
    std::uint8_t siteMask{};
    bool exitOnEnd{}, self{}, hidden{}, standalone{}, host{}, autopilot{}, clean{}, timing{}, low{}, silent{}, fixed{}, audioCheck{}, waitForGuest{}, loopback{}, menu{};
    std::string join, key;
    uint16_t port{42963};
    int frames{}, width{}, height{}, captureFrom{},every{1},maxFps{144},waitParty{2};
    float zoom{}, renderScale{1.f};
    std::optional<uint32_t> seed;
    std::optional<Diver> diver;
    std::optional<Difficulty> difficulty;
    fs::path log,report,out,stream,events,mix;
    std::set<int> shots;
    explicit Options(int argc,char** argv) {
        bool keyInput=false,keySet=false;
        for(int i=1;i<argc;i++){
            std::string_view a=argv[i];
            auto value=[&]()->std::string{
                if(i+1>=argc)throw std::runtime_error("Missing option parameter");
                return argv[++i];
            };
            auto num=[&](int min,int max){
                auto x=std::stoi(value());
                if(x<min||x>max)throw std::runtime_error("Option is out of range");
                return x;
            };
            if(a=="--selftest"){self=hidden=standalone=autopilot=fixed=true;frames=6;width=960;height=540;seed=24017;}
            else if(a=="--alternate")alternate=true;
            else if(a=="--bots")bots=num(0,3);
            else if(a=="--other-companion")partnerIndex=1;
            else if(a=="--third-companion")partnerIndex=2;
            else if(a=="--second-mod")secondMod=true;
            else if(a=="--buy")buy=std::uint8_t(num(0,maxDeal));
            else if(a=="--assault")assault=true;
            else if(a=="--districts")districts=num(1,1000);
            else if(a=="--redline")riskCard=num(1,3)-1;
            else if(a=="--sites")siteMask=static_cast<std::uint8_t>(num(0,15));
            else if(a=="--difficulty"){
                Difficulty tier{};
                if(!parseDifficulty(value(),tier))throw std::runtime_error("Select --difficulty story, standard, onslaught, cataclysm, insane, insane-ii or insane-iii");
                difficulty=tier;
            }
            else if(a=="--diver"){
                auto name=value();
                for(auto& c:name)if(c>='A' && c<='Z')c=char(c-'A'+'a');
                if(name=="vesper")diver=Diver::Vesper;
                else if(name=="rook")diver=Diver::Rook;
                else if(name=="sable")diver=Diver::Sable;
                else if(name=="mote")diver=Diver::Mote;
                else throw std::runtime_error("Select --diver vesper, rook, sable or mote");
            }
            else if(a=="--demo"){standalone=autopilot=true;}
            else if(a=="--pilot")autopilot=true;
            else if(a=="--solo")standalone=true;
            else if(a=="--host")host=true;
            else if(a=="--join")join=value();
            else if(a=="--port")port=uint16_t(num(1,65535));
            else if(a=="--key" || a=="--key-stdin"){
                if(keySet)throw std::runtime_error("Select one source for the invite key");
                keySet=true;
                if(a=="--key-stdin")keyInput=true;
                else key=value();
            }
            else if(a=="--wait-guest")waitForGuest=true;
            else if(a=="--wait-party"){waitForGuest=true;waitParty=num(2,4);}
            else if(a=="--loopback")loopback=true;
            else if(a=="--exit-on-end")exitOnEnd=true;
            else if(a=="--hidden")hidden=true;
            else if(a=="--mute")silent=true;
            else if(a=="--clean")clean=true;
            else if(a=="--low")low=true;
            else if(a=="--menu")menu=true;
            else if(a=="--fixed")fixed=true;
            else if(a=="--audio-test")audioCheck=true;
            else if(a=="--benchmark")timing=true;
            else if(a=="--frames")frames=num(1,3600000);
            else if(a=="--fps")maxFps=num(0,600);
            else if(a=="--width")width=num(640,8192);
            else if(a=="--height")height=num(360,4320);
            else if(a=="--shot")shots.insert(num(0,3600000));
            else if(a=="--from")captureFrom=num(0,3600000);
            else if(a=="--every")every=num(1,240);
            else if(a=="--out")out=fs::absolute(value());
            else if(a=="--raw"){ auto v=value(); stream=v=="-"?fs::path("-"):fs::absolute(v); }
            else if(a=="--log")log=fs::absolute(value());
            else if(a=="--report")report=fs::absolute(value());
            else if(a=="--events")events=fs::absolute(value());
            else if(a=="--mix")mix=fs::absolute(value());
            else if(a=="--scale")renderScale=num(45,150)*.01f;
            else if(a=="--zoom"){
                auto v=value();
                char* end=nullptr;
                zoom=std::strtof(v.c_str(),&end);
                if(end!=v.c_str()+v.size() || !(zoom>=4.35f && zoom<=18.3f))
                    throw std::runtime_error("Zoom must be in range 4.35 to 18.3");
            }
            else if(a=="--seed"){
                auto s=value();uint32_t v{};
                auto [ptr,err]=std::from_chars(s.data(),s.data()+s.size(),v);
                if(err!=std::errc{} || ptr!=s.data()+s.size())throw std::runtime_error("Invalid seed");
                seed=v;
            }else throw std::runtime_error("Unrecognized startup option");
        }
        if(!shots.empty()&&out.empty())throw std::runtime_error("Use --out for requested screenshots");
        if(!out.empty())fs::create_directories(out);
        if((waitForGuest||loopback)&&!host)throw std::runtime_error("Select --host for host-only diagnostics");
        if(partnerIndex && bots!=1)throw std::runtime_error("--other-companion and --third-companion require --bots 1");
        if(bots&&!join.empty())throw std::runtime_error("Only the host can add companions");
        if(host&&!join.empty())throw std::runtime_error("Select a single online role");
        if(!mix.empty()&&(!fixed||!hidden||audioCheck||frames<1))throw std::runtime_error("Offline audio needs a hidden fixed frame budget without --audio-test");
        if(stream=="-"&&(!fixed||!hidden))throw std::runtime_error("Piped frames require --fixed --hidden");
        if(!stream.empty() && frames==0)throw std::runtime_error("Select a frame limit to export");
        if(keyInput){
            if(!host && join.empty())throw std::runtime_error("Piped keys require a host or guest");
            for(int ch=std::getchar();ch!='\n' && ch!='\r' && ch!=EOF;ch=std::getchar()){
                if(key.size()>=24 || ch<32 || ch>126)throw std::runtime_error("Invalid invite key on standard input");
                key.push_back(static_cast<char>(ch));
            }
            if(key.size()<4)throw std::runtime_error("Missing or incomplete invite key on standard input");
        }
        if(log.empty())log=storage()/(self?"Selftest.log":!join.empty()?"Guest.log":host?"Host.log":"Game.log");
        if(hidden||fixed)silent=true;
        if((alternate||districts>1||riskCard>=0||siteMask)&&!autopilot && !hidden)
            throw std::runtime_error("Test loadouts and district controls require a test session");
        if(hidden && !frames)throw std::runtime_error("Hidden games need a frame budget");
        if(fixed && (host||!join.empty()))throw std::runtime_error("Online play needs the real-time clock");
        fs::create_directories(log.parent_path());
    }
};
struct Preferences {
    bool mute{},high{true},motion{true},numbers{true};
    float zoom{12.55f};
    Diver diver{Diver::Vesper};
    unsigned presets{};
    Difficulty difficulty{Difficulty::Standard};
    void load(){
        std::ifstream f(storage()/"play.cfg");
        int version{};Preferences pref;
        if(f>>version>>pref.mute>>pref.high>>pref.motion>>pref.numbers>>pref.zoom && version==1 &&
            pref.zoom>=4.35f && pref.zoom<=18.3f){
            // The trailing fields are optional in old profiles. Planes of
            // three bits store the equipped weapon and two swaps per kit.
            int choice{};
            if(f>>choice && choice>=0 && choice<diverCount)pref.diver=Diver(choice);
            unsigned kits{};
            if(f>>kits && kits<(1u<<20))pref.presets=kits;
            int tier{};
            if(f>>tier && tier>=0 && tier<difficultyCount)pref.difficulty=Difficulty(tier);
            *this=pref;
        }
    }
    void save() const {
        std::ofstream f(storage()/"play.cfg",std::ios::trunc);
        f<<1<<' '<<mute<<' '<<high<<' '<<motion<<' '<<numbers<<' '<<zoom<<' '<<int(diver)<<' '<<(presets&0xfffffu)<<' '<<int(difficulty)<<'\n';
    }
};
inline void writeFrame(const fs::path& path,std::ostream* stream,bool validate) {
    rlDrawRenderBatchActive();
    int w=GetRenderWidth(),h=GetRenderHeight();
    auto* bytes=rlReadScreenPixels(w,h);
    if(!bytes)throw std::runtime_error("GPU readback failed");
    Image img{bytes,w,h,1,PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
    int minL=255,maxL=0; long long sum=0;
    if(validate)for(int i=0;i<w*h;i+=31){
        int v=(int(bytes[i*4])+bytes[i*4+1]+bytes[i*4+2])/3;
        sum+=v;minL=std::min(v,minL);maxL=std::max(v,maxL);
    }
    if(stream)stream->write(reinterpret_cast<char*>(bytes),std::streamsize(w)*h*4);
    const bool valid=path.empty()||ExportImage(img,path.string().c_str());
    UnloadImage(img);
    if(!valid||(stream&&!*stream))throw std::runtime_error("Unable to save captured frame");
    if(validate){
        TraceLog(LOG_INFO,"Selftest readback %dx%d min %d max %d mean %.2f",w,h,minL,maxL,double(sum)*31/(w*h));
        if(maxL-minL<60 || sum*31<3LL*w*h)throw std::runtime_error("Rendered frame failed contrast check");
    }
}
} // namespace ml
