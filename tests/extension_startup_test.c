/* Integration regression: load the actual release DLL without calling its
 * DirectDraw exports. Use an owned test window and local loopback socket only.
 * No game binary, server, credentials or outside network are required. */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>

static HWND owner_;
static unsigned seen_;
static const char* classes[] = {
    "HROFishingHUD", "HROFishingAlbum", "HROCardAlbum", "HROCookingBook",
    "HRODailyAttendance", "HRODailyItemInformation"
};

static BOOL CALLBACK find_extension_windows(HWND window, LPARAM unused) {
    (void)unused;
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (pid != GetCurrentProcessId()) return TRUE;
    char name[64];
    if (!GetClassNameA(window, name, sizeof(name))) return TRUE;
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
    puts("PASS: actual DLL creates all six extension windows without calling DirectDraw exports.");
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
    /* Legacy fishing HUD hides the text in-place, not the whole chat frame. */
    char fishing[128], actual[128];
    int bytes=frame(fishing,"HROFISH|1|10|20|30|0|1|0|100|0;");
    if(!send_all(sender,fishing,bytes) || !wait_bytes(receiver,bytes)) return fail("fishing marker send");
    int n=recv(receiver,actual,sizeof(actual),0);
    if(n!=bytes || actual[4]!=0 || memcmp(actual,fishing,4)) return fail("fishing HUD marker suppression");
    puts("PASS: actual Winsock receive path filters Attendance, Fishing, Fishing Album, Card Album, Cooking and Storage markers; ordinary bytes preserved.");
    closesocket(sender); closesocket(receiver); closesocket(listener);
    WSACleanup();
    /* The extension is process-lifetime, just like the normal RO client.
       Do not unload it while the worker is running. */
    return 0;
}
