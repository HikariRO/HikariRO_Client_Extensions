#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <time.h>
#include "../HRO_Fishing_UI/hro_item_move_cache.h"

static FILE* test_tmpfile(void) {
#ifdef _WIN32
    FILE* f=NULL;
    return fopen_s(&f,"hro-item-move-test.tmp","w+b") ? NULL : f;
#else
    return tmpfile();
#endif
}
static uint64_t rev(const unsigned char* records,uint32_t count) {
    return hro_im_revision(hro_im_hash(HRO_IM_FNV_OFFSET,records,(size_t)count*HRO_IM_ENTRY));
}
int main(void) {
    unsigned char req[HRO_IM_REQUEST],response[HRO_IM_RESPONSE],rows[15]={0};
    hro_im_request(req,2000000,150000,0xdeadbeef,UINT64_C(0x1234567887654321));
    assert(hro_im_request_valid(req));
    assert(hro_im_get32(req+8)==2000000 && hro_im_get32(req+12)==150000);
    assert(hro_im_get32(req+16)==0xdeadbeef && hro_im_get64(req+24)==UINT64_C(0x1234567887654321));
    req[4]=2; assert(!hro_im_request_valid(req));
    assert(hro_im_mask(1,0,0,0,0,0,0,0)==1);
    assert(hro_im_mask(0,0,0,0,0,0,0,1)==128);
    assert(hro_im_mask(1,1,1,1,1,1,1,1)==255);
    hro_im_put32(rows,5373); rows[4]=1;
    hro_im_put32(rows+5,400000); rows[9]=0xa6;
    hro_im_put32(rows+10,10000000); rows[14]=255;
    uint64_t revision=rev(rows,3);
    hro_im_response(response,HRO_IM_DATA,3,revision);
    assert(hro_im_response_valid(response) && hro_im_entries_valid(rows,3,revision));
    assert(!hro_im_entries_valid(rows,3,revision^1));
    assert(!hro_im_entries_valid(rows,2,revision));
    assert(!hro_im_entries_valid(NULL,1,revision));
    hro_im_response(response,HRO_IM_DATA,HRO_IM_MAX_COUNT+1,revision);
    assert(!hro_im_response_valid(response));
    hro_im_response(response,HRO_IM_UNCHANGED,1,revision); assert(!hro_im_response_valid(response));
    hro_im_response(response,HRO_IM_UNCHANGED,0,revision); assert(hro_im_response_valid(response));
    hro_im_response(response,3,0,revision); assert(!hro_im_response_valid(response));
    hro_im_response(response,HRO_IM_RETRY,0,0); assert(hro_im_response_valid(response));
    hro_im_put32(rows+5,5373); assert(!hro_im_entries_valid(rows,3,rev(rows,3)));
    hro_im_put32(rows+5,400000); rows[9]=0; assert(!hro_im_entries_valid(rows,3,rev(rows,3))); rows[9]=0xa6;
    FILE* f=test_tmpfile(); assert(f);
    assert(hro_im_write_cache(f,rows,3,revision));
    rewind(f); assert(hro_im_read_cache(f)==revision);
    rewind(f); char line[128]; assert(fgets(line,sizeof(line),f));
    assert(fgets(line,sizeof(line),f)); assert(!strcmp(line,"5373\t1\t0\t0\t0\t0\t0\t0\t0\n"));
    fseek(f,0,SEEK_END); fputs("extra\n",f); fflush(f); rewind(f); assert(!hro_im_read_cache(f));
    fclose(f);
    f=test_tmpfile(); assert(f); assert(hro_im_write_cache(f,NULL,0,rev(NULL,0))); rewind(f);
    assert(hro_im_read_cache(f)==rev(NULL,0)); fclose(f);
    f=test_tmpfile(); assert(f); hro_im_format_header(line,sizeof(line),3,revision); fputs(line,f); fflush(f);
    rewind(f); assert(!hro_im_read_cache(f)); fclose(f);
    f=test_tmpfile(); assert(f); fputs("// Other vendor file\n5373\t1\t0\t0\t0\t0\t0\t0\t0\n",f);
    rewind(f); assert(!hro_im_read_cache(f)); fclose(f);
    unsigned char* large=(unsigned char*)malloc((size_t)HRO_IM_MAX_COUNT*HRO_IM_ENTRY); assert(large);
    for (uint32_t i=0;i<HRO_IM_MAX_COUNT;i++) { hro_im_put32(large+i*HRO_IM_ENTRY,i+1); large[i*HRO_IM_ENTRY+4]=(unsigned char)(i%255u+1u); }
    clock_t start=clock();
    uint64_t maximum=rev(large,HRO_IM_MAX_COUNT);
    f=test_tmpfile(); assert(f);
    assert(hro_im_write_cache(f,large,HRO_IM_MAX_COUNT,maximum)); rewind(f);
    assert(hro_im_read_cache(f)==maximum); fclose(f); free(large);
#ifdef _WIN32
    remove("hro-item-move-test.tmp");
#endif
    printf("Maximum snapshot: %u records, %u binary bytes, %.2f ms portable cache write/validation.\n",
        (unsigned)HRO_IM_MAX_COUNT,(unsigned)(HRO_IM_MAX_COUNT*HRO_IM_ENTRY),
        1000.0*(double)(clock()-start)/CLOCKS_PER_SEC);
    puts("Item Move protocol, canonical cache, truncation, bounds and native columns: OK");
    return 0;
}
