#ifndef HRO_EQUIPMENT_FILTER_H
#define HRO_EQUIPMENT_FILTER_H
#include "hro_equipment_protocol.h"

/* Retain a possible private packet until its exact signature and terminator
 * can be checked. Ordinary bytes (including a rejected prefix) remain ordered.
 * The caller drains pending data before reading more from the socket. */
typedef struct HroEqFilter {
	unsigned char candidate[HRO_EQ_MAX_PACKET];
	unsigned char ready[HRO_EQ_MAX_PACKET+1];
	size_t used, ready_count;
} HroEqFilter;

static size_t hro_eq_filter_drain(HroEqFilter* f, unsigned char* out,size_t cap) {
	size_t n=f->ready_count<cap?f->ready_count:cap;
	memcpy(out,f->ready,n);
	f->ready_count-=n;
	memmove(f->ready,f->ready+n,f->ready_count);
	return n;
}
static void hro_eq_filter_finish(HroEqFilter* f) {
	memcpy(f->ready+f->ready_count,f->candidate,f->used);
	f->ready_count+=f->used;f->used=0;
}
static void hro_eq_filter_byte(HroEqFilter* f,unsigned char byte,HroEqRecordFn fn,void* context) {
	f->candidate[f->used++]=byte;
	while(f->used) {
		const unsigned char* b=f->candidate;
		size_t n=f->used;
		unsigned length=n>=4?b[2]|((unsigned)b[3]<<8):0;
		int valid=b[0]==0x8e&&(n<2||b[1]==0)&&
			(n<4||(length>=4+HRO_EQ_MARKER_LEN+3&&length<=HRO_EQ_MAX_PACKET));
		if(valid&&n>4) {
			size_t compare=n-4<HRO_EQ_MARKER_LEN?n-4:HRO_EQ_MARKER_LEN;
			valid=!memcmp(b+4,HRO_EQ_MARKER,compare);
		}
		if(valid&&n>=4&&n==length) {
			if(!b[n-1]&&b[n-2]==';'&&!memchr(b+4,0,n-5)) {
				char record[HRO_EQ_MAX_PACKET];
				size_t size=n-4-HRO_EQ_MARKER_LEN-2;
				memcpy(record,b+4+HRO_EQ_MARKER_LEN,size);
				record[size]=0;f->used=0;
				fn(context,record);return;
			}
			valid=0;
		}
		if(valid&&n<HRO_EQ_MAX_PACKET)return;
		f->ready[f->ready_count++]=b[0];
		memmove(f->candidate,f->candidate+1,--f->used);
	}
}
static size_t hro_eq_filter_inplace(HroEqFilter* f,unsigned char* data,size_t n,size_t cap,
	HroEqRecordFn fn,void* context) {
	size_t written=0;
	for(size_t i=0;i<n;++i) {
		unsigned char byte=data[i];
		// Fast path: no candidate prefix and no earlier queued ordinary bytes.
		if(!f->used&&!f->ready_count&&byte!=0x8e) {
			data[written++]=byte;continue;
		}
		hro_eq_filter_byte(f,byte,fn,context);
		written+=hro_eq_filter_drain(f,data+written,i+1-written);
	}
	written+=hro_eq_filter_drain(f,data+written,cap-written);
	return written;
}
#endif
