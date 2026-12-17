/* SPDX-License-Identifier: GPL-3.0-only */
/* The frame to the panel: only the pieces that changed. The frame is looked at in tiles of 8 x 4 pixels, each
 * remembered by a sum over its pixels; the changed tiles of a row go out as boxes, each with its own window. At the
 * panel's 12 MHz a whole frame takes 77 ms, what moves in a picture about 10. While one box goes out (DMA) the next
 * is made ready, so two buffers. Needs lcd_cmd, lcd_start (the DMA) and lcd_sync (its end); tests/lcd.c runs it
 * against a panel made of memory. */
#define TILE_W 8u
#define TILE_H 4u
#define TILES (SCR_W / TILE_W)
static uint32_t tile_sum[SCR_H / TILE_H][TILES];
static uint16_t box_px[2][SCR_W * TILE_H] __attribute__((aligned(4)));   /* as the panel takes it: high byte first */
static uint8_t box_at, lcd_all = 1;          /* lcd_all: the panel holds something else, everything goes out */
typedef uint32_t __attribute__((may_alias)) px2_t;   /* two pixels at once */

/* a box of the panel, from pixels that stay as they are until lcd_sync */
static void lcd_box(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    uint8_t a[4] = {0, (uint8_t)x, 0, (uint8_t)(x + w - 1u)};
    lcd_sync();
    lcd_cmd(0x2A, a, 4);
    a[1] = (uint8_t)y;
    a[3] = (uint8_t)(y + h - 1u);
    lcd_cmd(0x2B, a, 4);
    lcd_cmd(0x2C, 0, 0);
    lcd_start(px, w * h * 2u);
}

static void lcd_frame(const uint16_t *f)     /* (f: at an address of whole words) */
{
    uint32_t r, t, i, j;
    for (r = 0; r < SCR_H / TILE_H; r++) {
        const uint16_t *row = f + r * TILE_H * SCR_W;
        uint32_t from = TILES;               /* the box being gathered starts at this tile (TILES: none) */
        for (t = 0; t <= TILES; t++) {
            uint32_t changed = 0;
            if (t < TILES) {
                uint32_t sum = 0x811C9DC5u;
                for (j = 0; j < TILE_H; j++) {
                    const px2_t *p = (const px2_t *)(const void *)(row + j * SCR_W + t * TILE_W);
                    for (i = 0; i < TILE_W / 2u; i++)   /* (turned each time: no bit stays where another change could undo it) */
                        sum = ((sum << 13 | sum >> 19) ^ p[i]) * 0x9E3779B1u;
                }
                changed = lcd_all || sum != tile_sum[r][t];
                tile_sum[r][t] = sum;
            }
            if (changed && from == TILES)
                from = t;
            if (!changed && from != TILES) {
                uint32_t x = from * TILE_W, w = t * TILE_W - x;
                uint16_t *d = box_px[box_at];
                for (j = 0; j < TILE_H; j++) {
                    const uint16_t *s = row + j * SCR_W + x;
                    for (i = 0; i < w; i++)
                        *d++ = (uint16_t)(s[i] >> 8 | s[i] << 8);
                }
                lcd_box(x, r * TILE_H, w, TILE_H, box_px[box_at]);
                box_at ^= 1u;
                from = TILES;
            }
        }
    }
    lcd_sync();
    lcd_all = 0;
}
