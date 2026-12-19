/* SPDX-License-Identifier: GPL-3.0-only */
/* The frame to the panel: only the pieces that changed. The frame is looked at in tiles of 4 x 4 pixels, each
 * remembered by a sum over its pixels; the changed tiles of a row go out as boxes, each with its own window. At
 * 12 MHz a whole frame takes 77 ms, what moves in a picture about 10 (hal_fm1.c: LCD_BAUD). While one box goes out (DMA) the next
 * is made ready, so two buffers. Needs lcd_cmd, lcd_start (the DMA) and lcd_sync (its end); tests/lcd.c runs it
 * against a panel made of memory. */
#define TILE_W 4u
#define TILE_H 4u
#define TILES (SCR_W / TILE_W)
#define LCD_GAP 2u                           /* so many tiles that stayed end a box: one alone between two that changed goes along */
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

/* The device compiler keeps both loops at -Os. Spell out the four rows so
 * the finer grid does not double the number of row loops per frame. */
_Static_assert(TILE_W == 4u && TILE_H == 4u, "lcd_sum reads four rows of four pixels");
static inline uint32_t lcd_sum_row(uint32_t sum, const px2_t *p)
{
    /* XOR before rotating so the device compiler emits a single rotate
     * instead of distributing the shift over the preceding multiply. */
    sum ^= p[0];
    sum = (sum << 13 | sum >> 19) * 0x9E3779B1u;
    sum ^= p[1];
    return (sum << 13 | sum >> 19) * 0x9E3779B1u;
}
static inline uint32_t lcd_sum(const uint16_t *tile)
{
    const px2_t *p = (const px2_t *)(const void *)tile;
    uint32_t sum = lcd_sum_row(0x811C9DC5u, p);
    sum = lcd_sum_row(sum, p + SCR_W / 2u);
    sum = lcd_sum_row(sum, p + SCR_W);
    return lcd_sum_row(sum, p + 3u * SCR_W / 2u);
}

static void lcd_frame(const uint16_t *f)     /* (f: at an address of whole words) */
{
    uint32_t r, t, i, j;
    for (r = 0; r < SCR_H / TILE_H; r++) {
        const uint16_t *row = f + r * TILE_H * SCR_W;
        uint32_t from = TILES, end = 0;      /* the box being gathered: its first tile (TILES: none), the tile after its last */
        for (t = 0; t <= TILES; t++) {
            uint32_t changed = 0;
            if (t < TILES) {
                uint32_t sum = lcd_sum(row + t * TILE_W);
                changed = lcd_all || sum != tile_sum[r][t];
                tile_sum[r][t] = sum;
            }
            if (changed) {
                if (from == TILES)
                    from = t;
                end = t + 1u;
            }
            /* a box ends at the row's end, or once LCD_GAP tiles in a row stayed: fewer than that go out again
             * with it (32 bytes each, 21 us), which is less than a box of its own costs */
            if (from != TILES && (t == TILES || t + 1u - end >= LCD_GAP)) {
                uint32_t x = from * TILE_W, w = end * TILE_W - x;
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
