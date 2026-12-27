/* SPDX-License-Identifier: GPL-3.0-only */
/* The kit uses the editable part patch for the kick. Other drums are unpacked
 * once at startup and shared read-only by both audio cores. */
#define KIT_FLAG 64u   /* stored in bit 6 of the effects mask, copied to the baked algorithm byte only */
enum { KICK, SNARE, TOM, HAT, BELL, OPEN_HAT, RIM, KIT_N };
static uint8_t drum[INSTR_VER * KIT_N][FP_SIZE];
static const struct { uint8_t sound, pitch; const char *label; } pads[12] = {
    {KICK, 57, "KICK"}, {RIM, 70, "RIM"}, {SNARE, 55, "SNARE"}, {BELL, 54, "BELL"},
    {TOM, 50, "FLOOR"}, {TOM, 55, "LOW TOM"}, {HAT, 64, "CLOSED"}, {TOM, 60, "MID TOM"},
    {HAT, 57, "PEDAL"}, {TOM, 65, "HIGH TOM"}, {OPEN_HAT, 64, "OPEN"}, {BELL, 61, "BELL"}
};

static void kit_init(void)
{
    for (uint32_t v = 0; v < INSTR_VER; v++) {
        syn_unpack(drum[v * KIT_N], INSTR_VMEM[KIT_FIRST + v]);
        for (uint32_t i = SNARE; i < KIT_N; i++)
            syn_unpack(drum[v * KIT_N + i], KIT_VMEM[v][i - 1u]);
    }
}

/* Each kit has a distinct kick transpose. It survives renames, edits, track
 * changes and SysEx (GLO transpose is separate). A kick uses the editable
 * part patch, id zero. */
static uint32_t kit_drum(const uint8_t *p, uint32_t id)
{
    if (id) {
        for (uint32_t v = 1; v < INSTR_VER; v++)
            if (p[FP_TRNSP] == drum[v * KIT_N][FP_TRNSP])
                return v * KIT_N + id;
#ifdef WAS_N                              /* a copy of a kit from before (up to 1.5.1): the drums of the one in its place now */
        for (uint32_t v = 1; v < INSTR_VER; v++)
            if (p[FP_TRNSP] == (WAS[v].vmem[117] & 127u))
                return v * KIT_N + id;
#endif
    }
    return id;
}
