// Optional hidden desktop check. Run motherland_flow with --mute --out
// <empty directory> --log <test file> and MOTHERLAND_RECOVERY_FLOW=1.
#ifdef _WIN32
// Keep WinSock's windows.h out of raylib's drawing and window API.
#define NOGDI
#define NOUSER
#endif
#include <enet/enet.h>
#ifdef _WIN32
#undef NOUSER
#undef NOGDI
#endif
#include <cstdlib>
#include <thread>

static bool recoveryFlowRequested() {
#ifdef _MSC_VER
    std::size_t size=0;
    return getenv_s(&size,nullptr,0,"MOTHERLAND_RECOVERY_FLOW")==0 && size>1;
#else
    const auto* flag=std::getenv("MOTHERLAND_RECOVERY_FLOW");
    return flag && *flag;
#endif
}

namespace {
// Every endpoint binds to loopback. Only packets between this guest and
// this dedicated run cross the relay. A reconnect changes the client port.
struct RecoveryHop {
    ENetSocket socket{ENET_SOCKET_NULL};
    ENetAddress local{},server{},client{};
    bool blocked{};
    unsigned discarded{};

    explicit RecoveryHop(std::uint16_t port) {
        socket=enet_socket_create(ENET_SOCKET_TYPE_DATAGRAM);
        if(socket==ENET_SOCKET_NULL)throw std::runtime_error("Recovery socket");
        if(enet_address_set_host_ip(&local,"127.0.0.1") ||
           enet_socket_bind(socket,&local) || enet_socket_get_address(socket,&local) ||
           enet_socket_set_option(socket,ENET_SOCKOPT_NONBLOCK,1)) {
            enet_socket_destroy(socket);
            throw std::runtime_error("Recovery bind");
        }
        server=local;
        server.port=port;
    }
    ~RecoveryHop(){enet_socket_destroy(socket);}
    RecoveryHop(const RecoveryHop&)=delete;
    RecoveryHop& operator=(const RecoveryHop&)=delete;
    void pump() {
        std::array<char,2048> bytes{};
        for(int i=0;i<128;++i) {
            ENetAddress from{};
            ENetBuffer packet{};
            packet.data=bytes.data();
            packet.dataLength=bytes.size();
            const int n=enet_socket_receive(socket,&from,&packet,1);
            if(n<0)throw std::runtime_error("Recovery receive");
            if(!n)return;
            if(from.host!=local.host)throw std::runtime_error("Unexpected relay sender");
            if(blocked){++discarded;continue;}
            const bool upstream=from.port!=server.port;
            if(upstream)client=from;
            if(!client.port)continue;
            packet.dataLength=static_cast<std::size_t>(n);
            if(enet_socket_send(socket,upstream?&server:&client,&packet,1)!=n)
                throw std::runtime_error("Recovery forward");
        }
    }
};
}

static void recoveryFlow(Options& opts) {
    using namespace std::chrono_literals;
    using Clock=runtime::Clock;
    Net host;
    check(host.host(0,{},true,true),"dedicated recovery server on loopback");
    RecoveryHop hop(host.port());
    auto now=Clock::now();
    const Map map=generateMap(24017);
    DedicatedRun run(host,map,now,Difficulty::Story);
    opts.menu=true; // Do not process a command-line invite on construction.
    auto desktop=std::make_unique<Session>(opts,false);
    auto& s=*desktop;
    const auto frame=[&]{keyboardFrame(s);};
    const auto tap=[&]{event(2,KEY_ENTER);frame();event(1,KEY_ENTER);frame();};
    // No profile I/O. Exercise the Session's actual ticket receipt and
    // career in memory on each snapshot, including repeated final frames.
    const auto collect=[&] {
        return s.ready && s.guestRewards.collect(s.authority,s.slot,s.career);
    };
    const auto tick=[&] {
        hop.pump();
        host.poll();
        now+=16667us;
        if(run.tick(now)!=DedicatedRun::Status::Running)
            throw std::runtime_error("Dedicated recovery server closed early");
        hop.pump();
        s.network();
        collect();
    };
    const auto await=[&](auto condition) {
        const auto until=Clock::now()+4s;
        while(!condition() && Clock::now()<until){tick();std::this_thread::sleep_for(1ms);}
        return condition();
    };
    constexpr auto diver=Diver::Vesper;
    constexpr unsigned prior=500;
    check(!s.useProfile && s.career.record(diver,prior,1,false),"enable a mixed loadout in memory only");
    UiCommand join{};
    join.action=UiAction::Join;
    join.diver=diver;
    join.alternate=true;
    join.tune=1;
    join.address="127.0.0.1";
    join.port=hop.local.port;
    join.key=host.key();
    check(s.apply(join) && await([&]{return s.ready;}),"desktop receives its first snapshot");
    const auto sameSeat=[&] {
        const auto& p=s.authority.players[0];
        return s.slot==0 && s.net.slot()==0 && host.roster()==1 && p.active &&
               p.diver==diver && p.alternate && p.tune==1 && s.net.dedicated();
    };
    check(sameSeat() && !s.net.resumed(),"first admission holds the requested loadout");
    const auto epoch=s.epoch;
    event(7,16,16);
    frame();
    // One ordinary pilot command per three server ticks. Pace below the
    // real packet budget including reliable duplicates of action presses.
    const auto play=[&](auto done) {
        for(int n=0;n<3000 && !run.ended() && !done();++n) {
            const auto next=Clock::now()+8ms;
            s.net.submit(autopilot(s.authority,s.map,s.slot));
            for(int i=0;i<3;++i)tick();
            if(!s.net.connected() || host.stats().throttled)
                throw std::runtime_error("Unexpected transport interruption during gameplay");
            std::this_thread::sleep_until(next);
        }
    };
    play([&]{return s.authority.room==1 && s.authority.phase==RunPhase::Combat;});
    frame();
    const auto first=s.authority.players[0];
    check(!run.ended() && first.boons && first.renown && s.guestRewards.credited()==first.renown,
          "earn and equip an imprint before losing the link");

    // Run ENet's own timeout path on both ends, with the authority
    // detecting loss first. Only ENet's process-local clock advances.
    const auto timeout=[&](auto pending,auto poll) {
        const auto before=hop.discarded;
        for(int i=0;i<100 && pending();++i) {
            enet_time_set(enet_time_get()+500);
            poll();
            hop.pump();
        }
        check(!pending() && hop.discarded>before,"blocked transport times out");
    };
    const auto lose=[&] {
        hop.blocked=true;
        timeout([&]{return host.roster()!=0;},[&]{host.poll();});
        check(host.awaitingResume(),"host reserves the lost seat");
        timeout([&]{return s.net.connected();},[&]{s.network();});
        tick();
        check(!run.state().players[0].active,"server observed the empty roster");
    };
    lose();
    check(s.returning && s.net.joining() && !s.ready && !s.remoteResults,
          "midgame loss starts an automatic ticketed return");
    frame();
    hop.blocked=false;
    check(await([&]{return s.ready && !s.returning;}),"automatic return reaches play");
    const auto& restored=s.authority.players[0];
    check(sameSeat() && s.epoch==epoch && s.net.resumed() && restored.boons==first.boons &&
          restored.renown==first.renown && s.career.earned(diver)==prior+first.renown,
          "automatic return keeps the diver, imprint and receipt");
    play([&]{return run.ended();});
    check(run.ended() && run.state().phase==RunPhase::Victory &&
          await([&]{return s.authority.phase==RunPhase::Victory;}),"sole guest earns a real victory");
    const auto paid=s.authority.players[0];
    const auto finalTick=s.authority.tick;
    const auto once=[&] {
        return !collect() && paid.renown>first.renown && s.authority.players[0].renown==paid.renown &&
               s.guestRewards.credited()==paid.renown &&
               s.career.earned(diver)==prior+paid.renown && s.career.clears(diver)==1;
    };
    const auto reveal=[&] {
        // A recovered snapshot already contains Victory before the
        // presentation samples it. Start the finale before testing its hold.
        frame();
        for(int i=0;i<90 && (s.shown.phase!=RunPhase::Victory || s.finale.hidden());++i)
            s.advance(TickDt,true);
        frame();
    };
    reveal();
    check(once(),"one victory credit before disconnection");
    const auto readable=[&] {
        return s.ready && s.active && s.ui.screen==UiScreen::Playing && !s.finale.hidden() &&
               s.shown.phase==RunPhase::Victory && s.authority.tick==finalTick &&
               s.shown.players[0].renown==paid.renown && once();
    };
    lose();
    frame();
    check(readable() && s.remoteResults && !s.returning && s.uiData(s.shown).canRejoin,
          "the dropped victory remains readable and offers Rejoin Party");
    WaitTime(.5);
    tap();
    check(readable() && s.remoteResults && s.uiData(s.shown).rejoining && s.net.joining(),
          "Enter starts Rejoin Party with the scorecard still visible");
    WaitTime(.5); // Outlast the confirmation guard while the reply is blocked.
    tap();
    check(readable() && s.uiData(s.shown).rejoining && s.net.joining(),
          "a second Enter on Rejoining cannot activate Main Menu");
    timeout([&]{return s.net.joining();},[&]{s.network();});
    frame();
    check(readable() && !s.returning && s.remoteResults && s.uiData(s.shown).canRejoin,
          "a failed return leaves the original scorecard available for retry");
    WaitTime(.5);
    hop.blocked=false;
    tap();
    check(s.returning && await([&]{return s.ready && !s.remoteResults && !s.returning;}),
          "a second Rejoin Party restores the live session");
    reveal();
    check(readable() && sameSeat() && s.net.resumed() && s.epoch==epoch &&
          s.authority.players[0].boons==paid.boons && !s.uiData(s.shown).serverClosed,
          "the recovered victory is unchanged and paid once");
    now+=600ms;
    WaitTime(.5);
    tap();
    check(await([&]{return s.authority.depth==2;}) && s.epoch!=epoch && sameSeat() &&
          !run.started() && !s.authority.tick && s.authority.players[0].boons==paid.boons && once(),
          "Push Deeper crosses with the earned kit and no second credit");
    check(!s.lost && !s.useProfile && !errors && !host.stats().throttled && !host.stats().rejected &&
          !host.stats().encodeFailures,"no renderer errors, profile writes or rejected traffic");
    std::cout<<checks<<" recovery checks, "<<s.frame<<" desktop frames\n";
}
