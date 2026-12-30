#ifndef HRO_ITEM_MOVE_WIRE_H
#define HRO_ITEM_MOVE_WIRE_H
/* Shared with map-server. All integers little-endian; no compiler packing. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#define HRO_IM_PROTOCOL 1u
#define HRO_IM_PACKETVER 20250604u
#define HRO_IM_REQUEST 32u
#define HRO_IM_RESPONSE 24u
#define HRO_IM_ENTRY 5u
#define HRO_IM_MAX_COUNT 65536u
#define HRO_IM_DATA 0u
#define HRO_IM_UNCHANGED 1u
#define HRO_IM_RETRY 2u
#define HRO_IM_FNV_OFFSET UINT64_C(14695981039346656037)
#define HRO_IM_FNV_PRIME UINT64_C(1099511628211)
static inline uint32_t hro_im_get32(const unsigned char* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static inline uint64_t hro_im_get64(const unsigned char* p) {
    return (uint64_t)hro_im_get32(p) | ((uint64_t)hro_im_get32(p+4)<<32);
}
static inline void hro_im_put32(unsigned char* p, uint32_t n) {
    for (unsigned i=0;i<4;i++) p[i]=(unsigned char)(n>>(8*i));
}
static inline void hro_im_put64(unsigned char* p, uint64_t n) {
    hro_im_put32(p,(uint32_t)n); hro_im_put32(p+4,(uint32_t)(n>>32));
}
static inline uint64_t hro_im_hash(uint64_t hash, const unsigned char* p, size_t n) {
    for (size_t i=0;i<n;i++) { hash^=p[i]; hash*=HRO_IM_FNV_PRIME; }
    return hash;
}
static inline uint64_t hro_im_revision(uint64_t hash) { return hash ? hash : 1; }
/* Native columns: Drop, Trade, Storage, Cart, NPC Sale, Mail, Auction, Guild Storage. */
static inline unsigned char hro_im_mask(int drop,int trade,int storage,int cart,int sell,int mail,int auction,int guild) {
    return (unsigned char)((!!drop) | ((!!trade)<<1) | ((!!storage)<<2) | ((!!cart)<<3) |
        ((!!sell)<<4) | ((!!mail)<<5) | ((!!auction)<<6) | ((!!guild)<<7));
}
static inline void hro_im_request(unsigned char* p,uint32_t aid,uint32_t cid,uint32_t token,uint64_t revision) {
    memcpy(p,"HRIM",4); hro_im_put32(p+4,HRO_IM_PROTOCOL); hro_im_put32(p+8,aid);
    hro_im_put32(p+12,cid); hro_im_put32(p+16,token); hro_im_put32(p+20,HRO_IM_PACKETVER);
    hro_im_put64(p+24,revision);
}
static inline int hro_im_request_valid(const unsigned char* p) {
    return !memcmp(p,"HRIM",4) && hro_im_get32(p+4)==HRO_IM_PROTOCOL &&
        hro_im_get32(p+20)==HRO_IM_PACKETVER && hro_im_get32(p+8)>0 && hro_im_get32(p+12)>0;
}
static inline void hro_im_response(unsigned char* p,uint32_t status,uint32_t count,uint64_t revision) {
    memcpy(p,"HRIS",4); hro_im_put32(p+4,HRO_IM_PROTOCOL); hro_im_put32(p+8,status);
    hro_im_put32(p+12,count); hro_im_put64(p+16,revision);
}
static inline int hro_im_response_valid(const unsigned char* p) {
    uint32_t status=hro_im_get32(p+8), count=hro_im_get32(p+12);
    return !memcmp(p,"HRIS",4) && hro_im_get32(p+4)==HRO_IM_PROTOCOL &&
        status<=HRO_IM_RETRY && count<=HRO_IM_MAX_COUNT &&
        (status==HRO_IM_DATA || count==0) &&
        (status==HRO_IM_RETRY || hro_im_get64(p+16)!=0);
}
static inline int hro_im_entries_valid(const unsigned char* p,uint32_t count,uint64_t revision) {
    if (count>HRO_IM_MAX_COUNT || (!p && count) || !revision) return 0;
    const unsigned char* start=p;
    uint32_t previous=0;
    for (uint32_t i=0;i<count;i++,p+=HRO_IM_ENTRY) {
        uint32_t id=hro_im_get32(p);
        if (id<=previous || !p[4]) return 0;
        previous=id;
    }
    const size_t len=(size_t)count*HRO_IM_ENTRY;
    return hro_im_revision(hro_im_hash(HRO_IM_FNV_OFFSET,start,len))==revision;
}
#endif
