// Heading-up navigation inset. Keep north-up atlas coordinates out of this
// projection so the route and the car use the same world-space steering angle.
private:
    std::array<uint32_t,208*128> inset{};
    unsigned gps_tick=~0u,gps_dest=~0u;
    std::wstring gps_action;
    adv::Point gps_position{};
public:
    std::span<const uint32_t> gps(const adv::Session& s,const adv::Drive& d,unsigned dest,const std::wstring& action){
        const auto p=d.position();
        if(gps_tick==d.ticks() && gps_dest==dest && action==gps_action && adv::distance(p,gps_position)<.1)return inset;
        gps_tick=d.ticks();gps_dest=dest;gps_action=action;gps_position=p;
        const auto& island=s.island;
        const auto& path=guidance.route(s,d,dest);
        const auto goal=island_goal(s,dest);
        const auto region=adv::region_names[island.district(p)];
        SIZE size{};GetTextExtentPoint32W(bitmap.dc,region,int(wcslen(region)),&size);
        const double yaw=d.heading();
        const adv::Point right{std::cos(yaw),std::sin(yaw)},forward{-right.z,right.x};
        const double unit=s.race?220.:std::clamp(guidance.length/98.,310.,2350.);
        const int cx=78,cy=s.race?57:74;
        const auto xy=[&](adv::Point at){
            const auto q=at-p;
            return POINT{cx+LONG(std::round((q.x*right.x+q.z*right.z)/unit)),
                         cy-LONG(std::round((q.x*forward.x+q.z*forward.z)/unit))};
        };
        constexpr auto ink=RGB(15,33,43),edge=RGB(19,44,42);
        bar(0,0,160,120,ink);
        const int saved=SaveDC(bitmap.dc);
        IntersectClipRect(bitmap.dc,2,4,158,87);
        GdiFlush();
        for(int y=4;y<87;++y){
            const auto start=p+forward*((cy-y)*unit);
            for(int x=2;x<158;++x){
                const auto at=start+right*((x-cx)*unit);
                const auto c=island.map_color(at);
                const bool river=at.x>adv::river_west && at.x<adv::river_east &&
                    std::abs(at.z-(adv::river_south+adv::river_north)*.5)<std::max(540.,unit*1.6);
                bitmap.pixels[y*256+x]=river?0x56acb7:c==0x223f51?0x39889a:c==0x30586a?0x519fa8:c+0x041300;
            }
        }
        // Anchor small conifer groups to the land as the camera pans and turns.
        const double spacing=unit>1100?46000.:15000.;
        const int radius=int(115*unit/spacing)+1;
        for(int i=-radius;i<=radius;++i)for(int j=-radius;j<=radius;++j){
            const auto x=std::floor(p.x/spacing)+i,z=std::floor(p.z/spacing)+j;
            const unsigned seed=unsigned(int(x))*73856093u^unsigned(int(z))*19349663u;
            const adv::Point at{(x+(seed%17)/24.)*spacing,(z+((seed>>8)%17)/24.)*spacing};
            const auto a=xy(at);
            if(a.x<6 || a.x>153 || a.y<7 || a.y>83 || island.water(at) || island.district(at)==adv::ember)continue;
            for(int k=0;k<1+int(seed%3);++k){
                const int u=a.x+k*6-3,v=a.y-(k==1?4:0);
                for(int t=0;t<6;++t)bar(u-t/2,v+t,t/2*2+1,1,RGB(31,70,55));
                bar(u,v+6,1,1,edge);
            }
        }
        std::vector<POINT> roads,route;
        const auto segment=[&](std::vector<POINT>& lines,adv::Point a,adv::Point b){
            const auto l=xy(a),r=xy(b);
            if((l.x==r.x && l.y==r.y) || std::max(l.x,r.x)<-4 || std::min(l.x,r.x)>164 ||
                std::max(l.y,r.y)<0 || std::min(l.y,r.y)>91)return;
            lines.push_back(l);lines.push_back(r);
        };
        double nearest=unit*8;
        const wchar_t* street=L"Off road";
        static constexpr const wchar_t* names[]{L"Quay Road",L"North Quay",L"Quarry Pass",L"Ridge Coast",L"East Coast",
            L"South Coast",L"Drawbridge",L"Quarry Cut",L"Logging Road",L"Highway",L"Parkway",L"Access Road",L"Circuit",L"Tunnel",L"Viaduct"};
        for(auto i:island.nearby(p,unit*112)){
            const auto& road=island.roads[i];
            const auto v=road.b-road.a,q=p-road.a;
            const double t=std::clamp((q.x*v.x+q.z*v.z)/std::max(1.,v.x*v.x+v.z*v.z),0.,1.);
            const double gap=adv::distance(p,road.a+v*t);
            if(gap<nearest){nearest=gap;street=names[road.road];}
            segment(s.race && int(s.race->id)==road.venue?route:roads,road.a,road.b);
        }
        for(std::size_t i=1;i<path.size();++i)segment(route,path[i-1],path[i]);
        const auto stroke=[&](const std::vector<POINT>& points,int size,COLORREF color){
            if(points.empty())return;
            auto pen=CreatePen(PS_SOLID,size,color);
            const auto old=SelectObject(bitmap.dc,pen);
            const std::vector<DWORD> pairs(points.size()/2,2);
            PolyPolyline(bitmap.dc,points.data(),pairs.data(),DWORD(pairs.size()));
            SelectObject(bitmap.dc,old);DeleteObject(pen);
        };
        stroke(roads,4,edge);stroke(roads,2,RGB(220,219,189));
        stroke(route,7,ink);stroke(route,4,gold);
        const auto symbol=[&](adv::Point at,const char* art,COLORREF color){
            auto [x,y]=xy(at);
            if(std::abs(x-cx)<12 && std::abs(y-cy)<12)return;
            int col=0,row=0;
            for(;*art;++art){
                if(*art=='/'){col=0;++row;continue;}
                if(*art!=' ')bar(x+col-6,y+row-5,1,1,*art=='#'?ink:color);
                ++col;
            }
        };
        if(s.race){
            // Follow the same poses as the 3D rivals. Keep the field visible at
            // the edge and separate tightly bunched cars on the starting grid.
            constexpr COLORREF colors[]{RGB(255,94,96),RGB(89,201,255),RGB(215,138,255)};
            std::array<POINT,3> pins{};
            for(unsigned i=0;i<pins.size();++i){
                const auto q=xy(s.race->opponent(island,i).p);
                const int top=q.x<size.cx+21?21:9;
                const auto pin=[&](int x,int y){return POINT{std::clamp(x,7,152),std::clamp(y,top,82)};};
                const auto clear=[&](POINT a){
                    if(std::abs(a.x-cx)<12 && std::abs(a.y-cy)<12)return false;
                    for(unsigned j=0;j<i;++j)
                        if(std::abs(a.x-pins[j].x)<9 && std::abs(a.y-pins[j].y)<9)return false;
                    return true;
                };
                auto at=pin(q.x,q.y);
                for(int radius=4;!clear(at) && radius<=32;radius+=4){
                    for(int side:{-1,1}){
                        auto next=pin(at.x+side*radius,at.y);
                        if(!clear(next))next=pin(at.x,at.y+side*radius);
                        if(clear(next)){at=next;break;}
                    }
                }
                pins[i]=at;
                for(int y=-4;y<=4;++y){
                    const int w=std::min(4,6-std::abs(y));
                    bar(at.x-w,at.y+y,w*2+1,1,ink);
                    if(std::abs(y)<4)bar(at.x-w+1,at.y+y,w*2-1,1,colors[i]);
                }
                bar(at.x-1,at.y-1,3,3,cream);
            }
        }else{
            for(unsigned i=0;i<adv::homes.size();++i){
                if(i<4 && unit>520 && i!=s.profile.home && dest!=home_destination+i)continue;
                const auto q=xy(adv::homes[i].bay());
                if(std::abs(q.x-cx)>6 || std::abs(q.y-cy)>6)
                    home_pin(q.x,q.y,i==s.profile.home?mint:s.profile.has_home(i)?cream:gold);
            }
            for(const auto& shop:adv::vendors){
                const auto q=xy(shop.bay);
                if(std::abs(q.x-cx)>9 || std::abs(q.y-cy)>9)dealer_pin(shop,q.x,q.y,s.profile.level());
            }
            symbol({0,(adv::river_south+adv::river_north)*.5}," ###########/ #.........#/ ###########/  #.#.#.#.#/  #.#.#.#.#/  #.#.#.#.#/  #.#.#.#.#/ ###########/ #.........#/ ###########",cream);
            for(const auto& c:island.circuits)if(s.profile.level()>=c.required_level())
                symbol(c.parking(),"    #####/   #..#..#/   #..#..#/   ###.##/   #..#..#/   #..#..#/    #####",cream);
            if(!s.active)for(unsigned i=0;i<adv::pickups.size();++i){
                const auto& item=adv::pickups[i];
                if(s.profile.collected(i) || adv::distance(item.p,p)>item.range())continue;
                const auto q=xy(item.p);
                find_pin(q.x,q.y,item.kind);
            }
            // Pin an offscreen flag where the route first exits the inset.
            auto flag=xy(goal);
            const auto top=[&](int x){return x<size.cx+20?32:20;};
            const auto inside=[&](POINT q){return q.x>=9 && q.x<=143 && q.y>=top(q.x) && q.y<=83;};
            if(!inside(flag))for(std::size_t i=1;i<path.size();++i){
                const auto q=xy(path[i]);
                if(!inside(q)){flag=q;break;}
            }
            const int x=std::clamp(int(flag.x),9,143),y=std::clamp(int(flag.y),top(x),83);
            if(std::abs(x-cx)>9 || std::abs(y-cy)>10){
                bar(x-2,y-15,4,16,ink);bar(x-1,y-14,2,14,cream);bar(x+1,y-14,13,10,ink);
                for(int j=0;j<3;++j)for(int i=0;i<4;++i)if(!((i+j)%2))bar(x+1+i*3,y-13+j*3,3,3,cream);
            }
        }
        if(!s.race)party_pins(xy);
        for(int outline:{2,0})for(int y=-7;y<=6;++y){
            const int w=(y+7)/2;
            bar(cx-w-outline,cy+y-outline,1+2*(w+outline),1+2*outline,outline?ink:mint);
        }
        for(int i=0;i<3;++i)bar(cx-i*2,cy+4+i,1+i*4,1,ink);
        RestoreDC(bitmap.dc,saved);
        bar(4,1,152,2,mint);bar(4,88,152,1,mint);
        if(d.craft() && d.craft()->item==adv::tern){
            const auto left=d.craft()->remaining;
            bar(4,86,152,3,ink);
            bar(4,86,int(152*left/(adv::hz*adv::flight_seconds[s.profile.tank])),3,left<=10*adv::hz?gold:accent(adv::Dealer::airport));
        }
        for(int i=0;i<13;++i)bar(1,3+i,size.cx+16-std::max(0,i-6),1,ink);
        bar(3,15,size.cx+7,1,mint);line(size.cx+10,15,size.cx+17,8,mint);
        label(region,6,2,cream);
        const auto delta=guidance.ahead(goal)-p;
        const auto turn=std::round((std::atan2(delta.x,delta.z)+yaw)/.7853981634)*.7853981634;
        const auto tip=[&](int x,int y){
            return POINT{13+LONG(std::round(x*std::cos(turn)-y*std::sin(turn))),103+LONG(std::round(y*std::cos(turn)+x*std::sin(turn)))};
        };
        POINT arrow[]{tip(0,-9),tip(7,-2),tip(2,-2),tip(2,8),tip(-2,8),tip(-2,-2),tip(-7,-2)};
        SelectObject(bitmap.dc,GetStockObject(DC_BRUSH));SetDCBrushColor(bitmap.dc,gold);
        SelectObject(bitmap.dc,GetStockObject(DC_PEN));SetDCPenColor(bitmap.dc,gold);
        if(!s.race && guidance.length<1450.){
            bar(6,95,2,17,gold);
            for(int j=0;j<3;++j)for(int i=0;i<4;++i)if(!((i+j)%2))bar(8+i*3,95+j*3,3,3,cream);
        }else Polygon(bitmap.dc,arrow,7);
        const unsigned metres=unsigned(std::lround(guidance.length/90.)),tenths=(metres+50)/100;
        const auto distance=metres<1000?std::to_wstring(metres)+L" m":
            std::to_wstring(tenths/10)+L"."+std::to_wstring(tenths%10)+L" km";
        const auto title=destination_title(s,dest);
        const auto fit=[&](const std::wstring& str,int y,int end,COLORREF color){
            GetTextExtentPoint32W(bitmap.dc,str.c_str(),int(str.size()),&size);
            const RECT box{26,y,end,y+14};
            constexpr UINT flags=DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS;
            if(size.cx>end-26)bitmap.compact_text(str,box,flags,color);
            else bitmap.text(str,box,flags,color);
        };
        fit(title,90,113,cream);
        bitmap.text(distance,{108,90,155,104},DT_RIGHT|DT_SINGLELINE|DT_VCENTER,gold);
        const bool keys=action.empty() || action==L"Enter / RB  Cars";
        fit(action.empty()?street:action,103,keys?98:156,mint);
        if(keys){
            for(int x:{101,122}){bar(x,106,13,9,cream);bar(x+1,107,11,7,ink);}
            small(L"M",101,105,114,cream,DT_CENTER);small(L"/",115,105,122,cream,DT_CENTER);
            small(L"LB",122,105,135,cream,DT_CENTER);small(L"Map",138,105,158,cream);
        }
        finish(120);
        for(int y=0;y<120;++y){
            const auto trim=std::max(0,4-std::min(y,119-y));
            std::copy_n(bitmap.pixels+y*256+trim,160-2*trim,inset.data()+y*208+trim);
        }
        return inset;
    }
