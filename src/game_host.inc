namespace {
WNDPROC screen_proc=nullptr;
int pause_arrow=0;
bool pause_classic=false;
#ifdef SRF_NAVIGATION_TEST
std::function<void(unsigned,unsigned)> battle_test_input;
#endif
LRESULT CALLBACK game_window_proc(HWND window,UINT message,WPARAM key,LPARAM data) {
#ifdef SRF_NAVIGATION_TEST
    if(message==WM_APP+1 && private_test_desktop()){capture_test_frame=true;return 0;}
    if(message==WM_APP+2 && battle_test_input && private_test_desktop()){
        battle_test_input(unsigned(key),unsigned(data));return 0;
    }
#endif
    if(message==WM_CLOSE){game_closing=true;return 0;}
    if(message==WM_KEYDOWN && !(data&(1L<<30)) && (key==VK_LEFT || key==VK_RIGHT))
        pause_arrow=key==VK_RIGHT?1:-1;
    if(message==WM_KEYDOWN && !(data&(1L<<30)) && key=='V')pause_classic=true;
    if(game_xr && message==WM_KEYDOWN && key==VK_F2){controls.recenter=true;return 0;}
    if(message==WM_KEYDOWN && key==VK_F11)return window_proc(window,message,key,data);
    if(screen_proc)return screen_proc(window,message,key,data);
    return DefWindowProcW(window,message,key,data);
}
LRESULT CALLBACK race_screen_proc(HWND window,UINT message,WPARAM key,LPARAM data) {
    if(message==WM_KEYDOWN && key==VK_ESCAPE){if(!(data&(1L<<30)))controls.back=true;return 0;}
    return window_proc(window,message,key,data);
}
struct GameHost {
    HWND window{};
    std::optional<Renderer> presenter;
    RaceGraphics launch_graphics{};
    RaceLook look{};
    std::array<bool,3> classic{};
    bool island_ui=false;
    bool can_toggle_classic() const {return !game_xr && look!=RaceLook::remastered;}
    ~GameHost(){presenter.reset();if(window)DestroyWindow(window);}
    void open(bool borderless,const RaceGraphics& graphics) {
        launch_graphics=graphics;look=graphics.look;
        classic[unsigned(look)]=graphics.low_raster;
        WNDCLASSW wc{};wc.hInstance=GetModuleHandleW(nullptr);wc.lpfnWndProc=game_window_proc;
        wc.lpszClassName=L"StuntRaceFXGame";wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        if(!RegisterClassW(&wc) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)throw std::runtime_error("Game window registration failed");
        RECT rect{0,0,LONG(controls.width),LONG(controls.height)};
        AdjustWindowRect(&rect,WS_OVERLAPPEDWINDOW,FALSE);
        window=CreateWindowExW(0,wc.lpszClassName,L"Stunt Race FX",WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,
                               rect.right-rect.left,rect.bottom-rect.top,nullptr,nullptr,wc.hInstance,nullptr);
        if(!window)throw std::runtime_error("Cannot open game window");
        if(borderless)SendMessageW(window,WM_KEYDOWN,VK_F11,0);
        GetClientRect(window,&rect);controls.width=rect.right;controls.height=rect.bottom;
        presenter.emplace(window,game_xr?game_xr->device():nullptr,desktop_fps,graphics);
        ShowWindow(window,SW_SHOW);
        if(controls.exclusive_fullscreen)presenter->open_exclusive();
    }
    void switch_style(RaceLook next,bool toggle=false){
        // Each look has its own shaders, render targets and material textures.
        // Recreate only the presenter, keeping the window, XR session and race.
        const bool exclusive=presenter->is_exclusive();
        presenter->detach_window();
        const auto create=[&](RaceLook style,bool low){
            RaceGraphics graphics=style==launch_graphics.look?launch_graphics:RaceGraphics{};
            graphics.look=style;graphics.low_raster=low;
            graphics.drift_effects=launch_graphics.drift_effects;
            presenter.emplace(window,game_xr?game_xr->device():nullptr,desktop_fps,graphics);
            if(exclusive)presenter->open_exclusive();
            look=style;
        };
        const bool low=classic[unsigned(next)]!=toggle;
        try{create(next,low);classic[unsigned(next)]=low;}
        catch(const std::exception& e){
            std::cerr<<"Visual style unavailable: "<<e.what()<<'\n';
            create(look,classic[unsigned(look)]);
        }
        race_camera.enabled=game_xr || look==RaceLook::remastered;
    }
};
struct GameScreen {
    HWND window;
    WNDPROC previous_proc;
    LONG_PTR previous_data;
    explicit GameScreen(GameHost& host,const wchar_t* title,WNDPROC proc,void* data):
        window(host.window),previous_proc(screen_proc),previous_data(GetWindowLongPtrW(window,GWLP_USERDATA)) {
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(data));screen_proc=proc;
        SetWindowTextW(window,title);
        if(GetFocus()==window)SendMessageW(window,WM_SETFOCUS,0,0);
    }
    ~GameScreen(){
        if(GetCapture()==window)ReleaseCapture();
        screen_proc=previous_proc;SetWindowLongPtrW(window,GWLP_USERDATA,previous_data);
    }
};
struct ChoiceInput {
    BootWindowInput keys;
    int click=-1,scroll{};
};
LRESULT CALLBACK choice_proc(HWND window,UINT message,WPARAM key,LPARAM data){
    auto* input=reinterpret_cast<ChoiceInput*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_MOUSEWHEEL){input->scroll-=GET_WHEEL_DELTA_WPARAM(key)/WHEEL_DELTA*24;return 0;}
    if(message==WM_KEYDOWN && (key==VK_PRIOR || key==VK_NEXT)){input->scroll+=key==VK_NEXT?84:-84;return 0;}
    if(message==WM_LBUTTONUP){
        RECT r{};GetClientRect(window,&r);
        const float w=std::min(float(r.right),r.bottom*4.f/3),h=w*.75f;
        if(w>0){
            const float x=(GET_X_LPARAM(data)-(r.right-w)/2)*256/w,y=(GET_Y_LPARAM(data)-(r.bottom-h)/2)*224/h;
            if(y>=184 && y<210 && x>=8 && x<248)input->click=x<128?0:1;
        }
        return 0;
    }
    return boot_window_proc(window,message,key,data);
}
struct ResultBitmap {
    HDC dc=CreateCompatibleDC(nullptr);
    HBITMAP bitmap{};HGDIOBJ old_bitmap{},old_font{};
    HFONT font{},compact_font{};
    uint32_t* pixels{};
    int scale{};
    int count(int rows=224) const {return 256*rows*scale*scale;}
    explicit ResultBitmap(bool hd=false){quality(hd);}
    void quality(bool hd){
        if(scale==(hd?4:1))return;
        if(bitmap){
            SelectObject(dc,old_font);SelectObject(dc,old_bitmap);
            DeleteObject(compact_font);DeleteObject(font);DeleteObject(bitmap);
        }
        scale=hd?4:1;
        BITMAPINFO info{};auto& h=info.bmiHeader;h.biSize=sizeof(h);h.biWidth=256*scale;h.biHeight=-224*scale;h.biPlanes=1;h.biBitCount=32;
        bitmap=CreateDIBSection(dc,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&pixels),nullptr,0);
        font=CreateFontW(hd?-10:-11,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
        compact_font=CreateFontW(hd?-7:-8,0,0,0,hd?FW_SEMIBOLD:FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
        if(!dc || !bitmap || !font)throw std::runtime_error("Cannot create game result surface");
        old_bitmap=SelectObject(dc,bitmap);
        SetMapMode(dc,MM_ANISOTROPIC);SetWindowExtEx(dc,256,224,nullptr);SetViewportExtEx(dc,256*scale,224*scale,nullptr);
        old_font=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);
    }
    void clear(){GdiFlush();std::fill_n(pixels,count(),0u);}
    void tile(int x,int y,uint32_t rgb){
        auto p=pixels+scale*(y*256*scale+x);
        if(scale==1){*p=rgb;return;}
        for(int j=0;j<scale;++j)std::fill_n(p+j*256*scale,scale,rgb);
    }
    void panel(int x,int y,int w,int h,int radius,COLORREF fill){
        auto pen=SelectObject(dc,GetStockObject(NULL_PEN));
        auto brush=SelectObject(dc,GetStockObject(DC_BRUSH));
        SetDCBrushColor(dc,fill);RoundRect(dc,x,y,x+w,y+h,radius*2,radius*2);
        SelectObject(dc,brush);SelectObject(dc,pen);
    }
    void heading(const std::wstring& value,RECT bounds,COLORREF color,int height=14,UINT align=DT_LEFT){
        auto face=CreateFontW(-height,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe UI");
        auto old=SelectObject(dc,face);
        text(value,bounds,align|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS,color);
        SelectObject(dc,old);DeleteObject(face);
    }
    ~ResultBitmap(){SelectObject(dc,old_font);SelectObject(dc,old_bitmap);DeleteObject(compact_font);DeleteObject(font);DeleteObject(bitmap);DeleteDC(dc);}
    void text(const std::wstring& str,RECT rect,UINT flags,COLORREF color){
        SetTextColor(dc,color);DrawTextW(dc,str.c_str(),-1,&rect,flags|DT_NOPREFIX);
    }
    void compact_text(const std::wstring& str,RECT rect,UINT flags,COLORREF color){
        const auto previous=SelectObject(dc,compact_font?compact_font:font);
        text(str,rect,flags,color);
        SelectObject(dc,previous);
    }
    void overlay(std::vector<uint32_t>& layer) const {
        GdiFlush();
        layer.resize(count());
        for(unsigned i=0;i<layer.size();++i){
            const auto c=pixels[i];
            layer[i]=c?0xff000000u|((c&255)<<16)|(c&0xff00)|((c>>16)&255):0;
        }
    }
    void draw(const srf::GameResultPage& page,unsigned choice,int& scroll){
        if(scale>1){
            clear();
            panel(0,0,256,224,0,RGB(10,23,35));
            panel(10,12,236,200,6,RGB(21,41,57));
            compact_text(page.heading,{24,29,230,44},DT_SINGLELINE,RGB(87,227,198));
            heading(page.subtitle,{24,46,234,70},RGB(242,247,253));
            text(page.details,{24,80,231,172},DT_WORDBREAK,RGB(185,206,219));
            for(unsigned i=0;i<2;++i){
                const auto& label=i?page.secondary:page.action;if(label.empty())continue;
                const int x=19+i*111;
                panel(x,181,105,22,4,i==choice?RGB(87,227,198):RGB(36,63,78));
                text(label,{x,181,x+105,203},DT_CENTER|DT_VCENTER|DT_SINGLELINE,i==choice?RGB(10,23,35):RGB(238,247,251));
            }
            GdiFlush();return;
        }
        std::fill_n(pixels,256*224,0xff202020);
        text(page.heading,{10,7,246,26},DT_CENTER,RGB(255,255,255));
        text(page.subtitle,{7,26,249,53},DT_CENTER|DT_WORDBREAK,RGB(211,211,211));
        RECT bounds{10,54,246,181};
        const auto previous=SelectObject(dc,page.compact_details && compact_font?compact_font:font);
        DrawTextW(dc,page.details.c_str(),-1,&bounds,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
        scroll=std::clamp(scroll,0,int(std::max(0L,bounds.bottom-181)));
        SaveDC(dc);IntersectClipRect(dc,10,54,246,181);OffsetRect(&bounds,0,-scroll);
        text(page.details,bounds,DT_LEFT|DT_WORDBREAK,RGB(238,238,238));RestoreDC(dc,-1);
        SelectObject(dc,previous);
        for(unsigned i=0;i<2;++i){
            const auto& label=i?page.secondary:page.action;if(label.empty())continue;
            RECT r{i?130:8,184,i?248:126,210};
            SetDCBrushColor(dc,i==choice?RGB(206,206,206):RGB(66,66,66));FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
            text(label,r,DT_CENTER|DT_SINGLELINE|DT_VCENTER,i==choice?RGB(12,12,12):RGB(255,255,255));
        }
        GdiFlush();
    }
};
// Draw over the frozen driving view so the selected look can be compared in place.
struct PauseMenu {
    enum class Layout { full, style_row };
    GameHost& host;
    Layout layout;
    unsigned held=0xffff;
    bool visible=false;
    explicit PauseMenu(GameHost& owner,Layout mode=Layout::full):host(owner),layout(mode){pause_arrow=0;}
    ~PauseMenu(){if(host.presenter)host.presenter->pause_panel.clear();}
    bool update(bool paused,bool focused,srf::Gamepad* pad){
        const int arrow=std::exchange(pause_arrow,0);
        const bool classic_key=std::exchange(pause_classic,false);
        if(!paused){
            if(visible)host.presenter->pause_panel.clear();
            visible=false;held=0xffff;return false;
        }
        const unsigned buttons=pad?pad->poll_frontend(focused):0;
        const auto press=buttons&~held;held=buttons;
        const int direction=arrow?arrow:(press&0x0100)?1:(press&0x0200)?-1:0;
        const bool toggle=host.can_toggle_classic() && !direction && (classic_key || (press&0x0040));
        const bool change=visible && focused && (direction || toggle);
        if(change)host.switch_style(RaceLook((int(host.look)+direction+3)%3),toggle);
        if(!visible || change)draw();
        visible=true;
        return change;
    }
    void draw(){
        ResultBitmap art;
        std::fill_n(art.pixels,256*224,0u);
        constexpr COLORREF cream=RGB(250,238,202),mint=RGB(112,211,182),gold=RGB(255,188,83);
        const auto bar=[&](int x,int y,int w,int h,COLORREF color){
            RECT area{x,y,x+w,y+h};SetDCBrushColor(art.dc,color);
            FillRect(art.dc,&area,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
        };
        const auto ink=RGB(15,33,43);
        // Flight and watercraft already draw their own pause and restart controls.
        const bool full=layout!=Layout::style_row;
        const int extra=host.can_toggle_classic()?19:0;
        const int top=full?12:158-extra,height=(full?50:25)+extra;
        bar(31,top,194,height,ink);bar(28,top+3,200,height-6,ink);bar(32,top+1,192,2,mint);
        if(full){
            art.text(L"PAUSED",{37,17,110,31},DT_LEFT|DT_SINGLELINE,cream);
            art.compact_text(L"P / Start   Resume",{110,20,219,31},DT_RIGHT|DT_SINGLELINE,mint);
            bar(35,33,186,1,RGB(49,78,84));
        }
        const int y=top+(full?34:13);
        art.text(L"Visual style",{37,y-7,111,y+10},DT_LEFT|DT_SINGLELINE,cream);
        constexpr const wchar_t* names[]{L"SNES",L"N64 Mode",L"Remastered"};
        art.text(names[unsigned(host.look)],{123,y-7,211,y+10},DT_CENTER|DT_SINGLELINE,gold);
        for(int i=0;i<5;++i){
            bar(117+i,y-i,1,2*i+1,mint);bar(217-i,y-i,1,2*i+1,mint);
        }
        if(extra){
            bar(35,y+11,186,1,RGB(49,78,84));
            art.text(L"Classic",{37,y+14,110,y+29},DT_LEFT|DT_SINGLELINE,cream);
            art.text(host.classic[unsigned(host.look)]?L"On":L"Off",{111,y+14,162,y+29},DT_CENTER|DT_SINGLELINE,gold);
            art.text(L"V / Y",{164,y+14,219,y+29},DT_RIGHT|DT_SINGLELINE,mint);
        }
        art.overlay(host.presenter->pause_panel);
    }
};
bool game_result(GameHost& host,srf::GameResultPage page,
                 const std::function<void(unsigned,srf::GameResultPage&)>& navigate={},
                 const std::function<bool()>& interrupted={}){
    if(navigate)navigate(0,page);
    ChoiceInput input;std::wstring caption=L"Stunt Race FX — "+page.heading;
    if(!navigate)caption+=L" — "+page.action;
    wchar_t previous[256]{};GetWindowTextW(host.window,previous,256);
    GameScreen screen(host,caption.c_str(),choice_proc,&input);
    ResultBitmap bitmap(host.island_ui && host.presenter->modern_ui());std::unique_ptr<srf::Gamepad> pad;
    try{pad=std::make_unique<srf::Gamepad>();}catch(const std::exception&){}
    unsigned choice=0,held_before=input.keys.held()|(pad?pad->poll_frontend(game_focused(host.window)):0);
    const auto show_selection=[&]{
        if(navigate)SetWindowTextW(host.window,(L"Stunt Race FX — "+page.subtitle+L" — "+page.heading).c_str());
    };
    show_selection();
    bool accept=false;
    while(!game_closing && !input.keys.quit && !(interrupted && interrupted())){
        unsigned taps=0;
        MSG msg{};
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){
            if(msg.message==WM_QUIT)game_closing=true;
            const auto before=input.keys.held();
            TranslateMessage(&msg);DispatchMessageW(&msg);
            if(msg.hwnd==host.window && msg.message==WM_KEYDOWN && !(msg.lParam&(1L<<30)))
                taps|=input.keys.held()&~before;
        }
        bool focused=game_focused(host.window);
        unsigned held=input.keys.held()|(pad?pad->poll_frontend(focused):0),edges=(held&~held_before)|taps;held_before=held;
        if(focused){
            if(input.keys.escape || (edges&0x4000))break;
            if(!navigate && (edges&0x0800))input.scroll-=24;
            if(!navigate && (edges&0x0400))input.scroll+=24;
            if(navigate && (edges&0x0f00)){navigate(edges,page);show_selection();}
            else if(!page.secondary.empty() && (edges&0x0300))choice^=1;
            if(input.click>=0 && (input.click==0 || !page.secondary.empty())){accept=input.click==0;break;}
            if(edges&0x9080){accept=choice==0;break;}
        }
        bitmap.draw(page,choice,input.scroll);
        if(bitmap.scale>1){
            std::vector<uint32_t> layer;bitmap.overlay(layer);host.presenter->render_course_map(layer);
        }else host.presenter->render_course_map({bitmap.pixels,256*224});
    }
    SetWindowTextW(host.window,previous);
    return accept && !game_closing;
}
bool quick_board(GameHost& host,srf::CourseId& course,srf::PlayerCar& car,bool custom){
    constexpr std::array names{L"Coupe",L"4WD",L"F-Type",L"HILLY",L"CARGO",L"LUNAR ROVER",L"RALLY TRUCK"};
    const unsigned count=unsigned(srf::courses.size()+(custom?srf::custom_courses.size():0)),car_count=custom?unsigned(names.size()):3;
    unsigned index=0,vehicle=unsigned(car);
    const auto selected=[&]{return static_cast<srf::CourseId>(index);};
    while(index+1<count && selected()!=course)++index;
    if(selected()!=course)index=0;
    const auto select=[&](unsigned edge,srf::GameResultPage& page){
        if(edge&0x0100)index=(index+1)%count;
        if(edge&0x0200)index=(index+count-1)%count;
        if(edge&0x0800)vehicle=(vehicle+car_count-1)%car_count;
        if(edge&0x0400)vehicle=(vehicle+1)%car_count;
        const auto name=srf::course_definition(selected()).name;
        page.subtitle=std::wstring(name.begin(),name.end())+L"  /  "+names[vehicle];
        page.details=L"Left / Right    Choose course\r\n";
        page.details+=L"Up / Down    Choose car\r\n";
        page.details+=L"Start / Enter    Race\r\nBack / Esc    Game selection";
    };
    if(!game_result(host,{L"Quick Race",L"",L"",L"Race",L"Game selection"},select))return false;
    course=selected();car=static_cast<srf::PlayerCar>(vehicle);return true;
}

}
