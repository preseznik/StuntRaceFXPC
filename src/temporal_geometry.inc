// Match draw groups by object identity, then by the mesh's vertex order. A
// newly visible group or a changed topology has no previous screen position.
struct TemporalGeometry {
    enum class Group : unsigned { course_animation, scenery, scenery_sprites, shell, car, car_sprites, cockpit, particles };
    using Key=std::array<unsigned,4>;
    using Position=std::array<float,4>; // xyz, 0 stationary world, 1 matched, -1 unavailable
    struct Mesh {
        std::vector<Position> positions;
        std::size_t triangles{};
        bool unique=true;
    };
    struct Range {
        Key key;
        std::size_t triangle_start,triangles,line_start,lines;
    };
    std::map<Key,Mesh> previous,current;
    std::vector<Range> ranges;

    void begin() {current.clear();ranges.clear();}
    void reset() {previous.clear();}
    void commit() {previous=current;}
    void capture(Key key,std::span<const GpuVertex> triangles,std::span<const GpuVertex> lines,
                 std::size_t triangle_start,std::size_t line_start) {
        triangles=triangles.subspan(triangle_start);
        lines=lines.subspan(line_start);
        if(triangles.empty() && lines.empty())return;
        auto [it,inserted]=current.try_emplace(key);
        auto& mesh=it->second;
        if(inserted) {
            mesh.triangles=triangles.size();
            mesh.positions.reserve(triangles.size()+lines.size());
            for(auto vertices:{triangles,lines})for(const auto& v:vertices)
                mesh.positions.push_back({v.x,v.y,v.z,1});
        } else mesh.unique=false;
        ranges.push_back({key,triangle_start,triangles.size(),line_start,lines.size()});
    }
    std::vector<Position> motion_vertices(std::size_t triangles,std::size_t lines) const {
        std::vector<Position> result(triangles+lines);
        constexpr Position missing{0,0,0,-1};
        for(const auto& range:ranges) {
            const auto old=previous.find(range.key);
            auto tri_out=result.begin()+range.triangle_start;
            auto line_out=result.begin()+triangles+range.line_start;
            if(old==previous.end() || !old->second.unique || !current.at(range.key).unique ||
               old->second.triangles!=range.triangles || old->second.positions.size()!=range.triangles+range.lines ||
               range.key[0]==unsigned(Group::particles)) {
                std::fill_n(tri_out,range.triangles,missing);
                std::fill_n(line_out,range.lines,missing);
                continue;
            }
            std::copy_n(old->second.positions.begin(),range.triangles,tri_out);
            std::copy_n(old->second.positions.begin()+range.triangles,range.lines,line_out);
        }
        return result;
    }
};
