#ifndef HRO_DAILY_PROTOCOL_H
#define HRO_DAILY_PROTOCOL_H

/* Private, version-one Attendance Check catalogue. No item list, dates or
 * entitlement logic are compiled into the DLL. This parser is portable C
 * so malformed and fragmented records can be tested without Windows. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#define HRO_DAILY_MAX 31
#define HRO_DAILY_PACKET_MAX 260
#define HRO_DAILY_MARKER "HRODAILY|"
#define HRO_DAILY_MARKER_LEN 9

typedef struct HroDailyReward {
	uint32_t id, amount;
	char name[64], resource[64];
} HroDailyReward;

typedef struct HroDailyCatalog {
	uint32_t serial, date, end, claimed, total, eligible, can_claim;
	uint32_t received_mask;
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

static int hro_daily_complete(const HroDailyCatalog* catalog, const char* record) {
	uint32_t serial;
	return hro_daily_number(&record, &serial, 0) && serial && serial == catalog->serial &&
		catalog->total && catalog->total <= HRO_DAILY_MAX &&
		catalog->received_mask == ((UINT32_C(1) << catalog->total) - 1u);
}

/* Find exact private ZC_NOTIFY_PLAYERCHAT (0x008e) frames. We do not treat
 * arbitrary substrings or a player's ordinary chat message as control data.
 * The rolling candidate is bounded and keeps split headers/records intact. */
static void hro_daily_wire_feed(HroDailyWire* wire, const unsigned char* bytes, size_t length,
	HroDailyRecordFn record_fn, void* context) {
	for (size_t index = 0; index < length; ++index) {
		if (!wire->used && bytes[index] != 0x8e) continue;
		wire->bytes[wire->used++] = bytes[index];
		while (wire->used) {
			const unsigned char* b = wire->bytes;
			size_t n = wire->used;
			unsigned int packet_length = n >= 4 ? b[2] | ((unsigned int)b[3] << 8) : 0;
			int valid = b[0] == 0x8e && (n < 2 || b[1] == 0) &&
				(n < 4 || (packet_length >= 4 + HRO_DAILY_MARKER_LEN + 3 && packet_length <= HRO_DAILY_PACKET_MAX));
			if (valid && n > 4) {
				size_t compare = n - 4 < HRO_DAILY_MARKER_LEN ? n - 4 : HRO_DAILY_MARKER_LEN;
				valid = !memcmp(b + 4, HRO_DAILY_MARKER, compare);
			}
			if (valid && n >= 4 && n == packet_length) {
				if (b[n - 1] == 0 && b[n - 2] == ';' && !memchr(b + 4, 0, n - 5)) {
					char record[HRO_DAILY_PACKET_MAX];
					size_t size = n - 4 - HRO_DAILY_MARKER_LEN - 2;
					memcpy(record, b + 4 + HRO_DAILY_MARKER_LEN, size);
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
