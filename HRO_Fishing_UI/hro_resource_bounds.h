#ifndef HRO_RESOURCE_BOUNDS_H
#define HRO_RESOURCE_BOUNDS_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>

static int hro_span(uint64_t size, uint64_t offset, uint64_t length) {
    return offset <= size && length <= size - offset;
}
static uint32_t hro_le32(const unsigned char* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1]<<8) | ((uint32_t)p[2]<<16) | ((uint32_t)p[3]<<24);
}
static unsigned hro_le16(const unsigned char* p) {
    return (unsigned)p[0] | ((unsigned)p[1]<<8);
}
/* Relative local assets only; preserve CP949 filename bytes. */
static int hro_relative_path(const char* p, int directories) {
    if (!p || !*p) return 0;
    const unsigned char* start = (const unsigned char*)p;
    const unsigned char* s = start;
    for (;; ++s) {
        unsigned c = *s;
        if (!c || c == '/' || c == '\\') {
            if (s == start || s[-1] == '.' || s[-1] == ' ') return 0;
            /* Reject DOS device aliases, including names with extensions. */
            size_t n = 0;
            char token[9];
            while (start+n < s && start[n] != '.' && n < sizeof(token)-1) {
                unsigned ch = start[n];
                token[n++] = (char)(ch >= 'a' && ch <= 'z' ? ch-32 : ch);
            }
            while(n && token[n-1]==' ') --n;
            token[n]=0;
            if (!strcmp(token,"CON") || !strcmp(token,"PRN") || !strcmp(token,"AUX") ||
                !strcmp(token,"NUL") || !strcmp(token,"CONIN$") || !strcmp(token,"CONOUT$") ||
                (n==4 && (!memcmp(token,"COM",3) || !memcmp(token,"LPT",3)) &&
                 token[3]>='0' && token[3]<='9')) return 0;
            if (!c) return 1;
            if (!directories) return 0;
            start = s+1;
        } else if (c < 32 || c == 127 || c == ':' || c == '"' || c == '<' ||
                   c == '>' || c == '|' || c == '?' || c == '*') return 0;
    }
}
static int hro_join(char* out, size_t capacity, const char* prefix, const char* name, const char* suffix) {
    if (!out || !capacity || !prefix || !name || !suffix) return 0;
    size_t a=strlen(prefix), b=strlen(name), c=strlen(suffix);
    if (a>=capacity || b>=capacity-a || c>=capacity-a-b) return 0;
    memcpy(out,prefix,a); memcpy(out+a,name,b); memcpy(out+a+b,suffix,c+1);
    return 1;
}
static int hro_grf_entry_valid(uint64_t file_size, uint64_t offset, uint32_t packed,
                               uint32_t aligned, uint32_t decoded, unsigned type) {
    return (type & 1) && !(type & 6) && packed && packed <= aligned &&
           aligned <= 32u*1024u*1024u && decoded && decoded <= 64u*1024u*1024u &&
           hro_span(file_size,offset,aligned);
}
/* RLE runs, escapes, deltas and absolute mode must fit both the encoded
 * stream and the declared bitmap dimensions before entering GDI. */
static int hro_rle_valid(const unsigned char* p, size_t size, uint32_t width, uint32_t height,
                         unsigned bpp, uint32_t colors) {
    uint32_t x=0,y=0;
    size_t i=0;
    while(hro_span(size,i,2)) {
        unsigned count=p[i++], v=p[i++];
        if(count) {
            if(y>=height || count>width-x || (bpp==8 ? v>=colors :
                ((v>>4)>=colors || (count>1 && (v&15)>=colors)))) return 0;
            x+=count;
        } else if(v==0) {
            if(y>=height) return 0;
            ++y; x=0;
        } else if(v==1) return 1;
        else if(v==2) {
            if(!hro_span(size,i,2) || y>=height || p[i]>width-x || p[i+1]>=height-y) return 0;
            x+=p[i++]; y+=p[i++];
        } else {
            unsigned bytes=bpp==8?v:(v+1)/2;
            if(y>=height || v>width-x || !hro_span(size,i,(bytes+1)&~1u)) return 0;
            for(unsigned k=0;k<v;++k) {
                unsigned index=bpp==8?p[i+k]:(k&1?p[i+k/2]&15:p[i+k/2]>>4);
                if(index>=colors) return 0;
            }
            x+=v; i+=(bytes+1)&~1u;
        }
    }
    return 0;
}
static int hro_bmp_valid(const unsigned char* d, size_t n) {
    if (!d || n<54 || d[0]!='B' || d[1]!='M') return 0;
    uint32_t declared=hro_le32(d+2), off=hro_le32(d+10), hdr=hro_le32(d+14);
    if (declared && (declared>n || declared<54)) return 0;
    if(declared) n=declared;
    if ((hdr!=40 && hdr!=52 && hdr!=56 && hdr!=108 && hdr!=124) ||
        !hro_span(n,14,hdr) || off>=n || off<14+hdr) return 0;
    uint32_t w=hro_le32(d+18), raw_height=hro_le32(d+22);
    int top_down=(raw_height & 0x80000000u)!=0;
    uint32_t h=top_down?0u-raw_height:raw_height;
    unsigned bpp=hro_le16(d+28), compression=hro_le32(d+30);
    uint32_t image_size=hro_le32(d+34), colors=hro_le32(d+46);
    if(!w || w>16384 || !h || h>16384 || hro_le16(d+26)!=1 ||
       (bpp!=1 && bpp!=4 && bpp!=8 && bpp!=16 && bpp!=24 && bpp!=32)) return 0;
    if(compression!=0 && compression!=3 && compression!=1 && compression!=2) return 0;
    if((compression==3 && bpp!=16 && bpp!=32) ||
       (compression==1 && (bpp!=8 || top_down)) ||
       (compression==2 && (bpp!=4 || top_down))) return 0;
    uint64_t minimum=14u+hdr;
    if(compression==3) {
        if(hdr==40) minimum+=12;
        if(minimum>off || !hro_span(n,54,12)) return 0;
        uint32_t r=hro_le32(d+54),g=hro_le32(d+58),b=hro_le32(d+62);
        if(!r || !g || !b || (r&g) || (r&b) || (g&b) ||
           (bpp==16 && ((r|g|b)&0xffff0000u))) return 0;
        if(hdr>=56) {
            uint32_t alpha=hro_le32(d+66);
            if((alpha&(r|g|b)) || (bpp==16 && (alpha&0xffff0000u))) return 0;
        }
    }
    if(bpp<=8) {
        uint32_t maximum=1u<<bpp;
        if(!colors) colors=maximum;
        if(colors>maximum) return 0;
    }
    minimum+=(uint64_t)colors*4;
    if(minimum>off) return 0;
    /* V5 embedded/linked profiles are unnecessary for game icons; do not
       pass profile offsets to GDI without separate validation. */
    if(hdr==124 && (hro_le32(d+126) || hro_le32(d+130))) return 0;
    uint64_t stride=(((uint64_t)w*bpp+31)/32)*4;
    uint64_t pixels=stride*h;
    if(pixels>64u*1024u*1024u) return 0;
    if(compression==1 || compression==2)
        return image_size && hro_span(n,off,image_size) &&
               hro_rle_valid(d+off,image_size,w,h,bpp,colors);
    return hro_span(n,off,pixels) && (!image_size ||
        (image_size>=pixels && hro_span(n,off,image_size)));
}
#endif
