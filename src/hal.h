/* SPDX-License-Identifier: GPL-3.0-only */
/* What the firmware asks of the machine under it. Two backends: web/hal_web.c (the browser emulator) and
 * fm1/hal_fm1.c (the M-VAVE FM-1 through felucca-bsp). The app never touches hardware itself. */
#ifndef HAL_H
#define HAL_H
#include <stdint.h>

#define ORRERY_VERSION "1.4.1"              /* shown under the name at start-up */
#define SCR_W 240
#define SCR_H 240
#define AUDIO_FS 44100
#define AUDIO_BLOCK 32                    /* frames a render call makes (the FM core's block) */

/* buttons and encoders by their printed labels */
enum { B_FX, B_SEL, B_ENV, B_LFO, B_EDIT, B_GLO, B_HOME, B_SAVE, B_ARP, B_SEQ, B_PLAY, B_REC, B_OCTDN, B_OCTUP, NB };
enum { EN_SELECT, EN_ALGO, EN_PRESET, EN_K1, EN_K2, EN_K3, EN_K4, NE };
#define NKEYS 27                          /* F3 .. G5 */
#define KEY_LOWEST 53                     /* MIDI note of the leftmost key */

typedef struct {
    uint32_t keys;                        /* bit k: key k is down */
    uint32_t buttons;                     /* bit b: the button labelled b is down */
    int32_t enc[NE];                      /* detents turned since the last hal_input (clockwise +) */
    uint32_t master;                      /* the MASTER pot, 0..1023 */
    uint32_t battery;                     /* 0 (nearly empty) .. 3 (full) */
    uint32_t usb_power;                   /* 1: a computer is connected and powers it */
    uint8_t vel[NKEYS];                   /* how hard key k was struck (1..127), on the call that first says it is down */
    uint8_t press[NKEYS];                 /* how hard key k is leant on while it is held (0..127; the top keys: 0) */
} hal_input_t;

/* provided by the backend */
static void hal_input(hal_input_t *in);
static uint32_t hal_ms(void);
static uint32_t hal_lock(void);           /* audio cannot run between lock and unlock */
static void hal_unlock(uint32_t state);
static void hal_present(const uint16_t *frame);   /* SCR_W x SCR_H, RGB565 */
/* what the instrument keeps while it is off: one block of bytes. read: n bytes of it from byte `from` (0
 * when read; they may be anything on a new device: the app checks them). write: the block is `total` bytes
 * at `base`; the part from byte `from`, n bytes long, has changed and is stored (whole 4096-byte pieces of the
 * block, so that a small change is quick); 0 when stored. Main loop only */
static int hal_store_read(void *dst, uint32_t from, uint32_t n);
static int hal_store_write(const void *base, uint32_t total, uint32_t from, uint32_t n);
/* what keeps itself (src/keep.c): KEEP_SIZE bytes of flash beside that block, as flash is: a page of 256 bytes goes
 * into erased flash only, erased (all 0xFF) are 4096 at a time. prog may be called while the sound plays, erase stops
 * it. 0 when done. Main loop only; src is in RAM */
#define KEEP_SIZE 0x14000u
static uint32_t keep_stat[4];             /* the backend counts: pages written, the longest one (us), sound blocks late then, erases */
static int hal_keep_read(void *dst, uint32_t off, uint32_t n);
static int hal_keep_prog(uint32_t off, const uint8_t *src);
static int hal_keep_erase(uint32_t off);
/* what the keys have learnt (src/app.c, keys_keep): one sector of flash more, KEYS_SIZE bytes, as flash is too: a page
 * of 256 bytes into erased flash (takes the sound a moment), all of it erased at once (stops the sound). 0 when done.
 * Main loop only; src is in RAM */
#define KEYS_SIZE 0x1000u
static int hal_keys_read(void *dst, uint32_t off, uint32_t n);
static int hal_keys_prog(uint32_t off, const uint8_t *src);
static int hal_keys_erase(void);
#define LED_PLAY_GREEN 14u                 /* in hal_leds' buttons: PLAY's second light, the green one (bit B_PLAY: its red one) */
#define LED_PLAY_BREATH 15u                /* ... the green one breathing: slowly up and down, where the hardware can */
static void hal_leds(uint32_t buttons, uint32_t keys);
/* ... and the levels under lit, where the hardware has them (a light lit is lit, whatever else is asked of it):
 * mid, about an eighth of lit; glow, about a thirtieth: enough to find a button in the dark; breath: slowly up
 * to about half and down again, for what waits. Buttons as in hal_leds (PLAY's green light breathes by
 * LED_PLAY_BREATH there) */
static void hal_leds_more(uint32_t mid_buttons, uint32_t mid_keys, uint32_t glow_buttons, uint32_t glow_keys, uint32_t breath_buttons);
/* a note out to a computer or another instrument (USB-MIDI): status, two data bytes. Called from the audio
 * context, or from the main loop inside hal_lock */
static void hal_midi_out(uint32_t status, uint32_t d1, uint32_t d2);
/* a SysEx message to the computer: its bytes between F0 and F7 (n <= 200) */
static void hal_sysex_out(const uint8_t *p, uint32_t n);
/* how much of its time the audio takes, in percent: the average in the low byte, the highest of the last two
 * seconds in the next (the emulator: 0) */
static uint32_t hal_load(void);   /* lit: bit b the button labelled b, bit k key k */

/* a computer takes the sound over USB right now (the emulator: never); and how that went: packets (one a ms), gaps,
 * times the sound came late, times it was thrown away, the least and the most frames in hand, and by how many ppm the
 * sound is read faster than it is made (its clock against the computer's); hal_load; sound blocks late since the start */
static int hal_recorded(void);
static void hal_record_stat(uint32_t v[9]);

/* provided by the app */
static void app_init(void);
static void app_tick(void);               /* the main loop, about every 15 ms */
/* a second core, where there is one (the FM-1 has two; the audio context only): hal_c1_run hands it fn(arg) and
 * returns 1, or 0 when there is none to take it (then the caller does it); hal_c1_wait waits for it: 0 done,
 * anything else it did not finish and does not run any more (the caller does the work). One job at a time */
static int hal_c1_on(void);
static int hal_c1_run(void (*fn)(uint32_t), uint32_t arg);
static int hal_c1_wait(void);
static void app_audio(int32_t *out);      /* AUDIO_BLOCK stereo frames, interleaved, signed Q23; audio context */
#endif
