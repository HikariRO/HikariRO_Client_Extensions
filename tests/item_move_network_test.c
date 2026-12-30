/* Windows loopback integration: real TCP and native-cache replacement.
 * Build/run this test in an isolated directory; no game or external service. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winsock2.h>
#include <wchar.h>
#include <assert.h>
#include "../HRO_Fishing_UI/hro_item_move_network.h"

typedef struct FakeServer {
    SOCKET listener;
    uint64_t expected;
    unsigned char response[HRO_IM_RESPONSE+HRO_IM_ENTRY];
    int length;
    int success;
} FakeServer;
static DWORD WINAPI serve(void* arg) {
    FakeServer* s=(FakeServer*)arg;
    SOCKET connection=accept(s->listener,NULL,NULL);
    if (connection==INVALID_SOCKET) return 1;
    DWORD timeout=3000;
    setsockopt(connection,SOL_SOCKET,SO_RCVTIMEO,(const char*)&timeout,sizeof(timeout));
    setsockopt(connection,SOL_SOCKET,SO_SNDTIMEO,(const char*)&timeout,sizeof(timeout));
    unsigned char request[HRO_IM_REQUEST];
    int offset=0;
    while (offset<(int)sizeof(request)) {
        int n=recv(connection,(char*)request+offset,(int)sizeof(request)-offset,0);
        if(n<=0) break;
        offset+=n;
    }
    if (offset==(int)sizeof(request) && hro_im_request_valid(request) &&
        hro_im_get64(request+24)==s->expected &&
        hro_im_get32(request+8)==2000000 && hro_im_get32(request+12)==150000 &&
        hro_im_get32(request+16)==12345) {
        /* Send in deliberately small pieces. TCP may coalesce them. */
        offset=0;
        while (offset<s->length) {
            int remain=s->length-offset;
            int n=send(connection,(char*)s->response+offset,remain>3?3:remain,0);
            if(n<=0) break;
            offset+=n;
        }
        s->success=offset==s->length;
    }
    closesocket(connection);
    return s->success?0:1;
}
static int roundtrip(uint32_t status,uint64_t expected,uint64_t advertised,
    unsigned char mask,int truncate) {
    FakeServer s={0};
    s.listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    assert(s.listener!=INVALID_SOCKET);
    struct sockaddr_in addr={0};
    addr.sin_family=AF_INET; addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    assert(bind(s.listener,(struct sockaddr*)&addr,sizeof(addr))==0);
    assert(listen(s.listener,1)==0);
    int len=sizeof(addr);
    assert(getsockname(s.listener,(struct sockaddr*)&addr,&len)==0);
    s.expected=expected;
    hro_im_response(s.response,status,status==HRO_IM_DATA?1:0,advertised);
    s.length=HRO_IM_RESPONSE;
    if (status==HRO_IM_DATA) {
        hro_im_put32(s.response+HRO_IM_RESPONSE,5373);
        s.response[HRO_IM_RESPONSE+4]=mask;
        s.length+=HRO_IM_ENTRY;
    }
    if(truncate) --s.length;
    HroImSession session={0};
    session.game_socket=42; session.peer=addr;
    session.aid=2000000; session.cid=150000; session.token=12345;
    session.generation=1; session.ready=1;
    hro_im_session_=session;
    HANDLE thread=CreateThread(NULL,0,serve,&s,0,NULL);
    assert(thread);
    int result=hro_im_sync(&session);
    assert(WaitForSingleObject(thread,10000)==WAIT_OBJECT_0);
    assert(s.success);
    CloseHandle(thread); closesocket(s.listener);
    return result;
}
int main(void) {
    WSADATA wsa; assert(WSAStartup(MAKEWORD(2,2),&wsa)==0);
    wchar_t dir[MAX_PATH],path[MAX_PATH],backup[MAX_PATH];
    assert(hro_im_paths(dir,path,backup));
    assert(GetFileAttributesW(path)==INVALID_FILE_ATTRIBUTES);
    FILE* f=NULL; assert(!_wfopen_s(&f,path,L"wt") && f);
    fputs("// local original\n",f); fclose(f);
    unsigned char entry[5]; hro_im_put32(entry,5373); entry[4]=1;
    uint64_t revision=hro_im_revision(hro_im_hash(HRO_IM_FNV_OFFSET,entry,sizeof(entry)));
    assert(roundtrip(HRO_IM_DATA,0,revision,1,0)==2);
    assert(hro_im_file_revision(path)==revision);
    assert(!_wfopen_s(&f,backup,L"rt") && f);
    char line[64]; assert(fgets(line,sizeof(line),f) && !strcmp(line,"// local original\n"));
    fclose(f);
    WIN32_FILE_ATTRIBUTE_DATA before,after;
    assert(GetFileAttributesExW(path,GetFileExInfoStandard,&before));
    assert(roundtrip(HRO_IM_UNCHANGED,revision,revision,0,0)==2);
    assert(GetFileAttributesExW(path,GetFileExInfoStandard,&after));
    assert(CompareFileTime(&before.ftLastWriteTime,&after.ftLastWriteTime)==0);
    assert(roundtrip(HRO_IM_DATA,revision,revision^1,2,0)==0);
    assert(roundtrip(HRO_IM_DATA,revision,revision^1,2,1)==0);
    assert(hro_im_file_revision(path)==revision);
    assert(roundtrip(HRO_IM_RETRY,revision,0,0,0)==1);
    assert(hro_im_file_revision(path)==revision);
    assert(DeleteFileW(path)); assert(DeleteFileW(backup)); assert(RemoveDirectoryW(dir));
    WSACleanup();
    puts("Windows loopback: native file backup/replace, unchanged, bad hash, short response and retry passed.");
    return 0;
}
