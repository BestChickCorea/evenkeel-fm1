/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 - the page's editor commands (evk_page.c's 0x7B), on the panel's own state (evkp_ui): the voice and
 * multi edit buffers read, written, stored and selected, the FM-1's notes to the page, its settings live. Included
 * by firmware/main.c, and by web/fm1_app.c (the emulator, which the installer page's tools then talk to). The
 * platform gives: fm1 (evkp_fm1), keys_out, keys_out_link, midi_out_link(), ota_send_msg(), page_reply(). */
static void page_edit(const uint8_t* b, uint32_t n)
{
    evkp_ui* const ui = &fm1.ui;
    const uint32_t off = n >= 3u ? (uint32_t)(b[1] | b[2] << 8) : 0u;
    if (b[0] == 0) { const uint8_t r[5] = {0, (uint8_t)ui->mem, (uint8_t)ui->k, (uint8_t)ui->edited, (uint8_t)ui->multi}; ota_send_msg(0x7B, r, 5); }
    else if (b[0] == 1 && n >= 4u) {
        const uint32_t k = b[3] > 48u ? 48u : b[3];
        if (off + k > sizeof ui->rec) { page_reply(0x7B, 1, off); return; }
        ota_send_msg(0x7C, ui->rec + off, k);
    } else if (b[0] == 2 && n >= 4u) {
        const uint32_t k = n - 3u;
        if (off < 1u || off + k > sizeof ui->rec || k > 48u) { page_reply(0x7B, 1, off); return; }
        for (uint32_t i = 0; i < k; ++i) ui->rec[off + i] = b[3 + i];
        evkp_ui_rec_changed(ui);
        page_reply(0x7B, 0, off);
    } else if (b[0] == 3 && n >= 2u && b[1] < 64u) { evkp_ui_store_to(ui, b[1]); page_reply(0x7B, 0, b[1]); }
    else if (b[0] == 4 && n >= 3u && b[1] < 3u && b[2] < 64u) { evkp_ui_select(ui, b[1], b[2]); page_reply(0x7B, 0, 0); }
    /* (0.9.23) the audition: the edit buffer written whole (its mode too), then played as a voice of its own */
    else if (b[0] == 5 && n >= 4u) {
        const uint32_t k = n - 3u;
        if (off + k > sizeof ui->rec || k > 48u) { page_reply(0x7B, 1, off); return; }
        for (uint32_t i = 0; i < k; ++i) ui->rec[off + i] = b[3 + i];
        page_reply(0x7B, 0, off);
    } else if (b[0] == 6) { evkp_ui_rec_replaced(ui); page_reply(0x7B, 0, 0); }
    /* (0.9.23) the multi: its edit buffer read, changed (played at once), stored, another taken in */
    else if (b[0] == 8) { const uint8_t r[5] = {0, (uint8_t)ui->mmem, (uint8_t)ui->mk, (uint8_t)ui->medited, (uint8_t)ui->multi}; ota_send_msg(0x7B, r, 5); }
    else if (b[0] == 9 && n >= 4u) {
        const uint32_t k = b[3] > 48u ? 48u : b[3];
        if (off + k > sizeof ui->mrec) { page_reply(0x7B, 1, off); return; }
        ota_send_msg(0x7C, ui->mrec + off, k);
    } else if (b[0] == 10 && n >= 4u) {
        const uint32_t k = n - 3u;
        if (off + k > sizeof ui->mrec || k > 48u) { page_reply(0x7B, 1, off); return; }
        for (uint32_t i = 0; i < k; ++i) ui->mrec[off + i] = b[3 + i];
        evkp_ui_mrec_changed(ui);
        page_reply(0x7B, 0, off);
    } else if (b[0] == 11 && n >= 2u && b[1] < 16u) { evkp_ui_store_multi_to(ui, b[1]); page_reply(0x7B, 0, b[1]); }
    else if (b[0] == 12 && n >= 3u && b[1] < 3u && b[2] < 16u) { evkp_ui_select_multi(ui, b[1], b[2]); page_reply(0x7B, 0, 0); }
    /* (0.9.24) the notes played on the FM-1 (its keys, the TRS jack) sent to the page, for its sequencer to record:
       [13 on] -> 0x7B status; off again when the USB link is new */
    else if (b[0] == 13 && n >= 2u) { keys_out = b[1] ? 1u : 0u; keys_out_link = midi_out_link(); page_reply(0x7B, 0, keys_out); }
    /* (0.9.26) the FM-1's settings (GLO, PLAY, the global rack: evkp_ui_settings) read and changed live, as the panel
       changes them: [15 off_lo off_hi n] -> 0x7C bytes; [16 off_lo off_hi bytes...] -> 0x7B status */
    else if (b[0] == 15 && n >= 4u) {
        const uint32_t k = b[3] > 48u ? 48u : b[3];
        if (off + k > sizeof ui->set) { page_reply(0x7B, 1, off); return; }
        ota_send_msg(0x7C, (const uint8_t*)&ui->set + off, k);
    } else if (b[0] == 16 && n >= 4u) {
        const uint32_t k = n - 3u;
        if (k > 48u || !evkp_ui_settings_write(ui, off, b + 3, k)) { page_reply(0x7B, 1, off); return; }
        page_reply(0x7B, 0, off);
    }
    else page_reply(0x7B, 1, 0);
}
