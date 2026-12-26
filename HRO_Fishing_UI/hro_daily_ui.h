#ifndef HRO_DAILY_UI_H
#define HRO_DAILY_UI_H
#include "hro_daily_visibility.h"

static HroDailyVisibility daily_visibility_;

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

static HBITMAP daily_load_slot(const char* filename) {
	char path[160];
	wsprintfA(path, "data\\texture\\\xC0\xAF\xC0\xFA\xC0\xCE\xC5\xCD\xC6\xE4\xC0\xCC\xBD\xBA\\check_attendance\\%s", filename);
	BYTE* bytes = NULL;
	DWORD size = 0;
	if (!load_client_file(path, &bytes, &size)) return NULL;
	HBITMAP bitmap = bitmap_from_memory(bytes, size);
	HeapFree(GetProcessHeap(), 0, bytes);
	return bitmap;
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
	/* Reuse the official slot art from existing data/GRFs, not the native
	 * fixed calendar background. The independent 8-column layout supports 31. */
	if (!daily_slots_attempted_) {
		daily_slots_attempted_ = 1;
		daily_slots_[0] = daily_load_slot("bt_slot_a.bmp");
		daily_slots_[1] = daily_load_slot("bt_slot_b.bmp");
	}
	/* Limit GRF lookups per paint to avoid a 31-icon synchronous stall. */
	int budget = 1;
	for (int i = 0; i < (int)view.total && budget; ++i) {
		if (!daily_icon_attempted_[i]) {
			daily_icon_attempted_[i] = 1;
			daily_icons_[i] = load_item_image((int)view.rewards[i].id, view.rewards[i].resource);
			--budget;
		}
	}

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
	if (changed || !daily_slots_attempted_) return 1;
	for (int i=0; i<total && i<HRO_DAILY_MAX; ++i)
		if (!daily_icon_attempted_[i]) return 1;
	return 0;
}

static LRESULT CALLBACK daily_window_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
	/* Deliver mouse clicks without activating this popup or taking focus
	 * away from the DirectDraw game. */
	if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
	if (message == WM_TIMER) {
		if (IsWindowVisible(window) && daily_needs_repaint()) InvalidateRect(window, NULL, FALSE);
		return 0;
	}
	if (message == WM_CLOSE || (message == WM_KEYDOWN && w == VK_ESCAPE)) {
		daily_hide(); ShowWindow(window, SW_HIDE); return 0;
	}
	if (message == WM_LBUTTONUP) {
		RECT area; GetClientRect(window, &area);
		if (!area.right || !area.bottom) return 0;
		int x = (int)(short)LOWORD(l) * DAILY_W / area.right;
		int y = (int)(short)HIWORD(l) * DAILY_H / area.bottom;
		if (daily_hit(daily_close_rect(),x,y)) {
			daily_hide(); ShowWindow(window, SW_HIDE); return 0;
		}
		if (daily_hit(daily_claim_rect(),x,y)) {
			daily_claim(); InvalidateRect(window,NULL,FALSE); return 0;
		}
		AcquireSRWLockShared(&daily_lock_);
		int total = (int)daily_current_.total;
		ReleaseSRWLockShared(&daily_lock_);
		for (int i=0; i<total && i<HRO_DAILY_MAX; ++i) {
			if (daily_hit(daily_cell(i),x,y)) {
				daily_selected_ = i;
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

/* Win32 visibility is not the same thing as being in front. The game may
 * raise its DirectDraw window without changing the popup's rectangle or
 * WS_VISIBLE flag. Walk upward from the owner to check actual Z-order. */
static int daily_is_above_game(void) {
	HWND current = GetWindow(game_, GW_HWNDPREV);
	for (int i = 0; current && i < 512; ++i) {
		if (current == daily_window_) return 1;
		HWND next = GetWindow(current, GW_HWNDPREV);
		if (next == current) break;
		current = next;
	}
	return 0;
}

static void daily_update_window(void) {
	if (!daily_window_) return;
	/* The requested/open state belongs exclusively to the server catalogue
	 * and user close. Foreground transitions only affect presentation. */
	HWND foreground = GetForegroundWindow();
	DWORD pid = 0;
	if (foreground) GetWindowThreadProcessId(foreground, &pid);
	enum HroDailyFocus focus = !pid ? HRO_DAILY_FOCUS_UNKNOWN :
		pid == GetCurrentProcessId() ? HRO_DAILY_FOCUS_GAME : HRO_DAILY_FOCUS_OTHER;
	int requested = daily_is_open();
	int owner_ready = IsWindow(game_) && IsWindowVisible(game_) && !IsIconic(game_);
	int visible = IsWindowVisible(daily_window_);
	if (!hro_daily_should_show(&daily_visibility_, requested, owner_ready, visible,
		focus, (uint32_t)GetTickCount())) {
		if (visible) ShowWindow(daily_window_, SW_HIDE);
		return;
	}
	RECT client; POINT origin = {0,0};
	GetClientRect(game_, &client); ClientToScreen(game_, &origin);
	int width = client.right - 12 < DAILY_W ? client.right - 12 : DAILY_W;
	int height = width * DAILY_H / DAILY_W;
	if (height > client.bottom - 12) { height = client.bottom - 12; width = height * DAILY_W / DAILY_H; }
	if (width < 240 || height < 180) {
		if (visible) ShowWindow(daily_window_, SW_HIDE);
		return;
	}
	int x = origin.x+(client.right-width)/2, y = origin.y+(client.bottom-height)/2;
	RECT current; GetWindowRect(daily_window_, &current);
	if (!visible || current.left != x || current.top != y ||
		current.right-current.left != width || current.bottom-current.top != height) {
		/* Match the proven layered Fishing/Album/Recipe Book presentation:
		 * place above the game without activating/reordering the owner. */
		SetWindowPos(daily_window_, HWND_TOPMOST, x, y, width, height,
			SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_SHOWWINDOW);
		InvalidateRect(daily_window_, NULL, FALSE);
	} else if (focus == HRO_DAILY_FOCUS_GAME) {
		/* Match the fishing HUD's continuous TOPMOST placement while the
		 * game itself has focus. No move, resize, activation or repaint:
		 * only restore stacking. If another HRO popup has focus, raise only
		 * when the daily overlay has fallen behind the game. */
		int game_foreground = foreground == game_ ||
			(foreground && GetAncestor(foreground, GA_ROOT) == game_);
		int topmost = (GetWindowLongPtrA(daily_window_, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
		if (hro_daily_should_raise(requested, owner_ready, visible, focus,
			game_foreground, game_foreground || daily_is_above_game(), topmost)) {
			SetWindowPos(daily_window_, HWND_TOPMOST, 0, 0, 0, 0,
				SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE |
				SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
		}
	}
}
#endif
