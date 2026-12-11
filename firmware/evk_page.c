/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the Evenkeel page's transfers, in the update's framing (ota.c: F0 pack7(00 59 cmd len24 body chk) F7),
 * with commands of its own. Included by firmware/main.c, and by firmware/tests/fm1sim.c (the FM-1 simulated on a
 * computer, which the page is tested against). The platform gives: page_space(), page_sector(), page_tail(),
 * page_tail_check(), page_lock(), page_commit(), PAGE_FLASH_OK, PAGE_SPLIT, PAGE_TAIL_LEN, PAGE_TAIL_CRC, tail_ok,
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
 *   0x76 load        -> 0x76: the busiest audio half of the last 0.1-0.2 s and since start (% of its time), the element
 *                       voice limits (FM, WM), the element voices in use (FM, WM), the cuts so far, flash ok;
 *                       the load test; then (0.8.4 on) where the time went since the last ask, in half percents of
 *                       the halves' time: FM, sample, single-cycle and model elements, modulation and reverb units, the
 *                       rest of the effects, the key scan, and all the voices (that core's); then (0.8.5 on) the chip's
 *                       speeds (main.c, chip_test: tenths of a cycle an operation, seven) */
#ifndef EVK_VERSION
#define EVK_VERSION 0, 9, 18                 /* (build.py --version sets it) */
#endif
static uint8_t page_buf[0x1000];
static uint32_t page_at = 0xFFFFFFFFu;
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
        ota_wr32(b + 8, PAGE_SPLIT); ota_wr32(b + 12, PAGE_TAIL_LEN); ota_wr32(b + 16, PAGE_TAIL_CRC); ota_wr32(b + 20, TAIL_AT);
        ota_wr32(b + 24, PAGE_FLASH_ID); b[28] = (uint8_t)PAGE_FLASH_MODE;
        ota_send_msg(0x70, b, 32);
    } else if (cmd == 0x71 && n >= 4u) {
        const uint32_t off = ota_rd32(body), k = n - 4u, at = TAIL_AT + off;
        if (k > 512u || off + k > PAGE_TAIL_LEN || at + k > TAIL_END) { page_reply(0x71, 1, off); return; }
        if (!PAGE_FLASH_OK) { page_reply(0x71, 3, off); return; }
        if (tail_ok) { tail_ok = 0; page_tail(0); }
        const uint32_t sec = at & ~0xFFFu;
        if (sec != page_at) { page_at = sec; for (uint32_t i = 0; i < sizeof page_buf; ++i) page_buf[i] = 0xFF; }
        for (uint32_t i = 0; i < k; ++i) page_buf[at - sec + i] = body[4 + i];
        if (((at + k) & 0xFFFu) == 0 || off + k == PAGE_TAIL_LEN) {
            const int rc = page_sector(sec, page_buf);
            page_at = 0xFFFFFFFFu;
            page_reply(0x71, rc ? 2 | (int)((uint32_t)(-rc) << 8) : 0, off);
        } else page_reply(0x71, 0, off);
    } else if (cmd == 0x72) {
        tail_ok = (uint8_t)page_tail_check();
        if (tail_ok) page_tail(1);
        page_reply(0x72, tail_ok ? 0 : 1, 0);
    } else if (cmd == 0x73 && n >= 6u) {
        uint32_t len; const uint8_t* p = page_space(body[0], &len);
        const uint32_t off = ota_rd32(body + 1), k = body[5] > 32u ? 32u : body[5];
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
    } else if (cmd == 0x75) {
        page_commit();
        page_reply(0x75, 0, 0);
    }
}
