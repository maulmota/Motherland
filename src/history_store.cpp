#include "history_store.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace ml {
namespace {
namespace fs=std::filesystem;
using namespace std::chrono_literals;
constexpr std::size_t maxPending=16, maxBytes=128*1024, keepCount=256, keepBytes=16*1024*1024;
constexpr auto setting="run-history.cfg";
constexpr auto records="RunHistory";
enum class Status { Missing, Safe, Invalid };

bool validId(std::string_view id) {
    return id.size()==32 && id.find_first_not_of("0123456789abcdef")==std::string_view::npos;
}
bool validName(std::string_view name) {
    if(name.size()<44 || name.size()>49 || !name.starts_with("run-") || !validId(name.substr(4,32)) ||
       name.substr(36,2)!="-d" || !name.ends_with(".json"))return false;
    const auto depth=name.substr(38,name.size()-43);
    return depth.front()!='0' && depth.find_first_not_of("0123456789")==std::string_view::npos;
}
bool hasHeader(std::string_view text,std::string_view id) {
    constexpr std::string_view head=R"({"schema":1,"run":")";
    return text.starts_with(head) && text.substr(head.size()).starts_with(id) &&
           text.substr(head.size()+id.size()).starts_with("\",\"build\":\"");
}

// A matching filename alone is insufficient authority to replace or prune.
// Check the run ID inside each file. Read only the edges during retention.
struct Sample {
    Status status{Status::Invalid};
    std::size_t size{};
    std::uint64_t modified{};
    std::array<char,64> head{};
    std::array<char,2> tail{};

    bool config() const {
        return status==Status::Safe && size==2 && (head[0]=='0' || head[0]=='1') && head[1]=='\n';
    }
    bool owned(std::string_view id) const {
        return status==Status::Safe && hasHeader({head.data(),head.size()},id) && tail[0]=='}' && tail[1]=='\n';
    }
};

#ifdef _WIN32
struct Handle {
    HANDLE value{INVALID_HANDLE_VALUE};
    explicit Handle(HANDLE h):value(h){}
    Handle(Handle&& h) noexcept:value(std::exchange(h.value,INVALID_HANDLE_VALUE)){}
    ~Handle(){if(value!=INVALID_HANDLE_VALUE)CloseHandle(value);}
    explicit operator bool()const{return value!=INVALID_HANDLE_VALUE;}
};
#else
struct Handle {
    int value{-1};
    explicit Handle(int fd):value(fd){}
    Handle(const Handle&)=delete;
    ~Handle(){if(value>=0)::close(value);}
    explicit operator bool()const{return value>=0;}
};
#endif

// Pin every Windows directory against renames and inspect the reparse
// attribute on the handle. POSIX operations stay relative to a directory
// descriptor opened one component at a time without following links.
struct Directory {
#ifdef _WIN32
    fs::path path;
    std::vector<Handle> pins;
    Handle lease{INVALID_HANDLE_VALUE};
#else
    Handle dir{-1};
#endif
    Status open(const fs::path& folder,bool create) {
        if(!folder.is_absolute() || folder.lexically_normal()==folder.root_path() ||
           folder.native().find(fs::path::value_type{})!=fs::path::string_type::npos)return Status::Invalid;
        for(const auto& part:folder.relative_path()){
            if(part=="..")return Status::Invalid;
#ifdef _WIN32
            const auto& name=part.native();
            if(!name.empty() && part!="." && (name.back()=='.' || name.back()==' ' || name.find(L':')!=name.npos))
                return Status::Invalid;
#endif
        }
#ifdef _WIN32
        const auto drive=folder.root_name().native();
        if(drive.size()!=2 || drive[1]!=L':')return Status::Invalid;
        path=folder.root_path();
        const auto type=GetDriveTypeW(path.c_str());
        if(type!=DRIVE_FIXED && type!=DRIVE_REMOVABLE && type!=DRIVE_RAMDISK)return Status::Invalid;
#else
        dir.value=::open("/",O_RDONLY|O_CLOEXEC|O_DIRECTORY);
        if(!dir)return Status::Invalid;
#endif
        for(const auto& part:folder.relative_path()) {
            if(part.empty() || part==".")continue;
            const auto result=descend(part,create);
            if(result!=Status::Safe)return result;
        }
        return Status::Safe;
    }

    Status openRecords(const Directory& owner,bool create) {
#ifdef _WIN32
        path=owner.path; // The owner still pins the profile and its parents.
#else
        dir.value=::dup(owner.dir.value);
        if(!dir)return Status::Invalid;
#endif
        return descend(records,create);
    }

    Status descend(const fs::path& part,bool create) {
#ifdef _WIN32
        path/=part;
        const auto acquire=[&]{
            return CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE,
                               nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
        };
        Handle h(acquire());
        if(!h && create && GetLastError()==ERROR_FILE_NOT_FOUND) {
            if(!CreateDirectoryW(path.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return Status::Invalid;
            h.value=acquire();
        }
        if(!h)return GetLastError()==ERROR_FILE_NOT_FOUND ? Status::Missing : Status::Invalid;
        BY_HANDLE_FILE_INFORMATION info{};
        if(!GetFileInformationByHandle(h.value,&info) || !(info.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) ||
           (info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))return Status::Invalid;
        pins.emplace_back(std::move(h));
#else
        constexpr int flags=O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC|O_RDONLY;
        int child=::openat(dir.value,part.c_str(),flags);
        if(child<0 && create && errno==ENOENT){
            if(::mkdirat(dir.value,part.c_str(),0700)<0 && errno!=EEXIST)return Status::Invalid;
            child=::openat(dir.value,part.c_str(),flags);
        }
        if(child<0)return errno==ENOENT ? Status::Missing : Status::Invalid;
        ::close(std::exchange(dir.value,child));
#endif
        return Status::Safe;
    }

    // One lease covers consent, replacement and retention across clients.
    // No lock file is created during a read-only configure().
    bool lock() {
        const auto limit=std::chrono::steady_clock::now()+1s;
        do {
#ifdef _WIN32
            lease.value=CreateFileW((path/L".run-history.lock").c_str(),DELETE,0,nullptr,CREATE_NEW,
                                    FILE_FLAG_DELETE_ON_CLOSE|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
            if(lease)return true;
            const auto error=GetLastError();
            if(error!=ERROR_FILE_EXISTS && error!=ERROR_SHARING_VIOLATION && error!=ERROR_ACCESS_DENIED)return false;
#else
            if(::flock(dir.value,LOCK_EX|LOCK_NB)==0)return true;
            if(errno!=EWOULDBLOCK && errno!=EINTR)return false;
#endif
            std::this_thread::sleep_for(5ms);
        }while(std::chrono::steady_clock::now()<limit);
        return false;
    }

    Sample inspect(const std::string& leaf) const {
        Sample sample;
#ifdef _WIN32
        const auto file=path/leaf;
        Handle h(CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,
                             OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
        if(!h) {
            if(GetLastError()==ERROR_FILE_NOT_FOUND)sample.status=Status::Missing;
            return sample;
        }
        BY_HANDLE_FILE_INFORMATION info{};
        if(!GetFileInformationByHandle(h.value,&info) || GetFileType(h.value)!=FILE_TYPE_DISK ||
           (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)) ||
           info.nNumberOfLinks!=1 || info.nFileSizeHigh || info.nFileSizeLow>maxBytes)return sample;
        sample.size=info.nFileSizeLow;
        const auto t=info.ftLastWriteTime;
        sample.modified=(std::uint64_t(t.dwHighDateTime)<<32)|t.dwLowDateTime;
        const auto read=[&](char* dest,std::size_t n,std::size_t offset){
            DWORD got{};
            return SetFilePointer(h.value,LONG(offset),nullptr,FILE_BEGIN)!=INVALID_SET_FILE_POINTER &&
                   ReadFile(h.value,dest,DWORD(n),&got,nullptr) && got==n;
        };
#else
        Handle h(::openat(dir.value,leaf.c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK));
        if(!h){
            if(errno==ENOENT)sample.status=Status::Missing;
            return sample;
        }
        struct stat info{};
        if(::fstat(h.value,&info)!=0 || !S_ISREG(info.st_mode) || info.st_nlink!=1 ||
           info.st_size<0 || std::size_t(info.st_size)>maxBytes)return sample;
        sample.size=std::size_t(info.st_size);
#ifdef __APPLE__
        const auto t=info.st_mtimespec;
#else
        const auto t=info.st_mtim;
#endif
        sample.modified=std::uint64_t(t.tv_sec)*1000000000u+std::uint64_t(t.tv_nsec);
        const auto read=[&](char* dest,std::size_t n,std::size_t offset){
            return ::pread(h.value,dest,n,off_t(offset))==ssize_t(n);
        };
#endif
        if(sample.size>=2 && read(sample.head.data(),std::min(sample.size,sample.head.size()),0) &&
           read(sample.tail.data(),2,sample.size-2))sample.status=Status::Safe;
        return sample;
    }

    bool remove(const std::string& name) const {
#ifdef _WIN32
        return DeleteFileW((path/name).c_str())!=0;
#else
        return ::unlinkat(dir.value,name.c_str(),0)==0;
#endif
    }

    bool replace(const std::string& name,std::string_view data,std::string_view id={}) const {
        // Never truncate a pre-existing path, including a stale stage.
        const auto old=inspect(name);
        if(old.status!=Status::Missing && !(id.empty()?old.config():old.owned(id)))return false;
        const auto stage=".history-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".tmp";
#ifdef _WIN32
        const auto from=path/stage,to=path/name;
        Handle h(CreateFileW(from.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
        if(!h)return false;
        DWORD written{};
        const bool ok=WriteFile(h.value,data.data(),DWORD(data.size()),&written,nullptr) &&
                      written==data.size() && FlushFileBuffers(h.value);
        const bool closed=CloseHandle(std::exchange(h.value,INVALID_HANDLE_VALUE))!=0;
        const DWORD flags=MOVEFILE_WRITE_THROUGH|(old.status==Status::Missing?0:MOVEFILE_REPLACE_EXISTING);
        if(ok && closed && MoveFileExW(from.c_str(),to.c_str(),flags))return true;
#else
        Handle h(::openat(dir.value,stage.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600));
        if(!h)return false;
        const bool ok=::write(h.value,data.data(),data.size())==ssize_t(data.size()) && ::fsync(h.value)==0;
        const bool closed=::close(std::exchange(h.value,-1))==0;
        if(ok && closed && ::renameat(dir.value,stage.c_str(),dir.value,name.c_str())==0)return true;
#endif
        remove(stage);
        return false;
    }

    bool retain(const std::string& current) const {
        struct Entry { std::string name; std::size_t size; std::uint64_t modified; };
        std::vector<Entry> files;
        const auto collect=[&](const std::string& name){
            if(!validName(name))return;
            const auto sample=inspect(name);
            if(sample.owned(std::string_view(name).substr(4,32)))
                files.push_back({name,sample.size,sample.modified});
        };
#ifdef _WIN32
        for(const auto& file:fs::directory_iterator(path)){
            const auto name=file.path().filename().native();
            if(std::all_of(name.begin(),name.end(),[](wchar_t c){return c<128;}))
                collect(file.path().filename().string());
        }
#else
        const int copy=::dup(dir.value);
        if(copy<0)return false;
        std::unique_ptr<DIR,int(*)(DIR*)> iterator(::fdopendir(copy),::closedir);
        if(!iterator){::close(copy);return false;}
        for(;;){
            errno=0;
            auto* entry=::readdir(iterator.get());
            if(!entry){if(errno)return false;break;}
            collect(entry->d_name);
        }
#endif
        std::sort(files.begin(),files.end(),[&](const Entry& a,const Entry& b){
            if((a.name==current)!=(b.name==current))return a.name==current;
            return a.modified!=b.modified ? a.modified>b.modified : a.name>b.name;
        });
        std::size_t bytes=0;
        for(std::size_t i=0;i<files.size();++i){
            const auto& file=files[i];
            bytes+=file.size;
            if(i<keepCount && bytes<=keepBytes)continue;
            const auto fresh=inspect(file.name);
            if(fresh.modified!=file.modified || fresh.size!=file.size ||
               !fresh.owned(std::string_view(file.name).substr(4,32)) || !remove(file.name))return false;
        }
        return true;
    }
};

struct Pending {
    std::string id;
    std::uint32_t depth;
    std::string json;
};
} // namespace

struct HistoryStore::Impl {
    explicit Impl(std::atomic_bool& error):failed(error){}
    std::atomic_bool& failed;
    std::atomic_bool active{};
    fs::path profile;
    std::mutex control,queue;
    std::condition_variable changed;
    std::vector<Pending> pending;
    std::thread worker;
    bool busy{},stopping{};

    bool save(const Pending& item) {
        Directory base,history;
        if(base.open(profile,false)!=Status::Safe || !base.lock())return false;
        // Another client may have opted out after this snapshot was queued.
        const auto permission=base.inspect(setting);
        if(!permission.config() || permission.head[0]!='1'){
            active=false;
            return false;
        }
        if(!active)return true; // A local opt-out cancelled this queued snapshot.
        if(history.openRecords(base,true)!=Status::Safe)return false;
        const auto name="run-"+item.id+"-d"+std::to_string(item.depth)+".json";
        return history.replace(name,item.json,item.id) && history.retain(name);
    }

    void start() {
        if(worker.joinable())return;
        pending.reserve(maxPending);
        worker=std::thread([this]{
            std::unique_lock guard(queue);
            for(;;){
                changed.wait(guard,[this]{return stopping || !pending.empty();});
                if(pending.empty())return;
                auto item=std::move(pending.front());
                pending.erase(pending.begin());
                busy=true;
                guard.unlock();
                try { if(!save(item))failed=true; } catch(...) { failed=true; }
                guard.lock();
                busy=false;
                if(!active)pending.clear();
                changed.notify_all();
            }
        });
    }

    ~Impl() {
        if(!worker.joinable())return;
        {
            std::lock_guard guard(queue);
            stopping=true;
        }
        changed.notify_all();
        worker.join();
    }
};

HistoryStore::HistoryStore() {
    try { impl=std::make_unique<Impl>(failed); } catch(...) { failed=true; }
}
HistoryStore::~HistoryStore(){flush();}

void HistoryStore::configure(const fs::path& profile) noexcept {
    if(!impl)return;
    try {
        auto& s=*impl;
        std::lock_guard guard(s.control);
        s.active=false;
        flush();
        s.profile.clear();
        Directory base,history;
        const auto status=base.open(profile,false);
        if(status==Status::Invalid){failed=true;return;}
        s.profile=profile;
        if(status==Status::Missing)return;
        const auto config=base.inspect(setting);
        if(config.status==Status::Missing)return;
        if(!config.config()){failed=true;return;}
        if(config.head[0]!='1')return;
        if(history.openRecords(base,false)==Status::Invalid){failed=true;return;}
        s.start();
        s.active=true;
    }catch(...){failed=true;}
}

bool HistoryStore::enabled() const noexcept {return impl && impl->active.load();}

bool HistoryStore::setEnabled(bool enable) noexcept {
    if(!impl)return false;
    try {
        auto& s=*impl;
        std::lock_guard guard(s.control);
        if(!enable){
            std::lock_guard hold(s.queue);
            s.active=false;
            s.pending.clear();
            s.changed.notify_all();
        }
        Directory base,history;
        if(base.open(s.profile,true)==Status::Safe && base.lock() &&
           (!enable || history.openRecords(base,false)!=Status::Invalid)){
            if(enable)s.start();
            if(base.replace(setting,enable?"1\n":"0\n")){
                s.active=enable;
                return true;
            }
        }
    }catch(...){}
    impl->active=false;
    failed=true;
    return false;
}

bool HistoryStore::submit(std::string id,std::uint32_t depth,std::string json) noexcept {
    if(!enabled())return false;
    try {
        if(validId(id) && depth>=1 && depth<=999999 && json.size()<=maxBytes &&
           hasHeader(json,id) && json.ends_with("}\n") && json.find('\0')==std::string::npos){
            auto& s=*impl;
            std::lock_guard guard(s.queue);
            if(!s.active)return false;
            for(auto& item:s.pending)if(item.id==id && item.depth==depth){
                item.json=std::move(json);
                return true;
            }
            if(s.pending.size()<maxPending){
                s.pending.push_back({std::move(id),depth,std::move(json)});
                s.changed.notify_one();
                return true;
            }
        }
    }catch(...){}
    failed=true;
    return false;
}

void HistoryStore::flush() noexcept {
    if(!impl)return;
    try {
        auto& s=*impl;
        std::unique_lock guard(s.queue);
        s.changed.wait(guard,[&]{return !s.busy && s.pending.empty();});
    }catch(...){failed=true;}
}

bool HistoryStore::takeFailure() noexcept {return failed.exchange(false);}

} // namespace ml
