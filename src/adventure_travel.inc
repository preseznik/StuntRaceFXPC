// The route belongs to this driver. Sharing publishes a snapshot, and copying
// keeps the destination usable even if its owner changes course or leaves.
struct TravelMap {
    enum Page {browse,tools,cursor} page=browse;
    enum Filter {all,events,skills,shops,garages,sights,roads,filters};
    static constexpr const wchar_t* names[]={L"All",L"Events",L"Skills",L"Shops",L"Garages",L"Sights",L"Roads only"};
    enum Action {filter_row,place,travel,share,copy,clear,rows};
    unsigned filter{},row{},home{},peer{};
    bool local{};
    adv::Point focus{},pin{}; // atlas coordinates
    double repeat{};

    bool show(Filter f) const {return !filter || filter==f;}
    bool matches(unsigned id,const adv::Profile& p) const {
        if(id>=challenge_destination)return show(skills);
        if(id>=home_destination)return show(garages);
        if(dealer_goal(id))return show(shops);
        if(id>=adv::site_count || id<=adv::last_event_site)return show(events);
        return show(sights) && (id>=adv::harbor_view || (p.discovered&(1<<id)));
    }
    static bool available(const adv::Session& s,const adv::Drive& d){
        return !s.active && !s.race && !s.dispatch && !d.craft() && !d.rescue();
    }
    bool posted(const adv::Party& party) const {
        return party.online() && peer!=party.seat() && party.drivers[peer].level && party.drivers[peer].pin;
    }
    void select_peer(const adv::Party& party,int step){
        for(unsigned n=0;n<adv::Party::slots;++n){
            peer=(peer+adv::Party::slots+step)%adv::Party::slots;
            if(posted(party))break;
        }
    }
    void cycle(adv::Session& s,int step){
        auto id=s.waypoint;
        if(id>=destination_count)id=step>0?destination_count-1:0;
        for(unsigned n=0;n<destination_count;++n){
            id=(id+destination_count+step)%destination_count;
            if(matches(id,s.profile)){s.waypoint=id;return;}
        }
    }
    void move(unsigned edges,unsigned held,double dt){
        if(edges&0x2000){local=!local;focus=pin;}
        const bool tap=edges&0xf00;
        const auto dir=tap?edges:held;
        if(tap)repeat=.18;
        else if((repeat-=dt)>0)return;
        const double step=tap?(local?.5:4.):(local?68.:420.)*dt;
        pin.x=std::clamp(pin.x+step*(bool(dir&0x100)-bool(dir&0x200)),0.,1536.);
        pin.z=std::clamp(pin.z+step*(bool(dir&0x400)-bool(dir&0x800)),0.,1024.);
        if(std::abs(pin.x-focus.x)>132 || std::abs(pin.z-focus.z)>76)focus=pin;
    }
    // Returns true only for a successful relocation.
    bool input(adv::Session& s,adv::Drive& d,adv::Party& party,unsigned edges,unsigned held,double dt){
        auto& dest=s.waypoint;
        if(party.social){if(edges&0xc00)local=bool(edges&0x800);return false;}
        const bool confirm=edges&0x9000;
        const int step=edges&0x100?1:-1;
        if(page==cursor){
            move(edges,held,dt);
            if(confirm){s.custom_pin=adv::from_atlas(pin);dest=custom_destination;page=browse;}
            return false;
        }
        if(page==browse){
            if(edges&0x0c00)local=edges&0x0800;
            if(edges&0x2000){
                filter=shops;
                dest=dest==adv::garage?dealer_destination:dest>=dealer_destination && dest<home_destination-1?dest+1:unsigned(adv::garage);
            }
            if(edges&0x10040){
                filter=garages;
                dest=dest>=home_destination && dest<challenge_destination-1?dest+1:home_destination;
            }
            if(edges&0x20010){
                filter=skills;
                dest=dest>=challenge_destination && dest<destination_count-1?dest+1:challenge_destination;
            }
            if(edges&0x300)cycle(s,step);
            if(confirm){
                page=tools;row=filter_row;
                home=dest>=home_destination && dest<challenge_destination && s.profile.has_home(dest-home_destination)?
                     dest-home_destination:s.profile.home;
            }
            return false;
        }
        if(!posted(party))select_peer(party,1);
        if(edges&0x0c00)row=(row+(edges&0x400?1:rows-1))%rows;
        if(edges&0x0300){
            if(row==filter_row)filter=(filter+filters+step)%filters;
            if(row==travel){
                constexpr unsigned count=adv::homes.size();
                do{home=(home+count+step)%count;}while(!s.profile.has_home(home));
            }
            if(row==copy)select_peer(party,step);
        }
        if(!confirm)return false;
        switch(row){
        case filter_row:break;
        case place:
            pin=focus=adv::to_atlas(dest==custom_destination?s.custom_pin:d.position());
            page=cursor;
            return false;
        case travel:
            if(!s.fast_travel(d,home))return false;
            if(dest==home_destination+home)dest=adv::no_destination;
            page=browse;return true;
        case share:
            if(!party.online() || (!party.shared_pin && !guiding(s,dest)))return false;
            party.shared_pin=party.shared_pin?0:adv::pack_pin(island_goal(s,dest));
            break;
        case copy:
            if(!posted(party))return false;
            s.custom_pin=*adv::unpack_pin(party.drivers[peer].pin);dest=custom_destination;
            break;
        case clear:dest=adv::no_destination;break;
        }
        page=browse;
        return false;
    }
};
