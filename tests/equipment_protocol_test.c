#include <assert.h>
#include <stdio.h>
#include "../HRO_Fishing_UI/hro_equipment_presentation.h"
#include "../HRO_Fishing_UI/hro_equipment_filter.h"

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
static void inline_preview_test(void) {
	HroEqWire wire={0};HroEqPresentation layout;unsigned char packet[7];
	memset(&state,0,sizeof(state));published=new_sessions=0;
	const char* records[]={
		"B|10|1234|2",
		"K|10",
		"L|10|0|4048524F4551323A424547494E",
		"L|10|0|4048524F4551323A52414E474553",
		"L|10|0|43757272656E742072616E646F6D206F7074696F6E733A",
		"L|10|0|41544B3A203132",
		"L|10|0|436F6E666967757265642072616E646F6D206F7074696F6E20736C6F74733A2032",
		"L|10|0|506F737369626C6520626F6E7573657320286E6F7420612067756172616E7465656420636F6D62696E6174696F6E293A",
		"L|10|0|41544B3A20333020746F203630",
		"L|10|0|416C6C2070726576696F75732072616E646F6D206F7074696F6E732077696C6C206265207265706C616365642E",
		"L|10|0|436F6E73756D65732031206465766963652E",
		"L|10|0|4048524F4551323A454E44",
		"I|10|2|450172",
		"I|10|3|450173",
		"A|10|1|1|4",
		"R|10|1|1|43616E63656C",
		"R|10|1|2|4170706C7920746F204E6562756C612053756974206F66204C75636B",
		"R|10|1|3|4170706C7920746F204E6562756C612041726D6F72",
		"R|10|1|4|4E6578742070616765",
		"E|10|1"
	};
	for(size_t i=0;i<sizeof(records)/sizeof(records[0]);++i)emit(&wire,records[i]);
	assert(published==1&&state.work.inline_ready&&state.work.line_count==5);
	assert(!strcmp(state.work.lines[0].text,"Configured random option slots: 2"));
	assert(!strcmp(state.work.lines[2].text,"ATK: 30 to 60"));
	assert(!strcmp(state.work.lines[4].text,"Consumes 1 device."));
	hro_eq_present(&state.work,&layout);
	assert(layout.direct&&layout.count==3&&!layout.confirm);
	assert(!strcmp(hro_eq_visible_label(&state.work.rows[1],&layout),"Nebula Suit of Luck"));
	assert(!hro_eq_primary_choice(&state.work,&layout,-1));
	assert(hro_eq_primary_choice(&state.work,&layout,0)==2);
	assert(hro_eq_primary_choice(&state.work,&layout,1)==3);
	assert(!hro_eq_primary_choice(&state.work,&layout,2));
	assert(hro_eq_navigation_choice(&state.work,&layout,2)==4);
	assert(hro_eq_reply(&state.work,hro_eq_primary_choice(&state.work,&layout,1),packet)==7&&packet[6]==3);
	hro_eq_after_reply(&state);
	assert(!state.work.inline_ready&&!state.preview_phase);
	const char* bad[]={
		"K|10",
		"L|10|0|4048524F4551323A424547494E",
		"L|10|0|4048524F4551323A52414E474553",
		"L|10|0|43757272656E742072616E646F6D206F7074696F6E733A",
		"L|10|0|4048524F4551323A454E44",
		"I|10|2|450172",
		"A|10|2|1|2",
		"R|10|2|1|43616E63656C",
		"R|10|2|2|4170706C7920746F204E6562756C612053756974206F66204C75636B",
		"E|10|2"
	};
	for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);++i)emit(&wire,bad[i]);
	assert(published==2&&!state.work.inline_ready);
	hro_eq_present(&state.work,&layout);assert(layout.direct&&!hro_eq_primary_choice(&state.work,&layout,0));
	/* Even a direct row missing its icon/metadata must never silently
	 * degrade into the old generic Select action. */
	state.work.rows[1].item=0;state.work.inline_ready=1;
	hro_eq_present(&state.work,&layout);assert(layout.direct&&!hro_eq_primary_choice(&state.work,&layout,0));
	memset(&state,0,sizeof(state));published=new_sessions=0;
	puts("Equipment inline preview: shared YAML ranges, original ordinals, local selection, pagination and fail-closed preview passed.");
}
static void row_preview_test(void) {
	HroEqWire wire={0};HroEqPresentation layout;unsigned char packet[7];
	memset(&state,0,sizeof(state));published=new_sessions=0;
	const char* records[]={
		"B|20|1234|1",
		"K|20",
		"L|20|0|4048524F4551333A424547494E",
		"L|20|0|4048524F4551333A524F573A32",
		"L|20|123|526573756C743A20456E6368616E742041",
		"L|20|0|436F73743A203120782053746F6E65",
		"L|20|0|4048524F4551333A454E44524F57",
		"L|20|0|4048524F4551333A524F573A33",
		"L|20|124|526573756C743A20456E6368616E742042",
		"L|20|0|436F73743A203520782053746F6E65",
		"L|20|0|4048524F4551333A454E44524F57",
		"L|20|0|4048524F4551333A454E44",
		"I|20|2|123",
		"I|20|3|124",
		"A|20|1|1|4",
		"R|20|1|1|43616E63656C",
		"R|20|1|2|4170706C7920746F20456E6368616E742041",
		"R|20|1|3|4170706C7920746F20456E6368616E742042",
		"R|20|1|4|4E6578742070616765",
		"E|20|1",
	};
	for(size_t i=0;i<sizeof(records)/sizeof(records[0]);++i)emit(&wire,records[i]);
	assert(published==1&&state.work.rows_ready&&state.work.preview_count==2);
	hro_eq_present(&state.work,&layout);
	assert(layout.direct&&layout.count==3);
	assert(!hro_eq_primary_choice(&state.work,&layout,-1));
	uint32_t n=0;
	const HroEqLine* details=hro_eq_preview_lines(&state.work,2,&n);
	assert(n==2&&details[0].item==123&&!strcmp(details[1].text,"Cost: 1 x Stone"));
	details=hro_eq_preview_lines(&state.work,3,&n);
	assert(n==2&&details[0].item==124&&!strcmp(details[1].text,"Cost: 5 x Stone"));
	assert(hro_eq_primary_choice(&state.work,&layout,0)==2);
	assert(hro_eq_reply(&state.work,hro_eq_primary_choice(&state.work,&layout,1),packet)==7&&packet[6]==3);
	assert(!hro_eq_primary_choice(&state.work,&layout,2)&&hro_eq_navigation_choice(&state.work,&layout,2)==4);
	state.work.previews[1].ordinal=5;
	assert(!hro_eq_primary_choice(&state.work,&layout,1));
	hro_eq_after_reply(&state);
	assert(!state.work.rows_ready&&!state.row_phase);
	/* Duplicate/incomplete metadata must prevent applying. */
	emit(&wire,"K|20");
	emit(&wire,"L|20|0|4048524F4551333A424547494E");
	emit(&wire,"L|20|0|4048524F4551333A524F573A32");
	emit(&wire,"L|20|0|456666656374");
	emit(&wire,"L|20|0|4048524F4551333A454E44524F57");
	emit(&wire,"L|20|0|4048524F4551333A524F573A32");
	emit(&wire,"L|20|0|456666656374");
	emit(&wire,"L|20|0|4048524F4551333A454E44524F57");
	emit(&wire,"L|20|0|4048524F4551333A454E44");
	assert(!state.work.rows_ready&&state.row_phase<0);
	memset(&state,0,sizeof(state));published=new_sessions=0;
	puts("Equipment per-row previews: independent costs/results, ordinals and invalid metadata passed.");
}
static void emit_text(HroEqWire* wire,const char* prefix,const char* text) {
	char record[HRO_EQ_MAX_PACKET];
	size_t n=strlen(prefix);strcpy(record,prefix);
	while(*text) {sprintf(record+n,"%02X",(unsigned char)*text++);n+=2;}
	emit(wire,record);
}
static void grouped_preview_test(void) {
	HroEqWire wire={0};HroEqPresentation layout;unsigned char packet[7];
	memset(&state,0,sizeof(state));published=new_sessions=0;
	emit(&wire,"B|30|1234|1");
	emit_text(&wire,"L|30|0|","@HROEQ4:BEGIN");
	/* Identical item name/ID, distinct inventory indices. Two results
	 * for the first copy and one for the second must not be conflated. */
	for(int i=0;i<3;++i) {
		char row[40],prefix[40],cost[40];
		sprintf(row,"@HROEQ4:ROW:%d:%d",i+2,i<2?28:29);
		emit_text(&wire,"L|30|0|",row);
		emit_text(&wire,"L|30|450172|","Power Signet of Star");
		sprintf(cost,"Cost: %d x Meteorite Fragment",i+1);
		emit_text(&wire,"L|30|0|",cost);
		emit_text(&wire,"L|30|0|","@HROEQ4:ENDROW");
		sprintf(prefix,"I|30|%d|%d",i+2,310001+i);
		emit(&wire,prefix);
	}
	emit_text(&wire,"L|30|0|","@HROEQ4:END");
	emit(&wire,"A|30|1|1|5");
	emit_text(&wire,"R|30|1|1|","Cancel");
	emit_text(&wire,"R|30|1|2|","Apply to Mettle");
	emit_text(&wire,"R|30|1|3|","Apply to Spell");
	emit_text(&wire,"R|30|1|4|","Apply to Speed");
	emit_text(&wire,"R|30|1|5|","Next page");
	emit(&wire,"E|30|1");
	assert(published==1&&state.work.grouped&&state.work.rows_ready);
	hro_eq_present(&state.work,&layout);
	assert(layout.grouped&&layout.direct&&layout.count==3);
	assert(hro_eq_group_equipment(&state.work,&layout,0)->item==450172);
	assert(hro_eq_group_equipment(&state.work,&layout,1)->item==450172);
	uint32_t choices[HRO_EQ_PREVIEW_ROWS];
	assert(hro_eq_group_choices(&state.work,&layout,0,choices)==2&&choices[0]==2&&choices[1]==3);
	assert(hro_eq_group_choices(&state.work,&layout,1,choices)==1&&choices[0]==4);
	assert(!hro_eq_primary_choice(&state.work,&layout,0));
	assert(!hro_eq_group_choice(&state.work,&layout,0,-1));
	assert(!hro_eq_group_choice(&state.work,&layout,1,1));
	assert(hro_eq_reply(&state.work,hro_eq_group_choice(&state.work,&layout,0,1),packet)==7&&packet[6]==3);
	assert(hro_eq_reply(&state.work,hro_eq_group_choice(&state.work,&layout,1,0),packet)==7&&packet[6]==4);
	assert(hro_eq_navigation_choice(&state.work,&layout,2)==5);
	assert(!hro_eq_group_choice(&state.work,&layout,2,0));
	uint32_t n=0;const HroEqLine* lines=hro_eq_preview_lines(&state.work,3,&n);
	assert(n==2&&!strcmp(lines[1].text,"Cost: 2 x Meteorite Fragment"));
	/* Inconsistent identity, missing metadata and incomplete grouped pages
	 * fail closed rather than accidentally submitting a group ordinal. */
	state.work.previews[1].lines[0].item=999;
	hro_eq_present(&state.work,&layout);
	assert(layout.grouped&&!layout.count&&!hro_eq_group_choice(&state.work,&layout,0,0));
	state.work.previews[1].lines[0].item=450172;
	state.work.previews[1].ordinal=20;
	hro_eq_present(&state.work,&layout);
	assert(layout.grouped&&!layout.count);
	hro_eq_after_reply(&state);
	assert(!state.work.grouped&&!state.work.rows_ready);
	emit_text(&wire,"L|30|0|","@HROEQ4:BEGIN");
	emit_text(&wire,"L|30|0|","@HROEQ4:ROW:2:0");
	assert(state.work.grouped&&!state.work.rows_ready&&state.row_phase<0);
	memset(&state,0,sizeof(state));published=new_sessions=0;
	puts("Equipment grouped preview: separate copies, selected result ordinals, exact cost, navigation and fail-closed metadata passed.");
}
static void filter_record(void* context,const char* text) {
	assert(!strcmp(text,"R|2|1|7|4170706C79"));
	++*(int*)context;
}
static void filter_test(void) {
	unsigned char private_frame[HRO_EQ_MAX_PACKET], stream[900], expected[900];
	const unsigned char normal[]={0x8e,0,20,0,'N','a','m','e',':',' ','H','R','O','E','Q','U','I','P','|',0};
	const unsigned char tail[]={0x42,0x8e,0x00,0x02,0x00,0x43};
	size_t plen=frame(private_frame,"R|2|1|7|4170706C79");
	size_t n=0,e=0;
	memcpy(stream+n,normal,sizeof(normal));n+=sizeof(normal);
	memcpy(expected+e,normal,sizeof(normal));e+=sizeof(normal);
	memcpy(stream+n,private_frame,plen);n+=plen;
	/* Correct marker but wrong terminator: preserve the entire frame. */
	memcpy(stream+n,private_frame,plen);stream[n+plen-2]='!';
	memcpy(expected+e,stream+n,plen);n+=plen;e+=plen;
	memcpy(stream+n,private_frame,plen);n+=plen;
	memcpy(stream+n,tail,sizeof(tail));n+=sizeof(tail);
	memcpy(expected+e,tail,sizeof(tail));e+=sizeof(tail);
	/* Vary capacity/fragment sizes, including one-byte reads. */
	for(size_t chunk=1;chunk<=n;++chunk) {
		HroEqFilter f={0};unsigned char out[900], buf[900];size_t pos=0,used=0;int seen=0;
		while(pos<n) {
			size_t k=hro_eq_filter_drain(&f,buf,chunk);
			if(k){memcpy(out+used,buf,k);used+=k;continue;}
			k=n-pos<chunk?n-pos:chunk;
			memcpy(buf,stream+pos,k);pos+=k;
			k=hro_eq_filter_inplace(&f,buf,k,chunk,filter_record,&seen);
			memcpy(out+used,buf,k);used+=k;
		}
		hro_eq_filter_finish(&f);
		used+=hro_eq_filter_drain(&f,out+used,sizeof(out)-used);
		assert(seen==2&&used==e&&!memcmp(out,expected,e));
	}
	/* EOF preserves a non-confirmed candidate. */
	HroEqFilter f={0};unsigned char buf[32];int seen=0;
	memcpy(buf,private_frame,12);
	assert(!hro_eq_filter_inplace(&f,buf,12,12,filter_record,&seen));
	hro_eq_filter_finish(&f);assert(hro_eq_filter_drain(&f,buf,32)==12);
	assert(!memcmp(buf,private_frame,12)&&!seen);
	puts("Equipment receive filter: all fragment widths, malformed frames, ordinary chat and EOF passed.");
}

static void catalog_test(void) {
	HroEqWire wire={0};HroEqPresentation layout;unsigned char packet[7];
	memset(&state,0,sizeof(state));published=new_sessions=0;
	const char* rows[]={
		"B|90|1234|1","G|90|3|0",
		"C|90|450172|1|4E6562756C612053756974|456C696769626C65",
		"C|90|450173|2|4E6562756C612041726D6F72|556E6571756970",
		"C|90|450174|0|4E6562756C6120526F6265|4E6F74206F776E6564",
		"K|90","I|90|2|450172","A|90|1|1|2","R|90|1|1|43616E63656C",
		"R|90|1|2|4E6562756C612053756974","E|90|1"
	};
	for(size_t i=0;i<sizeof(rows)/sizeof(rows[0]);++i)emit(&wire,rows[i]);
	assert(published==1&&state.work.catalog_ready&&state.work.catalog_count==3);
	assert(hro_eq_catalog_available(&state.work)&&!hro_eq_catalog_auto_open(&state.work));
	assert(state.work.catalog[1].item==450173&&state.work.catalog[1].status==2&&!strcmp(state.work.catalog[1].reason,"Unequip"));
	hro_eq_present(&state.work,&layout);assert(layout.count==1&&layout.ordinal[0]==2);
	assert(hro_eq_primary_choice(&state.work,&layout,0)==2);
	assert(!hro_eq_primary_choice(&state.work,&layout,1));
	assert(hro_eq_reply(&state.work,2,packet)==7&&packet[6]==2);
	hro_eq_after_reply(&state);
	emit(&wire,"K|90");emit(&wire,"A|90|2|3|0");emit(&wire,"E|90|2");
	assert(published==2&&!hro_eq_catalog_available(&state.work));
	/* Empty result is a close-only screen with an automatically visible list. */
	emit(&wire,"B|91|1234|2");emit(&wire,"G|91|1|1");
	emit(&wire,"C|91|450172|0|4E6562756C612053756974|4E6F74206F776E6564");
	emit(&wire,"A|91|1|3|0");emit(&wire,"E|91|1");
	assert(hro_eq_catalog_auto_open(&state.work)&&state.work.catalog_count==1&&!state.work.count);
	assert(!hro_eq_reply(&state.work,1,packet)&&hro_eq_reply(&state.work,0,packet)==6);
	/* New sessions, foreign serials, partial snapshots and duplicate IDs. */
	emit(&wire,"B|92|1234|1");assert(!state.work.catalog_ready);
	emit(&wire,"G|92|2|1");emit(&wire,"C|91|450172|0|41|42");
	emit(&wire,"C|92|450172|0|41|42");emit(&wire,"A|92|1|3|0");emit(&wire,"E|92|1");
	assert(!hro_eq_catalog_available(&state.work));
	emit(&wire,"B|93|1234|1");emit(&wire,"G|93|2|0");
	emit(&wire,"C|93|450172|0|41|42");emit(&wire,"C|93|450172|2|41|42");
	assert(!state.catalog_valid&&!state.work.catalog_ready);
	emit(&wire,"G|93|513|1");assert(!state.catalog_valid);
	emit(&wire,"G|93|1|1");emit(&wire,"C|93|450172|3|41|42");assert(!state.catalog_valid);
	emit(&wire,"G|93|1|1");emit(&wire,"C|93|450172|1|ZZ|42");assert(!state.catalog_valid);
	memset(&state,0,sizeof(state));published=new_sessions=0;
	puts("Equipment catalogue: exact item IDs/status, local-only metadata, close-only list, persistence, invalid/incomplete/stale records passed.");
}
static void instance_snapshot_test(void) {
	static HroEqProtocol p;
	hro_eq_record(&p,"B|9|1234|1");
	hro_eq_record(&p,"S|9|450172|1");
	assert(hro_eq_base_slots(&p.work,450172)==1&&hro_eq_base_slots(&p.work,999)==-1);
	/* Same item type, different actual rows and equipped state. */
	hro_eq_record(&p,"V|9|2|450172|1|12|4|0|4140|0|312014|312021|5");
	hro_eq_record(&p,"W|9|2|0|41544B3A20313031"); /* ATK: 101 */
	hro_eq_record(&p,"W|9|2|2|435249543A202D35"); /* CRIT: -5 */
	hro_eq_record(&p,"V|9|3|450172|1|8|2|0|4141|0|0|312015|0");
	hro_eq_record(&p,"I|9|2|450172");hro_eq_record(&p,"I|9|3|450172");
	hro_eq_record(&p,"A|9|1|1|3");
	hro_eq_record(&p,"R|9|1|1|43616E63656C");
	hro_eq_record(&p,"R|9|1|2|476561722031");
	hro_eq_record(&p,"R|9|1|3|476561722032");
	assert(hro_eq_record(&p,"E|9|1")==1);
	const HroEqInstance* a=hro_eq_instance(&p.work,2,450172);
	const HroEqInstance* b=hro_eq_instance(&p.work,3,450172);
	assert(a&&b&&a->refine==12&&a->grade==4&&b->refine==8);
	assert(a->cards[0]==4140&&b->cards[0]==4141&&a->cards[3]==312021);
	assert(!strcmp(a->options[0],"ATK: 101")&&!strcmp(a->options[2],"CRIT: -5"));
	assert(!hro_eq_instance(&p.work,2,450173));
	unsigned char reply[7];assert(hro_eq_reply(&p.work,3,reply)==7&&reply[6]==3);
	hro_eq_after_reply(&p);
	assert(!hro_eq_instance(&p.work,2,450172)&&hro_eq_base_slots(&p.work,450172)==1);
	/* Incomplete, stale, and duplicate option data never becomes a snapshot. */
	hro_eq_record(&p,"V|9|2|450172|1|9|0|0|0|0|0|0|1");
	hro_eq_record(&p,"W|8|2|0|41"); /* stale session */
	hro_eq_record(&p,"V|9|3|450172|1|9|0|0|0|0|0|0|1");
	hro_eq_record(&p,"W|9|3|0|41");hro_eq_record(&p,"W|9|3|0|42");
	hro_eq_record(&p,"A|9|2|1|3");
	hro_eq_record(&p,"R|9|2|1|43616E63656C");
	hro_eq_record(&p,"R|9|2|2|41");hro_eq_record(&p,"R|9|2|3|42");
	assert(hro_eq_record(&p,"E|9|2")==1);
	assert(!hro_eq_instance(&p.work,2,450172)&&!hro_eq_instance(&p.work,3,450172));
	assert(hro_eq_reply(&p.work,2,reply)==7&&reply[6]==2);
	hro_eq_record(&p,"K|9");assert(!hro_eq_instance(&p.work,3,450172));
	hro_eq_record(&p,"B|10|1234|2");assert(hro_eq_base_slots(&p.work,450172)==-1);
}

static void catalogue_detail_tests(void) {
	static HroEqProtocol q;
	unsigned char packet[HRO_EQ_DETAIL_REQUEST_SIZE],reply[7];
	assert(hro_eq_record(&q,"B|101|99|1")==2);
	hro_eq_record(&q,"G|101|2|1");
	hro_eq_record(&q,"C|101|450172|0|4974656D2041|4E6F7420696E20696E76656E746F7279");
	hro_eq_record(&q,"C|101|450173|2|4974656D2042|556E6571756970");
	hro_eq_record(&q,"A|101|1|3|0");
	assert(hro_eq_record(&q,"E|101|1")==1);
	/* Old servers are never sent a private request. */
	assert(!hro_eq_detail_request(&q,450172,0,9,packet));
	/* Use a new session with advertised feature and an eligible menu. */
	assert(hro_eq_record(&q,"B|102|99|1")==2);
	hro_eq_record(&q,"G|102|2|0");
	hro_eq_record(&q,"C|102|450172|0|4974656D2041|4E6F7420696E20696E76656E746F7279");
	hro_eq_record(&q,"C|102|450173|1|4974656D2042|456C696769626C65");
	hro_eq_record(&q,"F|102|1");
	hro_eq_record(&q,"A|102|1|1|1");hro_eq_record(&q,"R|102|1|1|43616E63656C");
	assert(hro_eq_record(&q,"E|102|1")==1);
	assert(q.work.catalog_query);
	assert(!hro_eq_detail_request(&q,450174,0,10,packet));
	assert(hro_eq_detail_request(&q,450172,0,10,packet));
	assert(packet[0]==0xfe&&packet[1]==0x0c&&packet[2]==102&&packet[6]==1&&packet[18]==10);
	assert(packet[10]==(450172&255)&&packet[11]==((450172>>8)&255));
	assert(!hro_eq_record(&q,"Q|101|10|1|450172|0|2|2")); /* stale session */
	assert(!hro_eq_record(&q,"Q|102|9|1|450172|0|2|2")); /* stale click */
	assert(!hro_eq_record(&q,"Q|102|10|1|450172|0|2|2"));
	assert(!hro_eq_record(&q,"D|102|10|777|436F73743A20"));
	assert(!hro_eq_record(&q,"U|102|10|0|313030205A656E79"));
	assert(!hro_eq_record(&q,"D|102|10|0|5265736574"));
	assert(!q.detail.ready);
	assert(hro_eq_record(&q,"Z|102|10")==3);
	assert(q.detail.ready&&q.detail.count==2&&q.detail.pages==2);
	assert(!strcmp(q.detail.lines[0].text,"Cost: 100 Zeny"));
	assert(q.published&&q.work.step==1&&hro_eq_reply(&q.work,1,reply)==7&&reply[6]==1);
	/* Quickly changed row: late response from old request is ignored. */
	assert(hro_eq_detail_request(&q,450173,1,11,packet));
	assert(!hro_eq_record(&q,"Z|102|10"));
	assert(!hro_eq_record(&q,"Q|102|11|1|450173|1|2|2"));
	assert(!hro_eq_record(&q,"D|102|11|0|41"));
	assert(hro_eq_record(&q,"Z|102|11")==3&&q.detail.failed&&!q.detail.ready);
	assert(hro_eq_detail_request(&q,450173,1,12,packet));
	assert(!hro_eq_record(&q,"Q|102|12|1|450173|1|2|1"));
	assert(!hro_eq_record(&q,"D|102|12|0|42"));
	assert(hro_eq_record(&q,"Z|102|12")==3&&q.detail.ready&&q.detail.page==1);
	hro_eq_after_reply(&q);
	assert(!q.detail.ready&&!hro_eq_detail_request(&q,450173,0,13,packet));
	/* No eligible target: the close-only catalogue can be consulted too. */
	hro_eq_record(&q,"B|103|88|2");hro_eq_record(&q,"G|103|1|1");
	hro_eq_record(&q,"C|103|450172|0|4974656D|4E6F7420696E20696E76656E746F7279");
	hro_eq_record(&q,"F|103|1");hro_eq_record(&q,"A|103|1|3|0");
	assert(hro_eq_record(&q,"E|103|1")==1&&hro_eq_detail_request(&q,450172,0,14,packet));
	assert(!hro_eq_record(&q,"Q|103|14|1|450172|0|1|1"));
	assert(!hro_eq_record(&q,"D|103|14|0|41"));
	assert(hro_eq_record(&q,"Z|103|14")==3&&q.detail.ready);
	assert(hro_eq_reply(&q.work,0,reply)==6&&reply[0]==0x46);
	hro_eq_record(&q,"X|103");assert(!q.detail.ready);
}

int main(void) {
	catalogue_detail_tests();
	filter_test();instance_snapshot_test();
	presentation_test();inline_preview_test();row_preview_test();grouped_preview_test();catalog_test();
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
