    // Keep procedural trees and buildings clear of the tracks and the wingspan.
    static bool in_rival_path(Point p){
        const auto& rail=adv::train_course;
        const double t=(rail.progress(p)-.1)/.9;
        if(t>-.4 && t<1.5 && adv::distance(p,rail.rival(t*rail.duration))<600)return true;
        const auto& jet=adv::jet_course;
        const auto runway=p-jet.rival(0);
        return std::abs(runway.x)<2900 && std::abs(p.z-(jet.start.z+jet.finish.z)*.5)<32000;
    }

    // The last crossing has barriers. The earlier ones have flashing crossbucks.
    void crossing_signs(const auto& place){
        const auto& rail=adv::train_course;
        for(unsigned i=0;i+1<adv::rail_crossings.size();++i){
            const auto p=island.gates[adv::train_dash][i]-rail.forward()*2600.;
            for(int side:{-1,1}){
                const auto foot=p+rail.right()*(side*1250.);
                place(foot,rail.right()*-1.,island.ground(foot),i);
            }
        }
    }
    void railway(){
        const auto& rail=adv::train_course;
        if(!visible(rail.start,135000))return;
        const auto at=[&](double tick,double x,double h){
            const auto p=rail.rival(tick)+rail.right()*x;
            return Corner{p,island.ground(p)-h};
        };
        for(int i=-90;i<354;++i){
            const double a=i*.5,b=a+.5;
            const auto strip=[&](double width,double x,double h,double end,unsigned color){
                quad(at(a,x-width,h),at(a,x+width,h),at(end,x+width,h),at(end,x-width,h),color);
            };
            strip(250,0,9,b,0x665f58);
            strip(205,0,14,a+.17,0x473d34);
            for(int side:{-1,1})strip(17,side*124,20,b,0xc0c4c0);
        }
        for(double end:{-45.,177.}){
            const auto p=rail.rival(end);
            const auto y=island.ground(p);
            box(p,y+80,620,660,845,0x985e45,0x3e5164);
            box(p,y-736,690,710,105,0x414c54,0x748489);
            for(int side:{-1,1})
                box(p+Point{0,side*661.},y,372,12,575,0x263542,0xffcb52,false);
        }
        const auto sign=[&](Point foot,Point side,double y){
            box(foot,y+75,79,79,395,0xe3aa38,0x35485d,false);
            box(foot,y,28,28,830,0x454954,0xccccbd,false);
            const auto mark=[&](int x,int h){return Corner{foot+side*x,y-h};};
            for(int k:{-1,1})quad(mark(-190,700-135*k),mark(190,700+135*k),
                                   mark(190,760+135*k),mark(-190,760-135*k),0xfff5dc);
            box(foot,y-424,157,87,154,0x292f33,0x4e5053,false);
        };
        for(bool north:{false,true}){
            const auto [p,side]=adv::crossing_gate(north);
            sign(p+side*adv::rail_arm,side,island.ground(p));
        }
        crossing_signs([&](Point foot,Point side,double y,unsigned){sign(foot,side,y);});
    }

    void passenger_train(adv::TrainPass pass){
        const auto& rail=adv::train_course;
        if(!visible(rail.finish,153000))return;
        const auto lamps=[&](Point pivot,Point side,double y,bool warning){
            const Point normal{side.z,-side.x};
            for(int k:{-1,1}){
                const auto light=pivot+side*(k*78.)-normal*110.;
                const bool flash=warning && (int(pass.clock/4)%2)==(k>0);
                box(light,y-445,49,49,102,flash?0xff3932:0x552831,flash?0xff9862:0x441d29);
            }
        };
        crossing_signs([&](Point foot,Point side,double y,unsigned i){
            const auto arrival=rail.duration*(adv::rail_crossings[i]-.1)/.9;
            lamps(foot,side,y,std::abs(pass.clock-arrival)<45.);
        });
        if(visible(rail.finish,74000))for(bool north:{false,true}){
            const auto [p,side]=adv::crossing_gate(north);
            const auto pivot=p+side*adv::rail_arm;
            const double y=island.ground(p);
            lamps(pivot,side,y,pass.warning());
            const double down=pass.closed();
            const auto angle=1.48*(1.-down);
            const auto arm=[&](int i,double h){
                const auto length=i*(2.*adv::rail_arm/16.);
                return Corner{pivot-side*(length*std::cos(angle)),y-195.-length*std::sin(angle)-h};
            };
            for(int j=0;j<16;++j)
                quad(arm(j,0),arm(j+1,0),arm(j+1,62),arm(j,62),j%2?0xfef1cf:0xe63434);
            const auto tip=arm(16,0);
            box(tip.p,tip.y,32,32,64,pass.warning()?0xff462c:0xedb52e,0xffcf70);
        }
        for(int car=0;car<adv::TrainPass::cars;++car){
            Point a,b;
            if(!pass.coach(car,a,b) || !visible(a,83000))continue;
            const auto v=(a-b)*(1./adv::distance(a,b));
            const Point side{v.z,-v.x};
            const double front=island.ground(a)-20,back=island.ground(b)-20;
            const auto at=[&](double x,double t,double h){
                return Corner{a+(b-a)*t+side*x,std::lerp(front,back,t)-h};
            };
            const auto paint=car?0xf9eac5:0xd43b2c;
            quad(at(-178,0,464),at(178,0,464),at(178,1,464),at(-178,1,464),car?0x71858c:0x992d21);
            for(int k:{-1,1}){
                const double x=k*178.;
                quad(at(x,0,90),at(x,1,90),at(x,1,464),at(x,0,464),paint);
                quad(at(x+k,0,124),at(x+k,1,124),at(x+k,1,185),at(x+k,0,185),car?0x197e93:0xffbc43);
                for(double t:{.08,.72})
                    quad(at(x,t,0),at(x,t+.2,0),at(x,t+.2,90),at(x,t,90),0x212933);
                for(int i=0;i<8;++i){
                    const double t=.03+i*.12;
                    quad(at(x+k,t,254),at(x+k,t+.097,254),at(x+k,t+.097,394),at(x+k,t,394),
                         !car && i>1?0x932820:0x203e52);
                }
            }
            for(int end:{0,1}){
                quad(at(-178,end,58),at(178,end,58),at(178,end,464),at(-178,end,464),paint);
                const double t=end?1.002:-.002;
                quad(at(-149,t,251),at(149,t,251),at(149,t,396),at(-149,t,396),0x193847);
                for(int k:{-1,1})box(at(112*k,t,133).p,at(0,t,133).y,27,17,50,
                    !car && !end?0xffee8d:0xf04637,0xfab438);
            }
        }
    }

    void ferry_boat(adv::HarborBoat ferry){
        const auto hull=ferry.p;
        if(!visible(hull))return;
        box(hull,184,860,332,200,0x234d69,0xfdd790);
        box(hull,38,870,341,56,0xef5931,0xfab75a);
        box(hull,-16,542,282,254,0xe5eddf,0xece7cc);
        box(hull,-103,551,290,108,0x24465f,0x79aabb);
        box(hull+Point{222,0},-270,239,265,154,0xfcf1cf,0xffbe38);
        box(hull+Point{222,0},-306,245,273,84,0x274663,0x89b8c5);
        box(hull-Point{284,0},-270,138,130,422,0xe74126,0x292f33);
        box(hull-Point{284,0},-655,144,135,75,0x303443,0x4b4c51);
        box(hull+Point{222,0},-414,28,30,421,0x405361,0xffdd66);
        box(hull+Point{111,0},-722,110,24,107,0xffba24,0xffce34);
        if(std::abs(hull.x)>=11080.)return;
        for(int sign:{-1,1}){
            const auto at=[&](double x,double z){return Corner{hull+Point{x*ferry.forward.x,z*sign},126};};
            tri(at(896,290),at(-1290,475),at(-1820,396),0xeffff5);
        }
    }

    void airliner(adv::Airliner jet){
        if(!visible(jet.gear))return;
        const Point right{jet.forward.z,-jet.forward.x};
        const auto runway=adv::vendors[2].bay+Point{3460.,0.};
        // Once airborne, fly relative to the runway, independent of the hills below.
        const auto ground=island.ground(jet.gear);
        const auto y=jet.lift>0?std::lerp(ground,island.ground(runway),std::min(1.,jet.lift/2900.)):ground;
        const double bank=jet.lift>0?.29*std::abs(jet.forward.x):0.;
        const auto at=[&](double x,double z,double h){
            return Corner{jet.gear+right*x+jet.forward*(3050.-z),y-526.-jet.lift-jet.pitch*(3050.-z)-h+bank*x};
        };
        // Rounded cabin, dark belly, panoramic windshield and rows of port windows.
        const auto ring=[&](double z,double radius,int i){
            const double a=i*.523598776;
            return at(std::cos(a)*radius,z,std::sin(a)*radius);
        };
        constexpr double z[]{0,120,400,735,3950,4730,5350},r[]{20,152,282,315,315,202,45};
        for(int i=0;i<6;++i)for(int j=0;j<12;++j){
            const bool glass=i==1 && (j==0 || j==5);
            const auto paint=glass?0x183951:j>=7 && j<=10?0x1d5074:j==6 || j==11?0x27beb1:
                i>=4?0xf78a29:j==0 || j==5?0xd4e3e3:0xfff8e8;
            quad(ring(z[i],r[i],j),ring(z[i+1],r[i+1],j),
                 ring(z[i+1],r[i+1],j+1),ring(z[i],r[i],j+1),paint);
        }
        tri(at(0,4240,85),at(0,5310,1260),at(0,5330,20),0xeb542a);
        tri(at(0,5000,939),at(0,5310,1260),at(0,5320,936),0xffbd3d);
        for(int k:{-1,1}){
            const auto wing=[&](double x,double d,double h){return at(x*k,d,h);};
            quad(wing(210,1760,-134),wing(2620,3200,127),wing(2620,3510,127),wing(210,3150,-134),0xc7d6df);
            tri(wing(2620,3200,127),wing(2620,3510,127),wing(2660,3500,403),0xf4512e);
            quad(wing(0,4370,106),wing(1060,5090,260),wing(1060,5310,260),wing(0,4880,106),0xd6e8ed);
            for(int j=0;j<26;++j){
                const double t=810.+120*j;
                quad(wing(315,t,23),wing(315,t+60,23),wing(306,t+60,86),wing(306,t,86),0x1d4357);
            }
            const auto engine=[&](int i,double d){
                return wing(970.+174*std::cos(i*.62831853),d,-239.+174*std::sin(i*.62831853));
            };
            for(int i=0;i<10;++i){
                quad(engine(i,1910),engine(i+1,1910),engine(i+1,2620),engine(i,2620),i<5?0x2581a7:0x17496c);
                for(double d:{1910,2620})tri(engine(i,d),engine(i+1,d),wing(970,d,-239),0x242f3b);
            }
            if(jet.lift<2320.){
                const auto gear=wing(388,3050,-480);
                box(gear.p,gear.y,63,131,160,0x202735,0x202735);
                box(gear.p,gear.y-145,29,55,225,0x95a6aa,0x545e62);
            }
        }
        const auto wheel=at(0,796,-480);
        if(jet.lift<2320.)box(wheel.p,wheel.y,54,78,194,0x252731,0x596a76);
    }
