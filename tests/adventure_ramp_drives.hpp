#pragma once
// Runs in the scenery test executable so a fence or a shop counts as a real obstruction.
namespace ramp_drives {
using adv::Point;
double project(Point a,Point b){return a.x*b.x+a.z*b.z;}
Point axis(Point a,Point b){return (b-a)*(1./adv::distance(a,b));}

struct Result {
    std::string result="timeout";
    unsigned ticks{},turned_back{},rail_frames{},board_frames{};
    double along{},lateral{},peak_lateral{},surface_offset{};
    bool mouth{},stripe{};
};

// Test the stock chassis at its driven pose against one specific wall. This
// distinguishes a physical stop at the closure from a driver stuck on scenery.
bool wall_stops_car(const adv::Drive& car,srf::CourseWall wall,Point origin,double datum,Point forward,
                    const srf::VehicleTuning& tuning,std::span<const srf::CollisionShape> shapes={}){
    const auto& original=car.vehicle();
    const auto& body=original.body;
    const srf::RacePosition from{std::int16_t(body.word(0x1e)),std::int16_t(body.word(0x20)),std::int16_t(body.word(0x22))};
    const auto rotation=srf::vehicle_orientation(body,tuning);
    const auto shift=origin-car.origin();
    for(auto* v:{&wall.a,&wall.b}){v->x+=int(shift.x);v->y+=int(datum);v->z+=int(shift.z);}
    wall.top_a+=int(datum);wall.top_b+=int(datum);
    auto probe=original;
    constexpr double travel=32.;
    probe.body.word(0x1e)+=std::uint16_t(std::lround(forward.x*travel));
    probe.body.word(0x22)+=std::uint16_t(std::lround(forward.z*travel));
    srf::resolve_course_walls(probe,from,rotation,std::span(&wall,1),shapes);
    const Point moved{double(std::int16_t(probe.body.word(0x1e)-from[0])),double(std::int16_t(probe.body.word(0x22)-from[2]))};
    return project(moved,forward)<travel*.8;
}

bool rail_stops_car(const adv::Drive& car,const adv::Circuit& c,Point forward,const srf::VehicleTuning& tuning){
    for(const auto i:c.nearby_walls(car.position())){
        const auto& w=c.walls[i];
        if(c.wall_opening({double(w.a.x),double(w.a.z)},{double(w.b.x),double(w.b.z)}) &&
           wall_stops_car(car,w,c.origin,c.datum,forward,tuning,c.shapes))return true;
    }
    return false;
}

Result drive(adv::Session& session,adv::Drive& car,const adv::Circuit& c,const adv::Ramp& r,
             const adv::Roadside& scenery,const adv::Segment& street,const srf::VehicleTuning& tuning,
             const std::vector<Point>& path,bool outward,int cruise=85){
    const auto f=r.outward(),side=Point{-f.z,f.x};
    const auto heading=axis(path[0],path[1]);
    constexpr double turn=6.283185307179586;
    const auto yaw=std::uint16_t(std::lround(-std::atan2(heading.x,heading.z)*65536./turn));
    const auto& island=session.island;
    const double deck=adv::distance(path.front(),r.track_end)<1.?r.height:island.deck(path.front(),adv::access_road,1.);
    const auto h=outward?island.surface(path.front(),deck-60.,1.,false).y:
                         int(std::lround(island.deck(path.front(),street,1.)));
    car.spawn(path.front(),yaw,h);
    const auto barriers=island.exit_barriers(r);
    const auto street_vector=street.b-street.a;
    Result res;
    size_t segment=1;
    unsigned idle=0;
    double best=1.e9;
    for(;res.ticks<500;++res.ticks){
        const auto prev=car.position();
        const auto v=axis(path[segment-1],path[segment]);
        const auto left=project(path[segment]-prev,v);
        if(segment+1<path.size() && left<95.){++segment;best=1.e9;idle=0;continue;}
        auto target=path[segment]-v*std::max(0.,left-550.);
        if(left<550. && segment+1<path.size())target=target+axis(path[segment],path[segment+1])*(550.-std::max(0.,left));
        const auto aim=target-prev;
        const auto& body=car.vehicle().body;
        const double steer=std::remainder(std::atan2(aim.x,aim.z)+body.word(0x24)*turn/65536.,turn);
        const int speed=std::int16_t(body.word(0x4a)),cap=std::abs(steer)>.35?std::min(cruise,45):cruise;
        car.step(speed>cap+12?0x40:speed>cap?0:0x10,
                 std::int16_t(std::clamp(steer*89000.,-32767.,32767.)),session.race?&c:nullptr,&scenery);
        if(car.recovered || car.rescue()){res.result="recovered";break;}
        const auto raw=car.position();
        if(session.race)session.advance_race(car,prev);
        const auto p=car.position();
        if(adv::distance(raw,p)>0.1){
            if(!session.race || adv::distance(p,prev)>2. || project(raw-r.barrier(),f)<=0.){
                res.result="unexpected reset";break;
            }
            ++res.turned_back;
        }
        const double before=project(prev-r.track_end,f);
        res.along=project(p-r.track_end,f);res.lateral=project(p-r.track_end,side);
        res.surface_offset=std::int16_t(body.word(0x20))-island.deck(p,adv::access_road,1.);
        const auto crosses=[&](double s){
            if((outward && !(before<=s && res.along>s)) || (!outward && !(before>=s && res.along<s)))return false;
            const auto q=prev+(p-prev)*((s-before)/(res.along-before));
            return std::abs(project(q-r.track_end,side))<=adv::Ramp::half_width;
        };
        res.mouth|=crosses(r.edge);res.stripe|=crosses(r.edge+900.);
        if(res.along>r.edge && res.along<adv::distance(r.track_end,r.public_end))
            res.peak_lateral=std::max(res.peak_lateral,std::abs(res.lateral));
        if(session.race && std::abs(res.along-r.edge-900.)<1000.){
            const auto across=side*(res.lateral<0.?-1.:1.);
            if(wall_stops_car(car,barriers.front(),{},0.,f,tuning) ||
               wall_stops_car(car,barriers[res.lateral<0.?1:2],{},0.,across,tuning))++res.board_frames;
        }
        if(session.race && res.along<r.edge+900. && std::abs(res.lateral)<720. && rail_stops_car(car,c,f,tuning)){
            ++res.rail_frames;
        }
        const auto street_t=std::clamp(project(p-street.a,street_vector)/project(street_vector,street_vector),0.,1.);
        const bool reached_public=res.along>adv::distance(r.track_end,r.public_end) &&
            adv::distance(p,street.a+street_vector*street_t)<street.half_width(street_t) &&
            std::abs(island.deck(p,street,1.)-std::int16_t(body.word(0x20)))<190.;
        if(session.race && (reached_public || (res.along>r.edge+901. && res.along<=adv::distance(r.track_end,r.public_end)+200. &&
                             std::abs(res.lateral)<=r.barrier_half_width()) || adv::distance(p,path.back())<225.)){
            res.result="escaped";break;
        }
        if(res.turned_back>=3){res.result="race barrier";break;}
        if(!session.race && segment+1==path.size() && (adv::distance(p,path.back())<225. || (left<=0. && adv::distance(p,path.back())<800.))){
            const auto y=std::int16_t(body.word(0x20));
            const auto track=c.pavement(p,r.height,true);
            const bool supported=outward?std::abs(island.deck(p,street,1.)-y)<190.:track && std::abs(track->y-y)<190.;
            res.result=res.mouth && res.stripe && res.peak_lateral<650. && supported?"passed":"missed lane";
            break;
        }
        const auto remaining=adv::distance(p,path[segment]);
        if(remaining<best-15.){best=remaining;idle=0;}
        else if(++idle>=80){
            res.result="stalled";
            break;
        }
    }
    if(session.race && (res.result=="stalled" || res.result=="timeout")){
        if(res.board_frames>=3)res.result="race barrier";
        else if(res.rail_frames>=3)res.result="native rail";
    }
    return res;
}

// Check the draw list as well as collision. Course chunks stay centred on the
// circuit origin, including when a driver is beside one of the farther ramps.
bool has_board(std::span<const GpuVertex> mesh,const adv::Circuit& c,const adv::Ramp& r){
    const auto f=r.outward();
    return std::ranges::any_of(mesh,[&](const auto& v){
        if(std::lround(v.r*255)!=0xc9 || std::lround(v.g*255)!=0x55 || std::lround(v.b*255)!=0x40)return false;
        const Point p=c.origin+Point{v.x*island_render_radius,v.z*island_render_radius};
        return std::abs(project(p-r.barrier(),f))<2. && adv::distance(p,r.barrier())<r.barrier_half_width()+2.;
    });
}

int survey(const srf::Rom& rom,std::ostream& out){
    adv::Island island(rom);
    adv::Session session{island,{},std::nullopt,0,0,{}};
    session.profile.xp=4000;
    adv::Drive car(rom,island,session.profile);
    const auto tuning=srf::extract_vehicle_tuning(rom.bytes(),car.vehicle().body.word(0x6e));
    unsigned failed=0;
    out<<"course,track,ramp,drive,lane,result,ticks,final_along,final_lateral,peak_lateral,crossed_mouth,crossed_stripe,barrier_resets,board_contacts,rail_contacts,approach_speed,gate_runup,edge,track_x,track_z,exit_deck_offset\n";
    for(const auto& c:island.circuits){
        IslandScenery scenery(island,c.origin,false,c.datum,true);
        const auto title=adv::circuit_title(c.index);const std::string name(title.begin(),title.end());
        for(bool race:{false,true}){
            if(race){
                car.spawn(c.parking(),0);
                if(!session.enter_circuit(c.index,car))throw std::runtime_error("could not start "+name);
                while(session.countdown())session.advance_race(car,car.position());
            }
            const auto actors=scenery.actors(session,car.bridge_position(),car.ticks(),&car);
            for(size_t j=0;j<c.ramps.size();++j){
                const auto& r=c.ramps[j];
                if(has_board(actors,c,r)!=race)throw std::runtime_error(name+" ramp "+std::to_string(j+1)+" barrier visibility");
                Point public_lane{};
                const adv::Segment* street=nullptr;
                double best=-2.;
                for(const auto& s:island.roads){
                    if(s.venue>=0 || s.road==adv::access_road)continue;
                    if(adv::distance(r.public_end,s.a)>1. && adv::distance(r.public_end,s.b)>1.)continue;
                    const auto other=adv::distance(r.public_end,s.a)<1.?s.b:s.a;
                    const auto dir=axis(r.public_end,other);
                    const auto alignment=project(dir,r.outward());
                    if(alignment<=best)continue;
                    best=alignment;street=&s;
                    public_lane=r.public_end+dir*std::min(1200.,adv::distance(r.public_end,other));
                }
                if(!street)throw std::runtime_error("unconnected public road at "+name);
                const std::vector<Point> inward{public_lane,r.public_end,r.track_end};
                const std::vector<Point> outward(inward.rbegin(),inward.rend());
                const auto test=[&](const char* label,const std::vector<Point>& points,bool exiting,double lane){
                    int cruise=85;
                    auto run=[&]{return drive(session,car,c,r,scenery.contacts(),*street,tuning,points,exiting,cruise);};
                    auto result=run();
                    if(!race && result.result!="passed"){
                        for(int speed:{45,65,110}){
                            cruise=speed;result=run();
                            if(result.result=="passed")break;
                        }
                    }
                    int gate_runup=std::string_view(label)=="race gate"?250:0;
                    if(gate_runup){
                        // Shoulder starts can coincide with a native rail or a prop.
                        // Keep the lane fixed and vary the approach distance only.
                        for(int runup:{120,400,700,60}){
                            if(result.result!="stalled" && result.result!="timeout" && result.result!="recovered")break;
                            gate_runup=runup;
                            const std::vector<Point> retry{points.front()+r.outward()*(250.-runup),points.back()};
                            result=drive(session,car,c,r,scenery.contacts(),*street,tuning,retry,true,cruise);
                        }
                    }
                    if(gate_runup && result.result=="race barrier" && std::abs(result.surface_offset)>190.)
                        result.result="wrong exit deck";
                    out<<c.index<<','<<name<<','<<j+1<<','<<label<<','<<lane<<','<<result.result<<','<<result.ticks
                       <<','<<std::lround(result.along)<<','<<std::lround(result.lateral)<<','<<std::lround(result.peak_lateral)
                       <<','<<result.mouth<<','<<result.stripe<<','<<result.turned_back<<','<<result.board_frames<<','<<result.rail_frames<<','<<cruise<<','<<gate_runup<<','<<r.edge<<','<<r.track_end.x<<','<<r.track_end.z<<','<<std::lround(result.surface_offset)<<'\n';
                    if(race?result.result!="race barrier" && result.result!="native rail":result.result!="passed")++failed;
                };
                if(!race){test("free in",inward,false,0);test("free out",outward,true,0);}
                else{
                    test("race exit",outward,true,0);
                    const auto f=r.outward(),side=Point{-f.z,f.x};
                    for(double lane:{-700.,-350.,0.,350.,700.}){
                        const auto gate=r.barrier()+side*lane;
                        test("race gate",{gate-f*250.,gate+f*1600.},true,lane);
                    }
                }
            }
        }
        session.cancel();out.flush();
    }
    return failed?1:0;
}
}
