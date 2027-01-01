// The host advances the round at the island physics rate. Guests consume full
// snapshots, including the result, so missing a packet cannot repeat a score.
unsigned SocialFrame::duration() const {
    switch(mode){
    case SocialMode::race:case SocialMode::convoy:case SocialMode::photo:return 10*60*hz;
    case SocialMode::skill:return (marked?180:90)*hz;
    case SocialMode::pursuit:return 60*hz;
    default:return 90*hz;
    }
}

namespace {
bool valid_social(const SocialFrame& s,unsigned seat){
    if(!s || s.mode>SocialMode::pursuit || s.members>15 || !(s.members&1) || !(s.members&(1<<seat)) ||
       s.ticks>s.countdown+s.duration() || s.result>5*hz || (s.winners&~s.members))return false;
    if(s.mode==SocialMode::skill){
        if(s.marked>challenges.size())return false;
    }else if(s.marked&~s.members)return false;
    if(s.goal && !unpack_pin(s.goal))return false;
    if(s.mode==SocialMode::photo && s.scores[0]>2*hz)return false;
    for(auto car:s.patrol)if(car && !unpack_pin(car))return false;
    return true;
}
}

const char* Party::start_social(SocialMode mode,std::optional<Point> goal,unsigned challenge){
    if(!leader() || social || mode==SocialMode::off || mode>SocialMode::pursuit)return "Host starts in free drive";
    if(size()<2)return "Waiting for a second driver";
    SocialFrame round;
    round.mode=mode;
    if(mode==SocialMode::skill && challenge){
        if(challenge>challenges.size() || challenges[challenge-1].kind==ChallengeKind::flight)return "Choose a road skill";
        round.marked=std::uint8_t(challenge);
        round.goal=pack_pin(challenges[challenge-1].start);
    }
    const auto here=drivers[0].pose().p;
    const bool route=mode==SocialMode::race || mode==SocialMode::convoy;
    if(route && (!goal || distance(*goal,here)<9000))return "Set GPS at least 100 m away";
    if(mode==SocialMode::hill)round.goal=pack_pin(here);
    if(route || mode==SocialMode::photo)round.goal=pack_pin(goal.value_or(here));
    unsigned banked=0,completed=0;
    for(unsigned i=0;i<slots;++i){
        const auto& d=drivers[i];
        if(!d.level)continue;
        if(d.event || !road_car(d.model) || (i && !fresh(i)))return "Everyone needs a car in free drive";
        if((route || mode==SocialMode::infection) && distance(here,d.pose().p)>7200)
            return "Gather within 80 m of P1";
        round.members|=1u<<i;
        if(d.banked)banked|=1u<<i;
        if(d.action)completed|=1u<<i;
        if(mode==SocialMode::pursuit){
            const auto yaw=d.yaw*6.28318530718/65536.;
            link->police[i]=d.pose().p-Point{-std::sin(yaw),std::cos(yaw)}*7200.;
            round.patrol[i]=pack_pin(link->police[i]);round.yaw[i]=d.yaw>>8;
            link->routes[i].clear();
        }
    }
    if(mode==SocialMode::infection)round.marked=1;
    if(route){link->formation=distance(*goal,here)*.5;link->together=0.;}
    link->previous=here;link->banked=banked;link->completed=completed;
    social=round;
    ++link->serial;link->destination=social_event;link->started=GetTickCount64();link->next_send=0;
    return nullptr;
}

void Party::advance_social(const Island& island,const DriverState& self){
    if(!leader() || !social)return;
    auto& r=social;
    if(r.result){
        if(++r.result>=5*hz){r={};link->destination=0;link->next_send=0;}
        return;
    }
    drivers[0]=self;
    for(unsigned i=1;i<slots;++i)if((r.members&(1u<<i)) && !fresh(i))return;
    const auto lead=self.pose().p,goal=unpack_pin(r.goal).value_or(lead);
    const auto travelled=distance(link->previous,lead);
    link->previous=lead;
    const bool playing=++r.ticks>r.countdown;
    const auto finish=[&](unsigned winners){r.winners=std::uint8_t(winners);r.result=1;};
    unsigned inside=0,together=0,total=0,best=0,leaders=0,infected=r.marked;
    for(unsigned i=0;i<slots;++i){
        const unsigned bit=1u<<i;
        if(!(r.members&bit))continue;
        const auto& d=drivers[i];
        const auto p=d.pose().p;
        auto& score=r.scores[i];
        const bool bank=d.banked && !(link->banked&bit);
        if(d.banked)link->banked|=bit;else link->banked&=~bit;
        const bool completed=d.action && !(link->completed&bit);
        if(d.action)link->completed|=bit;else link->completed&=~bit;
        if(!playing)continue;
        const auto left=distance(goal,p);
        switch(r.mode){
        case SocialMode::race:
            if(left<1350.)inside|=bit;
            break;
        case SocialMode::convoy:
            if(distance(lead,p)<7200.)together|=bit;
            if(left<3600.)inside|=bit;
            break;
        case SocialMode::skill:
            if(r.marked){
                if(completed && d.challenge_id==r.marked)score=std::max(score,d.score);
            }else if(bank)score=std::max(score,d.chain);
            break;
        case SocialMode::crew:
            if(bank)score=std::uint16_t(std::min(65535u,unsigned(score)+d.chain));
            if(score)together|=bit;
            break;
        case SocialMode::photo:
            if(left<1800. && !d.speed && !d.stage)inside|=bit;
            break;
        case SocialMode::hill:
            if(left<4050. && std::abs(d.y-island.ground(goal))<1350)inside|=bit;
            break;
        case SocialMode::infection:
            // Only a player infected before this tick can pass it on.
            for(unsigned j=0;j<slots;++j)if((r.marked&(1u<<j)) && std::abs(d.y-drivers[j].y)<210 &&
                distance(p,drivers[j].pose().p)<420.)infected|=bit;
            break;
        case SocialMode::pursuit:{
            if(r.marked&bit)break;
            auto& car=link->police[i];
            auto& path=link->routes[i];
            const auto gap=distance(car,p);
            // Refresh staggered routes on long runs. Close pursuit follows the
            // actual car, so a last-second turn or off-road shortcut still works.
            if(gap>4500. && (path.empty() || (r.ticks+i*3)%hz==0)){
                path=island.route(car,p);
                std::reverse(path.begin(),path.end());
            }
            while(!path.empty() && distance(path.back(),car)<600.)path.pop_back();
            const auto target=gap>4500. && !path.empty()?path.back():p;
            const auto delta=target-car;
            const auto len=distance(target,car);
            if(len>1.){
                const double speed=std::min(630.,310.+gap*.012+(r.ticks-r.countdown)*.12);
                car=car+delta*(std::min({len,speed,std::max(0.,gap-380.)})/len);
                r.yaw[i]=std::uint8_t(int(-std::atan2(delta.x,delta.z)*256./6.28318530718));
                r.patrol[i]=pack_pin(car);
            }
            if(distance(car,p)<900. && std::abs(island.ground(car)-d.y)<300.)++score;
            else score=score>2?score-2:0;
            if(score>=r.capture)r.marked|=bit;
            break;
        }
        default:break;
        }
        total+=score;
    }
    if(!playing)return;
    switch(r.mode){
    case SocialMode::race:
        if(inside)finish(inside);
        break;
    case SocialMode::convoy:
        r.marked=together;
        if(together==r.members && travelled<1400.)link->together+=travelled;
        r.scores[0]=std::uint16_t(std::min(100.,100.*link->together/link->formation));
        if(inside==r.members && r.scores[0]==100)finish(r.members);
        break;
    case SocialMode::crew:
        r.marked=together;
        if(together==r.members && total>=r.quota*size())finish(r.members);
        break;
    case SocialMode::photo:
        r.marked=inside;
        if(inside!=r.members)r.scores[0]=0;
        else if(++r.scores[0]>=2*hz)finish(r.members);
        break;
    case SocialMode::hill:
        r.marked=inside;
        if(std::has_single_bit(inside) && ++r.scores[std::countr_zero(inside)]>=r.hold)finish(inside);
        break;
    case SocialMode::infection:
        r.marked=std::uint8_t(infected);
        if(infected==r.members)finish(1);
        break;
    case SocialMode::pursuit:
        if(r.marked==r.members)finish(0);
        break;
    default:break;
    }
    if(r.result || r.remaining())return;
    if(r.mode==SocialMode::hill || r.mode==SocialMode::skill){
        for(unsigned i=0;i<slots;++i){
            if(r.scores[i]>best){best=r.scores[i];leaders=0;}
            if(best && r.scores[i]==best)leaders|=1u<<i;
        }
    }else if(r.mode==SocialMode::infection || r.mode==SocialMode::pursuit)leaders=r.members&~r.marked;
    finish(leaders);
}
