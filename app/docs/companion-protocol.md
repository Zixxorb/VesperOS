# MeshCore companion protocol (MeshCore 1.19.0, FIRMWARE_VER_CODE 14)

The app's reference, taken from `lib/MeshCore/examples/companion_radio/MyMesh.cpp`
(`handleCmdFrame()`, the `on*` pushes), `MyMesh.h`, `src/helpers/BaseChatMesh.cpp`,
`src/Packet.cpp`, `src/helpers/ContactInfo.h`, `src/helpers/CompanionNodePrefs.h`; the SF32's BLE
in `src/platform/SF32SerialBLEInterface.cpp`. Compiled 2026-12-11. None of Vesper's
`tools/gen_meshcore.py` patches changes a frame layout.

## 0. Conventions

- Integers are **little-endian** (`ByteData.sublistView(f).getUint32(off, Endian.little)`).
- Byte 0 is the code: `CMD_*` app → board; `RESP_*` (0x00–0x1D) replies; `PUSH_*` (0x80–0x90)
  unsolicited, at any time, between replies.
- Timestamps: uint32 Unix seconds. Lat/lon: int32 degrees × 1e6. SNR: int8 × 4. RSSI: int8 dBm.
- pubkey: 32 bytes; a prefix is its first N bytes (6 in most frames).
- Strings: "rest-of-frame" (no NUL, to the end); "fixed N, NUL-padded" (≤ N−1 chars); "fixed N,
  strcpy" (read to the first 0, tail undefined). UTF-8, not checked by the board.
- Limits: frame 176 bytes either way (longer writes dropped); text 160 bytes; path 64 bytes.
  Builds: MAX_CONTACTS 350, MAX_GROUP_CHANNELS 40, offline queue 256 (SF32) / 128 (T-Deck),
  MAX_LORA_TX_POWER 22 dBm.

### path_len (1.19)
Bits 0–5 hop count, bits 6–7 hash size − 1 (1..3 bytes a hop). Path bytes =
`(n & 63) * ((n >> 6) + 1)`, ≤ 64. `0xFF` = unknown (a contact's out path: send flood); in
received-message frames `0xFF` means it **arrived direct**.

### Contact type
0 none (transient), 1 chat, 2 repeater, 3 room server, 4 sensor.

### Contact flags
0x01 favourite, 0x02 telemetry base, 0x04 telemetry location, 0x08 telemetry environment,
0x10 remote CLI allowed.

### txt_type
0 plain, 1 CLI data (command / reply), 2 signed plain (room post: 4-byte author prefix), 3 CLI command.

## 1. BLE transport

- Nordic UART: service `6E400001-…`, RX (phone writes) `6E400002-…`, TX (board notifies)
  `6E400003-…`. One write = one frame, one notification = one frame; no fragmentation. MTU ≥ 179.
  Use write **with** response (the ESP32 only has that).
- Encrypted, bonded link with passkey = the board's PIN. SF32: CCCD writable before pairing; an
  unpaired link is dropped after 30 s; new pairing only while "pairing is open".
- Board queues: SF32 4 in / 4 out, 60 ms between notifications, **silent drops** when full; Vesper
  T-Deck 8 out, 20 ms. So: **one command in flight**, and expect pushes between replies.
  `PUSH_CODE_LOG_RX_DATA` (0x88) comes for every packet heard.
- Device name: "MeshCore-" + node name (SF32 cut to 29 bytes, T-Deck 20); `set ble.name` overrides.

## 2. Generic replies

- `RESP_CODE_OK` (0): `[0]`. `RESP_CODE_ERR` (1): `[1][err]`. `RESP_CODE_DISABLED` (15).
- ERR: 1 unsupported (also any too-short frame), 2 not found, 3 table full / send failed (text too
  long, no buffers), 4 bad state, 5 file I/O, 6 illegal argument.

## 3. Codes

Commands: 1 APP_START, 2 SEND_TXT_MSG, 3 SEND_CHANNEL_TXT_MSG, 4 GET_CONTACTS, 5 GET_DEVICE_TIME,
6 SET_DEVICE_TIME, 7 SEND_SELF_ADVERT, 8 SET_ADVERT_NAME, 9 ADD_UPDATE_CONTACT, 10
SYNC_NEXT_MESSAGE, 11 SET_RADIO_PARAMS, 12 SET_RADIO_TX_POWER, 13 RESET_PATH, 14
SET_ADVERT_LATLON, 15 REMOVE_CONTACT, 16 SHARE_CONTACT, 17 EXPORT_CONTACT, 18 IMPORT_CONTACT, 19
REBOOT, 20 GET_BATT_AND_STORAGE, 21 SET_TUNING_PARAMS, 22 DEVICE_QUERY, 23 EXPORT_PRIVATE_KEY, 24
IMPORT_PRIVATE_KEY, 25 SEND_RAW_DATA, 26 SEND_LOGIN, 27 SEND_STATUS_REQ, 28 HAS_CONNECTION, 29
LOGOUT, 30 GET_CONTACT_BY_KEY, 31 GET_CHANNEL, 32 SET_CHANNEL, 33 SIGN_START, 34 SIGN_DATA, 35
SIGN_FINISH, 36 SEND_TRACE_PATH, 37 SET_DEVICE_PIN, 38 SET_OTHER_PARAMS, 39 SEND_TELEMETRY_REQ, 40
GET_CUSTOM_VARS, 41 SET_CUSTOM_VAR, 42 GET_ADVERT_PATH, 43 GET_TUNING_PARAMS, 50 SEND_BINARY_REQ, 51
FACTORY_RESET, 52 SEND_PATH_DISCOVERY_REQ, 54 SET_FLOOD_SCOPE_KEY, 55 SEND_CONTROL_DATA, 56
GET_STATS, 57 SEND_ANON_REQ, 58 SET_AUTOADD_CONFIG, 59 GET_AUTOADD_CONFIG, 60
GET_ALLOWED_REPEAT_FREQ, 61 SET_PATH_HASH_MODE, 62 SEND_CHANNEL_DATA, 63 SET_DEFAULT_FLOOD_SCOPE, 64
GET_DEFAULT_FLOOD_SCOPE, 65 SEND_RAW_PACKET, 66 RUN_CLI_COMMAND.

Replies: 0 OK, 1 ERR, 2 CONTACTS_START, 3 CONTACT, 4 END_OF_CONTACTS, 5 SELF_INFO, 6 SENT, 7
CONTACT_MSG_RECV, 8 CHANNEL_MSG_RECV, 9 CURR_TIME, 10 NO_MORE_MESSAGES, 11 EXPORT_CONTACT, 12
BATT_AND_STORAGE, 13 DEVICE_INFO, 14 PRIVATE_KEY, 15 DISABLED, 16 CONTACT_MSG_RECV_V3, 17
CHANNEL_MSG_RECV_V3, 18 CHANNEL_INFO, 19 SIGN_START, 20 SIGNATURE, 21 CUSTOM_VARS, 22 ADVERT_PATH, 23
TUNING_PARAMS, 24 STATS, 25 AUTOADD_CONFIG, 26 ALLOWED_REPEAT_FREQ, 27 CHANNEL_DATA_RECV, 28
DEFAULT_FLOOD_SCOPE, 29 CLI_REPLY.

Pushes: 0x80 ADVERT, 0x81 PATH_UPDATED, 0x82 SEND_CONFIRMED, 0x83 MSG_WAITING, 0x84 RAW_DATA, 0x85
LOGIN_SUCCESS, 0x86 LOGIN_FAIL, 0x87 STATUS_RESPONSE, 0x88 LOG_RX_DATA, 0x89 TRACE_DATA, 0x8A
NEW_ADVERT, 0x8B TELEMETRY_RESPONSE, 0x8C BINARY_RESPONSE, 0x8D PATH_DISCOVERY_RESPONSE, 0x8E
CONTROL_DATA, 0x8F CONTACT_DELETED, 0x90 CONTACTS_FULL.

## 4. Versions

- `app_target_ver` is **byte 1 of CMD_DEVICE_QUERY** only (APP_START's bytes 1–7 are ignored).
  Global, 0 at boot, not reset on disconnect. Its one effect: ≥ 3 → received messages are queued as
  the V3 frames (16/17, with SNR). The format is chosen **when the message is queued**, so SYNC can
  still give 7/8: **parse 7, 8, 16, 17 and 27 always.** Send DEVICE_QUERY(3) first on every connect.
- `DEVICE_INFO[1]` = 14 on 1.19. v3 device info bytes 2–3; v5 telemetry modes; v7 multi_acks,
  login extras; v8 flood scope, control data, stats; v9 repeat byte; v10 path_hash_mode; v12 scope
  key sub-type 1; v13 anon requests to non-contacts; v14 RUN_CLI_COMMAND.

## 5. Session start

**DEVICE_QUERY (22)** `[22][app_target_ver]` → **DEVICE_INFO (13)**, 82 bytes:
0 code; 1 fw ver code; 2 max contacts / 2; 3 max channels; 4–7 uint32 BLE PIN (**sensitive: never
shown**); 8–19 build date (≤ 12 chars); 20–59 manufacturer (fixed 40); 60–79 firmware version (fixed
20); 80 client repeat 0/1 (v9+); 81 path_hash_mode (v10+).

**APP_START (1)** `[1][7 ignored bytes][app name]` (≥ 8 bytes; stops a running contacts
iteration) → **SELF_INFO (5)**: 1 adv type (1); 2 int8 tx power dBm; 3 max tx power; 4–35 public
key; 36 int32 lat ×1e6; 40 int32 lon ×1e6; 44 multi_acks; 45 advert_loc_policy (0 don't share
position, 1 share); 46 telemetry modes (bits 0–1 base, 2–3 location, 4–5 environment; 0 deny, 1 per
contact flags, 2 all); 47 manual_add_contacts (bit 0: 1 manual, 0 auto-add all); 48 uint32 freq
**kHz**; 52 uint32 bandwidth **Hz**; 56 SF; 57 CR (5..8); 58.. name, rest-of-frame (≤ 31 bytes).
Freq and bandwidth are float × 1000 truncated: round when converting back.

Connect sequence (as the official app): DEVICE_QUERY(3), APP_START, SET_DEVICE_TIME(now),
GET_CONTACTS(since), SYNC_NEXT_MESSAGE until NO_MORE_MESSAGES (every connect, not only on 0x83),
GET_CHANNEL 0..N−1.

## 6. Node settings (replies `[0]` unless said)

- **SET_ADVERT_NAME (8)** `[8][name]` (≤ 31 bytes), saved at once.
- **SET_ADVERT_LATLON (14)** `[14][int32 lat][int32 lon]([int32 alt], ignored)`; |lat| ≤ 90e6,
  |lon| ≤ 180e6 else ERR 6.
- **SET_RADIO_PARAMS (11)** `[11][u32 freq kHz][u32 bw Hz][sf][cr]([repeat])`. **No length check:
  send all 12 bytes. Leaving out the repeat byte turns repeat OFF: echo DEVICE_INFO[80].** Checks:
  repeat on needs an allowed repeat frequency (ERR 6); 150000–2500000 kHz, 7000–500000 Hz, SF 5–12,
  CR 5–8, else ERR 6. Saved and applied at once.
- **SET_RADIO_TX_POWER (12)** `[12][int8 dBm]`, −9..max else ERR 6.
- **SEND_SELF_ADVERT (7)** `[7]` zero-hop (neighbours), `[7][1]` flood. ERR 3: no buffer.
- **SET_OTHER_PARAMS (38)** `[38][manual_add][telemetry modes][advert_loc_policy][multi_acks]`:
  send all 5 (from SELF_INFO 47, 46, 45, 44).
- **SET/GET_TUNING_PARAMS (21 / 43)** `[u32 rx_delay_base ×1000][u32 airtime_factor ×1000]`; reply 23.
- **GET_DEVICE_TIME (5)** → `[9][u32]`. **SET_DEVICE_TIME (6)** `[6][u32]`: ERR 6 if earlier than
  the board's time (it never goes back).
- **SET_DEVICE_PIN (37)** `[37][u32]`: 0 or 100000–999999; used from the next start.
- **REBOOT (19)** `[19]"reboot"`: no reply, the link drops.
- **FACTORY_RESET (51)** `[51]"reset"`: formats; the reply never arrives.
- **GET_BATT_AND_STORAGE (20)** → `[12][u16 mV][u32 used KB][u32 total KB]`.
- **EXPORT_CONTACT (17)** `[17]` self (fresh advert) or `[17][pubkey]` → `[11][raw advert packet]`
  (the bytes behind `meshcore://` links). **IMPORT_CONTACT (18)** `[18][raw advert]` (> 98 bytes).
- **GET/SET_CUSTOM_VAR(S) (40 / 41)** `"name:value,..."` (sensor settings, e.g. `gps:1`).
- **SET_PATH_HASH_MODE (61)** `[61][0][mode 0..2]`.
- **SET/GET_AUTOADD_CONFIG (58 / 59)** `[config][max_hops]`, reply 25. Config bits: 0x01 overwrite
  oldest non-favourite when full, 0x02 chat, 0x04 repeaters, 0x08 rooms, 0x10 sensors (types only
  matter in manual mode). max_hops 0 any, 1 direct only, N up to N−1 hops.
- **GET_ALLOWED_REPEAT_FREQ (60)** → `[26]{u32 lower kHz, u32 upper kHz}...`.
- **GET_STATS (56)** `[56][type]` → 24: type 0 `[u16 mV][u32 uptime][u16 err flags][u8 queue]`;
  type 1 `[i16 noise floor][i8 rssi][i8 snr×4][u32 tx air s][u32 rx air s]`; type 2 seven u32:
  recv, sent, sent flood, sent direct, recv flood, recv direct, recv errors.
- Private key export/import (23/24) and signing (33–35): **not used by the app** (the identity stays
  on the board).

## 7. Contacts

**Contact record, 148 bytes** (RESP_CONTACT 3, PUSH_NEW_ADVERT 0x8A, ADD_UPDATE_CONTACT 9): 0 code;
1–32 pubkey; 33 type; 34 flags; 35 out_path_len; 36–99 out_path (64); 100–131 name (fixed 32);
132 u32 last advert time (the contact's clock); 136 int32 lat; 140 int32 lon; 144 u32 lastmod (the
board's clock, for `since`).

- **GET_CONTACTS (4)** `[4]` or `[4][u32 since]` → `[2][u32 total]`, N × contact (3), then
  `[4][u32 most recent lastmod]` (0 if none sent: keep the old `since`). ERR 4 if one is running.
- **ADD_UPDATE_CONTACT (9)**: the record with code 9; send ≥ 136 bytes (144 for lat/lon, 148 for
  lastmod). Every field is overwritten, the path too: echo it. `out_path_len` 0 = direct zero-hop,
  0xFF = unknown. ERR 3 table full.
- **REMOVE_CONTACT (15)**, **RESET_PATH (13)** (next send floods), **SHARE_CONTACT (16)**
  (re-broadcast its advert zero-hop), **GET_CONTACT_BY_KEY (30)** (→ record): all `[code][pubkey 32]`.
- **GET_ADVERT_PATH (42)** `[42][0][pubkey]` → `[22][u32 time][path_len][path]`.
- Pushes: **0x80** `[0x80][pubkey]` an advert from a contact in the table (refreshed or **newly
  auto-added**); **0x8A** full record: heard but **not stored** (manual mode, hop limit, full) —
  send it back as code 9 to add it; **0x8F** `[pubkey]` oldest overwritten; **0x90** full;
  **0x81** `[pubkey]` its path changed (re-fetch).

## 8. Messages

- **SEND_TXT_MSG (2)** `[2][txt_type 0/1/3][attempt][u32 time][pubkey prefix 6][text]` (≥ 14) →
  **SENT (6)** `[6][1 flood / 0 direct][4-byte expected ack][u32 timeout ms]`. ERR 2 no contact,
  ERR 3 send failed (text too long). The ack is new for each attempt / time. CLI (1/3): the board
  uses its own time, ack 0, the reply comes as a txt_type 1 message. **No timeout push**: time out
  from the estimate, then resend (attempt + 1) or RESET_PATH and resend (flood).
- **0x82 SEND_CONFIRMED** `[0x82][4-byte ack][u32 round trip ms]`.
- **0x83 MSG_WAITING**: sync until none left (only sent while connected; drain on connect too).
- **SYNC_NEXT_MESSAGE (10)** → one queued frame or `[10]` none:
  - 7 `[7][prefix 6][path_len][txt_type][u32 time]([author 4] if type 2)[text]`
  - 16 `[16][snr×4][2 reserved][prefix 6][path_len][txt_type][u32 time]([author 4])[text]`
  - 8 `[8][channel][path_len][txt_type][u32 time][text]`
  - 17 `[17][snr×4][2 reserved][channel][path_len][txt_type][u32 time][text]`
  - 27 `[27][snr×4][2 reserved][channel][path_len][u16 data type][data len][data]`
  - Channel text is `"Sender: message"`: split at the first `": "`.
  - Queue full: the oldest channel message makes room; with none, the new one is dropped.
- **SEND_CHANNEL_TXT_MSG (3)** `[3][0][channel][u32 time][text]` → OK (the board puts
  `"<node name>: "` in front, ≤ 160 bytes, flood). No ack.
- **SEND_CHANNEL_DATA (62)** `[62][channel][path_len][path][u16 type ≠ 0][payload ≤ 165]`.

## 9. Channels

40 slots (DEVICE_INFO[3]); slot 0 starts as "Public" (well-known key).
- **GET_CHANNEL (31)** `[31][i]` → **CHANNEL_INFO (18)** `[18][i][name 32, strcpy][secret 16]`.
  Every i < 40 answers: an empty name and zero secret = unused.
- **SET_CHANNEL (32)** `[32][i][name 32, NUL-padded][secret 16]`, exactly 50 bytes (≥ 66 = ERR 1:
  32-byte secrets not supported). Delete: empty name, zero secret.
- Hashtag channels ("#name"): secret = the first 16 bytes of SHA-256("#name") (app side).

## 10. Repeaters, rooms, sensors

One remote request is tracked at a time (a new one cancels the last): serialize. No timeout pushes.
- **SEND_LOGIN (26)** `[26][pubkey 32][password ≤ 15]` → SENT (tag = pubkey[0..3]). **0x85**
  `[0x85][is_admin][prefix 6][u32 server time][permissions][server fw level]` (legacy: 8 bytes);
  **0x86** `[0x86][0][prefix 6]` failed. Rooms then push posts newer than the contact's sync time.
- **SEND_STATUS_REQ (27)** `[27][pubkey]` → SENT; **0x87** `[0x87][0][prefix 6][stats]`. Repeater
  stats (from offset 8): u16 mV, u16 tx queue, i16 noise floor, i16 last rssi, u32 recv, u32 sent,
  u32 air time, u32 uptime, u32 sent flood, u32 sent direct, u32 recv flood, u32 recv direct, u16 err
  events, i16 last snr ×4, u16 direct dups, u16 flood dups, u32 rx air time, u32 recv errors (56
  bytes). Room: same to 47, then u16 posted, u16 post pushes. Parse by length.
- **SEND_TELEMETRY_REQ (39)** `[39][3 reserved][pubkey]` (pubkey at 4) → SENT; **0x8B**
  `[0x8B][0][prefix 6][CayenneLPP]`. Exactly 4 bytes `[39][x][x][x]`: the board's own, at once.
- **SEND_BINARY_REQ (50)** `[50][pubkey][type][...]` (1 status, 2 keep-alive, 3 telemetry, 5 access
  list, 6 neighbours, 7 owner info, 8/9 subscribe) → SENT; **0x8C** `[0x8C][0][tag 4][data]`.
  Neighbours (repeater, 1.19): request `[6][0 version][count][u16 offset][order: 0 newest, 1 oldest,
  2 strongest, 3 weakest][prefix len][4 random]`; reply data `[u16 total][u16 count]` then count ×
  `[prefix][u32 heard s ago][int8 snr×4]` (130-byte buffer: 11 entries with 6-byte prefixes).
  Status is 56 bytes from a repeater, 52 from a room (its last two u16: posted, post pushes; no rx
  air time / recv errors). Login 0x85's role: byte 12 low 2 bits (0 guest, 1 read-only, 2
  read-write, 3 admin).
- **SEND_PATH_DISCOVERY_REQ (52)** `[52][0][pubkey]` → SENT; **0x8D**
  `[0x8D][0][prefix 6][out_path_len][out path][in_path_len][in path]` (not stored by the board).
- **SEND_TRACE_PATH (36)** `[36][u32 tag][u32 auth][flags: bits 0–1 hash size = 1 << n][hashes]` →
  SENT; **0x89** `[0x89][0][hash bytes count][flags][tag][auth][hashes][per-hop snr×4][last snr×4]`.
- Remote CLI: SEND_TXT_MSG with txt_type 1 after an admin login; replies come as messages (type 1);
  a `"xx|"` prefix is echoed.
- **SEND_ANON_REQ (57)** `[57][pubkey][data]` (a transient contact if unknown) → 0x8C.
- **HAS_CONNECTION (28)**, **LOGOUT (29)**: `[code][pubkey]`.

## 11. Advanced

RAW_DATA (25) / 0x84; RAW_PACKET (65); 0x88 LOG_RX_DATA `[snr×4][rssi][packet]` for every packet;
CONTROL_DATA (55) / 0x8E; flood scope: SET_FLOOD_SCOPE_KEY (54: `[54][0][key 16]` session, `[54][0]`
clear, `[54][1]` unscoped), SET/GET_DEFAULT_FLOOD_SCOPE (63/64: `[name 31][key 16]`).

## 12. RUN_CLI_COMMAND (66)

`[66][text]` → `[29][reply]` ("Unknown command" if none). Local only (sender time 0): radio
(`get/set radio`, `tx`, `af`, ...), GPS, the board's own (Vesper's `vesper ...`), `reboot`, `set/get
name`, `set pin`, `set/get ble.name`, `wifi.*`, `board`, `ver`, `tz.offset`, `ui.*`. The SF32's
USB-only commands (`clock reset`, ...) don't run from here.

## 13. Vesper's differences

Contact refreshes (advert, learned path, room sync time) are saved within 5 min (app edits: 5 s).
T-Deck: contacts streamed up to 6 a pass, BLE 8-deep queue at 20 ms, name cut to 20 bytes. SF32:
4/4 queues, 60 ms, silent drops when full.
