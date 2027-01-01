#include <assert.h>
#include <stdio.h>
#include "../HRO_Fishing_UI/hro_equipment_presentation.h"

static HroEqProtocol state;
static int published,new_sessions;
static void record(void* context,const char* text) {
	(void)context;
	int event=hro_eq_record(&state,text);
	published+=event==1;new_sessions+=event==2;
}
static size_t frame(unsigned char* dst,const char* text) {
	size_t length=4+HRO_EQ_MARKER_LEN+strlen(text)+2;
	dst[0]=0x8e;dst[1]=0;dst[2]=(unsigned char)length;dst[3]=(unsigned char)(length>>8);
	memcpy(dst+4,HRO_EQ_MARKER,HRO_EQ_MARKER_LEN);
	memcpy(dst+4+HRO_EQ_MARKER_LEN,text,strlen(text));
	dst[length-2]=';';dst[length-1]=0;
	return length;
}
static void emit(HroEqWire* wire,const char* text) {
	unsigned char bytes[HRO_EQ_MAX_PACKET];size_t n=frame(bytes,text);
	/* Every byte fragmented, including header and record prefix. */
	for(size_t i=0;i<n;++i) hro_eq_wire_feed(wire,bytes+i,1,record,NULL);
}
static void presentation_test(void) {
	static HroEqView view;
	HroEqPresentation layout;
	unsigned char packet[7];
	view.serial=1;view.npc=1234;view.step=1;view.type=HRO_EQ_MENU;view.count=4;
	strcpy(view.rows[0].text,"Cancel");strcpy(view.rows[1].text,"Nebula Suit");
	view.rows[1].item=450172;strcpy(view.rows[2].text,"Next page");
	strcpy(view.rows[3].text,"Cancel");view.rows[3].item=123;
	hro_eq_present(&view,&layout);
	assert(layout.count==3&&!layout.confirm&&layout.ordinal[0]==2&&layout.ordinal[1]==3&&layout.ordinal[2]==4);
	assert(hro_eq_primary_choice(&view,&layout,-1)==0);
	assert(hro_eq_primary_choice(&view,&layout,0)==2);
	assert(hro_eq_primary_choice(&view,&layout,1)==3);
	assert(hro_eq_primary_choice(&view,&layout,2)==4);
	assert(hro_eq_reply(&view,hro_eq_primary_choice(&view,&layout,0),packet)==7&&packet[6]==2);
	assert(hro_eq_reply(&view,255,packet)==7&&packet[6]==255);
	/* Remove the duplicate command at the end as well; preserve a real
	 * Back action and use original ordinals regardless of row ordering. */
	strcpy(view.rows[0].text,"Back");strcpy(view.rows[3].text,"Cancel");view.rows[3].item=0;
	hro_eq_present(&view,&layout);assert(layout.count==3&&layout.ordinal[0]==1&&layout.ordinal[2]==3);
	memset(view.rows,0,sizeof(view.rows));view.count=2;
	strcpy(view.rows[0].text,"Confirm");strcpy(view.rows[1].text,"Cancel");
	hro_eq_present(&view,&layout);assert(!layout.count&&layout.confirm==1);
	assert(hro_eq_primary_choice(&view,&layout,-1)==1);
	strcpy(view.rows[0].text,"Cancel");strcpy(view.rows[1].text,"Apply");
	hro_eq_present(&view,&layout);assert(!layout.count&&layout.confirm==2);
	assert(hro_eq_reply(&view,hro_eq_primary_choice(&view,&layout,-1),packet)==7&&packet[6]==2);
	/* A single ordinary choice is never auto-confirmed. */
	strcpy(view.rows[1].text,"Nebula Suit");view.rows[1].item=450172;
	hro_eq_present(&view,&layout);assert(layout.count==1&&!layout.confirm);
	assert(hro_eq_primary_choice(&view,&layout,-1)==0);
	view.count=1;hro_eq_present(&view,&layout);
	assert(!layout.count&&!layout.confirm&&!hro_eq_primary_choice(&view,&layout,0));
	view.type=HRO_EQ_CLOSE;view.count=0;hro_eq_present(&view,&layout);
	assert(!layout.count&&!layout.confirm&&hro_eq_reply(&view,0,packet)==6&&packet[0]==0x46);
	puts("Equipment presentation: hidden cancel commands, original ordinals, direct confirm and close passed.");
}
int main(void) {
	presentation_test();
	HroEqWire wire={0};unsigned char raw[96];
	/* Old login probes and incomplete/malformed begin records must do nothing. */
	emit(&wire,"H|12345678|474D2049636869676F");
	emit(&wire,"B|0|1234|2");emit(&wire,"B|1|0|2");emit(&wire,"B|1|1234|3");
	emit(&wire,"A|1|1|1|1");emit(&wire,"R|1|1|1|41");emit(&wire,"E|1|1");
	assert(!state.valid&&!published&&!new_sessions);
	emit(&wire,"B|1|1234|2");assert(new_sessions==1);
	emit(&wire,"L|1|108675|496E66696E697479205374617220457373656E6365");
	emit(&wire,"T|1|0|20287465737429");
	assert(!strcmp(state.work.lines[0].text,"Infinity Star Essence (test)"));
	emit(&wire,"I|1|2|450172");
	emit(&wire,"A|1|1|1|2");emit(&wire,"R|1|1|1|43616E63656C");
	assert(!published);emit(&wire,"R|1|1|2|4E6562756C612053756974");
	emit(&wire,"E|1|1");assert(published==1&&state.work.rows[1].item==450172);
	emit(&wire,"E|1|1");assert(published==1);
	assert(hro_eq_reply(&state.work,2,raw)==7&&raw[0]==0xb8&&raw[2]==0xd2&&raw[3]==4&&raw[6]==2);
	assert(!hro_eq_reply(&state.work,3,raw));assert(!hro_eq_reply(&state.work,0,raw));
	assert(hro_eq_reply(&state.work,255,raw)==7&&raw[6]==255);
	hro_eq_after_reply(&state);assert(state.work.line_count==0&&state.icons[1]==0);
	/* Incomplete and malformed menus never publish. A fresh, later step can recover. */
	emit(&wire,"A|1|2|1|2");emit(&wire,"R|1|2|1|41");emit(&wire,"E|1|2");assert(published==1);
	emit(&wire,"A|1|3|1|1");emit(&wire,"R|1|3|1|00");emit(&wire,"E|1|3");assert(published==1);
	emit(&wire,"A|1|4|2|0");emit(&wire,"E|1|4");assert(published==2);
	assert(hro_eq_reply(&state.work,0,raw)==6&&raw[0]==0xb9);
	assert(!hro_eq_reply(&state.work,1,raw));
	emit(&wire,"A|1|5|3|0");emit(&wire,"E|1|5");assert(published==3);
	assert(hro_eq_reply(&state.work,0,raw)==6&&raw[0]==0x46&&raw[1]==1);
	emit(&wire,"X|1");assert(new_sessions==2&&!state.valid);
	emit(&wire,"A|1|6|1|1");assert(published==3);
	/* An ordinary chat packet with the marker embedded in its text is ignored. */
	const unsigned char other[]={0x8e,0,24,0,'X',' ',':',' ','H','R','O','E','Q','U','I','P','|','B','|','3',';','\0'};
	hro_eq_wire_feed(&wire,other,sizeof(other),record,NULL);assert(new_sessions==2);
	emit(&wire,"B|2|5678|1");assert(new_sessions==3);
	emit(&wire,"A|2|1|1|255");assert(!state.building);
	emit(&wire,"A|2|1|1|1");emit(&wire,"R|2|1|1|41");emit(&wire,"R|2|1|1|42");emit(&wire,"E|2|1");assert(published==3);
	emit(&wire,"A|2|2|1|1");emit(&wire,"R|2|2|1|41");emit(&wire,"E|2|2");assert(published==4);
	puts("Equipment protocol: ignored old probes, fragmentation, icons, invalid/stale actions and native replies passed.");
	return 0;
}
