#include "expedition_records.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <limits>
#include <span>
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
static_assert(MaxPlayers==4 && difficultyCount==7 && unsigned(Difficulty::Insane)==4 &&
              unsigned(Difficulty::InsaneII)==5 && unsigned(Difficulty::InsaneIII)==6);
static_assert(Table::divers==4 && unsigned(Diver::Vesper)==0 && unsigned(Diver::Rook)==1 &&
              unsigned(Diver::Sable)==2 && unsigned(Diver::Mote)==3);
static_assert(std::size(imprintPairs)==15 && boonCount==30);

int partySize(const State& s) {
    return int(std::count_if(s.players.begin(),s.players.end(),[](const Player& p){return p.active;}));
}
void improve(Best& best,U32 depth,U32 ticks) {
    best.depth=std::max(best.depth,depth);
    if(ticks && (!best.ticks || ticks<best.ticks))best.ticks=ticks;
}

void merge(Table& dest,const Table& src) {
    for(std::size_t i=0;i<dest.best.size();++i)
        improve(dest.best[i],src.best[i].depth,src.best[i].ticks);
    for(std::size_t i=0;i<dest.pairs.size();++i)dest.pairs[i]|=src.pairs[i];
}

// Fixed little-endian layouts. V2 added INSANE and three links. V3 adds
// Mote and two more difficulty rows per diver. Decode each file at its own stride.
struct Format {
    const char* filename;
    std::array<unsigned char,8> header;
    unsigned divers,levels,links;
    constexpr std::size_t size() const {
        return header.size()+divers*(levels*MaxPlayers*8+2*2)+4;
    }
};
constexpr Format legacy{"expeditions.dat",{'M','L','E','X',1,0,0,0},3,4,12};
constexpr Format previous{"expeditions-v2.dat",{'M','L','E','X',2,0,0,0},3,5,15};
constexpr Format current{"expeditions-v3.dat",{'M','L','E','X',3,0,0,0},Table::divers,difficultyCount,std::size(imprintPairs)};
static_assert(legacy.size()==408 && previous.size()==504 && current.size()==924);
using Bytes=std::array<unsigned char,current.size()>;
U32 checksum(std::span<const unsigned char> b) {
    U32 value=2166136261u;
    for(std::size_t i=0;i<b.size()-4;++i)value=(value^b[i])*16777619u;
    return value;
}
Bytes encode(const Table& t) {
    Bytes b{};
    std::copy(current.header.begin(),current.header.end(),b.begin());
    auto at=current.header.size();
    auto put=[&](U32 word,int n){
        for(int i=0;i<n;++i)b[at++]=static_cast<unsigned char>(word>>(8*i));
    };
    for(const auto& best:t.best){put(best.depth,4);put(best.ticks,4);}
    for(auto bits:t.pairs)put(bits,2);
    put(checksum(b),4);
    return b;
}
bool read(const fs::path& file,const Format& format,Table& t,bool allowMissing) {
    std::error_code ec;
    const auto status=fs::symlink_status(file,ec);
    if(status.type()==fs::file_type::not_found)return allowMissing;
    if(ec || !fs::is_regular_file(status))return false;
    Bytes storage{};
    auto b=std::span(storage).first(format.size());
    std::ifstream in(file,std::ios::binary);
    if(!in.read(reinterpret_cast<char*>(b.data()),std::streamsize(b.size())) ||
       in.peek()!=std::char_traits<char>::eof() || in.bad() ||
       !std::equal(format.header.begin(),format.header.end(),b.begin()))return false;
    auto at=format.header.size();
    auto take=[&](int n){
        U32 word{};
        for(int i=0;i<n;++i)word|=U32(b[at++])<<(8*i);
        return word;
    };
    Table result{};
    for(unsigned d=0;d<format.divers;++d){
        for(unsigned i=0;i<format.levels*MaxPlayers;++i){
            auto& best=result.best[d*Table::perDiver+i];
            best={take(4),take(4)};
            if(best.ticks && (best.depth<4 || best.ticks<4 || best.ticks==limit))return false;
        }
    }
    for(std::size_t i=0;i<format.divers*2;++i) {
        const auto bits=take(2);
        if(bits>=1u<<format.links)return false;
        if(bits){
            const auto first=result.best.begin()+(i/2)*Table::perDiver;
            if(std::none_of(first,first+Table::perDiver,[](const Best& b){return b.depth>=4;}))return false;
        }
        result.pairs[i]=static_cast<std::uint16_t>(bits);
    }
    if(take(4)!=checksum(b))return false;
    t=result;
    return true;
}

// Import later clears from 0.6.3 and 0.6.4. Validate each file independently so
// a win in one cannot legitimize an impossible collection in the other.
bool readProfile(const fs::path& directory,Table& data) {
    if(!read(directory/current.filename,current,data,true))return false;
    for(const auto& older:{legacy,previous}) {
        Table imported{};
        if(!read(directory/older.filename,older,imported,true))return false;
        merge(data,imported);
    }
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
    if(out && read(stage,current,check,false) && check==table){
        fs::rename(stage,file,ec);
        if(!ec)return true;
    }
    fs::remove(stage,ec);
    return false;
}
} // namespace expedition_detail

bool ExpeditionRecords::load(const std::filesystem::path& directory) {
    if(dirty_)return false;
    profile.clear();
    expedition_detail::Table data{};
    if(directory.empty() || !expedition_detail::readProfile(directory,data))return false;
    local={};guest={};remote=false;
    rows=data;
    profile=directory;
    return true;
}

bool ExpeditionRecords::save() {
    if(!dirty_)return true;
    if(profile.empty())return false;
    std::error_code ec;
    std::filesystem::create_directories(profile,ec);
    if(ec)return false;
    // Share the lease with older clients and only replace the V3 file.
    expedition_detail::Writer writer(profile/expedition_detail::legacy.filename);
    expedition_detail::Table merged{};
    if(!writer || !expedition_detail::readProfile(profile,merged))return false;
    expedition_detail::merge(merged,rows);
    if(!expedition_detail::replace(profile/expedition_detail::current.filename,merged))return false;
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
