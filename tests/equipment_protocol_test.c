#include <assert.h>
#include <stdio.h>
#include "../HRO_Fishing_UI/hro_equipment_protocol.h"

static HroEqProtocol state;
static int published,new_sessions,hello;
static void record(void* context,const char* text) {
	(void)context;
	uint32_t nonce; char name[24];
	if(hro_eq_hello(text,&nonce,name,sizeof(name))) {++hello;return;}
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
int main(void) {
	HroEqWire wire={0};unsigned char raw[96];
	emit(&wire,"H|12345678|474D2049636869676F");assert(hello==1);
	size_t n=hro_eq_ack(12345678,"GM Ichigo",raw,sizeof(raw));
	assert(n==4+strlen("GM Ichigo : @hroequipui 12345678")&&raw[0]==0x8c&&raw[2]==n);
	assert(!hro_eq_ack(0,"GM Ichigo",raw,sizeof(raw)));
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
	puts("Equipment protocol: capability, fragmentation, icons, invalid/stale actions and native replies passed.");
	return 0;
}
