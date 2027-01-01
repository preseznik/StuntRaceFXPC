// Distances come from island coordinates (90 units per metre), including across rebases.
namespace {
constexpr double kmh=3.6*hz/90.;
unsigned reading(double value){return unsigned(std::clamp(std::round(value),0.,9999.));}

bool close_pass(const SkillFrame& f,double height,std::span<const Motorist> traffic){
    const auto motion=f.p-f.previous;
    const auto forward=motion*(1./distance(f.previous,f.p));
    for(const auto& car:traffic){
        if(std::abs(height-car.y)>180 || distance(f.p,car.p)>1500.)continue;
        // Test the swept separation as the player's nose passes the other car.
        const auto a=car.previous-f.previous,b=car.p-f.p;
        const double start=dot(a,forward),end=dot(b,forward);
        if(start<=0 || end>0 || start-end<60 || distance(car.p,car.previous)>700)continue;
        const double gap=distance(a+(b-a)*(start/(start-end)),{})-car.width();
        if(gap>100 && gap<310)return true;
    }
    return false;
}
}

bool Session::freestyle(Drive& drive,Point previous,std::span<const Motorist> traffic){
    if(active || race || dispatch || drive.recovered || drive.rescue() || (drive.craft() && !drive.craft()->flying())){
        skills={};return false;
    }
    SkillFrame frame{previous,drive.position()};
    frame.flying=bool(drive.craft());
    if(!frame.flying){
        const auto& car=drive.vehicle();
        frame.air=car.body.word(0x44)>=4;
        frame.drift=car.drift_charge_ticks!=0;
        frame.draft=drive.drafting();
        frame.prop=drive.hit_prop;
        frame.crash=drive.crashed;
        // Backing up cannot trip a camera. Let an existing chain bank normally.
        if(std::int16_t(car.body.word(0x4a))<0){
            frame.previous=frame.p;
            if(!skills.result_ticks)skills.id=skills.score=0;
        }
        if(!frame.air && !skills.cooldown && distance(frame.p,frame.previous)>170.)
            frame.near_miss=close_pass(frame,std::int16_t(car.body.word(0x20))+70,traffic);
    }
    const auto before=profile;
    if(!skills.update(frame,profile))return false;
    if(!before.champion(vale_cup) && profile.champion(vale_cup))drive.apply_upgrades();
    announce_unlocks(before);
    if(!before.all_cups() && profile.all_cups())waypoint=finale_start;
    return true;
}

bool Skills::update(const SkillFrame& f,Profile& profile){
    const double travel=distance(f.previous,f.p);
    if(f.crash || travel>1400.){
        *this={};return false;
    }
    if(id && (spot().kind==ChallengeKind::flight)!=f.flying)*this={};
    if(bank_ticks && !--bank_ticks)banked=0;
    if(cooldown)--cooldown;
    if(result_ticks && !--result_ticks)id=score=0;
    const auto add=[&](unsigned value,const char* name){
        trick=name;points+=value;++steps;idle=0;
    };
    if(points)++idle;
    if(f.air){
        if(!air)takeoff=f.previous;
        ++air;
    }else{
        if(air>=4)add(std::min(400u,air*20),"Clean landing");
        if(f.prop && travel>65)add(50,"Smash");
        if(f.near_miss && !cooldown){add(150,"Near miss");cooldown=hz;}
    }
    const auto sustain=[&](unsigned& counter,bool on,unsigned duration,unsigned value,const char* name){
        if(!on)counter=0;
        else if(++counter>=duration){counter=0;add(value,name);}
    };
    sustain(drifting,!f.air && f.drift && travel>80,hz/2,100,"Drift");
    sustain(drafting,!f.air && f.draft && travel>100,hz,100,"Draft");
    sustain(fast,!f.flying && !f.air && travel*kmh>=150,2*hz,125,"Speed");
    bool changed=false;
    const auto award=[&](unsigned experience,unsigned cash){
        profile.xp=std::min(xp_cap,profile.xp+experience);
        profile.credits=std::min(1000000000,profile.credits+int(cash));
        changed=true;
    };
    if(!f.air && points && (idle>=3*hz || total()>=10000)){
        banked=total();bank_ticks=3*hz;
        xp=std::max(1u,banked/100);bux=banked/1000*10;
        award(xp,bux);
        steps=points=idle=0;
    }

    // Measure crossings between physics ticks. Quantising to a whole tick can
    // change the medal at the same speed depending on where the run started.
    const auto fraction=[&](Point gate,Point forward){
        return dot(gate-f.previous,forward)/dot(f.p-f.previous,forward);
    };
    const auto finish=[&](double value){
        score=reading(value);result_ticks=4*hz;
        auto& best=profile.records[id-1];
        record=score>best;
        earned=0;
        if(!record)return;
        earned=spot().medals(score)-spot().medals(best);
        best=std::uint16_t(score);
        award(25*earned,50*earned);
    };
    if(id && !result_ticks){
        const auto& c=spot();
        const auto from=reverse?c.finish:c.start,to=reverse?c.start:c.finish;
        ++ticks;
        if(c.kind==ChallengeKind::jump){
            if(f.air)score=reading((f.p.z-takeoff.z)/90.);
            if(ticks>5*hz || f.p.z<from.z || (!air && f.p.z>c.bend.z))id=0;
            else if(!f.air && air){
                const double lip=c.bend.z-jump_gap;
                if(air>=4 && std::abs(takeoff.z-lip)<1200 && std::abs(takeoff.x-from.x)<jump_width &&
                   f.p.z>c.bend.z)finish((f.p.z-takeoff.z)/90.);
                else id=0;
            }
        }else{
            const auto a=middle?c.bend:from,b=middle?to:c.bend;
            const auto dir=(b-a)*(1./distance(a,b));
            const double along=dot(f.p-a,dir);
            const double offset=distance(a+dir*along,f.p);
            if(ticks>30*hz || along< -1000 || offset>1800 || along>distance(a,b)+1200)id=0;
            else{
                const bool crossed=crosses(f.previous,f.p,b,dir,1500.);
                const double elapsed=ticks-start_fraction+(crossed?fraction(b,dir):1.);
                const double progress=(middle?distance(from,c.bend):0.)+std::clamp(along,0.,distance(a,b));
                // Each metre counts at most once, even when circling back.
                if(f.drift && !f.air && travel>80)
                    drift_distance+=std::clamp(progress-furthest,0.,travel);
                furthest=std::max(furthest,progress);
                score=reading(c.kind==ChallengeKind::drift?drift_distance/90.:progress*kmh/elapsed);
                if(crossed){
                    if(middle)finish(score);
                    else middle=true;
                }
            }
        }
        if(!id)score=0;
    }else if(!f.air && travel>30.){
        for(unsigned i=0;i<challenges.size();++i){
            const auto& c=challenges[i];
            if((c.kind==ChallengeKind::flight)!=f.flying)continue;
            const bool camera=c.kind==ChallengeKind::camera;
            const auto dir=c.forward();
            const auto back=c.zone()?(c.bend-c.finish)*(1./distance(c.bend,c.finish)):Point{};
            const bool backwards=c.zone() && crosses(f.previous,f.p,c.finish,back,1200.);
            if(!backwards && !crosses(f.previous,f.p,c.start,dir,c.kind==ChallengeKind::jump?jump_width:1000.,camera))continue;
            // Do not immediately re-arm a zone while leaving the finish gate.
            if(id==i+1 && result_ticks>3*hz)continue;
            id=i+1;ticks=score=result_ticks=earned=0;middle=record=false;furthest=drift_distance=0;
            reverse=backwards;
            start_fraction=backwards?fraction(c.finish,back):fraction(c.start,dir);
            if(camera)finish(travel*kmh);
            break;
        }
    }
    if(!f.air)air=0;
    return changed;
}
