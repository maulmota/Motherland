#include "internet.hpp"
#include "net.hpp"
#include "map.hpp"
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>

using namespace ml;
using namespace std::chrono_literals;
using Clock=std::chrono::steady_clock;
#define CHECK(x) do{ if(!(x))throw std::runtime_error("Failed at line "+std::to_string(__LINE__)+": " #x); }while(false)

static void offline() {
    CHECK(internetAvailable());
    const std::string fake=std::string(InternetPrefix)+std::string(InternetTokenLength,'A');
    CHECK(cleanInternetInvite(" \t"+fake+"\r\n")==fake);
    CHECK(!validInternetInvite(fake+"!"));
    CHECK(!validInternetInvite(fake.substr(1)));
    CHECK(!validInternetInvite("Motherland http://localhost/"));
    CHECK(!validInternetInvite(fake.substr(0,fake.size()-1)+"/"));
    CHECK(!validInternetInvite(fake.substr(0,20)+"\n"+fake.substr(21)));
    Internet t;
    CHECK(!t.join(fake)); // syntax is fine but the embedded game key is invalid
    CHECK(!t.active() && t.invite().empty());
    CHECK(!t.host(0,"ABCD2345"));
    CHECK(!t.host(5000,"abcd"));
    t.close();
}
static void party() {
    // One invite, three distinct peers. A changed capability must never reach
    // the ENet listener, even when the endpoint ID and local game key are valid.
    Internet hub,wrong;
    std::array<Internet,3> links;
    Net host;
    std::array<Net,3> clients;
    CHECK(host.host(0,{},true));
    CHECK(hub.host(host.port(),host.key()));
    auto pump=[&]{
        hub.poll();wrong.poll();host.poll();
        for(int i=0;i<3;++i){links[i].poll();clients[i].poll();}
    };
    auto wait=[&](auto done){
        const auto end=Clock::now()+30s;
        while(!done()) {
            pump();
            CHECK(!hub.failed() && Clock::now()<end);
            std::this_thread::sleep_for(2ms);
        }
    };
    wait([&]{return hub.ready();});
    auto altered=std::string(hub.invite());
    char& one=altered[InternetPrefix.size()+49];
    one=one=='A'?'B':'A';
    CHECK(wrong.join(altered,true));
    wait([&]{return wrong.failed()||wrong.ready();});
    CHECK(wrong.failed() && host.roster()==1 && hub.received()==0);
    wrong.close();
    for(int i=0;i<3;++i)CHECK(links[i].join(hub.invite(),i==2));
    wait([&]{return links[0].ready()&&links[1].ready()&&links[2].ready();});
    for(int i=0;i<3;++i)
        CHECK(clients[i].join("127.0.0.1",links[i].localPort(),links[i].localKey(),Diver(i%3)));
    wait([&]{return host.roster()==15 && clients[0].connected() && clients[1].connected() && clients[2].connected();});
    const auto map=generateMap(24017);
    Sim sim(map,Diver::Rook);
    sim.setRoster(host.roster(),0,host.party(),host.alternates());
    std::array<int,3> received{};
    const auto started=Clock::now();
    for(int frame=0;frame<360;++frame){
        pump();
        std::array<Input,MaxPlayers> input{};
        input[0].attack=true;
        for(int i=0;i<3;++i){
            auto& client=clients[i];
            CHECK(client.connected() && client.slot()>0);
            Input cmd{};cmd.attack=true;cmd.aim=float(i);
            client.submit(cmd);
            input[client.slot()]=host.input(client.slot());
            State frameState{};
            if(client.receive(frameState))++received[i];
        }
        sim.step(input);host.publish(sim.state);
        std::this_thread::sleep_until(started+std::chrono::microseconds((frame+1)*16667));
    }
    std::printf("One invite, %u direct, %u relayed. Snapshots %d/%d/%d, %u host send drops.\n",
        hub.direct(),hub.relayed(),received[0],received[1],received[2],hub.drops());
    for(int i=0;i<3;++i)CHECK(received[i]>65 && clients[i].stats().rejected==0);
    CHECK(links[2].relayed()==1 && hub.direct()+hub.relayed()==3);
    CHECK(!host.stats().encodeFailures && host.stats().commandsReceived>650);
}
static void live(bool relayOnly) {
    Net host, guest;
    Internet a,b;
    CHECK(host.host(0,{},true));
    CHECK(a.host(host.port(),host.key(),relayOnly));
    auto start=Clock::now();
    auto wait=[&](auto ready) {
        auto until=Clock::now()+28s;
        while (!ready()) {
            a.poll();b.poll();host.poll();guest.poll();
            if(a.failed()||b.failed()||Clock::now()>until)
                throw std::runtime_error(std::string(a.status())+" / "+std::string(b.status())+" / "+std::string(guest.status()));
            std::this_thread::sleep_for(2ms);
        }
    };
    wait([&]{return !a.invite().empty();});
    CHECK(validInternetInvite(a.invite()));
    CHECK(b.join(a.invite(),relayOnly));
    wait([&]{return b.ready();});
    CHECK(b.localPort()!=0 && b.localKey()==host.key());
    CHECK(guest.join("127.0.0.1",b.localPort(),b.localKey(),Diver::Sable));
    wait([&]{return guest.connected() && host.roster()==3;});
    const auto joined=Clock::now();
    CHECK(guest.slot()==1 && host.party()[1]==Diver::Sable);
    auto map=generateMap(24009);
    Sim game(map,Diver::Vesper);
    game.setRoster(host.roster(),0,host.party(),host.alternates());
    game.setBots(2,false);
    State seen{};
    int packets=0;
    for(int n=0;n<270;++n) {
        a.poll();b.poll();host.poll();guest.poll();
        Input intent{};intent.attack=true;intent.move={1,0};
        guest.submit(intent);
        std::array<Input,MaxPlayers> commands{};
        commands[0].attack=true;
        commands[1]=host.input(1);
        game.step(commands);
        host.publish(game.state);
        if(guest.receive(seen))++packets;
        std::this_thread::sleep_until(joined+std::chrono::microseconds((n+1)*16667));
    }
    const auto hs=host.stats(),gs=guest.stats();
    std::printf("Join %lldms. Direct %u, relay %u, RTT %d ms, snapshots %d, tick %u, commands %llu, drops %u.\n",
        static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(joined-start).count()),
        b.direct(),b.relayed(),guest.ping(),packets,unsigned(seen.tick),
        static_cast<unsigned long long>(hs.commandsReceived),a.drops()+b.drops());
    CHECK(packets>35 && seen.tick>210 && hs.commandsReceived>100);
    CHECK(seen.bots && seen.players[1].active && seen.players[1].diver==Diver::Sable);
    CHECK(!hs.rejected && !gs.rejected && !hs.encodeFailures && !gs.encodeFailures);
    CHECK(a.received() && b.received());
    if(relayOnly)CHECK(!b.direct() && b.relayed() && !a.direct() && a.relayed());
    guest.close();b.close();a.close();host.close();
    CHECK(!a.active() && a.invite().empty());
}
int main(int argc,char** argv) {
    try {
        offline();
        if(argc==2) {
            const std::string_view arg=argv[1];
            if(arg=="--party"){party();return 0;}
            CHECK(arg=="--live" || arg=="--relay");
            live(arg=="--relay");
        }
        return 0;
    }catch(const std::exception& e){ std::fprintf(stderr,"%s\n",e.what());return 1; }
}
