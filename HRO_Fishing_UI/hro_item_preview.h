#ifndef HRO_ITEM_PREVIEW_H
#define HRO_ITEM_PREVIEW_H
/* A read-only, bounded interpreter for installed itemInfo text. No Lua is
 * executed. This is intentionally independent of the recipe-book parser. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <wchar.h>

#define HRO_PREVIEW_CAP 8192
#define HRO_PREVIEW_NAV_MAX 32
#define HRO_PREVIEW_DEFAULT 0x24303fu

static int hro_preview_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}
static const char* hro_preview_skip(const char* p, const char* end) {
    while (p < end) {
        if (hro_preview_space(*p)) { ++p; continue; }
        if (end-p >= 2 && p[0]=='-' && p[1]=='-') {
            p+=2;
            if (end-p >= 2 && p[0]=='[' && p[1]=='[') {
                p+=2;
                while (end-p >= 2 && !(p[0]==']' && p[1]==']')) ++p;
                p=end-p >= 2 ? p+2 : end;
            } else while (p<end && *p!='\n') ++p;
            continue;
        }
        break;
    }
    return p;
}
static const char* hro_preview_string(const char* p, const char* end,
    char* out, size_t cap, size_t* used) {
    char quote=*p++;
    while (p<end && *p!=quote) {
        unsigned char c=(unsigned char)*p++;
        if (c=='\\' && p<end) {
            c=(unsigned char)*p++;
            if (c=='n') c='\n';
            else if (c=='r') c='\r';
            else if (c=='t') c='\t';
            else if (c>='0' && c<='9') {
                unsigned int n=c-'0';
                for (int k=1;k<3 && p<end && *p>='0' && *p<='9';++k)
                    n=n*10u+(unsigned int)(*p++-'0');
                c=(n>0 && n<=255) ? (unsigned char)n : '?';
            } else if (c=='z') {
                while (p<end && hro_preview_space(*p)) ++p;
                continue;
            }
        }
        if (out && *used+1<cap) out[(*used)++]=(char)(c ? c : '?');
    }
    return p<end ? p+1 : end;
}
/* Read the consecutive quoted entries in identifiedDescriptionName,
 * preserving empty entries, markup, escaped quotes, and embedded braces. */
static int hro_preview_lua_field(const char* data, size_t size,
    uint32_t wanted, const char* field, int table, char* out, size_t cap) {
    if (!data || !out || cap<2) return 0;
    out[0]=0;
    const char* end=data+size;
    const size_t field_length=strlen(field);
    for (const char* p=data;p<end;) {
        p=hro_preview_skip(p,end);
        if (p>=end) break;
        if (*p=='"' || *p=='\'') {
            size_t unused=0; p=hro_preview_string(p,end,NULL,0,&unused); continue;
        }
        if (*p++!='[') continue;
        const char* q=hro_preview_skip(p,end);
        char quote=0;
        if (q<end && (*q=='"' || *q=='\'')) quote=*q++;
        uint32_t id=0; int digits=0, overflow=0;
        while (q<end && *q>='0' && *q<='9') {
            unsigned int d=(unsigned int)(*q++-'0');
            if (id>(UINT32_MAX-d)/10u) overflow=1;
            else id=id*10u+d;
            digits=1;
        }
        if (quote) { if (q>=end || *q!=quote) continue; ++q; }
        q=hro_preview_skip(q,end);
        if (!digits || overflow || id!=wanted || q>=end || *q++!=']') continue;
        q=hro_preview_skip(q,end);
        if (q>=end || *q++!='=') continue;
        q=hro_preview_skip(q,end);
        if (q>=end || *q++!='{') continue;
        int depth=1;
        while (q<end && depth) {
            q=hro_preview_skip(q,end);
            if (q>=end) break;
            if (*q=='"' || *q=='\'') {
                size_t unused=0; q=hro_preview_string(q,end,NULL,0,&unused); continue;
            }
            if (*q=='{') { ++depth; ++q; continue; }
            if (*q=='}') { --depth; ++q; continue; }
            if ((*q>='A' && *q<='Z') || (*q>='a' && *q<='z') || *q=='_') {
                const char* a=q++;
                while (q<end && ((*q>='A' && *q<='Z') || (*q>='a' && *q<='z') ||
                    (*q>='0' && *q<='9') || *q=='_')) ++q;
                if (depth!=1 || (size_t)(q-a)!=field_length ||
                    memcmp(a,field,field_length)!=0) continue;
                q=hro_preview_skip(q,end);
                if (q>=end || *q++!='=') return 0;
                q=hro_preview_skip(q,end);
                if (!table) {
                    if (q>=end || (*q!='"' && *q!='\'')) return 0;
                    size_t used=0;
                    const char quote=*q;
                    const char* after=hro_preview_string(q,end,out,cap,&used);
                    out[used]=0;
                    return used>0 && after>q+1 && after[-1]==quote;
                }
                if (q>=end || *q++!='{') return 0;
                size_t used=0; int entries=0;
                while (q<end) {
                    q=hro_preview_skip(q,end);
                    if (q>=end || *q=='}') break;
                    if (*q==',' || *q==';') { ++q; continue; }
                    if (*q!='"' && *q!='\'') return 0; /* no executable expressions */
                    if (entries++ && used+1<cap) out[used++]='\n';
                    q=hro_preview_string(q,end,out,cap,&used);
                }
                out[used]=0;
                return entries>0 && used>0 && q<end && *q=='}';
            }
            ++q;
        }
        return 0; /* never take the following item's description */
    }
    return 0;
}

static int hro_preview_lua_description(const char* data,size_t size,uint32_t wanted,char* out,size_t cap) {
    return hro_preview_lua_field(data,size,wanted,"identifiedDescriptionName",1,out,cap);
}
static int hro_preview_lua_name(const char* data,size_t size,uint32_t wanted,char* out,size_t cap) {
    return hro_preview_lua_field(data,size,wanted,"identifiedDisplayName",0,out,cap);
}

typedef struct HroPreviewNav {
    wchar_t map[64];
    unsigned int x,y;
} HroPreviewNav;
typedef struct HroPreviewText {
    wchar_t text[HRO_PREVIEW_CAP];
    uint32_t color[HRO_PREVIEW_CAP]; /* RGB, not COLORREF */
    unsigned char link[HRO_PREVIEW_CAP]; /* 1-based; zero = plain text */
    HroPreviewNav nav[HRO_PREVIEW_NAV_MAX];
    size_t count, nav_count;
} HroPreviewText;

static int hro_preview_hex(wchar_t c) {
    if (c>=L'0' && c<=L'9') return c-L'0';
    if (c>=L'a' && c<=L'f') return c-L'a'+10;
    if (c>=L'A' && c<=L'F') return c-L'A'+10;
    return -1;
}
static int hro_preview_color(const wchar_t* p, uint32_t* color) {
    if (*p!=L'^') return 0;
    uint32_t rgb=0;
    for (int i=1;i<=6;++i) {
        int n=hro_preview_hex(p[i]);
        if (n<0) return 0;
        rgb=(rgb<<4)|(uint32_t)n;
    }
    *color=rgb;
    return 1;
}
static int hro_preview_nav(const wchar_t* p, const wchar_t* end, HroPreviewNav* nav) {
    size_t n=0;
    while (p<end && *p!=L',') {
        wchar_t c=*p++;
        if (n+1>=sizeof(nav->map)/sizeof(nav->map[0]) ||
            !((c>=L'A' && c<=L'Z') || (c>=L'a' && c<=L'z') ||
              (c>=L'0' && c<=L'9') || c==L'_' || c==L'@' || c==L'-')) return 0;
        nav->map[n++]=c;
    }
    if (!n || p>=end) return 0;
    nav->map[n]=0; ++p;
    unsigned int xy[2]={0,0};
    for (int i=0;i<2;++i) {
        int digits=0;
        while (p<end && *p>=L'0' && *p<=L'9') {
            xy[i]=xy[i]*10u+(unsigned int)(*p++-L'0');
            if (xy[i]>32767u) return 0;
            digits=1;
        }
        if (!digits || (p<end && *p!=L',')) return 0;
        if (i==0 && p>=end) return 0;
        if (p<end) ++p;
    }
    nav->x=xy[0]; nav->y=xy[1];
    return 1;
}
static void hro_preview_append(HroPreviewText* out, wchar_t c, uint32_t rgb, unsigned char link) {
    if (out->count+1>=HRO_PREVIEW_CAP) return;
    size_t i=out->count++;
    out->text[i]=c; out->color[i]=rgb; out->link[i]=link;
    out->text[out->count]=0;
}
static void hro_preview_label(HroPreviewText* out, const wchar_t* p, const wchar_t* end,
    uint32_t rgb, unsigned char link) {
    while (p<end) {
        uint32_t next;
        if (end-p>=7 && hro_preview_color(p,&next)) { rgb=next; p+=7; continue; }
        if (*p!=L'\r') hro_preview_append(out,*p==L'\t'?L' ':*p,rgb,link);
        ++p;
    }
}
static void hro_preview_parse(const wchar_t* input, HroPreviewText* out) {
    memset(out,0,sizeof(*out));
    uint32_t rgb=HRO_PREVIEW_DEFAULT;
    for (const wchar_t* p=input;*p && out->count+1<HRO_PREVIEW_CAP;) {
        uint32_t next;
        if (hro_preview_color(p,&next)) { rgb=next; p+=7; continue; }
        if (wcsncmp(p,L"<NAVI>",6)==0) {
            p+=6;
            const wchar_t* info=wcsstr(p,L"<INFO>");
            const wchar_t* close=wcsstr(p,L"</NAVI>");
            if (close && info && info<close) {
                const wchar_t* end=wcsstr(info+6,L"</INFO>");
                unsigned char link=0;
                if (end && end<close && out->nav_count<HRO_PREVIEW_NAV_MAX &&
                    hro_preview_nav(info+6,end,&out->nav[out->nav_count]))
                    link=(unsigned char)++out->nav_count;
                hro_preview_label(out,p,info,rgb,link);
                p=close+7; continue;
            }
            if (close) { hro_preview_label(out,p,close,rgb,0); p=close+7; continue; }
            continue;
        }
        if (wcsncmp(p,L"<INFO>",6)==0) {
            const wchar_t* close=wcsstr(p+6,L"</INFO>");
            if (close) p=close+7;
            else { p+=6; while (*p && *p!=L'\n') ++p; }
            continue;
        }
        /* Other recognized wrapper tags may retain their visible label,
         * but never execute any embedded target. */
        static const wchar_t* tags[]={L"</NAVI>",L"</INFO>",L"<ITEMLINK>",L"</ITEMLINK>",
            L"<ITEM>",L"</ITEM>",L"<URL>",L"</URL>",L"<TIP>",L"</TIP>"};
        int skipped=0;
        for (size_t t=0;t<sizeof(tags)/sizeof(tags[0]);++t) {
            size_t n=wcslen(tags[t]);
            if (wcsncmp(p,tags[t],n)==0) { p+=n; skipped=1; break; }
        }
        if (skipped) continue;
        if (*p!=L'\r') hro_preview_append(out,*p==L'\t'?L' ':*p,rgb,0);
        ++p;
    }
}
static int hro_preview_separator(const wchar_t* p, size_t n) {
    size_t marks=0;
    for (size_t i=0;i<n;++i) {
        if (p[i]==L' ' || p[i]==L'\t') continue;
        if (p[i]!=L'-' && p[i]!=L'_' && p[i]!=L'=' && p[i]!=0x2500) return 0;
        ++marks;
    }
    return marks>=3;
}
#endif
