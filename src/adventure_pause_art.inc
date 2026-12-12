// Two text-free illustrations. Decode the executable resource once, not on each D-pad press.
struct IslandPauseAtlas {
    UINT width{},height{};
    std::vector<uint32_t> pixels;
    IslandPauseAtlas(){
        const auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(101),RT_RCDATA);
        if(!resource)throw std::runtime_error("Missing Adventure Trax pause artwork");
        auto data=static_cast<BYTE*>(LockResource(LoadResource(nullptr,resource)));
        ComPtr<IWICImagingFactory> factory;ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;ComPtr<IWICBitmapFrameDecode> frame;ComPtr<IWICFormatConverter> image;
        check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory)),"Pause artwork");
        check(factory->CreateStream(&stream),"Pause stream");
        check(stream->InitializeFromMemory(data,SizeofResource(nullptr,resource)),"Pause resource");
        check(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder),"Pause PNG");
        check(decoder->GetFrame(0,&frame),"Pause frame");
        check(factory->CreateFormatConverter(&image),"Pause format");
        check(image->Initialize(frame.Get(),GUID_WICPixelFormat32bppBGR,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom),"Pause BGR");
        check(image->GetSize(&width,&height),"Pause size");
        pixels.resize(width*height);
        check(image->CopyPixels(nullptr,4*width,4*width*height,reinterpret_cast<BYTE*>(pixels.data())),"Pause pixels");
    }
};

struct IslandPauseArt : ResultBitmap {
    const bool snes,n64,hd;
    const int top=game_xr?160:0;
    const COLORREF ink,paper,mint,gold,line,focus;
    explicit IslandPauseArt(RaceLook look):ResultBitmap(true),
        snes(look==RaceLook::classic),n64(look==RaceLook::n64),hd(!snes && !n64),
        ink(n64?RGB(25,30,69):RGB(3,29,44)),paper(snes?RGB(255,239,201):RGB(255,253,241)),
        mint(n64?RGB(109,223,255):RGB(55,251,181)),gold(RGB(255,201,49)),
        line(n64?RGB(103,120,187):RGB(57,114,136)),focus(hd?mint:gold){
        clear();
        // Keep the 1024 x 896 HUD texture used by VR. Desktop can show the
        // center 16:9 panel full width, without stretching type or the artwork.
        SetViewportExtEx(dc,hd?1024:512,hd?576:288,nullptr);
        SetViewportOrgEx(dc,0,top,nullptr);
        SelectObject(dc,GetStockObject(NULL_PEN));SelectObject(dc,GetStockObject(DC_BRUSH));
    }
    void bar(int x,int y,int w,int h,COLORREF color){
        RECT box{x,y,x+w,y+h};SetDCBrushColor(dc,color);
        FillRect(dc,&box,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    void shape(int x,int y,int w,int h,COLORREF color,int corner){
        if(!corner){bar(x,y,w,h,color);return;}
        const int c=corner,r=x+w,b=y+h;
        POINT points[]{{x+c,y},{r-c,y},{r,y+c},{r,b-c},{r-c,b},{x+c,b},{x,b-c},{x,y+c}};
        SetDCBrushColor(dc,color);Polygon(dc,points,8);
    }
    void card(int x,int y,int w,int h,bool active,COLORREF fill=0){
        const int c=snes?0:3,d=active?2:1;
        shape(x,y,w,h,active?focus:line,c);
        shape(x+d,y+d,w-d*2,h-d*2,fill?fill:ink,c?c-1:0);
        if(n64)bar(x+4,y+d,w-8,1,active?RGB(255,240,172):RGB(102,136,208));
        if(snes && active)bar(x+2,y+2,1,h-4,mint);
    }
    // Text is measured with the selected face so long course names, large
    // balances and translated system fonts cannot bleed into adjacent tiles.
    void label(const std::wstring& text,int x,int y,int w,int size,COLORREF color,
               bool title=false,UINT align=DT_LEFT,bool symbol=false){
        // Fit and draw in physical pixels. Rounding each glyph advance to the
        // 256-unit layout grid squeezes thin characters together on the SNES.
        POINT box[]{{x,y-size},{x+w,y+size}};LPtoDP(dc,box,2);
        const auto state=SaveDC(dc);
        SetMapMode(dc,MM_TEXT);SetViewportOrgEx(dc,0,0,nullptr);
        const RECT bounds{box[0].x,box[0].y,box[1].x,box[1].y};
        size=(bounds.bottom-bounds.top)/2;
        w=bounds.right-bounds.left;
        const auto face=symbol?L"Segoe MDL2 Assets":title && !snes?L"Segoe UI Black":snes?L"Tahoma":L"Segoe UI";
        const int min_size=hd?18:9;
        HFONT font;HGDIOBJ old;
        for(;;){
            font=CreateFontW(-size,0,0,0,symbol?FW_NORMAL:title?FW_BLACK:snes?FW_NORMAL:FW_SEMIBOLD,title&&!snes&&!symbol,
                FALSE,FALSE,DEFAULT_CHARSET,0,0,snes?NONANTIALIASED_QUALITY:ANTIALIASED_QUALITY,0,face);
            old=SelectObject(dc,font);
            SIZE extent{};GetTextExtentPoint32W(dc,text.c_str(),int(text.size()),&extent);
            if(extent.cx<=w-1 || size<=min_size)break;
            SelectObject(dc,old);DeleteObject(font);--size;
        }
        ResultBitmap::text(text,bounds,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|align,color);
        SelectObject(dc,old);DeleteObject(font);
        RestoreDC(dc,state);
    }
    void icon(wchar_t glyph,int x,int y,int size,COLORREF color){
        const int w=size*3/4+2;
        label(std::wstring(1,glyph),x-w/2,y,w,size,color,false,DT_CENTER,true);
    }
    void flag(int x,int y,int unit){
        const int h=unit*3/2;
        for(int i=0;i<4;i++)for(int j=0;j<3;j++)
            if((i+j)%2==0)bar(x+i*unit+j*unit/3,y+j*h,unit,h,paper);
    }
    void airflap(int x,int y){
        bar(x-6,y-9,15,2,gold);bar(x+1,y-7,1,4,gold);
        bar(x-9,y-4,9,2,gold);bar(x-9,y-6,1,6,gold);
        shape(x-3,y-5,12,10,gold,3);
        shape(x+2,y-4,6,6,ink,2);
        bar(x,y+5,1,3,gold);bar(x+5,y+5,1,3,gold);bar(x-2,y+7,10,2,gold);
    }
    void coin(int x,int y){
        shape(x-4,y-6,8,13,RGB(255,235,118),3);
        shape(x-3,y-5,6,11,RGB(235,143,12),2);
        shape(x-3,y-5,6,9,gold,2);
        bar(x-2,y-3,2,3,paper);
    }
    enum Picture { car,coast,feature };
    void picture(Picture kind,int x,int y,int w,int h){
        static const IslandPauseAtlas atlas;
        POINT corner[]{{x,y},{x+w,y+h}};LPtoDP(dc,corner,2);GdiFlush();
        const int width=corner[1].x-corner[0].x,height=corner[1].y-corner[0].y;
        for(int j=0;j<height;++j){
            auto* row=pixels+(j+corner[0].y)*256*scale+corner[0].x;
            const auto v=(snes?(j/2)*2+1.:j+.5)/height;
            const auto sy=int((kind==car?1.+v:kind==coast?.74*v:v)*(atlas.height/2-2))+1;
            for(int i=0;i<width;++i){
                const double u=(snes?(i/2)*2+1.:i+.5)/width;
                const auto sx=int((kind==car?.105+.79*u:kind==feature?(u-.23)*1.30:u)*atlas.width);
                auto rgb=atlas.pixels[sy*atlas.width+std::clamp(sx,0,int(atlas.width)-1)];
                const double light=kind==feature?(u-.29)*3.1:kind==car?1.:(1.-v)*5.;
                const int a=std::clamp(int(256*light),0,256);
                const auto channel=[&](int bit,int base){return ((((rgb>>bit)&255)*a+base*(256-a))>>8)<<bit;};
                rgb=channel(16,GetRValue(ink))|channel(8,GetGValue(ink))|channel(0,GetBValue(ink));
                if(snes)rgb&=0xf8f8f8;
                row[i]=rgb;
            }
        }
    }
    void finish(Renderer& renderer) const {
        // A 512-wide text layer keeps the XP fraction and long names readable
        // above the pixel art. Expand backwards so the source stays intact.
        if(!hd){
            GdiFlush();
            for(int y=575;y>=0;--y)for(int x=1023;x>=0;--x)
                pixels[(top+y)*1024+x]=pixels[(top+y/2)*1024+x/2];
        }
        overlay(renderer.pause_panel);
        if(!game_xr)renderer.pause_panel.resize(1024*576);
        for(auto& pixel:renderer.pause_panel)if(!pixel)pixel=0xb01e1007;
    }
};
