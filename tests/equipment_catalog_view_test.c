#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../HRO_Fishing_UI/hro_equipment_catalog_view.h"
#include "../HRO_Fishing_UI/hro_scroll_model.h"

static void add(HroEqCatalogDetail* d,uint32_t id,const char* text) {
    d->lines[d->count].item=id;strcpy(d->lines[d->count++].text,text);
}
int main(void) {
    HroEqCatalogDetail d={0};HroEqCatalogView v;HroEqLine lines[HRO_EQ_CATALOG_LINE_MAX];
    d.ready=1;
    add(&d,0,"Requirements: identified.");
    add(&d,0,"Enchant empty slots in this order: 4 > 3.");
    add(&d,123,"Slot 3 - Guaranteed: Sharp5 | Success: 100% | Cost: 1 x ^i[10001]Essence + 200 x ^i[10002]Fragment + 15 x ^i[10003]Ticket");
    add(&d,124,"Slot 4 - Guaranteed: Expert Fighter Lv 5 | Success: 100% | Cost: 1 x Legacy material");
    add(&d,0,"Reset all enchantments (requires an existing enchantment; cards preserved) | Success: 80% | Cost: 1000 Zeny");
    hro_eq_catalog_present(&d,&v);
    assert(v.count==4&&v.entries[0].result==0&&v.entries[1].item==123&&v.entries[2].item==124);
    assert(!strcmp(v.entries[1].label,"Slot 3 - Guaranteed: Sharp5"));
    assert(hro_eq_catalog_requirements(&d,&v,1,lines)==8);
    assert(lines[0].item==123&&!strcmp(lines[1].text,"Success: 100%"));
    assert(lines[3].item==10001&&lines[4].item==10002&&lines[5].item==10003);
    assert(!strcmp(lines[6].text,"Requirements: identified."));
    assert(hro_eq_catalog_requirements(&d,&v,2,lines)==6&&lines[3].item==0);
    assert(hro_eq_catalog_requirements(&d,&v,3,lines)==6&&!strcmp(lines[3].text,"1000 Zeny"));
    assert(hro_eq_catalog_requirements(&d,&v,0,lines)==2);
    memset(&d,0,sizeof(d));d.ready=1;
    add(&d,108675,"Cost: 1 x Infinity Star Essence");
    add(&d,0,"Requirements: identified.");
    add(&d,0,"Option slot 1: Physical damage: 5 to 10 | Configured roll check: 30% (not final odds)");
    add(&d,0,"Optional: HP: 100 to 200");
    hro_eq_catalog_present(&d,&v);
    assert(v.count==3&&v.entries[1].result&&v.entries[2].result);
    assert(hro_eq_catalog_requirements(&d,&v,1,lines)==4&&lines[2].item==108675);
    memset(&d,0,sizeof(d));d.ready=1;
    add(&d,1,"Cost: 1 x Device");add(&d,0,"Fixed effects (100%):");add(&d,0,"Other options are preserved.");
    hro_eq_catalog_present(&d,&v);
    assert(v.count==1&&hro_eq_catalog_requirements(&d,&v,0,lines)==3);
    memset(&d,0,sizeof(d));d.ready=1;
    add(&d,2,"Slot 3 - Random (grade A): Sharp");
    add(&d,0,"Unclassified continuation");add(&d,3,"Slot 4 - Guaranteed: Fighter");
    hro_eq_catalog_present(&d,&v);
    assert(v.count==3&&hro_eq_catalog_requirements(&d,&v,2,lines)==1);
    assert(hro_eq_catalog_material_id("^i[4294967296]Invalid",21)==0);
    assert(hro_eq_catalog_material_id("^i[123]Valid",12)==123);
    for(int total=1;total<1000;total+=13)for(int visible=1;visible<100;visible+=7) {
        HroScrollModel m=hro_scroll_model(260,total,visible,0);
        if(total<=visible){assert(!m.max);continue;}
        assert(m.thumb_start==0&&m.thumb_size>=16);
        assert(hro_scroll_from_thumb(m,-100,0)==0);
        assert(hro_scroll_from_thumb(m,m.travel+100,0)==m.max);
        int prev=0;
        for(int p=0;p<=m.travel;++p){int cur=hro_scroll_from_thumb(m,p,0);assert(cur>=prev&&cur<=m.max);prev=cur;}
        m=hro_scroll_model(260,total,visible,total-visible);
        assert(m.thumb_start==m.travel);
    }
    puts("PASS: read-only catalogue grouping, result and material IDs, legacy/unknown rows, scrollbar bounds and monotonic dragging.");
    return 0;
}
