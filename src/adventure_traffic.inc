// Traffic lives in island coordinates and stays on through roads. The streaming
// renderer may change origins without resampling or respawning a single driver.
namespace {
bool through(const Segment& s){
    return s.venue<0 && s.road!=access_road && s.road!=circuit_road;
}
double cruise(const Motorist& car,const Segment& s){
    const double speed=s.road==highway?168.:s.road==logging?86.:128.;
    return speed*(car.type==RoadVehicle::bus?.74:car.type==RoadVehicle::truck?.84:1.);
}
}
void Traffic::place(Motorist& car,const Island& island){
    const auto& s=island.roads[car.road];
    const auto delta=s.b-s.a;
    const double t=std::clamp(car.along/distance(s.a,s.b),0.,1.);
    const auto side=s.side_a+(s.side_b-s.side_a)*t;
    car.forward=unit(Point{side.z,-side.x})*car.direction;
    car.p=s.a+delta*t-side*(s.half_width(t)*.48*car.direction);
    const auto f=car.forward*car.length();
    const double front=island.deck(car.p+f,s,1.),rear=island.deck(car.p-f,s,1.);
    car.y=(front+rear)*.5-5.;
    car.slope=(front-rear)/(2*car.length());
}
void Traffic::populate(const Island& island,Point player,bool initial,std::span<const Point> players){
    auto count=std::ranges::count_if(cars_,[&](const auto& car){return distance(car.p,player)<72000;});
    if(count>=40)return;
    // Seed both directions by distance along the road, not by mesh subdivision.
    // Subsequent arrivals enter beyond the visible traffic range.
    for(auto id:island.nearby(player,72000)){
        const auto& s=island.roads[id];
        if(!through(s) || s.road==bridge)continue;
        const double length=distance(s.a,s.b);
        const double spacing=s.road==logging?23500.:s.road==highway?11100.:14600.;
        for(int sign:{-1,1}){
            const double phase=sign>0?4700.:10400.;
            for(double at=std::fmod(phase-std::fmod(s.chainage,spacing)+spacing,spacing);at<length;at+=spacing){
                const auto p=s.a+(s.b-s.a)*(at/length);
                const double range=distance(player,p);
                if(range<(initial?3300.:51000.) || range>70000. || (std::abs(p.x)<1300 && std::abs(p.z-7120)<2800))continue;
                if(std::ranges::any_of(players,[&](Point q){return distance(p,q)<3300.;}))continue;
                if(initial && std::ranges::any_of(std::span(focus_).first(focus_count_),[&](Point q){return distance(p,q)<51000.;}))continue;
                if(std::ranges::any_of(cars_,[&](const auto& other){return distance(p,other.p)<spacing*.39;}))continue;
                seed_=1664525u*seed_+1013904223u;
                Motorist car{id,seed_>>16,sign};car.id=++next_id_;
                car.type=seed_%7==0?RoadVehicle::bus:seed_%3==0?RoadVehicle::truck:RoadVehicle::compact;
                car.along=at;car.speed=cruise(car,s);
                place(car,island);car.previous=car.p;car.previous_y=car.y;
                cars_.push_back(car);
                if(++count>=40 || cars_.size()>=160)return;
            }
        }
    }
}
void Traffic::step(const Island& island,Point player,unsigned bridge_clock,bool enabled){
    step_near(island,std::span(&player,enabled?1:0),bridge_clock);
}
void Traffic::step_near(const Island& island,std::span<const Point> players,unsigned bridge_clock,TrainPass train){
    if(players.empty()){cars_.clear();clock_=focus_count_=0;return;}
    std::erase_if(cars_,[&](const auto& c){
        return std::ranges::none_of(players,[&](Point p){return distance(c.p,p)<=76000;});
    });
    for(const auto player:players){
        const bool initial=std::ranges::none_of(std::span(focus_).first(focus_count_),[&](Point p){return distance(p,player)<48000;});
        if((clock_%hz==0 || initial) && cars_.size()<160)populate(island,player,initial,players);
    }
    ++clock_;
    focus_count_=unsigned(std::min(players.size(),focus_.size()));
    std::copy_n(players.begin(),focus_count_,focus_.begin());
    for(auto& car:cars_){
        car.previous=car.p;car.previous_y=car.y;
        const auto& s=island.roads[car.road];
        double speed=cruise(car,s);
        const auto yield=[&](Point p,double length){
            const auto q=p-car.p;
            const double along=q.x*car.forward.x+q.z*car.forward.z;
            if(along>0 && std::abs(q.x*car.forward.z-q.z*car.forward.x)<car.width()+140)
                speed=std::min(speed,std::max(0.,(along-car.length()-length-170.)*.26));
        };
        // Clear the two leaves before the bridge lifts. Stop queues behind the
        // hinge rather than allowing the lead bus to overhang the open span.
        if(s.road!=bridge){
            for(auto player:players)yield(player,185.);
            for(const auto& other:cars_)if(&other!=&car && distance(car.p,other.p)<2200)yield(other.p,other.length());
            if(train.warning() && distance(car.p,train_course.finish)<15500){
                for(bool north:{false,true}){
                    const auto [p,side]=crossing_gate(north);
                    const Point forward{side.z,-side.x};
                    const auto q=p-car.p;
                    const double along=q.x*forward.x+q.z*forward.z;
                    if(along>0 && along<4000 && std::abs(q.x*side.x+q.z*side.z)<1500 &&
                        car.forward.x*forward.x+car.forward.z*forward.z>.6)
                        speed=std::min(speed,std::max(0.,(along-car.length()-300.)*.26));
                }
            }
            if(s.road==quay && bridge_clock>=9*hz && std::abs(car.p.x)<1200){
                const double bank=car.forward.z>0?river_south:river_north;
                if((bank-car.p.z)*car.forward.z>0 && std::abs(bank-car.p.z)<3200)
                    yield({car.p.x,bank},120.);
            }
        }
        car.speed=std::clamp(speed,car.speed-24.,car.speed+6.);
        car.along+=car.direction*car.speed;
        const double length=distance(s.a,s.b);
        if(car.along<0 || car.along>length){
            const bool end=car.direction>0;
            const auto node=island.endpoints_[car.road][end];
            const double remaining=end?car.along-length:-car.along;
            double best=-2.;
            for(auto next:island.nodes_[node].incident){
                const auto& road=island.roads[next];
                if(!through(road))continue;
                const int sign=island.endpoints_[next][0]==node?1:-1;
                const auto f=unit(road.b-road.a)*sign;
                const double score=f.x*car.forward.x+f.z*car.forward.z;
                if(score<=best)continue;
                best=score;car.road=next;car.direction=sign;
                car.along=sign>0?remaining:distance(road.a,road.b)-remaining;
            }
        }
        place(car,island);
    }
}
