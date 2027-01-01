// Local axes are across the lane, along it, and up from the wheel contacts.
void motorist(const adv::Motorist& car,double alpha,Point eye){
    const auto p=car.previous+(car.p-car.previous)*alpha;
    const double range=adv::distance(p,eye);
    if(range>43000.)return;
    const auto f=car.forward,r=Point{f.z,-f.x};
    const auto at=[&](double x,double z,double h){
        return Corner{p+r*x+f*z,std::lerp(car.previous_y,car.y,alpha)+z*car.slope-h};
    };
    const auto block=[&](double x,double z,double y,double w,double l,double h,unsigned color,double taper=0.){
        const auto q=[&](int i,bool roof){
            return at(x+((i==0 || i==3)?-1:1)*(w-(roof?taper:0.)),
                      z+(i<2?-1:1)*(l-(roof?taper:0.)),y+(roof?h:0.));
        };
        for(int i=0;i<4;++i){
            const int j=(i+1)%4;
            quad(q(i,false),q(j,false),q(j,true),q(i,true),mix(color,0x101d28,i==0?.24:i==1?.15:.04));
        }
        quad(q(0,true),q(1,true),q(2,true),q(3,true),mix(color,0xfff4d5,.16));
    };
    constexpr unsigned palette[]{0xe95543,0x46adbb,0xe7b448,0x7abe75,0xf49c65,0x738bd7,0xeee3c7,0xb879a8};
    constexpr unsigned glass=0x254657,cream=0xffedca,rubber=0x202533;
    const unsigned paint=palette[car.paint%std::size(palette)];
    const bool bus=car.type==adv::RoadVehicle::bus,truck=car.type==adv::RoadVehicle::truck;
    const double w=car.width(),l=car.length();
    block(0,0,25,w,l,bus?85:56,paint,5);
    if(bus){
        block(0,0,110,w-4,l-4,111,glass,7);
        block(0,0,221,w-8,l-9,26,cream,6);
        block(0,0,87,w+1,l+1,14,cream);
        if(range<12000){
            for(int i=-3;i<=3;++i)block(0,i*100.,106,w-3,6,117,paint);
            block(0,-120,247,65,86,19,0x95a8a7);
            block(0,l-9,194,69,6,24,0xf7ad42);
        }
    }else if(truck){
        block(0,-90,81,w,182,181,0xe7dfc6,3);
        block(0,-90,127,w+1,183,37,paint);
        block(0,180,81,w-3,87,45,paint);
        block(0,162,126,w-6,71,76,glass,12);
        block(0,162,202,w-14,66,20,paint,4);
        if(range<12000)block(0,-l,88,4,3,169,0x8e948c);
    }else{
        block(0,-20,81,w-7,114,58,glass,25);
        block(0,-20,139,w-30,90,11,paint,4);
        if(range<12000)for(int side:{-1,1})quad(at(side*(w-6),-34,81),at(side*(w-6),-20,81),
            at(side*(w-31),-20,139),at(side*(w-31),-34,139),paint);
    }
    const double radius=bus || truck?41.:33.;
    for(int side:{-1,1}){
        if(range<15500){
            auto first=vertices.size();
            block(side*(w-26),l,49,17,5,19,0xfff5a2);
            finish_from(first,SurfaceFinish::headlight);
            first=vertices.size();
            block(side*(w-26),-l,47,16,6,21,car.speed<40?0xff482d:0xa22e34);
            finish_from(first,SurfaceFinish::tail_light);
        }
        for(int axle:{-1,1}){
            const auto z=axle*(l-radius*1.9);
            if(range>9000){block(side*(w-8),z,1,15,radius,radius*2,rubber);continue;}
            const auto rim=[&](int i,double x,double a){
                return at(side*x,z+std::sin(i*.78539816)*a,radius+std::cos(i*.78539816)*a);
            };
            for(int k=0;k<8;++k){
                quad(rim(k,w-25,radius),rim(k,w+7,radius),rim(k+1,w+7,radius),rim(k+1,w-25,radius),rubber);
                tri(rim(k,w+7,radius),rim(k+1,w+7,radius),at(side*(w+7),z,radius),rubber);
                tri(rim(k,w+9,radius*.49),rim(k+1,w+9,radius*.49),at(side*(w+9),z,radius),0xb9c7be);
            }
        }
    }
    if(range<13000){
        block(0,-l-2,32,34,5,14,cream);
        quad(at(-w,-l,4),at(w,-l,4),at(w,l,4),at(-w,l,4),0x364047);
    }
}
