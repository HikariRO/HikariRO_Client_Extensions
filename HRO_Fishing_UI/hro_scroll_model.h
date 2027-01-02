#ifndef HRO_SCROLL_MODEL_H
#define HRO_SCROLL_MODEL_H
/* Shared geometry for list (row) and detail (pixel) scrolling. */
typedef struct HroScrollModel { int max,travel,thumb_size,thumb_start; } HroScrollModel;
static int hro_scroll_clamp(int value,int max) {return value<0?0:value>max?max:value;}
static HroScrollModel hro_scroll_model(int span,int total,int visible,int offset) {
    HroScrollModel s={0,0,0,0};
    if(span<=0||visible<=0||total<=visible)return s;
    s.max=total-visible;
    s.thumb_size=(int)((long long)span*visible/total);
    if(s.thumb_size<16)s.thumb_size=16;
    if(s.thumb_size>span)s.thumb_size=span;
    s.travel=span-s.thumb_size;
    s.thumb_start=(int)((long long)s.travel*hro_scroll_clamp(offset,s.max)/s.max);
    return s;
}
static int hro_scroll_from_thumb(HroScrollModel s,int start,int current) {
    if(!s.travel)return hro_scroll_clamp(current,s.max);
    return (int)(((long long)hro_scroll_clamp(start,s.travel)*s.max+s.travel/2)/s.travel);
}
#endif
