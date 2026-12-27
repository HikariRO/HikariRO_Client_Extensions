/* Defensive malformed-input tests for the portable parsers of the exact source. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../HRO_Fishing_UI/hro_daily_protocol.h"
#include "../HRO_Fishing_UI/hro_item_preview.h"
static uint32_t rng=0x5a17e1u;
static uint32_t random32(void) {
    rng^=rng<<13; rng^=rng>>17; rng^=rng<<5; return rng;
}
static HroDailyCatalog catalog;
static HroPreviewText view;
static unsigned records;
static void handle(void* ctx,const char* s) {
    (void)ctx; ++records;
    if (!s[0] || s[1]!='|') return;
    if(s[0]=='B') hro_daily_begin(&catalog,s+2);
    else if(s[0]=='R') hro_daily_reward(&catalog,s+2);
    else if(s[0]=='M') hro_daily_metadata(&catalog,s+2);
    else if(s[0]=='E') hro_daily_complete(&catalog,s+2);
    assert(catalog.total<=HRO_DAILY_MAX);
}
int main(void) {
    static const char lua[]="[42]={identifiedDescriptionName={\"Color ^123456text\",\"\",\"<NAVI>NPC<INFO>map,12,34,0</INFO></NAVI>\"}}";
    static const wchar_t markup[]=L"^123456text\n<NAVI>NPC<INFO>map,12,34,0</INFO></NAVI>\n____";
    static const char* payloads[]={"B|1|20261201|20261231|0|31|31|1","R|1|1|123|1|Potion|Potion","M|1|1|1|60","E|1"};
    unsigned char packet[512];
    char input[512],output[256];
    wchar_t w[512];
    HroDailyWire wire={0};
    for(unsigned i=0;i<100000u;++i) {
        size_t n=random32()%sizeof(input);
        for(size_t j=0;j<n;++j) input[j]=(char)random32();
        hro_preview_lua_description(input,n,42,output,sizeof(output));
        n=sizeof(lua)-1; memcpy(input,lua,n);
        for(unsigned j=0;j<1+random32()%8;++j) input[random32()%n]=(char)random32();
        hro_preview_lua_description(input,random32()%(n+1),42,output,sizeof(output));
        size_t count=wcslen(markup); memcpy(w,markup,(count+1)*sizeof(*w));
        for(unsigned j=0;j<1+random32()%8;++j) w[random32()%count]=(wchar_t)(random32()%128u);
        w[random32()%(count+1)]=0;
        hro_preview_parse(w,&view);
        assert(view.count<HRO_PREVIEW_CAP && view.text[view.count]==0 && view.nav_count<=HRO_PREVIEW_NAV_MAX);
        for(size_t j=0;j<view.count;++j) assert(view.link[j]<=view.nav_count);
        n=random32()%sizeof(packet); for(size_t j=0;j<n;++j) packet[j]=(unsigned char)random32();
        hro_daily_wire_feed(&wire,packet,n,handle,NULL);
        const char* p=payloads[random32()%4]; size_t len=strlen(p)+4+HRO_DAILY_MARKER_LEN+2;
        packet[0]=0x8e;packet[1]=0;packet[2]=(unsigned char)len;packet[3]=(unsigned char)(len>>8);
        snprintf((char*)packet+4,len-4,HRO_DAILY_MARKER "%s;",p);
        if(i%3) for(unsigned j=0;j<1+random32()%4;++j) packet[random32()%len]=(unsigned char)random32();
        size_t split=random32()%(len+1);
        hro_daily_wire_feed(&wire,packet,split,handle,NULL);
        hro_daily_wire_feed(&wire,packet+split,len-split,handle,NULL);
        assert(wire.used<HRO_DAILY_PACKET_MAX);
    }
    printf("Completed 100000 iterations across Lua text, markup, and split wire records; %u control-frame callbacks.\n",records);
    return 0;
}
