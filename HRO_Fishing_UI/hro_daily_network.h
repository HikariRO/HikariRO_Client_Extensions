#ifndef HRO_DAILY_NETWORK_H
#define HRO_DAILY_NETWORK_H
#include "hro_daily_protocol.h"

/* The network hook owns the staging catalogue. The HUD gets a locked copy of
 * a complete snapshot; HBITMAPs are only created/deleted on the HUD thread. */
static SRWLOCK daily_lock_ = SRWLOCK_INIT;
static SRWLOCK daily_send_lock_ = SRWLOCK_INIT;
static HWND daily_window_;
static HroDailyCatalog daily_staging_, daily_current_;
static HroDailyWire daily_wire_;
static SOCKET daily_wire_socket_ = INVALID_SOCKET, daily_socket_ = INVALID_SOCKET;
static SOCKET daily_staging_socket_ = INVALID_SOCKET;
static int daily_visible_, daily_pending_, daily_result_, daily_discard_;
static DWORD daily_offer_started_, daily_request_started_;
static unsigned long daily_generation_;
static int daily_staging_valid_;

static void daily_record(void* context, const char* record) {
	SOCKET socket = *(SOCKET*)context;
	uint32_t serial, claimed, can_claim, result;
	if (!record[0] || record[1] != '|') return;
	const char* payload = record + 2;
	if (record[0] == 'B') {
		daily_staging_valid_ = hro_daily_begin(&daily_staging_, payload);
		daily_staging_socket_ = socket;
		/* An already published serial may be observed again by receive hooks.
		 * It is not a new button request and must not reopen an explicitly
		 * closed window or reset the last claim result. */
		if (daily_staging_valid_ && socket == daily_socket_ &&
			daily_staging_.serial == daily_current_.serial) {
			daily_staging_valid_ = 0;
			return;
		}
		if (daily_staging_valid_) {
			/* Do not leave an old claim button enabled while a fresh catalogue
			 * is in flight. Open only when its final record is validated. */
			daily_current_.can_claim = 0;
		}
	} else if (record[0] == 'R' && daily_staging_valid_ && socket == daily_staging_socket_) {
		if (!hro_daily_reward(&daily_staging_, payload)) daily_staging_valid_ = 0;
	} else if (record[0] == 'M' && daily_staging_valid_ && socket == daily_staging_socket_) {
		if (!hro_daily_metadata(&daily_staging_, payload)) daily_staging_valid_ = 0;
	} else if (record[0] == 'E' && daily_staging_valid_ && socket == daily_staging_socket_) {
		if (hro_daily_complete(&daily_staging_, payload)) {
			daily_current_ = daily_staging_;
			daily_socket_ = socket;
			daily_visible_ = 1;
			daily_pending_ = daily_result_ = 0;
			daily_offer_started_ = GetTickCount();
			++daily_generation_;
		}
		daily_staging_valid_ = 0;
	} else if (record[0] == 'S' && socket == daily_socket_ &&
		hro_daily_number(&payload, &serial, '|') && serial == daily_current_.serial &&
		hro_daily_number(&payload, &claimed, '|') && hro_daily_number(&payload, &can_claim, '|') &&
		hro_daily_number(&payload, &result, 0) && result >= 1 && result <= 4 && can_claim <= 1) {
		daily_pending_ = 0;
		daily_current_.claimed = claimed < daily_current_.eligible ? claimed : daily_current_.eligible;
		daily_current_.can_claim = can_claim && daily_current_.claimed < daily_current_.eligible && result != 3;
		daily_result_ = (int)result; // Never reopen a closed window on a claim response.
	} else if (record[0] == 'X' && hro_daily_number(&payload, &serial, 0)) {
		if (socket == daily_staging_socket_ && serial == daily_staging_.serial)
			daily_staging_valid_ = 0;
		if (socket == daily_socket_ && serial == daily_current_.serial) {
			daily_visible_ = daily_pending_ = 0;
			daily_current_.can_claim = 0;
		}
	}
}

/* Strip only our private messages. On a recv boundary with too little of a
 * marker to identify it safely, leave the original bytes intact rather than
 * risk altering ordinary traffic; the rolling parser still sees the record. */
static int daily_receive(SOCKET socket, char* buffer, int length) {
	AcquireSRWLockExclusive(&daily_lock_);
	if (daily_wire_socket_ != socket) {
		/* These are map-server records; discard a tail when the socket changes. */
		daily_wire_socket_ = socket;
		daily_wire_.used = 0;
		daily_discard_ = 0;
	}
	hro_daily_wire_feed(&daily_wire_, (const unsigned char*)buffer, (size_t)length, daily_record, &socket);
	if (daily_discard_ > 0) {
		int discard = length < daily_discard_ ? length : daily_discard_;
		MoveMemory(buffer, buffer + discard, length - discard);
		daily_discard_ -= discard;
		length -= discard;
	}
	for (int offset = 0; offset + 8 <= length;) {
		const unsigned char* p = (const unsigned char*)buffer + offset;
		int packet_length = p[2] | ((int)p[3] << 8);
		int present = length - offset;
		int compared = present - HRO_RO_PLAYER_CHAT_TEXT_OFFSET < HRO_DAILY_MARKER_LEN ? present - HRO_RO_PLAYER_CHAT_TEXT_OFFSET : HRO_DAILY_MARKER_LEN;
		if (p[0] != HRO_RO_PACKET_LO(HRO_RO_PLAYER_CHAT) || p[1] != HRO_RO_PACKET_HI(HRO_RO_PLAYER_CHAT) || packet_length < HRO_RO_PLAYER_CHAT_TEXT_OFFSET + HRO_DAILY_MARKER_LEN + 3 ||
			packet_length > HRO_DAILY_PACKET_MAX || memcmp(p + HRO_RO_PLAYER_CHAT_TEXT_OFFSET, HRO_DAILY_MARKER, compared)) {
			++offset; continue;
		}
		if (present >= packet_length) {
			/* Require the protocol terminator before removing a complete frame. */
			if (p[packet_length - 1] || p[packet_length - 2] != ';') {
				++offset; continue;
			}
			MoveMemory(buffer + offset, buffer + offset + packet_length, length - offset - packet_length);
			length -= packet_length;
		} else {
			daily_discard_ = packet_length - present;
			length = offset;
		}
	}
	ReleaseSRWLockExclusive(&daily_lock_);
	return length;
}

static void daily_disconnected(SOCKET socket) {
	AcquireSRWLockExclusive(&daily_lock_);
	if (socket == daily_wire_socket_) {
		daily_wire_socket_ = INVALID_SOCKET;
		daily_wire_.used = 0;
		daily_discard_ = 0;
	}
	if (socket == daily_staging_socket_) daily_staging_valid_ = 0;
	if (socket == daily_socket_) {
		daily_visible_ = daily_pending_ = 0;
		daily_current_.can_claim = 0;
		daily_socket_ = INVALID_SOCKET;
	}
	ReleaseSRWLockExclusive(&daily_lock_);
}

static void daily_hide(void) {
	AcquireSRWLockExclusive(&daily_lock_);
	daily_visible_ = daily_pending_ = 0;
	daily_current_.can_claim = 0;
	daily_staging_valid_ = 0;
	ReleaseSRWLockExclusive(&daily_lock_);
}

/* The 20250604 client and server use the original un-obfuscated native
 * CZ_REQ_ATTENDANCE_REWARD (0x0AEF, length 2). No captured packet replay,
 * keyboard simulation, client clock, item IDs or amounts in the request. */
static void daily_claim(void) {
	AcquireSRWLockExclusive(&daily_lock_);
	if (!daily_visible_ || daily_pending_ || !daily_current_.can_claim ||
		daily_socket_ == INVALID_SOCKET || !real_send ||
		GetTickCount() - daily_offer_started_ >= 120000u) {
		ReleaseSRWLockExclusive(&daily_lock_);
		return;
	}
	daily_pending_ = 1;
	daily_request_started_ = GetTickCount();
	SOCKET socket = daily_socket_;
	/* Keep the offer/socket lock until submission finishes so the close
	 * hook cannot invalidate or recycle the socket midway through send. */
	const char packet[HRO_RO_ATTENDANCE_CLAIM_SIZE] = {(char)HRO_RO_PACKET_LO(HRO_RO_ATTENDANCE_CLAIM), HRO_RO_PACKET_HI(HRO_RO_ATTENDANCE_CLAIM)};
	AcquireSRWLockExclusive(&daily_send_lock_);
	int sent = real_send(socket, packet, sizeof(packet), 0);
	if (sent == 1) {
		/* TCP may accept a short write. Send only the unsent byte. */
		fd_set writable;
		FD_ZERO(&writable); FD_SET(socket, &writable);
		struct timeval timeout = {0, 100000};
		if (select(0, NULL, &writable, NULL, &timeout) > 0 &&
			real_send(socket, packet + 1, 1, 0) == 1) sent = 2;
	}
	ReleaseSRWLockExclusive(&daily_send_lock_);
	if (sent != 2) {
		daily_pending_ = 0;
		daily_current_.can_claim = 0;
		daily_result_ = 5; // No blind retry; reopen to fetch actual progress.
	}
	ReleaseSRWLockExclusive(&daily_lock_);
}

static int daily_is_open(void) {
	AcquireSRWLockExclusive(&daily_lock_);
	DWORD now = GetTickCount();
	if (daily_pending_ && now - daily_request_started_ >= 8000u) {
		daily_pending_ = 0;
		daily_current_.can_claim = 0;
		daily_result_ = 5;
	}
	if (daily_visible_ && now - daily_offer_started_ >= 120000u) {
		daily_current_.can_claim = 0;
		if (!daily_result_) daily_result_ = 3;
	}
	int visible = daily_visible_;
	ReleaseSRWLockExclusive(&daily_lock_);
	return visible;
}
#endif
