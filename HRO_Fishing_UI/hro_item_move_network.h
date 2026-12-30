#ifndef HRO_ITEM_MOVE_NETWORK_H
#define HRO_ITEM_MOVE_NETWORK_H
#include "hro_item_move_cache.h"
#include <wchar.h>

/* Do not insert or remove any bytes on the native game socket. An independent
 * short-lived connection uses the verified, already connected map peer.
 * No DNS, API, separate listening port, or new executable address is needed. */
#define HRO_IM_REFRESH_MS 300000u
#define HRO_IM_RETRY_MS 30000u
#define HRO_IM_DEADLINE_MS 8000u

typedef struct HroImSession {
    SOCKET game_socket;
    struct sockaddr_in peer;
    uint32_t aid,cid,token;
    uint32_t generation;
    int ready;
} HroImSession;
static SRWLOCK hro_im_lock_=SRWLOCK_INIT;
static volatile LONG hro_im_supported_;
static HroImSession hro_im_session_={INVALID_SOCKET};
static HANDLE hro_im_event_;

static int hro_im_paths(wchar_t* dir,wchar_t* path,wchar_t* backup) {
    wchar_t root[MAX_PATH];
    DWORD n=GetModuleFileNameW(NULL,root,MAX_PATH);
    if (!n || n>=MAX_PATH) return 0;
    wchar_t* slash=wcsrchr(root,L'\\');
    if (!slash) return 0;
    *slash=0;
    if (wcslen(root)+48u>=MAX_PATH) return 0;
    if (swprintf_s(dir,MAX_PATH,L"%ls\\data",root)<0 ||
        swprintf_s(path,MAX_PATH,L"%ls\\itemmoveinfov5.txt",dir)<0 ||
        swprintf_s(backup,MAX_PATH,L"%ls\\itemmoveinfov5.hro-original.txt",dir)<0) return 0;
    DWORD attrs=GetFileAttributesW(dir);
    if (attrs==INVALID_FILE_ATTRIBUTES) {
        if (!CreateDirectoryW(dir,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS) return 0;
        attrs=GetFileAttributesW(dir);
    }
    return attrs!=INVALID_FILE_ATTRIBUTES && (attrs&FILE_ATTRIBUTE_DIRECTORY) &&
        !(attrs&FILE_ATTRIBUTE_REPARSE_POINT);
}
static int hro_im_regular_or_missing(const wchar_t* path) {
    DWORD attrs=GetFileAttributesW(path);
    if (attrs==INVALID_FILE_ATTRIBUTES) return GetLastError()==ERROR_FILE_NOT_FOUND;
    return !(attrs&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY));
}
static uint64_t hro_im_file_revision(const wchar_t* path) {
    if (!hro_im_regular_or_missing(path)) return 0;
    FILE* f=NULL;
    if (_wfopen_s(&f,path,L"rt") || !f) return 0;
    uint64_t revision=hro_im_read_cache(f);
    fclose(f);
    return revision;
}
static int hro_im_session_is_current(const HroImSession* s) {
    AcquireSRWLockShared(&hro_im_lock_);
    int same=hro_im_session_.ready && hro_im_session_.generation==s->generation &&
        hro_im_session_.game_socket==s->game_socket;
    ReleaseSRWLockShared(&hro_im_lock_);
    return same;
}
static int hro_im_install(const HroImSession* s,const wchar_t* dir,const wchar_t* path,
    const wchar_t* backup,const unsigned char* data,uint32_t count,uint64_t revision) {
    if (!hro_im_session_is_current(s) || !hro_im_regular_or_missing(path) ||
        !hro_im_regular_or_missing(backup)) return 0;
    wchar_t temp[MAX_PATH];
    if (!GetTempFileNameW(dir,L"HMI",0,temp)) return 0;
    FILE* f=NULL;
    int ok=!_wfopen_s(&f,temp,L"wt") && f;
    if (ok) ok=hro_im_write_cache(f,data,count,revision);
    if (f && fclose(f)!=0) ok=0;
    if (ok) ok=hro_im_file_revision(temp)==revision;
    // Keep an untouched first copy of any pre-extension native file.
    if (ok && GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES && !hro_im_file_revision(path) &&
        GetFileAttributesW(backup)==INVALID_FILE_ATTRIBUTES) {
        if (!CopyFileW(path,backup,TRUE) && GetLastError()!=ERROR_FILE_EXISTS) ok=0;
    }
    if (ok && hro_im_session_is_current(s) && hro_im_regular_or_missing(path))
        ok=MoveFileExW(temp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
    else ok=0;
    if (!ok) DeleteFileW(temp);
    return ok;
}
static int hro_im_wait_socket(SOCKET socket,int writing,ULONGLONG deadline) {
    ULONGLONG now=GetTickCount64();
    if (now>=deadline) return 0;
    DWORD left=(DWORD)(deadline-now);
    fd_set fds; FD_ZERO(&fds); FD_SET(socket,&fds);
    struct timeval tv={(long)(left/1000u),(long)((left%1000u)*1000u)};
    return select(0,writing?NULL:&fds,writing?&fds:NULL,NULL,&tv)>0;
}
static int hro_im_io(SOCKET socket,unsigned char* data,size_t n,int writing,ULONGLONG deadline) {
    while (n) {
        if (!hro_im_wait_socket(socket,writing,deadline)) return 0;
        int chunk=(int)(n>8192?8192:n);
        int got=writing ? send(socket,(const char*)data,chunk,0) : recv(socket,(char*)data,chunk,0);
        if (got==SOCKET_ERROR && WSAGetLastError()==WSAEWOULDBLOCK) continue;
        if (got<=0) return 0;
        data+=got; n-=(size_t)got;
    }
    return 1;
}
static int hro_im_connect(SOCKET socket,const struct sockaddr_in* peer,ULONGLONG deadline) {
    u_long nonblocking=1;
    if (ioctlsocket(socket,FIONBIO,&nonblocking)!=0) return 0;
    if (connect(socket,(const struct sockaddr*)peer,sizeof(*peer))==0) return 1;
    int err=WSAGetLastError();
    if (err!=WSAEWOULDBLOCK && err!=WSAEINPROGRESS) return 0;
    if (!hro_im_wait_socket(socket,1,deadline)) return 0;
    int result=0, len=sizeof(result);
    return getsockopt(socket,SOL_SOCKET,SO_ERROR,(char*)&result,&len)==0 && result==0;
}
/* Returns 2 for synced/current, 1 for a server-directed retry, 0 for failure.
 * No data is published before length, sorted unique rows and revision match. */
static int hro_im_sync(const HroImSession* s) {
    wchar_t dir[MAX_PATH],path[MAX_PATH],backup[MAX_PATH];
    if (!hro_im_paths(dir,path,backup)) return 0;
    uint64_t local=hro_im_file_revision(path);
    SOCKET socket=WSASocketW(AF_INET,SOCK_STREAM,IPPROTO_TCP,NULL,0,0);
    if (socket==INVALID_SOCKET) return 0;
    unsigned char req[HRO_IM_REQUEST],resp[HRO_IM_RESPONSE];
    unsigned char* data=NULL;
    int result=0;
    ULONGLONG deadline=GetTickCount64()+HRO_IM_DEADLINE_MS;
    hro_im_request(req,s->aid,s->cid,s->token,local);
    int sent=hro_im_connect(socket,&s->peer,deadline) && hro_im_io(socket,req,sizeof(req),1,deadline);
    SecureZeroMemory(req,sizeof(req));
    if (sent && hro_im_io(socket,resp,sizeof(resp),0,deadline) && hro_im_response_valid(resp)) {
        uint32_t status=hro_im_get32(resp+8),count=hro_im_get32(resp+12);
        uint64_t revision=hro_im_get64(resp+16);
        if (status==HRO_IM_RETRY) result=1;
        else if (status==HRO_IM_UNCHANGED) result=local && local==revision ? 2:0;
        else {
            size_t bytes=(size_t)count*HRO_IM_ENTRY;
            if (bytes) data=(unsigned char*)HeapAlloc(GetProcessHeap(),0,bytes);
            if ((!bytes || data) && (!bytes || hro_im_io(socket,data,bytes,0,deadline)) &&
                hro_im_entries_valid(data,count,revision) &&
                hro_im_install(s,dir,path,backup,data,count,revision)) result=2;
        }
    }
    if (data) HeapFree(GetProcessHeap(),0,data);
    closesocket(socket);
    return result;
}
static DWORD WINAPI hro_im_worker(void* unused) {
    (void)unused;
    DWORD delay=INFINITE, failures=0;
    uint32_t previous=0;
    for (;;) {
        WaitForSingleObject(hro_im_event_,delay);
        AcquireSRWLockShared(&hro_im_lock_);
        HroImSession current=hro_im_session_;
        ReleaseSRWLockShared(&hro_im_lock_);
        if (!current.ready) { delay=INFINITE; SecureZeroMemory(&current,sizeof(current)); continue; }
        if (current.generation!=previous) {
            previous=current.generation; failures=0;
            // LOADENDACK was just sent; allow the normal map login to finish first.
            if (WaitForSingleObject(hro_im_event_,1500)==WAIT_OBJECT_0) {
                SecureZeroMemory(&current,sizeof(current)); delay=0; continue;
            }
        }
        int result=hro_im_session_is_current(&current) ? hro_im_sync(&current) : 0;
        SecureZeroMemory(&current,sizeof(current));
        if (result==2) { failures=0; delay=HRO_IM_REFRESH_MS; }
        else if (result==1) { delay=HRO_IM_RETRY_MS; }
        else { ++failures; delay=failures<2 ? HRO_IM_RETRY_MS : INFINITE; }
    }
}
static void hro_im_disconnected(SOCKET socket) {
    AcquireSRWLockExclusive(&hro_im_lock_);
    if (socket==hro_im_session_.game_socket) {
        uint32_t generation=hro_im_session_.generation+1;
        SecureZeroMemory(&hro_im_session_,sizeof(hro_im_session_));
        hro_im_session_.generation=generation; hro_im_session_.game_socket=INVALID_SOCKET;
        if (hro_im_event_) SetEvent(hro_im_event_);
    }
    ReleaseSRWLockExclusive(&hro_im_lock_);
}
/* Only a verified 20250604 client and an exact, successfully sent map-entry
 * frame are accepted. No packet replay, no scanning chat, no pointer guesses. */
static void hro_im_observe_send(SOCKET socket,const char* data,int n) {
    if (!hro_im_supported_ || !data || (n!=23 && n!=2)) return;
    const unsigned char* p=(const unsigned char*)data;
    if (n==23 && p[0]==0x36 && p[1]==0x04 && p[22]<=1 &&
        hro_im_get32(p+2) && hro_im_get32(p+6)) {
        struct sockaddr_in peer={0}; int len=sizeof(peer);
        if (getpeername(socket,(struct sockaddr*)&peer,&len)!=0 || peer.sin_family!=AF_INET) return;
        AcquireSRWLockExclusive(&hro_im_lock_);
        uint32_t generation=hro_im_session_.generation+1;
        SecureZeroMemory(&hro_im_session_,sizeof(hro_im_session_));
        hro_im_session_.generation=generation;
        hro_im_session_.game_socket=socket; hro_im_session_.peer=peer;
        hro_im_session_.aid=hro_im_get32(p+2); hro_im_session_.cid=hro_im_get32(p+6);
        hro_im_session_.token=hro_im_get32(p+10);
        if (hro_im_event_) SetEvent(hro_im_event_);
        ReleaseSRWLockExclusive(&hro_im_lock_);
    } else if (n==2 && p[0]==0x7d && p[1]==0) {
        AcquireSRWLockExclusive(&hro_im_lock_);
        if (socket==hro_im_session_.game_socket && !hro_im_session_.ready) {
            if (!hro_im_event_) {
                hro_im_event_=CreateEventW(NULL,FALSE,FALSE,NULL);
                if (hro_im_event_) {
                    HANDLE worker=CreateThread(NULL,0,hro_im_worker,NULL,0,NULL);
                    if (worker) CloseHandle(worker);
                    else { CloseHandle(hro_im_event_); hro_im_event_=NULL; }
                }
            }
            if (hro_im_event_) { hro_im_session_.ready=1; SetEvent(hro_im_event_); }
        }
        ReleaseSRWLockExclusive(&hro_im_lock_);
    }
}
#endif
