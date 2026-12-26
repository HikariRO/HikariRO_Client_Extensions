#ifndef HRO_DAILY_VISIBILITY_H
#define HRO_DAILY_VISIBILITY_H
#include <stdint.h>

/* A foreground HWND can be NULL for a few frames during a DirectDraw or
 * Windows focus transition. Keep the current visibility in that case.
 * An actual external application must stay foreground for 250 ms before
 * hiding an already visible overlay. Logical close/minimize is immediate. */
enum HroDailyFocus {
	HRO_DAILY_FOCUS_UNKNOWN,
	HRO_DAILY_FOCUS_GAME,
	HRO_DAILY_FOCUS_OTHER
};
typedef struct HroDailyVisibility {
	uint32_t other_since;
	int other_pending;
} HroDailyVisibility;

static int hro_daily_should_show(HroDailyVisibility* state, int requested,
	int owner_ready, int visible, enum HroDailyFocus focus, uint32_t now) {
	if (!requested || !owner_ready) {
		state->other_pending = 0;
		return 0;
	}
	if (focus == HRO_DAILY_FOCUS_GAME) {
		state->other_pending = 0;
		return 1;
	}
	if (focus == HRO_DAILY_FOCUS_UNKNOWN) {
		state->other_pending = 0;
		return visible;
	}
	if (!visible) {
		state->other_pending = 0;
		return 0;
	}
	if (!state->other_pending) {
		state->other_pending = 1;
		state->other_since = now;
	}
	return (uint32_t)(now - state->other_since) < 250u;
}
/* Independently of show/hide, maintain stacking while the game is foreground.
 * Other owned overlays keep their Z-order if attendance is already above
 * the game. Never raise a logically closed popup or cover another app. */
static int hro_daily_should_raise(int requested, int owner_ready, int visible,
	enum HroDailyFocus focus, int game_foreground, int above_owner, int topmost) {
	return requested && owner_ready && visible && focus == HRO_DAILY_FOCUS_GAME &&
		(game_foreground || !above_owner || !topmost);
}
#endif
