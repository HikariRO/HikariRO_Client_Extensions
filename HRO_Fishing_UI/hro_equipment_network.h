#ifndef HRO_EQUIPMENT_NETWORK_H
#define HRO_EQUIPMENT_NETWORK_H
#include "hro_equipment_protocol.h"

static SRWLOCK equip_lock_=SRWLOCK_INIT;
static HroEqProtocol equip_protocol_;
static HroEqWire equip_wire_;
static HroEqView equip_current_;
static SOCKET equip_wire_socket_=INVALID_SOCKET,equip_socket_=INVALID_SOCKET;
static SOCKET equip_ack_socket_=INVALID_SOCKET,equip_cap_socket_=INVALID_SOCKET;
static uint32_t equip_ack_nonce_,equip_last_nonce_;
static char equip_ack_name_[24];
static int equip_discard_,equip_visible_,equip_pending_,equip_failed_;
static DWORD equip_action_started_,equip_pending_started_;
static unsigned long equip_generation_;

static void equip_record(void* context,const char* record) {
	SOCKET socket=*(SOCKET*)context;
	uint32_t nonce;char name[24];
	if(hro_eq_hello(record,&nonce,name,sizeof(name))) {
		if(socket==equip_ack_socket_&&nonce==equip_last_nonce_) return;
		equip_ack_socket_=socket;equip_ack_nonce_=nonce;equip_last_nonce_=nonce;
		equip_cap_socket_=INVALID_SOCKET;equip_visible_=equip_pending_=equip_failed_=0;
		memset(&equip_protocol_,0,sizeof(equip_protocol_));++equip_generation_;
		memcpy(equip_ack_name_,name,strlen(name)+1);
		return;
	}
	if(socket!=equip_cap_socket_) return;
	int event=hro_eq_record(&equip_protocol_,record);
	if(event==2) {
		equip_visible_=equip_pending_=equip_failed_=0;
		equip_socket_=socket;
		++equip_generation_;
	}else if(event==1) {
		equip_current_=equip_protocol_.work;
		equip_socket_=socket;equip_visible_=1;equip_pending_=equip_failed_=0;
		equip_action_started_=GetTickCount();++equip_generation_;
	}
}

static void equip_invalidate_locked(void) {
	equip_visible_=equip_pending_=equip_failed_=0;
	equip_protocol_.valid=0;++equip_generation_;
}

/* A classic NPC dialog or server-forced close invalidates a previous visual
 * action. This observer never modifies the game packet. */
static void equip_native_dialog(SOCKET socket,const unsigned char* b,int length) {
	if(!equip_visible_||socket!=equip_socket_)return;
	for(int i=0;i+6<=length;++i) {
		const unsigned char* p=b+i;unsigned tag=p[0]|((unsigned)p[1]<<8);
		if(tag==0xb6||tag==0x08d6) {
			uint32_t npc=(uint32_t)p[2]|((uint32_t)p[3]<<8)|((uint32_t)p[4]<<16)|((uint32_t)p[5]<<24);
			if(npc==equip_current_.npc){equip_invalidate_locked();return;}
		}
		if((tag==0xb4||tag==0xb7)&&i+9<=length) {
			unsigned n=p[2]|((unsigned)p[3]<<8);
			if(n>=9&&n<=2056&&n<=(unsigned)(length-i)&&p[n-1]==0&&!memchr(p+8,0,n-9)) {
				equip_invalidate_locked();return;
			}
		}
	}
}
static void equip_observe_send(SOCKET socket,const char* data,int length) {
	if(length!=6&&length!=7)return;
	const unsigned char* p=(const unsigned char*)data;
	unsigned tag=p[0]|((unsigned)p[1]<<8);
	if(!((length==7&&tag==0xb8)||(length==6&&(tag==0xb9||tag==0x146))))return;
	AcquireSRWLockExclusive(&equip_lock_);
	if(equip_visible_&&socket==equip_socket_)equip_invalidate_locked();
	ReleaseSRWLockExclusive(&equip_lock_);
}

static int equip_receive(SOCKET socket,char* buffer,int length) {
	AcquireSRWLockExclusive(&equip_lock_);
	equip_native_dialog(socket,(const unsigned char*)buffer,length);
	if(equip_wire_socket_!=socket) {
		equip_wire_socket_=socket;equip_wire_.used=0;equip_discard_=0;
	}
	hro_eq_wire_feed(&equip_wire_,(const unsigned char*)buffer,(size_t)length,equip_record,&socket);
	if(equip_discard_>0) {
		int discard=length<equip_discard_?length:equip_discard_;
		MoveMemory(buffer,buffer+discard,length-discard);
		equip_discard_-=discard;length-=discard;
	}
	/* Remove only identified private 0x008e frames. If the marker itself is
	 * fragmented, preserve the original bytes instead of guessing at boundaries. */
	for(int offset=0;offset+4+HRO_EQ_MARKER_LEN<=length;) {
		const unsigned char* b=(const unsigned char*)buffer+offset;
		int packet=b[2]|((int)b[3]<<8),present=length-offset;
		if(b[0]!=0x8e||b[1]!=0||packet<4+HRO_EQ_MARKER_LEN+3||
			packet>HRO_EQ_MAX_PACKET||memcmp(b+4,HRO_EQ_MARKER,HRO_EQ_MARKER_LEN)) {
			++offset;continue;
		}
		if(present>=packet) {
			if(b[packet-1]||b[packet-2]!=';'||memchr(b+4,0,packet-5)) {++offset;continue;}
			MoveMemory(buffer+offset,buffer+offset+packet,length-offset-packet);
			length-=packet;
		}else {
			equip_discard_=packet-present;length=offset;
		}
	}
	ReleaseSRWLockExclusive(&equip_lock_);
	return length;
}

static void equip_disconnected(SOCKET socket) {
	AcquireSRWLockExclusive(&equip_lock_);
	if(socket==equip_wire_socket_) {
		equip_wire_socket_=INVALID_SOCKET;equip_wire_.used=0;equip_discard_=0;
	}
	if(socket==equip_ack_socket_) {equip_ack_socket_=INVALID_SOCKET;equip_ack_nonce_=equip_last_nonce_=0;}
	if(socket==equip_cap_socket_) equip_cap_socket_=INVALID_SOCKET;
	if(socket==equip_socket_) {
		equip_socket_=INVALID_SOCKET;equip_visible_=equip_pending_=equip_failed_=0;
		memset(&equip_protocol_,0,sizeof(equip_protocol_));++equip_generation_;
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

/* Probe acknowledgement runs on the HUD thread, not inside the recv hook.
 * It carries only the server-supplied capability nonce, not a game action. */
static void equip_acknowledge(void) {
	AcquireSRWLockExclusive(&equip_lock_);
	if(equip_ack_nonce_&&equip_ack_socket_!=INVALID_SOCKET) {
		unsigned char packet[96];size_t n=hro_eq_ack(equip_ack_nonce_,equip_ack_name_,packet,sizeof(packet));
		SOCKET socket=equip_ack_socket_;
		equip_ack_nonce_=0;
		if(n&&equip_send(socket,packet,n)) equip_cap_socket_=socket;
	}
	ReleaseSRWLockExclusive(&equip_lock_);
}

static void equip_submit(uint32_t serial,uint32_t step,uint32_t choice) {
	AcquireSRWLockExclusive(&equip_lock_);
	if(!equip_visible_||equip_pending_||equip_failed_||equip_socket_==INVALID_SOCKET||
		equip_socket_!=equip_cap_socket_||serial!=equip_current_.serial||step!=equip_current_.step||
		(equip_current_.type!=HRO_EQ_CLOSE&&GetTickCount()-equip_action_started_>=45000u)) {
		ReleaseSRWLockExclusive(&equip_lock_);return;
	}
	unsigned char packet[7];size_t n=hro_eq_reply(&equip_current_,choice,packet);
	if(!n) {ReleaseSRWLockExclusive(&equip_lock_);return;}
	equip_pending_=1;equip_pending_started_=GetTickCount();
	if(equip_send(equip_socket_,packet,n)) {
		hro_eq_after_reply(&equip_protocol_);
		if(equip_current_.type==HRO_EQ_CLOSE||choice==255) {
			equip_visible_=equip_pending_=0;equip_protocol_.valid=0;
		}
	}else {
		equip_pending_=0;equip_failed_=1;
	}
	++equip_generation_;
	ReleaseSRWLockExclusive(&equip_lock_);
}

static int equip_snapshot(HroEqView* view,unsigned long* generation,int* pending,int* failed) {
	AcquireSRWLockExclusive(&equip_lock_);
	DWORD now=GetTickCount();
	if(equip_pending_&&now-equip_pending_started_>=8000u) {
		equip_pending_=0;equip_failed_=1;++equip_generation_;
	}
	if(equip_visible_&&!equip_failed_&&equip_current_.type!=HRO_EQ_CLOSE&&now-equip_action_started_>=45000u) {
		equip_failed_=1;++equip_generation_;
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
