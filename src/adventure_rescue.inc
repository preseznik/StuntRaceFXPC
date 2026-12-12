void rotorcraft(Point p,double y,double t,float dx,float dz,double pitch=0,double bank=0){
    const auto base=vertices.size();
    constexpr unsigned orange=0xff5f28,cream=0xfff1cd,navy=0x21384a,glass=0x397692,yellow=0xffca42;
    const auto at=[&](double x,double h,double z){return Corner{p+Point{x,z},y-h};};
    const auto part=[&](double x,double h,double z,double w,double l,double height,unsigned color){
        box(p+Point{x,z},y-h,w,l,height,color,mix(color,cream,.24),false);
    };
    // Tapered fuselage, glazed nose and a white rescue cross on both doors.
    part(-18,0,0,200,109,119,orange);
    part(-68,119,0,122,100,72,orange);
    part(93,116,0,61,103,73,glass);
    for(int side:{-1,1}){
        const double z=side*108.;
        quad(at(153,189,z*.93),at(154,89,z),at(252,82,z*.70),at(184,168,z*.84),glass);
        quad(at(182,0,z),at(182,98,z),at(252,82,z*.70),at(233,27,z*.67),orange);
        part(-83,84,z,53,4,19,cream);part(-83,44,z,14,5,96,cream);
        part(59,49,z,86,3,12,cream);
        for(int i:{-1,1})part(i*117,-47,side*86.,7,7,51,navy);
        part(0,-57,side*86.,185,10,14,navy);
    }
    quad(at(153,189,-100),at(153,189,100),at(184,168,91),at(184,168,-91),cream);
    quad(at(184,168,-91),at(184,168,91),at(252,82,76),at(252,82,-76),glass);
    quad(at(252,82,-76),at(252,82,76),at(233,27,72),at(233,27,-72),orange);
    part(-345,81,0,169,24,44,orange);
    part(-483,78,0,29,19,139,orange);part(-483,183,0,31,21,19,cream);
    part(0,190,0,66,58,31,cream);part(0,221,0,11,11,45,navy);
    for(int i=0;i<4;++i){
        const auto blade=[&](double r,double w,bool tail){
            const double a=t*(tail?1.26:.61)+i*1.570796327;
            const double x=r*std::cos(a)-w*std::sin(a),z=r*std::sin(a)+w*std::cos(a);
            return tail?at(-483+x,157+z,-27):at(x,265,z);
        };
        for(bool tail:{false,true}){
            const double span=tail?93:420,width=tail?9:16;
            const auto strip=[&](double a,double b,unsigned color){
                quad(blade(a,-width,tail),blade(b,-width,tail),blade(b,width,tail),blade(a,width,tail),color);
            };
            strip(0,span*.87,navy);strip(span*.87,span,yellow);
        }
    }
    const float cx=float((p.x-origin.x)/island_render_radius),cz=float((p.z-origin.z)/island_render_radius);
    const float cb=float(std::cos(bank)),sb=float(std::sin(bank)),cp=float(std::cos(pitch)),sp=float(std::sin(pitch));
    for(auto& v:std::span(vertices).subspan(base)){
        const float x=v.x-cx,z=v.z-cz;
        const float h=v.y-float((datum-y)/island_render_radius);
        const float across=z*cb-h*sb;
        const float up=h*cb+z*sb;
        const float along=x*cp-up*sp;
        v.y+=up*cp+x*sp-h;
        v.x=cx+dx*along-dz*across;v.z=cz+dz*along+dx*across;
    }
}
std::span<const GpuVertex> with_dispatch(std::size_t base,const adv::Dispatch& job,
        const adv::Craft& local,const adv::Party& party,double tick){
    vertices.resize(base);
    constexpr unsigned gold=0xffc448,mint=0x54f0ca,ink=0x21384a;
    const double progress=double(job.hold)/job.duration();
    const auto visible=[&](Point p){return adv::distance(p,local.p)<48000.;};
    if(const auto& wave=job.invasion){
        const auto p=job.goal();
        if(visible(p)){
            const auto y=adv::flight_ground(island,p)-6800.;
            const unsigned light=wave->fast()?0xff5890:0x62ffe5;
            const auto rim=[&](double angle,double r,double h){
                return Corner{p+Point{std::sin(angle),std::cos(angle)}*r,y-h};
            };
            for(int i=0;i<24;++i){
                const double a=i*6.28318530718/24,b=(i+1)*6.28318530718/24;
                quad(rim(a,770,250),rim(b,770,250),rim(b,1730,0),rim(a,1730,0),i%2?0x85859f:0x746e96);
                quad(rim(a,1730,0),rim(b,1730,0),rim(b,1730,-110),rim(a,1730,-110),
                    (i+wave->tick/2)%3?0x313556:light);
                tri(rim(a,1730,-110),rim(b,1730,-110),{p,y+480},0x383459);
                quad(rim(a,770,250),rim(b,770,250),rim(b,430,700),rim(a,430,700),0x255a81);
                tri(rim(a,430,700),rim(b,430,700),{p,y-780},light);
            }
        }
        const auto first=vertices.size();
        for(const auto& trail:wave->trails){
            auto pulse=trail.pulse;
            const Point at{90.*pulse.head.x,90.*pulse.head.z};
            if(!visible(at))continue;
            pulse.head={float((at.x-origin.x)/90.),pulse.head.y+float(datum/90.),float((at.z-origin.z)/90.)};
            flight_art::laser_pulse(vertices,pulse);
        }
        constexpr float scale=float(90./(flight_art::scale*island_render_radius));
        for(auto& v:std::span(vertices).subspan(first)){v.x*=scale;v.y*=scale;v.z*=scale;}
        return vertices;
    }
    const auto part=[&](Point p,double y,double w,double l,double h,unsigned color){
        box(p,y,w,l,h,color,mix(color,0xffffff,.2),false);
    };
    if(visible(job.goal())){
        // A broken ring follows the slope instead of disappearing into the uphill side.
        const auto ring=[&](double angle,double width){
            const auto p=job.goal()+Point{std::sin(angle),std::cos(angle)}*(job.radius()+width);
            return Corner{p,adv::flight_ground(island,p)-70};
        };
        for(int i=0;i<32;++i){
            const double a=i*.19635;
            quad(ring(a,-45),ring(a+.16,-45),ring(a+.16,45),ring(a,45),i<32*progress?mint:gold);
        }
    }
    const auto smoke=[&](Point at,double size,double intensity){
        const auto y=adv::flight_ground(island,at);
        for(int i=0;i<16;++i){
            const double f=std::fmod(tick*.025+i*.0625,1.);
            const auto p=at+Point{f*245+std::cos(i*13.)*62,std::sin(i*13.)*55}*size;
            const double r=(42+f*62)*size*intensity;
            part(p,y-760*f*size,r,r,r*1.6,f<.16?0xff5420:f<.29?gold:0x575560);
        }
    };
    const bool fire=job.job==adv::Job::fire;
    if(fire && visible(job.delivery))smoke(job.delivery,3.,job.loaded?1-progress:1.);
    if(!job.loaded && visible(job.pickup) && job.job==adv::Job::tow)smoke(job.pickup,1.,1.-progress);
    const auto& remote=party.drivers[job.pilot];
    const bool own=job.pilot==party.seat();
    const auto pilot=own?local.p:remote.pose().p;
    const double belly=own?local.height:remote.y;
    if((job.loaded || job.hold) && visible(pilot)){
        const double reach=adv::flight_ground(island,pilot)-belly-150;
        double length=job.loaded?std::lerp(470.,reach,progress):reach*std::min(1.,progress*2.);
        if(fire && job.loaded)length=470.;
        part(pilot,belly+length,6,6,length,ink);
        part(pilot,belly+length+12,16,16,32,gold);
        if(fire){
            part(pilot,belly+length+138,96,96,140,0xe25526);
            part(pilot,belly+length+8,83,83,14,job.loaded?0x52cbe9:ink);
            if(job.loaded && job.hold)for(int i=0;i<28;++i){
                const double t=std::fmod(tick*.10+i/28.,1.);
                const auto p=pilot+(job.delivery-pilot)*t+Point{std::sin(i*5.),std::cos(i*5.)}*(t*250.);
                part(p,std::lerp(belly+length+130,adv::flight_ground(island,job.delivery),t),24,24,90,0x71dfff);
            }
        }
    }
    if(!fire){
        const double lift=job.loaded?1.:std::max(0.,2*progress-1.);
        const auto p=job.pickup+(pilot-job.pickup)*lift;
        if(visible(p)){
            const auto floor=adv::flight_ground(island,p);
            const auto y=job.loaded?std::lerp(belly+620,floor,progress):std::lerp(floor,belly+620,lift);
            if(job.job==adv::Job::tow){
                part(p,y-30,105,207,67,0xd94728);
                part(p,y-97,91,103,54,0x426580);
                for(int x:{-1,1})for(int z:{-1,1})part(p+Point{x*95.,z*138.},y,21,34,64,ink);
            }else{
                part(p,y,55,123,24,gold);part(p,y-24,38,77,64,0xd64228);
                part(p+Point{0,89},y-24,28,29,60,0xffd49d);
                if(!job.hold && !job.loaded)part(p,y-90,12,12,360+90*std::sin(tick*.34),mint);
            }
        }
    }
    return vertices;
}
// The winch and the suspended car use the same interpolated flight path.
std::span<const GpuVertex> with_rescue(std::size_t base,const adv::Rescue& rescue,
                                      double fraction,RenderVehicle& car){
    vertices.resize(base);
    const auto pose=rescue.pose(fraction);
    const auto p=pose.heli;
    const double y=pose.belly,t=rescue.tick+fraction;
    const std::array<float,3> delta{float(pose.car.x-origin.x)-car.position[0],
        float(pose.car_y-datum)-car.position[1],float(pose.car.z-origin.z)-car.position[2]};
    const auto move=[&](auto& q){for(int i=0;i<3;++i)q[i]+=delta[i];};
    move(car.position);
    for(auto& sprite:car.sprites)move(sprite.position);
    rotorcraft(p,y,t,.6f,.8f);
    if(pose.cable>0){
        box(p,y+pose.cable,5,5,pose.cable,0x21384a,0x21384a,false);
        box(p,y+pose.cable+7,17,14,24,0xffca42,0xffca42,false);
    }
    if(t<30)for(int i=0;i<18;++i){
        const double angle=i*.349066;
        const double r=145.+std::fmod(t*14+i*51,310.);
        const auto wake=[&](double a,double d){
            return Corner{rescue.splash+Point{std::sin(a),std::cos(a)}*d,rescue.water-14.};
        };
        tri(wake(angle,r),wake(angle+.27,r),wake(angle+.12,r+34),i%2?0xa4e7ea:0xfff1cd);
    }
    return vertices;
}
static void rescue_camera(const Renderer& renderer,const RenderVehicle& car){
    const auto target=renderer.normalize_world({car.position[0],car.position[1]-390.f,car.position[2]});
    controls.target_x=target[0];controls.target_y=target[1];controls.target_z=target[2];
    controls.pitch=-.45f;controls.yaw=-1.92f;controls.distance=renderer.normalized_distance(2100.f);controls.zoom=1.85f;
}
