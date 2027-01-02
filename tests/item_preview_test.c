#include <assert.h>
#include <stdio.h>
#include "../HRO_Fishing_UI/hro_item_preview.h"

int main(void) {
    char out[8192];
    const char table[]=
        "-- [5] = { identifiedDescriptionName={\"fake\"} }\n"
        "tbl = { [4]={unidentifiedDescriptionName={\"wrong\"},"
        "identifiedDescriptionName={\"wrong\"}},\n"
        "  [\"5\"] = { identifiedResourceName=\"asset\", "
        "unidentifiedDescriptionName={\"hidden\"}, identifiedDescriptionName={"
        "\"First ^123456blue^000000 text\", \"\", \"a \\\"quoted\\\" {word}\","
        "\"line\\nnext\", \"<NAVI>[NPC]<INFO>test_map,21,34,0,100,0,0</INFO></NAVI>\","
        "\"________\", \"^0000FFWeight:^000000 1\"}}, "
        "[6]={identifiedDescriptionName={\"other\"}} }";
    assert(hro_preview_lua_description(table,strlen(table),5,out,sizeof(out)));
    assert(strcmp(out,"First ^123456blue^000000 text\n\na \"quoted\" {word}\nline\nnext\n"
        "<NAVI>[NPC]<INFO>test_map,21,34,0,100,0,0</INFO></NAVI>\n________\n^0000FFWeight:^000000 1")==0);
    assert(!hro_preview_lua_description(table,strlen(table),7,out,sizeof(out)));
    const char missing[]="[5]={foo={\"abc\"}},[6]={identifiedDescriptionName={\"not ours\"}}";
    assert(!hro_preview_lua_description(missing,strlen(missing),5,out,sizeof(out)));
    const char expression[]="[5]={identifiedDescriptionName={someFunction()}}";
    assert(!hro_preview_lua_description(expression,strlen(expression),5,out,sizeof(out)));
    char tiny[6];
    assert(hro_preview_lua_description(table,strlen(table),5,tiny,sizeof(tiny)));
    assert(strcmp(tiny,"First")==0);

    const char names[]="[5]={unidentifiedDisplayName=\"hidden\", identifiedDisplayName=\"Star \\\"Suit\\\"\", identifiedDescriptionName={\"description\"}},"
        "[6]={identifiedDisplayName='Next item'}";
    assert(hro_preview_lua_name(names,strlen(names),5,out,sizeof(out)));
    assert(strcmp(out,"Star \"Suit\"")==0);
    assert(hro_preview_lua_name(names,strlen(names),6,out,sizeof(out)) && strcmp(out,"Next item")==0);
    assert(!hro_preview_lua_name(names,strlen(names),4,out,sizeof(out)));
    assert(!hro_preview_lua_name("[5]={unidentifiedDisplayName=\"wrong\"}",strlen("[5]={unidentifiedDisplayName=\"wrong\"}"),5,out,sizeof(out)));
    assert(!hro_preview_lua_name("[5]={identifiedDisplayName=bad()}",strlen("[5]={identifiedDisplayName=bad()}"),5,out,sizeof(out)));
    assert(hro_preview_lua_name(names,strlen(names),5,tiny,sizeof(tiny)) && strcmp(tiny,"Star ")==0);

    static HroPreviewText view;
    hro_preview_parse(L"^FF0000Red^000000 black\n\n"
      L"<NAVI>[NPC]<INFO>test_map,21,34,0,100,0,0</INFO></NAVI>\n"
      L"______\n^0000FFWeight:^000000 1", &view);
    assert(wcscmp(view.text,L"Red black\n\n[NPC]\n______\nWeight: 1")==0);
    assert(view.color[0]==0xff0000u && view.color[3]==0);
    assert(view.nav_count==1 && wcscmp(view.nav[0].map,L"test_map")==0);
    assert(view.nav[0].x==21 && view.nav[0].y==34);
    const wchar_t* label=wcsstr(view.text,L"[NPC]");
    assert(view.link[label-view.text]==1);
    assert(view.link[label-view.text+5]==0);
    assert(hro_preview_separator(L"_____",5));
    assert(!hro_preview_separator(L"Weight: 1",9));
    hro_preview_parse(L"<NAVI>Bad<INFO>not a map,-1,2</INFO></NAVI>\n"
       L"<NAVI>Missing<INFO>broken\n^12", &view);
    assert(view.nav_count==0 && wcscmp(view.text,L"Bad\nMissing\n^12")==0);
    hro_preview_parse(L"Literal ^12345 or ^ZZZZZZ. <URL>Label<INFO>target</INFO></URL>",&view);
    assert(wcscmp(view.text,L"Literal ^12345 or ^ZZZZZZ. Label")==0);
    assert(view.url_count==0);
    hro_preview_parse(L"<URL>Database<INFO>https://example.test/items/5?q=a&b=2</INFO></URL>\n"
        L"<URL>Unsafe<INFO>file:///C:/bad.exe</INFO></URL>\n"
        L"<URL>Unsafe<INFO>https://example.test@bad.test/</INFO></URL>",&view);
    assert(view.url_count==1 && view.link[0]==HRO_PREVIEW_URL_BASE);
    assert(!wcscmp(view.urls[0],L"https://example.test/items/5?q=a&b=2"));
    assert(view.link[wcsstr(view.text,L"Unsafe")-view.text]==0);
    hro_preview_footer(&view,1000373,L"Divine-Pride.net",L"https://www.divine-pride.net/database/item/1000373");
    assert(wcsstr(view.text,L"Item ID: 1000373") && view.url_count==2);
    size_t count=view.count;
    hro_preview_footer(&view,1000373,L"Divine-Pride.net",L"https://www.divine-pride.net/database/item/1000373");
    assert(view.count==count && view.url_count==2);
    const char cfg[]="-- DisplayDatabase = false\nDisplayDatabase = true\nDisplayCustomDB = true\n"
        "ItemDatabase = { [\"Divine-Pride\"]={Name=\"Divine-Pride.net\",URL=\"https://example.test/item/\"},"
        "[\"Custom\"]={Name=\"Database\",URL=\"http://example.test/?id=\"} }";
    char label_buf[128],url_buf[512];
    assert(hro_preview_database(cfg,strlen(cfg),"kRO",0,label_buf,sizeof(label_buf),url_buf,sizeof(url_buf)));
    assert(!strcmp(label_buf,"Divine-Pride.net") && !strcmp(url_buf,"https://example.test/item/"));
    assert(hro_preview_database(cfg,strlen(cfg),"kRO",1,label_buf,sizeof(label_buf),url_buf,sizeof(url_buf)));
    assert(!strcmp(label_buf,"Database") && !strcmp(url_buf,"http://example.test/?id="));
    const char guarded[]="tbl[108675] = tbl[108675] or { Server = \"thRO\", Custom = true, identifiedDescriptionName={\"Essence\"} }";
    assert(hro_preview_lua_description(guarded,strlen(guarded),108675,out,sizeof(out)) && !strcmp(out,"Essence"));
    assert(hro_preview_lua_field(guarded,strlen(guarded),108675,"Server",0,out,sizeof(out)) && !strcmp(out,"thRO"));
    assert(hro_preview_lua_field(guarded,strlen(guarded),108675,"Custom",2,out,sizeof(out)));
    puts("Item preview tests passed.");
    return 0;
}
