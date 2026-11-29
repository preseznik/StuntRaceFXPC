// Eight-sided pressure shells, landing gear and antenna dishes share a rim.
constexpr std::array<Point,8> lunar_octagon{{{100,0},{71,71},{0,100},{-71,71},
    {-100,0},{-71,-71},{0,-100},{71,-71}}};

void lunar_habitat(WorldModel& land,int x,int z,int radius) {
    const auto edge=[&](unsigned i,int width,int h) -> Vertex {
        return {x+lunar_octagon[i][0]*width/100,-h,z+lunar_octagon[i][1]*width/100};
    };
    for(unsigned i=0;i<8;++i) {
        const unsigned j=(i+1)%8;
        const auto shell=[&](int base_width,int h,int top_width,int top,std::uint8_t color) {
            quad(land,edge(i,base_width,h),edge(j,base_width,h),edge(j,top_width,top),edge(i,top_width,top),color);
        };
        shell(radius,0,radius,200,15);
        shell(radius,200,radius,290,9);
        shell(radius,290,radius,445,i%2?22:13);
        shell(radius,445,radius,500,19);
        shell(radius,500,radius*3/4,500+radius/3,i%3?22:19);
        const auto top=edge(i,0,500+radius/2);
        quad(land,edge(i,radius*3/4,500+radius/3),edge(j,radius*3/4,500+radius/3),top,top,22);
    }
}

void lunar_dish(WorldModel& land,int x,int z) {
    block(land,x,z,0,-145,260,240,14);
    band(land,ring(x,-145,z,160,155),ring(x,-1020,z,69,64),15);
    // Tilt the open face towards the sky and the road. Its metal back and
    // concave panels are separate surfaces, visible on opposite approaches.
    const Vertex bowl{x,-1120,z},back{x,-990,z+75},feed{x,-1600,z-380};
    const auto rim_point=[&](unsigned i) -> Vertex {
        return {x+6*lunar_octagon[i][0],-1300-3*lunar_octagon[i][1],z-130+4*lunar_octagon[i][1]};
    };
    for(unsigned i=0;i<8;++i) {
        const auto a=rim_point(i),b=rim_point((i+1)%8);
        quad(land,bowl,a,b,b,i%2?22:19);
        quad(land,back,b,a,a,15);
    }
    band(land,ring(bowl.x,bowl.y,bowl.z,35,35),ring(feed.x,feed.y,feed.z,22,22),16);
    block(land,feed.x,feed.z,feed.y+32,feed.y-45,60,57,9);
}

void lunar_solar_array(WorldModel& land,int x,int z) {
    for(int dx:{-700,700})block(land,x+dx,z,0,-475,42,48,15);
    const auto panel=[&](int across,int along,int lift)->Vertex {
        return {x+across,-525-along/3-lift,z+along};
    };
    quad(land,panel(-1120,-360,0),panel(1120,-360,0),panel(1120,360,0),panel(-1120,360,0),22);
    quad(land,panel(-1120,360,0),panel(1120,360,0),panel(1120,-360,0),panel(-1120,-360,0),14);
    for(int col=0;col<6;++col)for(int row=0;row<2;++row) {
        const int a=-1100+col*368,b=-341+row*350;
        quad(land,panel(a,b,7),panel(a+349,b,7),panel(a+349,b+332,7),panel(a,b+332,7),col%3?23:10);
    }
}

WorldModel lunar_module_model() {
    auto ship=model(lunar_module);
    // The gold descent stage sits between the engine bell and the silver cabin.
    const auto platform=ring(0,120,0,303,284),deck=ring(0,-92,0,308,289);
    band(ship,platform,deck,9);cap(ship,deck,9);
    quad(ship,platform[3],platform[2],platform[1],platform[0],16);
    const auto nozzle=ring(0,300,0,149,149);
    band(ship,nozzle,ring(0,120,0,75,75),14);
    quad(ship,nozzle[3],nozzle[2],nozzle[1],nozzle[0],2);
    const auto cabin=ring(0,-92,14,217,201),shoulder=ring(0,-310,14,230,195);
    const auto roof=ring(0,-493,-19,153,126);
    band(ship,cabin,shoulder,19);band(ship,shoulder,roof,22);cap(ship,roof,19);
    for(int side:{-1,1}) {
        // The two forward-facing triangular windows share a raised centre pillar.
        const Vertex inner{side*15,-325,205},outer{side*200,-325,205},tip{side*50,-455,130};
        if(side>0)quad(ship,outer,inner,tip,tip,13);else quad(ship,inner,outer,tip,tip,13);
    }
    for(int sx:{-1,1})for(int sz:{-1,1}) {
        const int foot_x=sx*467,foot_z=sz*433;
        band(ship,ring(foot_x,330,foot_z,25,25),ring(sx*254,-57,sz*240,31,31),22);
        band(ship,ring(sx*419,238,sz*386,15,15),ring(sx*180,102,sz*160,15,15),15);
        const auto pad=ring(foot_x,330,foot_z,89,82),sole=ring(foot_x,361,foot_z,108,100);
        band(ship,sole,pad,9);cap(ship,pad,9);
        quad(ship,sole[3],sole[2],sole[1],sole[0],18);
    }
    return ship;
}

// Tapered octagonal shells form the ascent vehicle, boosters and engine bells.
void lunar_shell(WorldModel& mesh,int x,int z,int base,int r0,int top,int r1,std::uint8_t color) {
    auto edge=[&](unsigned i,int h,int r) -> Vertex {
        return {x+lunar_octagon[i][0]*r/100,-h,z+lunar_octagon[i][1]*r/100};
    };
    for(unsigned i=0;i<8;++i) {
        const unsigned j=(i+1)%8;
        const auto a=edge(i,base,r0),b=edge(j,base,r0),c=edge(j,top,r1),d=edge(i,top,r1);
        if(r0)quad(mesh,a,b,c,d,color);else quad(mesh,a,c,d,d,color);
    }
}

WorldModel lunar_rocket_model() {
    auto ship=model(lunar_rocket);
    lunar_shell(ship,0,0,0,0,0,180,2);
    lunar_shell(ship,0,0,0,180,250,122,16);
    lunar_shell(ship,0,0,250,122,250,272,14);
    lunar_shell(ship,0,0,250,272,520,310,15);
    lunar_shell(ship,0,0,520,310,1520,310,22);
    lunar_shell(ship,0,0,1520,310,1700,310,5);
    lunar_shell(ship,0,0,1700,310,2110,247,22);
    lunar_shell(ship,0,0,2110,247,2220,224,13);
    lunar_shell(ship,0,0,2220,224,2520,120,19);
    lunar_shell(ship,0,0,2520,120,2860,0,5);
    for(int x:{-365,365}) {
        lunar_shell(ship,x,0,0,0,0,105,2);
        lunar_shell(ship,x,0,0,105,135,74,16);
        lunar_shell(ship,x,0,135,74,135,124,14);
        lunar_shell(ship,x,0,135,124,1030,124,19);
        lunar_shell(ship,x,0,1030,124,1110,124,5);
        lunar_shell(ship,x,0,1110,124,1490,0,22);
    }
    // Identical topology keeps the landed and firing meshes interchangeable.
    // On the pad the exhaust contracts to a point just inside the bell.
    auto& rest=ship.frames.front();
    const auto exhaust=rest.size();
    for(int x:{-365,0,365}) {
        const bool core=x==0;
        const int radius=core?152:79,length=core?860:530;
        lunar_shell(ship,x,0,-length,0,-length/3,radius,9);
        lunar_shell(ship,x,0,-length/3,radius,8,radius,25);
    }
    auto flame=rest,pulse=rest;
    for(std::size_t i=exhaust;i<rest.size();++i) {
        pulse[i].y=pulse[i].y*4/5;
        rest[i]={0,-25,0};
    }
    ship.frames.push_back(std::move(flame));ship.frames.push_back(std::move(pulse));
    return ship;
}

void lunar_launch_pad(WorldModel& land) {
    const int x=lunar_rocket_berth.x,z=lunar_rocket_berth.z;
    const auto foot=ring(x,0,z,1240,1050),deck=ring(x,-200,z,1070,890);
    band(land,foot,deck,14);cap(land,deck,15);
    for(int side:{-1,1}) {
        block(land,x+side*520,z,-200,lunar_rocket_berth.y,90,350,16);
        for(int j:{-680,0,680})block(land,x+side*990,z+j,-200,-230,50,100,9);
    }
    // An open service gantry marks the pad after the rocket has departed.
    const int mast=x-842;
    for(int dx:{-115,115})for(int dz:{-155,155})
        block(land,mast+dx,z+dz,-200,-2200,31,31,15);
    for(int h:{500,1040,1580,2120}) {
        block(land,mast,z,-h,-h-60,160,200,5);
        for(int side:{-1,1}) {
            const int dx=side*115;
            const auto lo=ring(mast+dx,-h,z-155,18,18),hi=ring(mast+dx,-h-475,z+155,18,18);
            band(land,lo,hi,19);
        }
    }
    block(land,mast+235,z,-1970,-2050,240,95,15);
    block(land,mast,z,-2200,-2260,60,55,9);
}

void lunar_rover(WorldModel& land,int x,int z) {
    // A parked six-wheeled survey rover marks the relay station's exit.
    block(land,x,z,-250,-520,410,685,19);
    block(land,x,z,-520,-615,435,700,9);
    block(land,x,z+200,-615,-1080,315,310,22);
    block(land,x,z+200,-865,-1000,320,315,13);
    block(land,x,z-465,-615,-1280,34,36,15);
    block(land,x,z-465,-1260,-1400,145,80,16);
    for(int side:{-1,1})for(int dz:{-500,0,500}) {
        const int centre=x+side*445;
        const auto wheel=[&](unsigned i,int dx,int radius) -> Vertex {
            return {centre+side*dx,-224+lunar_octagon[i][0]*radius/100,z+dz+lunar_octagon[i][1]*radius/100};
        };
        for(unsigned i=0;i<8;++i) {
            const unsigned j=(i+1)%8;
            auto face=[&](Vertex a,Vertex b,Vertex c,Vertex d,std::uint8_t color) {
                if(side>0)quad(land,a,b,c,d,color);else quad(land,c,b,a,d,color);
            };
            face(wheel(i,-82,224),wheel(j,-82,224),wheel(j,82,224),wheel(i,82,224),16);
            const auto axle=wheel(i,-82,0);
            face(wheel(j,-82,224),wheel(i,-82,224),axle,axle,2);
            face(wheel(i,82,224),wheel(j,82,224),wheel(j,96,102),wheel(i,96,102),2);
            const auto hub=wheel(i,96,0);
            face(wheel(i,96,102),wheel(j,96,102),hub,hub,15);
        }
    }
}

void lunar_observatory(WorldModel& land,int x,int z) {
    // The northern telescope sits on a separate outcrop beyond the ridge toe.
    lunar_shell(land,x,z,0,1660,720,1110,27);
    lunar_shell(land,x,z,720,1110,720,0,26);
    lunar_shell(land,x,z,720,910,1410,680,19);
    lunar_shell(land,x,z,1410,680,1560,680,5);
    lunar_shell(land,x,z,1560,680,1560,0,15);
    constexpr int pivot=3020;
    for(int side:{-1,1}) {
        band(land,ring(x,-1560,z+side*405,410,197),ring(x,-pivot,z+side*740,190,95),22);
        block(land,x,z+side*740,-pivot+146,-pivot-124,162,123,9);
    }
    // Tip the tube upwards about its fork bearings. Eight open truss bays
    // connect the primary mirror drum to the optical ring at the aperture.
    auto edge=[&](unsigned i,int along,int radius) -> Vertex {
        const auto [u,v]=lunar_octagon[i];
        return {x-3*along/5+u*radius*4/500,-pivot-4*along/5-u*radius*3/500,z+v*radius/100};
    };
    for(unsigned i=0;i<8;++i) {
        const unsigned j=(i+1)%8;
        auto shell=[&](int a,int r,int b,int s,std::uint8_t color) {
            quad(land,edge(i,a,r),edge(j,a,r),edge(j,b,s),edge(i,b,s),color);
        };
        const auto back=edge(i,-1220,0);
        quad(land,back,edge(j,-1220,480),edge(i,-1220,480),back,14);
        shell(-1220,480,-970,730,14);
        shell(-970,730,-640,730,22);
        shell(-640,730,-475,730,9);
        shell(-475,730,-475,622,22);
        shell(-475,622,-580,0,i%2?17:23);
        shell(1350,730,1510,730,22);
        shell(1510,730,1510,604,19);
        shell(1510,604,1350,604,14);
        shell(1350,604,1350,730,15);
        const auto lo=edge(i,-475,685);
        for(auto k:{i,j}) {
            const auto hi=edge(k,1350,685);
            band(land,ring(lo.x,lo.y,lo.z,30,30),ring(hi.x,hi.y,hi.z,30,30),k==i?22:9);
        }
    }
}

#include "lunar_trackside.inc"

#include "lunar_gantry.inc"

void add_lunar_scenery(World& world,WorldModel& land) {
    add_lunar_gantry(land,world.route_points.front().position);
    // A pressurised passage connects both domes at the launch-side outpost.
    lunar_habitat(land,-11050,14400,990);
    lunar_habitat(land,-9510,14400,620);
    block(land,-10180,14400,0,-350,510,190,19);
    for(int x:{-10320,-10080})block(land,x,14400,0,-380,31,212,14);
    lunar_dish(land,-11050,16220);
    lunar_solar_array(land,-10850,12740);
    lunar_solar_array(land,-10750,11740);
    // Relay station opposite the eastern crater landing.
    lunar_habitat(land,13400,1320,740);
    lunar_dish(land,15000,2080);
    lunar_solar_array(land,13400,-190);
    lunar_rover(land,15400,-9300);
    lunar_launch_pad(land);
    add_lunar_trackside(land);
    lunar_observatory(land,20900,34050);
    world.models.push_back(lunar_module_model());
    world.models.push_back(lunar_rocket_model());
    world.models.push_back(lunar_start_lights_model());
}
