#include "srf/adventure.hpp"
#include <winsock2.h>
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>

namespace srf::adventure {
namespace {
// Windows LAN peers use the same little-endian, fixed-width protocol. A fresh
// random cookie separates reconnects. Do not accept arbitrary internet senders.
constexpr unsigned protocol=0x33585441; // ATX3 adds sprint destinations.
// Quantized world-space contacts fit a full local traffic view in one UDP datagram.
// Clients send only the driver header and cannot author the environment.
struct Motor {
    int x,z;
    std::int16_t y,fx,fz,slope;
    std::uint16_t paint;
    std::uint8_t type,speed;
    unsigned id;
};
struct Packet {
    unsigned version=protocol,cookie{},sequence{},seat{},serial{},destination{},age{},leaving{};
    std::array<DriverState,Party::slots> drivers{};
    unsigned tick{},count{};
    int funnel_x{},funnel_z{};
    std::array<Motor,40> cars{};
};
constexpr int header_bytes=offsetof(Packet,tick);
static_assert(sizeof(Packet)<=1200 && header_bytes==208);
void sample_world(Packet& p,const SharedWorld& world,Point eye){
    p.tick=world.tick;p.funnel_x=int(world.front.center.x);p.funnel_z=int(world.front.center.z);
    p.count=0;
    const auto fixed=[](double v){return std::int16_t(std::lround(std::clamp(v,-1.,1.)*32767.));};
    // When groups converge, a distant vehicle must never displace a near contact.
    std::array<double,std::tuple_size_v<decltype(p.cars)>> ranges{};
    for(const auto& car:world.traffic.cars()){
        const double range=distance(car.p,eye);
        if(range>50000)continue;
        auto slot=p.count;
        if(slot==p.cars.size()){
            slot=unsigned(std::ranges::max_element(ranges)-ranges.begin());
            if(range>=ranges[slot])continue;
        }else ++p.count;
        ranges[slot]=range;
        p.cars[slot]={int(std::round(car.p.x)),int(std::round(car.p.z)),std::int16_t(std::round(car.y)),
            fixed(car.forward.x),fixed(car.forward.z),fixed(car.slope),std::uint16_t(car.paint),
            std::uint8_t(car.type),std::uint8_t(std::clamp(car.speed,0.,255.)),car.id};
    }
}
bool valid_world(const Packet& p){
    if(p.count>p.cars.size() || std::abs(double(p.funnel_x))>3000000 || std::abs(double(p.funnel_z))>3000000)return false;
    for(unsigned i=0;i<p.count;++i){
        const auto& c=p.cars[i];
        if(c.type>unsigned(RoadVehicle::bus) || !c.id || std::abs(double(c.x))>3000000 || std::abs(double(c.z))>3000000)return false;
    }
    return true;
}
bool local(unsigned ip){
    const auto a=ntohl(ip);
    return (a>>24)==127 || (a>>24)==10 || (a>>20)==0xac1 || (a>>16)==0xc0a8 || (a>>16)==0xa9fe;
}
bool same(sockaddr_in a,sockaddr_in b){
    return a.sin_addr.s_addr==b.sin_addr.s_addr && a.sin_port==b.sin_port;
}
bool valid(const DriverState& d){
    return d.x>=-1600000 && d.x<=1600000 && d.z>=-650000 && d.z<=2100000 &&
        d.y>=-60000 && d.y<=32000 && d.yaw>=0 && d.yaw<=65535 &&
        d.model>=0 && d.model<int(item_count) && d.model!=boost_kit && d.model!=endurance &&
        d.level>=0 && d.level<=8 && d.progress>=0 && d.progress<=10000000 &&
        d.bridge>=0 && d.bridge<int(21*hz) && d.finished>=0 && d.finished<int(Party::first_arena) &&
        d.event>=0 && d.event<int(Party::first_arena+4);
}
bool valid_destination(unsigned id){
    return (id>=ferry && id<=last_event_site) || (id>=site_count && id<Party::first_arena+4);
}
}
struct Party::Link {
    SOCKET socket=INVALID_SOCKET;
    struct Peer {sockaddr_in address{};unsigned cookie{},sequence{};ULONGLONG seen{};};
    std::array<Peer,slots> peers{};
    bool host{};
    unsigned slot{},sequence{},serial{},destination{};
    ULONGLONG started{},next_send{},received{};
    unsigned last_tick{};
    std::vector<Motorist> incoming;
    ~Link(){if(socket!=INVALID_SOCKET)closesocket(socket);WSACleanup();}
    void send(const Peer& peer,Packet p) const {
        p.cookie=peer.cookie;
        sendto(socket,reinterpret_cast<const char*>(&p),host?int(sizeof(p)):header_bytes,0,
               reinterpret_cast<const sockaddr*>(&peer.address),sizeof(peer.address));
    }
};
Party::Party()=default;
Party::~Party(){leave();}
bool Party::leader()const{return link && link->host;}
unsigned Party::seat()const{return link?link->slot:0;}
unsigned Party::size()const{
    return unsigned(std::ranges::count_if(drivers,[](const auto& d){return d.level!=0;}));
}
bool Party::open(bool host,bool loopback,unsigned service){
    leave();
    WSADATA data{};
    if(WSAStartup(MAKEWORD(2,2),&data))return false;
    auto l=std::make_unique<Link>();
    l->host=host;
    l->socket=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    u_long nonblocking=1;
    if(l->socket==INVALID_SOCKET || ioctlsocket(l->socket,FIONBIO,&nonblocking))return false;
    sockaddr_in addr{};
    addr.sin_family=AF_INET;addr.sin_port=htons(static_cast<u_short>(service));
    addr.sin_addr.s_addr=htonl(loopback?INADDR_LOOPBACK:INADDR_ANY);
    if(host){
        if(bind(l->socket,reinterpret_cast<sockaddr*>(&addr),sizeof(addr)))return false;
    }else{
        auto& server=l->peers[0];
        if(BCryptGenRandom(nullptr,reinterpret_cast<PUCHAR>(&server.cookie),sizeof(unsigned),BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)return false;
        server.cookie|=1;server.seen=GetTickCount64();
        if(!loopback){
            BOOL yes=TRUE;
            if(setsockopt(l->socket,SOL_SOCKET,SO_BROADCAST,reinterpret_cast<char*>(&yes),sizeof(yes)))return false;
            addr.sin_addr.s_addr=INADDR_BROADCAST;
        }
        server.address=addr;
    }
    link=std::move(l);return true;
}
void Party::leave(){
    if(!link)return;
    Packet bye{};bye.leaving=1;bye.sequence=++link->sequence;
    if(leader()){
        for(unsigned i=1;i<slots;++i)if(link->peers[i].cookie){bye.seat=i;link->send(link->peers[i],bye);}
    }else if(seat())link->send(link->peers[0],bye);
    link.reset();drivers={};
}
bool Party::start(unsigned dest){
    if(!leader() || (dest && !valid_destination(dest)))return false;
    if(dest)for(const auto& d:drivers)if(d.level){
        if(d.event)return false;
        if(dest<site_count && !(d.challenges&(1<<(dest-ferry))))return false;
        if(dest>=site_count && dest<first_arena && unsigned(d.level)<1+(dest-site_count)/3)return false;
    }
    ++link->serial;link->destination=dest;link->started=GetTickCount64();link->next_send=0;
    return true;
}
double Party::traffic_alpha() const{
    return link?std::min(1.,double(GetTickCount64()-link->received)*hz/1000.):1.;
}
std::optional<Party::Command> Party::update(DriverState self,SharedWorld* world){
    if(!link)return {};
    auto& l=*link;
    const auto now=GetTickCount64();
    std::optional<Command> command;
    if(leader())drivers[0]=self;
    for(unsigned n=0;n<32;++n){
        Packet p{};sockaddr_in from{};int len=sizeof(from);
        const int bytes=recvfrom(l.socket,reinterpret_cast<char*>(&p),sizeof(p),0,reinterpret_cast<sockaddr*>(&from),&len);
        if(bytes==SOCKET_ERROR)break;
        if(bytes!=(l.host?header_bytes:int(sizeof(p))) || !local(from.sin_addr.s_addr) || p.version!=protocol || !p.cookie)continue;
        if(leader()){
            if(!valid(p.drivers[0]) || (!p.leaving && !p.drivers[0].level))continue;
            unsigned i=1;
            for(;i<slots;++i)if(same(l.peers[i].address,from) && p.cookie==l.peers[i].cookie)break;
            if(i==slots){
                if(p.leaving || self.event || (l.destination && now-l.started<6000))continue;
                for(i=1;i<slots && l.peers[i].cookie;++i){}
                if(i==slots)continue;
                l.peers[i]={from,p.cookie};l.next_send=0;
            }
            auto& peer=l.peers[i];
            if(p.sequence<=peer.sequence)continue;
            if(p.leaving){peer={};drivers[i]={};continue;}
            peer.seen=now;peer.sequence=p.sequence;
            drivers[i]=p.drivers[0];
        }else{
            auto& server=l.peers[0];
            if(server.cookie!=p.cookie || p.sequence<=server.sequence || !p.seat || p.seat>=slots ||
               (l.slot && (l.slot!=p.seat || !same(server.address,from))))continue;
            if(p.leaving){leave();return {};}
            if(!p.drivers[0].level || !std::ranges::all_of(p.drivers,valid) || !valid_world(p) ||
               (p.destination && !valid_destination(p.destination)))continue;
            server.address=from;server.seen=now;server.sequence=p.sequence;
            drivers=p.drivers;l.slot=p.seat;
            if(world && (!l.received || l.last_tick!=p.tick)){
                world->tick=l.last_tick=p.tick;l.received=now;
                // All intensities and wind use the same phase. Only the funnel position depends on the host.
                world->front.advance(p.tick,{},0);
                world->front.center={double(p.funnel_x),double(p.funnel_z)};
                auto& cars=world->traffic.cars_;
                l.incoming.clear();
                for(unsigned i=0;i<p.count;++i){
                    const auto& m=p.cars[i];
                    Motorist car{};car.id=m.id;car.type=RoadVehicle(m.type);car.paint=m.paint;car.speed=m.speed;
                    car.p={double(m.x),double(m.z)};car.y=m.y;car.slope=m.slope/32767.;
                    car.forward={m.fx/32767.,m.fz/32767.};
                    const auto old=std::ranges::find(cars,m.id,&Motorist::id);
                    car.previous=old!=cars.end()?old->p:car.p;
                    car.previous_y=old!=cars.end()?old->y:car.y;
                    l.incoming.push_back(car);
                }
                cars.swap(l.incoming);
            }
            if(l.serial!=p.serial){
                l.serial=p.serial;l.destination=p.destination;
                if(!p.destination || p.age<5000)command=Command{p.destination,p.age};
            }
        }
    }
    const auto timeout=l.destination>=first_arena?300000u:15000u;
    if(leader()){
        for(unsigned i=1;i<slots;++i)if(l.peers[i].cookie && now-l.peers[i].seen>timeout){
            l.peers[i]={};drivers[i]={};
        }
    }else if(now-l.peers[0].seen>timeout){leave();return {};}
    if(now>=l.next_send){
        Packet p{};p.sequence=++l.sequence;
        if(leader()){
            p.drivers=drivers;p.serial=l.serial;p.destination=l.destination;
            p.age=unsigned(std::min<ULONGLONG>(now-l.started,60000));
            for(unsigned i=1;i<slots;++i)if(l.peers[i].cookie){
                if(world)sample_world(p,*world,drivers[i].pose().p);
                p.seat=i;l.send(l.peers[i],p);
            }
        }else{
            p.drivers[0]=self;l.send(l.peers[0],p);
        }
        l.next_send=now+(!l.host && !l.slot?500:50);
    }
    return command;
}
}
