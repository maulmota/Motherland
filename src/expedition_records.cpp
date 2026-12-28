#include "expedition_records.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <limits>
#include <string>
#include <system_error>
#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <sys/file.h>
#include <unistd.h>
#endif

namespace ml {
namespace expedition_detail {
namespace fs=std::filesystem;
using U32=std::uint32_t;
constexpr U32 limit=std::numeric_limits<U32>::max();
static_assert(MaxPlayers==4 && std::size(imprintPairs)==12);

int partySize(const State& s) {
    return int(std::count_if(s.players.begin(),s.players.end(),[](const Player& p){return p.active;}));
}
void improve(Best& best,U32 depth,U32 ticks) {
    best.depth=std::max(best.depth,depth);
    if(ticks && (!best.ticks || ticks<best.ticks))best.ticks=ticks;
}

// Fixed little-endian layout, independent of compiler padding. Changing
// the twelve pair identities or their order requires a new file version.
constexpr std::array<unsigned char,8> header{'M','L','E','X',1,0,0,0};
using Bytes=std::array<unsigned char,header.size()+48*8+6*2+4>;
U32 checksum(const Bytes& b) {
    U32 value=2166136261u;
    for(std::size_t i=0;i<b.size()-4;++i)value=(value^b[i])*16777619u;
    return value;
}
Bytes encode(const Table& t) {
    Bytes b{};
    std::copy(header.begin(),header.end(),b.begin());
    auto at=header.size();
    auto put=[&](U32 word,int n){
        for(int i=0;i<n;++i)b[at++]=static_cast<unsigned char>(word>>(8*i));
    };
    for(const auto& best:t.best){put(best.depth,4);put(best.ticks,4);}
    for(auto bits:t.pairs)put(bits,2);
    put(checksum(b),4);
    return b;
}
bool read(const fs::path& file,Table& t,bool allowMissing) {
    std::error_code ec;
    const auto status=fs::symlink_status(file,ec);
    if(status.type()==fs::file_type::not_found)return allowMissing;
    if(ec || !fs::is_regular_file(status))return false;
    Bytes b{};
    std::ifstream in(file,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(b.data()),std::streamsize(b.size())) ||
       in.peek()!=std::char_traits<char>::eof() || in.bad() ||
       !std::equal(header.begin(),header.end(),b.begin()))return false;
    auto at=header.size();
    auto take=[&](int n){
        U32 word{};
        for(int i=0;i<n;++i)word|=U32(b[at++])<<(8*i);
        return word;
    };
    Table result{};
    for(auto& best:result.best){
        best={take(4),take(4)};
        if(best.ticks && (best.depth<4 || best.ticks<4 || best.ticks==limit))return false;
    }
    for(std::size_t i=0;i<result.pairs.size();++i) {
        const auto bits=take(2);
        if(bits>=1u<<std::size(imprintPairs))return false;
        if(bits){
            constexpr auto perDiver=4*MaxPlayers;
            const auto first=result.best.begin()+(i/2)*perDiver;
            if(std::none_of(first,first+perDiver,[](const Best& b){return b.depth>=4;}))return false;
        }
        result.pairs[i]=static_cast<std::uint16_t>(bits);
    }
    if(take(4)!=checksum(b))return false;
    t=result;
    return true;
}

// Competing clients never edit the data file in place. The OS releases the
// lease on process exit. POSIX retains a stable lock inode across renames.
class Writer {
    int fd{-1};
public:
    explicit Writer(fs::path file){
        file+=".lock";
#ifdef _WIN32
        if(_wsopen_s(&fd,file.c_str(),_O_WRONLY|_O_CREAT|_O_EXCL|_O_TEMPORARY|_O_NOINHERIT,
                     _SH_DENYRW,_S_IREAD|_S_IWRITE))fd=-1;
#else
        fd=::open(file.c_str(),O_CREAT|O_WRONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
        if(fd>=0 && ::flock(fd,LOCK_EX|LOCK_NB)){::close(fd);fd=-1;}
#endif
    }
    ~Writer(){
        if(fd<0)return;
#ifdef _WIN32
        _close(fd);
#else
        ::close(fd);
#endif
    }
    Writer(const Writer&)=delete;
    Writer& operator=(const Writer&)=delete;
    explicit operator bool()const{return fd>=0;}
};

bool replace(const fs::path& file,const Table& table) {
    auto stage=file;
    stage+=".new-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    std::error_code ec;
    if(fs::symlink_status(stage,ec).type()!=fs::file_type::not_found)return false;
    const auto b=encode(table);
    std::ofstream out(stage,std::ios::binary|std::ios::trunc);
    if(!out)return false;
    out.write(reinterpret_cast<const char*>(b.data()),std::streamsize(b.size()));
    out.close();
    Table check{};
    if(out && read(stage,check,false) && check==table){
        fs::rename(stage,file,ec);
        if(!ec)return true;
    }
    fs::remove(stage,ec);
    return false;
}
} // namespace expedition_detail

bool ExpeditionRecords::load(const std::filesystem::path& directory) {
    if(dirty_)return false;
    file.clear();
    const auto path=directory/"expeditions.dat";
    expedition_detail::Table data{};
    if(directory.empty() || !expedition_detail::read(path,data,true))return false;
    local={};guest={};remote=false;
    rows=data;
    file=path;
    return true;
}

bool ExpeditionRecords::save() {
    if(!dirty_)return true;
    if(file.empty())return false;
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(),ec);
    if(ec)return false;
    expedition_detail::Writer writer(file);
    expedition_detail::Table merged{};
    if(!writer || !expedition_detail::read(file,merged,true))return false;
    for(std::size_t i=0;i<merged.best.size();++i)
        expedition_detail::improve(merged.best[i],rows.best[i].depth,rows.best[i].ticks);
    for(std::size_t i=0;i<merged.pairs.size();++i)merged.pairs[i]|=rows.pairs[i];
    if(!expedition_detail::replace(file,merged))return false;
    rows=merged;
    dirty_=false;
    return true;
}

void ExpeditionRecords::enter(const State& s,int slot,bool resumed,bool crossing,std::uint32_t hostEpoch,MissedClears missed) {
    remote=hostEpoch!=0;
    auto& a=remote?guest:local;
    if(slot<0 || slot>=MaxPlayers || (s.bots&(1u<<slot)) || !s.players[slot].active || !s.depth ||
       !validDiver(s.players[slot].diver) || !validDifficulty(s.difficulty)){a={};return;}
    const auto& p=s.players[slot];
    const bool same=a.slot==slot && a.diver==p.diver && a.alternate==p.alternate &&
                    a.difficulty==s.difficulty && a.run==s.runSeed;
    if(same && resumed && a.depth==s.depth && a.epoch==hostEpoch){
        // The clocks are still continuous, but a roster change could have
        // happened while the guest was away. Keep the time off the leaderboard.
        a.stable=false;
        // A late sector or raid payout can look like a win on the frozen
        // scorecard. The authority knows whether the diver was present.
        if(!a.finished && missed.current){
            a.finished=true;
            a.known=false;
        }
        return;
    }
    const bool next=same && crossing && a.finished && s.depth-1u==a.depth;
    const auto before=a;
    a={};
    a.slot=slot;a.diver=p.diver;a.alternate=p.alternate;a.difficulty=s.difficulty;
    a.run=s.runSeed;a.epoch=hostEpoch;a.depth=s.depth;
    a.party=expedition_detail::partySize(s);
    a.bots=s.bots;
    a.tick=s.tick;a.live=s.grid.ticks;
    a.finished=s.phase==RunPhase::Victory || s.phase==RunPhase::Defeat;
    // A new admission to a scorecard cannot claim that result. Only a run
    // observed at the original start and at each clear can earn a time.
    a.known=!resumed && !crossing && s.depth==1 && !s.tick && !s.grid.ticks &&
            s.room==0 && s.phase==RunPhase::Combat;
    a.stable=a.known && !s.bots;
    if(next && before.known && !a.finished && a.live<=a.tick){
        a.elapsed=before.elapsed+before.live;
        a.known=a.live<expedition_detail::limit-a.elapsed;
        a.stable=before.stable && before.party==a.party && before.bots==a.bots && !resumed;
    }
}

bool ExpeditionRecords::observe(const State& s,int slot) {
    auto& a=remote?guest:local;
    if(a.finished || a.slot<0 || slot!=a.slot || s.depth!=a.depth ||
       s.runSeed!=a.run || s.difficulty!=a.difficulty)return false;
    const auto& p=s.players[slot];
    if(!p.active || (s.bots&(1u<<slot)) || p.diver!=a.diver || p.alternate!=a.alternate){
        a.known=a.stable=false;
        return false;
    }
    const int count=expedition_detail::partySize(s);
    // Forming the party while the opening lobby is frozen costs no live time.
    if(a.depth==1 && !a.tick && !s.tick){a.party=count;a.bots=s.bots;a.stable=a.known && !s.bots;}
    // The four-seat mask can stay full when a friend replaces an AI.
    // Depth and discoveries still count. Times require a stable human crew.
    if(count!=a.party || a.bots!=s.bots)a.stable=false;
    if(s.tick<a.tick || s.grid.ticks<a.live || s.grid.ticks-a.live>s.tick-a.tick ||
       s.grid.ticks>=expedition_detail::limit-a.elapsed)a.known=false;
    a.tick=s.tick;a.live=s.grid.ticks;
    if(s.phase==RunPhase::Defeat){a.finished=true;a.stable=false;return false;}
    if(s.phase!=RunPhase::Victory)return false;
    a.finished=true;
    if(!a.live)a.known=false;
    const bool blackout=blackoutWon(s);
    const auto time=blackout && s.depth==4 && a.stable ? runTicks() : 0u;
    auto& best=rows.best[index(a.diver,a.difficulty,count)];
    auto& bits=rows.pairs[kit(a.diver,a.alternate)];
    const auto oldBest=best;
    const auto oldBits=bits;
    expedition_detail::improve(best,s.depth,time);
    if(blackout){
        for(std::size_t i=0;i<std::size(imprintPairs);++i)
            if(imprintPairs[i].active(p.boons))bits|=std::uint16_t(1u<<i);
    }
    if(oldBest==best && oldBits==bits)return false;
    dirty_=true;
    return true;
}
} // namespace ml
