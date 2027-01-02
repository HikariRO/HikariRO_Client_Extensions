#ifndef HRO_EQUIPMENT_NETWORK_H
#define HRO_EQUIPMENT_NETWORK_H
#include "hro_equipment_filter.h"

static SRWLOCK equip_lock_=SRWLOCK_INIT;
static HroEqProtocol equip_protocol_;
typedef struct EquipStream { SOCKET socket; int used; HroEqFilter filter; } EquipStream;
static EquipStream equip_streams_[16];
static HroEqView equip_current_;
static SOCKET equip_socket_=INVALID_SOCKET;
static SOCKET equip_cap_socket_=INVALID_SOCKET;
static int equip_visible_,equip_pending_,equip_failed_;
static DWORD equip_pending_started_;
static unsigned long equip_generation_,equip_detail_generation_;
static uint32_t equip_detail_request_id_;
static DWORD equip_detail_started_,equip_detail_last_sent_;

static void equip_record(void* context,const char* record) {
	SOCKET socket=*(SOCKET*)context;
	/* No login handshake or synthetic chat command. A valid B record is
	 * sent only when the server has enabled the renderer for this player.
	 * Legacy H probes are ignored, including on an older test emulator. */
	const int begin=record[0]=='B'&&record[1]=='|';
	if(!begin&&socket!=equip_cap_socket_) return;
	if(begin&&socket!=equip_cap_socket_) {
		/* Do not switch sockets for a malformed or duplicate begin record. */
		uint32_t serial,npc,kind;
		const char* p=record+2;
		if(!hro_eq_begin_fields(p,&serial,&npc,&kind)) return;
		memset(&equip_protocol_,0,sizeof(equip_protocol_));
	}
	int event=hro_eq_record(&equip_protocol_,record);
	if(event==2) {
		if(begin) equip_cap_socket_=socket;
		equip_visible_=equip_pending_=equip_failed_=0;
		equip_socket_=socket;
		++equip_generation_;++equip_detail_generation_;
	}else if(event==1) {
		equip_current_=equip_protocol_.work;
		equip_socket_=socket;equip_visible_=1;equip_pending_=equip_failed_=0;
		++equip_generation_;++equip_detail_generation_;
	}else if(event==3) {
		++equip_detail_generation_;
	}
}

static void equip_invalidate_locked(void) {
	equip_visible_=equip_pending_=equip_failed_=0;
	equip_protocol_.valid=0;++equip_generation_;
	memset(&equip_protocol_.detail,0,sizeof(equip_protocol_.detail));++equip_detail_generation_;
}

/* A classic NPC dialog or server-forced close invalidates a previous visual
 * action. This observer never modifies the game packet. */
static void equip_native_dialog(SOCKET socket,const unsigned char* b,int length) {
	if(!equip_visible_||socket!=equip_socket_)return;
	for(int i=0;i+6<=length;++i) {
		const unsigned char* p=b+i;unsigned tag=p[0]|((unsigned)p[1]<<8);
		if(tag==HRO_RO_NPC_CLOSE_DIALOG||tag==HRO_RO_NPC_CLOSE_DIALOG_ALT) {
			uint32_t npc=(uint32_t)p[2]|((uint32_t)p[3]<<8)|((uint32_t)p[4]<<16)|((uint32_t)p[5]<<24);
			if(npc==equip_current_.npc){equip_invalidate_locked();return;}
		}
		if((tag==HRO_RO_NPC_DIALOG||tag==HRO_RO_NPC_MENU)&&i+9<=length) {
			unsigned n=p[2]|((unsigned)p[3]<<8);
			if(n>=9&&n<=2056&&n<=(unsigned)(length-i)&&p[n-1]==0&&!memchr(p+8,0,n-9)) {
				equip_invalidate_locked();return;
			}
		}
	}
}
static void equip_observe_send(SOCKET socket,const char* data,int length) {
	if(length!=HRO_RO_NPC_CONTROL_REPLY_SIZE&&length!=HRO_RO_NPC_MENU_REPLY_SIZE)return;
	const unsigned char* p=(const unsigned char*)data;
	unsigned tag=p[0]|((unsigned)p[1]<<8);
	if(!((length==HRO_RO_NPC_MENU_REPLY_SIZE&&tag==HRO_RO_NPC_SELECT)||(length==HRO_RO_NPC_CONTROL_REPLY_SIZE&&(tag==HRO_RO_NPC_NEXT||tag==HRO_RO_NPC_CLOSE))))return;
	AcquireSRWLockExclusive(&equip_lock_);
	if(equip_visible_&&socket==equip_socket_)equip_invalidate_locked();
	ReleaseSRWLockExclusive(&equip_lock_);
}

static EquipStream* equip_stream_locked(SOCKET socket,int create) {
	EquipStream* free_slot=NULL;
	for(size_t i=0;i<sizeof(equip_streams_)/sizeof(equip_streams_[0]);++i) {
		EquipStream* slot=&equip_streams_[i];
		if(slot->used&&slot->socket==socket)return slot;
		if(!slot->used&&!free_slot) free_slot=slot;
	}
	if(create&&free_slot) {
		memset(free_slot,0,sizeof(*free_slot));
		free_slot->used=1;free_slot->socket=socket;
		return free_slot;
	}
	return NULL;
}
static int equip_drain(SOCKET socket,char* buffer,int capacity,int finish) {
	if(capacity<=0)return 0;
	AcquireSRWLockExclusive(&equip_lock_);
	EquipStream* slot=equip_stream_locked(socket,0);
	size_t n=0;
	if(slot) {
		if(finish)hro_eq_filter_finish(&slot->filter);
		n=hro_eq_filter_drain(&slot->filter,(unsigned char*)buffer,(size_t)capacity);
	}
	ReleaseSRWLockExclusive(&equip_lock_);
	return (int)n;
}
static int equip_receive(SOCKET socket,char* buffer,int length,int capacity) {
	AcquireSRWLockExclusive(&equip_lock_);
	equip_native_dialog(socket,(const unsigned char*)buffer,length);
	EquipStream* slot=equip_stream_locked(socket,1);
	if(slot)length=(int)hro_eq_filter_inplace(&slot->filter,(unsigned char*)buffer,
		(size_t)length,(size_t)capacity,equip_record,&socket);
	ReleaseSRWLockExclusive(&equip_lock_);
	return length;
}

static void equip_disconnected(SOCKET socket) {
	AcquireSRWLockExclusive(&equip_lock_);
	EquipStream* slot=equip_stream_locked(socket,0);
	if(slot)memset(slot,0,sizeof(*slot));
	if(socket==equip_cap_socket_) equip_cap_socket_=INVALID_SOCKET;
	if(socket==equip_socket_) {
		equip_socket_=INVALID_SOCKET;equip_visible_=equip_pending_=equip_failed_=0;
		memset(&equip_protocol_,0,sizeof(equip_protocol_));++equip_generation_;++equip_detail_generation_;
	}
	ReleaseSRWLockExclusive(&equip_lock_);
}

/* Serialize against the existing native send hook. Never replay a packet or
 * retry an action after a failed/partial submission. Complete only a short
 * write's unsent bytes; a partial failed frame requires reconnecting. */
static int equip_send(SOCKET socket,const unsigned char* packet,size_t length) {
	if(!real_send||socket==INVALID_SOCKET||!length) return 0;
	size_t done=0;DWORD start=GetTickCount();
	AcquireSRWLockExclusive(&daily_send_lock_);
	while(done<length) {
		int n=real_send(socket,(const char*)packet+done,(int)(length-done),0);
		if(n>0) {done+=(size_t)n;continue;}
		if(n!=SOCKET_ERROR||WSAGetLastError()!=WSAEWOULDBLOCK||GetTickCount()-start>=150u) break;
		fd_set f;FD_ZERO(&f);FD_SET(socket,&f);
		struct timeval timeout={0,20000};
		if(select(0,NULL,&f,NULL,&timeout)==SOCKET_ERROR) break;
	}
	if(done&&done!=length) shutdown(socket,SD_SEND);
	ReleaseSRWLockExclusive(&daily_send_lock_);
	return done==length;
}

static void equip_submit(uint32_t serial,uint32_t step,uint32_t choice) {
	AcquireSRWLockExclusive(&equip_lock_);
	if(!equip_visible_||equip_pending_||equip_failed_||equip_socket_==INVALID_SOCKET||
		equip_socket_!=equip_cap_socket_||serial!=equip_current_.serial||step!=equip_current_.step) {
		ReleaseSRWLockExclusive(&equip_lock_);return;
	}
	unsigned char packet[HRO_RO_NPC_MENU_REPLY_SIZE];size_t n=hro_eq_reply(&equip_current_,choice,packet);
	if(!n) {ReleaseSRWLockExclusive(&equip_lock_);return;}
	equip_pending_=1;equip_pending_started_=GetTickCount();
	if(equip_send(equip_socket_,packet,n)) {
		hro_eq_after_reply(&equip_protocol_);++equip_detail_generation_;
		if(equip_current_.type==HRO_EQ_CLOSE||choice==255) {
			equip_visible_=equip_pending_=0;equip_protocol_.valid=0;
		}
	}else {
		equip_pending_=0;equip_failed_=1;
	}
	++equip_generation_;
	ReleaseSRWLockExclusive(&equip_lock_);
}

/* Read-only request. Do not set equip_pending_, alter application ordinals
 * or resend a failed application. Older servers never advertise F|1. */
static int equip_catalog_query(uint32_t serial,uint32_t step,uint32_t item,uint32_t page) {
	int sent=0;
	AcquireSRWLockExclusive(&equip_lock_);
	DWORD now=GetTickCount();
	if(equip_visible_&&!equip_pending_&&!equip_failed_&&equip_socket_!=INVALID_SOCKET&&
		equip_socket_==equip_cap_socket_&&serial==equip_current_.serial&&step==equip_current_.step&&
		(!equip_detail_last_sent_||now-equip_detail_last_sent_>=200u)) {
		unsigned char packet[HRO_EQ_DETAIL_REQUEST_SIZE];
		if(++equip_detail_request_id_==0)++equip_detail_request_id_;
		if(hro_eq_detail_request(&equip_protocol_,item,page,equip_detail_request_id_,packet)) {
			equip_detail_started_=equip_detail_last_sent_=now;
			sent=1;
			if(!equip_send(equip_socket_,packet,sizeof(packet))) {
				equip_protocol_.detail.pending=0;equip_protocol_.detail.failed=1;
			}
			++equip_detail_generation_;
		}
	}
	ReleaseSRWLockExclusive(&equip_lock_);return sent;
}
static int equip_catalog_detail_snapshot(HroEqCatalogDetail* detail,unsigned long* generation) {
	int changed=0;
	AcquireSRWLockExclusive(&equip_lock_);
	if(equip_protocol_.detail.pending&&GetTickCount()-equip_detail_started_>=5000u) {
		equip_protocol_.detail.pending=equip_protocol_.detail.building=0;
		equip_protocol_.detail.failed=1;++equip_detail_generation_;
	}
	if(*generation!=equip_detail_generation_) {
		*detail=equip_protocol_.detail;*generation=equip_detail_generation_;changed=1;
	}
	ReleaseSRWLockExclusive(&equip_lock_);return changed;
}

static int equip_snapshot(HroEqView* view,unsigned long* generation,int* pending,int* failed) {
	AcquireSRWLockExclusive(&equip_lock_);
	DWORD now=GetTickCount();
	if(equip_pending_&&now-equip_pending_started_>=8000u) {
		equip_pending_=0;equip_failed_=1;++equip_generation_;
	}
	if(*generation!=equip_generation_) {
		*view=equip_current_;*generation=equip_generation_;
	}
	*pending=equip_pending_;*failed=equip_failed_;
	int visible=equip_visible_;
	ReleaseSRWLockExclusive(&equip_lock_);
	return visible;
}
static void equip_hide_failed(void) {
	AcquireSRWLockExclusive(&equip_lock_);
	if(equip_failed_) {equip_visible_=0;equip_protocol_.valid=0;++equip_generation_;}
	ReleaseSRWLockExclusive(&equip_lock_);
}
#endif
