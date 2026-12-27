#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "../HRO_Fishing_UI/hro_resource_bounds.h"

static void put32(unsigned char* p, uint32_t v) {
    for(unsigned i=0;i<4;i++) p[i]=(unsigned char)(v>>(i*8));
}
static void put16(unsigned char* p, unsigned v) {
    p[0]=(unsigned char)v; p[1]=(unsigned char)(v>>8);
}
static void bmp(unsigned char* p, size_t size, unsigned bpp, uint32_t off, uint32_t compression) {
    memset(p,0,size); p[0]='B'; p[1]='M'; put32(p+2,(uint32_t)size);
    put32(p+10,off); put32(p+14,40); put32(p+18,2); put32(p+22,2);
    put16(p+26,1); put16(p+28,bpp); put32(p+30,compression);
}
static uint32_t rng=0x5ca1ab1e;
static unsigned random32(void) {
    rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; return rng;
}
int main(void) {
    char path[40];
    assert(hro_relative_path("data\\texture\\item.bmp",1));
    assert(hro_relative_path("hro data\\HikariRO.grf",1));
    assert(hro_relative_path("\xC0\xAF\xC0\xFA",0));
    assert(!hro_relative_path("../data",1));
    assert(!hro_relative_path("data\\..\\name",1));
    assert(!hro_relative_path("C:\\data",1));
    assert(!hro_relative_path("\\\\server\\path",1));
    assert(!hro_relative_path("a\\b",0));
    assert(!hro_relative_path("a:stream",0));
    assert(!hro_relative_path("a. ",0));
    assert(!hro_relative_path("NUL.bmp",0));
    assert(!hro_relative_path("data\\COM1.txt",1));
    assert(hro_join(path,sizeof(path),"root\\","file",".bmp") && !strcmp(path,"root\\file.bmp"));
    assert(hro_join(path,6,"a","bc","de"));
    assert(!hro_join(path,5,"a","bc","de"));
    assert(hro_span(UINT64_MAX,UINT64_MAX,0));
    assert(!hro_span(UINT64_MAX,UINT64_MAX,1));
    assert(hro_grf_entry_valid(1024,512,100,104,300,1));
    assert(!hro_grf_entry_valid(1024,512,105,104,300,1));
    assert(!hro_grf_entry_valid(1024,1000,100,104,300,1));
    assert(!hro_grf_entry_valid(1024,512,100,104,300,3));
    assert(!hro_grf_entry_valid(1024,512,100,104,UINT32_MAX,1));
    unsigned char img[128], mutated[128];
    bmp(img,70,24,54,0);
    assert(hro_bmp_valid(img,70));
    put32(img+22,0xfffffffeu); assert(hro_bmp_valid(img,70));
    put32(img+22,2);
    assert(!hro_bmp_valid(img,69));
    put32(img+10,UINT32_MAX); assert(!hro_bmp_valid(img,70)); put32(img+10,54);
    put32(img+14,UINT32_MAX); assert(!hro_bmp_valid(img,70)); put32(img+14,40);
    put32(img+18,UINT32_MAX); assert(!hro_bmp_valid(img,70));
    bmp(img,74,16,66,3);
    put32(img+54,0xf800); put32(img+58,0x07e0); put32(img+62,0x001f);
    put32(img+2,74); assert(!hro_bmp_valid(img,70));
    assert(hro_bmp_valid(img,74));
    put32(img+58,0xf800); assert(!hro_bmp_valid(img,74));
    bmp(img,70,8,62,1); put32(img+46,2); put32(img+34,8);
    memcpy(img+62,"\002\001\000\000\002\001\000\001",8);
    assert(hro_bmp_valid(img,70));
    img[62]=3; assert(!hro_bmp_valid(img,70)); img[62]=2;
    img[69]=0; assert(!hro_bmp_valid(img,70));
    bmp(img,70,4,62,0); put32(img+46,2);
    assert(hro_bmp_valid(img,70)); put32(img+46,16); assert(!hro_bmp_valid(img,70));
    bmp(img,70,24,54,0);
    for(unsigned i=0;i<100000;i++) {
        memcpy(mutated,img,70);
        for(unsigned j=0;j<1+random32()%8;j++) mutated[random32()%70]=(unsigned char)random32();
        (void)hro_bmp_valid(mutated,random32()%71);
        (void)hro_rle_valid(mutated,random32()%71,random32()%1024+1,random32()%1024+1,4,16);
        (void)hro_grf_entry_valid(random32(),random32(),random32(),random32(),random32(),random32()%8);
    }
    puts("Resource security: valid fixtures, corrupt bounds, paths, RLE and 100000 mutations passed.");
    return 0;
}
