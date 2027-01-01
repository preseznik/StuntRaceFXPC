#include "srf/adventure.hpp"
#include "srf/custom_content.hpp"
#include "srf/driving_input.hpp"
#include "srf/local_race.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <windows.h>

namespace srf::adventure {
namespace {
constexpr int first_prize=300,repeat_prize=100;
constexpr unsigned max_ticks=hz*60*60*24;
void create_parent(const std::filesystem::path& file) {
    if(file.has_parent_path())std::filesystem::create_directories(file.parent_path());
}
Vehicle make_car(const Rom& rom,unsigned car,RacePosition p,std::uint16_t yaw) {
    const auto definition=rom.u16(Rom::lorom_offset(0x03b6f1)+2*chassis(car));
    auto v=create_vehicle(rom.bytes(),definition,p,yaw,1,rom.bytes()[Rom::lorom_offset(0x03b7b1)+chassis(car)]&3,0);
    if(car>=classic_gt && car<item_count)v.custom_shell=classic_gt_shell+(car-classic_gt);
    v.body.word(0x1c)|=8;
    return v;
}
}
namespace {
constexpr std::array<unsigned,8> thresholds{0,250,650,1150,1800,2450,3150,3900};
constexpr unsigned xp_cap=1000000000;
}
double Showcase::progress(Point p) const {
    const auto v=finish-start,d=p-start;
    return (v.x*d.x+v.z*d.z)/(v.x*v.x+v.z*v.z);
}
Point Showcase::rival(double ticks) const {
    const double t=ticks/duration;
    if(event==ferry_dash){
        // Arrive at the near pier as the bridge starts to lift, then glide under it.
        const double after=std::max(0.,ticks-duration)/hz;
        const double x=t<1?-9400.*(1.-t):780.*after*after;
        return {x-bridge_width,(river_south+river_north)*.5};
    }
    // Rolling starts keep the train and jet in view from the grid.
    if(event==jet_dash)return start+(finish-start)*(.18+t*(.49+.33*t))-right()*3290.;
    const double along=.1+.9*t;
    // Three level crossings on the same road. Keep the line straight at the depots.
    const double u=std::clamp((along-1.)/.26,-2.5,.5);
    return start+(finish-start)*along-right()*(2150.*std::sin(u*3.14159265359));
}
#include "adventure_schedule.inc"
Point Round::start(const Island& map) const {
    if(kind==circuit)return map.circuits.at(id).parking();
    if(kind==skill)return challenges.at(id).start;
    return map.sites.at(ferry+id);
}
bool Profile::completed(Round r) const {
    if(r.kind==Round::circuit)return circuit_best.at(r.id)!=0;
    if(r.kind==Round::skill)return challenges.at(r.id).medals(records.at(r.id))>0;
    return best.at(r.id)!=0;
}
unsigned Profile::rounds(Cup cup) const {
    const auto& pair=championships.at(cup).rounds;
    return unsigned(completed(pair[0]))+unsigned(completed(pair[1]));
}
bool Profile::all_cups() const {
    for(unsigned i=0;i<cup_count;++i)if(!champion(Cup(i)))return false;
    return true;
}
unsigned Profile::level() const {
    return unsigned(std::upper_bound(thresholds.begin(),thresholds.end(),xp)-thresholds.begin());
}
unsigned Profile::level_base_xp() const {return thresholds[level()-1];}
RivalSetup Profile::rival_setup() const {
    RivalSetup setup;
    setup.level=std::uint8_t(level());
    for(unsigned i=0;i<upgrade_count;++i)setup.bonus[i]=std::uint8_t(bonus(Upgrade(i)));
    return setup;
}
unsigned Profile::next_level_xp() const {
    return level()<thresholds.size()?thresholds[level()]:0;
}
Prize Profile::circuit_prize(unsigned id,unsigned place) const {
    const unsigned earned=(circuit_best.at(id)?80:200)+25*(4-place);
    return {int(earned),earned};
}
void Profile::finish_circuit(unsigned id,unsigned ticks,unsigned place){
    if(id>=circuit_count || !ticks || ticks>max_ticks || place<1 || place>4 || level()<1+id/3)return;
    auto& best_time=circuit_best[id];
    const auto prize=circuit_prize(id,place);
    xp=std::min(xp_cap,xp+prize.xp);
    credits=std::min(1000000000,credits+prize.bux);
    if(!best_time || ticks<best_time)best_time=ticks;
}
bool Profile::unlocked(Event e) const {
    if(e==grand_tour)return all_cups();
    if(best[e])return true;
    if(mission(e))return level()>=race_level(e);
    switch(e){
    case ferry_dash:return true;
    case star_run:return best[ferry_dash] || level()>=2;
    case downhill:return best[star_run] || level()>=3;
    case island_run:return best[ferry_dash] && best[star_run] && best[downhill];
    case sound_sprint:case orchard_sprint:case cinder_sprint:
    case train_dash:case jet_dash:case snow_rally:return level()>=race_level(e);
    default:return false;
    }
}
unsigned Profile::next_race() const {
    if(!best[grand_tour] && all_cups())return finale_start;
    for(unsigned i=0;i<circuit_count;++i)
        if(!circuit_best[i] && level()>=1+i/3)return site_count+i;
    // Prefer a race with opponents over a solo challenge.
    for(unsigned i=sound_sprint;i<=grand_tour;++i)
        if(!best[i] && unlocked(Event(i)))return ferry+i;
    for(unsigned i=0;i<sound_sprint;++i)
        if(!best[i] && unlocked(Event(i)))return ferry+i;
    for(auto e:missions)if(!best[e] && unlocked(e))return ferry+unsigned(e);
    return no_destination;
}
std::string Profile::requirement(Event e) const {
    if(unlocked(e))return {};
    if(e==grand_tour)return "Finish all 5 regional cups";
    if(e>=sound_sprint)return "Race opens at level "+std::to_string(race_level(e));
    if(e==star_run)return "Finish the ferry or reach Lv 2";
    if(e==downhill)return "Finish Quarry Stars or reach Lv 3";
    for(auto lead:{ferry_dash,star_run,downhill})if(!best[lead])return std::string("Finish ")+event_names[lead];
    return {};
}
Prize Profile::event_prize(Event e) const {
    if(mission(e))return best[e]?Prize{175,100}:Prize{500,300};
    if(e==grand_tour)return best[e]?Prize{400,150}:Prize{2000,800};
    return {(best.at(e)?repeat_prize:first_prize)*(e==island_run?2:1),best[e]?80u:200u};
}
int Profile::reward(Event e,unsigned ticks) {
    if(!ticks || ticks>max_ticks || !unlocked(e))return 0;
    const auto [amount,earned]=event_prize(e);
    xp=std::min(xp_cap,xp+earned);
    if(!best[e] || ticks<best[e])best[e]=ticks;
    credits=std::min(credits,1000000000-amount)+amount;
    return amount;
}
std::optional<unsigned> home_at(Point p){
    for(unsigned i=0;i<homes.size();++i){
        const auto delta=p-homes[i].bay();
        if(std::abs(delta.x)<365 && std::abs(delta.z)<455)return i;
    }
    return {};
}
bool Profile::set_home(unsigned i){
    if(i>=homes.size())return false;
    if(!has_home(i)){
        if(credits<homes[i].price)return false;
        credits-=homes[i].price;
        garages|=1u<<i;
    }
    home=i;
    return true;
}
const Vendor* vendor_at(Point p) {
    for(const auto& shop:vendors)if(distance(p,shop.bay)<1600 || distance(p,shop.building())<1300)return &shop;
    return nullptr;
}
std::optional<Item> Profile::find_barn(Point p){
    for(auto& barn:barns)if(!owns(barn.car) && distance(p,barn.door)<1250){
        collection|=1u<<barn.car;
        return barn.car;
    }
    return {};
}
bool Profile::owns(unsigned item) const {
    if(item>=item_count)return false;
    if(item==classic_gt)return champion(sound_cup);
    if(item==dune_buggy)return champion(ember_cup);
    if(item==drift_rs)return champion(bay_cup);
    if(item<boost_kit)return owned&(1<<item);
    if(item>=comet)return collection&(1u<<item);
    if(item==boost_kit)return tier(boost_power)!=0;
    if(item==endurance)return tank==flight_seconds.size()-1;
    return fleet&(1u<<item);
}
bool Profile::available(unsigned item) const {
    return (item<classic_gt || item==comet) && level()>=offers[item].level && (item!=endurance || owns(tern));
}
bool Profile::upgrade(Upgrade line){
    if(line>=upgrade_count)return false;
    const auto current=tier(line);
    const auto& prices=upgrades[line].cost;
    if(current>=prices.size() || credits<prices[current])return false;
    credits-=prices[current];
    cars[selected].levels[line]=current+1;
    return true;
}
bool Profile::purchase(unsigned item) {
    if(!available(item))return false;
    if(owns(item)){
        if(!road_car(item))return false;
        selected=int(item);
        return true;
    }
    if(item==boost_kit)return upgrade(boost_power);
    if(credits<offers[item].price)return false;
    credits-=offers[item].price;
    if(item<boost_kit){owned|=1<<item;selected=int(item);}
    else if(item==comet){collection|=1u<<item;selected=comet;}
    else if(item==endurance)++tank;
    else fleet|=1u<<item;
    return true;
}
ProfileLock::ProfileLock(const std::filesystem::path& file) {
    create_parent(file);
    auto path=file;path+=L".lock";
    handle_=CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,0,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(handle_==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot open the Adventure Trax save for exclusive play.");
}
ProfileLock::~ProfileLock(){CloseHandle(handle_);}
// V8 appends the helicopter and dispatch records to V7's slots.
// V9 adds train and jet records and inserts two starts before North Pier.
// V10 appends personal bests in the stable challenge table order.
// V11 appends two event times, two rings and five skill records, inserts
// two starts before North Pier and permits selecting earned cars.
// V12 appends ownership and one setup per road car. The earlier global
// workshop row remains the guaranteed minimum tier, even on future cars.
// Changing these slots requires a versioned migration before writing a career.
static_assert(main_circuit_count==15 && circuit_count==23 && event_count==16 && site_count==25 &&
              homes.size()==6 && pickups.size()==16 && item_count==16 && upgrade_count==4 &&
              ferry_dash==0 && star_run==1 && downhill==2 && island_run==3 &&
              sound_sprint==4 && orchard_sprint==5 && cinder_sprint==6 && train_dash==7 && jet_dash==8 &&
              garage==0 && ferry==1 && quarry==2 && ridge==3 && lighthouse==4 && sound_start==5 &&
              orchard_start==6 && cinder_start==7 && train_start==8 && jet_start==9 && snow_start==10 && finale_start==11 &&
              snow_rally==9 && grand_tour==10 && avalanche==11 && eruption==12 && delivery==13 &&
              shore_rival==14 && bay_rival==15 && terminal==17 && booth==18 && marina==19 &&
              harbor_view==20 && lake_view==21 && pass_view==22 && ember_view==23 && falls_view==24 &&
              coupe==0 && four_wd==1 && f_type==2 && boost_kit==3 && skimmer==4 &&
              switchback==5 && tern==6 && endurance==7 && solar_tern==8 && helicopter==9 &&
              classic_gt==10 && dune_buggy==11 && drift_rs==12 && comet==13 && pine_scout==14 && dusk==15 &&
              road_cars==std::array{coupe,four_wd,f_type,classic_gt,dune_buggy,drift_rs,comet,pine_scout,dusk} &&
              challenges.size()==14 && job_count==4 && unsigned(Job::tow)==0 && unsigned(Job::mountain)==1 && unsigned(Job::fire)==2 &&
              unsigned(Job::invasion)==3 &&
              boost_duration==0 && boost_power==1 && tires==2 && engine==3,
              "Adventure Trax save layout changed. Preserve old slots or migrate existing careers.");
Profile Profile::load(const std::filesystem::path& file) {
    if(!std::filesystem::exists(file))return {};
    std::ifstream in(file);
    Profile p;
    std::string tag;
    if(!(in>>tag) || !tag.starts_with("ADVENTURE") ||
       !((tag.size()==10 && tag[9]>='1' && tag[9]<='9') ||
         (tag.size()==11 && tag[9]=='1' && tag[10]>='0' && tag[10]<='4')))
        throw std::runtime_error("Unsupported Adventure Trax save. Progress was not changed. Use the matching or a newer game build.");
    const int version=(tag.size()==11?10:0)+tag.back()-'0';
    const bool legacy=tag=="ADVENTURE1";
    const bool main_circuits_only=tag=="ADVENTURE2";
    bool old_bridge=false,kit=false;
    if(!(in>>p.credits>>p.owned>>p.selected>>kit) || (legacy && !(in>>old_bridge)) ||
       !(in>>p.discovered) || (!legacy && !(in>>p.xp)) ||
       p.credits<0 || p.credits>1000000000 || p.owned<1 || p.owned>7 || !road_car(p.selected) || (version<11 && p.selected>2) ||
       p.discovered<1 || p.discovered>=(1<<(version<7?13:version<9?16:version<11?18:version<14?20:int(site_count))) || p.xp>xp_cap)
        throw std::runtime_error("Invalid Adventure Trax save.");
    const auto records=[&](auto& times){
        for(auto& record:times)if(!(in>>record) || record>max_ticks)throw std::runtime_error("Invalid Adventure Trax record.");
    };
    // Three new starts precede the pier in the site list. Preserve older discovery bits.
    if(version<7)p.discovered=(p.discovered&31)|((p.discovered&~31)<<3);
    if(version<9)p.discovered=(p.discovered&255)|((p.discovered&~255)<<2);
    if(version<11)p.discovered=(p.discovered&1023)|((p.discovered>>10)<<12);
    p.tiers[boost_power]=kit;
    // V14 inserts five new starting sites ahead of the pier, after all V13 races.
    if(version<14)p.discovered=(p.discovered&4095)|((p.discovered>>12)<<terminal);
    auto event_times=std::span(p.best).first(version<7?4u:version<9?7u:version<11?9u:version<14?11u:unsigned(event_count));
    records(event_times);
    if(legacy)p.xp=200*unsigned(std::ranges::count_if(p.best,[](unsigned t){return t!=0;}));
    else {
        auto circuit_times=std::span(p.circuit_best).first(main_circuits_only?main_circuit_count:circuit_count);
        records(circuit_times);
    }
    if(version>=4){
        const unsigned valid=(1u<<skimmer)|(1u<<switchback)|(1u<<tern)|(1u<<solar_tern)|(version>=8?1u<<helicopter:0);
        if(!(in>>p.fleet>>p.tank) || (p.fleet&~valid) || p.tank>=flight_seconds.size() || (p.tank && !p.owns(tern)))
            throw std::runtime_error("Invalid Adventure Trax fleet.");
        for(auto item:{skimmer,switchback,tern,solar_tern,helicopter})
            if(p.owns(item) && !p.available(item))throw std::runtime_error("Locked Adventure Trax vehicle.");
    }
    if(version>=5 && (!(in>>p.garages>>p.home) || !(p.garages&1) ||
       p.garages>=(1u<<homes.size()) || !p.has_home(p.home)))
        throw std::runtime_error("Invalid Adventure Trax garage.");
    if(version>=6 && (!(in>>p.found) || p.found>=(1u<<(version<11?14:pickups.size()))))
        throw std::runtime_error("Invalid Adventure Trax collection.");
    if(version>=7){
        for(auto& tier:p.tiers)if(!(in>>tier) || tier>3)throw std::runtime_error("Invalid upgrade tier.");
        if(kit!=p.owns(boost_kit))throw std::runtime_error("Invalid boost kit.");
    }
    if(version>=8){
        for(unsigned i=0;i<job_count;++i){
            auto& count=p.jobs[i];
            if(!(in>>count) || count>xp_cap || (count && !p.owns(job_vehicle(Job(i)))))
                throw std::runtime_error("Invalid dispatch record.");
        }
    }
    if(version>=10)for(auto& score:std::span(p.records).first(version==10?9:challenges.size())){
        unsigned value;
        if(!(in>>value) || value>9999)throw std::runtime_error("Invalid roadside record.");
        score=std::uint16_t(value);
    }
    if(version>=12){
        if(!(in>>p.collection) || (p.collection&~((1u<<comet)|(1u<<pine_scout)|(1u<<dusk))) ||
           (p.owns(comet) && !p.available(comet)))throw std::runtime_error("Invalid garage collection.");
        for(auto car:road_cars){
            auto& setup=p.cars[car];
            auto& t=setup.trim;
            if(!(in>>t.build>>t.paint>>t.livery>>t.wheels) || !t.valid())
                throw std::runtime_error("Invalid garage customization.");
            for(auto& n:setup.levels)if(!(in>>n) || n>3)throw std::runtime_error("Invalid car upgrade.");
            if(!p.owns(car) && setup!=CarSetup{})throw std::runtime_error("Modified car not owned.");
        }
    }
    if(version>=13){
        unsigned count;
        if(!(in>>count) || (!count && version==13) || count>65536)throw std::runtime_error("Invalid road count.");
        for(unsigned i=0;i<count;++i){
            std::uint64_t key;
            if(!(in>>key) || !unpack_pin(std::uint32_t(key>>32)) || !unpack_pin(std::uint32_t(key)) ||
               !p.driven.insert(key).second)throw std::runtime_error("Invalid road discovery.");
        }
    }
    if(!p.owns(p.selected) || (p.best[grand_tour] && !p.all_cups()))
        throw std::runtime_error("Invalid regional championship rewards.");
    if(!(in>>tag) || tag!="END" || (in>>tag))throw std::runtime_error("Incomplete Adventure Trax save.");
    return p;
}
void Profile::save(const std::filesystem::path& file) const {
    create_parent(file);
    // A drive past an event sign must not force a save upgrade.
    const bool expanded=std::ranges::any_of(missions,[&](Event e){return best[e]!=0;});
    const bool custom=expanded || !driven.empty() || collection || cars!=decltype(cars){};
    const bool regional=custom || selected>=int(classic_gt) || best[snow_rally] || best[grand_tour] || found>>14 ||
        std::ranges::any_of(std::span(records).subspan(9),[](auto score){return score!=0;});
    const bool roadside=regional || records!=ChallengeRecords{};
    const bool new_records=roadside || best[train_dash] || best[jet_dash];
    const bool dispatch_records=new_records || owns(helicopter) || jobs[unsigned(Job::invasion)];
    const auto format=expanded?"ADVENTURE14":!driven.empty()?"ADVENTURE13":custom?"ADVENTURE12":regional?"ADVENTURE11":roadside?"ADVENTURE10":new_records?"ADVENTURE9":dispatch_records?"ADVENTURE8":"ADVENTURE7";
    // Preserve the original bytes once, before the first autosave from a newer game.
    // Never replace an unreadable or future-version career with a new one.
    if(std::filesystem::exists(file)){
        std::ifstream previous(file);
        std::string tag;
        previous>>tag;
        if(tag!=format){
            Profile::load(file);
            auto backup=file;backup+=std::string(".v")+tag.substr(9)+".bak";
            std::filesystem::copy_file(file,backup,std::filesystem::copy_options::skip_existing);
        }
    }
    auto temp=file;temp+=L".tmp";
    std::ofstream out(temp,std::ios::trunc);
    const int original=(discovered&4095)|((discovered>>terminal)<<12);
    const int old_sites=(original&1023)|((original>>12)<<10);
    const int sites=expanded?discovered:regional?original:new_records?old_sites:(old_sites&255)|((old_sites>>2)&~255);
    out<<format<<'\n'<<credits<<' '<<owned<<' '<<selected<<' '<<(tiers[boost_power]!=0)<<' '<<sites<<' '<<xp<<'\n';
    for(auto t:std::span(best).first(expanded?unsigned(event_count):regional?11u:new_records?9u:7u))out<<t<<' ';
    for(auto t:circuit_best)out<<t<<' ';
    out<<'\n'<<fleet<<' '<<tank<<'\n'<<garages<<' '<<home<<'\n'<<found<<'\n';
    for(auto tier:tiers)out<<tier<<' ';
    if(dispatch_records){
        out<<'\n';
        for(auto count:jobs)out<<count<<' ';
    }
    if(roadside){
        out<<'\n';
        for(auto score:std::span(records).first(regional?records.size():9))out<<score<<' ';
    }
    if(custom){
        out<<'\n'<<collection;
        for(auto id:road_cars){
            const auto& t=cars[id].trim;
            out<<'\n'<<t.build<<' '<<t.paint<<' '<<t.livery<<' '<<t.wheels;
            for(auto n:cars[id].levels)out<<' '<<n;
        }
    }
    if(expanded || !driven.empty()){
        out<<'\n'<<driven.size();
        for(auto key:driven)out<<' '<<key;
    }
    out<<"\nEND\n";out.close();
    if(!out || !MoveFileExW(temp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
        throw std::runtime_error("Could not save Adventure Trax progress.");
}
namespace {
int obstacle_cell(double v){return int(std::floor(v/4096.));}
template<class Add> void cover_cells(Point a,Point b,Add add){
    // Include a full step at boost speed, even across a bucket boundary.
    for(int x=obstacle_cell(std::min(a.x,b.x)-1000);x<=obstacle_cell(std::max(a.x,b.x)+1000);++x)
        for(int z=obstacle_cell(std::min(a.z,b.z)-1000);z<=obstacle_cell(std::max(a.z,b.z)+1000);++z)add(x,z);
}
bool near_wall(Point p,const CourseWall& w){
    return p.x>=std::min(w.a.x,w.b.x)-1000 && p.x<=std::max(w.a.x,w.b.x)+1000 &&
           p.z>=std::min(w.a.z,w.b.z)-1000 && p.z<=std::max(w.a.z,w.b.z)+1000;
}
void translate_wall(CourseWall& wall,Point delta,int dy){
    for(auto* v:{&wall.a,&wall.b}){v->x+=int(delta.x);v->z+=int(delta.z);v->y+=dy;}
    wall.top_a+=dy;wall.top_b+=dy;
}
}
void Roadside::wall(Point a,Point b,double bottom_a,double bottom_b,double height){
    if(distance(a,b)<2)return;
    const CourseWall w{{int(std::round(a.x)),int(std::round(bottom_a)),int(std::round(a.z))},
        {int(std::round(b.x)),int(std::round(bottom_b)),int(std::round(b.z))},
        int(std::round(bottom_a-height)),int(std::round(bottom_b-height))};
    cover_cells(a,b,[&](int x,int z){cells[{x,z}].walls.push_back(w);});
}
void Roadside::tree(Trunk t){
    cover_cells(t.p,t.p,[&](int x,int z){cells[{x,z}].trees.push_back(t);});
}
const Roadside::Cell* Roadside::near_car(Point p) const {
    const auto it=cells.find({obstacle_cell(p.x),obstacle_cell(p.z)});
    return it==cells.end()?nullptr:&it->second;
}
void Drive::strike_trees(Point previous,std::span<const Trunk> trees){
    const auto travel=position()-previous;
    const double len=std::hypot(travel.x,travel.z);
    if(len<1.)return;
    auto& body=vehicle_.body;
    const auto y=std::int16_t(body.word(0x20));
    const auto direction=travel*(1./len);
    for(const auto& tree:trees){
        const auto d=tree.p-previous;
        const auto along=std::clamp(d.x*direction.x+d.z*direction.z,0.,len);
        if(y>tree.base+60 || y<tree.base-tree.height-80 ||
           distance(tree.p,previous+direction*along)>tree.radius+90.)continue;
        if(!fallen_.try_emplace(tree_key(tree.p),TreeFall{direction,ticks_}).second)continue;
        if(tree.marker)continue;
        for(int word:{0x2e,0x32,0x4a})body.word(word)=std::uint16_t(std::int16_t(body.word(word))*92/100);
    }
}
Drive::Drive(const Rom& rom,const Island& island,Profile& profile)
    :rom_(rom),island_(island),profile_(profile),directions_(extract_opponent_tuning(rom)) {
    const auto& house=homes.at(profile.home);
    spawn(house.exit,!profile.home?garage_heading:house.facing()>0?0:32768);
}
void Drive::spawn(Point p,std::uint16_t yaw,std::optional<int> safe_height) {
    craft_.reset();rescue_.reset();
    hit_prop=crashed=false;
    native_=nullptr;bridges_={};candidates_={};
    origin_={std::round(p.x),std::round(p.z)};
    // An intentional spawn on a causeway starts on the deck. Water depth is
    // relevant when falling from it, after the car has entered the simulation.
    const auto height=safe_height?*safe_height:island_.surface(p,island_.land_height(p)-160,bridge_position(),false).y;
    vehicle_=make_car(rom_,unsigned(profile_.selected),{0,std::int16_t(height-72),0},yaw);
    apply_upgrades();
    fuel_fraction_=drift_reward_=0;
    wheels_=extract_wheel_contact_tuning(rom_,tuning_.contact_parameters);
    context_={};input_={};safe_=p;safe_yaw_=yaw;safe_height_=height;
}
void Drive::apply_upgrades(){
    tuning_=extract_vehicle_tuning(rom_.bytes(),vehicle_.body.word(0x6e));
    const auto scale=[&](unsigned address,unsigned percent){
        auto& word=tuning_.words.at((address-0x2658)/2);
        word=std::uint16_t(std::min(32767u,word*(100+percent)/100));
    };
    const auto build=profile_.trim().build;
    unsigned power=profile_.bonus(engine)+(profile_.champion(vale_cup)?12:0);
    unsigned turn=profile_.bonus(tires);
    switch(profile_.selected){
    case classic_gt:power+=16;break;
    case dune_buggy:power+=10;turn+=8;break;
    case drift_rs:turn+=18;break;
    case comet:power+=8;turn+=12;break;
    case pine_scout:turn+=16;break;
    case dusk:power+=12;turn+=6;break;
    }
    if(build==street)power+=14;
    if(build==rally){power+=5;turn+=8;}
    if(build==drift)turn+=20;
    scale(0x2658,power);
    scale(0x265a,power+profile_.bonus(boost_power));
    for(unsigned address:{0x2662,0x2666,0x2668,0x266a})scale(address,turn);
}
Vehicle Drive::parked(unsigned car,Point p) const {
    const auto offset=p-origin_;
    return make_car(rom_,car,{std::int16_t(offset.x),std::int16_t(island_.ground(p)-64),std::int16_t(offset.z)},0);
}
Vehicle Drive::rival(unsigned car,const TrackPose& pose) const {
    return make_car(rom_,car,{0,std::int16_t(pose.y-70),0},pose.yaw);
}
bool Drive::stopped() const {
    if(craft_)return std::abs(craft_->speed)<.5;
    return std::abs(std::int16_t(vehicle_.body.word(0x4a)))<5 && vehicle_.body.word(0x44)<4;
}
double Drive::bridge_position() const {
    const double seconds=double(bridge_clock())/hz;
    if(seconds<12)return 1;
    if(seconds<14)return (14-seconds)*.5;
    return std::clamp((seconds-19)*.5,0.,1.);
}
double Drive::heading() const {
    return craft_?-craft_->yaw:vehicle_.body.word(0x24)*6.28318530718/65536.;
}
std::optional<Point> Drive::launch_point() const {
    const auto p=position();
    if(const auto* vendor=vendor_at(p);vendor && vendor->type==Dealer::docks && island_.water(vendor->launch()))
        return vendor->launch();
    if(island_.water(p))return p;
    // Also allow launching from a beach, but never teleport across the island.
    for(double r:{260.,540.,950.,1450.})for(int i=0;i<16;++i){
        const Point dir{std::sin(i*.392699082),std::cos(i*.392699082)};
        const auto q=p+dir*r;
        if(island_.water(q) && island_.water(q+dir*120))return q;
    }
    return {};
}
bool Drive::can_switch(unsigned item) const {
    return !rescue_ && profile_.owns(item) && item!=boost_kit && item!=endurance &&
        (offers[item].dealer!=Dealer::docks || launch_point().has_value());
}
bool Drive::switch_to(unsigned item) {
    if(!can_switch(item))return false;
    if(road_car(item)){
        profile_.selected=int(item);
        if(craft_)return_to_road();
        else spawn(position(),vehicle_.body.word(0x24));
        return true;
    }
    if(craft_ && craft_->item==item)return true;
    Craft next{};
    next.item=item;next.p=position();next.yaw=-heading();
    if(next.flying()){
        next.speed=item==helicopter?0:48;
        next.height=item==helicopter?flight_ground(island_,next.p)-3000.:std::min(island_.land_height(next.p),0.)-5200;
        if(craft_ && craft_->flying())next.height=craft_->height;
        if(item==tern)next.remaining=flight_seconds[profile_.tank]*hz;
    }else{
        next.p=*launch_point();
        if(distance(position(),next.p)>1.)next.yaw=std::atan2(next.p.x-position().x,next.p.z-position().z);
        next.height=island_.ocean(next.p)?525.:140.;
    }
    native_=nullptr;
    craft_=next;
    return true;
}
void Drive::return_to_road() {
    // Never put a car on open water, inside a tunnel, or on a moving bridge.
    const auto p=position();
    double best=std::numeric_limits<double>::max();
    TrackPose landing{};
    for(const auto& road:island_.roads){
        if(road.venue>=0 || road.road==bridge || road.road==tunnel || road.road==viaduct || road.road==circuit_road)continue;
        const auto v=road.b-road.a,d=p-road.a;
        const auto t=std::clamp((d.x*v.x+d.z*v.z)/std::max(1.,v.x*v.x+v.z*v.z),0.,1.);
        const auto q=road.a+v*t;
        const double range=distance(q,p);
        if(range>=best || island_.water(q))continue;
        best=range;
        const double dir=v.z*std::cos(heading())-v.x*std::sin(heading())<0?-1.:1.;
        landing={q,island_.deck(q,road,bridge_position()),std::uint16_t(int(-std::atan2(dir*v.x,dir*v.z)*65536./6.28318530718))};
    }
    if(best==std::numeric_limits<double>::max())spawn(safe_,safe_yaw_,safe_height_);
    else spawn(landing.p,landing.yaw,int(std::round(landing.y)));
}
// Anchor each funnel once so turning around never drags it along with the car.
void Front::advance(unsigned tick,Point player,double heading){
    const float t=float(tick%(240*hz))/hz;
    const auto ease=[&](float a,float b){
        const float f=std::clamp((t-a)/(b-a),0.f,1.f);
        return f*f*(3-2*f);
    };
    haze=ease(28,65)*(1-ease(88,116))+.65f*ease(178,207)*(1-ease(210,235));
    rain=ease(90,119)*(1-ease(171,205));
    gust=rain*(.75f+.25f*std::sin(t*1.19f))*std::sin(t*.58f);
    const auto strength=ease(119,134)*(1-ease(159,177));
    if(strength>0 && !funnel)
        center=player+Point{-std::sin(heading),std::cos(heading)}*27500.-Point{11500.,0};
    if(strength>0)center=center+Point{44.,-12.};
    funnel=strength;
    flash=rain*std::max(0.f,1.f-std::fmod(t,13.7f)*3.f);
}
Point Front::wind(Point p) const {
    const auto v=center-p;
    const double force=funnel*std::clamp(1.-distance(p,center)/17000.,0.,1.);
    return Point{gust,.32*gust}+Point{v.x-v.z,v.z+v.x}*(force/std::max(1200.,distance(p,center)));
}
void Drive::gust(Point wind){
    if(craft_){
        if(craft_->flying())craft_->yaw+=wind.x*.008;
        return;
    }
    auto& b=vehicle_.body;
    if(std::abs(std::int16_t(b.word(0x4a)))<40)return;
    const double strength=b.word(0x44)==4?18.:9.;
    for(int i:{0,1}){
        auto& v=b.word(0x2e + i*4);
        v=std::uint16_t(std::clamp(int(std::int16_t(v))+int(std::round(strength*(i?wind.z:wind.x))),-32768,32767));
    }
}
Rescue::Pose Rescue::pose(double fraction) const {
    const double t=tick+fraction;
    const auto ease=[&](double start,double end){
        const double u=std::clamp((t-start)/(end-start),0.,1.);
        return u*u*(3.-2.*u);
    };
    const double arrival=1.-ease(0,16),hook=ease(16,29),rise=ease(29,42);
    const double fly=ease(42,62),lower=ease(62,74),depart=ease(79,duration);
    const auto car=splash+(landing.p-splash)*fly;
    const auto heli=car+Point{2400,850}*(depart-arrival);
    const double height=std::min(water,landing.y)-640.;
    const double car_y=std::lerp(std::lerp(water+12.,height,rise),landing.y-72.,lower);
    const double belly=std::min(car_y-550.,std::lerp(water,landing.y,fly)-830.)-260.*(arrival+depart);
    return {car,heli,car_y,belly,(car_y-82.-belly)*hook*(1.-ease(74,79))};
}
void Drive::tow(){
    const auto& r=*rescue_;
    if(r.tick>=Rescue::duration){
        const auto at=r.landing;
        spawn(at.p,at.yaw,int(at.y));recovered=true;return;
    }
    const auto pose=r.pose();
    origin_=pose.car;
    auto& body=vehicle_.body;
    const int dy=int(std::round(pose.car_y))-std::int16_t(body.word(0x20));
    body.word(0x20)+=std::uint16_t(dy);
    for(auto& wheel:vehicle_.wheels)wheel.word(0x20)+=std::uint16_t(dy);
}
void Drive::recover() {
    if(craft_)return_to_road();
    else spawn(safe_,safe_yaw_,safe_height_);
    recovered=true;
}
void Drive::move_craft(std::uint16_t input,std::optional<std::int16_t> steering) {
    auto& c=*craft_;
    if(c.item==tern && !--c.remaining){recover();return;}
    const bool air=c.flying(),gas=input&0x10,brake=input&0x40,boost=input&0x400;
    const double steer=steering?*steering/32768.:double(bool(input&2))-double(bool(input&1));
    const double maximum=offers[c.item].speed/3.6;
    const bool rotor=c.item==helicopter;
    c.pulse=c.item==solar_tern && (input&drift_button);
    const double target=rotor?(brake?-9.:gas?maximum:0.):air?(brake?32.:gas||boost?maximum:maximum*.68):
        brake?-6.:gas||boost?maximum:0.;
    const double accel=rotor?(gas?18.:32.):brake?22.:boost?19.:air?14.:9.;
    c.speed+=std::clamp(target-c.speed,-accel/hz,accel/hz);
    const double lean=rotor?.35*std::clamp(std::abs(c.speed)/18.,0.,1.):air?-.70:-.34;
    c.bank+=(steer*lean-c.bank)*.28;
    c.yaw+=steer*(rotor?1.55:air?1.05:c.item==switchback?2.1:1.75)/hz*(c.speed<0 && !rotor?-1.:1.);
    const Point nose{std::sin(c.yaw),std::cos(c.yaw)};
    const auto travel=nose*(c.speed*90./hz);
    const auto uv=to_atlas(c.p+travel);
    const bool outside=uv.x<0 || uv.x>1536 || uv.z<0 || uv.z>1024;
    if(rotor){
        // Collective is independent of forward motion. Hold clearance over rising ground.
        const auto ground=flight_ground(island_,c.p);
        const double lift=double(boost)-double(bool(input&drift_button));
        const double clearance=std::clamp(ground-c.height+lift*135.,1080.,12600.);
        if(outside)c.speed=0;
        else c.p=c.p+travel;
        c.height=flight_ground(island_,c.p)-clearance;
        c.pitch+=(-.22*c.speed/maximum-c.pitch)*.2;
    }else if(outside)c.speed=0;
    else if(air){
        c.p=c.p+travel;
        const double terrain=std::min(island_.land_height(c.p),0.);
        const double ahead=std::min(island_.land_height(c.p+nose*3500.),0.);
        const double wanted=std::min(terrain,ahead)-(brake?3500:gas?10500:6800);
        const double old=c.height;
        c.height=std::min(terrain-3100.,old+std::clamp((wanted-old)*.09,-200.,180.));
        c.pitch+=std::clamp(std::atan2(old-c.height,90*c.speed/hz)-c.pitch,-.045,.045);
    }else{
        // Sweep the bow as well as the centre to keep the hull out of the banks.
        const int steps=std::max(1,int(std::ceil(distance({},travel)/75.)));
        for(int i=0;i<steps;++i){
            const auto q=c.p+travel*(1./steps);
            const auto bow=q+nose*(c.speed<0?-95.:135.);
            if(!island_.water(q) || !island_.water(bow)){c.speed=0;break;}
            bool pier=false;
            for(const auto& shop:vendors)if(shop.type==Dealer::docks){
                const auto local=bow-shop.bay;
                if(local.x>1170 && local.x<6090 && std::abs(local.z-690)<255) pier=true;
            }
            if(pier){c.speed=0;break;}
            c.p=q;
        }
        const double wave=std::sin(ticks_*.29+c.p.x*.001);
        c.height=(island_.ocean(c.p)?525.:140.)-6*wave;
        c.pitch=.022*wave+.05*c.speed/maximum;
    }
    if(distance(origin_,c.p)>12000.)origin_={std::round(c.p.x),std::round(c.p.z)};
}
Point Drive::position() const {
    if(craft_)return craft_->p;
    return origin_+Point{double(std::int16_t(vehicle_.body.word(0x1e))),double(std::int16_t(vehicle_.body.word(0x22)))};
}
WheelSurface Drive::at(std::int16_t x,std::int16_t y,std::int16_t z) const {
    const bool traction=chassis(profile_.selected)==four_wd || profile_.champion(snow_cup) || profile_.trim().build==off_road;
    return island_.surface(origin_+Point{double(x),double(z)},y,bridge_position(),traction,native_);
}
void Drive::select_native(const Circuit* course){
    if(course==native_)return;
    native_=course;candidates_={};bridges_={};
    if(native_){
        const auto scene=circuit_scene(rom_,native_->index);
        streaming_=extract_streaming(rom_,scene);stream_=reset_collision_stream(streaming_);
        shapes_=native_->shapes;bridges_=CourseBridges(rom_,scene,shapes_,streaming_);bridges_.reset(shapes_);
        course_flags_=scene.surface_flags;
    }else course_flags_=0;
    // Keep the road surface flags. The unlimited boost option on Bonus
    // Trax belongs to the standalone trailer, not Adventure cars.
    vehicle_.body.word(0x8a)=course_flags_;
}
void Drive::add_course_walls(const Circuit& course,Point p,bool event,bool world_frame){
    const auto local=p-course.origin;
    for(auto i:course.nearby_walls(p)){
        auto wall=course.walls[i];
        if(!near_wall(local,wall))continue;
        if(!event){
            const auto cut=course.wall_opening({double(wall.a.x),double(wall.a.z)},{double(wall.b.x),double(wall.b.z)});
            if(cut){
                const auto emit=[&](double lo,double hi){
                    if(hi<=lo)return;
                    const auto lerp=[](int a,int b,double t){return int(std::lround(std::lerp(a,b,t)));};
                    const auto pt=[&](double t){return Vertex{lerp(wall.a.x,wall.b.x,t),lerp(wall.a.y,wall.b.y,t),lerp(wall.a.z,wall.b.z,t)};};
                    auto part=wall;
                    part.a=pt(lo);part.b=pt(hi);
                    if(part.a.x==part.b.x && part.a.z==part.b.z)return;
                    part.top_a=lerp(wall.top_a,wall.top_b,lo);part.top_b=lerp(wall.top_a,wall.top_b,hi);
                    if(world_frame)translate_wall(part,course.origin-origin_,int(course.datum));
                    nearby_walls_.push_back(part);
                };
                emit(0,cut->first);emit(cut->second,1);continue;
            }
        }
        if(world_frame)translate_wall(wall,course.origin-origin_,int(course.datum));
        nearby_walls_.push_back(wall);
    }
}
bool Drive::advance_native(const Circuit& course,VehicleStepEnvironment& env,bool event){
    const auto p=position(),local=p-course.origin;
    // The ROM contact stream uses signed 16-bit positions. Keep the world-space
    // walls and wheel surfaces active past its safe range, including outer banks.
    const bool streamed=std::max(std::abs(local.x),std::abs(local.z))<=31200;
    if(streamed){
        refresh_collision_stream(streaming_,stream_,std::int16_t(local.x),std::int16_t(local.z));
        update_collision_stream(streaming_,stream_);bridges_.advance(stream_,shapes_);
    }
    const auto y=std::int16_t(vehicle_.body.word(0x20));
    const auto contact=course.pavement(p,y,true);
    const bool pavement=contact && !contact->dirt && (y<=contact->y+60 ||
        island_.surface(p,y,bridge_position(),false,&course).y==contact->y);
    bool entrance=false;
    // Public approach ramps retain island collision right up to the original asphalt.
    if(!event)for(const auto& r:course.ramps){
        const auto delta=p-r.track_end,dir=r.outward();
        const double along=delta.x*dir.x+delta.z*dir.z;
        // Flare the junction across the original shoulder so a turning car can
        // clear the stock course barrier. The event retains the original collision.
        const double flare=std::clamp((r.edge+2800.-along)/2600.,0.,1.);
        if(along>=-1800. && along<distance(r.track_end,r.public_end)+800 &&
           std::abs(delta.x*dir.z-delta.z*dir.x)<900.+2600.*flare)entrance=true;
    }
    // Keep streamed physics on the deck, including its animated bridges.
    // A tyre crossing the verge needs the elevation of its own triangle.
    const bool verge=!course.on_bridge(p,y) && (!pavement || std::ranges::any_of(vehicle_.wheels,[&](const auto& wheel){
        const Point offset{double(std::int16_t(wheel.word(0x1e))),double(std::int16_t(wheel.word(0x22)))};
        const auto hit=course.pavement(origin_+offset,std::int16_t(wheel.word(0x20)),true);
        return !hit || hit->dirt;
    }));
    const bool lunar_bank=course.index==unsigned(CourseId::lunar_outpost) && contact && contact->normal[1]>-29500;
    const bool public_road=!streamed || verge || lunar_bank || (!event && entrance);
    if(!public_road)for(auto& wall:nearby_walls_)translate_wall(wall,origin_-course.origin,-int(course.datum));
    add_course_walls(course,p,event,public_road);
    env.walls=nearby_walls_;env.course_shapes=shapes_;
    env.lunar_gravity=course.index==unsigned(CourseId::lunar_outpost);
    if(public_road){
        if(streamed)finish_collision_stream(streaming_,stream_);
        return false;
    }
    const auto translate=[&](int direction){
        const auto move=[&](auto& body){
            body.word(0x1e)+=std::uint16_t(int(origin_.x-course.origin.x)*direction);
            body.word(0x20)-=std::uint16_t(int(course.datum)*direction);
            body.word(0x22)+=std::uint16_t(int(origin_.z-course.origin.z)*direction);
        };
        move(vehicle_.body);for(auto& wheel:vehicle_.wheels)move(wheel);
    };
    translate(1);
    active_shapes_.clear();
    for(const auto command:stream_.active_command_offsets){
        const auto shape=std::ranges::find(shapes_,command,&CollisionShape::command_offset);
        if(shape!=shapes_.end())active_shapes_.push_back(*shape);
    }
    refresh_vehicle_contact_candidates(vehicle_,active_shapes_,candidates_);
    env.terrain=nullptr;
    env.kasumi_walls=course.index==unsigned(CourseId::kasumi_loop);
    env.course_shapes=shapes_;
    for(unsigned i=0;i<candidates_.size();++i)if(!candidates_[i].empty()){
        const auto it=std::ranges::find(active_shapes_,candidates_[i].front(),&CollisionShape::command_offset);
        if(it!=active_shapes_.end())env.wheel_candidates[i]=&*it;
    }
    for(unsigned half=0;half<2;++half){
        context_.damage_mode=half;
        update_player_vehicle(vehicle_,tuning_,wheels_,directions_,context_,env);
    }
    finish_collision_stream(streaming_,stream_);translate(-1);
    return true;
}
void Drive::step(std::uint16_t requested,std::optional<std::int16_t> steering,const Circuit* event,
                 const Roadside* scenery,std::span<const Motorist> traffic,TrainPass train) {
    recovered=hit_prop=crashed=false;
    if(drift_reward_)--drift_reward_;
    if(rescue_){++ticks_;++rescue_->tick;tow();return;}
    if(craft_){++ticks_;move_craft(requested,steering);return;}
    auto& body=vehicle_.body;
    RaceAudioOutput events;
    body.word(0x90)=body.word(0x40);
    body.word(0x42)=prepare_player_input(input_,body,requested,false,events);
    ++context_.update_phase;++ticks_;
    if(!(requested&0x400) && ticks_%4==0 && body.word(0x6a)<384)++body.word(0x6a);
    const auto fuel=boost_left();
    const auto charge=vehicle_.drift_charge_ticks;
    const auto damage=body.word(0x82);
    const bool airborne=body.word(0x44)>=4;
    const int speed=std::int16_t(body.word(0x4a));
    VehicleStepEnvironment env{};
    // Free roam and circuit events share this step, including after a recovery.
    env.physics=DrivingPhysics::enhanced;
    env.drift_held=(requested&drift_button)!=0;
    env.terrain=this;env.steering_q15=steering;env.player_rank=1;
    const auto previous=position();
    const auto* cell=scenery?scenery->near_car(previous):nullptr;
    nearby_walls_.clear();
    // At steep angles a wheel can cross the entire projected leaf in one
    // step. Sweep the bumper against the raised face at the hinge instead.
    // Shallow leaves remain ramps, and the river is still open on both sides.
    if(std::abs(previous.x)<bridge_width+1000 && previous.z>river_south-1000 && previous.z<river_north+1000){
        const auto angle=leaf_angle(bridge_position());
        if(angle>0.7853981634){
            const int top=-30-int(leaf_length*std::sin(angle));
            for(double hinge:{river_south,river_north}){
                const int z=int(hinge-origin_.z);
                CourseWall face{{-bridge_width-int(origin_.x),8,z},{bridge_width-int(origin_.x),8,z},top,top};
                face.restitution=.65;
                nearby_walls_.push_back(face);
            }
        }
    }
    if(!event && distance(previous,train_course.finish)<13000 && train.blocks()){
        for(bool north:{false,true}){
            const auto [p,side]=crossing_gate(north);
            if(distance(previous,p)>2600)continue;
            // Keep the exit clear for a driver already between the arms.
            if((previous.x-p.x)*side.z-(previous.z-p.z)*side.x>0)continue;
            const auto foot=[&](Point q){
                return Vertex{int(q.x-origin_.x),int(island_.ground(q))+50,int(q.z-origin_.z)};
            };
            const auto a=foot(p-side*rail_arm),b=foot(p+side*rail_arm);
            nearby_walls_.push_back({a,b,a.y-266,b.y-266});
        }
    }
    if(!event && distance(previous,train_course.finish)<90000)for(int i=0;i<TrainPass::cars;++i){
        Point a,b;
        if(!train.coach(i,a,b) || distance(previous,a)>3000.)continue;
        const auto side=Point{a.z-b.z,b.x-a.x}*(178./distance(a,b));
        const auto foot=[&](Point q){
            return Vertex{int(q.x-origin_.x),int(island_.ground(q)),int(q.z-origin_.z)};
        };
        const std::array corners{foot(a+side),foot(a-side),foot(b-side),foot(b+side)};
        for(int j=0;j<4;++j){
            const auto v=corners[j],w=corners[(j+1)%4];
            nearby_walls_.push_back({v,w,v.y-484,w.y-484});
        }
    }
    if(event)for(const auto& ramp:event->ramps){
        if(distance(previous,ramp.public_end)>distance(ramp.barrier(),ramp.public_end)+ramp.barrier_half_width()+1000.)continue;
        for(auto wall:island_.exit_barriers(ramp)){
            translate_wall(wall,origin_*-1.,0);
            nearby_walls_.push_back(wall);
        }
    }
    if(cell)for(auto wall:cell->walls){
        translate_wall(wall,origin_*-1.,0);
        nearby_walls_.push_back(wall);
    }
    for(const auto& car:traffic){
        if(distance(car.p,previous)>1500.)continue;
        const auto f=car.forward*car.length(),r=Point{car.forward.z,-car.forward.x}*car.width();
        const auto local=[&](Point q){return Vertex{int(std::round(q.x-origin_.x)),int(car.y+15),int(std::round(q.z-origin_.z))};};
        const std::array corners{local(car.p-f-r),local(car.p-f+r),local(car.p+f+r),local(car.p+f-r)};
        const int roof=int(car.y)-(car.type==RoadVehicle::compact?128:240);
        for(int i=0;i<4;++i)nearby_walls_.push_back({corners[i],corners[(i+1)%4],roof,roof});
    }
    const auto& easy=island_.circuits[unsigned(CourseId::easy_ride)];
    const auto* venue=event?event:easy.clearance(previous)<3500.?&easy:island_.venue_at(previous,1000);
    // Steering waypoints can lie well inside the physical road perimeter.
    if(!venue)if(const auto* outer=island_.venue_at(previous,52000)){
        const auto y=std::int16_t(body.word(0x20));
        const auto hit=outer->pavement(previous,y,true);
        // Public corridors retain their through lane at an outlying track crossing.
        const bool extra_panels=outer->index==unsigned(CourseId::lunar_outpost) ||
            outer->index>=main_circuit_count+battle_courses.size();
        if(extra_panels && hit && std::abs(y-hit->y)<650 && island_.road_clearance(previous)>1000.)venue=outer;
        // A rail outside the native driving area still blocks the car. Adding
        // the wall independently preserves the physics of intersecting public roads.
        if(!venue){
            add_course_walls(*outer,previous,false,true);
            env.course_shapes=outer->shapes;
        }
    }
    select_native(venue);
    // Facades and fences can extend well beyond the route bounds. A fence
    // crossing a public ramp needs an opening even outside the native road.
    if(const auto* c=native_?native_:island_.venue_at(previous,8000)){
        const auto local=previous-c->origin;
        for(auto wall:c->buildings){
            if(!near_wall(local,wall))continue;
            if(!event && std::ranges::any_of(c->ramps,[&](const Ramp& ramp){
                const auto v=ramp.outward(),q=previous-ramp.track_end;
                const double along=q.x*v.x+q.z*v.z;
                if(along<0 || along>distance(ramp.track_end,ramp.public_end) || std::abs(q.x*v.z-q.z*v.x)>800)return false;
                const auto lateral=[&](Vertex a){
                    const auto d=c->origin+Point{double(a.x),double(a.z)}-ramp.track_end;
                    return d.x*v.z-d.z*v.x;
                };
                const double a=lateral(wall.a),b=lateral(wall.b);
                return std::min(a,b)<650 && std::max(a,b)>-650;
            }))continue;
            translate_wall(wall,c->origin-origin_,int(c->datum));
            nearby_walls_.push_back(wall);
        }
    }
    env.walls=nearby_walls_;
    if(!native_ || !advance_native(*native_,env,event!=nullptr))for(unsigned half=0;half<2;++half){
        context_.damage_mode=half;
        update_player_vehicle(vehicle_,tuning_,wheels_,directions_,context_,env);
    }
    // Trail suspension still helps a 4WD or a car with the rally cup reward.
    if(airborne && body.word(0x82)>damage && (profile_.champion(snow_cup) || profile_.selected==dune_buggy ||
        profile_.selected==pine_scout || profile_.trim().build==rally || profile_.trim().build==off_road))
        body.word(0x82)=damage+(body.word(0x82)-damage)/(profile_.trim().build==off_road?4:2);
    // The shared vehicle physics awards the impulse and fuel on release.
    if(charge>=drift_boost_min_ticks && !env.drift_held && fuel<boost_left()){
        const unsigned extra=(profile_.selected==drift_rs?24:0)+(profile_.trim().build==drift?20:0);
        body.word(0x6a)=std::min(384u,boost_left()+extra);
        drift_reward_=hz;
    }
    // Scale spent fuel only, keeping the stock 384-unit meter and drift refills.
    if(fuel>boost_left() && profile_.tier(boost_duration)){
        const auto capacity=100+profile_.bonus(boost_duration);
        fuel_fraction_+=(fuel-boost_left())*100;
        body.word(0x6a)=std::uint16_t(fuel-fuel_fraction_/capacity);
        fuel_fraction_%=capacity;
    }
    body.word(0x1c)&=std::uint16_t(~4u);
    // Normal ramp landings also produce suspension damage. Only a heavy
    // impact (the engine's 56-unit threshold) or sudden stop spoils a landing.
    crashed=(airborne?body.word(0x82)>=damage+56:body.word(0x82)>damage || (body.word(0x70)&0x80)) ||
        (speed>140 && std::int16_t(body.word(0x4a))<speed/2);
    if(cell){
        const auto count=fallen_.size();
        strike_trees(previous,cell->trees);
        hit_prop=fallen_.size()!=count;
    }
    const Point p=position();
    // Rebase all attachment positions together, leaving velocities and suspension untouched.
    for(auto axis:{0,2}){
        const auto offset=0x1e + 2*axis;
        const int shift=std::int16_t(body.word(offset));
        if(std::abs(shift)<12000)continue;
        (axis==0?origin_.x:origin_.z)+=shift;
        body.word(offset)=0;
        for(auto& w:vehicle_.wheels)w.word(offset)-=std::uint16_t(shift);
    }
    const int y=std::int16_t(body.word(0x20));
    // Check the deck after both substeps, before promoting a new recovery point.
    // Other circuits may have legitimate stacked decks or moving bridges.
    if(native_ && native_->index==unsigned(CourseId::easy_ride)){
        const auto deck=native_->pavement(p,y);
        if(deck && y>deck->y+90){recover();return;}
    }
    if(island_.water(p) && y>230 && (island_.tunnel_cut(p)<1 || island_.surface(p,y,bridge_position(),true).dirt)){
        // A launch from a bridge, a beach or a long off-road detour needs a dry landing.
        if(island_.water(safe_) || distance(safe_,p)>12500 || island_.road_clearance(safe_)>1000)
            return_to_road();
        const auto water=island_.ocean(p)?525.:140.;
        rescue_=Rescue{p,water,{safe_,double(safe_height_),safe_yaw_}};
        vehicle_=make_car(rom_,unsigned(profile_.selected),{0,std::int16_t(water+12),0},safe_yaw_);
        tow();return;
    }
    if(body.word(0x82)>=512){recover();return;}
    if(!island_.water(p) && body.word(0x44)<4 && ticks_%hz==0 && (std::abs(p.x)>2200 || p.z<4000 || p.z>9000)){
        const auto surface=island_.surface(p,y,bridge_position(),true);
        if(!surface.dirt){safe_=p;safe_yaw_=body.word(0x24);safe_height_=surface.y;}
    }
}
// Medal times stay fixed across difficulties so existing personal bests count.
unsigned Island::gold_time(unsigned destination) const {
    if(destination>=site_count){
        const auto& c=circuits.at(destination-site_count);
        return unsigned(2*c.length/(380.*c.rival_pace))+hz;
    }
    const auto e=Event(destination-ferry);
    if(showcase(e))return challenge(e).duration*(e==ferry_dash?80:92)/100;
    if(e<sound_sprint)return (e==island_run?160:e==star_run?63:35)*hz;
    const auto length=sprints.at(sprint_index(e)).length();
    if(mission(e)){
        constexpr unsigned targets[]{465,320,350,345,300};
        return targets[e-avalanche];
    }
    const double speed=e==snow_rally?155.:
                       e==cinder_sprint?305.:e==grand_tour?345.:375.;
    return unsigned(length/speed)+2*hz;
}
unsigned Session::medal(unsigned destination,unsigned ticks) const {
    if(!ticks)return 0;
    const auto gold=island.gold_time(destination);
    return ticks<=gold?3:ticks<=gold*5/4?2:1;
}
unsigned Session::deadline(Event e) const {
    const auto normal=showcase(e)?challenge(e).duration:island.gold_time(ferry+unsigned(e))*
        (roaming(e)?115:e==delivery?155:140)/100;
    if(difficulty==Difficulty::relaxed)return normal*5/4;
    if(difficulty==Difficulty::expert)return normal*(showcase(e)?94:84)/100;
    return normal;
}
// Convert the event clock into the same phase used by the train and jet in free drive.
// The engine pulls away slowly enough to let the field clear the first crossing.
unsigned Session::showdown_clock(unsigned ahead) const {
    const auto e=*active;
    const unsigned limit=deadline(e),t=pursuit_ticks()+ahead,duration=challenge(e).duration;
    if(t>=limit)return duration+t-limit;
    if(e==train_dash)return unsigned(double(duration)*t*t/(double(limit)*limit));
    return duration*t/limit;
}
double Session::chase_progress() const {
    const auto e=*active;
    const double t=double(pursuit_ticks())/deadline(e);
    if(!mission(e))return e==ferry_dash?t:challenge(e).progress(challenge(e).rival(showdown_clock()));
    if(roaming(e)){
        // Leave the four-wide grid clear, still hitting the finish at the deadline.
        const auto lead=1000./island.sprints[sprint_index(e)].length();
        return std::lerp(lead,1.,t*(.84+.16*t));
    }
    if(e==delivery)return 1.-pursuit->cargo/100.;
    return t*1.18-.18;
}
Point Session::challenger() const {
    const auto e=*active;
    if(!mission(e))return challenge(e).rival(showdown_clock());
    const auto& course=island.sprints[sprint_index(e)];
    return course.at(std::max(-5000.,chase_progress()*course.length()));
}
bool Session::start(Event e,const Party* party) {
    const unsigned seat=party?party->seat():0;
    if(active || race || dispatch || e>=event_count || seat>=Party::slots)return false;
    if(!profile.unlocked(e)){notice=profile.requirement(e);return false;}
    if(party)difficulty=party->rivals.difficulty;
    if(showcase(e) || mission(e)){
        pursuit=Pursuit{seat,0,false,party && party->online(),island.sites[ferry+unsigned(e)]};
        finished_circuit=0;
    }else if(e>=sound_sprint){
        sprint.emplace();sprint->seat=seat;sprint->place=seat+1;finished_circuit=0;
        for(int i=0;i<3;++i)sprint->rivals[i].lane=i*330-165;
        sprint->setup=party?party->rivals:profile.rival_setup();
        sprint->setup.difficulty=difficulty;
    }
    skills={};
    active=e;elapsed=gate=0;notice=event_names[e];return true;
}
bool Session::enter_circuit(unsigned id,Drive& drive) {
    if(active || race || island.parking_at(drive.position())!=id)return false;
    if(!drive.stopped()){notice="Park in the marked bay to race";return false;}
    const auto parked=drive.position();
    if(!grid_party(id,drive))return false;
    race->parked_at=parked;
    return true;
}
bool Session::grid_party(unsigned id,Drive& drive,const Party* party){
    const unsigned seat=party?party->seat():0;
    if(active || race || dispatch || id>=circuit_count || seat>=Party::slots)return false;
    const auto& c=island.circuits[id];
    if(profile.level()<c.required_level()){notice="Race unlocks at level "+std::to_string(c.required_level());return false;}
    const auto grid=c.grid[seat];
    drive.spawn(grid.p,grid.yaw,int(std::round(grid.y)));
    drive.recovered=false;
    finished_circuit=0;
    skills={};
    race.emplace(island,c,seat);race->place=seat+1;
    if(party)difficulty=party->rivals.difficulty;
    race->setup=party?party->rivals:profile.rival_setup();
    race->setup.difficulty=difficulty;
    notice.clear();return true;
}
double flight_ground(const Island& island,Point p){
    if(island.water(p))return island.ocean(p)?525.:140.;
    return island.ground(p);
}
Point Invasion::position(unsigned tier) const{
    const Point bases[]{vendors[2].bay,vendors[5].bay,vendors[7].bay};
    const double speed=(fast()?48.:22.)+tier*7.;
    const double angle=cleared*2.4+tick*speed*90/(hz*13500.);
    return bases[tier]+Point{24000.-13500.*std::cos(angle),13500.*std::sin(angle)};
}
bool Dispatch::advance_invasion(const Island& island,const Party& party,const DriverState& self){
    auto& wave=*invasion;
    const bool guest=party.seat()!=0;
    const auto& host=party.drivers[0];
    if(guest){
        // Only visuals are predicted. A missed UDP update cannot advance a guest's score.
        if(wave.cleared!=host.stage || unsigned(host.progress)>wave.tick+hz){
            wave.trails.clear();wave.cleared=host.stage;wave.tick=unsigned(host.progress);
        }
        if(wave.tick>=unsigned(host.progress))return false;
    }
    const auto target=[&]{
        const auto p=goal();
        return flight::Vec{float(p.x/90.),float((6800.-flight_ground(island,p))/90.),float(p.z/90.)};
    };
    const auto from=target();
    const unsigned frame=wave.tick*flight::Run::rate/hz;
    ++wave.tick;
    const unsigned next=wave.tick*flight::Run::rate/hz;
    const auto to=target();
    if(frame/flight::Run::fire_interval!=next/flight::Run::fire_interval){
        for(unsigned seat=0;seat<Party::slots;++seat){
            const auto& d=seat==party.seat()?self:party.drivers[seat];
            if(!d.level || !d.action || d.event!=int(destination()) || (!guest && seat && !party.fresh(seat)))continue;
            flight::Craft jet;
            jet.position={d.x/90.f,-d.y/90.f,d.z/90.f};
            jet.yaw=float(-d.yaw*6.28318530718/65536.);
            for(const auto& pulse:flight::wing_pulses(jet))wave.trails.push_back({pulse,seat});
        }
    }
    for(auto& trail:wave.trails){
        auto& pulse=trail.pulse;
        const auto ticks=std::min(next-frame,pulse.ticks_left);
        const auto movement=pulse.travel(ticks);
        if(!guest && pulse.contact(from,to,movement,21.f)<=1){
            pilot=trail.pilot;
            wave.trails.clear();
            return ++wave.cleared==3+tier;
        }
        pulse.head=pulse.head+movement;pulse.ticks_left-=ticks;
    }
    std::erase_if(wave.trails,[](const auto& t){return !t.pulse.ticks_left;});
    return false;
}
Dispatch::Dispatch(const Island& island,Job type,unsigned difficulty):job(type),tier(difficulty){
    if(job==Job::tow){
        const auto route=Event(sound_sprint+tier);
        pickup=island.on_sprint(route,island.sprints[tier].length()*.43,0).p;
        double best=std::numeric_limits<double>::max();
        for(const auto& shop:vendors)if(shop.type==Dealer::mechanic && distance(shop.bay,pickup)<best){
            best=distance(shop.bay,pickup);delivery=shop.bay;drop_name=shop.name;
        }
    }else if(job==Job::mountain){
        // Find an exposed high point around Whitecap, away from imported circuit buildings.
        constexpr Point ridges[]{{574,242},{513,227},{568,185}};
        pickup=island.sites[pass_view];
        double highest=std::numeric_limits<double>::max();
        for(int x=-5;x<=5;++x)for(int z=-5;z<=5;++z){
            const auto p=from_atlas(ridges[tier]+Point{x*4.,z*4.});
            if(island.district(p)!=whitecap || island.water(p) || island.venue_at(p,4000))continue;
            const auto y=island.ground(p);
            if(y<highest){highest=y;pickup=p;}
        }
        delivery=vendors[2].bay;drop_name="Vale Airport";
    }else if(job==Job::fire){
        pickup=vendors[tier==1?4:1].launch();
        constexpr Point fires[]{{214,778},{1226,722},{386,346}};
        delivery=from_atlas(fires[tier]);drop_name="Drop water";
    }else invasion.emplace();
}
const char* Dispatch::objective() const{
    if(invasion)return invasion->fast()?"Fast saucer":"Scout saucer";
    if(loaded)return drop_name;
    return job==Job::tow?"Lift car":job==Job::mountain?"Lift climber":"Fill bucket";
}
bool Session::start_job(unsigned id,const Drive& drive,Party& party){
    if(id<Party::first_job || id>=Party::first_job+job_count || dispatch || race || active || !drive.craft())return false;
    const unsigned index=id-Party::first_job;
    const auto model=job_vehicle(Job(index));
    if(drive.craft()->item!=model || !profile.owns(model))return false;
    unsigned tier=std::min(2u,profile.jobs[index]);
    if(party.online()){
        if(party.leader()){
            if(!party.start(id)){notice=model==helicopter?"All need an Airflap":"All need Solar Terns";return false;}
        }else{
            const auto& host=party.drivers[0];
            if(host.event!=int(id))return false;
            tier=host.tier;
        }
    }
    skills={};
    dispatch.emplace(island,Job(index),tier);
    finished_circuit=0;notice.clear();
    return true;
}
bool Session::advance_job(const Drive& drive,const Party& party){
    if(!dispatch)return false;
    auto& job=*dispatch;
    const int id=int(job.destination());
    if(!drive.craft() || drive.craft()->item!=job_vehicle(job.job)){cancel();return false;}
    if(party.seat()){
        // Guests mirror the winch. Only a host completion for this live dispatch pays out.
        const auto& host=party.drivers[0];
        if(host.finished!=id){
            if(host.event!=id){cancel();return false;}
            job.pilot=host.pilot;
            if(job.invasion)job.advance_invasion(island,party,snapshot(drive));
            else{job.loaded=host.stage!=0;job.hold=unsigned(host.progress);}
            return false;
        }
    }else if(job.invasion){
        if(!job.advance_invasion(island,party,snapshot(drive)))return false;
    }else{
        const auto self=snapshot(drive);
        const auto pilot=[&](unsigned seat)->const DriverState& {return seat?party.drivers[seat]:self;};
        const auto eligible=[&](unsigned seat){
            const auto& d=pilot(seat);
            return d.level && d.event==id && d.model==helicopter;
        };
        if(job.loaded && !eligible(job.pilot)){
            job.loaded=false;job.hold=0;notice="Load returned to pickup";
        }
        const auto hovering=[&](unsigned seat){
            const auto& d=pilot(seat);
            const auto p=d.pose().p;
            if(!eligible(seat) || !d.action || (seat && !party.fresh(seat)) || distance(job.goal(),p)>job.radius())return false;
            if(job.job==Job::fire && !job.loaded && !island.water(p))return false;
            const auto height=flight_ground(island,p)-d.y;
            return height>0 && height<=1980.;
        };
        if(!hovering(job.pilot)){
            job.hold=0;
            if(job.loaded)return false;
            unsigned seat=0;
            while(seat<Party::slots && !hovering(seat))++seat;
            if(seat==Party::slots)return false;
            job.pilot=seat;
        }
        if(++job.hold<job.duration())return false;
        if(!job.loaded){job.loaded=true;job.hold=0;return false;}
    }
    const Profile before=profile;
    const auto index=unsigned(job.job);
    const auto [bux,xp]=job_prize(job.tier);
    profile.xp=std::min(xp_cap,profile.xp+xp);
    profile.credits=std::min(1000000000,profile.credits+bux);
    profile.jobs[index]=std::min(xp_cap,profile.jobs[index]+1);
    notice="+"+std::to_string(bux)+" Bux  +"+std::to_string(xp)+" XP";
    announce_unlocks(before);
    finished_circuit=unsigned(id);
    dispatch.reset();
    return true;
}
DriverState Session::snapshot(const Drive& d) const{
    const auto p=d.position();
    const auto& body=d.vehicle().body;
    // rival() expects the road height under the chassis.
    DriverState state{};
    state.trim=d.craft()?0:profile.trim().pack();
    state.records=profile.records;
    state.chain=std::uint16_t(skills.points?skills.total():skills.banked);
    state.banked=!skills.points && skills.banked;
    state.challenge_id=std::uint8_t(skills.id);
    state.action=skills.result_ticks!=0;
    state.stage=!d.stopped() || d.rescue().has_value();
    state.score=std::uint16_t(skills.score);
    state.x=int(p.x);state.z=int(p.z);state.y=int(std::int16_t(body.word(0x20)))+70;
    state.yaw=body.word(0x24);state.model=std::uint8_t(profile.selected);
    if(!d.craft() && !d.rescue() && !countdown() && draft_eligible(body) && !(body.word(0x64)&8))
        state.speed=body.word(0x4a);
    if(d.craft()){
        state.y=int(d.craft()->height);state.model=int(d.craft()->item);
        state.yaw=std::uint16_t(int(-std::remainder(d.craft()->yaw,6.28318530718)*65536./6.28318530718));
    }
    if(race){state.event=int(site_count+race->id);state.progress=std::max(0,int(race->progress));}
    if(active)state.event=int(ferry)+int(*active);
    if(pursuit)state.progress=int(pursuit_ticks());
    if(sprint)state.progress=std::max(0,int(sprint->progress));
    const auto setup=profile.rival_setup();
    state.level=setup.level;state.bonus=setup.bonus;
    state.bridge=int(d.ferry_clock());state.finished=int(finished_circuit);
    if(dispatch){
        state.event=int(dispatch->destination());
        state.tier=std::uint8_t(dispatch->tier);
        state.pilot=std::uint8_t(dispatch->pilot);
        if(const auto& wave=dispatch->invasion){
            state.stage=std::uint8_t(wave->cleared);
            state.progress=int(wave->tick);
            state.action=d.craft() && d.craft()->pulse;
        }else{
            state.stage=dispatch->loaded;
            state.progress=int(dispatch->hold);
            state.action=d.stopped();
        }
    }
    for(unsigned i=0;i<event_count;++i)if(profile.unlocked(Event(i)))state.challenges|=1<<i;
    return state;
}
RaceFrame Session::race_frame() const{
    RaceFrame frame{};
    if((!race && !sprint) || (race?race->finished:sprint->finished))return frame;
    frame.event=race?site_count+race->id:ferry+unsigned(*active);
    frame.owner=race?race->seat:sprint->seat;
    const auto& field=race?race->rivals:sprint->rivals;
    const auto& along=race?race->rival_progress:sprint->rival_progress;
    for(unsigned i=0;i<field.size();++i){
        const auto& r=field[i];
        frame.cars[i]={int(std::round(along[i])),std::int16_t(r.lane),std::uint16_t(std::round(r.speed)),
                       std::uint8_t(r.hold),std::uint8_t(r.boost_used),std::uint8_t(r.burst),std::uint8_t(r.cooldown)};
    }
    return frame;
}
void Session::draft(Drive& drive,const Party* party,std::span<const Motorist> traffic) const{
    std::array<Vehicle,6> leads{};
    unsigned count=0;
    const auto add=[&](TrackPose pose,double speed){
        // Filter in island coordinates before narrowing to rebased vehicle words.
        if(speed<70 || distance(pose.p,drive.position())>2000.)return;
        const auto local=pose.p-drive.origin();
        auto& body=leads[count++].body;
        body.word(0x1e)=std::uint16_t(std::lround(local.x));
        body.word(0x22)=std::uint16_t(std::lround(local.z));
        body.word(0x20)=std::uint16_t(std::lround(pose.y)-70);
        body.word(0x24)=pose.yaw;body.word(0x4a)=std::uint16_t(speed);
    };
    if(!countdown() && !drive.craft() && !drive.rescue() && !drive.recovered){
        if((race && !race->finished) || (sprint && !sprint->finished)){
            const auto& guests=race?race->guests:sprint->guests;
            const auto& rivals=race?race->rivals:sprint->rivals;
            const auto& along=race?race->rival_progress:sprint->rival_progress;
            const double finish=race?2*island.circuits[race->id].length:island.sprints[sprint_index(*active)].length();
            for(unsigned i=0;i<3;++i){
                if(along[i]>=finish)continue;
                if(guests[i].level)add(guests[i].pose(),guests[i].speed);
                else add(race?race->opponent(island,i):sprint_opponent(i),rivals[i].speed);
            }
        }else if(!race && !active && !dispatch && party && party->online()){
            for(unsigned i=0;i<Party::slots;++i){
                const auto& d=party->drivers[i];
                if(i!=party->seat() && d.level && !d.event && road_car(d.model))add(d.pose(),d.speed);
            }
        }
    }
    if(!race && !active && !dispatch && !drive.craft() && !drive.rescue() && !drive.recovered){
        for(const auto& car:traffic){
            if(count==leads.size())break;
            if(distance(car.p,drive.position())>2000.)continue;
            const auto yaw=std::uint16_t(int(-std::atan2(car.forward.x,car.forward.z)*65536./6.28318530718));
            add({car.p,car.y,yaw},car.speed);
        }
    }
    drive.draft(std::span(leads).first(count));
}
void Session::peers(const Party& party){
    if(pursuit && party.seat() && !pursuit_finished()){
        const auto& host=party.drivers[0];
        // Catch up after a missed packet or a menu pause. Never rewind a finish.
        if(host.event==ferry+unsigned(*active) && host.progress>0){
            restart_ticks=0;
            elapsed=std::max(elapsed,std::min(unsigned(host.progress),deadline(*active)));
        }
    }
    if(race || sprint){
        const auto& frame=party.field;
        auto& remote=race?race->remote:sprint->remote;
        remote=frame.owner!=party.seat() && frame.event==(race?site_count+race->id:ferry+unsigned(*active));
        if(remote){
            auto& field=race?race->rivals:sprint->rivals;
            auto& along=race?race->rival_progress:sprint->rival_progress;
            for(unsigned i=0;i<field.size();++i){
                // Index i always describes CPU grid seat i+1. A human seat
                // uses the original driver packet, including the host swap.
                const auto& peer=party.drivers[i+1==party.seat()?0:i+1];
                if(peer.event==frame.event || peer.finished==frame.event)continue;
                const auto& m=frame.cars[i];
                along[i]=m.progress;
                auto& r=field[i];
                r.speed=m.speed;r.lane=m.lane;r.hold=m.hold;
                r.boost_used=m.spent;r.burst=m.burst;r.cooldown=m.cooldown;
            }
        }
    }
    if(sprint){
        for(unsigned i=0;i<3;++i){
            const auto& other=party.drivers[i+1==sprint->seat?0:i+1];
            const int event=ferry+int(*active);
            auto& peer=sprint->guests[i];
            if(other.level && other.finished==event && elapsed && peer.level)peer.progress=int(island.sprints[sprint_index(*active)].length())+1;
            else if(other.event==event)peer=other;
            else if(!other.level || elapsed)peer={};
            // A departing driver's replacement continues from the last shared position.
            if(peer.level)sprint->rival_progress[i]=peer.progress;
        }
    }
    if(!race)return;
    for(unsigned i=0;i<3;++i){
        const auto seat=i+1==race->seat?0:i+1;
        const auto& other=party.drivers[seat];
        auto& peer=race->guests[i];
        if(!party.online() || !other.level){peer={};continue;}
        if(peer.level && race->ticks && other.finished==int(site_count+race->id)){
            // Keep the paid finish ahead in the standings as the driver returns to free roam.
            peer=other;
            race->rival_progress[i]=2.*island.circuits[race->id].length+1;
        }else if(other.event==int(site_count+race->id) && road_car(other.model)){
            peer=other;
            race->rival_progress[i]=std::min(double(peer.progress),island.circuits[race->id].length*2.);
        }else if(!race->ticks){
            const auto at=island.circuits[race->id].grid[seat];
            peer={};peer.x=int(at.p.x);peer.y=int(at.y);peer.z=int(at.p.z);peer.yaw=at.yaw;
            peer.model=road_car(other.model)?other.model:0;
            peer.trim=other.trim;
            peer.level=other.level;
        }else peer={};
    }
}
namespace {
double dot(Point a,Point b){return a.x*b.x+a.z*b.z;}
// Find the intersection of this movement with the finite line through the gate.
bool crosses(Point previous,Point current,Point gate,Point forward,double width,bool either=false){
    const double a=dot(previous-gate,forward),b=dot(current-gate,forward);
    if(!(a<=0 && b>0) && !(either && a>=0 && b<0))return false;
    return distance(previous+(current-previous)*(a/(a-b)),gate)<=width;
}
}
#include "adventure_skills.inc"
CircuitRace::CircuitRace(const Island& island,const Circuit& c,unsigned grid_seat):id(c.index),seat(grid_seat){
    const auto grid_progress=[&](Point p){
        double start=0.;
        double nearest=std::numeric_limits<double>::infinity();
        for(unsigned j=0;j<c.count;++j){
            const auto& s=island.roads[c.first+j];
            const auto tangent=s.b-s.a,offset=p-s.a;
            const double t=std::clamp(dot(offset,tangent)/dot(tangent,tangent),0.,1.);
            const double d=distance(s.a+tangent*t,p);
            if(d>=nearest)continue;
            nearest=d;start=s.chainage+t*distance(s.a,s.b);
        }
        return start>c.length*.5?start-c.length:start;
    };
    // Some original front-row slots sit beyond the first route node. Start on
    // the leg under this grid slot so the next gate can be crossed going forward.
    progress=grid_progress(c.grid.at(seat).p);
    while(passed+1<c.count && island.roads[c.first+passed+1].chainage<=progress)++passed;
    for(unsigned i=0;i<rival_start.size();++i)rival_start[i]=grid_progress(c.grid[i+1].p);
    rival_progress=rival_start;
    rivals[0].lane=-270;rivals[1].lane=230;rivals[2].lane=-90;
}
TrackPose CircuitRace::opponent(const Island& island,unsigned slot) const {
    if(guests.at(slot).level)return guests[slot].pose();
    const auto& c=island.circuits[id];
    if(!ticks)return c.grid.at(slot+1);
    const auto& start=c.grid.at(slot+1);
    // Circuit miters point left, while sprint offsets point right.
    const double offset=-rivals[slot].lane;
    auto pose=island.on_circuit(id,rival_progress.at(slot),offset,true);
    const double t=std::clamp((rival_progress[slot]-rival_start[slot])/1800.,0.,1.);
    if(t==1.)return pose;
    const auto lane=island.on_circuit(id,rival_start[slot],offset);
    pose.p=pose.p+(start.p-lane.p)*(1.-t);
    pose.y+=(start.y-lane.y)*(1.-t);
    pose.yaw=start.yaw+std::int16_t(std::int16_t(pose.yaw-start.yaw)*t);
    return pose;
}
void CircuitRace::advance_gates(const Island& island,Point previous,Point p,int y){
    const auto& c=island.circuits[id];
    const auto crossed_gate=[&](const Segment& gate){
        return crosses(previous,p,gate.b,{gate.side_b.z,-gate.side_b.x},gate.gate_width+250.) &&
            std::abs(y-island.deck(gate.b,gate,1))<=1500;
    };
    while(passed<2*c.count){
        const unsigned local=passed%c.count;
        const auto& s=island.roads[c.first+local];
        const auto v=s.b-s.a;
        const double len=distance(s.a,s.b);
        const double along=std::clamp(dot(p-s.a,v)/len,0.,len);
        progress=(passed/c.count)*c.length+s.chainage+along;
        if(crossed_gate(s)){++passed;continue;}
        // Some ROM steering targets sit in the infield of a hairpin. A driver
        // following its pavement can cross the next timing line directly.
        if(!s.gate_off_pavement)break;
        unsigned next=local+1;
        const auto end=std::min(c.count,local+4);
        while(next<end && !crossed_gate(island.roads[c.first+next]))++next;
        if(next==end)break;
        passed+=next-local+1;
    }
}
// Speeds are world units per 14 Hz tick. The two turn samples are fractions
// of a U-turn. No player position, race place or wall clock enters the pace.
double RivalDriver::advance(const RivalSetup& setup,unsigned slot,Leg leg,double near_turn,double far_turn,double pace){
    pace*=setup.difficulty==Difficulty::relaxed?.84:setup.difficulty==Difficulty::expert?1.09:1.;
    const double skill=(setup.level-1)/7.;
    const double motor=1.+setup.bonus[engine]/200.;
    const double grip=1.+setup.bonus[tires]/200.;
    const double base=leg==sprint?375.+slot*33.+skill*10.:365.+slot*40.+skill*24.;
    const double cruise=base*motor;
    // Experienced drivers brake later and carry more speed through the apex.
    const double bend=std::max(near_turn,far_turn*(.65-.15*skill));
    // Engine upgrades help on straights, but grip limits speed in tight turns.
    double target=base/(1.+bend*(2.8-.55*skill)/grip)+(cruise-base)*std::max(0.,1.-7.*bend);
    const double acceleration=(14.+slot+3.*skill)*motor;
    const double braking=(24.+7.*skill)*grip;

    // Save finite bursts for clear straights. Lift before a bend and keep
    // any unused fuel for the next exit, including on the second lap.
    const unsigned budget=(leg==opening_lap?3:6)*hz*(200+setup.bonus[boost_duration])/200;
    if(cooldown)--cooldown;
    const bool clear=near_turn<.045 && far_turn<.075;
    if(!burst && !cooldown && clear && speed>=cruise*pace*.85 && boost_used<budget)
        burst=std::min(budget-boost_used,hz+slot*4);
    if(burst){
        if(clear){
            // Taper boost near the top speed attainable by a tuned Coupé.
            target=cruise+std::min(cruise*.18,(580.-cruise)*.58)*(1.+setup.bonus[boost_power]/100.);
            ++boost_used;--burst;
        }else burst=0;
        if(!burst)cooldown=(5-slot)*hz;
    }
    speed+=std::clamp(target*pace-speed,-braking,acceleration);
    return speed;
}
namespace {
struct Runner {TrackPose pose{};double speed=-1.;std::optional<int> lane{};};
Runner runner(TrackPose pose,const DriverState& guest,const RivalDriver& car){
    if(guest.level)return {pose,double(guest.speed)};
    return {pose,car.speed,car.lane};
}
Runner player_car(const Drive& drive){
    const auto& body=drive.vehicle().body;
    return {{drive.position(),double(std::int16_t(body.word(0x20)))+70,body.word(0x24)},
            std::max(0.,double(std::int16_t(body.word(0x4a))))};
}
// All drivers plan against the same pre-step field. A pass changes line, never
// adds speed. If the escape lane is occupied, lift behind the slower car.
void pass(RivalDriver& car,unsigned slot,const std::array<Runner,4>& field){
    const auto& me=field[slot].pose;
    const double yaw=me.yaw*6.28318530718/65536.;
    const Point right{std::cos(yaw),std::sin(yaw)},forward{-right.z,right.x};
    constexpr int outside=390,clearance=260;
    bool left=true,right_open=true,center=true;
    double gap=3200.,lead=0.;
    for(unsigned i=0;i<field.size();++i){
        if(i==slot || field[i].speed<0.)continue;
        const auto& other=field[i];
        const auto delta=other.pose.p-me.p;
        if(std::abs(other.pose.y-me.y)>260 || std::abs(int(std::int16_t(other.pose.yaw-me.yaw)))>6500)continue;
        // Project human drivers onto our heading. For AI use the actual road
        // offset so a bend cannot make a rival appear to change lanes.
        const double ahead=dot(delta,forward);
        const double side=other.lane?*other.lane-car.lane:dot(delta,right);
        if(ahead< -900. || ahead>3200. || std::abs(side)>1100.)continue;
        const double lane=car.lane+side;
        if(std::abs(lane+outside)<clearance)left=false;
        if(std::abs(lane-outside)<clearance)right_open=false;
        if(std::abs(lane)<clearance && ahead<1500.)center=false;
        if(ahead>0 && ahead<gap && std::abs(side)<clearance && car.speed>other.speed+3.){
            gap=ahead;lead=other.speed;
        }
    }
    if(car.hold)--car.hold;
    int target=car.lane;
    if(gap<3200.){
        if(!center && car.lane>=clearance)left=false;
        if(!center && car.lane<=-clearance)right_open=false;
        if(left || right_open){
            const bool go_left=left && (!right_open || car.lane<0 || (!car.lane && slot%2==0));
            target=go_left?-outside:outside;
            car.hold=hz;
        }else if(center)target=0; // A pair of wide grid slots can leave only the middle clear.
        if(gap<550.+car.speed-lead)car.speed=std::min(car.speed,lead+std::max(0.,gap-500.));
    }else if(!car.hold && center)target=0;
    const int rate=target?55:24;
    car.lane+=std::clamp(target-car.lane,-rate,rate);
}
}
bool CircuitRace::step(Drive& drive,const Island& island,Point previous) {
    if(finished)return false;
    if(countdown){--countdown;return false;}
    const auto& c=island.circuits[id];
    ++ticks;
    const auto p=drive.position();
    std::array<Runner,4> field{};
    field.back()=player_car(drive);
    if(!remote)for(unsigned i=0;i<3;++i)if(rival_progress[i]<2*c.length)
        field[i]=runner(opponent(island,i),guests[i],rivals[i]);
    for(unsigned i=0;!remote && i<rival_progress.size();++i){
        if(guests[i].level)continue;
        auto& along=rival_progress[i];
        if(along>=2*c.length+400.)continue;
        const auto now=island.on_circuit(id,along).yaw;
        const auto near_yaw=island.on_circuit(id,along+1800.).yaw;
        const auto far_yaw=island.on_circuit(id,along+4600.).yaw;
        const auto lap=along<c.length?RivalDriver::opening_lap:RivalDriver::final_lap;
        rivals[i].advance(setup,i,lap,
            std::abs(int(std::int16_t(near_yaw-now)))/32768.,
            std::abs(int(std::int16_t(far_yaw-near_yaw)))/32768.,c.rival_pace);
        if(along-rival_start[i]>1800.)pass(rivals[i],i,field);
        along=std::min(2*c.length+400.,along+rivals[i].speed);
    }
    for(const auto& r:c.ramps)if(crosses(previous,p,r.barrier(),r.outward(),r.barrier_half_width(),true) &&
            std::abs(island.deck(p,access_road,1.)-std::int16_t(drive.vehicle().body.word(0x20)))<320.){
        const auto yaw=drive.vehicle().body.word(0x24);
        const auto h=island.surface(previous,std::int16_t(drive.vehicle().body.word(0x20)),drive.bridge_position(),true).y;
        drive.spawn(previous,yaw,h);
        return false;
    }
    advance_gates(island,previous,p,std::int16_t(drive.vehicle().body.word(0x20)));
    finished=passed==2*c.count;
    if(finished)progress=2*c.length;
    place=1;
    for(unsigned i=0;i<rival_progress.size();++i){
        // Compare drivers at the precision sent over LAN. Grid order breaks
        // ties, including while both cars are still behind the start line.
        const auto other_seat=i+1==seat?0:i+1;
        const double other=rival_progress[i];
        if(other>progress || (!finished && guests[i].level && int(other)==int(progress) && other_seat<seat))
            ++place;
    }
    return finished;
}
int Session::win_bonus(){
    const int amount=difficulty==Difficulty::expert?200:difficulty==Difficulty::standard?100:50;
    const auto old=profile.credits;
    profile.credits=std::min(1000000000,old+amount);
    profile.xp=std::min(xp_cap,profile.xp+amount/2);
    return profile.credits-old;
}
void Session::announce_unlocks(const Profile& before){
    std::string message;
    if(before.level()!=profile.level()){
        message="Lv "+std::to_string(profile.level())+" races open";
        if(before.level()<2 && profile.level()>=2)message+=" + Docks";
        if(before.level()<4 && profile.level()>=4)message+=" + Airport";
        if(before.level()<8 && profile.level()>=8)message+=" + Solar Tern";
    }
    for(auto e:{star_run,downhill,island_run,orchard_sprint,cinder_sprint,train_dash,jet_dash,snow_rally,grand_tour,avalanche,eruption,delivery,bay_rival})if(!before.unlocked(e) && profile.unlocked(e)){
        message+=(message.empty()?"Unlocked: ":" + ");message+=event_names[e];
    }
    for(unsigned i=0;i<cup_count;++i)if(profile.champion(Cup(i)) && !before.champion(Cup(i))){
        message="Cup won!  "+std::string(championships[i].prize);
        if(profile.all_cups())message+="  + Grand Tour";
    }
    if(!message.empty()){unlock_notice=message;unlock_ticks=8*hz;}
}
bool Session::advance_race(Drive& drive,Point previous) {
    if(!race)return false;
    if(race->finished){
        if(++race->finish_ticks>=CircuitRace::celebration){
            const auto& course=island.circuits[race->id];
            const auto out=course.ramps.front().outward();
            const auto bay=course.parking()+Point{out.z,-out.x}*(race->seat%2?195.:-195.)+
                           out*(race->seat<2?205.:-205.);
            drive.spawn(race->parked_at.value_or(bay),std::uint16_t(int(-std::atan2(out.x,out.z)*65536./6.28318530718)));
            race.reset();
        }
        return false;
    }
    if(!race->step(drive,island,previous))return false;
    const auto before=profile;
    const unsigned rank=race->place,xp=profile.xp;
    const int credits=profile.credits;
    profile.finish_circuit(race->id,race->ticks,rank);
    if(rank==1)win_bonus();
    waypoint=profile.next_race();
    finished_circuit=site_count+race->id;
    constexpr const char* places[]{"1st","2nd","3rd","4th"};
    notice=std::string(places[rank-1])+"   +"+std::to_string(profile.credits-credits)+" Bux   +"+
        std::to_string(profile.xp-xp)+" XP";
    announce_unlocks(before);
    return true;
}
bool Session::fast_travel(Drive& drive,unsigned home){
    if(!profile.has_home(home) || race || active || dispatch || drive.craft() || drive.rescue())return false;
    const auto& house=homes[home];
    drive.spawn(house.exit,home?house.facing()>0?0:32768:garage_heading);
    skills={};
    notice=std::string("Arrived at ")+house.name;
    return true;
}
void Session::reset(Drive& drive){
    skills={};
    if(dispatch)return;
    if(pursuit){
        if(pursuit_finished())return;
        if(mission(*active)){
            const auto& path=island.sprints[sprint_index(*active)];
            const auto along=path.length()*gate/island.gates[*active].size();
            const auto lane=pursuit->online?(pursuit->seat-1.5)*290.:0.;
            const auto at=island.on_sprint(*active,along,lane);
            pursuit->previous=at.p;
            drive.spawn(at.p,at.yaw,int(at.y));drive.recovered=false;
            if(!elapsed)restart_ticks=3*hz;
            return;
        }
        const auto& course=challenge(*active);
        const auto dir=course.forward();
        // Two rows keep all four cars on the paved section of the narrower approaches.
        pursuit->previous=course.start;
        if(pursuit->online)
            pursuit->previous=pursuit->previous+course.right()*(pursuit->seat%2?155.:-155.)-dir*(420.*(pursuit->seat/2));
        drive.recovered=false;
        drive.spawn(pursuit->previous,std::uint16_t(int(-std::atan2(dir.x,dir.z)*65536./6.28318530718)));
        if(!elapsed || !pursuit->online){
            gate=elapsed=0;restart_ticks=3*hz;
            if(*active==ferry_dash)drive.sync_bridge(12*hz-deadline(*active));
        }
        return;
    }
    if(sprint && sprint->finished)return;
    if(race){
        if(race->finished)return;
        const auto& c=island.circuits[race->id];
        // Rejoin at the last earned gate, never across the next lap or at a
        // geographically close crossing on another part of the circuit.
        auto pose=c.grid[race->seat];
        if(race->passed){
            const auto& leg=island.roads[c.first+race->passed%c.count];
            pose=island.on_circuit(c.index,leg.chainage);
            race->progress=(race->passed/c.count)*c.length+leg.chainage;
        }else race->progress=0;
        drive.spawn(pose.p,pose.yaw,int(std::round(pose.y)));
        race->countdown=3*hz;
    }else if(sprint){
        const auto& course=island.sprints[sprint_index(*active)];
        sprint->progress=gate*course.length()/island.gates[*active].size();
        const auto at=island.on_sprint(*active,sprint->progress,(sprint->seat-1.5)*330.);
        drive.spawn(at.p,at.yaw,int(at.y));restart_ticks=3*hz;
    }else if(active){
        const auto p=gate?island.gates[*active][gate-1]:island.sites[ferry+unsigned(*active)];
        const auto route=island.route(p,target());
        const auto ahead=std::ranges::find_if(route,[&](Point q){return distance(p,q)>200;});
        const auto v=(ahead==route.end()?target():*ahead)-p;
        drive.spawn(p,std::uint16_t(int(-std::atan2(v.x,v.z)*65536./6.28318530718)));
        restart_ticks=3*hz;
    }else{
        if(!drive.recovered)drive.recover();
        notice="Back on the road";
    }
    drive.recovered=false;
}
void Session::cancel(){skills={};pursuit.reset();dispatch.reset();race.reset();sprint.reset();active.reset();gate=elapsed=restart_ticks=0;notice="Free drive";}
double Session::sprint_distance(unsigned i) const {
    const auto& peer=sprint->guests[i];
    return peer.level?peer.progress:sprint->rival_progress[i];
}
TrackPose Session::sprint_opponent(unsigned i) const {
    if(sprint->guests[i].level)return sprint->guests[i].pose();
    const auto seat=i+1==sprint->seat?0:i+1;
    const auto& course=island.sprints[sprint_index(*active)];
    return island.on_sprint(*active,std::min(sprint_distance(i),course.length()+400.+seat*500.),sprint->rivals[i].lane);
}
Point Session::target() const {return island.gates.at(active.value()).at(gate);}
bool Session::collect(const Drive& drive,Point previous){
    if(race || active || (drive.craft() && drive.craft()->flying()))return false;
    if(!dispatch && !drive.craft() && !drive.rescue()){
        if(auto car=profile.find_barn(drive.position())){
            notice=std::string("Barn find!  ")+offers[*car].name;
            return true;
        }
    }
    const auto movement=drive.position()-previous;
    for(unsigned i=0;i<pickups.size();++i){
        if(profile.collected(i))continue;
        const auto& item=pickups[i];
        const auto v=item.p-previous;
        const double t=std::clamp(dot(v,movement)/std::max(1.,dot(movement,movement)),0.,1.);
        if(distance(previous+movement*t,item.p)>460. || island.water(item.p)!=bool(drive.craft()))continue;
        const bool ring=item.kind==Find::ring;
        const double height=island.ground(item.p)-std::int16_t(drive.vehicle().body.word(0x20));
        if(!drive.craft() && (ring?(height<370. || height>1260.):std::abs(height)>500.))continue;
        const auto before=profile;
        profile.found|=1u<<i;
        profile.credits=std::min(1000000000,profile.credits+item.reward());
        profile.xp=std::min(xp_cap,profile.xp+20);
        const char* name=ring?"Air ring":item.kind==Find::coin?"Coin":"Gem";
        notice=std::string(name)+" +"+std::to_string(item.reward())+" Bux  +"+std::to_string(profile.xp-before.xp)+" XP";
        announce_unlocks(before);return true;
    }
    return false;
}
bool Session::tick(Point p,const Drive* driver) {
    bool changed=false;
    if(unlock_ticks)--unlock_ticks;
    if(pursuit_finished()){
        if(++pursuit->finish_ticks>=CircuitRace::celebration){active.reset();pursuit.reset();}
        return false;
    }
    if(sprint && sprint->finished){
        if(++sprint->finish_ticks>=CircuitRace::celebration){active.reset();sprint.reset();}
        return false;
    }
    if(restart_ticks){--restart_ticks;return false;}
    if(const auto site=island.nearest_site(p,5800);site && !(profile.discovered&(1<<*site))){
        const bool overlook=*site>=harbor_view;
        if((*site<train_start || *site>last_event_site) && (!overlook || (!race && !active && distance(p,island.sites[*site])<1500.))){
            const auto before=profile;
            profile.discovered|=1<<*site;changed=true;
            if(overlook){
                profile.xp=std::min(xp_cap,profile.xp+overlook_xp);
                notice=std::string(site_names[*site])+"   +"+std::to_string(profile.xp-before.xp)+" XP";
                announce_unlocks(before);
            }
        }
    }
    if(!active)return changed;
    ++elapsed;
    if(elapsed>=max_ticks){
        cancel();notice="Time up - return to the start to retry";return changed;
    }
    if(pursuit){
        const auto e=*active;
        auto& run=*pursuit;
        const auto previous=run.previous;
        run.previous=p;
        const auto fail=[&](const char* reason){
            run.finish_ticks=1;
            notice=reason;
            return changed;
        };
        if(elapsed>=deadline(e))return fail("Too late!");
        if(mission(e)){
            const auto& path=island.sprints[sprint_index(e)];
            const auto count=island.gates[e].size();
            const auto leg=path.length()/count;
            run.progress=(gate+std::clamp(1.-distance(p,target())/leg,0.,1.))/count;
            if(e==delivery){
                if(run.impact_cooldown)--run.impact_cooldown;
                if(driver && !run.impact_cooldown && (driver->crashed || driver->hit_prop)){
                    const auto damage=difficulty==Difficulty::expert?50u:difficulty==Difficulty::standard?35u:25u;
                    run.cargo-=std::min(damage,run.cargo);
                    run.impact_cooldown=hz/2;
                    if(!run.cargo)return fail("Cargo destroyed");
                }
            }else if(!roaming(e) && run.progress<chase_progress()){
                return fail(e==avalanche?"Buried in snow":"Caught by lava");
            }
            if(distance(p,target())>950.)return changed;
        }else{
            const auto& course=challenge(e);
            run.progress=course.progress(p);
            if(e==train_dash && chase_progress()>=rail_crossings[gate])return fail("Train took the crossing");
            // Require a forward crossing of every marked gate, never a recovery teleport.
            if(distance(previous,p)>1400. || !crosses(previous,p,target(),course.forward(),780.))return changed;
            if(e==jet_dash && (!driver || driver->vehicle().body.word(0x44)<4))
                return fail("Jump the runway ramp!");
        }
        if(gate+1==island.gates[e].size()){
            run.won=true;run.finish_ticks=1;
            finished_circuit=ferry+unsigned(e);
        }
    }
    const auto left=distance(p,target());
    if(sprint){
        const auto& course=island.sprints[sprint_index(*active)];
        const auto length=course.length();
        const double leg=length/island.gates[*active].size();
        sprint->progress=leg*gate+std::max(0.,leg-left);
        if(left<=850 && gate+1==island.gates[*active].size())sprint->progress=length;
        sprint->place=1;
        std::array<Runner,4> field{};
        if(driver)field.back()=player_car(*driver);
        if(!sprint->remote)for(unsigned i=0;i<3;++i)if(sprint->rival_progress[i]<length)
            field[i]=runner(sprint_opponent(i),sprint->guests[i],sprint->rivals[i]);
        for(unsigned i=0;i<3;++i){
            const auto seat=i+1==sprint->seat?0:i+1;
            auto& along=sprint->rival_progress[i];
            if(!sprint->remote && !sprint->guests[i].level && along<length+400.+seat*500.){
                const auto direction=[&](double offset){
                    const auto v=course.at(along+offset+220)-course.at(along+offset-220);
                    return std::atan2(v.x,v.z);
                };
                const double now=direction(0),ahead=direction(1800),farther=direction(4600);
                const auto turn=[](double a){return std::abs(std::remainder(a,6.28318530718))/3.14159265359;};
                // The planar AI line misses the long climbs and the slow
                // switchbacks through Whitecap. Calibrate against timed drives.
                const double pace=*active==snow_rally?.41:*active==grand_tour?.94:*active==cinder_sprint?.88:1.;
                auto& car=sprint->rivals[i];
                car.advance(sprint->setup,i,RivalDriver::sprint,turn(ahead-now),turn(farther-ahead),pace);
                if(along>1800.)pass(car,i,field);
                along+=car.speed;
            }
            const auto other=sprint_distance(i);
            if(other>sprint->progress || (seat<sprint->seat && int(other)==int(sprint->progress)))++sprint->place;
        }
    }
    if(!pursuit && left>(sprint?850.:1300.))return changed;
    if(gate+1<island.gates[*active].size()){++gate;notice=*active==star_run?"Star collected":"Checkpoint";return changed;}
    const auto before=profile;
    const auto xp=profile.xp;
    int prize=profile.reward(*active,elapsed);
    if((sprint && sprint->place==1) || (pursuit && difficulty==Difficulty::expert))prize+=win_bonus();
    waypoint=profile.next_race();
    notice="Finish  +"+std::to_string(prize)+" Bux   +"+std::to_string(profile.xp-xp)+" XP";
    announce_unlocks(before);
    if(sprint){
        constexpr const char* places[]{"1st","2nd","3rd","4th"};
        notice=std::string(places[sprint->place-1])+"  +"+std::to_string(prize)+" Bux   +"+std::to_string(profile.xp-xp)+" XP";
        sprint->finished=true;finished_circuit=ferry+unsigned(*active);
    }else if(!pursuit)active.reset();
    return true;
}
}
