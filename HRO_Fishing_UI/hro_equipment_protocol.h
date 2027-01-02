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
#define HRO_EQ_CATALOG_MAX 512
#define HRO_EQ_CATALOG_NAME 65
#define HRO_EQ_CATALOG_REASON 41
#define HRO_EQ_DETAIL_MAX 24
#define HRO_EQ_DETAIL_REQUEST_SIZE HRO_RO_CATALOG_DETAIL_REQUEST_SIZE
#define HRO_EQ_DETAIL_OPCODE HRO_RO_CATALOG_DETAIL_OPCODE
/* Catalogue state is presentation only, never an action ordinal. */
typedef struct HroEqCatalogItem {
	uint32_t item,status;
	char name[HRO_EQ_CATALOG_NAME],reason[HRO_EQ_CATALOG_REASON];
} HroEqCatalogItem;

enum HroEqAction { HRO_EQ_MENU=1, HRO_EQ_NEXT=2, HRO_EQ_CLOSE=3 };
typedef struct HroEqRow { uint32_t item; char text[HRO_EQ_LABEL]; int received; } HroEqRow;
typedef struct HroEqLine { uint32_t item; char text[HRO_EQ_TEXT]; } HroEqLine;
/* Separate from the server's published application action. */
typedef struct HroEqCatalogDetail {
	uint32_t request,step,item,page,pages,expected,count;
	int pending,building,ready,failed;
	HroEqLine lines[HRO_EQ_DETAIL_MAX];
} HroEqCatalogDetail;
#define HRO_EQ_PREVIEW_ROWS 32
typedef struct HroEqRowPreview { uint32_t ordinal,count,gear; HroEqLine lines[HRO_EQ_MAX_LINES]; } HroEqRowPreview;
#define HRO_EQ_CARD_SLOTS 4
#define HRO_EQ_OPTION_SLOTS 5
#define HRO_EQ_BASE_MAX 1024
typedef struct HroEqBaseInfo { uint32_t item,slots; } HroEqBaseInfo;
/* An immutable snapshot of the exact equipment row, not the item type.
 * Optional fields are discarded independently of the action on error. */
typedef struct HroEqInstance {
	uint32_t item,slots,refine,grade,special,cards[HRO_EQ_CARD_SLOTS],mask,seen;
	int received;
	char options[HRO_EQ_OPTION_SLOTS][HRO_EQ_LABEL];
} HroEqInstance;
typedef struct HroEqView {
	uint32_t serial,npc,kind,step,type,count,line_count;
	int inline_ready,rows_ready,grouped;
	uint32_t preview_count;
	uint32_t catalog_count;
	int catalog_ready,catalog_auto,catalog_query;
	HroEqCatalogItem catalog[HRO_EQ_CATALOG_MAX];
	uint32_t base_count;
	HroEqBaseInfo base[HRO_EQ_BASE_MAX];
	HroEqInstance instances[HRO_EQ_MAX_ROWS];
	HroEqRowPreview previews[HRO_EQ_PREVIEW_ROWS];
	HroEqRow rows[HRO_EQ_MAX_ROWS];
	HroEqLine lines[HRO_EQ_MAX_LINES];
} HroEqView;
typedef struct HroEqProtocol {
	HroEqView work;
	HroEqCatalogDetail detail;
	uint32_t icons[HRO_EQ_MAX_ROWS];
	int valid, building, published;
	int preview_phase,row_phase;
	uint32_t catalog_expected;
	int catalog_valid;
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
static int hro_eq_begin_fields(const char* p,uint32_t* serial,uint32_t* npc,uint32_t* kind) {
	return hro_daily_number(&p,serial,'|')&&*serial&&
		hro_daily_number(&p,npc,'|')&&*npc&&
		hro_daily_number(&p,kind,0)&&*kind>=1&&*kind<=2;
}
/* New per-row metadata is transported via existing L/T packets.
 * It remains separate from the shared YAML preview and is fail-closed. */
static const HroEqRowPreview* hro_eq_find_preview(const HroEqView* v,uint32_t ordinal) {
	if(v->rows_ready)
		for(uint32_t i=0;i<v->preview_count;++i)
			if(v->previews[i].ordinal==ordinal)return &v->previews[i];
	return NULL;
}
static const HroEqLine* hro_eq_preview_lines(const HroEqView* v,uint32_t ordinal,uint32_t* count) {
	*count=0;
	const HroEqRowPreview* row=hro_eq_find_preview(v,ordinal);
	if(row){*count=row->count;return row->lines;}
	if(v->inline_ready){*count=v->line_count;return v->lines;}
	return NULL;
}
static void hro_eq_clear_previews(HroEqProtocol* state) {
	state->work.rows_ready=0;state->work.grouped=0;state->work.preview_count=0;state->row_phase=0;
}
static int hro_eq_row_record(HroEqProtocol* state,char type,uint32_t item,const char* text) {
	HroEqView* v=&state->work;
	if(type=='L'&&!item&&(!strcmp(text,"@HROEQ3:BEGIN")||!strcmp(text,"@HROEQ4:BEGIN"))) {
		v->grouped=!strcmp(text,"@HROEQ4:BEGIN");
		state->row_phase=(!state->row_phase&&!state->preview_phase&&!v->line_count&&!state->building)?1:-1;
		v->rows_ready=0;v->inline_ready=0;v->preview_count=0;return 1;
	}
	if(!state->row_phase) return 0;
	if(state->row_phase<0)return 1;
	if(type=='L'&&!item&&!strncmp(text,v->grouped?"@HROEQ4:ROW:":"@HROEQ3:ROW:",12)) {
		const char* p=text+12;uint32_t ordinal,gear=0;
		if(state->row_phase!=1||v->preview_count>=HRO_EQ_PREVIEW_ROWS||
			!hro_daily_number(&p,&ordinal,v->grouped?':':0)||!ordinal||ordinal>HRO_EQ_MAX_ROWS||
			(v->grouped&&(!hro_daily_number(&p,&gear,0)||!gear)))goto invalid;
		for(uint32_t i=0;i<v->preview_count;++i)if(v->previews[i].ordinal==ordinal)goto invalid;
		HroEqRowPreview* row=&v->previews[v->preview_count++];
		row->ordinal=ordinal;row->gear=gear;row->count=0;state->row_phase=2;return 1;
	}
	if(type=='L'&&!item&&!strcmp(text,v->grouped?"@HROEQ4:ENDROW":"@HROEQ3:ENDROW")) {
		if(state->row_phase!=2||!v->previews[v->preview_count-1].count)goto invalid;
		if(v->grouped&&(!v->previews[v->preview_count-1].lines[0].item||
			!v->previews[v->preview_count-1].lines[0].text[0]))goto invalid;
		state->row_phase=1;return 1;
	}
	if(type=='L'&&!item&&!strcmp(text,v->grouped?"@HROEQ4:END":"@HROEQ3:END")) {
		if(state->row_phase!=1||!v->preview_count)goto invalid;
		v->rows_ready=1;state->row_phase=3;return 1;
	}
	if(state->row_phase!=2||(type=='L'&&!item&&!strncmp(text,"@HROEQ",6)))goto invalid;
	{
		HroEqRowPreview* row=&v->previews[v->preview_count-1];
		if(type=='L') {
			if(row->count>=HRO_EQ_MAX_LINES)goto invalid;
			HroEqLine* l=&row->lines[row->count++];
			l->item=item;strcpy(l->text,text);
		}else {
			if(!row->count||item)goto invalid;
			HroEqLine* l=&row->lines[row->count-1];
			size_t a=strlen(l->text),b=strlen(text);
			if(a+b>=sizeof(l->text))goto invalid;
			memcpy(l->text+a,text,b+1);
		}
	}
	return 1;
invalid:
	state->row_phase=-1;v->rows_ready=0;return 1;
}
/* Optional catalogue records are isolated from action rows/preview lines.
 * Missing, malformed, duplicate or incomplete data hides only the catalogue,
 * never changes an ordinal or permits an additional action. */
static void hro_eq_catalog_invalid(HroEqProtocol* state) {
	state->catalog_valid=0;state->work.catalog_ready=0;
	state->work.catalog_auto=0;state->work.catalog_count=0;state->work.catalog_query=0;
	memset(&state->detail,0,sizeof(state->detail));
}
static void hro_eq_catalog_begin(HroEqProtocol* state,const char* p) {
	uint32_t n,auto_open;
	hro_eq_catalog_invalid(state);
	if(state->building||!hro_daily_number(&p,&n,'|')||!n||n>HRO_EQ_CATALOG_MAX||
		!hro_daily_number(&p,&auto_open,0)||auto_open>1)return;
	state->catalog_expected=n;state->catalog_valid=1;state->work.catalog_auto=(int)auto_open;
}
static void hro_eq_catalog_record(HroEqProtocol* state,const char* p) {
	HroEqView* v=&state->work;
	uint32_t item,status;
	if(!state->catalog_valid)return;
	if(state->building||v->catalog_count>=state->catalog_expected||
		!hro_daily_number(&p,&item,'|')||!item||!hro_daily_number(&p,&status,'|')||status>2)
		goto invalid;
	for(uint32_t i=0;i<v->catalog_count;++i)if(v->catalog[i].item==item)goto invalid;
	const char* sep=strchr(p,'|');
	if(!sep||sep-p>=2*HRO_EQ_CATALOG_NAME)goto invalid;
	char hex[2*HRO_EQ_CATALOG_NAME];
	memcpy(hex,p,(size_t)(sep-p));hex[sep-p]=0;
	HroEqCatalogItem* entry=&v->catalog[v->catalog_count];
	if(!hro_eq_decode(hex,entry->name,sizeof(entry->name))||!entry->name[0]||
		!hro_eq_decode(sep+1,entry->reason,sizeof(entry->reason))||!entry->reason[0])goto invalid;
	entry->item=item;entry->status=status;++v->catalog_count;
	if(v->catalog_count==state->catalog_expected)v->catalog_ready=1;
	return;
invalid:
	hro_eq_catalog_invalid(state);
}
static int hro_eq_detail_request(HroEqProtocol* state,uint32_t item,uint32_t page,uint32_t request,
	unsigned char out[HRO_EQ_DETAIL_REQUEST_SIZE]) {
	const HroEqView* v=&state->work;
	if(!state->valid||!state->published||!v->catalog_query||!v->catalog_ready||!request||page>4096||
		(v->type!=HRO_EQ_MENU&&v->type!=HRO_EQ_CLOSE))return 0;
	uint32_t i;
	for(i=0;i<v->catalog_count;++i)if(v->catalog[i].item==item)break;
	if(i==v->catalog_count)return 0;
	HroEqCatalogDetail* d=&state->detail;
	memset(d,0,sizeof(*d));d->request=request;d->step=v->step;d->item=item;d->page=page;d->pending=1;
	out[0]=(unsigned char)HRO_EQ_DETAIL_OPCODE;out[1]=(unsigned char)(HRO_EQ_DETAIL_OPCODE>>8);
	const uint32_t fields[]={v->serial,v->step,item,page,request};
	for(i=0;i<5;++i)for(uint32_t j=0;j<4;++j)out[2+i*4+j]=(unsigned char)(fields[i]>>(j*8));
	return 1;
}
/* Returns 3 only for a complete detail page, not an NPC action. Old,
 * malformed, truncated and out-of-order replies cannot change the menu. */
static int hro_eq_detail_record(HroEqProtocol* state,char kind,const char* p) {
	HroEqCatalogDetail* d=&state->detail;uint32_t request,step,item,page,pages,count,icon;
	if(!state->published||!d->pending)return 0;
	if(!hro_daily_number(&p,&request,kind=='Z'?0:'|')||request!=d->request)return 0;
	if(kind=='Q') {
		if(d->building||!hro_daily_number(&p,&step,'|')||step!=d->step||step!=state->work.step||
			!hro_daily_number(&p,&item,'|')||item!=d->item||
			!hro_daily_number(&p,&page,'|')||page!=d->page||
			!hro_daily_number(&p,&pages,'|')||!pages||page>=pages||pages>4097||
			!hro_daily_number(&p,&count,0)||!count||count>HRO_EQ_DETAIL_MAX)goto invalid;
		d->expected=count;d->pages=pages;d->count=0;d->building=1;return 0;
	}
	if(!d->building)goto invalid;
	if(kind=='Z') {
		if(d->count!=d->expected)goto invalid;
		d->pending=d->building=0;d->ready=1;return 3;
	}
	if(!hro_daily_number(&p,&icon,'|'))goto invalid;
	char text[HRO_EQ_LABEL];
	if(!hro_eq_decode(p,text,sizeof(text))||!text[0])goto invalid;
	if(kind=='D') {
		if(d->count>=d->expected)goto invalid;
		HroEqLine* l=&d->lines[d->count++];l->item=icon;strcpy(l->text,text);
	}else {
		if(!d->count||icon)goto invalid;
		HroEqLine* l=&d->lines[d->count-1];size_t a=strlen(l->text),b=strlen(text);
		if(a+b>=sizeof(l->text))goto invalid;
		memcpy(l->text+a,text,b+1);
	}
	return 0;
invalid:
	d->pending=d->building=d->ready=0;d->failed=1;return 3;
}

/* Optional S/V/W records do not participate in selection validation.
 * A V record binds a snapshot to an ordinal; complete W options must match
 * its declared mask. Never display partial/mismatched instance details. */
static int hro_eq_base_slots(const HroEqView* v,uint32_t item) {
	for(uint32_t i=0;i<v->base_count;++i)
		if(v->base[i].item==item) return v->base[i].slots<=HRO_EQ_CARD_SLOTS?(int)v->base[i].slots:-1;
	return -1;
}
static const HroEqInstance* hro_eq_instance(const HroEqView* v,uint32_t ordinal,uint32_t item) {
	if(v->type!=HRO_EQ_MENU||!ordinal||ordinal>v->count)return NULL;
	const HroEqInstance* d=&v->instances[ordinal-1];
	return d->received==1&&d->item==item&&d->mask==d->seen?d:NULL;
}
static void hro_eq_base_record(HroEqProtocol* state,const char* p) {
	uint32_t item,slots;
	HroEqView* v=&state->work;
	if(state->building||!hro_daily_number(&p,&item,'|')||!item||
		!hro_daily_number(&p,&slots,0)||slots>HRO_EQ_CARD_SLOTS)return;
	for(uint32_t i=0;i<v->base_count;++i) {
		if(v->base[i].item!=item)continue;
		if(v->base[i].slots!=slots)v->base[i].slots=HRO_EQ_CARD_SLOTS+1;
		return;
	}
	if(v->base_count<HRO_EQ_BASE_MAX) {
		HroEqBaseInfo* d=&v->base[v->base_count++];
		d->item=item;d->slots=slots;
	}
}
static void hro_eq_instance_record(HroEqProtocol* state,const char* p) {
	uint32_t row;
	if(state->building||!hro_daily_number(&p,&row,'|')||!row||row>HRO_EQ_MAX_ROWS)return;
	HroEqInstance* d=&state->work.instances[row-1];
	if(d->received)goto invalid;
	if(!hro_daily_number(&p,&d->item,'|')||!d->item||
		!hro_daily_number(&p,&d->slots,'|')||d->slots>HRO_EQ_CARD_SLOTS||
		!hro_daily_number(&p,&d->refine,'|')||d->refine>255||
		!hro_daily_number(&p,&d->grade,'|')||d->grade>4||
		!hro_daily_number(&p,&d->special,'|')||d->special>1)goto invalid;
	for(uint32_t i=0;i<HRO_EQ_CARD_SLOTS;++i)
		if(!hro_daily_number(&p,&d->cards[i],'|')||(d->special&&d->cards[i]))goto invalid;
	if(!hro_daily_number(&p,&d->mask,0)||d->mask>=(1u<<HRO_EQ_OPTION_SLOTS))goto invalid;
	d->received=1;return;
invalid:
	d->received=-1;
}
static void hro_eq_option_record(HroEqProtocol* state,const char* p) {
	uint32_t row,slot;
	if(state->building||!hro_daily_number(&p,&row,'|')||!row||row>HRO_EQ_MAX_ROWS)return;
	HroEqInstance* d=&state->work.instances[row-1];
	if(d->received!=1||!hro_daily_number(&p,&slot,'|')||slot>=HRO_EQ_OPTION_SLOTS||
		!(d->mask&(1u<<slot))||(d->seen&(1u<<slot))||
		!hro_eq_decode(p,d->options[slot],sizeof(d->options[slot]))||!d->options[slot][0]) {
		d->received=-1;return;
	}
	d->seen|=1u<<slot;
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
		if(!hro_eq_begin_fields(p,&serial,&npc,&kind)) return 0;
		if(state->valid&&serial==v->serial&&npc==v->npc) return 0;
		memset(state,0,sizeof(*state));
		v->serial=serial;v->npc=npc;v->kind=kind;state->valid=1;
		return 2;
	}
	if(!state->valid) return 0;
	if(record[0]=='X'||record[0]=='K') {
		if(!hro_daily_number(&p,&serial,0)||serial!=v->serial) return 0;
		if(record[0]=='X') {state->valid=0;state->published=0;memset(&state->detail,0,sizeof(state->detail));return 2;}
		v->line_count=0;v->inline_ready=0;state->preview_phase=0;hro_eq_clear_previews(state);
		memset(v->instances,0,sizeof(v->instances));return 0;
	}
	if(!hro_daily_number(&p,&serial,'|')||serial!=v->serial) return 0;
	switch(record[0]) {
	case 'S': hro_eq_base_record(state,p);return 0;
	case 'V': hro_eq_instance_record(state,p);return 0;
	case 'W': hro_eq_option_record(state,p);return 0;
	case 'G': hro_eq_catalog_begin(state,p);return 0;
	case 'C': hro_eq_catalog_record(state,p);return 0;
	case 'F':
		if(!state->building&&v->catalog_ready&&!strcmp(p,"1"))v->catalog_query=1;
		return 0;
	case 'Q': case 'D': case 'U': case 'Z':
		return hro_eq_detail_record(state,record[0],p);
	case 'L': case 'T': {
		if(!hro_daily_number(&p,&item,'|')) {if(state->row_phase){state->row_phase=-1;v->rows_ready=0;}return 0;}
		char text[HRO_EQ_LABEL];
		if(!hro_eq_decode(p,text,sizeof(text))) {
			if(state->preview_phase) {state->preview_phase=-1;v->inline_ready=0;}
			if(state->row_phase) {state->row_phase=-1;v->rows_ready=0;}
			return 0;
		}
		if(hro_eq_row_record(state,record[0],item,text))return 0;
		/* Reuse the current server's L/T transport; these exact, iconless
		 * sentinels are consumed as metadata only in YAML Lapine views.
		 * The representative item's current options are intentionally
		 * skipped: the possible device results are shared by all targets. */
		if(v->kind==2&&record[0]=='L'&&!item) {
			if(!strcmp(text,"@HROEQ2:BEGIN")) {
				state->preview_phase=(!state->building&&!v->line_count&&!state->preview_phase)?1:-1;
				v->inline_ready=0;return 0;
			}
			if(!strcmp(text,"@HROEQ2:RANGES")) {
				state->preview_phase=state->preview_phase==1?2:-1;
				v->inline_ready=0;return 0;
			}
			if(!strcmp(text,"@HROEQ2:END")) {
				v->inline_ready=(state->preview_phase==1||state->preview_phase==3)&&v->line_count>0;
				state->preview_phase=v->inline_ready?4:-1;return 0;
			}
			if(state->preview_phase==2&&!strncmp(text,"Configured random option slots: ",32))
				state->preview_phase=3;
		}
		if(state->preview_phase==2||state->preview_phase==-1) return 0;
		if(state->preview_phase==4) {state->preview_phase=-1;v->inline_ready=0;return 0;}
		if(record[0]=='L') {
			if(v->line_count>=HRO_EQ_MAX_LINES) {
				if(state->preview_phase){state->preview_phase=-1;v->inline_ready=0;}
				return 0;
			}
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
		if(state->catalog_valid&&!v->catalog_ready) hro_eq_catalog_invalid(state);
		memset(&state->detail,0,sizeof(state->detail));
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
	memset(&state->detail,0,sizeof(state->detail));
	if(state->work.type==HRO_EQ_MENU) {
		memset(state->icons,0,sizeof(state->icons));
		memset(state->work.instances,0,sizeof(state->work.instances));
		state->work.line_count=0;
		state->work.inline_ready=0;
		state->preview_phase=0;
		hro_eq_clear_previews(state);
	}
}
/* Codes and offsets are the standard unshuffled 20250604 NPC responses.
 * Only an action actually published by the server can produce a packet. */
static size_t hro_eq_reply(const HroEqView* v,uint32_t choice,unsigned char out[HRO_RO_NPC_MENU_REPLY_SIZE]) {
	uint16_t tag;
	if(!v->serial||!v->npc||!v->step) return 0;
	switch(v->type) {
	case HRO_EQ_MENU: if(!choice||(choice!=255&&choice>v->count)) return 0;tag=HRO_RO_NPC_SELECT;break;
	case HRO_EQ_NEXT: if(choice) return 0;tag=HRO_RO_NPC_NEXT;break;
	case HRO_EQ_CLOSE: if(choice) return 0;tag=HRO_RO_NPC_CLOSE;break;
	default:return 0;
	}
	out[0]=(unsigned char)tag;out[1]=(unsigned char)(tag>>8);
	for(int i=0;i<4;++i) out[2+i]=(unsigned char)(v->npc>>(8*i));
	if(v->type==HRO_EQ_MENU){out[6]=(unsigned char)choice;return HRO_RO_NPC_MENU_REPLY_SIZE;}
	return HRO_RO_NPC_CONTROL_REPLY_SIZE;
}
typedef void (*HroEqRecordFn)(void*,const char*);
static void hro_eq_wire_feed(HroEqWire* wire,const unsigned char* data,size_t len,HroEqRecordFn fn,void* context) {
	for(size_t i=0;i<len;++i) {
		if(!wire->used&&data[i]!=HRO_RO_PACKET_LO(HRO_RO_PLAYER_CHAT)) continue;
		wire->bytes[wire->used++]=data[i];
		while(wire->used) {
			const unsigned char* b=wire->bytes;size_t n=wire->used;
			unsigned int length=n>=4?b[2]|((unsigned)b[3]<<8):0;
			int valid=b[0]==HRO_RO_PACKET_LO(HRO_RO_PLAYER_CHAT)&&(n<2||b[1]==HRO_RO_PACKET_HI(HRO_RO_PLAYER_CHAT))&&
				(n < HRO_RO_PLAYER_CHAT_TEXT_OFFSET||(length>=HRO_RO_PLAYER_CHAT_TEXT_OFFSET + HRO_EQ_MARKER_LEN+3&&length<=HRO_EQ_MAX_PACKET));
			if(valid&&n > HRO_RO_PLAYER_CHAT_TEXT_OFFSET) {
				size_t compare=n - HRO_RO_PLAYER_CHAT_TEXT_OFFSET<HRO_EQ_MARKER_LEN?n - HRO_RO_PLAYER_CHAT_TEXT_OFFSET:HRO_EQ_MARKER_LEN;
				valid=!memcmp(b + HRO_RO_PLAYER_CHAT_TEXT_OFFSET,HRO_EQ_MARKER,compare);
			}
			if(valid&&n >= HRO_RO_PLAYER_CHAT_TEXT_OFFSET&&n==length) {
				if(b[n-1]==0&&b[n-2]==';'&&!memchr(b + HRO_RO_PLAYER_CHAT_TEXT_OFFSET,0,n - HRO_RO_PLAYER_CHAT_TEXT_OFFSET - 1)) {
					char record[HRO_EQ_MAX_PACKET];size_t size=n - HRO_RO_PLAYER_CHAT_TEXT_OFFSET-HRO_EQ_MARKER_LEN-2;
					memcpy(record,b+HRO_RO_PLAYER_CHAT_TEXT_OFFSET + HRO_EQ_MARKER_LEN,size);record[size]=0;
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
