#include "adventure_scenery.inc"
#include "adventure_course_view.inc"
namespace {
// Keep presentation between physics ticks. Timing gates and places always use
// the authoritative poses, including while a peer is crossing the finish.
adv::TrackPose blend_driver(adv::TrackPose a,adv::TrackPose b,double t){
    const auto turn=std::int16_t(b.yaw-a.yaw);
    return {a.p+(b.p-a.p)*t,std::lerp(a.y,b.y,t),std::uint16_t(a.yaw+std::lround(turn*t))};
}
struct RemoteDriver {
    // UDP sends every 50 ms, but cars move at 14 Hz. Ignore duplicate positions
    // and play unique samples a little behind real time to absorb uneven delivery.
    struct Sample {adv::TrackPose pose;double time;};
    std::array<Sample,4> history{};
    adv::DriverState last{};
    adv::TrackPose update(const adv::DriverState& d,double now){
        const auto at=d.pose();
        const auto& end=history.back();
        if(!last.level || !d.level || last.model!=d.model || last.event!=d.event ||
           adv::distance(end.pose.p,at.p)>2400 || std::abs(end.pose.y-at.y)>1200){
            history.fill({at,now});
        }else if(d.x!=last.x || d.z!=last.z || d.y!=last.y || d.yaw!=last.yaw){
            constexpr double step=1./adv::hz;
            if(now-end.time>.20)history.fill({end.pose,now-step});
            const double time=std::clamp(end.time+step,now-.03,now+.03);
            std::rotate(history.begin(),history.begin()+1,history.end());
            history.back()={at,time};
        }
        last=d;
        const double render=now-.11;
        if(render<=history.front().time)return history.front().pose;
        for(unsigned i=1;i<history.size();++i)if(render<history[i].time){
            const auto& a=history[i-1];
            const auto& b=history[i];
            return blend_driver(a.pose,b.pose,(render-a.time)/(b.time-a.time));
        }
        return end.pose;
    }
};
std::wstring island_text(std::string_view text){return {text.begin(),text.end()};}
constexpr unsigned arena_destination=unsigned(adv::site_count)+adv::circuit_count;
constexpr unsigned dealer_destination=arena_destination+srf::playable_stunt_courses.size();
constexpr unsigned home_destination=dealer_destination+adv::vendors.size()-1;
constexpr unsigned destination_count=home_destination+adv::homes.size();
const adv::Vendor* dealer_goal(unsigned dest){
    if(dest==adv::garage)return &adv::vendors.front();
    return dest>=dealer_destination && dest<home_destination?&adv::vendors.at(dest-dealer_destination+1):nullptr;
}
std::wstring arena_name(unsigned i){return island_text(srf::stunt_course_name(srf::playable_stunt_courses.at(i)));}
bool guiding(const adv::Session& s,unsigned dest){
    return dest!=adv::no_destination || s.dispatch || s.race || s.active;
}
adv::Point island_goal(const adv::Session& s,unsigned dest){
    if(s.dispatch)return s.dispatch->goal();
    if(s.race){
        const auto& c=s.island.circuits[s.race->id];
        return s.island.roads[c.first+s.race->passed%c.count].b;
    }
    if(s.active)return s.target();
    if(dest==adv::no_destination)return {};
    if(dest>=home_destination)return adv::homes.at(dest-home_destination).bay();
    if(const auto* shop=dealer_goal(dest))return shop->bay;
    if(dest>=arena_destination)return s.island.arenas.at(dest-arena_destination).entry;
    return dest<adv::site_count?s.island.sites[dest]:s.island.circuits[dest-adv::site_count].parking();
}
std::wstring island_time(unsigned ticks){
    const unsigned seconds=ticks/adv::hz;
    return std::to_wstring(seconds/60)+L":"+(seconds%60<10?L"0":L"")+std::to_wstring(seconds%60);
}
std::wstring showdown_time(unsigned ticks){
    return island_time(ticks)+L"."+std::to_wstring(ticks%adv::hz*10/adv::hz);
}
class IslandGuidance {
    adv::Point anchor{},destination{};
    std::vector<adv::Point> points;
    bool valid{};
public:
    double length{};
    const std::vector<adv::Point>& route(const adv::Session& s,const adv::Drive& d,unsigned dest){
        const auto goal=island_goal(s,dest),p=d.position();
        if(!guiding(s,dest)){valid=false;points.clear();length=0;return points;}
        if(s.race || d.craft()){valid=false;points.clear();length=adv::distance(goal,p);return points;}
        if(valid && adv::distance(anchor,p)<2000 && adv::distance(destination,goal)<1)return points;
        anchor=p;destination=goal;valid=true;
        const bool home=!s.active && !s.dispatch && dest>=home_destination;
        points=s.island.route(p,home?adv::homes[dest-home_destination].exit:goal,std::int16_t(d.vehicle().body.word(0x20))+65.);
        if(home)points.push_back(goal);
        length=0.;
        for(std::size_t i=1;i<points.size();++i)length+=adv::distance(points[i-1],points[i]);
        return points;
    }
    adv::Point ahead(adv::Point goal) const {
        double remaining=4500.;
        for(std::size_t i=1;i<points.size();++i){
            const auto leg=adv::distance(points[i-1],points[i]);
            if(leg>=remaining)return points[i-1]+(points[i]-points[i-1])*(remaining/leg);
            remaining-=leg;
        }
        return goal;
    }
};
std::wstring destination_title(const adv::Session& s,unsigned dest){
    if(!guiding(s,dest))return L"Free drive";
    if(s.dispatch)return island_text(s.dispatch->objective());
    if(!s.race && !s.active && dest>=home_destination)return island_text(adv::homes.at(dest-home_destination).name);
    if(!s.race && !s.active)if(const auto* shop=dealer_goal(dest))return island_text(shop->name);
    return s.race?adv::circuit_title(s.race->id):s.active?island_text(adv::event_names[*s.active]):
            dest>=arena_destination?arena_name(dest-arena_destination):dest>=adv::site_count?adv::circuit_title(dest-adv::site_count):
            dest>=adv::ferry && dest<=adv::last_event_site?island_text(adv::event_names[dest-adv::ferry]):island_text(adv::site_names[dest]);
}
class IslandBoard {
    ResultBitmap bitmap;
    std::vector<uint32_t> atlas;
    adv::Point atlas_center{};
    double atlas_scale{};
    void small(const std::wstring& str,int x,int y,int right,COLORREF color,UINT align=DT_LEFT){
        bitmap.compact_text(str,{x,y,right,y+13},align|DT_SINGLELINE,color);
    }
    static constexpr COLORREF cream=RGB(250,238,202),mint=RGB(112,211,182),gold=RGB(255,188,83);
    void label(std::wstring text,int x,int y,COLORREF color){
        SIZE size{};GetTextExtentPoint32W(bitmap.dc,text.c_str(),int(text.size()),&size);
        const RECT bounds{x,y,254,y+16};
        if(size.cx>bounds.right-x)bitmap.compact_text(text,bounds,DT_LEFT|DT_SINGLELINE,color);
        else bitmap.text(text,bounds,DT_LEFT|DT_SINGLELINE,color);
    }
    void bar(int x,int y,int w,int h,COLORREF color){
        RECT r{x,y,x+w,y+h};SetDCBrushColor(bitmap.dc,color);FillRect(bitmap.dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void line(int x,int y,int x2,int y2,COLORREF color){
        SelectObject(bitmap.dc,GetStockObject(DC_PEN));SetDCPenColor(bitmap.dc,color);MoveToEx(bitmap.dc,x,y,nullptr);LineTo(bitmap.dc,x2,y2);
    }
    void stroke(const std::vector<POINT>& points,int width,COLORREF color){
        if(points.empty())return;
        auto pen=CreatePen(PS_SOLID,width,color);
        auto old=SelectObject(bitmap.dc,pen);
        const std::vector<DWORD> pairs(points.size()/2,2);
        PolyPolyline(bitmap.dc,points.data(),pairs.data(),DWORD(pairs.size()));
        SelectObject(bitmap.dc,old);DeleteObject(pen);
    }
    static COLORREF accent(adv::Dealer type){
        const auto c=dealer_paint[unsigned(type)];
        return RGB(c>>16,c>>8,c);
    }
    void glyph(adv::Dealer type,int x,int y,int scale,COLORREF color){
        for(int j=0;j<7;++j)for(int i=0;i<9;++i)
            if(dealer_icons[unsigned(type)][j]&(1<<i))bar(x+i*scale,y+j*scale,scale,scale,color);
    }
    void dealer_pin(const adv::Vendor& shop,int x,int y,unsigned level){
        const auto paint=accent(shop.type);
        bar(x-6,y-5,13,11,RGB(19,39,51));
        glyph(shop.type,x-4,y-3,1,paint);
        if(level<shop.level()){
            bar(x+3,y-5,5,4,RGB(19,39,51));bar(x+4,y-6,3,3,cream);
            bar(x+5,y-5,1,1,RGB(19,39,51));bar(x+3,y-4,5,3,cream);
        }
    }
    void find_pin(int x,int y,adv::Find kind){
        const auto color=kind==adv::Find::coin?gold:kind==adv::Find::gem?mint:RGB(255,125,194);
        bar(x-3,y-3,7,7,RGB(18,40,48));bar(x-2,y-1,5,3,color);bar(x-1,y-2,3,5,color);
        if(kind==adv::Find::ring)bar(x-1,y-1,3,3,RGB(18,40,48));
    }
    void home_pin(int x,int y,COLORREF color){
        bar(x-5,y-5,11,11,RGB(19,39,51));
        for(int i=0;i<5;++i)bar(x-i,y-4+i,1+2*i,1,color);
        bar(x-3,y,7,4,color);bar(x-1,y+2,3,2,RGB(19,39,51));
    }
    void finish(int rows){
        GdiFlush();
        for(auto& c:std::span(bitmap.pixels,bitmap.count(rows)))
            c=0xff000000u|((c&255)<<16)|(c&0xff00)|((c>>16)&255);
    }
public:
    void quality(bool hd){
        if((bitmap.scale>1)==hd)return;
        bitmap.quality(hd);atlas.clear();gps_tick=~0u;
    }
    const adv::Party* party=nullptr;
    void party_pins(const auto& xy){
        if(!party || !party->online())return;
        for(unsigned i=0;i<adv::Party::slots;++i){
            const auto& d=party->drivers[i];
            if(i==party->seat() || !d.level)continue;
            const auto q=xy(d.pose().p);
            bar(q.x-3,q.y-3,7,7,RGB(20,36,43));
            bar(q.x-2,q.y-2,5,5,i?RGB(232,137,247):RGB(255,187,75));
        }
    }
    IslandGuidance guidance;
    std::span<const uint32_t> map(const adv::Session& s,const adv::Drive& d,unsigned dest,bool local=false) {
        bar(0,0,256,224,RGB(20,36,43));
        const auto& island=s.island;
        const double scale=local?.84:.157;
        const auto center=local?adv::to_atlas(d.position()):adv::Point{768,504};
        const auto xy=[&](adv::Point p){
            const auto uv=adv::to_atlas(p)-center;
            return POINT{LONG(std::lround(128+uv.x*scale)),LONG(std::lround(98+uv.z*scale))};
        };
        const auto road_line=[&](adv::Point a,adv::Point b,COLORREF color){
            const auto l=xy(a),r=xy(b);line(l.x,l.y,r.x,r.y,color);
        };
        // Project the road network in device pixels. Rounding each bend to a
        // retro map cell first makes the route look like stairs in Remastered.
        const auto append=[&](std::vector<POINT>& points,adv::Point a,adv::Point b){
            for(auto p:{a,b}){
                const auto uv=adv::to_atlas(p)-center;
                points.push_back({LONG(std::lround((128+uv.x*scale)*bitmap.scale)),
                                  LONG(std::lround((98+uv.z*scale)*bitmap.scale))});
            }
        };
        const int saved=SaveDC(bitmap.dc);
        IntersectClipRect(bitmap.dc,0,21,256,173);
        GdiFlush();
        if(atlas.empty() || scale!=atlas_scale || adv::distance(center,atlas_center)>.01){
            for(int y=21;y<173;++y)for(int x=0;x<256;++x)
                bitmap.tile(x,y,island.map_color(adv::from_atlas(center+adv::Point{(x-128)/scale,(y-98)/scale})));
            if(bitmap.scale>1){
                std::vector<POINT> roads,trails,venues;
                for(const auto& road:island.roads)
                    append(road.venue>=0?venues:road.road==adv::logging?trails:roads,road.a,road.b);
                const int mode=SaveDC(bitmap.dc);SetMapMode(bitmap.dc,MM_TEXT);
                stroke(trails,2,RGB(162,156,129));stroke(roads,3,RGB(190,210,214));stroke(venues,3,RGB(230,195,140));
                RestoreDC(bitmap.dc,mode);
            }else for(const auto& road:island.roads){
                const auto color=road.venue>=0?RGB(209,171,122):road.road==adv::logging?RGB(162,156,129):RGB(178,192,183);
                road_line(road.a,road.b,color);
            }
            if(!local){
                struct Caption{const wchar_t* name;int x,y;};
                for(const auto& c:std::array<Caption,7>{{
                    {L"WHITECAP",43,29},{L"MIRROR LAKE",88,44},{L"KING'S WOOD",12,65},
                    {L"EMBER",162,65},{L"LOWER VALE",84,119},{L"KASUMI",201,136},{L"HARBOR SOUND",bitmap.scale>1?45:34,158}}}){
                    small(c.name,c.x+1,c.y+1,255,RGB(40,61,62));
                    small(c.name,c.x,c.y,255,RGB(196,207,191));
                }
            }
            GdiFlush();atlas.assign(bitmap.pixels+bitmap.count(21),bitmap.pixels+bitmap.count(173));
            atlas_scale=scale;atlas_center=center;
        }else std::copy(atlas.begin(),atlas.end(),bitmap.pixels+bitmap.count(21));
        const auto& path=guidance.route(s,d,dest);
        // Dark casing keeps the route visible across both water and pale highways.
        if(bitmap.scale>1){
            std::vector<POINT> route;
            for(std::size_t i=1;i<path.size();++i)append(route,path[i-1],path[i]);
            if(s.race)for(unsigned j=0;j<island.circuits[s.race->id].count;++j){
                const auto& leg=island.roads[island.circuits[s.race->id].first+j];append(route,leg.a,leg.b);
            }
            const int mode=SaveDC(bitmap.dc);SetMapMode(bitmap.dc,MM_TEXT);
            stroke(route,12,RGB(9,23,37));stroke(route,7,gold);
            RestoreDC(bitmap.dc,mode);
        }else{
            for(std::size_t i=1;i<path.size();++i){
                const auto a=xy(path[i-1]),b=xy(path[i]);
                const int dx=std::abs(a.x-b.x)<std::abs(a.y-b.y)?1:0,dy=1-dx;
                for(int side:{-1,1})line(a.x+dx*side,a.y+dy*side,b.x+dx*side,b.y+dy*side,RGB(50,53,43));
            }
            for(std::size_t i=1;i<path.size();++i)road_line(path[i-1],path[i],gold);
            if(s.race)for(unsigned j=0;j<island.circuits[s.race->id].count;++j){
                const auto& leg=island.roads[island.circuits[s.race->id].first+j];road_line(leg.a,leg.b,gold);
            }
        }
        constexpr auto dim=RGB(158,161,153),done=RGB(116,187,224),frame=RGB(32,47,50);
        const auto marker=[&](adv::Point at,bool open,bool complete){
            const auto p=xy(at);
            bar(p.x-2,p.y-2,5,5,frame);
            if(complete){
                line(p.x-2,p.y,p.x,p.y+2,done);line(p.x,p.y+2,p.x+3,p.y-2,done);
            }else if(open)bar(p.x-1,p.y-1,3,3,mint);
            else{bar(p.x-1,p.y-1,3,3,dim);bar(p.x,p.y,1,1,frame);}
        };
        for(const auto& c:island.circuits)marker(c.parking(),s.profile.level()>=c.required_level(),s.profile.circuit_best[c.index]!=0);
        for(const auto& arena:island.arenas){
            const auto p=xy(arena.entry);
            line(p.x-2,p.y,p.x,p.y-2,cream);line(p.x,p.y-2,p.x+2,p.y,cream);
        }
        for(unsigned i=adv::ferry;i<=adv::last_event_site;++i){
            const auto e=adv::Event(i-adv::ferry);marker(island.sites[i],s.profile.unlocked(e),s.profile.best[e]!=0);
        }
        for(unsigned i=0;i<adv::site_count;++i)if(i<adv::ferry || i>adv::last_event_site){
            if(i<adv::harbor_view && !(s.profile.discovered&(1<<i)))continue;
            const auto p=xy(island.sites[i]);const auto ink=(s.profile.discovered&(1<<i))?cream:RGB(216,185,132);
            if(i>=adv::harbor_view){
                line(p.x-3,p.y+2,p.x,p.y-2,frame);line(p.x,p.y-2,p.x+3,p.y+2,frame);
                line(p.x-2,p.y+1,p.x,p.y-1,ink);line(p.x,p.y-1,p.x+2,p.y+1,ink);
                line(p.x-2,p.y+2,p.x+3,p.y+2,ink);
            }else bar(p.x-1,p.y-1,3,3,ink);
        }
        for(const auto& shop:adv::vendors){
            const auto q=xy(shop.bay);
            const int offset=local?0:shop.type==adv::Dealer::docks?5:-8;
            if(offset)line(q.x,q.y,q.x,q.y+offset,frame);
            dealer_pin(shop,q.x,q.y+offset,s.profile.level());
        }
        // Group the four neighboring houses at atlas scale.
        for(unsigned i=0;i<adv::homes.size();++i){
            if(i>0 && i<4)continue;
            auto q=xy(adv::homes[i].bay());
            if(!i){line(q.x,q.y,q.x-11,q.y,frame);q.x-=12;}
            home_pin(q.x,q.y,s.profile.home==i || (!i && s.profile.home<4)?mint:s.profile.has_home(i)?cream:gold);
        }
        if(local && !s.race && !s.active)for(unsigned i=0;i<adv::pickups.size();++i){
            const auto& item=adv::pickups[i];
            if(s.profile.collected(i) || adv::distance(item.p,d.position())>item.range())continue;
            const auto pt=xy(item.p);
            find_pin(pt.x,pt.y,item.kind);
        }
        const auto goal=xy(island_goal(s,dest));
        if(guiding(s,dest))for(int side:{-1,1}){
            line(goal.x-4,goal.y,goal.x,goal.y+side*4,gold);
            line(goal.x,goal.y+side*4,goal.x+5,goal.y,gold);
        }
        if(!s.race)party_pins(xy);
        const auto p=xy(d.position());
        const double yaw=d.heading();
        const POINT tip{p.x+LONG(std::lround(6*std::cos(yaw))),p.y-LONG(std::lround(6*std::sin(yaw)))};
        bar(p.x-2,p.y-2,5,5,frame);bar(p.x-1,p.y-1,3,3,RGB(255,255,255));
        line(p.x,p.y,tip.x,tip.y,RGB(255,255,255));
        RestoreDC(bitmap.dc,saved);
        label(local?L"LOCAL ROADS":L"STUNT ISLAND",7,3,cream);
        const auto next=s.profile.next_level_xp();
        small(L"Lv "+std::to_wstring(s.profile.level())+L"   "+std::to_wstring(s.profile.xp)+
            (next?L"/"+std::to_wstring(next):L"")+L" XP    "+std::to_wstring(s.profile.credits)+L" Bux",89,5,249,mint,DT_RIGHT);
        if(bitmap.scale>1)bar(6,179,7,2,gold);else line(6,180,13,180,gold);
        small(L"Route",16,174,50,gold);
        bar(51,178,3,3,mint);small(L"Open",57,174,88,mint);
        bar(93,177,5,5,dim);bar(94,178,3,3,frame);small(L"Locked",101,174,144,dim);
        line(145,179,147,181,done);line(147,181,151,177,done);small(L"Cleared",154,174,199,done);
        const auto meters=unsigned(guidance.length/90.);
        if(guiding(s,dest))small(std::to_wstring(meters/1000)+L"."+std::to_wstring((meters%1000)/100)+L" km",192,174,249,cream,DT_RIGHT);
        const auto title=destination_title(s,dest);
        std::wstring detail=adv::region_names[island.district(guiding(s,dest)?island_goal(s,dest):d.position())];
        if(!s.race && !s.active && dest>=adv::site_count && dest<arena_destination){
            const auto i=dest-adv::site_count;
            if(s.profile.level()<island.circuits[i].required_level())detail=L"Opens at level "+std::to_wstring(island.circuits[i].required_level());
            else if(s.profile.circuit_best[i])detail=L"Best "+island_time(s.profile.circuit_best[i]);
        }else if(!s.race && !s.active && dest>=adv::ferry && dest<=adv::last_event_site){
            const auto e=adv::Event(dest-adv::ferry);
            if(!s.profile.unlocked(e))detail=island_text(s.profile.requirement(e));
            else if(s.profile.best[e])detail=L"Best "+island_time(s.profile.best[e]);
        }
        if(!s.race && !s.active && dest>=adv::harbor_view && dest<adv::site_count)
            detail+=(s.profile.discovered&(1<<dest))?L"   /   Visited":L"   /   Discover +75 XP";
        if(!s.race && !s.active)if(const auto* shop=dealer_goal(dest)){
            detail=shop->type==adv::Dealer::mechanic?L"Mechanic":shop->type==adv::Dealer::docks?L"Watercraft":shop->type==adv::Dealer::airport?L"Aircraft + flight tanks":L"Cars + boost";
            detail+=s.profile.level()<shop->level()?L"   /   Opens at level "+std::to_wstring(shop->level()):L"   /   Open";
        }
        if(!s.race && !s.active && dest>=home_destination && dest<destination_count){
            const auto id=dest-home_destination;
            detail=id==s.profile.home?L"Home garage":s.profile.has_home(id)?L"Garage owned":
                L"Garage   "+std::to_wstring(adv::homes[id].price)+L" Bux";
        }
        if(s.dispatch)detail=adv::region_names[island.district(s.dispatch->goal())];
        label(title,7,185,gold);small(detail,7,199,250,cream);
        small(L"Tab / Back   Dealers",156,187,249,mint,DT_RIGHT);
        small(L"G / Y   Garages",157,199,249,mint,DT_RIGHT);
        if(local){
            std::array<unsigned,3> counts{};
            for(unsigned i=0;i<adv::pickups.size();++i)if(s.profile.collected(i))++counts[unsigned(adv::pickups[i].kind)];
            small(L"Coins "+std::to_wstring(counts[0])+L"/7",7,212,82,gold);
            small(L"Gems "+std::to_wstring(counts[1])+L"/4",90,212,165,mint);
            small(L"Air rings "+std::to_wstring(counts[2])+L"/3",167,212,253,RGB(255,125,194));
        }else small(L"Left/right: select    Up/down: zoom    M/LB: close",7,212,254,mint);
        finish(224);return {bitmap.pixels,std::size_t(bitmap.count())};
    }
#include "adventure_gps.inc"
#include "adventure_event_hud.inc"
#include "adventure_dealers.inc"
};
#include "adventure_garage.inc"
#include "adventure_pause.inc"
void play_adventure(GameHost& host,const srf::Rom& rom,const std::filesystem::path& directory,
                    const std::filesystem::path& bindings){
    const auto path=directory/"adventure-trax.sav";
    adv::ProfileLock lock(path);
    adv::Island island(rom);
    adv::Session s{island,adv::Profile::load(path),{},0,0,{}};
    if(s.waypoint==adv::site_count)s.notice="Follow the quay road east to Easy Ride";
    adv::Drive drive(rom,island,s.profile);
    adv::SharedWorld world;
    auto& traffic=world.traffic;
    auto& front=world.front;
    adv::Party party;
    std::optional<unsigned> booking;
    bool intro=true;
#ifdef SRF_NAVIGATION_TEST
    // Park the private navigation fixture at the event so it can exercise the real input path.
    if(private_test_desktop()){
        intro=!std::getenv("SRF_TEST_ISLAND_RACE_BAY") && !std::getenv("SRF_TEST_ISLAND_ARENA") &&
              !std::getenv("SRF_TEST_ISLAND_VENDOR") && !std::getenv("SRF_TEST_ISLAND_HOUSE");
        if(const char* house=std::getenv("SRF_TEST_ISLAND_HOUSE"))
            drive.spawn(adv::homes.at(std::stoul(house)).at(0,1080),32768);
    }
    if(private_test_desktop() && std::getenv("SRF_TEST_ISLAND_RACE_BAY"))drive.spawn(island.circuits[0].parking(),32768);
    if(private_test_desktop() && std::getenv("SRF_TEST_ISLAND_ARENA"))drive.spawn(island.arenas[0].entry,16384);
    if(private_test_desktop())if(const char* vendor=std::getenv("SRF_TEST_ISLAND_VENDOR"))
        drive.spawn(adv::vendors.at(std::stoul(vendor)).bay+adv::Point{-1220,0},49152);
    if(private_test_desktop())if(const char* seat=std::getenv("SRF_TEST_ISLAND_DISPATCH")){
        intro=false;
        const adv::Dispatch job(island,adv::Job::tow,0);
        drive.spawn(job.pickup+adv::Point{0,*seat=='1'?0.:-2140.},0);
        if(!drive.switch_to(adv::helicopter))throw std::runtime_error("Missing dispatch fixture vehicle");
    }
#endif
    BootWindowInput keys;
    GameScreen screen(host,intro?L"Stunt Race FX - Adventure Trax":L"Stunt Race FX - Adventure Trax - Stunt Island",stunt_window_proc,&keys);
    IslandPause pause_menu;
    IslandCourseView view(rom,drive);
    view.select(*host.presenter,nullptr);
    controls.race=controls.world=true;
    std::unique_ptr<srf::Gamepad> pad;
    std::unique_ptr<srf::AudioDevice> audio;
    try{pad=std::make_unique<srf::Gamepad>(bindings);}catch(const std::exception& e){std::cerr<<e.what()<<'\n';}
    try{audio=std::make_unique<srf::AudioDevice>(srf::extract_easy_ride_audio(rom));audio->play_music();}
    catch(const std::exception& e){std::cerr<<e.what()<<'\n';}
    std::optional<IslandScenery> scenery;
    if(intro){
        auto& renderer=*host.presenter;
        scenery.emplace(island,drive.origin(),renderer.trace_course(),0.,renderer.coastal_trees());
        scenery->install(renderer,false,&drive);
        if(!leave_home(host,rom,s,drive,view,*scenery,keys,pad.get(),path))return;
        if(s.profile.home)s.notice=std::string("Home  ")+adv::homes[s.profile.home].name;
    }
    bool in_garage=false;
    auto motor_tuning=srf::extract_race_audio_tuning(rom.bytes(),drive.vehicle().body.word(0x66));
    srf::RaceAudioState motor{};
    IslandBoard board;
    board.party=&party;
    srf::DriftInput drift;
    unsigned held_before=0xffff,tick=0,job_index=0;
    auto& dest=s.waypoint;
    std::array<adv::TrackPose,3> previous_rivals{};
    std::array<RemoteDriver,adv::Party::slots> remote{};
    std::array<RemoteDriver,3> remote_rivals{};
    bool map=false,local_map=false,paused=false,silent=false;
    double briefing=0.,approach=0.;
    unsigned go_ticks=0;
    using Clock=std::chrono::steady_clock;
    auto last=Clock::now();
    double pending=0;
    srf::Vehicle before=drive.vehicle();
    std::optional<adv::Craft> prior_craft;
    struct Chunk {
        const adv::Circuit* venue;
        IslandScenery mesh;
        std::optional<srf::World> world;
    };
    const auto prepare=[&rom,&island](const adv::Circuit* venue,adv::Point origin,bool trace,bool coastal){
        Chunk next{venue,IslandScenery(island,origin,trace && !venue,venue?venue->datum:0.,coastal),{}};
        if(venue)next.world=adv::circuit_world(rom,venue->index);
        return next;
    };
    std::future<Chunk> incoming;
    std::optional<Chunk> ready;
    std::span<const GpuVertex> actors;
    unsigned scenery_tick=~0u;
    std::size_t actor_count=0;
    std::string last_notice=s.notice;
    unsigned notice_until=0;
    while(!game_closing && !keys.quit) {
        const bool previous_map=map;
        const bool was_paused=paused;
        unsigned arrow_taps=0;
        bool map_pressed=false,pause_pressed=false,enter_pressed=false;
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT)game_closing=true;
            TranslateMessage(&msg);DispatchMessageW(&msg);
            // A whole tap can arrive while a map or terrain frame is being built.
            if(msg.hwnd==host.window && msg.message==WM_KEYDOWN && !(msg.lParam&(1L<<30))){
                if(msg.wParam=='M' && keys.key('M'))map_pressed=true;
                if(msg.wParam=='P' && keys.key('P'))pause_pressed=true;
                if(paused && msg.wParam>=VK_LEFT && msg.wParam<=VK_DOWN)arrow_taps|=keys.held()&0x0f00;
                if(msg.wParam==VK_RETURN && keys.key(VK_RETURN) && !(held_before&0x1000))enter_pressed=true;
            }
        }
        if(game_closing || keys.quit)break;
        const bool focused=game_focused(host.window);
        const unsigned menu_pad=pad?pad->poll_frontend(focused):0;
        const auto held=keys.held()|menu_pad|(keys.key('G')?0x10000:0);
        const auto edges=focused?(held&~held_before):0;held_before=held;
        const auto keyboard=focused?driving_keys([&](int k){return keys.key(k);}):0;
        const auto input=srf::combine_player_input(keyboard,pad?pad->poll(focused,race_camera.look):srf::GamepadInput{});
        if(party.online()){
            const auto count=party.size();
            auto self=s.snapshot(drive);
            if(paused || !focused || map)self.speed=0;
            const auto command=party.update(self,&world,s.race_frame());
            if(!party.online()){if(s.dispatch)s.cancel();traffic={};s.notice="LAN party disconnected";}
            else if(count!=party.size())s.notice="LAN party   "+std::to_string(party.size())+"/4";
            if(party.seat())drive.sync_bridge(unsigned(party.drivers[0].bridge));
            if(command){
                paused=map=false;held_before=0xffff;
                if(!command->destination){
                    s.cancel();booking.reset();briefing=0;go_ticks=0;scenery_tick=~0u;
                }else if(command->destination>=adv::Party::first_job){
                    s.start_job(command->destination,drive,party);
                }else if(!s.race && !s.active && !s.dispatch){
                    booking=command->destination;
                    briefing=std::max(.001,2.-command->age_ms*.001);
                    host.presenter->clear_bonus_overlay();
                }
            }
            s.peers(party);
            // A paused or map-reading guest still receives the host's handoff or payout.
            if(party.seat() && s.advance_job(drive,party))s.profile.save(path);
        }
        const bool finishing=s.pursuit_finished() || (s.race && s.race->finished) || (s.sprint && s.sprint->finished);
        const bool recovering=drive.rescue().has_value();
        const bool tabs=paused && !map && pause_menu.page==IslandPause::events;
        if(focused && !finishing && !briefing && (map_pressed || (!tabs && (edges&0x0020))))map=!map;
        const bool pause_back=paused && !map && keys.escape;
        if(pause_back)keys.escape=false;
        // West is the default driving boost. It acts as Back only on a modal page.
        if(keys.escape || (map && (edges&0x4080))){
            keys.escape=false;
            if(finishing){paused=false;continue;}
            if(map)map=false;
            else if(briefing>0){
                if(party.leader())party.start(0);
                booking.reset();briefing=0;
            }
            else if(s.race || s.active || s.dispatch){
                if(game_result(host,{L"Adventure Trax",L"Leave this event?",L"Return to free drive without a reward.",L"Leave event",L"Keep racing"})){
                    if(party.leader())party.start(0);
                    s.cancel();paused=false;go_ticks=0;scenery_tick=~0u;
                }
            }
            else if(game_result(host,{L"Adventure Trax",L"Leave Stunt Island?",L"Your purchases, discoveries and records are saved.",L"Leave island",L"Keep driving"}))break;
            keys.reset_keyboard();held_before=0xffff;last=Clock::now();
        }
        if(!focused && !game_xr){if(audio && !silent){audio->pause(true);silent=true;}last=Clock::now();Sleep(12);continue;}
        if(map && (edges&0x0c00))local_map=(edges&0x0800)!=0;
        if(map && (edges&0x2000)){
            dest=dest==adv::garage?dealer_destination:dest>=dealer_destination && dest+1<home_destination?dest+1:adv::garage;
        }
        if(map && (edges&0x10040))
            dest=dest>=home_destination && dest+1<destination_count?dest+1:home_destination;
        if(map && edges&0x0300){
            constexpr unsigned destinations=destination_count;
            const unsigned delta=edges&0x0100?1:destinations-1;
            if(dest==adv::no_destination)dest=delta==1?destinations-1:0;
            do{dest=(dest+delta)%destinations;}while(dest>adv::last_event_site && dest<adv::harbor_view && !(s.profile.discovered&(1<<dest)));
        }
        if(!briefing && !finishing && !map && focused && (input.pause || pause_pressed))paused=!paused;
        if(input.disconnected){
            if(briefing && party.leader())party.start(0);
            paused=true;briefing=0;booking.reset();
        }
        drift.sample(input.requested,focused && !map && !paused && !s.countdown());
        if(audio && paused && !was_paused)audio->update({},false,false,false,pause_menu.music_on);
        if(audio && silent!=(map || !focused)){silent=map || !focused;audio->pause(silent);}
        const bool free_drive=!s.race && !s.active && !s.dispatch;
        if(!was_paused && paused)pause_menu.open(s.profile);
        const unsigned menu_edge=edges|arrow_taps|(enter_pressed?0x1000u:0u)|(pause_classic?0x40u:0u)|(pause_back?0x80u:0u);
        pause_classic=false;pause_arrow=0;
        const auto menu=focused && paused && was_paused && !map && !previous_map?
            pause_menu.update(host,menu_edge,free_drive,recovering || s.dispatch,rom,audio.get()):IslandPause::none;
        if(menu==IslandPause::atlas)map=true;
        if(menu==IslandPause::route){
            const auto& entry=*pause_menu.selected();
            if(entry.flight() && entry.job()<adv::rescue_count)job_index=entry.job();
            if(entry.flight() && drive.craft() && drive.craft()->item==adv::job_vehicle(adv::Job(entry.job()))){
                if(!party.online() || party.leader())s.start_job(entry.destination,drive,party);
                else s.notice="Host starts missions";
            }else{
                dest=entry.goal();
                s.notice=entry.flight()?"Fly "+std::string(adv::offers[adv::job_vehicle(adv::Job(entry.job()))].name)+" from Vale Airport":"GPS route set";
            }
            paused=false;host.presenter->pause_panel.clear();held_before=0xffff;continue;
        }
        if(menu==IslandPause::resume || menu==IslandPause::leave || menu==IslandPause::reset){
            if(menu==IslandPause::reset){
                s.reset(drive);before=drive.vehicle();prior_craft.reset();pending=0;scenery_tick=~0u;
            }
            paused=false;keys.escape=menu==IslandPause::leave;
            host.presenter->pause_panel.clear();held_before=0xffff;continue;
        }
        if(menu==IslandPause::party){
            if(party.online()){
                const auto label=party.leader()?L"End party":L"Leave party";
                if(game_result(host,{L"LAN party",label,L"Return to solo free drive.",label,L"Stay"})){
                    if(s.dispatch)s.cancel();
                    party.leave();traffic={};s.notice="Solo drive";
                }
            }else{
                bool hosting=true;
                const auto select=[&](unsigned edge,srf::GameResultPage& page){
                    if(edge&0x0f00)hosting=!hosting;
                    page.subtitle=hosting?L"<  Host  >":L"<  Join  >";
                    page.details=hosting?L"Up to four drivers on your LAN.\r\nPark at an event to start for all.":
                                         L"Find a host on your LAN.\r\nThe host starts events for all.";
                    page.action=hosting?L"Host party":L"Join party";
                };
                if(game_result(host,{L"LAN party",L"",L"",L"",L""},select)){
                    bool local=false;
#ifdef SRF_NAVIGATION_TEST
                    local=private_test_desktop() && std::getenv("SRF_TEST_ISLAND_PARTY_LOCAL");
#endif
                    s.notice=party.open(hosting,local)?(hosting?"Hosting LAN party":"Searching LAN..."):"LAN party unavailable";
                }
            }
            paused=false;keys.reset_keyboard();held_before=0xffff;last=Clock::now();pending=0;
            continue;
        }
        if(menu==IslandPause::style){
            // A pending chunk may contain shadows or foliage for the old look.
            incoming={};ready.reset();scenery.reset();actors={};
            view.bind(*host.presenter);
        }
        auto& renderer=*host.presenter;
        board.quality(renderer.modern_ui());
        if(paused && !map && (!was_paused || previous_map || menu_edge || menu==IslandPause::style))
            pause_menu.draw(host,s,drive,party);
        if((was_paused && !paused) || map)renderer.pause_panel.clear();
        const auto now=Clock::now();
        const double dt=std::min(.2,std::chrono::duration<double>(now-last).count());last=now;
        std::array<adv::TrackPose,adv::Party::slots> peers{};
        const auto seconds=std::chrono::duration<double>(now.time_since_epoch()).count();
        for(unsigned i=0;i<peers.size();++i){
            if(!party.drivers[i].level)remote[i].last={};
            else if(i!=party.seat())peers[i]=remote[i].update(party.drivers[i],seconds);
        }
        if(map){
            renderer.render_course_map(board.map(s,drive,dest,local_map));
            if(!previous_map)SetWindowTextW(host.window,L"Stunt Race FX - Adventure Trax - Island map");
            continue;
        }
        if(previous_map)SetWindowTextW(host.window,L"Stunt Race FX - Adventure Trax - Stunt Island");
        const auto site=drive.craft()?std::nullopt:island.nearest_site(drive.position(),1450);
        const auto bay=drive.craft()?std::nullopt:island.parking_at(drive.position());
        const auto arena=drive.craft()?std::nullopt:island.arena_at(drive.position());
        const auto shop=free_drive && !drive.craft()?adv::vendor_at(drive.position()):nullptr;
        const bool enter=focused && (enter_pressed || ((edges&0x1000) && keys.key(VK_RETURN)));
        const bool interact=(edges&0x0010) || enter;
        const bool event_button=interact || (edges&menu_pad&0x8000);
        std::optional<unsigned> event_ready;
        const bool can_start=!party.online() || party.leader();
        const auto ride=drive.craft()?drive.craft()->item:unsigned(adv::coupe);
        if(free_drive && can_start && !paused && !briefing && (ride==adv::helicopter || ride==adv::solar_tern)){
            if(ride==adv::helicopter && ((edges&menu_pad&0x0800) || ((edges&0x2000) && keys.key(VK_TAB))))
                job_index=(job_index+1)%adv::rescue_count;
            const auto job=ride==adv::solar_tern?unsigned(adv::Job::invasion):job_index;
            if(enter || (edges&menu_pad&0x0400))s.start_job(adv::Party::first_job+job,drive,party);
        }
        if(free_drive && can_start && !drive.craft() && !recovering && drive.stopped()){
            if(bay && s.profile.level()>=island.circuits[*bay].required_level())event_ready=adv::site_count+*bay;
            else if(arena)event_ready=arena_destination+*arena;
            else if(site && *site>=adv::ferry && *site<=adv::last_event_site &&
                    s.profile.unlocked(adv::Event(*site-adv::ferry)))event_ready=*site;
        }
        if(event_ready && !paused && event_button && !briefing){
            if(party.leader() && !party.start(*event_ready))s.notice="Party busy or locked";
            else{
                renderer.clear_bonus_overlay();
                booking=event_ready;briefing=2.;
            }
        }
        const bool launching=briefing>0;
        if(launching && focused)briefing=std::max(0.,briefing-dt);
        if(briefing>0){
            board.event_hud(renderer,s,booking,briefing,tick,0);
            renderer.render();
            continue;
        }
        const auto house=free_drive && !drive.craft()?adv::home_at(drive.position()):std::nullopt;
        if(!house)in_garage=false;
        if(!launching && !paused && !recovering && focused && house && (!in_garage || interact)){
            in_garage=true;
            if(audio)audio->pause(true);
            if(visit_home(host,s.profile,*house,path))s.notice=std::string("Saved at ")+adv::homes[*house].name;
            if(audio)audio->pause(false);
            keys.reset_keyboard();held_before=0xffff;last=Clock::now();pending=0;scenery_tick=~0u;
            continue;
        }
        const bool wheel=menu==IslandPause::wheel;
        if(!launching && !recovering && (wheel || (!paused && shop && interact && s.profile.level()>=shop->level()))){
            if(audio)audio->pause(true);
            const auto choice=board.choose(host,s.profile,drive,pad.get(),wheel?nullptr:shop,path);
            if(wheel && !choice)pause_menu.draw(host,s,drive,party);
            if(choice){
                const auto item=*choice;
                const auto previous=s.profile;
                const bool bought=!wheel && !s.profile.owns(item) && s.profile.purchase(item);
                if(bought && item==adv::boost_kit){
                    drive.spawn(shop->bay,shop==adv::vendors.data()?adv::garage_heading:0);
                }else if(item!=adv::endurance)drive.switch_to(item);
                if(previous!=s.profile)s.profile.save(path);
                if(bought)s.notice=std::string(adv::offers[item].name)+"  -"+std::to_string(adv::offers[item].price)+" Bux";
                else s.notice=adv::offers[item].name;
                paused=false;before=drive.vehicle();prior_craft.reset();scenery_tick=~0u;
                motor={};motor_tuning=srf::extract_race_audio_tuning(rom.bytes(),before.body.word(0x66));
                if(scenery && adv::distance(drive.position(),scenery->center())>32000)scenery.reset();
                if(audio && drive.craft())audio->update({},false,false,false,pause_menu.music_on);
            }
            silent=false;
            if(audio)audio->pause(silent);
            keys.reset_keyboard();held_before=0xffff;last=Clock::now();pending=0;
            continue;
        }
        if(launching){
            renderer.pause_panel.clear();
            held_before=0xffff;pending=0;
        }
        const auto destination=booking.value_or(0);
        booking.reset();
        if(launching && destination>=adv::site_count && destination<arena_destination){
            const auto id=destination-adv::site_count;
            if(party.online()?s.grid_party(id,drive,&party):s.enter_circuit(id,drive)){
                s.peers(party);
                before=drive.vehicle();prior_craft.reset();pending=0;scenery_tick=~0u;
                if(view.course()!=&island.circuits[id])scenery.reset();
            }
        }else if(!paused && !recovering && bay && free_drive && can_start && interact && !event_ready){
            s.enter_circuit(*bay,drive);
        }else if(launching && destination>=arena_destination){
            const auto id=destination-arena_destination;
            if(!can_start)drive.spawn(island.arenas[id].entry,16384);
            if(audio)audio->pause(true);
            srf::GameSessionChoice choice;
            choice.car=static_cast<srf::PlayerCar>(s.profile.selected);
            choice.select_stunt_course(srf::playable_stunt_courses[id]);
            const auto file=stunt_scores_path(directory,choice.stunt_course);
            auto scores=srf::load_stunt_scores(file,choice.stunt_course);
            renderer.end_island_weather();
            const auto exit=play_stunt_course(rom,choice,directory,scores,host.window,keys,host,pad.get(),{});
            if(exit==StuntExit::quit)break;
            SetWindowTextW(host.window,L"Stunt Race FX - Adventure Trax - Stunt Island");
            incoming={};ready.reset();actors={};
            view.select(*host.presenter,nullptr);scenery.reset();before=drive.vehicle();pending=0;
            keys.escape=false;keys.suppress_held();held_before=0xffff;last=Clock::now();
            if(audio)audio->pause(false);
            continue;
        }else if(launching && destination>=adv::ferry && destination<=adv::last_event_site){
            if(s.start(adv::Event(destination-adv::ferry),party.online()?&party:nullptr)){
                if(party.online() || s.sprint || s.pursuit){
                    s.reset(drive);before=drive.vehicle();prior_craft.reset();scenery.reset();
                }else s.restart_ticks=3*adv::hz;
            }
        }
        if(focused && !paused && !finishing && !recovering && !s.dispatch && (input.restart || keys.key('R'))){
            s.reset(drive);before=drive.vehicle();prior_craft.reset();pending=0;
            scenery_tick=~0u;keys.blocked['R']=true;
        }
        if(focused && !paused){
            pending+=dt*adv::hz;
            if(!drive.craft())cycle_race_camera(input.cycle_camera);
            if(race_camera.look)race_camera.rotate(float(input.look_x*dt*2.3),float(input.look_y*dt*1.7));
            if(input.recenter)controls.recenter=true;
            while(pending>=1){
                pending-=1;++tick;
                if(s.race || s.sprint)for(unsigned i=0;i<previous_rivals.size();++i)
                    previous_rivals[i]=s.race?s.race->opponent(island,i):s.sprint_opponent(i);
                prior_craft=drive.craft();before=drive.vehicle();const auto origin=drive.origin();
                const auto previous=drive.position();
                if(!party.seat()){
                    std::array<adv::Point,adv::Party::slots> drivers{};
                    unsigned count=0;
                    if(!s.race && !s.active){
                        if(party.leader() || !drive.craft())drivers[count++]=previous;
                        if(party.leader())for(unsigned i=1;i<drivers.size();++i){
                            const auto& guest=party.drivers[i];
                            if(guest.level && !guest.event)drivers[count++]=guest.pose().p;
                        }
                    }
                    traffic.step_near(island,std::span(drivers).first(count),drive.bridge_clock());
                    front.advance(++world.tick,previous,drive.heading());
                }
                if(!s.active && !s.race && front.rain>0)
                    drive.gust(front.wind(previous));
                const auto left=s.countdown();
                if(go_ticks)--go_ticks;
                // Roll through the flag, easing off the brakes before reverse engages.
                const bool rollout=s.pursuit_finished() || (s.race && s.race->finished);
                const bool towing=drive.rescue().has_value();
                const auto requested=rollout?(std::int16_t(before.body.word(0x4a))>32?0x40:0):
                    left?input.requested:drift.consume(input.requested);
                if(!left)drive.step(requested,rollout?std::nullopt:input.steering_q15,s.race?&island.circuits[s.race->id]:nullptr,
                    scenery?&scenery->contacts():nullptr,s.race || s.active?std::span<const adv::Motorist>{}:traffic.cars());
                if(prior_craft && !drive.craft())scenery.reset();
                if(towing || drive.rescue()){
                    before=drive.vehicle();scenery_tick=~0u;
                    if(audio && !towing)audio->update({},false,false,false,pause_menu.music_on);
                    if(!drive.rescue()){
                        drive.recovered=false;
                        if(s.race)s.race->countdown=3*adv::hz;
                        else if(s.active)s.restart_ticks=3*adv::hz;
                        else s.notice="Back on the road";
                    }
                    continue;
                }
                if(!drive.craft())view.advance(drive,tick,s.race?s.race->lap(island.circuits[s.race->id]):0);
                if(drive.recovered && !rollout){
                    s.reset(drive);before=drive.vehicle();scenery_tick=~0u;
                    continue;
                }
                const bool collected=s.collect(drive,previous);
                const bool changed_profile=s.tick(drive.position(),&drive) || collected;
                const bool paid=!party.seat() && s.advance_job(drive,party);
                if(s.advance_race(drive,previous) || changed_profile || paid)s.profile.save(path);
                if(!left)s.draft(drive,&party);
                if(rollout && !s.race && !s.pursuit){before=drive.vehicle();scenery_tick=~0u;notice_until=tick+3*adv::hz;}
                if(left && !s.countdown())go_ticks=adv::hz*2/3;
                if(adv::distance(origin,drive.origin())>0)before=drive.vehicle();
                if(audio && !drive.craft()){
                    auto cues=srf::update_race_audio(motor,motor_tuning,drive.vehicle(),{false,bool(requested&0x10)});
                    if(left){
                        const unsigned stage=6-(left+adv::hz-1)/adv::hz;
                        if(left%adv::hz==0)srf::append_countdown_audio(stage-1,stage,cues);
                        if(!s.countdown())srf::append_countdown_audio(5,6,cues);
                    }
                    audio->update(cues,requested&0x10,requested&0x400,true,pause_menu.music_on);
                }
            }
        }
        const auto& car=drive.vehicle();
        const auto facing=std::uint8_t(car.body.word(0x24)>>8);
        auto pose=vehicle_pose(rom,before,car,true,float(pending),facing,!game_xr || !race_camera.mounted());
        auto craft=drive.craft();
        if(craft){
            if(prior_craft && prior_craft->item==craft->item){
                craft->p=prior_craft->p+(craft->p-prior_craft->p)*pending;
                craft->height=std::lerp(prior_craft->height,craft->height,pending);
                craft->yaw=std::lerp(prior_craft->yaw,craft->yaw,pending);
                craft->bank=std::lerp(prior_craft->bank,craft->bank,pending);
                craft->pitch=std::lerp(prior_craft->pitch,craft->pitch,pending);
            }
            const auto at=craft->p-drive.origin();
            pose.position={float(at.x),float(craft->height),float(at.z)};
            pose.heading=float(-craft->yaw);
        }
        std::vector<RenderVehicle> poses{pose};
        if(!s.race && adv::distance(drive.position(),island.sites[adv::garage])<19000)
            for(unsigned i=0;i<3;++i)if(i!=unsigned(s.profile.selected) && (s.profile.owned&(1<<i))){
                const auto v=drive.parked(i,island.sites[adv::garage]+adv::Point{-4150.+i*400,1220});
                poses.push_back(vehicle_pose(rom,v,v,false,1,facing));
            }
        bool changed=false;
        const auto position=drive.position();
        const auto* venue=s.race?&island.circuits[s.race->id]:island.venue_at(position,52000.);
        if(!venue && view.course() && view.course()->clearance(position)<60000.)venue=view.course();
        const auto origin=venue?venue->origin:drive.origin();
        if(incoming.valid() && incoming.wait_for(std::chrono::seconds(0))==std::future_status::ready)
            ready.emplace(incoming.get());
        const auto install=[&](Chunk chunk){
            if(view.course()!=chunk.venue){
                if(scenery)renderer.fade_island_sky();
                view.select(renderer,chunk.venue,std::move(chunk.world));
            }
            scenery.emplace(std::move(chunk.mesh));
            scenery->install(renderer,chunk.venue!=nullptr,&drive);changed=true;
        };
        if(!scenery || view.course()!=venue || !scenery->at_origin(origin)){
            const bool overlaps=ready && scenery && !venue &&
                adv::distance(ready->mesh.center(),position)<std::min(36000.,adv::distance(scenery->center(),position));
            if(ready && ready->venue==venue && (ready->mesh.at_origin(origin) || overlaps)){
                install(std::move(*ready));ready.reset();
            }else if(!scenery || s.race){
                install(prepare(venue,origin,renderer.trace_course(),renderer.coastal_trees()));
            }else if(!incoming.valid()){
                incoming=std::async(std::launch::async,prepare,venue,origin,renderer.trace_course(),renderer.coastal_trees());
            }
        }else if(!venue && !incoming.valid()){
            // Decode ahead of the visible boundary. Keep rendering the current
            // coordinate frame until both the course and its regional ground are ready.
            const auto* ahead=island.venue_at(position,71000.);
            if(ahead && (!ready || ready->venue!=ahead))
                incoming=std::async(std::launch::async,prepare,ahead,ahead->origin,false,renderer.coastal_trees());
        }
        for(auto& vehicle:poses)scenery->localize(vehicle,drive.origin());
        const auto back_in_free_roam=[&](const adv::DriverState& peer){
            return s.race && !peer.event && peer.finished==int(adv::site_count+s.race->id);
        };
        if(s.race || s.sprint)for(unsigned i=0;i<3;++i){
            const auto& guest=s.race?s.race->guests[i]:s.sprint->guests[i];
            if(back_in_free_roam(guest))continue;
            auto at=s.race?s.race->opponent(island,i):s.sprint_opponent(i);
            if(guest.level){
                const auto seat=i+1==(s.race?s.race->seat:s.sprint->seat)?0:i+1;
                if(guest.event && guest.event==party.drivers[seat].event)at=peers[seat];
            }else if(s.race?s.race->remote:s.sprint->remote){
                adv::DriverState sample{};
                sample.level=1;sample.event=party.field.event;
                sample.x=int(at.p.x);sample.z=int(at.p.z);sample.y=int(at.y);sample.yaw=at.yaw;
                at=remote_rivals[i].update(sample,seconds);
            }else if((s.race?s.race->ticks:s.elapsed) && adv::distance(previous_rivals[i].p,at.p)<2400){
                at=blend_driver(previous_rivals[i],at,pending);
            }
            if(adv::distance(at.p,position)>48000.)continue;
            const auto v=drive.rival(guest.level?unsigned(guest.model):i,at);
            auto rival=vehicle_pose(rom,v,v,false,1,facing);
            scenery->localize(rival,at.p);poses.push_back(std::move(rival));
        }
        if(scenery->trees_changed(drive))scenery->install(renderer,view.course()!=nullptr,&drive);
        if(changed || tick!=scenery_tick){
            actors=scenery->actors(s,drive.bridge_position(),world.tick,&drive,&front,host.look==RaceLook::remastered);
            actor_count=actors.size();scenery_tick=tick;
        }
        renderer.island_weather(front,float(world.tick+pending),party.online(),island.biome_weights(position));
        if(s.pursuit)actors=scenery->with_showdown(actor_count,s,pending);
        else if(craft)actors=scenery->with_craft(actor_count,*craft,tick);
        else actors=scenery->with_traffic(actor_count,s.race || s.active?std::span<const adv::Motorist>{}:traffic.cars(),
                                          party.seat()?party.traffic_alpha():pending,position);
        const bool piloting=craft && craft->item==adv::helicopter;
        const auto close=piloting && s.dispatch?std::clamp((8000.-adv::distance(position,s.dispatch->goal()))/5000.,0.,1.):0.;
        approach=piloting?std::lerp(approach,close,1.-std::exp(-dt*5.)):0.;
        const float heli_pitch=float(-.48-.47*approach),heli_range=float(2950+360*approach),aim_down=float(300+280*approach);
        if(!s.sprint && party.online())for(unsigned i=0;i<adv::Party::slots;++i){
            const auto& d=party.drivers[i];
            if(s.race && !back_in_free_roam(d))continue;
            const auto at=peers[i];
            if(i==party.seat() || !d.level || adv::distance(at.p,position)>48000.)continue;
            if(piloting && d.model==adv::helicopter){
                // Another pilot hovering behind us can put the chase camera inside their cockpit.
                const auto eye=craft->p-adv::Point{std::sin(craft->yaw),std::cos(craft->yaw)}*(heli_range*std::cos(heli_pitch));
                const double eye_y=craft->height+aim_down+heli_range*std::sin(heli_pitch);
                if(adv::distance(eye,at.p)<780 && std::abs(eye_y-at.y)<650)continue;
            }
            if(d.model<3){
                const auto v=drive.rival(unsigned(d.model),at);
                auto other=vehicle_pose(rom,v,v,false,1,facing);
                scenery->localize(other,at.p);poses.push_back(std::move(other));
            }else{
                adv::Craft visitor{};
                visitor.item=unsigned(d.model);visitor.p=at.p;visitor.height=at.y;
                visitor.yaw=-at.yaw*6.28318530718/65536.;
                actors=scenery->with_craft(actors.size(),visitor,tick);
            }
        }
        auto cars=std::span(poses).subspan(craft?1:0);
        if(s.dispatch && craft)actors=scenery->with_dispatch(actors.size(),*s.dispatch,*craft,party,world.tick+pending);
        if(drive.rescue())actors=scenery->with_rescue(actors.size(),*drive.rescue(),pending,cars.front());
        scenery->seat(cars.subspan(drive.rescue()?1:0));
        view.draw(renderer,cars,drive,actors,bool(s.race));
        if(craft){
            const auto target=renderer.normalize_world(poses.front().position);
            controls.target_x=target[0];controls.target_y=target[1];controls.target_z=target[2];
            controls.yaw=pose.heading;controls.pitch=craft->flying()?-.28f:-.21f;
            controls.distance=renderer.normalized_distance(craft->flying()?5400.f:830.f);
            if(s.dispatch && s.dispatch->invasion)controls.pitch=-.17f;
            if(piloting){
                controls.pitch=heli_pitch;
                controls.distance=renderer.normalized_distance(heli_range);
                controls.target_y-=renderer.normalized_distance(aim_down);
            }
            controls.zoom=1.85f;
        }else{
            if(game_xr)headset_race_camera(renderer,poses.front(),pose.heading,view.camera_surface(),view.camera_course());
            else chase_camera(renderer,poses.front(),pose.heading,view.camera_surface(),view.camera_course());
            if(!game_xr && s.race && s.race->finished && (race_camera.view==RaceCamera::chase || race_camera.view==RaceCamera::far_chase)){
                const float arc=std::sin(float((s.race->finish_ticks+pending)*3.14159265/adv::CircuitRace::celebration));
                controls.yaw+=.48f*arc*arc;
                controls.distance*=1.f+.27f*arc*arc;
            }
            if(drive.rescue() && !game_xr)scenery->rescue_camera(renderer,poses.front());
            else if(!game_xr && s.pursuit_finished())scenery->showdown_camera(renderer,s,pending);
            else scenery->clear_chase(renderer,poses.front(),drive.bridge_position());
        }
        if(s.notice!=last_notice){last_notice=s.notice;notice_until=tick+4*adv::hz;}
        std::wstring action;
        if(paused)action=L"Paused";
        else if(drive.rescue())action=L"Helicopter rescue";
        else if(s.countdown())action=L"Start in "+std::to_wstring((s.countdown()+adv::hz-1)/adv::hz);
        else if(craft){
            action=island_text(adv::offers[craft->item].name)+L"  ";
            if(craft->item==adv::tern)action+=std::to_wstring((craft->remaining+adv::hz-1)/adv::hz)+L"s   ";
            action+=std::to_wstring(int(std::abs(craft->speed)*3.6))+L" km/h";
            if(craft->item==adv::helicopter || craft->item==adv::solar_tern){
                if(!s.dispatch && tick<notice_until && !s.notice.empty())action=island_text(s.notice);
                else action=std::to_wstring(int(std::round((adv::flight_ground(island,craft->p)-craft->height)/90.)))+
                    L" m up   "+std::to_wstring(int(std::abs(craft->speed)*3.6))+L" km/h";
            }
        }
        else if(s.race){
            const auto& race=*s.race;
            action=(race.finished?L"Finish   ":L"Race time   ")+island_time(race.ticks);
        }else if(s.pursuit){
            action=s.pursuit_finished()?island_text(s.notice):showdown_time(s.elapsed)+L" / "+showdown_time(adv::challenge(*s.active).duration);
        }else if(s.active)action=island_time(s.elapsed)+L"    "+std::to_wstring(s.gate+1)+L"/"+std::to_wstring(island.gates[*s.active].size());
        else if(tick<notice_until)action=island_text(s.notice);
        else if(s.unlock_ticks)action=island_text(s.unlock_notice);
        else if(house)action=L"Enter / RB  Garage";
        else if(shop){
            action=s.profile.level()<shop->level()?island_text(shop->name)+L"   Lv "+std::to_wstring(shop->level()):
                shop->type==adv::Dealer::mechanic?L"Enter / RB  Mechanic":shop->type==adv::Dealer::motors?L"Enter / RB  Cars":shop->type==adv::Dealer::docks?L"Enter / RB  Watercraft":L"Enter / RB  Aircraft";
        }
        else if(!can_start)action=party.seat()?L"LAN   Host starts events":L"Searching LAN...";
        else if(bay){
            if(dest!=adv::site_count+*bay)action=adv::circuit_title(*bay)+L"   ";
            action+=s.profile.level()<island.circuits[*bay].required_level()?L"Unlock Lv "+std::to_wstring(island.circuits[*bay].required_level()):
                drive.stopped()?L"Enter / A  Race":L"Stop in race bay";
        }
        else if(arena)action=arena_name(*arena)+(drive.stopped()?L"   Enter / A  Stunt Trax":L"   Stop at the arch");
        else if(site && *site>=adv::ferry && *site<=adv::last_event_site && !s.profile.unlocked(adv::Event(*site-adv::ferry)))action=island_text(s.profile.requirement(adv::Event(*site-adv::ferry)));
        else if(site && *site>=adv::ferry && *site<=adv::last_event_site)
            action=drive.stopped()?L"Enter / A  "+island_text(adv::event_names[*site-1]):L"Stop in event bay";
        else if(party.leader())action=L"LAN host   "+std::to_wstring(party.size())+L"/4";
        if(!paused && craft && (piloting || craft->item==adv::solar_tern))
            board.flight_hud(renderer,s,piloting?job_index:unsigned(adv::Job::invasion),can_start);
        else if(!paused)board.event_hud(renderer,s,s.race || s.active?std::nullopt:event_ready,0,tick,go_ticks,
                                       drive.drafting() && !craft && !finishing);
        if(paused)renderer.clear_bonus_overlay();
        else renderer.set_bonus_overlay(board.gps(s,drive,dest,action),15,1,0,{});
        renderer.render();
    }
    host.presenter->pause_panel.clear();
    host.presenter->end_island_weather();
    host.presenter->clear_bonus_overlay();
}
}
