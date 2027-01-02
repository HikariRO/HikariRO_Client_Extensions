/* Integration regression: load the actual release DLL without calling its
 * DirectDraw exports. Use an owned test window and local loopback socket only.
 * No game binary, server, credentials or outside network are required. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>

static HWND owner_,equipment_,info_,attendance_;
static unsigned seen_;
static const char* classes[] = {
    "HROFishingHUD", "HROFishingAlbum", "HROCardAlbum", "HROCookingBook",
    "HRODailyAttendance", "HRODailyItemInformation", "HROEquipmentEnhancement"
};

static BOOL CALLBACK find_extension_windows(HWND window, LPARAM unused) {
    (void)unused;
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    char name[64];
    if (!GetClassNameA(window, name, sizeof(name))) return TRUE;
    if (!strcmp(name,"HROEquipmentEnhancement")) equipment_=window;
    if (!strcmp(name,"HRODailyItemInformation")) info_=window;
    if (!strcmp(name,"HRODailyAttendance")) attendance_=window;
    for (unsigned i=0; i<sizeof(classes)/sizeof(classes[0]); ++i)
        if (!strcmp(name, classes[i])) seen_ |= 1u << i;
    return TRUE;
}

static void pump(void) {
    MSG msg;
    while(PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

static int fail(const char* why) {
    fprintf(stderr,"FAIL: %s (Win32=%lu, WSA=%d)\n",why,GetLastError(),WSAGetLastError());
    return 1;
}

/* Ownership alone does not detect the reported overlap. Verify the
 * actual z-order and the absence of the global topmost style. */
static int window_precedes(HWND window,HWND other) {
    for(HWND previous=GetWindow(other,GW_HWNDPREV);previous;previous=GetWindow(previous,GW_HWNDPREV))
        if(previous==window)return 1;
    return 0;
}
static int info_ordered(HWND source) {
    return IsWindowVisible(info_) && GetWindow(info_,GW_OWNER)==source &&
        !(GetWindowLongPtrA(info_,GWL_EXSTYLE)&WS_EX_TOPMOST) && window_precedes(info_,source);
}
static int wait_info_order(HWND source) {
    DWORD start=GetTickCount();
    do {pump();Sleep(25);if(info_ordered(source))return 1;}while(GetTickCount()-start<3000);
    return 0;
}
static int wait_equipment_info(const char* item_name) {
    DWORD start=GetTickCount();char name[128]={0};
    do {
        pump();Sleep(25);
        if(info_ && IsWindowVisible(info_) && GetWindow(info_,GW_OWNER)==equipment_) {
            GetWindowTextA(info_,name,sizeof(name));
            if(!strcmp(name,item_name)&&info_ordered(equipment_))return 1;
        }
    } while(GetTickCount()-start<3000);
    fprintf(stderr,"Item popup expected %s, got %s\n",item_name,name);
    return 0;
}
/* Item viewer input is expressed in its logical 324 x 475 coordinates,
 * even when a small game window scales it down. */
static void click_item_info(int x,int y,int right) {
    RECT area;GetClientRect(info_,&area);UpdateWindow(info_);
    LPARAM pos=MAKELPARAM(x*area.right/324,y*area.bottom/475);
    if(right)SendMessageA(info_,WM_RBUTTONUP,0,pos);
    else {
        SendMessageA(info_,WM_LBUTTONDOWN,MK_LBUTTON,pos);
        SendMessageA(info_,WM_LBUTTONUP,0,pos);
    }
}
static int frame(char* out, const char* marker) {
    int length=4+(int)strlen(marker)+1;
    out[0]=(char)0x8e; out[1]=0;
    out[2]=(char)(length&255); out[3]=(char)(length>>8);
    memcpy(out+4,marker,strlen(marker)+1);
    return length;
}
static int send_all(SOCKET socket, const char* bytes, int length) {
    while(length) {
        int n=send(socket,bytes,length,0);
        if(n<=0) return 0;
        bytes+=n; length-=n;
    }
    return 1;
}
static int wait_bytes(SOCKET socket, unsigned total) {
    DWORD start=GetTickCount();
    do {
        u_long queued=0;
        if(ioctlsocket(socket,FIONREAD,&queued)==SOCKET_ERROR) return 0;
        if(queued>=total) return 1;
        pump(); Sleep(10);
    } while(GetTickCount()-start<5000);
    return 0;
}
static int filtered(SOCKET sender, SOCKET receiver, const char* marker) {
    static const char normal[]="ordinary";
    char packet[512], incoming[512];
    int length=frame(packet,marker);
    memcpy(packet+length,normal,sizeof(normal)); length+=(int)sizeof(normal);
    if(!send_all(sender,packet,length) || !wait_bytes(receiver,length)) return 0;
    int n=recv(receiver,incoming,sizeof(incoming),0);
    if(n!=(int)sizeof(normal) || memcmp(incoming,normal,sizeof(normal))) {
        fprintf(stderr,"Unexpected recv length %d for %s\n",n,marker);
        return 0;
    }
    return 1;
}
static int fragmented_equipment(SOCKET sender,SOCKET receiver) {
    const char* marker="HROEQUIP|R|2|1|7|4170706C79;";
    static const char normal[]="ordinary";
    char packet[512],out[512];
    int length=frame(packet,marker);
    memcpy(packet+length,normal,sizeof(normal));length+=(int)sizeof(normal);
    for(int width=1;width<length-(int)sizeof(normal);++width) {
        if(!send_all(sender,packet,length)||!wait_bytes(receiver,length))return 0;
        int got=0;
        while(got<(int)sizeof(normal)) {
            char buf[512];int n;
            if(width%2) {
                n=recv(receiver,buf,width,0);
            } else {
                WSABUF b[2]={{1,buf},{(ULONG)(width-1),buf+1}};
                DWORD received=0,flags=0;
                if(WSARecv(receiver,b,2,&received,&flags,NULL,NULL))return 0;
                n=(int)received;
            }
            if(n<=0||n>(int)sizeof(normal)-got)return 0;
            memcpy(out+got,buf,n);got+=n;
        }
        if(memcmp(out,normal,sizeof(normal)))return 0;
    }
    return 1;
}
int main(void) {
    WSADATA wsa;
    if(WSAStartup(MAKEWORD(2,2),&wsa)) return fail("WSAStartup");
    owner_=CreateWindowExA(0,"STATIC","HikariRO startup regression fixture",
        WS_OVERLAPPEDWINDOW|WS_VISIBLE, 40,40,640,480,NULL,NULL,GetModuleHandleA(NULL),NULL);
    if(!owner_) return fail("create fixture window");
    ShowWindow(owner_,SW_SHOWNORMAL);
    UpdateWindow(owner_);
    char path[MAX_PATH];
    DWORD length=GetFullPathNameA("ddraw.dll",MAX_PATH,path,NULL);
    if(!length || length>=MAX_PATH) return fail("absolute release DLL path");
    HMODULE module=LoadLibraryExA(path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!module) return fail("load release DLL");
    /* Deliberately never invoke DirectDrawCreateEx or DirectDrawEnumerateExA. */
    DWORD start=GetTickCount();
    unsigned expected=(1u<<(sizeof(classes)/sizeof(classes[0])))-1;
    do {
        pump(); seen_=0;
        EnumWindows(find_extension_windows,0);
        if(seen_==expected) break;
        Sleep(25);
    } while(GetTickCount()-start<10000);
    if(seen_!=expected) {
        for(unsigned i=0;i<sizeof(classes)/sizeof(classes[0]);++i)
            if(!(seen_&(1u<<i))) fprintf(stderr,"Missing window class %s\n",classes[i]);
        return fail("DLL startup without DirectDraw exports");
    }
    puts("PASS: actual DLL creates all seven extension windows without calling DirectDraw exports.");
    SOCKET listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    SOCKET receiver=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    if(listener==INVALID_SOCKET || receiver==INVALID_SOCKET) return fail("loopback socket");
    struct sockaddr_in local={0};
    local.sin_family=AF_INET;
    local.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    int addrlen=sizeof(local);
    if(bind(listener,(struct sockaddr*)&local,sizeof(local)) ||
       getsockname(listener,(struct sockaddr*)&local,&addrlen) ||
       listen(listener,1) || connect(receiver,(struct sockaddr*)&local,sizeof(local)))
        return fail("loopback connection");
    SOCKET sender=accept(listener,NULL,NULL);
    if(sender==INVALID_SOCKET) return fail("accept loopback");
    DWORD timeout=3000;
    if(setsockopt(receiver,SOL_SOCKET,SO_RCVTIMEO,(const char*)&timeout,sizeof(timeout)))
        return fail("receive timeout");
    const char* markers[]={
        "HRODAILY|B|1|20261201|20261231|0|1|1|1;",
        "HRODAILY|R|1|1|501|1|Potion|Potion;",
        "HRODAILY|M|1|1|1|60;",
        "HRODAILY|E|1;",
        "HROALBUM|O;",
        "HROCARD|O;",
        "HROCOOK|O;",
        "HROSTORAGE|O;"
    };
    for(unsigned i=0;i<sizeof(markers)/sizeof(markers[0]);++i) {
        if(!filtered(sender,receiver,markers[i])) return fail("control-frame suppression");
        pump();
    }
    /* Attendance and its shared description must use owned non-topmost
       windows, like equipment. A focus change is not a logical close. */
    SetForegroundWindow(owner_);
    DWORD daily_start=GetTickCount();
    do {pump();Sleep(25);} while(!IsWindowVisible(attendance_)&&GetTickCount()-daily_start<3000);
    if(!IsWindowVisible(attendance_) || GetWindow(attendance_,GW_OWNER)!=owner_ ||
        (GetWindowLongPtrA(attendance_,GWL_EXSTYLE)&WS_EX_TOPMOST))
        return fail("Attendance visible owned non-topmost");
    RECT daily_area;GetClientRect(attendance_,&daily_area);UpdateWindow(attendance_);
    SendMessageA(attendance_,WM_RBUTTONUP,0,MAKELPARAM(daily_area.right*40/526,daily_area.bottom*95/384));
    daily_start=GetTickCount();
    do {pump();Sleep(25);}while(!IsWindowVisible(info_)&&GetTickCount()-daily_start<3000);
    if(!wait_info_order(attendance_))return fail("Attendance item viewer ownership or z-order");
    HWND daily_other=CreateWindowExA(0,"STATIC","Attendance focus fixture",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        720,40,200,180,NULL,NULL,GetModuleHandleA(NULL),NULL);
    if(!daily_other)return fail("Attendance focus fixture");
    SetForegroundWindow(daily_other);
    daily_start=GetTickCount();do {pump();Sleep(25);}while(GetTickCount()-daily_start<500);
    if(!IsWindowVisible(attendance_)||!wait_info_order(attendance_))return fail("Attendance focus loss");
    if(GetForegroundWindow()==daily_other&&!window_precedes(daily_other,info_))
        return fail("Attendance item viewer raised over unrelated foreground window");
    DestroyWindow(daily_other);
    ShowWindow(owner_,SW_MINIMIZE);
    daily_start=GetTickCount();do {pump();Sleep(25);}while(IsWindowVisible(attendance_)&&GetTickCount()-daily_start<3000);
    if(IsWindowVisible(attendance_)||IsWindowVisible(info_))return fail("Attendance minimized");
    ShowWindow(owner_,SW_RESTORE);SetForegroundWindow(owner_);
    daily_start=GetTickCount();do {pump();Sleep(25);}while((!IsWindowVisible(attendance_)||!IsWindowVisible(info_))&&GetTickCount()-daily_start<3000);
    if(!IsWindowVisible(attendance_)||!wait_info_order(attendance_))return fail("Attendance restore");
    SendMessageA(attendance_,WM_CLOSE,0,0);
    if(IsWindowVisible(attendance_)||IsWindowVisible(info_))return fail("Attendance close");
    puts("PASS: Attendance and item viewer are owned non-topmost windows, persist through focus changes, minimize/restore and close together.");
    /* Legacy fishing HUD hides the text in-place, not the whole chat frame. */
    char fishing[128], actual[128];
    int bytes=frame(fishing,"HROFISH|1|10|20|30|0|1|0|100|0;");
    if(!send_all(sender,fishing,bytes) || !wait_bytes(receiver,bytes)) return fail("fishing marker send");
    int n=recv(receiver,actual,sizeof(actual),0);
    if(n!=bytes || actual[4]!=0 || memcmp(actual,fishing,4)) return fail("fishing HUD marker suppression");
    puts("PASS: actual Winsock receive path filters Attendance, Fishing, Fishing Album, Card Album, Cooking and Storage markers; ordinary bytes preserved.");
    /* Regression: even an older emulator's login probe must NEVER
       generate outgoing bytes. Wait beyond the original login delay. */
    if(!filtered(sender,receiver,"HROEQUIP|H|12345678|474D2049636869676F;"))
        return fail("legacy equipment capability record");
    if(!fragmented_equipment(sender,receiver)) return fail("fragmented equipment recv/WSARecv suppression");
    puts("PASS: private equipment frames are hidden across all read sizes and scatter buffers.");
    DWORD idle_start=GetTickCount();
    do {pump();Sleep(25);} while(GetTickCount()-idle_start<2500);
    u_long queued=0;
    if(ioctlsocket(sender,FIONREAD,&queued)||queued)
        return fail("unsolicited equipment login traffic");
    if(IsWindowVisible(equipment_)) return fail("equipment window appeared at login");
    puts("PASS: obsolete equipment login probe produced zero outgoing bytes.");
    const char* equipment_markers[]={
        "HROEQUIP|B|1|1234|2;",
        "HROEQUIP|G|1|2|0;",
        "HROEQUIP|C|1|450172|1|4E6562756C612053756974|456C696769626C65;",
        "HROEQUIP|C|1|450173|0|4E6562756C612041726D6F72|4E6F74206F776E6564;",
        "HROEQUIP|L|1|0|546573742065717569706D656E74;",
        "HROEQUIP|A|1|1|1|2;",
        "HROEQUIP|R|1|1|1|43616E63656C;",
        "HROEQUIP|R|1|1|2|4E6562756C612053756974;",
        "HROEQUIP|E|1|1;"
    };
    for(unsigned i=0;i<sizeof(equipment_markers)/sizeof(equipment_markers[0]);++i)
        if(!filtered(sender,receiver,equipment_markers[i])) return fail("equipment action suppression");
    /* A server-authorized session begins directly, without any ACK.
       Headless/locked runners still verify the private stream. */
    SetForegroundWindow(owner_);
    DWORD gui_start=GetTickCount();
    do {pump();Sleep(25);} while(!IsWindowVisible(equipment_)&&GetTickCount()-gui_start<3000);
    queued=0;
    if(ioctlsocket(sender,FIONREAD,&queued)||queued)
        return fail("unsolicited equipment action traffic");
    if(IsWindowVisible(equipment_)) {
        RECT client;GetClientRect(equipment_,&client);UpdateWindow(equipment_);
        /* Catalogue navigation and inspection send no NPC response. */
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(75,client.bottom-22));
        DWORD list_start=GetTickCount();
        do {pump();Sleep(25);GetClientRect(equipment_,&client);}while(client.bottom<380&&GetTickCount()-list_start<3000);
        if(client.bottom<380)return fail("compatible equipment catalogue open");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(35,110));
        if(!wait_equipment_info("Nebula Armor"))return fail("catalogue item information");
        /* The narrow game fixture forces overlap. Try changing the source
           and popup stacking, then select an already open item again. */
        SetWindowPos(equipment_,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        SetWindowPos(info_,equipment_,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        if(!wait_info_order(equipment_))return fail("catalogue viewer obscured by owner");
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(35,110));
        if(!wait_equipment_info("Nebula Armor"))return fail("catalogue repeat inspection");
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(35,72));
        if(!wait_equipment_info("Nebula Suit"))return fail("catalogue changed inspection");
        RECT source_bounds,viewer_bounds,overlap;
        GetWindowRect(equipment_,&source_bounds);GetWindowRect(info_,&viewer_bounds);
        if(!IntersectRect(&overlap,&source_bounds,&viewer_bounds)||!info_ordered(equipment_))
            return fail("catalogue overlap fixture or viewer ordering");
        SendMessageA(info_,WM_CLOSE,0,0);
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("catalogue sent traffic");
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(60,client.bottom-22));
        list_start=GetTickCount();
        do {pump();Sleep(25);GetClientRect(equipment_,&client);}while(client.bottom>300&&GetTickCount()-list_start<3000);
        if(client.bottom>300)return fail("catalogue Back");
        UpdateWindow(equipment_);
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("catalogue Back sent traffic");
        /* Cancel is ordinal 1 but isn't shown; the first visible row must
           send ordinal 2 (Nebula), not the displayed row number. */
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,75));
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-60,client.bottom-22));
        if(!wait_bytes(sender,7)) return fail("equipment graphical selection");
        unsigned char choose[16];
        n=recv(sender,(char*)choose,sizeof(choose),0);
        const unsigned char expected_choose[]={0xb8,0,0xd2,4,0,0,2};
        if(n!=7||memcmp(choose,expected_choose,7))return fail("equipment hidden-row ordinal");
        /* Direct confirmation: click only the footer; no Confirm row
           selection is necessary and no traffic is sent before that click. */
        const char* confirm[]={
            "HROEQUIP|L|1|0|436865636B20636F7374;",
            "HROEQUIP|A|1|2|1|2;",
            "HROEQUIP|R|1|2|1|436F6E6669726D;",
            "HROEQUIP|R|1|2|2|43616E63656C;",
            "HROEQUIP|E|1|2;"
        };
        for(unsigned i=0;i<sizeof(confirm)/sizeof(confirm[0]);++i)
            if(!filtered(sender,receiver,confirm[i]))return fail("equipment confirmation stream");
        DWORD step_start=GetTickCount();
        do {pump();Sleep(25);GetClientRect(equipment_,&client);}while(client.bottom<300&&GetTickCount()-step_start<3000);
        if(client.bottom<300)return fail("confirmation screen");
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("automatic confirmation");
        GetClientRect(equipment_,&client);UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-60,client.bottom-22));
        if(!wait_bytes(sender,7))return fail("direct confirmation response");
        n=recv(sender,(char*)choose,sizeof(choose),0);
        const unsigned char expected_confirm[]={0xb8,0,0xd2,4,0,0,1};
        if(n!=7||memcmp(choose,expected_confirm,7))return fail("confirmation ordinal");
        const char* result[]={"HROEQUIP|L|1|0|53756363657373;","HROEQUIP|A|1|3|3|0;","HROEQUIP|E|1|3;"};
        for(unsigned i=0;i<sizeof(result)/sizeof(result[0]);++i)
            if(!filtered(sender,receiver,result[i]))return fail("equipment result stream");
        step_start=GetTickCount();
        do {pump();Sleep(25);GetClientRect(equipment_,&client);}while(client.bottom>200&&GetTickCount()-step_start<3000);
        if(client.bottom>200)return fail("compact result");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-18,15));
        if(!wait_bytes(sender,6))return fail("result titlebar close");
        n=recv(sender,(char*)choose,sizeof(choose),0);
        const unsigned char expected_close[]={0x46,1,0xd2,4,0,0};
        if(n!=6||memcmp(choose,expected_close,6))return fail("result close packet");
        step_start=GetTickCount();
        do {pump();Sleep(25);}while(IsWindowVisible(equipment_)&&GetTickCount()-step_start<3000);
        if(IsWindowVisible(equipment_))return fail("result did not close");
        /* A no-eligible-equipment result opens the catalogue automatically
           and has only the ordinary close response, never Apply. */
        const char* empty_catalog[]={
            "HROEQUIP|B|99|1234|1;","HROEQUIP|G|99|2|1;",
            "HROEQUIP|C|99|450172|0|4E6562756C612053756974|4E6F74206F776E6564;",
            "HROEQUIP|C|99|450173|2|4E6562756C612041726D6F72|556E6571756970;",
            "HROEQUIP|L|99|0|4E6F20656C696769626C652065717569706D656E74;",
            "HROEQUIP|A|99|1|3|0;","HROEQUIP|E|99|1;"
        };
        for(unsigned i=0;i<sizeof(empty_catalog)/sizeof(empty_catalog[0]);++i)
            if(!filtered(sender,receiver,empty_catalog[i]))return fail("empty catalogue stream");
        step_start=GetTickCount();
        do {pump();Sleep(25);GetClientRect(equipment_,&client);}while((!IsWindowVisible(equipment_)||client.bottom<380)&&GetTickCount()-step_start<3000);
        if(!IsWindowVisible(equipment_)||client.bottom<380)return fail("automatic catalogue");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(40,100));
        if(!wait_equipment_info("Nebula Suit"))return fail("empty catalogue inspection");
        /* Raising the underlying window must not obscure an open viewer.
           The existing read-only catalogue still has no extra reply. */
        SetWindowPos(equipment_,HWND_TOP,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        if(!wait_info_order(equipment_))return fail("empty catalogue viewer z-order");
        SendMessageA(info_,WM_CLOSE,0,0);
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("empty catalogue sent traffic");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-60,client.bottom-22));
        if(!wait_bytes(sender,6))return fail("empty catalogue OK");
        n=recv(sender,(char*)choose,sizeof(choose),0);
        if(n!=6||memcmp(choose,expected_close,6))return fail("empty catalogue close only");
        step_start=GetTickCount();do {pump();Sleep(25);}while(IsWindowVisible(equipment_)&&GetTickCount()-step_start<3000);
        if(IsWindowVisible(equipment_))return fail("catalogue still visible");
        puts("PASS: compatibility catalogue opens locally, inspects unavailable items, Back preserves action ordinal, no-eligible result opens close-only list.");
        /* A new server advertises read-only queries explicitly. Clicking
           a missing equipment name emits only the 22-byte query, never
           a native select/Apply or close. Right click remains item info. */
        const char* consult[]={
            "HROEQUIP|B|100|1234|1;","HROEQUIP|G|100|1|1;",
            "HROEQUIP|C|100|450172|0|4E6562756C612053756974|4E6F74206F776E6564;",
            "HROEQUIP|F|100|1;","HROEQUIP|A|100|1|3|0;","HROEQUIP|E|100|1;"
        };
        for(unsigned i=0;i<sizeof(consult)/sizeof(consult[0]);++i)
            if(!filtered(sender,receiver,consult[i]))return fail("consultation catalogue");
        step_start=GetTickCount();
        do {pump();Sleep(25);GetClientRect(equipment_,&client);}while((!IsWindowVisible(equipment_)||client.bottom<380)&&GetTickCount()-step_start<3000);
        if(!IsWindowVisible(equipment_)||client.bottom<380)return fail("consultation visible");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_RBUTTONUP,0,MAKELPARAM(80,100));
        if(!wait_equipment_info("Nebula Suit"))return fail("consultation right-click preserves item information");
        SendMessageA(info_,WM_CLOSE,0,0);
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("consultation right-click sent traffic");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(80,100));
        if(!wait_bytes(sender,22))return fail("catalogue detail query");
        unsigned char query[22];n=recv(sender,(char*)query,sizeof(query),0);
        const unsigned char expected_query[]={0xfe,0x0c,100,0,0,0,1,0,0,0,0x7c,0xde,0x06,0x00,0,0,0,0};
        if(n!=22||memcmp(query,expected_query,sizeof(expected_query)))return fail("catalogue query fields");
        unsigned req=(unsigned)query[18]|((unsigned)query[19]<<8)|((unsigned)query[20]<<16)|((unsigned)query[21]<<24);
        char detail_record[180];
        snprintf(detail_record,sizeof(detail_record),"HROEQUIP|Q|100|%u|1|450172|0|1|1;",req);
        if(!filtered(sender,receiver,detail_record))return fail("catalogue detail heading");
        snprintf(detail_record,sizeof(detail_record),"HROEQUIP|D|100|%u|450173|526573756C743A204E6562756C612041726D6F72;",req);
        if(!filtered(sender,receiver,detail_record))return fail("catalogue detail result");
        snprintf(detail_record,sizeof(detail_record),"HROEQUIP|Z|100|%u;",req);
        if(!filtered(sender,receiver,detail_record))return fail("catalogue detail end");
        step_start=GetTickCount();do {pump();Sleep(25);GetClientRect(equipment_,&client);}while(GetTickCount()-step_start<400);
        UpdateWindow(equipment_);
        int query_icon_x=client.right>=580?client.right*42/100+25:25;
        SendMessageA(equipment_,WM_RBUTTONUP,0,MAKELPARAM(query_icon_x,95));
        if(!wait_equipment_info("Result: Nebula Armor"))return fail("catalogue detail material/result inspection");
        SendMessageA(info_,WM_CLOSE,0,0);
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("catalogue detail inspection sent traffic");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-60,client.bottom-22));
        if(!wait_bytes(sender,6))return fail("consultation OK");
        n=recv(sender,(char*)choose,sizeof(choose),0);
        if(n!=6||memcmp(choose,expected_close,6))return fail("consultation preserved close-only route");
        step_start=GetTickCount();do {pump();Sleep(25);}while(IsWindowVisible(equipment_)&&GetTickCount()-step_start<3000);
        if(IsWindowVisible(equipment_))return fail("consultation still visible");
        puts("PASS: missing equipment requests read-only details, result inspection remains local and OK closes the original action.");
        /* Single-window YAML mode: two targets, one shared preview,
           no outgoing packet when either row is selected locally. */
        const char* inline_page[]={
            "HROEQUIP|B|2|1234|2;",
            "HROEQUIP|K|2;",
            "HROEQUIP|L|2|0|4048524F4551323A424547494E;",
            "HROEQUIP|L|2|0|4048524F4551323A52414E474553;",
            "HROEQUIP|L|2|0|43757272656E742072616E646F6D206F7074696F6E733A;",
            "HROEQUIP|L|2|0|41544B3A203132;",
            "HROEQUIP|L|2|0|436F6E666967757265642072616E646F6D206F7074696F6E20736C6F74733A2032;",
            "HROEQUIP|L|2|0|506F737369626C6520626F6E7573657320286E6F7420612067756172616E7465656420636F6D62696E6174696F6E293A;",
            "HROEQUIP|L|2|0|41544B3A20333020746F203630;",
            "HROEQUIP|L|2|0|416C6C2070726576696F75732072616E646F6D206F7074696F6E732077696C6C206265207265706C616365642E;",
            "HROEQUIP|L|2|0|436F6E73756D65732031206465766963652E;",
            "HROEQUIP|L|2|0|4048524F4551323A454E44;",
            "HROEQUIP|I|2|2|450172;",
            "HROEQUIP|I|2|3|450173;",
            "HROEQUIP|A|2|1|1|3;",
            "HROEQUIP|R|2|1|1|43616E63656C;",
            "HROEQUIP|R|2|1|2|4170706C7920746F204E6562756C612053756974206F66204C75636B;",
            "HROEQUIP|R|2|1|3|4170706C7920746F204E6562756C612041726D6F72;",
            "HROEQUIP|E|2|1;"
        };
        for(unsigned i=0;i<sizeof(inline_page)/sizeof(inline_page[0]);++i)
            if(!filtered(sender,receiver,inline_page[i]))return fail("inline preview stream");
        step_start=GetTickCount();
        do {pump();Sleep(25);GetClientRect(equipment_,&client);}while((!IsWindowVisible(equipment_)||client.bottom<300)&&GetTickCount()-step_start<3000);
        if(!IsWindowVisible(equipment_)||client.bottom<300)return fail("inline preview window");
        UpdateWindow(equipment_);
        /* Apply before selecting a row must do nothing. */
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-60,client.bottom-22));
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,75));
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,107));
        step_start=GetTickCount();do {pump();Sleep(25);}while(GetTickCount()-step_start<150);
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("inline selection sent traffic");
        RECT same;GetClientRect(equipment_,&same);
        if(!IsWindowVisible(equipment_)||same.right!=client.right||same.bottom!=client.bottom)
            return fail("inline selection changed window");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-60,client.bottom-22));
        if(!wait_bytes(sender,7))return fail("single Apply response");
        n=recv(sender,(char*)choose,sizeof(choose),0);
        const unsigned char expected_inline[]={0xb8,0,0xd2,4,0,0,3};
        if(n!=7||memcmp(choose,expected_inline,7))return fail("single Apply selected wrong target");
        /* Direct operation returns the ordinary result, never a second
           Confirm menu. A second packet must not be sent automatically. */
        const char* inline_result[]={"HROEQUIP|L|2|0|53756363657373;","HROEQUIP|A|2|2|3|0;","HROEQUIP|E|2|2;"};
        for(unsigned i=0;i<sizeof(inline_result)/sizeof(inline_result[0]);++i)
            if(!filtered(sender,receiver,inline_result[i]))return fail("inline result stream");
        step_start=GetTickCount();
        do {pump();Sleep(25);GetClientRect(equipment_,&client);}while(client.bottom>200&&GetTickCount()-step_start<3000);
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued||client.bottom>200)
            return fail("unexpected inline second action");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-18,15));
        if(!wait_bytes(sender,6))return fail("inline result close");
        n=recv(sender,(char*)choose,sizeof(choose),0);
        if(n!=6||memcmp(choose,expected_close,6))return fail("inline result close packet");
        step_start=GetTickCount();do {pump();Sleep(25);}while(IsWindowVisible(equipment_)&&GetTickCount()-step_start<3000);
        if(IsWindowVisible(equipment_))return fail("inline result did not close");
        /* Grouped enchantments: the left equipment and right result
           are local selections; only Apply sends the original ordinal. */
        const char* grouped_page[]={
            "HROEQUIP|B|4|1234|1;",
            "HROEQUIP|K|4;",
            "HROEQUIP|L|4|0|4048524F4551343A424547494E;",
            "HROEQUIP|L|4|0|4048524F4551343A524F573A323A3238;",
            "HROEQUIP|L|4|450172|506F776572205369676E6574206F662053746172;",
            "HROEQUIP|L|4|0|436F73743A2031207820467261676D656E74;",
            "HROEQUIP|L|4|0|4048524F4551343A454E44524F57;",
            "HROEQUIP|I|4|2|310001;",
            "HROEQUIP|S|4|450172|2;",
            "HROEQUIP|V|4|2|450172|2|15|0|0|42424241|0|0|42424244|0;",
            "HROEQUIP|L|4|0|4048524F4551343A524F573A333A3238;",
            "HROEQUIP|L|4|450172|506F776572205369676E6574206F662053746172;",
            "HROEQUIP|L|4|0|436F73743A2032207820467261676D656E74;",
            "HROEQUIP|L|4|0|4048524F4551343A454E44524F57;",
            "HROEQUIP|I|4|3|310002;",
            "HROEQUIP|L|4|0|4048524F4551343A524F573A343A3239;",
            "HROEQUIP|L|4|450172|506F776572205369676E6574206F662053746172;",
            "HROEQUIP|L|4|310003|526573756C743A205370656564;",
            "HROEQUIP|L|4|501|436F73743A2033207820506F74696F6E;",
            "HROEQUIP|L|4|0|4048524F4551343A454E44524F57;",
            "HROEQUIP|I|4|4|310003;",
            "HROEQUIP|L|4|0|4048524F4551343A454E44;",
            "HROEQUIP|A|4|1|1|4;",
            "HROEQUIP|R|4|1|1|43616E63656C;",
            "HROEQUIP|R|4|1|2|4170706C7920746F204D6574746C65;",
            "HROEQUIP|R|4|1|3|4170706C7920746F205370656C6C;",
            "HROEQUIP|R|4|1|4|4170706C7920746F205370656564;",
            "HROEQUIP|E|4|1;",
        };
        for(unsigned i=0;i<sizeof(grouped_page)/sizeof(grouped_page[0]);++i)
            if(!filtered(sender,receiver,grouped_page[i]))return fail("grouped enchant stream");
        step_start=GetTickCount();
        do {pump();Sleep(25);GetClientRect(equipment_,&client);}while((!IsWindowVisible(equipment_)||client.bottom<390)&&GetTickCount()-step_start<3000);
        if(!IsWindowVisible(equipment_)||client.bottom<390)return fail("grouped enchant window");
        if(GetWindow(equipment_,GW_OWNER)!=owner_||(GetWindowLongPtrA(equipment_,GWL_EXSTYLE)&WS_EX_TOPMOST))
            return fail("equipment window ownership or topmost");
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-60,client.bottom-22));
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,75));
        if(!wait_equipment_info("Power Signet of Star"))return fail("equipment item information");
        /* Two physical card slots, empty third field and occupied fourth
           field. Inspect either occupied socket without sending a menu reply.
           Back restores the exact original row, not another same-ID copy. */
        click_item_info(185,143,0);
        if(!wait_equipment_info("Power Signet of Star"))return fail("empty third socket changed selection");
        click_item_info(123,143,1);
        if(!wait_equipment_info("Item 42424241"))return fail("card socket right-click inspection");
        click_item_info(267,13,0);
        if(!wait_equipment_info("Power Signet of Star"))return fail("back from card socket");
        click_item_info(216,143,0);
        if(!wait_equipment_info("Item 42424244"))return fail("fourth enchant socket left-click inspection");
        click_item_info(267,13,0);
        if(!wait_equipment_info("Power Signet of Star"))return fail("back from enchant socket");
        click_item_info(37,210,0);
        if(!wait_equipment_info("Item 42424241"))return fail("card socket description link");
        click_item_info(267,13,0);
        if(!wait_equipment_info("Power Signet of Star"))return fail("back from socket description");
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("socket inspection sent traffic");
        puts("PASS: empty slots are inert; card/enchant icon and text inspection with Back preserve the original item and emit no traffic.");
        SendMessageA(info_,WM_CLOSE,0,0);
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-80,107));
        // Switching equipment must clear the prior result selection.
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(30,107));
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-60,client.bottom-22));
        step_start=GetTickCount();do {pump();Sleep(25);}while(GetTickCount()-step_start<150);
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("grouped selection sent traffic");
        UpdateWindow(equipment_);
        int icon_x=client.right*46/100+25;
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(icon_x,75));
        if(!wait_equipment_info("Speed"))return fail("enchantment item information");
        SendMessageA(info_,WM_CLOSE,0,0);
        UpdateWindow(equipment_);
        int detail_y=57+(client.bottom-42-8-57)*63/100+22+13;
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(icon_x,detail_y));
        if(!wait_equipment_info("Result: Speed"))return fail("result item information");
        SendMessageA(info_,WM_CLOSE,0,0);
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_RBUTTONUP,0,MAKELPARAM(icon_x,detail_y+32));
        if(!wait_equipment_info("Cost: 3 x Potion"))return fail("material item information");
        queued=0;if(ioctlsocket(sender,FIONREAD,&queued)||queued)return fail("item inspection sent traffic");
        // Leave the menu open past the old 45-second client and 60-second
        // server deadlines. The actual DLL must still submit the same ordinal.
        step_start=GetTickCount();
        do {pump();Sleep(100);}while(GetTickCount()-step_start<65000u);
        if(!IsWindowVisible(equipment_)||!IsWindowVisible(info_))return fail("idle equipment/item popup closed");
        SendMessageA(info_,WM_CLOSE,0,0);
        puts("PASS: equipment, enchantment, result and material inspections send no traffic; menu and description remain open after 65 seconds.");
        HWND other=CreateWindowExA(0,"STATIC","Other application fixture",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
            720,40,200,180,NULL,NULL,GetModuleHandleA(NULL),NULL);
        if(!other)return fail("other window fixture");
        SetForegroundWindow(other);
        step_start=GetTickCount();do {pump();Sleep(25);}while(GetTickCount()-step_start<400);
        if(GetForegroundWindow()==other&&!IsWindowVisible(equipment_))return fail("equipment hidden on loss of focus");
        DestroyWindow(other);
        SetForegroundWindow(owner_);
        UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-60,client.bottom-22));
        if(!wait_bytes(sender,7))return fail("grouped Apply response");
        n=recv(sender,(char*)choose,sizeof(choose),0);
        const unsigned char expected_grouped[]={0xb8,0,0xd2,4,0,0,4};
        if(n!=7||memcmp(choose,expected_grouped,7))return fail("grouped exact ordinal");
        if(!filtered(sender,receiver,"HROEQUIP|X|4;"))return fail("grouped session end");
        step_start=GetTickCount();do {pump();Sleep(25);}while(IsWindowVisible(equipment_)&&GetTickCount()-step_start<3000);
        if(IsWindowVisible(equipment_))return fail("grouped session still visible");
        puts("PASS: grouped Enchant window uses distinct equipment and result selections, exact ordinal, and non-topmost ownership.");
        /* Ordinary visual menus retain native titlebar cancellation;
           there is no footer Cancel button anymore. */
        const char* reopen[]={"HROEQUIP|B|3|1234|2;","HROEQUIP|A|3|1|1|2;",
            "HROEQUIP|R|3|1|1|43616E63656C;","HROEQUIP|R|3|1|2|4E6562756C61;","HROEQUIP|E|3|1;"};
        for(unsigned i=0;i<sizeof(reopen)/sizeof(reopen[0]);++i)
            if(!filtered(sender,receiver,reopen[i]))return fail("reopen equipment menu");
        step_start=GetTickCount();do {pump();Sleep(25);}while(!IsWindowVisible(equipment_)&&GetTickCount()-step_start<3000);
        if(!IsWindowVisible(equipment_))return fail("reopened equipment window");
        GetClientRect(equipment_,&client);UpdateWindow(equipment_);
        SendMessageA(equipment_,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(client.right-18,15));
        if(!wait_bytes(sender,7))return fail("equipment cancel response");
        n=recv(sender,(char*)choose,sizeof(choose),0);
        const unsigned char expected_cancel[]={0xb8,0,0xd2,4,0,0,255};
        if(n!=7||memcmp(choose,expected_cancel,7))return fail("equipment cancel packet");
        step_start=GetTickCount();do {pump();Sleep(25);}while(IsWindowVisible(equipment_)&&GetTickCount()-step_start<3000);
        if(IsWindowVisible(equipment_))return fail("cancel did not close");
        puts("PASS: actual equipment window preserves legacy confirmation and one-window YAML preview; only Apply sends the selected target, X cancels.");
    } else puts("Equipment GUI click skipped: runner did not grant foreground visibility.");
    puts("PASS: actual equipment control records, passive login, and ordinary bytes preserved.");
    closesocket(sender); closesocket(receiver); closesocket(listener);
    WSACleanup();
    /* The extension is process-lifetime, just like the normal RO client.
       Do not unload it while the worker is running. */
    return 0;
}
