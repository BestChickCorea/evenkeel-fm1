/* SPDX-License-Identifier: AGPL-3.0-or-later WITH LicenseRef-Evenkeel-FM1-JieLi-SDK-exception */
/* Evenkeel FM1 on the M-VAVE FM-1: the hardware around engine/evkp_fm1.c (the instrument the emulator page runs too).
 * Built on felucca-bsp (firmware/bsp, MPL-2.0): the chip (clock, interrupts, guards, flash, USB-MIDI, the update
 * entry), the FM-1's board (keys, encoders, LEDs, the MASTER pot, the screen, the audio codec).
 *
 *   audio      ALNK0 (I2S) half buffers of 128 frames at ~44.1 kHz, rendered in the audio interrupt
 *   TIMER5     10 kHz: the key scan, the millisecond clock, USB polled at 2 kHz (nests into the render)
 *   main loop  the panel (its controls, its frames, the lights), MIDI in, the flash, the update and the
 *              Evenkeel page's transfers
 *
 * Flash (1 MiB): [0x4000, 0x93000) the package (this app, the factory voices, the wave ROM's first part);
 * [0x93000, ...) the rest of the wave ROM, sent by the Evenkeel page after an install (until it comes, the waves
 * in it are silent); 0xE0000 the update's staging (the BSP's); [0xE5000, 0xFC800) the internal memory;
 * [0xFD000, 0xFF000) the settings (and until 0.9.24 the step sequencer's patterns). Two boots in a row that fail drop into UBOOT, where any
 * installer can put a firmware back. */
#include <stdint.h>
#define FELUCCA_CDC 0
#define FELUCCA_OTA 1
#define FELUCCA_USB_HOST 1   /* (0.9.18) GLO USB: Keyboard: a USB-MIDI controller through a powered hub */
#define FELUCCA_USB_HOST_RAW 0   /* (0.9.19) no raw input ring (256 B of RAM): the keyboard's notes go to the MIDI ring */
#ifndef EVK_ID
#define EVK_ID "FM-1_7073"                  /* the identity installers see (== the package's: fm1pkg.py --product) */
#endif
#define FELUCCA_ID EVK_ID
#define FELUCCA_USB_MANUFACTURER "Evenkeel"
#define FELUCCA_USB_PRODUCT "Evenkeel FM-1"   /* (the name the installers look for has "FM-1" in it) */
#define RING_PUBLISH() __asm__ volatile("" ::: "memory")
#include "fm1_time.h"
#include "fm1_sys.h"
#include "fm1_irq.h"
#include "fm1_guard.h"
#include "fm1_timer.h"
#include "fm1_input.h"
#include "fm1_adc.h"
#include "fm1_lcd_hw.h"
#include "fm1_audio.h"
#include "fm1_flash.h"
#include "fm1_flash_ext.h"
#include "fm1_perf.h"
#include "fm1_cpu1.h"
#include "fm1_clock.h"
#include "libc.c"
#include "usb.c"
#include "midi_uart.c"   /* (0.9.18) the TRS jack: MIDI in, always on */
#include "ota.c"
#include "../engine/evkp_fm1.h"

extern uint32_t _data_start[], _data_end[], _data_load[], _bss_start[], _bss_end[];
extern uint32_t _rt_start[], _rt_end[], _rt_load[];

/* ---------------------------------------------------------------- the sound data (firmware/sound.S) */
typedef struct {
    char magic[4];                           /* "EKSD" */
    uint32_t version, p1, p2, rom, romHead, romSplit, tailLen, tailCrc, romTotal;
} sound_hdr;
extern const sound_hdr evk_sound;             /* the blob: this header, Preset 1, Preset 2, the ROM's first part */
#define SOUND(off) ((const uint8_t*)&evk_sound + (off))
enum {
    TAIL_AT = 0x93000u, TAIL_END = 0xE0000u,
    INTERNAL_AT = 0xE5000u, STATE_AT = 0xFD000u, STATE_LEN = 0x2000u
};

/* ---------------------------------------------------------------- state */
static evkp_fm1 fm1;
static uint8_t internal[EVKP_VF_WIDE];
static uint8_t* images[EVKP_MEMS];
static const uint32_t sizes[EVKP_MEMS] = {EVKP_VF_WIDE, EVKP_VF_IMAGE, EVKP_VF_IMAGE};
/* the FM-1's two flash chips so far, kept as words in the app (volatile: the compiler would fold the second into
   the general test below, and The Firmware Hub looks for both IDs in the package) */
static const volatile uint32_t fl_known[2] = {0x856014u, 0xB36014u};
#define FL_JEDEC_OK(id) ((id) == fl_known[0] || (id) == fl_known[1])
static uint8_t flash_ok, muted;
static uint32_t flash_id, flash_mode;            /* what the flash check saw at start (the page shows them) */
static int32_t flash_rc;
static uint8_t bench[8];
static int clock_rc;                              /* fm1_clock_stock at start: 0 was stock, 1 set, -1 set but not read back */                          /* the load test: % idle, C4, C6, 4 notes, 8 notes; MHz / 2; done */                          /* the last flash write's result (0 good) */
static uint8_t tail_ok;
static volatile uint32_t voice_ticks, fx_wait_ticks;          /* the last half: the voices' time, then the wait for the effects */
static uint8_t fm_kernel_pc[3];
static uint8_t fx_pc[2], fx_cold[2];            /* the load test's effects at Full and Light (% of a half, a busy rack, this core) */
static uint32_t fm_report_at;                                  /* when to show them (ms from start; 0: done) */                                /* the load test: 4 notes' voice time with each FM loop */
static volatile uint32_t audio_win_ticks, audio_prev_ticks, audio_voice_sum;   /* the busiest half of this 32 and the last */
static volatile uint32_t audio_halves, audio_max_ticks, audio_heavy, audio_light, audio_cuts, audio_peak_ticks, fx_off_at;
static volatile uint32_t fx_light_at;              /* (0.9.7) when Auto took the effects to Light */
#define HALF_TICKS (128u * 544u)                /* a half buffer's time in TIMER4 ticks (24 MHz / 44,117.6 Hz) */
/* (volatile and not static: .noinit holds whatever the power-on left, and the compiler, seeing only the magic word ever
 * stored, cut the record down to a one-byte "seen" flag, so leftover RAM read as "failed twice" and every power-on
 * went to update mode: felucca-bsp#17, the same bug) */
volatile struct evk_bootguard { uint32_t magic, pending, failed; } bootguard __attribute__((section(".noinit")));

/* the matrix ids of the printed buttons and encoders (in the panel's order; measured on hardware by Felucca) */
static const uint8_t BTN_ID[EVKP_BTNS] = {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 0, 1};
static const uint8_t ENC_ID[EVKP_ENCS] = {0, 6, 1, 2, 3, 4, 5};    /* SELECT, PRESETS, ALGORITHM, KNOB 1-4 */

static uint32_t crc32(const uint8_t* p, uint32_t n, uint32_t c)
{
    c = ~c;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u))); }
    return ~c;
}

/* ---------------------------------------------------------------- audio */
#define HALF_FRAMES 128u
static int32_t abuf[2u * HALF_FRAMES * 2u] __attribute__((aligned(4)));
static void audio_lock(int on) { if (on) fm1_irq_mask(FM1_IRQ_ALNK0); else fm1_irq_unmask(FM1_IRQ_ALNK0); }

/* ---------------------------------------------------------------- the render, on one core or two */
/* A half: the voices into the group buffers, and the effects a half behind, from the groups the last half left
 * (one half more latency, 2.9 ms). With the second core (felucca-bsp's fm1_cpu1.h, as Felucca, Melodee and X0X run
 * it) the effects run there while this core does the voices, so the half costs the longer of the two, not their sum.
 * Some FM-1s' second core now and then reads RAM wrong: the job is checked (fm1_cpu1.h), its output too (finite, in
 * range), and any failure retires it for good (FM1_CPU1_FALLBACK: one core from then on, until power-off). */
static float grp[2][4][HALF_FRAMES], fxo[2][2][HALF_FRAMES];
static uint32_t pipe_n, fx_bad;
static uint8_t two_cores;
static void fx_job(uint32_t k)
{
    const float* const g[4] = {grp[k][0], grp[k][1], grp[k][2], grp[k][3]};
    evkp_fm1_render_fx(&fm1, g, fxo[k][0], fxo[k][1], (int)HALF_FRAMES);
}
/* Two cores share the voices too (0.8.8): the second core does the effects for the last half, then the notes
 * evkp_split_assign gives it (share: worth so much, an FM element 2, a sample element 1); this core the rest. The
 * render hook (synth.render) runs once a half (the arpeggiator's latch never splits it); the first
 * stretch of a half carries the effects job. share follows the two cores' times, half by half: the second core is
 * given more while it finishes first. Its output is checked as the effects' is (finite, in range); a failure retires
 * it, its notes go silent for that stretch and come back on this core. */
static float grp1[4][HALF_FRAMES];                  /* the second core's notes for the stretch */
static volatile int32_t job_fx = -1;                /* the effects' half for the next job, or -1 */
static volatile int job_n, job_failed;
static volatile uint32_t job_ticks;                 /* the second core's time this half (effects and notes) */
static int share;                                   /* what the second core's notes may be worth */
static uint32_t half_v0, half_v1, half_wait;        /* this half: this core's voices, the second's job, the wait */
static void (*volatile render_core)(evkp_synth*, float* const*, int, int) = evkp_render_groups_core;
static void (*volatile render_finish)(evkp_synth*, float* const*, int) = evkp_render_groups_finish;
static void (*volatile render_all)(evkp_synth*, float* const*, int) = evkp_render_groups;
static void core1_job(uint32_t arg)
{
    (void)arg;
    const uint32_t t0 = fm1_ticks();
    if (job_fx >= 0) fx_job((uint32_t)job_fx);
    float* const g1[4] = {grp1[0], grp1[1], grp1[2], grp1[3]};
    render_core(&fm1.synth, g1, job_n, 1);
    job_ticks += fm1_ticks() - t0;
}
static void dual_render(evkp_synth* s, float* const g[4], int n)
{
    const int fx = job_fx;
    if (!two_cores) {                               /* one core: everything here */
        if (fx >= 0) { job_fx = -1; fx_job((uint32_t)fx); }
        const uint32_t t0 = fm1_ticks();
        render_all(s, g, n);
        half_v0 += fm1_ticks() - t0;
        return;
    }
    evkp_split_assign(s, share);
    job_n = n;
    const int handed = fm1_cpu1_run(core1_job, 0);
    if (!handed) {                                  /* (it couldn't take it: all of it here) */
        job_fx = -1;
        if (fx >= 0) fx_job((uint32_t)fx);
        evkp_split_assign(s, 0);
        const uint32_t t0 = fm1_ticks();
        render_all(s, g, n);
        half_v0 += fm1_ticks() - t0;
        return;
    }
    const uint32_t t0 = fm1_ticks();
    render_core(s, g, n, 0);
    const uint32_t t1 = fm1_ticks();
    half_v0 += t1 - t0;
    int bad = fm1_cpu1_wait() != 0;
    half_wait += fm1_ticks() - t1;
    job_fx = -1;
    if (!bad) for (int c = 0; c < 4 && !bad; ++c) for (int i = 0; i < n; ++i) {
        const float v = grp1[c][i];
        if (!(v > -8.f && v < 8.f)) { bad = 1; break; }      /* (false for NaN too) */
    }
    if (bad) { job_failed = 1; for (int c = 0; c < 4; ++c) for (int i = 0; i < n; ++i) grp1[c][i] = 0.f; }
    for (int c = 0; c < 4; ++c) for (int i = 0; i < n; ++i) g[c][i] += grp1[c][i];
    render_finish(s, g, n);
}
static void render_half(void)
{
    const uint32_t cur = pipe_n & 1u, prev = cur ^ 1u;
    float* const g[4] = {grp[cur][0], grp[cur][1], grp[cur][2], grp[cur][3]};
    job_fx = (int32_t)prev; job_failed = 0; job_ticks = 0; half_v0 = half_wait = 0;
    fm1.synth.render = dual_render;
    evkp_fm1_render_voices(&fm1, g, (int)HALF_FRAMES);
    if (job_fx >= 0) { const int fx = job_fx; job_fx = -1; fx_job((uint32_t)fx); }   /* (no stretch took it) */
    half_v1 = job_ticks;
    voice_ticks = half_v0;                          /* this core's voices; and the wait for the second core after them */
    audio_voice_sum += voice_ticks;
    fx_wait_ticks = half_wait;
    int bad = job_failed;
    if (!bad) for (uint32_t i = 0; i < HALF_FRAMES; ++i) {
        const float l = fxo[prev][0][i], r = fxo[prev][1][i];
        if (!(l > -8.f && l < 8.f && r > -8.f && r < 8.f)) { bad = 1; break; }   /* (false for NaN too) */
    }
    if (bad) {
        for (uint32_t i = 0; i < HALF_FRAMES; ++i) fxo[prev][0][i] = fxo[prev][1][i] = 0;
        evkp_fx_reset(&fm1.fx);
        fx_bad++;
        if (two_cores && fm1_cpu1_on) fm1_cpu1_retire(FM1_CPU1_MISREAD);
    }
    if (!fm1_cpu1_on) { two_cores = 0; share = 0; }
    /* the share: the second core takes more while it finishes first (by more than a twentieth), less when this core
       waits for it */
    if (two_cores) {
        const int total = evkp_split_assign(&fm1.synth, share);
        if (half_v1 + half_v1 / 20u < half_v0 && share < total) share++;
        else if (half_wait > HALF_TICKS / 50u && share > 0) share--;
        if (share > total) share = total;
    }
    pipe_n++;
}
static const float* half_out(int ch) { return fxo[(pipe_n & 1u)][ch]; }   /* (after render_half: the half it finished) */

void fm1_alnk0_irq(void)                     /* via isr_alnk0 (bsp/chip/fm1_isr.S) */
{
    const uint8_t p = fm1_audio_pending();
    fm1_audio_ack_aux(p);
    if (!(p & FM1_AUDIO_HALF)) return;
    const uint32_t t0 = fm1_ticks();
    int32_t* o = &abuf[fm1_audio_free_half() * HALF_FRAMES * 2u];
    if (muted) { for (uint32_t i = 0; i < HALF_FRAMES * 2u; ++i) o[i] = 0; }
    else {
        render_half();
        const float* ol = half_out(0); const float* orr = half_out(1);
        for (uint32_t i = 0; i < HALF_FRAMES; ++i) {
            /* full scale at 2^22 (-6 dBFS of the codec's 24 bits, as Felucca), clipped at 2^23 */
            float l = ol[i] * 4194304.f, r = orr[i] * 4194304.f;
            l = l > 8388607.f ? 8388607.f : l < -8388607.f ? -8388607.f : l;
            r = r > 8388607.f ? 8388607.f : r < -8388607.f ? -8388607.f : r;
            o[2u * i] = (int32_t)l; o[2u * i + 1u] = (int32_t)r;
        }
    }
    fm1_audio_ack_half();
    audio_halves++;
    const uint32_t t = fm1_ticks() - t0;
    if (t > audio_max_ticks) audio_max_ticks = t;
    if (t > audio_peak_ticks) audio_peak_ticks = t;
    /* the load now: the busiest half of the last 32 to 64 (0.1 to 0.2 s), so the page's "now" falls when the load does */
    if (t > audio_win_ticks) audio_win_ticks = t;
    if ((audio_halves & 31u) == 0u) { audio_prev_ticks = audio_win_ticks; audio_win_ticks = 0; }
    /* the load, handled here in the interrupt at once: left to the main loop, an overload starves it (no key
     * releases, no load control, no watchdog: notes stuck, the sound breaking up, restarts). Over 80 % of a half's
     * time: first the effects go (the sound dry, about 40 % back), then the voices are cut, two of each kind at a time,
     * one cut per eight halves so the faded notes are gone before the next. Four halves in a row over their time:
     * everything stops (a hard silence), which always gives the main loop its turn. The main loop brings the effects
     * and the voices back after a quiet stretch. */
    static uint32_t cut_wait, over;
    if (cut_wait) cut_wait--;
    if (t >= HALF_TICKS) {
        if (++over >= 4u) { evkp_all_off(&fm1.synth); fm1.fxBypass = 1; fx_off_at = fm1_ms; over = 0; audio_cuts++; }
    } else over = 0;
    if (t > HALF_TICKS * 85u / 100u) {
        audio_heavy++; audio_light = 0;
        if (!muted && !cut_wait) {
            /* the effects go only when they are what's slow (one core, or the other core still busy after the
               voices); otherwise one sounding voice fades out (evkp_overload: the limit just under what's playing) */
            /* (0.8.9: the effects are the last to go. One core: a voice fades first, the effects only once one note's
               worth is all that's left; two: the second core's share of the notes comes down first) */
            const int fx_slow = two_cores ? (fx_wait_ticks > HALF_TICKS / 10u && share == 0)
                                          : (fm1.synth.limitFm <= 2 && fm1.synth.limitWm <= 2);
            /* (0.9.7) Effects quality Auto: the first step is the effects to Light (about 30 % less of their time on
               a busy rack, and the second core's room goes to the notes), before a voice or the effects go. The
               rack starts empty at Light (evkp_fx_quality clears it): a tail cut once, not the effects gone. */
            if (fm1.settings.fxQuality == 3 && !fm1.fxAutoLight && !fm1.fxBypass) {
                fm1.fxAutoLight = 1; evkp_fx_quality(&fm1.fx, EVKP_FX_LIGHT); fx_light_at = fm1_ms;
            }
            else if (fx_slow && !fm1.fxBypass) { fm1.fxBypass = 1; fx_off_at = fm1_ms; }
            else { evkp_overload(&fm1.synth); audio_cuts++; }
            cut_wait = 3u;                          /* (a steal fades over EVKP_STEAL_FADE samples, under a half) */
        }
    } else if (t < HALF_TICKS * 6u / 10u) audio_light++; else audio_light = 0;
}
extern void isr_alnk0(void);
/* silence before the flash is busy (the DMA keeps playing what's in the buffer) */
static void audio_quiet(int on)
{
    if (on && !muted) {
        muted = 1;
        /* (0.9.21) its three halves only once the audio interrupt runs: before fm1_irq_enable_all nothing plays yet */
        if (fm1_irq_live) { const uint32_t h = audio_halves; while (audio_halves - h < 3u) fm1_wdt_feed(); }
    }
    else if (!on) muted = 0;
}

/* ---------------------------------------------------------------- TIMER5: keys, time, USB */
void fm1_timer5_irq(void)
{
    static uint32_t sub, last, acc;
    const uint32_t t = fm1_ticks();
    fm1_timer5_ack();
    fm1_input_tick();
    evkp_prof[EVKP_P_KEYS] += fm1_ticks() - t;    /* (the scan: it nests into the render, so its time is inside theirs) */
    acc += t - last; last = t;
    while (acc >= 1000u * FM1_TICKS_PER_US) { acc -= 1000u * FM1_TICKS_PER_US; fm1_ms++; }
    if (++sub == 3u) { sub = 0; usb_poll(); uart_midi_poll(); }    /* (1.7 kHz at the 5 kHz scan; it was 2 kHz) */
}
extern void isr_timer5(void);

/* ---------------------------------------------------------------- the screen (ST7789 240 x 240) */
static void lcd_cmd(uint8_t c, const uint8_t* d, uint32_t n)
{
    static uint8_t buf[16];                     /* (the DMA reads RAM: the data copied out of flash) */
    fm1_lcd_send_cmd(c); fm1_lcd_wait(); fm1_lcd_deselect();
    if (!n) return;
    for (uint32_t i = 0; i < n; ++i) buf[i] = d[i];
    fm1_lcd_send_data(buf, n); fm1_lcd_wait(); fm1_lcd_deselect();
}
/* (0.9.28) M-VAVE's own panel set-up, in M-VAVE's order (FM1 Open app/board/lcd.inc display_setup[], as the fm1-dev
   wiki's Display page and fm1-base's lcd_panel send it): the newer FM-1s' panels show washed-out colours, no reds or
   nothing with only the short set-up (reset, 3A, 36, 21), the first FM-1s look the same with it. At M-VAVE's 12 MHz
   (baud 4), which Evenkeel has always used. The update loader keeps its short set-up (its screen is only progress). */
static const uint8_t kLcdGamma[14] = {0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44, 0x50, 0x08, 0x13, 0x13, 0x2D, 0x32};
static const struct { uint8_t cmd, n; uint8_t d[5]; } kLcdSetup[] = {
    {0xB2, 5, {0x0C, 0x0C, 0x0C, 0x00, 0x33}},  /* porch */
    {0xB7, 1, {0x56}},                          /* gate control */
    {0xBB, 1, {0x18}},                          /* VCOM */
    {0xC0, 1, {0x2C}},                          /* LCM control */
    {0xC2, 1, {0x01}},                          /* VDV/VRH enable */
    {0xC3, 1, {0x1F}},                          /* VRH */
    {0xC4, 1, {0x20}},                          /* VDV */
    {0xC6, 1, {0x0F}},                          /* frame rate, 60 Hz */
    {0xD0, 2, {0xA6, 0xA1}},                    /* power control 1 */
};
static void lcd_init(void)
{
    static const uint8_t colmod = 0x55, madctl = 0x00, oneLine = 0x00, bright = 0xFF;
    fm1_lcd_hw_init();
    fm1_lcd_baud(4);                            /* (12 MHz) */
    fm1_delay_ms(50);
    lcd_cmd(0x01, 0, 0); fm1_delay_ms(150);     /* SWRESET */
    lcd_cmd(0x28, 0, 0); fm1_delay_ms(100);     /* DISPOFF */
    lcd_cmd(0x11, 0, 0); fm1_delay_ms(120);     /* SLPOUT */
    for (uint32_t i = 0; i < sizeof kLcdSetup / sizeof kLcdSetup[0]; ++i) lcd_cmd(kLcdSetup[i].cmd, kLcdSetup[i].d, kLcdSetup[i].n);
    lcd_cmd(0xE0, kLcdGamma, 14);               /* gamma, positive */
    lcd_cmd(0xE1, kLcdGamma, 14);               /* and negative */
    lcd_cmd(0x36, &madctl, 1);                  /* top-left origin, RGB */
    lcd_cmd(0x3A, &colmod, 1);                  /* RGB565 */
    lcd_cmd(0xE7, &oneLine, 1);                 /* one data line */
    lcd_cmd(0x51, &bright, 1);                  /* brightness, full */
    lcd_cmd(0x21, 0, 0);                        /* INVON (IPS) */
    lcd_cmd(0x13, 0, 0);                        /* normal display */
}
static void lcd_window(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
    uint8_t a[4] = {0, (uint8_t)x, 0, (uint8_t)(x + w - 1u)};
    lcd_cmd(0x2A, a, 4);
    a[1] = (uint8_t)y; a[3] = (uint8_t)(y + h - 1u);
    lcd_cmd(0x2B, a, 4);
    lcd_cmd(0x2C, 0, 0);
}
/* the panel draws in strips of 8 rows (16 took 11.5 KB more, now the single-cycle copies' room); a strip goes out only when it changed (a hash of each kept) */
enum { STRIP = 8, NSTRIPS = EVKP_UI_H / STRIP };
static uint16_t strip_px[2][EVKP_UI_W * STRIP];
static uint32_t strip_hash[NSTRIPS];
static int strip_buf, strip_busy, strip_force = 1;
static void lcd_settle(void) { if (strip_busy) { fm1_lcd_wait(); fm1_lcd_deselect(); strip_busy = 0; } }
static void strip_emit(void* user, int y0, int rows, const uint16_t* px)
{
    (void)user;
    uint32_t h = 2166136261u;
    const uint32_t n = (uint32_t)rows * EVKP_UI_W;
    for (uint32_t i = 0; i < n; ++i) h = (h ^ px[i]) * 16777619u;
    const int s = y0 / STRIP;
    if (!strip_force && strip_hash[s] == h) return;
    strip_hash[s] = h;
    lcd_settle();
    uint16_t* out = strip_px[strip_buf];
    for (uint32_t i = 0; i < n; ++i) out[i] = (uint16_t)(px[i] << 8 | px[i] >> 8);   /* high byte first */
    lcd_window(0, (uint32_t)y0, EVKP_UI_W, (uint32_t)rows);
    fm1_lcd_send_data(out, n * 2u);
    strip_busy = 1;
    strip_buf ^= 1;
}
static uint16_t draw_px[EVKP_UI_W * STRIP];
static void screen_frame(void)
{
    fm1.ui.dirty |= strip_force;
    if (evkp_ui_draw_strips(&fm1.ui, draw_px, STRIP, strip_emit, 0)) strip_force = 0;
    lcd_settle();
}
/* a plain message, before the panel runs (and for the update) */
static void lcd_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    lcd_settle();
    for (uint32_t i = 0; i < w; ++i) strip_px[0][i] = (uint16_t)(c << 8 | c >> 8);
    lcd_window(x, y, w, h);
    for (uint32_t r = 0; r < h; ++r) { fm1_lcd_send_data(strip_px[0], w * 2u); fm1_lcd_wait(); fm1_lcd_deselect(); }
    strip_force = 1;
}

/* ---------------------------------------------------------------- the lights */
static void led_set(uint32_t id, int level, uint32_t now)
{
    for (uint32_t p = 0; p < FM1_NCOL; ++p)
        for (uint32_t r = 1; r < 5u; ++r)
            if (FM1_KEYMAP[r][p] == (int8_t)id) {
                const uint8_t b = (uint8_t)(1u << r);
                const int on = level == EVKP_LED_ON || (level == EVKP_LED_BLINK && ((now >> 8) & 1u));
                if (on) fm1_led[p] |= b; else fm1_led[p] &= (uint8_t)~b;
                if (level == EVKP_LED_DIM || level == EVKP_LED_BLINK) fm1_led_dim[p] |= b; else fm1_led_dim[p] &= (uint8_t)~b;
            }
}
static void leds(uint32_t now)
{
    const uint8_t* l = fm1.ui.leds;
    for (uint32_t b = 0; b < EVKP_BTNS; ++b) led_set(BTN_ID[b], l[b], now);
    for (uint32_t k = 0; k < EVKP_UI_KEYS; ++k) led_set(14u + k, l[EVKP_BTNS + k], now);
}

/* ---------------------------------------------------------------- flash */
static int flash_write_area(uint32_t at, const uint8_t* src, uint32_t n)   /* erase and write whole sectors */
{
    uint32_t took;
    for (uint32_t o = 0; o < n; o += 0x1000u) {
        fm1_wdt_feed();
        int rc = fl_erase4k(at + o, &took);
        if (rc) return -10 + rc;                     /* -11 range, -12 the flash busy with XIP, -13 not writable, -14 timeout */
        const uint32_t k = n - o > 0x1000u ? 0x1000u : n - o;
        rc = fl_write(at + o, src + o, k);
        if (rc) return -20 + rc;
    }
    return 0;
}
/* the kept state: version 2 (0.9.24) the settings alone; version 1 had the step sequencer's patterns (7236 bytes) after
   them, which a version 2 build reads past (its settings are where they were) */
typedef struct { char magic[4]; uint32_t version, internalCrc, len; evkp_ui_settings set; uint32_t crc; } state_t;
enum { STATE_V1_LEN = sizeof(state_t) + 7236u };
static state_t state;
static void save_internal(void)
{
    if (!flash_ok) return;
    audio_quiet(1);
    flash_write_area(INTERNAL_AT, internal, EVKP_VF_WIDE);
    audio_quiet(0);
}
static void save_state(void)
{
    if (!flash_ok) return;
    state.magic[0] = 'E'; state.magic[1] = 'K'; state.magic[2] = 'S'; state.magic[3] = 'T';
    state.version = 2; state.len = sizeof state;
    state.internalCrc = crc32(internal, EVKP_VF_WIDE, 0);
    state.set = fm1.ui.set;
    state.crc = crc32((const uint8_t*)&state, sizeof state - 4u, 0);
    audio_quiet(1);
    flash_write_area(STATE_AT, (const uint8_t*)&state, sizeof state);
    audio_quiet(0);
}
/* at boot: the internal memory and the settings as kept, or new ones (the factory voices, bank D empty) */
static int relevelled, relevel_save, fixed_sustain;      /* (0.9.2) the voices load_state relevelled, to store and to say */
static int load_state(void)
{
    const state_t* s = (const state_t*)FM1_XIP(STATE_AT);
    const uint8_t* in = (const uint8_t*)FM1_XIP(INTERNAL_AT);
    const int ok = flash_ok && s->magic[0] == 'E' && s->magic[1] == 'K' && s->magic[2] == 'S' && s->magic[3] == 'T' &&
                   (s->len == sizeof state || s->len == STATE_V1_LEN) &&
                   *(const uint32_t*)((const uint8_t*)s + s->len - 4u) == crc32((const uint8_t*)s, s->len - 4u, 0) &&
                   s->internalCrc == crc32(in, EVKP_VF_WIDE, 0);
    if (ok) {
        memcpy(internal, in, EVKP_VF_WIDE);
        evkp_fm1_settings(&fm1, &s->set);
        if (fm1.ui.set.levelled < 2) {
            const uint8_t* const pre[2] = {SOUND(evk_sound.p1), SOUND(evk_sound.p2)};
            const uint32_t presz[2] = {EVKP_VF_IMAGE, EVKP_VF_IMAGE};
            /* (0.9.2, once) Internal's copies of factory voices to the factory voices' 0.9.1 levels */
            if (!fm1.ui.set.levelled) relevelled = evkp_fm1_relevel_internal(internal, EVKP_VF_WIDE, pre, presz);
            /* (0.9.16, once) and their sustain fixed as the factory voices' were */
            fixed_sustain = evkp_fm1_fix_sustain_internal(internal, EVKP_VF_WIDE, pre, presz);
            fm1.ui.set.levelled = 2; evkp_fm1_settings(&fm1, &fm1.ui.set);
            relevel_save = 1;
        }
        return 1;
    }
    fm1.ui.set.levelled = 2;              /* (a fresh Internal is the factory voices as they are now) */
    memcpy(internal, SOUND(evk_sound.p1), EVKP_VF_IMAGE);
    evkp_fm1_widen_internal(internal);
    evkp_fm1_empty_slots(internal, 48, 16);
    return 0;
}
static int tail_check(void)
{
    if (!evk_sound.tailLen) return 1;
    if (!flash_ok || TAIL_AT + evk_sound.tailLen > TAIL_END) return 0;
    return crc32((const uint8_t*)FM1_XIP(TAIL_AT), evk_sound.tailLen, 0) == evk_sound.tailCrc;
}

/* ---------------------------------------------------------------- the update (ota.c hooks) */
static uint32_t ota_now_ms(void) { return fm1_ms; }
static void ota_idle(void) { fm1_wdt_feed(); }
static int ota_in_area(uint32_t off, uint32_t n) { return FL_IN(off, n, OTA_AREA, OTA_AREA + OTA_AREA_LEN); }
static int ota_erase(uint32_t off)
{
    uint32_t took;
    if (!ota_in_area(off, 0x1000u) || (off & 0xFFFu)) return -8;
    return fl_erase4k(off, &took);
}
static int ota_prog(uint32_t off, const void* p, uint32_t n) { return ota_in_area(off, n) ? fl_write(off, p, n) : -8; }
static int ota_fread(uint32_t off, void* p, uint32_t n)
{
    uint8_t* d = p;
    while (n) {
        const uint32_t k = n > 256u ? 256u : n, f = irq_save();
        const int rc = FL_FAR(fl_read_ram)(off, d, k);
        irq_restore(f);
        if (rc) return rc;
        off += k; d += k; n -= k;
    }
    return 0;
}
static void ota_show(uint32_t step, int32_t code)
{
    lcd_fill(0, 0, 240, 240, 0x0841);
    lcd_fill(20, 110, 200, 20, 0x2965);
    if (step < 9u) lcd_fill(20, 110, step * 200u / 6u, 20, 0xB43F);
    else lcd_fill(20, 110, 200, 20, code == 1 ? 0x3E73 : 0xF8C3);
}
static void ota_commit(const uint8_t* parm)
{
    bootguard.pending = 0; bootguard.failed = 0;
    usb_detach();
    fm1_delay_ms(30);
    fm1_enter_update(parm);
}
static void fm1_fault(const fm1_crash_t* c)
{
    (void)c;
    fm1_audio_stop();
    lcd_fill(0, 0, 240, 240, 0xF800);
    fm1_delay_ms(1500);
    fm1_reboot();
}

/* ---------------------------------------------------------------- the Evenkeel page's transfers (evk_page.c) */
static uint8_t* page_space(int s, uint32_t* len)
{
    switch (s) {
        case 0: *len = EVKP_VF_WIDE; return internal;
        case 1: *len = sizeof fm1.ui.set; return (uint8_t*)&fm1.ui.set;
        default: *len = 0; return 0;
    }
}
static int page_sector(uint32_t at, const uint8_t* buf)
{
    audio_quiet(1);
    const int rc = flash_write_area(at, buf, 0x1000u);
    audio_quiet(0);
    flash_rc = rc;
    return rc;
}
static void page_tail(int on)
{
    evkp_fm1_rom_tail(&fm1, on ? (const uint8_t*)FM1_XIP(TAIL_AT) : 0, evk_sound.romSplit);
    if (on) evkp_ui_message(&fm1.ui, "Sounds complete", "every wave plays", 1500);
}
static int page_tail_check(void) { return tail_check(); }
/* (0.9.19) a swapped wave ROM: its EKPR after the header at the tail's flash; the built-in ROM's first part (in the
   package) checked once, since the swapped ROM's entries may play from it */
static void page_swap(int on)
{
    const uint8_t* t = (const uint8_t*)FM1_XIP(TAIL_AT);
    const uint32_t names = (uint32_t)(t[20] | t[21] << 8);
    evkp_fm1_rom_swap(&fm1, on ? t + 32 + names : 0, on ? (uint32_t)(t[8] | t[9] << 8 | t[10] << 16 | (uint32_t)t[11] << 24) : 0u,
                      on && names ? (const char*)(t + 32) : 0);
    if (on) evkp_ui_message(&fm1.ui, "Your wave ROM", "plays", 1500);
}
static uint32_t head_crc(void)
{
    static uint32_t c; static uint8_t done;
    if (!done) { c = crc32((const uint8_t*)SOUND(evk_sound.rom), evk_sound.romSplit, 0); done = 1; }
    return c;
}
static void page_lock(int on) { audio_lock(on); }
static void page_commit(void)
{
    evkp_fm1_settings(&fm1, &fm1.ui.set);
    save_internal(); save_state();
    evkp_fm1_start(&fm1, evkp_ui_state(&fm1.ui));
}
#define PAGE_FLASH_OK flash_ok
#define PAGE_FLASH_ID flash_id
#define PAGE_FLASH_MODE flash_mode
/* ---------------------------------------------------------------- the chip's own speeds (0.8.5 on) */
/* Timed by TIMER4 (24 MHz: 15 of the CPU's 360 MHz cycles a tick), interrupts off. Measured through 0.9.3 (the
 * tests since retired, for the RAM they ran from): a float multiply-add in a chain 5.2 cycles, a 16-bit load from RAM
 * 6.8 (the same with the other core reading RAM flat out), a flash byte 7.1 cached and over 255 missing the cache,
 * int16 -> float -> int16 18.5.
 * chip[] (0.9.6 on): 0 and 1 the operators' sum (accAdd) an element, in tenths of a cycle, as C and under rep (0.9.4,
 * 0.9.5: the pan's loop a sample, whole cycles: 30 in C, 33 under rep once right); 2 the rep versions that matched C
 * bit for bit at the start (bit 1 the operators' sum; 0.9.5 bit 0 the pan); 3 those that then differed with the timer
 * nesting in (C kept for them); 4-5 0; 6 and 7 a 16-bit sum's element in the
 * compiler's loop and under rep, in runs of the longest count rep sums right (tenths). */
RAMFN static int32_t cb_sumc(const volatile int16_t* p, int n) { int32_t a = 0; for (int i = 0; i < n; ++i) a += p[i & 1023]; return a; }
RAMFN static int32_t cb_sumrep(const int16_t* p, int n)
{
    int32_t acc = 0, tmp;
    const int32_t two = 2;
    if (n <= 0) return 0;
    __asm__ volatile("rep %[n] {\n\t%[t] = h[%[p]++=%[two]] (s)\n\t%[a] = %[a] + %[t]\n\t}"
                     : [p] "+r"(p), [a] "+r"(acc), [t] "=&r"(tmp), [n] "+r"(n) : [two] "r"(two) : "memory");
    return acc;
}
static uint8_t chip_tenths[8];
/* (0.9.3) the longest count rep summed right, as a power of two (0: none of 16..1024 did) */
static uint8_t chip_rep_log2;
RAMFN static int32_t cb_sumrep_runs(const int16_t* p, int n, int run, int32_t (*f)(const int16_t*, int))
{
    int32_t a = 0;
    for (int i = 0; i < n; i += run) a += f(p + i, run);
    return a;
}
static volatile int32_t chip_sinki;
static uint32_t chip_tick(void) { return fm1_ticks(); }
/* (0.9.4) the engine's rep loops checked against its C at the start (and on only if they match), and timed; before
   the load test, so it runs as the voices will. Interrupts off: rep_check_nested checks them interrupted. */
static void rep_diagnose(void);
static void rep_check_start(void)
{
    uint32_t cC = 0, cR = 0;
    const uint32_t f = irq_save();
    const int ok = evkp_rep_check((void*)grp, chip_tick, &cC, &cR);
    for (uint32_t i = 0; i < sizeof grp / 4u; ++i) ((float*)(void*)grp)[i] = 0.f;
    irq_restore(f);
    chip_tenths[0] = (uint8_t)(cC > 255u ? 255u : cC); chip_tenths[1] = (uint8_t)(cR > 255u ? 255u : cR);
    chip_tenths[2] = (uint8_t)ok;
}
/* ... and again with the key scan's timer nesting into them (as it nests into the render), the audio held off a
   moment (its buffers as the scratch; then silence): 2 in chip[2] and C kept if they differed so */
static void rep_check_nested(void)
{
    const int start = evkp_rep_on;
    if (!start) return;
    audio_lock(1);
    if (two_cores && fm1_cpu1_on) fm1_cpu1_wait();
    int ok = start;
    for (int i = 0; i < 100 && ok; ++i) ok &= evkp_rep_check((void*)grp, 0, 0, 0);
    for (uint32_t i = 0; i < sizeof grp / 4u; ++i) ((float*)(void*)grp)[i] = 0.f;
    evkp_rep_on = ok;
    chip_tenths[3] = (uint8_t)(start & ~ok);     /* (the loops that matched alone but not with the scan nesting in) */
    audio_lock(0);
}
/* (0.9.5) why rep differed: small loops under rep against the same in C, each count 1..16 (the smallest that
   differed: 0 none), and how many times the loop ran for a count of 5 (by how far its pointer moved) */
static uint8_t rep_diag[8];
static volatile int dg_count_after;
RAMFN static int dg_copy(int32_t* d, const int32_t* s, int c)
{
    int32_t* const d0 = d; int32_t t;
    __asm__ volatile("rep %[c] {\n\t%[t] = [%[s]++=4]\n\t[%[d]++=4] = %[t]\n\t}" : [d] "+r"(d), [s] "+r"(s), [t] "=&r"(t), [c] "+r"(c) : : "memory");
    dg_count_after = c;
    return (int)(d - d0);
}
RAMFN static int dg_addin(int32_t* a, const int32_t* y, int c)
{
    int32_t* const a0 = a; int32_t t0, t1;
    __asm__ volatile("rep %[c] {\n\t%[t0] = [%[a]+0]\n\t%[t1] = [%[y]++=4]\n\t%[t0] = %[t0] + %[t1]\n\t[%[a]++=4] = %[t0]\n\t}"
                     : [a] "+r"(a), [y] "+r"(y), [t0] "=&r"(t0), [t1] "=&r"(t1), [c] "+r"(c) : : "memory");
    return (int)(a - a0);
}
RAMFN static int dg_add3(int32_t* o, const int32_t* a, const int32_t* y, int c)
{
    int32_t* const o0 = o; int32_t t0, t1;
    __asm__ volatile("rep %[c] {\n\t%[t0] = [%[a]++=4]\n\t%[t1] = [%[y]++=4]\n\t%[t0] = %[t0] + %[t1]\n\t[%[o]++=4] = %[t0]\n\t}"
                     : [o] "+r"(o), [a] "+r"(a), [y] "+r"(y), [t0] "=&r"(t0), [t1] "=&r"(t1), [c] "+r"(c) : : "memory");
    return (int)(o - o0);
}
RAMFN static int dg_fmul(uint32_t* o, const uint32_t* x, uint32_t k, int c)
{
    uint32_t* const o0 = o; uint32_t t;
    __asm__ volatile("rep %[c] {\n\t%[t] = [%[x]++=4]\n\t%[t] = %[t] * %[k] (f)\n\t[%[o]++=4] = %[t]\n\t}"
                     : [o] "+r"(o), [x] "+r"(x), [t] "=&r"(t), [c] "+r"(c) : [k] "r"(k) : "memory");
    return (int)(o - o0);
}
RAMFN static int dg_pan(uint32_t* o, const uint32_t* x, uint32_t go, uint32_t* gp, uint32_t d, int c)
{
    uint32_t* const o0 = o; uint32_t t0, t1, g = *gp;
    __asm__ volatile("rep %[c] {\n\t%[t0] = [%[x]++=4]\n\t%[t0] = %[t0] * %[go] (f)\n\t%[g] = %[d] + %[g] (f)\n\t"
                     "%[t0] = %[g] * %[t0] (f)\n\t%[t1] = [%[o]+0]\n\t%[t1] = %[t1] + %[t0] (f)\n\t[%[o]++=4] = %[t1]\n\t}"
                     : [x] "+r"(x), [o] "+r"(o), [g] "+r"(g), [t0] "=&r"(t0), [t1] "=&r"(t1), [c] "+r"(c) : [go] "r"(go), [d] "r"(d) : "memory");
    *gp = g;
    return (int)(o - o0);
}
static float dg_f(uint32_t u) { union { uint32_t u; float f; } v; v.u = u; return v.f; }
static uint32_t dg_u(float f) { union { uint32_t u; float f; } v; v.f = f; return v.u; }
static void rep_diagnose(void)
{
    /* (the halves' buffers as scratch: the audio hasn't started) */
    uint32_t* const A = (uint32_t*)(void*)grp, * const B = A + 20, * const X = A + 40, * const Y = A + 60, * const O = A + 80;
    int (*volatile copy)(int32_t*, const int32_t*, int) = dg_copy;
    int (*volatile addin)(int32_t*, const int32_t*, int) = dg_addin;
    int (*volatile add3)(int32_t*, const int32_t*, const int32_t*, int) = dg_add3;
    int (*volatile fmul)(uint32_t*, const uint32_t*, uint32_t, int) = dg_fmul;
    int (*volatile pan)(uint32_t*, const uint32_t*, uint32_t, uint32_t*, uint32_t, int) = dg_pan;
    uint32_t r = 777u;
    const uint32_t f = irq_save();
    for (int v = 0; v < 5; ++v) for (int c = 16; c >= 1; --c) {
        for (int t = 0; t < 20; ++t) {
            r = r * 1664525u + 1013904223u; X[t] = dg_u((float)(int32_t)r * (1.f / 2147483648.f));
            r = r * 1664525u + 1013904223u; Y[t] = dg_u((float)(int32_t)r * (1.f / 2147483648.f));
            if (v <= 2) { X[t] = r >> 3; Y[t] = (r * 2654435761u) >> 3; }
            A[t] = B[t] = Y[t] ^ 0x55u;
        }
        int ran = 0;
        const uint32_t k = dg_u(0.7f), dd = dg_u(0.001f);
        switch (v) {
            case 0: for (int t = 0; t < c; ++t) A[t] = X[t]; ran = copy((int32_t*)B, (const int32_t*)X, c); break;
            case 1: for (int t = 0; t < c; ++t) A[t] += X[t]; ran = addin((int32_t*)B, (const int32_t*)X, c); break;
            case 2: for (int t = 0; t < c; ++t) A[t] = Y[t] + X[t]; ran = add3((int32_t*)B, (const int32_t*)Y, (const int32_t*)X, c); break;
            case 3: for (int t = 0; t < c; ++t) A[t] = dg_u(dg_f(X[t]) * dg_f(k)); ran = fmul(B, X, k, c); break;
            case 4: { float g = 0.25f; for (int t = 0; t < c; ++t) { const float yv = dg_f(X[t]) * dg_f(k); g += dg_f(dd);
                        A[t] = dg_u(dg_f(A[t]) + yv * g); }
                      uint32_t gu = dg_u(0.25f); ran = pan(B, X, k, &gu, dd, c); if (gu != dg_u(g)) A[19] ^= 1u; break; }
        }
        for (int t = 0; t < 20; ++t) if (A[t] != B[t]) { rep_diag[v] = (uint8_t)c; break; }
        if (c == 5 && v == 4) rep_diag[5] = (uint8_t)ran;
        if (c == 5 && v == 0) { rep_diag[6] = (uint8_t)ran; rep_diag[7] = (uint8_t)dg_count_after; }   /* (the count register after) */
    }
    irq_restore(f);
    for (int t = 0; t < 100; ++t) A[t] = 0;
    (void)O;
}
static void chip_test(void)
{
    /* (the halves' buffers as scratch: the audio hasn't started) */
    int16_t* const buf = (int16_t*)(void*)grp[0];             /* 1032 of its 2048 int16 */
    for (int i = 0; i < 1032; ++i) buf[i] = (int16_t)(i * 37);
    /* (the RAM ones through pointers: a call from the flash can't reach the RAM) */
    int32_t (*volatile p_sumc)(const volatile int16_t*, int) = cb_sumc;
    int32_t (*volatile p_sumrep)(const int16_t*, int) = cb_sumrep;
    int32_t (*volatile p_runs)(const int16_t*, int, int, int32_t (*)(const int16_t*, int)) = cb_sumrep_runs;
    int rep_run = 0;
    for (int lg = 10; lg >= 4 && !rep_run; --lg) {
        const int c = 1 << lg;
        if (p_sumrep(buf, c) == p_sumc(buf, c) && p_sumrep(buf + 3, c) == p_sumc(buf + 3, c)) { rep_run = c; chip_rep_log2 = (uint8_t)lg; }
    }
    for (int k = 6; k < 8; ++k) {
        if (k == 7 && !rep_run) { chip_tenths[k] = 254; continue; }   /* (254: rep summed wrong at every count) */
        const uint32_t f = irq_save();
        const uint32_t t0 = fm1_ticks();
        if (k == 6) chip_sinki = p_sumc(buf, 1024); else chip_sinki = p_runs(buf, 1024, rep_run, p_sumrep);
        const uint32_t t = fm1_ticks() - t0;
        irq_restore(f);
        const uint32_t v = t * 150u / 1024u;
        chip_tenths[k] = (uint8_t)(v > 255u ? 255u : v);
    }
    for (uint32_t i = 0; i < sizeof grp / 4u; ++i) ((float*)(void*)grp)[i] = 0.f;   /* (the scratch back to silence) */
}
_Static_assert(sizeof grp >= EVKP_REP_SCRATCH, "the rep check's scratch");
/* the load report (0x76): the busiest half since the last report, as a share of the time it had */
static void page_load(uint8_t* b)
{
    const uint32_t peak = audio_win_ticks > audio_prev_ticks ? audio_win_ticks : audio_prev_ticks; audio_peak_ticks = 0;
    int fm = 0, wm = 0;
    for (int i = 0; i < EVKP_SLOTS; ++i) if (fm1.synth.elems[i].inUse) { if (i < EVKP_FM_SLOTS) fm++; else wm++; }
    b[0] = (uint8_t)(peak * 100u / HALF_TICKS > 255u ? 255u : peak * 100u / HALF_TICKS);
    b[1] = (uint8_t)(audio_max_ticks * 100u / HALF_TICKS > 255u ? 255u : audio_max_ticks * 100u / HALF_TICKS);
    b[2] = (uint8_t)fm1.synth.limitFm; b[3] = (uint8_t)fm1.synth.limitWm; b[4] = (uint8_t)fm; b[5] = (uint8_t)wm;
    b[6] = (uint8_t)(audio_cuts > 255u ? 255u : audio_cuts); b[7] = (uint8_t)(flash_ok);
    for (int i = 0; i < 8; ++i) b[8 + i] = bench[i];
    /* where the time went since the last ask: each part's share of the halves' time, in half percents (0.8.4 on) */
    static uint32_t halves0;
    const uint32_t h = audio_halves - halves0; halves0 = audio_halves;
    uint32_t p[EVKP_P_N];
    for (int i = 0; i < EVKP_P_N; ++i) { p[i] = evkp_prof[i]; evkp_prof[i] = 0; }
    p[EVKP_P_FX] -= p[EVKP_P_FX] > p[EVKP_P_FXMOD] + p[EVKP_P_FXREV] ? p[EVKP_P_FXMOD] + p[EVKP_P_FXREV] : p[EVKP_P_FX];   /* the rack's own */
    /* (in 32 bits: half a percent of the halves' time is HALF_TICKS / 200 ticks a half; no 64-bit multiplies, after
       felucca-bsp's docs/CPU.md) */
    const uint32_t unit = (h ? h : 1u) * (HALF_TICKS / 200u);
    for (int i = 0; i < EVKP_P_N; ++i) { const uint32_t v = p[i] / unit; b[16 + i] = (uint8_t)(v > 255u ? 255u : v); }
    { const uint32_t v = audio_voice_sum / unit; b[16 + EVKP_P_N] = (uint8_t)(v > 255u ? 255u : v); audio_voice_sum = 0; }
    for (int k = 0; k < 8; ++k) b[17 + EVKP_P_N + k] = chip_tenths[k];   /* (0.8.6 on: the chip's speeds, chip_test's order) */
    /* (0.8.9 on) the effects off for the load (bit 0), two cores now (bit 1), why the second was given up (the rest:
       FM1_CPU1_*); the second core's deepest stack, in 32 bytes */
    b[34] = (uint8_t)((fm1.fxBypass ? 1u : 0u) | (two_cores ? 2u : 0u) | (uint32_t)(fm1_cpu1_gave_up << 2) |
                      (fm1.fxAutoLight ? 0x80u : 0u));      /* (0.9.7: bit 7 Auto's Light) */
    { const uint32_t u = fm1_cpu1_stack_used() / 32u; b[35] = (uint8_t)(u > 255u ? 255u : u); }
    b[36] = chip_rep_log2;                                /* (0.9.3 on) */
    b[37] = 2;                                            /* (chip[] 0-5 as chip_test says: 1 0.9.4-0.9.5, 2 0.9.6 on) */
    for (int k = 0; k < 8; ++k) b[38 + k] = rep_diag[k];  /* (0.9.5 on: rep_diagnose) */
    /* (0.9.10 on) inside the whole-number FM element, in half percents of the halves' time (evkp_prof_fm's order) */
    {   /* (0.9.11: each core's own counts, never cleared: the difference from the last look) */
        static uint32_t last[2][EVKP_PF_N];
        for (int i = 0; i < EVKP_PF_N; ++i) {
            uint32_t d = 0;
            for (int c = 0; c < 2; ++c) { const uint32_t now = evkp_prof_fm[c][i]; d += now - last[c][i]; last[c][i] = now; }
            const uint32_t v = d / unit; b[46 + i] = (uint8_t)(v > 255u ? 255u : v);
        }
    }
}
#define PAGE_LOAD page_load
#define PAGE_SPLIT evk_sound.romSplit
#define PAGE_TAIL_LEN evk_sound.tailLen
#define PAGE_TAIL_CRC evk_sound.tailCrc
#define PAGE_TAIL_PTR FM1_XIP(TAIL_AT)
#define PAGE_HEAD_CRC head_crc()
/* (0.9.22) the page's editor (evk_page.c 0x7B): the panel's edit buffer, changed from the page */
static void page_reply(uint32_t cmd, int status, uint32_t a);
/* (0.9.24) the FM-1's notes to the page (page command 0x7B op 13): a USB-MIDI event packet, cable 0 */
static uint8_t keys_out;
static uint32_t keys_out_link;
static void keys_send(int st, int d1, int d2)
{
    if (!keys_out || keys_out_link != midi_out_link()) return;
    (void)midi_out_try((uint32_t)(st >> 4) | (uint32_t)st << 8 | (uint32_t)(d1 & 127) << 16 | (uint32_t)(d2 & 127) << 24);
}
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
#define PAGE_EDIT page_edit
#include "evk_page.c"

/* ---------------------------------------------------------------- the load test, at start */
/* Before the audio starts: the current voice rendered for a few halves idle, with one note low and high, and with 4
 * and 8 notes, each timed against a half's time (TIMER4), and the clock measured against TIMER4. Shown on the screen
 * and kept for the page (0x76). The FM-1's real numbers, for the voice limits and the engine's costs. */
static uint32_t bench_halves(int n)
{
    uint32_t worst = 0;
    for (int i = 0; i < n; ++i) {
        fm1_wdt_feed();
        const uint32_t t0 = fm1_ticks();
        render_half();
        const uint32_t t = fm1_ticks() - t0;
        if (i >= 2 && t > worst) worst = t;   /* (the first halves start the notes) */
    }
    const uint32_t pc = worst * 100u / HALF_TICKS;
    return pc > 255u ? 255u : pc;
}
static void bench_notes(const uint8_t* k, int n, int on) { for (int i = 0; i < n; ++i) evkp_fm1_midi(&fm1, on ? 0x90 : 0x80, k[i], on ? 100 : 0); }
static char* bput(char* o, const char* s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char* bnum(char* o, uint32_t v) { char t[12]; int n = 0; do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v); while (n) *o++ = t[--n]; *o = 0; return o; }
static void load_test(void)
{
    static const uint8_t lo[1] = {60}, hi[1] = {84}, four[4] = {60, 64, 67, 72}, eight[8] = {60, 64, 67, 72, 76, 79, 84, 88};
    rep_check_start();
    uint32_t c0 = fm1_perf_cycles(); const uint32_t t0 = fm1_ticks();
    bench[0] = (uint8_t)bench_halves(12);
    const uint32_t dc = fm1_perf_cycles() - c0, dt = fm1_ticks() - t0;
    (void)dc; (void)dt;
    /* the clock as found and now (0 was stock, 1 set to stock, 2 set but not read back), the supplies' levels */
    bench[5] = (uint8_t)((clock_rc < 0 ? 2 : clock_rc) | (fm1_clock_is_stock() ? 4 : 0) | (fm1_vdc14() << 4));
    bench_notes(lo, 1, 1); bench[1] = (uint8_t)bench_halves(12); bench_notes(lo, 1, 0); evkp_all_off(&fm1.synth);
    bench_notes(hi, 1, 1); bench[2] = (uint8_t)bench_halves(12); bench_notes(hi, 1, 0); evkp_all_off(&fm1.synth);
    {   /* the FM loops (evkp.c: 0 sample by sample, 1 an operator at a time, 2 the same in whole numbers), each timed
           on 4 notes by this core's voice time alone; the fastest is kept */
        int best = 1; uint32_t bestT = 0xFFFFFFFFu;
        for (int k = 0; k < 3; ++k) {
            fm1.synth.fmBlock = (int8_t)k;
            bench_notes(four, 4, 1);
            uint32_t worst = 0;
            for (int i = 0; i < 12; ++i) { fm1_wdt_feed(); render_half(); if (i >= 2 && voice_ticks > worst) worst = voice_ticks; }
            bench_notes(four, 4, 0); evkp_all_off(&fm1.synth);
            const uint32_t pc = worst * 100u / HALF_TICKS;
            fm_kernel_pc[k] = (uint8_t)(pc > 255u ? 255u : pc);
            if (worst < bestT) { bestT = worst; best = k; }
        }
        fm1.synth.fmBlock = (int8_t)best;
    }
    bench_notes(four, 4, 1); bench[3] = (uint8_t)bench_halves(12);
    {   /* the effects at Full and Light: a busy rack (Symphonic, Chorus, Rev Hall, Early Ref 2) on the 4 notes' last
           half, timed alone on this core; then the voice's own effects and the quality set back */
        static const uint8_t rack[29] = {1, 3, 50, 100, 40, 60, 30, 20, 1, 50, 100, 40, 60, 30, 20, 1, 50, 100, 40, 30, 50, 17, 50, 100, 40, 30, 50, 0, 0};
        const uint32_t k = (pipe_n & 1u) ^ 1u;     /* (the half render_half finished last) */
        for (int q = 0; q < 2; ++q) {
            evkp_fx_quality(&fm1.fx, q); evkp_fx_set(&fm1.fx, rack);
            uint32_t worst = 0, first = 0;
            for (int i = 0; i < 12; ++i) { fm1_wdt_feed(); const uint32_t t0 = fm1_ticks(); fx_job(k); const uint32_t t = fm1_ticks() - t0; if (!i) first = t; if (i >= 2 && t > worst) worst = t; }
            const uint32_t pc = worst * 100u / HALF_TICKS, pc0 = first * 100u / HALF_TICKS;
            fx_pc[q] = (uint8_t)(pc > 255u ? 255u : pc);
            fx_cold[q] = (uint8_t)(pc0 > 255u ? 255u : pc0);     /* (the first time: its code not in the flash's cache) */
        }
        evkp_fm1_fx_refresh(&fm1);
        evkp_fx_quality(&fm1.fx, evkp_fm1_fx_quality_now(&fm1)); evkp_fx_reset(&fm1.fx);
    }
    bench_notes(four, 4, 0); evkp_all_off(&fm1.synth);
    bench_notes(eight, 8, 1); bench[4] = (uint8_t)bench_halves(12); bench_notes(eight, 8, 0); evkp_all_off(&fm1.synth);
    bench[6] = 1;
    bench[7] = (uint8_t)((two_cores ? 2 : 1) | (fm1_sysvdd() << 4));
    evkp_fx_reset(&fm1.fx);
    static char t2[32]; char* o = t2;      /* "idle/C4/C6/4 notes/8 notes" in %, then the clock */
    for (int i = 0; i < 5; ++i) { if (i) o = bput(o, "/"); o = bnum(o, bench[i]); }
    o = bput(o, two_cores ? " 2c " : " 1c ");
    o = bput(o, fm1_clock_is_stock() ? "360" : "?"); o = bput(o, clock_rc == 1 ? "*" : "");
    o = bput(o, " F"); o = bnum(o, (uint32_t)fm1.synth.fmBlock);
    static const char t1[] = "Load test (%)";
    evkp_ui_message(&fm1.ui, t1, t2, 20000);
    chip_test();
    fm_report_at = 20500u;                      /* then the effects' times (the main loop shows them) */
}
/* (0.9.13) the start without the load test: only the engine's rep loops checked against its C (a few ms, silent), and
   the FM loop every FM-1 so far measured fastest (0.9.4-0.9.12's load test: the whole-number loop, 2) */
static void quick_start(void)
{
    rep_check_start();
    fm1.synth.fmBlock = 2;
}
static void fm_report(void)
{
    static char t[40]; char* o = t;
    o = bput(o, "Full "); o = bnum(o, fx_pc[0]); o = bput(o, " ("); o = bnum(o, fx_cold[0]); o = bput(o, ")  Light ");
    o = bnum(o, fx_pc[1]); o = bput(o, " ("); o = bnum(o, fx_cold[1]); o = bput(o, ")");
    evkp_ui_message(&fm1.ui, "Effects, a busy rack (%)", t, 15000);
}
static uint32_t chip_report_at;
static void chip_report(void)
{
    static char t[40]; char* o = t;      /* (chip_test: tenths of a cycle, the flash miss in whole cycles) */
    for (int k = 0; k < 8; ++k) { if (k) o = bput(o, " "); o = bnum(o, chip_tenths[k]); }
    evkp_ui_message(&fm1.ui, "Chip (0.9.12)", t, 20000);
}

/* ---------------------------------------------------------------- the main loop */
static void app_main(void)
{
    {
        const uint32_t f = irq_save();
        flash_mode = (SFC_CON >> 8) & 0xFu;
        flash_id = FL_FAR(fl_jedec_ram)();
        /* the stock part is 85 60 14 (Puya P25Q80, 1 MiB); the units sold since autumn 2026 have B3 60 14 (UC25HQ80, the
           same size and commands); any other standard SPI NOR of 1 MiB or more works the same in the first 1 MiB.
           (0.9.15: both IDs named, as The Firmware Hub looks for them) */
        const uint32_t mfr = flash_id >> 16;
        flash_ok = FL_JEDEC_OK(flash_id) || (mfr != 0u && mfr != 0xFFu && fm1_flash_size_from_jedec(flash_id) >= 0x100000u);
        irq_restore(f);
    }
    if (flash_ok) { fl_plain_window_init(); ota_boot_cleanup(); }
    /* (0.9.19) the codec clocked first, playing zeros (the DMA loops abuf; its interrupt waits for fm1_irq_enable_all):
       started after the screen and the voices, hundreds of ms later, its first clocks could pop even at MASTER 0
       (fm1-base 85fb705, fm1-loom#101; the idea from JamesOS) */
    for (uint32_t i = 0; i < sizeof abuf / 4u; ++i) abuf[i] = 0;
    fm1_audio_init(abuf, HALF_FRAMES * 2u, isr_alnk0, 3);
    lcd_init();
    lcd_fill(0, 0, 240, 240, 0x0841);
    lcd_cmd(0x29, 0, 0);                        /* DISPON, after the clear (M-VAVE's order) */
    fm1_lcd_backlight(1);

    /* (0.9.28) keys held at power-on, read before any voice, setting or sound loads (so none of them can stop it; the
       fm1-dev wiki's key-held rescue, OCT- as SLOOP, ORBIT and Dinghy have it):
       OCT-: the chip's update mode (its mask-ROM UBOOT), where any installer or the rescue script finds the FM-1;
       OCT+: a safe start: the settings' defaults (the saved ones kept, unless one is changed), one core, the factory
       wave ROM, Preset 1 A1. Power off to leave it */
    fm1_input_init();
    for (uint32_t i = 0; i < 11u * 10u; ++i) { fm1_input_tick(); fm1_delay_us(300); }
    const uint32_t held = fm1_in.buttons;
    if (held & (1u << FM1_BTN_OCT_DOWN)) { bootguard.pending = 0; bootguard.failed = 0; fm1_enter_uboot(); }
    const int safe = (held & (1u << FM1_BTN_OCT_UP)) != 0;

    images[0] = internal;
    images[1] = (uint8_t*)SOUND(evk_sound.p1);
    images[2] = (uint8_t*)SOUND(evk_sound.p2);
    fm1.lock = audio_lock;
    fm1.noteOut = keys_send;               /* (0.9.24) */
    evkp_fm1_init(&fm1, 24000000.f / 544.f, SOUND(evk_sound.rom), evk_sound.romSplit, images, sizes, draw_px);
    evkp_set_rom_tail(&fm1.synth, 0, evk_sound.romSplit);
    const int kept = safe ? 0 : load_state();
    tail_ok = (uint8_t)tail_check();
    if (tail_ok && evk_sound.tailLen) evkp_set_rom_tail(&fm1.synth, (const uint8_t*)FM1_XIP(TAIL_AT), evk_sound.romSplit);
    else if (!safe && flash_ok && swap_valid((const uint8_t*)FM1_XIP(TAIL_AT), head_crc())) {
        /* (0.9.19) a swapped wave ROM in the tail's flash */
        const uint8_t* t = (const uint8_t*)FM1_XIP(TAIL_AT);
        const uint32_t names = (uint32_t)(t[20] | t[21] << 8);
        evkp_set_rom_swap(&fm1.synth, t + 32 + names, (uint32_t)(t[8] | t[9] << 8 | t[10] << 16 | (uint32_t)t[11] << 24));
        fm1.ui.h.rom = fm1.synth.romSwap; fm1.ui.h.romBytes = fm1.synth.romSwapBytes;
        fm1.ui.h.waveNames = names ? (const char*)(t + 32) : 0;
        page_swapped = 1; tail_ok = 1;
    }
    evkp_fm1_start(&fm1, kept ? (fm1.ui.set.lastMem % 3u) * 64 + (fm1.ui.set.lastK & 63u) : 64);   /* (64: Preset 1 A1) */
    /* the second core: at power-on, before the audio and the timers (the start that works) */
    fm1_cpu1_bar_build(0x00080000u);                /* a new build may try two cores again after a bar */
    two_cores = !safe && fm1_cpu1_start() == 0;
    if (!tail_ok) evkp_ui_message(&fm1.ui, "Sounds not all here", "open the Evenkeel page", 6000);
    if (safe) evkp_ui_message(&fm1.ui, "Safe mode", "power off to leave", 8000);
    quick_start();

    fm1_input_init();
    fm1_in.buttons = held; fm1_in.pressed = fm1_in.released = 0;   /* (a key still held from power-on: no press) */
    fm1_adc_init();
    usb_start();
    uart_midi_init();                         /* (before TIMER5: PORTH read-modify-write) */
    fm1_timer5_start(isr_timer5, 4);          /* above the audio: the scan and USB nest into the render */
    FM1_T5_PRD = 1200u;                       /* 5 kHz, not the BSP's 10 (0.8.6): the scan took 5 % of every half;
                                                 a frame of the 11 columns is now 455 Hz, still far past a finger */
    fm1_guard_lock_top();
    fm1_irq_enable_all();
    rep_check_nested();

    uint32_t notes = 0, boots_ok = 0, last_pot = 0, last_change = 0, dirty = 0;
    int pot = -1;
    for (;;) {
        const uint32_t now = fm1_ms;
        fm1_wdt_feed();
#if FELUCCA_USB_HOST
        usb_host_task(now);                         /* (0.9.18) before usb_retry, as the BSP asks (docs/USB_HOST.md) */
#endif
        usb_retry(now);
#if FELUCCA_USB_HOST
        /* (0.9.18) GLO's USB port: Keyboard makes the port the host of a USB-MIDI keyboard (through a powered hub: the
           port gives no power). Every power-on starts as the computer's device; Keyboard takes over 3 s later only if no
           computer has set the FM-1 up by then, so the Evenkeel page and an update always find it with a computer */
        {
            static uint8_t decided, was;
            const uint8_t want = (fm1.ui.set.access & EVKP_ACCESS_USBKEYS) != 0;
            if (want != was) {
                was = want;
                if (decided) {
                    usb_host_switch(want);
                    if (!want) evkp_ui_message(&fm1.ui, "USB port: Computer", "", 1500);
                }
            }
            if (!decided && now > 3000u) {
                decided = 1;
                if (want && usb.config) evkp_ui_message(&fm1.ui, "USB: a computer is here", "Keyboard mode waits", 3000);
                else if (want) usb_host_switch(1);
            }
            switch (usb_host_message()) {
                case UH_MSG_ON: evkp_ui_message(&fm1.ui, "USB port: Keyboard", "through a powered hub", 2500); break;
                case UH_MSG_MIDI: evkp_ui_message(&fm1.ui, "USB keyboard here", "", 1500); break;
                case UH_MSG_NOMIDI: evkp_ui_message(&fm1.ui, "USB: not a MIDI device", "", 2500); break;
                case UH_MSG_LOW: evkp_ui_message(&fm1.ui, "USB: can't use that one", "a low-speed device", 2500); break;
                case UH_MSG_LOST: evkp_ui_message(&fm1.ui, "USB keyboard gone", "", 1500); break;
                default: break;
            }
        }
#endif
        if (usb.uboot_req) { usb_detach(); fm1_enter_uboot(); }
        /* the installer's handshake, and the page's transfers in the same framing */
        const uint32_t d = ota_service();
        if (d >= 7u && ota_dec[2] >= 0x70u && ota_dec[2] <= 0x7Bu) page_service(d);
        if (usb.ota_req) {
            usb.ota_req = 0;
            /* not tied to the flash check: an update must stay possible (its own writes report their failures) */
            audio_quiet(1); if (flash_ok && dirty) { save_state(); dirty = 0; } ota_session(); audio_quiet(0);
            strip_force = 1;
        }
        if (!boots_ok && now > 2000u) { boots_ok = 1; bootguard.pending = 0; bootguard.failed = 0; }
        if (fm_report_at && now > fm_report_at) { fm_report_at = 0; fm_report(); chip_report_at = now + 15500u; }
        if (relevel_save && now > 3000u && !notes && evkp_active_elements(&fm1.synth, 0, 0) == 0) {
            /* (0.9.2 / 0.9.16, once: the audio running, so the flash can be written; in silence, as 0.9.14's saves) */
            relevel_save = 0;
            save_internal(); save_state();
            static char t[40]; char* o = t;
            if (fixed_sustain) { o = bnum(o, (uint32_t)fixed_sustain); o = bput(o, fixed_sustain == 1 ? " voice" : " voices"); evkp_ui_message(&fm1.ui, "Internal: sustains fixed", t, 4000); }
            else if (relevelled) { o = bnum(o, (uint32_t)relevelled); o = bput(o, relevelled == 1 ? " voice" : " voices"); evkp_ui_message(&fm1.ui, "Internal: new levels", t, 4000); }
        }
        if (chip_report_at && now > chip_report_at) { chip_report_at = 0; chip_report(); }

        /* the controls */
        uint32_t released;
        const uint32_t pressed = fm1_input_edges(&released);
        for (uint32_t b = 0; b < EVKP_BTNS; ++b) {
            if ((pressed >> BTN_ID[b]) & 1u) evkp_ui_button(&fm1.ui, (int)b, 1);
            if ((released >> BTN_ID[b]) & 1u) evkp_ui_button(&fm1.ui, (int)b, 0);
        }
        const uint32_t nn = fm1_in.notes, ch = nn ^ notes;
        if (ch) for (uint32_t k = 0; k < EVKP_UI_KEYS; ++k) if ((ch >> k) & 1u) evkp_ui_key(&fm1.ui, (int)k, (nn >> k) & 1u ? 100 : 0);
        notes = nn;
        for (uint32_t e = 0; e < EVKP_ENCS; ++e) { const int32_t s = fm1_enc_take(ENC_ID[e]); if (s) evkp_ui_encoder(&fm1.ui, (int)e, s); }
        if (now - last_pot >= 40u) {
            last_pot = now;
            const int v = (int)(fm1_adc_read(FM1_ADC_MASTER) * 127 / 1023);
            /* (0.9.17) the battery, every 2 s: its divider on PB1 (ADC ch3, fm1_adc.h), smoothed. The scale is the
               stock firmware's, as fm1-x0x (Charles Vestal, GPL-3.0), Melodee and dxsloop use it: 591 and over full,
               561 two thirds, 531 a third, under that empty; the percentage runs straight between them (501: 0).
               There's no charging line: with a USB host the FM-1 is on USB power (the top bar says so). FLOW shows
               the raw reading */
            static uint32_t last_bat; static int bat_avg;
            if (now - last_bat >= 2000u || !last_bat) {
                last_bat = now ? now : 1u;
                const int b = fm1_adc_read(FM1_ADC_BATT);
                if (b > 0) {
                    bat_avg = bat_avg ? (bat_avg * 3 + b + 2) / 4 : b;
                    int pc = (bat_avg - 501) * 100 / 90;
                    pc = pc < 0 ? 0 : pc > 100 ? 100 : pc;
                    evkp_ui_battery(&fm1.ui, usb.config && !usb.suspended ? 101 : pc, bat_avg);   /* (101: on USB power) */
                }
            }
            if (pot < 0 || v > pot + 2 || v < pot - 2) { pot = v;   /* (0.9.14: 2 either way, the knob's wobble ignored) */ evkp_ui_master(&fm1.ui, v); }
        }
        /* MIDI in (USB, the TRS jack (0.9.18); the ring usb.c and midi_uart.c fill) */
        while (mi_r != mi_w) {
            const uint32_t pkt = midi_in_q[mi_r % MQ], src = midi_in_source[mi_r % MQ];
            mi_r++;
            const uint32_t st = (pkt >> 8) & 0xFFu;
            if (st >= 0x80u && st < 0xF0u) {
                evkp_fm1_midi(&fm1, (int)st, (int)((pkt >> 16) & 0x7Fu), (int)((pkt >> 24) & 0x7Fu));
                if (src == 2u && (st & 0xF0u) != 0xC0u) keys_send((int)st, (int)((pkt >> 16) & 0x7Fu), (int)((pkt >> 24) & 0x7Fu));   /* (0.9.24) the TRS jack's notes too */
            } else if (st >= 0xF8u) evkp_fm1_clock(&fm1, (int)st, now);   /* (0.9.27) MIDI clock */
        }
        evkp_fm1_clock(&fm1, 0, now);
        if (midi_usb_lost) { midi_usb_lost = 0; audio_lock(1); evkp_all_off(&fm1.synth); audio_lock(0); }   /* (0.9.18) the keyboard's notes, let go */
        if (midi_in_overflow) { midi_in_overflow = 0; audio_lock(1); evkp_all_off(&fm1.synth); audio_lock(0); }

        /* the load: fewer voices before the audio breaks up; back up slowly */
        {
            /* (the cutting is in the interrupt; here only the way back up, slowly, after a quiet stretch) */
            static uint32_t last_up, last_cuts;
            static int was_bypassed, was_two = -1;
            if (audio_cuts != last_cuts) { last_cuts = audio_cuts; last_up = now; }
            /* (say so on the screen: the effects off for the load, back on; the second core given up) */
            if (fm1.fxBypass != was_bypassed) {
                was_bypassed = fm1.fxBypass;
                if (was_bypassed) evkp_ui_message(&fm1.ui, "Effects off: too busy", "back after a quiet moment", 2500);
                else evkp_ui_message(&fm1.ui, "Effects back on", "", 1200);
            }
            static int was_light;
            if (fm1.fxAutoLight != was_light) {
                was_light = fm1.fxAutoLight;
                if (was_light) evkp_ui_message(&fm1.ui, "Effects to Light: busy", "Full again after a quiet moment", 2000);
                else evkp_ui_message(&fm1.ui, "Effects Full again", "", 1200);
            }
            if (was_two > 0 && !two_cores) evkp_ui_message(&fm1.ui, "Second core given up", "one core from now on", 4000);
            was_two = two_cores;
            const int lim = fm1.synth.limitFm;
            /* (0.9.14) the effects come back (emptied) and Auto goes back to Full only in silence: done under a held
               chord, the reverb's tail vanished, and near the limit it went to Light and back again every few s */
            const int silent = evkp_active_elements(&fm1.synth, 0, 0) == 0;
            if (fm1.fxBypass && silent && audio_light > 1000u && now - fx_off_at > 3000u && now - last_up > 3000u) {
                /* the effects back, emptied (what they held is old) */
                last_up = now;
                audio_lock(1); evkp_fx_reset(&fm1.fx); fm1.fxBypass = 0; audio_lock(0);
            } else if (!fm1.fxBypass && (lim < 16 || fm1.synth.limitWm < 16) && audio_light > 600u && now - last_up > 2000u) {
                last_up = now;                      /* (a voice back every 2 quiet seconds) */
                audio_lock(1); evkp_set_limits(&fm1.synth, lim + 1, fm1.synth.limitWm + 1); audio_lock(0);
            } else if (fm1.fxAutoLight && silent && !fm1.fxBypass && lim >= 16 && fm1.synth.limitWm >= 16 && audio_light > 1500u &&
                       now - fx_light_at > 6000u && now - last_up > 3000u) {
                /* (0.9.7) Auto: Full again last, once every voice is back and the load has stayed low a while (about
                   4 s under 60 %: Full adds about half as much again of the effects' time) */
                last_up = now;
                audio_lock(1); fm1.fxAutoLight = 0; evkp_fx_quality(&fm1.fx, evkp_fm1_fx_quality_now(&fm1)); audio_lock(0);
            }
        }

        /* the panel: its time, the screen, the lights */
        evkp_ui_tick(&fm1.ui, now);
        screen_frame();
        leds(now);

        /* keep what changed: a stored voice or multi at once; the settings when things are quiet */
        const int s = fm1.ui.storedFlags;
        if (s) {
            fm1.ui.storedFlags = 0;
            fm1.ui.set.lastMem = (uint8_t)fm1.ui.mem; fm1.ui.set.lastK = (uint8_t)fm1.ui.k;
            if (s & 1) { save_internal(); dirty = 1; }
            if (s & 16) dirty = 1;
            last_change = now;
        }
        /* (0.9.14) only in silence: writing the flash stops the audio for a moment (it plays from the flash), which a
           held note (HOLD) heard as a skip whenever a setting had changed, the MASTER knob's wobble included */
        if (dirty && now - last_change > 3000u && !notes && fm1.arp.numHeld == 0 &&
            evkp_active_elements(&fm1.synth, 0, 0) == 0) { save_state(); dirty = 0; }
    }
}

void fm1_cstart(void)
{
    uint32_t *s, *d;
    fm1_time_init();
    fm1_reset_reason();
    fm1_wdt_arm(0x0D);
    if (bootguard.magic != 0x45564B31u) { bootguard.magic = 0x45564B31u; bootguard.failed = 0; bootguard.pending = 0; }
    if (bootguard.pending) bootguard.failed++;
    bootguard.pending = 1;
    if (bootguard.failed >= 2u) { bootguard.failed = 0; bootguard.pending = 0; fm1_enter_uboot(); }
    fm1_irq_init();
    for (d = _bss_start; d < _bss_end; d++) *d = 0;
    for (s = _data_load, d = _data_start; d < _data_end; s++, d++) *d = *s;
    for (s = _rt_load, d = _rt_start; d < _rt_end; s++, d++) *d = *s;   /* the flash driver and the render, in RAM */
    /* M-VAVE's own running conditions, whichever bootloader started us (fm1-dev wiki, Clocks and Power):
     * - the supplies: the boot loaders leave VDC14 at 3 (1.40 V) and SYSVDD, the core and RAM, at 11 (1.26 V); M-VAVE's
     *   firmware raises them as it starts (read from V15's code: 7, 1.60 V, and 15, 1.38 V). At the boot loaders',
     *   under load with both cores, some units read RAM wrong; on one such unit VDC14 5 (1.50 V) with SYSVDD 15 ran
     *   15 minutes clean (Jangada). So VDC14 5 and SYSVDD 15: Jangada's, within V15's, a step at a time, VDC14 first.
     * - the clock: 360 MHz under M-VAVE's V15 bootloader and m-bootloader 2.3 on; 320 under V16's and m-bootloader
     *   1.2 (every firmware 11 % slower). Set to the stock 360 (felucca-bsp's fm1_clock_stock: M-VAVE's own values). */
    fm1_vdc14_raise(5);
    fm1_sysvdd_raise(15);
    clock_rc = fm1_clock_stock();
    fm1_mailbox_clear();
    fm1_guard_enable(FM1_GUARD_STACK | FM1_GUARD_WRITE | FM1_GUARD_BUS | FM1_GUARD_PC);
    app_main();
    for (;;) ;
}
