/* SPDX-License-Identifier: GPL-3.0-only */
/* fm1/lcd_send.h against a panel made of memory: after every frame the panel holds the frame, pixel for pixel.
 * The DMA is the unkind one: it reads a box only when it is waited for, so a buffer written too early shows.
 *
 *     cc -O1 -Wall -fsanitize=address,undefined tests/lcd.c -o build/lcd && ./build/lcd [FRAMES]
 *
 * FRAMES: raw frames one after another (240 x 240, high byte first, as tests/frames.mjs writes them) */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define SCR_W 240u
#define SCR_H 240u
static uint16_t panel[SCR_H][SCR_W];
static uint32_t wx0, wx1, wy0, wy1, sent, boxes;
static const uint8_t *dma;
static uint32_t dma_n;
static void die(const char *m) { printf("lcd: %s\n", m); exit(1); }
static void lcd_sync(void)
{
    uint32_t i, x = wx0, y = wy0;
    for (i = 0; i < dma_n; i += 2) {
        if (y > wy1 || x > 239u || y > 239u)
            die("more pixels than the window holds");
        panel[y][x] = (uint16_t)(dma[i] << 8 | dma[i + 1]);
        if (x++ == wx1) { x = wx0; y++; }
    }
    if (dma_n && (y != wy1 + 1u || x != wx0))
        die("fewer pixels than the window holds");
    sent += dma_n;
    boxes += dma_n != 0;
    dma_n = 0;
}
static void lcd_cmd(uint8_t c, const uint8_t *d, uint32_t n)
{
    if (dma_n)
        die("a command while a box goes out");
    if (c == 0x2A && n == 4) { wx0 = d[0] << 8 | d[1]; wx1 = d[2] << 8 | d[3]; }
    if (c == 0x2B && n == 4) { wy0 = d[0] << 8 | d[1]; wy1 = d[2] << 8 | d[3]; }
}
static void lcd_start(const void *p, uint32_t n) { dma = p; dma_n = n; }
#include "../fm1/lcd_send.h"

static uint16_t f[SCR_W * SCR_H] __attribute__((aligned(4)));
static void check(const char *what)
{
    lcd_frame(f);
    if (dma_n)
        die("a box still on its way after the frame");
    if (memcmp(panel, f, sizeof f))
        die(what);
}
int main(int argc, char **argv)
{
    uint32_t i, k, n = 0;
    memset(panel, 0x5A, sizeof panel);
    check("the first frame is not whole");
    sent = 0;
    check("the same again");
    if (sent)
        die("sent something though nothing changed");
    f[3] = 1;
    check("one pixel at a tile edge");
    if (sent != 32)
        die("one pixel should send just one 4 x 4 tile");
    sent = boxes = 0;
    f[3] = 0;
    f[4] = 1;
    check("moving across the tile edge");
    if (sent != 64 || boxes != 1)
        die("neighbouring tiles should share a window");
    srand(1);
    for (k = 0; k < 4000; k++) {          /* pixels, the corners among them, and the top bit alone */
        for (i = 0; i < (uint32_t)rand() % 40u; i++)
            f[(uint32_t)rand() % (SCR_W * SCR_H)] ^= (uint16_t)(k & 1 ? 0x8000 : rand());
        f[k % 4 == 0 ? 0 : k % 4 == 1 ? 239 : k % 4 == 2 ? 240 * 239 : 240 * 240 - 1] ^= 0x8000;
        if (k % 500 == 499)
            memset(f, (int)(k / 500), sizeof f);
        check("random pixels");
    }
    for (i = 0; i < SCR_W * SCR_H - 1u; i += 7) {   /* two top bits next to each other, which a weaker sum would lose */
        f[i] ^= 0x8000;
        f[i + 1] ^= 0x8000;
        if (i % 5 == 0)
            check("two neighbours");
    }
    memset(panel, 0, sizeof panel);
    lcd_all = 1;
    check("everything again");
    if (argc > 1) {
        FILE *in = fopen(argv[1], "rb");
        uint32_t most = 0;
        if (!in)
            die("no frames");
        sent = boxes = 0;
        while (fread(f, 1, sizeof f, in) == sizeof f) {
            uint32_t was = sent;
            for (i = 0; i < SCR_W * SCR_H; i++)
                f[i] = (uint16_t)(f[i] >> 8 | f[i] << 8);
            check("a frame of the firmware");
            if (n++ && sent - was > most)
                most = sent - was;
        }
        printf("lcd: %u frames, %u bytes a frame, %u boxes, at most %u bytes\n", n, sent / n, boxes / n, most);
    }
    puts("lcd: ok");
    return 0;
}
