#ifndef HRO_EQUIPMENT_UI_H
#define HRO_EQUIPMENT_UI_H

/* Independent HikariRO window: no game EXE addresses or proprietary window
 * reconstruction. Existing installed item icons are read through the shared
 * GRF/itemInfo resolver. All drawing and bitmap ownership stay on the HUD thread. */
#define EQ_W 678
#define EQ_H 444
#define EQ_CACHE 48
#define EQ_ROW 34
#define EQ_LINE 44
typedef struct EquipIcon {uint32_t id;HBITMAP image;int attempted;} EquipIcon;
static EquipIcon equip_icons_[EQ_CACHE];
static unsigned int equip_icon_next_;
static HWND equip_window_;
static HroEqView equip_view_;
static unsigned long equip_seen_generation_;
static int equip_ui_pending_,equip_ui_failed_,equip_selected_=-1,equip_row_scroll_,equip_line_scroll_;
static uint32_t equip_ui_serial_,equip_ui_step_;
static RECT equip_rows_rect_,equip_lines_rect_,equip_primary_rect_,equip_cancel_rect_;
static int equip_drag_;static POINT equip_drag_start_,equip_drag_origin_;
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
static void equip_icon(HDC dc,RECT r,uint32_t id) {
	if(!id) return;
	EquipIcon* entry=NULL;
	for(int i=0;i<EQ_CACHE;++i) if(equip_icons_[i].id==id){entry=&equip_icons_[i];break;}
	if(!entry) {
		entry=&equip_icons_[equip_icon_next_++%EQ_CACHE];
		if(entry->image) DeleteObject(entry->image);
		memset(entry,0,sizeof(*entry));entry->id=id;
	}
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
static void equip_button(HDC dc,RECT r,const char* title,int enabled,int primary) {
	equip_fill(dc,r,enabled?(primary?RGB(46,102,133):RGB(218,229,234)):RGB(222,226,228));
	equip_border(dc,r,RGB(142,164,173));
	equip_text(dc,r,title,enabled&&primary?RGB(255,255,255):RGB(56,73,81),
		DT_CENTER|DT_VCENTER|DT_SINGLELINE);
}
static int equip_max_scroll(int count,int page) {return count>page?count-page:0;}
static int equip_page(RECT r,int size){int n=(r.bottom-r.top)/size;return n>0?n:1;}
static void equip_draw(HDC dc,RECT r) {
	RECT header={0,0,r.right,42},footer={0,r.bottom-44,r.right,r.bottom};
	equip_fill(dc,r,RGB(237,242,244));equip_border(dc,r,RGB(94,117,129));
	equip_fill(dc,header,RGB(36,74,96));
	HFONT old=(HFONT)SelectObject(dc,(HFONT)GetStockObject(DEFAULT_GUI_FONT));
	RECT title={13,4,r.right-13,25};
	equip_text(dc,title,equip_view_.kind==2?"HikariRO  /  Lapine":"HikariRO  /  Enchant",
		RGB(255,255,255),DT_LEFT|DT_SINGLELINE|DT_VCENTER);
	title.top=23;title.bottom=41;
	equip_text(dc,title,"Equipment Enhancement",RGB(195,216,225),DT_LEFT|DT_SINGLELINE);
	int has_rows=equip_view_.type==HRO_EQ_MENU&&equip_view_.count;
	int split=has_rows?(r.right*46/100):0;
	RECT lines={has_rows?split+12:12,73,r.right-12,r.bottom-52};
	RECT rows={12,73,split,r.bottom-52};
	equip_rows_rect_=rows;equip_lines_rect_=lines;
	RECT label={12,48,has_rows?split:r.right-12,70};
	if(has_rows) {
		equip_text(dc,label,"AVAILABLE CHOICES",RGB(48,85,104),DT_LEFT|DT_SINGLELINE|DT_VCENTER);
		equip_fill(dc,rows,RGB(250,252,252));equip_border(dc,rows,RGB(181,199,206));
		int page=equip_page(rows,EQ_ROW);
		int max=equip_max_scroll((int)equip_view_.count,page);
		if(equip_row_scroll_>max)equip_row_scroll_=max;
		for(int j=0;j<page;++j) {
			int i=equip_row_scroll_+j;if(i>=(int)equip_view_.count)break;
			RECT cell={rows.left+2,rows.top+2+j*EQ_ROW,rows.right-2,rows.top+2+(j+1)*EQ_ROW-2};
			if(i==equip_selected_)equip_fill(dc,cell,RGB(195,222,235));
			else if(j&1)equip_fill(dc,cell,RGB(239,246,248));
			equip_border(dc,cell,RGB(224,233,237));
			RECT icon={cell.left+5,cell.top+2,cell.left+31,cell.bottom-2};
			equip_icon(dc,icon,equip_view_.rows[i].item);
			RECT text={cell.left+(equip_view_.rows[i].item?35:7),cell.top,cell.right-4,cell.bottom};
			char plain[HRO_EQ_LABEL];equip_plain(equip_view_.rows[i].text,plain,sizeof(plain));
			equip_text(dc,text,plain,RGB(28,48,58),DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);
		}
		label.left=lines.left;label.right=lines.right;
	}
	equip_text(dc,label,"DETAILS",RGB(48,85,104),DT_LEFT|DT_SINGLELINE|DT_VCENTER);
	equip_fill(dc,lines,RGB(250,252,252));equip_border(dc,lines,RGB(181,199,206));
	int line_page=equip_page(lines,EQ_LINE);int line_max=equip_max_scroll((int)equip_view_.line_count,line_page);
	if(equip_line_scroll_>line_max)equip_line_scroll_=line_max;
	for(int j=0;j<line_page;++j) {
		int i=equip_line_scroll_+j;if(i>=(int)equip_view_.line_count)break;
		HroEqLine* l=&equip_view_.lines[i];
		RECT cell={lines.left+4,lines.top+4+j*EQ_LINE,lines.right-4,lines.top+4+(j+1)*EQ_LINE-2};
		RECT icon={cell.left+3,cell.top+2,cell.left+30,cell.top+29};
		equip_icon(dc,icon,l->item);
		RECT text={cell.left+(l->item?34:4),cell.top+2,cell.right,cell.bottom};
		char plain[HRO_EQ_TEXT];equip_plain(l->text,plain,sizeof(plain));
		equip_text(dc,text,plain,RGB(33,50,59),DT_WORDBREAK|DT_END_ELLIPSIS);
	}
	if(!equip_view_.line_count) {
		RECT hint={lines.left+10,lines.top+10,lines.right-10,lines.bottom-10};
		equip_text(dc,hint,has_rows?"Choose an available option.":"Waiting for the server.",
			RGB(95,115,123),DT_WORDBREAK);
	}
	equip_fill(dc,footer,RGB(222,232,236));
	SetRect(&equip_cancel_rect_,r.right-230,r.bottom-35,r.right-120,r.bottom-9);
	SetRect(&equip_primary_rect_,r.right-112,r.bottom-35,r.right-12,r.bottom-9);
	const char* primary=equip_ui_failed_?"Dismiss":equip_view_.type==HRO_EQ_NEXT?"Continue":
		equip_view_.type==HRO_EQ_CLOSE?"Close":"Select";
	int enabled=equip_ui_failed_||(!equip_ui_pending_&&(!has_rows||equip_selected_>=0));
	equip_button(dc,equip_primary_rect_,primary,enabled,1);
	if(has_rows&&!equip_ui_failed_)equip_button(dc,equip_cancel_rect_,"Cancel",!equip_ui_pending_,0);
	RECT status={12,r.bottom-40,r.right-240,r.bottom-4};
	const char* message=equip_ui_failed_?"Request expired. Reopen or relog.":equip_ui_pending_?"Waiting for server...":
		has_rows?"Scroll to see more choices.":"Server-validated equipment operation.";
	equip_text(dc,status,message,RGB(73,95,106),DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
	SelectObject(dc,old);
}
static LRESULT CALLBACK equip_window_proc(HWND window,UINT msg,WPARAM w,LPARAM l) {
	POINT pt={(short)LOWORD(l),(short)HIWORD(l)};
	switch(msg) {
	case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
	case WM_ERASEBKGND:return 1;
	case WM_LBUTTONDOWN:
		if(pt.y<42) {
			equip_drag_=1;GetCursorPos(&equip_drag_start_);
			RECT r;GetWindowRect(window,&r);equip_drag_origin_.x=r.left;equip_drag_origin_.y=r.top;
			SetCapture(window);return 0;
		}
		if(!equip_ui_pending_&&!equip_ui_failed_&&equip_view_.type==HRO_EQ_MENU&&PtInRect(&equip_rows_rect_,pt)) {
			int i=equip_row_scroll_+(pt.y-equip_rows_rect_.top-2)/EQ_ROW;
			if(i>=0&&i<(int)equip_view_.count){equip_selected_=i;InvalidateRect(window,NULL,FALSE);}
			return 0;
		}
		if(PtInRect(&equip_primary_rect_,pt)) {
			if(equip_ui_failed_)equip_hide_failed();
			else if(!equip_ui_pending_&&(equip_view_.type!=HRO_EQ_MENU||equip_selected_>=0))
				equip_submit(equip_view_.serial,equip_view_.step,equip_view_.type==HRO_EQ_MENU?(uint32_t)equip_selected_+1:0);
			return 0;
		}
		if(!equip_ui_pending_&&!equip_ui_failed_&&equip_view_.type==HRO_EQ_MENU&&PtInRect(&equip_cancel_rect_,pt)) {
			equip_submit(equip_view_.serial,equip_view_.step,255);return 0;
		}
		return 0;
	case WM_MOUSEMOVE:
		if(equip_drag_) {
			POINT cursor;GetCursorPos(&cursor);
			int x=equip_drag_origin_.x+cursor.x-equip_drag_start_.x,y=equip_drag_origin_.y+cursor.y-equip_drag_start_.y;
			POINT origin={0,0};ClientToScreen(game_,&origin);
			equip_move_x_=x-origin.x;equip_move_y_=y-origin.y;equip_positioned_=1;
			SetWindowPos(window,HWND_TOPMOST,x,y,0,0,SWP_NOSIZE|SWP_NOACTIVATE);
		}
		return 0;
	case WM_LBUTTONUP:
	case WM_CAPTURECHANGED:
		if(equip_drag_){equip_drag_=0;if(GetCapture()==window)ReleaseCapture();}
		return 0;
	case WM_MOUSEWHEEL:{
		POINT cursor=pt;ScreenToClient(window,&cursor);
		int delta=(short)HIWORD(w)>0?-1:1;
		if(equip_view_.type==HRO_EQ_MENU&&PtInRect(&equip_rows_rect_,cursor)) {
			int max=equip_max_scroll((int)equip_view_.count,equip_page(equip_rows_rect_,EQ_ROW));
			equip_row_scroll_+=delta;if(equip_row_scroll_<0)equip_row_scroll_=0;if(equip_row_scroll_>max)equip_row_scroll_=max;
		}else {
			int max=equip_max_scroll((int)equip_view_.line_count,equip_page(equip_lines_rect_,EQ_LINE));
			equip_line_scroll_+=delta;if(equip_line_scroll_<0)equip_line_scroll_=0;if(equip_line_scroll_>max)equip_line_scroll_=max;
		}
		InvalidateRect(window,NULL,FALSE);return 0;
	}
	case WM_CLOSE:
		if(equip_ui_failed_)equip_hide_failed();
		else if(!equip_ui_pending_&&equip_view_.type==HRO_EQ_MENU)equip_submit(equip_view_.serial,equip_view_.step,255);
		else if(!equip_ui_pending_&&equip_view_.type==HRO_EQ_CLOSE)equip_submit(equip_view_.serial,equip_view_.step,0);
		return 0;
	case WM_PAINT:{
		PAINTSTRUCT ps;HDC dc=BeginPaint(window,&ps);RECT r;GetClientRect(window,&r);
		HDC mem=CreateCompatibleDC(dc);HBITMAP bm=CreateCompatibleBitmap(dc,r.right,r.bottom);
		if(mem&&bm){HBITMAP old=(HBITMAP)SelectObject(mem,bm);equip_draw(mem,r);BitBlt(dc,0,0,r.right,r.bottom,mem,0,0,SRCCOPY);SelectObject(mem,old);}
		else equip_draw(dc,r);
		if(bm)DeleteObject(bm);if(mem)DeleteDC(mem);EndPaint(window,&ps);return 0;
	}
	case WM_DESTROY:
		for(int i=0;i<EQ_CACHE;++i)if(equip_icons_[i].image)DeleteObject(equip_icons_[i].image);
		memset(equip_icons_,0,sizeof(equip_icons_));return 0;
	}
	return DefWindowProcA(window,msg,w,l);
}
static void equip_create_window(HINSTANCE instance) {
	WNDCLASSA wc={0};wc.lpfnWndProc=equip_window_proc;wc.hInstance=instance;
	wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.lpszClassName="HROEquipmentEnhancement";
	RegisterClassA(&wc);
	equip_window_=CreateWindowExA(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_LAYERED|WS_EX_TOPMOST,
		wc.lpszClassName,"Equipment Enhancement",WS_POPUP,0,0,EQ_W,EQ_H,game_,NULL,instance,NULL);
	if(equip_window_)SetLayeredWindowAttributes(equip_window_,0,255,LWA_ALPHA);
}
static void equip_update_window(void) {
	if(!equip_window_)return;
	equip_acknowledge();
	unsigned long prev=equip_seen_generation_;
	int active=equip_snapshot(&equip_view_,&equip_seen_generation_,&equip_ui_pending_,&equip_ui_failed_);
	if(equip_view_.serial!=equip_ui_serial_||equip_view_.step!=equip_ui_step_) {
		equip_ui_serial_=equip_view_.serial;equip_ui_step_=equip_view_.step;
		equip_selected_=-1;equip_row_scroll_=equip_line_scroll_=0;
	}
	HWND fg=GetForegroundWindow();
	if(!active||!IsWindowVisible(game_)||IsIconic(game_)||!fg||
		(fg!=game_&&GetAncestor(fg,GA_ROOTOWNER)!=game_)) {
		if(IsWindowVisible(equip_window_))ShowWindow(equip_window_,SW_HIDE);return;
	}
	RECT r;POINT origin={0,0};GetClientRect(game_,&r);ClientToScreen(game_,&origin);
	int width=r.right<EQ_W?r.right:EQ_W,height=r.bottom<EQ_H?r.bottom:EQ_H;
	if(width<300||height<240){ShowWindow(equip_window_,SW_HIDE);return;}
	int x=equip_positioned_?equip_move_x_:(r.right-width)/2;
	int y=equip_positioned_?equip_move_y_:(r.bottom-height)/2;
	if(x<0)x=0;if(y<0)y=0;if(x>r.right-width)x=r.right-width;if(y>r.bottom-height)y=r.bottom-height;
	RECT current;GetWindowRect(equip_window_,&current);
	int changed=prev!=equip_seen_generation_||!IsWindowVisible(equip_window_);
	if(changed||current.left!=origin.x+x||current.top!=origin.y+y||current.right-current.left!=width||current.bottom-current.top!=height) {
		SetWindowPos(equip_window_,HWND_TOPMOST,origin.x+x,origin.y+y,width,height,SWP_NOACTIVATE|SWP_SHOWWINDOW);
		InvalidateRect(equip_window_,NULL,FALSE);
	}
}
#endif
