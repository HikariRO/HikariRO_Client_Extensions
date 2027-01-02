#ifndef HRO_DAILY_VISIBILITY_H
#define HRO_DAILY_VISIBILITY_H
/* Owned non-topmost windows follow the visible game, not foreground focus. */
static int hro_daily_should_show(int requested,int owner_ready) {
    return requested && owner_ready;
}
#endif
