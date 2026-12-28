// Optional, two-process, native menu check. Both instances use the real game.
// The only exchanged file contains the one-time invitation from the host UI.
#include "session.hpp"
#include <sstream>
#include <fcntl.h>
#ifdef _WIN32
#include <share.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#endif

#if !defined(GetClipboardText) || !defined(SetClipboardText)
#error The device check requires target-local clipboard substitutes.
#endif

using namespace ml;
using runtime::Session;
using runtime::Clock;
using namespace std::chrono_literals;

static std::string clipboard;
static int reads, writes;
extern "C" const char* mlDeviceRead() { ++reads; return clipboard.c_str(); }
extern "C" void mlDeviceWrite(const char* value) { ++writes; clipboard=value?value:""; }

namespace {
struct Failure { const char* stage; };
void require(bool ok,const char* stage) { if(!ok)throw Failure{stage}; }

// Accept only a generated invite on the chosen type of link. In particular a
// loopback test must never follow a LAN or public destination from a file.
bool validInvite(const std::string& line,bool loopback) {
    std::istringstream in(line);
    std::string name,key;
    char p,q,r,colon;
    unsigned a,b,c,d,port;
    if(!(in>>name>>a>>p>>b>>q>>c>>r>>d>>colon>>port>>key))return false;
    if(name!="Motherland"||p!='.'||q!='.'||r!='.'||colon!=':'||c>255||d>255||b>255||
       !port||port>65535||key.size()!=8||key.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ23456789")!=std::string::npos)
        return false;
    const bool local=a==127&&b==0&&c==0&&d==1;
    const bool lan=a==10||(a==172&&b>=16&&b<=31)||(a==192&&b==168)||(a==100&&b>=64&&b<=127);
    return (loopback?local:lan) && line=="Motherland "+std::to_string(a)+"."+std::to_string(b)+"."+
        std::to_string(c)+"."+std::to_string(d)+":"+std::to_string(port)+" "+key;
}

struct Handoff {
    fs::path path;
    bool owner{};
    ~Handoff() {
        if(owner) { std::error_code ec;fs::remove(path,ec); }
    }
    void offer() {
        // Exclusive creation prevents a stale file or a second offer being overwritten.
#ifdef _WIN32
        int fd=-1;
        _wsopen_s(&fd,path.c_str(),_O_WRONLY|_O_BINARY|_O_CREAT|_O_EXCL,_SH_DENYRW,_S_IREAD|_S_IWRITE);
#else
        const int fd=::open(path.c_str(),O_WRONLY|O_CREAT|O_EXCL,0600);
#endif
        require(fd>=0,"creating private handoff");
        owner=true;
        const std::string line=clipboard+"\n";
#ifdef _WIN32
        const auto n=_write(fd,line.data(),unsigned(line.size()));
        const int status=_close(fd);
#else
        const auto n=::write(fd,line.data(),line.size());
        const int status=::close(fd);
#endif
        require(n>=0&&size_t(n)==line.size()&&status==0,"writing private handoff");
    }
    bool accept(bool loopback,bool internet) {
        std::error_code ec;
        if(!fs::exists(path,ec))return false;
        require(fs::is_regular_file(fs::symlink_status(path)),"handoff file type");
        std::ifstream in(path,std::ios::binary);
        if(!in)return false; // The writer may still hold the exclusive handle.
        char buffer[128];
        in.read(buffer,sizeof(buffer));
        const auto size=in.gcount();
        in.close();
        require(size<std::streamsize(sizeof(buffer)),"handoff size");
        if(size<1||buffer[size-1]!='\n')return false;
        clipboard.assign(buffer,size_t(size-1));
        require(internet?validInternetInvite(clipboard):validInvite(clipboard,loopback),"validating private invitation");
        require(fs::remove(path),"consuming private handoff");
        return true;
    }
};

struct Check {
    Session& s;
    Handoff& handoff;
    bool internet{},insane{};
    Difficulty selected{Difficulty::Insane};
    Difficulty tier() const {return insane?selected:Difficulty::Onslaught;}
    // A deliberately sparse late-run inventory in the isolated harness.
    // Test a delta on first admission and a full snapshot on reconnection.
    static void rankedKit(Player& p) {
        p.items.copies[unsigned(ItemId::Foil)]=4;
        p.items.copies[unsigned(ItemId::Husk)]=1;
        p.items.copies[unsigned(ItemId::Rewind)]=3;
        p.items.last=ItemId::Rewind;
        p.items.spent=true;
        p.items.focus=LootFocus::Tempo;
        for(Boon b:{Boon::Teeth,Boon::Rivet,Boon::Slipguard,Boon::Capacitor}) {
            p.boons|=1u<<unsigned(b);
            p.bonusRanks[unsigned(b)]=std::uint8_t(boonCap(b)-1);
        }
    }
    static bool ranked(const Player& p) {
        return boonRank(p,Boon::Teeth)==5 && boonRank(p,Boon::Rivet)==3 &&
               boonRank(p,Boon::Slipguard)==2 && boonRank(p,Boon::Capacitor)==3 &&
               boonTotal(p)==13 && p.items.spent && p.items.focus==LootFocus::Tempo && itemStacks(p,ItemId::Foil)==4 &&
               itemStacks(p,ItemId::Husk)==1 && itemStacks(p,ItemId::Rewind)==3;
    }
    bool sawDirect{},sawRelay{};
    const Clock::time_point deadline=Clock::now()+360s;
    uint32_t seed{},resumeTick{};
    void frame() {
        require(Clock::now()<deadline,"overall deadline");
        s.frameStep(TickDt,true);
        sawDirect|=s.internet.direct()>0;
        sawRelay|=s.internet.relayed()>0;
        require(!s.quit&&!s.lost&&!errors,"live desktop session");
        require(!s.ready||s.authority.phase==RunPhase::Combat,"safe starting encounter");
    }
    void tap(int key) {
        // raylib 5.5 key down and key up. No operating-system input.
        PlayAutomationEvent({0,2,{key,0,0,0}});frame();
        PlayAutomationEvent({0,1,{key,0,0,0}});frame();
    }
    void until(auto condition,const char* stage,std::chrono::seconds timeout=15s) {
        const auto limit=Clock::now()+timeout;
        while(!condition()) { require(Clock::now()<limit,stage);frame(); }
    }
    void idle(std::chrono::milliseconds duration) {
        const auto end=Clock::now()+duration;
        do {frame();}while(Clock::now()<end);
    }
    void leave(bool host) {
        tap(KEY_ESCAPE);
        require(s.ui.screen==UiScreen::Pause,"opening run menu");
        tap(KEY_DOWN);if(host)tap(KEY_DOWN);if(host && internet)tap(KEY_DOWN);tap(KEY_ENTER);
        require(s.ui.screen==UiScreen::Title&&!s.active&&!s.net.connected(),"leaving through main menu");
    }
    void offer() {
        if(!internet && !s.opts.loopback)require(!localIPv4().empty(),"preferred LAN interface");
        require(s.career.record(Diver::Rook,500,4,true),"fixture unlocks Rook");
        tap(KEY_DOWN);tap(KEY_ENTER);
        require(s.ui.screen==UiScreen::Gallery,"host diver gallery");
        tap(KEY_RIGHT);tap(KEY_T);tap(KEY_DOWN);tap(KEY_E);tap(KEY_ENTER);
        tap(KEY_RIGHT_BRACKET);tap(KEY_RIGHT_BRACKET);tap(KEY_RIGHT_BRACKET);
        tap(KEY_ONE+int(tier()));
        require(s.ui.difficulty()==tier(),"choose host difficulty in the gallery");
        tap(KEY_ENTER);
        require(s.ui.screen==UiScreen::Host,"Host Co-op form");
        if(!internet && internetAvailable()){tap(KEY_DOWN);tap(KEY_ENTER);}
        tap(KEY_ENTER);
        require(s.net.hosting()&&s.ready&&s.net.roster()==1,"hosting from menu");
        require(s.authority.players[0].diver==Diver::Rook,"Rook hosts the run");
        require(s.authority.difficulty==tier(),"selected tier reached the host simulation");
        seed=s.authority.seed;
        require(s.authority.players[0].alternate && s.authority.players[0].tune==2 &&
                themeFor(seed)==Theme::Glass,"Furnace with Fault Line in Glass Reach");
        if(internet){
            require(s.ui.screen==UiScreen::Pause && s.address.empty(),"invite menu opens on host");
            until([&]{return !s.internet.invite().empty();},"internet invite ready",30s);
            tap(KEY_ENTER);
        }else{tap(KEY_ESCAPE);tap(KEY_UP);tap(KEY_ENTER);}
        require(writes==1&&s.ui.screen==UiScreen::Pause,"copying invitation from run menu");
        const auto expected="Motherland "+s.address+":"+std::to_string(s.net.port())+" "+std::string(s.net.key());
        if(s.opts.loopback) {
            // The production UI deliberately offers Copy Key on loopback.
            require(clipboard==s.net.key()&&s.address=="127.0.0.1","loopback key");
            clipboard=expected;
        }
        if(internet)require(clipboard==s.internet.invite() && validInternetInvite(clipboard),"copied internet invitation");
        else require(clipboard==expected&&validInvite(clipboard,s.opts.loopback),"copied local invitation");
        handoff.offer();
        until([&]{return s.net.roster()==3&&s.authority.players[1].active;},"first visitor",300s);
        handoff.owner=false; // The visitor consumed the handoff before connecting.
        require(s.authority.players[1].diver==Diver::Sable,"Sable joined Rook");
        require(s.authority.players[1].alternate && s.authority.players[1].tune==1,"host sees Ambush with Slip");
        if(insane)rankedKit(s.sim->state.players[1]);
        idle(2200ms);
        require(s.ui.screen==UiScreen::Pause&&!s.started&&!s.authority.tick,"host lobby stays paused");
        tap(KEY_ESCAPE);
        require(!s.started&&!s.authority.tick,"resume alone cannot start combat");
        tap(KEY_W);
        require(s.started&&s.authority.tick>0,"host movement starts combat");
        until([&]{return s.authority.players[1].element==Element::Corruption;},"guest selected corruption");
        tap(KEY_TWO);tap(KEY_ESCAPE); // Fire acknowledges receipt over the game connection.
        until([&]{return s.net.roster()==1&&!s.authority.players[1].active;},"visitor departure");
        const auto frozen=s.authority.tick;
        frame();frame();
        require(s.ui.screen==UiScreen::Pause&&s.authority.tick==frozen,"host refreezes while alone");
        until([&]{return s.net.roster()==3&&s.authority.players[1].active;},"returning visitor",45s);
        resumeTick=s.authority.tick;
        require(s.authority.players[1].element==Element::Corruption,"restored guest circuit on host");
        require(s.authority.players[1].diver==Diver::Sable,"restored carbine on host");
        if(insane)require(ranked(s.authority.players[1]),"restored guest ranks on host");
        tap(KEY_ESCAPE);tap(KEY_ONE);
        until([&]{return s.net.roster()==1;},"final visitor departure");
        leave(true);
    }
    void guestGallery() {
        tap(KEY_DOWN);tap(KEY_DOWN);tap(KEY_ENTER);
        require(s.ui.screen==UiScreen::Gallery,"guest diver gallery");
        const auto preference=s.ui.difficulty();
        tap(KEY_ONE);tap(KEY_FOUR);
        require(s.ui.difficulty()==preference,"join gallery leaves run settings to the host");
    }
    void connect() {
        const auto before=reads;
        tap(KEY_ENTER);
        require(s.ui.screen==UiScreen::Join,"Join Co-op form");
        if(!internetAvailable()){tap(KEY_UP);tap(KEY_UP);}
        tap(KEY_ENTER);
        require(reads==before+1,"one explicit clipboard read");
        if(!internet){
            require(s.ui.screen==UiScreen::Join&&!s.active,"direct invite awaits confirmation");
            tap(KEY_ENTER);
        }else require(s.internet.active(),"paste connects directly");
        require(s.active&&s.online,"Connect button");
        until([&]{return s.ready&&s.net.connected();},"guest admission",35s);
        require(s.slot==1&&s.authority.players[1].active&&s.net.roster()==3,"guest in first seat");
        require(s.authority.difficulty==tier(),"guest sees the host difficulty");
        require(s.authority.players[0].diver==Diver::Rook && s.authority.players[1].diver==Diver::Sable,
                "guest sees both fighters");
        const auto& players=s.authority.players;
        require(players[0].alternate && players[0].tune==2 && players[1].alternate &&
                players[1].tune==1 && themeFor(s.authority.seed)==Theme::Glass,"guest sees both mixed kits and Glass Reach");
    }
    void accept() {
        auto next=Clock::now();
        until([&]{
            if(Clock::now()<next)return false;
            next=Clock::now()+150ms;
            return handoff.accept(s.opts.loopback,internet);
        },"waiting for private handoff",300s);
        require(s.career.record(Diver::Sable,250,2,true),"fixture unlocks Sable");
        guestGallery();
        tap(KEY_LEFT);tap(KEY_LEFT); // Vesper through Mote to Sable
        tap(KEY_T);tap(KEY_DOWN);tap(KEY_Q);tap(KEY_ENTER);
        connect();
        seed=s.authority.seed;
        require(s.initialTicks==0&&!s.authority.tick,"initial lobby snapshot");
        tap(KEY_W);
        require(!s.authority.tick,"guest movement cannot start combat");
        until([&]{return s.authority.tick>0;},"host start");
        if(insane)require(ranked(s.authority.players[1]),"guest received ranked loadout");
        tap(KEY_THREE);
        until([&]{return s.authority.players[1].element==Element::Corruption&&
                          s.authority.players[0].element==Element::Fire;},"circuit acknowledgement");
        leave(false);
        const auto departure=Clock::now();
        idle(900ms);
        guestGallery();
        tap(KEY_RIGHT); // Switch menu pick. The live ticket must still restore Sable.
        connect();
        resumeTick=s.authority.tick;
        require(Clock::now()-departure<60s&&resumeTick&&seed==s.authority.seed&&
                s.authority.players[1].element==Element::Corruption,"guest retains run, seat and circuit");
        if(insane)require(ranked(s.authority.players[1]),"guest retained ranks after reconnect");
        until([&]{return s.authority.players[0].element==Element::Arc;},"host saw return");
        leave(false);
    }
};
} // namespace

int main(int argc,char** argv) {
    try {
        auto mode=argc==6?std::string_view(argv[5]):std::string_view{};
        Difficulty selected=Difficulty::Insane;
        const bool insane=mode.starts_with("--insane-");
        if(insane) {
            mode.remove_prefix(9);
            if(mode.starts_with("iii-")){selected=Difficulty::InsaneIII;mode.remove_prefix(4);}
            else if(mode.starts_with("ii-")){selected=Difficulty::InsaneII;mode.remove_prefix(3);}
            require(mode=="relay" || mode=="loopback" || mode=="internet","pressure test mode");
            mode=mode=="relay"?"--relay":mode=="loopback"?"--loopback":"--internet";
        }
        const bool internet=mode=="--internet" || mode=="--relay";
        require((argc==5||argc==6)&&std::string_view(argv[3])=="--out"&&
                (argc==5||mode=="--loopback"||(internet && internetAvailable())),"arguments");
        const bool host=std::string_view(argv[1])=="--offer";
        require(host||std::string_view(argv[1])=="--accept","role");
        Handoff handoff{fs::absolute(argv[2])};
        auto out=fs::absolute(argv[4]);
        require(fs::is_directory(handoff.path.parent_path()),"private handoff directory");
        if(host)require(!fs::exists(handoff.path),"unused handoff path");
        const auto result=out/(host?"offer.json":"accept.json");
        require(!fs::exists(result)&&result!=handoff.path,"unused local report");
        auto log=(out/"unused.log").string();
        char opt[]="--log";
        char* args[]={argv[0],opt,log.data()};
        Options options(3,args);
        options.silent=true;options.low=true;options.loopback=mode=="--loopback";
        options.renderScale=.65f;
        fs::current_path(GetApplicationDirectory());
        if(!fs::exists("assets/shaders/world.frag"))fs::current_path("..");
        require(fs::exists("assets/shaders/world.frag"),"assets beside executable");
        SetTraceLogCallback([](int level,const char*,va_list){if(level>=LOG_ERROR)++errors;});
        SetConfigFlags(FLAG_WINDOW_HIDDEN|FLAG_WINDOW_UNFOCUSED|FLAG_WINDOW_ALWAYS_RUN);
        InitWindow(960,540,"Motherland device check");
        require(IsWindowReady(),"hidden desktop context");
        SetExitKey(KEY_NULL);SetTargetFPS(60);
        {
            auto session=std::make_unique<Session>(options,false);
            session->relayOnlyForTest=mode=="--relay";
            Check check{*session,handoff,internet,insane,selected};
            PlayAutomationEvent({0,7,{875,250,0,0}});check.frame();check.frame();
            require(session->ui.screen==UiScreen::Title,"title startup");
            if(host)check.offer();else check.accept();
            require(session->maxTeam==2&&session->maxTris>0,"two rendered players");
            if(mode=="--relay")require(check.sawRelay&&!check.sawDirect,"forced relay carried gameplay");
            if(internet)require(!session->internet.active(),"no transport after exit");
            std::ofstream report(result);
            report<<"{\"passed\":true,\"role\":\""<<(host?"offer":"accept")<<"\",\"loopback\":"
                  <<(options.loopback?"true":"false")<<",\"compatibility\":"<<unsigned(ML_GAME_BUILD)
                  <<",\"direct\":"<<int(check.sawDirect)<<",\"relay\":"<<int(check.sawRelay)
                  <<",\"difficulty\":\""<<difficultyName(check.tier())<<"\""
                  <<",\"verifiedGuestRanks\":"<<(insane?13:0)
                  <<",\"verifiedGuestItems\":"<<(insane?8:0)
                  <<",\"hostKit\":\"Furnace\",\"hostSwap\":2,\"guestKit\":\"Ambush\",\"guestSwap\":1,\"theme\":\"Glass Reach\""
                  <<",\"hostDiver\":\"Rook\",\"guestDiver\":\"Sable\",\"seed\":"<<check.seed<<",\"seat\":1,\"lobbyTick\":0,\"resumeTick\":"<<check.resumeTick
                  <<",\"copyCount\":"<<writes<<",\"pasteCount\":"<<reads<<",\"frames\":"<<session->drawn<<"}\n";
            report.close();
            require(!report.fail(),"writing local report");
        }
        CloseWindow();
        std::cout<<"PASS Motherland device menu "<<(host?"offer":"accept")<<"\n";
        return 0;
    }catch(const Failure& e){std::cerr<<"Device check failed at "<<e.stage<<"\n";}
    catch(...){std::cerr<<"Device check failed during local setup or game processing\n";}
    if(IsWindowReady())CloseWindow();
    return 1;
}
