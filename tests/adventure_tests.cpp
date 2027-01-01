#include "adventure_bank_drives.hpp"
#include "srf/driving_input.hpp"
#include <cmath>
#include <algorithm>
#include <iostream>
#include <fstream>
#include <queue>
#include <numeric>
#include <limits>
#include <windows.h>

namespace {
using namespace srf::adventure;
void check(bool value,const char* why){if(!value)throw std::runtime_error(why);}
unsigned open_loopback(Party& host){
    // Skip ports already bound by another test or reserved by Windows.
    for(unsigned i=0;i<8;++i){
        const unsigned port=30000+(GetCurrentProcessId()+i*997)%16000;
        if(host.open(true,true,port))return port;
    }
    throw std::runtime_error("could not bind a LAN test port");
}
// Follow connected segment endpoints, including the public sections of each circuit.
std::vector<Point> path_between(const Island& island,Point from,Point to){
    std::map<std::pair<long,long>,unsigned> keys;
    std::vector<Point> points;
    std::vector<std::vector<std::pair<unsigned,double>>> graph;
    const auto index=[&](Point p){
        auto [it,inserted]=keys.try_emplace({std::lround(p.x),std::lround(p.z)},unsigned(points.size()));
        if(inserted){points.push_back(p);graph.emplace_back();}
        return it->second;
    };
    for(const auto& road:island.roads){
        const auto a=index(road.a),b=index(road.b);
        const auto length=distance(road.a,road.b);
        graph[a].emplace_back(b,length);graph[b].emplace_back(a,length);
    }
    const auto nearest=[&](Point p){return unsigned(std::ranges::min_element(points,{},[&](Point q){return distance(p,q);})-points.begin());};
    const auto a=nearest(from),b=nearest(to);
    check(distance(points[a],from)<1 && distance(points[b],to)<1,"road does not reach destination");
    std::vector<double> cost(points.size(),std::numeric_limits<double>::infinity());
    std::vector<unsigned> parent(points.size());
    using Entry=std::pair<double,unsigned>;
    std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> queue;
    cost[a]=0;queue.emplace(0,a);
    while(!queue.empty()){
        const auto [d,id]=queue.top();queue.pop();
        if(id==b)break;
        if(d>cost[id])continue;
        for(auto [next,length]:graph[id])if(d+length<cost[next]){
            cost[next]=d+length;parent[next]=id;queue.emplace(cost[next],next);
        }
    }
    check(std::isfinite(cost[b]),"isolated regional road");
    std::vector<Point> route{points[b]};
    for(auto at=b;at!=a;){at=parent[at];route.push_back(points[at]);}
    std::ranges::reverse(route);return route;
}
unsigned tour(const Island& island,Drive& drive,const std::vector<Point>& route,Session* session=nullptr) {
    constexpr double rad=6.283185307179586/65536;
    const Point first=route[1]-route.front();
    drive.spawn(route.front(),std::uint16_t(int(-std::atan2(first.x,first.z)/rad)));
    unsigned tick=0;
    Point previous=route.front();
    for(std::size_t n=0;n<route.size();++n) {
        const auto goal=route[n];
        const auto incoming=goal-previous,outgoing=n+1<route.size()?route[n+1]-goal:incoming;
        const bool corner=incoming.x*outgoing.x+incoming.z*outgoing.z < .88*distance(previous,goal)*std::hypot(outgoing.x,outgoing.z);
        unsigned leg=0;
        while(distance(drive.position(),goal)>(session && (session->sprint || session->pursuit) && n+1==route.size()?220.:1000.)) {
            // If the turn already put us at the next waypoint, don't double back.
            if(corner && n+1<route.size() && distance(drive.position(),route[n+1])<1000.)break;
            const auto v=goal-drive.position();
            const auto leg_direction=goal-previous;
            if(distance(drive.position(),goal)<5000 && v.x*leg_direction.x+v.z*leg_direction.z<0)break;
            const double len=std::hypot(incoming.x,incoming.z);
            const auto offset=drive.position()-previous;
            // Line up with a side exit before reaching the wall opposite it.
            const double ahead=len?(offset.x*incoming.x+offset.z*incoming.z)/len+
                (corner && n+1<route.size() && island.venue_at(goal) && distance(goal,route[n+1])>5500.?3700.:1800.):0.;
            auto target=len?previous+incoming*std::clamp(ahead/len,0.,1.):goal;
            if(n+1<route.size() && ahead>len){
                const auto next=distance(goal,route[n+1]);
                if(next>0.)target=goal+outgoing*std::min(1.,(ahead-len)/next);
            }
            const auto aim=target-drive.position();
            const double yaw=drive.vehicle().body.word(0x24)*rad;
            const double error=std::remainder(std::atan2(aim.x,aim.z)+yaw,6.283185307179586);
            const auto speed=std::abs(std::int16_t(drive.vehicle().body.word(0x4a)));
            const bool approaching_finish=distance(goal,route.back())<1 && distance(drive.position(),goal)<12000;
            // Slow down for the tighter original circuits before leaving the access road.
            const bool circuit=island.venue_at(drive.position(),7000)!=nullptr;
            const int desired=circuit?70:115;
            const bool brake=(corner && distance(drive.position(),goal)<6000 && speed>desired) || (std::abs(error)>.38 && speed>desired) || (approaching_finish && speed>95) || (!session && speed>(circuit?145:265));
            if(std::abs(drive.position().x)<680 && std::abs(drive.position().z-7120)>540 && std::abs(drive.position().z-7120)<4100 &&
               (drive.position().z-7120)*(goal.z-drive.position().z)<0 && drive.bridge_clock()>9*hz){
                drive.step(0x40);++tick;continue;
            }
            // Enhanced braking is stronger. Coast through the last few units of speed.
            drive.step(brake?(speed>desired+10?0x40:0):0x10,std::int16_t(std::clamp(error*95000.,-32767.,32767.)));
            if(session){
                session->tick(drive.position(),&drive);
                if(!session->active)return tick+1;
            }
            ++tick;
            if(++leg>hz*45 || drive.recovered){
                const auto p=drive.position();
                const auto* venue=island.venue_at(p,18000);
                std::cerr<<"venue "<<(venue?int(venue->index):-1)<<" clear "<<(venue?venue->clearance(p):0)<<" road "<<island.road_clearance(p)<<" ground "<<island.land_height(p)<<" prior "<<previous.x<<","<<previous.z<<"\n";
                std::cerr<<"route failure at "<<goal.x<<","<<goal.z<<" car "<<drive.position().x<<","<<drive.position().z<<" yaw "<<yaw<<" error "<<error<<" speed "<<speed<<" recovery "<<drive.recovered<<" leg "<<leg<<" height "<<std::int16_t(drive.vehicle().body.word(0x20))<<"\n";
                throw std::runtime_error("clean tour failed");
            }
        }
        previous=goal;
    }
    return tick;
}
void shoulders(const srf::Rom& rom,const Island& island) {
    Profile profile;
    Drive drive(rom,island,profile);
    for(Point anchor:std::array<Point,4>{{{188,790},{617,843},{349,390},{1062,265}}}){
        const auto p=from_atlas(anchor);
        const auto road=std::ranges::find_if(island.roads,[&](const auto& s){return distance(s.a,p)<1.;});
        check(road!=island.roads.end(),"missing roadside test location");
        const auto v=road->b-road->a;
        const auto normal=Point{-v.z,v.x}*(1./distance(road->a,road->b));
        const auto center=(road->a+road->b)*.5;
        const auto bank=road_bank(center,road->road);
        for(int sign:{-1,1}){
            const auto edge=center+normal*(sign*road->half_width(.5));
            double last=island.land_height(edge)-island.deck(edge,*road,1);
            for(int d=1;d<=450;++d){
                const auto q=edge+normal*(sign*d);
                const auto ground=island.land_height(q);
                const auto hit=island.surface(q,ground-100,1,true);
                const double fill=ground-hit.y;
                check(hit.dirt,"shoulder widened the racing surface");
                check(std::abs(fill-last)<1.5,"step between pavement, bank and terrain");
                if(d==60)check(fill>30.,"missing gravel shoulder");
                if(d>=bank.reach)check(std::abs(fill)<1.,"bank did not meet the terrain");
                last=fill;
            }
        }
        if(anchor.x==188){
            const auto across=normal*2500.;
            tour(island,drive,{center-across,center+across});
            tour(island,drive,{center+across,center-across});
        }
    }
    std::cout<<"Checked both banks on four roads and drove across both shoulders in both directions\n";
}
void properties(const srf::Rom& rom,const Island& island){
    Profile profile;
    const auto save=std::filesystem::temp_directory_path()/("homes-"+std::to_string(GetCurrentProcessId())+".sav");
    {
        std::ofstream v4(save);
        v4<<"ADVENTURE4\n250 3 1 1 1 3900\n0 0 0 0 ";
        for(unsigned i=0;i<circuit_count;++i)v4<<"0 ";
        v4<<"\n80 1\nEND\n";
    }
    profile=Profile::load(save);
    check(profile.home==0 && profile.garages==1 && profile.fleet==80 && profile.tank==1 && profile.credits==250,
          "fleet career did not inherit the starter house");
    check(!profile.set_home(1) && !profile.set_home(homes.size()) && profile.credits==250,"unaffordable home");
    {
        std::ofstream v5(save);
        v5<<"ADVENTURE5\n250 3 1 1 1 3900\n0 0 0 0 ";
        for(unsigned i=0;i<circuit_count;++i)v5<<"0 ";
        v5<<"\n80 1\n3 1\nEND\n";
    }
    const auto existing=Profile::load(save);
    check(existing.home==1 && existing.garages==3 && existing.fleet==80 && existing.tank==1 &&
          !existing.found && existing.credits==250,"garage career lost during collection migration");
    for(unsigned i=0;i<homes.size();++i){
        const auto& house=homes[i];
        check(!island.water(house.bay()) && home_at(house.bay())==i,"garage on water or wrong trigger");
        check(!home_at(house.exit),"garage menu reopens on exit");
        if(i)check(!island.route(harbor_start,house.exit).empty(),"home off the navigation graph");
        profile.credits=house.price;
        check(profile.set_home(i) && !profile.credits && profile.has_home(i),"garage debit");
        check(profile.set_home(0) && profile.set_home(i) && profile.credits==0,"charged twice for a house");
        profile.save(save);
        auto loaded=Profile::load(save);
        check(profile==loaded,"home lost on reload");
        Drive restart(rom,island,loaded);
        check(distance(restart.position(),house.exit)<1,"wrong garage on restart");
    }
    profile.garages=1;
    profile.save(save);
    bool invalid=false;
    try{Profile::load(save);}catch(const std::runtime_error&){invalid=true;}
    check(invalid,"unowned garage accepted as home");
    std::filesystem::remove(save);
}
void reversing(const srf::Rom& rom,const Island& island) {
    for(int car=0;car<3;++car){
        Profile p;p.owned=7;p.selected=car;
        Drive drive(rom,island,p);
        const auto start=island.sites[ferry];
        drive.spawn(start,0);
        for(unsigned i=0;i<hz;++i)drive.step(0);
        for(unsigned i=0;i<2*hz;++i)drive.step(0x40);
        check(drive.position().z<start.z-300,"stationary brake did not engage reverse");
        for(unsigned i=0;i<3*hz;++i)drive.step(0x10);
        check(std::int16_t(drive.vehicle().body.word(0x4a))>30,"gas did not exit reverse");
        const auto moving=drive.position();
        drive.step(0x40);
        check(drive.position().z>moving.z,"brake instantly reversed a moving car");
        for(unsigned i=0;i<5*hz;++i)drive.step(0x40);
        check(std::int16_t(drive.vehicle().body.word(0x4a))<-5,"held brake did not transition to reverse");
    }
}
void fleet(const srf::Rom& rom,const Island& island) {
    Profile p;
    p.credits=10000;
    check(!p.purchase(skimmer) && !p.purchase(switchback) && p.credits==10000,"locked dock charged the player");
    p.credits=0;
    p.finish_circuit(0,1200,1);
    check(p.level()==2 && p.credits==275,"win should fund the first watercraft");
    check(p.purchase(skimmer) && !p.purchase(skimmer) && p.credits==25,"watercraft debit");
    p.credits=10000;
    check(!p.purchase(tern) && !p.purchase(endurance) && !p.purchase(solar_tern),"early airport purchase");
    Drive drive(rom,island,p);
    check(!drive.switch_to(skimmer) && !drive.switch_to(tern),"inland or unowned selection");
    check(p.purchase(switchback) && !p.purchase(switchback),"Switchback ownership");
    for(const auto& shop:vendors){
        check(vendor_at(shop.bay)==&shop && !island.water(shop.bay),"vendor bay is inaccessible");
        check(island.road_clearance(shop.bay)<1,"dealer missing access road");
        if(distance(shop.bay,island.sites[garage])>1.)
            check(!island.route(island.sites[garage],shop.bay).empty(),"dealer missing GPS route");
        if(shop.type!=Dealer::docks)continue;
        drive.spawn(shop.bay,0);
        check(island.water(shop.launch()) && drive.switch_to(skimmer),"dock launch");
        const auto start=drive.position();
        for(unsigned i=0;i<12*hz;++i){
            drive.step(0x10);
            check(island.water(drive.position()),"watercraft crossed the bank");
        }
        check(distance(start,drive.position())>1000,"hull failed to move");
        const auto end=drive.position();
        check(drive.switch_to(switchback) && distance(end,drive.position())<1,"water swap moved the player");
        check(drive.switch_to(coupe) && !drive.craft() && !island.water(drive.position()),"dock return");
    }
    p.xp=1150;
    check(!p.purchase(endurance) && p.purchase(tern) && !p.purchase(solar_tern),"aircraft prerequisites");
    check(drive.switch_to(tern),"takeoff");
    for(unsigned i=1;i<45*hz;++i)drive.step(0x10);
    check(drive.switch_to(tern) && drive.craft()->remaining==1,"reselect refilled the tank");
    drive.step(0);
    check(!drive.craft() && drive.recovered && !island.water(drive.position()) &&
          island.road_clearance(drive.position())<1,"flight timeout missed the road");
    check(p.purchase(endurance) && p.purchase(endurance) && !p.purchase(endurance),"tank limits");
    check(drive.switch_to(tern) && drive.craft()->remaining==180*hz,"tank capacity");
    p.xp=3900;
    check(p.purchase(solar_tern) && drive.switch_to(solar_tern),"special aircraft");
    for(unsigned i=0;i<181*hz;++i)drive.step(2);
    check(drive.craft() && drive.craft()->item==solar_tern,"unlimited flight expired");
    check(p.purchase(four_wd) && drive.switch_to(four_wd) && !drive.craft(),"switch back to 4WD");
    const auto path=std::filesystem::temp_directory_path()/("fleet-"+std::to_string(GetCurrentProcessId())+".sav");
    p.save(path);
    check(Profile::load(path)==p,"fleet or balance lost on reload");
    auto invalid=p;
    invalid.tank=99;
    invalid.save(path);
    bool rejected=false;
    try{Profile::load(path);}catch(const std::runtime_error&){rejected=true;}
    check(rejected,"illegal flight tank in save");
    {
        std::ofstream old(path);
        old<<"ADVENTURE3\n980 3 1 1 65 3900\n0 0 0 0 ";
        for(unsigned i=0;i<circuit_count;++i)old<<"0 ";
        old<<"END\n";
    }
    const auto old=Profile::load(path);
    check(!old.fleet && !old.tank && old.credits==980 && old.selected==1 && old.bonus(boost_power)==25,"version 3 migration");
    std::filesystem::remove(path);
}
void air_rescue(const srf::Rom& rom,const Island& island){
    Session a{island},b{island};
    auto& p=a.profile;
    p.credits=5000;
    check(!p.purchase(helicopter),"early Airflap purchase");
    p.xp=1150;p.best[ferry_dash]=230;p.found=5;p.circuit_best[0]=325;
    const auto file=std::filesystem::temp_directory_path()/("dispatch-"+std::to_string(GetCurrentProcessId())+".sav");
    const auto backup=file.string()+".v7.bak";
    p.save(file);
    const Profile original=p;
    check(p.purchase(helicopter) && !p.purchase(helicopter) && p.credits==3900,"Airflap purchase");
    p.save(file);
    check(Profile::load(backup)==original && Profile::load(file)==p,"Airflap career migration");
    auto upgraded=p;
    upgraded.discovered|=(1<<terminal)|(1<<falls_view);
    upgraded.save(file);
    const auto v8=upgraded;
    upgraded.reward(train_dash,108);
    upgraded.reward(jet_dash,115);
    upgraded.save(file);
    const auto archive=file.string()+".v8.bak";
    check(Profile::load(archive)==v8 && Profile::load(file)==upgraded,"showdown career migration");
    std::filesystem::remove(archive);
    Drive lead(rom,island,p);
    check(lead.switch_to(helicopter) && lead.stopped(),"Airflap takeoff");
    const auto start=lead.position();
    const double height=lead.craft()->height;
    for(unsigned i=0;i<5*hz;++i)lead.step(2);
    check(distance(lead.position(),start)<1 && std::abs(lead.craft()->height-height)<1,"hover drift");
    lead.step(0x400);
    check(lead.craft()->height<height,"climb");
    lead.step(srf::drift_button);
    check(std::abs(lead.craft()->height-height)<1,"descent");
    Party host,guest;
    const auto fly=[&](Drive& d,Point goal){
        for(int i=0;i<10000;++i){
            const auto v=goal-d.position();
            const auto turn=std::remainder(std::atan2(v.x,v.z)+d.heading(),6.28318530718);
            const auto range=distance(goal,d.position());
            if(range<800 && d.stopped())return;
            const auto steer=std::int16_t(std::clamp(turn*8.,-1.,1.)*32767);
            const double speed=d.craft()->speed;
            d.step(std::abs(turn)<.1 && range>450+90*speed*speed/64?0x10:0,steer);
        }
        check(false,"Airflap missed approach");
    };
    for(unsigned i=0;i<rescue_count;++i)for(unsigned tier=0;tier<3;++tier){
        check(a.start_job(Party::first_job+i,lead,host) && a.dispatch->tier==tier,"solo dispatch tier");
        const auto job=*a.dispatch;
        check(island.water(job.pickup)==(job.job==Job::fire) && !island.water(job.delivery),"dispatch surface");
        if(job.job==Job::mountain)check(island.district(job.pickup)==whitecap && island.ground(job.pickup)<-1000,"mountain landing");
        if(job.job==Job::tow){
            check(island.road_clearance(job.pickup)<1,"stranded car off road");
            for(const auto& shop:vendors)if(shop.type==Dealer::mechanic)
                check(distance(job.pickup,job.delivery)<=distance(job.pickup,shop.bay),"wrong mechanic");
        }
        fly(lead,job.pickup);
        for(unsigned t=0;t<job.duration();++t)check(!a.advance_job(lead,host),"paid while high");
        check(!a.dispatch->hold,"winch reached from cruising height");
        for(unsigned t=0;t<hz;++t)lead.step(srf::drift_button);
        for(unsigned t=0;t<job.duration();++t)check(!a.advance_job(lead,host),"paid at pickup");
        check(a.dispatch->loaded,"winch missed cargo");
        fly(lead,job.delivery);
        const auto before=p;
        for(unsigned t=1;t<=job.duration();++t)check(a.advance_job(lead,host)==(t==job.duration()),"solo delivery");
        check(!a.dispatch && p.jobs[i]==tier+1 && p.xp>before.xp && p.credits>before.credits,"solo rewards");
        for(unsigned t=0;t<hz;++t)lead.step(0x400);
    }
    p.save(file);
    check(Profile::load(file)==p && Profile::load(backup)==original,"dispatch records");
    std::filesystem::remove(file);std::filesystem::remove(backup);
    b.profile=original;
    Drive follow(rom,island,b.profile);
    const unsigned port=open_loopback(host);
    check(guest.open(false,true,port),"air party");
    unsigned commands=0,paid=0;
    const auto exchange=[&](auto ready){
        for(int i=0;i<400 && !ready();++i){
            host.update(a.snapshot(lead));
            if(auto cmd=guest.update(b.snapshot(follow))){
                if(cmd->destination)check(b.start_job(cmd->destination,follow,guest),"guest dispatch");
                else b.cancel();
                ++commands;
            }
            paid+=b.advance_job(follow,guest);
            Sleep(4);
        }
        check(ready(),"dispatch packet timeout");
    };
    exchange([&]{return guest.seat() && host.size()==2;});
    check(!a.start_job(Party::first_job,lead,host) && !guest.start(Party::first_job),"unready crew");
    check(b.profile.purchase(helicopter) && follow.switch_to(helicopter),"guest takeoff");
    const auto seat=guest.seat();
    const auto guest_file=file.string()+".guest";
    exchange([&]{return host.drivers[seat].model==helicopter;});
    for(unsigned i=0;i<rescue_count;++i){
        const auto id=Party::first_job+i;
        check(a.start_job(id,lead,host),"host dispatch");
        exchange([&]{return b.dispatch && host.drivers[seat].event==int(id);});
        check(b.dispatch->tier==2 && distance(a.dispatch->pickup,b.dispatch->pickup)<1,"guest route");
        auto& carrier=i==1?lead:follow;
        const auto deliver=[&](Point point){
            fly(carrier,point);
            for(unsigned t=0;t<hz;++t)carrier.step(srf::drift_button);
            exchange([&]{return i==1 || distance(host.drivers[seat].pose().p,carrier.position())<2;});
            unsigned awards=0;
            for(unsigned t=0;t<5*hz;++t)awards+=a.advance_job(lead,host);
            return awards;
        };
        check(!deliver(a.dispatch->pickup),"early party reward");
        exchange([&]{return b.dispatch && b.dispatch->loaded;});
        check(b.dispatch->pilot==(i==1?0:seat) && distance(a.dispatch->goal(),b.dispatch->goal())<1,"shared carrier");
        const auto pa=p,pb=b.profile;
        check(deliver(a.dispatch->delivery)==1,"host reward count");
        exchange([&]{return !b.dispatch && !host.drivers[seat].event;});
        check(paid==i+1 && commands==i+1 && p.credits==pa.credits+450 && b.profile.credits==pb.credits+450 &&
              p.xp==pa.xp+225 && b.profile.xp==pb.xp+225 && b.profile.jobs[i]==1,"LAN reward divergence");
        p.save(file);b.profile.save(guest_file);
        check(Profile::load(file)==p && Profile::load(guest_file)==b.profile,"LAN career persistence");
    }
    std::filesystem::remove(file);std::filesystem::remove(guest_file);
    check(a.start_job(Party::first_job,lead,host),"redispatch");
    exchange([&]{return b.dispatch.has_value();});
    a.cancel();check(host.start(0),"abort job");
    exchange([&]{return !b.dispatch && !host.drivers[seat].event;});
    check(a.start_job(Party::first_job,lead,host),"dispatch after cancellation");
    exchange([&]{return b.dispatch.has_value();});
    fly(follow,b.dispatch->pickup);
    exchange([&]{return distance(host.drivers[seat].pose().p,follow.position())<2;});
    for(unsigned t=0;t<5*hz;++t)a.advance_job(lead,host);
    check(a.dispatch->loaded && a.dispatch->pilot==seat,"missing guest cargo");
    guest.leave();
    for(unsigned t=0;t<100 && host.size()>1;++t){host.update(a.snapshot(lead));Sleep(2);}
    check(!a.advance_job(lead,host) && !a.dispatch->loaded && !a.dispatch->hold,"lost carrier kept cargo");
    a.cancel();b.cancel();
    check(paid==rescue_count && lead.switch_to(coupe) && follow.switch_to(coupe),"abort paid or locked wheel");
    std::cout<<"Airflap: nine solo routes and three UDP jobs, both carriers, separate saves, cancel and disconnect passed\n";

    host.leave();
    p=original;p.xp=3900;b.profile=p;
    constexpr auto invasion_id=Party::first_job+unsigned(Job::invasion);
    check(p.purchase(tern) && lead.switch_to(tern) && !a.start_job(invasion_id,lead,host),"timed jet entered invasion");
    check(p.purchase(solar_tern) && b.profile.purchase(solar_tern),"Solar Tern unlock");
    const auto launch=[&](Drive& drive,unsigned vendor){
        drive.spawn(vendors[vendor].bay,49152);
        check(drive.switch_to(solar_tern),"Solar Tern launch");
    };
    const auto chase=[&]{
        for(unsigned t=0;t<120*hz;++t){
            const auto v=a.dispatch->goal()-lead.position();
            const auto turn=std::remainder(std::atan2(v.x,v.z)+lead.heading(),6.28318530718);
            lead.step(srf::drift_button,std::int16_t(std::clamp(turn*8.,-1.,1.)*32767));
            if(a.advance_job(lead,host))return;
        }
        check(false,"invasion timeout");
    };
    for(unsigned vendor:{2u,5u,7u}){
        launch(lead,vendor);
        check(a.start_job(invasion_id,lead,host),"invasion start");
        const auto before=p;
        for(unsigned t=0;t<hz;++t){lead.step(0);check(!a.advance_job(lead,host),"early invasion payout");}
        check(!a.dispatch->invasion->cleared,"flying through saucer counted as pulse");
        chase();
        check(!a.dispatch && p.jobs.back()==before.jobs.back()+1 && p.credits>before.credits,"missing invasion payout");
    }
    p.save(file);
    check(Profile::load(file)==p && !p.owns(helicopter),"jet-only career");
    std::filesystem::remove(file);
    launch(lead,2);launch(follow,7);
    check(host.open(true,true,port+1) && guest.open(false,true,port+1),"invasion loopback");
    exchange([&]{return guest.seat() && host.size()==2;});
    check(a.start_job(invasion_id,lead,host),"LAN invasion");
    exchange([&]{return b.dispatch.has_value();});
    follow.step(srf::drift_button);
    exchange([&]{return host.drivers[guest.seat()].action;});
    for(unsigned i=0;i<8 && !a.dispatch->invasion->cleared;++i)a.advance_job(lead,host);
    check(a.dispatch->invasion->cleared==1 && a.dispatch->pilot==guest.seat(),"guest pulse missed");
    exchange([&]{return b.dispatch->invasion->cleared==1;});
    check(distance(a.dispatch->goal(),b.dispatch->goal())<1 && b.dispatch->invasion->fast(),"fast saucer diverged");
    follow.step(0);
    exchange([&]{return !host.drivers[guest.seat()].action;});
    launch(lead,7);
    const auto pa=p,pb=b.profile;
    chase();
    exchange([&]{return !b.dispatch && !host.drivers[guest.seat()].event;});
    check(paid==job_count && p.credits==pa.credits+450 && b.profile.credits==pb.credits+450 &&
          p.xp==pa.xp+225 && b.profile.xp==pb.xp+225,"invasion payout");
    std::cout<<"Solar Tern: three solo tiers, shared slow/fast saucers and LAN rewards passed\n";
}
void social_party(const Island& island){
    Party host,guest;
    const auto port=open_loopback(host);
    DriverState a{},b{};
    a.level=b.level=1;
    const auto place=[&](DriverState& d,int x,int z){d.x=x;d.z=z;d.y=int(island.ground(d.pose().p));};
    place(a,0,-21000);place(b,550,-21000);
    host.update(a);
    check(host.start_social(SocialMode::hill) && guest.open(false,true,port),"solo party or guest open");
    unsigned commands=0;
    const auto exchange=[&](auto ready){
        for(int i=0;i<400 && !ready();++i){
            host.update(a);
            if(auto cmd=guest.update(b)){
                check(!cmd->destination || cmd->destination==Party::social_event,"wrong party command");
                ++commands;
            }
            Sleep(4);
        }
        check(ready(),"social packet timeout");
    };
    exchange([&]{return guest.seat()==1 && host.size()==2;});
    check(guest.start_social(SocialMode::hill) && host.start_social(SocialMode::race) &&
          host.start_social(SocialMode::convoy,a.pose().p),"host or destination check");
    const auto steps=[&](unsigned n){while(n--)host.advance_social(island,a);};
    const auto sync=[&]{exchange([&]{return guest.social==host.social;});};
    const auto start=[&](SocialMode mode,unsigned skill=0){
        const auto n=commands;
        check(!host.start_social(mode,Point{0,-10000},skill),"social start refused");
        check(!host.start(ferry) && host.start_social(mode),"social event overlap");
        sync();
        check(commands==n+1 && guest.social.mode==mode,"social command missing");
        steps(SocialFrame::countdown);
    };
    const auto result=[&](unsigned winners){
        sync();
        check(guest.social.result && guest.social.winners==winners,"social winner mismatch");
        steps(5*hz);sync();check(!guest.social && !host.social,"stale round after results");
    };
    start(SocialMode::race);
    place(b,0,-10000);
    exchange([&]{return host.drivers[1].z==b.z;});
    steps(1);result(2);
    place(b,550,-21000);
    exchange([&]{return host.drivers[1].z==b.z;});
    start(SocialMode::convoy);
    for(int i=1;i<=11;++i){
        place(a,0,-21000+i*1000);place(b,550,a.z);
        exchange([&]{return host.drivers[1].z==b.z;});
        steps(1);
    }
    result(3);
    start(SocialMode::photo);
    b.speed=80;exchange([&]{return host.drivers[1].speed==80;});
    steps(3*hz);check(!host.social.result,"moving guest triggered photo");
    b.speed=0;exchange([&]{return !host.drivers[1].speed;});
    steps(2*hz);result(3);
    start(SocialMode::hill);
    steps(25*hz);check(!host.social.scores[0],"contested hill scored");
    place(b,0,-16000);exchange([&]{return host.drivers[1].z==b.z;});
    steps(SocialFrame::hold);result(1);
    start(SocialMode::infection);
    place(b,310,a.z);b.y=a.y+500;
    exchange([&]{return host.drivers[1].y==b.y;});
    steps(1);check(!host.social.result,"infection through bridge");
    b.y=a.y;exchange([&]{return host.drivers[1].y==b.y;});
    steps(1);result(1);
    start(SocialMode::pursuit);
    const auto before=host.social.patrol;
    steps(hz);sync();
    check(guest.social.patrol!=before && guest.social.patrol[1],"police did not chase");
    for(unsigned t=0;t<10*hz && !host.social.result;++t)steps(1);
    result(0);
    start(SocialMode::skill);
    a.chain=320;a.banked=1;steps(1);
    b.chain=510;b.banked=1;exchange([&]{return host.drivers[1].banked;});
    steps(host.social.remaining());result(2);
    start(SocialMode::crew);
    steps(hz);check(!host.social.scores[1],"stale chain reused");
    a.banked=b.banked=0;exchange([&]{return !host.drivers[1].banked;});
    steps(1);a.chain=700;a.banked=1;steps(4*hz);
    check(host.social.scores[0]==700 && !host.social.result,"duplicate contribution");
    b.banked=1;exchange([&]{return host.drivers[1].banked;});steps(1);result(3);
    start(SocialMode::skill,1);
    a.challenge_id=1;a.score=223;steps(1);
    check(!host.social.scores[0],"unfinished skill counted");
    a.action=1;steps(host.social.remaining());result(1);
    start(SocialMode::skill,1);
    steps(1);check(!host.social.scores[0],"last camera score reused");
    check(host.start(0),"cancel social");sync();

    // Fill the party. A tag must spread only one link per tick, independent of seat order.
    Party third,fourth;
    DriverState c=a,d=a;
    place(b,a.x+310,a.z);place(c,a.x+620,a.z);place(d,a.x+930,a.z);
    b.y=c.y=d.y=a.y;
    check(third.open(false,true,port) && fourth.open(false,true,port),"four player party");
    exchange([&]{third.update(c);fourth.update(d);return host.size()==4 && third.seat() && fourth.seat();});
    start(SocialMode::infection);
    steps(1);check(host.social.marked==3,"multiple tags in a single tick");
    steps(2);
    exchange([&]{third.update(c);fourth.update(d);return third.social==host.social && fourth.social==host.social;});
    check(third.social.members==15 && fourth.social.marked==15,"missing fourth player");
    result(1);
    third.leave();fourth.leave();
    exchange([&]{return host.size()==2;});
    start(SocialMode::crew);guest.leave();
    exchange([&]{return !host.social && host.size()==1;});
    std::cout<<"LAN social: eight activities, bank and camera, shared scores, winners, cancel and disconnect passed\n";
}

void living_island(const srf::Rom& rom,const Island& island){
    std::array<unsigned,3> counts{};
    std::array<bool,region_count> seen{};
    for(const auto& site:island.activity){
        check(!island.water(site.p) && island.road_clearance(site.p)>1800,"activity intrudes on water or road");
        ++counts[site.kind];seen[site.district]=true;
    }
    std::cout<<"Island works "<<counts[0]<<" stalls "<<counts[1]<<" wildlife "<<counts[2]<<" regions "
             <<std::ranges::count(seen,true)<<"\n";
    check(*std::ranges::min_element(counts)>0 && std::ranges::all_of(seen,[](bool b){return b;}),"missing regional life");
    for(unsigned dock:{1,4})for(unsigned route:{0,1})for(unsigned t=0;t<62*hz;++t){
        const auto boat=fishing_boat(dock,route,t);
        check(island.ocean(boat.p) && island.ocean(boat.p+boat.forward*570) &&
              island.ocean(boat.p-boat.forward*478),"boat ran aground");
    }
    auto last=ferry_at(0);
    for(unsigned t=1;t<=42*hz;++t){
        const auto ferry=ferry_at(t);
        check(island.water(ferry.p) && distance(last.p,ferry.p)<240,"ferry left river or jumped");
        if(std::abs(ferry.p.x)<bridge_width+860)
            check(t%(21*hz)>12*hz && t%(21*hz)<19*hz,"ferry hit closed bridge");
        last=ferry;
    }
    check(distance(last.p,ferry_at(0).p)<1,"ferry never returned to berth");
    Timetable time;
    auto plane=time.plane();
    for(unsigned t=1;t<=Timetable::flight_period;++t){
        time.advance();
        const auto next=time.plane();
        check(distance(plane.gear,next.gear)<1250,"jet jumped during turnaround");
        if(!next.lift)check(!island.water(next.gear),"jet landed on water");
        if(t==jet_course.duration)
            check(distance(next.gear+next.forward*3050,jet_course.rival(t))<1,"wrong departure track");
        if(t==39*hz)check(!next.lift && plane.lift,"jet failed to land");
        if(t==60*hz)check(!next.lift && next.forward.z<0,"missing taxi leg");
        plane=next;
    }
    check(!time.flight && distance(plane.gear,Timetable{}.plane().gear)<1,"flight schedule did not loop");
    time.advance(jet_dash,0);
    check(distance(time.plane(-.75).gear,time.plane().gear)<1,"jet moved during countdown");
    time.advance(train_dash,train_course.duration);
    check(time.train().showdown && !time.train().blocks(),"Showdown finish obstructed");
    const TrainPass train{double(train_course.duration)};
    Point a,b;
    check(train.coach(0,a,b) && distance(a,train_course.finish)<1 && train.blocks(),"crossing not protected");
    check(TrainPass{80}.warning() && !TrainPass{80}.blocks(),"missing crossing warning");
    check(!TrainPass{188}.warning() && !TrainPass{188}.blocks(),"barriers did not rise");
    for(bool north:{false,true}){
        const auto [p,side]=crossing_gate(north);
        const Point f{side.z,-side.x};
        const auto heading=std::uint16_t(int(-std::atan2(f.x,f.z)*65536./6.28318530718));
        for(double lane:{-326.,326.}){
            Profile profile;Drive car(rom,island,profile);
            car.spawn(p-f*3200+side*lane,heading);
            const auto progress=[&]{const auto q=car.position()-p;return q.x*f.x+q.z*f.z;};
            double nearest=-3200.;
            for(unsigned t=0;t<35;++t){
                car.step(0x410,0,nullptr,nullptr,{},train);
                nearest=std::max(nearest,progress());
            }
            check(nearest> -650 && nearest<75,"car passed through closed railway arm");
            for(unsigned t=0;t<60 && progress()<1500.;++t)car.step(0x10,0,nullptr,nullptr,{},TrainPass{210});
            check(progress()>1400.,"open railway arm still blocked the road");
        }
    }
    // Hold the gates down long enough for both queues to form.
    Traffic traffic;
    const auto observer=train_course.finish+train_course.right()*6000.;
    const auto players=std::span(&observer,1);
    for(unsigned t=0;t<24*hz;++t)traffic.step_near(island,players,0,train);
    std::array<unsigned,2> stopped{};
    for(bool north:{false,true}){
        const auto [p,side]=crossing_gate(north);
        for(const auto& car:traffic.cars()){
            const auto v=p-car.p;
            const auto along=v.x*side.z-v.z*side.x;
            if(car.speed<1. && along>0 && along<1050 && std::abs(v.x*side.x+v.z*side.z)<1050)
                stopped[north]=car.id;
        }
    }
    check(stopped[0] && stopped[1],"traffic ignored the crossing");
    for(unsigned t=0;t<2*hz;++t)traffic.step_near(island,players,0,TrainPass{210});
    for(auto id:stopped){
        const auto lead=std::ranges::find(traffic.cars(),id,&Motorist::id);
        check(lead!=traffic.cars().end() && lead->speed>30,"traffic did not restart");
    }
    std::cout<<"Ferry round trip, both fleets, runway loop and all four crossing approaches passed\n";
}
void road_skills(const srf::Rom& rom,const Island& island){
    Session s{island,{}};
    Drive d(rom,island,s.profile);
    auto& k=s.skills;
    auto& p=s.profile;
    const auto reset=[&]{k={};p={};};
    SkillFrame tick{{},{0,300}};
    tick.drift=tick.draft=true;
    for(unsigned i=0;i<2*hz;++i)k.update(tick,p);
    check(k.points==725 && k.multiplier()==8,"drift, draft and speed chain");
    k.update({{},{0,120},false,false,false,true,true},p);
    check(k.points==925 && k.multiplier()==10,"close pass and prop multiplier cap");
    const auto value=k.total();
    for(unsigned i=1;i<3*hz;++i)check(!k.update({},p),"chain paid early");
    check(k.update({},p) && p.xp==value/100 && p.credits==int(value/1000*10) && k.banked==value,"chain payout");
    for(unsigned i=0;i<5*hz;++i)check(!k.update({},p),"repeat chain payout");
    reset();k.update(tick,p);k.update({{},{0,120},false,false,false,true},p);
    check(k.points && !k.update({{},{},false,false,false,false,false,true},p) && !k.points,"crash kept chain");
    for(unsigned i=0;i<10;++i)k.update({{},{0,200},true},p);
    check(!k.points && !k.update(tick,p) && k.points==200,"airtime must land");
    k.update({{},{0,1800}},p);
    check(!k.points,"teleport carried skills");

    // Use real motion and synthetic traffic at wheel height to exercise the
    // swept pass and slipstream checks separately from the point counters.
    d.spawn({0,-28000},0);
    for(unsigned i=0;i<20;++i)d.step(0x10,0);
    std::array<Motorist,1> traffic{};
    auto& car=traffic[0];car.forward={0,1};car.speed=128;
    for(unsigned t=0;t<hz+srf::draft_required_ticks;++t){
        const auto prev=d.position();d.step(0x10,0);
        car.previous=prev+Point{0,1050};car.p=d.position()+Point{0,1050};
        car.y=std::int16_t(d.vehicle().body.word(0x20))+70;
        s.draft(d,nullptr,traffic);s.freestyle(d,prev,traffic);
    }
    check(d.drafting() && k.points>=100,"missing free-drive traffic draft");
    const auto prev=d.position();d.step(0x10,0);
    for(int height:{900,0}){
        k={};
        car.previous=prev+Point{285,130};car.p=prev+Point{285,200};
        car.y=std::int16_t(d.vehicle().body.word(0x20))+70+height;
        s.freestyle(d,prev,traffic);
        check(k.points==(height?0u:150u),"near miss vertical or lateral clearance");
    }
    reset();
    // First medal, all remaining medals, a repeat and an improvement within gold.
    for(unsigned speed:{250,450,450,500}){
        const auto gate=challenges[0].start;
        k={};
        const bool changed=k.update({gate-Point{0,30},gate+Point{0,double(speed)-30}},p);
        check(changed==(k.earned>0 || speed==500) && p.records[0]==std::lround(speed*.56),"camera PB");
        check(p.credits==(speed==250?50:150) && p.xp==(speed==250?25:75),"medal paid twice or skipped");
    }
    for(unsigned i=0;i<challenges.size();++i){
        const auto& c=challenges[i];
        reset();
        auto v=c.forward();
        if(c.kind==ChallengeKind::flight){
            const auto yaw=std::uint16_t(int(-std::atan2(v.x,v.z)*65536./6.28318530718));
            d.spawn(c.start-v*8000.,yaw);
            for(unsigned t=0;t<200;++t){const auto prev=d.position();d.step(0x410,0);s.freestyle(d,prev,{});}
            check(!p.records[i],"road car scored in the air corridor");
            p.xp=3900;p.fleet|=1u<<tern;
            d.spawn(c.start-v*8000.,yaw);
            check(d.switch_to(tern),"air corridor aircraft");
            for(unsigned t=0;t<300 && !k.result_ticks;++t){
                const auto prev=d.position();d.step(0x410,0);s.freestyle(d,prev,{});
            }
            check(c.medals(p.records[i])>0,"Vale flyby");
            d.switch_to(coupe);
            continue;
        }
        if(c.kind==ChallengeKind::drift){
            for(bool reverse:{false,true}){
                const auto a=reverse?c.finish:c.start,b=reverse?c.start:c.finish;
                const auto in=(c.bend-a)*(1./distance(a,c.bend)),out=(b-c.bend)*(1./distance(b,c.bend));
                d.spawn(a-in*3000.,std::uint16_t(int(-std::atan2(in.x,in.z)*65536./6.28318530718)));
                for(unsigned t=0;t<500 && !k.result_ticks;++t){
                    const auto prev=d.position(),delta=prev-c.bend;
                    const double along=delta.x*in.x+delta.z*in.z;
                    const double ahead=(along>0?delta.x*out.x+delta.z*out.z:along)+2000.;
                    const auto aim=c.bend+(ahead>0?out:in)*ahead-prev;
                    const double error=std::remainder(std::atan2(aim.x,aim.z)+d.heading(),6.28318530718);
                    const auto power=d.vehicle().body.word(0x4a)>140?0x40:0x10;
                    d.step(power|(std::abs(along)<7500?srf::drift_button:0),
                           std::int16_t(std::clamp(error*95000.,-32767.,32767.)));
                    s.freestyle(d,prev,{});
                }
                std::cout<<c.name<<(reverse?" reverse ":" forward ")<<k.score<<" m\n";
                check(k.result_ticks && k.reverse==reverse && c.medals(k.score)>0,"two-way drift gate");
                k={};
            }
            continue;
        }
        // Drive the actual stock Coupe through both cameras, both average
        // zones and the ramps including the landing, with no injected speed.
        d.spawn(c.start-v*(c.kind==ChallengeKind::jump?11000.:6000.),
                std::uint16_t(int(-std::atan2(v.x,v.z)*65536./6.28318530718)));
        for(unsigned t=0;t<220 && !k.result_ticks;++t){
            const auto prev=d.position();d.step(0x410,0);s.freestyle(d,prev,{});
        }
        if(!c.medals(k.score))std::cerr<<"No medal at "<<c.name<<" score "<<k.score<<"\n";
        check(k.result_ticks && k.id==i+1 && k.record && c.medals(k.score)>0 && p.records[i]==k.score,"stock challenge");
    }
    reset();
    auto gate=challenges[2].start;
    k.update({gate-Point{0,50},gate+Point{0,120}},p);
    check(k.id==3 && !k.result_ticks,"average zone did not start");
    for(double x=300;x<2200;x+=300)k.update({gate+Point{x-300,120},gate+Point{x,120}},p);
    check(!k.id && !p.records[2],"off-route average paid");
    s.start(ferry_dash);check(!s.freestyle(d,d.position(),{}) && !k.points && !k.id,"event credited free drive");
    std::cout<<"Free drive chains, medals, camera and speed runs, two-way drift gates and ramp landings passed\n";
}
void career(const Island& island) {
    const auto fixture=std::filesystem::temp_directory_path()/("upgrade-"+std::to_string(GetCurrentProcessId())+".sav");
    {
        std::ofstream legacy(fixture);
        legacy<<"ADVENTURE6\n1430 7 2 1 227 3900\n310 602 903 1440 ";
        for(unsigned i=0;i<23;++i)legacy<<838+i<<' ';
        legacy<<"\n80 1\n3 1\n2048\nEND\n";
    }
    // The file stores circuit times by position. Catch a reordered catalog
    // even when the number of circuits stays the same and the save parses.
    constexpr std::string_view courses[]{"easy-ride","aqua-tunnel","sunset-valley","night-owl",
        "kings-forest","sea-breeze","white-land","night-cruise","lake-side","big-ravine",
        "sky-ramp","harbor-city","ember-mesa","kasumi-loop","lunar-outpost"};
    constexpr unsigned local[]{16,17,18,19,20,21,22,27};
    for(unsigned i=0;i<std::size(courses);++i)
        check(srf::course_definition(srf::CourseId(i)).slug==courses[i],"migrate saved circuit times before changing course order");
    for(unsigned i=0;i<std::size(local);++i)
        check(local_scene_index(unsigned(std::size(courses))+i)==local[i],"saved local circuit record changed owner");
    const auto converted=Profile::load(fixture);
    check(converted.best[island_run]==1440 && !converted.best[sound_sprint] &&
          converted.circuit_best[0]==838 && converted.circuit_best[22]==860 &&
          converted.credits==1430 && converted.xp==3900 && converted.home==1 && converted.found==2048 &&
          converted.discovered==(3|(1<<terminal)|(1<<booth)|(1<<marina)) && converted.garages==3 && converted.fleet==80 &&
          converted.owns(boost_kit) && converted.selected==2 && converted.tank==1,"version 6 record migration");
    converted.save(fixture);
    auto v6=fixture;v6+=".v6.bak";
    check(Profile::load(v6)==converted && Profile::load(fixture)==converted,"version 6 backup or reload");
    auto old=converted;old.best[jet_dash]=220;old.save(fixture);
    auto upgraded=old;
    for(unsigned i=0;i<9;++i)upgraded.records[i]=std::uint16_t(101+i);
    upgraded.save(fixture);
    check(Profile::load(fixture)==upgraded && Profile::load(fixture.string()+".v9.bak")==old,"roadside upgrade lost career");
    std::filesystem::remove(fixture.string()+".v7.bak");
    std::filesystem::remove(fixture.string()+".v9.bak");
    auto regional=upgraded;
    regional.best[snow_rally]=833;
    regional.best[sound_sprint]=973;
    regional.selected=classic_gt;
    regional.records[10]=38;
    regional.found|=1u<<15;
    regional.save(fixture);
    check(Profile::load(fixture)==regional && Profile::load(fixture.string()+".v10.bak")==upgraded,"v11 lost career or backup");
    std::filesystem::remove(fixture.string()+".v10.bak");
    auto customized=Profile::load(fixture);
    customized.credits=5000;customized.xp=3900;
    check(customized.purchase(comet) && customized.credits==4050 && customized.owns(boost_kit),"lost inherited boost kit");
    check(customized.upgrade(engine) && customized.tier(engine)==1,"Comet engine");
    customized.cars[comet].trim={street,6,1,2};
    check(customized.purchase(coupe) && !customized.tier(engine) && customized.owns(boost_kit),"shared new engine");
    for(auto barn:barns){
        check(!customized.purchase(barn.car) && customized.find_barn(barn.door)==barn.car &&
              !customized.find_barn(barn.door) && customized.owns(barn.car),"barn find ownership");
    }
    customized.save(fixture);
    check(Profile::load(fixture)==customized && Profile::load(fixture.string()+".v11.bak")==regional,"v12 migration");
    std::filesystem::remove(fixture.string()+".v11.bak");
    auto explored=customized;
    check(!unpack_pin(0) && !unpack_pin(0xffffffff) && !unpack_pin(1),"invalid map pins");
    std::size_t public_roads=0;
    for(const auto& road:island.roads){
        if(road.venue>=0){check(!road.discovery_key,"venue counted as public road");continue;}
        ++public_roads;
        const auto p=(road.a+road.b)*.5;
        check(distance(*unpack_pin(pack_pin(p)),p)<35,"LAN pin precision");
        const auto y=island.deck(p,road,1);
        if(public_roads==1){
            check(!island.discover(explored.driven,p,y-5000,1),"airborne road discovery");
            check(!island.road_percent_hundredths(explored.driven),"early road completion");
        }
        island.discover(explored.driven,p,y,1);
        check(explored.driven.contains(road.discovery_key) && !island.discover(explored.driven,p,y,1),"road discovery or repeat");
    }
    check(explored.driven.size()==public_roads && island.road_percent_hundredths(explored.driven)==10000,"missing or duplicate roads");
    explored.save(fixture);
    check(Profile::load(fixture)==explored && Profile::load(fixture.string()+".v12.bak")==customized,"v13 road migration");
    std::filesystem::remove(fixture.string()+".v12.bak");
    auto expanded=explored;
    expanded.best[delivery]=576;
    expanded.save(fixture);
    check(Profile::load(fixture)==expanded && Profile::load(fixture.string()+".v13.bak")==explored,"v14 career migration");
    std::filesystem::remove(fixture.string()+".v13.bak");
    std::cout<<"Mapped and reloaded "<<public_roads<<" roads, preserved previous career\n";
    std::ofstream(fixture)<<"ADVENTURE15\n";
    bool protected_save=false;
    try{converted.save(fixture);}catch(const std::runtime_error&){protected_save=true;}
    std::string header;std::ifstream(fixture)>>header;
    check(protected_save && header=="ADVENTURE15","newer save overwritten");
    std::filesystem::remove(fixture);std::filesystem::remove(v6);
    Session s{island,{},std::nullopt,0,0,{}};
    check(!s.start(star_run) && !s.start(downhill) && !s.start(island_run),"skill events open on a fresh save");
    Session exploring{island,{},std::nullopt,0,0,{}};
    exploring.profile.xp=200;
    check(exploring.tick(island.sites[lake_view]) && exploring.profile.xp==200+overlook_xp &&
        exploring.profile.unlocked(star_run) && exploring.unlock_ticks,"discovery did not unlock the next events");
    exploring.tick(island.sites[lake_view]);
    check(exploring.profile.xp==200+overlook_xp,"overlook paid twice");
    for(auto site:{ember_view,falls_view}){
        const auto before=exploring.profile.xp;
        const auto p=island.sites[site];
        check(island.road_clearance(p)<1. && !island.route(island.sites[garage],p).empty(),"landmark is disconnected");
        check(exploring.tick(p) && !exploring.tick(p) && exploring.profile.xp==before+overlook_xp,
              "landmark discovery grant failed");
    }
    check(island.land_height(cinder_vent+Point{5700,0})+1800<island.land_height(cinder_vent),
          "Mount Cinder lost its crater");
    check(island.ocean(falls_channel) && island.land_height(falls_channel+Point{0,10500})<-4200,
          "Split Rock Falls lost its headwater or receiving river");
    exploring.profile.xp=650;
    check(exploring.profile.unlocked(downhill) && !exploring.profile.unlocked(island_run),"XP alternate unlock or finale prerequisite failed");
    check(!s.start(island_run),"Island Run unlocked early");
    {
        Profile p;
        p.xp=3900;
        for(auto car:{classic_gt,dune_buggy,drift_rs})
            check(!p.owns(car) && !p.purchase(car),"cup prize available early");
        for(unsigned i=0;i<cup_count;++i){
            const auto& cup=championships[i];
            unsigned count=0;
            for(auto r:cup.rounds){
                if(island.district(r.start(island))!=cup.region)
                    throw std::runtime_error("wrong cup region for "+std::string(cup.prize)+" round "+std::to_string(count));
                check(!p.unlocked(grand_tour),"finale unlocked early");
                if(r.kind==Round::circuit)p.finish_circuit(r.id,150,4);
                else if(r.kind==Round::event)p.reward(Event(r.id),100);
                else{
                    p.records[r.id]=challenges[r.id].targets.front()-1;
                    check(!p.completed(r),"below bronze counted");
                    ++p.records[r.id];
                }
                check(p.rounds(Cup(i))==++count,"round not credited");
            }
        }
        check(p.owns(classic_gt) && p.owns(dune_buggy) && p.owns(drift_rs) &&
              p.next_race()==finale_start && p.reward(grand_tour,500)==2000 &&
              p.reward(grand_tour,600)==400 && p.best[grand_tour]==500,"regional rewards");
    }
    {
        Profile p;
        check(!p.unlocked(train_dash) && !p.unlocked(jet_dash),"early showdown");
        p.xp=250;
        check(p.unlocked(train_dash) && !p.unlocked(jet_dash),"railway unlock");
        p.xp=650;
        check(p.unlocked(jet_dash),"runway unlock");
        p.xp=0;
        check(p.next_race()==site_count,"new driver must start with Easy Ride");
        p.circuit_best[0]=p.circuit_best[1]=p.circuit_best[2]=100;
        check(p.next_race()==sound_start,"GPS recommended a locked circuit");
        p.best[sound_sprint]=100;
        check(p.next_race()==ferry,"GPS skipped a remaining challenge");
        p.circuit_best.fill(100);p.best.fill(100);
        check(p.next_race()==no_destination,"GPS still routes to a completed race");
    }
    for(auto e:{ferry_dash,star_run,downhill,island_run}) {
        s.waypoint=ferry+unsigned(e);
        check(s.start(e),"failed to start");
        if(e==ferry_dash){
            const auto finish=ferry_course.finish;
            s.tick(finish-Point{0,180});s.tick(finish+Point{0,180});
            for(unsigned t=0;t<CircuitRace::celebration;++t)s.tick(finish);
        }else for(const auto point:island.gates[e])s.tick(point);
        check(!s.active && s.profile.best[e],"missing record");
        check(s.waypoint==s.profile.next_race() && s.waypoint==site_count,"stale time trial GPS");
        if(e!=island_run)check(s.unlock_ticks && !s.unlock_notice.empty(),"event unlock was silent");
        if(e==star_run){check(s.profile.credits==600,"first-clear balance");check(s.profile.purchase(1),"4WD purchase");}
    }
    check(!s.profile.purchase(2),"unaffordable purchase");
    check(s.profile.purchase(3),"boost purchase");
    const int credits=s.profile.credits;
    check(!s.profile.purchase(3) && s.profile.credits==credits,"duplicate purchase");
    s.start(ferry_dash);s.tick(ferry_course.finish-Point{0,180});s.tick(ferry_course.finish+Point{0,180});
    check(s.profile.credits==credits+100,"repeat reward");
    const auto path=std::filesystem::temp_directory_path()/("adventure-"+std::to_string(GetCurrentProcessId())+".sav");
    {
        ProfileLock lock(path);
        bool blocked=false;
        try{ProfileLock other(path);}catch(const std::runtime_error&){blocked=true;}
        check(blocked,"two writable sessions");
        s.profile.save(path);check(Profile::load(path)==s.profile,"profile reload");
        auto v7=s.profile;
        v7.tiers[boost_power]=1;v7.cars={}; // Recreate a pre-collection workshop purchase.
        v7.save(path);
        std::filesystem::remove(path.string()+".v12.bak");
        auto railway=v7;
        railway.reward(train_dash,109);
        railway.save(path);
        auto v7_backup=path;v7_backup+=".v7.bak";
        check(Profile::load(v7_backup)==v7 && Profile::load(path)==railway,"direct v7 showdown upgrade");
        std::filesystem::remove(v7_backup);
        std::ofstream(path)<<"ADVENTURE1\n945 3 1 1 1 65\n215 340 0 0 END\n";
        const auto old=Profile::load(path);
        check(old.credits==945 && old.owned==3 && old.selected==1 && old.bonus(boost_power)==25 && old.discovered==(1|(1<<booth)) &&
            old.best[1]==340 && old.xp==400 && old.level()==2,"legacy profile migration");
        auto v1=path;v1+=".v1.bak";
        auto newer=old;
        newer.finish_circuit(4,1100,2);newer.save(path);
        check(Profile::load(v1)==old,"first version career backup");
        std::filesystem::remove(v1);
        check(Profile::load(path)==newer && newer.xp==650 && newer.level()==3,"race result did not survive reload");
        {
            std::ofstream v2(path);
            v2<<"ADVENTURE2\n820 3 1 1 65 270\n215 340 0 0 ";
            for(unsigned i=0;i<main_circuit_count;++i)v2<<(i==1?1900:0)<<' ';
            v2<<"END\n";
        }
        const auto v2=Profile::load(path);
        check(v2.xp==270 && v2.circuit_best[1]==1900 && v2.circuit_best.back()==0,
            "existing 15-course career lost its best time");
    }
    std::filesystem::remove(path);
}
// Drive from the painted lane, down to supported regolith and back up the
// same bank. The far bend also crosses the native stream's coordinate limit.
void lunar_bank_returns(const Island& island,Drive& car){
    struct Edge {Point p,outward;double runup;};
    const std::array<Edge,4> edges{{
        {{-9594.67,9567.33},{-.998724,.0505083},2725.},
        {{-1848.34,9175.58},{.998724,-.0505083},2725.},
        {{11377.7,32482.4},{-.224804,.974404},2725.},
        {{13136.8,24857.3},{.224804,-.974404},2750.}
    }};
    const auto& course=island.circuits[unsigned(srf::CourseId::lunar_outpost)];
    constexpr double turn=6.283185307179586;
    for(const auto& [p,n,runup]:edges)for(const auto* mode:std::array<const Circuit*,2>{nullptr,&course}){
        const auto edge=course.origin+p,start=edge-n*runup;
        const auto road=course.pavement(start,course.datum,true);
        check(road && !road->dirt,"Lunar return fixture missed the asphalt");
        car.spawn(start,std::uint16_t(std::lround(-std::atan2(n.x,n.z)*65536./turn)),road->y);
        bool on_bank=false,returned=false;
        for(unsigned tick=0;tick<750 && !returned;++tick){
            const auto aim=(on_bank?start:edge+n*1100.)-car.position();
            const auto& body=car.vehicle().body;
            const double yaw=body.word(0x24)*turn/65536.;
            const double error=std::remainder(std::atan2(aim.x,aim.z)+yaw+(on_bank?turn*.5:0.),turn);
            const int speed=std::int16_t(body.word(0x4a));
            car.step(on_bank?(speed< -75?0:0x40):(speed>75?0:0x10),
                     std::int16_t(std::clamp(error*(on_bank?-85000.:85000.),-32767.,32767.)),mode);
            const auto delta=car.position()-edge;
            const double across=delta.x*n.x+delta.z*n.z;
            const int height=std::int16_t(body.word(0x20));
            const auto ground=island.surface(car.position(),height,1.,false,mode);
            check(!car.recovered && !car.rescue() && height<ground.y+1,"lost support on a Lunar bank");
            check(std::abs(delta.x*n.z-delta.z*n.x)<1800. && across<1800.,"left the Lunar join");
            if(!on_bank && across>=150. && ground.dirt && ground.y-height<155.)on_bank=true;
            if(on_bank && across< -2500. && !ground.dirt && ground.y-height<155.)returned=true;
        }
        check(returned,"stock Coupe failed to climb back onto the Lunar road");
    }
}
void drive_banks(const srf::Rom& rom,const Island& island){
    Profile profile;
    Drive car(rom,island,profile);
    // Cross both fixed abutments and the moving planks in one uninterrupted drive.
    const auto& ravine=island.circuits[unsigned(srf::CourseId::big_ravine)];
    for(const Circuit* mode:std::array<const Circuit*,2>{nullptr,&ravine}){
        const int deck=int(ravine.datum)-4224;
        car.spawn(ravine.origin+Point{1900,21952},16384,deck);
        for(unsigned t=0;t<450 && car.position().x-ravine.origin.x>-14900.;++t){
            car.step(std::int16_t(car.vehicle().body.word(0x4a))<125?0x10:0,{},mode);
            check(!car.rescue() && !car.recovered,"recovered while crossing Big Ravine bridge");
            check(std::int16_t(car.vehicle().body.word(0x20))<deck+600,"fell under Big Ravine bridge");
        }
        check(car.position().x-ravine.origin.x<=-14900.,"stalled on Big Ravine bridge");
    }
    // These exposed rims fell over a thousand units onto the island floor.
    struct Rim {srf::CourseId id;Point edge,normal;int y;};
    for(auto rim:std::array<Rim,3>{{
            {srf::CourseId::sunset_valley,{-28928,1727},{-1,0},-2099},
            {srf::CourseId::night_cruise,{23872,-4863},{-1,0},-4045},
            {srf::CourseId::big_ravine,{-28928,-2113},{-1,0},-1913}}}){
        const auto& c=island.circuits[unsigned(rim.id)];
        const int road_y=int(c.datum)+rim.y;
        for(int offset:{40,85,180})for(const Circuit* mode:std::array<const Circuit*,2>{nullptr,&c}){
            auto s=island.surface(c.origin+rim.edge+rim.normal*offset,road_y-65,1,false,mode);
            check(s.dirt && std::abs(s.y-road_y)<110,"exposed road rim lost its drivable shoulder");
        }
    }
    for(const auto& venue:island.circuits){
        const auto [x,z,height,yaw]=adventure_test::bank_drives.at(venue.index);
        const auto start=venue.origin+Point{double(x),double(z)};
        const auto y=int(venue.datum)+height;
        const auto fail=[&](const char* reason){throw std::runtime_error("Venue "+std::to_string(venue.index)+" "+reason);};
        const auto surface=island.surface(start,y-72,1,false);
        if(!surface.dirt || std::abs(surface.y-y)>3)fail("lost its surveyed roadside elevation");
        for(bool event:{false,true}){
            car.spawn(start,yaw,y);
            for(unsigned tick=0;tick<27;++tick){
                car.step(0x10,{},event?&venue:nullptr);
                const auto body_y=std::int16_t(car.vehicle().body.word(0x20));
                const auto h=island.surface(car.position(),body_y,1,false);
                if(car.recovered || car.rescue() || body_y>=h.y)fail("passed through its bank");
                // Toxic Desert has a narrow rock ledge. Driving off it leaves
                // the car airborne before it lands on the lower course.
                if((venue.index!=16 || tick>8) && h.y-body_y>260)fail("lost wheel support");
            }
            if(distance(start,car.position())<100)fail("could not drive across its roadside");
        }
    }
    // Enter the two raised ridge meshes from the island itself. Their open
    // bottom edges used to hang 3,088 and 1,936 units above the ground.
    const auto climb=[&](unsigned index,Point foot,Point outward,int base){
        const auto& c=island.circuits[index];
        foot=foot+c.origin;
        const double y=c.datum+base;
        const auto a=island.surface(foot+outward*80.,y-72,1,false);
        const auto b=island.surface(foot-outward*80.,y-72,1,false);
        check(std::abs(a.y-b.y)<120 && std::abs(a.y-y)<100,"step at the foot of an imported hill");
        const auto start=foot+outward*650.;
        const auto yaw=std::uint16_t(std::lround(std::atan2(outward.x,-outward.z)*65536/6.28318530718));
        for(bool event:{false,true}){
            car.spawn(start,yaw);
            bool crossed=false;
            for(unsigned tick=0;tick<90 && !crossed;++tick){
                car.step(0x10,{},event?&c:nullptr);
                const auto p=car.position()-foot;
                const auto body_y=std::int16_t(car.vehicle().body.word(0x20));
                const auto ground=island.surface(car.position(),body_y,1,false);
                check(!car.recovered && !car.rescue() && body_y<ground.y && ground.y-body_y<200,"lost contact entering the native hill");
                crossed=p.x*outward.x+p.z*outward.z < -300. && ground.dirt && ground.y<y-85.;
            }
            check(crossed,"could not drive from the island onto the native hill");
        }
    };
    lunar_bank_returns(island,car);
    climb(unsigned(srf::CourseId::sunset_valley),{26224,25504},{.152057,.988372},-3072);
    climb(unsigned(srf::CourseId::big_ravine),{20048,28832},{0,1},-1920);
    std::cout<<"Drove 23 imported venues in free roam and events, including the Toxic Desert landing\n";
}

void circuits(const srf::Rom& rom,const Island& island){
    Profile progression;
    constexpr unsigned required[]{0,250,650,1150,1800,2450,3150,3900};
    for(unsigned tier=1;tier<std::size(required);++tier){
        progression.xp=required[tier]-1;
        const auto before=progression;
        progression.finish_circuit(3*tier,600,1);
        check(progression==before && progression.next_level_xp()==required[tier],"next tier opened early");
        ++progression.xp;
        progression.finish_circuit(3*tier,600,1);
        progression.finish_circuit(3*tier,800,4);
        check(progression.xp==required[tier]+275+80 && progression.circuit_best[3*tier]==600,
            "unlock threshold, repeat XP or best time changed");
    }
    check(progression.level()==8 && !progression.next_level_xp(),"missing final tier");
    Session session{island,{},std::nullopt,0,0,{}};
    Drive driver(rom,island,session.profile);
    check(!session.enter_circuit(0,driver),"started remotely");
    for(unsigned i=0;i<circuit_count;++i){
        const auto& c=island.circuits[i];
        const auto nodes=circuit_scene(rom,i).points;
        constexpr unsigned extra_points[]{50,36,46,44,19,13,13,17};
        const auto expected=i<main_circuit_count?srf::course_definition(static_cast<srf::CourseId>(i)).route_points:
            extra_points[i-main_circuit_count];
        check(nodes.size()==expected,"incorrect source course");
        const auto vector=[](const auto& n){return Point{double(n.position.x),double(n.position.z)};};
        unsigned seg=0;
        for(unsigned j=0;j<nodes.size();++j){
            const auto a=vector(nodes[j]),b=vector(nodes[(j+1)%nodes.size()]);
            if(distance(a,b)<1)continue;
            const auto& road=island.roads[c.first+seg++];
            check(distance(road.a,c.origin+a)<.01 && distance(road.b,c.origin+b)<.01,"native course moved out of scale or orientation");
            check(road.lift_a==-nodes[j].position.y && road.lift_b==-nodes[(j+1)%nodes.size()].position.y,"native course elevation changed");
        }
        check(!c.deck_faces.empty(),"missing native road collision");
        if(i==20){
            const auto northern_road=c.origin+Point{-22208,19000};
            driver.spawn(northern_road,0,int(c.datum));
            driver.step(0x10);
            check(driver.native_course()==&c,"free roam unloaded the northern bonus road");
        }
        for(const auto& face:c.deck_faces){
            const auto& v=face.vertices;
            const auto p=c.origin+Point{(v[0].x+v[1].x+v[2].x)/3.,(v[0].z+v[1].z+v[2].z)/3.};
            const double area=double(v[1].x-v[0].x)*(v[2].z-v[0].z)-double(v[2].x-v[0].x)*(v[1].z-v[0].z);
            if(std::abs(area)<1)continue;
            const double y=c.datum+(v[0].y+v[1].y+v[2].y)/3.;
            const auto hit=c.pavement(p,y,face.bank);
            check(hit && std::abs(y-hit->y)<=1,"native pavement lost its height");
        }
        if(i==unsigned(srf::CourseId::lunar_outpost)){
            const auto v=nodes[(srf::lunar_tunnel_entry+srf::lunar_tunnel_exit)/2].position;
            const auto p=c.origin+Point{double(v.x),double(v.z)};
            const auto tunnel=island.surface(p,c.datum+v.y-72,1,false);
            const auto ridge=island.surface(p,c.datum-1000,1,false);
            check(!tunnel.dirt && std::abs(tunnel.y-(c.datum+v.y))<60,"missing road inside Lunar Outpost tunnel");
            check(ridge.dirt && ridge.y<tunnel.y-1600,"ridge over lunar tunnel has no independent wheel contact");
        }
        const auto scene=circuit_scene(rom,i);
        for(unsigned slot=0;slot<c.grid.size();++slot)if(scene.grid[slot]){
            const auto& g=*scene.grid[slot];
            check(distance(c.grid[slot].p,c.origin+vector(g))<.01 && c.grid[slot].y==c.datum+g.position.y &&
                c.grid[slot].yaw==std::uint16_t(g.orientation<<8),"original starting grid changed");
        }
        check(seg==c.count && island.parking_at(c.parking())==i,"missing race bay or closing segment");
        for(const auto& r:c.ramps){
            const auto candidates=island.nearby(r.public_end,1000);
            check(std::ranges::any_of(candidates,[&](unsigned index){
                const auto& s=island.roads[index];
                return s.road!=circuit_road && s.road!=access_road && std::abs(distance(s.a,r.public_end)+distance(r.public_end,s.b)-distance(s.a,s.b))<.1;
            }),"ramp does not join public road");
            for(double t:{.05,.5,.95}){
                const auto p=r.public_end+(r.track_end-r.public_end)*t;
                const double deck=island.deck(p,access_road,1);
                if(island.surface(p,deck-70,1,true).dirt)throw std::runtime_error("No ramp contacts at course "+std::to_string(i)+" t "+std::to_string(t)+" expected "+std::to_string(deck)+" ground "+std::to_string(island.land_height(p)));
            }
        }
        driver.spawn(c.parking(),0);
        if(i>=3)check(!session.enter_circuit(i,driver),"locked circuit started");
        Profile licensed;licensed.xp=3900;
        Drive probe(rom,island,licensed);
        Session timed{island,licensed,{},0,0,{}};
        timed.waypoint=site_count+i;
        probe.spawn(c.parking()+Point{150,-120},0);
        const auto start_spot=probe.position();
        check(timed.enter_circuit(i,probe),"licensed driver could not enter");
        for(unsigned t=0;t<3*hz;++t)timed.advance_race(probe,probe.position());
        const auto rival=timed.race->opponent(island,0).p;
        // Sweep every gate on the authored line, including self-crossings and the lap seam.
        for(unsigned gate=timed.race->passed;gate<2*c.count && timed.race;++gate){
            const auto& road=island.roads[c.first+gate%c.count];
            const double end=road.chainage+distance(road.a,road.b);
            const auto arriving=island.on_circuit(i,end-.01,90,true);
            const auto leaving=island.on_circuit(i,end+.01,90,true);
            check(std::abs(int(std::int16_t(leaving.yaw-arriving.yaw)))<32,"AI heading jumped at gate");
            // The final Easy Ride straight narrows to half width. A wide line
            // on the grass is still inside its continuous painted walls.
            const double outside=!i && gate%c.count>=56 && gate%c.count<=60?(gate<c.count?1620.:-1620.):0.;
            const auto a=island.on_circuit(i,end-10,outside),b=island.on_circuit(i,end+10,outside);
            probe.spawn(b.p,b.yaw,int(std::round(b.y)));
            timed.advance_race(probe,a.p);
            if(gate==1)check(distance(timed.race->opponent(island,0).p,rival)>1,"rivals did not drive");
            if(timed.race && timed.race->passed!=gate+1)throw std::runtime_error(
                "Circuit "+std::to_string(i)+" failed to count gate "+std::to_string(gate+1));
        }
        check(timed.race && timed.race->finished && timed.profile.circuit_best[i],"venue failed to pay its race result");
        const auto paid=timed.profile;
        for(unsigned t=0;t<CircuitRace::celebration;++t){
            check(timed.race && timed.race->lap(c)==2,"missing finish animation or incorrect final lap");
            check(!timed.advance_race(probe,probe.position()),"duplicate finish");
        }
        check(!timed.race && timed.profile==paid,"finish did not release driver or paid twice");
        check(timed.waypoint==site_count+(i==0) && timed.waypoint==timed.profile.next_race(),"stale circuit GPS");
        check(island.parking_at(probe.position())==i && distance(probe.position(),start_spot)<1.,
              "did not return to the parked start position");
    }
    const auto& c=island.circuits[0];
    driver.spawn(c.parking(),0);
    for(unsigned i=0;i<5;++i)driver.step(0x10);
    check(!driver.stopped() && !session.enter_circuit(0,driver),"rolling start accepted");
    const auto trip=path_between(island,island.sites[garage],c.ramps.front().public_end);
    tour(island,driver,trip);
    for(unsigned t=0;t<45*hz;++t){
        const auto delta=c.parking()-driver.position();
        const auto remaining=distance(driver.position(),c.parking());
        const auto speed=std::abs(std::int16_t(driver.vehicle().body.word(0x4a)));
        const double yaw=driver.vehicle().body.word(0x24)*6.28318530718/65536.;
        const double steer=std::remainder(std::atan2(delta.x,delta.z)+yaw,6.28318530718);
        const auto button=remaining<500?(speed>28?0x40:0):speed>(remaining<1900?40:140)?0x40:0x10;
        driver.step(button,
            std::int16_t(std::clamp(steer*70000.,-32767.,32767.)));
        if(remaining<600 && driver.stopped())break;
    }
    check(session.enter_circuit(0,driver),"could not drive from garage, park and start Easy Ride");
    for(unsigned i=0;i<3*hz;++i)session.advance_race(driver,driver.position());
    check(!session.race->ticks && !session.race->countdown,"countdown timing");
    for(const auto& r:c.ramps){
        const auto before=r.barrier()-r.outward()*100.,after=r.barrier()+r.outward()*100.;
        driver.spawn(after,0);session.advance_race(driver,before);
        check(distance(driver.position(),before)<2,"exit barrier did not stop the car");
    }
    const auto grid=c.grid.front();
    driver.spawn(grid.p,grid.yaw,int(grid.y)+700);
    driver.step(0,{},&c);
    check(driver.recovered,"did not detect an already sunken race car");
    session.reset(driver);
    check(session.race && session.countdown()==3*hz && !session.profile.xp,"recovery cancelled or paid out");
    check(distance(driver.position(),grid.p)<2,"submerged player did not return to the grid");
    session.cancel();
    // Re-enter the elevated outer bends from below the old grass line.
    for(auto event:{false,true})for(int along:{0,1600,4800,8000,11200,35200,38400}){
        auto at=island.on_circuit(0,along,-4500.);
        driver.spawn(at.p,at.yaw-16384);
        for(int t=0;t<145;++t){
            driver.step(0x10,{},event?&c:nullptr);
            const auto y=std::int16_t(driver.vehicle().body.word(0x20));
            check(!driver.recovered,"rejoining Easy Ride forced a recovery");
            if(auto deck=c.pavement(driver.position(),y)){
                check(y<=deck->y+90,"drove beneath Easy Ride");
            }
        }
    }
    // The home straight has continuous painted walls. Re-entry belongs at
    // the actual public opening, which closes on the same mesh during races.
    const auto& ramp=c.ramps.front();
    const auto forward=ramp.outward(),side=Point{forward.z,-forward.x};
    for(bool racing:{false,true})for(double lateral:{-1400.,0.,1200.})for(double direction:{-1.,1.}){
        const auto mid=ramp.track_end+forward*ramp.edge+side*lateral;
        const auto yaw=std::uint16_t(int(-std::atan2(forward.x*direction,forward.z*direction)*65536/6.28318530718));
        driver.spawn(mid-forward*(direction*1300.),yaw);
        bool crossed=false;
        for(int t=0;t<46;++t){
            driver.step(0x10,{},racing?&c:nullptr);
            const auto q=driver.position()-mid;
            crossed|=(q.x*forward.x+q.z*forward.z)*direction>50;
        }
        if(crossed!=(!racing && !lateral))throw std::runtime_error(std::string("Easy Ride opening mismatch in ")+
            (racing?"event":"free roam")+", lateral "+std::to_string(int(lateral))+", direction "+std::to_string(int(direction)));
    }
    // These two grassy hills are scenery objects, outside the road's collision stream.
    check(!c.hill_feet.empty(),"missing Easy Ride hill edges");
    unsigned slopes=0;
    for(const auto& face:c.deck_faces){
        const auto& v=face.vertices;
        // The two original AD60 models each have these two summits.
        const auto high=std::ranges::min(v,{},&srf::Vertex::y);
        if(!face.bank || (high.y!=-2560 && high.y!=-2080))continue;
        const auto point=c.origin+Point{(v[0].x+v[1].x+v[2].x)/3.,(v[0].z+v[1].z+v[2].z)/3.};
        const auto y=c.datum+(v[0].y+v[1].y+v[2].y)/3.;
        auto hit=island.surface(point,y-72,1,true);
        if(!hit.dirt || std::abs(hit.y-y)>1)continue;
        driver.spawn(point,0);
        for(int t=0;t<12;++t)driver.step(0);
        const auto height=std::int16_t(driver.vehicle().body.word(0x20));
        check(height<island.surface(driver.position(),height,1,true).y,"car fell through an imported hill");
        ++slopes;
    }
    check(slopes>=6,"missing drivable imported hill faces");
    // Drive from the slope facing the fuel station to the lower summit.
    const auto foot=c.origin+Point{9632,-20021};
    const auto climb=Point{10432,-18048}-(foot-c.origin);
    driver.spawn(foot,std::uint16_t(std::lround(-std::atan2(climb.x,climb.z)*65536/6.28318530718)));
    const auto start_y=std::int16_t(driver.vehicle().body.word(0x20));
    for(int i=0;i<50;++i){
        driver.step(0x10);
        const auto y=std::int16_t(driver.vehicle().body.word(0x20));
        const auto ground=island.surface(driver.position(),y,1,true);
        check(!driver.recovered && y<ground.y && ground.y-y<160,"lost contact climbing Easy Ride");
    }
    check(std::int16_t(driver.vehicle().body.word(0x20))<start_y-280 && distance(driver.position(),foot)>1200,
          "could not drive up the fuel station hill");
    for(auto x:{-14300.,-10930.}){
        const auto point=c.origin+Point{x,-13568};
        const auto a=island.surface(point-Point{100,0},c.datum-2100,1,true);
        const auto b=island.surface(point+Point{100,0},c.datum-2100,1,true);
        check(a.dirt && b.dirt && std::abs(a.y-b.y)==50,"crest bank did not follow the mesh");
        driver.spawn(point,0);
        for(int t=0;t<10;++t)driver.step(0,{},&c);
        const auto& wheels=driver.vehicle().wheels;
        const auto y=[&](int i){return std::int16_t(wheels[i].word(0x20));};
        check((y(0)+y(3)-y(1)-y(2))*(b.y-a.y)>0,"wheel bank reversed");
    }
    std::cout<<"Easy Ride ramp, adjacent rails in both directions, race closure and both crest bank slopes passed\n";
    driver.spawn(c.parking(),0);
    check(session.enter_circuit(0,driver),"could not re-enter");
    for(unsigned i=0;i<3*hz;++i)session.advance_race(driver,driver.position());
    // Drive both laps using the same fixed-step physics and event state as the game.
    std::array<unsigned,3> rival_finish{};
    bool reset=false;
    for(unsigned i=0;i<12*60*hz && session.race;++i){
        const auto previous=driver.position();
        const auto& race=*session.race;
        if(race.finished){session.advance_race(driver,previous);continue;}
        if(!reset && race.passed>c.count+2){
            const auto before=race;
            session.reset(driver);
            const auto point=island.roads[c.first+race.passed%c.count].a;
            check(distance(driver.position(),point)<2 && session.countdown()==3*hz,"wrong event reset gate");
            for(unsigned t=0;t<3*hz;++t){
                check(session.countdown()==3*hz-t,"recovery countdown skipped");
                session.advance_race(driver,point);
            }
            check(race.passed==before.passed && race.ticks==before.ticks && race.rival_progress==before.rival_progress &&
                  distance(race.opponent(island,0).p,before.opponent(island,0).p)<1,"reset moved opponents or lost lap");
            reset=true;continue;
        }
        const auto goal=island.on_circuit(0,race.progress+1350.).p-previous;
        const double yaw=driver.vehicle().body.word(0x24)*6.28318530718/65536.;
        const double steer=std::remainder(std::atan2(goal.x,goal.z)+yaw,6.28318530718);
        const auto speed=std::abs(std::int16_t(driver.vehicle().body.word(0x4a)));
        driver.step((std::abs(steer)>.3 && speed>80) || speed>145?0x40:0x10,
            std::int16_t(std::clamp(steer*95000.,-32767.,32767.)),&c);
        if(driver.recovered)std::cerr<<"Crash at "<<race.passed<<" xy "<<previous.x<<","<<previous.z<<"\n";
        check(!driver.recovered,"circuit driver crashed");
        session.advance_race(driver,previous);
        for(unsigned slot=0;slot<3;++slot)
            if(!rival_finish[slot] && race.rival_progress[slot]>=2*c.length)rival_finish[slot]=race.ticks;
    }
    if(session.race){
        const auto& g=island.roads[c.first+session.race->passed%c.count];
        auto local=driver.position()-c.origin;
        std::cerr<<"local "<<local.x<<","<<local.z<<" yaw "<<driver.vehicle().body.word(0x24)<<" speed "<<std::int16_t(driver.vehicle().body.word(0x4a))<<" gate a "<<g.a.x<<","<<g.a.z<<" b "<<g.b.x<<","<<g.b.z<<" y "<<std::int16_t(driver.vehicle().body.word(0x20))<<" gate y "<<island.deck(g.b,g,1)<<"\n";
    }
    if(session.race)std::cerr<<"Stalled at gate "<<session.race->passed<<" of "<<2*c.count<<" progress "<<session.race->progress<<" car "<<driver.position().x<<","<<driver.position().z<<"\n";
    check(reset && !session.race && session.profile.circuit_best[0] && session.profile.xp>=200,"two-lap native race failed");
    std::cout<<"Easy Ride: two native laps in "<<session.profile.circuit_best[0]/double(hz)<<" s, "<<session.notice<<"\n";
    for(unsigned i=0;i<3;++i)if(rival_finish[i])
        std::cout<<"Easy Ride rival "<<i+1<<" finished in "<<rival_finish[i]/double(hz)<<" s\n";
    session.profile.xp=3900;
    check(session.start(star_run),"start quarry");
    session.tick(island.gates[star_run].front());
    session.reset(driver);
    for(unsigned t=0;t<3*hz;++t)session.tick(session.target());
    check(session.active==star_run && session.gate==1 && session.elapsed==1 && !session.countdown() &&
        distance(driver.position(),island.gates[star_run].front())<2,"timed event lost checkpoint on reset");
    std::cout<<circuit_count<<" source layouts, "<<std::accumulate(island.circuits.begin(),island.circuits.end(),0u,[](unsigned n,const auto& circuit){return n+unsigned(circuit.ramps.size());})<<" public ramps, eight XP levels, and both prior save formats verified\n";
    std::cout<<"Easy Ride re-entry, below-deck rescue, lap two reset and timed checkpoint reset passed\n";
}
void driving_boost(const srf::Rom& rom,const Island& island){
    const auto& easy=island.circuits[0];
    for(bool circuit:{false,true}){
        Session s{island,{}};
        Drive car(rom,island,s.profile);
        const auto* course=circuit?&easy:nullptr;
        if(circuit){
            check(s.grid_party(0,car),"draft grid");
            s.race->countdown=0;
        }else car.spawn({0,-4900},0);
        for(int i=0;i<14;++i)car.step(0x410,0,course);
        for(int i=0;i<12;++i)car.step(0x10|srf::drift_button,11000,course);
        const auto reserve=car.boost_left();
        check(car.vehicle().drift_charge_ticks==12 && !car.drift_reward(),"drift charged without release");
        car.step(0x10,0,course);
        check(car.drift_reward() && car.boost_left()==reserve+18,"missing or duplicate powerslide refill");
        const auto paid=car.boost_left();
        car.step(0x10,0,course);
        check(car.boost_left()<=paid+1,"drift paid twice");
    }
    Session s{island,{}};
    Drive car(rom,island,s.profile);
    // Even on Bonus Trax, Adventure cars must be able to spend and earn fuel.
    for(const auto& course:island.circuits){
        const auto& start=course.grid.front();
        car.spawn(start.p,start.yaw,int(start.y));
        for(unsigned t=0;t<hz;++t)car.step(0x410,0,&course);
        check(car.boost_left()<384,"Adventure car inherited unlimited boost");
    }
    check(s.grid_party(0,car),"slipstream grid");
    auto& r=*s.race;
    r.countdown=0;r.ticks=1;
    const auto center=island.on_circuit(0,0.);
    car.spawn(center.p,center.yaw,int(center.y));
    for(int i=0;i<14;++i)car.step(0x410,0,&easy);
    // Keep an AI car just ahead on the Easy Ride starting straight.
    r.rivals[2].speed=325.;r.rivals[2].lane=0;
    for(unsigned i=1;i<=srf::draft_required_ticks;++i){
        const auto previous=car.position();
        car.step(0x10,0,&easy);
        r.advance_gates(island,previous,car.position(),int(easy.datum));
        r.rival_progress[2]=r.progress+950.;
        const auto before=car.boost_left();
        s.draft(car);
        const bool ready=i==srf::draft_required_ticks;
        check(car.drafting()==ready && car.boost_left()==before+(ready?3:0),"AI drafting threshold or refill");
    }
    car.step(0x410,0,&easy);
    const auto spent=car.boost_left();s.draft(car);
    check(car.drafting() && car.boost_left()==spent,"drafting cancelled boost cost");
    r.rivals[2].speed=0;s.draft(car);
    check(!car.vehicle().draft_ticks,"parked rival gave draft");
    auto& front=r.guests[2];
    const auto reject=[&](int side,int dy,int forward,int yaw){
        front=s.snapshot(car);front.x+=side;front.z+=forward;front.y+=dy;front.yaw+=yaw;
        s.draft(car);
        check(!car.vehicle().draft_ticks,"invalid slipstream");
    };
    reject(440,0,900,0);reject(0,300,900,0);reject(0,0,900,32768);
    reject(0,0,65536+900,0);reject(0,0,-900,0);
    std::cout<<"Drafting behind AI, rebased coordinates, boost cost and drift refills passed\n";
}
void passing(const srf::Rom& rom,const Island& island){
    for(bool circuit:{true,false}){
        Session s{island,{}};Drive d(rom,island,s.profile);
        if(circuit){check(s.grid_party(0,d),"passing grid");s.race->countdown=0;}
        else check(s.start(sound_sprint),"passing sprint");
        auto& along=circuit?s.race->rival_progress:s.sprint->rival_progress;
        auto& cars=circuit?s.race->rivals:s.sprint->rivals;
        const auto at=[&](double progress){return circuit?island.on_circuit(0,progress):island.on_sprint(sound_sprint,progress,0);};
        const auto lead=at(7200.);
        d.spawn(lead.p,lead.yaw,int(lead.y));
        along={14500.,21000.,4400.};cars[2].lane=0;cars[2].speed=315.;
        bool clear=false;
        for(unsigned t=0;t<3*hz;++t){
            const int last=cars[2].lane;
            if(circuit)s.advance_race(d,d.position());else s.tick(d.position(),&d);
            check(std::abs(cars[2].lane-last)<=55,"instantaneous passing move");
            if(std::abs(along[2]-7200.)<270)clear=std::abs(cars[2].lane)>=250;
        }
        check(clear && along[2]>9500 && std::abs(cars[2].lane)<100,"AI did not clear the player and merge");
        // A slower AI ahead and a third car alongside occupy two lanes.
        // Wait when the player fills the remaining one, then take that gap.
        const auto block=circuit?island.on_circuit(0,6000.,-390.):island.on_sprint(sound_sprint,6000.,390.);
        d.spawn(block.p,block.yaw,int(block.y));
        cars={};along={6750.,6000.,6000.};
        cars[0].speed=80.;cars[1].lane=-390;cars[1].speed=cars[2].speed=420.;
        const auto step=[&]{if(circuit)s.advance_race(d,d.position());else s.tick(d.position(),&d);};
        step();
        check(cars[2].speed<400 && !cars[2].lane && along[2]<along[0],"AI forced a blocked pass");
        const auto start=at(0.);
        d.spawn(start.p,start.yaw,int(start.y));
        for(unsigned t=0;t<2*hz && along[2]<along[0];++t)step();
        check(along[2]>along[0] && cars[2].lane>=250,"AI failed to pass a slower rival on the open side");
    }
    std::cout<<"Circuit and sprint AI waited for a gap, passed the player and other AI, and merged\n";
}
void opponent_pace(const srf::Rom& rom,const Island& island){
    Profile stock,veteran;
    veteran.xp=3900;
    auto tuned=veteran;tuned.tiers.fill(3);
    // Measure the actual race update, keeping the local car on its grid slot.
    const auto finish=[&](unsigned track,const Profile& profile){
        Session session{island,profile};
        Drive car(rom,island,session.profile);
        const bool circuit=track<circuit_count;
        if(circuit)check(session.grid_party(track,car),"pace test circuit locked");
        else{
            if(sprint_events[track-circuit_count]==grand_tour){
                session.profile.best.fill(1);session.profile.circuit_best.fill(1);session.profile.records.fill(350);
            }
            check(session.start(sprint_events[track-circuit_count]),"pace test sprint locked");
        }
        const double length=circuit?2*island.circuits[track].length:island.sprints[track-circuit_count].length();
        while(session.countdown())session.advance_race(car,car.position());
        std::array<unsigned,3> times{};
        for(unsigned t=1;t<=700*hz;++t){
            if(circuit)session.advance_race(car,car.position());
            else session.tick(car.position());
            for(unsigned i=0;i<times.size();++i){
                const double along=circuit?session.race->rival_progress[i]:session.sprint_distance(i);
                if(!times[i] && along>=length)times[i]=t;
            }
            if(std::ranges::all_of(times,[](unsigned n){return n!=0;}))return times;
        }
        for(unsigned i=0;i<3;++i){
            const auto& car=circuit?session.race->rivals[i]:session.sprint->rivals[i];
            std::cerr<<"rival "<<i<<" along "<<(circuit?session.race->rival_progress[i]:session.sprint_distance(i))
                     <<" / "<<length<<" lane "<<car.lane<<" speed "<<car.speed<<"\n";
        }
        throw std::runtime_error("opponent never finished on course "+std::to_string(track));
    };
    const auto first=finish(0,stock);
    check(first[2]>55*hz && first[2]<75*hz && first[2]<first[1] && first[1]<first[0],"Easy Ride starter field");
    // Test Run has a long gap in the steering data. Check all three lanes
    // between gates, where a straight interpolation used to cross the infield.
    const auto& practice=island.circuits[test_run];
    const auto& gap=island.roads[practice.first+1];
    for(double d=0;d<distance(gap.a,gap.b);d+=200.)for(double lane:{270.,-230.,90.}){
        const auto pose=island.on_circuit(test_run,gap.chainage+d,lane,true);
        check(practice.pavement(pose.p,pose.y).has_value(),"Test Run rival left the road");
    }
    for(unsigned track=0;track<circuit_count+sprint_count;++track){
        const auto experienced=finish(track,veteran),upgraded=finish(track,tuned);
        for(unsigned i=0;i<3;++i)check(upgraded[i]<experienced[i],"upgrades did not improve opponent pace");
        if(track==0){
            check(experienced[2]<first[2] && upgraded[2]>47*hz,"level scaling or unreachable pace");
            std::cout<<"Easy Ride leader, stock level 1 / 8 and tuned 8: "<<first[2]/double(hz)<<" / "
                     <<experienced[2]/double(hz)<<" / "<<upgraded[2]/double(hz)<<" s\n";
        }else if(track==unsigned(srf::CourseId::big_ravine)){
            check(std::ranges::min(upgraded)>93*hz,"Big Ravine leader beat the reference drive");
        }else if(track==unsigned(srf::CourseId::kasumi_loop)){
            check(std::ranges::min(upgraded)>81*hz,"Kasumi leader beat the reference drive");
        }else if(track>=circuit_count){
            // Clean, fully upgraded Coupé runs in physics ticks, in sprint order.
            constexpr unsigned clean[]{344,407,396,1615,3495};
            static_assert(std::size(clean)==sprint_count);
            check(std::ranges::min(upgraded)>clean[track-circuit_count],"sprint leader beat the reference drive");
        }
    }
    // Isolate each line so a faster engine cannot hide an ineffective tire or boost tier.
    const auto measure=[](const Profile& p,Difficulty mode=Difficulty::standard){
        RivalDriver r;
        auto setup=p.rival_setup();
        setup.difficulty=mode;
        const auto straight=[&](RivalDriver::Leg leg){return r.advance(setup,2,leg,0.,0.);};
        double peak=0;
        for(unsigned t=0;t<45*hz;++t)peak=std::max(peak,straight(RivalDriver::opening_lap));
        const double cruise=r.speed;
        const auto spent=r.boost_used;
        for(unsigned t=0;t<45*hz;++t)straight(RivalDriver::final_lap);
        check(spent && r.boost_used>=spent*2 && r.speed==cruise,"boost did not last into lap two or never ran out");
        const auto total=r.boost_used;
        for(unsigned t=0;t<2*hz;++t)r.advance(setup,2,RivalDriver::final_lap,.25,.25);
        check(r.speed<cruise && r.boost_used==total,"failed to slow for corner");
        return std::array<double,upgrade_count>{double(total),peak,r.speed,cruise};
    };
    const auto base=measure(stock);
    check(measure(stock,Difficulty::relaxed).back()<base.back() &&
          measure(stock,Difficulty::expert).back()>base.back(),"difficulty did not affect rival speed");
    for(auto line:{engine,tires,boost_duration,boost_power}){
        auto p=stock;
        for(unsigned tier=1;tier<=3;++tier){
            const auto prior=measure(p);
            p.tiers[line]=tier;
            const auto current=measure(p);
            check(current[line]>prior[line],"rival upgrade tier had no effect");
            if(line==engine)check(std::abs(current[engine]/base[engine]-1.-p.bonus(engine)/200.)<.001,
                                  "rival matched more or less than half the engine bonus");
        }
    }
}
}
int wmain() try {
    using namespace srf::adventure;
    const auto path=_wgetenv(L"SRF_ROM");
    if(!path)return 77;
    const auto rom=srf::Rom::load(path);
    Island island(rom);
    for(auto e:missions){
        Session run{island,{}};
        run.profile.xp=3900;
        Drive car(rom,island,run.profile);
        const auto& route=island.sprints[sprint_index(e)];
        const auto start=route.path.front();
        check(island.nearest_site(start,1450)==ferry+unsigned(e) &&
              !island.parking_at(start) && !island.arena_at(start),"mission start inaccessible");
        const auto dest=ferry+unsigned(e),gold=island.gold_time(dest);
        check(!run.medal(dest,0) && run.medal(dest,gold)==3 && run.medal(dest,gold+1)==2 &&
              run.medal(dest,gold*5/4+1)==1,"medal thresholds");
        run.difficulty=Difficulty::relaxed;
        const auto slow=run.deadline(e);
        run.difficulty=Difficulty::expert;
        const auto fast=run.deadline(e);
        run.difficulty=Difficulty::standard;
        check(fast<run.deadline(e) && run.deadline(e)<slow,"mission difficulty limits");
        check(run.start(e),"mission refused");
        for(unsigned t=0;t<=run.deadline(e) && !run.pursuit_finished();++t)run.tick(start);
        check(run.pursuit_finished() && !run.pursuit->won && !run.profile.best[e] && !run.profile.credits &&
              (e!=avalanche && e!=eruption || run.elapsed<run.deadline(e)),"stationary driver escaped");
        run.cancel();
        check(run.start(e),"mission retry");
        run.reset(car);
        while(run.countdown())run.tick(car.position(),&car);
        const auto ticks=tour(island,car,route.path,&run);
        std::cout<<event_names[e]<<" stock "<<ticks<<" limit "<<run.deadline(e)<<" gate "<<run.gate<<" "<<run.notice<<"\n";
        check(run.profile.best[e] && run.profile.credits==500,"stock mission not finished");
    }
    social_party(island);
    living_island(rom,island);air_rescue(rom,island);career(island);road_skills(rom,island);properties(rom,island);reversing(rom,island);fleet(rom,island);drive_banks(rom,island);circuits(rom,island);shoulders(rom,island);
    driving_boost(rom,island);passing(rom,island);opponent_pace(rom,island);
    {
        const auto& easy=island.circuits[0];
        const auto pump=easy.origin+Point{-23808,10432};
        check(std::abs(island.ground(pump)-easy.grid[0].y)<70,"forecourt under Easy Ride pumps");
        Profile stock;Drive car(rom,island,stock);
        car.spawn(pump+Point{1450,0},16384);
        for(int i=0;i<55;++i){
            car.step(0x10);
            check(car.position().x>pump.x && !car.recovered,"drove through Easy Ride fuel pump");
        }
        check(car.position().x<pump.x+500,"missed Easy Ride fuel pump");
        for(const auto& c:island.circuits)check(!c.walls.empty(),"missing original circuit boundaries");
    }
    {
        Traffic traffic;
        const Point observer{1800,-2100};
        bool bus=false,truck=false,compact=false,waited=false,crossed=false;
        for(unsigned tick=0;tick<60*hz;++tick){
            const auto clock=tick%(21*hz);
            traffic.step(island,observer,clock,true);
            check(!traffic.cars().empty() && traffic.cars().size()<=40,"empty or unbounded traffic");
            for(const auto& car:traffic.cars()){
                const auto& road=island.roads.at(car.road);
                check(road.venue<0 && road.road!=access_road,"traffic entered a race or driveway");
                bus|=car.type==RoadVehicle::bus;truck|=car.type==RoadVehicle::truck;compact|=car.type==RoadVehicle::compact;
                if(road.road==bridge)crossed=true;
                if(clock>=12*hz && std::abs(car.p.x)<1000){
                    check(car.p.z+car.length()<river_south || car.p.z-car.length()>river_north,"traffic on raised bridge");
                    if(car.speed<5 && std::abs(car.p.z-7120)<2200)waited=true;
                }
            }
        }
        check(compact && bus && truck && waited && crossed,"missing traffic mix or bridge queue");
        traffic.step(island,observer,0,false);
        check(traffic.cars().empty(),"traffic in event");
        Profile profile;Drive player(rom,island,profile);
        player.spawn({0,-5100},0);
        Motorist obstacle;obstacle.p={0,-3300};obstacle.forward={0,1};obstacle.y=island.deck(obstacle.p,quay,1);
        for(int i=0;i<45;++i){
            player.step(0x10,{},nullptr,nullptr,std::span(&obstacle,1));
            check(player.position().z<obstacle.p.z,"drove through traffic");
        }
        check(player.position().z>-4150,"did not reach traffic");
        std::cout<<"Traffic: three models, bridge queue and crossing, collision and event exclusion passed\n";
    }
    {
        Session hunt{island,{},std::nullopt,0,0,{}};
        Drive car(rom,island,hunt.profile);
        for(unsigned i=0;i<pickups.size();++i){
            const auto& item=pickups[i];
            if(i<7)check(island.district(item.p)==i,"coin in wrong region");
            if(island.water(item.p)){
                check(i==10,"land pickup under water");
                continue;
            }
            car.spawn(item.p,0);
            if(item.kind==Find::ring){
                check(!hunt.collect(car,car.position()),"ring collected without a jump");
                car.spawn(item.p-Point{0,7900},0);
                for(int t=0;t<150 && !hunt.profile.collected(i);++t){
                    auto old=car.position();
                    car.step(0x10);
                    hunt.collect(car,old);
                }
                if(!hunt.profile.collected(i))throw std::runtime_error("missed jump "+std::to_string(i));
            }else check(hunt.collect(car,car.position()),"missed roadside pickup");
            check(!hunt.collect(car,car.position()),"double collectible reward");
        }
        const auto path=std::filesystem::temp_directory_path()/("collection-"+std::to_string(GetCurrentProcessId())+".sav");
        hunt.profile.save(path);
        check(Profile::load(path)==hunt.profile && hunt.profile.credits==700 && hunt.profile.xp==300,"lost collection");
        hunt.profile.xp=250;hunt.profile.fleet=1u<<skimmer;
        const auto falls=pickups[10].p;
        car.spawn(falls-Point{0,1450},0);
        check(car.switch_to(skimmer),"no approach to the falls by water");
        for(int t=0;t<45 && !hunt.profile.collected(10);++t){
            const auto p=car.position();car.step(0x10);hunt.collect(car,p);
        }
        check(hunt.profile.collected(10) && hunt.profile.credits==750,"missed gem by waterfall");
        Front f;f.advance(72*hz,{},0);
        check(f.haze>.9 && !f.rain,"missing haze before front");
        f.advance(145*hz,{},0);const auto anchor=f.center;
        f.advance(145*hz+1,{15000,0},2);
        check(f.funnel==1 && f.rain==1 && distance(anchor,f.center)<50,"funnel should drift independently");
        f.advance(239*hz,{},0);
        check(!f.funnel && !f.rain && !f.haze,"storm did not clear");
        std::filesystem::remove(path);
        std::cout<<"Seven regional coins, four gems including waterfall by boat, three real jumps, save and storm cycle passed\n";
    }
    {
        Party host,guest,second;
        const unsigned port=open_loopback(host);
        check(guest.open(false,true,port) && second.open(false,true,port),"party loopback");
        Session a{island,{},std::nullopt,0,0,{}},b{island,{},std::nullopt,0,0,{}};
        Drive lead(rom,island,a.profile),follow(rom,island,b.profile);
        lead.sync_bridge(36*hz);
        follow.spawn(island.sites[marina],0);
        SharedWorld weather,remote;
        static_assert(island_hour(0)==9 && island_hour(180*hz)==12 && island_hour(540*hz)==18 &&
                      island_hour(720*hz)==0 && island_hour(900*hz)==6 && island_hour(day_ticks)==9);
        weather.tick=145*hz;
        weather.schedule.rail=train_course.duration;
        weather.schedule.flight=60*hz;
        weather.front.advance(weather.tick,lead.position(),lead.heading());
        const Point inland=island.sites[quarry];
        const std::array players{lead.position(),follow.position(),inland};
        SharedWorld distant;
        auto away=b.snapshot(follow);away.x=int(inland.x);away.z=int(inland.z);
        b.profile.xp=3900;b.profile.tiers.fill(3); // Mixed party: levels 1, 8 and 1.
        weather.traffic.step_near(island,players,lead.bridge_clock());
        unsigned starts=0,command=0;
        auto exchange=[&](auto ready){
            for(int n=0;n<100 && !ready();++n){
                host.update(a.snapshot(lead),&weather,a.race_frame());
                if(auto next=guest.update(b.snapshot(follow),&remote,b.race_frame())){++starts;command=next->destination;}
                second.update(away,&distant);Sleep(10);
            }
            if(!ready())std::cerr<<"party sizes "<<host.size()<<" "<<guest.size()<<" "<<second.size()
                <<" starts "<<starts<<" lead "<<lead.position().x<<","<<lead.position().z
                <<" guest "<<follow.position().x<<","<<follow.position().z<<"\n";
            check(ready(),"party message timeout");
        };
        const auto check_wake_and_pass=[&]{
            const bool circuit=a.race.has_value();
            const auto pose=[&](double along){
                return circuit?island.on_circuit(0,along):island.on_sprint(sound_sprint,along,0);
            };
            const auto spawn=[](Drive& d,TrackPose at){d.spawn(at.p,at.yaw,int(at.y));};
            // Swap which peer is in the wake. Use matched cars and wait for
            // each distinct position to traverse both loopback sockets.
            const auto tiers=b.profile.tiers;
            b.profile.tiers.fill(0);
            spawn(lead,pose(circuit?950.:0.));spawn(follow,pose(circuit?0.:950.));
            const auto* road=circuit?&island.circuits[0]:nullptr;
            const auto sync=[&]{
                exchange([&]{return distance(guest.drivers[0].pose().p,lead.position())<2 &&
                    distance(host.drivers[guest.seat()].pose().p,follow.position())<2;});
                a.peers(host);b.peers(guest);
            };
            for(unsigned t=0;t<14+srf::draft_required_ticks;++t){
                const auto input=t<14?0x410:0x10;
                lead.step(input,0,road);follow.step(input,0,road);
                if(t<14)continue;
                sync();
                auto& behind=circuit?follow:lead;
                const auto fuel=behind.boost_left();
                a.draft(lead,&host);b.draft(follow,&guest);
                if(t+1==14+srf::draft_required_ticks)
                    check(behind.drafting() && behind.boost_left()==fuel+3,"missing LAN slipstream refill");
            }
            b.profile.tiers=tiers;
            if(!circuit && !a.sprint)return; // Only the two human drivers in free roam.
            // Put a guest on the racing line and let the host steer a CPU past.
            spawn(lead,pose(0));spawn(follow,pose(7200));sync();
            auto& along=circuit?a.race->rival_progress:a.sprint->rival_progress;
            auto& cars=circuit?a.race->rivals:a.sprint->rivals;
            along[2]=4400.;cars[2]={};cars[2].speed=315.;
            for(unsigned t=0;t<9;++t){
                if(circuit)a.advance_race(lead,lead.position());else a.tick(lead.position(),&lead);
            }
            exchange([&]{return guest.field.cars[2].progress==a.race_frame().cars[2].progress;});
            b.peers(guest);
            const auto x=circuit?a.race->opponent(island,2):a.sprint_opponent(2);
            const auto y=circuit?b.race->opponent(island,2):b.sprint_opponent(2);
            check(along[2]>7200 && std::abs(cars[2].lane)>=250 && distance(x.p,y.p)<2,
                  "host and guest did not see the same overtake");
        };
        exchange([&]{return guest.size()==3 && second.size()==3;});
        check(guest.seat()!=second.seat() && guest.seat() && host.size()==3,"duplicate seats");
        check(distance(host.drivers[guest.seat()].pose().p,follow.position())<2,"missing free drive car");
        const auto initial=weather.tick;
        for(auto t:{540*hz,720*hz,900*hz,day_ticks,initial}){
            weather.tick=t;
            exchange([&]{return remote.tick==t && distant.tick==t;});
            check(island_hour(weather.tick)==island_hour(remote.tick) && island_hour(distant.tick)==island_hour(t),
                  "party clocks diverged");
        }
        host.shared_pin=pack_pin(homes[4].bay());
        guest.shared_pin=pack_pin(island.sites[ember_view]);
        second.shared_pin=pack_pin(homes[5].exit);
        exchange([&]{return guest.drivers[0].pin==host.shared_pin &&
            host.drivers[guest.seat()].pin==guest.shared_pin && second.drivers[guest.seat()].pin==guest.shared_pin &&
            guest.drivers[second.seat()].pin==second.shared_pin;});
        const auto private_goal=b.waypoint;
        host.shared_pin=0;guest.shared_pin=pack_pin(inland);
        exchange([&]{return !guest.drivers[0].pin && second.drivers[guest.seat()].pin==guest.shared_pin;});
        check(b.waypoint==private_goal,"peer pin forced a detour");
        guest.shared_pin=0;
        follow.sync_bridge(unsigned(guest.drivers[0].bridge));
        check(lead.bridge_position()==follow.bridge_position() && !follow.bridge_position(),"party bridge mismatch");
        check(lead.ferry_clock()==follow.ferry_clock() && follow.ferry_clock()==36*hz,"return ferry direction lost");
        check(weather.schedule==remote.schedule && remote.schedule==distant.schedule &&
              remote.schedule.train().blocks() && distant.schedule.plane().forward.z<0,"late join lost active island routes");
        check(remote.tick==weather.tick && remote.front.funnel && remote.front.rain==weather.front.rain &&
              distance(remote.front.center,weather.front.center)<2,"storm phase or tornado diverged");
        check(!remote.traffic.cars().empty(),"guest has no traffic");
        check(!distant.traffic.cars().empty() && distant.tick==remote.tick &&
              std::ranges::all_of(distant.traffic.cars(),[&](const auto& car){return distance(inland,car.p)<50002;}),
              "distant guest did not receive the local traffic on the same clock");
        for(const auto& car:remote.traffic.cars()){
            const auto cars=weather.traffic.cars();
            const auto match=std::ranges::find(cars,car.id,&Motorist::id);
            check(match!=cars.end() && match->paint==car.paint && match->type==car.type &&
                  distance(match->p,car.p)<1 && distance(match->forward,car.forward)<.001 &&
                  std::abs(match->speed-car.speed)<1 && (match->speed<40)==(car.speed<40),"LAN traffic mismatch");
        }
        weather.traffic.step_near(island,players,lead.bridge_clock());
        weather.schedule.advance();
        weather.front.advance(++weather.tick,lead.position(),lead.heading());
        exchange([&]{return remote.tick==weather.tick && distant.tick==weather.tick;});
        check(remote.schedule==weather.schedule && distant.schedule==weather.schedule,"distant clocks diverged");
        check(std::ranges::any_of(remote.traffic.cars(),[](const auto& car){return distance(car.p,car.previous)>10;}),
              "network traffic froze");
        check(!guest.start(site_count) && !host.start(site_count+4),"guest started a race or unlocked a course");
        weather.traffic.step_near(island,{},0);
        weather.front.advance(++weather.tick,lead.position(),lead.heading());
        check(host.start(site_count),"group start");
        exchange([&]{return starts==1;});
        check(remote.traffic.cars().empty(),"stale visible traffic on group entry");
        check(command==site_count && a.grid_party(0,lead,&host) && b.grid_party(0,follow,&guest),"party grid");
        const RivalSetup mixed{3,{25,18,10,10}};
        check(a.race->setup==mixed && b.race->setup==mixed,"LAN field did not use the same averaged upgrades");
        exchange([&]{return host.drivers[guest.seat()].event==site_count && guest.drivers[0].event==site_count;});
        a.peers(host);b.peers(guest);
        check(distance(lead.position(),follow.position())>100 && starts==1,"duplicate spawn or repeat start");
        check(distance(a.race->opponent(island,guest.seat()-1).p,follow.position())<2 &&
              distance(b.race->opponent(island,guest.seat()-1).p,lead.position())<2,"humans not replacing CPU");
        for(unsigned t=0;t<6*hz;++t){
            a.advance_race(lead,lead.position());
            b.advance_race(follow,follow.position());
        }
        exchange([&]{return guest.field.cars[2].progress==a.race_frame().cars[2].progress;});
        b.peers(guest);
        b.advance_race(follow,follow.position());
        check(a.race->place<b.race->place,"stationary host and guest shared a position");
        check(b.race->remote && a.race->rival_progress[2]>0 && std::abs(a.race->rival_progress[2]-b.race->rival_progress[2])<1. &&
              a.race->rivals[2].boost_used==b.race->rivals[2].boost_used,"LAN circuit pace diverged");
        check_wake_and_pass();
        b.reset(follow);check(distance(follow.position(),island.circuits[0].grid[guest.seat()].p)<2,"reset to host");
        const auto& circuit=island.circuits[0];
        const auto finish=[&](Session& session,Drive& car){
            while(session.countdown())session.advance_race(car,car.position());
            unsigned awards=0;
            for(unsigned gate=session.race->passed;gate<2*circuit.count;++gate){
                const auto& leg=island.roads[circuit.first+gate%circuit.count];
                const auto end=leg.chainage+distance(leg.a,leg.b);
                const auto from=island.on_circuit(0,end-10),to=island.on_circuit(0,end+10);
                car.spawn(to.p,to.yaw,int(std::round(to.y)));
                awards+=session.advance_race(car,from.p);
            }
            check(session.race->finished && awards==1,"LAN circuit payout");
            const auto paid=session.profile;
            for(unsigned tick=0;tick<CircuitRace::celebration;++tick)
                check(!session.advance_race(car,car.position()),"duplicate LAN circuit payout");
            check(!session.race && session.profile==paid && island.parking_at(car.position())==0,"LAN bay return");
            check(session.waypoint==site_count+1,"LAN driver still routed to Easy Ride");
        };
        finish(b,follow);
        exchange([&]{return host.drivers[guest.seat()].finished==site_count && !host.drivers[guest.seat()].event;});
        a.peers(host);
        check(a.race->rival_progress[guest.seat()-1]>2*circuit.length,"lost guest finish");
        check(a.race->setup==mixed,"guest finish changed the host's competitors");
        check(distance(a.race->opponent(island,guest.seat()-1).p,follow.position())<2,"racing host lost returning guest");
        finish(a,lead);
        check(distance(lead.position(),follow.position())>200,"LAN finishers returned on top of each other");
        exchange([&]{return guest.drivers[0].finished==site_count && !guest.drivers[0].event;});
        host.start(0);exchange([&]{return starts==2;});
        check(!command,"cancel missing");
        exchange([&]{return host.drivers[guest.seat()].event==0;});
        check(host.start(sound_start),"host failed to book sprint");
        exchange([&]{return starts==3;});
        check(command==sound_start && a.start(sound_sprint,&host) && b.start(sound_sprint,&guest),"sprint start command");
        check(a.sprint->setup==b.sprint->setup && a.sprint->setup.bonus==mixed.bonus,"LAN sprint pace mismatch");
        a.reset(lead);b.reset(follow);
        exchange([&]{return host.drivers[guest.seat()].event==sound_start && guest.drivers[0].event==sound_start;});
        a.peers(host);b.peers(guest);
        check(distance(lead.position(),follow.position())>300 &&
              distance(a.sprint_opponent(guest.seat()-1).p,follow.position())<2,"LAN sprint lost guest grid spot");
        for(unsigned t=0;t<10*hz;++t){a.tick(lead.position());b.tick(follow.position());}
        exchange([&]{return guest.field.cars[2].progress==a.race_frame().cars[2].progress;});
        b.peers(guest);
        check(b.sprint->remote && a.sprint_distance(2)>0 && std::abs(a.sprint_distance(2)-b.sprint_distance(2))<1. &&
              a.sprint->rivals[2].boost_used>0 && a.sprint->rivals[2].boost_used==b.sprint->rivals[2].boost_used,
              "LAN sprint opponents diverged");
        check_wake_and_pass();
        for(auto p:island.gates[sound_sprint])a.tick(p,&lead);
        check(a.sprint->finished,"host did not finish sprint");
        exchange([&]{return guest.field.owner==guest.seat() && second.field.owner==guest.seat();});
        b.peers(guest);
        const auto last=b.sprint_distance(2);
        b.tick(follow.position(),&follow);
        check(!b.sprint->remote && b.sprint_distance(2)>last,"AI stalled after LAN host finished");
        std::cout<<"LAN host and guest drafted, passed and handed off the field after the finish\n";
        a.cancel();b.cancel();
        check_wake_and_pass();
        const auto seat=second.seat();
        second.leave();
        exchange([&]{return !guest.drivers[seat].pin && !host.drivers[seat].pin;});
        check(!second.shared_pin,"pin retained on disconnect");
        exchange([&]{return host.size()==2 && !host.drivers[guest.seat()].event && !host.drivers[0].event;});
        check(!host.start(jet_start),"low-level party admitted to runway");
        a.profile.xp=3900;
        exchange([&]{return (host.drivers[0].challenges & host.drivers[guest.seat()].challenges & (1<<jet_dash))!=0;});
        for(auto e:{ferry_dash,train_dash,jet_dash}){
            const auto dest=ferry+unsigned(e),serial=starts;
            const auto host_bux=a.profile.credits,guest_bux=b.profile.credits;
            check(host.start(dest),"LAN showdown start");
            exchange([&]{return starts>serial;});
            check(command==dest && a.start(e,&host) && b.start(e,&guest),"LAN showdown command");
            a.reset(lead);b.reset(follow);
            check(distance(lead.position(),follow.position())>300,"LAN showdown grid");
            while(a.countdown())a.tick(lead.position(),&lead);
            for(unsigned i=0;i<5;++i){
                lead.step(0x410,0);a.tick(lead.position(),&lead);
            }
            exchange([&]{return guest.drivers[0].event==dest && guest.drivers[0].progress==5;});
            b.peers(guest);
            check(!b.countdown() && a.pursuit_ticks()==b.pursuit_ticks(),"LAN showdown clock");
            weather.schedule.advance(e,a.showdown_clock());
            ++weather.tick;
            exchange([&]{return remote.tick==weather.tick;});
            check(weather.schedule==remote.schedule &&
                  (e!=train_dash || (remote.schedule.race_event==train_dash && remote.schedule.rail==a.showdown_clock())) &&
                  (e!=jet_dash || remote.schedule.flight==a.showdown_clock()),"LAN showdown schedule");
            for(unsigned t=0;t<challenge(e).duration;++t){
                lead.step(0x410,0);follow.step(0x410,0);
                a.tick(lead.position(),&lead);b.tick(follow.position(),&follow);
                weather.schedule.advance(e,a.showdown_clock());
                ++weather.tick;
                if(t==challenge(e).duration/2 || t+1==challenge(e).duration){
                    exchange([&]{return remote.tick==weather.tick;});
                    check(remote.schedule==weather.schedule && guest.drivers[0].bridge==int(lead.ferry_clock()),
                          "moving LAN rival diverged");
                    if(e==train_dash)check(remote.schedule.train().closed()==weather.schedule.train().closed(),
                                           "guest saw different crossing arms");
                }
            }
            std::cout<<"LAN "<<event_names[e]<<" host "<<a.notice<<" guest "<<b.notice<<" "<<a.elapsed<<" "<<b.elapsed
                     <<" progress "<<challenge(e).progress(lead.position())<<" "<<challenge(e).progress(follow.position())<<"\n";
            check(a.pursuit_finished() && b.pursuit_finished() && a.pursuit->won && b.pursuit->won &&
                  a.profile.credits==host_bux+300 && b.profile.credits==guest_bux+300,"LAN showdown prizes");
            for(unsigned t=0;t<CircuitRace::celebration;++t){a.tick(lead.position());b.tick(follow.position());}
            weather.schedule.advance();++weather.tick;
            exchange([&]{return remote.tick==weather.tick && host.drivers[guest.seat()].finished==dest && guest.drivers[0].finished==dest &&
                !host.drivers[guest.seat()].event && !host.drivers[0].event;});
            check(remote.schedule==weather.schedule && remote.schedule.race_event==event_count,"stale LAN race timing");
        }
        // Use the real start command, guest catch-up and result snapshots.
        // Solo route tests drive the paths, here we feed gates to separate the finishes.
        for(auto e:missions){
            const auto dest=ferry+unsigned(e),serial=starts;
            const auto cash=a.profile.credits,other=b.profile.credits;
            check(host.start(dest,Difficulty::expert),"host could not book mission");
            exchange([&]{return starts>serial;});
            check(command==dest && a.start(e,&host) && b.start(e,&guest),"mission start command");
            check(a.difficulty==Difficulty::expert && b.difficulty==a.difficulty,"guest difficulty");
            a.reset(lead);b.reset(follow);
            check(distance(lead.position(),follow.position())>250,"mission grid overlap");
            while(a.countdown())a.tick(lead.position(),&lead);
            for(unsigned i=0;i<5;++i)a.tick(lead.position(),&lead);
            exchange([&]{return guest.drivers[0].event==dest && guest.drivers[0].progress==5;});
            b.peers(guest);
            check(!b.countdown() && a.pursuit_ticks()==b.pursuit_ticks() &&
                  distance(a.challenger(),b.challenger())<1,"guest mission clock");
            for(auto p:island.gates[e])a.tick(p,&lead);
            exchange([&]{return guest.drivers[0].finished==dest;});
            check(a.pursuit_finished() && a.pursuit->won && a.profile.credits==cash+700 &&
                  b.profile.credits==other,"host Expert bonus or guest paid early");
            if(e==delivery){
                follow.crashed=true;
                for(unsigned i=0;i<hz;++i)b.tick(follow.position(),&follow);
                follow.crashed=false;
                check(!b.pursuit->cargo && !b.pursuit->won && a.pursuit->cargo==100,"shared cargo damage");
            }else{
                for(auto p:island.gates[e])b.tick(p,&follow);
                check(b.pursuit->won,"guest lost mission after host finished");
            }
            check(b.pursuit_finished(),"guest mission result missing");
            for(unsigned i=0;i<CircuitRace::celebration;++i){a.tick(lead.position());b.tick(follow.position());}
            exchange([&]{return !host.drivers[guest.seat()].event && !guest.drivers[0].event;});
            check(a.profile.credits==cash+700 && b.profile.credits==other+(e==delivery?0:700),"mission double payout");
        }
        std::cout<<"LAN Expert missions shared clocks, independent finishes, cargo damage and payouts\n";
        // Both machines independently pass the same camera at different
        // speeds. Repeated snapshots must never grant the other driver's payout.
        const auto pass=[&](Session& s,Drive& car,unsigned button){
            car.spawn(challenges[0].start-Point{0,6000},0);
            for(unsigned t=0;t<70 && !s.skills.result_ticks;++t){
                const auto prev=car.position();car.step(button,0);s.freestyle(car,prev,{});
            }
            check(s.skills.result_ticks && s.skills.earned,"LAN camera run");
            for(unsigned i=0;i<2*hz;++i)s.skills.update({{},{0,300}},s.profile);
        };
        const auto cash=a.profile.credits,guest_cash=b.profile.credits;
        pass(a,lead,0x10);pass(b,follow,0x410);
        exchange([&]{return guest.drivers[0].records==a.profile.records && host.drivers[guest.seat()].records==b.profile.records &&
            guest.drivers[0].chain==a.skills.total() && host.drivers[guest.seat()].score==b.skills.score;});
        check(a.skills.score!=b.skills.score && a.skills.points && b.skills.points,"LAN scores merged");
        for(unsigned t=0;t<3*hz;++t){a.skills.update({},a.profile);b.skills.update({},b.profile);}
        exchange([&]{return guest.drivers[0].banked && host.drivers[guest.seat()].banked;});
        check(a.profile.credits==cash+int(a.skills.earned*50+a.skills.bux) &&
              b.profile.credits==guest_cash+int(b.skills.earned*50+b.skills.bux),"LAN double payout");
        std::cout<<"LAN host and guest exchanged independent records, active and banked skill scores\n";
        // Drive up to both barns. Unlock and fit cars locally, without
        // transferring the host's discovery, build or mechanic receipt.
        for(auto barn:barns){
            auto& driver=barn.car==pine_scout?lead:follow;
            auto& player=barn.car==pine_scout?a:b;
            auto& other=barn.car==pine_scout?b:a;
            driver.spawn(barn.door-Point{3200,0},49152);
            for(unsigned tick=0;tick<6*hz && !player.profile.owns(barn.car);++tick){
                const auto before=driver.position();
                driver.step(0x10);player.collect(driver,before);
            }
            check(!other.profile.owns(barn.car) && driver.switch_to(barn.car),"LAN barn approach or shared unlock");
        }
        a.profile.cars[pine_scout].trim={off_road,3,2,1};
        b.profile.cars[dusk].trim={street,6,3,2};
        a.profile.credits+=350;
        check(a.profile.upgrade(engine),"host workshop purchase");
        lead.apply_upgrades();
        exchange([&]{return guest.drivers[0].model==pine_scout && host.drivers[guest.seat()].model==dusk;});
        const auto& scout=guest.drivers[0];
        const auto& wedge=host.drivers[guest.seat()];
        check(Trim::unpack(scout.trim)==a.profile.trim() && Trim::unpack(wedge.trim)==b.profile.trim() &&
            scout.bonus[engine]==10 && wedge.bonus[engine]==30,"LAN free roam customization");
        check(lead.switch_to(coupe) && follow.switch_to(coupe),"return to Coupe");
        a.profile.cars[coupe].trim={rally,2,3,1};
        b.profile.cars[coupe].trim={drift,7,1,3};
        exchange([&]{return guest.drivers[0].model==coupe && host.drivers[guest.seat()].model==coupe;});
        check(scout.trim==a.profile.trim().pack() && wedge.trim==b.profile.trim().pack() &&
              !scout.bonus[engine] && scout.trim!=wedge.trim,"same chassis shared trim or upgrades");
        std::cout<<"LAN barn approaches, different and matching cars, personal trim and upgrades passed\n";
        check(!a.fast_travel(lead,4) && !b.fast_travel(follow,5),"unowned travel");
        a.profile.garages|=1u<<4;b.profile.garages|=1u<<5;
        const auto wallet_a=a.profile,wallet_b=b.profile;
        const auto waiting=follow.position();
        check(a.fast_travel(lead,4) && !b.fast_travel(follow,4),"host travel ownership");
        exchange([&]{return distance(guest.drivers[0].pose().p,homes[4].exit)<2;});
        check(distance(follow.position(),waiting)<1 && b.fast_travel(follow,5),"pulled guest across island");
        exchange([&]{return distance(host.drivers[guest.seat()].pose().p,homes[5].exit)<2;});
        check(distance(lead.position(),homes[4].exit)<2 && a.profile==wallet_a && b.profile==wallet_b,"travel changed career");
        check(a.start(ferry_dash) && !a.fast_travel(lead,0),"travel during event");a.cancel();
        std::cout<<"LAN pins, relay, disconnect and independent garage travel passed\n";
        // Bring two independent careers to the Whitecap start. Only the guest
        // still needs an aviation medal after the rally.
        for(auto* p:{&a.profile,&b.profile}){
            p->circuit_best[0]=p->circuit_best[6]=100;
            p->best[sound_sprint]=200;
            for(unsigned i:{3,9,10,11,12,13})p->records[i]=350;
        }
        b.profile.records[13]=0;
        a.profile.cars[classic_gt].trim={rally,2,1,2};
        b.profile.cars[drift_rs].trim={drift,7,2,1};
        check(lead.switch_to(classic_gt) && follow.switch_to(drift_rs),"cup prize selection");
        for(auto e:{snow_rally,grand_tour}){
            const auto dest=ferry+unsigned(e),serial=starts;
            if(e==grand_tour){
                exchange([&]{return (host.drivers[0].challenges&(1<<grand_tour)) &&
                    !(host.drivers[guest.seat()].challenges&(1<<grand_tour));});
                check(!host.start(dest) && !b.profile.all_cups(),"locked guest admitted to finale");
                b.profile.fleet|=1u<<tern;
                const auto& c=challenges[13];
                const auto v=c.forward();
                follow.spawn(c.start-v*8000.,std::uint16_t(int(-std::atan2(v.x,v.z)*65536./6.28318530718)));
                check(follow.switch_to(tern),"guest aircraft");
                for(unsigned t=0;t<300 && !b.skills.result_ticks;++t){
                    const auto prev=follow.position();follow.step(0x410,0);b.freestyle(follow,prev,{});
                    if(t%12==0){
                        host.update(a.snapshot(lead),&weather,a.race_frame());
                        guest.update(b.snapshot(follow),&remote,b.race_frame());
                    }
                }
                check(b.profile.all_cups() && b.waypoint==finale_start && b.skills.earned,"guest finale unlock");
                exchange([&]{const auto& peer=host.drivers[guest.seat()];
                    return peer.records==b.profile.records && peer.model==tern && peer.trim==0 && peer.score==b.skills.score;});
                check(follow.switch_to(drift_rs),"return to prize car");
            }
            exchange([&]{return (host.drivers[0].challenges & host.drivers[guest.seat()].challenges & (1<<e)) &&
                host.drivers[guest.seat()].model==drift_rs && guest.drivers[0].model==classic_gt;});
            const int cash_a=a.profile.credits,cash_b=b.profile.credits,prize=e==grand_tour?2000:300;
            check(host.start(dest),"LAN championship refused");
            exchange([&]{return starts>serial;});
            check(command==dest && a.start(e,&host) && b.start(e,&guest),"LAN championship start");
            a.reset(lead);b.reset(follow);
            exchange([&]{return host.drivers[guest.seat()].event==dest && guest.drivers[0].event==dest;});
            a.peers(host);b.peers(guest);
            for(unsigned i=0;i<5*hz;++i){a.tick(lead.position(),&lead);b.tick(follow.position(),&follow);}
            exchange([&]{return guest.field.event==dest && guest.field.cars[2].progress==a.race_frame().cars[2].progress;});
            b.peers(guest);
            check(b.sprint->remote && a.sprint->setup==b.sprint->setup,"LAN championship opponents");
            check(a.sprint->guests[guest.seat()-1].trim==b.profile.trim().pack() &&
                  b.sprint->guests[guest.seat()-1].trim==a.profile.trim().pack(),"LAN sprint trim");
            for(auto p:island.gates[e])a.tick(p,&lead);
            check(a.sprint->finished && b.profile.credits==cash_b,"guest paid for host finish");
            exchange([&]{return guest.field.owner==guest.seat();});
            b.peers(guest);
            for(unsigned i=0;i<hz;++i)b.tick(follow.position(),&follow);
            for(auto p:island.gates[e])b.tick(p,&follow);
            for(unsigned i=0;i<=CircuitRace::celebration;++i){a.tick(lead.position());b.tick(follow.position());}
            exchange([&]{return host.drivers[guest.seat()].finished==dest && guest.drivers[0].finished==dest &&
                !host.drivers[guest.seat()].event && !host.drivers[0].event;});
            check(a.profile.credits==cash_a+prize+100 && b.profile.credits==cash_b+prize &&
                  a.profile.best[e] && a.profile.best[e]<b.profile.best[e],"championship records or payout");
        }
        std::cout<<"LAN Whitecap, locked guest, air medal, prize cars and staggered Grand Tour payouts passed\n";
        guest.leave();exchange([&]{return host.size()==1;});
        std::cout<<"LAN loopback: three drivers, near and distant traffic, storm and tornado, bridge, unlocks, grid, finish and leave passed\n";
    }
    unsigned mouths=0;
    for(const auto& j:island.junctions){
        auto prev=j.arms.back().corner.back()-j.p;
        double sweep=0;
        for(const auto& arm:j.arms){
            const auto& road=island.roads[arm.road];
            const auto length=distance(road.a,road.b);
            check(road.trim_a+road.trim_b<length,"junction consumed whole approach");
            ++mouths;
            for(auto p:arm.corner){
                const auto v=p-j.p;
                const double angle=std::atan2(prev.x*v.z-prev.z*v.x,prev.x*v.x+prev.z*v.z);
                if(angle<=0)throw std::runtime_error("overlapping junction at "+std::to_string(to_atlas(j.p).x)+","+std::to_string(to_atlas(j.p).z));
                sweep+=angle;
                const auto inside=j.p+v*.96;
                check(j.contains(inside),"junction turn outside road");
                const auto y=island.deck(inside,road,1);
                check(!island.surface(inside,y-72,1,true).dirt,"unpaved corner inside intersection");
                prev=v;
            }
        }
        check(std::abs(sweep-6.28318530718)<.0001,"junction is not a single closed surface");
    }
    std::cout<<island.junctions.size()<<" paved junctions, "<<mouths<<" connected approaches\n";
    // Public roads crossing at grade must share a routing node. Exclude the
    // authored circuits, which have their own crossings and entry ramps.
    const auto cross=[](Point a,Point b){return a.x*b.z-a.z*b.x;};
    for(const auto& a:island.roads){
        if(a.venue>=0)continue;
        for(const auto& b:island.roads){
            if(&b==&a)break;
            if(b.venue>=0)continue;
            const auto u=a.b-a.a,v=b.b-b.a,d=b.a-a.a;
            const double det=cross(u,v);
            if(std::abs(det)<.0001)continue;
            const double t=cross(d,v)/det,s=cross(d,u)/det;
            if(t<0 || t>1 || s<0 || s>1)continue;
            const auto p=a.a+u*t;
            if(std::min(distance(p,a.a),distance(p,a.b))<1 &&
               std::min(distance(p,b.a),distance(p,b.b))<1)continue;
            check(std::abs(island.deck(p,a,1)-island.deck(p,b,1))>=200,"unconnected at-grade crossing");
        }
    }
    for(std::size_t i=1;i<island.roads.size();++i){
        const auto& a=island.roads[i-1];
        const auto& b=island.roads[i];
        if(a.road!=b.road || b.chainage==0)continue;
        for(int edge:{-1,1})
            check(distance(a.b+a.side_b*(edge*a.half_width(1)),b.a+b.side_a*(edge*b.half_width(0)))<1.e-7,"open road seam at bend");
    }
    constexpr unsigned regions[]{harbor_sound,harbor_sound,lower_vale,kasumi,kings_wood,harbor_sound,whitecap,kasumi,mirror_lake,ember,whitecap,kasumi,ember,kasumi,ember,lower_vale,ember,mirror_lake,kasumi,lower_vale,kings_wood,ember,harbor_sound};
    static_assert(std::size(regions)==circuit_count);
    for(const auto& circuit:island.circuits){
        Point center{};
        for(unsigned j=0;j<circuit.count;++j)center=center+island.roads[circuit.first+j].a;
        check(island.district(center*(1./circuit.count))==regions[circuit.index],"venue in wrong region");
    }
    check(!island.ocean(from_atlas({331,124})) && island.land_height(from_atlas({331,124})) < -4500,"alpine snow became open water");
    check(island.ocean(from_atlas({609,429})) && island.ocean(from_atlas({5,5})),"missing lake or ocean");
    unsigned tunnels=0;bool deep=false;
    for(std::size_t i=0;i<island.roads.size();++i){
        const auto& road=island.roads[i];
        if(road.road!=tunnel)continue;
        if(!i || island.roads[i-1].road!=tunnel)++tunnels;
        const auto p=(road.a+road.b)*.5;
        if(island.tunnel_cut(p)>1650){
            deep=true;const double floor=island.deck(p,road,1);
            check(std::abs(island.surface(p,floor-72,1,false).y-floor)<2,"tunnel floor lost wheel contact");
        }
    }
    check(deep && tunnels==2,"regional tunnels missing");
    Profile p;Drive d(rom,island,p);
    {
        Drive driver(rom,island,p);
        const auto drift=[&](const Circuit* event){
            for(unsigned k=0;k<60 && !driver.vehicle().drift_ticks;++k)
                driver.step(0x10|srf::drift_button,0,event);
            check(driver.vehicle().drift_ticks!=0,"Adventure Trax started without Enhanced physics");
        };
        drift(nullptr);
        driver.recover();drift(nullptr);
        const auto& easy=island.circuits[0];
        driver.spawn(easy.grid[0].p,easy.grid[0].yaw,int(easy.grid[0].y));drift(&easy);
    }
    {
        const auto start=island.sites[garage],root=start+Point{0,1100};
        const auto y=island.ground(root);
        Roadside solid,grove;
        solid.wall(root-Point{900,0},root+Point{900,0},y+80,y+80,550);
        grove.tree({root,y,50,800});
        grove.tree({start+Point{0,450},y-800,60,800}); // overhead
        Drive blocked(rom,island,p),through(rom,island,p),control(rom,island,p);
        blocked.spawn(start,0);through.spawn(start,0);control.spawn(start,0);
        bool hit=false;
        for(unsigned k=0;k<48;++k){
            blocked.step(0x10,{},nullptr,&solid);
            check(blocked.position().z<root.z && !blocked.recovered,"drove through a solid facade");
            through.step(0x10,{},nullptr,&grove);control.step(0x10);
            if(!hit && !through.fallen().empty()){
                hit=true;
                check(through.fallen().contains(tree_key(root)),"wrong elevation hit a tree");
                const auto speed=control.vehicle().body.word(0x4a);
                check(speed>0 && through.vehicle().body.word(0x4a)==speed*92/100,"tree impact speed loss");
            }
        }
        check(hit && through.position().z>root.z+500,"tree stopped forward travel");
        through.spawn(start,0);control.spawn(start,0);
        for(unsigned k=0;k<40;++k){
            through.step(0x10,{},nullptr,&grove);control.step(0x10);
            check(distance(through.position(),control.position())<1.,"fallen tree hit twice after respawn");
        }
    }
    for(const auto& c:island.circuits){
        check(c.ramps.size()>=2,"circuit lacks through access");
        path_between(island,island.sites[garage],c.ramps.front().public_end);
    }
    for(const auto& arena:island.arenas){
        check(!arena.faces.empty() && island.arena_at(arena.entry),"missing native stunt arena");
        for(const auto& j:island.junctions)
            check(distance(j.p,arena.entry)>1650+2600,"stunt entrance covers a through junction");
        path_between(island,island.sites[garage],arena.entry);
        d.spawn(arena.entry,0);
        for(unsigned t=0;t<3*hz;++t){d.step(0);check(!d.recovered,"arena trailhead submerged");}
        check(island.arena_at(d.position()) && d.stopped(),"arena trailhead does not allow parking");
        const bool solid=std::ranges::any_of(arena.faces,[&](const auto& face){
            const auto p=(face.points[0]+face.points[1]+face.points[2])*(1./3.);
            const double y=(face.height[0]+face.height[1]+face.height[2])/3.;
            if(island.road_clearance(p)<800 || y>island.ground(p)-40)return false;
            const auto hit=island.surface(p,y-65,1,false);
            return !hit.dirt && std::abs(y-hit.y)<2;
        });
        check(solid,"arena scenery has no native rideable surfaces");
    }
    // Compare the player-facing route to an independent walk of the physical road network.
    for(const auto& site:island.sites){
        const auto path=island.route(island.sites[garage],site);
        check(!path.empty() && distance(path.front(),island.sites[garage])<1. && distance(path.back(),site)<1.,"unreachable site on map");
    }
    for(const auto& c:island.circuits){
        const auto path=island.route(island.sites[garage],c.parking());
        check(path.size()>1 && distance(path.back(),c.parking())<1.,"race bay missing from navigation");
    }
    for(const auto& arena:island.arenas)
        check(island.route(island.sites[garage],arena.entry).size()>1,"stunt entry missing from navigation");
    const auto length=[](const auto& points){
        double total=0.;for(std::size_t n=1;n<points.size();++n)total+=distance(points[n-1],points[n]);
        return total;
    };
    for(auto [site,entry,exit]:std::array<std::tuple<Site,Point,Point>,3>{{
        {harbor_view,{604,849},{649,856}},{lake_view,{654,397},{705,372}},{pass_view,{604,209},{565,215}}}}){
        auto p=from_atlas(entry),crest=island.sites[site],q=from_atlas(exit);
        const auto ascent=island.route(p,crest),descent=island.route(crest,q);
        check(std::abs(length(ascent)-length(path_between(island,p,crest)))<1. &&
              std::abs(length(descent)-length(path_between(island,crest,q)))<1.,"GPS takes a shortcut across terrain");
        const auto climb=island.land_height(p)-island.land_height(crest);
        check(climb>2500. && island.land_height(q)-island.land_height(crest)>1200.,"overlook lacks a climb and a descent");
        tour(island,d,ascent);tour(island,d,descent);
        std::cout<<site_names[site]<<": "<<std::round(climb/90.)<<" m climb, both approaches driven\n";
    }
    for(auto [site,a,b]:std::array<std::tuple<Site,Point,Point>,2>{{
        {ember_view,{822,301},{1333,285}},{falls_view,{1119,495},{972,632}}}}){
        const auto stop=island.sites[site];
        for(const auto start:{a,b}){
            const auto route=island.route(from_atlas(start),stop);
            if(site==falls_view){
                double riverside=0;
                for(std::size_t i=1;i<route.size();++i){
                    const auto mid=(route[i-1]+route[i])*.5;
                    if(distance(to_atlas(mid),{1034,557})<15.)continue;
                    check(!island.water(mid),"river road leaves its bank before the viaduct");
                    if(island.shore_distance(mid)<9000)riverside+=distance(route[i-1],route[i]);
                }
                check(riverside>55000,"missing sustained drive beside the river");
                std::cout<<"River road from "<<start.x<<","<<start.z<<": "<<std::round(riverside/90.)<<" m beside water\n";
            }
            tour(island,d,route);
        }
        std::cout<<site_names[site]<<": reached from both sides in the stock Coupe\n";
    }
    const auto crossing=tour(island,d,path_between(island,island.sites[garage],island.circuits[6].ramps.front().public_end));
    const auto coast=tour(island,d,path_between(island,island.sites[garage],island.circuits[18].ramps.front().public_end));
    std::cout<<"Stock Coupe: garage to Whitecap "<<crossing/double(hz)<<" s, to Kasumi port "<<coast/double(hz)<<" s\n";
    check(crossing>=hz*300 && coast>=hz*360,"regional island is too small");
    Session session{island,{},std::nullopt,0,0,{}};
    Drive jump(rom,island,session.profile);
    for(unsigned t=0;t<42*hz;++t){
        const unsigned phase=t%(21*hz);
        const double lower=jump.bridge_position();
        if(phase<=12*hz)check(lower==1,"bridge should be down");
        if(phase>=14*hz && phase<=19*hz)check(lower==0,"bridge should be raised");
        if(phase==13*hz || phase==20*hz)check(std::abs(lower-.5)<.001,"bridge should be moving");
        const auto center=Point{0,(river_north+river_south)*.5};
        if(lower==1)check(!island.surface(center,-100,lower,false).dirt,"closed bridge has no deck");
        if(lower==0)check(island.surface(center,-100,lower,false).y>500,"raised bridge blocks river");
        jump.step(0);
    }
    for(int dir:{-1,1}){
        const double hinge=dir>0?river_south:river_north;
        Drive crossing(rom,island,session.profile);
        crossing.spawn({0,hinge-dir*2100},dir>0?0:32768);
        crossing.sync_bridge(14*hz);
        bool reached=false,bounced=false;
        for(unsigned t=0;t<5*hz;++t){
            crossing.step(0x410);
            const auto gap=dir*(hinge-crossing.position().z);
            reached|=gap<260;
            bounced|=reached && dir*std::int16_t(crossing.vehicle().body.word(0x32))<0;
            check(gap>0 && !crossing.rescue() && !crossing.recovered,"crossed a raised drawbridge");
        }
        check(reached && bounced,"no raised drawbridge impact");
        for(unsigned t=0;t<8*hz && dir*(crossing.position().z-hinge)<1500;++t){
            crossing.step(0x10);
            check(!crossing.rescue() && !crossing.recovered,"fell through lowering bridge");
        }
        check(dir*(crossing.position().z-hinge)>=1500,"drawbridge stayed blocked after lowering");
    }
    jump.spawn({3200,6300},0);
    bool splashed=false;
    for(unsigned t=0;t<3*hz && !splashed;++t){jump.step(0x10);splashed=jump.rescue().has_value();}
    check(splashed && !jump.recovered,"failed jump skipped helicopter");
    const auto lift=*jump.rescue();
    check(lift.pose().cable==0 && lift.pose(28).cable>600 && lift.pose(50).car_y<lift.water-400,"winch did not lift");
    for(unsigned t=0;t<Rescue::duration;++t){
        check(jump.rescue() && !jump.recovered,"helicopter stopped early");
        jump.step(0x410);
    }
    check(jump.recovered && !jump.rescue() && !island.water(jump.position()) &&
          distance(jump.position(),lift.landing.p)<2 && island.road_clearance(jump.position())<1,"bad helicopter landing");
    bool overpass=false;
    for(const auto& s:island.roads)if(s.road==highway){
        const auto m=(s.a+s.b)*.5;
        const double upper=island.deck(m,highway,true),lower=island.ground(m);
        if(lower-upper<1300)continue;
        check(std::abs(island.surface(m,upper-55,true,false).y-upper)<2,"upper deck contact");
        check(island.surface(m,lower-55,true,false).y>upper+1000,"snapped up from under overpass");
        overpass=true;
    }
    check(overpass,"overpass missing");
    {
        Profile tuned;
        check(!tuned.upgrade(engine) && !tuned.tiers[engine],"free engine upgrade");
        tuned.credits=20000;
        for(auto line:{boost_power,boost_duration,tires,engine}){
            for(int cost:upgrades[line].cost){
                const auto wallet=tuned.credits;
                check(tuned.upgrade(line) && tuned.credits==wallet-cost,"upgrade cost");
            }
            const auto maxed=tuned;
            check(!tuned.upgrade(line) && tuned==maxed,"charged for a fourth tier");
        }
        const auto save=std::filesystem::temp_directory_path()/("works-"+std::to_string(GetCurrentProcessId())+".sav");
        tuned.save(save);check(Profile::load(save)==tuned,"lost workshop tiers");std::filesystem::remove(save);
        const auto sample=[&](Profile p,int input){
            Drive d(rom,island,p);
            d.spawn({0,-4900},0);
            for(int i=0;i<21;++i)d.step(input);
            const auto& body=d.vehicle().body;
            return std::array{int(d.boost_left()),int(body.word(0x4a)),std::abs(int(std::int16_t(body.word(0x3a))))};
        };
        Profile stock;
        auto street_car=stock,rally_car=stock,drift_car=stock;
        street_car.cars[coupe].trim.build=street;
        rally_car.cars[coupe].trim.build=rally;
        drift_car.cars[coupe].trim.build=drift;
        check(sample(street_car,0x10)[1]>sample(rally_car,0x10)[1] && sample(rally_car,0x10)[1]>sample(stock,0x10)[1] &&
              sample(drift_car,0x11)[2]>sample(stock,0x11)[2],"build did not change live handling");
        for(auto line:{boost_duration,boost_power,engine,tires}){
            auto test=stock;test.tiers[line]=3;
            const int input=line==tires?0x11:line==engine?0x10:0x410;
            const auto a=sample(stock,input),b=sample(test,input);
            const int k=line==boost_duration?0:line==tires?2:1;
            std::cout<<"Upgrade "<<line<<" stock "<<a[k]<<" tuned "<<b[k]<<"\n";
            check(b[k]>a[k],"upgrade did not change the live vehicle");
        }
    }
    for(auto e:sprint_events){
        Session run{island,{},std::nullopt,0,0,{}};
        Drive d(rom,island,run.profile);
        check(run.profile.unlocked(e)==(e==sound_sprint),"incorrect sprint lock");
        run.profile.xp=650;
        if(e==grand_tour){
            run.profile.records.fill(350);run.profile.circuit_best.fill(1);
            run.profile.best[sound_sprint]=run.profile.best[snow_rally]=1;
        }
        run.waypoint=ferry+unsigned(e);
        check(run.start(e),"sprint locked");
        run.reset(d);
        const auto& road=island.sprints[sprint_index(e)];
        check(road.length()>100000 && island.gates[e].size()==(e==grand_tour?46:e==snow_rally?11:8),"short sprint or lost gates");
        if(e==snow_rally || e==grand_tour){
            const auto start=ferry+unsigned(e);
            check(island.nearest_site(road.path.front(),1450)==start && !island.parking_at(road.path.front()) &&
                  !island.arena_at(road.path.front()),"championship start inaccessible");
            // Check every starting lane and every reset, including elevated roads.
            for(unsigned gate=0;gate<island.gates[e].size();++gate)for(unsigned seat=0;seat<4;++seat){
                run.sprint->seat=seat;run.gate=gate;
                run.reset(d);
                const auto grid=d.position();
                check(!island.water(grid),"championship grid over water");
                for(unsigned i=0;i<2*hz;++i)d.step(0x10,0);
                check(!d.rescue() && !d.recovered && distance(d.position(),grid)>900,"championship launch");
            }
            run.sprint->seat=run.gate=0;run.reset(d);
        }
        const auto rival=run.sprint_opponent(0).p;
        for(unsigned slot=0;slot<3;++slot)check(distance(d.position(),run.sprint_opponent(slot).p)>300,"sprint grid overlap");
        for(unsigned i=0;i<3*hz;++i)run.tick(d.position());
        tour(island,d,road.path,&run);
        check(run.sprint && run.sprint->finished && run.profile.best[e] && run.profile.credits==(e==grand_tour?2000:300)+(run.sprint->place==1?100:0),"sprint did not finish");
        check(run.waypoint==run.profile.next_race(),"stale sprint GPS");
        check(distance(run.sprint_opponent(0).p,rival)>10000 && run.sprint->place<=4,"sprint opponents stalled");
        const auto paid=run.profile;
        for(unsigned i=0;i<CircuitRace::celebration;++i)run.tick(d.position());
        check(!run.active && !run.sprint && run.profile==paid && distance(d.position(),road.path.back())<1000,
              "sprint finish changed the payout or moved the driver");
        std::cout<<event_names[e]<<" driven to finish, "<<run.profile.best[e]/double(hz)<<" s\n";
    }
    // A pass outside the gantry, a backwards crossing and a tie all lose.
    for(const auto& course:{ferry_course,train_course,jet_course}){
        Session run{island,{}};
        run.profile.xp=3900;
        const auto e=course.event;
        check(island.nearest_site(course.start,1450)==ferry+unsigned(e) &&
              !island.parking_at(course.start) && !island.arena_at(course.start) &&
              !island.route(island.sites[garage],course.start).empty(),"unreachable showdown start");
        const auto rival=course.rival(course.duration);
        if(e==ferry_dash)check(rival.x==-bridge_width,"ferry missed pier");
        else if(e==train_dash)check(distance(rival,course.finish)<1,"train missed crossing");
        else check(std::abs(course.progress(rival)-1)<1e-6,"jet missed takeoff");
        if(e==train_dash){
            check(island.gates[e].size()==3,"train crossings missing");
            for(auto gate:island.gates[e]){
                const auto t=course.duration*(course.progress(gate)-.1)/.9;
                check(distance(course.rival(t),gate)<1,"train misses crossing");
            }
        }
        if(e==jet_dash){
            check(run.start(e),"jet refused");
            run.tick(course.finish-course.forward()*100.);
            run.tick(course.finish+course.forward()*100.);
            check(run.pursuit_finished() && !run.pursuit->won && !run.profile.credits,"jet paid without jumping");
            run.cancel();
        }
        check(run.start(e),"showdown locked");
        const auto offset=course.right()*990.,step=course.forward()*190.;
        run.tick(course.finish+offset-step);run.tick(course.finish+offset+step);
        run.tick(course.finish+step);run.tick(course.finish-step);
        check(!run.pursuit_finished(),"invalid showdown finish");
        run.elapsed=course.duration-1;
        run.tick(course.finish+step);
        check(run.pursuit_finished() && !run.pursuit->won && !run.profile.best[e] &&
              run.profile.xp==3900 && !run.profile.credits,"tie paid out");
        run.cancel();
        Drive coupe(rom,island,run.profile);
        for(unsigned pass=0;pass<2;++pass){
            check(run.start(e),"showdown restart");
            coupe.recovered=true;
            run.reset(coupe);
            check(!coupe.recovered && run.countdown()==3*hz,"showdown restart");
            while(run.countdown())run.tick(coupe.position(),&coupe);
            for(unsigned t=0;t<course.duration && !run.pursuit_finished();++t){
                coupe.step(0x410,0);run.tick(coupe.position(),&coupe);
            }
            check(run.pursuit_finished() && run.pursuit->won && run.elapsed<course.duration,"stock showdown");
            for(unsigned t=0;t<CircuitRace::celebration;++t)run.tick(coupe.position(),&coupe);
            check(!run.active && !run.pursuit && run.profile.best[e] &&
                  run.profile.credits==(pass?400:300) && run.profile.xp==(pass?4180:4100),"showdown payout");
        }
        std::cout<<event_names[e]<<" won in "<<double(run.profile.best[e])/hz<<" s\n";
    }
    // Every event consumes the same wheel contacts, controls and career transitions as live play.
    Session races{island,{},std::nullopt,0,0,{}};
    Drive driver(rom,island,races.profile);
    const auto finish=[&](Event e,Site site){
        check(races.start(e),"event remained locked");
        std::vector<Point> route;
        Point from=island.sites[site];
        for(auto gate:island.gates[e]){
            auto leg=path_between(island,from,gate);from=gate;
            route.insert(route.end(),leg.begin(),leg.end());
        }
        tour(island,driver,route,&races);
        check(!races.active && races.profile.best[e],"event route did not finish");
        std::cout<<event_names[e]<<" "<<races.profile.best[e]/double(hz)<<" s\n";
    };
    check(races.start(ferry_dash),"ferry locked");
    races.reset(driver);
    while(races.countdown())races.tick(driver.position(),&driver);
    while(races.active){
        driver.step(0x10,0);races.tick(driver.position(),&driver);
    }
    check(races.profile.best[ferry_dash],"stock ferry without boost");
    finish(star_run,quarry);
    check(races.profile.purchase(1),"two events did not fund 4WD");
    finish(downhill,ridge);finish(island_run,lighthouse);
    const int balance=races.profile.credits;
    finish(island_run,lighthouse);
    check(races.profile.credits==balance+200,"Island Run repeat did not pay");
    finish(island_run,lighthouse);
    check(races.profile.purchase(2),"F-Type purchase");
    driver.spawn(island.sites[garage],0);
    check(driver.vehicle().body.word(0x66)==rom.u16(srf::Rom::lorom_offset(0x03b6f1)+4),"wrong F-Type chassis");
    return 0;
} catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
