#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../HRO_Fishing_UI/hro_daily_protocol.h"
#include "../HRO_Fishing_UI/hro_daily_visibility.h"

static HroDailyCatalog catalog;
static int opened, records;
static void handle(void* ignored, const char* text) {
	(void)ignored;
	++records;
	if (text[0]=='B') assert(hro_daily_begin(&catalog,text+2));
	if (text[0]=='R') assert(hro_daily_reward(&catalog,text+2));
	if (text[0]=='E') { assert(hro_daily_complete(&catalog,text+2)); ++opened; }
}
static size_t packet(unsigned char* bytes, const char* payload) {
	size_t length = strlen(payload) + 4 + HRO_DAILY_MARKER_LEN + 2;
	assert(length <= HRO_DAILY_PACKET_MAX);
	bytes[0]=0x8e; bytes[1]=0; bytes[2]=(unsigned char)length; bytes[3]=(unsigned char)(length>>8);
	snprintf((char*)bytes+4,length-4,HRO_DAILY_MARKER "%s;",payload);
	return length;
}
static void test_visibility(void) {
	HroDailyVisibility state = {0};
	/* Login/explicit close cannot be reopened by a focus transition. */
	assert(!hro_daily_should_show(&state,0,1,0,HRO_DAILY_FOCUS_GAME,1));
	assert(hro_daily_should_show(&state,1,1,0,HRO_DAILY_FOCUS_GAME,2));
	/* DirectDraw/Windows temporarily drops the HWND; keep the window. */
	assert(hro_daily_should_show(&state,1,1,1,HRO_DAILY_FOCUS_UNKNOWN,33));
	assert(hro_daily_should_show(&state,1,1,1,HRO_DAILY_FOCUS_OTHER,66));
	assert(hro_daily_should_show(&state,1,1,1,HRO_DAILY_FOCUS_GAME,99));
	/* A genuine Alt-Tab hides the window once, only after the grace period. */
	assert(hro_daily_should_show(&state,1,1,1,HRO_DAILY_FOCUS_OTHER,100));
	assert(hro_daily_should_show(&state,1,1,1,HRO_DAILY_FOCUS_OTHER,349));
	assert(!hro_daily_should_show(&state,1,1,1,HRO_DAILY_FOCUS_OTHER,350));
	assert(!hro_daily_should_show(&state,1,1,0,HRO_DAILY_FOCUS_UNKNOWN,351));
	assert(hro_daily_should_show(&state,1,1,0,HRO_DAILY_FOCUS_GAME,400));
	/* Minimize/close is immediate, no show while external or unknown. */
	assert(!hro_daily_should_show(&state,1,0,1,HRO_DAILY_FOCUS_GAME,401));
	assert(!hro_daily_should_show(&state,0,1,1,HRO_DAILY_FOCUS_GAME,402));
	assert(!hro_daily_should_show(&state,0,1,0,HRO_DAILY_FOCUS_GAME,403));
	assert(!hro_daily_should_show(&state,1,1,0,HRO_DAILY_FOCUS_OTHER,404));
	/* Windows tick counter wrap does not invalidate the grace duration. */
	assert(hro_daily_should_show(&state,1,1,1,HRO_DAILY_FOCUS_OTHER,UINT32_MAX-99u));
	assert(hro_daily_should_show(&state,1,1,1,HRO_DAILY_FOCUS_OTHER,149u));
	assert(!hro_daily_should_show(&state,1,1,1,HRO_DAILY_FOCUS_OTHER,150u));
	/* A visible popup can be behind the game even with unchanged geometry.
	 * Restore TOPMOST without changing logical/open state. */
	assert(hro_daily_should_raise(1,1,1,HRO_DAILY_FOCUS_GAME,1,1,1));
	assert(hro_daily_should_raise(1,1,1,HRO_DAILY_FOCUS_GAME,0,0,1));
	assert(hro_daily_should_raise(1,1,1,HRO_DAILY_FOCUS_GAME,0,1,0));
	assert(!hro_daily_should_raise(1,1,1,HRO_DAILY_FOCUS_GAME,0,1,1));
	assert(!hro_daily_should_raise(1,1,1,HRO_DAILY_FOCUS_OTHER,0,0,1));
	assert(!hro_daily_should_raise(1,1,1,HRO_DAILY_FOCUS_UNKNOWN,0,0,1));
	assert(!hro_daily_should_raise(0,1,1,HRO_DAILY_FOCUS_GAME,1,0,1));
	assert(!hro_daily_should_raise(1,0,1,HRO_DAILY_FOCUS_GAME,1,0,1));
	assert(!hro_daily_should_raise(1,1,0,HRO_DAILY_FOCUS_GAME,1,0,1));
	puts("PASS: focus transitions, Alt-Tab, minimizing, explicit close, timer wrap and Z-order restoration");
}
int main(void) {
	test_visibility();
	assert(hro_daily_valid_date(20280229));
	assert(!hro_daily_valid_date(20270229));
	assert(!hro_daily_valid_date(20270431));
	unsigned char stream[10000];
	for (unsigned int total=1; total<=31; ++total) {
		size_t length=0;
		char row[150];
		unsigned int eligible=total<28?total:28;
		snprintf(row,sizeof(row),"B|7|20270201|20270228|0|%u|%u|1",total,eligible);
		length += packet(stream+length,row);
		for (unsigned int day=1; day<=total; ++day) {
			snprintf(row,sizeof(row),"R|7|%u|%u|4|Small Life Potion|Small_Life_Potion",day,1000+day);
			length += packet(stream+length,row);
		}
		length += packet(stream+length,"E|7");
		/* Every possible split between two reads, including split packet headers. */
		for (size_t split=0; split<=length; ++split) {
			HroDailyWire wire={0};
			memset(&catalog,0,sizeof(catalog)); opened=records=0;
			hro_daily_wire_feed(&wire,stream,split,handle,NULL);
			hro_daily_wire_feed(&wire,stream+split,length-split,handle,NULL);
			assert(opened==1 && records==(int)total+2);
			assert(catalog.total==total && catalog.eligible==eligible);
			assert(catalog.rewards[total-1].id==1000+total);
		}
		HroDailyWire one={0}; opened=records=0;
		for (size_t i=0; i<length; ++i) hro_daily_wire_feed(&one,stream+i,1,handle,NULL);
		assert(opened==1);
	}
	assert(!hro_daily_begin(&catalog,"7|20270201|20270228|0|32|28|1"));
	assert(!hro_daily_begin(&catalog,"7|20270201|20270231|0|31|28|1"));
	assert(!hro_daily_begin(&catalog,"4294967296|20270201|20270228|0|31|28|1"));
	assert(hro_daily_begin(&catalog,"9|20270101|20270131|0|31|31|1"));
	assert(!hro_daily_complete(&catalog,"9"));
	assert(!hro_daily_reward(&catalog,"9|32|100|1|Name|Aegis"));
	assert(!hro_daily_reward(&catalog,"8|1|100|1|Name|Aegis"));
	assert(!hro_daily_reward(&catalog,"9|1|100|0|Name|Aegis"));
	assert(!hro_daily_reward(&catalog,"9|1|100|1|Name|../Aegis"));
	assert(hro_daily_reward(&catalog,"9|1|100|1|Name|Aegis"));
	assert(!hro_daily_reward(&catalog,"9|1|101|1|Other|Other"));
	HroDailyWire wire={0};
	records=opened=0;
	size_t len=packet(stream,"E|9");
	stream[0]=0x8d; // Not a private server control packet.
	hro_daily_wire_feed(&wire,stream,len,handle,NULL);
	assert(!records);
	puts("PASS: 1-31 rewards, all split points, individual bytes, invalid dates/IDs/entries, incomplete and foreign frames");
	return 0;
}
