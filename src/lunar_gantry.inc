// Three recessed sockets face each direction. In the driver's coordinates,
// lamp zero is always on the left, even when seen from the reverse approach.
void lunar_signal_disc(WorldModel& mesh,Vertex origin,int lamp,int face,int radius,int depth,std::uint8_t color) {
    const int x=origin.x-face*(lamp-1)*535,z=origin.z+face*depth;
    const Vertex center{x,origin.y,z};
    auto rim=[&](unsigned i) -> Vertex {
        const auto [u,v]=lunar_octagon[i%8];
        return {x-face*u*radius/100,origin.y+v*radius/100,z};
    };
    for(unsigned i=0;i<8;i+=2)quad(mesh,rim(i+2),rim(i+1),rim(i),center,color);
}

WorldModel lunar_start_lights_model() {
    auto lights=model(lunar_start_lights);
    lights.frames.resize(5);
    auto& full=lights.frames.front();
    for(int lamp=0;lamp<3;++lamp)for(bool go:{false,true}) {
        const auto first=full.size();
        for(int face:{-1,1})
            lunar_signal_disc(lights,{},lamp,face,160,188,go?lunar_light_green:lunar_light_red);
        for(int stage=1;stage<=4;++stage) {
            auto& frame=lights.frames[stage];
            frame.resize(full.size()); // Unlit lenses collapse inside the housing.
            if(go?stage==4:stage<4 && lamp<stage)
                std::copy(full.begin()+first,full.end(),frame.begin()+first);
        }
    }
    std::fill(full.begin(),full.end(),Vertex{});
    return lights;
}

void lunar_signal_housing(WorldModel& land,int edge) {
    const auto p=lunar_start_lights_origin;
    // Only the narrow cable beam spans the whole track. The signal box
    // projects from it, with a chamfered metal bezel around the three lamps.
    block(land,p.x,p.z,p.y+144,p.y+64,edge,64,14);
    for(int side:{-1,1}) {
        block(land,p.x+side*(edge-105),p.z,p.y+145,p.y+55,52,72,9);
        band(land,ring(p.x+side*1740,p.y+64,p.z,44,49),
                  ring(p.x+side*900,p.y-140,p.z,44,49),19);
    }
    auto corner=[&](unsigned i,int face,bool inset) -> Vertex {
        const int w=inset?815:855,h=inset?179:212,k=inset?83:100;
        const std::array<Point,8> shape{{{-w+k,-h},{w-k,-h},{w,-h+k},{w,h-k},
                                         {w-k,h},{-w+k,h},{-w,h-k},{-w,-h+k}}};
        return {p.x+shape[i][0],p.y+shape[i][1],p.z+face*(inset?153:116)};
    };
    for(unsigned i=0;i<8;++i) {
        const auto j=(i+1)%8;
        quad(land,corner(i,-1,false),corner(j,-1,false),corner(j,1,false),corner(i,1,false),14);
    }
    for(int face:{-1,1}) {
        auto panel=[&](Vertex a,Vertex b,Vertex c,Vertex d,std::uint8_t color) {
            if(face<0)quad(land,a,b,c,d,color);else quad(land,c,b,a,d,color);
        };
        for(unsigned i=0;i<8;++i) {
            const auto j=(i+1)%8;
            panel(corner(j,face,false),corner(i,face,false),corner(i,face,true),corner(j,face,true),i<2?22:15);
        }
        for(const auto& strip:std::array<std::array<unsigned,4>,3>{{{7,2,1,0},{6,3,2,7},{5,4,3,6}}})
            panel(corner(strip[0],face,true),corner(strip[1],face,true),
                  corner(strip[2],face,true),corner(strip[3],face,true),2);
        for(int lamp=0;lamp<3;++lamp) {
            lunar_signal_disc(land,p,lamp,face,175,162,15);
            lunar_signal_disc(land,p,lamp,face,160,175,16);
        }
    }
}

// The timing arch sits over the checker. The departure portal faces
// the cars already staged beyond it on the northbound straight.
void add_lunar_gantry(WorldModel& land,Vertex line) {
    using Letter=std::array<unsigned,7>;
    constexpr Letter L{16,16,16,16,16,16,31},U{17,17,17,17,17,17,14},
        N{17,25,25,21,19,19,17},A{14,17,17,31,17,17,17},
        R{30,17,17,30,20,18,17},O{14,17,17,17,17,17,14},
        T{31,4,4,4,4,4,4},P{30,17,17,30,16,16,16},S{15,16,16,14,1,1,30};
    constexpr std::array<Letter,12> title{L,U,N,A,R,O,U,T,P,O,S,T};
    // A crescent enclosing a gold navigation star. Each approach gets its
    // own correctly oriented face, with the artwork inlaid in the fascia.
    constexpr std::array<const char*,9> badge{
        "   ###   ", "  ##     ", " ###   + ", "###   +++", "###    + ",
        "###      ", " ###     ", "  ####  #", "   ##### "};
    constexpr int cols=98,pixel=56,edge=cols*pixel/2,post=edge-120;
    const int departure_offset=lunar_start_lights_origin.z-line.z;
    const int x=line.x;
    for(bool departure:{false,true}) {
        const int z=line.z+(departure?departure_offset:0),clearance=departure?685:920;
        constexpr int row_height=48;
        const int depth=departure?72:125;
        const int bottom=line.y-clearance,top=bottom-9*row_height;
        auto footing=[&](int leg,int width,int length) {
            const auto shoe=ring(leg,line.y,z,width,length);
            const auto plinth=ring(leg,line.y-135,z,width*4/5,length*4/5);
            const auto collar=ring(leg,line.y-250,z,width/2,length/2);
            band(land,shoe,plinth,14);
            band(land,plinth,collar,9);
            cap(land,collar,19);
        };
        auto spar=[&](int xa,int ya,int xb,int yb,int width,int length,std::uint8_t color) {
            band(land,ring(x+xa,ya,z,width,length),ring(x+xb,yb,z,width,length),color);
        };
        for(int s:{-1,1}) {
            if(departure) {
                footing(x+s*post,190,206);
                spar(s*post,line.y-250,s*post,bottom+155,85,depth,19);
                spar(s*post,bottom+155,s*post,bottom,85,depth,17);
                continue;
            }
            // Flared, open-frame timing towers. The inner knees carry the
            // span while the outriggers and diagonal ties brace it laterally.
            const int inner=post,outer=post+690;
            footing(x+s*inner,185,295);
            footing(x+s*outer,205,315);
            spar(s*inner,line.y-250,s*inner,bottom,81,105,22);
            spar(s*outer,line.y-250,s*(outer-280),top,67,110,19);
            spar(s*inner,line.y-260,s*(outer-100),line.y-590,40,74,17);
            spar(s*(outer-100),line.y-590,s*inner,bottom,40,74,17);
            spar(s*inner,bottom+325,s*(inner-480),bottom,64,depth-5,19);
            spar(s*(outer-225),bottom,s*(edge-68),top,64,depth-5,19);
            block(land,x+s*(outer-280),z,top+28,top-52,91,125,9);
        }
        if(departure) {
            lunar_signal_housing(land,edge);
            continue;
        }
        auto ink=[&](int col,int row) -> std::uint8_t {
            if(col>=1 && col<=9) {
                const char mark=badge[row][col-1];
                return mark=='#'?lunar_sign_white:mark=='+'?lunar_sign_amber:2;
            }
            if(col==11 || col==86)return 17;
            if(col>=88 && col<=96) {
                if(row>=1 && row<=7)return ((col-88)/2+(row-1)/2)%2?2:lunar_sign_white;
                return 2;
            }
            if(row==0 || row==8 || col<13 || col>85 || col==43 || col==44)return 2;
            const int letter_col=col-13-(col>=45?2:0);
            if(letter_col%6==5)return 2;
            const auto& glyph=title[letter_col/6];
            return glyph[row-1]&(16u>>(letter_col%6))?lunar_sign_white:2;
        };
        for(int face:{-1,1})for(int row=0;row<9;++row) {
            auto corner=[&](int c,int r) -> Vertex {
                return {x-face*(c*pixel-edge),top+r*row_height,z+face*depth};
            };
            for(int col=0;col<cols;) {
                const auto color=ink(col,row);
                int end=col+1;
                while(end<cols && ink(end,row)==color)++end;
                quad(land,corner(col,row+1),corner(end,row+1),corner(end,row),corner(col,row),color);
                col=end;
            }
        }
        const auto base=ring(x,bottom,z,edge,depth),rim=ring(x,top,z,edge,depth);
        for(unsigned i:{1u,3u}) {
            const auto j=(i+1)%4;
            quad(land,base[i],base[j],rim[j],rim[i],14);
        }
        quad(land,base[3],base[2],base[1],base[0],16);
        const auto coping=ring(x,top-55,z,edge,depth);
        band(land,rim,coping,9);
        cap(land,coping,19);
        // A shallow Warren truss crowns the timing span. Its open bays
        // leave the sky visible and the artwork unobstructed.
        const int lower=top-55,upper=lower-218;
        block(land,x,z,upper+29,upper-29,1702,82,22);
        for(int bay=-2;bay<=2;++bay) {
            const int apex=bay*835;
            spar(apex-416,lower,apex,upper,32,58,19);
            spar(apex+416,lower,apex,upper,32,58,19);
        }
    }
    // Cable trays tie the timing equipment together outside the shoulders.
    for(int side:{-1,1})
        block(land,x+side*post,line.z+departure_offset/2,line.y-210,line.y-286,52,departure_offset/2,16);
}
