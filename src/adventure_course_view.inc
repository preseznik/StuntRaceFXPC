namespace {
// The island and standalone race share their native world, palettes, textures,
// scenery callbacks and renderer. Only the surrounding region changes frame.
class IslandCourseView {
    const srf::Rom& rom_;
    const adv::Circuit* course_=nullptr;
    srf::World empty_world_,course_world_;
    std::optional<srf::CourseScenery> props_;
    std::vector<srf::ScenerySprite> standing_sprites_;
    std::size_t falls_seen_{};
    std::optional<srf::CourseEnvironment> environment_;
    PresentationRoad road_;
    bool bridge_surfaces_ready_{};
    unsigned last_tick_{};
public:
    IslandCourseView(const srf::Rom& rom,const adv::Drive& drive):rom_(rom){
        for(auto& car:srf::island_cars())empty_world_.models.push_back(std::move(car));
        for(unsigned i=0;i<3;++i){
            const auto v=drive.parked(i,drive.position());
            const auto address=0x48000+(v.body.word(0x66)&0x7fff);
            for(unsigned offset:{0u,2u}){
                const auto id=rom.u16(address+offset);
                if(std::ranges::find(empty_world_.models,id,&srf::WorldModel::descriptor_address)==empty_world_.models.end())
                    empty_world_.models.push_back(srf::extract_world_model(rom,id));
            }
        }
    }
    const adv::Circuit* course() const {return course_;}
    void select(Renderer& renderer,const adv::Circuit* c,std::optional<srf::World> prepared={}){
        course_=c;props_.reset();environment_.reset();course_world_={};
        falls_seen_=0;standing_sprites_.clear();
        const auto id=c && c->index<adv::main_circuit_count?std::optional(srf::CourseId(c->index)):std::nullopt;
        if(c)course_world_=prepared?std::move(*prepared):adv::circuit_world(rom_,c->index);
        if(c)for(auto& car:srf::island_cars())course_world_.models.push_back(std::move(car));
        if(id){props_.emplace(rom_,*id);environment_.emplace(rom_,*id);}
        road_=presentation_surfaces(course_world_,id);bridge_surfaces_ready_=false;
        last_tick_=0;
        bind(renderer);
    }
    void bind(Renderer& renderer) const {
        const auto* c=course_;
        const auto id=c && c->index<adv::main_circuit_count?std::optional(srf::CourseId(c->index)):std::nullopt;
        renderer.select_course(id);renderer.use_classic_frame(rom_);
        if(c && !id){
            const auto local=adv::local_scene_index(c->index);
            srf::generated::CoursePackage colors{};
            colors.day_palette=colors.dusk_palette=srf::extract_local_palette(rom_,local);
            renderer.set_course_colors(colors);renderer.load_textures(srf::extract_local_sprites(rom_,local));
            renderer.load_backdrop(srf::extract_local_backdrop(rom_,local));
        }else{
            const auto asset=id?srf::asset_course(*id):srf::CourseId::easy_ride;
            const auto& package=srf::generated::course_packages[unsigned(asset)];
            renderer.set_course_colors(package);
            const auto dusk=*package.dusk_sprite_sha256?srf::extract_vehicle_sprites(rom_,asset,true):std::vector<srf::WorldSprite>{};
            renderer.load_textures(srf::extract_vehicle_sprites(rom_,asset),dusk);
            renderer.load_backdrop(srf::extract_course_backdrop(rom_,id.value_or(srf::CourseId::sea_breeze)));
        }
        renderer.set_environment({});
    }
    void advance(const adv::Drive& drive,unsigned tick,unsigned lap){
        if(!props_ || last_tick_==tick)return;
        auto body=drive.vehicle().body;
        const auto p=drive.position()-course_->origin;
        body.word(0x1e)=std::uint16_t(int(std::clamp(p.x,-32768.,32767.)));
        body.word(0x22)=std::uint16_t(int(std::clamp(p.z,-32768.,32767.)));
        body.word(0x20)-=std::uint16_t(int(course_->datum));
        props_->step(body,std::uint16_t(lap));environment_->step(body,std::uint16_t(lap),tick*100/adv::hz);
        environment_->advance_video((tick*60/adv::hz)-((tick-1)*60/adv::hz));last_tick_=tick;
    }
    srf::CourseId camera_course() const {
        return course_ && course_->index<adv::main_circuit_count?srf::CourseId(course_->index):srf::CourseId::easy_ride;
    }
    std::span<const RoadTriangle> camera_surface() const {return road_.camera_surface(camera_course());}
    void draw(Renderer& renderer,std::span<RenderVehicle> cars,const adv::Drive& drive,std::span<const GpuVertex> actors,bool racing=false){
        const auto bridges=drive.native_course()==course_?drive.native_bridges():std::span<const srf::SceneryPose>{};
        if(!bridge_surfaces_ready_ && !bridges.empty()){
            road_=presentation_surfaces(course_world_,course_->index<adv::main_circuit_count?
                std::optional(srf::CourseId(course_->index)):std::nullopt,bridges);
            bridge_surfaces_ready_=true;
        }
        if(course_)road_.seat_vehicles(cars,road_.sample(bridges),course_);
        if(environment_)renderer.set_environment(environment_->presentation());
        auto sprites=props_?props_->sprites():std::span<const srf::ScenerySprite>{};
        if(course_ && !course_->trees.empty() && !drive.fallen().empty()){
            if(falls_seen_!=drive.fallen().size()){
                // A single placement can own both a mesh and two billboard layers.
                standing_sprites_.assign(sprites.begin(),sprites.end());
                for(const auto& [t,id]:course_->trees)if(drive.fallen().contains(adv::tree_key(t.p))){
                    const auto same=[&](const auto& o){return o.command_offset==id;};
                    std::erase_if(course_world_.instances,same);
                    std::erase_if(standing_sprites_,same);
                }
                falls_seen_=drive.fallen().size();
            }
            sprites=standing_sprites_;
        }
        renderer.load_world(course_?course_world_:empty_world_,0,cars,&rom_,
            props_?props_->poses():std::span<const srf::SceneryPose>{},{},{},bridges,
            sprites,nullptr,{},{},{},0,actors,
            racing?nullptr:course_);
    }
};
}
