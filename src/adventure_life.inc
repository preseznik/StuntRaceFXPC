    // Static parts own collision and shadows. The moving parts below are
    // sampled from the host tick every frame, including after a chunk rebase.
    using Activity=adv::RoadActivity;
    std::vector<const Activity*> local_sites;
    bool activity_clearing(Point p) const {
        return std::ranges::any_of(adv::barns,[&](auto& barn){return adv::distance(p,barn.door)<3100;}) ||
               std::ranges::any_of(local_sites,[&](auto a){return adv::distance(a->p,p)<1960;});
    }
    void roadside_activity(){
        for(auto site:local_sites){
            const auto p=site->p;
            const auto y=island.ground(p);
            if(site->kind==Activity::works){
                // Excavator tracks, slew ring, spoil heap and warning cones.
                for(int sign:{-1,1}){
                    box(p+Point{sign*175.,0},y+80,84,350,240,0x293340,0x515663);
                    for(int i=-2;i<=2;++i)
                        box(p+Point{sign*245.,i*127.},y-22,21,42,79,0x555866,0x636776,false);
                }
                box(p,y-140,234,265,90,0x445462,0x273546);
                for(int j=0;j<4;++j){
                    const auto q=p+Point{-820.+j*65,520.-115.*j};
                    cone(q,island.ground(q)+70,390,430.-40*j,0xb98551);
                }
                for(int i=0;i<10;++i){
                    const auto q=p+Point{std::cos(.62831853*i),std::sin(.62831853*i)}*1460.;
                    const auto base=island.ground(q);
                    box(q,base+12,44,44,22,0x302e32,0x292d33,false);
                    cone(q,base-10,42,125,0xff682c);
                    cone(q,base-53,30,51,0xffefd7);
                    cone(q,base-92,16,45,0xff682c);
                }
            }else if(site->kind==Activity::market){
                // Striped farm stands and night-market stalls face the road on both sides.
                const auto color=site->district==adv::kasumi?0xe3475a:0x168678;
                box(p,y+95,430,242,250,0x955d3e,0xd18d59);
                for(int i:{-1,1})for(int j:{-1,1})
                    box(p+Point{390.*i,185.*j},y-150,17,17,278,0x82563a,0xe3aa64,false);
                for(int i=-4;i<=4;++i){
                    const auto paint=i%2?0xffedd1:color;
                    box(p+Point{i*107.,0},y-414,54,325,45,paint,paint,false);
                    for(int j:{-1,1}){
                        const auto q=p+Point{i*107.,j*324.};
                        tri({q+Point{-54,0},y-414},{q+Point{54,0},y-414},{q,y-342},paint);
                    }
                }
                for(int j=-2;j<=2;++j){
                    const auto q=p+Point{148.*j,0};
                    box(q,y-150,68,185,51,0xc28b5e,0x784736,false);
                    for(int k=-2;k<=2;++k)round_prop(q+Point{0,k*64.},y-204,38,34,
                        j<0?0xef6431:j?0x79a547:0xffca30);
                }
                box(p+Point{615,0},y+50,16,16,751,0x654643,0xffe6a7,false);
            }
        }
        // Matching berths make it clear that the quay ferry is a shuttle.
        for(int sign:{-1,1}){
            const Point pier{sign*11080.,adv::river_north+110};
            if(!visible(pier))continue;
            box(pier,105,1290,232,180,0x5d5552,0xac815b);
            for(int j:{-1,1})box(pier+Point{j*970.,-191},18,68,68,187,0x344c5c,0xfedf77);
        }
    }

    void walker(Point p,Point along,double phase,unsigned jacket,bool helmet=false){
        const double stride=std::sin(phase)*37.,y=island.ground(p)-std::abs(stride)*.17;
        const Point side{along.z,-along.x};
        for(int sign:{-1,1}){
            const auto leg=p+side*(sign*15.);
            stalk({leg,y-91},{leg+along*(stride*sign),y-6},12,0x283b53);
            const auto arm=p+side*(sign*34.);
            stalk({arm,y-136},{arm-along*(stride*sign),y-82},11,jacket);
        }
        box(p,y-75,28,25,76,jacket,jacket);
        box(p,y-148,21,19,43,0xcf8b63,0xe4b591);
        box(p,y-183,helmet?29:22,helmet?27:21,19,helmet?0xffd24a:0x553532,helmet?0xffea70:0x44333d);
        if(helmet)box(p,y-104,29,26,13,0xfff9ad,0xfff9ad);
    }

    void digger(Point p,double t){
        const auto y=island.ground(p)-230.;
        const auto turn=1.3*std::sin(t*.72)-.68;
        const Point nose{std::sin(turn),std::cos(turn)},side{nose.z,-nose.x};
        const auto at=[&](double z,double h){return Corner{p+nose*z,y-h};};
        const double lift=.5+.5*std::cos(t*1.44);
        const auto pivot=at(86,145),elbow=at(526-198*lift,439+386*lift);
        const auto wrist=at(871+176*lift,-48+453*lift);
        box(p,y+8,236,215,193,0xee982c,0xffc235);
        const auto cab=p+side*163.;
        box(cab,y-166,97,128,266,0x1d5268,0x74c7ce);
        box(cab,y-417,104,144,36,0xffbf35,0xffd75a);
        box(cab,y-447,27,24,46,int(t*4)%2?0xff8a18:0xffeb78,0xffbc22);
        stalk(pivot,elbow,64,0xf7a721);stalk(elbow,wrist,51,0xffc337);
        stalk(at(166,70),{elbow.p+nose*59.,elbow.y+56},21,0xc5cbd0);
        stalk(elbow,{wrist.p+nose*84.,wrist.y-52},19,0x3e4548);
        box(wrist.p,wrist.y+138,117,127,150,0x343f49,0x626765);
        for(int j=-1;j<=1;++j)
            box(wrist.p+side*(j*71.)+nose*123.,wrist.y+142,29,34,41,0x46525b,0x394251);
        walker(p+Point{-880,-645},Point{0,1},t*.47,0xff7436,true);
    }

    void crane_load(Point p,double t){
        const auto a=.98*std::sin(t*.4);
        const Point arm{-std::cos(a),std::sin(a)};
        const auto hook=p+arm*(1430.+183.*std::cos(t*.8));
        const auto y=-1020.+419.*std::cos(1.6*t);
        stalk({p-arm*584.,-2020},{p+arm*1840.,-2020},115,0xe3a033);
        stalk({p,-2670},{p+arm*1740.,-2020},24,0x455362);
        stalk({p,-2670},{p,-2020},62,0xffc552);
        box(p-arm*458.,-1710,256,243,336,0x405c6a,0x78a2a3);
        for(int sign:{-1,1}){
            const auto wire=hook+Point{sign*195.,0};
            stalk({wire,-1980},{wire,y-346},11,0x374957);
        }
        box(hook,y,468,237,345,0x277080,0x62a19f);
        for(int i=-3;i<=3;++i)for(int side:{-1,1})
            box(hook+Point{i*117.,side*237.},y-25,12,10,295,0x368795,0x449a9a);
    }

    void birds(Point p,double t,unsigned color){
        for(int i=-2;i<=2;++i){
            const double a=t*.28-.08*std::abs(i);
            const Point forward{std::cos(a),std::sin(a)},side{forward.z,-forward.x};
            const auto q=p+side*(3210.+340*i);
            const auto y=island.ground(p)-2850.+144*std::sin(t+i);
            for(int sign:{-1,1}){
                const auto mid=q+side*(sign*99.);
                const auto tip=q+side*(sign*230.)-forward*81.;
                const auto flap=std::sin(6*t+i);
                quad({q,y},{mid,y-43.-35*flap},{mid-forward*50.,y-43.-35*flap},{q-forward*76.,y},color);
                tri({mid,y-43.-35*flap},{tip,y-36.-122*flap},{mid-forward*50.,y-43.-35*flap},color);
            }
        }
    }
    void wildlife(const Activity& site,double t){
        const bool snow=site.district==adv::whitecap,goat=site.district==adv::ember;
        const unsigned hide=snow?0xf9eece:goat?0xae8664:0xad6339;
        const auto side=Point{site.along.z,-site.along.x};
        for(int i=-1;i<=1;++i){
            const auto phase=t*.53+i;
            const auto dir=site.along*(std::cos(phase)>0?1.:-1.);
            const auto p=site.p+site.along*(810.*std::sin(phase))+side*(465.*i);
            const double bounce=std::abs(std::sin(t*6+i)),y=island.ground(p)-(snow?bounce*75:0.);
            const auto head=p+dir*(snow?62.:116.);
            const double h=y-(snow?97.:197.)+23*std::sin(phase*3);
            round_prop(p,y-(snow?54.:122.),snow?57:88,snow?46:61,hide);
            if(!snow)stalk({p+dir*56.,y-130},{head,h},33,hide);
            round_prop(head,h,39,34,hide);
            round_prop(head+dir*34.,h+8.,14,13,0x281f1a);
            for(int sign:{-1,1}){
                const auto ear=head+side*(sign*19.);
                stalk({ear,h-18},{ear-dir*(snow?18.:38.),h-(snow?103.:75.)},snow?12:9,goat?0x493723:hide);
                if(!goat && !snow && !i)stalk({ear-dir*27.,h-54},{ear+side*(sign*39.),h-110},7,0xead8a4);
                for(int leg:{-1,1}){
                    const auto top=p+dir*(leg*(snow?29.:53.))+side*(sign*26.);
                    stalk({top,y-(snow?45.:105.)},{top+dir*(sign*leg*bounce*25.),y},10,hide);
                }
            }
        }
    }

    void harbor_traffic(adv::HarborBoat boat,double t,bool fishing){
        const Point side{boat.forward.z,-boat.forward.x};
        const auto y=521.+14*std::sin(t*1.8);
        const auto at=[&](double x,double z,double h){return Corner{boat.p+side*x+boat.forward*z,y-h};};
        const auto paint=fishing?0xb13c2a:0x175578;
        for(int sign:{-1,1}){
            quad(at(sign*186.,-478,130),at(sign*186.,323,130),at(0,373,-25),at(sign*148.,-478,-25),paint);
            tri(at(sign*186.,323,130),at(0,570,172),at(0,373,-25),paint);
            tri(at(0,570,172),at(sign*186.,323,130),at(0,323,130),0xf7e5a1);
            quad(at(sign*186.,-478,130),at(sign*186.,323,130),at(0,323,130),at(0,-478,130),0xddb06a);
            tri(at(sign*155.,-352,6),at(sign*366.,-1360,5),at(sign*543.,-1410,5),0xd2fbf6);
        }
        quad(at(-185,-478,130),at(185,-478,130),at(149,-478,-25),at(-149,-478,-25),paint);
        const auto cabin=[&](double width,double length,double base,double top,unsigned color){
            for(int sign:{-1,1}){
                const auto x=width*sign,z=length*sign;
                quad(at(x,91-z,base),at(x,91+z,base),at(x,91+z,top),at(x,91-z,top),color);
                quad(at(x,91+z,base),at(-x,91+z,base),at(-x,91+z,top),at(x,91+z,top),color);
            }
        };
        cabin(122,135,130,343,0xffefd5);
        cabin(128,139,228,320,0x234656);
        cabin(145,151,337,372,paint);
        quad(at(-145,-60,372),at(145,-60,372),at(145,242,372),at(-145,242,372),0xffb426);
        stalk(at(0,44,365),at(0,44,632),12,0x5d5658);
        tri(at(0,44,632),at(0,-130,580),at(0,44,517),0xff713b);
        if(fishing)for(int sign:{-1,1}){
            stalk(at(sign*125.,-195,128),at(sign*480.,-539,417),17,0xe1b360);
            stalk(at(sign*480.,-539,417),at(sign*480.,-539,18),6,0xffe9ad);
        }
    }

    void local_activity(double tick,Point eye){
        const auto nearby=[&](Point p,double range){return adv::distance(p,eye)<range;};
        const auto seconds=tick/adv::hz;
        for(unsigned i:{1,4}){
            const auto p=adv::vendors[i].bay;
            if(!nearby(p,76000))continue;
            for(unsigned route:{0,1})harbor_traffic(adv::fishing_boat(i,route,tick),seconds,route!=0);
            birds(p,seconds+i,0xfff7de);
        }
        for(const auto& shop:adv::vendors){
            if(!nearby(shop.bay,34000) || shop.type==adv::Dealer::airport)continue;
            const auto phase=seconds*.78+shop.bay.x;
            const auto p=shop.bay+Point{1320.,-1210.+495*std::sin(phase)};
            walker(p,{0,std::cos(phase)>0?1.:-1.},seconds*7.,0xe87728,shop.type==adv::Dealer::mechanic);
        }
        for(int x:{-6700,8500}){
            const Point crane{double(x),8200};
            if(nearby(crane,60000))crane_load(crane,seconds+(x>0?4.:0.));
        }
        for(const auto* site:local_sites){
            const auto p=site->p;
            const double t=seconds+site->seed%71;
            if(site->kind==Activity::works){
                if(nearby(p,47000))digger(p,t);
            }else if(site->kind==Activity::market && nearby(p,34000)){
                for(int i:{-1,1}){
                    const auto phase=t*.57+i;
                    walker(p+Point{854.*std::sin(phase),i*621.},{std::cos(phase)>0?1.:-1.,0},t*6+i,i>0?0xff813e:0x449cb9);
                }
                const auto y=island.ground(p);
                tri({p+Point{615,0},y-693},{p+Point{615,0},y-520},
                    {p+Point{1010,56*std::sin(5.*t)},y-612},0xffbd36);
            }else if(site->kind==Activity::wildlife){
                if(nearby(p,34000))wildlife(*site,t);
                if(nearby(p,47000))birds(p,t,site->district==adv::mirror_lake?0xfff4de:0x493c36);
            }
        }
    }
