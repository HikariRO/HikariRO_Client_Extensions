#ifndef HRO_EQUIPMENT_PROTOCOL_H
#define HRO_EQUIPMENT_PROTOCOL_H
#include "hro_daily_protocol.h"

/* A distinct, opt-in presentation protocol. Native NPC menu responses remain
 * the server's only way of advancing the script. No item IDs or amounts are
 * submitted by the UI. */
#define HRO_EQ_MARKER "HROEQUIP|"
#define HRO_EQ_MARKER_LEN 9
#define HRO_EQ_MAX_ROWS 254
#define HRO_EQ_MAX_LINES 64
#define HRO_EQ_MAX_PACKET 260
#define HRO_EQ_LABEL 81
#define HRO_EQ_TEXT 481

enum HroEqAction { HRO_EQ_MENU=1, HRO_EQ_NEXT=2, HRO_EQ_CLOSE=3 };
typedef struct HroEqRow { uint32_t item; char text[HRO_EQ_LABEL]; int received; } HroEqRow;
typedef struct HroEqLine { uint32_t item; char text[HRO_EQ_TEXT]; } HroEqLine;
typedef struct HroEqView {
	uint32_t serial,npc,kind,step,type,count,line_count;
	HroEqRow rows[HRO_EQ_MAX_ROWS];
	HroEqLine lines[HRO_EQ_MAX_LINES];
} HroEqView;
typedef struct HroEqProtocol {
	HroEqView work;
	uint32_t icons[HRO_EQ_MAX_ROWS];
	int valid, building, published;
} HroEqProtocol;
typedef struct HroEqWire { unsigned char bytes[HRO_EQ_MAX_PACKET]; size_t used; } HroEqWire;

static int hro_eq_digit(char c) {
	if (c>='0'&&c<='9') return c-'0';
	if (c>='A'&&c<='F') return c-'A'+10;
	if (c>='a'&&c<='f') return c-'a'+10;
	return -1;
}
static int hro_eq_decode(const char* hex,char* out,size_t cap) {
	size_t n=strlen(hex);
	if ((n&1) || n/2>=cap) return 0;
	for(size_t i=0;i<n;i+=2) {
		int a=hro_eq_digit(hex[i]), b=hro_eq_digit(hex[i+1]);
		if(a<0||b<0) return 0;
		unsigned char c=(unsigned char)((a<<4)|b);
		if(c<32 || c==127) return 0;
		out[i/2]=(char)c;
	}
	out[n/2]=0;
	return 1;
}
static int hro_eq_hello(const char* record,uint32_t* nonce,char* name,size_t cap) {
	if(strncmp(record,"H|",2)) return 0;
	const char* p=record+2;
	return hro_daily_number(&p,nonce,'|') && *nonce>=10000000u && *nonce<=99999999u &&
		hro_eq_decode(p,name,cap) && name[0] && strlen(name)<=23;
}
/* Returns 1 for a complete new action, 2 for a new session/explicit close,
 * 0 for staging. Malformed records invalidate an incomplete action, never
 * publish a partly decoded menu. */
static int hro_eq_record(HroEqProtocol* state,const char* record) {
	uint32_t serial,step,type,count,index,item;
	HroEqView* v=&state->work;
	if(!record[0]||record[1]!='|') return 0;
	const char* p=record+2;
	if(record[0]=='B') {
		uint32_t npc,kind;
		if(!hro_daily_number(&p,&serial,'|')||!serial||
			!hro_daily_number(&p,&npc,'|')||!npc||
			!hro_daily_number(&p,&kind,0)||kind<1||kind>2) return 0;
		if(state->valid&&serial==v->serial&&npc==v->npc) return 0;
		memset(state,0,sizeof(*state));
		v->serial=serial;v->npc=npc;v->kind=kind;state->valid=1;
		return 2;
	}
	if(!state->valid) return 0;
	if(record[0]=='X'||record[0]=='K') {
		if(!hro_daily_number(&p,&serial,0)||serial!=v->serial) return 0;
		if(record[0]=='X') {state->valid=0;state->published=0;return 2;}
		v->line_count=0;return 0;
	}
	if(!hro_daily_number(&p,&serial,'|')||serial!=v->serial) return 0;
	switch(record[0]) {
	case 'L': case 'T': {
		if(!hro_daily_number(&p,&item,'|')) return 0;
		char text[HRO_EQ_LABEL];
		if(!hro_eq_decode(p,text,sizeof(text))) return 0;
		if(record[0]=='L') {
			if(v->line_count>=HRO_EQ_MAX_LINES) return 0;
			HroEqLine* l=&v->lines[v->line_count++];
			l->item=item; strcpy(l->text,text);
		}else if(v->line_count) {
			HroEqLine* l=&v->lines[v->line_count-1];
			size_t a=strlen(l->text),b=strlen(text);
			if(a+b<sizeof(l->text)) memcpy(l->text+a,text,b+1);
		}
		return 0;
	}
	case 'I':
		if(hro_daily_number(&p,&index,'|')&&index>=1&&index<=HRO_EQ_MAX_ROWS&&
			hro_daily_number(&p,&item,0))
			state->icons[index-1]=item;
		return 0;
	case 'A':
		if(!hro_daily_number(&p,&step,'|')||step<=v->step||
			!hro_daily_number(&p,&type,'|')||type<1||type>3||
			!hro_daily_number(&p,&count,0)||count>HRO_EQ_MAX_ROWS||
			(type==HRO_EQ_MENU?!count:count!=0)) return 0;
		v->step=step;v->type=type;v->count=count;
		state->building=1;state->published=0;
		memset(v->rows,0,sizeof(v->rows));
		for(uint32_t i=0;i<count;++i) v->rows[i].item=state->icons[i];
		return 0;
	case 'R':
		if(!state->building) return 0;
		if(!hro_daily_number(&p,&step,'|')||step!=v->step||
			!hro_daily_number(&p,&index,'|')||!index||index>v->count) {state->building=0;return 0;}
		if(v->rows[index-1].received) {
			char label[HRO_EQ_LABEL];
			if(!hro_eq_decode(p,label,sizeof(label))||strcmp(label,v->rows[index-1].text))
				state->building=0;
			return 0;
		}
		if(!hro_eq_decode(p,v->rows[index-1].text,sizeof(v->rows[0].text))||!v->rows[index-1].text[0]) {
			state->building=0;return 0;
		}
		v->rows[index-1].received=1;return 0;
	case 'E':
		if(!state->building||!hro_daily_number(&p,&step,0)||step!=v->step) return 0;
		for(uint32_t i=0;i<v->count;++i) if(!v->rows[i].received) {state->building=0;return 0;}
		state->building=0;state->published=1;return 1;
	default: return 0;
	}
}
static void hro_eq_after_reply(HroEqProtocol* state) {
	state->published=0;
	if(state->work.type==HRO_EQ_MENU) {
		memset(state->icons,0,sizeof(state->icons));
		state->work.line_count=0;
	}
}
/* Codes and offsets are the standard unshuffled 20250604 NPC responses.
 * Only an action actually published by the server can produce a packet. */
static size_t hro_eq_reply(const HroEqView* v,uint32_t choice,unsigned char out[7]) {
	uint16_t tag;
	if(!v->serial||!v->npc||!v->step) return 0;
	switch(v->type) {
	case HRO_EQ_MENU: if(!choice||(choice!=255&&choice>v->count)) return 0;tag=0x00b8;break;
	case HRO_EQ_NEXT: if(choice) return 0;tag=0x00b9;break;
	case HRO_EQ_CLOSE: if(choice) return 0;tag=0x0146;break;
	default:return 0;
	}
	out[0]=(unsigned char)tag;out[1]=(unsigned char)(tag>>8);
	for(int i=0;i<4;++i) out[2+i]=(unsigned char)(v->npc>>(8*i));
	if(v->type==HRO_EQ_MENU){out[6]=(unsigned char)choice;return 7;}
	return 6;
}
/* 20250604 uses a native, unshuffled CZ_REQUEST_CHAT, no trailing NUL.
 * The name matches the exact server-provided character name bytes. */
static size_t hro_eq_ack(uint32_t nonce,const char* name,unsigned char* out,size_t cap) {
	if(nonce<10000000u||nonce>99999999u||!name[0]||strlen(name)>23||cap<5) return 0;
	int n=snprintf((char*)out+4,cap-4,"%s : @hroequipui %u",name,(unsigned)nonce);
	if(n<0||(size_t)n>=cap-4) return 0;
	size_t total=4+(size_t)n;
	out[0]=0x8c;out[1]=0;out[2]=(unsigned char)total;out[3]=(unsigned char)(total>>8);
	return total;
}
typedef void (*HroEqRecordFn)(void*,const char*);
static void hro_eq_wire_feed(HroEqWire* wire,const unsigned char* data,size_t len,HroEqRecordFn fn,void* context) {
	for(size_t i=0;i<len;++i) {
		if(!wire->used&&data[i]!=0x8e) continue;
		wire->bytes[wire->used++]=data[i];
		while(wire->used) {
			const unsigned char* b=wire->bytes;size_t n=wire->used;
			unsigned int length=n>=4?b[2]|((unsigned)b[3]<<8):0;
			int valid=b[0]==0x8e&&(n<2||b[1]==0)&&
				(n<4||(length>=4+HRO_EQ_MARKER_LEN+3&&length<=HRO_EQ_MAX_PACKET));
			if(valid&&n>4) {
				size_t compare=n-4<HRO_EQ_MARKER_LEN?n-4:HRO_EQ_MARKER_LEN;
				valid=!memcmp(b+4,HRO_EQ_MARKER,compare);
			}
			if(valid&&n>=4&&n==length) {
				if(b[n-1]==0&&b[n-2]==';'&&!memchr(b+4,0,n-5)) {
					char record[HRO_EQ_MAX_PACKET];size_t size=n-4-HRO_EQ_MARKER_LEN-2;
					memcpy(record,b+4+HRO_EQ_MARKER_LEN,size);record[size]=0;
					fn(context,record);wire->used=0;break;
				}
				valid=0;
			}
			if(valid&&n<HRO_EQ_MAX_PACKET) break;
			memmove(wire->bytes,wire->bytes+1,--wire->used);
		}
	}
}
#endif
