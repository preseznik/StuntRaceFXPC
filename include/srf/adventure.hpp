#pragma once
#include "srf/native_race.hpp"
#include "srf/coastal_grid.hpp"
#include "srf/race_audio.hpp"
#include "srf/flight.hpp"
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <set>

namespace srf::adventure {
struct Point {
    double x{},z{};
    constexpr Point operator+(Point b) const {return {x+b.x,z+b.z};}
    constexpr Point operator-(Point b) const {return {x-b.x,z-b.z};}
    constexpr Point operator*(double k) const {return {x*k,z*k};}
};
double distance(Point a,Point b);
enum Road { quay, quay_north, quarry_pass, ridge_coast, east_coast, south_coast, bridge, quarry_cut, logging, highway, parkway, access_road, circuit_road, tunnel, viaduct };
// Distances run outwards from the pavement. The same cross-section supports
// the tyres and the two strips of mesh along an at-grade road.
struct RoadBank {
    double rise,shoulder,reach;
    double fill(double offset) const;
};
RoadBank road_bank(Point p,Road road);
struct Segment {
    Point a,b;
    Road road;
    double width;
    Point side_a{},side_b{}; // shared miter at each end of the ribbon
    double chainage{};       // distance along this road, for continuous lane markings
    double lift_a{},lift_b{};
    double width_a{},width_b{};
    int venue=-1;
    double gate_width=650.;
    bool gate_off_pavement{};
    double trim_a{},trim_b{}; // Paved junction takes over at this distance from each endpoint.
    std::uint64_t discovery_key{}; // Undirected endpoints, zero for venue layouts.
    double half_width(double t) const {return width_a?width_a+(width_b-width_a)*t:width;}
};
inline constexpr unsigned main_circuit_count=courses.size()+custom_courses.size();
inline constexpr unsigned circuit_count=main_circuit_count+8; // Battle, Bonus and Test Run
inline constexpr unsigned test_run=circuit_count-1;
Scene circuit_scene(const Rom&,unsigned);
World circuit_world(const Rom&,unsigned);
unsigned local_scene_index(unsigned);
std::wstring circuit_title(unsigned);
inline constexpr double river_south=6580,river_north=7660,river_west=-46000,river_east=18200;
inline constexpr int bridge_width=780; // Half-width, as on Segment.
inline constexpr double leaf_length=(river_north-river_south)*.5;
inline double leaf_angle(double lowered){return (1.-lowered)*1.20;}
struct Ramp {
    static constexpr double half_width=590.;
    Point public_end,track_end; double height{},edge{};
    Point outward() const {return (public_end-track_end)*(1./distance(public_end,track_end));}
    Point barrier() const {return track_end+outward()*(edge+900.);}
    double barrier_half_width() const {return half_width+road_bank(barrier(),access_road).reach;}
};
struct TrackPose {Point p; double y; std::uint16_t yaw;};
struct SprintRoute {
    std::vector<Point> path;
    std::vector<double> distances;
    double length() const {return distances.back();}
    Point at(double along) const;
};
struct DeckFace {
    std::array<Vertex,3> vertices;
    bool bank{},road{}; // Some banked faces also form part of the original course deck.
    bool supports_verge{};
};
struct Trunk {Point p;double base,radius,height;bool marker=false;};
struct CourseTree {Trunk trunk;unsigned command;};
struct Circuit {
    unsigned index{};
    unsigned first{},count{}; // ordered, closed ribbon in Island::roads
    double length{};
    double rival_pace=1.;
    Point origin,minimum,maximum; // island = original course + a single translation
    double datum{};
    int floor=16; // Island earth stays below the lowest original road.
    std::array<TrackPose,4> grid{};
    CoastalGrid landscape;
    std::vector<DeckFace> deck_faces;
    std::vector<std::pair<Vertex,Vertex>> hill_feet;
    std::vector<std::pair<Vertex,Vertex>> bridge_bounds; // course-local limits of the articulated deck tops
    std::map<std::pair<int,int>,std::vector<unsigned>> deck_cells;
    std::vector<CollisionShape> shapes;
    std::vector<CourseWall> walls;
    std::map<std::pair<int,int>,std::vector<unsigned>> wall_cells;
    std::span<const unsigned> nearby_walls(Point world) const;
    std::vector<CourseWall> buildings;
    std::vector<CourseTree> trees;
    std::vector<Point> forecourts;
    std::vector<Ramp> ramps;
    double clearance(Point p) const;
    bool on_bridge(Point p,double y) const;
    std::optional<WheelSurface> pavement(Point p,double reference,bool include_banks=false) const;
    std::optional<std::pair<double,double>> wall_opening(Point a,Point b) const;
    double verge_height(Point p,double earth) const;
    double hill_apron(Point p,double earth) const;
    void import(const Rom&,const Scene&,Point center,double base);

    Point parking() const;
    unsigned required_level() const {return 1+index/3;}
};
enum Site { garage, ferry, quarry, ridge, lighthouse, sound_start, orchard_start, cinder_start, train_start, jet_start, snow_start, finale_start, avalanche_start, eruption_start, delivery_start, shore_start, bay_start, terminal, booth, marina, harbor_view, lake_view, pass_view, ember_view, falls_view, site_count };
enum Event { ferry_dash, star_run, downhill, island_run, sound_sprint, orchard_sprint, cinder_sprint, train_dash, jet_dash, snow_rally, grand_tour, avalanche, eruption, delivery, shore_rival, bay_rival, event_count };
inline constexpr Site last_event_site=bay_start;
inline constexpr std::array missions{avalanche,eruption,delivery,shore_rival,bay_rival};
constexpr bool mission(Event e){return e>=avalanche && e<event_count;}
constexpr bool roaming(Event e){return e==shore_rival || e==bay_rival;}
enum class Difficulty : std::uint8_t { relaxed,standard,expert };
inline constexpr std::array difficulties{L"Relaxed",L"Standard",L"Expert"};
inline constexpr std::array sprint_events{sound_sprint,orchard_sprint,cinder_sprint,snow_rally,grand_tour};
inline constexpr unsigned sprint_count=sprint_events.size();
constexpr unsigned sprint_index(Event e){return e>=snow_rally?3+e-snow_rally:e-sound_sprint;}
constexpr bool showcase(Event e){return e==ferry_dash || e==train_dash || e==jet_dash;}
constexpr unsigned race_level(Event e){
    if(mission(e))return e==shore_rival?1:e==delivery?2:e==avalanche?3:4;
    return e==train_dash || e==orchard_sprint?2:e==jet_dash || e==cinder_sprint || e==snow_rally?3:1;
}
inline constexpr unsigned no_destination=~0u;
inline constexpr std::array<const char*,site_count> site_names{"Harbor Motors","Ferry terminal","Quarry","Pine Ridge","Lighthouse","South Shore","Orchards","Basalt Ridge","Orchard Rail","Vale Runway","Whitecap Pass","Shore Road","Whitecap Chute","Cinder Rim","Glassworks","Shore Rival","Bay Rival","North pier","Bridge booth","Marina","Gull Point","Mirror Lake Bluff","Whitecap Saddle","Mount Cinder","Split Rock Falls"};
inline constexpr std::array<const char*,event_count> event_names{"Beat the Ferry","Quarry Stars","Timberline Sprint","Island Run","Sound Sprint","Orchard Express","Cinder Run","Beat the Train","Beat the Jet","Whitecap Rally","Island Grand Tour","Avalanche Run","Lava Rush","Handle with Care","Shore Duel","Bay Duel"};
inline constexpr std::array<const char*,3> car_names{"Coupe","4WD","F-Type"};
inline constexpr unsigned hz=14;
inline constexpr unsigned overlook_xp=75;
inline constexpr double atlas_scale=1500;
// All three opponents reach their finish on the same tick used for scoring.
struct Showcase {
    Event event;
    Point start,finish;
    unsigned duration;
    Point forward() const {return (finish-start)*(1./distance(start,finish));}
    Point right() const {const auto v=forward();return {v.z,-v.x};}
    double progress(Point p) const;
    Point rival(double ticks) const;
};
inline constexpr std::uint16_t garage_heading=4223;
inline constexpr Point from_atlas(Point uv){return {(uv.z-790)*atlas_scale,(uv.x-257)*atlas_scale+7120};}
inline constexpr Showcase ferry_course{ferry_dash,{0,-22200},{0,river_north},6*hz+10};
inline constexpr Showcase train_course{train_dash,from_atlas({831,724}),from_atlas({860,714}),8*hz+7};
inline constexpr std::array rail_crossings{.48,.74,1.};
inline constexpr Showcase jet_course{jet_dash,from_atlas({441,876.5}),from_atlas({477,876.5}),8*hz+12};
inline constexpr const Showcase& challenge(Event e){
    return e==train_dash?train_course:e==jet_dash?jet_course:ferry_course;
}
inline constexpr Point to_atlas(Point p){return {(p.z-7120)/atlas_scale+257,p.x/atlas_scale+790};}
inline constexpr Point cinder_vent=from_atlas({1285,174}), falls_channel=from_atlas({1040,567});
inline constexpr std::array<Point,site_count-harbor_view> sightlines{
    from_atlas({609,886}),from_atlas({661,336}),from_atlas({574,242}),cinder_vent,from_atlas({1044,567})};
enum Region : unsigned { harbor_sound, lower_vale, kings_wood, whitecap, mirror_lake, ember, kasumi, region_count };
inline constexpr std::array<const wchar_t*,region_count> region_names{L"Harbor Sound",L"Lower Vale",L"King's Wood",L"Whitecap Range",L"Mirror Lake",L"Ember Uplands",L"Kasumi Bay"};
enum class Find { coin, gem, ring };
struct Pickup {
    Point p;
    Find kind;
    int reward() const {return kind==Find::coin?25:kind==Find::gem?50:75;}
    double range() const {return kind==Find::gem?6500.:38000.;}
};
// Stable save indices. Append new finds without reordering the existing bits.
inline constexpr std::array<Pickup,16> pickups{{
    {from_atlas({168.284,798.379}),Find::coin},{from_atlas({851.468,713.212}),Find::coin},
    {from_atlas({223.112,557.129}),Find::coin},{from_atlas({575.824,189.193}),Find::coin},
    {from_atlas({686.267,388.505}),Find::coin},{from_atlas({1284.69,218.079}),Find::coin},
    {from_atlas({1333.41,776.351}),Find::coin},
    {from_atlas({625.52,835.913}),Find::gem},{from_atlas({242.426,565.556}),Find::gem},
    {from_atlas({1303.97,746.929}),Find::gem},{falls_channel+Point{0,5580},Find::gem},
    {from_atlas({186.544,787.376}),Find::ring},{from_atlas({285.105,590.333}),Find::ring},
    {from_atlas({847.266,763.548}),Find::ring},
    {from_atlas({1181,228}),Find::ring},{from_atlas({1285,217}),Find::ring}
}};
inline constexpr double jump_length=2400.,jump_gap=920.,jump_lift=600.,jump_width=620.;
enum class ChallengeKind { camera, average, drift, jump, flight };
struct RoadChallenge {
    ChallengeKind kind;
    const char* name;
    Point start,bend,finish;
    std::array<unsigned,3> targets;
    unsigned medals(unsigned value) const {
        return (value>=targets[0])+(value>=targets[1])+(value>=targets[2]);
    }
    Point forward() const {return (bend-start)*(1./distance(start,bend));}
    bool zone() const {return kind==ChallengeKind::average || kind==ChallengeKind::drift || kind==ChallengeKind::flight;}
};
constexpr RoadChallenge jump_challenge(unsigned i,const char* name){
    const auto ring=pickups[i].p;
    return {ChallengeKind::jump,name,ring-Point{0,jump_gap+jump_length},ring,ring,{18,24,32}};
}
// Career and LAN slots. Append only. The middle point is a mandatory gate on bends.
inline constexpr std::array<RoadChallenge,14> challenges{{
    {ChallengeKind::camera,"Quay flash",{0,-8400},{0,-7000},{},{125,185,240}},
    {ChallengeKind::camera,"Cinder flash",from_atlas({1203,234}),from_atlas({1213,232}),{},{130,190,245}},
    {ChallengeKind::average,"Runway speed",from_atlas({445,876.5}),from_atlas({459,876.5}),from_atlas({473,876.5}),{160,230,285}},
    {ChallengeKind::average,"Rail speed",from_atlas({833.9,723}),from_atlas({845.5,719}),from_atlas({857.1,715}),{145,215,275}},
    {ChallengeKind::drift,"Gull drift",from_atlas({612,842}),from_atlas({617,843}),from_atlas({625,839}),{15,35,60}},
    {ChallengeKind::drift,"Ember drift",from_atlas({1115.5,241}),from_atlas({1124,236}),from_atlas({1138,240.5}),{20,50,80}},
    jump_challenge(11,"Harbor jump"),jump_challenge(12,"Vale jump"),jump_challenge(13,"Orchard jump"),
    jump_challenge(14,"Caldera jump"),jump_challenge(15,"Lava ridge jump"),
    {ChallengeKind::drift,"Bay drift",from_atlas({1210.76,695.118}),from_atlas({1215,697}),from_atlas({1218.92,698.035}),{10,25,45}},
    {ChallengeKind::drift,"Port drift",from_atlas({1336.51,767.837}),from_atlas({1336,763}),from_atlas({1339.36,759.108}),{10,25,45}},
    {ChallengeKind::flight,"Vale flyby",from_atlas({773,733}),from_atlas({793,729.5}),from_atlas({813,726}),{120,195,275}}
}};
using ChallengeRecords=std::array<std::uint16_t,challenges.size()>;
struct ArenaFace {std::array<Point,3> points; std::array<double,3> height; unsigned color;};
struct Arena { Point entry,center; std::vector<ArenaFace> faces; };
struct Junction {
    struct Arm {
        unsigned road;
        std::vector<Point> corner; // from the previous road edge to this one
    };
    Point p;
    std::vector<Arm> arms;
    bool contains(Point) const;
};
struct RoadActivity {
    enum Kind { works,market,wildlife } kind;
    Point p,along;
    unsigned district,seed;
};
// Atlas coordinates in 1/32 pixel steps (under a metre). Zero means no pin.
std::uint32_t pack_pin(Point p);
std::optional<Point> unpack_pin(std::uint32_t pin);
using RoadLog=std::set<std::uint64_t>;
struct Island {
    explicit Island(const Rom&);
    std::array<Point,site_count> sites;
    std::vector<Segment> roads;
    std::vector<Junction> junctions;
    std::vector<RoadActivity> activity;
    std::vector<Point> route(Point from,Point to,std::optional<double> from_y={}) const;
    std::array<std::vector<Point>,event_count> gates;
    std::array<SprintRoute,sprint_count+missions.size()> sprints;
    TrackPose patrol(Event,unsigned tick) const;
    unsigned gold_time(unsigned destination) const;
    TrackPose on_sprint(Event e,double along,double lateral) const;
    std::array<Arena,4> arenas;
    std::array<Circuit,circuit_count> circuits{};
    std::array<double,region_count> biome_weights(Point p) const;
    unsigned map_color(Point p) const;
    bool discover(RoadLog&,Point p,double y,double lowered) const;
    unsigned road_percent_hundredths(const RoadLog&) const;
    std::optional<unsigned> arena_at(Point p) const;
    std::vector<unsigned> nearby(Point p,double radius) const;
    double ground(Point p) const;
    double tunnel_cut(Point p) const;
    double land_height(Point p) const;
    double road_clearance(Point p) const;
    double approach_ground(Point p,double native_y) const;
    double shore_distance(Point p) const;
    bool ocean(Point p) const;
    bool water(Point p) const;
    bool gap(Point p,double lowered) const;
    std::array<CourseWall,3> exit_barriers(const Ramp&) const;
    double deck(Point p,Road road,double lowered) const;
    double deck(Point p,const Segment&,double lowered) const;
    TrackPose on_circuit(unsigned index,double along,double lateral=0,bool smooth_heading=false) const;
    std::optional<unsigned> parking_at(Point p) const;
    WheelSurface surface(Point p,double y,double lowered,bool offroader,const Circuit* venue=nullptr) const;
    unsigned district(Point p) const;
    const Circuit* venue_at(Point p,double margin=0) const;
    std::optional<Site> nearest_site(Point p,double radius) const;
private:
    friend class Traffic;
    void add_venues(const Rom&);
    void connect_roads();
    double natural_height(Point) const;
    std::vector<Segment> practice_line_;
    double practice_scale_{};
    std::vector<std::array<double,2>> road_grades_;
    struct Node {Point p; double height; std::vector<unsigned> incident;};
    std::vector<Node> nodes_;
    std::vector<std::array<unsigned,2>> endpoints_;
    std::map<std::pair<int,int>,std::vector<unsigned>> cells_;
    std::map<std::pair<int,int>,std::vector<unsigned>> tunnel_cells_;
    std::vector<std::pair<Point,Point>> tunnel_portals_;
    std::map<std::pair<int,int>,std::vector<std::pair<unsigned,unsigned>>> arena_cells_;
};
struct Home {
    const char* name;
    Point exit;
    double approach;
    int price;
    constexpr double facing() const {return approach>0?1.:-1.;}
    constexpr Point bay() const {return exit-Point{0,approach};}
    constexpr Point at(double x,double z) const {return bay()+Point{x,z}*facing();}
};
inline constexpr Point harbor_start=from_atlas({160,805});
inline constexpr std::array<Home,6> homes{{
    {"Quay Cottage",harbor_start,2100,0},
    {"Coral House",harbor_start+Point{-3550,0},2200,300},
    {"Pine Lodge",harbor_start+Point{-7500,0},3100,500},
    {"Sunset Villa",harbor_start+Point{-7500,0},-3100,750},
    {"Mirror Retreat",from_atlas({662,408}),2100,1000},
    {"Orchard House",from_atlas({860,727}),2100,1200}
}};
std::optional<unsigned> home_at(Point p);
enum class Dealer { motors, docks, airport, mechanic };
struct Vendor {
    Dealer type;
    const char* name;
    Point bay;
    unsigned level() const {return type==Dealer::airport?4:type==Dealer::docks?2:1;}
    Point building() const {return bay+(type==Dealer::motors?Point{-3020,2200}:type==Dealer::mechanic?Point{2300,1150}:Point{620,1580});}
    Point launch() const {return bay+Point{5500,0};}
};
inline constexpr std::array<Vendor,8> vendors{{
    {Dealer::motors,site_names[garage],from_atlas({160,805})},
    {Dealer::docks,"Sound Docks",from_atlas({162,854})},
    {Dealer::airport,"Vale Airport",from_atlas({459,872})},
    {Dealer::motors,"Kasumi Motors",from_atlas({1338,773})},
    {Dealer::docks,"Bay Docks",from_atlas({1338,794})},
    {Dealer::mechanic,"Quay Works",from_atlas({174,799})},
    {Dealer::mechanic,"Weir Works",from_atlas({558,469})},
    {Dealer::mechanic,"Valley Works",from_atlas({1040,726})}
}};
const Vendor* vendor_at(Point p);
enum Item : unsigned { coupe, four_wd, f_type, boost_kit, skimmer, switchback, tern, endurance, solar_tern, helicopter,
                    classic_gt, dune_buggy, drift_rs, comet, pine_scout, dusk, item_count };
inline constexpr std::array road_cars{coupe,four_wd,f_type,classic_gt,dune_buggy,drift_rs,comet,pine_scout,dusk};
constexpr bool road_car(unsigned id){return id<boost_kit || (id>=classic_gt && id<item_count);}
constexpr unsigned chassis(unsigned id){
    return id==classic_gt || id==comet?coupe:id==dune_buggy || id==pine_scout?four_wd:
           id==drift_rs || id==dusk?f_type:id;
}
struct Offer { Dealer dealer; const char* name; int price; unsigned level; int speed=0; };
inline constexpr std::array<Offer,item_count> offers{{
    {Dealer::motors,car_names[0],0,1},{Dealer::motors,car_names[1],600,1},
    {Dealer::motors,car_names[2],1200,1},{Dealer::motors,"Boost kit",600,1},
    {Dealer::docks,"Skimmer",250,2,90},{Dealer::docks,"Switchback",550,2,112},
    {Dealer::airport,"Tern-7",900,4,320},{Dealer::airport,"Flight tank",450,4},
    {Dealer::airport,"Solar Tern",2400,8,360},{Dealer::airport,"Airflap",1100,4,216},
    {Dealer::motors,"Classic GT",0,1},{Dealer::motors,"Dune Buggy",0,1},{Dealer::motors,"Drift RS",0,1},
    {Dealer::motors,"Comet",950,2},{Dealer::motors,"Pine Scout",0,1},{Dealer::motors,"Dusk",0,1}
}};
enum class Job : unsigned { tow, mountain, fire, invasion, count };
inline constexpr unsigned rescue_count=unsigned(Job::invasion);
inline constexpr unsigned job_count=unsigned(Job::count);
inline constexpr std::array<const char*,job_count> job_names{"Vehicle recovery","Mountain rescue","Firefighting","Alien invasion"};
inline constexpr Item job_vehicle(Job job){return job==Job::invasion?solar_tern:helicopter;}
inline constexpr std::array<unsigned,3> flight_seconds{45,90,180};
enum Upgrade : unsigned { boost_duration, boost_power, tires, engine, upgrade_count };
struct UpgradeLine {
    const wchar_t* name;
    std::array<int,3> cost;
    std::array<unsigned,4> percent;
};
inline constexpr std::array<UpgradeLine,upgrade_count> upgrades{{
    {L"Boost duration",{250,500,850},{0,25,50,75}},
    {L"Boost power",{600,850,1200},{0,25,40,55}},
    {L"Tires",{200,450,800},{0,10,20,30}},
    {L"Engine",{350,700,1100},{0,10,20,30}}
}};
enum Build : unsigned { stock, street, rally, drift, off_road };
inline constexpr std::array builds{L"Stock",L"Street",L"Rally",L"Drift",L"Off-road"};
inline constexpr std::array paints{L"Factory",L"Vermilion",L"Lagoon",L"Honey",L"Indigo",L"Pearl",L"Graphite",L"Orchid"};
inline constexpr std::array liveries{L"Plain",L"Twin stripe",L"Blackout",L"Split"};
inline constexpr std::array rims{L"Factory",L"White",L"Bronze",L"Black"};
struct Trim {
    unsigned build{},paint{},livery{},wheels{};
    bool valid() const {return build<builds.size() && paint<paints.size() && livery<liveries.size() && wheels<rims.size();}
    std::uint16_t pack() const {return std::uint16_t(build<<7 | paint<<4 | livery<<2 | wheels);}
    static Trim unpack(unsigned n){return {n>>7,n>>4&7,n>>2&3,n&3};}
    bool operator==(const Trim&) const = default;
};
struct CarSetup {
    Trim trim{};
    std::array<unsigned,upgrade_count> levels{};
    bool operator==(const CarSetup&) const = default;
};
struct Barn { Item car;Point door;const wchar_t* clue; };
inline constexpr std::array<Barn,2> barns{{
    {pine_scout,from_atlas({662,420}),L"South of Mirror Retreat"},
    {dusk,from_atlas({862,740}),L"South of Orchard House"}
}};
struct Prize {int bux;unsigned xp;};
// Frozen on the grid. In a party the host sends one averaged setup to all cars.
struct RivalSetup {
    std::uint8_t level=1;
    std::array<std::uint8_t,upgrade_count> bonus{};
    Difficulty difficulty=Difficulty::standard;
    bool operator==(const RivalSetup&) const = default;
};
struct RivalDriver {
    enum Leg { opening_lap, final_lap, sprint };
    double speed{};
    unsigned boost_used{},burst{},cooldown{};
    int lane{}; // World units to the right of the route.
    unsigned hold{};
    double advance(const RivalSetup&,unsigned slot,Leg,double near_turn,double far_turn,double pace=1.);
};
inline Prize job_prize(unsigned tier){return {250+int(tier)*100,125+tier*50};}
// Each round reads an existing career record. Replays, joining a party and
// loading an older save cannot award a second copy of a prize.
enum Cup : unsigned { sound_cup, snow_cup, ember_cup, bay_cup, vale_cup, cup_count };
struct Round {
    enum Kind { circuit, event, skill } kind;
    unsigned id;
    Point start(const Island&) const;
};
struct Championship {Region region;const char* prize;std::array<Round,2> rounds;};
inline constexpr std::array<Championship,cup_count> championships{{
    {harbor_sound,"Classic GT",{{{Round::circuit,0},{Round::event,sound_sprint}}}},
    {whitecap,"Rally suspension",{{{Round::circuit,6},{Round::event,snow_rally}}}},
    {ember,"Dune Buggy",{{{Round::skill,9},{Round::skill,10}}}},
    {kasumi,"Drift RS",{{{Round::skill,11},{Round::skill,12}}}},
    {lower_vale,"Turbo engine",{{{Round::skill,3},{Round::skill,13}}}}
}};
struct Profile {
    bool completed(Round) const;
    unsigned rounds(Cup) const;
    bool champion(Cup cup) const {return rounds(cup)==2;}
    bool all_cups() const;
    int credits{},owned=1,selected{},discovered=1;
    std::array<unsigned,upgrade_count> tiers{};
    // Pre-12 workshop purchases are a permanent floor for every road car.
    unsigned collection{};
    std::array<CarSetup,item_count> cars{};
    const Trim& trim() const {return cars[selected].trim;}
    unsigned tier(Upgrade line) const {return std::max(tiers[line],cars[selected].levels[line]);}
    unsigned bonus(Upgrade line) const {return upgrades[line].percent[tier(line)];}
    std::optional<Item> find_barn(Point);
    RivalSetup rival_setup() const;
    bool upgrade(Upgrade);
    unsigned xp{};
    std::array<unsigned,event_count> best{}; // Physics ticks. Zero means uncompleted.
    std::array<unsigned,circuit_count> circuit_best{};
    unsigned fleet{},tank{};
    unsigned garages=1,home{},found{};
    RoadLog driven{};
    std::array<unsigned,job_count> jobs{};
    ChallengeRecords records{};
    bool collected(unsigned i) const {return (found&(1u<<i))!=0;}
    bool has_home(unsigned i) const {return i<homes.size() && (garages&(1u<<i));}
    bool set_home(unsigned i);
    bool owns(unsigned item) const;
    bool available(unsigned item) const;
    unsigned level() const;
    unsigned level_base_xp() const;
    unsigned next_level_xp() const;
    Prize circuit_prize(unsigned id,unsigned place) const;
    Prize event_prize(Event e) const;
    void finish_circuit(unsigned id,unsigned ticks,unsigned place);
    bool unlocked(Event event) const;
    unsigned next_race() const;
    std::string requirement(Event event) const;
    int reward(Event event,unsigned ticks);
    bool purchase(unsigned item);
    static Profile load(const std::filesystem::path&);
    void save(const std::filesystem::path&) const;
    bool operator==(const Profile&) const = default;
};
// Holding this handle prevents simultaneous desktop/VR sessions from spending the same credits.
class ProfileLock {
public:
    explicit ProfileLock(const std::filesystem::path&);
    ~ProfileLock();
    ProfileLock(const ProfileLock&)=delete;
    ProfileLock& operator=(const ProfileLock&)=delete;
private:
    void* handle_{};
};
struct TreeFall {Point direction;unsigned tick;};
using TreeKey=std::pair<int,int>;
inline TreeKey tree_key(Point p){return {int(std::round(p.x)),int(std::round(p.z))};}
// Built alongside each scenery chunk, in island coordinates. Only the
// nearby bucket is translated to the vehicle's signed 16-bit frame.
struct Roadside {
    struct Cell {std::vector<CourseWall> walls;std::vector<Trunk> trees;};
    std::map<std::pair<int,int>,Cell> cells;
    void wall(Point a,Point b,double bottom_a,double bottom_b,double height);
    void tree(Trunk);
    const Cell* near_car(Point p) const;
};
struct Craft {
    Point p;
    double yaw{},speed{},bank{},height{},pitch{};
    unsigned item{},remaining{};
    bool pulse{};
    bool flying() const {return item==tern || item==solar_tern || item==helicopter;}
};
struct Front {
    float haze{},rain{},gust{},funnel{},flash{};
    Point center{};
    void advance(unsigned tick,Point player,double heading);
    Point wind(Point p) const;
};
enum class RoadVehicle { compact, truck, bus };
struct Motorist {
    unsigned road{},paint{};
    int direction=1;
    RoadVehicle type{};
    double along{},speed{};
    Point p{},forward{},previous{};
    double y{},slope{},previous_y{};
    unsigned id{};
    double length() const {return type==RoadVehicle::bus?390.:type==RoadVehicle::truck?272.:178.;}
    double width() const {return type==RoadVehicle::compact?91.:114.;}
};
// Shared by the renderer, the car physics and the traffic controller. Only
// the host advances these phases. Streaming or joining never starts a route.
struct RailGate {Point p,side;};
inline constexpr double rail_arm=1020.;
RailGate crossing_gate(bool north);
struct TrainPass {
    double clock=-100; // time along Showcase::rival, in physics ticks
    bool showdown{};
    double closed() const;
    bool warning() const;
    bool blocks() const {return closed()>.94;}
    static constexpr int cars=6;
    static double spacing();
    bool coach(unsigned i,Point& a,Point& b) const;
};
struct Airliner {
    Point gear,forward;
    double lift{},pitch{};
};
struct Timetable {
    static constexpr unsigned train_period=30*hz,flight_period=86*hz;
    std::uint16_t rail{},flight{},race_event{event_count};
    void advance(Event showdown=event_count,unsigned race_tick=0);
    TrainPass train(double fraction=0) const;
    Airliner plane(double fraction=0) const;
    bool operator==(const Timetable&) const = default;
};
struct HarborBoat {Point p,forward;};
HarborBoat ferry_at(double bridge_ticks);
HarborBoat fishing_boat(unsigned dock,unsigned route,double ticks);
class Traffic {
    std::vector<Motorist> cars_;
    unsigned clock_{},seed_=17;
    unsigned next_id_{};
    std::array<Point,4> focus_{};
    unsigned focus_count_{};
    void place(Motorist&,const Island&);
    void populate(const Island&,Point,bool,std::span<const Point> players);
    friend struct Party;
public:
    void step(const Island&,Point player,unsigned bridge_clock,bool enabled);
    void step_near(const Island&,std::span<const Point> players,unsigned bridge_clock,TrainPass train={});
    std::span<const Motorist> cars() const {return cars_;}
};
// The same host tick drives the sky, weather and traffic, including late joins.
// Start at 09:00. Daylight lasts twelve minutes, sunset to sunrise six.
inline constexpr unsigned day_ticks=18*60*hz;
inline constexpr float island_hour(unsigned tick){
    const unsigned t=(tick%day_ticks+3*60*hz)%day_ticks;
    const float h=t<12*60*hz?6.f+t/(60.f*hz):18.f+(t-12*60*hz)/(30.f*hz);
    return h>=24?h-24:h;
}
struct SharedWorld {
    Traffic traffic;
    Front front;
    unsigned tick{};
    Timetable schedule;
};
struct Rescue {
    Point splash;
    double water;
    TrackPose landing;
    unsigned tick{};
    static constexpr unsigned duration=6*hz;
    struct Pose {Point car,heli;double car_y,belly,cable;};
    Pose pose(double fraction=0) const;
};
class Drive final : public WheelSurfaceProvider {
public:
    Drive(const Rom&,const Island&,Profile&);
    void spawn(Point,std::uint16_t yaw,std::optional<int> safe_height={});
    void recover();
    void gust(Point wind);
    const auto& craft() const {return craft_;}
    const auto& rescue() const {return rescue_;}
    double heading() const;
    bool switch_to(unsigned item);
    bool can_switch(unsigned item) const;
    void step(std::uint16_t controls,std::optional<std::int16_t> steering={},const Circuit* event=nullptr,
              const Roadside* scenery=nullptr,std::span<const Motorist> traffic={},TrainPass train={});
    const auto& fallen() const {return fallen_;}
    unsigned ticks() const {return ticks_;}
    Point position() const;
    Point origin() const {return origin_;}
    double bridge_position() const;
    unsigned ferry_clock() const {return (ticks_+bridge_offset_)%(42*hz);}
    unsigned bridge_clock() const {return ferry_clock()%(21*hz);}
    void sync_bridge(unsigned clock){bridge_offset_=(clock+42*hz-ticks_%(42*hz))%(42*hz);}
    const Vehicle& vehicle() const {return vehicle_;}
    Vehicle parked(unsigned car,Point p) const;
    Vehicle rival(unsigned car,const TrackPose&) const;
    bool stopped() const;
    void apply_upgrades();
    unsigned boost_left() const {return vehicle_.body.word(0x6a);}
    bool drafting() const {return vehicle_.draft_ticks>=draft_required_ticks;}
    unsigned drift_reward() const {return drift_reward_;}
    void draft(std::span<const Vehicle> leads){update_draft_boost(vehicle_,leads,tuning_);}
    const Circuit* native_course() const {return native_;}
    std::span<const SceneryPose> native_bridges() const {return bridges_.poses();}
    bool recovered{},hit_prop{},crashed{};
    WheelSurface at(std::int16_t x,std::int16_t y,std::int16_t z) const override;
private:
    const Rom& rom_;
    const Island& island_;
    Profile& profile_;
    Vehicle vehicle_;
    VehicleTuning tuning_;
    unsigned fuel_fraction_{},drift_reward_{};
    WheelContactTuning wheels_;
    OpponentTuning directions_;
    VehicleDriveContext context_{};
    RaceAudioState input_{};
    Point origin_{},safe_{};
    std::optional<Craft> craft_;
    std::optional<Rescue> rescue_;
    void tow();
    std::optional<Point> launch_point() const;
    void move_craft(std::uint16_t,std::optional<std::int16_t>);
    void return_to_road();
    std::uint16_t safe_yaw_{};
    int safe_height_{};
    unsigned ticks_{},bridge_offset_{};
    const Circuit* native_{};
    StreamingCourse streaming_;
    CollisionStreamState stream_;
    std::vector<CollisionShape> shapes_,active_shapes_;
    std::vector<CourseWall> nearby_walls_;
    std::map<TreeKey,TreeFall> fallen_;
    void strike_trees(Point previous,std::span<const Trunk>);
    CourseBridges bridges_;
    std::array<std::vector<std::uint32_t>,4> candidates_;
    std::uint16_t course_flags_{};
    void select_native(const Circuit*);
    void add_course_walls(const Circuit&,Point world,bool event,bool world_frame);
    bool advance_native(const Circuit&,VehicleStepEnvironment&,bool event);

};
// Share driving state and performance bonuses. Each machine still simulates
// its own car and writes only its own career.
struct DriverState {
    int x{},y{},z{},progress{};
    std::uint16_t yaw{},bridge{},speed{},challenges{};
    std::uint8_t model{},event{},level{},finished{};
    std::array<std::uint8_t,upgrade_count> bonus{};
    // Keep four driver snapshots and traffic inside one 1200-byte datagram.
    std::uint8_t tier:2{},pilot:2{},stage:3{},action:1{};
    std::uint8_t challenge_id:7{},banked:1{}; // 1-based, zero means no attempt
    ChallengeRecords records{};
    std::uint16_t chain{},score{};
    std::uint16_t trim{};
    std::uint32_t pin{};
    TrackPose pose() const {return {{double(x),double(z)},double(y),std::uint16_t(yaw)};}
};
// A single machine steers the CPU field. Include the boost and passing state
// so the next driver can take over when the first one returns to free roam.
struct RaceFrame {
    std::uint16_t event{},owner{};
    struct Move {
        int progress{};
        std::int16_t lane{};
        std::uint16_t speed{};
        std::uint8_t hold{},spent{},burst{},cooldown{};
    };
    std::array<Move,3> cars{};
};
enum class SocialMode : std::uint8_t { off, convoy, race, skill, crew, photo, hill, infection, pursuit };
// Social rounds and circuit opponents are mutually exclusive. Both fit in the
// same 40 bytes, so all four players still get their complete traffic view.
struct SocialFrame {
    std::uint32_t goal{};
    std::array<std::uint32_t,4> patrol{};
    std::array<std::uint16_t,4> scores{};
    std::array<std::uint8_t,4> yaw{};
    std::uint16_t ticks{},result{};
    SocialMode mode{};
    std::uint8_t members{},marked{},winners{}; // bit masks, except marked = 1-based challenge in Skill clash
    static constexpr unsigned countdown=3*hz,hold=20*hz,capture=3*hz,quota=500;
    explicit operator bool() const {return mode!=SocialMode::off;}
    unsigned duration() const;
    unsigned remaining() const {return countdown+duration()-ticks;}
    bool operator==(const SocialFrame&) const = default;
};
struct Party {
    static constexpr unsigned slots=4,port=48217;
    static constexpr unsigned first_arena=site_count+circuit_count;
    static constexpr unsigned first_job=first_arena+4;
    static constexpr unsigned social_event=first_job+job_count;
    struct Command {unsigned destination,age_ms;};
    SocialFrame social{};
    const char* start_social(SocialMode,std::optional<Point> goal={},unsigned challenge=0);
    void advance_social(const Island&,const DriverState& self);
    Party();
    ~Party();
    bool open(bool host,bool loopback=false,unsigned service=port);
    void leave();
    bool online() const {return bool(link);}
    bool leader() const;
    unsigned seat() const;
    unsigned size() const;
    bool fresh(unsigned seat) const;
    bool start(unsigned destination,Difficulty difficulty=Difficulty::standard);
    std::optional<Command> update(DriverState,SharedWorld* world=nullptr,RaceFrame local={});
    double traffic_alpha() const;
    std::uint32_t shared_pin{};
    std::array<DriverState,slots> drivers{};
    RivalSetup rivals{};
    RaceFrame field{};
private:
    struct Link;
    std::unique_ptr<Link> link;
};
struct CircuitRace {
    unsigned id{},countdown=3*hz,ticks{},passed{},place=4;
    double progress{};
    std::array<double,3> rival_start{},rival_progress{};
    RivalSetup setup{};
    std::array<RivalDriver,3> rivals{};
    bool remote{};
    unsigned seat{};
    std::array<DriverState,3> guests{};
    bool finished{};
    static constexpr unsigned celebration=3*hz;
    unsigned finish_ticks{};
    std::optional<Point> parked_at; // Solo start position inside the marked event bay.
    unsigned lap(const Circuit& c) const {return passed<c.count?1:2;}
    CircuitRace(const Island&,const Circuit&,unsigned grid_seat=0);
    void advance_gates(const Island&,Point previous,Point current,int y);
    bool step(Drive&,const Island&,Point previous);
    TrackPose opponent(const Island&,unsigned slot) const;
};
struct Invasion {
    unsigned tick{},cleared{};
    struct Trail {flight::Pulse pulse;unsigned pilot;};
    std::vector<Trail> trails;
    Point position(unsigned tier) const;
    bool fast() const {return cleared%2!=0;}
};
struct Dispatch {
    Job job;
    unsigned tier;
    Point pickup{},delivery{};
    const char* drop_name{};
    unsigned pilot{},hold{};
    bool loaded{};
    std::optional<Invasion> invasion;
    Dispatch(const Island&,Job,unsigned);
    unsigned destination() const {return Party::first_job+unsigned(job);}
    Point goal() const {return invasion?invasion->position(tier):loaded?delivery:pickup;}
    bool advance_invasion(const Island&,const Party&,const DriverState&);
    const char* objective() const;
    double radius() const {return 1530.-tier*270.;}
    unsigned duration() const {return (2+tier)*hz;}
};
double flight_ground(const Island&,Point);
struct SkillFrame {
    Point previous,p;
    bool air{},drift{},draft{},prop{},near_miss{},crash{},flying{};
};
struct Skills {
    unsigned points{},steps{},idle{},drifting{},drafting{},fast{},air{},cooldown{};
    Point takeoff{};
    const char* trick="";
    unsigned banked{},bank_ticks{},xp{},bux{};
    // Only one roadside attempt can be active. Keep its result briefly for the HUD.
    unsigned id{},ticks{},result_ticks{},score{},earned{};
    bool middle{},reverse{},record{};
    double drift_distance{},start_fraction{},furthest{};
    unsigned multiplier() const {return std::min(10u,steps+1);}
    unsigned total() const {return points*multiplier()/2;}
    const RoadChallenge& spot() const {return challenges.at(id-1);}
    bool update(const SkillFrame&,Profile&);
};
struct Session {
    const Island& island;
    Profile profile;
    std::optional<Event> active;
    unsigned elapsed{},gate{};
    std::string notice;
    std::optional<CircuitRace> race{};
    std::string unlock_notice;
    unsigned unlock_ticks{};
    unsigned restart_ticks{};
    unsigned finished_circuit{}; // Last completed group destination, repeated until the next start.
    struct Sprint {
        unsigned seat{},place=1,finish_ticks{};
        double progress{};
        RivalSetup setup{};
        std::array<RivalDriver,3> rivals{};
        bool remote{};
        std::array<double,3> rival_progress{};
        std::array<DriverState,3> guests{};
        bool finished{};
    };
    std::optional<Sprint> sprint{};
    struct Pursuit {
        unsigned seat{},finish_ticks{};
        bool won{},online{};
        Point previous{};
        unsigned cargo=100,impact_cooldown{};
        double progress{};
    };
    Difficulty difficulty=Difficulty::standard;
    unsigned deadline(Event) const;
    unsigned showdown_clock(unsigned ahead=0) const;
    double chase_progress() const;
    Point challenger() const;
    unsigned medal(unsigned destination,unsigned ticks) const;
    std::optional<Pursuit> pursuit{};
    bool pursuit_finished() const {return pursuit && pursuit->finish_ticks;}
    unsigned pursuit_ticks() const {return elapsed+(pursuit_finished()?pursuit->finish_ticks-1:0);}
    std::optional<Dispatch> dispatch{};
    unsigned waypoint=profile.next_race();
    Point custom_pin{};
    bool fast_travel(Drive&,unsigned home);
    bool start_job(unsigned destination,const Drive&,Party&);
    bool advance_job(const Drive&,const Party&);
    double sprint_distance(unsigned slot) const;
    TrackPose sprint_opponent(unsigned slot) const;
    unsigned countdown() const {return race?race->countdown:restart_ticks;}
    void reset(Drive&);
    int win_bonus();
    void announce_unlocks(const Profile& before);
    bool start(Event,const Party* party=nullptr);
    bool enter_circuit(unsigned,Drive&);
    bool grid_party(unsigned,Drive&,const Party* party=nullptr);
    DriverState snapshot(const Drive&) const;
    RaceFrame race_frame() const;
    Skills skills{};
    bool freestyle(Drive&,Point previous,std::span<const Motorist>);
    void draft(Drive&,const Party* party=nullptr,std::span<const Motorist> traffic={}) const;
    void peers(const Party&);
    // Returns true only for changes to durable career state.
    bool tick(Point,const Drive* driver=nullptr);
    bool collect(const Drive&,Point previous);
    bool advance_race(Drive&,Point previous);
    void cancel();
    Point target() const;
};
}
