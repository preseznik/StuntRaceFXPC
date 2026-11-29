// Thin square-section tubes connect the folding frame, seat bows and instrument masts.
void rover_tube(WorldModel& mesh,Vertex a,Vertex b,int radius,std::uint8_t color) {
    const int dx=std::abs(b.x-a.x),dy=std::abs(b.y-a.y),dz=std::abs(b.z-a.z);
    const int axis=dx>=dy && dx>=dz?0:dy>=dz?1:2;
    if((axis==0 && b.x<a.x) || (axis==1 && b.y<a.y) || (axis==2 && b.z<a.z))std::swap(a,b);
    const auto section=[&](Vertex p) -> Ring {
        const auto [x,y,z]=p;
        const int r=radius;
        if(axis==0)return {{{x,y-r,z-r},{x,y+r,z-r},{x,y+r,z+r},{x,y-r,z+r}}};
        if(axis==1)return {{{x-r,y,z+r},{x+r,y,z+r},{x+r,y,z-r},{x-r,y,z-r}}};
        return {{{x-r,y-r,z},{x+r,y-r,z},{x+r,y+r,z},{x-r,y+r,z}}};
    };
    const auto start=section(a),end=section(b);
    band(mesh,start,end,color);cap(mesh,end,color);
    quad(mesh,start[3],start[2],start[1],start[0],color);
}

WorldModel lunar_rover() {
    auto rover=model(lunar_rover_shell);
    constexpr std::uint8_t charcoal=2,ivory=3,foil=8,gold=9,visor=13,steel=14,
        alloy=15,slate=16,canvas=19,silver=22,work_light=25;

    // Dimensions below are relative to axle height. The shallow center platform
    // has two separate folding end frames and an equipment rail ahead of the front tires.
    const auto tube=[&](Vertex a,Vertex b,int r,std::uint8_t color){rover_tube(rover,a,b,r,color);};
    block(rover,0,-24,-17,-22,68,76,silver);
    const auto base=ring(0,-17,-24,68,76);
    quad(rover,base[3],base[2],base[1],base[0],steel);
    for(int sign:{-1,1}) {
        const int x=sign*70;
        tube({x,-22,-161},{x,-22,149},3,silver);
        tube({x,-22,149},{sign*52,-33,217},3,silver);
        tube({x,-22,-161},{sign*58,-36,-185},3,silver);
        for(int z:{-96,45})block(rover,x,z,-16,-28,5,9,alloy);
        for(int z:{-150,130}) {
            tube({sign*59,-19,z-25},{sign*93,1,z},3,alloy);
            tube({sign*59,-19,z+25},{sign*93,1,z},3,alloy);
        }
    }
    for(int z:{-153,-93,48,124})tube({-70,-21,z},{70,-21,z},3,silver);
    tube({-52,-33,217},{52,-33,217},3,silver);
    for(int x:{-38,38})tube({x,-21,123},{x,-32,213},2,alloy);

    // Fabric slings sit on tubular frames. The open weave can be seen through
    // the empty passenger seat and from behind the driver's life-support pack.
    for(int x:{-35,35}) {
        block(rover,x,-38,-26,-43,26,30,canvas);
        const auto base=ring(x,-45,-37,28,34),seat=ring(x,-54,-38,27,33);
        band(rover,base,seat,alloy);cap(rover,seat,canvas);
        const auto back=[&](int across,int h,int depth=0) -> Vertex {
            return {x+across,-51-h,-65-h/4+depth};
        };
        for(int sign:{-1,1}) {
            const int edge=sign*28;
            tube({x+edge,-23,2},{x+edge,-49,-2},2,silver);
            tube({x+edge,-23,-75},back(edge,3),2,silver);
            tube({x+edge,-51,-4},back(edge,0),2,silver);
            tube(back(edge,0),back(sign*26,70),2,silver);
        }
        tube(back(-26,70),back(26,70),2,silver);
        const auto strap=[&](int l,int r,int bottom,int top,int depth,std::uint8_t color) {
            const auto a=back(l,bottom,depth),b=back(r,bottom,depth),c=back(r,top,depth),d=back(l,top,depth);
            quad(rover,a,b,c,d,color);quad(rover,d,c,b,a,color);
        };
        for(int left:{-23,-9,5,17})strap(left,left+7,0,68,0,canvas);
        for(int h:{10,33,55})strap(-27,27,h,h+7,2,slate);
        for(int h:{10,33,55})strap(-27,27,h,h+7,-2,slate);
    }

    // White pressure suit, bent knees and boots resting on the footwell.
    const auto hip=ring(-35,-54,-38,17,16),chest=ring(-35,-109,-46,22,15);
    band(rover,hip,chest,canvas);cap(rover,chest,canvas);
    block(rover,-35,-66,-67,-116,17,9,silver);
    block(rover,-35,-30,-87,-101,12,4,silver);
    block(rover,-35,-25,-91,-98,8,2,slate);
    for(int sign:{-1,1}) {
        const int leg=-35+sign*10;
        block(rover,leg,-16,-54,-68,8,19,canvas);
        band(rover,ring(leg,-29,17,7,7),ring(leg,-67,-1,8,7),silver);
        block(rover,leg,22,-23,-32,8,12,slate);
        const auto elbow=ring(-35+sign*24,-77,-34,7,8);
        const auto shoulder=ring(-35+sign*18,-106,-44,8,9);
        const auto glove=ring(-35+sign*11,-81,-6,6,7);
        band(rover,elbow,shoulder,canvas);band(rover,elbow,glove,silver);cap(rover,glove,canvas);
    }
    constexpr std::array<Point,8> helmet_rim{{{100,0},{71,71},{0,100},{-71,71},
        {-100,0},{-71,-71},{0,-100},{71,-71}}};
    const auto helmet=[&](unsigned i,int radius,int y) -> Vertex {
        return {-35+radius*helmet_rim[i][0]/100,y,-46+radius*helmet_rim[i][1]/100};
    };
    for(unsigned i=0;i<helmet_rim.size();++i) {
        const unsigned j=(i+1)%helmet_rim.size();
        const auto panel=[&](int base,int r0,int top,int r1,std::uint8_t color) {
            quad(rover,helmet(i,r0,base),helmet(j,r0,base),helmet(j,r1,top),helmet(i,r1,top),color);
        };
        panel(-109,14,-118,21,canvas);
        panel(-118,21,-122,23,i<4?gold:canvas);
        panel(-122,23,-139,23,i<4?visor:canvas);
        panel(-139,23,-150,16,canvas);
        const auto crown=helmet(i,0,-155);
        quad(rover,helmet(i,16,-150),helmet(j,16,-150),crown,crown,silver);
    }

    // A tall rear pallet carries the sample bags, an instrument case and its ribbed lid.
    for(int x:{-49,49}) {
        tube({x,-22,-104},{x,-49,-101},2,silver);
        tube({x,-22,-163},{x,-49,-170},2,silver);
    }
    block(rover,0,-136,-45,-51,60,35,silver);
    for(int x:{-29,27}) {
        const auto base=ring(x,-51,-135,23,28),bag=ring(x,-60,-135,25,30);
        const auto shoulder=ring(x,-108,-135,25,30),lid=ring(x,-117,-135,21,25);
        band(rover,base,bag,steel);band(rover,bag,shoulder,canvas);
        band(rover,shoulder,lid,canvas);cap(rover,lid,silver);
        for(int strap:{-12,12})tube({x+strap,-57,-166},{x+strap,-110,-166},2,slate);
    }
    for(int x:{-59,59}) {
        tube({x,-49,-170},{x,-112,-170},2,alloy);
        tube({x,-112,-170},{x,-114,-101},2,alloy);
        const int side=x<0?-1:1;
        for(int z:{-153,-122}) {
            tube({side*54,-56,z},{side*54,-110,z},2,steel);
            block(rover,side*55,z,-82,-89,2,4,silver);
        }
    }
    for(int x:{-42,42})tube({x,-110,-147},{x,-132,-161},2,silver);
    const Ring tray{{{-45,-133,-163},{45,-133,-163},{45,-117,-123},{-45,-117,-123}}};
    quad(rover,tray[0],tray[1],tray[2],tray[3],alloy);
    quad(rover,tray[3],tray[2],tray[1],tray[0],canvas);
    for(int x=-39;x<=39;x+=13)tube({x,-134,-163},{x,-118,-123},1,silver);

    // The small inclined control panel is carried on a stalk, leaving the
    // forward footwell open. The driver's hand controller sits within reach.
    tube({-23,-22,24},{-23,-76,40},3,alloy);
    tube({-37,-23,12},{-35,-80,-4},3,silver);
    tube({-45,-82,-4},{-25,-82,-4},3,slate);
    const Ring panel_base{{{-49,-77,26},{10,-77,26},{10,-77,52},{-49,-77,52}}};
    const Ring panel_top{{{-49,-105,44},{10,-105,44},{10,-102,57},{-49,-102,57}}};
    for(unsigned i=1;i<4;++i) {
        const unsigned j=(i+1)%4;
        quad(rover,panel_base[i],panel_base[j],panel_top[j],panel_top[i],silver);
    }
    const auto dash=[&](int x,int h) {
        return between(between(panel_base[0],panel_base[1],x,24),between(panel_top[0],panel_top[1],x,24),h,8);
    };
    quad(rover,dash(0,0),dash(24,0),dash(24,3),dash(0,3),steel);
    constexpr std::array<int,8> edges{0,2,9,10,15,17,22,24};
    constexpr std::array<std::uint8_t,7> displays{steel,17,steel,charcoal,steel,foil,steel};
    for(unsigned i=0;i<displays.size();++i)
        quad(rover,dash(edges[i],3),dash(edges[i+1],3),dash(edges[i+1],7),dash(edges[i],7),displays[i]);
    quad(rover,dash(0,7),dash(24,7),dash(24,8),dash(0,8),silver);
    cap(rover,panel_top,canvas);

    // The forward equipment rail supports a pair of low batteries and a gold-foil TV camera.
    for(int x:{-31,31}) {
        const auto tray=ring(x,-26,125,25,30),case_top=ring(x,-49,125,24,28);
        band(rover,tray,case_top,canvas);cap(rover,case_top,silver);
        for(int dx:{-12,12})tube({x+dx,-50,98},{x+dx,-50,151},1,steel);
    }
    block(rover,0,188,-29,-37,47,23,silver);
    tube({-25,-37,190},{-25,-83,190},3,steel);
    const auto mount=ring(-25,-63,190,10,9),neck=ring(-25,-71,190,9,8);
    band(rover,mount,neck,foil);cap(rover,neck,silver);
    const auto base_camera=ring(-25,-75,190,13,11),camera=ring(-25,-98,190,15,12);
    const auto hood=ring(-25,-101,190,12,10);
    band(rover,base_camera,camera,foil);band(rover,camera,hood,gold);cap(rover,hood,ivory);
    block(rover,-25,204,-80,-94,8,4,slate);
    for(int x:{-43,43})block(rover,x,209,-33,-39,5,3,work_light);
    for(int x:{-44,44})tube({x,-33,213},{x,-16,233},2,alloy);
    tube({-44,-16,233},{44,-16,233},2,alloy);

    // Recessed hub, umbrella ribs and feed horn make the high-gain dish
    // recognizable from either side. The antenna tilts forward over the nose.
    tube({49,-37,186},{49,-188,193},3,silver);
    tube({51,-37,150},{49,-141,192},2,alloy);
    const Vertex bowl{49,-190,193},back{49,-186,193},feed{49,-247,216};
    constexpr std::array<Point,12> rim_points{{{100,0},{87,50},{50,87},{0,100},
        {-50,87},{-87,50},{-100,0},{-87,-50},{-50,-87},{0,-100},{50,-87},{87,-50}}};
    const auto dish=[&](unsigned i,int radius,int lift) -> Vertex {
        const auto [cx,cz]=rim_points[i];
        return {49+radius*cx/100,-190-lift+radius*cz/280,
                193+lift/3+radius*cz/105};
    };
    for(unsigned i=0;i<rim_points.size();++i) {
        const unsigned j=(i+1)%rim_points.size();
        const auto a=dish(i,36,5),b=dish(j,36,5),c=dish(j,68,18),d=dish(i,68,18);
        quad(rover,bowl,a,b,b,canvas);quad(rover,a,d,c,b,i%3?silver:canvas);
        auto u=a,v=b;u.y+=3;v.y+=3;
        quad(rover,back,v,u,u,canvas);quad(rover,v,c,d,u,i%3?canvas:silver);
        tube(d,c,1,silver);
        if(i%2==0){tube(back,u,1,ivory);tube(u,d,1,ivory);}
    }
    tube(bowl,feed,2,alloy);
    block(rover,feed.x,feed.z,feed.y+4,feed.y-4,5,5,canvas);

    // The sprung 4WD body origin sits 80 units above the displayed wheel hubs.
    for(auto& vertex:rover.frames.front())vertex.y+=80;
    return rover;
}
