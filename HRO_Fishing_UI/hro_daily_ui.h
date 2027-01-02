#ifndef HRO_DAILY_UI_H
#define HRO_DAILY_UI_H
#include "hro_daily_visibility.h"

#define DAILY_W 526
#define DAILY_H 384
static HBITMAP daily_icons_[HRO_DAILY_MAX], daily_slots_[2];
static uint32_t daily_icon_ids_[HRO_DAILY_MAX];
static char daily_icon_resources_[HRO_DAILY_MAX][64];
static int daily_icon_attempted_[HRO_DAILY_MAX], daily_slots_attempted_;
static int daily_selected_ = -1;
static unsigned long daily_painted_generation_;
static uint32_t daily_painted_claimed_, daily_painted_can_claim_;
static int daily_painted_pending_, daily_painted_result_;

#define HRO_DAILY_ASSETS_READY (WM_APP+73)
typedef struct DailyAssetBatch {
    HWND owner;
    int count;
    int slot[HRO_BITMAP_BATCH_MAX];
    uint32_t ids[HRO_BITMAP_BATCH_MAX];
    char resources[HRO_BITMAP_BATCH_MAX][64];
    HroBitmapRequest requests[HRO_BITMAP_BATCH_MAX];
} DailyAssetBatch;
static int daily_assets_running_;
static PVOID volatile daily_assets_ready_;
static void daily_assets_free(DailyAssetBatch* batch) {
    for(int k=0;k<batch->count;++k)
        if(batch->requests[k].bitmap) DeleteObject(batch->requests[k].bitmap);
    HeapFree(GetProcessHeap(),0,batch);
}
static DWORD WINAPI daily_load_assets_thread(LPVOID arg) {
    DailyAssetBatch* batch=(DailyAssetBatch*)arg;
    load_bitmap_batch(batch->requests,batch->count);
    InterlockedExchangePointer(&daily_assets_ready_,batch);
    PostMessageA(batch->owner,HRO_DAILY_ASSETS_READY,0,0);
    return 0;
}
static void daily_assets_complete(DailyAssetBatch* batch) {
    daily_assets_running_=0;
    for(int k=0;k<batch->count;++k) {
        int i=batch->slot[k];
        if (i>=HRO_DAILY_MAX) {
            daily_slots_[i-HRO_DAILY_MAX]=batch->requests[k].bitmap;
            batch->requests[k].bitmap=NULL;
        } else if (daily_icon_ids_[i]==batch->ids[k] &&
            !strcmp(daily_icon_resources_[i],batch->resources[k])) {
            daily_icon_attempted_[i]=1;
            daily_icons_[i]=batch->requests[k].bitmap;
            batch->requests[k].bitmap=NULL;
        }
    }
    daily_assets_free(batch);
    InvalidateRect(daily_window_,NULL,FALSE);
}
static void daily_prepare_assets(const HroDailyCatalog* view) {
    if(daily_assets_running_) return;
    int pending=!daily_slots_attempted_;
    for(int i=0;i<(int)view->total && i<HRO_DAILY_MAX;++i)
        if(!daily_icon_attempted_[i]) pending=1;
    if(!pending) return;
    DailyAssetBatch* batch=(DailyAssetBatch*)HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*batch));
    if(!batch) return;
    batch->owner=daily_window_;
    if(!daily_slots_attempted_) {
        daily_slots_attempted_=1;
        for(int i=0;i<2;++i) {
            int k=batch->count++;
            batch->slot[k]=HRO_DAILY_MAX+i;
            hro_join(batch->requests[k].path,sizeof(batch->requests[k].path),
                "data\\texture\\\xC0\xAF\xC0\xFA\xC0\xCE\xC5\xCD\xC6\xE4\xC0\xCC\xBD\xBA\\check_attendance\\",i?"bt_slot_b.bmp":"bt_slot_a.bmp","");
        }
    }
    for(int i=0;i<(int)view->total && i<HRO_DAILY_MAX;++i) {
        if(daily_icon_attempted_[i]) continue;
        int k=batch->count++;
        batch->slot[k]=i;
        batch->ids[k]=view->rewards[i].id;
        lstrcpynA(batch->resources[k],view->rewards[i].resource,sizeof(batch->resources[k]));
        if(view->rewards[i].id<=INT_MAX)
            build_item_image_path((int)view->rewards[i].id,view->rewards[i].resource,
                batch->requests[k].path,sizeof(batch->requests[k].path));
    }
    daily_assets_running_=1;
    HANDLE worker=CreateThread(NULL,0,daily_load_assets_thread,batch,0,NULL);
    if(worker) CloseHandle(worker);
    else { load_bitmap_batch(batch->requests,batch->count); daily_assets_complete(batch); }
}

static void daily_bitmap(HDC dc, HBITMAP image, RECT bounds, int original_size) {
	BITMAP bitmap;
	if (!image || !GetObject(image, sizeof(bitmap), &bitmap) || bitmap.bmWidth <= 0 || bitmap.bmHeight <= 0) return;
	int w = bounds.right - bounds.left, h = bounds.bottom - bounds.top;
	if (original_size) {
		if (w > bitmap.bmWidth) w = bitmap.bmWidth;
		if (h > bitmap.bmHeight) h = bitmap.bmHeight;
	}
	if ((int64_t)w * bitmap.bmHeight > (int64_t)h * bitmap.bmWidth)
		w = h * bitmap.bmWidth / bitmap.bmHeight;
	else
		h = w * bitmap.bmHeight / bitmap.bmWidth;
	if (w <= 0 || h <= 0) return;
	HDC source = CreateCompatibleDC(dc);
	if (!source) return;
	HBITMAP old = (HBITMAP)SelectObject(source, image);
	TransparentBlt(dc, bounds.left + (bounds.right - bounds.left - w) / 2,
		bounds.top + (bounds.bottom - bounds.top - h) / 2, w, h, source,
		0, 0, bitmap.bmWidth, bitmap.bmHeight, RGB(255, 0, 255));
	SelectObject(source, old);
	DeleteDC(source);
}

static void daily_text(HDC dc, RECT rect, const char* text, COLORREF color, UINT flags) {
	SetTextColor(dc, color);
	DrawTextA(dc, text, -1, &rect, flags | DT_NOPREFIX);
}

/* Compact, classic game-window chrome. These are HikariRO's custom
 * layout/colors; official slot and item textures are loaded separately. */
static void daily_edges(HDC dc, RECT box, COLORREF light, COLORREF dark) {
	RECT top = {box.left, box.top, box.right, box.top+1};
	RECT left = {box.left, box.top+1, box.left+1, box.bottom};
	RECT bottom = {box.left+1, box.bottom-1, box.right, box.bottom};
	RECT right = {box.right-1, box.top+1, box.right, box.bottom};
	fill_color(dc, top, light); fill_color(dc, left, light);
	fill_color(dc, right, dark); fill_color(dc, bottom, dark);
}
static void daily_bevel(HDC dc, RECT box, COLORREF face, COLORREF light, COLORREF dark) {
	fill_color(dc, box, face);
	daily_edges(dc, box, light, dark);
}
static void daily_gradient(HDC dc, RECT box, COLORREF top, COLORREF bottom) {
	int h = box.bottom-box.top;
	for (int y=0; y<h; ++y) {
		int d = h > 1 ? h-1 : 1;
		COLORREF shade = RGB(
			(GetRValue(top)*(d-y)+GetRValue(bottom)*y)/d,
			(GetGValue(top)*(d-y)+GetGValue(bottom)*y)/d,
			(GetBValue(top)*(d-y)+GetBValue(bottom)*y)/d);
		RECT line = {box.left, box.top+y, box.right, box.top+y+1};
		fill_color(dc, line, shade);
	}
}
static RECT daily_cell(int index) {
	int x = 16 + (index % 8) * 62, y = 74 + (index / 8) * 57;
	RECT rect = {x, y, x + 58, y + 54};
	return rect;
}
static RECT daily_close_rect(void) {
	RECT rect = {500, 5, 518, 22};
	return rect;
}
static RECT daily_claim_rect(void) {
	RECT rect = {367, 339, 509, 367};
	return rect;
}
static int daily_hit(RECT rect, int x, int y) {
	return x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom;
}


/* Store positions relative to the game's client area, not the desktop.
 * The HUD continues to follow the game on window moves and resolution changes. */
typedef struct DailyWindowPosition {
	int manual, x, y;
	int dragging, swallow_up;
	int grab_x, grab_y;
} DailyWindowPosition;
static DailyWindowPosition daily_position_, daily_info_position_;

static void daily_drag_end(HWND window, DailyWindowPosition* position) {
	position->dragging = 0;
	if (GetCapture() == window) ReleaseCapture();
}
static int daily_drag_begin(HWND window, DailyWindowPosition* position,
	int x, int y, RECT close) {
	if (y < 4 || y >= 26 || daily_hit(close,x,y)) return 0;
	POINT cursor;
	RECT bounds;
	if (!GetCursorPos(&cursor) || !GetWindowRect(window,&bounds)) return 0;
	position->grab_x = cursor.x-bounds.left;
	position->grab_y = cursor.y-bounds.top;
	position->manual = 1;
	position->dragging = position->swallow_up = 1;
	POINT origin = {0,0};
	ClientToScreen(game_,&origin);
	position->x = bounds.left-origin.x;
	position->y = bounds.top-origin.y;
	SetCapture(window);
	return 1;
}
static void daily_drag_poll(HWND window, DailyWindowPosition* position, POINT origin) {
	if (!position->dragging) return;
	if (!(GetAsyncKeyState(VK_LBUTTON) & 0x8000)) {
		daily_drag_end(window,position);
		return;
	}
	POINT cursor;
	if (GetCursorPos(&cursor)) {
		position->x = cursor.x-origin.x-position->grab_x;
		position->y = cursor.y-origin.y-position->grab_y;
	}
}
static void daily_constrain_position(DailyWindowPosition* position, POINT origin,
	int client_width, int client_height, int width, int height, int* x, int* y) {
	if (position->manual) {
		*x = origin.x+position->x;
		*y = origin.y+position->y;
	}
	int max_x = origin.x+client_width-width, max_y = origin.y+client_height-height;
	if (*x > max_x) *x = max_x;
	if (*y > max_y) *y = max_y;
	if (*x < origin.x) *x = origin.x;
	if (*y < origin.y) *y = origin.y;
	/* Update the saved offset after clamping so the next drag starts at
	 * the visible position after a game resize. */
	if (position->manual && !position->dragging) {
		position->x = *x-origin.x;
		position->y = *y-origin.y;
	}
}

/* Item information is independent of the claim and uses the installed
 * itemInfo description. It never requests an item from the map-server. */
#define DAILY_INFO_W 324
#define DAILY_INFO_H 475
#define DAILY_INFO_TRACK_TOP 183
#define DAILY_INFO_TRACK_BOTTOM 423
#define DAILY_INFO_TEXT_TOP 166
#define DAILY_INFO_TEXT_BOTTOM 441
#define DAILY_INFO_SCROLL_X (DAILY_INFO_W-27)
static HWND daily_info_window_,daily_info_owner_;
static int daily_info_equipment_;
static char daily_info_context_[160];
static int daily_info_open_, daily_info_raise_, daily_info_index_, daily_info_scroll_, daily_info_max_scroll_;
static int daily_info_scroll_drag_,daily_info_scroll_grab_,daily_info_scroll_visible_;
static HroScrollModel daily_info_scroll_model_;
static unsigned long daily_info_generation_;
static HroDailyReward daily_info_reward_;
static HroPreviewText daily_info_text_;
static HBITMAP daily_info_icon_;
static HBITMAP daily_info_socket_icons_[HRO_EQ_CARD_SLOTS];
static int daily_info_slots_=-1,daily_info_instance_known_;
static HroEqInstance daily_info_instance_;
/* A socket inspection reuses the same owned viewer. Preserve the exact
 * original copy and scroll position instead of opening a competing window. */
typedef struct DailyInfoParent {
    int valid,index,slots,instance_known,scroll;
    unsigned long generation;
    HWND owner;
    HroDailyReward reward;
    HroEqInstance instance;
    char context[160];
} DailyInfoParent;
static DailyInfoParent daily_info_parent_;
#define DAILY_INFO_SOCKET_LINK_BASE 96
static WCHAR daily_info_status_[128];

typedef struct DailyInfoRun {
    unsigned short start, count;
    int x,y,width;
} DailyInfoRun;
static DailyInfoRun daily_info_runs_[HRO_PREVIEW_CAP];
static int daily_info_run_count_;
static int daily_info_line_height_;

static void daily_info_clear_contents(int hide) {
    daily_info_open_ = daily_info_raise_ = 0;
    daily_info_scroll_drag_=0;memset(&daily_info_scroll_model_,0,sizeof(daily_info_scroll_model_));
    if (daily_info_window_) {
        daily_drag_end(daily_info_window_,&daily_info_position_);
        if(hide)ShowWindow(daily_info_window_, SW_HIDE);
    }
    if (daily_info_icon_) DeleteObject(daily_info_icon_);
    daily_info_icon_ = NULL;
    for (int i=0;i<HRO_EQ_CARD_SLOTS;++i) {
        if (daily_info_socket_icons_[i]) DeleteObject(daily_info_socket_icons_[i]);
        daily_info_socket_icons_[i]=NULL;
    }
    daily_info_slots_=-1;daily_info_instance_known_=0;
    memset(&daily_info_instance_,0,sizeof(daily_info_instance_));
    daily_info_run_count_ = 0;
    daily_info_status_[0] = 0;
}
static void daily_info_close(void) {
    daily_info_clear_contents(1);
    memset(&daily_info_parent_,0,sizeof(daily_info_parent_));
}

static int daily_info_to_wide(const char* source, WCHAR* dest, int capacity) {
    int converted=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,source,-1,dest,capacity);
    if (!converted) converted=MultiByteToWideChar(949,MB_ERR_INVALID_CHARS,source,-1,dest,capacity);
    if (!converted) converted=MultiByteToWideChar(CP_ACP,0,source,-1,dest,capacity);
    if (!converted) dest[0]=0;
    return converted;
}

/* Prepend literal, read-only snapshot text to the installed description.
 * Existing description colors and link IDs move with their characters;
 * server names/options cannot introduce navigation or URL markup. */
static void daily_info_snapshot_add(WCHAR* out,unsigned char* links,size_t capacity,
    const char* text,unsigned char link) {
    WCHAR wide[512];
    if(!daily_info_to_wide(text,wide,ARRAYSIZE(wide)))return;
    size_t n=wcslen(out),add=wcslen(wide);
    if(n>=capacity-1)return;
    if(add>capacity-n-1)add=capacity-n-1;
    memcpy(out+n,wide,add*sizeof(wide[0]));
    for(size_t i=0;i<add;++i)links[n+i]=wide[i]==L'\n'?0:link;
    out[n+add]=0;
}
static uint32_t daily_info_socket_item(int slot) {
    if(slot<0||slot>=HRO_EQ_CARD_SLOTS||!daily_info_equipment_||
        !daily_info_instance_known_||daily_info_instance_.special)return 0;
    uint32_t item=daily_info_instance_.cards[slot];
    return item<=INT_MAX?item:0;
}
static void daily_info_prepend_snapshot(void) {
    if(daily_info_slots_<0)return;
    WCHAR details[2048]={0};
    unsigned char links[ARRAYSIZE(details)]={0};
    char line[256],name[128];
    if(!daily_info_instance_known_) {
        snprintf(line,sizeof(line),"Card slots: %d\nBase equipment information (no specific copy).\n________\n",daily_info_slots_);
        daily_info_snapshot_add(details,links,ARRAYSIZE(details),line,0);
    }else {
        const HroEqInstance* d=&daily_info_instance_;
        snprintf(line,sizeof(line),"Refine: +%u",d->refine);
        daily_info_snapshot_add(details,links,ARRAYSIZE(details),line,0);
        if(d->grade) {
            snprintf(line,sizeof(line),"   Grade: %c","DCBA"[d->grade-1]);
            daily_info_snapshot_add(details,links,ARRAYSIZE(details),line,0);
        }
        snprintf(line,sizeof(line),"\nCard slots: %d\n",daily_info_slots_);
        daily_info_snapshot_add(details,links,ARRAYSIZE(details),line,0);
        if(d->special) daily_info_snapshot_add(details,links,ARRAYSIZE(details),"Special equipment metadata; sockets unavailable.\n",0);
        else {
            for(int i=0;i<HRO_EQ_CARD_SLOTS;++i) {
                uint32_t item=daily_info_socket_item(i);
                if(item) {
                    if(!find_equipment_item_name(item,name,sizeof(name)))
                        snprintf(name,sizeof(name),"Item %u",item);
                }else if(d->cards[i])lstrcpynA(name,"Unknown item",sizeof(name));
                else lstrcpynA(name,"Empty",sizeof(name));
                if(i<daily_info_slots_)snprintf(line,sizeof(line),"Card slot %d: %s\n",i+1,name);
                else if(d->cards[i])snprintf(line,sizeof(line),"Enchant (slot %d): %s\n",i+1,name);
                else snprintf(line,sizeof(line),"Slot %d: Empty\n",i+1);
                daily_info_snapshot_add(details,links,ARRAYSIZE(details),line,
                    item?(unsigned char)(DAILY_INFO_SOCKET_LINK_BASE+i):0);
            }
        }
        daily_info_snapshot_add(details,links,ARRAYSIZE(details),"Random options:\n",0);
        if(!d->mask)daily_info_snapshot_add(details,links,ARRAYSIZE(details),"None\n",0);
        else for(int i=0;i<HRO_EQ_OPTION_SLOTS;++i) {
            if(!(d->mask&(1u<<i)))continue;
            snprintf(line,sizeof(line),"%d. %s\n",i+1,d->options[i]);
            daily_info_snapshot_add(details,links,ARRAYSIZE(details),line,0);
        }
        daily_info_snapshot_add(details,links,ARRAYSIZE(details),"________\n",0);
    }
    HroPreviewText* t=&daily_info_text_;
    size_t n=wcslen(details),old=t->count;
    if(n>=HRO_PREVIEW_CAP-1)return;
    if(old>HRO_PREVIEW_CAP-1-n)old=HRO_PREVIEW_CAP-1-n;
    memmove(t->text+n,t->text,old*sizeof(t->text[0]));
    memmove(t->color+n,t->color,old*sizeof(t->color[0]));
    memmove(t->link+n,t->link,old*sizeof(t->link[0]));
    memcpy(t->text,details,n*sizeof(details[0]));
    memcpy(t->link,links,n*sizeof(links[0]));
    for(size_t i=0;i<n;++i)t->color[i]=HRO_PREVIEW_DEFAULT;
    t->count=old+n;t->text[t->count]=0;
}
/* Both custom systems use the same local item-information viewer. An
 * equipment popup is owned by the equipment window (not the calendar),
 * and never becomes a topmost desktop window. No packets are sent. */
static void daily_info_open_item(HWND owner,int equipment,int index,const HroDailyReward* reward,
    unsigned long generation,const char* context,int slots,const HroEqInstance* instance) {
    if (!daily_info_window_ || !owner || !reward->id || reward->id>INT_MAX) return;
    if (daily_info_open_ && daily_info_owner_==owner &&
        daily_info_equipment_==equipment && daily_info_generation_==generation &&
        daily_info_index_==index && daily_info_reward_.id==reward->id &&
        !strcmp(daily_info_context_,context)) {
        daily_info_raise_=1;
        return;
    }
    daily_info_clear_contents(daily_info_owner_!=owner);
    if (daily_info_owner_!=owner)
        memset(&daily_info_position_,0,sizeof(daily_info_position_));
    if (GetWindow(daily_info_window_,GW_OWNER)!=owner)
        SetWindowLongPtrA(daily_info_window_,GWLP_HWNDPARENT,(LONG_PTR)owner);
    daily_info_owner_=owner;
    daily_info_equipment_=equipment;
    daily_info_generation_=generation;
    daily_info_index_=index;
    daily_info_reward_=*reward;
    daily_info_slots_=equipment?slots:-1;
    if(equipment&&instance) {
        daily_info_instance_=*instance;daily_info_instance_known_=1;
        daily_info_slots_=(int)instance->slots;
        if(!instance->special) for(int i=0;i<HRO_EQ_CARD_SLOTS;++i) {
            uint32_t id=instance->cards[i];
            if(id&&id<=INT_MAX)daily_info_socket_icons_[i]=load_item_image((int)id,"");
        }
    }
    SetWindowTextA(daily_info_window_,reward->name);
    lstrcpynA(daily_info_context_,context,sizeof(daily_info_context_));
    daily_info_scroll_=daily_info_max_scroll_=0;
    char description[HRO_PREVIEW_CAP] = {0}, resource[128] = {0}, server[64]={0};
    int custom=0;
    WCHAR wide[HRO_PREVIEW_CAP] = {0};
    if (!find_daily_item_description(reward->id,description,sizeof(description),server,sizeof(server),&custom) ||
        !daily_info_to_wide(description,wide,ARRAYSIZE(wide)) || !wide[0])
        lstrcpynW(wide,L"No description available in the installed client.",ARRAYSIZE(wide));
    hro_preview_parse(wide,&daily_info_text_);
    daily_info_prepend_snapshot();
    char db_label[128]={0}, db_prefix[HRO_PREVIEW_URL_CAP]={0};
    WCHAR db_wlabel[128]={0}, db_wurl[HRO_PREVIEW_URL_CAP]={0};
    if (hro_preview_database((const char*)preview_config_,preview_config_size_,server,custom,
            db_label,sizeof(db_label),db_prefix,sizeof(db_prefix))) {
        char id[16], url[HRO_PREVIEW_URL_CAP]; wsprintfA(id,"%u",reward->id);
        if (hro_join(url,sizeof(url),db_prefix,id,"") &&
            daily_info_to_wide(db_label,db_wlabel,ARRAYSIZE(db_wlabel)))
            daily_info_to_wide(url,db_wurl,ARRAYSIZE(db_wurl));
    }
    hro_preview_footer(&daily_info_text_,reward->id,db_wlabel,db_wurl);
    if (!find_item_resource((int)reward->id,resource,sizeof(resource)))
        lstrcpynA(resource,reward->resource,sizeof(resource));
    daily_info_icon_=load_collection_image(resource);
    if (!daily_info_icon_ && !equipment && index>=0 && index<HRO_DAILY_MAX &&
        daily_icons_[index] && daily_icon_ids_[index]==reward->id &&
        !strcmp(daily_icon_resources_[index],reward->resource))
        daily_info_icon_=(HBITMAP)CopyImage(daily_icons_[index],IMAGE_BITMAP,0,0,LR_CREATEDIBSECTION);
    if (!daily_info_icon_) daily_info_icon_=load_item_image((int)reward->id,reward->resource);
    daily_info_open_=daily_info_raise_=1;
    InvalidateRect(daily_info_window_,NULL,FALSE);
}
static void daily_info_select(int index) {
    if (!daily_info_window_ || index<0 || index>=HRO_DAILY_MAX) return;
    AcquireSRWLockShared(&daily_lock_);
    if (!daily_visible_ || index>=(int)daily_current_.total) {
        ReleaseSRWLockShared(&daily_lock_);
        return;
    }
    HroDailyReward reward=daily_current_.rewards[index];
    unsigned long generation=daily_generation_;
    ReleaseSRWLockShared(&daily_lock_);
    daily_info_parent_.valid=0;
    daily_info_open_item(daily_window_,0,index,&reward,generation,"",-1,NULL);
}
static void daily_info_select_equipment(HWND owner,uint32_t item,const char* label,
    unsigned long generation,uint32_t ordinal,int slots,const HroEqInstance* instance) {
    if (!item || item>INT_MAX) return;
    HroDailyReward reward={0};reward.id=item;
    if (!find_equipment_item_name(item,reward.name,sizeof(reward.name))) {
        if (label && label[0]) lstrcpynA(reward.name,label,sizeof(reward.name));
        else wsprintfA(reward.name,"Item %u",(unsigned)item);
    }
    daily_info_parent_.valid=0;
    daily_info_open_item(owner,1,ordinal?(int)ordinal:-1,&reward,generation,label?label:"",slots,instance);
}
static void daily_info_open_socket(int slot) {
    uint32_t item=daily_info_socket_item(slot);
    if(!item||daily_info_parent_.valid||!daily_info_open_)return;
    DailyInfoParent* p=&daily_info_parent_;
    p->valid=1;p->owner=daily_info_owner_;p->index=daily_info_index_;
    p->generation=daily_info_generation_;p->reward=daily_info_reward_;
    p->slots=daily_info_slots_;p->instance_known=daily_info_instance_known_;
    p->instance=daily_info_instance_;p->scroll=daily_info_scroll_;
    lstrcpynA(p->context,daily_info_context_,sizeof(p->context));
    HroDailyReward reward={0};reward.id=item;
    if(!find_equipment_item_name(item,reward.name,sizeof(reward.name)))
        snprintf(reward.name,sizeof(reward.name),"Item %u",item);
    char context[48];
    snprintf(context,sizeof(context),slot<daily_info_slots_?"Card slot %d":"Enchant (slot %d)",slot+1);
    daily_info_open_item(p->owner,1,-2-slot,&reward,p->generation,context,-1,NULL);
}
static void daily_info_return_parent(void) {
    if(!daily_info_parent_.valid)return;
    DailyInfoParent parent=daily_info_parent_;
    daily_info_parent_.valid=0;
    daily_info_open_item(parent.owner,1,parent.index,&parent.reward,parent.generation,
        parent.context,parent.slots,parent.instance_known?&parent.instance:NULL);
    daily_info_scroll_=parent.scroll;
}
static void daily_info_close_equipment(HWND owner) {
    if (daily_info_open_ && daily_info_equipment_ && daily_info_owner_==owner) daily_info_close();
}
static void daily_info_close_calendar(void) {
    if (daily_info_open_ && !daily_info_equipment_) daily_info_close();
}

static RECT daily_info_close_rect(void) { RECT r = {DAILY_INFO_W-26,5,DAILY_INFO_W-8,22}; return r; }
static RECT daily_info_back_rect(void) { RECT r = {DAILY_INFO_W-84,5,DAILY_INFO_W-31,22}; return r; }
static RECT daily_info_socket_rect(int slot) {
    RECT r={111+slot*31,132,135+slot*31,155};return r;
}
static int daily_info_socket_at(int x,int y) {
    for(int i=0;i<HRO_EQ_CARD_SLOTS;++i)
        if(daily_info_socket_item(i)&&daily_hit(daily_info_socket_rect(i),x,y))return i;
    return -1;
}
static RECT daily_info_up_rect(void) { RECT r = {DAILY_INFO_SCROLL_X,DAILY_INFO_TRACK_TOP-18,DAILY_INFO_SCROLL_X+16,DAILY_INFO_TRACK_TOP}; return r; }
static RECT daily_info_down_rect(void) { RECT r = {DAILY_INFO_SCROLL_X,DAILY_INFO_TRACK_BOTTOM,DAILY_INFO_SCROLL_X+16,DAILY_INFO_TRACK_BOTTOM+18}; return r; }

static void daily_info_scroll(int delta) {
    int position = daily_info_scroll_ + delta;
    if (position < 0) position = 0;
    if (position > daily_info_max_scroll_) position = daily_info_max_scroll_;
    if (position != daily_info_scroll_) {
        daily_info_scroll_ = position;
        InvalidateRect(daily_info_window_, NULL, FALSE);
    }
}

static int daily_info_width(HDC dc, size_t start, size_t count) {
    SIZE size = {0,0};
    if (count) GetTextExtentPoint32W(dc,daily_info_text_.text+start,(int)count,&size);
    return size.cx > 0 ? size.cx : 0;
}
static size_t daily_info_glyph(size_t i, size_t end) {
    WCHAR c=daily_info_text_.text[i];
    return (c>=0xd800 && c<=0xdbff && i+1<end &&
        daily_info_text_.text[i+1]>=0xdc00 && daily_info_text_.text[i+1]<=0xdfff) ? 2 : 1;
}
static void daily_info_add_run(size_t start, size_t count, int x, int y, int width) {
    if (daily_info_run_count_ >= HRO_PREVIEW_CAP) return;
    DailyInfoRun* run=&daily_info_runs_[daily_info_run_count_++];
    run->start=(unsigned short)start; run->count=(unsigned short)count;
    run->x=x; run->y=y; run->width=width;
}
static int daily_info_layout(HDC dc, int width) {
    HroPreviewText* v=&daily_info_text_;
    TEXTMETRICW metrics;
    daily_info_line_height_=19;
    if (GetTextMetricsW(dc,&metrics) && metrics.tmHeight+3>daily_info_line_height_)
        daily_info_line_height_=metrics.tmHeight+3;
    int line=daily_info_line_height_, x=0, y=0;
    daily_info_run_count_=0;
    for (size_t i=0;i<v->count;) {
        if (v->text[i]==L'\n') { x=0; y+=line; ++i; continue; }
        if (!x && (i==0 || v->text[i-1]==L'\n')) {
            size_t end=i;
            while (end<v->count && v->text[end]!=L'\n') ++end;
            if (hro_preview_separator(v->text+i,end-i)) {
                daily_info_add_run(i,0,0,y,width);
                i=end;
                if (i<v->count) { ++i; y+=line; }
                continue;
            }
        }
        if (v->text[i]==L' ') {
            if (x) {
                int space=daily_info_width(dc,i,1);
                if (v->link[i] && x+space<width) daily_info_add_run(i,1,x,y,space);
                x+=space;
                if (x>=width) { x=0; y+=line; }
            }
            ++i; continue;
        }
        size_t end=i;
        while (end<v->count && v->text[end]!=L' ' && v->text[end]!=L'\n') ++end;
        int word=daily_info_width(dc,i,end-i);
        if (x && x+word>width) { x=0; y+=line; }
        while (i<end) {
            size_t finish=i+daily_info_glyph(i,end);
            while (finish<end && v->color[finish]==v->color[i] && v->link[finish]==v->link[i])
                finish+=daily_info_glyph(finish,end);
            int w=daily_info_width(dc,i,finish-i);
            if (x+w>width) {
                size_t split=i+daily_info_glyph(i,end);
                int part=daily_info_width(dc,i,split-i);
                if (x && x+part>width) { x=0; y+=line; continue; }
                while (split<finish) {
                    size_t next=split+daily_info_glyph(split,end);
                    int n=daily_info_width(dc,i,next-i);
                    if (x+n>width) break;
                    split=next; part=n;
                }
                finish=split; w=part;
            }
            daily_info_add_run(i,finish-i,x,y,w);
            x+=w; i=finish;
            if (i<end && x>=width) { x=0; y+=line; }
        }
    }
    return y+line;
}

static RECT daily_info_viewport(void) {
    RECT r={17,DAILY_INFO_TEXT_TOP,DAILY_INFO_SCROLL_X-5,DAILY_INFO_TEXT_BOTTOM};
    return r;
}
static int daily_info_link_at(int x,int y) {
    RECT v=daily_info_viewport();
    if (!daily_hit(v,x,y)) return 0;
    for (int i=0;i<daily_info_run_count_;++i) {
        const DailyInfoRun* r=&daily_info_runs_[i];
        if (!r->count || !daily_info_text_.link[r->start]) continue;
        RECT hit={v.left+r->x,v.top+r->y-daily_info_scroll_,
            v.left+r->x+r->width,v.top+r->y-daily_info_scroll_+daily_info_line_height_};
        if (daily_hit(hit,x,y)) return daily_info_text_.link[r->start];
    }
    return 0;
}
/* No verified entry point exists for Ragnarok's internal Navi UI.
 * Copy the validated local destination on an explicit click instead of
 * injecting keyboard events, sending packets or calling guessed addresses. */
static void daily_info_activate_link(int link) {
    if(link>=DAILY_INFO_SOCKET_LINK_BASE&&link<DAILY_INFO_SOCKET_LINK_BASE+HRO_EQ_CARD_SLOTS) {
        daily_info_open_socket(link-DAILY_INFO_SOCKET_LINK_BASE);
        return;
    }
    if (link>=HRO_PREVIEW_URL_BASE) {
        size_t index=(size_t)(link-HRO_PREVIEW_URL_BASE);
        if (index>=daily_info_text_.url_count) return;
        const WCHAR* url=daily_info_text_.urls[index];
        WCHAR checked[HRO_PREVIEW_URL_CAP];
        if (!hro_preview_url(url,url+wcslen(url),checked)) return;
        INT_PTR result=(INT_PTR)ShellExecuteW(daily_info_window_,L"open",checked,NULL,NULL,SW_SHOWNORMAL);
        if (result<=32) {
            lstrcpynW(daily_info_status_,L"Could not open the website.",ARRAYSIZE(daily_info_status_));
            InvalidateRect(daily_info_window_,NULL,FALSE);
        }
        return;
    }
    if (link<1 || link>(int)daily_info_text_.nav_count) return;
    HroPreviewNav* nav=&daily_info_text_.nav[link-1];
    WCHAR location[96];
    wsprintfW(location,L"%s %u %u",nav->map,nav->x,nav->y);
    SIZE_T bytes=(lstrlenW(location)+1)*sizeof(WCHAR);
    HGLOBAL data=GlobalAlloc(GMEM_MOVEABLE,bytes);
    if (data) {
        void* p=GlobalLock(data);
        if (p) {
            memcpy(p,location,bytes); GlobalUnlock(data);
            if (OpenClipboard(daily_info_window_)) {
                BOOL copied=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,data)!=NULL;
                CloseClipboard();
                if (copied) {
                    wsprintfW(daily_info_status_,L"Copied: %s",location);
                    InvalidateRect(daily_info_window_,NULL,FALSE);
                    return; /* Windows now owns the allocation */
                }
            }
        }
        GlobalFree(data);
    }
    lstrcpynW(daily_info_status_,location,ARRAYSIZE(daily_info_status_));
    InvalidateRect(daily_info_window_,NULL,FALSE);
}

static void daily_info_paint(HDC dc) {
    const COLORREF light = RGB(255,255,255), shadow = RGB(125,144,167);
    const COLORREF blue = RGB(46,81,124), ink = RGB(36,45,59);
    RECT panel = {0,0,DAILY_INFO_W,DAILY_INFO_H};
    daily_bevel(dc,panel,RGB(180,198,219),RGB(245,249,255),RGB(66,86,113));
    RECT frame = {2,2,DAILY_INFO_W-2,DAILY_INFO_H-2};
    daily_bevel(dc,frame,RGB(223,233,246),light,shadow);
    RECT header = {4,4,DAILY_INFO_W-4,26};
    daily_gradient(dc,header,RGB(222,237,251),RGB(144,179,214));
    daily_edges(dc,header,RGB(249,252,255),RGB(90,119,155));
    RECT body = {7,29,DAILY_INFO_W-7,DAILY_INFO_H-7};
    daily_bevel(dc,body,RGB(244,246,250),RGB(120,146,178),light);
    SetBkMode(dc,TRANSPARENT);
    HFONT heading=CreateFontA(-14,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,
        DEFAULT_QUALITY,DEFAULT_PITCH,"Tahoma");
    HFONT normal=CreateFontA(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,
        DEFAULT_QUALITY,DEFAULT_PITCH,"Tahoma");
    HFONT previous=(HFONT)SelectObject(dc,heading);
    RECT title={12,5,daily_info_parent_.valid?DAILY_INFO_W-90:DAILY_INFO_W-32,24};
    daily_text(dc,title,"Item Information",blue,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    if(daily_info_parent_.valid) {
        RECT back=daily_info_back_rect();
        daily_gradient(dc,back,light,RGB(191,213,233));
        daily_edges(dc,back,light,RGB(91,115,146));
        daily_text(dc,back,"Back",blue,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    }
    RECT close=daily_info_close_rect();
    daily_gradient(dc,close,light,RGB(191,213,233));
    daily_edges(dc,close,light,RGB(91,115,146));
    daily_text(dc,close,"x",blue,DT_CENTER|DT_VCENTER|DT_SINGLELINE);

    RECT icon={12,34,104,126};
    daily_bevel(dc,icon,RGB(253,253,250),shadow,light);
    RECT image={15,37,101,123};
    if (daily_info_icon_) daily_bitmap(dc,daily_info_icon_,image,1);
    else daily_text(dc,icon,"?",shadow,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    RECT name={112,36,DAILY_INFO_W-14,74};
    WCHAR wide_name[128];
    daily_info_to_wide(daily_info_reward_.name,wide_name,ARRAYSIZE(wide_name));
    SetTextColor(dc,blue);
    DrawTextW(dc,wide_name,-1,&name,DT_WORDBREAK|DT_NOPREFIX|DT_END_ELLIPSIS);
    SelectObject(dc,normal);

    RECT restrictions={109,78,DAILY_INFO_W-12,126};
    if (!daily_info_equipment_) daily_bevel(dc,restrictions,RGB(234,241,249),shadow,light);
    RECT binding={114,81,DAILY_INFO_W-17,101}, duration={114,102,DAILY_INFO_W-17,123};
    if (daily_info_equipment_) {
        if (daily_info_context_[0] && strcmp(daily_info_context_,daily_info_reward_.name)) {
            WCHAR context[160];daily_info_to_wide(daily_info_context_,context,ARRAYSIZE(context));
            RECT context_rect={114,78,DAILY_INFO_W-17,126};
            SetTextColor(dc,ink);
            DrawTextW(dc,context,-1,&context_rect,DT_WORDBREAK|DT_NOPREFIX|DT_END_ELLIPSIS);
        }
    } else if (daily_info_reward_.metadata_known) {
        char binding_text[64], duration_value[64], duration_text[80];
        wsprintfA(binding_text,"Binding: %s",hro_daily_bound_name(daily_info_reward_.bound));
        hro_daily_duration_text(daily_info_reward_.duration,duration_value,sizeof(duration_value));
        wsprintfA(duration_text,"%s: %s",daily_info_reward_.duration?"Rental":"Duration",duration_value);
        daily_text(dc,binding,binding_text,blue,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
        daily_text(dc,duration,duration_text,daily_info_reward_.duration?RGB(142,84,29):ink,
            DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
    } else {
        RECT unavailable={114,81,DAILY_INFO_W-17,123};
        daily_text(dc,unavailable,"Reward binding and rental not available.",RGB(102,111,125),DT_LEFT|DT_WORDBREAK);
    }

    /* This is only the normal-player restriction known from the configured
     * account/character binding or rental, not a fabricated base-item list.
     * Administrative trade permissions may bypass these restrictions. */
    if (!daily_info_equipment_ && daily_info_reward_.metadata_known &&
        (daily_info_reward_.duration ||
         daily_info_reward_.bound==HRO_DAILY_BOUND_ACCOUNT ||
         daily_info_reward_.bound==HRO_DAILY_BOUND_CHAR)) {
        RECT movement={13,132,DAILY_INFO_W-13,153};
        daily_text(dc,movement,"Players: cannot drop or trade.",ink,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
    }
    // All four stored socket positions are always visible. Blue means a
    // physical card slot, amber means an existing enchantment, and a grey
    // empty non-card field does not imply that it can be enchanted.
    if(daily_info_equipment_&&daily_info_slots_>=0) {
        RECT slotlabel={13,132,107,155};
        char slots[32];snprintf(slots,sizeof(slots),"Card slots: %d",daily_info_slots_);
        daily_text(dc,slotlabel,slots,blue,DT_LEFT|DT_VCENTER|DT_SINGLELINE);
        for(int i=0;i<HRO_EQ_CARD_SLOTS;++i) {
            int occupied=daily_info_instance_known_&&!daily_info_instance_.special&&daily_info_instance_.cards[i]!=0;
            RECT r=daily_info_socket_rect(i);
            COLORREF border=i<daily_info_slots_?RGB(114,146,176):occupied?RGB(170,134,74):RGB(178,184,193);
            COLORREF face=i>=daily_info_slots_&&!occupied?RGB(229,233,238):RGB(246,249,252);
            daily_bevel(dc,r,face,border,light);
            if(daily_info_socket_icons_[i])daily_bitmap(dc,daily_info_socket_icons_[i],r,1);
            else if(occupied|| (daily_info_instance_known_&&daily_info_instance_.special))
                daily_text(dc,r,"?",shadow,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        }
    }
    RECT paper={11,160,DAILY_INFO_W-11,445};
    daily_bevel(dc,paper,RGB(253,253,250),shadow,light);
    RECT viewport=daily_info_viewport();
    int height=daily_info_layout(dc,viewport.right-viewport.left);
    int visible=viewport.bottom-viewport.top;
    daily_info_max_scroll_=height>visible?height-visible:0;
    if (daily_info_scroll_>daily_info_max_scroll_) daily_info_scroll_=daily_info_max_scroll_;
    int saved=SaveDC(dc);
    if (saved) {
        IntersectClipRect(dc,viewport.left,viewport.top,viewport.right,viewport.bottom);
        for (int i=0;i<daily_info_run_count_;++i) {
            DailyInfoRun* r=&daily_info_runs_[i];
            int x=viewport.left+r->x, y=viewport.top+r->y-daily_info_scroll_;
            if (y+daily_info_line_height_<=viewport.top || y>=viewport.bottom) continue;
            if (!r->count) {
                RECT separator={viewport.left,y+daily_info_line_height_/2,viewport.right,y+daily_info_line_height_/2+1};
                fill_color(dc,separator,RGB(128,142,156)); continue;
            }
            unsigned char link=daily_info_text_.link[r->start];
            uint32_t rgb=daily_info_text_.color[r->start];
            SetTextColor(dc,link?RGB(31,83,151):RGB((rgb>>16)&255,(rgb>>8)&255,rgb&255));
            TextOutW(dc,x,y,daily_info_text_.text+r->start,r->count);
            if (link) {
                RECT underline={x,y+daily_info_line_height_-3,x+r->width,y+daily_info_line_height_-2};
                fill_color(dc,underline,RGB(31,83,151));
            }
        }
        RestoreDC(dc,saved);
    }
    RECT track={DAILY_INFO_SCROLL_X,DAILY_INFO_TRACK_TOP,DAILY_INFO_SCROLL_X+16,DAILY_INFO_TRACK_BOTTOM};
    daily_bevel(dc,track,RGB(216,228,241),shadow,light);
    int track_height=track.bottom-track.top-2;
    daily_info_scroll_visible_=visible;
    daily_info_scroll_model_=hro_scroll_model(track_height,height,visible,daily_info_scroll_);
    int thumb_height=daily_info_scroll_model_.max?daily_info_scroll_model_.thumb_size:track_height;
    int offset=daily_info_scroll_model_.thumb_start;
    RECT thumb={track.left+1,track.top+1+offset,track.right-1,track.top+1+offset+thumb_height};
    daily_gradient(dc,thumb,light,RGB(167,199,230));
    daily_edges(dc,thumb,light,shadow);
    RECT up=daily_info_up_rect(), down=daily_info_down_rect();
    daily_bevel(dc,up,RGB(227,237,247),light,shadow);
    daily_bevel(dc,down,RGB(227,237,247),light,shadow);
    daily_text(dc,up,"^",daily_info_max_scroll_?blue:shadow,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    daily_text(dc,down,"v",daily_info_max_scroll_?blue:shadow,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    int sockets=0;
    for(int i=0;i<HRO_EQ_CARD_SLOTS;++i)if(daily_info_socket_item(i))sockets=1;
    if (daily_info_status_[0] || daily_info_text_.nav_count || sockets) {
        RECT status={13,448,DAILY_INFO_W-13,467};
        SetTextColor(dc,blue);
        DrawTextW(dc,daily_info_status_[0]?daily_info_status_:sockets?L"Click a filled slot to inspect.":L"Click an NPC link to copy its location.",-1,
            &status,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);
    }
    SelectObject(dc,previous);
    DeleteObject(heading); DeleteObject(normal);
}

static LRESULT CALLBACK daily_info_window_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
	if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
	if (message == WM_CLOSE || (message == WM_KEYDOWN && w == VK_ESCAPE)) {
		daily_info_close(); return 0;
	}
	if (message == WM_MOUSEWHEEL) {
		daily_info_scroll(-GET_WHEEL_DELTA_WPARAM(w)*36/WHEEL_DELTA); return 0;
	}
	if (message == WM_SETCURSOR && LOWORD(l)==HTCLIENT) {
		if(daily_info_equipment_){SetCursor(hro_overlay_cursor());return TRUE;}
		POINT cursor; RECT area;
		GetCursorPos(&cursor); ScreenToClient(window,&cursor); GetClientRect(window,&area);
		int clickable=0;
		if(area.right>0&&area.bottom>0) {
			int x=cursor.x*DAILY_INFO_W/area.right,y=cursor.y*DAILY_INFO_H/area.bottom;
			clickable=daily_info_link_at(x,y)||daily_info_socket_at(x,y)>=0||
				(daily_info_parent_.valid&&daily_hit(daily_info_back_rect(),x,y));
		}
		SetCursor(LoadCursor(NULL,clickable?IDC_HAND:IDC_ARROW)); return TRUE;
	}
	if (message == WM_CAPTURECHANGED) {daily_info_scroll_drag_=0;return 0;}
	if (message == WM_MOUSEMOVE && daily_info_scroll_drag_) {
		RECT area;GetClientRect(window,&area);
		if(area.bottom>0){
			int y=(int)(short)HIWORD(l)*DAILY_INFO_H/area.bottom;
			int next=hro_scroll_from_thumb(daily_info_scroll_model_,y-DAILY_INFO_TRACK_TOP-1-daily_info_scroll_grab_,daily_info_scroll_);
			daily_info_scroll(next-daily_info_scroll_);
		}
		return 0;
	}
	if (message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_RBUTTONUP) {
		RECT area; GetClientRect(window,&area);
		if (!area.right || !area.bottom) return 0;
		int x = (int)(short)LOWORD(l)*DAILY_INFO_W/area.right;
		int y = (int)(short)HIWORD(l)*DAILY_INFO_H/area.bottom;
		if (message == WM_RBUTTONUP) {
			int slot=daily_info_socket_at(x,y),link=daily_info_link_at(x,y);
			if(slot>=0)daily_info_open_socket(slot);
			else if(link>=DAILY_INFO_SOCKET_LINK_BASE&&link<DAILY_INFO_SOCKET_LINK_BASE+HRO_EQ_CARD_SLOTS)
				daily_info_activate_link(link);
			return 0;
		}
		if(message==WM_LBUTTONUP&&daily_info_scroll_drag_) {
			daily_info_scroll_drag_=0;if(GetCapture()==window)ReleaseCapture();return 0;
		}
		if (message == WM_LBUTTONDOWN) {
			daily_info_position_.swallow_up = 0;
			if(x>=DAILY_INFO_SCROLL_X&&x<DAILY_INFO_SCROLL_X+16&&y>=DAILY_INFO_TRACK_TOP&&y<DAILY_INFO_TRACK_BOTTOM&&daily_info_scroll_model_.max) {
				int top=DAILY_INFO_TRACK_TOP+1+daily_info_scroll_model_.thumb_start;
				if(y>=top&&y<top+daily_info_scroll_model_.thumb_size){
					daily_info_scroll_drag_=1;daily_info_scroll_grab_=y-top;SetCapture(window);
				}else {
					daily_info_scroll(y<top?-daily_info_scroll_visible_:daily_info_scroll_visible_);
					// Consume the release without repeating the track action.
					daily_info_position_.swallow_up=1;
				}
				return 0;
			}
			if(!daily_info_parent_.valid||!daily_hit(daily_info_back_rect(),x,y))
				daily_drag_begin(window,&daily_info_position_,x,y,daily_info_close_rect());
			return 0;
		}
		if (daily_info_position_.swallow_up) {
			daily_info_position_.swallow_up = 0;
			daily_drag_end(window,&daily_info_position_);
			return 0;
		}
		int socket=daily_info_socket_at(x,y);
		if (daily_hit(daily_info_close_rect(),x,y)) daily_info_close();
		else if(daily_info_parent_.valid&&daily_hit(daily_info_back_rect(),x,y))daily_info_return_parent();
		else if(socket>=0)daily_info_open_socket(socket);
		else if (daily_hit(daily_info_up_rect(),x,y)) daily_info_scroll(-36);
		else if (daily_hit(daily_info_down_rect(),x,y)) daily_info_scroll(36);
		else if (x >= DAILY_INFO_SCROLL_X && x < DAILY_INFO_SCROLL_X+16 && y >= DAILY_INFO_TRACK_TOP &&
			y < DAILY_INFO_TRACK_BOTTOM && daily_info_max_scroll_) {
			int target = (y-DAILY_INFO_TRACK_TOP)*daily_info_max_scroll_/(DAILY_INFO_TRACK_BOTTOM-DAILY_INFO_TRACK_TOP-1);
			daily_info_scroll(target-daily_info_scroll_);
		} else {
			int link=daily_info_link_at(x,y);
			if (link) daily_info_activate_link(link);
		}
		return 0;
	}
	if (message == WM_ERASEBKGND) return 1;
	if (message == WM_PAINT) {
		PAINTSTRUCT paint; HDC dc = BeginPaint(window,&paint);
		RECT area; GetClientRect(window,&area);
		HDC buffer = CreateCompatibleDC(dc);
		HBITMAP bitmap = CreateCompatibleBitmap(dc,area.right,area.bottom);
		if (buffer && bitmap) {
			HBITMAP previous = (HBITMAP)SelectObject(buffer,bitmap);
			SetMapMode(buffer,MM_ANISOTROPIC);
			SetWindowExtEx(buffer,DAILY_INFO_W,DAILY_INFO_H,NULL);
			SetViewportExtEx(buffer,area.right,area.bottom,NULL);
			daily_info_paint(buffer);
			SetMapMode(buffer,MM_TEXT);
			BitBlt(dc,0,0,area.right,area.bottom,buffer,0,0,SRCCOPY);
			SelectObject(buffer,previous);
		}
		if (bitmap) DeleteObject(bitmap);
		if (buffer) DeleteDC(buffer);
		EndPaint(window,&paint); return 0;
	}
	return DefWindowProcA(window,message,w,l);
}

/* A popup's logical owner is not enough: showing it with SWP_NOZORDER
 * can retain stale stacking after a hide, reparent or owner raise. Check
 * the actual desktop order, but only repair it when necessary. */
static int daily_info_above_owner(HWND window, HWND owner) {
    for (HWND previous=GetWindow(window,GW_HWNDPREV);previous;
        previous=GetWindow(previous,GW_HWNDPREV))
        if (previous==owner) return 0;
    return 1;
}

/* Insert directly above the source window without raising other apps or
 * its owner group. Never insert after a topmost window (that would put
 * this popup into the topmost band). HWND_TOP is appropriate when the
 * source is already the first normal window. */
static HWND daily_info_insert_after(HWND window, HWND owner, int explicit_raise) {
    HWND foreground=GetForegroundWindow();
    if (explicit_raise && foreground && GetAncestor(foreground,GA_ROOTOWNER)==game_)
        return HWND_TOP;
    HWND previous=GetWindow(owner,GW_HWNDPREV);
    if (previous==window) previous=GetWindow(window,GW_HWNDPREV);
    if (!previous || (GetWindowLongPtrA(previous,GWL_EXSTYLE)&WS_EX_TOPMOST))
        return HWND_TOP;
    return previous;
}

static void daily_info_update_window(void) {
	if (!daily_info_window_ || !daily_info_open_) return;
	if (!IsWindow(daily_info_owner_)) { daily_info_close(); return; }
	if (!daily_info_equipment_) {
		AcquireSRWLockShared(&daily_lock_);
		int valid=daily_visible_ && daily_generation_==daily_info_generation_;
		ReleaseSRWLockShared(&daily_lock_);
		if (!valid) { daily_info_close(); return; }
	}
	if (!IsWindowVisible(daily_info_owner_) || !IsWindowVisible(game_) || IsIconic(game_)) {
		daily_drag_end(daily_info_window_,&daily_info_position_);
		if (IsWindowVisible(daily_info_window_)) ShowWindow(daily_info_window_,SW_HIDE);
		return;
	}
    /* The viewer is reused by Attendance, Enchant and Lapine. Ensure
     * the real Win32 owner follows the current source, not a stale handle. */
    if (GetWindow(daily_info_window_,GW_OWNER)!=daily_info_owner_) {
        SetWindowLongPtrA(daily_info_window_,GWLP_HWNDPARENT,(LONG_PTR)daily_info_owner_);
        if (GetWindow(daily_info_window_,GW_OWNER)!=daily_info_owner_) {
            ShowWindow(daily_info_window_,SW_HIDE);
            return;
        }
        daily_info_raise_=1;
    }
    if (GetWindowLongPtrA(daily_info_window_,GWL_EXSTYLE)&WS_EX_TOPMOST)
        SetWindowPos(daily_info_window_,HWND_NOTOPMOST,0,0,0,0,
            SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
	RECT calendar, client; POINT origin = {0,0};
	GetWindowRect(daily_info_owner_,&calendar);
	GetClientRect(game_,&client); ClientToScreen(game_,&origin);
	int width = daily_info_equipment_?DAILY_INFO_W:(calendar.right-calendar.left)*DAILY_INFO_W/DAILY_W;
	int height = daily_info_equipment_?DAILY_INFO_H:(calendar.right-calendar.left)*DAILY_INFO_H/DAILY_W;
	if (height>client.bottom && client.bottom>0) {
		height=client.bottom;
		width=height*DAILY_INFO_W/DAILY_INFO_H;
	}
	if (width>client.right && client.right>0) {
		width=client.right;
		height=width*DAILY_INFO_H/DAILY_INFO_W;
	}
	if (width<1 || height<1) return;
	int x = calendar.right+4, y = calendar.top;
	/* Prefer a clear side. If neither fits, minimize overlap and keep the
	 * entire viewer inside the game; manual drag still takes precedence. */
	int left_room=calendar.left-origin.x;
	int right_room=origin.x+client.right-calendar.right;
	if (right_room<width+4) {
		if (left_room>=width+4) x=calendar.left-4-width;
		else x=left_room>right_room?origin.x:origin.x+client.right-width;
	}
	daily_drag_poll(daily_info_window_,&daily_info_position_,origin);
	daily_constrain_position(&daily_info_position_,origin,client.right,client.bottom,width,height,&x,&y);
	RECT current; GetWindowRect(daily_info_window_,&current);
	int visible=IsWindowVisible(daily_info_window_);
	int reorder=daily_info_raise_ || !visible ||
		!daily_info_above_owner(daily_info_window_,daily_info_owner_);
	int moved=current.left!=x || current.top!=y ||
		current.right-current.left!=width || current.bottom-current.top!=height;
	if (reorder || moved) {
		UINT flags=SWP_NOACTIVATE|SWP_NOOWNERZORDER|SWP_SHOWWINDOW;
		HWND after=NULL;
		if (reorder) after=daily_info_insert_after(daily_info_window_,daily_info_owner_,daily_info_raise_);
		else flags|=SWP_NOZORDER;
		if (SetWindowPos(daily_info_window_,after,x,y,width,height,flags))
			daily_info_raise_=0;
		if (!visible || moved) InvalidateRect(daily_info_window_,NULL,FALSE);
	}
}

static void daily_paint(HDC dc) {
	HroDailyCatalog view;
	int pending, result;
	unsigned long generation;
	AcquireSRWLockShared(&daily_lock_);
	view = daily_current_;
	pending = daily_pending_; result = daily_result_;
	generation = daily_generation_;
	ReleaseSRWLockShared(&daily_lock_);

	if (daily_painted_generation_ != generation) {
		daily_painted_generation_ = generation;
		daily_selected_ = view.claimed < view.eligible ? (int)view.claimed : (int)view.eligible - 1;
		for (int i = 0; i < HRO_DAILY_MAX; ++i) {
			const HroDailyReward* reward = &view.rewards[i];
			if (daily_icon_ids_[i] != reward->id || strcmp(daily_icon_resources_[i], reward->resource)) {
				if (daily_icons_[i]) DeleteObject(daily_icons_[i]);
				daily_icons_[i] = NULL;
				daily_icon_attempted_[i] = 0;
				daily_icon_ids_[i] = reward->id;
				lstrcpynA(daily_icon_resources_[i], reward->resource, sizeof(daily_icon_resources_[i]));
			}
		}
	}
	/* Publish the new catalogue's assets together, after background I/O. */
	daily_prepare_assets(&view);

	const COLORREF ink = RGB(36, 45, 59), muted = RGB(102, 111, 125);
	const COLORREF light = RGB(255,255,255), shadow = RGB(125,144,167);
	const COLORREF blue = RGB(46,81,124);
	RECT panel = {0, 0, DAILY_W, DAILY_H};
	daily_bevel(dc, panel, RGB(180,198,219), RGB(245,249,255), RGB(66,86,113));
	RECT frame = {2,2,DAILY_W-2,DAILY_H-2};
	daily_bevel(dc, frame, RGB(223,233,246), light, shadow);
	RECT header = {4,4,DAILY_W-4,26};
	daily_gradient(dc, header, RGB(222,237,251), RGB(144,179,214));
	daily_edges(dc, header, RGB(249,252,255), RGB(90,119,155));
	RECT body = {7,29,DAILY_W-7,DAILY_H-7};
	daily_bevel(dc, body, RGB(244,246,250), RGB(120,146,178), light);
	SetBkMode(dc, TRANSPARENT);

	/* Crisp, small Windows game typography rather than a modern app shell. */
	HFONT heading = CreateFontA(-13,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,
		NONANTIALIASED_QUALITY,DEFAULT_PITCH,"Tahoma");
	HFONT normal = CreateFontA(-12,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,
		NONANTIALIASED_QUALITY,DEFAULT_PITCH,"Tahoma");
	HFONT small = CreateFontA(-11,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,
		NONANTIALIASED_QUALITY,DEFAULT_PITCH,"Tahoma");
	HFONT previous = (HFONT)SelectObject(dc, heading);
	RECT title = {12,5,490,24};
	daily_text(dc, title, "Daily Attendance", RGB(34,59,94), DT_LEFT|DT_VCENTER|DT_SINGLELINE);
	SelectObject(dc, small);
	RECT close = daily_close_rect();
	daily_gradient(dc, close, RGB(255,255,255), RGB(191,213,233));
	daily_edges(dc, close, light, RGB(91,115,146));
	daily_text(dc, close, "x", blue, DT_CENTER|DT_VCENTER|DT_SINGLELINE);

	char line[160];
	static const char* months[] = {"January","February","March","April","May","June",
		"July","August","September","October","November","December"};
	unsigned month = view.date/100%100;
	SelectObject(dc, heading);
	wsprintfA(line, "%s %04u", month >= 1 && month <= 12 ? months[month-1] : "",
		view.date/10000);
	RECT date = {16,32,300,49};
	daily_text(dc, date, line, blue, DT_LEFT|DT_VCENTER|DT_SINGLELINE);
	SelectObject(dc, small);
	wsprintfA(line, "Ends %04u-%02u-%02u",view.end/10000,view.end/100%100,view.end%100);
	RECT period = {16,49,300,63};
	daily_text(dc, period, line, muted, DT_LEFT|DT_VCENTER|DT_SINGLELINE);
	wsprintfA(line, "Collected  %u / %u", view.claimed, view.eligible);
	RECT progress = {316,32,504,48};
	daily_text(dc, progress, line, blue, DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
	RECT track = {342,51,504,61};
	daily_bevel(dc, track, RGB(212,224,237), RGB(127,149,174), light);
	if (view.eligible && view.claimed) {
		RECT bar = {344,53,344+158*(int)view.claimed/(int)view.eligible,59};
		if (bar.right > bar.left)
			daily_gradient(dc,bar,RGB(167,209,187),RGB(73,146,119));
	}

	RECT grid = {11,69,DAILY_W-11,303};
	daily_bevel(dc, grid, RGB(216,228,241), RGB(137,160,186), light);
	for (int i = 0; i < (int)view.total; ++i) {
		RECT cell = daily_cell(i);
		int claimed = i < (int)view.claimed;
		int unavailable = i >= (int)view.eligible;
		int next = i == (int)view.claimed && view.can_claim;
		int selected = i == daily_selected_;
		COLORREF outline = selected ? RGB(153,115,57) : next ? RGB(67,109,160) :
			claimed ? RGB(110,157,129) : RGB(149,164,183);
		COLORREF face = unavailable ? RGB(225,229,234) : claimed ? RGB(225,241,231) :
			next ? RGB(255,249,219) : RGB(250,250,247);
		fill_color(dc,cell,outline);
		RECT inner = {cell.left+1,cell.top+1,cell.right-1,cell.bottom-1};
		daily_bevel(dc, inner, face, RGB(255,255,255), RGB(203,210,218));

		SelectObject(dc, small);
		wsprintfA(line, "Day %d", i+1);
		RECT label = {cell.left+2,cell.top+1,cell.right-2,cell.top+14};
		daily_text(dc,label,line,ink,DT_CENTER|DT_VCENTER|DT_SINGLELINE);

		/* Keep inventory images at their original resolution, over the
		 * existing attendance slot texture. Missing graphics stay explicit. */
		RECT artwork = {cell.left+12,cell.top+14,cell.right-12,cell.top+41};
		daily_bitmap(dc, daily_slots_[next ? 1 : 0], artwork, 0);
		if (daily_icons_[i]) daily_bitmap(dc, daily_icons_[i], artwork, 1);
		else if (daily_icon_attempted_[i])
			daily_text(dc, artwork, "?", muted, DT_CENTER|DT_VCENTER|DT_SINGLELINE);
		wsprintfA(line, "x%u", view.rewards[i].amount);
		SIZE qty_size = {0,0};
		GetTextExtentPoint32A(dc,line,lstrlenA(line),&qty_size);
		int qty_left = cell.right-3-qty_size.cx-1;
		if (qty_left < cell.left+2) qty_left = cell.left+2;
		RECT qty = {qty_left,cell.top+28,cell.right-3,cell.top+41};
		SetBkColor(dc,face);
		SetBkMode(dc,OPAQUE);
		daily_text(dc,qty,line,ink,DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
		SetBkMode(dc,TRANSPARENT);
		RECT state = {cell.left+2,cell.top+41,cell.right-2,cell.bottom-1};
		daily_text(dc,state,unavailable?"N/A":claimed?"Claimed":next?"Ready":"Locked",
			unavailable?muted:claimed?RGB(49,113,73):next?RGB(134,88,27):muted,
			DT_CENTER|DT_VCENTER|DT_SINGLELINE);
	}

	SelectObject(dc, normal);
	RECT detail = {11,308,DAILY_W-11,330};
	daily_bevel(dc, detail, RGB(253,253,250), RGB(163,180,201), light);
	if (daily_selected_ >= 0 && daily_selected_ < (int)view.total) {
		const HroDailyReward* selected = &view.rewards[daily_selected_];
		wsprintfA(line, "Day %d: %s  x%u", daily_selected_ + 1, selected->name, selected->amount);
		RECT name = {17,309,DAILY_W-17,329};
		daily_text(dc, name, line, ink, DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
	}
	const char* status = pending ? "Collecting your reward..." :
		result == 1 ? "Reward collected!" :
		result == 2 ? "Free inventory space or weight, then retry." :
		result == 3 ? "Reopen Attendance Check to refresh." :
		result == 4 ? "Could not save your progress. Try again." :
		result == 5 ? "No confirmation. Reopen Attendance Check." :
		view.claimed >= view.eligible ? "All available rewards collected!" :
		view.can_claim ? "One reward per account per day." : "Today's reward has already been collected.";
	RECT status_box = {16,339,357,367};
	SelectObject(dc, small);
	daily_text(dc,status_box,status,result == 1 ? RGB(42,112,74) : ink,
		DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);

	RECT claim = daily_claim_rect();
	int enabled = view.can_claim && !pending;
	daily_gradient(dc, claim, enabled ? RGB(252,254,255) : RGB(237,239,242),
		enabled ? RGB(167,199,230) : RGB(200,206,214));
	daily_edges(dc, claim, light, enabled ? RGB(79,110,153) : RGB(151,160,173));
	RECT inset = {claim.left+1,claim.top+1,claim.right-1,claim.bottom-1};
	daily_edges(dc, inset, enabled ? RGB(234,244,253) : RGB(244,246,248),
		enabled ? RGB(147,175,207) : RGB(210,215,223));
	SelectObject(dc, heading);
	daily_text(dc,claim,pending?"Please wait...":"Claim Reward",enabled ? blue : muted,
		DT_CENTER|DT_VCENTER|DT_SINGLELINE);
	SelectObject(dc, previous);
	DeleteObject(heading); DeleteObject(normal); DeleteObject(small);
	daily_painted_claimed_ = view.claimed;
	daily_painted_can_claim_ = view.can_claim;
	daily_painted_pending_ = pending;
	daily_painted_result_ = result;
}

/* Once the existing item graphics are loaded, repaint on state changes
 * instead of redrawing the entire bevelled calendar eight times a second. */
static int daily_needs_repaint(void) {
	AcquireSRWLockShared(&daily_lock_);
	int total = (int)daily_current_.total;
	int changed = daily_painted_generation_ != daily_generation_ ||
		daily_painted_claimed_ != daily_current_.claimed ||
		daily_painted_can_claim_ != daily_current_.can_claim ||
		daily_painted_pending_ != daily_pending_ ||
		daily_painted_result_ != daily_result_;
	ReleaseSRWLockShared(&daily_lock_);
	if (changed) return 1;
	if (daily_assets_running_) return 0;
	if (!daily_slots_attempted_) return 1;
	for (int i=0; i<total && i<HRO_DAILY_MAX; ++i)
		if (!daily_icon_attempted_[i]) return 1;
	return 0;
}

static LRESULT CALLBACK daily_window_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
	/* Deliver mouse clicks without activating this popup or taking focus
	 * away from the DirectDraw game. */
	if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (message == HRO_DAILY_ASSETS_READY || message == WM_TIMER) {
        DailyAssetBatch* ready=(DailyAssetBatch*)InterlockedExchangePointer(&daily_assets_ready_,NULL);
        if (ready) daily_assets_complete(ready);
        if (message == HRO_DAILY_ASSETS_READY) return 0;
		if (IsWindowVisible(window) && daily_needs_repaint()) InvalidateRect(window, NULL, FALSE);
		return 0;
	}
	if (message == WM_CLOSE || (message == WM_KEYDOWN && w == VK_ESCAPE)) {
		daily_drag_end(window,&daily_position_);
		daily_info_close_calendar(); daily_hide(); ShowWindow(window, SW_HIDE); return 0;
	}
	if (message == WM_LBUTTONDOWN || message == WM_LBUTTONUP || message == WM_RBUTTONUP) {
		RECT area; GetClientRect(window, &area);
		if (!area.right || !area.bottom) return 0;
		int x = (int)(short)LOWORD(l) * DAILY_W / area.right;
		int y = (int)(short)HIWORD(l) * DAILY_H / area.bottom;
		if (message == WM_LBUTTONDOWN) {
			daily_position_.swallow_up = 0;
			daily_drag_begin(window,&daily_position_,x,y,daily_close_rect());
			return 0;
		}
		if (message == WM_LBUTTONUP && daily_position_.swallow_up) {
			daily_position_.swallow_up = 0;
			daily_drag_end(window,&daily_position_);
			return 0;
		}
		if (message == WM_LBUTTONUP && daily_hit(daily_close_rect(),x,y)) {
			daily_info_close_calendar(); daily_hide(); ShowWindow(window, SW_HIDE); return 0;
		}
		if (message == WM_LBUTTONUP && daily_hit(daily_claim_rect(),x,y)) {
			daily_claim(); InvalidateRect(window,NULL,FALSE); return 0;
		}
		AcquireSRWLockShared(&daily_lock_);
		int total = (int)daily_current_.total;
		ReleaseSRWLockShared(&daily_lock_);
		for (int i=0; i<total && i<HRO_DAILY_MAX; ++i) {
			if (daily_hit(daily_cell(i),x,y)) {
				daily_selected_ = i;
				if (message == WM_RBUTTONUP) daily_info_select(i);
				InvalidateRect(window,NULL,FALSE);
				break;
			}
		}
		return 0;
	}
	if (message == WM_ERASEBKGND) return 1;
	if (message == WM_PAINT) {
		PAINTSTRUCT paint; HDC dc = BeginPaint(window, &paint);
		RECT area; GetClientRect(window, &area);
		HDC buffer = CreateCompatibleDC(dc);
		HBITMAP bmp = CreateCompatibleBitmap(dc, area.right, area.bottom);
		if (buffer && bmp) {
			HBITMAP old = (HBITMAP)SelectObject(buffer, bmp);
			SetMapMode(buffer, MM_ANISOTROPIC);
			SetWindowExtEx(buffer, DAILY_W, DAILY_H, NULL);
			SetViewportExtEx(buffer, area.right, area.bottom, NULL);
			daily_paint(buffer);
			SetMapMode(buffer, MM_TEXT);
			BitBlt(dc,0,0,area.right,area.bottom,buffer,0,0,SRCCOPY);
			SelectObject(buffer, old);
		}
		if (bmp) DeleteObject(bmp);
		if (buffer) DeleteDC(buffer);
		EndPaint(window,&paint); return 0;
	}
	return DefWindowProcA(window,message,w,l);
}

static void daily_update_window(void) {
	if (!daily_window_) return;
	int requested = daily_is_open();
	int owner_ready = IsWindow(game_) && IsWindowVisible(game_) && !IsIconic(game_);
	int visible = IsWindowVisible(daily_window_);
	if (!hro_daily_should_show(requested,owner_ready)) {
		daily_drag_end(daily_window_,&daily_position_);
		if (visible) ShowWindow(daily_window_, SW_HIDE);
		return;
	}
	RECT client; POINT origin = {0,0};
	GetClientRect(game_, &client); ClientToScreen(game_, &origin);
	int width = client.right - 12 < DAILY_W ? client.right - 12 : DAILY_W;
	int height = width * DAILY_H / DAILY_W;
	if (height > client.bottom - 12) { height = client.bottom - 12; width = height * DAILY_W / DAILY_H; }
	if (width < 240 || height < 180) {
		daily_drag_end(daily_window_,&daily_position_);
		if (visible) ShowWindow(daily_window_, SW_HIDE);
		return;
	}
	int x = origin.x+(client.right-width)/2, y = origin.y+(client.bottom-height)/2;
	daily_drag_poll(daily_window_,&daily_position_,origin);
	daily_constrain_position(&daily_position_,origin,client.right,client.bottom,width,height,&x,&y);
	RECT current; GetWindowRect(daily_window_, &current);
	if (!visible || current.left != x || current.top != y ||
		current.right-current.left != width || current.bottom-current.top != height) {
		/* Owned popup: stay visible with the game, never force global topmost. */
		SetWindowPos(daily_window_, NULL, x, y, width, height,
			SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW | SWP_NOZORDER);
		InvalidateRect(daily_window_, NULL, FALSE);
	}
}
#endif
