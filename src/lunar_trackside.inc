void lunar_flag(WorldModel& land,int x,int z,int dx,int dz) {
    // A crossbar holds the mission pennant open in vacuum. Its gold
    // navigation star matches the one in the timing arch's lunar crest.
    constexpr int height=1910;
    block(land,x,z,0,-95,165,165,16);
    block(land,x,z,-95,-height-50,35,35,22);
    for(const auto [ax,az]:std::array<Point,3>{{{-220,-140},{220,-140},{0,245}}}) {
        band(land,ring(x+ax,-45,z+az,25,25),ring(x,-610,z,21,21),15);
        block(land,x+ax,z+az,0,-50,47,47,9);
    }
    block(land,x+dx*570,z+dz*570,-height+18,-height-18,
          dx?575:25,dz?575:25,19);
    auto cloth=[&](int u,int v)->Vertex {return {x+dx*u,-height+22+v,z+dz*u};};
    constexpr std::array<int,7> rows{0,66,218,255,292,444,510},star{0,0,32,140,32,0,0};
    auto seams=[&](unsigned i) {
        const int point=210+320*std::min(rows[i],510-rows[i])/255;
        return std::array{36,point,point+150,870-star[i],870+star[i],1110};
    };
    constexpr std::array<std::uint8_t,5> colors{22,9,23,9,23};
    for(unsigned i=0;i+1<rows.size();++i) {
        const auto a=seams(i),b=seams(i+1);
        for(unsigned k=0;k<colors.size();++k) {
            if(a[k]==a[k+1] && b[k]==b[k+1])continue;
            Ring panel{cloth(a[k],rows[i]),cloth(a[k+1],rows[i]),cloth(b[k+1],rows[i+1]),cloth(b[k],rows[i+1])};
            if(panel[0]==panel[1])std::rotate(panel.begin(),panel.begin()+2,panel.end());
            cap(land,panel,colors[k]);
            quad(land,panel[2],panel[1],panel[0],panel[3],colors[k]);
        }
    }
}

void lunar_relay_mast(WorldModel& land,int x,int z,int height,bool transverse) {
    // Four tapered legs carry an open lattice. The sloping boom and its
    // graduated dipoles give the relay a directional silhouette from afar.
    const auto base=ring(x,-65,z,330,330),shoulder=ring(x,-height,z,100,100);
    for(unsigned k=0;k<4;++k) {
        const unsigned j=(k+1)%4;
        const auto foot=base[k],top=shoulder[k];
        block(land,foot.x,foot.z,0,-70,95,95,16);
        band(land,ring(foot.x,foot.y,foot.z,48,48),ring(top.x,top.y,top.z,34,34),22);
        for(int tier=0;tier<3;++tier) {
            const auto a=between(foot,top,tier,3),b=between(base[j],shoulder[j],tier+1,3);
            band(land,ring(a.x,a.y,a.z,28,28),ring(b.x,b.y,b.z,28,28),15);
        }
    }
    block(land,x,z,-height+65,-height-100,168,168,9);
    block(land,x,z,-height-100,-height-680,48,48,19);
    auto boom=[&](int u)->Vertex {
        return {x+(transverse?0:u),-height-655-u/3,z+(transverse?u:0)};
    };
    const auto a=boom(-730),b=boom(780);
    band(land,ring(a.x,a.y,a.z,29,29),ring(b.x,b.y,b.z,29,29),22);
    for(int i=0;i<4;++i) {
        const auto v=boom(-630+i*430);
        const int length=540-i*82;
        block(land,v.x,v.z,v.y+25,v.y-25,transverse?length:26,transverse?26:length,22);
    }
}

void add_lunar_trackside(WorldModel& land) {
    // The first flag pair brackets the launch approach. The tall array
    // beyond the west domes is visible across the landing plain.
    lunar_flag(land,-12700,-10000,1,0);
    lunar_flag(land,-20600,-9050,-1,0);
    lunar_relay_mast(land,-11520,18650,2540,false);
    // A second relay faces the westbound tunnel approach from above its cut.
    lunar_relay_mast(land,-4900,-16750,2030,true);
    lunar_flag(land,-3380,-16950,0,1);
}
