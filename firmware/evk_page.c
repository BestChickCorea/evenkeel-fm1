/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the Evenkeel page's transfers, in the update's framing (ota.c: F0 pack7(00 59 cmd len24 body chk) F7),
 * with commands of its own. Included by firmware/main.c, and by firmware/tests/fm1sim.c (the FM-1 simulated on a
 * computer, which the page is tested against). The platform gives: page_space(), page_sector(), page_tail(),
 * page_tail_check(), page_swap() (0.9.19), page_lock(), page_commit(), PAGE_FLASH_OK, PAGE_SPLIT, PAGE_TAIL_LEN, PAGE_TAIL_CRC,
 * PAGE_TAIL_PTR (where the tail's flash reads), PAGE_HEAD_CRC (the built-in ROM's first part's CRC32), crc32(), tail_ok,
 * and TAIL_AT / TAIL_END (the tail's flash).
 *
 *   0x70 info        -> 0x70: "EKF1", the version (3 bytes, EVK_VERSION), tail there, flash ok, the ROM's split, the tail's length, its CRC32,
 *                       where it goes, the flash's JEDEC id (3), the flash controller's read mode (32 bytes)
 *   0x71 tail write  offset(4) data(<= 512), in order: gathered a sector at a time, each erased and written once
 *                    -> 0x71 status(1) code(1) 0 0 offset(4); status 1 a bad request, 2 the write failed (code: the
 *                       driver's, negated), 3 flash writes are off (the flash check at start failed)
 *   0x72 tail done   checks the tail (CRC32) and plays it -> 0x72 status
 *   0x73 read        space(1) offset(4) len(1, <= 32) -> 0x73 the bytes (space 0 the internal memory, 1 the
 *                    settings, 2 the patterns)
 *   0x74 write       space(1) offset(4) data(<= 512): into the RAM copies -> 0x74 status offset
 *   0x75 commit      the written memories kept (flash) and played -> 0x75 status
 *   0x77 swap write  offset(4) data(<= 512): a swapped wave ROM into the tail's flash, in order, whole sectors (the
 *                    page pads the last one): its header (EKSW, below) then an EKPR -> as 0x71
 *   0x78 swap done   checks it (the header, the EKPR's CRC32, the built-in ROM it refers to) and plays it -> 0x78
 *                    status (0 it plays, 1 not a whole swapped ROM)
 *   (0.9.19) The tail's flash holds either the rest of the built-in ROM (0x71, 0x72) or a swapped wave ROM:
 *     "EKSW" u16 version (1) u16 waves replaced, u32 the EKPR's bytes, u32 the CRC32 of the names and the EKPR, u32
 *     the CRC32 of the built-in ROM's first part (the one in the firmware package, whose data an entry's offset with
 *     bit 31 set refers to), u16 the names' bytes (0, or 124 x 10: each wave's name, 0-padded, empty where the
 *     built-in name stays), 10 bytes 0; then the names, then the EKPR (evkp.h romSwap). The info (0x70) says which:
 *     byte 29 1 for a swapped ROM, 30-31 its waves replaced
 *   0x7B editor      (0.9.22) the voice being played, its edit buffer (the panel's: a wide record):
 *                       [0] -> 0x7B status(0) memory slot edited multi; [1 off(2) n(<= 48)] -> 0x7C its bytes;
 *                       [2 off(2) data(<= 48)]: written (bytes 1-1375), played at once -> 0x7B status;
 *                       [3 k]: stored to internal slot k under its name -> 0x7B status; [4 memory slot]: that voice
 *                       into the edit buffer and played -> 0x7B status. (0.9.23) [5 off(2) data(<= 48)]: written,
 *                       the mode too, not played; [6]: played as a voice of its own (the page's audition); the multi:
 *                       [8] -> 0x7B status memory slot edited multi; [9 off(2) n] -> 0x7C its bytes (170);
 *                       [10 off(2) data]: written, played; [11 k]: stored to internal multi k; [12 memory slot]: that
 *                       multi taken in, multi mode. (0.9.24) [13 on]: the notes played on the FM-1 (its keys,
 *                       the TRS jack) sent out to the page as MIDI, until it says 0 or the USB link is new; [14 v]: step
 *                       pattern v (1-16, space 2's) played by the FM-1 itself at GLO's tempo, 0 stopped. Without
 *                       PAGE_EDIT: status 2
 *   0x76 load        -> 0x76: the busiest audio half of the last 0.1-0.2 s and since start (% of its time), the element
 *                       voice limits (FM, WM), the element voices in use (FM, WM), the cuts so far, flash ok;
 *                       the load test; then (0.8.4 on) where the time went since the last ask, in half percents of
 *                       the halves' time: FM, sample, single-cycle and model elements, modulation and reverb units, the
 *                       rest of the effects, the key scan, and all the voices (that core's); then (0.8.5 on) the chip's
 *                       speeds (main.c, chip_test: tenths of a cycle an operation, seven) */
#ifndef EVK_VERSION
#define EVK_VERSION 0, 9, 19                 /* (build.py --version sets it) */
#endif
static uint8_t page_buf[0x1000];
static uint32_t page_at = 0xFFFFFFFFu;
static void page_reply(uint32_t cmd, int status, uint32_t a);
enum { SWAP_HDR = 32u };
static uint8_t page_swapped;                    /* (0.9.19) a swapped wave ROM plays */
/* a whole swapped ROM at the tail's flash t, for the built-in ROM whose first part's CRC32 is head: its EKPR's bytes, 0 if not */
static uint32_t swap_valid(const uint8_t* t, uint32_t head)
{
    if (t[0] != 'E' || t[1] != 'K' || t[2] != 'S' || t[3] != 'W' || (t[4] | t[5] << 8) != 1) return 0;
    const uint32_t len = ota_rd32(t + 8), names = (uint32_t)(t[20] | t[21] << 8);
    if (len < 12u || (names != 0u && names != 124u * 10u) || len + names > TAIL_END - TAIL_AT - SWAP_HDR || ota_rd32(t + 16) != head) return 0;
    const uint8_t* r = t + SWAP_HDR + names;
    if (r[0] != 'E' || r[1] != 'K' || r[2] != 'P' || r[3] != 'R') return 0;
    return crc32(t + SWAP_HDR, names + len, 0) == ota_rd32(t + 12) ? len : 0;
}
static void page_tail_off(void)                 /* a write to the tail's flash: what played from it stops */
{
    if (page_swapped) { page_swapped = 0; page_swap(0); }
    if (tail_ok) { tail_ok = 0; page_tail(0); }
}
static void page_write(uint32_t cmd, const uint8_t* body, uint32_t n, uint32_t limit)
{
    const uint32_t off = ota_rd32(body), k = n - 4u, at = TAIL_AT + off;
    if (k > 512u || off + k > limit || at + k > TAIL_END) { page_reply(cmd, 1, off); return; }
    if (!PAGE_FLASH_OK) { page_reply(cmd, 3, off); return; }
    page_tail_off();
    const uint32_t sec = at & ~0xFFFu;
    if (sec != page_at) { page_at = sec; for (uint32_t i = 0; i < sizeof page_buf; ++i) page_buf[i] = 0xFF; }
    for (uint32_t i = 0; i < k; ++i) page_buf[at - sec + i] = body[4 + i];
    if (((at + k) & 0xFFFu) == 0 || off + k == limit) {
        const int rc = page_sector(sec, page_buf);
        page_at = 0xFFFFFFFFu;
        page_reply(cmd, rc ? 2 | (int)((uint32_t)(-rc) << 8) : 0, off);
    } else page_reply(cmd, 0, off);
}
static void page_reply(uint32_t cmd, int status, uint32_t a)
{
    uint8_t b[8] = {(uint8_t)status, (uint8_t)(status >> 8), 0, 0, 0, 0, 0, 0};
    ota_wr32(b + 4, a);
    ota_send_msg(cmd, b, 8);
}
static void page_service(uint32_t d)
{
    const uint32_t cmd = ota_dec[2], n = d - 7u;
    const uint8_t* body = ota_dec + 6;
    if (cmd == 0x70) {
        uint8_t b[32] = {'E', 'K', 'F', '1', EVK_VERSION, 0};      /* (0.9.17: the version from build.py; 0.9.13-0.9.16 said 0.9.12) */
        b[7] = (uint8_t)(tail_ok | (PAGE_FLASH_OK ? 2 : 0));
        if (page_swapped) { const uint8_t* t = (const uint8_t*)PAGE_TAIL_PTR; b[29] = 1; b[30] = t[6]; b[31] = t[7]; }
        ota_wr32(b + 8, PAGE_SPLIT); ota_wr32(b + 12, PAGE_TAIL_LEN); ota_wr32(b + 16, PAGE_TAIL_CRC); ota_wr32(b + 20, TAIL_AT);
        ota_wr32(b + 24, PAGE_FLASH_ID); b[28] = (uint8_t)PAGE_FLASH_MODE;
        ota_send_msg(0x70, b, 32);
    } else if (cmd == 0x71 && n >= 4u) {
        page_write(0x71, body, n, PAGE_TAIL_LEN);
    } else if (cmd == 0x77 && n >= 4u) {
        page_write(0x77, body, n, TAIL_END - TAIL_AT);
    } else if (cmd == 0x78) {
        page_tail_off();
        const uint32_t len = PAGE_FLASH_OK ? swap_valid((const uint8_t*)PAGE_TAIL_PTR, PAGE_HEAD_CRC) : 0u;
        if (len) { page_swapped = 1; tail_ok = 1; page_swap(1); }
        page_reply(0x78, len ? 0 : 1, 0);
    } else if (cmd == 0x72) {
        if (page_swapped) { page_swapped = 0; page_swap(0); }
        tail_ok = (uint8_t)page_tail_check();
        if (tail_ok) page_tail(1);
        page_reply(0x72, tail_ok ? 0 : 1, 0);
    } else if (cmd == 0x73 && n >= 6u) {
        uint32_t len; const uint8_t* p = page_space(body[0], &len);
        const uint32_t off = ota_rd32(body + 1), k = body[5] > 48u ? 48u : body[5];   /* (0.9.22: 48, was 32) */
        if (!p || off + k > len) { page_reply(0x73, 1, off); return; }
        ota_send_msg(0x73, p + off, k);
    } else if (cmd == 0x74 && n >= 5u) {
        uint32_t len; uint8_t* p = page_space(body[0], &len);
        const uint32_t off = ota_rd32(body + 1), k = n - 5u;
        if (!p || off + k > len) { page_reply(0x74, 1, off); return; }
        page_lock(1);
        for (uint32_t i = 0; i < k; ++i) p[off + i] = body[5 + i];
        page_lock(0);
        page_reply(0x74, 0, off);
    } else if (cmd == 0x76) {
#ifdef PAGE_LOAD
        uint8_t b[52] = {0};
        PAGE_LOAD(b);
        ota_send_msg(0x76, b, 52);
#else
        page_reply(0x76, 1, 0);
#endif
    } else if (cmd == 0x7B && n >= 1u) {
#ifdef PAGE_EDIT
        PAGE_EDIT(body, n);
#else
        page_reply(0x7B, 2, 0);
#endif
    } else if (cmd == 0x75) {
        page_commit();
        page_reply(0x75, 0, 0);
    }
}
