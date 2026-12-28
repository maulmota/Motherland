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
    for(auto d:{Vesper,Rook,Sable,Mote}){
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
    assert(!c.unlocked(Mote) && c.nextTitle(Mote)=="Spark"sv && !c.swapMask(Mote));
    assert(c.record(Mote,100,1,true) && c.unlocked(Mote) && !c.swapMask(Mote));
    assert(c.title(Mote)=="Spark"sv && c.nextTitle(Mote)=="Channeler"sv);
    assert(c.record(Mote,150,2,true) && c.swapMask(Mote)==1 && c.title(Mote)=="Channeler"sv);
    assert(c.record(Mote,250,3,true) && c.swapMask(Mote)==3 && c.title(Mote)=="Arcanist"sv);
    assert(c.record(Mote,500,4,true) && c.clears(Mote)==4 && c.title(Mote)=="Supernova"sv);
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
    assert(!fs::exists(dir/"career.dat.mote") && !fs::exists(dir/"career.dat.mote.bak"));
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
    Career mage;
    const auto folder=root/"folder";
    assert(fs::create_directory(folder) && mage.record(Mote,30,1,true));
    assert(!mage.save(folder) && !mage.save(folder/"") && mage.dirty());
    assert(!fs::exists(root/"folder.mote") && fs::is_empty(folder));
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

void legacyAndMote(const fs::path& root){
    const auto path=root/"original.dat", backup=root/"original.dat.bak";
    const auto mote=root/"original.dat.mote", mirror=root/"original.dat.mote.bak";
    // Exact pre-Mote bytes, independent of the current encoder.
    constexpr auto original="Motherland career 1\nVesper 99 1 1\nRook 400 4 2\nSable 501 5 4\ncheck 236426326\n"sv;
    constexpr auto updated="Motherland career 1\nVesper 100 2 8\nRook 400 4 2\nSable 501 5 4\ncheck 2310694427\n"sv;
    constexpr auto mage="Motherland career Mote 1\nMote 250 1 8\ncheck 414838828\n"sv;
    write(path,original);write(backup,original);
    Career first;
    assert(first.load(path) && !first.dirty() && !first.recovered() && !first.earned(Mote));
    assert(first.earned(Vesper)==99 && first.earned(Rook)==400 && first.swapMask(Sable)==3);
    assert(first.save(path) && !fs::exists(mote) && !fs::exists(mirror));
    assert(first.record(Mote,250,8,true) && first.save(path));
    assert(read(path)==original && read(backup)==original && read(mote)==mage && read(mirror)==mage);
    assert(first.record(Vesper,1,8,true) && first.save(path));
    assert(read(path)==updated && read(backup)==updated && read(mote)==mage && read(mirror)==mage);
    Career restored;
    assert(restored.load(path) && restored.unlocked(Vesper) && restored.earned(Mote)==250);
    assert(restored.swapMask(Mote)==1 && restored.clears(Mote)==1 && restored.bestDepth(Mote)==8);
    for(std::size_t end=0;end<mage.size();++end){
        write(mote,mage.substr(0,end));
        assert(restored.load(path) && restored.recovered() && restored.earned(Mote)==250);
        assert(restored.earned(Rook)==400 && restored.swapMask(Sable)==3);
    }
    // A legacy award leaves the recovered sidecar and its backup undisturbed.
    write(mote,"Motherland career Mote 1\nMote 999 1 8\ncheck 414838828\n");
    assert(restored.load(path) && restored.recovered() && restored.record(Rook,50,3,false));
    assert(restored.save(path) && restored.recovered() && read(mirror)==mage && read(mote)!=mage);
    assert(restored.record(Mote,250,2,true) && restored.save(path) && !restored.recovered());
    assert(read(mote)==read(mirror) && restored.load(path) && restored.earned(Rook)==450);
    assert(restored.earned(Mote)==500 && restored.clears(Mote)==2 && restored.bestDepth(Mote)==8);
    const auto good=read(mote), legacy=read(path);
    for(auto unsupported:{"Motherland career Mote 2\n", "Motherland career 1\n"}){
        write(mote,unsupported);
        Career pending;
        assert(!restored.load(path) && restored.earned(Mote)==500 && restored.earned(Rook)==450);
        assert(pending.record(Mote,50,10,false) && !pending.save(path) && pending.dirty());
        assert(read(mote)==unsupported && read(mirror)==good && read(path)==legacy);
    }
    write(mote,good);write(mirror,"Motherland career Mote 2\n");
    assert(restored.load(path) && restored.record(Mote,20,5,false));
    assert(!restored.save(path) && restored.dirty() && read(mote)==good);
    assert(read(mirror)=="Motherland career Mote 2\n" && read(backup)==legacy);
    write(mirror,"damaged");write(mote,"damaged");
    Career damaged;
    assert(!damaged.load(path) && !restored.save(path) && read(mote)=="damaged" && read(mirror)=="damaged");
    write(mirror,good);
    assert(restored.save(path) && restored.load(path) && restored.earned(Mote)==520);
}

void overlappingMote(const fs::path& root){
    const auto path=root/"party.dat", lock=root/"party.dat.mote.writing";
    Career first,second,check;
    assert(first.load(path) && second.load(path));
    assert(first.record(Mote,70,6,true) && first.save(path));
    assert(!fs::exists(path) && !fs::exists(root/"party.dat.bak"));
    assert(check.load(path) && check.earned(Mote)==70 && !check.unlocked(Sable));
    assert(second.record(Mote,30,2,true) && second.record(Sable,55,3,true));
    assert(fs::create_directory(lock));
    // The legacy write commits first. Retrying a blocked Mote write cannot
    // apply the Sable delta a second time or lose the other client's award.
    assert(!second.save(path) && second.dirty());
    assert(check.load(path) && check.earned(Sable)==55 && check.earned(Mote)==70);
    write(lock/"next","Motherland career 1\nVesper");
    fs::last_write_time(lock,fs::file_time_type::clock::now()-std::chrono::minutes(2));
    assert(!second.save(path) && read(lock/"next")=="Motherland career 1\nVesper");
    write(lock/"next","Motherland career Mote 1\nMot");
    fs::last_write_time(lock,fs::file_time_type::clock::now()-std::chrono::minutes(2));
    assert(second.save(path) && !second.dirty() && !fs::exists(lock));
    assert(check.load(path) && check.earned(Sable)==55 && check.clears(Sable)==1);
    assert(check.earned(Mote)==100 && check.clears(Mote)==2 && check.bestDepth(Mote)==6);
    assert(first.record(Mote,15,7,false) && first.save(path) && first.save(path));
    assert(check.load(path) && check.earned(Sable)==55 && check.earned(Mote)==115 && check.bestDepth(Mote)==7);
}
} // namespace

int main(){
    Sandbox temp;
    ranks();
    roundTrip(temp.root);
    refusedWrites(temp.root);
    overlappingGames(temp.root);
    legacyAndMote(temp.root);
    overlappingMote(temp.root);
    std::puts("Motherland career tests passed");
}
