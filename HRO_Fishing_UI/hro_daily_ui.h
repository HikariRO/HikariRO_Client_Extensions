#ifndef HRO_DAILY_UI_H
#define HRO_DAILY_UI_H
#include "hro_daily_visibility.h"

static HroDailyVisibility daily_visibility_;

#define DAILY_W 640
#define DAILY_H 472
static HBITMAP daily_icons_[HRO_DAILY_MAX], daily_slots_[2];
static uint32_t daily_icon_ids_[HRO_DAILY_MAX];
static char daily_icon_resources_[HRO_DAILY_MAX][64];
static int daily_icon_attempted_[HRO_DAILY_MAX], daily_slots_attempted_;
static int daily_selected_ = -1;
static unsigned long daily_painted_generation_;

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

static RECT daily_cell(int index) {
	int x = 20 + (index % 8) * 75, y = 93 + (index / 8) * 72;
	RECT rect = {x, y, x + 69, y + 66};
	return rect;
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

	const COLORREF ink = RGB(26, 47, 67), muted = RGB(85, 106, 122);
	RECT panel = {0, 0, DAILY_W, DAILY_H};
	fill_color(dc, panel, RGB(21, 43, 62));
	RECT body = {8, 8, DAILY_W - 8, DAILY_H - 8};
	fill_round(dc, body, 10, RGB(239, 244, 249));
	RECT header = {8, 8, DAILY_W - 8, 54};
	fill_round(dc, header, 10, RGB(37, 68, 96));
	SetBkMode(dc, TRANSPARENT);
	HFONT heading = CreateFontA(-21,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,
		CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
	HFONT normal = CreateFontA(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,
		CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
	HFONT small = CreateFontA(-12,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,
		CLEARTYPE_QUALITY,DEFAULT_PITCH,"Segoe UI");
	HFONT previous = (HFONT)SelectObject(dc, heading);
	RECT title = {24, 12, 580, 50};
	daily_text(dc, title, "HikariRO  |  Daily Attendance", RGB(255,255,255), DT_LEFT|DT_VCENTER|DT_SINGLELINE);
	SelectObject(dc, normal);
	RECT close = {590, 16, 620, 44};
	fill_round(dc, close, 5, RGB(68,98,124));
	daily_text(dc, close, "X", RGB(255,255,255), DT_CENTER|DT_VCENTER|DT_SINGLELINE);
	char line[160];
	wsprintfA(line, "%04u-%02u   |   Ends %04u-%02u-%02u", view.date/10000, view.date/100%100,
		view.end/10000, view.end/100%100, view.end%100);
	RECT date = {22, 57, 392, 82};
	daily_text(dc, date, line, ink, DT_LEFT|DT_VCENTER|DT_SINGLELINE);
	wsprintfA(line, "%u / %u collected", view.claimed, view.eligible);
	RECT progress = {396, 57, 618, 75};
	daily_text(dc, progress, line, ink, DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
	RECT track = {438, 78, 618, 84};
	fill_round(dc, track, 3, RGB(201,215,226));
	if (view.eligible && view.claimed) {
		track.right = track.left + (180 * (int)view.claimed / (int)view.eligible);
		fill_round(dc, track, 3, RGB(55,139,112));
	}

	for (int i = 0; i < (int)view.total; ++i) {
		RECT cell = daily_cell(i);
		int claimed = i < (int)view.claimed;
		int unavailable = i >= (int)view.eligible;
		int next = i == (int)view.claimed && view.can_claim;
		COLORREF outline = i == daily_selected_ ? RGB(37,103,158) : claimed ? RGB(72,148,121) :
			next ? RGB(57,118,180) : RGB(186,201,212);
		fill_round(dc, cell, 7, outline);
		RECT inner = {cell.left+2, cell.top+2, cell.right-2, cell.bottom-2};
		fill_round(dc, inner, 5, unavailable ? RGB(215,221,226) : claimed ? RGB(221,241,231) :
			next ? RGB(218,234,248) : RGB(251,252,253));
		RECT artwork = {cell.left+16,cell.top+15,cell.right-16,cell.top+47};
		daily_bitmap(dc, daily_slots_[next ? 1 : 0], artwork, 0);
		if (daily_icons_[i]) daily_bitmap(dc, daily_icons_[i], artwork, 1);
		else if (daily_icon_attempted_[i]) daily_text(dc, artwork, "?", muted, DT_CENTER|DT_VCENTER|DT_SINGLELINE);
		SelectObject(dc, small);
		wsprintfA(line, "Day %d", i+1);
		RECT label = {cell.left+2,cell.top+1,cell.right-2,cell.top+16};
		daily_text(dc, label, line, ink, DT_CENTER|DT_VCENTER|DT_SINGLELINE);
		wsprintfA(line, "x%u", view.rewards[i].amount);
		RECT qty = {cell.left+2,cell.top+35,cell.right-4,cell.top+49};
		daily_text(dc, qty, line, ink, DT_RIGHT|DT_VCENTER|DT_SINGLELINE);
		RECT state = {cell.left+2,cell.bottom-15,cell.right-2,cell.bottom-1};
		daily_text(dc, state, unavailable?"N/A":claimed?"CLAIMED":next?"AVAILABLE":"LOCKED",
			unavailable?muted:claimed?RGB(31,111,76):next?RGB(32,94,152):muted, DT_CENTER|DT_VCENTER|DT_SINGLELINE);
	}
	SelectObject(dc, normal);
	if (daily_selected_ >= 0 && daily_selected_ < (int)view.total) {
		const HroDailyReward* selected = &view.rewards[daily_selected_];
		wsprintfA(line, "Day %d: %s  x%u", daily_selected_ + 1, selected->name, selected->amount);
		RECT name = {22, 382, 618, 405};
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
	RECT status_box = {22,410,402,451};
	daily_text(dc, status_box, status, result == 1 ? RGB(31,111,76) : ink, DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
	RECT claim = {414,411,618,451};
	fill_round(dc, claim, 7, view.can_claim && !pending ? RGB(42,104,161) : RGB(160,177,192));
	daily_text(dc, claim, pending?"Please wait...":"Claim Reward", RGB(255,255,255), DT_CENTER|DT_VCENTER|DT_SINGLELINE);
	SelectObject(dc, previous);
	DeleteObject(heading); DeleteObject(normal); DeleteObject(small);
}

static LRESULT CALLBACK daily_window_proc(HWND window, UINT message, WPARAM w, LPARAM l) {
	/* Deliver mouse clicks without activating this popup or taking focus
	 * away from the DirectDraw game. */
	if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
	if (message == WM_TIMER) {
		if (IsWindowVisible(window)) InvalidateRect(window, NULL, FALSE);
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
		if (x >= 590 && x <= 620 && y >= 16 && y <= 44) {
			daily_hide(); ShowWindow(window, SW_HIDE); return 0;
		}
		if (x >= 414 && x <= 618 && y >= 411 && y <= 451) {
			daily_claim(); InvalidateRect(window,NULL,FALSE); return 0;
		}
		if (x >= 20 && x < 620 && y >= 93 && y < 381) {
			int index = (y - 93) / 72 * 8 + (x - 20) / 75;
			if (index >= 0 && index < HRO_DAILY_MAX) daily_selected_ = index;
			InvalidateRect(window,NULL,FALSE);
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
