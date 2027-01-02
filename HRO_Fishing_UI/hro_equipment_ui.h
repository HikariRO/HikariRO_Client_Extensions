#ifndef HRO_EQUIPMENT_UI_H
#define HRO_EQUIPMENT_UI_H

/* Independent HikariRO window: no game EXE addresses or proprietary window
 * reconstruction. Existing installed item icons are read through the shared
 * GRF/itemInfo resolver. All drawing and bitmap ownership stay on the HUD thread. */
#include "hro_equipment_presentation.h"
#include "hro_equipment_catalog_view.h"
#include "hro_scroll_model.h"
#define EQ_W 560
#define EQ_H 370
#define EQ_GROUP_W 620
#define EQ_GROUP_H 480
#define EQ_CACHE 48
#define EQ_ROW 32
#define EQ_HEADER 32
#define EQ_CATALOG_ROW 38
#define EQ_FOOTER 42
typedef struct EquipIcon {uint32_t id;HBITMAP image;int attempted;} EquipIcon;
static EquipIcon equip_icons_[EQ_CACHE];
static unsigned int equip_icon_next_;
static HWND equip_window_;
static HroEqView equip_view_;
static HroEqPresentation equip_layout_;
static unsigned long equip_seen_generation_;
static int equip_ui_pending_,equip_ui_failed_,equip_selected_=-1,equip_row_scroll_,equip_line_scroll_;
static int equip_result_selected_=-1,equip_result_scroll_;
static uint32_t equip_ui_serial_,equip_ui_step_;
static RECT equip_rows_rect_,equip_results_rect_,equip_lines_rect_,equip_primary_rect_,equip_close_rect_;
static RECT equip_catalog_link_,equip_catalog_rect_;
static int equip_catalog_open_,equip_catalog_scroll_;
static uint32_t equip_catalog_item_,equip_catalog_page_;
static int equip_catalog_detail_scroll_,equip_catalog_detail_max_;
static int equip_catalog_result_scroll_,equip_catalog_result_selected_=-1;
static HroEqCatalogView equip_catalog_presentation_;
static RECT equip_catalog_results_rect_;
static RECT equip_catalog_detail_rect_,equip_catalog_prev_,equip_catalog_next_,equip_catalog_back_;
static HroEqCatalogDetail equip_catalog_detail_;
static unsigned long equip_seen_detail_generation_;
#define EQ_HIT_MAX (HRO_EQ_MAX_ROWS+HRO_EQ_PREVIEW_ROWS+HRO_EQ_MAX_LINES)
typedef struct EquipItemHit {
	RECT icon,row;
	uint32_t item,ordinal;
	char label[HRO_EQ_TEXT];
} EquipItemHit;
static EquipItemHit equip_item_hits_[EQ_HIT_MAX];
static int equip_item_hit_count_;
static int equip_line_scroll_max_,equip_was_active_;
static int equip_drag_;static POINT equip_drag_start_,equip_drag_origin_;
enum EquipScrollPane {EQ_SCROLL_ROWS,EQ_SCROLL_RESULTS,EQ_SCROLL_LINES,EQ_SCROLL_CATALOG,EQ_SCROLL_CATALOG_RESULTS,EQ_SCROLL_CATALOG_DETAILS,EQ_SCROLL_COUNT};
typedef struct EquipScrollbar {RECT track,thumb;HroScrollModel model;int* offset;int page;} EquipScrollbar;
static EquipScrollbar equip_scrollbars_[EQ_SCROLL_COUNT];
static int equip_scroll_drag_=-1,equip_scroll_grab_;
static int equip_move_x_,equip_move_y_,equip_positioned_;

static void equip_fill(HDC dc,RECT r,COLORREF color) {
	HBRUSH b=CreateSolidBrush(color);FillRect(dc,&r,b);DeleteObject(b);
}
static void equip_border(HDC dc,RECT r,COLORREF color) {
	HBRUSH b=CreateSolidBrush(color);FrameRect(dc,&r,b);DeleteObject(b);
}
static void equip_text(HDC dc,RECT r,const char* text,COLORREF color,UINT flags) {
	SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
	DrawTextA(dc,text,-1,&r,flags|DT_NOPREFIX);
}
static EquipIcon* equip_icon_entry(uint32_t id) {
	EquipIcon* entry=NULL;
	for(int i=0;i<EQ_CACHE;++i) if(equip_icons_[i].id==id){entry=&equip_icons_[i];break;}
	if(!entry) {
		entry=&equip_icons_[equip_icon_next_++%EQ_CACHE];
		if(entry->image) DeleteObject(entry->image);
		memset(entry,0,sizeof(*entry));entry->id=id;
	}
	return entry;
}
static void equip_icon(HDC dc,RECT r,uint32_t id) {
	if(!id)return;
	EquipIcon* entry=equip_icon_entry(id);
	if(!entry->attempted) {
		entry->attempted=1;
		if(id<=INT32_MAX)entry->image=load_item_image((int)id,"");
	}
	draw_item_image(dc,r,&entry->image,&entry->attempted,(int)id,"");
}
static int equip_hexchar(char c) {
	return (c>='0'&&c<='9')||(c>='A'&&c<='F')||(c>='a'&&c<='f');
}
/* Strip dialog markup in the visual renderer, not from the native fallback.
 * Explicit item IDs supplied with rows/lines render the actual local icon. */
static void equip_plain(const char* src,char* dst,size_t cap) {
	size_t used=0;int info=0;
	while(*src&&used+1<cap) {
		if(!strncmp(src,"<INFO>",6)){info=1;src+=6;continue;}
		if(!strncmp(src,"</INFO>",7)){info=0;src+=7;continue;}
		if(*src=='<') {const char* q=strchr(src,'>');if(q){src=q+1;continue;}}
		if(*src=='^'&&strlen(src)>=7&&equip_hexchar(src[1])&&equip_hexchar(src[2])&&
			equip_hexchar(src[3])&&equip_hexchar(src[4])&&equip_hexchar(src[5])&&equip_hexchar(src[6])) {
			src+=7;continue;
		}
		if(src[0]=='^'&&(src[1]=='i'||src[1]=='I')&&src[2]=='[') {
			const char* q=strchr(src+3,']');if(q){src=q+1;continue;}
		}
		if(!info) dst[used++]=*src;
		++src;
	}
	dst[used]=0;
}
/* Hit boxes are rebuilt from the actual painted and clipped rows/lines,
 * including the current scroll offsets. The ID is the same one drawn. */
static void equip_add_item_hit(RECT icon,RECT row,RECT clip,uint32_t item,const char* label,uint32_t ordinal) {
	if(!item||equip_item_hit_count_>=EQ_HIT_MAX)return;
	EquipItemHit* h=&equip_item_hits_[equip_item_hit_count_];
	if(!IntersectRect(&h->icon,&icon,&clip)||!IntersectRect(&h->row,&row,&clip))return;
	h->item=item;h->ordinal=ordinal;
	equip_plain(label,h->label,sizeof(h->label));
	++equip_item_hit_count_;
}
static const EquipItemHit* equip_item_at(POINT point,int icon_only) {
	for(int i=equip_item_hit_count_-1;i>=0;--i) {
		const EquipItemHit* h=&equip_item_hits_[i];
		if(PtInRect(icon_only?&h->icon:&h->row,point))return h;
	}
	return NULL;
}
static void equip_inspect(HWND window,const EquipItemHit* h) {
	if(h)daily_info_select_equipment(window,h->item,h->label,equip_seen_generation_,h->ordinal,
		hro_eq_base_slots(&equip_view_,h->item),hro_eq_instance(&equip_view_,h->ordinal,h->item));
}
static void equip_button(HDC dc,RECT r,const char* title,int enabled,int primary) {
	equip_fill(dc,r,enabled?(primary?RGB(46,102,133):RGB(218,229,234)):RGB(222,226,228));
	equip_border(dc,r,RGB(142,164,173));
	equip_text(dc,r,title,enabled&&primary?RGB(255,255,255):RGB(56,73,81),
		DT_CENTER|DT_VCENTER|DT_SINGLELINE);
}
static int equip_max_scroll(int count,int page) {return count>page?count-page:0;}
static int equip_page(RECT r,int size){int n=(r.bottom-r.top-2)/size;return n>0?n:1;}
static int equip_can_close(void) {
	return equip_ui_failed_||(!equip_ui_pending_&&
		(equip_view_.type==HRO_EQ_MENU||equip_view_.type==HRO_EQ_CLOSE));
}
static void equip_request_close(void) {
	if(equip_ui_failed_) equip_hide_failed();
	else if(equip_can_close())
		equip_submit(equip_view_.serial,equip_view_.step,equip_view_.type==HRO_EQ_MENU?255:0);
}
static int equip_detail_height(HDC dc,int width,const HroEqLine* line,const char* plain) {
	if(!plain[0]&&!line->item) return 8;
	RECT measure={0,0,width-(line->item?40:12),0};
	if(measure.right<20)measure.right=20;
	DrawTextA(dc,plain,-1,&measure,DT_CALCRECT|DT_WORDBREAK|DT_NOPREFIX);
	int h=measure.bottom+8;
	if(line->item&&h<32)h=32;
	if(h<22)h=22;
	return h;
}
static void equip_scroll_thumb(HDC dc,int pane_id,RECT pane,int* offset,int total,int visible) {
	EquipScrollbar* sb=&equip_scrollbars_[pane_id];
	RECT track={pane.right-9,pane.top+2,pane.right-2,pane.bottom-2};
	HroScrollModel model=hro_scroll_model(track.bottom-track.top,total,visible,*offset);
	if(!model.max)return;
	sb->track=track;sb->model=model;sb->offset=offset;sb->page=visible;
	SetRect(&sb->thumb,track.left,track.top+model.thumb_start,track.right,track.top+model.thumb_start+model.thumb_size);
	equip_fill(dc,track,RGB(227,235,238));
	equip_fill(dc,sb->thumb,RGB(143,171,183));
}
static void equip_scroll_changed(HWND window) {
	equip_item_hit_count_=0;
	InvalidateRect(window,NULL,FALSE);
}
static void equip_cancel_scroll(HWND window) {
	equip_scroll_drag_=-1;
	if(!equip_drag_&&GetCapture()==window)ReleaseCapture();
}
static int equip_scroll_press(HWND window,POINT point) {
	for(int i=0;i<EQ_SCROLL_COUNT;++i) {
		EquipScrollbar* sb=&equip_scrollbars_[i];
		if(!sb->offset||!PtInRect(&sb->track,point))continue;
		if(PtInRect(&sb->thumb,point)) {
			equip_scroll_grab_=point.y-sb->thumb.top;equip_scroll_drag_=i;
			SetCapture(window);
		}else {
			int next=*sb->offset+(point.y<sb->thumb.top?-sb->page:sb->page);
			*sb->offset=hro_scroll_clamp(next,sb->model.max);
			equip_scroll_changed(window);
		}
		return 1;
	}
	return 0;
}
static void equip_scroll_move(HWND window,POINT point) {
	if(equip_scroll_drag_<0)return;
	EquipScrollbar* sb=&equip_scrollbars_[equip_scroll_drag_];
	if(!sb->offset){equip_cancel_scroll(window);return;}
	int next=hro_scroll_from_thumb(sb->model,point.y-sb->track.top-equip_scroll_grab_,*sb->offset);
	if(next!=*sb->offset){*sb->offset=next;equip_scroll_changed(window);}
}
static uint32_t equip_ui_choice(void) {
	return equip_layout_.grouped?
		hro_eq_group_choice(&equip_view_,&equip_layout_,equip_selected_,equip_result_selected_):
		hro_eq_primary_choice(&equip_view_,&equip_layout_,equip_selected_);
}
static void equip_draw_row(HDC dc,RECT pane,int j,int selected,int scroll,uint32_t item,const char* name,uint32_t ordinal) {
	RECT cell={pane.left+2,pane.top+2+j*EQ_ROW,pane.right-(scroll?11:2),pane.top+2+(j+1)*EQ_ROW-2};
	if(selected)equip_fill(dc,cell,RGB(195,222,235));
	else if(j&1)equip_fill(dc,cell,RGB(239,246,248));
	equip_border(dc,cell,RGB(224,233,237));
	RECT icon={cell.left+5,cell.top+2,cell.left+31,cell.bottom-2};
	equip_icon(dc,icon,item);
	equip_add_item_hit(icon,cell,pane,item,name,ordinal);
	RECT text={cell.left+(item?35:7),cell.top,cell.right-4,cell.bottom};
	char plain[HRO_EQ_TEXT];equip_plain(name,plain,sizeof(plain));
	equip_text(dc,text,plain,RGB(28,48,58),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
}
/* Reuse the Attendance batch reader for visible, uncached catalogue icons.
 * Each archive directory is read once per batch, not once per row. */
static void equip_catalog_warm_icons(int first,int count) {
	HroBitmapRequest requests[HRO_BITMAP_BATCH_MAX]={0};
	EquipIcon* entries[HRO_BITMAP_BATCH_MAX];
	int total=0;
	for(int i=first;i<first+count&&i<(int)equip_view_.catalog_count&&total<HRO_BITMAP_BATCH_MAX;++i) {
		uint32_t id=equip_view_.catalog[i].item;
		EquipIcon* e=equip_icon_entry(id);
		if(e->attempted)continue;
		e->attempted=1;
		if(id>INT32_MAX||!build_item_image_path((int)id,"",requests[total].path,sizeof(requests[total].path)))continue;
		entries[total++]=e;
	}
	if(total) {
		load_bitmap_batch(requests,total);
		for(int i=0;i<total;++i)entries[i]->image=requests[i].bitmap;
	}
}
static void equip_catalog_toggle(HWND window,int open) {
	equip_catalog_open_=open;
	equip_catalog_item_=equip_catalog_page_=0;equip_catalog_detail_scroll_=0;
	equip_catalog_result_selected_=-1;equip_catalog_result_scroll_=0;
	equip_cancel_scroll(window);memset(equip_scrollbars_,0,sizeof(equip_scrollbars_));
	equip_catalog_scroll_=0;equip_item_hit_count_=0;
	daily_info_close_equipment(window);
	InvalidateRect(window,NULL,FALSE);
}
static void equip_catalog_select(HWND window,uint32_t item,uint32_t page) {
	if(!equip_catalog_query(equip_view_.serial,equip_view_.step,item,page))return;
	equip_catalog_item_=item;equip_catalog_page_=page;equip_catalog_detail_scroll_=0;
	equip_catalog_result_selected_=-1;equip_catalog_result_scroll_=0;
	memset(&equip_catalog_presentation_,0,sizeof(equip_catalog_presentation_));
	equip_cancel_scroll(window);memset(equip_scrollbars_,0,sizeof(equip_scrollbars_));
	equip_item_hit_count_=0;daily_info_close_equipment(window);
	InvalidateRect(window,NULL,FALSE);
}
static int equip_catalog_detail_matches(void) {
	return equip_catalog_item_&&equip_catalog_detail_.item==equip_catalog_item_&&
		equip_catalog_detail_.page==equip_catalog_page_&&equip_catalog_detail_.step==equip_view_.step;
}
static void equip_catalog_draw_details(HDC dc,RECT area) {
	SetRectEmpty(&equip_catalog_prev_);SetRectEmpty(&equip_catalog_next_);
	const HroEqCatalogDetail* d=&equip_catalog_detail_;
	const int matches=equip_catalog_detail_matches();
	RECT results=area;
	results.bottom=area.top+(area.bottom-area.top)*63/100;
	RECT pane={area.left,results.bottom+22,area.right,area.bottom};
	RECT result_label={area.left,EQ_HEADER+3,area.right,55};
	equip_text(dc,result_label,equip_view_.kind==2?"POSSIBLE RESULTS":"AVAILABLE ENCHANTMENTS",
		RGB(48,85,104),DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
	RECT detail_label={pane.left,results.bottom+2,pane.right,pane.top-2};
	equip_text(dc,detail_label,"REQUIREMENTS & RESULT",RGB(48,85,104),DT_LEFT|DT_SINGLELINE|DT_VCENTER);
	equip_catalog_detail_rect_=pane;equip_catalog_results_rect_=results;
	equip_fill(dc,results,RGB(250,252,252));equip_border(dc,results,RGB(181,199,206));
	equip_fill(dc,pane,RGB(250,252,252));equip_border(dc,pane,RGB(181,199,206));
	equip_catalog_detail_max_=0;
	if(!matches||!d->ready) {
		RECT hint={results.left+8,results.top+8,results.right-8,results.bottom-8};
		equip_text(dc,hint,matches&&d->failed?"Details unavailable. Click the equipment again to retry.":
			"Loading requirements and possible results...",RGB(95,115,123),DT_WORDBREAK);
		if(matches&&d->failed) {
			SetRect(&equip_catalog_next_,results.right-77,results.bottom-26,results.right-3,results.bottom-2);
			equip_button(dc,equip_catalog_next_,"Retry",1,0);
		}
		return;
	}
	if(d->pages>1) {
		RECT nav={results.left+1,results.bottom-28,results.right-1,results.bottom-1};
		results.bottom=nav.top-1;equip_catalog_results_rect_=results;
		SetRect(&equip_catalog_prev_,nav.left+2,nav.top+2,nav.left+61,nav.bottom-2);
		SetRect(&equip_catalog_next_,nav.right-61,nav.top+2,nav.right-2,nav.bottom-2);
		equip_button(dc,equip_catalog_prev_,"Previous",d->page>0,0);
		equip_button(dc,equip_catalog_next_,"Next",d->page+1<d->pages,0);
		char page[48];snprintf(page,sizeof(page),"%u / %u",d->page+1,d->pages);
		RECT mid={equip_catalog_prev_.right,nav.top,equip_catalog_next_.left,nav.bottom};
		equip_text(dc,mid,page,RGB(73,95,106),DT_CENTER|DT_VCENTER|DT_SINGLELINE);
	}
	hro_eq_catalog_present(d,&equip_catalog_presentation_);
	const HroEqCatalogView* view=&equip_catalog_presentation_;
	if(equip_catalog_result_selected_<0||equip_catalog_result_selected_>=(int)view->count) {
		equip_catalog_result_selected_=view->count?0:-1;
		for(uint32_t i=0;i<view->count;++i)if(view->entries[i].result){equip_catalog_result_selected_=(int)i;break;}
	}
	int page=equip_page(results,EQ_ROW),max=equip_max_scroll((int)view->count,page);
	equip_catalog_result_scroll_=hro_scroll_clamp(equip_catalog_result_scroll_,max);
	for(int j=0;j<page;++j) {
		int i=equip_catalog_result_scroll_+j;if(i>=(int)view->count)break;
		const HroEqCatalogEntry* e=&view->entries[i];
		const char* label=e->label;
		if(view->count==1&&!e->result&&equip_view_.kind==2)label="Device effects & requirements";
		equip_draw_row(dc,results,j,i==equip_catalog_result_selected_,max,e->item,label,0);
	}
	equip_scroll_thumb(dc,EQ_SCROLL_CATALOG_RESULTS,results,&equip_catalog_result_scroll_,(int)view->count,page);
	HroEqLine detail[HRO_EQ_CATALOG_LINE_MAX];
	uint32_t count=hro_eq_catalog_requirements(d,view,equip_catalog_result_selected_,detail);
	int heights[HRO_EQ_CATALOG_LINE_MAX],total=8;
	for(uint32_t i=0;i<count;++i) {
		char plain[HRO_EQ_TEXT];equip_plain(detail[i].text,plain,sizeof(plain));
		heights[i]=equip_detail_height(dc,pane.right-pane.left-12,&detail[i],plain);
		total+=heights[i];
	}
	int visible=pane.bottom-pane.top-2;
	equip_catalog_detail_max_=total>visible?total-visible:0;
	equip_catalog_detail_scroll_=hro_scroll_clamp(equip_catalog_detail_scroll_,equip_catalog_detail_max_);
	int y=pane.top+4-equip_catalog_detail_scroll_,saved=SaveDC(dc);
	if(saved) {
		RECT clip={pane.left+1,pane.top+1,pane.right-10,pane.bottom-1};
		IntersectClipRect(dc,clip.left,clip.top,clip.right,clip.bottom);
		for(uint32_t i=0;i<count;++i) {
			const HroEqLine* line=&detail[i];int h=heights[i];
			if(y+h>pane.top&&y<pane.bottom) {
				RECT row={pane.left+1,y,pane.right-10,y+h};
				RECT icon={pane.left+6,y+2,pane.left+33,y+29};
				equip_icon(dc,icon,line->item);
				equip_add_item_hit(icon,row,clip,line->item,line->text,0);
				RECT text={pane.left+(line->item?40:8),y+3,pane.right-12,y+h-2};
				char plain[HRO_EQ_TEXT];equip_plain(line->text,plain,sizeof(plain));
				equip_text(dc,text,plain,RGB(33,50,59),DT_WORDBREAK);
			}
			y+=h;
		}
		RestoreDC(dc,saved);
	}
	equip_scroll_thumb(dc,EQ_SCROLL_CATALOG_DETAILS,pane,&equip_catalog_detail_scroll_,total,visible);
}

static void equip_draw_catalog(HDC dc,RECT r,RECT footer) {
	const int auto_open=hro_eq_catalog_auto_open(&equip_view_);
	SetRectEmpty(&equip_rows_rect_);SetRectEmpty(&equip_results_rect_);SetRectEmpty(&equip_lines_rect_);
	SetRectEmpty(&equip_primary_rect_);SetRectEmpty(&equip_catalog_link_);
	SetRectEmpty(&equip_catalog_back_);SetRectEmpty(&equip_catalog_detail_rect_);SetRectEmpty(&equip_catalog_results_rect_);
	SetRectEmpty(&equip_catalog_prev_);SetRectEmpty(&equip_catalog_next_);
	int selected=equip_catalog_item_&&equip_view_.catalog_query;
	int separate=selected&&r.right>=440;
	int show_list=!selected||separate;
	int split=separate?r.right*46/100:r.right-10;
	RECT label={10,EQ_HEADER+3,split,55};
	if(show_list)equip_text(dc,label,"COMPATIBLE EQUIPMENT",RGB(48,85,104),DT_LEFT|DT_SINGLELINE|DT_VCENTER);
	if(auto_open&&show_list&&!selected) {
		RECT hint={10,55,split,76};
		char reason[HRO_EQ_TEXT]="No eligible equipment for this operation.";
		if(equip_view_.line_count==1&&!equip_view_.lines[0].item)
			equip_plain(equip_view_.lines[0].text,reason,sizeof(reason));
		equip_text(dc,hint,reason,RGB(95,115,123),DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
	}
	RECT pane={10,auto_open&&!selected?79:57,split,r.bottom-EQ_FOOTER-8};
	SetRectEmpty(&equip_catalog_rect_);
	if(show_list) {
	equip_catalog_rect_=pane;
	equip_fill(dc,pane,RGB(250,252,252));equip_border(dc,pane,RGB(181,199,206));
	int page=equip_page(pane,EQ_CATALOG_ROW),max=equip_max_scroll((int)equip_view_.catalog_count,page);
	if(equip_catalog_scroll_>max)equip_catalog_scroll_=max;
	equip_catalog_warm_icons(equip_catalog_scroll_,page);
	for(int j=0;j<page;++j) {
		int i=equip_catalog_scroll_+j;if(i>=(int)equip_view_.catalog_count)break;
		const HroEqCatalogItem* e=&equip_view_.catalog[i];
		RECT cell={pane.left+2,pane.top+2+j*EQ_CATALOG_ROW,pane.right-(max?11:2),pane.top+2+(j+1)*EQ_CATALOG_ROW-2};
		equip_fill(dc,cell,e->item==equip_catalog_item_?RGB(195,222,235):j&1?RGB(239,246,248):RGB(250,252,252));
		equip_border(dc,cell,RGB(224,233,237));
		RECT icon={cell.left+5,cell.top+5,cell.left+31,cell.bottom-5};
		equip_icon(dc,icon,e->item);
		equip_add_item_hit(icon,cell,pane,e->item,e->name,0);
		RECT name={cell.left+38,cell.top+2,cell.right-5,cell.top+19};
		RECT reason={cell.left+38,cell.top+19,cell.right-5,cell.bottom};
		equip_text(dc,name,e->name,e->status==1?RGB(28,48,58):RGB(91,106,113),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
		equip_text(dc,reason,e->reason,e->status==1?RGB(46,111,76):e->status==2?RGB(132,87,41):RGB(105,119,124),
			DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
	}
	equip_scroll_thumb(dc,EQ_SCROLL_CATALOG,pane,&equip_catalog_scroll_,(int)equip_view_.catalog_count,page);
	}
	if(selected) {
		RECT detail={separate?split+10:10,57,r.right-10,r.bottom-EQ_FOOTER-8};
		equip_catalog_draw_details(dc,detail);
	}
	equip_fill(dc,footer,RGB(222,232,236));
	if(selected) {
		SetRect(&equip_catalog_back_,10,r.bottom-33,110,r.bottom-8);
		equip_button(dc,equip_catalog_back_,"Back to list",1,0);
	}else if(equip_view_.catalog_query) {
		RECT tip={auto_open?10:118,r.bottom-36,r.right-(auto_open?118:10),r.bottom-4};
		equip_text(dc,tip,"Click an equipment name to view its requirements.",RGB(73,95,106),
			DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
	}
	if(auto_open) {
		SetRect(&equip_primary_rect_,r.right-110,r.bottom-33,r.right-10,r.bottom-8);
		equip_button(dc,equip_primary_rect_,equip_ui_failed_?"Dismiss":"OK",!equip_ui_pending_,1);
	}else if(!selected) {
		SetRect(&equip_catalog_link_,10,r.bottom-33,110,r.bottom-8);
		equip_button(dc,equip_catalog_link_,"Back",!equip_ui_pending_&&!equip_ui_failed_,0);
	}
}
static void equip_draw(HDC dc,RECT r) {
	equip_item_hit_count_=0;memset(equip_scrollbars_,0,sizeof(equip_scrollbars_));
	RECT header={0,0,r.right,EQ_HEADER},footer={0,r.bottom-EQ_FOOTER,r.right,r.bottom};
	equip_fill(dc,r,RGB(237,242,244));equip_border(dc,r,RGB(94,117,129));
	equip_fill(dc,header,RGB(36,74,96));
	HFONT old=(HFONT)SelectObject(dc,(HFONT)GetStockObject(DEFAULT_GUI_FONT));
	RECT title={13,0,r.right-48,EQ_HEADER};
	equip_text(dc,title,equip_view_.kind==2?"Lapine":"Enchant",
		RGB(255,255,255),DT_LEFT|DT_SINGLELINE|DT_VCENTER);
	SetRect(&equip_close_rect_,r.right-35,3,r.right-4,EQ_HEADER-3);
	HPEN close_pen=CreatePen(PS_SOLID,1,equip_can_close()?RGB(255,255,255):RGB(119,153,169));
	if(close_pen) {
		HPEN old_pen=(HPEN)SelectObject(dc,close_pen);
		int cx=(equip_close_rect_.left+equip_close_rect_.right)/2,cy=EQ_HEADER/2;
		MoveToEx(dc,cx-5,cy-5,NULL);LineTo(dc,cx+6,cy+6);
		MoveToEx(dc,cx-5,cy+5,NULL);LineTo(dc,cx+6,cy-6);
		SelectObject(dc,old_pen);DeleteObject(close_pen);
	}
	SetRectEmpty(&equip_catalog_link_);SetRectEmpty(&equip_catalog_rect_);
	if(equip_catalog_open_&&hro_eq_catalog_available(&equip_view_)) {
		equip_draw_catalog(dc,r,footer);SelectObject(dc,old);return;
	}
	int has_rows=equip_layout_.count>0;
	int split=has_rows?(r.right*46/100):0;
	RECT lines={has_rows?split+10:10,57,r.right-10,r.bottom-EQ_FOOTER-8};
	RECT rows={10,57,split,r.bottom-EQ_FOOTER-8};
	equip_rows_rect_=rows;SetRectEmpty(&equip_results_rect_);
	RECT label={10,EQ_HEADER+3,has_rows?split:r.right-10,55};
	if(has_rows) {
		equip_text(dc,label,equip_layout_.direct?"EQUIPMENT":"AVAILABLE CHOICES",RGB(48,85,104),DT_LEFT|DT_SINGLELINE|DT_VCENTER);
		equip_fill(dc,rows,RGB(250,252,252));equip_border(dc,rows,RGB(181,199,206));
		int page=equip_page(rows,EQ_ROW);
		int max=equip_max_scroll((int)equip_layout_.count,page);
		if(equip_row_scroll_>max)equip_row_scroll_=max;
		for(int j=0;j<page;++j) {
			int i=equip_row_scroll_+j;if(i>=(int)equip_layout_.count)break;
			const HroEqRow* row=&equip_view_.rows[equip_layout_.ordinal[i]-1];
			const HroEqLine* gear=hro_eq_group_equipment(&equip_view_,&equip_layout_,i);
			equip_draw_row(dc,rows,j,i==equip_selected_,max,gear?gear->item:row->item,
				gear?gear->text:hro_eq_visible_label(row,&equip_layout_),equip_layout_.ordinal[i]);
		}
		equip_scroll_thumb(dc,EQ_SCROLL_ROWS,rows,&equip_row_scroll_,(int)equip_layout_.count,page);
		label.left=lines.left;label.right=lines.right;
	}
	equip_text(dc,label,equip_layout_.grouped?"AVAILABLE ENCHANTMENTS":equip_layout_.direct?"POSSIBLE RESULTS":equip_layout_.confirm?"CONFIRM OPERATION":equip_view_.type==HRO_EQ_CLOSE?"RESULT":"DETAILS",RGB(48,85,104),DT_LEFT|DT_SINGLELINE|DT_VCENTER);
	if(equip_layout_.grouped&&has_rows) {
		RECT results=lines;
		int pane_height=lines.bottom-lines.top;
		results.bottom=results.top+pane_height*63/100;
		lines.top=results.bottom+22;
		equip_results_rect_=results;
		equip_fill(dc,results,RGB(250,252,252));equip_border(dc,results,RGB(181,199,206));
		uint32_t choices[HRO_EQ_PREVIEW_ROWS];
		int count=(int)hro_eq_group_choices(&equip_view_,&equip_layout_,equip_selected_,choices);
		int page=equip_page(results,EQ_ROW),max=equip_max_scroll(count,page);
		if(equip_result_scroll_>max)equip_result_scroll_=max;
		for(int j=0;j<page;++j) {
			int i=equip_result_scroll_+j;if(i>=count)break;
			const HroEqRow* row=&equip_view_.rows[choices[i]-1];
			equip_draw_row(dc,results,j,i==equip_result_selected_,max,row->item,hro_eq_visible_label(row,&equip_layout_),0);
		}
		equip_scroll_thumb(dc,EQ_SCROLL_RESULTS,results,&equip_result_scroll_,count,page);
		if(!count){
			RECT hint={results.left+8,results.top+8,results.right-8,results.bottom-8};
			equip_text(dc,hint,"Select equipment.",RGB(95,115,123),DT_WORDBREAK);
		}
		RECT detail_label={lines.left,results.bottom+2,lines.right,lines.top-2};
		equip_text(dc,detail_label,"REQUIREMENTS & RESULT",RGB(48,85,104),DT_LEFT|DT_SINGLELINE|DT_VCENTER);
	}
	equip_lines_rect_=lines;
	equip_fill(dc,lines,RGB(250,252,252));equip_border(dc,lines,RGB(181,199,206));
	/* Use actual wrapped-text heights rather than one oversized fixed row
	 * per message. Pixel scrolling also handles an unusually long line. */
	int heights[HRO_EQ_MAX_LINES],total=8;
	uint32_t shown_lines=equip_view_.line_count;
	/* Nothing is sent on a local equipment click. The common server
	 * preview becomes visible only for a valid selected target. */
	const HroEqLine* detail_lines=equip_view_.lines;
	if(equip_layout_.direct) {
		uint32_t choice=equip_ui_choice();
		detail_lines=choice?hro_eq_preview_lines(&equip_view_,choice,&shown_lines):NULL;
		if(!detail_lines)shown_lines=0;
		else if(equip_layout_.grouped&&shown_lines){++detail_lines;--shown_lines;}
	}
	int pane_width=lines.right-lines.left-12;
	for(uint32_t i=0;i<shown_lines;++i) {
		char plain[HRO_EQ_TEXT];equip_plain(detail_lines[i].text,plain,sizeof(plain));
		heights[i]=equip_detail_height(dc,pane_width,&detail_lines[i],plain);
		total+=heights[i];
	}
	int visible=lines.bottom-lines.top-2;
	equip_line_scroll_max_=total>visible?total-visible:0;
	if(equip_line_scroll_>equip_line_scroll_max_)equip_line_scroll_=equip_line_scroll_max_;
	int y=lines.top+4-equip_line_scroll_,save=SaveDC(dc);
	if(save) {
		IntersectClipRect(dc,lines.left+1,lines.top+1,lines.right-10,lines.bottom-1);
		for(uint32_t i=0;i<shown_lines;++i) {
			const HroEqLine* line=&detail_lines[i];int h=heights[i];
			if(y+h>lines.top&&y<lines.bottom) {
				RECT icon={lines.left+6,y+2,lines.left+33,y+29};
				equip_icon(dc,icon,line->item);
				RECT hitrow={lines.left+1,y,lines.right-10,y+h};
				RECT clip={lines.left+1,lines.top+1,lines.right-10,lines.bottom-1};
				uint32_t ordinal=0;
				// Only the first equipment line of the exact selected
				// preview can refer to an instance. Cost/result icons are base items.
				if(equip_layout_.direct&&!equip_layout_.grouped&&i==0) {
					uint32_t choice=equip_ui_choice();
					const HroEqRowPreview* preview=hro_eq_find_preview(&equip_view_,choice);
					if(preview&&line==preview->lines&&hro_eq_instance(&equip_view_,choice,line->item))ordinal=choice;
				}
				equip_add_item_hit(icon,hitrow,clip,line->item,line->text,ordinal);
				RECT text={lines.left+(line->item?40:8),y+3,lines.right-12,y+h-2};
				char plain[HRO_EQ_TEXT];equip_plain(line->text,plain,sizeof(plain));
				equip_text(dc,text,plain,RGB(33,50,59),DT_WORDBREAK);
			}
			y+=h;
		}
		RestoreDC(dc,save);
	}
	equip_scroll_thumb(dc,EQ_SCROLL_LINES,lines,&equip_line_scroll_,total,visible);
	if(!shown_lines) {
		RECT hint={lines.left+8,lines.top+8,lines.right-8,lines.bottom-8};
		const char* message=equip_layout_.grouped?
			(!has_rows?"Preview unavailable. Close and reopen.":equip_selected_<0?"Select equipment first.":"Choose an enchantment to view its requirements."):
			equip_layout_.direct?
			((equip_view_.inline_ready||equip_view_.rows_ready)?"Select an option to view possible results.":"Preview unavailable. Close and reopen."):
			has_rows?"Choose an available option.":"Waiting for the server.";
		equip_text(dc,hint,message,RGB(95,115,123),DT_WORDBREAK);
	}
	equip_fill(dc,footer,RGB(222,232,236));
	SetRectEmpty(&equip_primary_rect_);
	int show_primary=equip_ui_failed_||equip_view_.type!=HRO_EQ_MENU||has_rows||equip_layout_.confirm;
	if(show_primary) {
		SetRect(&equip_primary_rect_,r.right-110,r.bottom-33,r.right-10,r.bottom-8);
		const char* primary=equip_ui_failed_?"Dismiss":equip_view_.type==HRO_EQ_NEXT?"Continue":
			equip_view_.type==HRO_EQ_CLOSE?"OK":equip_layout_.direct?"Apply":equip_layout_.confirm?
			(equip_view_.kind==2?"Apply":"Confirm"):"Select";
		int enabled=equip_ui_failed_||(!equip_ui_pending_&&(equip_view_.type!=HRO_EQ_MENU||
			equip_ui_choice()));
		equip_button(dc,equip_primary_rect_,primary,enabled,1);
	}
	// The catalogue is a local, read-only view, not an NPC menu entry.
	if(hro_eq_catalog_available(&equip_view_)&&!equip_ui_pending_&&!equip_ui_failed_) {
		SetRect(&equip_catalog_link_,10,r.bottom-33,160,r.bottom-8);
		equip_button(dc,equip_catalog_link_,"Compatible equipment",1,0);
	}
	// The titlebar X is the only cancellation control.
	int status_right=show_primary?equip_primary_rect_.left-6:r.right-10;
	RECT status={IsRectEmpty(&equip_catalog_link_)?10:equip_catalog_link_.right+8,r.bottom-36,status_right,r.bottom-4};
	const char* message=equip_ui_failed_?"Request expired. Reopen or relog.":equip_ui_pending_?"Waiting for server...":
		(equip_line_scroll_max_||equip_max_scroll((int)equip_layout_.count,equip_page(rows,EQ_ROW)))?"Scroll for more.":"";
	equip_text(dc,status,message,RGB(73,95,106),DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
	SelectObject(dc,old);
}
static LRESULT CALLBACK equip_window_proc(HWND window,UINT msg,WPARAM w,LPARAM l) {
	POINT pt={(short)LOWORD(l),(short)HIWORD(l)};
	switch(msg) {
	case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
	case WM_ERASEBKGND:return 1;
	case WM_SIZE:
		equip_cancel_scroll(window);memset(equip_scrollbars_,0,sizeof(equip_scrollbars_));
		equip_item_hit_count_=0;InvalidateRect(window,NULL,FALSE);return 0;
	case WM_SETCURSOR:
		if(LOWORD(l)==HTCLIENT) {
			SetCursor(hro_overlay_cursor());return TRUE;
		}
		break;
	case WM_RBUTTONUP:
		equip_inspect(window,equip_item_at(pt,0));return 0;
	case WM_LBUTTONDOWN:
		if(equip_scroll_press(window,pt))return 0;
		if(PtInRect(&equip_close_rect_,pt)) {equip_request_close();return 0;}
		if(pt.y<EQ_HEADER) {
			equip_drag_=1;GetCursorPos(&equip_drag_start_);
			RECT r;GetWindowRect(window,&r);equip_drag_origin_.x=r.left;equip_drag_origin_.y=r.top;
			SetCapture(window);return 0;
		}
		if(!equip_ui_pending_&&!equip_ui_failed_&&PtInRect(&equip_catalog_link_,pt)) {
			equip_catalog_toggle(window,!equip_catalog_open_);return 0;
		}
		if(equip_catalog_open_&&hro_eq_catalog_available(&equip_view_)) {
			if(PtInRect(&equip_primary_rect_,pt)&&hro_eq_catalog_auto_open(&equip_view_))equip_request_close();
			else if(PtInRect(&equip_catalog_back_,pt)) {
				equip_catalog_item_=equip_catalog_page_=0;equip_catalog_detail_scroll_=0;
				equip_catalog_result_selected_=-1;equip_catalog_result_scroll_=0;
				memset(equip_scrollbars_,0,sizeof(equip_scrollbars_));
				equip_item_hit_count_=0;InvalidateRect(window,NULL,FALSE);
			}else if(equip_catalog_item_&&equip_catalog_detail_matches()&&PtInRect(&equip_catalog_prev_,pt)) {
				if(equip_catalog_detail_.ready&&equip_catalog_page_)equip_catalog_select(window,equip_catalog_item_,equip_catalog_page_-1);
			}else if(equip_catalog_item_&&equip_catalog_detail_matches()&&PtInRect(&equip_catalog_next_,pt)) {
				if(equip_catalog_detail_.failed)equip_catalog_select(window,equip_catalog_item_,equip_catalog_page_);
				else if(equip_catalog_detail_.ready&&equip_catalog_page_+1<equip_catalog_detail_.pages)
					equip_catalog_select(window,equip_catalog_item_,equip_catalog_page_+1);
			}else if(equip_catalog_detail_matches()&&equip_catalog_detail_.ready&&PtInRect(&equip_catalog_results_rect_,pt)) {
				equip_inspect(window,equip_item_at(pt,1));
				int y=pt.y-equip_catalog_results_rect_.top-2;
				int i=equip_catalog_result_scroll_+y/EQ_ROW;
				if(y>=0&&y<equip_page(equip_catalog_results_rect_,EQ_ROW)*EQ_ROW&&i<(int)equip_catalog_presentation_.count&&i!=equip_catalog_result_selected_) {
					equip_catalog_result_selected_=i;equip_catalog_detail_scroll_=0;
					memset(&equip_scrollbars_[EQ_SCROLL_CATALOG_DETAILS],0,sizeof(EquipScrollbar));
					equip_item_hit_count_=0;InvalidateRect(window,NULL,FALSE);
				}
			}else if(equip_view_.catalog_query&&PtInRect(&equip_catalog_rect_,pt)&&!equip_item_at(pt,1)) {
				const EquipItemHit* hit=equip_item_at(pt,0);
				if(hit&&!equip_ui_pending_&&!equip_ui_failed_)equip_catalog_select(window,hit->item,0);
			}else equip_inspect(window,equip_item_at(pt,0));
			return 0;
		}
		// Inspecting never submits an NPC response. Row clicks still select,
		// while clicking the icon also opens its local item information.
		equip_inspect(window,equip_item_at(pt,1));
		if(PtInRect(&equip_lines_rect_,pt)) {
			if(!equip_item_at(pt,1))equip_inspect(window,equip_item_at(pt,0));
			return 0;
		}
		if(!equip_ui_pending_&&!equip_ui_failed_&&equip_layout_.count&&PtInRect(&equip_rows_rect_,pt)) {
			int y=pt.y-equip_rows_rect_.top-2;
			int i=equip_row_scroll_+y/EQ_ROW;
			if(y>=0&&y<equip_page(equip_rows_rect_,EQ_ROW)*EQ_ROW&&i<(int)equip_layout_.count){
				uint32_t nav=hro_eq_navigation_choice(&equip_view_,&equip_layout_,i);
				if(nav) equip_submit(equip_view_.serial,equip_view_.step,nav);
				else if(equip_selected_!=i) {
					equip_selected_=i;equip_result_selected_=-1;equip_result_scroll_=equip_line_scroll_=0;
					equip_item_hit_count_=0;InvalidateRect(window,NULL,FALSE);
				}
			}
			return 0;
		}
		if(!equip_ui_pending_&&!equip_ui_failed_&&equip_layout_.grouped&&PtInRect(&equip_results_rect_,pt)) {
			uint32_t choices[HRO_EQ_PREVIEW_ROWS];
			int count=(int)hro_eq_group_choices(&equip_view_,&equip_layout_,equip_selected_,choices);
			int y=pt.y-equip_results_rect_.top-2,i=equip_result_scroll_+y/EQ_ROW;
			if(y>=0&&y<equip_page(equip_results_rect_,EQ_ROW)*EQ_ROW&&i<count) {
				if(equip_result_selected_!=i) {
					equip_result_selected_=i;equip_line_scroll_=0;equip_item_hit_count_=0;InvalidateRect(window,NULL,FALSE);
				}
			}
			return 0;
		}
		if(PtInRect(&equip_primary_rect_,pt)) {
			if(equip_ui_failed_)equip_hide_failed();
			else if(!equip_ui_pending_) {
				uint32_t choice=equip_ui_choice();
				if(equip_view_.type!=HRO_EQ_MENU||choice)
					equip_submit(equip_view_.serial,equip_view_.step,choice);
			}
			return 0;
		}
		return 0;
	case WM_MOUSEMOVE:
		if(equip_scroll_drag_>=0){equip_scroll_move(window,pt);return 0;}
		if(equip_drag_) {
			POINT cursor;GetCursorPos(&cursor);
			int x=equip_drag_origin_.x+cursor.x-equip_drag_start_.x,y=equip_drag_origin_.y+cursor.y-equip_drag_start_.y;
			POINT origin={0,0};ClientToScreen(game_,&origin);
			equip_move_x_=x-origin.x;equip_move_y_=y-origin.y;equip_positioned_=1;
			SetWindowPos(window,NULL,x,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
		}
		return 0;
	case WM_LBUTTONUP:
		equip_drag_=0;equip_cancel_scroll(window);return 0;
	case WM_CAPTURECHANGED:
		equip_drag_=0;equip_scroll_drag_=-1;return 0;
	case WM_MOUSEWHEEL:{
		POINT cursor=pt;ScreenToClient(window,&cursor);
		int delta=(short)HIWORD(w)>0?-1:1;
		if(equip_catalog_open_&&hro_eq_catalog_available(&equip_view_)) {
			if(equip_catalog_item_&&PtInRect(&equip_catalog_detail_rect_,cursor)) {
				equip_catalog_detail_scroll_+=delta*38;
				if(equip_catalog_detail_scroll_<0)equip_catalog_detail_scroll_=0;
				if(equip_catalog_detail_scroll_>equip_catalog_detail_max_)equip_catalog_detail_scroll_=equip_catalog_detail_max_;
				equip_item_hit_count_=0;InvalidateRect(window,NULL,FALSE);return 0;
			}
			if(equip_catalog_item_&&PtInRect(&equip_catalog_results_rect_,cursor)) {
				int max=equip_max_scroll((int)equip_catalog_presentation_.count,equip_page(equip_catalog_results_rect_,EQ_ROW));
				equip_catalog_result_scroll_=hro_scroll_clamp(equip_catalog_result_scroll_+delta,max);
				equip_scroll_changed(window);return 0;
			}
			int max=equip_max_scroll((int)equip_view_.catalog_count,equip_page(equip_catalog_rect_,EQ_CATALOG_ROW));
			equip_catalog_scroll_+=delta;if(equip_catalog_scroll_<0)equip_catalog_scroll_=0;if(equip_catalog_scroll_>max)equip_catalog_scroll_=max;
		}else if(equip_layout_.count&&PtInRect(&equip_rows_rect_,cursor)) {
			int max=equip_max_scroll((int)equip_layout_.count,equip_page(equip_rows_rect_,EQ_ROW));
			equip_row_scroll_+=delta;if(equip_row_scroll_<0)equip_row_scroll_=0;if(equip_row_scroll_>max)equip_row_scroll_=max;
		}else if(equip_layout_.grouped&&PtInRect(&equip_results_rect_,cursor)) {
			uint32_t choices[HRO_EQ_PREVIEW_ROWS];
			int count=(int)hro_eq_group_choices(&equip_view_,&equip_layout_,equip_selected_,choices);
			int max=equip_max_scroll(count,equip_page(equip_results_rect_,EQ_ROW));
			equip_result_scroll_+=delta;if(equip_result_scroll_<0)equip_result_scroll_=0;if(equip_result_scroll_>max)equip_result_scroll_=max;
		}else {
			equip_line_scroll_+=delta*38;
			if(equip_line_scroll_<0)equip_line_scroll_=0;
			if(equip_line_scroll_>equip_line_scroll_max_)equip_line_scroll_=equip_line_scroll_max_;
		}
		equip_item_hit_count_=0;InvalidateRect(window,NULL,FALSE);return 0;
	}
	case WM_CLOSE:
		equip_request_close();
		return 0;
	case WM_PAINT:{
		PAINTSTRUCT ps;HDC dc=BeginPaint(window,&ps);RECT r;GetClientRect(window,&r);
		HDC mem=CreateCompatibleDC(dc);HBITMAP bm=CreateCompatibleBitmap(dc,r.right,r.bottom);
		if(mem&&bm){HBITMAP old=(HBITMAP)SelectObject(mem,bm);equip_draw(mem,r);BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);SelectObject(mem,old);}
		else equip_draw(dc,r);
		if(bm)DeleteObject(bm);if(mem)DeleteDC(mem);EndPaint(window,&ps);return 0;
	}
	case WM_DESTROY:
		equip_cancel_scroll(window);
		daily_info_close_equipment(window);equip_item_hit_count_=0;
		for(int i=0;i<EQ_CACHE;++i)if(equip_icons_[i].image)DeleteObject(equip_icons_[i].image);
		memset(equip_icons_,0,sizeof(equip_icons_));return 0;
	}
	return DefWindowProcA(window,msg,w,l);
}
static void equip_create_window(HINSTANCE instance) {
	WNDCLASSA wc={0};wc.lpfnWndProc=equip_window_proc;wc.hInstance=instance;
	wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.lpszClassName="HROEquipmentEnhancement";
	RegisterClassA(&wc);
	equip_window_=CreateWindowExA(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED,
		wc.lpszClassName,"Equipment Enhancement",WS_POPUP,0,0,EQ_W,EQ_H,game_,NULL,instance,NULL);
	if(equip_window_)SetLayeredWindowAttributes(equip_window_,0,255,LWA_ALPHA);
}
static void equip_update_window(void) {
	if(!equip_window_)return;
	hro_observe_game_cursor();
	unsigned long prev=equip_seen_generation_;
	int active=equip_snapshot(&equip_view_,&equip_seen_generation_,&equip_ui_pending_,&equip_ui_failed_);
	int detail_changed=equip_catalog_detail_snapshot(&equip_catalog_detail_,&equip_seen_detail_generation_);
	if(!active||!equip_was_active_||equip_view_.serial!=equip_ui_serial_||equip_view_.step!=equip_ui_step_) {
		daily_info_close_equipment(equip_window_);equip_item_hit_count_=0;
	}
	if(active&&(!equip_was_active_||equip_view_.serial!=equip_ui_serial_||equip_view_.step!=equip_ui_step_||
		(prev!=equip_seen_generation_&&!equip_ui_pending_&&!equip_ui_failed_))) {
		equip_ui_serial_=equip_view_.serial;equip_ui_step_=equip_view_.step;
		hro_eq_present(&equip_view_,&equip_layout_);
		equip_catalog_open_=hro_eq_catalog_auto_open(&equip_view_);equip_catalog_scroll_=0;
		equip_catalog_item_=equip_catalog_page_=0;equip_catalog_detail_scroll_=0;
		equip_catalog_result_selected_=-1;equip_catalog_result_scroll_=0;
		equip_cancel_scroll(equip_window_);memset(equip_scrollbars_,0,sizeof(equip_scrollbars_));
		equip_selected_=equip_result_selected_=-1;equip_result_scroll_=equip_row_scroll_=equip_line_scroll_=equip_line_scroll_max_=0;
	}
	equip_was_active_=active;
	// An owned, non-topmost popup follows the game's stacking order.
	// Keep it visible when another application gets focus, but never float
	// above unrelated apps or remain visible while the game is minimized.
	if(!active||!IsWindow(game_)||!IsWindowVisible(game_)||IsIconic(game_)) {
		equip_drag_=0;equip_cancel_scroll(equip_window_);memset(equip_scrollbars_,0,sizeof(equip_scrollbars_));
		if(IsWindowVisible(equip_window_))ShowWindow(equip_window_,SW_HIDE);return;
	}
	RECT r;POINT origin={0,0};GetClientRect(game_,&r);ClientToScreen(game_,&origin);
	int target_width=equip_layout_.grouped?EQ_GROUP_W:EQ_W,target_height=equip_layout_.grouped?EQ_GROUP_H:EQ_H;
	/* Small acknowledgement/error panels should not occupy half the game.
	 * Long result text retains the full scrollable body. */
	if(equip_catalog_open_&&hro_eq_catalog_available(&equip_view_)) {
		target_width=equip_catalog_item_?EQ_GROUP_W:EQ_W;target_height=equip_catalog_item_?EQ_GROUP_H:420;
	} else if(equip_view_.type==HRO_EQ_CLOSE&&equip_view_.line_count<=3) {
		target_width=440;target_height=190;
	} else if(!equip_layout_.direct&&equip_layout_.count&&equip_layout_.count<=3&&equip_view_.line_count<=4) {
		target_height=285;
	}
	int width=r.right<target_width?r.right:target_width,height=r.bottom<target_height?r.bottom:target_height;
	if(width<300||height<(equip_layout_.grouped?260:170)){ShowWindow(equip_window_,SW_HIDE);return;}
	int x=equip_positioned_?equip_move_x_:(r.right-width)/2;
	int y=equip_positioned_?equip_move_y_:(r.bottom-height)/2;
	if(x<0)x=0;if(y<0)y=0;if(x>r.right-width)x=r.right-width;if(y>r.bottom-height)y=r.bottom-height;
	RECT current;GetWindowRect(equip_window_,&current);
	int changed=prev!=equip_seen_generation_||detail_changed||!IsWindowVisible(equip_window_);
	if(changed||current.left!=origin.x+x||current.top!=origin.y+y||current.right-current.left!=width||current.bottom-current.top!=height) {
		SetWindowPos(equip_window_,NULL,origin.x+x,origin.y+y,width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOZORDER);
		InvalidateRect(equip_window_,NULL,FALSE);
	}
}
#endif
