#include "history_store.hpp"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#ifndef _WIN32
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace {
namespace fs=std::filesystem;
using ml::HistoryStore;
using namespace std::chrono_literals;
static_assert(!std::is_copy_constructible_v<HistoryStore> && !std::is_copy_assignable_v<HistoryStore>);
#define CHECK(x) do{if(!(x))throw std::runtime_error("line "+std::to_string(__LINE__)+": " #x);}while(false)
const std::string id="0123456789abcdef0123456789abcdef";
const std::string other="fedcba9876543210fedcba9876543210";

struct Scratch {
    const fs::path base=fs::canonical(fs::temp_directory_path());
    const fs::path root=base/("motherland-history-"+std::to_string(
        std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch(){CHECK(fs::create_directory(root));}
    ~Scratch(){
        std::error_code ec;
        if(root.parent_path()==base && fs::is_directory(fs::symlink_status(root,ec)))
            fs::remove_all(root,ec);
    }
};

std::string snapshot(const std::string& run,int step=1) {
    return R"({"schema":1,"run":")"+run+R"(","build":"0.6.4","step":)"+std::to_string(step)+"}\n";
}
fs::path record(const fs::path& profile,const std::string& run,int depth) {
    return profile/"RunHistory"/("run-"+run+"-d"+std::to_string(depth)+".json");
}
std::string read(const fs::path& path) {
    std::ifstream file(path,std::ios::binary);
    CHECK(file);
    return std::string(std::istreambuf_iterator<char>(file),{});
}
void write(const fs::path& path,const std::string& data) {
    std::ofstream file(path,std::ios::binary);
    file<<data;
    file.close();
    CHECK(file);
}

void consent(const fs::path& path) {
    HistoryStore store;
    store.configure(path);
    CHECK(!store.enabled() && !store.takeFailure());
    CHECK(!store.submit(id,1,snapshot(id)) && !fs::exists(path));
    fs::create_directory(path);
    write(path/"play.cfg","settings");
    write(path/"career.dat","saves");
    store.configure(path);
    CHECK(!store.enabled() && !fs::exists(path/"run-history.cfg"));
    CHECK(store.setEnabled(true) && store.enabled());
    CHECK(read(path/"run-history.cfg")=="1\n");
    CHECK(!fs::exists(path/"RunHistory"));
    HistoryStore loaded;
    loaded.configure(path);
    CHECK(loaded.enabled() && !loaded.takeFailure());
    CHECK(!store.submit("../"+id,1,snapshot(id)));
    CHECK(!store.submit(std::string(32,'A'),1,snapshot(id)));
    CHECK(!store.submit(id,0,snapshot(id)) && !store.submit(id,1000000,snapshot(id)));
    CHECK(!store.submit(id,1,snapshot(other)) && !store.submit(id,1,"{}"));
    auto tooLarge=snapshot(id);
    tooLarge.insert(tooLarge.size()-2,131073-tooLarge.size(),' ');
    CHECK(!store.submit(id,1,snapshot(id)+"\n") && !store.submit(id,1,tooLarge));
    CHECK(store.takeFailure() && !store.takeFailure() && !fs::exists(path/"RunHistory"));
    CHECK(store.setEnabled(false) && !store.enabled());
    CHECK(read(path/"run-history.cfg")=="0\n" && !fs::exists(path/"RunHistory"));
    // A stale client's queue cannot override a different client's opt-out.
    CHECK(loaded.submit(id,1,snapshot(id)));
    loaded.flush();
    CHECK(!loaded.enabled() && loaded.takeFailure() && !fs::exists(path/"RunHistory"));
    CHECK(read(path/"play.cfg")=="settings" && read(path/"career.dat")=="saves");
    write(path/"run-history.cfg","1\r\n");
    loaded.configure(path);
    CHECK(!loaded.enabled() && loaded.takeFailure() && !loaded.setEnabled(true));
    CHECK(read(path/"run-history.cfg")=="1\r\n");
}

void concurrency(const fs::path& path) {
    {
        HistoryStore a,b;
        a.configure(path);CHECK(a.setEnabled(true));
        b.configure(path);CHECK(b.enabled());
        for(int i=1;i<=8;++i){
            CHECK(a.submit(id,i,snapshot(id,i)));
            CHECK(b.submit(other,i,snapshot(other,i)));
        }
        for(int n=0;n<400;++n)CHECK(a.submit(id,3,snapshot(id,n)));
        CHECK(b.submit(id,1,snapshot(id,20)));
        a.flush();b.flush();
        CHECK(!a.takeFailure() && !b.takeFailure());
        auto first=read(record(path,id,1));
        CHECK(first==snapshot(id,1) || first==snapshot(id,20));
        CHECK(read(record(path,id,3))==snapshot(id,399));
        for(int i=1;i<=8;++i)CHECK(read(record(path,other,i))==snapshot(other,i));
        CHECK(b.submit(id,999999,snapshot(id,99)));
    }
    CHECK(read(record(path,id,999999))==snapshot(id,99));
    for(const auto& entry:fs::directory_iterator(path/"RunHistory"))CHECK(entry.path().extension()==".json");
}

void bounded(const fs::path& path) {
    HistoryStore store;
    store.configure(path);CHECK(store.setEnabled(true));
    // Hold the same lease as a second process. Filling the bounded queue
    // must fail immediately while a same-district update remains admissible.
#ifdef _WIN32
    write(path/".run-history.lock","occupied");
#else
    int fd=::open(path.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    CHECK(fd>=0 && ::flock(fd,LOCK_EX|LOCK_NB)==0);
#endif
    int accepted=0;
    for(int i=1;i<=40;++i)accepted+=int(store.submit(id,i,snapshot(id)));
    CHECK(accepted>=16 && accepted<=17 && store.takeFailure());
    CHECK(store.submit(id,10,snapshot(id,44)));
#ifdef _WIN32
    CHECK(read(path/".run-history.lock")=="occupied");
    CHECK(fs::remove(path/".run-history.lock"));
#else
    CHECK(::close(fd)==0);
#endif
    store.flush();
    CHECK(!store.takeFailure() && read(record(path,id,10))==snapshot(id,44));
}

void retention(const fs::path& path,bool large) {
    HistoryStore store;
    store.configure(path);CHECK(store.setEnabled(true));
    fs::create_directory(path/"RunHistory");
    auto data=snapshot(id);
    if(large)data.insert(data.size()-2,131072-data.size(),' ');
    const int count=large?128:256;
    for(int i=1;i<=count;++i)write(record(path,id,i),data);
    fs::last_write_time(record(path,id,1),fs::file_time_type::clock::now()-48h);
    const auto notes=path/"RunHistory"/"personal.json";
    write(notes,data);
    write(record(path,id,0),data);
    write(record(path,id,900),snapshot(other));
    write(record(path,id,901),"unrelated file\n");
    const auto notesWithId=R"({"schema":1,"run":")"+id+R"(","notes":"personal"})"+"\n";
    write(record(path,id,902),notesWithId);
    CHECK(store.submit(id,count+1,data));
    store.flush();CHECK(!store.takeFailure());
    CHECK(!fs::exists(record(path,id,1)) && fs::exists(record(path,id,2)));
    CHECK(read(record(path,id,count+1))==data);
    CHECK(read(notes)==data && read(record(path,id,0))==data && read(record(path,id,902))==notesWithId);
    CHECK(store.submit(id,900,data) && store.submit(id,901,data) && store.submit(id,902,data));
    store.flush();CHECK(store.takeFailure());
    CHECK(read(record(path,id,900))==snapshot(other) && read(record(path,id,901))=="unrelated file\n");
    CHECK(read(record(path,id,902))==notesWithId);
    CHECK(store.setEnabled(false) && read(record(path,id,count+1))==data);
}

void untrusted(const fs::path& root) {
    const auto path=root/"untrusted",outside=root/"elsewhere",folder=path/"RunHistory";
    fs::create_directory(path);fs::create_directory(outside);
    HistoryStore store;
    store.configure(path/".."/"elsewhere");
    CHECK(!store.setEnabled(true) && !fs::exists(outside/"run-history.cfg"));
    store.configure(path);
    CHECK(store.setEnabled(true));
    store.takeFailure();
    write(folder,"not a directory");
    CHECK(store.submit(id,1,snapshot(id)));
    store.flush();
    CHECK(store.takeFailure() && read(folder)=="not a directory");
    fs::remove(folder);fs::create_directory(folder);

    const auto foreign=outside/"preserve.json";
    write(foreign,snapshot(id,55));
    std::error_code ec;
    fs::create_hard_link(foreign,record(path,id,1),ec);
    if(!ec){
        CHECK(store.submit(id,1,snapshot(id)));
        store.flush();
        CHECK(store.takeFailure() && fs::equivalent(record(path,id,1),foreign));
        fs::remove(record(path,id,1));
    }
    fs::create_symlink(foreign,record(path,id,1),ec);
    if(!ec){
        CHECK(store.submit(id,1,snapshot(id)));
        store.flush();
        CHECK(store.takeFailure() && fs::is_symlink(fs::symlink_status(record(path,id,1))));
        fs::remove(record(path,id,1));
    }
    CHECK(read(foreign)==snapshot(id,55));
    fs::remove(folder);
    fs::create_directory_symlink(outside,folder,ec);
    if(!ec){
        CHECK(store.submit(id,1,snapshot(id)));
        store.flush();
        CHECK(store.takeFailure() && !fs::exists(outside/record(path,id,1).filename()));
        store.configure(path);
        CHECK(!store.enabled() && !store.setEnabled(true));
        store.configure(folder/"nested");
        CHECK(!store.setEnabled(true) && !fs::exists(outside/"nested"));
        fs::remove(folder);
    }
    fs::remove(path/"run-history.cfg");
    write(outside/"toggle","1\n");
    fs::create_symlink(outside/"toggle",path/"run-history.cfg",ec);
    if(!ec){
        store.configure(path);
        CHECK(!store.enabled() && !store.setEnabled(false) && read(outside/"toggle")=="1\n");
        fs::remove(path/"run-history.cfg");
    }
}
} // namespace

int main() {
    try {
        Scratch scratch;
        consent(scratch.root/"default");
        concurrency(scratch.root/"shared");
        bounded(scratch.root/"queue");
        retention(scratch.root/"count",false);
        retention(scratch.root/"bytes",true);
        untrusted(scratch.root);
        std::puts("Run history passed consent, concurrent writes, coalescing, retention and path checks.");
        return 0;
    }catch(const std::exception& error) {
        std::fprintf(stderr,"Run history failed %s\n",error.what());
        return 1;
    }
}
