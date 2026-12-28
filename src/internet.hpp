#pragma once
#include "internet_invite.hpp"
#include <cstdint>
#include <array>
#include <chrono>
#include <utility>

namespace ml {
namespace link {
struct Handle;
struct Info {
    std::uint32_t phase{}, port{}, direct{}, relayed{}, drops{}, received{};
    std::array<char,InternetTokenLength> token{};
    std::array<char,8> key{};
};
static_assert(sizeof(Info)==108);
#ifdef ML_INTERNET
extern "C" {
Handle* ml_link_start(std::uint16_t, const char*, std::size_t, std::uint8_t, std::uint16_t);
void ml_link_poll(const Handle*, Info*);
void ml_link_repin(const Handle*);
void ml_link_stop(Handle*);
}
#endif
} // namespace link

// Session owns this object across map changes and ENet retries. C++ never
// calls the simulation from a networking thread. No process-wide service.
class Internet final {
public:
    Internet() = default;
    Internet(const Internet&) = delete;
    Internet& operator=(const Internet&) = delete;
    ~Internet() { close(); }

    bool host(std::uint16_t loopbackPort, std::string_view gameKey, bool relayOnly=false) {
        if (!loopbackPort || gameKey.size()!=8) return false;
        return begin(loopbackPort,gameKey,relayOnly);
    }
    bool join(std::string_view invite, bool relayOnly=false) {
        if (!validInternetInvite(invite)) return false;
        return begin(0,trimInternetInvite(invite).substr(InternetPrefix.size()),relayOnly);
    }
    void close() {
        if(accepted){
            lastRoute=route;
            lastPort=localPort();
            expires=Clock::now()+std::chrono::seconds(60);
        }
        accepted=false;
        route.clear();
#ifdef ML_INTERNET
        if (handle) link::ml_link_stop(std::exchange(handle,nullptr));
#endif
        info={}; hosting=false; code.clear();
    }
    void admitted() { if(active() && !hosting && localPort()) accepted=true; }
    void poll() {
#ifdef ML_INTERNET
        if (!handle) return;
        const auto before=info.token;
        link::ml_link_poll(handle,&info);
        if (hosting && info.token!=before) {
            code.clear();
            if (info.token.front()!=0) {
                code.assign(InternetPrefix);
                code.append(info.token.data(),info.token.size());
            }
        }
#endif
    }
    void repin() {
#ifdef ML_INTERNET
        if (handle && !hosting) link::ml_link_repin(handle);
#endif
    }
    bool active() const { return handle!=nullptr; }
    bool ready() const { return info.phase==2; }
    bool failed() const { return info.phase>=10; }
    bool recovering() const { return info.phase==3; }
    std::uint16_t localPort() const { return std::uint16_t(info.port); }
    std::string_view localKey() const { return {info.key.data(),info.key.size()}; }
    std::string_view invite() const { return ready()?std::string_view(code):std::string_view{}; }
    unsigned direct() const { return info.direct; }
    unsigned relayed() const { return info.relayed; }
    unsigned received() const { return info.received; }
    unsigned drops() const { return info.drops; }
    std::string_view status() const {
        switch(info.phase) {
        case 1: return hosting?"Preparing your invite...":"Contacting host...";
        case 2:
            if (info.direct && info.relayed) return "Direct and relayed connections";
            if (info.direct) return "Direct connection";
            if (info.relayed) return "Encrypted relay";
            return hosting?"Invite ready":"Connecting to host...";
        case 3: return "Restoring connection...";
        case 10: return "Invite service unavailable. Check your connection and retry.";
        case 11: return "Host unreachable. Ask for a fresh invite.";
        case 12: return "Invite rejected. Copy a new invite from the host.";
        case 13: return "Internet play unavailable. Check your connection.";
        case 14: return "Internet connection lost.";
        case 15: return "Party full. Ask the host for a seat.";
        default: return {};
        }
    }
private:
    bool begin(std::uint16_t port, std::string_view secret, bool relayOnly) {
        close();
#ifdef ML_INTERNET
        // Match only the public endpoint portion, never retain the invite
        // secret. ENet independently validates its key and return ticket.
        if(!port) route=secret.substr(0,42);
        const auto previous=!port && route==lastRoute && Clock::now()<expires?lastPort:std::uint16_t{};
        handle=link::ml_link_start(port,secret.data(),secret.size(),static_cast<std::uint8_t>(relayOnly),previous);
#else
        (void)secret; (void)relayOnly;
#endif
        hosting=port!=0;
        info.phase=handle?1:(hosting?13:12);
        return active();
    }
    link::Handle* handle{};
    link::Info info{};
    bool hosting{};
    std::string code;
    using Clock=std::chrono::steady_clock;
    Clock::time_point expires{};
    bool accepted{};
    std::uint16_t lastPort{};
    std::string lastRoute,route;
};
} // namespace ml
