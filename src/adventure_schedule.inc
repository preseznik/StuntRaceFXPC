// All activity is sampled from the host's island clock or the two routes
// that Showdowns can re-time. No simulation state lives in a scenery chunk.
RailGate crossing_gate(bool north){
    const auto p=north?from_atlas({866,711}):train_course.finish-train_course.forward()*4600.;
    const auto f=(train_course.finish-p)*(1./distance(train_course.finish,p));
    return {p,{-f.z,f.x}};
}
double TrainPass::closed() const {
    const double t=clock-train_course.duration;
    // The Showdown must keep the finish accessible until the train reaches it.
    const double lowering=showdown?t/14.:(t+38)/18.;
    return std::clamp(std::min(lowering,(67-t)/14.),0.,1.);
}
bool TrainPass::warning() const {
    const double t=clock-train_course.duration;
    return t>=-54 && t<67;
}
double TrainPass::spacing(){
    return 1600.*train_course.duration/(distance(train_course.start,train_course.finish)*.9);
}
bool TrainPass::coach(unsigned index,Point& a,Point& b) const {
    // Clip the consist to the two depot doors, including the tail carriage.
    const auto front=std::min(177.,clock-spacing()*index);
    const auto back=std::max(-45.,clock-spacing()*(index+.96));
    if(front-back<.01)return false;
    a=train_course.rival(front);b=train_course.rival(back);
    return true;
}
void Timetable::advance(Event race,unsigned ticks){
    race_event=race;
    rail=(race==train_dash?ticks:rail+1u)%train_period;
    flight=(race==jet_dash?ticks:flight+1u)%flight_period;
}
TrainPass Timetable::train(double fraction) const {
    const double time=race_event==train_dash && !rail?0.:rail+fraction;
    return {time>=train_period-45?time-train_period:time,race_event==train_dash};
}

Airliner Timetable::plane(double fraction) const {
    // The main gear follows the centreline. The takeoff roll uses the exact
    // Showdown nose position so the aircraft can climb away after the result.
    const auto& jet=jet_course;
    const auto runway=vendors[2].bay+Point{3460.,0.};
    const double tick=race_event==jet_dash && !flight?0.:std::fmod(flight+fraction+flight_period,flight_period);
    const double s=tick/hz;
    const auto straight=[&](double z,double lift=0.,double pitch=0.){
        return Airliner{runway+Point{0,z},{0,1},lift,pitch};
    };
    if(s<12){
        const double after=(tick-jet.duration)/hz;
        const double z=jet.rival(tick).z-runway.z-3050.;
        return straight(z,std::max(0.,after)*1450.,std::clamp(.15*(after+1.),0.,.21));
    }
    // Two right-hand turns and a downwind leg keep the flight continuous,
    // even for a player following the jet in their own aircraft.
    constexpr double pi=3.141592653589793,wide=20400.,final_z=-21800.-6960.*4.;
    const double outbound=jet.rival(12*hz).z-runway.z-3050.;
    const auto turn_at=[&](double angle,double z,double lift,double pitch){
        return Airliner{runway+Point{wide*(1.-std::cos(angle)),z+wide*std::sin(angle)},
                        {std::sin(angle),std::cos(angle)},lift,pitch};
    };
    if(s<18.5){
        const double t=(s-12.)/6.5;
        return turn_at(pi*t,outbound,std::lerp((12.-double(jet.duration)/hz)*1450.,10000.,t),.21*(1.-t));
    }
    if(s<28.5)return turn_at(pi,std::lerp(outbound,final_z,(s-18.5)/10.),10000.,0.);
    if(s<35){
        const double t=(s-28.5)/6.5;
        return turn_at(pi*(1.+t),final_z,std::lerp(10000.,4880.,t),.11*t);
    }
    if(s<39){
        const double approach=39-s;
        return straight(-21800.-6960.*approach,1220.*approach,.11);
    }
    // Decelerate to taxi speed before turning onto the parallel return lane.
    if(s<50){
        const double t=s-39.;
        return straight(-21800.+6960.*t-245.*t*t,0.,.11*std::max(0.,1.-t*.6));
    }
    constexpr double turn=25115.,radius=675.;
    const auto loop=[&](double angle,double z){
        return Airliner{runway+Point{radius*(1.-std::cos(angle)),z+radius*std::sin(angle)},
                        {std::sin(angle),std::cos(angle)}};
    };
    if(s<52)return loop(pi*(s-50.)/2.,turn);
    if(s<81){
        // A short stop opposite the terminal between arrival and departure.
        const auto smooth=[](double t){return t*t*(3.-2.*t);};
        const double z=s<65?turn*(1.-smooth((s-52.)/13.)):
                       s<68?0.:-24700.*smooth((s-68.)/13.);
        return {runway+Point{2*radius,z},{0,-1}};
    }
    if(s<83)return loop(pi+pi*(s-81.)/2.,-24700.);
    const double t=(s-83.)/3.;
    return straight(-24700.+4370.*t*t);
}

HarborBoat ferry_at(double bridge_ticks){
    // Double-ended ferry. Wait at each berth and use the next lift to return.
    const double seconds=std::fmod(bridge_ticks/hz+42.,42.);
    const double direction=seconds<21?1.:-1.;
    const double after=std::fmod(seconds,21.)-12.;
    double x=-11080.;
    if(after>=2.){
        const double t=std::clamp((after-2.)/6.,0.,1.);
        x=1440.+9640.*t*(2.-t);
    }else if(after>=-double(ferry_course.duration)/hz)
        x=ferry_course.rival(ferry_course.duration+after*hz).x-900.;
    return {{direction*x,(river_south+river_north)*.5},{direction,0}};
}

HarborBoat fishing_boat(unsigned dock,unsigned route,double ticks){
    // Port traffic stays seaward of the two launch lanes. Kasumi's headland
    // cuts across the north side of the bay, so its fishing fleet turns south.
    const double a=ticks*(6.28318530718/((route?62.:34.)*hz))+dock;
    const double rx=route?3600.:2200.,rz=route?10900.:4800.;
    const auto offset=Point{(route?16700.:9250.)+rx*std::cos(a),
                            (dock==4?(route?-10800.:-4500.):0.)+rz*std::sin(a)};
    const Point tangent{-rx*std::sin(a),rz*std::cos(a)};
    return {vendors[dock].bay+offset,tangent*(1./std::hypot(tangent.x,tangent.z))};
}
