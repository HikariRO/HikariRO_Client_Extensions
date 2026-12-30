#ifndef HRO_ITEM_MOVE_CACHE_H
#define HRO_ITEM_MOVE_CACHE_H
#include "hro_item_move_wire.h"
#include <stdio.h>

/* The native file is also the persistent cache. Its metadata is a normal //
 * comment. Strict canonical validation prevents an edited/truncated file
 * from ever advertising the revision of a complete snapshot. */
static inline int hro_im_format_header(char* line,size_t cap,uint32_t count,uint64_t revision) {
    return snprintf(line,cap,"// HROIM1 %u %016llx\n",(unsigned)count,(unsigned long long)revision);
}
static inline int hro_im_format_row(char* line,size_t cap,uint32_t id,unsigned mask) {
    return snprintf(line,cap,"%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\t%u\n",(unsigned)id,
        (mask>>0)&1u,(mask>>1)&1u,(mask>>2)&1u,(mask>>3)&1u,
        (mask>>4)&1u,(mask>>5)&1u,(mask>>6)&1u,(mask>>7)&1u);
}
static inline uint64_t hro_im_read_cache(FILE* f) {
    char line[128], expected[128];
    unsigned count=0; unsigned long long revision=0;
    if (!f || !fgets(line,sizeof(line),f) ||
        sscanf(line,"// HROIM1 %5u %16llx",&count,&revision)!=2 ||
        count>HRO_IM_MAX_COUNT || !revision) return 0;
    hro_im_format_header(expected,sizeof(expected),count,(uint64_t)revision);
    if (strcmp(line,expected)) return 0;
    uint32_t previous=0;
    uint64_t hash=HRO_IM_FNV_OFFSET;
    for (unsigned i=0;i<count;i++) {
        unsigned long long id64=0; unsigned bits[8]={0};
        if (!fgets(line,sizeof(line),f) ||
            sscanf(line,"%10llu %1u %1u %1u %1u %1u %1u %1u %1u",&id64,
                &bits[0],&bits[1],&bits[2],&bits[3],&bits[4],&bits[5],&bits[6],&bits[7])!=9 ||
            id64>UINT32_MAX || id64<=previous) return 0;
        unsigned mask=0;
        for (unsigned b=0;b<8;b++) {
            if (bits[b]>1) return 0;
            mask|=bits[b]<<b;
        }
        if (!mask) return 0;
        previous=(uint32_t)id64;
        hro_im_format_row(expected,sizeof(expected),previous,mask);
        if (strcmp(line,expected)) return 0;
        unsigned char record[HRO_IM_ENTRY];
        hro_im_put32(record,previous); record[4]=(unsigned char)mask;
        hash=hro_im_hash(hash,record,sizeof(record));
    }
    if (fgetc(f)!=EOF || ferror(f)) return 0;
    return hro_im_revision(hash)==(uint64_t)revision ? (uint64_t)revision : 0;
}
static inline int hro_im_write_cache(FILE* f,const unsigned char* records,uint32_t count,uint64_t revision) {
    char line[128];
    if (!f || !hro_im_entries_valid(records,count,revision)) return 0;
    int n=hro_im_format_header(line,sizeof(line),count,revision);
    if (n<=0 || (size_t)n>=sizeof(line) || fputs(line,f)==EOF) return 0;
    for (uint32_t i=0;i<count;i++,records+=HRO_IM_ENTRY) {
        n=hro_im_format_row(line,sizeof(line),hro_im_get32(records),records[4]);
        if (n<=0 || (size_t)n>=sizeof(line) || fputs(line,f)==EOF) return 0;
    }
    return fflush(f)==0 && !ferror(f);
}
#endif
