#ifndef HRO_CLIENT_COMPATIBILITY_H
#define HRO_CLIENT_COMPATIBILITY_H

/* Native wire profile used by the HikariRO extensions.
 * The emulator's src/custom/hro_client_compatibility.hpp is the version
 * allowlist authority. These constants describe transport, not approval of
 * a future executable. Validate the layouts before changing this profile. */
#define HRO_RO_PACKET_LO(opcode) ((opcode) & 0xff)
#define HRO_RO_PACKET_HI(opcode) (((opcode) >> 8) & 0xff)
#define HRO_RO_PLAYER_CHAT 0x008e
#define HRO_RO_NPC_CHAT 0x02c1
#define HRO_RO_PLAYER_CHAT_TEXT_OFFSET 4
#define HRO_RO_NPC_CHAT_TEXT_OFFSET 12
#define HRO_RO_NPC_DIALOG 0x00b4
#define HRO_RO_NPC_CLOSE_DIALOG 0x00b6
#define HRO_RO_NPC_MENU 0x00b7
#define HRO_RO_NPC_CLOSE_DIALOG_ALT 0x08d6
#define HRO_RO_NPC_SELECT 0x00b8
#define HRO_RO_NPC_NEXT 0x00b9
#define HRO_RO_NPC_CLOSE 0x0146
#define HRO_RO_NPC_MENU_REPLY_SIZE 7
#define HRO_RO_NPC_CONTROL_REPLY_SIZE 6
#define HRO_RO_ATTENDANCE_CLAIM 0x0aef
#define HRO_RO_ATTENDANCE_CLAIM_SIZE 2
#define HRO_RO_CATALOG_DETAIL_OPCODE 0x0cfe
#define HRO_RO_CATALOG_DETAIL_REQUEST_SIZE 22

#endif /* HRO_CLIENT_COMPATIBILITY_H */
