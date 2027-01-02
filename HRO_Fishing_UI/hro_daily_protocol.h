#ifndef HRO_DAILY_PROTOCOL_H
#define HRO_DAILY_PROTOCOL_H
#include "hro_client_compatibility.h"

/* Private Attendance Check catalogue with optional reward metadata. No item list, dates or
 * entitlement logic are compiled into the DLL. This parser is portable C
 * so malformed and fragmented records can be tested without Windows. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>

#define HRO_DAILY_MAX 31
#define HRO_DAILY_PACKET_MAX 260
#define HRO_DAILY_MARKER "HRODAILY|"
#define HRO_DAILY_MARKER_LEN 9

/* Wire values match rAthena's bound_type and item_group_db duration minutes. */
enum HroDailyBound {
	HRO_DAILY_BOUND_NONE = 0,
	HRO_DAILY_BOUND_ACCOUNT = 1,
	HRO_DAILY_BOUND_GUILD = 2,
	HRO_DAILY_BOUND_PARTY = 3,
	HRO_DAILY_BOUND_CHAR = 4
};
typedef struct HroDailyReward {
	uint32_t id, amount;
	char name[64], resource[64];
	uint32_t bound, duration;
	int metadata_known;
} HroDailyReward;

typedef struct HroDailyCatalog {
	uint32_t serial, date, end, claimed, total, eligible, can_claim;
	uint32_t received_mask, metadata_mask;
	HroDailyReward rewards[HRO_DAILY_MAX];
} HroDailyCatalog;

typedef struct HroDailyWire {
	unsigned char bytes[HRO_DAILY_PACKET_MAX];
	size_t used;
} HroDailyWire;

typedef void (*HroDailyRecordFn)(void*, const char*);

static int hro_daily_number(const char** cursor, uint32_t* out, char delimiter) {
	const char* p = *cursor;
	uint32_t value = 0;
	if (*p < '0' || *p > '9') return 0;
	do {
		uint32_t digit = (uint32_t)(*p++ - '0');
		if (value > (UINT32_MAX - digit) / 10u) return 0;
		value = value * 10u + digit;
	} while (*p >= '0' && *p <= '9');
	if (*p != delimiter) return 0;
	*cursor = delimiter ? p + 1 : p;
	*out = value;
	return 1;
}

static int hro_daily_valid_date(uint32_t date) {
	static const unsigned char days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
	uint32_t year = date / 10000, month = date / 100 % 100, day = date % 100;
	if (year < 2000 || year > 9999 || month < 1 || month > 12 || day < 1) return 0;
	return day <= (uint32_t)days[month-1] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

static int hro_daily_begin(HroDailyCatalog* catalog, const char* record) {
	HroDailyCatalog next = {0};
	if (!hro_daily_number(&record, &next.serial, '|') || !next.serial ||
		!hro_daily_number(&record, &next.date, '|') || !hro_daily_valid_date(next.date) ||
		!hro_daily_number(&record, &next.end, '|') || !hro_daily_valid_date(next.end) ||
		next.end < next.date || next.end / 100 != next.date / 100 ||
		!hro_daily_number(&record, &next.claimed, '|') ||
		!hro_daily_number(&record, &next.total, '|') || !next.total || next.total > HRO_DAILY_MAX ||
		!hro_daily_number(&record, &next.eligible, '|') || !next.eligible || next.eligible > next.total ||
		!hro_daily_number(&record, &next.can_claim, 0) || next.can_claim > 1 ||
		next.claimed > next.eligible || (next.can_claim && next.claimed >= next.eligible)) return 0;
	*catalog = next;
	return 1;
}

static int hro_daily_reward(HroDailyCatalog* catalog, const char* record) {
	uint32_t serial, day;
	HroDailyReward reward = {0};
	if (!hro_daily_number(&record, &serial, '|') || !serial || serial != catalog->serial ||
		!hro_daily_number(&record, &day, '|') || !day || day > catalog->total ||
		!hro_daily_number(&record, &reward.id, '|') || !reward.id || reward.id > INT32_MAX ||
		!hro_daily_number(&record, &reward.amount, '|') || !reward.amount || reward.amount > 65535u) return 0;
	const char* separator = strchr(record, '|');
	if (!separator || separator == record || (size_t)(separator - record) >= sizeof(reward.name)) return 0;
	size_t resource_len = strlen(separator + 1);
	if (resource_len >= sizeof(reward.resource) || strchr(separator + 1, '|') ||
		strchr(separator + 1, '/') || strchr(separator + 1, '\\')) return 0;
	uint32_t bit = UINT32_C(1) << (day - 1);
	if (catalog->received_mask & bit) return 0;
	memcpy(reward.name, record, (size_t)(separator - record));
	memcpy(reward.resource, separator + 1, resource_len);
	catalog->rewards[day-1] = reward;
	catalog->received_mask |= bit;
	return 1;
}

/* Metadata is deliberately a separate record so legacy DLLs can still
 * receive R/E. Accept each M only for its previously received reward. */
static int hro_daily_metadata(HroDailyCatalog* catalog, const char* record) {
	uint32_t serial, day, bound, duration;
	if (!hro_daily_number(&record, &serial, '|') || !serial || serial != catalog->serial ||
		!hro_daily_number(&record, &day, '|') || !day || day > catalog->total || day > HRO_DAILY_MAX ||
		!hro_daily_number(&record, &bound, '|') || bound > HRO_DAILY_BOUND_CHAR ||
		!hro_daily_number(&record, &duration, 0) || duration > 65535u) return 0;
	uint32_t bit = UINT32_C(1) << (day - 1);
	if (!(catalog->received_mask & bit) || (catalog->metadata_mask & bit)) return 0;
	HroDailyReward* reward = &catalog->rewards[day-1];
	reward->bound = bound;
	reward->duration = duration;
	reward->metadata_known = 1;
	catalog->metadata_mask |= bit;
	return 1;
}

static const char* hro_daily_bound_name(uint32_t bound) {
	switch (bound) {
		case HRO_DAILY_BOUND_NONE: return "None";
		case HRO_DAILY_BOUND_ACCOUNT: return "Account";
		case HRO_DAILY_BOUND_GUILD: return "Guild";
		case HRO_DAILY_BOUND_PARTY: return "Party";
		case HRO_DAILY_BOUND_CHAR: return "Character";
		default: return "Unknown";
	}
}

static void hro_daily_duration_text(uint32_t duration, char* output, size_t size) {
	unsigned int days = (unsigned int)(duration / 1440u);
	unsigned int hours = (unsigned int)(duration / 60u % 24u);
	unsigned int minutes = (unsigned int)(duration % 60u);
	if (!duration) snprintf(output,size,"Permanent");
	else if (days) {
		if (hours && minutes) snprintf(output,size,"%u day%s %uh %um",days,days == 1 ? "" : "s",hours,minutes);
		else if (hours) snprintf(output,size,"%u day%s %uh",days,days == 1 ? "" : "s",hours);
		else if (minutes) snprintf(output,size,"%u day%s %um",days,days == 1 ? "" : "s",minutes);
		else snprintf(output,size,"%u day%s",days,days == 1 ? "" : "s");
	} else if (hours) {
		if (minutes) snprintf(output,size,"%uh %um",hours,minutes);
		else snprintf(output,size,"%u hour%s",hours,hours == 1 ? "" : "s");
	} else snprintf(output,size,"%u minute%s",minutes,minutes == 1 ? "" : "s");
}

static int hro_daily_complete(const HroDailyCatalog* catalog, const char* record) {
	uint32_t serial;
	return hro_daily_number(&record, &serial, 0) && serial && serial == catalog->serial &&
		catalog->total && catalog->total <= HRO_DAILY_MAX &&
		catalog->received_mask == ((UINT32_C(1) << catalog->total) - 1u) &&
		(!catalog->metadata_mask || catalog->metadata_mask == catalog->received_mask);
}

/* Find exact private ZC_NOTIFY_PLAYERCHAT (0x008e) frames. We do not treat
 * arbitrary substrings or a player's ordinary chat message as control data.
 * The rolling candidate is bounded and keeps split headers/records intact. */
static void hro_daily_wire_feed(HroDailyWire* wire, const unsigned char* bytes, size_t length,
	HroDailyRecordFn record_fn, void* context) {
	for (size_t index = 0; index < length; ++index) {
		if (!wire->used && bytes[index] != HRO_RO_PACKET_LO(HRO_RO_PLAYER_CHAT)) continue;
		wire->bytes[wire->used++] = bytes[index];
		while (wire->used) {
			const unsigned char* b = wire->bytes;
			size_t n = wire->used;
			unsigned int packet_length = n >= HRO_RO_PLAYER_CHAT_TEXT_OFFSET ? b[2] | ((unsigned int)b[3] << 8) : 0;
			int valid = b[0] == HRO_RO_PACKET_LO(HRO_RO_PLAYER_CHAT) && (n < 2 || b[1] == HRO_RO_PACKET_HI(HRO_RO_PLAYER_CHAT)) &&
				(n < HRO_RO_PLAYER_CHAT_TEXT_OFFSET || (packet_length >= HRO_RO_PLAYER_CHAT_TEXT_OFFSET + HRO_DAILY_MARKER_LEN + 3 && packet_length <= HRO_DAILY_PACKET_MAX));
			if (valid && n > HRO_RO_PLAYER_CHAT_TEXT_OFFSET) {
				size_t compare = n - HRO_RO_PLAYER_CHAT_TEXT_OFFSET < HRO_DAILY_MARKER_LEN ? n - HRO_RO_PLAYER_CHAT_TEXT_OFFSET : HRO_DAILY_MARKER_LEN;
				valid = !memcmp(b + HRO_RO_PLAYER_CHAT_TEXT_OFFSET, HRO_DAILY_MARKER, compare);
			}
			if (valid && n >= HRO_RO_PLAYER_CHAT_TEXT_OFFSET && n == packet_length) {
				if (b[n - 1] == 0 && b[n - 2] == ';' && !memchr(b + HRO_RO_PLAYER_CHAT_TEXT_OFFSET, 0, n - HRO_RO_PLAYER_CHAT_TEXT_OFFSET - 1)) {
					char record[HRO_DAILY_PACKET_MAX];
					size_t size = n - HRO_RO_PLAYER_CHAT_TEXT_OFFSET - HRO_DAILY_MARKER_LEN - 2;
					memcpy(record, b + HRO_RO_PLAYER_CHAT_TEXT_OFFSET + HRO_DAILY_MARKER_LEN, size);
					record[size] = 0;
					record_fn(context, record);
					wire->used = 0;
					break;
				}
				valid = 0;
			}
			if (valid && n < HRO_DAILY_PACKET_MAX) break;
			/* Reject only the leading candidate byte, not its possible suffix. */
			memmove(wire->bytes, wire->bytes + 1, --wire->used);
		}
	}
}
#endif
