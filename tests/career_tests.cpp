#include "career.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {
namespace fs=std::filesystem;
using ml::Career;
using enum ml::Diver;
using namespace std::string_view_literals;

struct Sandbox {
    fs::path root;
    Sandbox(){
        const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        root=fs::temp_directory_path()/("Motherland-career-"+std::to_string(stamp));
        if(!fs::create_directory(root))throw std::runtime_error("Test folder unavailable");
    }
    ~Sandbox(){std::error_code ec;fs::remove_all(root,ec);}
};

void write(const fs::path& path,std::string_view bytes){
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out<<bytes;out.close();assert(out);
}
std::string read(const fs::path& path){
    std::ifstream in(path,std::ios::binary);
    assert(in);return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}

void ranks(){
    Career c;
    for(auto d:{Vesper,Rook,Sable}){
        assert(c.rank(d)==1 && c.title(d)=="Salvager"sv);
        assert(c.previousGoal(d)==0 && c.nextGoal(d)==100 && !c.unlocked(d));
        assert(c.earned(d)==0 && c.clears(d)==0 && c.bestDepth(d)==0);
    }
    assert(!c.record(Vesper,0,1,true));
    assert(!c.record(Vesper,15,0,false));
    const auto invalid=static_cast<ml::Diver>(255);
    assert(!c.record(invalid,15,1,false) && !c.unlocked(invalid));
    assert(!c.dirty() && c.rank(invalid)==0 && c.title(invalid)==""sv && c.nextGoal(invalid)==0);
    for(int i=0;i<4;++i)assert(c.record(Rook,15,1,false));
    assert(c.dirty() && !c.unlocked(Rook) && c.earned(Rook)==60 && c.bestDepth(Rook)==1);
    assert(c.record(Rook,40,1,true));
    assert(c.unlocked(Rook) && !c.unlocked(Vesper) && !c.unlocked(Sable));
    assert(c.clears(Rook)==1 && c.rank(Rook)==2 && c.title(Rook)=="Breacher"sv);
    assert(c.nextTitle(Rook)=="Foreman"sv && c.previousGoal(Rook)==100 && c.nextGoal(Rook)==250);
    assert(c.record(Sable,99,2,false) && !c.unlocked(Sable));
    assert(c.record(Sable,1,1,false) && c.unlocked(Sable) && c.bestDepth(Sable)==2);
    assert(c.clears(Sable)==0 && c.title(Sable)=="Scout"sv);
    std::uint64_t tier=1;
    for(unsigned total:{100u,250u,500u,1000u,1500u,2000u,2500u}){
        assert(c.nextGoal(Vesper)==total);
        assert(c.record(Vesper,total-c.earned(Vesper)-1,3,false));
        assert(c.rank(Vesper)==tier && c.nextGoal(Vesper)==total);
        const std::string goal=c.nextTitle(Vesper);
        assert(c.record(Vesper,1,3,true));
        assert(c.rank(Vesper)==++tier && c.previousGoal(Vesper)==total && c.title(Vesper)==goal);
    }
    assert(c.record(Vesper,UINT64_MAX,UINT32_MAX,false));
    assert(c.earned(Vesper)==UINT64_MAX && c.previousGoal(Vesper)<UINT64_MAX);
    assert(c.title(Vesper)=="Eclipse"sv && c.nextGoal(Vesper)==UINT64_MAX);
    assert(!c.record(Vesper,1,1,false));
}

void roundTrip(const fs::path& root){
    const auto dir=root/fs::path(u8"test-\u03b4");
    const auto path=dir/"career.dat", backup=dir/"career.dat.bak";
    Career c;
    assert(c.load(path) && !c.recovered() && !c.dirty());
    assert(c.save(path) && !fs::exists(dir));
    assert(c.record(Sable,25,1,false) && c.dirty());
    assert(!c.load(path)); // no accidental loss of unsaved awards
    assert(c.save(path) && !c.dirty());
    assert(read(path)==read(backup));
    const auto prefs=dir/"play.cfg";
    write(prefs,"previous settings\n");
    assert(c.record(Sable,75,1,true) && c.record(Vesper,UINT64_MAX,UINT32_MAX,true));
    assert(c.save(path) && !c.dirty());
    assert(read(path)==read(backup) && read(prefs)=="previous settings\n");
    assert(!fs::exists(dir/"career.dat.writing"));
    Career restored;
    assert(restored.load(path) && !restored.recovered());
    assert(restored.unlocked(Sable) && restored.earned(Sable)==100 && restored.clears(Sable)==1);
    assert(restored.earned(Vesper)==UINT64_MAX && restored.bestDepth(Vesper)==UINT32_MAX);
    assert(!restored.unlocked(Rook));

    const auto good=read(path);
    auto tampered=good;
    tampered.replace(tampered.find("Sable 100"),9,"Sable 900");
    for(std::size_t end=0;end<good.size();++end){
        write(path,std::string_view(good).substr(0,end));
        Career recovered;
        assert(recovered.load(path) && recovered.recovered());
        assert(recovered.earned(Sable)==100 && recovered.earned(Vesper)==UINT64_MAX);
    }
    for(const auto& damage:{tampered,std::string(8192,'X'),good+"junk"}){
        write(path,damage);
        Career recovered;
        assert(recovered.load(path) && recovered.recovered() && recovered.earned(Sable)==100);
        assert(recovered.save(path) && read(path)==damage && read(backup)==good);
    }
    fs::remove(path);
    Career lost;
    assert(lost.load(path) && lost.recovered() && lost.unlocked(Sable));
    assert(lost.record(Rook,15,2,false) && lost.save(path) && !lost.recovered());
    assert(read(path)==read(backup) && read(prefs)=="previous settings\n");
    Career after;
    assert(after.load(path) && after.earned(Rook)==15 && after.earned(Sable)==100);
}

void refusedWrites(const fs::path& root){
    const auto path=root/"unknown.dat", backup=root/"unknown.dat.bak";
    Career prior;
    assert(prior.record(Rook,100,1,true) && prior.save(path));
    const auto good=read(path);
    const std::string future="Motherland career 2\nNewer player data\n";
    write(path,future);
    Career other;
    assert(!other.load(path) && !other.unlocked(Rook));
    assert(other.record(Rook,1,1,false) && !other.save(path) && other.dirty());
    assert(read(path)==future && read(backup)==good);
    write(backup,future);
    write(path,good);
    Career reader;
    assert(reader.load(path) && reader.unlocked(Rook)); // valid primary remains playable
    assert(!other.save(path) && read(backup)==future && read(path)==good);
    fs::remove(backup);
    for(auto broken:{"", "Motherland career 1\nVesper -1 1 4\n",
                     "Motherland career 1\nVesper 18446744073709551616 1 1\n",
                     "Motherland career 1\nVesper 1 0 4294967296\n",
                     "Motherland career 1\nRook 1 1 1\n", "foreign data"}){
        write(path,broken);
        assert(!prior.load(path) && prior.earned(Rook)==100);
        assert(!other.save(path) && other.dirty() && read(path)==broken && !fs::exists(backup));
    }
    write(path,good);
    assert(!other.save(path/"child") && read(path)==good && other.dirty());
    assert(!other.save(root) && !other.save({}) && other.dirty());
    assert(other.save(path) && other.earned(Rook)==101 && !other.dirty());
}

void overlappingGames(const fs::path& root){
    Career a,b,c;
    const auto path=root/"shared.dat", lock=root/"shared.dat.writing";
    assert(a.load(path) && b.load(path));
    assert(a.record(Vesper,60,2,false) && a.save(path));
    assert(b.record(Rook,90,4,true) && b.record(Vesper,40,1,true));
    assert(fs::create_directory(lock));
    assert(!b.save(path) && b.dirty()); // writer active
    write(lock/"next","different file");
    fs::last_write_time(lock,fs::file_time_type::clock::now()-std::chrono::minutes(2));
    assert(!b.save(path) && b.dirty() && read(lock/"next")=="different file");
    write(lock/"next","Motherland career 1\nVesp");
    fs::last_write_time(lock,fs::file_time_type::clock::now()-std::chrono::minutes(2));
    assert(b.save(path) && !b.dirty() && !fs::exists(lock));
    assert(b.unlocked(Vesper) && b.clears(Vesper)==1 && b.bestDepth(Vesper)==2);
    assert(a.record(Vesper,15,1,false) && a.save(path) && a.save(path));
    assert(c.load(path) && c.earned(Vesper)==115 && c.clears(Vesper)==1);
    assert(c.earned(Rook)==90 && c.clears(Rook)==1 && c.bestDepth(Rook)==4);
}
} // namespace

int main(){
    Sandbox temp;
    ranks();
    roundTrip(temp.root);
    refusedWrites(temp.root);
    overlappingGames(temp.root);
    std::puts("Motherland career tests passed");
}
