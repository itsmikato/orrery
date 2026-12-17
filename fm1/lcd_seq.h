/* SPDX-License-Identifier: GPL-3.0-only
 * After Felucca's firmware/src/lcd.c, Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Huegelton Instruments. */
#pragma once
#include <stdint.h>

/* The panel's whole setup (an ST7789V), the values the FM-1's own firmware sends, as Felucca has had them since 1.8.4.
 * The first FM-1s look right with what the panel wakes up with; newer ones
 * showed washed-out colours, no reds or nothing. Command, count, its bytes; command 0: wait so many ms. */
static const uint8_t LCD_SEQ[] = {
    0x01, 0, 0, 1, 150,                   /* SWRESET */
    0x28, 0, 0, 1, 100,                   /* DISPOFF */
    0x11, 0, 0, 1, 120,                   /* SLPOUT */
    0xB2, 5, 0x0C, 0x0C, 0x0C, 0x00, 0x33,   /* porch */
    0xB7, 1, 0x56,                        /* gate */
    0xBB, 1, 0x18,                        /* VCOM */
    0xC0, 1, 0x2C,                        /* the supplies .. */
    0xC2, 1, 0x01,
    0xC3, 1, 0x1F,
    0xC4, 1, 0x20,
    0xC6, 1, 0x0F,                        /* 60 Hz */
    0xD0, 2, 0xA6, 0xA1,                  /* .. supplies */
    0xE0, 14, 0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44, 0x50, 0x08, 0x13, 0x13, 0x2D, 0x32,   /* gamma, + and - */
    0xE1, 14, 0xD0, 0x0D, 0x14, 0x0B, 0x0B, 0x07, 0x3A, 0x44, 0x50, 0x08, 0x13, 0x13, 0x2D, 0x32,
    0x36, 1, 0x00,                        /* MADCTL: top-left origin, RGB */
    0x3A, 1, 0x55,                        /* COLMOD: RGB565 */
    0xE7, 1, 0x00,                        /* one data line */
    0x51, 1, 0xFF,                        /* brightness */
    0x21, 0,                              /* INVON: this panel is IPS */
    0x13, 0,                              /* NORON */
};
