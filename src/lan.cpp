#include "lan.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#elif defined(__APPLE__) || defined(__linux__)
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#endif

namespace ml {
std::string localIPv4(){
    // Only enumerate this machine's own interfaces. Never probe a remote
    // service or change a mapping to guess an internet-facing endpoint.
    std::string best;
#if defined(_WIN32) || defined(__APPLE__) || defined(__linux__)
    int high=-1;
    auto consider=[&](const sockaddr* addr,int priority){
        if(!addr || addr->sa_family!=AF_INET)return;
        const auto& a=reinterpret_cast<const sockaddr_in*>(addr)->sin_addr;
        const auto ip=ntohl(a.s_addr);
        const bool privateNet=(ip>>24)==10 || (ip>>20)==0xac1 || (ip>>16)==0xc0a8;
        const bool sharedNet=(ip>>22)==0x191;
        if(!privateNet&&!sharedNet)return;
        priority+=privateNet?3:1;
        if(priority<=high)return;
        char buf[INET_ADDRSTRLEN]{};
        if(inet_ntop(AF_INET,&a,buf,sizeof(buf))){high=priority;best=buf;}
    };
#ifdef _WIN32
    ULONG length=16*1024;
    std::vector<unsigned char> data(length);
    const ULONG flags=GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER|GAA_FLAG_INCLUDE_GATEWAYS;
    for(int attempt=0;attempt!=3;++attempt){
        auto adapters=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(data.data());
        auto rc=GetAdaptersAddresses(AF_INET,flags,nullptr,adapters,&length);
        if(rc==ERROR_BUFFER_OVERFLOW && length<=4u*1024u*1024u){data.resize(length);continue;}
        if(rc!=NO_ERROR)return {};
        for(auto* p=adapters;p;p=p->Next){
            if(p->OperStatus!=IfOperStatusUp || p->IfType==IF_TYPE_SOFTWARE_LOOPBACK)continue;
            int score=(p->FirstGatewayAddress?8:0)+
                (p->IfType==IF_TYPE_ETHERNET_CSMACD || p->IfType==IF_TYPE_IEEE80211?2:0);
            for(auto* u=p->FirstUnicastAddress;u;u=u->Next)
                if(u->DadState==IpDadStatePreferred)consider(u->Address.lpSockaddr,score);
        }
        break;
    }
#else
    ifaddrs* addresses{};
    if(getifaddrs(&addresses)!=0)return {};
    std::unique_ptr<ifaddrs,decltype(&freeifaddrs)> cleanup(addresses,freeifaddrs);
    for(auto* p=addresses;p;p=p->ifa_next){
        if(!(p->ifa_flags&IFF_UP) || (p->ifa_flags&IFF_LOOPBACK))continue;
        std::string name=p->ifa_name?p->ifa_name:"";
        int score=(name.starts_with("en")||name.starts_with("eth")||name.starts_with("wl"))?7:0;
        if(p->ifa_flags&IFF_RUNNING)score+=2;
        consider(p->ifa_addr,score);
    }
#endif
#endif
    return best;
}
}
