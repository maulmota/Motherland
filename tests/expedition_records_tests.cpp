#include "expedition_records.hpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>

namespace {
using namespace ml;
namespace fs=std::filesystem;
using enum Diver;
using enum Difficulty;
using U32=std::uint32_t;

State start(U32 depth=1,int party=1,Diver d=Vesper,bool alternate=false,Difficulty level=Standard){
    State s{};
    s.depth=depth;s.runSeed=1001;s.seed=1000+depth;s.difficulty=level;
    for(int i=0;i<party;++i)s.players[i].active=true;
    s.players[0].diver=d;s.players[0].alternate=alternate;
    return s;
}
U32 pairBits(unsigned i) {
    return (1u<<unsigned(imprintPairs[i].effect))|(1u<<unsigned(imprintPairs[i].partner));
}
void finish(State& s,U32 live,U32 boons=0,bool blackout=true) {
    s.phase=RunPhase::Victory;s.room=RoomCount-1;
    s.tick=live+187;s.grid.ticks=live; // read time in the draft is excluded
    if(blackout && !(s.depth%4)){s.grid.taken=8;s.grid.relays=3;}
    s.players[0].boons=boons;
}
void circuit(ExpeditionRecords& records,U32 pace,U32 boons,int party=1,Diver d=Vesper,
             bool alternate=false,Difficulty level=Standard,bool blackout=true) {
    U32 cumulative{};
    for(unsigned depth=1;depth<=4;++depth){
        auto s=start(depth,party,d,alternate,level);
        records.enter(s,0,false,depth!=1);
        assert(records.runTicks()==cumulative);
        s.tick=45;s.grid.ticks=22;
        assert(!records.observe(s,0) && records.runTicks()==cumulative+22);
        finish(s,pace*depth,boons,blackout);
        cumulative+=s.grid.ticks;
        records.observe(s,0);
        assert(records.runTicks()==cumulative);
        assert(records.deepest(d,level,party)>=depth);
        // An unchanged terminal snapshot can never pay twice. Neither can a
        // post-victory roster change move the record into another category.
        s.players[3].active=!s.players[3].active;
        s.players[0].boons=pairBits(11);
        assert(!records.observe(s,0) && records.runTicks()==cumulative);
    }
}

void companionRecords(){
    for(const bool guestJoins:{false,true}){
        ExpeditionRecords book;
        for(unsigned n=1;n<=4;++n){
            auto s=start(n,2);
            s.bots=guestJoins && n>2 ? 0:2;
            book.enter(s,0,false,n!=1);
            s.tick=40;s.grid.ticks=20;
            book.observe(s,0);
            if(guestJoins && n==2)s.bots=0; // same number of bodies
            finish(s,100,pairBits(0));
            book.observe(s,0);
        }
        assert(book.deepest(Vesper,Standard,2)==4 && !book.deepest(Vesper,Standard,1));
        assert(book.fastest(Vesper,Standard,2)==0u);
        assert(book.pairs(Vesper,false)==1);
    }
    auto s=start(1,2);s.bots=2;
    ExpeditionRecords bot;
    bot.enter(s,1,false,false);
    finish(s,100);
    assert(!bot.observe(s,1) && !bot.dirty());
}

void categories(){
    ExpeditionRecords book;
    for(unsigned d=0;d<3;++d)for(unsigned level=0;level<4;++level)for(int n=1;n<=4;++n){
        const auto diver=Diver(d);const auto diff=Difficulty(level);
        const U32 pace=100*d+10*level+unsigned(n)+60;
        assert(!book.deepest(diver,diff,n) && !book.fastest(diver,diff,n));
        circuit(book,pace,pairBits(0),n,diver,false,diff);
        assert(book.deepest(diver,diff,n)==4 && book.fastest(diver,diff,n)==pace*10);
        assert(book.pairs(diver,false)==1 && !book.pairs(diver,true));
    }
    for(auto d:{Vesper,Rook,Sable})for(auto alt:{false,true}){
        for(unsigned k=0;k<12;++k)circuit(book,500,pairBits(k),1,d,alt);
        assert(book.pairs(d,alt)==0xfff);
    }
    assert(!book.deepest(Diver(255),Standard,1) && !book.pairs(Diver(255),true));
    assert(!book.fastest(Rook,Difficulty(99),2) && !book.deepest(Sable,Story,0));
    assert(!book.deepest(Sable,Story,5));

    ExpeditionRecords direct;
    circuit(direct,90,pairBits(7),1,Vesper,false,Standard,false);
    assert(direct.deepest(Vesper,Standard,1)==4 && !direct.fastest(Vesper,Standard,1));
    assert(!direct.pairs(Vesper,false));
    auto late=start(8);
    direct.enter(late,0,false,false,3);
    finish(late,40,pairBits(4)|(1u<<unsigned(imprintPairs[5].effect)));
    assert(direct.observe(late,0));
    assert(direct.deepest(Vesper,Standard,1)==8 && !direct.fastest(Vesper,Standard,1));
    assert(direct.pairs(Vesper,false)==(1u<<4));
    late=start(9);
    direct.enter(late,0,false,true,4);
    late.phase=RunPhase::Defeat;
    assert(!direct.observe(late,0) && direct.deepest(Vesper,Standard,1)==8);
}

void guardedTimes(){
    for(int invalid=0;invalid<8;++invalid){
        ExpeditionRecords r;
        for(unsigned depth=1;depth<=4;++depth){
            auto s=start(depth,2);
            if(invalid==1 && depth==1)s.tick=s.grid.ticks=5; // missed start
            r.enter(s,0,false,depth>1,depth);
            if(depth==2){
                if(invalid==0)continue; // no end snapshot
                if(invalid==2){
                    s.tick=s.grid.ticks=9;
                    s.players[1].active=false;
                    assert(!r.observe(s,0));
                    s.players[1].active=true;
                }
                if(invalid==3){s.tick=120;s.grid.ticks=101;r.observe(s,0);} // regresses
                if(invalid==4){s.tick=8;s.grid.ticks=9;r.observe(s,0);} // impossible rate
                if(invalid==5)r.enter(s,0,true,false,depth); // could miss a party change
            }
            finish(s,invalid==6 && depth==2?0:100,pairBits(3));
            if(invalid==7 && depth==2)s.tick=s.grid.ticks=UINT32_MAX-110;
            r.observe(s,0);
        }
        assert(!r.fastest(Vesper,Standard,2) && r.deepest(Vesper,Standard,2)==4);
        assert(r.pairs(Vesper,false)==8);
        assert(r.runTicks()==((invalid==2 || invalid==5)?400u:0u));
    }

    // A crew can assemble before the first live tick and race from there.
    ExpeditionRecords lobby;
    for(unsigned depth=1;depth<=4;++depth){
        auto s=start(depth,depth==1?1:2);
        lobby.enter(s,0,false,depth!=1);
        s.players[1].active=true;
        lobby.observe(s,0);
        finish(s,300);
        lobby.observe(s,0);
    }
    assert(lobby.fastest(Vesper,Standard,2)==1200);
    assert(!lobby.fastest(Vesper,Standard,1));

    ExpeditionRecords guest;
    auto s=start(4,2,Rook,true);
    finish(s,40,pairBits(9));
    guest.enter(s,0,false,false,4); // arrived on a finished scorecard
    assert(!guest.observe(s,0) && !guest.dirty());
    s=start(4,2,Rook,true);
    s.players[0].renown=100;
    guest.enter(s,0,false,false,5);
    finish(s,250,pairBits(7)); // the party won with this seat vacant
    s.players[0].renown+=10; // an earlier raid payout was still in flight
    guest.enter(s,0,true,false,5,{true,false});
    assert(!guest.observe(s,0) && !guest.dirty() && !guest.pairs(Rook,true));
    assert(!guest.deepest(Rook,Standard,2));
    // An earned win with a missing result packet still records the pair.
    // A resumed run never qualifies for a personal time.
    auto earned=start(4,2,Rook,true);
    ExpeditionRecords missedPacket;
    missedPacket.enter(earned,0,false,false,8);
    finish(earned,250,pairBits(7));
    missedPacket.enter(earned,0,true,false,8,{false,true});
    assert(missedPacket.observe(earned,0) && missedPacket.pairs(Rook,true)==128);
    assert(!missedPacket.fastest(Rook,Standard,2));
    s=start(4,2,Rook,true);
    guest.enter(s,0,false,false,7);
    finish(s,120,pairBits(9));
    assert(guest.observe(s,0) && !guest.fastest(Rook,Standard,2));
    assert(!guest.runTicks() && guest.pairs(Rook,true)==512);
    // A different local solo run does not replace the guest receipt.
    circuit(guest,90,pairBits(2));
    s.players[0].boons=pairBits(1);
    guest.enter(s,0,true,false,7);
    assert(!guest.observe(s,0) && guest.pairs(Rook,true)==512);
    assert(!guest.pairs(Rook,false) && !guest.runTicks());
}

std::string read(const fs::path& path) {
    std::ifstream in(path,std::ios::binary);
    assert(in);
    return {std::istreambuf_iterator<char>(in),{}};
}
void write(const fs::path& path,const std::string& bytes) {
    std::ofstream out(path,std::ios::binary|std::ios::trunc);
    out.write(bytes.data(),std::streamsize(bytes.size()));
    out.close();assert(out);
}

void sidecar(const fs::path& root) {
    const auto dir=root/fs::path(u8"records-\u03b4");
    const auto file=dir/"expeditions.dat", career=dir/"career.dat",lock=dir/"expeditions.dat.lock";
    ExpeditionRecords first,second;
    assert(first.load(dir) && first.save() && !fs::exists(dir));
    assert(second.load(dir) && fs::create_directory(dir));
    write(career,"untouched 0.4 career");
    circuit(first,120,pairBits(2));
    circuit(second,90,pairBits(8));
    assert(!first.load(dir) && first.dirty());
    assert(fs::create_directory(lock));
    assert(!first.save() && first.dirty() && !fs::exists(file));
    assert(fs::remove(lock));
    assert(first.save() && !first.dirty());
    // Two clients opened the same empty file. Later writes merge the
    // player's best time, greatest depth and union of both collections.
    assert(second.save() && second.pairs(Vesper,false)==260);
    auto deeper=start(8);
    first.enter(deeper,0,false,false,4);finish(deeper,40,pairBits(3));
    assert(first.observe(deeper,0) && first.save());
    ExpeditionRecords again;
    assert(again.load(dir));
    assert(again.fastest(Vesper,Standard,1)==900 && again.deepest(Vesper,Standard,1)==8);
    assert(again.pairs(Vesper,false)==268 && !again.pairs(Vesper,true));
    assert(read(career)=="untouched 0.4 career");
    const auto good=read(file);
    assert(good.size()==408);
    circuit(second,70,pairBits(0));
    for(std::size_t cut=0;cut<good.size();++cut){
        write(file,good.substr(0,cut));
        ExpeditionRecords damaged;
        assert(!damaged.load(dir));
    }
    for(auto bytes:{good+"junk",good,std::string(4096,'!')}){
        bytes[26]^=42;
        write(file,bytes);
        ExpeditionRecords damaged;
        assert(!damaged.load(dir));
        circuit(damaged,50,pairBits(1));
        assert(!damaged.save() && !second.save() && second.dirty());
        assert(read(file)==bytes && read(career)=="untouched 0.4 career");
    }
    // Recompute the checksum to exercise semantic validation too. A newer
    // version, spare pair bit or a record for a diver with no wins stays intact.
    for(auto offset:{4,393,396,28}){
        auto bytes=good;
        bytes[std::size_t(offset)]=offset==393?char(0x10):char(2);
        U32 value=2166136261u;
        for(std::size_t i=0;i<bytes.size()-4;++i)value=(value^static_cast<unsigned char>(bytes[i]))*16777619u;
        for(int i=0;i<4;++i)bytes[bytes.size()-4+std::size_t(i)]=char(value>>(8*i));
        write(file,bytes);
        ExpeditionRecords invalid;
        assert(!invalid.load(dir) && !second.save() && read(file)==bytes);
    }
    write(file,good);
    assert(second.save() && again.load(dir) && !second.dirty());
    assert(again.fastest(Vesper,Standard,1)==700 && again.pairs(Vesper,false)==269);
    assert(again.deepest(Vesper,Standard,1)==8);
    assert(read(career)=="untouched 0.4 career");
    assert(!fs::exists(dir/"career.dat.bak"));
}
} // namespace

int main(){
    categories();
    companionRecords();
    guardedTimes();
    const auto temp=fs::canonical(fs::temp_directory_path());
    const auto root=temp/("motherland-records-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(root) && fs::canonical(root).parent_path()==temp);
    sidecar(root);
    fs::remove_all(root);
    std::puts("Expedition records: categories, clocks, joins, pair collection and isolated persistence passed.");
}
