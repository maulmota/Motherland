#pragma once
#include "divers.hpp"
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

namespace ml {
namespace career_detail {
namespace fs = std::filesystem;
using Count = std::uint64_t;

struct Record {
    Count renown{}, clears{};
    std::uint32_t depth{};
    bool operator==(const Record&) const = default;
};
using Records = std::array<Record,diverCount>;
inline constexpr std::array names = {"Vesper", "Rook", "Sable", "Mote"};
static_assert(names.size()==diverCount && int(Diver::Vesper)==0 && int(Diver::Rook)==1 &&
              int(Diver::Sable)==2 && int(Diver::Mote)==3);
constexpr Count plus(Count value,Count amount) {
    return UINT64_MAX-value<amount ? UINT64_MAX : value+amount;
}

// Versioned, canonical ASCII. These keys belong to the file format and stay
// stable even if the display names change. The checksum catches torn writes.
inline constexpr std::string_view magic = "Motherland career ";
// Keep the original three rows readable and writable by earlier clients.
// Only Mote's awards touch the companion file and its own backup.
struct Format {
    const char* suffix;
    std::string_view version;
    std::size_t first,end;
};
inline constexpr std::array formats{
    Format{"","1\n",0,3}, Format{".mote","Mote 1\n",3,4}
};
inline std::uint32_t checksum(std::string_view body) {
    std::uint32_t v=2166136261u;
    for(unsigned char b:body)v=(v^b)*16777619u;
    return v;
}
inline std::string encode(const Records& records,const Format& format) {
    std::string out(magic);
    out+=format.version;
    for(auto i=format.first;i<format.end;++i){
        const auto& r=records[i];
        out+=names[i];
        out+=' ';out+=std::to_string(r.renown);
        out+=' ';out+=std::to_string(r.clears);
        out+=' ';out+=std::to_string(r.depth);out+='\n';
    }
    return out+"check "+std::to_string(checksum(out))+'\n';
}

enum class Status { Missing, Valid, Damaged, Unsupported, Inaccessible };
inline Status read(const fs::path& file,Records& out,const Format& format) {
    std::error_code ec;
    const auto info=fs::symlink_status(file,ec);
    if(info.type()==fs::file_type::not_found)return Status::Missing;
    if(ec || !fs::is_regular_file(info))return Status::Inaccessible;
    std::ifstream stream(file,std::ios::binary);
    if(!stream)return Status::Inaccessible;
    std::array<char,512> buffer{};
    stream.read(buffer.data(),std::streamsize(buffer.size()));
    if(stream.bad())return Status::Inaccessible;
    std::string_view data(buffer.data(),std::size_t(stream.gcount()));
    auto consume=[&](std::string_view token){
        if(!data.starts_with(token))return false;
        data.remove_prefix(token.size());
        return true;
    };
    if(!consume(magic))return Status::Damaged;
    // A file cut partway through the version tag can use its mirror. A real
    // version change needs a compatible reader, even with an older backup.
    if(!consume(format.version))return format.version.starts_with(data)?Status::Damaged:Status::Unsupported;
    if(!stream.eof())return Status::Damaged;
    auto number=[&](auto& value,char delimiter){
        if(data.empty())return false;
        auto end=data.data()+data.size();
        auto [p,error]=std::from_chars(data.data(),end,value);
        if(error!=std::errc{} || p==end || *p!=delimiter)return false;
        data.remove_prefix(std::size_t(p-data.data())+1);
        return true;
    };
    Records parsed{};
    for(auto i=format.first;i<format.end;++i){
        auto& r=parsed[i];
        if(!consume(names[i]) || !consume(" ") || !number(r.renown,' ') ||
           !number(r.clears,' ') || !number(r.depth,'\n') ||
           (r.depth==0)!=(r.renown==0) || r.clears>r.renown)return Status::Damaged;
    }
    if(encode(parsed,format)!=std::string_view(buffer.data(),std::size_t(stream.gcount())))return Status::Damaged;
    out=parsed;
    return Status::Valid;
}
inline fs::path beside(fs::path file,const char* suffix){file+=suffix;return file;}

inline bool restore(const fs::path& file,Records& records,bool& recovered,const Format& format,bool writing=false) {
    const auto main=read(file,records,format);
    if(main==Status::Unsupported || main==Status::Inaccessible)return false;
    if(main==Status::Valid && !writing)return true;
    Records copy{};
    const auto backup=read(beside(file,".bak"),copy,format);
    if(backup==Status::Unsupported || backup==Status::Inaccessible)return false;
    if(main==Status::Valid)return true;
    if(backup==Status::Valid){records=copy;recovered=true;return true;}
    return main==Status::Missing && backup==Status::Missing;
}

// A second game on the same device can retry a busy writer without dropping
// its pending awards. An interrupted write can leave only the private stage.
struct Writer {
    fs::path folder,stage;
    const Format& format;
    bool active{};
    Writer(const fs::path& file,const Format& fmt):folder(beside(file,".writing")),stage(folder/"next"),format(fmt) {
        std::error_code ec;
        if(!file.parent_path().empty())fs::create_directories(file.parent_path(),ec);
        if(ec)return;
        if(fs::create_directory(folder,ec)){active=true;return;}
        if(ec || !fs::is_directory(fs::symlink_status(folder,ec)) || ec)return;
        const auto stamp=fs::last_write_time(folder,ec);
        if(ec || fs::file_time_type::clock::now()-stamp<std::chrono::minutes(1))return;
        // Reclaim only a stale stage. Never recurse through a foreign folder.
        const auto info=fs::symlink_status(stage,ec);
        if(fs::is_regular_file(info)){
            // A stale folder with the same name need not belong to this
            // version of the game. Accept a partial header after a crash.
            std::ifstream old(stage,std::ios::binary);
            if(!old)return;
            const auto tag=std::string(magic)+std::string(format.version);
            std::string prefix(tag.size(),'\0');
            old.read(prefix.data(),std::streamsize(prefix.size()));
            prefix.resize(std::size_t(old.gcount()));
            if(old.bad() || !tag.starts_with(prefix))return;
            old.close();
            if(!fs::remove(stage,ec))return;
        }
        if(fs::remove(folder,ec))active=fs::create_directory(folder,ec);
    }
    Writer(const Writer&)=delete;
    Writer& operator=(const Writer&)=delete;
    ~Writer(){
        if(!active)return;
        std::error_code ec;
        fs::remove(stage,ec);
        fs::remove(folder,ec);
    }
    bool replace(const fs::path& target,const Records& rows) const {
        std::ofstream out(stage,std::ios::binary|std::ios::trunc);
        out<<encode(rows,format);
        out.close();
        if(!out)return false;
        Records verified{};
        if(read(stage,verified,format)!=Status::Valid || verified!=rows)return false;
        std::error_code ec;
        fs::rename(stage,target,ec);
        return !ec;
    }
};
} // namespace career_detail

class Career {
    using Count=career_detail::Count;
    using Records=career_detail::Records;
    using Path=std::filesystem::path;
    Records records_{},saved_{};
    std::array<bool,career_detail::formats.size()> recovered_{};
    static constexpr Count goals[]{0,100,250,500,1000};
    static constexpr const char* titles[diverCount][5]{
        {"Salvager","Runner","Duelist","Ronin","Eclipse"},
        {"Salvager","Breacher","Foreman","Wrecker","Titan"},
        {"Salvager","Scout","Sniper","Deadeye","Phantom"},
        {"Salvager","Spark","Channeler","Arcanist","Supernova"}
    };
    career_detail::Record row(Diver d) const {
        return validDiver(d)?records_[std::size_t(d)]:career_detail::Record{};
    }
public:
    static constexpr Count Unlock=goals[1];
    Count earned(Diver d) const {return row(d).renown;}
    Count clears(Diver d) const {return row(d).clears;}
    std::uint32_t bestDepth(Diver d) const {return row(d).depth;}
    bool unlocked(Diver d) const {return earned(d)>=Unlock;}
    // Relative swaps let both complete kits remain one-click choices.
    std::uint8_t swapMask(Diver d) const {
        return earned(d)>=goals[3]?3u:earned(d)>=goals[2]?1u:0u;
    }
    Count rank(Diver d) const {
        if(!validDiver(d))return 0;
        const auto points=earned(d);
        for(unsigned i=1;i<5;++i)if(points<goals[i])return i;
        return 5+(points-goals[4])/500;
    }
    Count previousGoal(Diver d) const {
        const auto n=rank(d);
        if(!n)return 0;
        return n<5 ? goals[n-1] : goals[4]+(n-5)*500;
    }
    Count nextGoal(Diver d) const {
        const auto n=rank(d);
        return n<5 ? goals[n] : career_detail::plus(previousGoal(d),500);
    }
    const char* title(Diver d) const {
        const auto n=rank(d);
        return n ? titles[std::size_t(d)][n<5?n-1:4] : "";
    }
    const char* nextTitle(Diver d) const {
        const auto n=rank(d);
        return n ? titles[std::size_t(d)][n<5?n:4] : "";
    }
    bool dirty() const {return records_!=saved_;}
    bool recovered() const {
        for(bool restored:recovered_)if(restored)return true;
        return false;
    }

    // Submit each positive reward once. The caller owns expedition identity
    // and converts authoritative cumulative totals to deltas before this call.
    bool record(Diver d,Count delta,std::uint32_t depth,bool cleared) {
        if(!validDiver(d) || !delta || !depth)return false;
        auto& r=records_[std::size_t(d)];
        const auto old=r;
        r.renown=career_detail::plus(r.renown,delta);
        if(cleared)r.clears=career_detail::plus(r.clears,1);
        if(depth>r.depth)r.depth=depth;
        return old!=r;
    }
    bool load(const Path& file) {
        if(!file.has_filename() || dirty())return false;
        Records rows{};
        decltype(recovered_) recovered{};
        for(std::size_t n=0;n<career_detail::formats.size();++n){
            const auto& format=career_detail::formats[n];
            Records part{};
            if(!career_detail::restore(career_detail::beside(file,format.suffix),part,recovered[n],format))return false;
            for(auto i=format.first;i<format.end;++i)rows[i]=part[i];
        }
        records_=saved_=rows;
        recovered_=recovered;
        return true;
    }
    bool save(const Path& file) {
        if(!dirty())return true;
        // A Mote-only save skips the original writer. Still reject a folder
        // or link before appending a suffix that could name a sibling file.
        if(!file.has_filename())return false;
        std::error_code ec;
        const auto info=std::filesystem::symlink_status(file,ec);
        if(info.type()!=std::filesystem::file_type::not_found && (ec || !std::filesystem::is_regular_file(info)))return false;
        for(std::size_t n=0;n<career_detail::formats.size();++n){
            const auto& format=career_detail::formats[n];
            bool changed=false;
            for(auto i=format.first;i<format.end;++i)if(records_[i]!=saved_[i])changed=true;
            if(changed && !savePart(career_detail::beside(file,format.suffix),n))return false;
        }
        return true;
    }
private:
    bool savePart(const Path& file,std::size_t n) {
        const auto& format=career_detail::formats[n];
        career_detail::Writer writer(file,format);
        Records merged{};
        bool recovered=false;
        if(!writer.active || !career_detail::restore(file,merged,recovered,format,true))return false;
        for(auto i=format.first;i<format.end;++i){
            auto& disk=merged[i];
            const auto& current=records_[i];
            const auto& base=saved_[i];
            // Merge only our unsaved increment into another session's total.
            auto combine=[](Count now,Count before,Count live){
                return career_detail::plus(live>before?live:before,now-before);
            };
            disk.renown=combine(current.renown,base.renown,disk.renown);
            disk.clears=combine(current.clears,base.clears,disk.clears);
            if(current.depth>disk.depth)disk.depth=current.depth;
        }
        if(!writer.replace(file,merged))return false;
        // Commit this increment now. A failed mirror or busy second file
        // must never replay it when the pending awards are retried.
        for(auto i=format.first;i<format.end;++i)records_[i]=saved_[i]=merged[i];
        recovered_[n]=false;
        writer.replace(career_detail::beside(file,".bak"),merged);
        return true;
    }
};
} // namespace ml
